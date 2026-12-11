# Firmware Mini1300 (EU1KY AA v3 · DH1AKF · KD8CEC) — version TomZ

Firmware de l'analyseur d'antenne **Mini1300** (0,1–1300 MHz, carte STM32F746G-Discovery, générateur Si5351),
basé sur la version 1.0A de KD8CEC installée d'usine, avec corrections, nouvelles fonctions et interface modernisée.

![Menu principal 1.0F](mac/menu/menu_1.0F.png)

## Versions

| Version | Contenu |
|---|---|
| 1.0A | firmware d'origine KD8CEC (branche `original-1.0A`, identique au miroir maker99 `version1.0A`) |
| 1.0B | corrections de la revue de code : débordement UART, lecture hors tableau dans la correction OSL, moyenne de phase autour de ±180°, boucle de re-mesure infinie, `volatile` audio, aliasing, protocole AA-600 (CR+LF), optimisation FFT… |
| 1.0C | **shell compatible NanoVNA** (utilisable avec NanoVNA-Saver) et **extension de port** (longueur de coax soustraite, paramètre `CABLE_LEN`, commande `cable`) |
| 1.0D | polices lissées (Roboto, anti-aliasing 4 bits), nouveau menu, boutons arrondis |
| 1.0E | style néon (essai), écran de démarrage plein écran |
| 1.0F | thème coloré : une couleur vive par fonction, icônes vectorielles blanches |

Chaque version a son tag git (`v1.0B` … `v1.0F`). La branche `upstream-fixes` contient seulement les
corrections génériques, sur la base 1.0A d'origine, en vue d'une proposition au dépôt maker99.

## Utilisation avec NanoVNA-Saver (1.0C et plus)

NanoVNA-Saver ne reconnaît que les ports USB des vrais NanoVNA ; on passe par son mode TCP avec un petit pont :

```bash
python3 tools/nanovna_pont.py        # pont 127.0.0.1:5025 <-> /dev/cu.usbmodem* (38400 bauds)
```

Puis dans NanoVNA-Saver : cocher **TCP**, `127.0.0.1:5025`, **Connect**. Commandes reconnues : `info`, `version`,
`help`, `sweep`, `scan` (avec masque de sortie), `frequencies`, `data`, `bandwidth`, `pause`, `resume`, `cable`.

Sous macOS, le port série du ST-Link V2-1 (firmware 2016) se bloque sur les rafales d'octets envoyées par le Mac :
le pont et `tools/eu1ky.py` envoient octet par octet. Après un flash ou un reset par le débogueur, débrancher et
rebrancher l'USB.

## Port série AA-600

Le firmware émule aussi un RigExpert AA-600 (38400 bauds, fin de ligne `\r`) : `ver`, `on`, `off`, `am`, `ph`,
`de`, `fq<Hz>`, `sw<Hz>`, `frx<n>` (voir `Src/analyzer/uartcomm/aa600emul.c`). `tools/eu1ky.py` s'en sert pour
les balayages, le ROS, la résonance et le calcul d'adaptation.

## Compilation sur macOS

Prérequis : ARM GCC 10.3-2021.10 (`gcc-arm-none-eabi-10.3-2021.10`), par défaut dans `../outils/`,
sinon indiquer son dossier `bin` dans `ARM_TOOLCHAIN`.

```bash
./build.sh          # produit bin/Release/F7Discovery.elf.bin
./build.sh clean
```

`mac/genmake.py` génère `Makefile.mac` à partir du projet EmBitz `F7Discovery.ebp`.
Les graphismes sont générés par des scripts Python (Pillow) : `mac/genfonts.py` (polices),
`mac/menu/genmenu.py` (menu), `mac/menu/genboutons.py` (boutons), `mac/logo/genlogo.py` (démarrage).

## Flash

**Sauvegarder d'abord la flash d'origine.** Puis, avec pyOCD :

```bash
pyocd flash -t stm32f746nghx --base-address 0x08000000 bin/Release/F7Discovery.elf.bin
```

La copie du `.bin` sur le disque `DIS_F746NG` du ST-Link a donné une écriture incomplète chez nous :
toujours relire la flash pour vérifier.

## Crédits et licence

- EU1KY Antenna Analyzer V3 : https://github.com/EU1KY/eu1ky_aa_v3 (Yury Kuchura, EU1KY)
- Modifications DH1AKF et KD8CEC (Ian Lee, http://www.hamskey.com)
- Miroir de la version 1.0A : https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf
- Polices Roboto (Google), licence Apache 2.0
- Modifications 1.0B–1.0F : TomZ

Licence : GNU GPL v3 (voir `LICENSE`). Certains fichiers d'origine portent aussi la licence WTFPL de leur auteur.
