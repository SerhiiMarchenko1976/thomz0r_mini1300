/*
 *   Theme A helpers for the sub-screens (2.0): header bar, filled rounded buttons.
 *   Colours follow the main menu tiles (mac/menu/style.py, A_COULEURS).
 */
#ifndef UITHEME_H_
#define UITHEME_H_

#include "LCD.h"
#include "font.h"

#define UI_BG       LCD_RGB(18, 20, 26)    //screen background (dark mode)
#define UI_BAR      LCD_RGB(30, 33, 42)    //header bar
#define UI_BTN      LCD_RGB(55, 71, 79)    //neutral button
#define UI_TEXT2    LCD_RGB(170, 176, 190) //secondary text
#define UI_EXIT     LCD_RGB(244, 67, 54)   //Exit / Delete
#define UI_OK       LCD_RGB(67, 160, 71)   //Show / Start

#define UI_C_QUARTZ   LCD_RGB(121, 85, 72)
#define UI_C_TDR      LCD_RGB(0, 188, 212)
#define UI_C_SETTINGS LCD_RGB(96, 125, 139)
#define UI_C_SNAPSHOT LCD_RGB(63, 81, 181)
#define UI_C_RFGEN    LCD_RGB(175, 190, 40)

#define UI_HEADER_H 34

//Header bar from x=0 to x1 (inclusive), height UI_HEADER_H, accent stripe on the left, white title
void UI_Header(const char* title, LCDColor accent, int x1);
//Same with a given height (h >= 26)
void UI_HeaderH(const char* title, LCDColor accent, int x1, int h);
//Filled rounded button (x, y, w, h like HITRECT), centered label; dark label on light fills
void UI_Button(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill);
//Same with a white outline (selected / active state)
void UI_ButtonSel(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill, int selected);

#endif
