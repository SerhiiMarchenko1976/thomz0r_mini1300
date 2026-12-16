#!/usr/bin/env python3
"""
Mini1300 : application de pilotage par le réseau ou USB (Mac, Linux, Windows ; Python 3 sans module externe).

Le firmware (1.0G et plus) n'embarque pas de page web : il expose une API JSON légère sur HTTP
(port 80) et le protocole série AA-600 / NanoVNA sur TCP (port 5025). Cette application sert
l'interface (tools/app/index.html) en local et relaie /api/* vers l'analyseur.

    python3 tools/mini1300_app.py                 # cherche mini1300.local
    python3 tools/mini1300_app.py --ip 192.168.1.50
    python3 tools/mini1300_app.py --port 8130 --no-browser

    python3 tools/mini1300_app.py --usb /dev/ttyACM0

Routes locales GET (JSON), choix partagé entre onglets :
    /app/disconnect                 coupe les accès à l’appareil (mode none)
    /app/latest                     dernière publication GitHub, cache une heure
    /app/ports                      ports USB FS détectés (port, label)
    /app/state                      mode, host, port, explicit (option de lancement)
    /app/connect?mode=net&host=mini1300.local ou /app/connect?mode=usb&port=/dev/ttyACM0
                                    sélectionne la cible, puis vérifier par /api/info
USB FS CN13 (macOS, Linux) : info (ver), sweep et measure (fq, sw, frx),
gen (fq puis on, off pour arrêter). Autres commandes : 501. Menu principal requis.

API de l'analyseur (GET, réponses JSON) :
    /api/info                       version, IP, bande, câble, état (menu principal ou non)
    /api/sweep?f1=Hz&f2=Hz&n=points balayage : f, r, x (n <= 801)
    /api/measure?f=Hz               mesure en un point : r, x
    /api/rf?f=Hz&mode=off|on       bruit sans excitation ou impédances brute et corrigée
    /api/gen?f=Hz                   générateur (f=0 : arrêt)
    /api/config?cable=cm&nscans=n   réglages enregistrés sur la carte SD
    /api/screen                     écran 480x272 : uint16 largeur, hauteur, puis paires (répétitions, couleur RGB565)
    /api/touch?x=&y=&ms=            appui virtuel sur l'écran tactile
    /api/audio?on=1 | on=0          mode audio réseau ; /api/audio : état
    /api/ptt?on=1&ms=2000           PTT seul, à renouveler avant ms (sinon il retombe)
Les mesures ne sont faites que lorsque le menu principal est affiché (sinon 503).

Audio : UDP port 5026 dans les deux sens. Paquet = 'M','A', drapeaux (bit 0 = PTT), numéro,
puis échantillons mono int16 petit-boutiste à 16 kHz. L'application relaie ce flux vers le navigateur
par un WebSocket (/ws/audio) : octet 0 = drapeaux, puis les échantillons.

Licence GPL v3.
"""
import argparse
import re
import urllib.parse
import usb_mini
import base64
import hashlib
import struct
import http.client
import http.server
import json
import os
import socket
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
import webbrowser

ICI = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(ICI, 'app', 'index.html')
appareil = 'mini1300.local'
port_usb = ''
explicite = False
verrou = threading.Lock()
audio_actif = False


deconnecte = False
DECONNECTE = 'Déconnecté. Choisissez Réseau ou USB puis Se connecter.'
verrou_versions = threading.Lock()
cache_version = None


def telecharger_version():
    req = urllib.request.Request(
        'https://api.github.com/repos/thomz0r/mini1300-firmware/releases/latest',
        headers={'Accept': 'application/vnd.github+json', 'User-Agent': 'mini1300-app'})
    with urllib.request.urlopen(req, timeout=8) as r:
        return json.load(r)


