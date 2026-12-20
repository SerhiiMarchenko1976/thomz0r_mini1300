# Antennaanalyser — mémoire du projet (à lire avant de relire le code)

Ce fichier évite de relire les ~60 000 lignes du firmware. On le met à jour à chaque session.
Dernière mise à jour : 2026-12-20 (2.4.6).

**2.4.6 · publication (2026-12-20, tag `v2.4.6`, binaire SHA-256 `7d5ef022…591b`)** : jeux de bandes Multi SWR
(`multiswr.c` : 8 jeux intégrés, 10 personnels dans `/aa/multi/SETnn.TXT`, fichier OSL et dernier contrôle par jeu), Find Freq.
refait (My range gardée dans `/aa/findfreq.txt`, Band set, All HF, Repeat, Show spectrum, Self-test, contrôle du côté image),
page Calibration > Frequency calibration (`SPECTR_FreqCalWnd`, règle `CFG_PARAM_SI5351_CORR` avec un signal connu) et rappel dans
Find Freq. tant que la correction vaut 0, correction Si5351 négative lue avec son signe, mise à jour automatique qui garde les aides
d'un firmware plus récent que la version publiée. Aides EN et FR à jour. Essais sur l'appareil le 20/12 : 446,16875 MHz lu
446,148 sans correction, 446,169 avec +1256 Hz (46,5 ppm). Flasheur web, manifeste et README à 2.4.6.

