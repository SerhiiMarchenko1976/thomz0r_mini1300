/*
 * Mini1300 2.4 : client HTTPS minimal (GET seulement), Mbed TLS 3.6, TLS 1.2.
 * Mémoire : une zone de 640 Ko en SDRAM, remise à zéro à chaque HG_Begin.
 * Certificats racines : /UPDATE/ROOTS.PEM sur la carte SD, sinon quelques racines intégrées.
 * Toujours depuis le contexte principal (la carte SD est écrite par l'appelant).
 * Licence GPL v3.
 */
#ifndef HTTPSGET_H
#define HTTPSGET_H
#include <stdint.h>
#include <stddef.h>

#define HG_ROOTS_FILE "/UPDATE/ROOTS.PEM"

enum {
    HG_ERR_URL = -100,      /* adresse non https:// */
    HG_ERR_INIT = -101,     /* mémoire, aléa */
    HG_ERR_TLS = -102,      /* négociation TLS impossible (HG_LastTls) */
    HG_ERR_CERT = -103,     /* certificat du serveur refusé (HG_LastFlags) */
    HG_ERR_HTTP = -104,     /* réponse HTTP illisible */
    HG_ERR_TOOBIG = -105,   /* fichier plus grand que prévu */
    HG_ERR_SHORT = -106,    /* connexion coupée avant la fin */
    HG_ERR_REDIR = -107,    /* trop de redirections */
    HG_ERR_SINK = -108,     /* l'écriture (carte SD) a échoué */
    HG_ERR_TIMEOUT = -109,  /* plus de données */
};

/* Reçoit les données du corps de la réponse ; < 0 pour arrêter (HG_ERR_SINK). */
typedef int (*HG_Sink)(void *ctx, const uint8_t *data, uint32_t len);

int HG_Begin(void);                 /* charge les racines ; renvoie leur nombre, < 0 erreur */
void HG_End(void);
/* GET : renvoie le code HTTP (200 = corps transmis au sink), ou une erreur < 0 (HG_ERR_*, TIO_ERR_*) */
int HG_Get(const char *url, HG_Sink sink, void *ctx, uint32_t maxLen);
int HG_UseBuiltinRoots(void);      /* repli sur les racines intégrées (ROOTS.PEM refusé) */
int HG_RootsCount(void);
int HG_RootsFromSD(void);           /* 1 si les racines viennent de la carte SD */
uint32_t HG_ContentLength(void);    /* taille annoncée de la réponse en cours (0 inconnue) */
int HG_LastTls(void);               /* dernier code Mbed TLS */
uint32_t HG_LastFlags(void);        /* dernier résultat de la vérification du certificat */
int HG_TimeKnown(void);             /* heure UTC connue (NTP) : les dates des certificats sont vérifiées */
/* Vérifie un paquet de racines PEM sur la carte, hors session : nombre de certificats lisibles */
int HG_CheckPemFile(const char *path);
const char *HG_ErrText(int err);

#endif
