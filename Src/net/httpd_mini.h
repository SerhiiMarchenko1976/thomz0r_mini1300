/* Mini1300 : serveur web intégré. Licence GPL v3. */
#ifndef HTTPD_MINI_H
#define HTTPD_MINI_H
void HTTPD_Init(void);
void HTTPD_Poll(void);       /* depuis NET_Poll */
void HTTPD_Process(void);    /* depuis la boucle du menu principal : mesures demandées par le web */
int HTTPD_JobPending(void);
#endif
