/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include "font.h"
#include "fran.h"
#include "franbig.h"
#include "consbig.h"
#include "sdigits.h"
#include "bdigits.h"
#include "menufont.h"
#include "aafonts.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static LCDColor _fgColor = LCD_WHITE;
static LCDColor _bgColor = LCD_BLACK;
static FONTS _font = FONT_FRAN;

static void FONT_DrawByte(uint8_t byte, uint8_t nBits, LCDColor fg, uint16_t x, uint16_t y)
{
    uint8_t mask = 1;
    while (nBits--)
    {
        if (byte & mask)
            LCD_SetPixel(LCD_MakePoint(x, y), fg);
        mask <<= 1;
        x -= 1;
        if (0 == mask)
            break;
    }
}

struct _fontparams
{
    const uint8_t** pFont;
    uint8_t charHeight;
    uint8_t charSpacing;
    uint8_t antialiased; //1: 4 bits per pixel glyphs from aafonts.c (since 1.0D)
};

static void FONT_GetParams(FONTS fnt, struct _fontparams* pRes)
{
    if (0 == pRes)
    {
        return;
    }
    switch (fnt)
    {
    default:
    case FONT_FRAN:
        pRes->pFont = (const uint8_t**)aa_fran;
        pRes->charHeight = aa_fran_height;
        pRes->charSpacing = aa_fran_spacing;
        pRes->antialiased = 1;
        break;
    case FONT_FRANBIG:
        pRes->pFont = (const uint8_t**)aa_franbig;
        pRes->charHeight = aa_franbig_height;
        pRes->charSpacing = aa_franbig_spacing;
        pRes->antialiased = 1;
        break;
    case FONT_CONSBIG:
        pRes->pFont = (const uint8_t**)consbig;
        pRes->charHeight = consbig_height;
        pRes->charSpacing = consbig_spacing;
        break;
    case FONT_SDIGITS:
        pRes->pFont = (const uint8_t**)aa_sdigits; //2.3 (maquette) : Roboto lissé
        pRes->charHeight = aa_sdigits_height;
        pRes->charSpacing = aa_sdigits_spacing;
        pRes->antialiased = 1;
        break;
    case FONT_BDIGITS:
        pRes->pFont = (const uint8_t**)aa_bdigits;
        pRes->charHeight = aa_bdigits_height;
        pRes->charSpacing = aa_bdigits_spacing;
        pRes->antialiased = 1;
        break;
    case FONT_MENUS:
        pRes->pFont = (const uint8_t**)menufont;
        pRes->charHeight = menufont_height;
        pRes->charSpacing = menufont_spacing;
        break;
    }
}

uint16_t FONT_GetHeight(FONTS fnt)
{
    switch (fnt)
    {
    default:
    case FONT_FRAN:
        return aa_fran_height;
    case FONT_FRANBIG:
        return aa_franbig_height;
    case FONT_CONSBIG:
        return consbig_height;
    case FONT_SDIGITS:
        return aa_sdigits_height;
    case FONT_BDIGITS:
        return aa_bdigits_height;
    case FONT_MENUS:
        return menufont_height;
    }
    return 0;
}

int FONT_Write(FONTS fnt, LCDColor fg, LCDColor bg, uint16_t x, uint16_t y, const char* pStr)
{
    return FONT_Write_N(fnt, fg, bg, x, y, pStr, strlen(pStr));
}

//Right Align, by KD8CEC
int FONT_Write_RightAlign(FONTS fnt, LCDColor fg, LCDColor bg, uint16_t x, uint16_t y, uint16_t x2, const char* pStr)
{
    int drawX = x2 - FONT_GetStrPixelWidth(fnt, pStr);
    //DBG_Printf("x:%d, drawX:%d, targetWidth:%d, FontWidth:%d", x, drawX, targetWidth, FONT_GetStrPixelWidth(fnt, pStr));
    if (drawX < x)
        drawX = x;

    FONT_Write(fnt, fg, bg, drawX, y, pStr);
    return drawX;
}

void FONT_ClearLine(FONTS fnt, LCDColor bg, uint16_t y0)
{
    //Fill the rectangle with background color
    struct _fontparams fp = {0};
    FONT_GetParams(fnt, &fp);
    LCD_FillRect(LCD_MakePoint(0, y0), LCD_MakePoint(LCD_GetWidth()-1, y0 + fp.charHeight), bg);
}
void FONT_ClearHalfLine(FONTS fnt, LCDColor bg, uint16_t y0)// WK
{
    //Fill the rectangle with background color
    struct _fontparams fp = {0};
    FONT_GetParams(fnt, &fp);
    LCD_FillRect(LCD_MakePoint(0, y0), LCD_MakePoint(LCD_GetWidth()/2-1, y0 + fp.charHeight), bg);
}

//Mix fg over bg with alpha a (0..15)
static LCDColor FONT_Blend(LCDColor fg, LCDColor bg, uint32_t a)
{
    uint32_t na = 15 - a;
    uint32_t r = (((fg >> 16) & 0xFF) * a + ((bg >> 16) & 0xFF) * na + 7) / 15;
    uint32_t g = (((fg >> 8) & 0xFF) * a + ((bg >> 8) & 0xFF) * na + 7) / 15;
    uint32_t b = ((fg & 0xFF) * a + (bg & 0xFF) * na + 7) / 15;
    return 0xFF000000ul | (r << 16) | (g << 8) | b;
}

