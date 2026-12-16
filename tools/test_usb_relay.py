"""Essai du relais sans réseau ni analyseur, avec un pseudo-terminal."""
import json
import os
import threading
import unittest
from unittest.mock import patch

import mini1300_app as app


class TestUSB(unittest.TestCase):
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
