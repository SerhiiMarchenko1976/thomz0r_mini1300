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
void OSL_InitBuffers(void); // à appeler après LCD_Init (SDRAM prête)
void OSL_Select(int32_t index);
int32_t OSL_IsSelectedValid(void);

int OSL_ScanOpen(void(*progresscb)(uint32_t));   // 0 si arrêté (OSL_StopRequest)
int OSL_ScanShort(void(*progresscb)(uint32_t));
int OSL_ScanLoad(void(*progresscb)(uint32_t));
void OSL_Calculate(void);
// 2.2-1 : assistant de calibration
extern volatile int OSL_StopRequest;
void OSL_SnapshotForCheck(void);  // garde la calibration actuelle pour contrôler les nouveaux étalons
int OSL_CheckStandard(int which, float complex *g1); // 0 court-circuit, 1 charge, 2 ouvert, -1 inconnu
void OSL_CalculateNoStore(void);
void OSL_SaveCalculated(void);
int OSL_ScanErrCorrNoStore(void(*progresscb)(uint32_t));
void OSL_StoreErrCorr(void);
int OSL_RestorePrevErrCorr(void);
int OSL_ErrCorrFiles(void);
int OSL_GetErrCorrAt(uint32_t fhz, float *db, float *deg);
void OSL_LoadErrCorr(void);
void OSL_ScanErrCorr(void(*progresscb)(uint32_t));
void OSL_CorrectErr(uint32_t fhz, float *magdif, float *phdif);
int32_t OSL_IsErrCorrLoaded(void);

//KD8CEC
void OSL_LoadTXCorr(void);
void OSL_ScanTXCorr(void(*progresscb)(uint32_t));
void OSL_CorrectTX(uint32_t fhz, float *magdif);
int32_t OSL_IsTXCorrLoaded(void);
float OSL_TXTodB(uint32_t fhz, float magdif);
#endif //_OSLFILE_H_
