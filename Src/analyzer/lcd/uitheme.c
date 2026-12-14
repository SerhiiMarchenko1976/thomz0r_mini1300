/*
 *   Theme A helpers for the sub-screens (2.0), see uitheme.h
 */
#include "uitheme.h"
#include <string.h>
#include <math.h>
#include "help.h"

static LCDColor UI_LabelColor(LCDColor fill)
{
    uint32_t r = (fill >> 16) & 0xFF, g = (fill >> 8) & 0xFF, b = fill & 0xFF;
    //Perceived brightness: light fills (lime, yellow) get a dark label
    return (r * 299 + g * 587 + b * 114) > 150000 ? LCD_RGB(20, 22, 28) : LCD_WHITE;
}

void UI_HeaderH(const char* title, LCDColor accent, int x1, int h)
{
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(x1, h - 1), UI_BAR);
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(5, h - 1), accent);
    LCD_HLine(LCD_MakePoint(0, h - 1), x1 + 1, accent);
    int y = (h - (int)FONT_GetHeight(FONT_FRANBIG)) / 2;
    FONT_Write(FONT_FRANBIG, LCD_WHITE, 0, 14, y < 0 ? 0 : y, title);
}

void UI_Header(const char* title, LCDColor accent, int x1)
{
    UI_HeaderH(title, accent, x1, UI_HEADER_H);
}

#if UI_MAQUETTE
//2.3 (maquette) : boutons sobres. Rouge (sortie) et vert (valider) restent pleins ; les autres couleurs
//deviennent un bouton gris ardoise avec un liseré de leur couleur à gauche, comme les bandeaux de titre.
static int UI_IsKeepFill(LCDColor c)
{
    uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    if (r > 170 && g < 100 && b < 100) return 1;          //rouge
    if (g > 110 && r < 110 && b < 110) return 1;          //vert
    if (r * 299 + g * 587 + b * 114 < 75000) return 1;    //sombre (neutre, bleu nuit) : devient neutre plus bas
    return 0;
}

LCDColor UI_ButtonFace(int x0, int y0, int x1, int y1, LCDColor fill, int selected)
{
    return UI_ButtonFaceEx(x0, y0, x1, y1, fill, selected, 1);
}

LCDColor UI_ButtonFaceEx(int x0, int y0, int x1, int y1, LCDColor fill, int selected, int leftbar)
{
    fill |= 0xFF000000ul;
    uint32_t r = (fill >> 16) & 0xFF, g = (fill >> 8) & 0xFF, b = fill & 0xFF;
    LCDColor accent = 0;
    if (r > 170 && g < 100 && b < 100)
        fill = UI_EXIT;                                   //tous les rouges : le même rouge doux
    else if (g > 110 && r < 110 && b < 110)
        fill = UI_OK;                                     //tous les verts : le même vert
    else if (r * 299 + g * 587 + b * 114 < 75000)
        fill = UI_BTN;                                    //noir, bleu nuit : bouton neutre
    else if ((r > g ? (r > b ? r : b) : (g > b ? g : b)) - (r < g ? (r < b ? r : b) : (g < b ? g : b)) < 50)
        fill = UI_BTN;                                    //gris : bouton neutre
    else if (!UI_IsKeepFill(fill) && fill != UI_BTN)
    {
        accent = fill;
        fill = UI_BTN;
    }
    int rad = (y1 - y0) < 14 ? 3 : 6;
    if (selected)
    {
        LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), rad + 1, LCD_WHITE);
        x0 += 2; y0 += 2; x1 -= 2; y1 -= 2;
    }
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), rad, fill);
    if (accent && leftbar && (y1 - y0) >= 14 && (x1 - x0) >= 24)
        LCD_FillRect(LCD_MakePoint(x0 + 3, y0 + 4), LCD_MakePoint(x0 + 6, y1 - 4), accent);
    else if (accent)    //pas de place à gauche du libellé : trait en bas
        LCD_FillRect(LCD_MakePoint(x0 + 4, y1 - 2), LCD_MakePoint(x1 - 4, y1 - 1), accent);
    return UI_LabelColor(fill);
}
#endif

int UI_IsHome(const char* s)
{
    while (*s == ' ') s++;
    return strncmp(s, "Home", 4) == 0 && (s[4] == 0 || s[4] == ' ');
}

