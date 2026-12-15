/* Mini1300 2.2-1 : client NTP minimal. Licence GPL v3. */
#ifndef NTPCLIENT_H
#define NTPCLIENT_H
#include <stdint.h>

enum { NTP_IDLE = 0, NTP_DNS, NTP_WAIT, NTP_OK, NTP_FAIL };

int NTP_Request(void);          /* lance une demande ; 0 sans réseau */
void NTP_Poll(void);            /* appelé par NET_Poll */
int NTP_State(void);
int NTP_Take(uint32_t *unixNow);
int NTP_UtcNow(uint32_t *unixNow);
int NTP_RequestQuiet(void);         /* 2.4 : heure pour TLS seulement, sans régler l'horloge */ /* 2.4 : heure UTC si NTP a répondu au moins une fois */
int NTP_ApplyIfReady(void);    /* mainwnd.c : applique l'heure reçue (contexte principal) *//* 1 une seule fois par réponse reçue : heure UTC actuelle */
/* heure locale : décalage UTC en minutes, règle d'heure d'été 0 aucune, 1 Europe, 2 Amérique du Nord */
int NTP_IsSummer(uint32_t utc, int32_t ofsMin, int rule);
void NTP_ToLocal(uint32_t utc, int32_t ofsMin, int rule, int *y, int *mo, int *d, int *h, int *mi, int *s, int *summer);
#endif
