/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#ifndef _OSLCAL_H_
#define _OSLCAL_H_

void OSL_CalWnd(void);
void OSL_CalErrCorr(void);
void OSL_CalTXCorr(void);
void OSL_ProfilesWnd(int pick); //2.4.2 : named OSL files A to P (pick = choose one for the assistant)
void OSL_ProfilesMenu(void);
void OSL_IdentifyWnd(void); //2.4.5 : which standard is connected
//2.4.5 : warning before a calibration (band limits or HW calibration changed since the OSL file
//in use was made, analyser on for less than 15 min), or 0. s: at least 96 chars
const char *OSL_CalWarning(char *s);
#define CAL_WARMUP_MS (15ul * 60ul * 1000ul)

#endif
