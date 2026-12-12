/* Mini1300 2.0 : audio et PTT par le réseau. Licence GPL v3. */
#ifndef NETAUDIO_H
#define NETAUDIO_H
#include <stdint.h>
#define NETAUDIO_PORT 5026
void NETAUDIO_Init(void);
void NETAUDIO_Poll(void);                       /* depuis NET_Poll : sécurité du PTT HTTP */
void NETAUDIO_Run(void);                        /* mode audio (depuis le menu principal) */
void NETAUDIO_Stop(void);
int NETAUDIO_IsRunning(void);
void NETAUDIO_SetPtt(int on, uint32_t holdMs);
int NETAUDIO_Status(char *buf, int len);
#endif
