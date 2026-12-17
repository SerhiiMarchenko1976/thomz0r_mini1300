/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include "LCD.h"
#include "stm32f7xx_hal.h"
#include "stm32746g_discovery.h"
#include "stm32746g_discovery_lcd.h"
#include "libnsbmp.h"
#include "lodepng.h"
#include "help.h" //2.3
#include "crash.h"
#include <math.h>
#include "font.h"

#include "touch.h"
//==============================================================================
//                  Module's static functions
//==============================================================================
extern void Sleep(uint32_t);


static inline uint16_t _min(uint16_t a, uint16_t b)
{
    return a > b ? b : a;
}

static inline uint16_t _max(uint16_t a, uint16_t b)
{
    return a > b ? a : b;
}

static inline int _abs(int a)
{
    return (a < 0) ? -a : a;
}

uint16_t LCD_GetWidth(void)
{
    return BSP_LCD_GetXSize();
}

uint16_t LCD_GetHeight(void)
{
    return BSP_LCD_GetYSize();
}

void LCD_BacklightOn(void)
{
}

void LCD_BacklightOff(void)
{
}

// 2.1 : attend que le LTDC ait pris en compte le dernier changement de couche (rechargement
// pendant le retour vertical). Sans cette attente, on peut recommencer à dessiner dans la couche
// qui est encore affichée jusqu'à la fin de l'image en cours : c'était une source de scintillement.
static void LCD_WaitLayerReload(void)
{
    uint32_t t0 = HAL_GetTick();
    while ((LTDC->SRCR & (LTDC_SRCR_VBR | LTDC_SRCR_IMR)) != 0)
    {
        if ((HAL_GetTick() - t0) > 50) // une image dure ~17 ms
            break;
    }
}

void LCD_ShowActiveLayerOnly(void)
{
    uint32_t activeLayer = BSP_LCD_GetActiveLayer();
    LCD_WaitLayerReload();
    BSP_LCD_SetLayerVisible_NoReload(!activeLayer, DISABLE);
    BSP_LCD_SetLayerVisible_NoReload(activeLayer, ENABLE);
    BSP_LCD_Reload(LCD_RELOAD_VERTICAL_BLANKING);
    // pas d'attente ici : LCD_BeginFrame attend la fin du rechargement avant de toucher l'autre couche
}

// 2.1 : double tampon (page flipping) avec les deux couches LTDC.
// Couche visible = la plus haute activée (même règle que l'API HTTP /api/screen).
uint32_t LCD_GetVisibleLayer(void)
{
    return (LTDC_Layer2->CR & LTDC_LxCR_LEN) ? 1 : 0;
}

static int lcd_frame_depth = 0;

// Début d'une image : la couche cachée reçoit une copie de l'image visible (DMA2D), puis tout le
// dessin va dans cette couche cachée. Les écrans peuvent ainsi effacer et redessiner une zone sans
// que l'effacement soit jamais visible. Les appels peuvent s'imbriquer.
void LCD_BeginFrame(void)
{
    if (lcd_frame_depth++ > 0)
        return;
    LCD_WaitLayerReload();
    uint32_t visible = LCD_GetVisibleLayer();
    BSP_LCD_CopyLayer(visible, !visible);
    BSP_LCD_SelectLayer(!visible);
}

// Fin d'une image : la couche dessinée devient visible au prochain retour vertical.
int LCD_InFrame(void)
{
    return lcd_frame_depth > 0;
}

void LCD_EndFrame(void)
{
    if (lcd_frame_depth == 0)
        return;
    if (--lcd_frame_depth > 0)
        return;
    LCD_ShowActiveLayerOnly();
}

void LCD_Init(void)
{
    // Configure LCD : Only one layer is used
    BSP_LCD_Init();

    // Initialize LCD
    // 2.1 : chaque couche seule en tête de son banc SDRAM (comme l'EU1KY d'origine), voir le script de lien
    BSP_LCD_LayerDefaultInit(0, LCD_FB_START_ADDRESS);                          // banc 0
    BSP_LCD_LayerDefaultInit(1, LCD_FB_START_ADDRESS + LCD_FB_SDRAM_BANK_SIZE); // banc 1

    // Enable LCD
    BSP_LCD_DisplayOn();

    // Select background layer
    BSP_LCD_SelectLayer(0);

    // Clear the Background Layer
    BSP_LCD_Clear(LCD_COLOR_BLACK);

    // Select foreground layer
    BSP_LCD_SelectLayer(1);
    BSP_LCD_Clear(LCD_COLOR_BLACK);

    BSP_LCD_SetTransparency(0, 255);
    BSP_LCD_SetTransparency(1, 255);
}