def derniere_version():
    global cache_version
    with verrou_versions:
        if cache_version and time.monotonic() < cache_version[0]:
            return 200, cache_version[1]
        try:
            publication = telecharger_version()
            tag = publication['tag_name']
            fichier = next((dict(name=a['name'], url=a['browser_download_url'])
                            for a in publication.get('assets', [])
                            if a['name'].lower().endswith('.bin')), None)
            resultat = dict(tag=tag, version=tag.lstrip('v'), name=publication.get('name'),
                            url=publication['html_url'], published=publication.get('published_at'),
                            bin=fichier)
        except (OSError, ValueError, KeyError, TypeError, AttributeError, http.client.HTTPException):
            return 502, dict(error='Impossible de joindre GitHub')
        cache_version = time.monotonic() + 3600, resultat
        return 200, resultat


def local(chemin, q):
    global appareil, port_usb, deconnecte
    if chemin == '/app/latest':
        return derniere_version()
    if chemin == '/app/ports':
        return 200, usb_mini.ports()
    if chemin in ('/app/connect', '/app/disconnect'):
        if audio_actif:
            return 409, dict(error='Coupez d’abord l’audio.')
        if chemin == '/app/disconnect':
            port_usb = ''
        elif q.get('mode') == 'usb':
            usb_mini.verifier(q['port'])
            port_usb = q['port']
        elif q.get('mode') == 'net' and re.fullmatch(r'[a-zA-Z0-9._-]+', q.get('host', '')):
            appareil, port_usb = q['host'], ''
        else:
            raise ValueError('Mode ou adresse invalide')
        deconnecte = chemin == '/app/disconnect'
    elif chemin != '/app/state':
        return 404, dict(error='Route inconnue')
    return 200, dict(mode='none' if deconnecte else 'usb' if port_usb else 'net', host=appareil,
                     port=port_usb, explicit=explicite)

hotes_autorises = set()


def resoudre(nom, delai=4.0):
    """Résout un nom .local (mDNS) ; sur macOS, se replie sur dscacheutil."""
    res = {}

    def essai():
        try:
            res['ip'] = socket.gethostbyname(nom)
        except OSError:
            pass
    t = threading.Thread(target=essai, daemon=True)
    t.start()
    t.join(delai)
    if 'ip' in res:
        return res['ip']
    if sys.platform == 'darwin':
        try:
            out = subprocess.run(['dscacheutil', '-q', 'host', '-a', 'name', nom],
                                 capture_output=True, text=True, timeout=delai).stdout
            for ligne in out.splitlines():
                if ligne.startswith('ip_address:'):
                    return ligne.split(':', 1)[1].strip()
        except (OSError, subprocess.SubprocessError):
            pass
    return None


cache_noms = {}


def adresse(nom):
    """Adresse IP de l'appareil ; un nom .local n'est résolu qu'une fois (la résolution peut prendre 4 s)."""
    if not nom.endswith('.local'):
        return nom
    if nom not in cache_noms:
        ip = resoudre(nom)
        if not ip:
            return None
        cache_noms[nom] = ip
    return cache_noms[nom]


