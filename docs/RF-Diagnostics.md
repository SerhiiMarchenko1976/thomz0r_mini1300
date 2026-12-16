# RF Diagnostics du Mini1300

Firmware 2.4.2 et suivants. Lancer depuis la racine avec
`python3 tools/mini1300_app.py --ip ADRESSE_DU_MINI1300`.
Conserver ensemble le relais et le dossier `tools/app`. L'onglet nécessite le
firmware 2.4.2 ou plus récent. Le relais utilise le même port local 8130.

## Préparer une campagne

Le nom est facultatif. Sans saisie, le navigateur utilise la date et l’heure locales
du lancement, par exemple « Campagne 16/12 20:15 ».

Cocher une ou plusieurs fréquences. **Tout** et **Aucune** agissent uniquement sur les cases.
**Autres (MHz)** ajoute des valeurs de 0,1 à 1300 MHz dans la bande de l’appareil.
Séparer les valeurs par un point-virgule ou un espace ; décimales avec une virgule ou un point
(exemple `7,05 ; 144,3 145`). Les fréquences sont triées et les doublons retirés.
Pour reprendre une ancienne série à 450 et 868 MHz, garder seulement 868 cochée et saisir `450`.
Les anciennes campagnes restent consultables sans modification.

## Protocole avant et après blindage

1. Placer l'appareil au menu principal. Utiliser une charge 50 Ω identique pour les deux séries.
   Conserver alimentation, câbles, position, température stabilisée, gain, calibration et environnement.
   Arrêter le générateur et l'audio. Ne pas piloter simultanément depuis un autre client.
2. Choisir **Bruit · RF coupée**, puis **433,5 et 868 MHz** (déjà cochées). Nommer la campagne
   « Avant · capot initial » et acquérir par exemple 50 points par fréquence.
   Examiner séparément I et V, notamment le niveau FI et sa dispersion. Exporter le CSV.
3. Répéter en **Impédance · RF active** pour relever R et X et leur répétabilité.
   Contrôler les indicateurs de correction matérielle et de validité OSL.
4. Après modification, reprendre les deux séries en changeant seulement le blindage.
   Sélectionner la référence avant et la campagne après du même mode.
   L'application compare par fréquence et refuse les configurations incompatibles
   (dont IP, version, gain, diviseur et, en mode actif, profil et réglages de câble).
   Un profil modifié sous le même nom reste indétectable. Privilégier des effectifs identiques.
5. Le tableau donne après moins avant. Pour les niveaux positifs,
   Δ dB = 20 log10(après / avant). Une baisse de 6,02 dB correspond à une amplitude divisée par deux.
   Répéter sans modification pour estimer la dérive. Un pic isolé ne prouve pas une fuite du blindage.

## Acquisition

Le relais Python existant transmet `GET /api/rf?f=433500000&mode=off` ou
`GET /api/rf?f=868000000&mode=on`. Une requête par point, dans la file du menu
principal, avec contrôle de bande. Les deux modes coupent d'abord les sorties,
accordent le synthétiseur, écartent une trame de stabilisation et arrêtent le
générateur après le point. Une sortie déjà active n'est pas restaurée.
L'annulation attend la requête en cours et abandonne la série incomplète.

- **off** active uniquement CLK1 du Si5351 à (f − FI) / div. CLK0 et CLK2 restent
  commandées à l'arrêt. Le diviseur 1, 3 ou 5 dépend du seuil configuré et de f.
  Le RMS alternatif par canal est la racine de la moyenne des carrés après retrait
  de la moyenne de la trame, en points ADC. Il inclut les parasites.
  Même fenêtre temporelle que DSP_FFT, 512 échantillons à 48 kHz, pas de 93,75 Hz.
  Le pic est le maximum FFT Blackman des bins 3 à 255, amplitude divisée par 256.
  Le niveau FI est la racine de la somme des puissances normalisées des bins 105 à 109.
  Les amplitudes FFT sont relatives, sans compensation de fenêtre. La fréquence du pic
  est audio, sans identification univoque de la source RF. Aucun étalonnage en dBm.
- **on** reprend le calcul DSP habituel sur une acquisition, indépendamment de nscans.
  R et X bruts précèdent la correction matérielle. R et X corrigés utilisent la même
  acquisition avec la chaîne standard, y compris OSL si disponible et extension de port.
  Une correction absente ne peut pas être reconstituée. Les valeurs brutes sont
  des impédances calculées, pas un enregistrement des échantillons ADC.
- σ est l'écart-type de population (diviseur N) des points. Le tableau donne la
  moyenne des RMS de trame et la fréquence du plus fort pic de la série.
  Les mesures HTTP successives ne forment pas un flux à cadence constante.

## Conservation et CSV

Le navigateur enregistre les campagnes complètes (2 à 200 points par fréquence)
dans localStorage sous mini1300.rf.v1. Garder la même origine, le même port et
le même profil. Effacer les données du navigateur les supprime. Exporter les
séries importantes avant de fermer une session privée ou de saturer le stockage.
Le CSV UTF-8 contient la campagne sélectionnée et son éventuelle référence,
une ligne par point, séparateur virgule, décimales avec point. Les dates UTC
sont celles du navigateur. f est en Hz, div l'harmonique, att le réglage
d'atténuation, hw et osl les indicateurs 0/1, rawR/rawX et r/x en Ω.
rms, if, peak et hz portent le suffixe I ou V. Les champs sans objet sont vides.

## Vérifications

Depuis la racine du dépôt sur ce Mac, avec le compilateur ARM du projet et
playwright-core accessible à Node pour le test Chrome uniquement.

```sh
ARM_TOOLCHAIN="$HOME/Documents/DEVELOPPEMENT/Analyser_EU1KY/outils/gcc-arm-none-eabi-10.3-2021.10/bin" ./build.sh
python3 tools/test_rf_dsp.py
NODE_PATH="<dossier node_modules qui contient playwright-core>" node tools/test_rf.cjs
```

Le test hôte compile les routines C de diagnostic avec une DFT de référence
et un synthétiseur simulé. Le test Chrome utilise le vrai relais et une API
simulée sur boucle locale. Il couvre aussi Mesure et Balayage.
Ces essais ne valident ni CMSIS sur cible, ni le codec, ni les sorties physiques.
Le pilote ne confirme pas la coupure par une mesure de puissance.
Sur matériel, contrôler la coupure et l'accord aux deux fréquences, la stabilité
après une trame, les résultats sur charge et la cohérence avec Mesure à nscans=1.
Vérifier ensuite le retour aux fonctions générateur, balayage, écran et audio.