void LCD_TurnOn(void)
{
}

void LCD_TurnOff(void)
{
}

uint32_t LCD_IsOff(void)
{
    return (0 == (LCD_BL_CTRL_GPIO_PORT->ODR & LCD_BL_CTRL_PIN));
}

void LCD_WaitForRedraw(void)
{
    if (LCD_IsOff())
        return;
    while (!(LTDC->CDSR & LTDC_CDSR_VSYNCS));
}

void LCD_FillRect(LCDPoint p1, LCDPoint p2, LCDColor color)
{
    int32_t numPixels;
    int32_t i;
    uint16_t tmp;

    if (p1.x >= LCD_GetWidth()) p1.x = LCD_GetWidth() - 1;
    if (p2.x >= LCD_GetWidth()) p2.x = LCD_GetWidth() - 1;
    if (p1.y >= LCD_GetHeight()) p1.y = LCD_GetHeight() - 1;
    if (p2.y >= LCD_GetHeight()) p2.y = LCD_GetHeight() - 1;
    //2.0: an empty rectangle (p2 before p1) gave a negative size, i.e. a huge DMA2D fill past the
    //framebuffer that overwrote the Ethernet descriptors (HardFault). Draw nothing instead.
    if (p2.x < p1.x || p2.y < p1.y)
        return;

    color |= 0xFF000000;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_FillRect(p1.x, p1.y, p2.x - p1.x + 1, p2.y - p1.y + 1);
}

//Mix c over the pixel already on screen, cov = coverage 0..255
static void LCD_BlendPixel(int x, int y, LCDColor c, uint32_t cov)
{
    if (x < 0 || y < 0 || x >= LCD_GetWidth() || y >= LCD_GetHeight() || 0 == cov)
        return;
    LCDPoint p = LCD_MakePoint(x, y);
    if (cov >= 255)
    {
        LCD_SetPixel(p, c);
        return;
    }
    LCDColor b = LCD_ReadPixel(p);
    uint32_t n = 255 - cov;
    uint32_t r = (((c >> 16) & 0xFF) * cov + ((b >> 16) & 0xFF) * n) / 255;
    uint32_t g = (((c >> 8) & 0xFF) * cov + ((b >> 8) & 0xFF) * n) / 255;
    uint32_t bl = ((c & 0xFF) * cov + (b & 0xFF) * n) / 255;
    LCD_SetPixel(p, 0xFF000000ul | (r << 16) | (g << 8) | bl);
}

//Rounded rectangle with anti-aliased corners (1.0D). fill: 1 = filled, 0 = 1-pixel outline.
//Corner pixels outside the curve keep what was on the screen.
static void LCD_RoundRectImpl(LCDPoint p1, LCDPoint p2, int r, LCDColor color, int fill)
{
    int x0 = p1.x, y0 = p1.y, x1 = p2.x, y1 = p2.y, x, y;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 1)
    {
        if (fill) LCD_FillRect(p1, p2, color); else LCD_Rectangle(p1, p2, color);
        return;
    }
    if (fill)
    {
        LCD_FillRect(LCD_MakePoint(x0 + r, y0), LCD_MakePoint(x1 - r, y1), color);
        LCD_FillRect(LCD_MakePoint(x0, y0 + r), LCD_MakePoint(x0 + r - 1, y1 - r), color);
        LCD_FillRect(LCD_MakePoint(x1 - r + 1, y0 + r), LCD_MakePoint(x1, y1 - r), color);
    }
    else
    {
        LCD_HLine(LCD_MakePoint(x0 + r, y0), w - 2 * r, color);
        LCD_HLine(LCD_MakePoint(x0 + r, y1), w - 2 * r, color);
        LCD_VLine(LCD_MakePoint(x0, y0 + r), h - 2 * r, color);
        LCD_VLine(LCD_MakePoint(x1, y0 + r), h - 2 * r, color);
    }
    //Corners: pixel (x, y) of the r x r square, distance to the arc centre
    for (y = 0; y < r; y++)
    {
        for (x = 0; x < r; x++)
        {
            float dx = (float)(r - x) - 0.5f, dy = (float)(r - y) - 0.5f;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = fill ? ((float)r - d + 0.5f) : (1.0f - fabsf(d - ((float)r - 0.5f)));
            if (cov <= 0.f)
                continue;
            uint32_t c8 = cov >= 1.f ? 255 : (uint32_t)(cov * 255.f);
            LCD_BlendPixel(x0 + x, y0 + y, color, c8);
            LCD_BlendPixel(x1 - x, y0 + y, color, c8);
            LCD_BlendPixel(x0 + x, y1 - y, color, c8);
            LCD_BlendPixel(x1 - x, y1 - y, color, c8);
        }
    }
}

