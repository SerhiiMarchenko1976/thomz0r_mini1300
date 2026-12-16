/* Mini1300 2.4.2 : port série USB natif (CDC ACM) sur la prise USB FS (CN13). Licence GPL v3. */
#ifndef USBD_CDCSER_H
#define USBD_CDCSER_H
#include <stdint.h>
void CDCSER_Init(void);
int CDCSER_IsConnected(void);
int CDCSER_TakeNewClient(void);
int CDCSER_Available(void);
int CDCSER_Getchar(void);
void CDCSER_BeginCommand(void);
int CDCSER_OutputStopped(void);
void CDCSER_PutString(const char *s);
uint32_t CDCSER_IsBusy(void);
#endif