//2.3 : bleu en dégradé, maison au trait, « Home » (même aspect que l'ancien bouton image des écrans KD8CEC)
void UI_HomeButton(int x0, int y0, int x1, int y1)
{
    const int r = 6;
    if (HELP_Topic() && x1 - x0 + 1 >= 46)
    {   //2.3 : touche « ? » collée à droite du Home
        int kw = x1 - x0 + 1 >= 100 ? 44 : (x1 - x0 + 1 >= 70 ? 32 : 22);
        HELP_Key(HELP_Topic(), x1 - kw + 1, y0, x1, y1);
        x1 -= kw + 2;
    }
    int h = y1 - y0 + 1, w = x1 - x0 + 1;
    for (int y = y0; y <= y1; y++)
    {
        int d = y - y0 < r ? r - (y - y0) : (y1 - y < r ? r - (y1 - y) : 0);
        int in = d ? r - (int)sqrtf((float)(r * r - d * d)) : 0;
        int t = (y - y0) * 256 / (h > 1 ? h - 1 : 1);
        LCDColor c = LCD_RGB(49 - (25 * t >> 8), 157 - (44 * t >> 8), 246 - (57 * t >> 8));
        if (w - 2 * in > 0)
            LCD_HLine(LCD_MakePoint(x0 + in, y), w - 2 * in, c);
    }
    int tw = FONT_GetStrPixelWidth(FONT_FRAN, "Home"), th = FONT_GetHeight(FONT_FRAN);
    int cy = y0 + h / 2;
    if (w >= tw + 34)
    {   //maison au trait + texte
        int cx = x0 + (w - tw - 28) / 2 + 10;
        LCDColor ic = LCD_RGB(215, 232, 252);
        LCD_LineAA(cx - 10, cy - 1, cx, cy - 10, ic, 1.6f);
        LCD_LineAA(cx, cy - 10, cx + 10, cy - 1, ic, 1.6f);
        LCD_LineAA(cx - 7, cy - 3, cx - 7, cy + 8, ic, 1.4f);
        LCD_LineAA(cx + 7, cy - 3, cx + 7, cy + 8, ic, 1.4f);
        LCD_LineAA(cx - 7, cy + 8, cx + 7, cy + 8, ic, 1.4f);
        LCD_FillRect(LCD_MakePoint(cx - 2, cy + 2), LCD_MakePoint(cx + 2, cy + 8), ic);
        FONT_Write(FONT_FRAN, LCD_WHITE, 0, cx + 18, cy - th / 2, "Home");
    }
    else if (w >= 26)
    {   //maison seule
        int cx = x0 + w / 2;
        LCDColor ic = LCD_RGB(215, 232, 252);
        LCD_LineAA(cx - 10, cy - 1, cx, cy - 10, ic, 1.6f);
        LCD_LineAA(cx, cy - 10, cx + 10, cy - 1, ic, 1.6f);
        LCD_LineAA(cx - 7, cy - 3, cx - 7, cy + 8, ic, 1.4f);
        LCD_LineAA(cx + 7, cy - 3, cx + 7, cy + 8, ic, 1.4f);
        LCD_LineAA(cx - 7, cy + 8, cx + 7, cy + 8, ic, 1.4f);
        LCD_FillRect(LCD_MakePoint(cx - 2, cy + 2), LCD_MakePoint(cx + 2, cy + 8), ic);
    }
    else
        FONT_Write(FONT_FRAN, LCD_WHITE, 0, x0 + (w - tw) / 2, cy - th / 2, "Home");
}

static const char *const famRun[] = { "Scan", "Start", "Auto", "Auto (fast)", "Test", "Measure", "Line Z0",
    "Start TX calibration", "Calibrate OPEN", "Play", "Record", "Manual Send", "RTC Send", 0 };
static const char *const famFreq[] = { "Freq", "Frequency", "Set Frequency", "Prior Band", "Next Band",
    "AF -10Hz", "AF +10Hz", "Fine Tune -1Hz", "Fine Tune +1Hz", 0 };
static const char *const famView[] = { "Type", "Diagram Type", "Log", "LogLog", "Variant", "Mode L/C", "Probe Prior",
    "Probe Next", "Antenna Prior", "Antenna Next", "Z-", "Z+", "Zoom -", "Zoom +", "Spectrum", 0 };
static const char *const famFile[] = { "Snap", "Save", "Save Snapshot", "Screen Snapshot", "Snapshot", "Save Config", "Load", "Store",
    "Apply & Save", "Store permanent", "Store volatile", "M1", "M2", "M3", 0 };

static int fam_in(const char *const *list, const char *s, int n)
{
    for (; *list; list++)
        if ((int)strlen(*list) == n && strncmp(*list, s, n) == 0)
            return 1;
    return 0;
}

LCDColor UI_FamilyColor(const char *label)
{
    if (!label)
        return 0;
    while (*label == ' ') label++;
    int n = strlen(label);
    while (n > 0 && label[n - 1] == ' ') n--;
    if (fam_in(famRun, label, n)) return UI_F_RUN;
    if (fam_in(famFreq, label, n)) return UI_F_FREQ;
    if (fam_in(famView, label, n) || strncmp(label, "Antenna ", 8) == 0) return UI_F_VIEW;
    if (fam_in(famFile, label, n)) return UI_F_FILE;
    return 0;
}

void UI_FamilyFace(int x0, int y0, int x1, int y1, LCDColor c)
{
    int rad = (y1 - y0) < 14 ? 3 : 6;
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), rad, c);
}

void UI_FamilyButton(int x, int y, int w, int h, const char *label, FONTS font)
{
    LCDColor c = UI_FamilyColor(label);
    UI_ButtonSel(x, y, w, h, label, font, c ? c : UI_BTN, 0);
}