void LCD_FillRoundRect(LCDPoint p1, LCDPoint p2, int r, LCDColor color)
{
    LCD_RoundRectImpl(p1, p2, r, color, 1);
}

void LCD_RoundRect(LCDPoint p1, LCDPoint p2, int r, LCDColor color)
{
    LCD_RoundRectImpl(p1, p2, r, color, 0);
}

void LCD_InvertRect(LCDPoint p1, LCDPoint p2)
{
    if (p1.x >= LCD_GetWidth()) p1.x = LCD_GetWidth() - 1;
    if (p2.x >= LCD_GetWidth()) p2.x = LCD_GetWidth() - 1;
    if (p1.y >= LCD_GetHeight()) p1.y = LCD_GetHeight() - 1;
    if (p2.y >= LCD_GetHeight()) p2.y = LCD_GetHeight() - 1;
    uint16_t x, y;
    for (x = p1.x; x <= p2.x; x++)
    {
        for (y = p1.y; y <= p2.y; y++)
        {
            BSP_LCD_DrawPixel(x, y, BSP_LCD_ReadPixel(x, y) ^ 0x00FFFFFF);
        }
    }
}

void LCD_FillAll(LCDColor c)
{
    HELP_ClearZone(); //2.3 : a new screen is drawn, its "?" button will be registered again
    c |= 0xFF000000;
    BSP_LCD_Clear(c);
}

LCDColor LCD_MakeRGB(uint8_t r, uint8_t g, uint8_t b)
{
    return LCD_RGB(r, g, b);
}

LCDPoint LCD_MakePoint(int x, int y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    LCDPoint pt = {x, y};
    return pt;
}

LCDColor LCD_ReadPixel(LCDPoint p)
{

    if (p.x >= LCD_GetWidth() || p.y >= LCD_GetHeight())
        return LCD_BLACK;
    return BSP_LCD_ReadPixel(p.x, p.y);
 }

void LCD_InvertPixel(LCDPoint p)
{
    LCDColor c = LCD_ReadPixel(p);
    LCD_SetPixel(p, (c ^ 0x00FFFFFFul) | 0xFF000000ul);
}

void LCD_SetPixel(LCDPoint p, LCDColor color)
{
    if (p.x >= LCD_GetWidth() || p.y >= LCD_GetHeight())
        return;
    BSP_LCD_DrawPixel(p.x, p.y, color | 0xFF000000ul);
}

void LCD_Rectangle(LCDPoint a, LCDPoint b, LCDColor c)
{
    c |= 0xFF000000ul;
    BSP_LCD_SetTextColor(c);
    BSP_LCD_DrawRect(a.x, a.y, b.x - a.x + 1, b.y - a.y + 1);
}

void LCD_Line(LCDPoint a, LCDPoint b, LCDColor color)
{
    if (a.x >= LCD_GetWidth())
        a.x = LCD_GetWidth() - 1;
    if (b.x >= LCD_GetWidth())
        b.x = LCD_GetWidth() - 1;
    if (a.y >= LCD_GetHeight())
        a.y = LCD_GetHeight() - 1;
    if (b.y >= LCD_GetHeight())
        b.y = LCD_GetHeight() - 1;
    color |= 0xFF000000ul;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_DrawLine(a.x, a.y, b.x, b.y);
} //LCD_Line