//Anti-aliased glyphs: width byte, then rows of 4-bit alpha values, left pixel in the high nibble.
//With bg == 0 (transparent) the glyph is blended over what is already on the screen.
static int FONT_Write_AA(const struct _fontparams* fp, LCDColor fg, LCDColor bg, uint16_t x, uint16_t y,
                         const char* pStr, int nChars)
{
    int nPrinted = 0;
    uint16_t w = LCD_GetWidth(), h = LCD_GetHeight();
    while (*pStr != '\0' && nChars--)
    {
        const uint8_t* p = fp->pFont[(uint8_t)*pStr];
        uint32_t cw = p[0];
        uint32_t bpl = (cw + 1) / 2;
        uint32_t row, col;
        if ((x + cw) > w)
            return nPrinted;
        ++p;
        for (row = 0; row < fp->charHeight && (y + row) < h; row++, p += bpl)
        {
            for (col = 0; col < cw; col++)
            {
                uint32_t a = (col & 1) ? (p[col >> 1] & 0x0F) : (p[col >> 1] >> 4);
                if (0 == a)
                    continue;
                LCDPoint pt = LCD_MakePoint(x + col, y + row);
                if (15 == a)
                    LCD_SetPixel(pt, fg);
                else
                    LCD_SetPixel(pt, FONT_Blend(fg, bg ? bg : LCD_ReadPixel(pt), a));
            }
        }
        ++nPrinted;
        x += cw + fp->charSpacing;
        ++pStr;
    }
    return nPrinted;
}

int FONT_Write_N(FONTS fnt, LCDColor fg, LCDColor bg, uint16_t x, uint16_t y, const char* pStr, int nChars)
{
    int nPrinted = 0;
    struct _fontparams fp = {0};
    uint8_t ch;

    FONT_GetParams(fnt, &fp);

    if (fp.antialiased)
    {
        if (0 != bg)
            LCD_FillRect(LCD_MakePoint(x, y), LCD_MakePoint(x + FONT_GetStrPixelWidth(fnt, pStr), y + fp.charHeight), bg);
        return FONT_Write_AA(&fp, fg, bg, x, y, pStr, nChars);
    }

    //Fill the rectangle with background color
    if (0 != bg)
        LCD_FillRect(LCD_MakePoint(x, y), LCD_MakePoint(x + FONT_GetStrPixelWidth(fnt, pStr), y + fp.charHeight), bg);

    while (*pStr != '\0' && nChars--)
    {
        uint32_t charIndex = (uint8_t)*pStr;
        const uint8_t* pCharData = fp.pFont[charIndex];
        uint8_t charWidth = pCharData[0];
        uint8_t charWidthCurrent;
        uint16_t yCurr;
        uint8_t lines = fp.charHeight;

        if ((x + charWidth) > LCD_GetWidth())
        {
            return nPrinted;
        }
        ++pCharData; // Now points to data beginning

        yCurr = y;
        while (lines--)
        {
            charWidthCurrent  = charWidth;
            while (charWidthCurrent)
            {
                //First byte is right part of the character bitmap
                uint8_t currByteWidth;

                currByteWidth = charWidthCurrent >= 8 ? 8 : charWidthCurrent;
                ch = *pCharData++;
                if (0 != ch) //Don't draw empty byte
                    FONT_DrawByte(ch, currByteWidth, fg, x + charWidthCurrent, yCurr);
                if (charWidthCurrent >= 8)
                    charWidthCurrent -= 8;
                else
                    charWidthCurrent = 0;
            }
            yCurr++;
        }
        ++nPrinted;

        if (*++pStr == '\0')
            break;
        x = x + charWidth + fp.charSpacing;
    } //while(*pStr != '\0')
    return nPrinted;
}

void FONT_SetAttributes(FONTS fnt, LCDColor fg, LCDColor bg)
{
    _fgColor = fg;
    _bgColor = bg;
    _font = fnt;
}

static char tmpBuf[256];

int FONT_Printf(uint16_t x, uint16_t y, const char *fmt, ...)
{

    int np = 0;
    va_list ap;
    va_start (ap, fmt);
    np = vsnprintf(tmpBuf, sizeof(tmpBuf), fmt, ap);
    if (np < 0)
        tmpBuf[0] = '\0';
    va_end(ap);
    return FONT_Write(_font, _fgColor, _bgColor, x, y, tmpBuf);
}

int FONT_Print(FONTS fnt, LCDColor fg, LCDColor bg, uint16_t x, uint16_t y, const char *fmt, ...)
{
    int np = 0;
    va_list ap;
    va_start (ap, fmt);
    np = vsnprintf(tmpBuf, sizeof(tmpBuf), fmt, ap);
    if (np < 0)
        tmpBuf[0] = '\0';
    va_end(ap);
    return FONT_Write(fnt, fg, bg, x, y, tmpBuf);
}

int FONT_GetStrPixelWidth(FONTS fnt, const char* pStr)
{
    int w = 0;
    struct _fontparams fp = {0};

    if (0 == pStr)
        return 0;

    FONT_GetParams(fnt, &fp);

    while (*pStr != '\0')
    {
        uint32_t charIndex = (uint8_t)*pStr;
        const uint8_t* pCharData = fp.pFont[charIndex];
        w += pCharData[0];
        if (*++pStr == '\0')
            break;
        w += fp.charSpacing;
    }
    return w;
}
