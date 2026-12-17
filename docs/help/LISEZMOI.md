# Aide intégrée du Mini1300 (2.3)

Chaque écran a une touche « ? » dans la barre du bas, à droite de Home ou Back (pas sur le menu principal ni sur Settings), qui ouvre la page d'aide de cet écran. Les pages sont sur la carte microSD,
une langue par dossier :

```
/HELP/FR/LANG.TXT      nom de la langue affiché (première ligne), ex. « Français »
/HELP/FR/SINGLE.TXT    une page par écran (liste ci-dessous)
/HELP/FR/OSL.PNG       croquis ou photo, 476 x 190 pixels au plus
/HELP/EN/...
```

La langue se choisit dans **Settings > Help** : la liste montre les dossiers trouvés dans /HELP.
Le bouton du milieu, en bas de chaque page d'aide, passe aussi à la langue suivante.
Si une page manque dans la langue choisie, la page anglaise est affichée. Sans dossier /HELP,
un écran explique comment installer l'aide.

## Installer un paquet

Avec la 2.4, le plus simple : Settings > Update télécharge toutes les langues depuis GitHub (voir `docs/UPDATE.md`).
Sinon, à la main :

Décompresser `help-fr.zip` (ou `help-en.zip`…) à la racine de la carte : on obtient `/HELP/FR`.
Lecteur de carte, ou Settings > USB Transfer.

## Format d'une page (texte UTF-8)

| Ligne            | Effet                                                        |
|------------------|--------------------------------------------------------------|
| `# Titre`        | titre de la page (bandeau)                                   |
| `## Intertitre`  | intertitre en couleur                                        |
| `- texte`        | puce                                                         |
| `[img:NOM.PNG]`  | image du même dossier, centrée                               |
| `---`            | saut de page                                                 |
| ligne vide       | petit espace                                                 |
| autre            | paragraphe, coupé automatiquement à la largeur de l'écran    |

Les pages trop longues sont découpées automatiquement ; `<` et `>` tournent les pages.
Caractères : ceux du jeu Windows-1252 (accents français, allemands, espagnols…).
Noms de fichiers : format court 8.3, en majuscules (la carte est lue sans noms longs).

## Pages (un fichier par écran)

MAIN, SETTINGS, INDEX (sommaire, Settings > Help > Open help), SINGLE, SWEEP, MULTI, TUNE, S21, FINDFREQ,
QUARTZ, TDR, LCMETER, AUDIODSP, VOICE, RFGEN, WSPR, SNAPSHOT, ACCU, CONFIG, DATETIME, CALIB,
OSL, HWCAL, S21CAL, OSCTEST, EXPERT (Settings > Calibration > Expert...), FFT (Calibration > Expert > IF spectrum), PANFREQ (pavé de fréquence), UPDATE (Settings > Update), INFO (Settings > Info),
RFBOARD (Settings > Info > RF board : trouver la révision de la carte RF).

## Fabriquer les paquets

```
python3 docs/help/build_help.py
```

Redessine les croquis de chaque langue et crée `docs/help/dist/help-xx.zip`.
