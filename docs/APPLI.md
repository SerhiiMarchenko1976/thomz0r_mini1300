# Connexion réseau ou USB

Lancez `python3 tools/mini1300_app.py` puis ouvrez http://127.0.0.1:8130/.
Le bloc **Connexion** permet de choisir l’accès. Cliquez sur **Se connecter**.
Le navigateur mémorise le choix. Une option de lancement explicite est prioritaire.
Tous les onglets du navigateur utilisent la même connexion.

## Réseau

Saisissez `mini1300.local` ou l’adresse IP affichée sur l’analyseur.
Exemple de lancement avec adresse imposée : `python3 tools/mini1300_app.py --ip 192.168.1.185`.
Toutes les fonctions sont disponibles. Sous Windows, utilisez ce mode.

## USB sur macOS et Linux

1. Avec le firmware 2.4.2, branchez un câble de données sur **USB FS (CN13)**.
   Le ST-Link (CN14) sert au flashage et USB HS (CN12) au transfert de la carte SD.
2. Affichez le menu principal du Mini1300 et fermez les autres logiciels qui utilisent le port.
3. Choisissez **USB**, cliquez sur **Actualiser**, sélectionnez le Mini1300 puis **Se connecter**.
   Sans réponse, vérifiez le menu principal, le câble et les droits d’accès au port.

Vous pouvez aussi lancer `python3 tools/mini1300_app.py --usb /dev/ttyACM0`
en adaptant le chemin (sur Mac, `/dev/cu.usbmodem…`).

Balayage et Mesure utilisent une référence de 50 Ω. Les fréquences affichées sont celles
renvoyées par l’appareil. La version AA-600 identifie le protocole.
Pour le générateur, le firmware actuel mémorise la fréquence demandée pour le balayage
mais la commande de marche reprend la dernière fréquence du générateur.
Utilisez le réseau pour imposer une fréquence. Arrêtez le générateur avant de changer de connexion.

RF Diagnostics, Écran, Audio / PTT et Réglages nécessitent le réseau.
Voir aussi [Port série USB](USB-SERIE.md) sur la branche info-diag.