void LCD_VLine(LCDPoint a, uint16_t lenght, LCDColor color)
{
    if (a.x >= LCD_GetWidth())
        a.x = LCD_GetWidth() - 1;
    if (a.y >= LCD_GetHeight())
        a.y = LCD_GetHeight() - 1;
    if (lenght > LCD_GetHeight() - a.y) //2.0: never draw below the last line
        lenght = LCD_GetHeight() - a.y;
    if (0 == lenght)
        return;
    color |= 0xFF000000ul;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_DrawVLine(a.x, a.y, lenght);
} //LCD_VLine

void LCD_HLine(LCDPoint a, uint16_t lenght, LCDColor color)
{
    if (a.x >= LCD_GetWidth())
        a.x = LCD_GetWidth() - 1;
    if (a.y >= LCD_GetHeight())
        a.y = LCD_GetHeight() - 1;
    if (lenght > LCD_GetWidth() - a.x) //2.0: never wrap past the end of the line
        lenght = LCD_GetWidth() - a.x;
    if (0 == lenght)
        return;
    color |= 0xFF000000ul;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_DrawHLine(a.x, a.y, lenght);
} //LCD_HLine

void LCD_Circle(LCDPoint center, uint16_t r, LCDColor color)
{
    color |= 0xFF000000;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_DrawCircle(center.x, center.y, r);
}

void LCD_FillCircle(LCDPoint center, uint16_t r, LCDColor color)
{
    color |= 0xFF000000;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_FillCircle(center.x, center.y, r);
}

// Quadrants:
//     1 0
//     2 3
#define LCD_ArcPixel(x, y) if ((xmin <= x) && (x <= xmax)) LCD_SetPixel(LCD_MakePoint(centerx + x, centery + y), color)
static void LCD_DrawArcQuadrant(int32_t centerx, uint32_t centery, int32_t radius,
                                uint32_t quadrant, int32_t xmin, int32_t xmax, LCDColor color)
{
    int32_t x = 0;
    int32_t y = radius;
    int32_t tswitch = 3 - 2 * radius;

    while (x <= y)
    {
        if (quadrant == 0)
        {
            // arc right upper
            LCD_ArcPixel(x, -y);
            LCD_ArcPixel(y, -x);
        }
        else if (quadrant == 1)
        {
            // arc left upper
            LCD_ArcPixel(-x, -y);
            LCD_ArcPixel(-y, -x);
        }
        else if (quadrant == 2)
        {
            // arc left lower
            LCD_ArcPixel(-x, y);
            LCD_ArcPixel(-y, x);
        }
        else if (quadrant == 3)
        {
            // arc right lower
            LCD_ArcPixel(x, y);
            LCD_ArcPixel(y, x);
        }
        if (tswitch < 0)
            tswitch += (4 * x + 6);
        else
        {
            tswitch += (4 * (x - y) + 10);
            y--;
        }
        x++;
    }
}


void LCD_DrawArc(int32_t x, int32_t y, int32_t radius, float startDegrees, float endDegrees, LCDColor color)
{
    if (startDegrees < 0.f || startDegrees > endDegrees || startDegrees > 360.f || endDegrees > 360.f)
        return;

    float astart = M_PI * startDegrees / 180.f;
    float aend = M_PI * endDegrees / 180.f;

    int32_t xmax, xmin;
    if (astart <= M_PI / 2)
    {// Q0
        xmax = (int32_t)(cosf(astart) * radius);
        if (aend <= M_PI / 2)
            xmin = (int32_t)(cosf(aend) * radius);
        else
            xmin = 0;
        LCD_DrawArcQuadrant(x, y, radius, 0, xmin, xmax, color);
        if (endDegrees <= 90.f)
            return;
        astart = M_PI / 2;
    }

    if (astart <= M_PI)
    {// Q1
        xmax = (int32_t)(cosf(astart) * radius);
        if (aend <= M_PI)
            xmin = (int32_t)(cosf(aend) * radius);
        else
            xmin = -radius;
        LCD_DrawArcQuadrant(x, y, radius, 1, xmin, xmax, color);
        if (endDegrees <= 180.f)
            return;
        astart = M_PI;
    }

    if (astart <= (M_PI + M_PI / 2))
    {// Q2
        xmin = (int32_t)(cosf(astart) * radius);
        if (aend <= (M_PI + M_PI / 2))
            xmax = (int32_t)(cosf(aend) * radius);
        else
            xmax = 0;
        LCD_DrawArcQuadrant(x, y, radius, 2, xmin, xmax, color);
        if (endDegrees <= 270.f)
            return;
        astart = (M_PI + M_PI / 2);
    }

    if (astart < 2 * M_PI)
    {// Q3
        xmin = (int32_t)(cosf(astart) * radius);
        xmax = (int32_t)(cosf(aend) * radius);
        LCD_DrawArcQuadrant(x, y, radius, 3, xmin, xmax, color);
    }
}

