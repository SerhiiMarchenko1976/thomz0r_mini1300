#ifndef SPECTR_H_
#define SPECTR_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void SPECTR_FindFreq(void);// ** WK **
void SPECTR_FreqCalWnd(void); //2.4.6 : Frequency calibration (Si5351 crystal trim)
#endif
