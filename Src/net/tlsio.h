/*
 * Mini1300 2.4 : une connexion TCP cliente (LwIP raw, sans OS) pour le client HTTPS.
 * Une seule connexion à la fois. Les attentes appellent TIO_Idle() (NET_Poll + demande d'arrêt).
 * Licence GPL v3.
 */
#ifndef TLSIO_H
#define TLSIO_H
#include <stdint.h>
#include <stddef.h>

enum {
    TIO_OK = 0,
    TIO_ERR_NONET = -1,    /* pas de réseau */
    TIO_ERR_DNS = -2,      /* nom introuvable */
    TIO_ERR_CONNECT = -3,  /* connexion refusée ou sans réponse */
    TIO_ERR_TIMEOUT = -4,  /* plus de réponse */
    TIO_ERR_CLOSED = -5,   /* fermée par le serveur */
    TIO_ERR_MEM = -6,
    TIO_ERR_ABORT = -7,    /* arrêt demandé (écran touché, bouton Stop) */
};

/* Appelée pendant les attentes ; renvoie 1 pour tout arrêter. Fournie par l'appelant. */
typedef int (*TIO_IdleFn)(void);
void TIO_SetIdle(TIO_IdleFn fn);
int TIO_Idle(void);

int TIO_Open(const char *host, uint16_t port, uint32_t timeoutMs);
/* Non bloquantes : > 0 octets passés, 0 = rien pour l'instant, < 0 erreur ou fin (TIO_ERR_CLOSED) */
int TIO_Send(const uint8_t *buf, size_t len);
int TIO_Recv(uint8_t *buf, size_t len);
void TIO_Close(void);

#endif
