#!/usr/bin/env python3
"""
Mini1300 : application de pilotage par le réseau (Mac, Linux, Windows ; Python 3 sans module externe).

Le firmware (1.0G et plus) n'embarque pas de page web : il expose une API JSON légère sur HTTP
(port 80) et le protocole série AA-600 / NanoVNA sur TCP (port 5025). Cette application sert
l'interface (tools/app/index.html) en local et relaie /api/* vers l'analyseur.

    python3 tools/mini1300_app.py                 # cherche mini1300.local
    python3 tools/mini1300_app.py --ip 192.168.1.50
    python3 tools/mini1300_app.py --port 8130 --no-browser

API de l'analyseur (GET, réponses JSON) :
    /api/info                       version, IP, bande, câble, état (menu principal ou non)
    /api/sweep?f1=Hz&f2=Hz&n=points balayage : f, r, x (n <= 801)
    /api/measure?f=Hz               mesure en un point : r, x
    /api/gen?f=Hz                   générateur (f=0 : arrêt)
    /api/config?cable=cm&nscans=n   réglages enregistrés sur la carte SD
    /api/screen                     écran 480x272 : uint16 largeur, hauteur, puis paires (répétitions, couleur RGB565)
    /api/touch?x=&y=&ms=            appui virtuel sur l'écran tactile
Les mesures ne sont faites que lorsque le menu principal est affiché (sinon 503).

Licence GPL v3.
"""
import argparse
import http.server
import json
import os
import socket
import subprocess
import sys
import threading
import urllib.error
import urllib.request
import webbrowser

ICI = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(ICI, 'app', 'index.html')
appareil = None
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
        if self.path in ('/', '/index.html'):
            with open(PAGE, 'rb') as f:
                self.envoyer(200, 'text/html; charset=utf-8', f.read())
            return
        if not self.path.startswith('/api/'):
            self.envoyer(404, 'text/plain', b'introuvable')
            return
        url = 'http://%s%s' % (appareil, self.path)
        delai = 120 if self.path.startswith('/api/sweep') else 15
        try:
            with urllib.request.urlopen(url, timeout=delai) as r:
                self.envoyer(r.status, r.headers.get('Content-Type', 'application/json'), r.read())
        except urllib.error.HTTPError as e:
            self.envoyer(e.code, e.headers.get('Content-Type', 'application/json'), e.read())
        except (urllib.error.URLError, OSError) as e:
            msg = json.dumps({'error': 'injoignable', 'msg': 'Mini1300 injoignable (%s) : %s' % (appareil, e)}).encode()
            self.envoyer(502, 'application/json', msg)


def main():
    global appareil
    ap = argparse.ArgumentParser(description='Pilotage du Mini1300 par le réseau')
    ap.add_argument('--ip', help='adresse de l\'analyseur (par défaut : mini1300.local)')
    ap.add_argument('--port', type=int, default=8130, help='port local de l\'interface (8130)')
    ap.add_argument('--no-browser', action='store_true', help='ne pas ouvrir le navigateur')
    a = ap.parse_args()

    appareil = a.ip or resoudre('mini1300.local')
    if not appareil:
        sys.exit('mini1300.local introuvable : vérifiez le câble réseau, ou indiquez --ip (adresse affichée en bas de l\'écran)')
    try:
        with urllib.request.urlopen('http://%s/api/info' % appareil, timeout=5) as r:
            print('Mini1300 trouvé :', r.read().decode())
    except (urllib.error.URLError, OSError) as e:
        print('Attention : %s ne répond pas (%s)' % (appareil, e))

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
