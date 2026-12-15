/*
 * Mini1300 2.4 : mises à jour depuis le dépôt GitHub (manifeste device/manifest.txt).
 * Télécharge l'aide, les images, les langues, les manuels et les certificats racines sur la carte SD,
 * et signale un nouveau firmware (pastille sur le menu principal). Format du manifeste : docs/UPDATE.md.
 * Licence GPL v3.
 */
#ifndef UPDATER_H
#define UPDATER_H
#include <stdint.h>

#define UPD_BASE_URL  "https://raw.githubusercontent.com/thomz0r/mini1300-firmware/main/"
#define UPD_MANIFEST  "device/manifest.txt"
#define UPD_DIR       "/UPDATE"
#define UPD_FLASHER_URL "https://thomz0r.github.io/mini1300-firmware/flasher/" /* 2.4.1 : sauf ligne « flasher » du manifeste */

enum { UPD_IDLE = 0, UPD_BUSY, UPD_OK, UPD_FAIL };

typedef struct {
    int state;
    char fwLatest[16];      /* dernière version publiée ("" inconnue) */
    char fwNote[128];       /* ce qu'elle apporte (une ligne, anglais) */
    char fwPath[96];        /* chemin du .bin dans le dépôt */
    char fwFlasher[104];    /* 2.4.1 : adresse du flasheur web (ligne « flasher » du manifeste) */
    int fwNewer;            /* 1 : plus récente que la version installée */
    int files, filesOk, filesNew, filesFailed;
    int roots, rootsSD, rootsNew;
    uint32_t dlDone, dlTotal;   /* fichier en cours */
    char dlName[40];
    char msg[96];           /* action en cours, résultat ou erreur */
    uint32_t lastOkTick;    /* HAL_GetTick de la dernière vérification réussie (0 jamais) */
} UPD_Status;

/* Rappel d'affichage pendant une mise à jour (peut être NULL) ; renvoie 1 pour arrêter. */
typedef int (*UPD_ProgressFn)(const UPD_Status *st);

void UPD_Init(void);                    /* au démarrage : version annoncée lors de la dernière vérification */
int UPD_Run(UPD_ProgressFn fn, int stopOnTouch);   /* vérifie et installe ; UPD_OK / UPD_FAIL */
const UPD_Status *UPD_GetStatus(void);
int UPD_FirmwareAvailable(void);        /* pastille du menu principal */
/* Menu principal : vérification automatique (réglage CFG_PARAM_UPD_AUTO) ; 1 si quelque chose a changé */
int UPD_AutoPoll(void);
int UPD_VersionCmp(const char *a, const char *b);  /* < 0, 0, > 0 */

#endif
