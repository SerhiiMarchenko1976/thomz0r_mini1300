/*
 *   2.3 : on-screen help, see help.h.
 *
 *   File format (/HELP/<LANG>/<TOPIC>.TXT, UTF-8, converted to Windows-1252 for the fonts):
 *     # Title             first line: page title
 *     ## Heading          heading (blue)
 *     - item              bullet
 *     [img:NAME.PNG]      picture (PNG from the same folder, 476 x 190 max), centred
 *     ---                 new page
 *     (empty line)        small gap
 *     anything else       paragraph, wrapped to the screen width; long text flows to the next pages
 *   /HELP/<LANG>/LANG.TXT : first line = name of the language shown on the language button.
 */
#include <stdio.h>
#include <string.h>
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "ff.h"
#include "config.h"
#include "uitheme.h"
#include "help.h"
#include "lodepng.h"

extern void Sleep(uint32_t);
extern uint8_t bmpFileBuffer[];          //screenshot.c, 391734 bytes in SDRAM
extern void lodepng_free(void* ptr);

#define HELP_DIR   "/HELP"
#define BODY_Y0    42
#define BODY_Y1    232
#define LINE_H     17
#define MAXLANG    8
#define HBUF_SIZE  24576

static char __attribute__((section(".user_sdram"))) hbuf[HBUF_SIZE];
static const char *zTopic = 0;
static int zx0, zy0, zx1, zy1;
static int inHelp = 0;

static char langs[MAXLANG][9];
static int nlangs, curlang;
static char langName[24];
static char title[64];

//---------------------------------------------------------------------------------------------
void HELP_ClearZone(void)
{
    if (!inHelp)
        zTopic = 0;
}

static const char *sTopic[2];
static int sz[2][4];

void HELP_SaveZone(int level)
{
    if (level < 0 || level > 1) return;
    sTopic[level] = zTopic;
    sz[level][0] = zx0; sz[level][1] = zy0; sz[level][2] = zx1; sz[level][3] = zy1;
}

void HELP_RestoreZone(int level)
{
    if (level < 0 || level > 1) return;
    zTopic = sTopic[level];
    zx0 = sz[level][0]; zy0 = sz[level][1]; zx1 = sz[level][2]; zy1 = sz[level][3];
}

void HELP_ButtonS(const char *topic, int x, int y, int size)
{
    int r = size / 2 - 1, m = size >= 26 ? 4 : 1; //touch area slightly larger than the button
    LCD_FillRoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + size - 1, y + size - 1), r, UI_BTN);
    LCD_RoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + size - 1, y + size - 1), r, UI_ACCENT);
    int w = FONT_GetStrPixelWidth(FONT_FRAN, "?");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, x + size / 2 - w / 2, y + size / 2 - 8, "?");
    zTopic = topic;
    zx0 = x - m; zy0 = y - m; zx1 = x + size - 1 + m; zy1 = y + size - 1 + m;
}

static const char *pTopic = 0;

void HELP_SetTopic(const char *topic)
{
    pTopic = topic;
}

const char *HELP_Topic(void)
{
    return pTopic;
}

void HELP_Key(const char *topic, int x0, int y0, int x1, int y1)
{
    if (!topic)
        return;
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 6, UI_BTN);
    LCD_RoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 6, UI_ACCENT);
    FONTS f = (y1 - y0 >= 30 && x1 - x0 >= 26) ? FONT_FRANBIG : FONT_FRAN;
    int w = FONT_GetStrPixelWidth(f, "?"), h = FONT_GetHeight(f);
    FONT_Write(f, UI_TEXT1, 0, (x0 + x1 + 1) / 2 - w / 2, (y0 + y1 + 1) / 2 - h / 2, "?");
    zTopic = topic;
    zx0 = x0; zy0 = y0; zx1 = x1; zy1 = y1;
}

void HELP_BarButton(const char *topic, int x, int y, int w, int h)
{
    HELP_Key(topic, x + 1, y + 1, x + w - 2, y + h - 2);
}

void HELP_Button(const char *topic, int x, int y)
{
    HELP_ButtonS(topic, x, y, 28);
}

void HELP_HeaderButton(const char *topic, int x1, int h)
{
    HELP_Button(topic, x1 - 32, (h - 28) / 2);
}

int HELP_TouchHook(int x, int y)
{
    if (inHelp || zTopic == 0 || LCD_InFrame())
        return 0;
    if (x < zx0 || x > zx1 || y < zy0 || y > zy1)
        return 0;
    HELP_Show(zTopic);
    return 1;
}

