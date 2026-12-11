# Firmware Mini1300 (EU1KY AA v3 · DH1AKF · KD8CEC 1.0A)

Firmware de l'analyseur d'antenne **Mini1300** (0,1–1300 MHz, carte STM32F746G-Discovery).

## Origine

- Projet d'origine : EU1KY Antenna Analyzer V3 (https://github.com/EU1KY/eu1ky_aa_v3), modifié par DH1AKF puis KD8CEC (Ian Lee, http://www.hamskey.com).
- Ce dépôt part de la branche `version1.0A` (commit `7732d6d`, 8 juin 2019) du miroir
  https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf (remote `upstream`, en lecture seule).
- C'est exactement la version installée d'usine sur notre Mini1300 (« CEC v.1.0A »), avec Audio DSP,
  Voice Keyer, enregistrement/lecture, WSPR/FT8/JT65, TDR, S21, générateur RF.
- Licence : GNU GPL v3 (voir `LICENSE`). Les modifications publiées doivent rester sous GPL v3 avec leur source.

## Compilation sur macOS

Prérequis : ARM GCC 10.3-2021.10 (`gcc-arm-none-eabi-10.3-2021.10`), par défaut dans `../outils/`,
sinon indiquer son dossier `bin` dans `ARM_TOOLCHAIN`.

```bash
./build.sh          # produit bin/Release/F7Discovery.elf.bin
./build.sh clean
```

`mac/genmake.py` génère `Makefile.mac` à partir du projet EmBitz `F7Discovery.ebp` (le `Makefile`
d'origine, prévu pour Windows, est incomplet).

## Port série

Le firmware émule un RigExpert AA-600 sur le port virtuel du ST-Link (38400 bauds, fin de ligne `\r`).
Commandes : `ver`, `on`, `off`, `am`, `ph`, `de`, `fq<Hz>`, `sw<Hz>`, `frx<n>`
(voir `Src/analyzer/uartcomm/aa600emul.c`).

## Flash

Ne flasher qu'après sauvegarde. Le firmware d'origine (dump complet de 1 Mo) est conservé hors dépôt,
dans `../sauvegarde/`.
