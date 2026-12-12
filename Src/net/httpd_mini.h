/* Mini1300 : serveur web intégré. Licence GPL v3. */
#ifndef HTTPD_MINI_H
#define HTTPD_MINI_H
void HTTPD_Init(void);
void HTTPD_Poll(void);       /* depuis NET_Poll */
int HTTPD_Process(void);     /* depuis la boucle du menu principal ; 1 = redessiner le menu */
int HTTPD_JobPending(void);
#endif
