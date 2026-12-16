"""Essai du relais sans réseau ni analyseur, avec un pseudo-terminal."""
import json
import os
import threading
import subprocess
from pathlib import Path
import unittest
from unittest.mock import patch

import mini1300_app as app


class TestUSB(unittest.TestCase):
    def test_versions(self):
        # Exercer la même fonction que la page, sans navigateur.
        page = Path(app.PAGE).read_text(encoding='utf-8')
        fonction = page[page.index('function compareVersions'):page.index('function showUpdate')]
        sortie = subprocess.check_output(['node', '-e', fonction + """
            console.log(JSON.stringify([['v2.2-1','2.2'],['2.4.2','2.4.1'],
                ['2.10','2.9'],['2.3','v2.3.0'],['2.3','2.4']]
                .map(([a,b])=>compareVersions(a,b))))"""])
        self.assertEqual(json.loads(sortie), [1, 1, 1, 0, -1])

    @patch.object(app, 'cache_version', None)
    @patch.object(app, 'telecharger_version')
    def test_publication(self, telecharger):
        telecharger.side_effect = OSError()
        self.assertEqual(app.local('/app/latest', {}), (502, dict(error='Impossible de joindre GitHub')))
        telecharger.side_effect = None
        telecharger.return_value = dict(tag_name='v2.4.1', html_url='https://example.org/',
                                        assets=[dict(name='mini.bin', browser_download_url='lien')])
        code, resultat = app.local('/app/latest', {})
        self.assertEqual(code, 200)
        self.assertEqual(resultat['version'], '2.4.1')
        self.assertEqual(resultat['bin'], dict(name='mini.bin', url='lien'))
        self.assertEqual(app.local('/app/latest', {}), (200, resultat))
        self.assertEqual(telecharger.call_count, 2)

    @patch.object(app, 'deconnecte', False)
    @patch.object(app, 'port_usb', '')
    @patch.object(app, 'appareil', 'localhost')
    def test_deconnexion(self):
        relais = object.__new__(app.Relais)
        with patch.object(app, 'audio_actif', True):
            self.assertEqual(app.local('/app/disconnect', {})[0], 409)
            self.assertEqual(app.local('/app/state', {})[1]['mode'], 'net')
        self.assertEqual(app.local('/app/disconnect', {})[0], 200)
        self.assertEqual(app.local('/app/state', {})[1]['mode'], 'none')
        with patch.object(app, 'adresse') as adresse, patch.object(app.urllib.request, 'urlopen') as ouvrir:
            for chemin in ('/api/info', '/api/screen', '/api/gen?f=0'):
                relais.path = chemin
                with patch.object(relais, 'json') as reponse:
                    relais.traiter()
                    reponse.assert_called_once_with(409, dict(error=app.DECONNECTE))
            adresse.assert_not_called()
            ouvrir.assert_not_called()
        self.assertEqual(app.local('/app/connect', dict(mode='net', host='localhost'))[1]['mode'], 'net')

    def test_relais(self):
        maitre, esclave = os.openpty()
        self.addCleanup(os.close, maitre)
        self.addCleanup(os.close, esclave)
        port = os.ttyname(esclave)
        commandes = []

        def simuler():
            ligne = b''
            while True:
                octet = os.read(maitre, 1)
                if octet != b'\r':
                    ligne += octet
                    continue
                commandes.append(ligne)
                reponse = {b'ver': b'AA-600 401\r',
                           b'frx2': b'14,50,1\r14.1,51,-2\r14.2,52,3\rOK\r',
                           b'frx1': b'7.050001,49,-1\r7.050001,48,2\rOK\r'}
                os.write(maitre, reponse.get(ligne, b'OK\r'))
                if ligne == b'off':
                    return
                ligne = b''

        fil = threading.Thread(target=simuler, daemon=True)
        fil.start()
        relais = object.__new__(app.Relais)

        def get(url, code=200):
            relais.path = url
            with patch.object(relais, 'envoyer') as envoyer:
                relais.traiter()
                statut, _, corps = envoyer.call_args[0]
                self.assertEqual(statut, code, corps)
                return json.loads(corps)

        with patch.object(app.usb_mini, 'ports', return_value=[dict(port=port, label='Mini1300')]), \
                patch.object(app, 'port_usb', ''):
            get('/app/connect?mode=usb&port=/dev/stlink', 502)
            get('/app/connect?mode=usb&port=' + port)
            self.assertEqual(get('/app/state')['mode'], 'usb')
            self.assertEqual(get('/api/info'), dict(main=True, version='AA-600 401'))
            self.assertEqual(get('/api/sweep?f1=14000000&f2=14200000&n=3'),
                             dict(f=[14000000, 14100000, 14200000], r=[50,51,52], x=[1,-2,3], r0=50))
            self.assertEqual(get('/api/measure?f=7050001'), dict(f=7050001, r=49, x=-1, r0=50))
            for route in ('rf', 'screen', 'touch', 'config', 'cal', 'audio', 'ptt'):
                self.assertEqual(get('/api/' + route, 501), dict(error='Disponible seulement par le réseau'))
            get('/api/gen?f=7000000')
            get('/api/gen?f=0')
            fil.join(1)
            self.assertEqual(commandes, [b'ver', b'fq14100000', b'sw200000', b'frx2',
                                         b'fq7050001', b'sw0', b'frx1', b'fq7000000', b'on', b'off'])
            self.assertIn('menu principal', get('/api/info', 503)['error'])


if __name__ == '__main__':
    unittest.main()
