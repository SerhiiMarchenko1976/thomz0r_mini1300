#include "textbox.h"
#include "LCD.h"
#include "touch.h"
#include "config.h"
#include "uitheme.h"
#include "help.h"
#include <string.h>

//TODO: make it more portable
#define IS_IN_RAM(ptr) ((uint32_t)ptr >= 0x20000000)

extern void Sleep(uint32_t);

static uint8_t TEXTBOX_repeats;

//==========================================================================================
// Modern buttons: text boxes with a border are drawn as buttons; the touch areas are unchanged.
// 1.0D: rounded; 1.0E: cyberpunk; 1.0F: theme A (mac/menu/style.py): filled rounded buttons,
// vivid flat colours instead of pure primaries, black becomes blue grey.
//==========================================================================================
#define BTN_RADIUS 6

static LCDColor TB_Soften(LCDColor c)
{
    switch (c | 0xFF000000ul)
    {
    case LCD_BLACK:  return UI_BTN;
    case LCD_RGB(0, 0, 64): return UI_BTN; //2.0: the old navy menu buttons
    case LCD_RED:    return LCD_RGB(244, 67, 54);
    case LCD_GREEN:  return LCD_RGB(67, 160, 71);
    case LCD_BLUE:   return LCD_RGB(33, 150, 243);
    case LCD_YELLOW: return LCD_RGB(255, 193, 7);
    case LCD_PURPLE: return LCD_RGB(156, 39, 176);
    case LCD_CYAN:   return LCD_RGB(0, 188, 212);
    default:         return c | 0xFF000000ul;
    }
}

static void TB_DrawButton(TEXTBOX_t* b)
{
    if ((0 == b->width || 0 == b->height) && IS_IN_RAM(b))
    {
        b->width = FONT_GetStrPixelWidth(b->font, b->text);
        b->height = FONT_GetHeight(b->font);
    }
    if (UI_IsHome(b->text))
    {   //2.3 : même bouton Home partout
        UI_HomeButton(b->x0, b->y0, b->x0 + b->width, b->y0 + b->height);
        return;
    }
    if (UI_HasHelpKey(b->text))
    {   //2.3 : Back / Cancel and exit + touche « ? » (sujet d'aide de l'écran)
        UI_ButtonSel(b->x0, b->y0, b->width + 1, b->height + 1, b->text, b->font, TB_Soften(b->bgcolor), 0);
        return;
    }
#if UI_MAQUETTE
    if (UI_FamilyColor(b->text))
    {   //2.3 : couleur de la famille de fonction (UI_ButtonSel garde le rouge / vert voulus par l'écran)
        UI_ButtonSel(b->x0 - 1, b->y0 - 1, b->width + 3, b->height + 3, b->text, b->font, TB_Soften(b->bgcolor), 0);
        return;
    }
#endif
    LCDColor fill = TB_Soften(b->bgcolor);
#if UI_MAQUETTE
    //2.3 (maquette) : bouton sobre (voir UI_ButtonFace), même zone de toucher
    int room = b->center && (int)b->width - FONT_GetStrPixelWidth(b->font, b->text) >= 22;
    LCDColor face = UI_ButtonFaceEx(b->x0, b->y0, b->x0 + b->width, b->y0 + b->height, fill, 0, room);
#else
    LCD_FillRoundRect(LCD_MakePoint(b->x0, b->y0), LCD_MakePoint(b->x0 + b->width, b->y0 + b->height), BTN_RADIUS, fill);
#endif
    int x = b->x0, y = b->y0;
    FONTS fnt = b->font;
    //2.1: a label wider than its button was not drawn at all (negative x), e.g. "Ham Bands" in Find Freq.
    //   A few pixels over the edge are fine (they were always drawn that way, e.g. "Frequency").
    if (b->width && FONT_GetStrPixelWidth(fnt, b->text) > (int)b->width + 8 && fnt == FONT_FRANBIG)
        fnt = FONT_FRAN;
    if (b->center)
    {
        x = (int)b->x0 + (int)b->width / 2 - FONT_GetStrPixelWidth(fnt, b->text) / 2;
        y = (int)b->y0 + (int)b->height / 2 - FONT_GetHeight(fnt) / 2;
        if (x < 0)
            x = 0;
    }
    LCDColor fg = b->fgcolor | 0xFF000000ul;
    if (fg == LCD_YELLOW) //2.0: the old yellow labels become white (or dark on light fills)
    {
        uint32_t r = (fill >> 16) & 0xFF, g = (fill >> 8) & 0xFF, bl = fill & 0xFF;
        fg = (r * 299 + g * 587 + bl * 114) > 150000 ? LCD_RGB(20, 22, 28) : LCD_WHITE;
    }
#if UI_MAQUETTE
    {   //2.3 (maquette) : libellé lisible sur le nouveau fond (les couleurs vives et le noir deviennent blanc)
        uint32_t r = (fg >> 16) & 0xFF, g = (fg >> 8) & 0xFF, bl = fg & 0xFF;
        int sat = (int)(r > g ? (r > bl ? r : bl) : (g > bl ? g : bl)) - (int)(r < g ? (r < bl ? r : bl) : (g < bl ? g : bl));
        if (face == LCD_RGB(20, 22, 28) || sat > 120 || (r * 299 + g * 587 + bl * 114) < 90000)
            fg = face;
    }
#endif
    FONT_Write(fnt, fg, 0, x, y, b->text); //transparent: keeps the rounded corners of auto-sized buttons
}
static  void* TEXTBOX_previous;


