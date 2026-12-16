"""Détection du Mini1300 et échanges AA-600 sur USB FS."""
import math
import os
from pathlib import Path
import re
import select
import subprocess
import sys
import time

RESEAU = 'Disponible seulement par le réseau'


def ports():
    resultat = []

    def ajouter(port, serie):
        if port.exists():
            resultat.append(dict(port=str(port), label=f'Mini1300 {serie} · {port}'))

    if sys.platform == 'darwin':
        sortie = subprocess.check_output(['ioreg', '-p', 'IOUSB', '-l', '-w0'],
                                         timeout=4, encoding='utf8', errors='replace')
        for bloc in re.split(r'(?m)^.*?\+-o ', sortie):
            valeurs = dict(re.findall(r'"([^"]+)" = "?([^"\n]+)', bloc))
            serie = valeurs.get('USB Serial Number', '')
            if (valeurs.get('idVendor') == '1155' and valeurs.get('idProduct') == '22336'
                    and 'Mini1300' in bloc and re.fullmatch(r'[A-Za-z0-9_-]+', serie)):
                base = 'cu.usbmodem' + serie
                for port in Path('/dev').glob(base + '*'):
                    if port.name[len(base):] in ('', '1', '01'):
                        ajouter(port, serie)
    elif sys.platform.startswith('linux'):
        for tty in Path('/sys/class/tty').glob('ttyACM*'):
            dev = (tty / 'device').resolve().parent
            try:
                if ((dev / 'idVendor').read_text().strip() == '0483'
                        and (dev / 'idProduct').read_text().strip() == '5740'
                        and 'Mini1300' in (dev / 'product').read_text()):
                    ajouter(Path('/dev') / tty.name, (dev / 'serial').read_text().strip())
            except OSError:
                continue
    return resultat


def verifier(port):
    if not any(p['port'] == port for p in ports()):
        raise OSError('Mini1300 USB introuvable. Vérifiez la prise USB FS (CN13).')


class Serie:
    def __init__(self, fd):
        self.fd = fd
        self.tampon = bytearray()

    def ligne(self):
        fin = time.monotonic() + 3
        while b'\r' not in self.tampon:
            reste = fin - time.monotonic()
            if reste <= 0 or not select.select([self.fd], [], [], reste)[0]:
                raise TimeoutError('Pas de réponse USB. Revenez au menu principal.')
            bloc = os.read(self.fd, 4096)
            if not bloc:
                raise OSError('Mini1300 débranché')
            self.tampon.extend(bloc)
        texte, _, self.tampon = self.tampon.partition(b'\r')
        valeur = texte.decode('ascii', 'replace').strip()
        if not valeur:  # ligne vide envoyée à l'ouverture du port, ou \n seul
            return self.ligne()
        if valeur.startswith('ERROR'):
            raise ValueError('Commande refusée. Vérifiez la fréquence.')
        return valeur

    def commande(self, texte, points=0):
        trame = (texte + '\r').encode('ascii')
        if os.write(self.fd, trame) != len(trame):
            raise OSError('Écriture USB incomplète')
        if texte == 'ver':
            version = self.ligne()
            if not version.startswith('AA-600'):
                raise OSError('Réponse AA-600 inattendue')
            return dict(version=version, main=True)
        resultat = dict(f=[], r=[], x=[], r0=50)
        for _ in range(points):
            f, r, x = map(float, self.ligne().split(','))
            if not all(map(math.isfinite, (f, r, x))):
                raise ValueError('Mesure USB invalide')
            resultat['f'].append(round(f * 1e6))
            resultat['r'].append(r)
            resultat['x'].append(x)
        if self.ligne() != 'OK':
            raise OSError('Réponse USB inattendue')
        return resultat

    def traduire(self, chemin, q):
        if chemin == '/api/info':
            return self.commande('ver')
        balayage = chemin == '/api/sweep'
        debut = int(q['f1' if balayage else 'f'])
        fin = int(q['f2']) if balayage else debut
        n = int(q['n']) if balayage else 2
        generateur = chemin == '/api/gen'
        if not (0 <= debut <= fin <= 4294967295 and 2 <= n <= 801) or (
                not generateur and not debut) or (balayage and debut == fin):
            raise ValueError('Fréquences ou nombre de points invalides')
        if debut:
            self.commande('fq%d' % ((debut + fin) // 2))
        if generateur:
            self.commande('on' if debut else 'off')
            return dict(gen=debut)
        self.commande('sw%d' % (fin - debut))
        d = self.commande('frx%d' % (n - 1), n)
        if balayage:
            return d
        return dict(f=d['f'][0], r=d['r'][0], x=d['x'][0], r0=50)


def requete(port, chemin, q):
    if chemin not in ('/api/info', '/api/sweep', '/api/measure', '/api/gen'):
        return 501, dict(error=RESEAU)
    verifier(port)
    import tty
    import termios
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        tty.setraw(fd, termios.TCSANOW)
        termios.tcflush(fd, termios.TCIFLUSH)
        return 200, Serie(fd).traduire(chemin, q)
    except termios.error as exc:
        raise OSError('Configuration du port USB impossible') from exc
    finally:
        os.close(fd)
