# Firmware Mini1300 2.4.6

[English](README.md) · **Français**

> [!NOTE]
> **Discuter du Mini1300 :** un groupe spécialisé existe déjà sur [groups.io · Analyzer-EU1KY](https://groups.io/g/Analyzer-EU1KY). Je démarre aussi une petite [communauté Discord](https://discord.gg/JJGGTY7WpZ). Je ne sais pas si je pourrai la faire vivre, mais faute de mieux pour discuter, essayons d'y trouver des passionnés.
> Je ne suis pas radioamateur et je ne suis pas expert en électronique.

Firmware de l'analyseur d'antenne **Mini1300** (0,1–1300 MHz, STM32F746G-Discovery, Si5351).
Basé sur EU1KY AA v3, DH1AKF et la 1.0A de KD8CEC, installée d'usine sur les appareils du commerce. Édition TomZ.

| 1.0A d'origine | 2.x |
|---|---|
| ![Menu d'origine](docs/img/menu_original.png) | ![Menu 2.x](docs/img/menu_v2.png) |

## Téléchargement

- **Firmware 2.4.6** : [mini1300-2.4.6.bin](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/mini1300-2.4.6.bin) · [notes de version](https://github.com/thomz0r/mini1300-firmware/releases/tag/v2.4.6)
- **Aide pour la carte SD** : [help-fr.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-fr.zip) · [help-en.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-en.zip), ou Settings > Update
- **[Flasheur web](https://thomz0r.github.io/mini1300-firmware/flasher/)** (Chrome ou Edge) : installe la 2.4.6, ou revient à la 1.05 ou à la 1.0A.
- **Manuel** (2.4.2, PDF) : [Français](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.2/manuel-mini1300-2.4.2-fr.pdf) · [English](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.2/mini1300-2.4.2-manual-en.pdf). L'aide intégrée couvre chaque écran.
- **Appli pour l'ordinateur** (Mac, Linux, Windows) : [mini1300-app](https://github.com/thomz0r/mini1300-app), balayages, abaque de Smith, écran en direct, réseau ou USB.

Une **carte microSD est obligatoire** : réglages et calibrations sont dans `/aa`, l'aide dans `HELP/FR` ou `HELP/EN`.

### Carte SD sans Ethernet

1. Mettez la carte sur un ordinateur : sortez-la et utilisez un lecteur de carte, ou ouvrez **Settings > USB Transfer**,
   branchez un câble USB sur la prise **USB HS** de la carte (pas la prise ST-Link) et touchez *Start USB*.
2. Décompressez [help-fr.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-fr.zip) ou [help-en.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-en.zip) à la racine de la carte. Cela crée `HELP/FR` ou `HELP/EN`.
3. Éjectez le disque, puis touchez *Done* (ou remettez la carte). Choisissez la langue dans **Settings > Help**.

Le dossier `/aa` (réglages, calibrations, captures) est créé au démarrage : ne le supprimez pas, sauvegardez-le.

## Nouveautés de la 2.4.6

Des jeux de bandes dans Multi SWR, un nouveau Find Freq. et un étalonnage de fréquence. Vos réglages et calibrations sont conservés.

- **Multi SWR > jeux de bandes** (nouveau) : 8 jeux tout prêts (HAM HF, LF, VHF-UHF, CB, PMR / LPD, LoRa / ISM, marine et aviation, radiodiffusion) et jusqu'à 10 jeux personnels de 12 bandes, au nom d'une antenne. Chaque jeu personnel garde son fichier OSL et son dernier contrôle, affiché en gris. Vue en courbes ou en liste.
- **Find Freq.** refait : *My range* (gardée sur la carte SD), *Band set*, *All HF*, *Repeat*, *Show spectrum* et *Self-test*. La bande et le canal sont affichés, et le côté image du mélangeur est contrôlé.
- **Calibration > Frequency calibration** (nouveau) : corrige le quartz du Si5351, en ppm, avec un signal de fréquence connue, par exemple un talkie PMR446. Le calcul est affiché ligne par ligne, avec *Save* et *Undo*.
- **Find Freq.** le rappelle une fois par allumage tant que la fréquence n'est pas étalonnée.
- Une correction Si5351 négative est maintenant lue correctement.
- La mise à jour automatique ne remplace plus les aides d'un firmware plus récent.
- Aides à jour (Multi SWR, Find Freq., Calibration, Frequency calibration).


## Points forts

- **Mises à jour depuis GitHub** en HTTPS : aide, images, langues, certificats. Une pastille orange signale un nouveau firmware.
- **Aide intégrée** : la touche **?** ouvre la page de l'écran, en français ou en anglais.
- **Calculs revus** : réponse indicielle du TDR (somme cumulée), moyennage par médiane avec rejet à 3σ, Fs et Fp du quartz interpolés.
- **Calibration OSL pas à pas** qui contrôle chaque étalon.
- **Ethernet** : `mini1300.local`, écran à distance et toucher, appli de bureau, API JSON, audio et PTT.
- **NanoVNA-Saver** par le réseau (TCP 5025) ou en USB.
- **Câbles** : extension de port, longueur électrique, Z0 d'une ligne.

## Historique

<details><summary><b>Nouvelles mesures, aides à la calibration (2.4.5)</b></summary>

De nouvelles mesures et des aides à la calibration. Vos réglages et calibrations sont conservés.

- **Sweep** : *Ref* fige la courbe en gris pour comparer avant et après un réglage. Le bloc du minimum donne la largeur de bande à ROS < 2 et < 1,5, et le Q de l'antenne. Des traits orange montrent où le générateur change d'harmonique.
- **Multi SWR** : 1 à 5 étoiles par bande, d'après le pire ROS de la bande.
- **Tune SWR** : son *Down*, *Up* (plus aigu quand le ROS baisse) ou *Off*.
- **Single Frequency > Cable** (nouveau) : facteur de vélocité mesuré sur une longueur connue, longueurs des stubs 1/4 et 1/2 onde, contrôle d'un stub coupé.
- **Calibration > Identify** (nouveau) : dit si c'est SHORT, OPEN ou LOAD 50 ohms qui est branché.
- **Alertes de calibration** : bande ou calibration HW changée depuis le fichier OSL, ou appareil allumé depuis moins de 15 minutes (chauffe).
- **HW Calibration** : la charge est contrôlée avec la calibration en service, sans valeur douteuse affichée.
- **Snapshot** : plus de texte entre les boutons du bas ; les boutons répondent tout de suite.
- Aides à jour (Sweep, Multi SWR, Tune SWR, Single Frequency, Cable, Calibration, Identify, Info).

</details>

<details><summary><b>Réglages plus simples, calibration HW plus facile (2.4.4)</b></summary>

Des réglages plus simples et une calibration HW plus facile. Vos réglages et calibrations sont conservés.

- **Settings** : deux tuiles, *Configuration* et *Calibration* (elle montre la calibration en service), puis le groupe *Device* (Date/Time, Battery, Update) et le groupe *Information* (Info, USB Transfer, Help). Snapshots reste sur le menu principal.
- **Configuration** : trois pages au lieu de six. Les valeurs du kit et du câble sont passées dans *Calibration > Kit and cable*.
- **Expert** (dans Calibration, après confirmation) : HW Calibration, valeurs matérielles, Oscillator Test, spectre FI.
- **HW Calibration** : un croquis de la carte RF explique le cavalier JP8. Sur les cartes clones, WORK est une piste du circuit : calibrez avec une charge 50 ohms sur ANT, la charge est lue avant le balayage. Les cartes EU1KY d'origine gardent le cavalier.
- **USB Transfer** : un croquis montre la prise à utiliser (USB HS).
- **Firmware plus petit** : 154 Ko de moins, le menu principal et l'image de démarrage sont stockés en PNG (même image).
- Aides à jour (Settings, Calibration, Configuration, Expert, HW Calibration, USB, Battery, spectre FI).

</details>

<details><summary><b>Corrections de la relecture du code (2.4.3)</b></summary>

Corrections après une relecture complète du code de la 2.4.2. Vos réglages et calibrations sont conservés.

- **Tune SWR** : affiche *No clear dip* quand le ROS reste haut ou plat (antenne débranchée), au lieu d'un conseil de longueur.
- **S21 Gain** : les fréquences au-dessus de 100 MHz sont gardées ; sans calibration S21 l'écran affiche *S21 calibration required* au lieu d'un gain inventé.
- **Port série USB** : repart proprement à chaque connexion et ne bloque plus si l'ordinateur arrête de lire.
- **Fichiers OSL** : une sauvegarde est complète ou n'est pas faite ; une restauration est vérifiée avant d'effacer quoi que ce soit ; la copie d'usine de la calibration HW n'est jamais effacée ; erreurs de carte SD affichées.
- **Calibration et réglages** : tables OSL lues dans leurs limites quand la limite basse de la bande est relevée ; un profil fait pour une autre bande est signalé ; les réglages abîmés sur la carte SD sont ramenés dans les bornes.
- **API réseau** : `/api/config?nscans=` n'accepte que les valeurs de l'écran (1, 3, 5, 7, 9, 11, 15) ; toutes les routes listées dans le source.
- Ancien code inutilisé retiré.

</details>

<details><summary><b>Tune SWR, fichiers OSL nommés, port série USB (2.4.2)</b></summary>

- **Tune SWR** : trouve la résonance (ROS minimum sur ±10 %) et dit de raccourcir ou de rallonger l'antenne, en %.
- **Balayage** : le curseur se place sur le ROS minimum après chaque balayage (Configuration, *Cursor on min. SWR*), une demande des utilisateurs.
- **S21 Gain** : réglage de l'atténuateur (touche *Att*, 0 à 60 dB) ajouté au gain affiché.
- **Fichiers OSL nommés** : un nom pour chaque calibration, avec sauvegardes.
- **Settings > Info** : firmware, cartes, carte SD, calibrations et état, rapport enregistré sur la carte SD.
- **Port série USB** sur la prise USB FS de la carte : même protocole AA-600 / NanoVNA que TCP 5025.
- **Find Freq.** reprend la plage de One Band / Spectrum, avec des indications à l'écran. **Configuration** : *Screen and sound* en premier, Beep en tête. Tuiles du menu principal alignées.
- **Diagnostic RF** par le réseau (`/api/rf`), utilisé par l'appli de bureau.
- **Corrections** : copies de fichiers sur la carte SD, 29 février, calibration OSL en haut de bande.

</details>

<details><summary><b>Menu Calibration, adresse du flasheur web (2.4.1)</b></summary>

- **Menu Calibration** : quatre tuiles avec leur état, *Not calibrated* en rouge. La calibration HW vient en dernier (première mise en service ou experts).
- **Avertissement « non calibré »** avant de mesurer : *Go calibrate* ou *OK, got it*.
- **Assistant OSL** : chaque étape montre le Mini1300 avec l'étalon à visser (SHORT, OPEN, LOAD). Plus de fausse alerte « signal jumped » en bas de bande.
- **Settings > Update** : quand un firmware plus récent sort, *How to install* affiche l'adresse du flasheur web et un QR code.
- **Aide** : dessins pour les calibrations, en français et en anglais. Les manuels PDF ne sont plus copiés sur la carte SD.

</details>

<details><summary><b>Mises à jour depuis GitHub, nouveaux écrans de réglage (2.4.0)</b></summary>

- **Settings > Update** télécharge sur la carte SD, en HTTPS (Ethernet), les dernières pages d'aide, images,
  langues et certificats racines, automatiquement au branchement du câble puis une fois par jour.
  Chaque fichier est contrôlé (SHA-256) avant d'être installé.
- Une **pastille orange** en haut à droite du menu principal signale un firmware plus récent.
- **Calculs revus** : réponse indicielle et point à 0 Hz du TDR, moyennage (médiane et rejet à 3 sigma au lieu de
  scans relancés), Fs et Fp du quartz interpolés, plus de blocage du TDR en revenant sur l'écran.
- **Assistant OSL** : calibration de référence pour contrôler chaque étalon, contrôle de la valeur de la charge et
  du contact, test final en rebranchant la charge, moyennage (1, 3 ou 5 scans) choisi au départ avec la durée prévue.
- **Configuration** : réglages par pages, chacun avec une courte explication et sa valeur d'usine ; valeurs
  modifiées en orange ; réglages experts derrière une confirmation ; Reset page ou Reset all ; bip des touches inclus.
- **Accu Settings** : même style, valeurs d'usine 4,20 V pleine et 3,30 V vide, Set as full calibre la mesure.
- **USB Transfer** : écran d'explication, état de la connexion en direct, Done revient sans redémarrer.
- **Calibration |S21|** : dessin du câble à brancher, état clair (calibré, avec sa date).
- **Valeurs par défaut** : limite haute de bande 1300 MHz. Le thème Daylight et les courbes épaisses sont retirés.
- Détails, organisation des fichiers et ajout d'une langue : [docs/UPDATE.md](docs/UPDATE.md).

</details>

<details><summary><b>Nouvel aspect, aide intégrée (2.3)</b></summary>

- **Nouvel aspect sur tous les écrans** : thème sombre, courbes lissées, gros ROS en couleur, jauge dans Tune SWR.
- **Aide intégrée** : la touche **?** à côté de Home ouvre la page d'aide de l'écran. Décompressez `help-fr.zip`
  (ou `help-en.zip`) à la racine de la carte SD : cela crée `HELP/FR`. Choisissez la langue dans Settings > Help.
  Sans les fichiers, l'analyseur explique comment les installer.
- **Même barre du bas partout** : **Home** revient au menu principal, **Back** remonte d'un cran.
- **Boutons colorés par fonction** : vert lance une mesure, violet règle la fréquence ou la bande, sarcelle change
  l'affichage, orange enregistre ou rappelle.
- **Sweep** : une seule barre du bas, avec de plus gros boutons (plus de Menu1 / Menu2).
- **Single Freq.** : la barre de progression ne scintille plus ; un gros changement d'impédance s'affiche tout de suite.
- **Tension batterie** : les réglages Accu sont enregistrés en sortant par Home ; rien n'est affiché quand l'affichage est coupé.

</details>

<details><summary><b>Corrections de la relecture (2.2-2)</b></summary>

- **Assistant OSL** : la charge est aussi contrôlée sur sa valeur. Si elle lit à plus de 20 % de la valeur choisie
  à l'étape 1 (avec la calibration précédente), un avertissement le dit, avec Refaire ou Garder.
- **Assistant OSL** : après « Redo all », chaque étalon est contrôlé avec la calibration enregistrée sur la carte SD.
- **Calibration matérielle** : pas de bouton Save quand les valeurs sont hors limites (cavalier absent).
- **Heure par NTP** : après un échec, nouvel essai 10 minutes plus tard ; case cochée, nouvelle synchronisation
  toutes les 24 heures (le passage à l'heure d'été est suivi même si l'analyseur reste branché).
- **Horloge interne** (sans module RTC) : le jour change à minuit, plus de 24:00:00.

</details>

<details><summary><b>Assistant de calibration, heure par NTP, plus robuste (2.2-1)</b></summary>

- **Calibration OSL pas à pas** : un premier écran montre le fichier de calibration et les valeurs du kit
  (modifiables d'un appui) ; puis un écran par étalon (court-circuit, ouvert, charge) dit quoi brancher, avec une
  barre de progression, le temps restant et un bouton Stop. Chaque étalon est contrôlé avec la calibration
  précédente (une inversion entre court-circuit et ouvert est signalée). Une vérification finale mesure la charge
  sur 8 fréquences (R, X, ROS) avant d'enregistrer ; le court-circuit ou l'ouvert y sont aussi reconnus. Annuler à
  n'importe quelle étape garde la calibration enregistrée.
- **Calibration matérielle protégée** : écran d'avertissement, confirmation, comparaison des nouvelles valeurs avec
  les actuelles, copies sur la carte SD avant d'enregistrer (`errprev.osl`, et `errfact.osl` gardée
  une fois), avec un bouton de restauration. `/api/cal` donne l'état des calibrations et `/api/oslfile` télécharge
  les fichiers de calibration (lecture seule).
- **Heure par NTP** : Settings > Date/Time propose un bouton **Set by NTP** et une case pour régler l'heure
  automatiquement au branchement de l'Ethernet (cochée par défaut). Le fuseau se règle sur le même écran :
  décalage UTC par pas de 15 min, et heure d'été (aucune, Europe ou Amérique du Nord). Serveur `pool.ntp.org`. La
  saisie manuelle reste.
- **Déblocage du bus I2C** : si le générateur Si5351 (ou le codec, ou l'écran tactile) garde le bus I2C après un
  échange interrompu, le firmware libère le bus en envoyant des coups d'horloge, remet le périphérique I2C à zéro et
  refait l'échange une fois, au lieu d'échouer sur toutes les écritures suivantes. Le nombre de déblocages est
  donné par `/api/info` (`i2c_recov`). Idée de la version H745 d'EU1KY, réécrite.
- **Audio DSP depuis l'ordinateur** : quand l'écran Audio DSP est ouvert, lancer l'audio dans l'appli envoie le son
  filtré de l'écran (celui du casque) vers l'ordinateur. Le réseau reste aussi actif dans cet écran (il était muet).

</details>

<details><summary><b>Longueur et Z0 d'un câble (2.2)</b></summary>

- **Single Freq.** : avec une ligne ouverte au bout, la longueur électrique s'affiche en degrés (« Line: 83.0 deg »)
  à côté de MCL et |Z|, quand la réflexion est assez forte pour que ça ait un sens (|Γ| > 0,9). Repris du firmware
  EU1KY d'origine.
- **TDR → Line Z0** : branchez un câble ouvert au bout et touchez **Line Z0**. L'analyseur cherche la fréquence où le
  câble fait un quart d'onde (jusqu'à 150 MHz), puis mesure à la moitié de cette fréquence, où Z = −j·Z0. Il affiche
  le **Z0**, la fréquence du quart d'onde, la **longueur** calculée avec le facteur de vélocité du TDR, et prévient si
  la ligne a des pertes. Il le dit aussi quand le bout est en court-circuit, que la charge n'est pas une ligne ou que
  la ligne est trop courte. D'après une fonction expérimentale d'EU1KY ; la recherche est réécrite (pas de 2 %, puis
  dichotomie au kHz).

</details>

<details><summary><b>Petits correctifs (2.2)</b></summary>

- Codec audio : la sortie audio n'est plus réinjectée dans l'entrée de mesure (correctif du firmware EU1KY
  d'origine). Les mesures sont identiques au bruit près.
- Clavier à l'écran (noms des captures, champs WSPR/FT8) : le retour arrière efface le caractère avant le curseur
  (le texte affiché et le texte enregistré pouvaient différer), et taper après la fin allonge proprement le texte
  (correctif de RA4ASN).

</details>

<details><summary><b>Plus de scintillement (2.1)</b></summary>

- Les écrans de mesure effaçaient et redessinaient directement dans l'image affichée : chaque rafraîchissement
  clignotait (le page flipping du firmware EU1KY d'origine avait été mis en commentaire dans la branche
  DH1AKF/KD8CEC). Chaque mise à jour est maintenant dessinée dans la couche LTDC cachée, puis affichée au retour
  vertical suivant : panoramique, Single Freq., Tune SWR, Multi SWR, suivi S21, mesure L/C, fréquencemètre et TDR.
- Comme dans le firmware EU1KY d'origine, chaque couche d'affichage est seule en tête de son banc SDRAM : le dessin
  et les accès aux données ne gênent plus le banc lu par l'affichage.
- Multi SWR : le ROS d'une ligne ne disparaît plus pendant sa mesure.
- Sweep : la fréquence du curseur s'affiche en MHz (elle était en kHz, sans unité).
- Les libellés trop larges pour leur bouton s'affichent en plus petit au lieu de disparaître (« Ham Bands » dans Find Freq.).

</details>

<details><summary><b>Correctifs du firmware officiel EU1KY 1.05 (2.1)</b></summary>

- **Single Freq.** : réactance fausse quand elle est proche de zéro (X série affichée à plus de 5 k, X parallèle indéfinie).
- Deux chaînes trop courtes (état du Voice Keyer, liste des captures), et une de plus dans l'écran S21 (AUTO SPEED).

</details>

<details><summary><b>Réseau (2.0)</b></summary>

- Ethernet sur la prise RJ45 de la carte Discovery : **DHCP**, l'adresse s'affiche en bas du menu principal, et
  l'analyseur répond aussi au nom **`mini1300.local`** (mDNS).
- **Protocole série sur TCP, port 5025** : commandes AA-600 et NanoVNA, donc **NanoVNA-Saver se connecte
  directement** (mode TCP, adresse de l'analyseur, port 5025). 101 points en 1,75 s.
- **API JSON légère** sur HTTP (pas de page web dans le firmware) : balayage, mesure sur une fréquence, générateur,
  réglages, **écran en direct** et **appui tactile à distance**.
- **Appli pour l'ordinateur** ([mini1300-app](https://github.com/thomz0r/mini1300-app), Python 3, sans module à installer) : courbes de ROS, R/X/|Z|,
  abaque de Smith et pertes de retour, boutons par bande radioamateur, export CSV et Touchstone `.s1p`, mesure sur
  une fréquence avec L ou C équivalente, pilotage du générateur, et **l'écran du Mini1300 en direct** : un clic sur
  l'image appuie sur l'écran tactile, donc toutes les fonctions, sous-menus compris, s'utilisent depuis l'ordinateur.

| Balayage | Écran à distance |
|---|---|
| ![Balayage dans l'appli](docs/img/app_sweep.jpg) | ![Écran en direct dans l'appli](docs/img/app_screen.jpg) |

Les mesures par le réseau (comme par le port série) ne se font que lorsque le menu principal est affiché ;
l'écran et l'appui à distance marchent partout. L'API est décrite en tête de `Src/net/httpd_mini.c`.

</details>

<details><summary><b>Audio et PTT par le réseau (2.0)</b></summary>

- Onglet **Audio / PTT** dans l'appli : le son capté par le Mini1300 sort sur l'ordinateur, et le micro de
  l'ordinateur sort sur la prise casque pendant l'émission (même câblage que les fonctions Audio DSP et Voice Keyer).
  Le PTT est la sortie PB4, commandée à la souris ou à la barre d'espace, maintenu ou à bascule.
- Sécurités : le PTT retombe si le flux s'arrête 0,4 s ; le mode audio réseau se termine par son bouton Exit, depuis
  l'appli, ou après 10 s sans l'ordinateur. Les mesures sont inchangées ensuite.
- **PTT seul** (`/api/ptt`), utilisable dans tous les écrans, à renouveler avant son délai (2 s par défaut) sinon il retombe.
- Protocole : UDP port 5026, voir `Src/net/netaudio.c`.

</details>

<details><summary><b>Correctifs du firmware officiel EU1KY 1.04 (2.0)</b></summary>

- **Carte SD** : plus de blocage dans les rappels DMA de la carte SD pendant l'enregistrement ou la lecture.
- **Mémoire** : les tampons de travail des écrans TDR, Track spectrum, FFT, Spectrum, mesure LC et balayage, ainsi que
  ceux du décodeur BMP, viennent du tas SDRAM de 2 Mo au lieu du petit tas interne (plus de débordement silencieux).
- **BMP** : l'analyse d'en-tête d'origine du décodeur BMP est rétablie.
- **Captures d'écran** : effacement avec la couleur de fond du thème au lieu du noir.
- **Touchstone** : nouveau format `Z RI R 50` pour les fichiers `.s1p` enregistrés avec une capture de balayage (réglage `S1P FILE TYPE`).

</details>

<details><summary><b>NanoVNA-Saver et compensation de câble (1.0C)</b></summary>

- **Shell compatible NanoVNA** sur le port série USB (et sur TCP 5025 depuis la 2.0) : `info`, `version`, `sweep`,
  `scan` avec masque de sortie, `frequencies`, `data`, `bandwidth`, `pause`, `resume`, `cable`.
  Par l'USB, `tools/nanovna_pont.py` relaie le port série en TCP pour NanoVNA-Saver.
- **Extension de port** : une longueur de coax (0–3000 cm, réglage `CABLE_LEN` ou commande `cable N`) est soustraite
  de chaque mesure, avec le coefficient de vélocité du TDR. On lit l'antenne elle-même, pas l'antenne plus son câble.

</details>

<details><summary><b>Interface modernisée (1.0D–1.0F)</b></summary>

- Polices **Roboto** lissées (anti-aliasing 4 bits) à la place des anciennes polices bitmap.
- Nouveau menu principal : une couleur vive par fonction, icônes vectorielles blanches, tuiles arrondies,
  barre d'état épurée.
- Boutons arrondis et pleins dans tous les sous-écrans ; nouveaux boutons-images (Home, Zoom, Scan, Freq, Snapshot).
- Image de démarrage plein écran intégrée au firmware (plus besoin de fichier sur la carte SD).
- Tous les graphismes sont produits par des scripts Python dans `mac/` (`genfonts.py`, `menu/genmenu.py`,
  `menu/genboutons.py`, `logo/genlogo.py`) : le style se modifie et se régénère facilement.

![Écran de démarrage](docs/img/boot.png)

</details>

<details><summary><b>Corrections de bugs (1.0B)</b></summary>

Trouvées en relisant les sources de la 1.0A ; proposées aussi au dépôt d'origine
([maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf PR 4](https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf/pull/4)).
- **Moyenne de phase** : les phases proches de ±180° étaient moyennées comme de simples nombres et donnaient ~0°,
  la réactance pouvait donc changer de signe sur les charges à fort ROS. La phase est maintenant « dépliée » avant
  le filtrage.
- **Interpolation de la calibration (OSL)** : lecture d'une case après la fin du tableau en haut de bande, et
  mauvaises fréquences d'interpolation ; elle interpole maintenant entre les points de calibration exacts.
- **Boucle de re-mesure infinie** en l'absence de signal ; limitée à 3 essais.
- **Sortie de débogage série** : débordement possible du tampon ; l'interruption de fin d'émission n'était jamais
  vraiment désactivée.
- **Protocole AA-600** : un `ERROR` parasite après chaque commande terminée par CR+LF ; `fq` hors bande et `frx`
  démesuré maintenant refusés.
- **Émulation miniVNA** : mauvais bornage de l'amplitude et de la phase (le bornage de l'amplitude écrasait la phase).
- **Audio** : indicateurs partagés avec les interruptions DMA non déclarés `volatile`.
- Fonctions qui ne renvoyaient pas toujours de valeur, violations de l'aliasing strict, un pointeur décrémenté à la
  place de sa valeur (`adf4350.c`) et autres petites corrections. FFT initialisée une seule fois et puissance
  calculée sans `sqrt`/`powf`.

</details>

<details><summary><b>Stabilité et écrans restants (mise à jour de la 2.0)</b></summary>

- **Plantages corrigés** : certains écrans d'origine (Single Freq., Find Freq.) dessinaient hors de l'écran ; un
  rectangle vide donnait une taille négative, donc un remplissage géant qui écrasait la mémoire réseau. Les fonctions
  de dessin sont maintenant bornées à l'écran, et une zone de garde sépare l'écran des tampons Ethernet.
- **Thème coloré étendu** à Settings et ses sous-écrans (Colours, Configuration, Calibration, Accu), Quartz, TDR,
  RF Generator et Snapshots : bandeau de titre, fond sombre, boutons arrondis.
- **Revue du code réseau** : les connexions HTTP abandonnées sont toujours libérées (l'API ne peut plus se
  bloquer), plus d'arrêt « SYSTEM HALTED » si on règle le câble à distance sans carte SD, requêtes lancées par
  d'autres sites web refusées (firmware et appli), débordement corrigé à l'affichage de la batterie.

</details>

<details><summary><b>Mémoire (2.0)</b></summary>

Tables de calibration et tampons de travail déplacés de la RAM interne vers la SDRAM : 263 Ko libérés pour le réseau.

</details>

## Versions

| Version | Contenu |
|---|---|
| 1.0A | firmware d'origine KD8CEC (branche `original-1.0A`, identique à maker99 `version1.0A`) |
| 1.0B | corrections de la revue de code |
| 1.0C | shell compatible NanoVNA, extension de port (compensation de câble) |
| 1.0D | polices Roboto lissées, nouveau menu, boutons arrondis |
| 1.0E | style néon (essai), écran de démarrage plein écran |
| 1.0F | thème coloré : une couleur vive par fonction |
| 2.0 | **Ethernet** : DHCP, `mini1300.local`, protocole sur TCP 5025, API JSON, appli avec écran à distance ; **audio et PTT par le réseau** ; correctifs EU1KY 1.04 |
| 2.1 | **plus de scintillement** (double tampon LTDC, un banc SDRAM par couche) ; correctifs EU1KY 1.05 |
| 2.2 | longueur électrique (degrés) et mesure **Line Z0** d'un câble (EU1KY) ; boucle audio du codec coupée ; retour arrière du clavier corrigé (RA4ASN) |
| 2.2-1 | déblocage du bus I2C (Si5351, codec, écran tactile) ; Audio DSP écouté depuis l'ordinateur ; calibration OSL pas à pas, calibration matérielle protégée ; heure par NTP |
| 2.2-2 | corrections de la relecture : valeur de la charge contrôlée, pas d'enregistrement HW hors limites, NTP relancé et resynchronisé chaque jour, minuit de l'horloge interne |
| 2.3 | nouvel aspect sur tous les écrans ; aide intégrée sur la carte SD (EN, FR) ; une seule barre du bas (Home, Back, ?) ; boutons colorés par fonction |
| 2.4.0 | mises à jour depuis GitHub (aide, manuels, certificats, pastille de nouveau firmware) ; calculs revus (TDR, moyennage, quartz) ; assistant OSL plus sûr ; nouveaux écrans Configuration, Accu, USB Transfer et calibration S21 |
| 2.4.1 | menu Calibration en quatre tuiles avec leur état ; avertissement « non calibré » avant de mesurer ; dessins dans l'assistant OSL, plus de fausse alerte de saut ; adresse du flasheur web et QR code quand un nouveau firmware sort ; dessins des calibrations dans l'aide |
| 2.4.2 | Tune SWR : raccourcir ou rallonger ; curseur sur le ROS minimum ; atténuateur S21 ; fichiers OSL nommés ; Settings > Info ; port série USB ; diagnostic RF par le réseau |
| 2.4.3 | corrections de la relecture du code : *No clear dip* dans Tune SWR ; S21 au-dessus de 100 MHz et *calibration required* ; port série USB qui repart ; sauvegardes et restaurations OSL sûres ; réglages SD bornés ; ancien code retiré |
| 2.4.4 | Settings simplifié ; Expert dans Calibration ; calibration HW avec une charge 50 ohms sur les cartes clones ; croquis USB Transfer ; firmware plus petit de 154 Ko |
| 2.4.5 | Sweep : courbe Ref, largeur de bande et Q, traits d'harmonique ; étoiles Multi SWR ; son Tune SWR grave ou aigu ; page Cable (facteur de vélocité, stubs) ; Identify et alertes de Calibration ; corrections Snapshot |
| **2.4.6** | jeux de bandes Multi SWR ; Find Freq. refait ; Frequency calibration (correction du quartz) et son rappel ; correction Si5351 négative réparée |

Chaque version a son tag git. Les binaires sont joints aux releases GitHub. La branche `upstream-fixes` ne
contient que les corrections génériques, sur la 1.0A d'origine.

## Flasher

**Le plus simple : le [flasheur web](https://thomz0r.github.io/mini1300-firmware/flasher/)** (Chrome ou Edge sur un ordinateur, rien à installer) :
il montre où brancher le câble, sauvegarde le firmware en place, flashe le firmware et vérifie l'écriture. Il propose
la 2.4.6, la 1.05 d'EU1KY et la 1.0A d'origine. Gardez le
Mini1300 sur son chargeur pendant toute l'opération.

En ligne de commande :

**Sauvegardez d'abord la flash d'origine** (par exemple `pyocd cmd -t stm32f746nghx -c "savemem 0x08000000 1048576 sauvegarde.bin"`). Puis :

```bash
pyocd flash -t stm32f746nghx --base-address 0x08000000 mini1300-2.4.6.bin
```

La copie du `.bin` sur le disque `DIS_F746NG` (ou `ST-LINK`) du ST-Link a donné chez nous une écriture incomplète : relisez
toujours la flash pour vérifier. Sous macOS, le port série virtuel du ST-Link V2-1 (firmware 2016) se bloque sur
les rafales envoyées par le Mac : les outils envoient octet par octet, et après un flash ou un reset par le
débogueur il faut débrancher et rebrancher l'USB.

## Compiler (macOS)

Prérequis : ARM GCC 10.3-2021.10, par défaut dans `../outils/`, sinon indiquez son dossier `bin` dans `ARM_TOOLCHAIN`.

```bash
./build.sh          # produit bin/Release/F7Discovery.elf.bin
./build.sh clean
```

`mac/genmake.py` génère `Makefile.mac` à partir du projet EmBitz `F7Discovery.ebp`.

## Crédits et licence

- EU1KY Antenna Analyzer V3 : https://github.com/EU1KY/eu1ky_aa_v3 (Yury Kuchura, EU1KY)
- Modifications DH1AKF et KD8CEC (Ian Lee, http://www.hamskey.com)
- Miroir de la version 1.0A : https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf
- Polices Roboto (Google), licence Apache 2.0
- LwIP 2.1.3 (Adam Dunkels et contributeurs), licence BSD (`Src/net/lwip/COPYING`)
- Correctifs SD, mémoire, BMP, captures et Touchstone repris du firmware EU1KY 1.04
- Mbed TLS 3.6 (Arm et contributeurs), licence Apache 2.0, pour les mises à jour HTTPS
- Modifications 1.0B–2.4.6 : TomZ

Licence : GNU GPL v3 (voir `LICENSE`). Certains fichiers d'origine portent aussi la licence WTFPL de leur auteur.
