/*
 *   2.3 : on-screen help. Help pages are text files (UTF-8) on the SD card, one folder per language:
 *         /HELP/EN/SWEEP.TXT, /HELP/FR/SWEEP.TXT ... plus /HELP/<lang>/LANG.TXT (language name) and
 *         PNG pictures in the same folder. See docs/help/LISEZMOI.md for the file format.
 */
#ifndef HELP_H_
#define HELP_H_

#include <stdint.h>

//Draws a small "?" button at (x, y) (28 x 28 pixels) and makes it open the help page `topic`
//(file name without extension, 8 characters max). The button stays active until the next LCD_FillAll().
void HELP_Button(const char *topic, int x, int y);
//Same with another size (20 for tight places: touch area = the button + 1 pixel)
void HELP_ButtonS(const char *topic, int x, int y, int size);

//Same, for a header bar drawn by UI_Header / UI_HeaderH ending at x1: button at its right end.
void HELP_HeaderButton(const char *topic, int x1, int h);

//Forgets the "?" button (called by LCD_FillAll: a new screen is being drawn)
void HELP_ClearZone(void);

//Saves / restores the "?" zone with the screen (called by LCD_Push / LCD_Pop)
void HELP_SaveZone(int level);
void HELP_RestoreZone(int level);

//Called by TOUCH_Poll: returns 1 if the touch was on the "?" button (help shown, touch consumed)
int HELP_TouchHook(int x, int y);

//Shows the help page `topic` over the current screen, restores the screen when closed
void HELP_Show(const char *topic);

//Settings > Help : choice of the help language among the folders of /HELP, link to the contents
void HELP_SettingsScreen(void);

#endif