//---------------------------------------------------------------------------------------------
//Languages = folders of /HELP with a short name (EN, FR, DE...)
static void scan_langs(void)
{
    DIR dir;
    FILINFO fno;
    nlangs = 0;
    if (f_opendir(&dir, HELP_DIR) != FR_OK)
        return;
    while (nlangs < MAXLANG && f_readdir(&dir, &fno) == FR_OK && fno.fname[0])
    {
        if ((fno.fattrib & AM_DIR) && fno.fname[0] != '.' && strlen(fno.fname) <= 8)
            strcpy(langs[nlangs++], fno.fname);
    }
    f_closedir(&dir);
}

static uint32_t lang_code(const char *s)
{
    uint32_t c = 0;
    for (int i = 0; i < 4 && s[i]; i++)
        c |= (uint32_t)(uint8_t)s[i] << (8 * i);
    return c;
}

static void pick_lang(void)
{
    uint32_t want = CFG_GetParam(CFG_PARAM_HELP_LANG);
    curlang = -1;
    for (int i = 0; i < nlangs; i++)
        if (lang_code(langs[i]) == want)
            curlang = i;
    for (int i = 0; curlang < 0 && i < nlangs; i++)
        if (strcmp(langs[i], "EN") == 0)
            curlang = i;
    if (curlang < 0 && nlangs)
        curlang = 0;
}

//UTF-8 -> Windows-1252, in place. Returns the new length.
static int to_cp1252(char *s, int n)
{
    int o = 0;
    for (int i = 0; i < n;)
    {
        uint8_t c = (uint8_t)s[i];
        uint32_t u;
        int len;
        if (c < 0x80) { u = c; len = 1; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < n) { u = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); len = 2; }
        else if ((c & 0xF0) == 0xE0 && i + 2 < n) { u = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); len = 3; }
        else if ((c & 0xF8) == 0xF0 && i + 3 < n) { u = '?'; len = 4; }
        else { u = c; len = 1; } //not UTF-8: keep the byte (file already in Windows-1252)
        i += len;
        if (u == '\r')
            continue;
        uint8_t b;
        if (u < 0x80 || (u >= 0xA0 && u <= 0xFF)) b = (uint8_t)u;
        else switch (u)
        {
            case 0x20AC: b = 0x80; break; case 0x2026: b = 0x85; break; case 0x2018: b = 0x91; break;
            case 0x2019: b = 0x92; break; case 0x201C: b = 0x93; break; case 0x201D: b = 0x94; break;
            case 0x2022: b = 0x95; break; case 0x2013: b = 0x96; break; case 0x2014: b = 0x97; break;
            case 0x0152: b = 0x8C; break; case 0x0153: b = 0x9C; break; case 0x2122: b = 0x99; break;
            case 0x202F: case 0x2009: b = ' '; break;
            case 0x2192: b = '>'; break;  //arrow
            case 0x2126: b = 'O'; break;  //Ohm sign (no glyph)
            default: b = '?'; break;
        }
        s[o++] = (char)b;
    }
    s[o] = 0;
    return o;
}

//Loads /HELP/<lang>/<name>.TXT into hbuf. Returns 1 if found.
static int load_file(const char *lang, const char *name)
{
    char path[40];
    FIL f;
    UINT br = 0;
    snprintf(path, sizeof(path), HELP_DIR "/%s/%s.TXT", lang, name);
    if (f_open(&f, path, FA_READ) != FR_OK)
        return 0;
    FRESULT r = f_read(&f, hbuf, HBUF_SIZE - 1, &br);
    f_close(&f);
    if (r != FR_OK)
        return 0;
    to_cp1252(hbuf, (int)br);
    return 1;
}

static void load_lang_name(void)
{
    strcpy(langName, curlang >= 0 ? langs[curlang] : "-");
    if (curlang >= 0 && load_file(langs[curlang], "LANG"))
    {
        char *e = strchr(hbuf, '\n');
        if (e) *e = 0;
        if (hbuf[0] && strlen(hbuf) < sizeof(langName))
            strcpy(langName, hbuf);
    }
}

