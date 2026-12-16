# Port série USB du Mini1300 (firmware 2.4.2 et suivants)

## Branchement
- Prise **USB FS (CN13)** de la carte STM32F746G-Discovery, câble micro-USB.
- La prise **USB HS (CN12)** reste réservée à USB Transfer (carte SD vue comme un disque).
- La prise du **ST-Link** (CN14) reste celle du flashage et de son port série.

## Ce que voit l'ordinateur
- Classe USB CDC ACM : aucun pilote à installer (macOS, Linux, Windows 10/11).
- Identifiants USB 0483:5740, comme un NanoVNA ; produit « Mini1300 antenna analyzer »,
  numéro de série tiré de l'identifiant unique du STM32.
- Nom du port : `/dev/cu.usbmodem…` (macOS), `/dev/ttyACM0` (Linux), `COMx` (Windows).
- La vitesse et le format choisis côté ordinateur sont sans effet.

## Protocole
Le même que sur le port série du ST-Link et sur le port TCP 5025 (`Src/analyzer/uartcomm/aa600emul.c`) :
- **AA-600** (RigExpert) : `ver`, `on`, `off`, `am`, `ph`, `de`, `fq<Hz>`, `sw<Hz>`, `frx<n>`.
- **NanoVNA** (détecté à la première commande de ce type) : `info`, `version`, `help`, `sweep`, `scan`,
  `frequencies`, `data`, `bandwidth`, `pause`, `resume`, `cable`. NanoVNA-Saver fonctionne.
- Les commandes sont traitées quand le menu principal est affiché.
- À chaque ouverture du port (signal DTR), l'analyseur repart en mode AA-600 avec une ligne vide.
- L'écran Settings > Info, page Status, indique `USB serial: connected` quand le port est configuré.

## Réalisation
- `Src/USBD/usbd_cdcser.c` : classe CDC, descripteurs, files de 2 Ko (réception) et 4 Ko (émission).
  Si la file de réception est pleine, le paquet suivant n'est accepté qu'une fois de la place libérée.
- `Src/USBD/usbd_conf.c` : `USBD_LL_Init` choisit le cœur selon l'identifiant de la pile
  (0 = HS pour USB Transfer, 1 = FS pour le port série) ; FIFO FS : 0x80 + 0x20 + 0x80 + 0x10 mots.
- `Src/Sys/stm32f7xx_it.c` : `OTG_FS_IRQHandler`. Horloge 48 MHz : PLLQ = 9 (432 / 9).