//===================================================================
//Drawing bitmap file based on libnsbmp
//===================================================================
#define BYTES_PER_PIXEL 4
#define TRANSPARENT_COLOR 0xFFFFFFFF

static void *bitmap_create(int width, int height, unsigned int state)
{
    (void) state;  /* unused */
    return (void*)0x2003F000; // Fake: the bitmap buffer is not used
}

static unsigned char *bitmap_get_buffer(void *bitmap)
{
    return (unsigned char*)bitmap;
}

static size_t bitmap_get_bpp(void *bitmap)
{
    (void) bitmap;  /* unused */
    return BYTES_PER_PIXEL;
}

static void bitmap_destroy(void *bitmap)
{
}

static LCDPoint _bmpOrigin;

static void bitmap_putcolor(unsigned int color32, unsigned int x, unsigned int y)
{
    //DBGPRINT("LCD bmp color: 0x%08x, x: %d, y: %d\n", color32, x, y);
    uint16_t r, g, b;
    r = (uint16_t)(color32 & 0xFF);
    g = (uint16_t)((color32 & 0xFF00) >> 8);
    b = (uint16_t)((color32 & 0xFF0000) >> 16);
    LCDColor clr = LCD_RGB(r, g, b);
    LCD_SetPixel(LCD_MakePoint(_bmpOrigin.x + x, _bmpOrigin.y + y), clr);
}

static bmp_bitmap_callback_vt bitmap_callbacks =
{
    bitmap_create,
    bitmap_destroy,
    bitmap_get_buffer,
    bitmap_get_bpp,
    bitmap_putcolor
};

void LCD_DrawBitmap(LCDPoint origin, const uint8_t *bmpData, uint32_t bmpDataSize)
{
    bmp_image bmp;
    bmp_result code;
    _bmpOrigin = origin;

    bmp_create(&bmp, &bitmap_callbacks);
    code = bmp_analyse(&bmp, bmpDataSize, bmpData);
    if(code != BMP_OK)
    {
        CRASHF("bmp_analyse failed, %d\n", code);
        goto cleanup;
    }
    code = bmp_decode(&bmp);
    if(code != BMP_OK)
    {
        CRASHF("bmp_decode failed, %d\n", code);
        if(code != BMP_INSUFFICIENT_DATA)
        {
            goto cleanup;
        }
    }
cleanup:
    bmp_finalise(&bmp);
}

//2.4.4 : full screen pictures stored in the firmware as PNG (boot screen, main menu) take 2 to 10
//times less flash than the same BMP. Decoding is slow (the SDRAM is not cached: 0.17 s for the menu,
//0.37 s for the boot screen), so the last full screen picture is kept decoded in pngCache and
//drawn again with a plain copy (45 ms). LCD_PreparePng() decodes the menu while the boot screen is shown.
extern void lodepng_free(void* ptr);
static uint32_t __attribute__((section(".sdram_b1"), aligned(32))) pngCache[480 * 272];
static const uint8_t *pngCacheSrc = 0;

static int png_decode(const uint8_t *pngData, uint32_t pngDataSize, uint8_t **rgb, unsigned *w, unsigned *h)
{
    *rgb = 0;
    if (lodepng_decode24(rgb, w, h, pngData, pngDataSize) != 0 || *rgb == 0)
    {
        if (*rgb)
            lodepng_free(*rgb);
        *rgb = 0;
        CRASH("PNG decode failed");
        return 0;
    }
    return 1;
}