**2.4.5 · publication (2026-12-18, tag `v2.4.5`, binaire SHA-256 `2f20c5ec…06ef`)** : Sweep (Ref, largeur de bande
ROS < 2 / < 1,5 et Q, traits d'harmonique Si5351), étoiles Multi SWR, son Tune SWR Down / Up / Off, page Cable
(facteur de vélocité, stubs), Calibration > Identify, alertes de calibration (bande, HW, chauffe), contrôle de charge
HW avec la calibration en service, corrections Snapshot ; relecture : la page Cable ne met plus la longueur de câble à 0 sur la carte SD quand on enregistre le VF ou la fréquence. Branches boutons-sweep + nouvelles-mesures (essayées sur
l'appareil le 18/12). Flasheur web, manifeste et README à 2.4.5 ; l'appli n'a pas changé (API identique).

**2.4.4 · publication (2026-12-17, tag `v2.4.4`, binaire SHA-256 `9ce9a1ee…11fb`)** : Settings simplifié (tuiles
Configuration et Calibration, groupes Device et Information, Expert dans Calibration), HW Calibration avec une charge
50 Ω pour les cartes clones (croquis JP8, lecture de la charge), croquis USB Transfer, menu et logo en PNG (−154 Ko).
Branches settings-simple + hwcal-setup, essayées sur l'appareil le 17/12 ; binaire 2.4.4 flashé, relu identique,
menu principal 2.4.4 vu par la sonde (Ethernet débranché : pas d'essai réseau). Flasheur web et manifeste à 2.4.4.

**2.4.3 · publication (2026-12-16, tag `v2.4.3`, binaire SHA-256 `ebdfb121…2080`)** : corrections de la relecture
du code de la 2.4.2 (Tune SWR « No clear dip », S21 au-dessus de 100 MHz et « S21 calibration required », port série USB
qui repart, sauvegardes / restaurations OSL sûres, réglages SD bornés, tables OSL protégées, API nscans 1 à 15) et
nettoyage du code mort. Flasheur web : 2.4.3 à la place de la 2.4.2. Essai sur l'appareil OK (API, USB, S21, Tune SWR,
Info, profils OSL, sauvegarde).

**2.4.2 · publication (2026-12-16, tag `v2.4.2`, binaire SHA-256 `b24427fa…3cc1`)** : Tune SWR (raccourcir / rallonger),
curseur sur le ROS minimum, atténuateur S21 (touche Att), fichiers OSL nommés, Settings > Info, port série USB (USB FS),
/api/rf, Find Freq., correctifs (copies SD, 29 février, OSL en haut de bande). Appli (appli-ui fusionnée) : réseau ou USB,
déconnexion, vérification de version. Flasheur web réduit à 2.4.2, 1.05 et 1.0A, avec la liste des nouveautés depuis
1.0A / 1.05 dans la case 1.
**Appli Mac / PC : dépôt à part `github.com/thomz0r/mini1300-app`** (local : `Analyser_EU1KY/mini1300-app/`), fichiers à la racine
(`mini1300_app.py`, `usb_mini.py`, `app/`, tests, `docs/`). Elle n'est plus dans `tools/` de ce dépôt ;
`tools/test_rf_dsp.py` (routines C du diagnostic) reste ici.

**2.4.2 · Déconnexion et firmware · appli-ui (16 décembre 2026)**

- `/app/disconnect` bloque les requêtes vers l’appareil (409). Le navigateur mémorise la déconnexion.
- `/app/latest` consulte GitHub (cache 1 h). Comparaison numérique en réseau, lien seul en USB. Mise à jour manuelle.
- Tests locaux du relais et des versions réussis. Essai navigateur et appareil à faire.

**2.4.2 · Application Mac / PC · branche `appli-ui` (16 décembre 2026)**

- Les six onglets partagent le bouton d’aide, les bulles et la présentation des états. Une réponse 503 invite à revenir au menu principal.
- Mesure conserve en mémoire les 60 derniers points à la même fréquence. R, X et ROS ont chacun leur échelle. Changer d’onglet arrête les répétitions. Les réglages saisis restent en place pendant la lecture périodique des informations.
- Le relais existant suffit, aucun changement de protocole. Tests : `tools/test_rf_dsp.py` et `tools/test_rf.cjs` (aides, bulles, historique, 503) réussis ; essai réel sur l'appareil (balayage 20 m, 3 mesures à 14,2 MHz avec historique, écran en direct) réussi.

**2.4.2 (suite), branche `info-diag` (2026-12-16, partie de `profils-osl`) : Settings > Info.**
- `Src/analyzer/window/infownd.c` : 3 pages (firmware : version, date de compilation, commit `HGREV_STR` de
  `mac/gen_timestamp.sh`, « + » si Src modifié ; matériel : STM32 rev/flash/UID, carte RF saisie, quartz Si5351, bande,
  DS3231 ; carte SD : taille, libre, /aa, /HELP ; calibrations : HW + copies, OSL actif avec nom/date, kit, S21 ; état :
  Ethernet, heure, batterie, température CPU par ADC1 canaux 17/18 avec TS_CAL1/2 et VREFINT_CAL, i2c_recov, uptime).
- « Save to SD » → `/INFO1300.TXT` (texte). Carte RF : `/aa/rfboard.txt` (20 caractères ASCII), lue au démarrage
  (`INFO_LoadRfBoard` après `CFG_Init`), saisie dans Info > RF board (résumé à l'écran, aide `RFBOARD`).
- `/api/info` : + `build`, `commit`, `rfboard`, `xtal`. Aide : `INFO.TXT`, `RFBOARD.TXT` (EN, FR).
- Tune SWR (2.4.2) : toutes les 4 s, balayage ±10 % (41 points + 21 fins, lissage 3 points) ; résonance = ROS minimum,
  SHORTEN si en dessous de la fréquence visée, LENGTHEN au-dessus, « On frequency » sous 0,25 % (`TuneResonance`, panvswr2.c).
- Configuration : page « Screen and sound » en premier, Beep en tête (demande de Tom). Menu principal : tuiles de 88 px
  espacées de 5 px (genmenu.py COLS + guicontrol.h).
- Find Freq. : plage One Band / Spectrum et indications à l'écran (`DrawRange`, spectr.c), aide récrite.
- S21 : `CFG_PARAM_S21_ATTEN` (0–60 dB, Configuration > Tools and files) ajouté au gain, échelle décalée (arrondi 10 dB).
- Port série USB natif CDC sur la prise FS (CN13), 0483:5740 : `Src/USBD/usbd_cdcser.c`, pile USB id 1 = FS
  (usbd_conf.c), même protocole que UART / TCP 5025. Doc `docs/USB-SERIE.md`. Testé 2026-12-16 : AA-600, NanoVNA,
  scan 401 points en 6,9 s, survit à USB Transfer.
- `/api/rf?f=Hz&mode=off|on` (menu principal) : off = seule CLK1 (LO) active, bruit des voies I/V (RMS, pic FFT, niveau FI
  bins 105–109) ; on = Z brute (avant correction HW) et corrigée sur la même acquisition (`DSP_DiagnosticZ`,
  `GEN_TuneDiagnostic`). Testé 2026-12-16 : Z corrigée = /api/measure. Appli Mac (onglet RF) confiée à une autre session.
- Curseur du balayage sur le ROS minimum (`AutoCursor`, `MinSwrIndex` dans panvswr2.c, réglage `CFG_PARAM_AUTO_CURSOR`
  en fin de config, Configuration > Screen and sound, On par défaut) : après Scan, M1–M3 et chaque passe du mode Auto ;
  < > le gardent en mode Auto jusqu'au Scan suivant. Avant : le dessin (DrawVSWR/DrawS11) remettait le curseur au pixel
  le plus bas à chaque redessin, même après un changement de graphique.

**2.4-dev, branche `https-update` (2026-12-15) : mises à jour depuis GitHub.**
- Client HTTPS : Mbed TLS 3.6.8 (`Src/mbedtls`, config `mini1300_config.h`, TLS 1.2 client, ECDHE + AES-GCM/ChaCha20),
  TCP LwIP raw dans `Src/net/tlsio.c`, GET + redirections + chunked dans `Src/net/httpsget.c`. Zone mémoire de 640 Ko en
  SDRAM (`memory_buffer_alloc`), remise à zéro à chaque session. Aléa : RNG matériel. Heure : NTP (`NTP_UtcNow`), dates
  ignorées tant que NTP n'a pas répondu. Racines : `/UPDATE/ROOTS.PEM` (112 lus sur 113, P-521 non compilé), sinon 6
  racines intégrées (`roots_builtin.c`, `tools/gen_builtin_roots.py`).
- `Src/net/updater.c` : manifeste `device/manifest.txt` (format dans `docs/UPDATE.md`, généré par `tools/make_manifest.py`),
  écrit seulement sous /HELP, /MANUAL, /UPDATE ; SHA-256 vérifié avant remplacement ; nouveau ROOTS.PEM contrôlé hors
  session (≥ 20 certificats). Vérification automatique depuis le menu principal (`UPD_AutoPoll`, réglage
  `CFG_PARAM_UPD_AUTO`, 1 par défaut ; attend NTP ou 20 s ; toucher l'écran l'interrompt ; puis toutes les 24 h).
- Écran `updatewnd.c` (Settings > Update, grille Settings sur 5 lignes), pastille orange en haut à droite du menu
  principal (`MainBadge`, toucher ouvre l'écran). Testé sur le Mac (client compilé pour macOS contre GitHub, badssl).

**2.3 (2026-12-14, tag `v2.3`, binaire SHA-256 `51f5c40a…4b89`)** = 2.2-2 + nouvel aspect + aide intégrée.
- Style « maquette » sur tous les écrans (`UI_MAQUETTE` dans `uitheme.h`, 0 = aspect 2.2-2).
- Aide : pages texte sur la carte SD, `/HELP/<LANG>/<SUJET>.TXT` (UTF-8, format dans `docs/help/LISEZMOI.md`),
  paquets générés par `docs/help/build_help.py` (`dist/help-xx.zip`). Langue dans Settings > Help
  (`CFG_PARAM_HELP_LANG`, anglais par défaut). Touche « ? » dessinée avec Home / Back / Cancel
  (`HELP_SetTopic` à l'entrée de chaque écran) ; pas d'aide sur le menu principal ni sur Settings.
  Pour copier des fichiers sur la carte sans USB : `#define HELP_DEV_UPLOAD` en tête de `Src/net/httpd_mini.c`
  (GET `/api/sdput`, menu principal seulement), jamais dans un firmware publié.
- Barre du bas : `UI_HomeButton` (bleu, retour au menu principal), Back = un cran ; couleurs par famille de
  fonction (`UI_FamilyColor` : vert mesure, violet fréquence, sarcelle affichage, orange fichiers).
- Sweep : barre sur une ligne (boutons de 34 px), `WHEIGHT` 188, table des boutons copiée en RAM
  (`TEXTBOX_SetText` sur une table en flash n'est pas fiable avec le cache du M7).
- Single Freq. : barre de progression en double tampon, plus de remise à zéro sur grosse variation d'impédance.
- Tension batterie (bug d'origine) : Home d'Accu Settings enregistre MaxV / MinV ; rien d'affiché quand l'affichage est coupé.

**2.2-2 (2026-12-13, tag `v2.2-2`, binaire SHA-256 `5862c15b…833b`)** = 2.2-1 + corrections de la relecture :
contrôle de la valeur de la charge dans l'assistant OSL (écart > 20 % avec la calibration précédente), pas de Save HW
hors limites, contrôle après « Redo all » contre le fichier enregistré, NTP relancé 10 min après un échec et toutes les
24 h (case automatique), minuit de l'horloge interne. Sauvegardes avant flash : `sauvegarde/avant-2.2-2/` (flash 1 Mo,
A.osl, errcorr.osl). Réglage trouvé sur l'appareil : charge du kit OSL à 100 Ω (court 0, ouvert « open »).

**2.2-1 (2026-12-13, tag `v2.2-1`, binaire SHA-256 `f4909a84…e142`)** = 2.2 + déblocage I2C + Audio DSP réseau
+ assistant de calibration + heure par NTP (même numéro : personne d'autre n'avait flashé la première 2.2-1, `347881b8…d848`).
- `oslcal.c` réécrit : assistant OSL en 5 écrans (réglages du kit, court-circuit, ouvert, charge, vérification), boutons
  maison (`cal_btn`, `MAXBTN` 10), barre de progression avec Stop (`OSL_StopRequest`, `NET_Poll` toutes les 16 mesures).
  Contrôle d'un étalon : les mesures brutes sont très déformées (un court-circuit brut lit ≈ +1,6) ; on les corrige avec
  la calibration précédente du fichier (`OSL_SnapshotForCheck`, copie en SDRAM), puis |G| moyen 0,5–30 MHz < 0,6 → charge,
  sinon signe de Re(G) 0,1–1 MHz → court-circuit / ouvert. Rien n'est écrit avant « Save » (`OSL_CalculateNoStore`,
  `OSL_SaveCalculated`) ; Cancel recharge le fichier. La vérification finale coupe l'extension de câble.
- Calibration matérielle : `OSL_ScanErrCorrNoStore` puis `OSL_StoreErrCorr` (copie `errprev.osl` à chaque fois,
  `errfact.osl` une seule fois), `OSL_RestorePrevErrCorr` échange les deux. Les vraies valeurs vont de −57 à +4 dB.
- `/api/cal` et `/api/oslfile?n=0..18&off=` (A..P, errcorr, prev, factory ; blocs de 32 Ko), lecture seule, menu principal.
- NTP : `Src/net/ntpclient.c` (ajouté au .ebp), LWIP_DNS activé, pool.ntp.org puis la passerelle. Heure locale =
  `CFG_PARAM_UTC_OFS` (minutes, pas de 15, défaut 0) + `CFG_PARAM_DST_RULE` (0 aucune, 1 Europe, 2 Amérique du Nord,
  défaut 0), réglés dans Date/Time (Tom : UTC+1, Europe). Vérifié contre la base des fuseaux du Mac (Paris, Londres,
  Helsinki, New York, Los Angeles, Inde, Népal, Brisbane, 2010–2080). Réglage `CFG_PARAM_NTP_AUTO` (en fin de config,
  1 par défaut). L'heure est appliquée dans la boucle du menu principal ou l'écran Date/Time (`NTP_ApplyIfReady`), jamais
  depuis un rappel LwIP.
- Calibration de Tom refaite le 2026-12-13 avec l'assistant (fichier A). Vue par l'ancienne calibration, sa charge lit
  ≈ 25 Ω : une des deux calibrations utilisait une charge différente. Copies : `sauvegarde/avant-2.2-1-calib/sd_osl/`
  (avant) et `sauvegarde/apres-calib-tom/`.
- `stm32746g_discovery.c` : `I2Cx_BusRecover` (broches en drain ouvert, ≤ 9 coups d'horloge tant que SDA est bas,
  STOP, reset du périphérique, `I2Cx_Init`) appelé par `I2Cx_Read/WriteMultiple` si l'échec ressemble à un bus bloqué
  (HAL_TIMEOUT/BUSY ou erreur TIMEOUT/BERR/ARLO, pas sur un simple NACK), puis une seconde tentative. Compteur
  `BSP_I2C_GetRecoveries()` → `i2c_recov` dans `/api/info`. Testé en forçant un déblocage toutes les 4 écritures du
  Si5351 : 101 déblocages pendant un balayage, mesures identiques (médiane 0,02 Ω).
- `netaudio.c` : `NETAUDIO_DspBegin/End/Start/Feed`. Écran Audio DSP ouvert → `/api/audio?on=1` immédiat
  (`"dsp":true`), la sortie filtrée (voie gauche, 16 kHz) part dans les paquets UDP 5026 habituels ; audio du
  client ignoré ; arrêt par on=0, sortie de l'écran ou 10 s sans paquet. `audiodsp.c` appelle `NET_Poll()` une fois
  par cycle (16 ms). Testé : 16 kHz reçus, mode audio réseau du menu toujours bon.
- Écran FFT : déjà accessible par Réglages → DSP (la note « aucun menu ne l'appelle » était fausse).
- Vérification de mise à jour depuis l'appareil : abandonnée (GitHub n'est qu'en HTTPS, pas de TLS dans le firmware).
  Sauvegarde flash avant la 2.2-1 : `sauvegarde/avant-2.2-1/`.

**2.2 (2026-12-13, tag `v2.2`, binaire SHA-256 `076dd5ec…bcb0`)** = 2.1 + longueur/Z0 de câble + deux petits correctifs.
- Single Freq. (`MeasurementModeDraw`) : « Line: x deg » = arg(Γ)/(−2) ramené dans 0–180°, si |Γ| > 0,9 (EU1KY e7af73e).
  Ligne effacée jusqu'à x = 274 (avant : demi-écran).
- TDR, bouton « Line Z0 » (`TDR_LineZ0`, `Z0_Search`) : bout ouvert ; mesure à 200 kHz (1re ignorée) ; |Z| < R0/2 →
  « bout en court-circuit » ; X > 0 → pas une ligne ouverte ; |Γ| < 0,7 → trop de pertes ; puis pas de 2 % jusqu'au
  passage X − → + (quart d'onde), dichotomie à 1 kHz, Z0 = −X à f/2 ; longueur = Vf·c/(4f). Limite 150 MHz.
  D'après EU1KY ca3bc38 (son affinage final avait un pas de 10 kHz au lieu de 1 kHz). Vérifié par simulation
  (0,5 à 100 m, 50 et 75 Ω) ; cas « court-circuit » vérifié sur l'appareil. Sauvegarde : `sauvegarde/avant-2.2-z0/`.
- Le 2026-12-13, le câble branché sur l'appareil de Tom est en court-circuit au bout : ≈ 7,6–7,8 m avec Vf 0,83
  (TDR 7,78 m, écart des résonances 16,5 MHz), ≈ 6,0–6,2 m si Vf 0,66.
- `wm8994.c` : registres 0x29/0x2A à 0x0020 (boucle sortie → entrée coupée, commit 0642a3e d'eu1ky_aa_v3).
  Mesures 2.1 / 2.2 comparées à chaud sur la même charge : identiques au bruit près.
- `keyboard.c` : retour arrière = `pos = CurPos` (RA4ASN) ; taper après la fin allonge `lenTxt` et termine
  `txtbuf` ; `txtbuf[maxlen]` terminé à l'ouverture. Testé à l'écran (capture, noms de fichiers).
- Revue des autres sources (2026-12-13) : branches d'eu1ky_aa_v3 (rien de neuf hors DH1AKF ancien et R3YAP
  2017), eu1ky_aa_v3_h745 (reprise I2C, bande 160 m, curseur DrawRX : code trop différent), forks AKF (seul
  RA4ASN en avance : GT911, Si5351 sur I2C3, démarrage rapide, touche espace), branches maker99 (CI, Audio DSP
  déjà présent). Sauvegarde flash avant la 2.2 : `sauvegarde/avant-2.2/flash_avant_2.2.bin`.

**2.1 (2026-12-13, tag `v2.1`, binaire SHA-256 `4531439d…afc5`)** = 2.0 + double tampon LTDC + correctifs EU1KY 1.05.
- **Double tampon** : `LCD_BeginFrame()` copie (DMA2D, `BSP_LCD_CopyLayer`) la couche visible dans la cachée et
  dessine dedans ; `LCD_EndFrame()` bascule au retour vertical (`LCD_ShowActiveLayerOnly`). Imbricable. Couche
  visible = la plus haute activée (`LCD_GetVisibleLayer`). `LCD_BeginFrame` attend la fin du rechargement LTDC
  (SRCR.VBR) avant de toucher l'autre couche. Hors image : couche active = couche visible.
  Utilisé dans : panoramique (RedrawWindow, curseur, Tune SWR, Multi SWR), Single Freq., S21 (RedrawWindow, curseur),
  L/C (`DrawMeasureLC`), fréquencemètre (`FX_ShowResult`), TDR. Ne jamais attendre un toucher entre Begin et End.
  `CRASH` écrit dans la couche visible.
- **SDRAM** (8 Mo, 4 bancs de 2 Mo) : couche 0 à 0xC0000000 (banc 0), couche 1 à **0xC0200000** (banc 1), comme
  l'EU1KY d'origine. Reste du banc 0 : garde 128 Ko + pile `LCD_Push` (`.sdram_b0`) ; reste du banc 1 : garde +
  image de `/api/screen` (`.sdram_b1`) ; `.user_sdram` et tas SDRH dans les bancs 2–3 (0xC0400000).
- Correctifs EU1KY 1.05 (master d'EU1KY/Analyzer_EU1KY_CEC_AKF, commit f3086c1, seule branche) : `xp` au lieu de `im`
  dans `MeasurementModeDraw`, chaînes de 10 → 16 (recandplay, screenshot). En plus : tampon AUTO SPEED (S21),
  fréquence du curseur du panoramique affichée en MHz (était en kHz sans unité), libellé de bouton trop large
  dessiné en petite police au lieu de disparaître (« Ham Bands »).
- Testé sur l'appareil le 2026-12-13 (pilotage par `/api/touch` + captures `/api/screen`) : tous les écrans de mesure,
  bascule des couches vérifiée (LTDC L1CR/L2CR alternent en mode Auto), API, port 5025.
- Dépôt de travail propre : `Analyser_EU1KY/v21/m13` (clone de GitHub après le nettoyage de l'historique) ;
  `firmware-mini1300/` garde l'ancien historique, ne plus pousser depuis lui. Sauvegarde flash avant la 2.1 :
  `sauvegarde/avant-2.1/flash_avant_2.1.bin`.


**2.0 finale (2026-12-12, tag `v2.0`, binaire SHA-256 `3607d6df…15f0`)** = 2.0 + correctifs EU1KY 1.04 (SD DMA,
allocations des écrans dans le tas SDRAM `SDRH_*` avec CRASHF si plein, analyse BMP d'origine, captures effacées
avec `BackGrColor`, Touchstone `Z RI R 50`) + audio et PTT réseau (ex-2.1, `Src/net/netaudio.c`) + relecture :
moitié de tampon audio réellement prête, délai d'écriture du port 5025, WebSocket de l'appli limité à sa page
(Origin), texte client de l'écran audio. En-tête du menu « EU1KY · DH1AKF · KD8CEC · TomZ », textes écran en
anglais (« LAN: no cable »). Flasheur web : `docs/flasher/` (GitHub Pages, WebStlink de Devan Lai, MIT ; puce
reconnue comme STM32FS comme les F4). `FFTWND_Proc` (fftwnd.c) : Réglages → DSP.
Audio DSP : réseau actif depuis la 2.2-1 (NET_Poll par cycle, son envoyé à la demande).

## 1. Matériel et état actuel

- **Appareil** : Mini1300 du commerce (0,1–1300 MHz), carte STM32F746G-Discovery (écran tactile 480×272,
  codec WM8994, micro-SD, ST-Link V2-1 intégré). Générateur **Si5351 uniquement** (`gen.c` force le Si5351 ;
  le code ADF4350/4351/Si5338 est mort). RTC DS3231 si présente.
- **Firmware installé** : **2.0** mise à jour sur place le 2026-12-11 (binaire `mini1300-2.0.bin` de la release, SHA-256 `e8a883da…c012`, tag `v2.0` déplacé). Contenu ajouté depuis la première 2.0 : zone de garde 128 Ko après les couches LCD + primitives LCD/BSP bornées (les rectangles vides donnaient une taille négative → remplissage DMA2D géant qui écrasait les descripteurs Ethernet : HardFault dans `low_level_input`, BFAR = une couleur), thème A sur Settings et sous-écrans, Quartz, TDR, RF Gen, Snapshots (`Src/analyzer/lcd/uitheme.c`), manuels FR/EN dans `docs/manual/` (HTML → PDF par Chrome headless), corrections de la revue de code ci-dessous. Audio DSP : réseau muet jusqu’à la 2.2 (corrigé en 2.2-1). Wiki GitHub : Home, Le-Mini1300-et-moi, The-Mini1300-and-me. Adresse par DHCP, nom `mini1300.local`.
  DH1AKF & KD8CEC ver 1.0A », compilé le 2019-06-08 (`main` = branche `version1.0A` de maker99, commit `7732d6d`). La date 2021-08-27 sur l'écran est l'horloge.
- **Mac** : le ST-Link apparaît comme `/dev/cu.usbmodem*` (VID 0483, PID 374B) + un disque `DIS_F746NG`
  (DETAILS.TXT/mbed.htm du ST-Link, **pas** la carte SD). Puce non protégée (RDP 0xAA).
- **Piège ST-Link (firmware 0221 de 2016) + macOS** : le VCP cesse de transmettre Mac → carte (la carte → Mac
  marche toujours) après des rafales d'octets, et aussi après un reset par pyocd. Seul remède : débrancher/rebrancher
  l'USB. Parade : envoyer **octet par octet avec ~2 ms de pause** (fait dans `eu1ky.py` et `nanovna_pont.py`).
  Le VCP renvoie aussi les réponses en paquets de 32 octets : une lecture avec court délai peut couper une ligne.
  Diagnostic : `pyocd cmd -t stm32f746nghx -c "write32 0x40011028 0x41"` doit faire arriver « A » sur le Mac.

## 2. Dossiers (racine `Analyser_EU1KY/`)

| Chemin | Contenu |
|---|---|
| `firmware-mini1300/` | ce dépôt git. `origin` = https://github.com/thomz0r/mini1300-firmware (**public**, depuis le 2026-12-11) : branche locale `fix/revue-2026-12` → `main`, `main` locale → `original-1.0A`, `upstream-fixes`, tags v1.0B–v1.0F. `upstream` = maker99 (push désactivé). PR des corrections génériques : https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf/pull/4 (depuis le fork thomz0r, branche `fixes-1.0A`) |
| `sauvegarde/flash_origine_F746.bin` | dump flash interne 1 Mo d'origine, SHA-256 `fc25a122…3ed1ab` |
| `sauvegarde/option_bytes.bin`, `otp.bin` | option bytes et OTP |
| `sauvegarde/sources_origine/` | bundle git maker99 (13 branches), tar.gz 1.0A, bundle EU1KY original (shallow) |
| `outils/gcc-arm-none-eabi-10.3-2021.10/` | compilateur ARM (le 13.3 x86_64 exige libzstd Homebrew → échoue) |
| `.venv/` | Python avec pyocd (lecture/écriture flash via ST-Link) |
| `eu1ky.py` | outil de mesure : balayage, ROS, résonance, correction de longueur, réseau L, CSV/PNG |
| `nanovna_pont.py` | pont TCP 127.0.0.1:5025 ↔ série pour NanoVNA-Saver (envoi espacé, lignes entières) |
| `firmwares/` | binaires livrés : `mini1300-1.0B.bin` (`414505fb…32cff`), `mini1300-1.0C.bin` (`779a7473…53574`), `mini1300-1.0D.bin` (`f33213a9…b79fa`), `mini1300-1.0E.bin` (`9d451347…d12d7`), `mini1300-1.0F.bin` (`48b376dd…c0d51`), `mini1300-1.0G.bin` (`df8fe343…ecc38`), `mini1300-2.0.bin` (`5dd6a484…6a44d`) |
| `x50_2m.csv`, `x50_70cm.csv` | mesures Diamond X50 sans calibration OSL |

## 3. Commandes utiles

```bash
./build.sh                       # → bin/Release/F7Discovery.elf.bin (~573 Ko ; l'original EmBitz faisait ~616 Ko)
./build.sh clean
# Sauvegarde flash (lecture seule) :
../.venv/bin/pyocd cmd -t cortex_m -O connect_mode=attach -c "savemem 0x08000000 0x100000 dump.bin"
# Flash (SEULEMENT avec l'accord explicite de Tom) :
../.venv/bin/pyocd flash -t stm32f746nghx --base-address 0x08000000 bin/Release/F7Discovery.elf.bin
#   (pack Keil.STM32F7xx_DFP installé). NE PLUS copier sur DIS_F746NG : la 1.0C y a été écrite incomplète
#   (derniers ~2 Ko à 0xFF). Toujours relire : pyocd cmd -t stm32f746nghx -c "savemem 0x08000000 <taille> r.bin" + cmp.
#   Après le reset pyocd, rebrancher l'USB (VCP bloqué, cf. §1).
python3 ../eu1ky.py --debut 140 --fin 150 --points 51 --cible 145 --csv m.csv
```

## 4. Carte du code (`Src/`)

Code applicatif = `Src/analyzer/` (le reste : HAL ST, BSP Discovery, CMSIS-DSP, FatFs, USB MSC = à ne pas relire).

- `main.c` : init (MPU, cache, horloge, LCD, ADC3, SPI2, touch, PTT, SD, `CFG_Init`, `GEN_Init`, `DSP_Init`,
  `AAUART_Init`, RTC) puis `MainWnd()` qui ne revient jamais.
- **config/** `config.c` (963 l.) : table des paramètres `CFG_PARAM_*`, lecture/écriture sur SD (`CFG_Flush`).
  Défauts : BAND_FMIN 100 kHz, BAND_FMAX 600 MHz (MAX_BAND_FREQ 1450 MHz), SI5351_MAX_FREQ 200 MHz.
  Les floats (pont Rm/Radd/Rload) sont stockés en `uint32_t` et relus par cast de pointeur.
- **gen/** `gen.c` : `GEN_SetMeasurementFreq(f)` → F0 = f, LO = f − IF ; au-dessus de SI5351_MAX_FREQ :
  F0/LO divisés par 3 (harmonique 3), au-dessus de 3×MAX : par 5. `si5351.c` = pilote I2C. `si5351_hs.c` = CLK2.
- **dsp/** `dsp.c` (745 l.) : cœur de la mesure.
  - Constantes (`dsp.h`) : NSAMPLES 512, FSAMPLE 48 kHz, FFTBIN 107 → **IF = 10 031 Hz**, NDUMMY 32, MAXNMEAS 20.
  - `DSP_Measure(f, errCorr, osl, n)` : fixe f, n× [`DSP_Sample` (SAI bloquant, 2 voies) → `DSP_FFT` voie I et V
    (fenêtre Blackman, rfft, magnitude sur ±2 bins, phase du bin 107)], filtre les aberrations
    (`DSP_FilterArray`, ±0,75 σ, 3 reprises), corrige le matériel (`OSL_CorrectErr`), calcule Z (`DSP_CalcR/X`),
    puis l'OSL (`OSL_CorrectZ`). Résultat : `DSP_MeasuredZ()`.
  - Variantes quasi copiées : `DSP_Measure2`, `DSP_Measure_DET`, `DSP_MeasureTrack`, `DSP_MeasureLC`.
  - `audioirq.c` : callbacks DMA audio (`Audio_Play_Status`, utilisé par recandplay/audiodsp).
- **osl/** `oslfile.c` (1097 l.) : calibrations sur SD (`/aa/osl/…`).
  - `errcorr.osl` : correction matérielle (mag0, phase0) par point ; pas de 100 kHz jusqu'à 150 MHz, puis 300 kHz.
    `GetIndexForFreq` / `OSL_GetCalFreqByIdx`, interpolation linéaire dans `OSL_CorrectErr` (l. 207).
  - OSL utilisateur (Short/Load/Open) : `OSL_ScanShort/Load/Open`, règle de Cramer, `OSL_CorrectZ` (l. 628).
  - `txcorr.osl` (S21) et LC partagent un tampon `WORK_BUFF` (sélection par `WorkBuffMode` 2/3).
  - `match.c` : calcul de réseau d'adaptation (`MATCH_Calc`).
- **uartcomm/** : `aauart.c` (UART du ST-Link, RX par IRQ dans une FIFO 128 o, TX asynchrone par IRQ TC),
  `aa600emul.c` (protocole RigExpert, voir §5), `minivnaemul.c` (protocole miniVNA, autre mode), `fifo.c`.
- **window/** (une fenêtre = une fonction `*_Proc`/`*Window` bloquante, boucle tactile) :
  `mainwnd.c` (menu, appelle `PROTOCOL_Handler()` l. 590), `panvswr2.c` (3160 l., balayage panoramique/ROS/Smith),
  `measurement.c` (mesure 1 fréquence), `oslcal.c` (assistant OSL), `tdr.c`, `measurelcr.c` (L/C), `trackspectr.c`
  (S21/générateur suivi), `spectr.c` (fréquencemètre par FFT), `generator.c`, `weaksignal.c` (WSPR/FT8/JT65,
  via `digital/JTEncode.c`), `audiodsp.c` (filtres audio biquad, config `/aa/audiodsp.bin`),
  `recandplay.c` (Voice Keyer : enregistre/lit `/aa/recplay/x%d.pcm`, PTT par `gpio/gpio_control.c`),
  `fftwnd.c`, `screenshot.c` (BMP/PNG sur SD), `keyboard.c`, `num_keypad.c`, `panfreq.c`, `rtc2.c`.
- **lcd/** : pilote LCD, polices (fichiers énormes de données : bdigits, consbig, fran, franbig, menufont), lodepng, libnsbmp.

## 5. Protocole série (pour `eu1ky.py`)

- 38400 bauds, fin de commande `\r` (ou `\n`). Insensible à la casse. **Actif seulement sur l'écran du menu principal.**
- `ver` → `AA-600 401` · `on`/`off` · `am`/`ph`/`de` (ignorés, OK) · `fq<Hz>` centre · `sw<Hz>` span ·
  `frx<n>` → n+1 lignes `MHz,R,X` puis `OK`. Erreur → `ERROR`.
- Pièges (firmware d'origine ; corrigés sur `fix/revue-2026-12`) : `\r\n` donne une commande vide → `ERROR` en plus ; `frx` mesure avec `MEAS_NSCANS` (lent) ;
  hors bande, `DSP_Measure` renvoie 50+j0 sans mesurer ; si span/2 > centre, le balayage part de 10 Hz.

### Shell NanoVNA (1.0C) et NanoVNA-Saver

- Dans `aa600emul.c` (`NV_Handle`, appelé avant les commandes AA-600) : `info` (« NanoVNA-H compatible »), `version`
  (`1.2.0-Mini1300-1.0C`), `help`, `sweep [start stop pts]`, `scan start stop pts [mask]` (bit0 fréq, bit1 S11,
  bit2 S21 = 0), `frequencies`, `data 0|1`, `bandwidth [10|33|100|333|1000]` (→ nombre de scans DSP),
  `pause`/`resume`, `cable [cm]`. Réponses en `\r\n` + invite `ch> `. Max 401 points (tableau en SDRAM).
  Une commande AA-600 remet le mode AA-600 (ligne vide → ERROR).
- NanoVNA-Saver ne détecte que l'USB 0483:5740 → lancer `python3 ../nanovna_pont.py`, puis dans Saver cocher TCP,
  `127.0.0.1:5025`. Mesuré : 101 points en 2,2 s, 401 points (0,1→30 MHz) en 7,2 s.
- **Extension de port** : paramètre `CABLE_LEN` (menu config, 0–3000 cm ; commande `cable N`), Vf = `TDR_VF`
  (83 % sur l'appareil de Tom). Γ tourné de +4πfL/(Vf·c) dans `OSL_CorrectZ` après l'OSL. Vérifié : 100 cm à 14 MHz
  → +40,50° mesuré pour 40,51° attendu.

### Interface 1.0D (rafraîchissement « niveau 1 », pas de LVGL)

- **Polices lissées** : `mac/genfonts.py` (Pillow, `/usr/bin/python3`) génère `Src/analyzer/lcd/aafonts.c` depuis
  `mac/fonts/Roboto-*.ttf` (Apache 2.0). 4 bits/pixel, ASCII 32–126 seulement (le code n'utilise que l'ASCII).
  Remplace FONT_FRAN (16 px), FONT_FRANBIG (32 px), FONT_BDIGITS (45 px) en gardant la hauteur de cellule et
  à peu près la largeur des textes (taille choisie pour ne pas dépasser +5 % de l'ancienne largeur).
  FONT_CONSBIG et FONT_MENUS ne sont utilisées nulle part ; FONT_SDIGITS (5 px) inchangée.
  Rendu : `FONT_Write_AA` dans `font.c` ; fond 0 = transparent → mélange avec le pixel lu à l'écran.
- **Menu principal** : image `bitmaps/mainimg.h` régénérée par `mac/menu/genmenu.py` (BMP 8 bits) ; icônes reprises
  de `mac/menu/menu_1.0C.png` et recolorées ; tuiles sur les zones tactiles de `guicontrol.h`.
  Barre d'état : couleur `STATUS_BG` dans `mainwnd.c` = `STATUS_BG` de genmenu.py (à garder identiques).
- **Boutons** : tout TEXTBOX texte avec `border` est dessiné en bouton arrondi (`TB_DrawButton`, `textbox.c`),
  couleurs primaires adoucies (`TB_Soften`). `LCD_FillRoundRect` / `LCD_RoundRect` (coins lissés) dans `LCD.c`.
- **Capture d'écran sans toucher l'appareil** : `pyocd cmd -t stm32f746nghx -O connect_mode=attach -c "savemem
  0xC0000000 1044480 fb.bin"` = 2 calques ARGB8888 480×272 (2.0 ; depuis la 2.1 les couches sont à 0xC0000000 et 0xC0200000, lire LTDC L1CR/L2CR pour savoir laquelle est affichée).

### Interface 1.0E (« cyberpunk clean », demandé par Tom : néon mais épuré)

- `mac/menu/style.py` : palette (fond nuit, grille discrète, cyan néon, touches magenta), tuiles à coins coupés
  (haut-gauche / bas-droit), **icônes vectorielles** (dictionnaire `ICONES`, boîte 40×28 unités, calque trait cyan +
  calque accent magenta). Utilisé par `genmenu.py` (menu principal, libellés en majuscules espacées) et
  `genboutons.py` (régénère tout `bitmaps/imgbuttons.h` : HOME, zoom ±, SCAN, FREQ, SNAP, boutons vides ; mêmes
  dimensions et palette 256 couleurs → mêmes tailles de fichier, textbox.c suppose 3430 o pour les 83×28).
- Boutons texte (`TB_DrawButton`) : même style, coins coupés + arêtes cyan (`BTN_CUT`, `BTN_EDGE`, `BTN_BORDER`).
- `STATUS_BG` = (10, 15, 24) des deux côtés.
- **Écran de démarrage** : image de Tom (`mac/logo/logo_TomZ_source.png`) → `mac/logo/genlogo.py` → `bitmaps/logo.h`
  (480×272, 8 bits tramé, rogné en haut/bas). `main.c` l'affiche en plein écran pendant ~2 s et **n'utilise plus
  logo.bmp/logo.png de la carte SD** (`ShowLogo()` n'est plus appelée).
- Limite connue : en mode jour (`CFG_PARAM_Daylight`), certains écrans écrivent leur texte en noir sur les
  boutons-images vides, désormais sombres → peu lisible ; à corriger si Tom utilise ce mode.

### Interface 1.0F : thème A (choisi par Tom parmi 4 maquettes A–D ; il n'aimait pas le néon de la 1.0E)

- Tuiles pleines arrondies, **une couleur vive par fonction** (`style.A_COULEURS`), icônes et textes blancs,
  fond sombre (18, 20, 26), en-tête/barre d'état `A_BARRE` = `STATUS_BG` (30, 33, 42).
- `genboutons.py` : HOME bleu, zoom sarcelle, Scan orange, Freq violet, Snap rose, boutons vides gris bleuté (55, 71, 79).
- Boutons texte (`TB_DrawButton`) : remplis et arrondis, noir → gris bleuté, primaires → couleurs « material ».
- Les autres maquettes (B : couleur par section, C : clair, D : vintage ambre/turquoise) se refont avec les mêmes
  outils si Tom change d'avis ; style 1.0E toujours dans l'historique git (tag v1.0E).

## 6. Revue de code (2026-12-11)

Compilation avec `-Wall -Wextra` : ~350 avertissements dans `analyzer/` (190 variables inutilisées,
53 formats printf, presque tous sans effet sur ARM 32 bits). Ce qui compte :

### Bugs réels (priorité haute)
1. **Débordement de tampon** `uartcomm/aauart.c:76` `DBG_Printf` : `tmpBuf[np]` avec np = longueur *voulue*
   par vsnprintf (peut être ≥ 256) ; et pas de `return`. → borner np.
2. **Lecture hors tableau** `osl/oslfile.c:219` et `:232` `OSL_CorrectErr` : lit `osl_errCorr[idx+1]` sur le
   dernier point (ex. FMAX = 1300 MHz, entre 1299,9 et 1300 MHz) ; la mag teste `>= FMAX` mais la phase `== FMAX`.
   Au point frontière 150 MHz, la fraction d'interpolation utilise le petit pas pour un intervalle de 300 kHz.
3. **`Audio_Play_Status` non volatile** `dsp/audioirq.c:23` (modifié en IRQ, attendu en boucle dans
   `recandplay.c`/`audiodsp.c`) : avec `-Os -flto`, risque de boucle infinie. → `volatile`.
4. **Fonction sans `return`** `window/spectr.c:421-467` `Delta()` : valeur indéfinie si aucun cas ne correspond
   (fréquencemètre). Idem `lcd/font.c:121` (sans conséquence, valeur non utilisée).
5. **Bornage impossible** `uartcomm/minivnaemul.c:250-255` : `adcphs/adcamp` non signés, `< 0` toujours faux
   → une valeur négative devient énorme et est bornée à 4095 au lieu de 0 (mode miniVNA).
6. **Désactivation d'IRQ inversée** `uartcomm/aauart.c:133` : `MODIFY_REG(CR1, 0, TCIE)` *active* TCIE au
   lieu de l'effacer (`CLEAR_BIT`). Fonctionne par chance car TC est effacé dans l'ICR.
7. **Phase moyennée sans gérer le repli ±π** `dsp/dsp.c` (`DSP_FilterArray` sur `phdif_buf`) et
   `OSL_CorrectErr` (interpolation de phase) : près de ±180°, la moyenne est fausse. À vérifier sur mesure.

### Bugs mineurs
- `window/fftwnd.c:264` `lasty_left` en `uint16_t` : les valeurs négatives tracent en bas au lieu d'en haut.
- `window/audiodsp.c:252` test `*DSP_OUT_VOL > 256` sur un `uint8_t` (toujours faux).
- `window/measurelcr.c:469` test `< 0` sur un paramètre non signé.
- `window/panvswr2.c:1606` `if (PanFreqWindow(...));` point-virgule parasite (annulation ignorée).
- `window/recandplay.c:868` `readSendCount;` sans effet (incrément oublié ?) ; le dernier bloc partiel du
  fichier n'est jamais joué.
- `window/num_keypad.c:232` `while(TOUCH_IsPressed()); Sleep(0);` : le `Sleep` est hors de la boucle.
- `window/trackspectr.c:1007` priorité `||`/`&&` ambiguë.
- `gen/adf4350.c:43` `*rfdiv_out--` décrémente le pointeur (code mort sur Mini1300).
- `Sys/syscalls.c:49` `(x & (1<<22)) == 1` toujours faux.
- `aa600emul.c:145/170/190` : `atoi` sans contrôle de fin, pas de borne haute pour `fq` ni pour `frx`.
- Cast de pointeur float↔uint32 (`config.c:423-427,692`, `dsp.c:116-121`) : violation d'aliasing → `memcpy`.

### Optimisations
- `dsp/dsp.c:89` : `arm_rfft_fast_init_f32` refait à chaque FFT (2 par échantillon) → une seule fois dans `DSP_Init`.
- `dsp/dsp.c:98` : `powf(cabsf(x)/k, 2)` → `(re²+im²)/k²` (évite sqrt et powf).
- Les 5 variantes de `DSP_Measure*` dupliquent la boucle d'acquisition → une fonction commune.
- `OSL_NUM_VALID_ENTRIES`/`MID_IDX` sont des macros qui appellent `CFG_GetParam` à chaque usage (boucles) → cache.
- `frx` : bloque toute l'UI ; on pourrait envoyer une ligne pendant l'acquisition suivante (TX déjà asynchrone).
- Compilation : avec GCC 10.3 le binaire fait ~573 Ko contre 616 Ko (EmBitz) ; `-Wall` propre = chantier séparé.

### État des corrections — branche `fix/revue-2026-12`, tag `v1.0B`

**Flashée le 2026-12-11** (copie sur le disque DIS_F746NG, relecture flash identique). Binaire :
`../firmwares/mini1300-1.0B.bin` (SHA-256 `414505fb…32cff`). Testé : démarrage OK, `VER` sans ERROR parasite
en CR+LF, `fq` hors bande → ERROR, balayage `frx` OK. À tester : Voice Keyer, fréquencemètre, calibrations.
Retour arrière : copier `../sauvegarde/flash_origine_F746.bin` sur DIS_F746NG.

Compile sans erreur (~574 Ko). `main` reste identique au firmware d'origine.

| Commit | Correction |
|---|---|
| UART | `DBG_Printf` borné + `return` ; `CLEAR_BIT` de TCIE (points 1 et 6) |
| OSL | `OSL_CorrectErr` réécrite : interpolation entre fréquences exactes idx/idx+1, plus de lecture hors tableau, repli de phase (point 2) |
| Audio | `Audio_Status` / `Audio_Play_Status` en `volatile` (point 3) |
| Fréquencemètre/police | `Delta()` renvoie 0 + `breaker=9` si aucun cas ; `FONT_Write_RightAlign` renvoie X (point 4) |
| miniVNA | bornage 0–4095 en float ; l'amplitude n'écrit plus la phase (point 5) |
| DSP phase | `DSP_FilterPhase` (déroulement autour de ±π) pour les 5 variantes de mesure (point 7) — testé sur PC |
| DSP retry | re-mesure limitée à 3 essais (avant : blocage infini si signal nul) |
| Mineures | fftwnd, audiodsp (vol > 100), measurelcr, panvswr2, recandplay, num_keypad, trackspectr, adf4350 |
| Aliasing | `memcpy` / `f2u()` `u2f()` dans config.c et dsp.c |
| Protocole | LF après CR ignoré (plus d'`ERROR` parasite), `fq` ≤ BAND_FMAX, `frx` ≤ 10000, `strtoul` |
| Optimisation | FFT initialisée une fois ; puissance sans `cabsf`/`powf` |

Laissé tel quel volontairement : `Sys/syscalls.c:49` (code SWO de debug, le bit testé est douteux, sans effet
en usage normal) ; factorisation des 5 `DSP_Measure*` (gros changement, à faire avec tests sur l'appareil) ;
nettoyage des ~300 avertissements cosmétiques.

**Avant de flasher cette branche** : sauvegarde déjà faite ; refaire la calibration matérielle et OSL ensuite
(la correction d'interpolation change légèrement les valeurs) ; vérifier balayage, Voice Keyer, fréquencemètre.

## 7. Mesures

- Diamond X50 (bibande 2 m/70 cm, à la masse en continu → quasi court-circuit en HF, normal).
  Sans calibration OSL : 2 m résonance ~146,3 MHz mais R ≈ 9 Ω, ROS 5,5–6 ; 70 cm meilleur ROS 1,83 à 440,6 MHz,
  ondulations de R tous les ~15 MHz (coax ?). **À refaire après calibration OSL au bout du coax.**

## 8. Idées en attente

- Balise audio : message vocal/CW enregistré envoyé en boucle avec PTT (base : `recandplay.c`, `gpio_control.c`).
- Interface type AIOC : USB OTG en carte son + PTT pour APRS/FT8 (USB actuel = MSC seulement, `Src/USBD/`).
- Nouvelles commandes série (lancer l'OSL, lire la config, balayage plus rapide) dans `aa600emul.c`.
- Interface : niveau 1 fait en 1.0D. Reste possible : icônes redessinées en vectoriel, écrans de mesure
  (couleurs des courbes, grilles). Image de démarrage : faite en 1.0E.

## 8bis. Réseau (2.0, ex-1.0G, 2026-12-11)

Choix de Tom : **pas de page web dans le firmware**, une API légère + une appli sur le Mac.

- **RAM** : `osl_data`, `osl_errCorr`, `WORK_BUFF` (oslfile.c) déplacés en SDRAM (`.user_sdram`, NOLOAD,
  mis à zéro par `OSL_InitBuffers()` juste après `LCD_Init()`). RAM interne : fin `.bss` 0x200287F4 avec le réseau.
- **Pile** : LwIP 2.1.3 (BSD) dans `Src/net/lwip/` (core, ipv4, ethernet, mDNS seulement), options `Src/net/lwipopts.h`
  (NO_SYS, API raw, sommes de contrôle par le MAC). `mac/genmake.py` n'ajoute que `Src/net/lwip/src/include` aux include.
- **Pilote** `Src/net/ethernetif.c` : HAL ETH ancienne API (V1.1.0), PHY LAN8742A adresse 0, RMII (PA1 PA2 PA7 PC1 PC4 PC5
  PG11 PG13 PG14 : pas de conflit sur le Mini1300). Négociation lancée sans bloquer, lien surveillé toutes les 250 ms.
  Descripteurs et tampons DMA en SDRAM (non cachée). MAC 02:4D:xx dérivée de l'UID. Multicast accepté (mDNS).
  **Piège corrigé** : toujours écrire `DMATPDR`/`DMARPDR` après émission/réception, sinon une trame part avec la
  suivante (ping à +500 ms).
- **Service** : `NET_Poll()` (netmain.c) appelé par `Sleep()` (qui boucle sur NET_Poll au lieu de HAL_Delay) et par la
  boucle du menu principal ; protégé contre la réentrance ; jamais depuis un rappel LwIP. Intervalle max mesuré ~35 ms.
- **Protocole série sur TCP 5025** (`tcpcons.c`) : `aa600emul.c` gère deux canaux (`PROTO_CHAN` UART et TCP), un client TCP
  à la fois. Traité, comme l'UART, seulement dans le menu principal. NanoVNA-Saver : mode TCP, IP, port 5025 (plus besoin du pont).
  Mesuré : `scan` 101 points en 1,75 s.
- **API JSON HTTP port 80** (`httpd_mini.c`) : `/api/info`, `/api/screen` (RLE RGB565 de la couche LTDC visible),
  `/api/touch?x=&y=&ms=` (toucher virtuel relâché au bout de `ms`, injecté dans `touch.c`), et en différé (exécuté par
  `HTTPD_Process()` dans la boucle du menu principal ; 503 sinon) `/api/sweep?f1=&f2=&n=` (≤ 801), `/api/measure?f=`,
  `/api/gen?f=`, `/api/config?cable=&nscans=`. `maxgap` dans /api/info = diagnostic d'interrogation.
  Mesuré : écran 68 Ko en 45 ms, 401 points en 7,9 s.
- **Barre d'état** : « LAN <adresse IP> » (ou « pas de cable », « DHCP... ») à la place du tampon de compilation.
- **Appli Mac** : `tools/mini1300_app.py` (Python 3 sans module, lancer avec `/usr/bin/python3` : le Python MacPorts
  bloque sur les noms .local) sert `tools/app/index.html` sur http://127.0.0.1:8130 et relaie `/api/*`.
  Onglets : Balayage (ROS, R/X/|Z|, Smith, pertes de retour, bandes radioamateur, CSV, .s1p), Mesure + générateur,
  Écran (écran du Mini1300 en direct, clic = appui tactile), Réglages (câble, moyennage).
- **Publication** : README.md (anglais) + README.fr.md, images dans `docs/img/` (adresse IP masquée sur les captures), release GitHub v2.0 avec le binaire.
- **À faire (2.1)** : audio et PTT par le réseau. Le codec WM8994 sert aussi au pont de mesure.

### Ancienne étude Ethernet (avant 1.0G)

- **État** : prise RJ45 + PHY LAN8742A de la Discovery, **inutilisés**. `HAL_ETH_MODULE_ENABLED` est commenté
  (`Src/Inc/stm32f7xx_hal_conf.h:66`), pas de LwIP ni de pilote PHY dans le dépôt.
- **Broches RMII** (PA1, PA2, PA7, PC1, PC4, PC5, PG11, PG13, PG14) : aucun conflit avec ce que le firmware utilise
  (ADC PA0, SPI2 PA15/PI1, PTT PB4, CW PI3, manipulateur PG6/PG7, fréquencemètre PI0, PI2). À vérifier sur la carte
  fille du Mini1300 (PA7 / PC4 / PC5).
- **Flash** : 574 Ko utilisés sur 1024 → ~450 Ko libres, assez pour LwIP + petit serveur HTTP (~60–100 Ko).
- **RAM interne : quasi pleine** (pile 32 Ko + .bss 283 Ko sur 320 Ko). Gros consommateurs : `osl_data` 140 Ko,
  `osl_errCorr` 46 Ko, `WORK_BUFF` 46 Ko. Il faudrait les déplacer en SDRAM (attribut section `.user_sdram`,
  ~7 Mo dispo) pour loger descripteurs DMA ETH + tampons LwIP (~40–60 Ko).
- **Architecture** : pas d'OS, chaque fenêtre est une boucle bloquante. LwIP en mode `NO_SYS` (API raw) devrait être
  servi régulièrement : point d'accroche naturel = `Sleep()` dans `main.c` (appelé ~240 fois) + la boucle de
  `MainWnd`. Pendant un balayage (`DSP_Measure`, SAI bloquant) le réseau serait servi entre deux points.
- **Fonctions possibles, par difficulté** :
  1. Protocole AA-600 sur TCP (même parseur que `aa600emul.c`, réponses vers un socket) : ~1 à 2 jours.
     Attention : le protocole n'est traité que dans le menu principal (`mainwnd.c:590`).
  2. Page web : HTTP minimal servant une page HTML/JS (en flash) + `/sweep?f1=&f2=&n=` en JSON : +1 à 2 jours.
  3. Audio + PTT réseau (balise, type AIOC) : le codec WM8994 sert aussi au pont de mesure (on ne peut pas mesurer et
     faire de l'audio en même temps) ; flux PCM UDP 8–16 kHz + commande PTT : le plus long (~1 semaine), latence à soigner.
- **Alternative sans toucher au firmware** : un ESP32 branché sur l'UART (ou un petit programme sur le Mac/Pi)
  qui fait passerelle série ↔ Wi-Fi/TCP et sert la page web. Beaucoup plus simple pour les points 1 et 2.

## 8ter. Idées à reprendre d'autres projets (étude 2026-12-11, rien de codé)

Licences vérifiées : NanoVNA (edy555) et NanoVNA-D (DiSlord) = GPL v3+ (en-têtes de main.c) ; UHSDR (ex-mcHF) =
GPL v3 ; AIOC (skuep) = MIT ; NanoVNA-Saver = GPL. Tout est compatible avec notre GPL v3 (le MIT s'intègre,
garder les mentions). Malahit = firmware fermé → idées d'ergonomie seulement.

| # | Idée | Source | Intérêt | Effort | Remarques |
|---|---|---|---|---|---|
| 1 | Commandes série compatibles NanoVNA (`info`, `version`, `frequencies`, `data 0`, `sweep`, `scan start stop points outmask`) en plus de l'AA-600 | NanoVNA-D `main.c` (cmd_scan l.1384, cmd_data l.753) | ★★★ : NanoVNA-Saver sur le Mac (Smith, TDR, Touchstone, calcul d'adaptation) sans écrire d'appli | 1–2 j | convertir Z → Γ = (Z−50)/(Z+50) ; s'insère dans `aa600emul.c` ; choix du protocole par config |
| 2 | Mode « type AIOC » : USB composite carte son + port série, PTT par DTR/RTS ou HID CM108 | AIOC (MIT) | ★★★ : APRS/FT8/balise depuis le Mac | ~1 sem. | USB actuel = MSC sur le port HS (`Src/USBD/`) ; RAM à libérer (cf. 8bis) ; codec partagé avec la mesure |
| 3 | DSP audio (réduction de bruit, notch auto, AGC) pour le menu Audio DSP | UHSDR | ★★ | 3–5 j | nos filtres sont des biquads simples (`audiodsp.c`) ; CMSIS-DSP déjà présent |
| 4 | Correction de délai électrique / extension de port (soustraire le coax) | NanoVNA-D | ★★ : mesurer l'antenne au bout du câble sans refaire l'OSL | 1 j | dans `OSL_CorrectZ` (rotation de Γ de −2βl) |
| 5 | Recherche de marqueurs (ROS mini, résonance X=0, bande passante ROS<2) à l'écran | NanoVNA-D | ★★ | 1–2 j | `panvswr2.c` (3160 l., à manipuler prudemment) |
| 6 | Fenêtrage / gating temporel pour le TDR | NanoVNA-D | ★ | 2 j | `tdr.c` existe déjà |
| 7 | Ergonomie : grands boutons, cascade (waterfall), réglage à l'encodeur | Malahit (idées) | ★ | variable | pas de code à reprendre |

Non transposable : la chaîne de mesure et la vitesse du NanoVNA (mélangeur et échantillonnage différents),
le CAT FT-817 d'UHSDR (pas de récepteur dans le Mini1300).
Ordre conseillé : 1 (gain immédiat avec NanoVNA-Saver) → 4 → 2. **1 et 4 faits en 1.0C.**

## 9. Règles

- Push : `git -c credential.helper= -c credential.helper='!/opt/local/bin/gh auth git-credential' push origin fix/revue-2026-12:main` (gh MacPorts, compte thomz0r).

- Ne jamais flasher sans accord explicite de Tom ; garder `sauvegarde/` intacte.
- Le dossier personnel du Mac est lui-même un dépôt git : ne jamais lancer git dans un dossier qui pourrait ne pas exister.
- Licence GPL v3 (le code KD8CEC porte aussi des en-têtes WTFPL).

## Revue de code de la 2.0 (2026-12-11) — corrigée, flashée et publiée le même jour (feu vert de Tom)

Lecture de `Src/net/*` (Ethernet, LwIP, TCP 5025, API HTTP), shell NanoVNA, intégration (Sleep → NET_Poll, touch virtuel), dessin, `tools/mini1300_app.py` et `tools/app/index.html`, sur `maint-2.0`. Les 7 points sont corrigés (commit `318cc6a`, tag `v2.0` = `50bf863`, binaire SHA-256 `e8a883da…c012`). Tests sur l'appareil : 18 requêtes abandonnées + un balayage abandonné en 3 cycles, API toujours vivante ; Sec-Fetch-Site cross-site → 403 (firmware et relais) ; HTTP/0.9 une ligne OK ; câble > 3000 → 400 ; nouveau client 5025 repart en mode AA-600. Le firmware attend maintenant la fin des en-têtes (ou une requête d'une seule ligne), REQ_MAX 1536. Le test a remis CABLE_LEN à 0.

1. **Élevée — créneaux HTTP perdus** (`httpd_mini.c`) : si un client abandonne une requête en file (ST_JOB) pendant qu'un autre travail tourne, `cb_recv`/`cb_err` la passent en ST_CLOSING, et plus rien ne la libère (HTTPD_Process ne traite que ST_JOB). Si c'est le travail en cours, `run_job` fait `slot_free` sans fermer le pcb : connexion jamais fermée, rappels LwIP qui pointent encore sur le créneau réutilisé. Après 4 fois, toute l'API (info, écran, mesures) refuse les connexions jusqu'au redémarrage. Cas réel : appli avec mesure en boucle + balayage long (délai du relais 15 s), rechargement de page. Correction : comparer au créneau en cours (pas `jobRunning` global), fermer le pcb s'il existe, libérer les ST_CLOSING dans HTTPD_Process/cb_poll.
2. **Moyenne — débordement de pile à chaque affichage de la batterie** (`mainwnd.c` DisplayVoltage) : `char text1[10]` reçoit `"%5.2fV %3.0f "` = 11 caractères + 0 ; `Voltage()` idem avec `"Error: %d "`. Présent depuis KD8CEC. Correction : tampon de 24 et snprintf.
3. **Moyenne — blocage à distance sans carte SD** : `/api/config` et la commande `cable` appellent `CFG_Flush`, qui fait `CRASHF` (« SYSTEM HALTED ») si le fichier ne s'ouvre pas.
4. **Faible — `line[80]` du shell NanoVNA** (`nv_scan`, `data`) : sprintf de deux `%.6f` sans borne ; une valeur aberrante (Γ énorme) déborde la pile. snprintf + bornage.
5. **Faible — port 5025** : un nouveau client hérite de l'état du précédent (mode NanoVNA, commande à moitié reçue). Réinitialiser `chanTcp` à l'acceptation.
6. **Faible — sécurité** : `Access-Control-Allow-Origin: *` côté firmware et relais local sans contrôle d'origine : une page web quelconque peut piloter générateur, réglages et écran tactile. Retirer l'en-tête CORS, vérifier Host/Origin dans le relais.
7. **Cosmétique** : réponse 400 « GET seulement » tronquée (longueur 13 au lieu de 14) ; commentaire « 2.0.1 » dans le script de lien ; câble accepté jusqu'à 100 000 cm par l'API et `cable` contre 3000 dans l'éditeur et le manuel.

Vérifié sans problème : descripteurs Ethernet en SDRAM non cachée, zone de garde, primitives de dessin bornées, tailles des tampons écran/réponses, réentrance de NET_Poll, aucune interruption n'appelle Sleep ni le réseau.

## 16 décembre 2026 — Appli, onglet RF Diagnostics

Nom facultatif avec date et heure automatiques. Cases par bande, 433,5 et 868 MHz par défaut.
Le champ libre complète les cases (point-virgule ou espace entre fréquences, décimales avec virgule ou point).
Stockage inchangé pour relire les séries 450/868. Voir [le guide RF](docs/RF-Diagnostics.md).
Test navigateur mis à jour, à lancer. Aucun essai sur appareil.

## 16 décembre 2026 — Connexion réseau ou USB (appli-ui)

- Même relais et même interface. Choix mémorisé, options --ip et --usb, routes locales
  /app/ports, /app/state et /app/connect. Voir docs/APPLI.md.
- USB FS 2.4.2, macOS et Linux. Détection par identité USB, échanges AA-600 sérialisés.
  Mesure avec sw0 et frx1 (deux réponses lues). Référence 50 Ω. Les autres onglets
  nécessitent le réseau. La commande on reprend la dernière fréquence du générateur.
- Tests sur pseudo-terminal et DSP réussis. Sur Mac, détection du Mini1300 confirmée.
  Ouverture série et accès réseau bloqués dans l’environnement de test.
  Reste à lancer le test navigateur étendu et à vérifier les échanges sur appareil et sous Linux.
- Branche info-diag consultée pour le protocole. Intégration en attente.

## 16 décembre 2026 — Correctifs locaux sur la base 2.4.2

- Tune SWR (M13) suspend le conseil si le minimum dépasse 8 ou si l’écart du ROS lissé sur la plage large est inférieur à 0,10. Au bord, le pourcentage suit la plage mesurée. Aides EN et FR mises à jour.
- S21 (M04 à M07, G02) conserve les fréquences de la bande, revient à BS400 si l’indice est invalide et limite le nombre de mesures. Les points sans gain valide sont ignorés.
- USB (M08 à M10) réinitialise les files lors des changements de session DTR. Après une seconde de saturation, la commande cesse d’émettre.
- Profils (G04, G05, M11, M12, m06, m08) utilisent TMPBAK avant publication et contrôlent les écritures. La restauration vérifie la lecture puis remplace tous les fichiers directement dans /aa/osl, sans toucher aux sous-dossiers. En cas d’échec partiel, rechargement et indication de la sauvegarde préalable. La lecture ne prouve pas qu’une ancienne sauvegarde contient tous les fichiers d’origine.
- Compilation ARM réussie, trois avertissements LTO des pilotes audio et caméra. Simulations locales réussies pour les seuils et limites Tune SWR, le gain S21, la saturation USB et les erreurs de lecture, de parcours et de fermeture des sauvegardes. Reste à tester sur appareil, avec une copie de la carte SD. Version inchangée, aucun flash.

### Correctifs, série 2 — 16 décembre 2026

- Bande configurée appliquée à l’API et aux corrections OSL. Indices et dimensions contrôlés au chargement SD. Moyennes communes à l’écran et à l’API (1, 3, 5, 7, 9, 11, 15).
- Profil incompatible selon fmin, fmax ou n dans X.inf utilisable comme emplacement à recalibrer. Compatibilité conservée sans X.inf. Minimum de ROS recherché sur les mesures brutes affichées. Erreurs SD signalées pour la carte RF et INFO1300.TXT.
- Compilation ARM et tests locaux DSP, indices OSL, moyennes, profils et écritures SD réussis. Trois avertissements LTO existants. Essais sur appareil à faire avec une copie de la SD. Version inchangée, aucun flash.

### S&eacute;rie 3 : nettoyage

- Revue D01 a D13. Retrait des fonctions sans appel, des anciens blocs en commentaire et du diagnostic Si5351 inactif. Le minimum de ROS reste calcule sur les mesures. Format SD et version inchanges.
- Compilation ARM OK, de 866 728 a 866 688 octets. Trois avertissements LTO connus. Tests DSP locaux OK. Aucun flash ni essai sur appareil.

## 17 décembre 2026 — Settings simplifié (branche settings-simple, flashé et essayé sur l'appareil le 17/12, commit 41d08a2)

Demande de Tom : moins de boutons dans Settings, l'étalonnage HW moins intimidant. Maquette validée
(`captures-maquette/settings/` hors dépôt).

- **Settings** : deux tuiles (Configuration ; Calibration avec le fichier OSL en service), groupe Device
  (Date/Time, Battery, Update), groupe Information (Info, USB Transfer, Help), Home et « Expert... ».
  Retirés : Snapshots (déjà sur le menu principal, même écran) et DSP (passé dans Expert).
- **Calibration** : OSL, |S21| Gain, Calibration files (ex-bouton « OSL files », trop étroit),
  Kit and cable (ex-page 3 de Configuration). HW Calibration et Oscillator Test sortent de cet écran.
- **Expert** (confirmation à l'entrée) : HW Calibration, Hardware values (les deux pages Expert de
  Configuration, sans seconde confirmation), Oscillator Test, IF spectrum (ex-DSP, aide FFT).
- **Configuration** : 3 pages au lieu de 6. `CFG_ParamWndSet(CFG_WND_MAIN | CFG_WND_CAL | CFG_WND_EXPERT)`
  ouvre un jeu de pages ; `CFG_ParamWnd()` = jeu principal.
- « Accu Settings » s'appelle maintenant « Battery » (bouton et titre).
- Aide : SETTINGS, CALIB, CONFIG, FFT, ACCU, INDEX mises à jour, nouvelle page EXPERT (EN et FR).
  Le manifeste `device/manifest.txt` sera régénéré à la publication.

## 17 décembre 2026 — Menu et logo en PNG (branche settings-simple, commit 8b13428, flashé et essayé le 17/12)

Analyse de taille : le .bin faisait 867 Ko sur 1 Mo de flash ; 30 % venaient des deux images plein écran
(BMP 8 bits bruts de 128 Ko chacun). Les options de compilation sont déjà au mieux (-Os, LTO, gc-sections, nano).

- `logo.h` et `mainimg.h` contiennent maintenant des PNG 8 bits à palette en un seul bloc IDAT
  (`mac/png8.py`, appelé par `genlogo.py` et `genmenu.py`) : logo 92 Ko, menu 14 Ko, pixels identiques
  (vérifié sur l'écran de l'appareil). Firmware : 867 556 → 713 848 octets (−154 Ko).
- `LCD_DrawPng()` / `LCD_PreparePng()` (LCD.c) : décodage avec lodepng en indices de palette, image gardée
  prête en ARGB dans `pngCache` (.sdram_b1, 510 Ko). La SDRAM n'est pas en cache : décodage logo 0,37 s,
  menu 0,17 s (fait pendant l'affichage du logo), retour au menu 45 ms (copie par mots).
- lodepng : un seul IDAT est décompressé en place (plus de copie en SDRAM) ; `BSP_LCD_CopyToActiveLayer`
  copie par mots (memcpy de newlib-nano copie octet par octet), ce qui accélère aussi LCD_Pop.
- Pistes restantes, notées pour plus tard (Tom) : accents de la grande police (~−20 Ko), mbedTLS
  (ChaCha20/Poly1305, Curve25519, SHA-1, SHA-224, RSA-PSS : ~−10 Ko), 3 appels en double (pow, log10, sin : ~−9 Ko).
  Passage des calculs de mesure en float : refusé par Tom.

## 18 décembre 2026 — Snap et bouton Identify (branche boutons-sweep, base v2.4.4, flashé le 18/12)

- Snap : `Date_Time_Stamp()` écrit date, heure et nom de fichier dans la barre du bas pour la capture ;
  les écrans redessinaient leurs boutons sans effacer cette bande (texte visible entre les boutons).
  Nouvelle `SCREENSHOT_ClearStamp()` appelée avant de redessiner : Sweep, Multi SWR, S21, L/C, Single Frequency
  (sur ces deux derniers les boutons n'étaient pas redessinés du tout). TDR était déjà correct.
- Calibration > Identify (`OSL_IdentifyWnd`, oslcal.c) : mesure en boucle à 3,6 / 7,1 / 14,1 MHz,
  verdict SHORT / OPEN / LOAD selon |Γ50| (< 0,6 : charge) et le signe de Re(Γ), « Not sure » si la phase
  est proche de ±90°. Longueur de câble mise à 0 pendant la lecture. Aide `IDENTIFY.TXT` (EN, FR).
- Pas encore essayé à l'écran (Ethernet injoignable au moment du flash). Version toujours 2.4.4 dans config.h.
- Home lent après Snap : `DrawSavedText()` attendait 2 s ; retiré.
- HW Calibration, contrôle de la charge au départ : la lecture brute du pont vaut 564 Ω (−564j, une capacité)
  avec une bonne charge sur la MINI1300-V11 ; le contrôle mesure maintenant avec la calibration en service
  (HW + OSL, câble à 0) et n'affiche plus de valeur (demande de Tom : un chiffre douteux inquiète).
- 18/12 : HW Calibration refaite à distance (charge 50 Ω de Tom), deux scans identiques à 0,01 dB / 0,1° :
  l'appareil est stable, les écarts venaient du contact / du changement de charge. Enregistrée. OSL à refaire.

## 18 décembre 2026 — nouvelles fonctions de mesure (branche nouvelles-mesures, sur boutons-sweep)

Demandé par Tom (« ok ajoute ça ») ; pas le thème plein soleil, la rotation ni le schéma RLC.
- Sweep (panvswr2.c) : bouton Ref (x 0, y 66, 24 × 28) qui copie `values` dans `refValues`, tracé gris sous la
  courbe, seulement sur la même plage (f1, span, centre) ; cadre bleu quand il est affiché. Le bloc du minimum
  (160 × 78) donne aussi la largeur à ROS < 2 et < 1,5 (interpolée, « > » si la courbe sort de l'écran) et
  Q = f0 (s − 1) / (BW √s), pris à ROS 2 sinon 1,5. Traits orange en haut et en bas du graphique à
  SI5351_MAX_FREQ et 3 × cette valeur (changement d'harmonique).
  La largeur est dans le bloc et pas sous le graphique : la ligne du curseur occupe déjà la place.
- Multi SWR : 1 à 5 étoiles sous le ROS (pire ROS des 21 points de la bande : ≤ 1,2 / 1,5 / 2 / 3), gardées
  par ligne et redessinées à chaque tour, remises à zéro au changement d'antenne ou de fréquence.
- Tune SWR : le bouton du son passe Sound Down (comme avant) → Sound Up (f = 1750 − f) → Sound Off.
- Single Frequency : barre du bas Freq / Snapshot / Cable. Page Cable (measurement.c, `MEAS_CableWnd`) :
  VF mesuré sur une longueur connue, bout ouvert (premier |Z| minimum entre VF 0,38 et 1,02, 80 points puis
  21 points d'affinage), Save VF écrit CFG_PARAM_TDR_VF ; longueurs 1/4 et 1/2 onde à la fréquence de mesure ;
  Check 1/4 / 1/2 cherche le creux à F (ou F/2) ± 40 % et dit combien couper. Longueur de câble mise à 0.
- Calibration : `OSL_CalWarning()` (oslcal.c) — fichier OSL d'une autre bande ou d'une autre calibration HW,
  ou appareil allumé depuis moins de 15 min (HAL_GetTick) ; ligne orange sous les tuiles et dans l'assistant
  OSL, étape « Warm up » en orange dans l'écran HW. Info : Uptime en orange pendant la chauffe.
- Aide EN/FR : SWEEP, MULTI, TUNE, SINGLE, CALIB, INFO, INDEX, nouvelle page CABLE. Manifeste non régénéré
  (à faire à la publication).
- Flashé et essayé le 18/12 (commit 04090b2) : tous les écrans vus par /api/screen. Retouches ensuite
  (425e097 : cadre Ref, couleurs Freq / Snapshot, texte du résultat Cable) : flashées le 18/12 avec l'accord de Tom, relues à l'identique.
- Captures pour le prochain manuel : `docs/manual/img-2.4.5/` (toutes les captures de la session dans
  `Analyser_EU1KY/nouvelles-mesures/captures/`, hors dépôt).
- Version toujours 2.4.4 dans config.h.

## Flasheur web : statistiques (2026-12-20)

Le compteur Abacus reste le seul affiché. `stat('download'|'flash', version)` envoie en plus chaque
téléchargement et chaque flash à `https://e-life.fr/mini1300/fw.php` : version, pays, IP (effacée après 1 an).
Un fichier .bin choisi par l'utilisateur est compté `custom`. Rien n'est affiché sur la page.