//PNG size from its header (IHDR), without decoding
static int png_size(const char *lang, const char *name, unsigned *w, unsigned *h)
{
    char path[48];
    FIL f;
    UINT br = 0;
    uint8_t hd[24];
    snprintf(path, sizeof(path), HELP_DIR "/%s/%s", lang, name);
    if (f_open(&f, path, FA_READ) != FR_OK)
        return 0;
    f_read(&f, hd, 24, &br);
    f_close(&f);
    if (br < 24 || hd[1] != 'P' || hd[2] != 'N' || hd[3] != 'G')
        return 0;
    *w = ((unsigned)hd[16] << 24) | ((unsigned)hd[17] << 16) | ((unsigned)hd[18] << 8) | hd[19];
    *h = ((unsigned)hd[20] << 24) | ((unsigned)hd[21] << 16) | ((unsigned)hd[22] << 8) | hd[23];
    return *w > 0 && *h > 0 && *w <= 476 && *h <= (BODY_Y1 - BODY_Y0);
}

static void draw_png(const char *lang, const char *name, int x0, int y0)
{
    char path[48];
    FIL f;
    UINT br = 0;
    unsigned w, h;
    uint8_t *out = 0;
    snprintf(path, sizeof(path), HELP_DIR "/%s/%s", lang, name);
    if (f_open(&f, path, FA_READ) != FR_OK)
        return;
    if (f_size(&f) >= 391734)
    {
        f_close(&f);
        return;
    }
    f_read(&f, bmpFileBuffer, f_size(&f), &br);
    f_close(&f);
    if (lodepng_decode24(&out, &w, &h, bmpFileBuffer, br) != 0 || out == 0)
        return;
    const uint8_t *p = out;
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++, p += 3)
            if (x0 + (int)x < 480 && y0 + (int)y < BODY_Y1)
                LCD_SetPixel(LCD_MakePoint(x0 + x, y0 + y), LCD_RGB(p[0], p[1], p[2]));
    lodepng_free(out);
}

static int text_w(FONTS f, const char *s, int n)
{
    char t[160];
    if (n > 159) n = 159;
    memcpy(t, s, n);
    t[n] = 0;
    return FONT_GetStrPixelWidth(f, t);
}

//Lays the text out page by page; draws page `want` (or nothing if want < 0). Returns the page count.
static int layout(const char *lang, const char *txt, int want)
{
    int page = 0, y = BODY_Y0;
    const char *s = txt;
    char t[160];
    while (*s)
    {
        const char *e = strchr(s, '\n');
        int n = e ? (int)(e - s) : (int)strlen(s);
        const char *next = e ? e + 1 : s + n;
        if (n >= 2 && s[0] == '#' && s[1] == ' ')
            ; //title, shown in the header
        else if (n >= 3 && strncmp(s, "---", 3) == 0)
        {
            if (y > BODY_Y0) { page++; y = BODY_Y0; }
        }
        else if (n == 0)
            y += 8;
        else if (n > 6 && strncmp(s, "[img:", 5) == 0 && s[n - 1] == ']')
        {
            char name[16];
            unsigned w, h;
            int m = n - 6 < 15 ? n - 6 : 15;
            memcpy(name, s + 5, m);
            name[m] = 0;
            if (png_size(lang, name, &w, &h))
            {
                if (y + (int)h > BODY_Y1 && y > BODY_Y0) { page++; y = BODY_Y0; }
                if (page == want)
                    draw_png(lang, name, (480 - (int)w) / 2, y);
                y += h + 6;
            }
        }
        else
        {
            int indent = 0, head = 0;
            LCDColor col = UI_TEXT1;
            if (n >= 3 && s[0] == '#' && s[1] == '#' && s[2] == ' ') { s += 3; n -= 3; head = 1; col = UI_ACCENT; }
            else if (n >= 2 && s[0] == '-' && s[1] == ' ') { s += 2; n -= 2; indent = 16; }
            if (head && y > BODY_Y0) y += 4;
            if (head && y + 2 * LINE_H > BODY_Y1) { page++; y = BODY_Y0; } //no heading alone at the bottom
            int first = 1;
            while (n > 0)
            {
                //longest prefix that fits, cut at a space
                int maxw = 468 - indent, cut = n, last = -1;
                for (int i = 1; i <= n && i < 150; i++)
                {
                    if (i == n || s[i] == ' ')
                    {
                        if (text_w(FONT_FRAN, s, i) > maxw) break;
                        last = i;
                    }
                }
                if (last > 0) cut = last;
                else if (cut > 60) cut = 60;
                if (y + LINE_H > BODY_Y1) { page++; y = BODY_Y0; }
                if (page == want)
                {
                    memcpy(t, s, cut);
                    t[cut] = 0;
                    if (indent && first)
                        FONT_Write(FONT_FRAN, UI_ACCENT, 0, 8, y, "\x95");
                    FONT_Write(FONT_FRAN, col, 0, 6 + indent, y, t);
                }
                first = 0;
                y += LINE_H;
                s += cut; n -= cut;
                while (n > 0 && *s == ' ') { s++; n--; }
            }
        }
        s = next;
    }
    return page + 1;
}

