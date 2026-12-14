/*
 *   Theme A helpers for the sub-screens (2.0), see uitheme.h
 */
#include "uitheme.h"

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

void UI_ButtonSel(int x, int y, int w, int h, const char* label, FONTS font, LCDColor fill, int selected)
{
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