void UI_EmptyBtn(int x, int y, const char *label)
{
    LCDColor c = UI_FamilyColor(label);
    LCD_FillRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 99, y + 34), UI_BG);
    UI_FamilyFace(x + 2, y + 2, x + 97, y + 32, c ? c : UI_BTN);
}

int UI_HasHelpKey(const char *label)
{
    if (!HELP_Topic() || !label)
        return 0;
    while (*label == ' ') label++;
    if (strncmp(label, "Back", 4) == 0 && (label[4] == 0 || label[4] == ' '))
        return 1;
    return strncmp(label, "Cancel and exit", 15) == 0;
}

void UI_ButtonSel(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill, int selected)
{
    if (UI_IsHome(label))
    {
        UI_HomeButton(x + 1, y + 1, x + w - 2, y + h - 2);
        return;
    }
    if (UI_HasHelpKey(label))
    {   //2.3 : touche « ? » collée à droite de Back / Cancel and exit
        while (*label == ' ') label++;
        if (w >= 90)
        {
            int kw = h >= 34 ? 44 : 36;
            HELP_Key(HELP_Topic(), x + w - kw, y + 2, x + w - 3, y + h - 3);
            w -= kw + 1;
            if (strncmp(label, "Cancel", 6) == 0 && FONT_GetStrPixelWidth(FONT_FRAN, label) > w - 6)
                label = "Cancel";
        }
        else
            HELP_Key(HELP_Topic(), x + w + 2, y + 2, x + w + 37, y + h - 3);
    }
    if (font == FONT_FRANBIG && FONT_GetStrPixelWidth(font, label) > w - 6)
        font = FONT_FRAN;
#if UI_MAQUETTE
    {   //2.3 : bouton d'une famille de fonction : fond plein à sa couleur (sauf rouge / vert voulus par l'écran)
        LCDColor fc = UI_FamilyColor(label);
        uint32_t fr = (fill >> 16) & 0xFF, fg2 = (fill >> 8) & 0xFF, fb = fill & 0xFF;
        if (fc && !(fr > 170 && fg2 < 100 && fb < 100) && !(fg2 > 110 && fr < 110 && fb < 110))
        {
            if (font == FONT_FRANBIG && FONT_GetStrPixelWidth(font, label) > w - 8)
                font = FONT_FRAN;
            int x0 = x + 2, y0 = y + 2, x1 = x + w - 3, y1 = y + h - 3;
            if (selected)
            {
                LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 7, LCD_WHITE);
                x0 += 2; y0 += 2; x1 -= 2; y1 -= 2;
            }
            UI_FamilyFace(x0, y0, x1, y1, fc);
            int tw3 = FONT_GetStrPixelWidth(font, label), th3 = FONT_GetHeight(font);
            FONT_Write(font, LCD_WHITE, 0, x + (w - tw3) / 2, y + (h - th3) / 2, label);
            return;
        }
    }
    {
        int tw2 = FONT_GetStrPixelWidth(font, label);
        LCDColor lc = UI_ButtonFaceEx(x + 2, y + 2, x + w - 3, y + h - 3, fill, selected, w - tw2 >= 26);
        int th2 = FONT_GetHeight(font);
        FONT_Write(font, lc, 0, x + (w - tw2) / 2, y + (h - th2) / 2, label);
        return;
    }
#endif
    LCDPoint p1 = LCD_MakePoint(x + 2, y + 2), p2 = LCD_MakePoint(x + w - 3, y + h - 3);
    if (selected)
    {
        LCD_FillRoundRect(p1, p2, 7, LCD_WHITE);
        p1.x += 2; p1.y += 2; p2.x -= 2; p2.y -= 2;
    }
    LCD_FillRoundRect(p1, p2, 6, fill);
    int tw = FONT_GetStrPixelWidth(font, label);
    int th = FONT_GetHeight(font);
    FONT_Write(font, UI_LabelColor(fill), 0, x + (w - tw) / 2, y + (h - th) / 2, label);
}

void UI_Button(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill)
{
    UI_ButtonSel(x, y, w, h, label, font, fill, 0);
}

LCDColor UI_SwrColor(float swr)
{
    if (swr <= 1.5f)
        return UI_GOOD;
    if (swr <= 3.0f)
        return UI_WARN;
    return UI_BAD;
}

#if UI_MAQUETTE
void UI_Card(int x0, int y0, int x1, int y1)
{
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 6, UI_CARD);
}

void UI_Grid(int x0, int y0, int x1, int y1, int nx, int ny)
{
    LCD_FillRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), UI_BG);
    for (int i = 0; i <= nx; i++)
    {
        int x = x0 + (x1 - x0) * i / nx;
        LCD_VLine(LCD_MakePoint(x, y0), y1 - y0 + 1, (i == 0 || i == nx) ? UI_GRID2 : UI_GRID);
    }
    for (int j = 0; j <= ny; j++)
    {
        int y = y0 + (y1 - y0) * j / ny;
        LCD_HLine(LCD_MakePoint(x0, y), x1 - x0 + 1, (j == 0 || j == ny) ? UI_GRID2 : UI_GRID);
    }
}
#endif
