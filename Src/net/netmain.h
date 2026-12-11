/* Mini1300 : réseau (Ethernet + LwIP sans OS). Licence GPL v3. */
#ifndef NETMAIN_H
#define NETMAIN_H
#include <stdint.h>
#define NET_HOSTNAME "mini1300"
void NET_Init(void);
void NET_Poll(void);              /* à appeler souvent depuis le contexte principal (Sleep, boucles) */
uint32_t NET_Ticks(void);
int NET_IsUp(void);               /* lien établi et adresse IP obtenue */
const char *NET_IpString(void);   /* "" tant qu'il n'y a pas d'adresse */
const char *NET_StatusString(void);
/* Toucher virtuel (écran à distance) : appui de durée limitée, relâché automatiquement */
void NET_TouchInject(uint16_t x, uint16_t y, uint32_t ms);
int NET_TouchVirtual(uint16_t *x, uint16_t *y);
#endif
