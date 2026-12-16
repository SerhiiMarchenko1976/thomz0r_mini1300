#ifndef _OSLFILE_H_
#define _OSLFILE_H_

#include <complex.h>
#include <stdint.h>

float complex OSL_GFromZ(float complex Z, float Rbase);
float complex OSL_ZFromG(float complex Z, float Rbase);
float complex OSL_CorrectZ(uint32_t fhz, float complex zMeasured);
float complex OSL_GtoMA(float complex G);
float complex OSL_ParabolicInterpolation(float complex y1, float complex y2, float complex y3, //values for frequencies x1, x2, x3
                               float x1, float x2, float x3,       //frequencies of respective y values
                               float x); //Frequency between x2 and x3 where we want to interpolate result

int32_t OSL_GetSelected(void);
const char* OSL_GetSelectedName(void);
void OSL_InitBuffers(void); // Ã  appeler aprÃ¨s LCD_Init (SDRAM prÃªte)
void OSL_Select(int32_t index);
int OSL_BandFits(void);
int32_t OSL_IsSelectedValid(void);

int OSL_ScanOpen(void(*progresscb)(uint32_t));   // 0 si arrÃªtÃ© (OSL_StopRequest)
int OSL_ScanShort(void(*progresscb)(uint32_t));
int OSL_ScanLoad(void(*progresscb)(uint32_t));
void OSL_Calculate(void);
// 2.2-1 : assistant de calibration
extern volatile int OSL_StopRequest;
void OSL_SnapshotForCheck(void);  // garde la calibration actuelle pour contrÃ´ler les nouveaux Ã©talons
int OSL_CheckStandard(int which, float complex *g1); // 0 court-circuit, 1 charge, 2 ouvert, -1 inconnu
void OSL_CalculateNoStore(void);
// dev : calibration de référence (REF.osl + REF.inf) et contrôles de l'assistant
int OSL_RefState(void);           // 0 aucune, 1 valide, 2 faite avec une autre calibration matérielle
int OSL_RefSaveCurrent(void);     // copie le fichier enregistré du fichier choisi vers REF
int OSL_CheckSource(void);        // 1 référence, 0 fichier précédent, -1 rien
int OSL_CheckStdAt(int which, uint32_t fhz, float complex *g);
int OSL_CheckLoadZ(float complex *z);
uint32_t OSL_JumpCheck(int which); // fréquence du plus gros saut (contact), 0 si aucun
void OSL_SaveCalculated(void);
int OSL_ScanErrCorrNoStore(void(*progresscb)(uint32_t));
void OSL_StoreErrCorr(void);
int OSL_RestorePrevErrCorr(void);
int OSL_ErrCorrFiles(void);
int OSL_GetErrCorrAt(uint32_t fhz, float *db, float *deg);
void OSL_LoadErrCorr(void);
void OSL_ReloadAll(void); //2.4 : relit les fichiers de calibration (après USB Transfer)
void OSL_ScanErrCorr(void(*progresscb)(uint32_t));
void OSL_CorrectErr(uint32_t fhz, float *magdif, float *phdif);
int32_t OSL_IsErrCorrLoaded(void);

//KD8CEC
void OSL_LoadTXCorr(void);
int OSL_TXCorrDate(char *s); //2.4 : 1 et date du fichier txcorr.osl s'il existe
void OSL_ScanTXCorr(void(*progresscb)(uint32_t));
void OSL_CorrectTX(uint32_t fhz, float *magdif);
int32_t OSL_IsTXCorrLoaded(void);
float OSL_TXTodB(uint32_t fhz, float magdif);
//2.4.2 : named OSL profiles (names.txt, X.inf, backups in /aa/oslbak)
#define OSL_NAME_LEN 14
enum { OSL_SLOT_EMPTY = 0, OSL_SLOT_OK, OSL_SLOT_OTHERHW, OSL_SLOT_OTHERCFG, OSL_SLOT_NOINFO };
const char *OSL_GetSlotName(int i);
int OSL_SetSlotName(int i, const char *name);
int OSL_SlotState(int i, char *date);
int OSL_SlotDelete(int i);
int OSL_SlotCopy(int src, int dst);
int OSL_BackupAll(void);
int OSL_BackupList(int *nums, char (*dates)[20], int max);
int OSL_BackupRestore(int num); //1 : OK, 0 : refus, -1 : restauration partielle
#endif

