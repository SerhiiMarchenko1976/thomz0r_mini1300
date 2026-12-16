/*
 * Mini1300 2.4.2 : écran Settings > Info (firmware, matériel, carte SD, calibrations, état),
 * révision de la carte RF saisie par l'utilisateur (/aa/rfboard.txt), rapport texte sur la carte SD.
 * Licence GPL v3.
 */
#ifndef INFOWND_H_
#define INFOWND_H_

#define INFO_RFBOARD_LEN 20

void INFO_Proc(void);                //Settings > Info
void INFO_LoadRfBoard(void);         //lit /aa/rfboard.txt (au démarrage, après CFG_Init)
const char *INFO_RfBoard(void);      //révision de la carte RF ("" si non saisie)
const char *INFO_Commit(void);       //commit git du firmware
const char *INFO_BuildDate(void);    //date de compilation

#endif