void TEXTBOX_InitContext(TEXTBOX_CTX_t* ctx)
{
    ctx->start = 0;
    TEXTBOX_repeats=0;// 5 times slow, then rapid
    TEXTBOX_previous=0;
}

TEXTBOX_t* TEXTBOX_Find(TEXTBOX_CTX_t *ctx, uint32_t idx)
{
    if (0 == ctx)
        return 0;
    TEXTBOX_t* pbox = ctx->start;
    uint32_t ctr = 0;
    if (0 == pbox)
        return 0;
    else
    {
        while (0 != pbox)
        {
            if (ctr == idx)
                return pbox;
            pbox = pbox->next;
            ctr++;
        }
    }
    return 0;

}

//Returns textbox ID in context
uint32_t TEXTBOX_Append(TEXTBOX_CTX_t* ctx, TEXTBOX_t* hbox)
{
    TEXTBOX_t* pbox = ctx->start;
    uint32_t idx = 0;
    if (0 == pbox)
        ctx->start = hbox;
    else
    {
        while (0 != pbox->next)
        {
            pbox = pbox->next;
            idx++;
        }
        if (IS_IN_RAM(pbox))
            pbox->next = hbox;
        if (IS_IN_RAM(hbox))
            hbox->next = 0;
        idx++;
    }
    if (TEXTBOX_TYPE_TEXT == hbox->type)
    {
        if ( IS_IN_RAM(hbox) && 0 == hbox->width)
            hbox->width = FONT_GetStrPixelWidth(hbox->font, hbox->text);
        if ( IS_IN_RAM(hbox) && 0 == hbox->height)
            hbox->height = FONT_GetHeight(hbox->font);
    }
    return idx;
}

void TEXTBOX_Clear(TEXTBOX_CTX_t *ctx, uint32_t idx)
{
    TEXTBOX_t *tb = TEXTBOX_Find(ctx, idx);
    if (0 == tb)
        return;
    if (TEXTBOX_TYPE_HITRECT == tb->type)
        return;
    LCD_FillRect(LCD_MakePoint(tb->x0, tb->y0),
                 LCD_MakePoint(tb->x0 + tb->width, tb->y0 + tb->height),
                 tb->bgcolor);
}

void TEXTBOX_SetText(TEXTBOX_CTX_t *ctx, uint32_t idx, const char* txt)
{
    if (0 == ctx || 0 == txt)
        return;
    TEXTBOX_t *tb = TEXTBOX_Find(ctx, idx);
    if (0 == tb)
        return;
    if (TEXTBOX_TYPE_TEXT != tb->type)
        return;
    if (tb->border)
    {
        tb->text = txt;
        TB_DrawButton(tb);
        return;
    }
    TEXTBOX_Clear(ctx, idx);
    tb->text = txt;
    if(IS_IN_RAM(tb)){
        tb->width = FONT_GetStrPixelWidth(tb->font, tb->text);
        tb->height = FONT_GetHeight(tb->font);
        FONT_Write(tb->font, tb->fgcolor, tb->bgcolor, tb->x0, tb->y0, tb->text);
    }
    else{
        int x,y;
        if (tb->center){
            int h = FONT_GetHeight(tb->font);
            y = (int)tb->y0 + (int)tb->height / 2  - h / 2;
            int w = FONT_GetStrPixelWidth(tb->font, tb->text);
            x = (int)tb->x0 + (int)tb->width / 2  - w / 2;
        }
        else {
            x=(int)tb->x0;
            y=(int)tb->y0;
        }
        FONT_Write(tb->font, tb->fgcolor, tb->bgcolor, x, y, tb->text);
    }
    if (tb->border)
    {
        LCD_Rectangle(LCD_MakePoint(tb->x0, tb->y0),
                      LCD_MakePoint(tb->x0 + tb->width, tb->y0 + tb->height),
                      tb->fgcolor);
    }
}

#include "bitmaps/bitmaps.h"