//---------------------------------------------------------------------------------------------
static const char *const missing[] = {
    "Help pages are stored on the SD card, one package per language.",
    "",
    "1. Download a help package (help-en.zip, help-fr.zip...) from the",
    "   Releases page of github.com/thomz0r/mini1300-firmware",
    "2. Unzip it at the root of the SD card: you get /HELP/EN, /HELP/FR...",
    "   (copy with a card reader, or with Settings > USB Transfer).",
    "3. Put the card back in the analyzer. Choose the language in",
    "   Settings > Help (the list shows the folders found in /HELP).",
    0
};

#define BTN_Y 236
static void draw_bar(int page, int npages, int haslang)
{
    char s[16];
    LCD_FillRect(LCD_MakePoint(0, BTN_Y), LCD_MakePoint(479, 271), UI_BG);
    UI_Button(0, BTN_Y, 96, 36, "Close", FONT_FRAN, UI_EXIT);
    if (haslang)
        UI_Button(100, BTN_Y, 140, 36, langName, FONT_FRAN, UI_BTN);
    if (npages > 1)
    {
        UI_Button(300, BTN_Y, 70, 36, "<", FONT_FRANBIG, page > 0 ? UI_BTN : UI_CARD);
        sprintf(s, "%d/%d", page + 1, npages);
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 390 - FONT_GetStrPixelWidth(FONT_FRAN, s) / 2, BTN_Y + 10, s);
        UI_Button(410, BTN_Y, 70, 36, ">", FONT_FRANBIG, page + 1 < npages ? UI_BTN : UI_CARD);
    }
}

void HELP_Show(const char *topic)
{
    if (inHelp)
        return;
    if (LCD_Push() == 0)
        return; //no room to save the screen
    inHelp = 1;
    int page = 0;
    for (;;)
    {
        //(re)load: language, file
        scan_langs();
        pick_lang();
        load_lang_name();
        int found = 0;
        const char *lang = curlang >= 0 ? langs[curlang] : "";
        if (curlang >= 0)
            found = load_file(lang, topic);
        if (!found && curlang >= 0 && strcmp(lang, "EN") != 0)
        {
            for (int i = 0; i < nlangs && !found; i++)
                if (strcmp(langs[i], "EN") == 0 && load_file("EN", topic))
                {
                    lang = "EN";
                    found = 1;
                }
        }
        title[0] = 0;
        if (found && hbuf[0] == '#' && hbuf[1] == ' ')
        {
            const char *e = strchr(hbuf, '\n');
            int n = e ? (int)(e - hbuf) - 2 : (int)strlen(hbuf) - 2;
            if (n > 40) n = 40;
            memcpy(title, hbuf + 2, n);
            title[n] = 0;
        }
        if (!title[0])
            strcpy(title, found ? topic : (nlangs ? "Help" : "Help is not installed"));

        int npages = found ? layout(lang, hbuf, -1) : 1;
        if (page >= npages) page = npages - 1;
        if (page < 0) page = 0;

        //title too wide for the header (the "?" zone is not used here): keep the part before ':', then cut
        if (FONT_GetStrPixelWidth(FONT_FRANBIG, title) > 460)
        {
            char *c = strchr(title, ':');
            if (c && c > title + 3) { *c = 0; while (c > title && c[-1] == ' ') *--c = 0; }
        }
        while (strlen(title) > 4 && FONT_GetStrPixelWidth(FONT_FRANBIG, title) > 460)
            title[strlen(title) - 1] = 0;
        LCD_FillAll(UI_BG);
        UI_Header(title, UI_ACCENT, 479);
        if (found)
            layout(lang, hbuf, page);
        else if (nlangs)
        {
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, 8, BODY_Y0 + 10, "There is no help page for this screen yet.");
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 8, BODY_Y0 + 34, "Install a newer help package on the SD card (folder /HELP).");
        }
        else
        {
            DIR d;
            int sd = f_opendir(&d, "/") == FR_OK;
            if (sd) f_closedir(&d);
            int y = BODY_Y0 + 2;
            for (int i = 0; missing[i]; i++, y += LINE_H)
                FONT_Write(FONT_FRAN, i == 0 ? UI_TEXT1 : UI_TEXT2, 0, 8, y, missing[i]);
            FONT_Write(FONT_FRAN, sd ? UI_TEXT2 : UI_WARN, 0, 8, y + 6,
                       sd ? "SD card found, but it has no /HELP folder." : "No SD card found: insert a FAT formatted card.");
        }
        draw_bar(page, npages, nlangs > 1 || (nlangs == 1 && found));

        //wait for a touch on the bar
        while (TOUCH_IsPressed())
            Sleep(10);
        int act = 0;
        while (!act)
        {
            LCDPoint p;
            if (TOUCH_Poll(&p) && p.y >= BTN_Y - 4)
            {
                if (p.x < 98) act = 1;
                else if (p.x >= 100 && p.x < 242 && nlangs > 1) act = 2;
                else if (p.x >= 300 && p.x < 372 && npages > 1 && page > 0) act = 3;
                else if (p.x >= 408 && npages > 1 && page + 1 < npages) act = 4;
            }
            Sleep(20);
        }
        if (act == 1)
            break;
        if (act == 2)
        {   //next language, remembered in the settings
            curlang = (curlang + 1) % nlangs;
            CFG_SetParam(CFG_PARAM_HELP_LANG, lang_code(langs[curlang]));
            CFG_Flush();
            page = 0;
        }
        if (act == 3) page--;
        if (act == 4) page++;
    }
    while (TOUCH_IsPressed())
        Sleep(10);
    LCD_Pop();
    inHelp = 0;
}