class Relais(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.0'

    def log_message(self, fmt, *args):
        pass

    def envoyer(self, code, ctype, corps):
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(corps)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(corps)

    def autorise(self):
        """Refuse les requêtes venues d'une autre page web (CSRF) ou d'un autre nom d'hôte (DNS rebinding)."""
        if self.headers.get('Host', '') not in hotes_autorises:
            return False
        site = self.headers.get('Sec-Fetch-Site')
        if site is not None and site not in ('same-origin', 'none'):
            return False
        return True

    def do_GET(self):
        if not self.autorise():
            self.envoyer(403, 'text/plain', b'interdit')
            return
        if self.path == '/ws/audio' and self.headers.get('Upgrade', '').lower() == 'websocket':
            # un WebSocket n'est pas soumis à la règle d'origine : on exige notre propre page
            if self.headers.get('Origin', '') != 'http://' + self.headers.get('Host', ''):
                self.envoyer(403, 'text/plain', b'interdit')
                return
            global audio_actif
            with verrou:
                if deconnecte:
                    return self.json(409, dict(error=DECONNECTE))
                if port_usb or audio_actif:
                    self.json(501 if port_usb else 409, dict(error=usb_mini.RESEAU if port_usb else 'Audio occupé'))
                    return
                audio_actif = True
            try:
                self.pont_audio()
            finally:
                with verrou:
                    audio_actif = False
            return
        if self.path in ('/', '/index.html'):
            with open(PAGE, 'rb') as f:
                self.envoyer(200, 'text/html; charset=utf-8', f.read())
            return
        if self.path == '/rf.js':
            with open(os.path.join(ICI, 'app', 'rf.js'), 'rb') as f:
                self.envoyer(200, 'text/javascript; charset=utf-8', f.read())
            return
        if self.path.partition('?')[0] == '/app/latest':
            return self.traiter()
        with verrou:
            self.traiter()

    def json(self, code, objet):
        self.envoyer(code, 'application/json', json.dumps(objet).encode())

    def traiter(self):
        chemin, _, query = self.path.partition('?')
        q = dict(urllib.parse.parse_qsl(query))
        try:
            if chemin.startswith('/app/'):
                return self.json(*local(chemin, q))
            if deconnecte and chemin.startswith('/api/'):
                return self.json(409, dict(error=DECONNECTE))
            if port_usb and chemin.startswith('/api/'):
                return self.json(*usb_mini.requete(port_usb, chemin, q))
        except (KeyError, ValueError) as e:
            return self.json(400, dict(error=str(e)))
        except TimeoutError as e:
            return self.json(503, dict(error=str(e)))
        except (OSError, subprocess.SubprocessError) as e:
            return self.json(502, dict(error=str(e)))
        if not self.path.startswith('/api/'):
            self.envoyer(404, 'text/plain', b'introuvable')
            return
        cible = adresse(appareil)
        if not cible:
            return self.json(502, dict(error='Nom réseau introuvable'))
        url = 'http://%s%s' % (cible, self.path)
        delai = 120 if self.path.startswith('/api/sweep') else 15
        try:
            with urllib.request.urlopen(url, timeout=delai) as r:
                self.envoyer(r.status, r.headers.get('Content-Type', 'application/json'), r.read())
        except urllib.error.HTTPError as e:
            self.envoyer(e.code, e.headers.get('Content-Type', 'application/json'), e.read())
        except (urllib.error.URLError, OSError) as e:
            msg = json.dumps({'error': 'injoignable', 'msg': 'Mini1300 injoignable (%s) : %s' % (appareil, e)}).encode()
            self.envoyer(502, 'application/json', msg)


# ---------- audio : WebSocket (navigateur) <-> UDP (analyseur) ----------

def ws_lire(f):
    """Lit une trame WebSocket du client ; renvoie (opcode, données) ou None."""
    h = f.read(2)
    if len(h) < 2:
        return None
    op, n = h[0] & 0x0F, h[1] & 0x7F
    if n == 126:
        n = struct.unpack('>H', f.read(2))[0]
    elif n == 127:
        n = struct.unpack('>Q', f.read(8))[0]
    masque = f.read(4) if h[1] & 0x80 else b'\0\0\0\0'
    d = bytearray(f.read(n))
    for i in range(len(d)):
        d[i] ^= masque[i & 3]
    return op, bytes(d)


def ws_trame(op, d):
    n = len(d)
    if n < 126:
        h = struct.pack('>BB', 0x80 | op, n)
    elif n < 65536:
        h = struct.pack('>BBH', 0x80 | op, 126, n)
    else:
        h = struct.pack('>BBQ', 0x80 | op, 127, n)
    return h + d


def pont_audio(self):
    cle = self.headers.get('Sec-WebSocket-Key', '')
    acc = base64.b64encode(hashlib.sha1((cle + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
    self.send_response(101, 'Switching Protocols')
    self.send_header('Upgrade', 'websocket')
    self.send_header('Connection', 'Upgrade')
    self.send_header('Sec-WebSocket-Accept', acc)
    self.end_headers()
    self.wfile.flush()

    try:
        urllib.request.urlopen('http://%s/api/audio?on=1' % appareil, timeout=5).read()
    except (urllib.error.URLError, OSError) as e:
        msg = ('{"error":"%s"}' % e).encode()
        self.wfile.write(ws_trame(1, msg))
        self.wfile.write(ws_trame(8, b''))
        return

    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    u.bind(('', 0))
    u.settimeout(0.5)
    dest = (appareil, 5026)
    fin = threading.Event()
    verrou = threading.Lock()

    def recevoir():
        dernier = time.monotonic()
        while not fin.is_set():
            try:
                d, _ = u.recvfrom(2048)
            except socket.timeout:
                if time.monotonic() - dernier > 3:
                    # l'analyseur a quitté le mode audio (bouton Exit, menu) : on prévient la page
                    try:
                        with verrou:
                            self.wfile.write(ws_trame(1, b"audio arr\xc3\xaat\xc3\xa9 par l'analyseur"))
                            self.wfile.write(ws_trame(8, b''))
                            self.wfile.flush()
                    except OSError:
                        pass
                    break
                continue
            except OSError:
                break
            if len(d) >= 4 and d[:2] == b'MA':
                dernier = time.monotonic()
            if len(d) > 4 and d[:2] == b'MA':
                try:
                    with verrou:
                        self.wfile.write(ws_trame(2, bytes([d[2]]) + d[4:]))
                        self.wfile.flush()
                except OSError:
                    break
        fin.set()

    th = threading.Thread(target=recevoir, daemon=True)
    th.start()
    num = 0
    try:
        u.sendto(b'MA\0\0', dest)  # premier paquet : l'analyseur connaît notre adresse
        while not fin.is_set():
            r = ws_lire(self.rfile)
            if r is None or r[0] == 8:
                break
            op, d = r
            if op == 2 and len(d) >= 1:
                ech = d[1:]
                for i in range(0, max(len(ech), 1), 1024):  # 512 échantillons par paquet au plus
                    u.sendto(b'MA' + bytes([d[0] & 1, num & 0xFF]) + ech[i:i + 1024], dest)
                    num += 1
            elif op == 9:
                with verrou:
                    self.wfile.write(ws_trame(10, d))
                    self.wfile.flush()
    except OSError:
        pass
    finally:
        fin.set()
        try:
            u.sendto(b'MA\0\0', dest)  # PTT relâché
            urllib.request.urlopen('http://%s/api/audio?on=0' % appareil, timeout=5).read()
        except (urllib.error.URLError, OSError):
            pass
        u.close()


Relais.pont_audio = pont_audio


def main():
    global appareil, port_usb, explicite
    ap = argparse.ArgumentParser(description='Pilotage du Mini1300 par le réseau ou USB')
    choix = ap.add_mutually_exclusive_group()
    choix.add_argument('--usb', help='port USB FS du Mini1300')
    choix.add_argument('--ip', help='adresse de l\'analyseur (par défaut : mini1300.local)')
    ap.add_argument('--port', type=int, default=8130, help='port local de l\'interface (8130)')
    ap.add_argument('--no-browser', action='store_true', help='ne pas ouvrir le navigateur')
    a = ap.parse_args()

    appareil = a.ip or 'mini1300.local'
    port_usb = a.usb or ''
    explicite = bool(a.ip or a.usb)

    hotes_autorises.update({'127.0.0.1:%d' % a.port, 'localhost:%d' % a.port})
    srv = http.server.ThreadingHTTPServer(('127.0.0.1', a.port), Relais)
    url = 'http://127.0.0.1:%d/' % a.port
    print('Interface :', url, '(Ctrl+C pour quitter)')
    if not a.no_browser:
        webbrowser.open(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