void TEXTBOX_DrawContext(TEXTBOX_CTX_t *ctx)
{
    TEXTBOX_t* pbox = ctx->start;
    while (pbox)
    {
        if (TEXTBOX_TYPE_TEXT == pbox->type && pbox->border)
        {
            TB_DrawButton(pbox);
        }
        else if (TEXTBOX_TYPE_TEXT == pbox->type)
        {
            if (0 != pbox->width)
            {
                LCD_FillRect(LCD_MakePoint(pbox->x0, pbox->y0),
                             LCD_MakePoint(pbox->x0 + pbox->width, pbox->y0 + pbox->height),
                             pbox->bgcolor);
            }
            else
            {
                if (IS_IN_RAM(pbox))
                {
                    pbox->width = FONT_GetStrPixelWidth(pbox->font, pbox->text);
                    pbox->height = FONT_GetHeight(pbox->font);
                }
            }
            if (pbox->center && pbox->width && pbox->height)
            {
                int h = FONT_GetHeight(pbox->font);
                int w = FONT_GetStrPixelWidth(pbox->font, pbox->text);
                int x = (int)pbox->x0 + (int)pbox->width / 2  - w / 2;
                int y = (int)pbox->y0 + (int)pbox->height / 2  - h / 2;
                FONT_Write(pbox->font, pbox->fgcolor, pbox->bgcolor, x, y, pbox->text);
            }
            else
                FONT_Write(pbox->font, pbox->fgcolor, pbox->bgcolor, pbox->x0, pbox->y0, pbox->text);
            if (pbox->border)
            {
                LCD_Rectangle(LCD_MakePoint(pbox->x0, pbox->y0),
                              LCD_MakePoint(pbox->x0 + pbox->width, pbox->y0 + pbox->height),
                              pbox->fgcolor);
            }
        }
        else if (TEXTBOX_TYPE_BMP == pbox->type)
        {
            LCD_DrawBitmap(LCD_MakePoint(pbox->x0, pbox->y0), pbox->bmp, 3430);

            /*
            if (pbox->border)
            {
                LCD_Rectangle(LCD_MakePoint(pbox->x0, pbox->y0),
                              LCD_MakePoint(pbox->x0 + pbox->width, pbox->y0 + pbox->height),
                              pbox->fgcolor);
            }
            */
        }
        pbox = pbox->next;
    }
}

uint32_t TEXTBOX_HitTest(TEXTBOX_CTX_t *ctx)
{
    LCDPoint coord;

    if (!TOUCH_Poll(&coord)){// no touch
        TEXTBOX_previous=0;
        TEXTBOX_repeats=0;
        return 0;
    }
    TEXTBOX_t* pbox = ctx->start;
    while (pbox)
    {
        if (TEXTBOX_TYPE_TEXT == pbox->type)
        {
            if (0 == pbox->width && IS_IN_RAM(pbox))
                pbox->width = FONT_GetStrPixelWidth(pbox->font, pbox->text);
            if (0 == pbox->height && IS_IN_RAM(pbox))
                pbox->height = FONT_GetHeight(pbox->font);
        }
        if (coord.x >= pbox->x0 && coord.x < pbox->x0 + pbox->width)
        {
            if (coord.y >= pbox->y0 && coord.y < pbox->y0 + pbox->height)
            {
                //Execute hit callback
                if(BeepOn1==1){
                    UB_TIMER2_Init_FRQ(880);
                    UB_TIMER2_Start();
                    Sleep(100);
                    UB_TIMER2_Stop();
                }
                if (pbox->cb)
                {
                    if (pbox->cbparam)
                    {
                        ((void(*)(const TEXTBOX_t*))pbox->cb)(pbox);
                    }
                    else
                        pbox->cb();
                }
                if (pbox->nowait)
                {
                    if(TEXTBOX_repeats<5){      //  WK
                        TEXTBOX_previous=pbox;
                        TEXTBOX_repeats++;
                        Sleep(400);
                        return 0;
                    }
                    if(pbox==TEXTBOX_previous){
                        if(TEXTBOX_repeats>=5){
                            Sleep(pbox->nowait);
                            return 0;
                        }
                    }
                }

                else {
                    Sleep(400); // WK
                }
                //Invert text colors while touch is pressed
                LCD_InvertRect(LCD_MakePoint(pbox->x0, pbox->y0), LCD_MakePoint(pbox->x0 + pbox->width, pbox->y0 + pbox->height));
                //Wait for touch release
               // while (TOUCH_IsPressed());// WK
                //Restore textbox colors
                LCD_InvertRect(LCD_MakePoint(pbox->x0, pbox->y0), LCD_MakePoint(pbox->x0 + pbox->width, pbox->y0 + pbox->height));
                return 1;
            }
        }
        pbox = pbox->next;
    }
    return 0;
}