int LCD_PreparePng(const uint8_t *pngData, uint32_t pngDataSize)
{
    if (pngData == pngCacheSrc)
        return 1;
    //Palette pictures are decoded to their colour indices only (no RGB copy, much faster)
    LodePNGState st;
    uint8_t *idx = 0;
    unsigned w = 0, h = 0;
    lodepng_state_init(&st);
    st.decoder.color_convert = 0;
    unsigned err = lodepng_decode(&idx, &w, &h, &st, pngData, pngDataSize);
    int ok = (err == 0 && idx != 0 && w == 480 && h == 272 &&
              st.info_png.color.colortype == LCT_PALETTE && st.info_png.color.bitdepth == 8);
    if (ok)
    {
        uint32_t pal[256] = {0};
        const uint8_t *c = st.info_png.color.palette;
        for (unsigned i = 0; i < st.info_png.color.palettesize && i < 256; i++, c += 4)
            pal[i] = LCD_RGB(c[0], c[1], c[2]);
        const uint32_t *in = (const uint32_t*)idx; //4 indices per read (SDRAM is not cached)
        uint32_t *o = pngCache;
        for (uint32_t i = 0; i < 480 * 272 / 4; i++)
        {
            uint32_t v = in[i];
            o[0] = pal[v & 0xFF];
            o[1] = pal[(v >> 8) & 0xFF];
            o[2] = pal[(v >> 16) & 0xFF];
            o[3] = pal[v >> 24];
            o += 4;
        }
        pngCacheSrc = pngData;
    }
    else
        CRASH("PNG decode failed");
    if (idx)
        lodepng_free(idx);
    lodepng_state_cleanup(&st);
    return ok;
}

void LCD_DrawPng(LCDPoint origin, const uint8_t *pngData, uint32_t pngDataSize)
{
    if (origin.x == 0 && origin.y == 0 && LCD_PreparePng(pngData, pngDataSize))
    {
        BSP_LCD_CopyToActiveLayer((uint8_t*)pngCache);
        return;
    }
    uint8_t *rgb;
    unsigned w, h;
    if (!png_decode(pngData, pngDataSize, &rgb, &w, &h))
        return;
    const uint8_t *p = rgb;
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++, p += 3)
            LCD_SetPixel(LCD_MakePoint(origin.x + x, origin.y + y), LCD_RGB(p[0], p[1], p[2]));
    lodepng_free(rgb);
}

//========================================================================================================
// Display backup (to avoid redraws after running child window)
// to be used in temporary windows and pop-ups
// Uses a stack organized in the unused SDRAM as a temporary storage
//========================================================================================================
#define LCD_BUF_STACK_DEPTH 2   //Changed 2 -> 4 Version 0.4 -> 2 Version 0.7
//KD8CEC
static uint8_t __attribute__((section (".sdram_b0"))) scrBufferStack[LCD_BUF_STACK_DEPTH][480 * 272 * 4];
static uint32_t lcd_scr_stack_num = 0;

uint8_t* LCD_Push(void)
{
    if (lcd_scr_stack_num >= LCD_BUF_STACK_DEPTH)
        return 0;
    BSP_LCD_CopyActiveLayerTo(&scrBufferStack[lcd_scr_stack_num][0]);
    HELP_SaveZone(lcd_scr_stack_num); //2.3 aide : le "?" de l'�cran sauvegard� revient avec lui
    return &scrBufferStack[lcd_scr_stack_num++][0];
}

void LCD_Pop(void)
{
    if (lcd_scr_stack_num == 0)
        return;
    BSP_LCD_CopyToActiveLayer(&scrBufferStack[--lcd_scr_stack_num][0]);
    HELP_RestoreZone(lcd_scr_stack_num); //2.3 aide
}

void PixPict(unsigned int x0, unsigned int y0, char* bmp){// x0/y0 upper left corner

uint32_t col,l=0;
uint16_t sp,z;
    for(z=y0;z<272-y0;z++){// center the picture
        for(sp=x0;sp<480-x0;sp++){
            col=(bmp[l++])<<16;
            col+=(bmp[l++])<<8;
            col+=bmp[l++];
           // col*=42;//improve brigthness
            LCD_SetPixel(LCD_MakePoint(sp, z), col);
        }
    }
}

