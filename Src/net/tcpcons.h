/* Mini1300 : protocole série (AA-600 / NanoVNA) sur TCP, port 5025. Licence GPL v3. */
#ifndef TCPCONS_H
#define TCPCONS_H
#include <stdint.h>
#define TCPCONS_PORT 5025
void TCPCONS_Init(void);
int TCPCONS_IsConnected(void);
int TCPCONS_TakeNewClient(void);
int TCPCONS_Available(void);
int TCPCONS_Getchar(void);
void TCPCONS_PutString(const char *s);
uint32_t TCPCONS_IsBusy(void);
void TCPCONS_Flush(void);
#endif
