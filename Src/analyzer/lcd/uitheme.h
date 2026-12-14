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
//2.3 (maquette) : les autres tuiles du menu principal (mac/menu/style.py, A_COULEURS)
#define UI_C_MULTI    LCD_RGB(103, 58, 183)
#define UI_C_S21      LCD_RGB(255, 152, 0)
#define UI_C_FIND     LCD_RGB(76, 175, 80)
#define UI_C_LC       LCD_RGB(255, 87, 34)
#define UI_C_AUDIO    LCD_RGB(156, 39, 176)
#define UI_C_VOICE    LCD_RGB(244, 67, 54)
#define UI_C_WSPR     LCD_RGB(3, 169, 244)

//2.3 (maquette) : graphiques et valeurs
#define UI_CARD     LCD_RGB(30, 33, 42)    //fond d'un bloc de valeurs
#define UI_GRID     LCD_RGB(46, 50, 62)    //grille fine
#define UI_GRID2    LCD_RGB(72, 78, 94)    //grille principale
#define UI_BAND     LCD_RGB(24, 38, 58)    //bandes radioamateur
#define UI_CURVE    LCD_RGB(105, 240, 174) //courbe principale
#define UI_C_SINGLE LCD_RGB(33, 150, 243)
#define UI_C_SWEEP  LCD_RGB(0, 150, 136)
#define UI_C_TUNE   LCD_RGB(233, 30, 99)
#define UI_GOOD     LCD_RGB(102, 187, 106)
#define UI_WARN     LCD_RGB(255, 167, 38)
#define UI_BAD      LCD_RGB(239, 83, 80)
//Couleur selon le ROS : vert <= 1.5, orange <= 3, rouge au-delà
LCDColor UI_SwrColor(float swr);

//2.3 (maquette) : style « maquette » sur tous les écrans. Mettre 0 pour revenir au thème A de la 2.2-2.
#ifndef UI_MAQUETTE
#define UI_MAQUETTE 1
#endif
#define UI_TEXT1    LCD_RGB(230, 233, 240) //texte principal
#define UI_ACCENT   LCD_RGB(100, 181, 246) //valeur, sélection (bleu doux)
#if UI_MAQUETTE
//Fond de bouton (x0,y0)-(x1,y1) inclus ; renvoie la couleur du libellé
LCDColor UI_ButtonFace(int x0, int y0, int x1, int y1, LCDColor fill, int selected);
//leftbar = 0 : liseré de couleur en bas au lieu de la gauche (libellé collé au bord)
LCDColor UI_ButtonFaceEx(int x0, int y0, int x1, int y1, LCDColor fill, int selected, int leftbar);
//Bloc de valeurs arrondi (UI_CARD)
void UI_Card(int x0, int y0, int x1, int y1);
//Fond UI_BG et grille fine nx x ny cases, bord en UI_GRID2
void UI_Grid(int x0, int y0, int x1, int y1, int nx, int ny);
#endif

#define UI_HEADER_H 34

//Header bar from x=0 to x1 (inclusive), height UI_HEADER_H, accent stripe on the left, white title
void UI_Header(const char* title, LCDColor accent, int x1);
//Same with a given height (h >= 26)
void UI_HeaderH(const char* title, LCDColor accent, int x1, int h);
//Filled rounded button (x, y, w, h like HITRECT), centered label; dark label on light fills
void UI_Button(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill);
//Same with a white outline (selected / active state)
void UI_ButtonSel(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill, int selected);

//2.3 : bouton « Home » unique (retour au menu principal), même dessin sur tous les écrans.
//Coordonnées inclusives. UI_Button / TEXTBOX dessinent ce bouton dès que le libellé est "Home".
void UI_HomeButton(int x0, int y0, int x1, int y1);
int UI_IsHome(const char* label);
//2.3 : couleurs par famille de fonction, les mêmes sur tous les écrans
#define UI_F_RUN    LCD_RGB(46, 125, 50)   //lancer une mesure : Scan, Start, Auto, Play...
#define UI_F_FREQ   LCD_RGB(94, 53, 177)   //fréquence, bande : Freq, Set Frequency, Next Band...
#define UI_F_VIEW   LCD_RGB(0, 121, 107)   //affichage : Type, Log, Zoom, Antenna, Probe...
#define UI_F_FILE   LCD_RGB(191, 97, 22)   //enregistrer / rappeler : Snap, Save, Load/Store, M1..M3
//Couleur de famille d'un libellé (0 si aucune)
LCDColor UI_FamilyColor(const char *label);
//Fond de bouton coloré (x0,y0)-(x1,y1) inclus, sans libellé
void UI_FamilyFace(int x0, int y0, int x1, int y1, LCDColor c);
//Bouton (x, y, w, h) à la couleur de sa famille (gris s'il n'en a pas), libellé centré en blanc
void UI_FamilyButton(int x, int y, int w, int h, const char *label, FONTS font);
//Remplace l'image imgbtn_empty2 (100 x 35) des écrans KD8CEC : fond à la couleur de la famille de `label`
//(libellé écrit ensuite par l'écran, comme avant)
void UI_EmptyBtn(int x, int y, const char *label);
//2.3 : 1 si le bouton (Back, Cancel and exit) porte la touche « ? » de l'écran
int UI_HasHelpKey(const char *label);

#endif