// test utilities WK:
/*
void test(unsigned char x){
char errorX[32];
sprintf(errorX, "value: %X   ", x);
FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 400, 0, errorX);
Sleep(2000);
}
void test1(unsigned char x){
char errorX[32];
sprintf(errorX, "val: %d   ", x);
FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 400, 0, errorX);
Sleep(2000);
}
void test32(uint32_t x){
char errorX[32];
sprintf(errorX, "Dat: %u   ", x);
FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 400, 0, errorX);
Sleep(2000);
}
void testStr(char* x){
char errorX[32];
sprintf(errorX, "Dat: %s   ", x);
FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 200, 0, errorX);
Sleep(2000);
}

void testMon(uint8_t*adr){
uint8_t* ad=adr;
uint16_t k;
char line[80];
for(k=0;k<8;k++){
    sprintf(line, "%X %X %X %X %X %X %X %X ", ad[0+8*k], ad[1+8*k], ad[2+8*k], ad[3+8*k], ad[4+8*k], ad[5+8*k], ad[6+8*k], ad[7+8*k]);
    FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 0, k*16, line);
    }
while (!TOUCH_IsPressed())
        Sleep(50);
while (TOUCH_IsPressed())
        Sleep(50);
}

*/

//2.3 (maquette) : trait lissé (anticrénelage) d'épaisseur w pixels, mélangé avec ce qui est déjà affiché.
static void LCD_BlendPixelF(int x, int y, LCDColor c, float a)
{
    if (x < 0 || y < 0 || x >= LCD_GetWidth() || y >= LCD_GetHeight() || a <= 0.02f)
        return;
    if (a >= 0.98f)
    {
        BSP_LCD_DrawPixel(x, y, c | 0xFF000000ul);
        return;
    }
    LCDColor b = BSP_LCD_ReadPixel(x, y);
    int ia = (int)(a * 256.f), ib = 256 - ia;
    uint32_t r = ((((c >> 16) & 0xFF) * ia) + (((b >> 16) & 0xFF) * ib)) >> 8;
    uint32_t g = ((((c >> 8) & 0xFF) * ia) + (((b >> 8) & 0xFF) * ib)) >> 8;
    uint32_t bl = (((c & 0xFF) * ia) + ((b & 0xFF) * ib)) >> 8;
    BSP_LCD_DrawPixel(x, y, 0xFF000000ul | (r << 16) | (g << 8) | bl);
}

static float lcd_cover(float lo, float hi, int p)
{   //recouvrement du pixel [p, p+1] par l'intervalle [lo, hi]
    float a = lo > (float)p ? lo : (float)p;
    float b = hi < (float)(p + 1) ? hi : (float)(p + 1);
    return b > a ? b - a : 0.f;
}

void LCD_LineAA(float x0, float y0, float x1, float y1, LCDColor c, float w)
{
    float dx = x1 - x0, dy = y1 - y0;
    int steep = fabsf(dy) > fabsf(dx);
    if (steep)
    {
        float t;
        t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
        t = dx; dx = dy; dy = t;
    }
    if (x0 > x1)
    {
        float t;
        t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
        dx = -dx; dy = -dy;
    }
    float k = (dx != 0.f) ? dy / dx : 0.f;
    float hw = 0.5f * w * sqrtf(1.f + k * k); //demi-épaisseur mesurée verticalement
    int xs = (int)floorf(x0 + 0.5f), xe = (int)floorf(x1 + 0.5f);
    for (int x = xs; x <= xe; x++)
    {
        float cy = y0 + k * ((float)x - x0) + 0.5f; //centre du trait, en coordonnées de pixel
        float lo = cy - hw, hi = cy + hw;
        for (int y = (int)floorf(lo); y <= (int)floorf(hi); y++)
        {
            float a = lcd_cover(lo, hi, y);
            if (steep)
                LCD_BlendPixelF(y, x, c, a);
            else
                LCD_BlendPixelF(x, y, c, a);
        }
    }
}