//---------------------------------------------------------------------------------------------
//2.3 : Settings > Help. Lists the languages found on the SD card (folders of /HELP, full name
//from their LANG.TXT), the touched one becomes the help language. "Open help" shows the contents.
void HELP_SettingsScreen(void)
{
    static char names[MAXLANG][24];
    for (;;)
    {
        scan_langs();
        pick_lang();
        for (int i = 0; i < nlangs; i++)
        {
            int save = curlang;
            curlang = i;
            load_lang_name();
            curlang = save;
            snprintf(names[i], sizeof(names[i]), "%s", langName);
        }
        LCD_FillAll(UI_BG);
        UI_Header("Help", UI_ACCENT, 479);
        if (nlangs)
        {
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 10, 40, "Help language (folders found in /HELP on the SD card):");
            for (int i = 0; i < nlangs; i++)
            {
                char lbl[40];
                if (strcmp(names[i], langs[i]) != 0)
                    snprintf(lbl, sizeof(lbl), "%s (%s)", names[i], langs[i]);
                else
                    snprintf(lbl, sizeof(lbl), "%s", langs[i]);
                UI_Button(10 + (i / 4) * 235, 62 + (i % 4) * 42, 225, 36, lbl, FONT_FRANBIG, i == curlang ? UI_OK : UI_BTN); //chosen one in green
            }
        }
        else
        {
            int y = 44;
            for (int i = 0; missing[i]; i++, y += LINE_H)
                FONT_Write(FONT_FRAN, i == 0 ? UI_TEXT1 : UI_TEXT2, 0, 8, y, missing[i]);
        }
        UI_Button(0, 232, 120, 40, "Back", FONT_FRANBIG, UI_EXIT);
        UI_Button(300, 232, 180, 40, "Open help", FONT_FRANBIG, UI_BTN);

        while (TOUCH_IsPressed())
            Sleep(10);
        int act = -1;
        while (act < 0)
        {
            LCDPoint p;
            if (TOUCH_Poll(&p))
            {
                if (p.y >= 228 && p.x < 124) act = 100;
                else if (p.y >= 228 && p.x >= 296) act = 101;
                else if (p.y >= 60 && p.y < 230)
                {
                    int i = (p.x >= 240 ? 4 : 0) + (p.y - 60) / 42;
                    if (i < nlangs && (p.y - 60) % 42 < 38) act = i;
                }
            }
            Sleep(20);
        }
        if (act == 100)
            break;
        if (act == 101)
            HELP_Show("INDEX");
        else if (act != curlang)
        {
            CFG_SetParam(CFG_PARAM_HELP_LANG, lang_code(langs[act]));
            CFG_Flush();
        }
    }
    while (TOUCH_IsPressed())
        Sleep(10);
}
