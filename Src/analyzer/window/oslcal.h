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

#endif
