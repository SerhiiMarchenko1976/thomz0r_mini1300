/*
 *   2.4.6 : Multi SWR with band sets.
 *
 *   A band = name + exact start and stop frequencies (Hz) + on/off.
 *   Built-in sets (HAM HF, LF/MF, VHF/UHF, CB, PMR/LPD, LoRa/ISM, marine and air, broadcast)
 *   and up to 10 sets of the user (12 bands each), stored on the SD card in /aa/multi/SETnn.TXT
 *   (text, editable on a computer). A user set can be tied to an antenna: name, OSL file,
 *   last saved check (worst / best SWR and the SWR curve of each band) shown in grey.
 *   Every band is scanned on 21 points from its start to its stop: worst SWR, stars, best SWR.
 *   The 5 "Antenna" groups of the old screen are copied once to user sets.
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <complex.h>
#include "config.h"
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "uitheme.h"
#include "dsp.h"
#include "gen.h"
#include "ff.h"
#include "help.h"
#include "keyboard.h"
#include "oslfile.h"
#include "screenshot.h"
#include "panfreq.h"
#include "multiswr.h"

extern void Sleep(uint32_t);
extern volatile uint32_t autosleep_timer;
extern void Beep(int duration);

#define MS_DIR      "/aa/multi"
#define MS_MAXB     12      //bands in a user set
#define MS_MAXU     10      //user sets
#define MS_NPT      21      //points per band
#define MS_NAMELEN  10      //band name
#define MS_SETLEN   15      //set name
#define MS_NOOSL    (-1)

#define C_MULTI     LCD_RGB(103, 58, 183)
#define C_ROW       LCD_RGB(22, 24, 31)
#define C_ROW2      LCD_RGB(24, 26, 34)
#define C_FIELD     LCD_RGB(40, 44, 56)
#define C_DEL       LCD_RGB(183, 28, 28)

//=====================================================================
// Built-in sets (frequencies in Hz). on = 0 : shown, not measured until tapped
//---------------------------------------------------------------------
typedef struct { const char *name; uint32_t f0, f1; uint8_t on; } MS_PBAND;
typedef struct { const char *name; const char *sub; LCDColor col; uint8_t n; const MS_PBAND *b; } MS_PSET;

static const MS_PBAND pHF[] = {
    { "160 m", 1810000, 2000000, 1 },   { "80 m", 3500000, 3800000, 1 },
    { "60 m", 5351500, 5366500, 1 },    { "40 m", 7000000, 7200000, 1 },
    { "30 m", 10100000, 10150000, 1 },  { "20 m", 14000000, 14350000, 1 },
    { "17 m", 18068000, 18168000, 1 },  { "15 m", 21000000, 21450000, 1 },
    { "12 m", 24890000, 24990000, 1 },  { "10 m", 28000000, 29700000, 1 },
};
static const MS_PBAND pLF[] = {
    { "2200 m", 135700, 137800, 1 },    { "630 m", 472000, 479000, 1 },
    { "160 m", 1810000, 2000000, 1 },
};
static const MS_PBAND pVU[] = {
    { "6 m", 50000000, 52000000, 1 },   { "4 m", 70000000, 70500000, 0 },
    { "2 m", 144000000, 146000000, 1 }, { "70 cm", 430000000, 440000000, 1 },
    { "23 cm", 1240000000, 1300000000, 1 },
};
static const MS_PBAND pCB[] = {
    { "CB 40 ch", 26965000, 27405000, 1 }, { "Ch 1", 26960000, 26970000, 1 },
    { "Ch 9", 27060000, 27070000, 1 },     { "Ch 19", 27180000, 27190000, 1 },
    { "Ch 40", 27400000, 27410000, 1 },    { "CB 80 DE", 26565000, 27405000, 0 },
    { "UK 27/81", 27601250, 27991250, 0 }, { "26-28 MHz", 26000000, 28000000, 0 },
};
static const MS_PBAND pPMR[] = {
    { "PMR446", 446000000, 446200000, 1 }, { "LPD433", 433075000, 434775000, 1 },
};
static const MS_PBAND pISM[] = {
    { "ISM 433", 433050000, 434790000, 1 }, { "EU 868", 863000000, 870000000, 1 },
    { "LoRaWAN", 868000000, 868600000, 1 }, { "Mesh 869", 869400000, 869650000, 1 },
    { "US 915", 902000000, 928000000, 0 },
};
static const MS_PBAND pSEA[] = {
    { "Marine", 156000000, 162025000, 1 },  { "Ch 16", 156775000, 156825000, 1 },
    { "AIS", 161975000, 162025000, 1 },     { "Air band", 118000000, 137000000, 1 },
    { "121.5", 121475000, 121525000, 1 },
};
static const MS_PBAND pBC[] = {
    { "FM", 87500000, 108000000, 1 },       { "DAB", 174000000, 240000000, 1 },
    { "TV UHF", 470000000, 694000000, 1 },  { "ADS-B", 1089000000, 1091000000, 1 },
};
#define NB(a) (sizeof(a) / sizeof(a[0]))
static const MS_PSET pSets[] = {
    { "HAM HF", "10 bands  1.8 - 29.7", LCD_RGB(0, 150, 136), NB(pHF), pHF },
    { "HAM VHF / UHF", "6 m 4 m 2 m 70 cm 23 cm", LCD_RGB(0, 150, 136), NB(pVU), pVU },
    { "HAM LF / MF", "2200 m  630 m  160 m", LCD_RGB(0, 150, 136), NB(pLF), pLF },
    { "CB 27 MHz", "40 ch FR/EU, 80 DE, UK", LCD_RGB(191, 97, 22), NB(pCB), pCB },
    { "PMR / LPD", "PMR446  LPD433", LCD_RGB(156, 39, 176), NB(pPMR), pPMR },
    { "LoRa / ISM", "433  868  915 MHz", LCD_RGB(3, 169, 244), NB(pISM), pISM },
    { "Marine and Air", "VHF marine  air band", LCD_RGB(33, 150, 243), NB(pSEA), pSEA },
    { "Broadcast RX", "FM  DAB  TV UHF  ADS-B", LCD_RGB(96, 125, 139), NB(pBC), pBC },
};
#define NPSETS ((int)NB(pSets))

//=====================================================================
// Sets in memory
//---------------------------------------------------------------------
typedef struct
{
    char name[MS_NAMELEN + 1];
    uint32_t f0, f1;
    uint8_t on;
    uint8_t hasRef;
    float refWorst, refMin;
    uint32_t refFmin;
    uint16_t refSwr[MS_NPT];    //SWR x 100, 0 = not measured
} MS_BAND;

typedef struct
{
    char name[MS_SETLEN + 1];
    int osl;                    //OSL file 0..15 (A..P) or MS_NOOSL
    char refDate[12];           //YYYY-MM-DD of the saved check, "" if none
    int n;
    MS_BAND b[MS_MAXB];
} MS_SET;

static MS_SET cur;              //set on the screen
static int curBuiltin = 0;      //index in pSets, or -1 for a user set
static int curSlot = -1;        //user set 1..MS_MAXU when curBuiltin < 0
static int listView = 0;        //0 : curves, 5 bands a page ; 1 : list, 10 bands a page
static int page = 0;
static uint16_t builtinOn[16];  //on/off of the bands of the built-in sets (bit = band)
static int stateLoaded = 0;     //STATE.TXT read since power on

//Results of the last scan of each band
static float mSwr[MS_MAXB][MS_NPT];
static uint8_t mDone[MS_MAXB];  //0 : not measured, 1 : measured, 2 : out of the analyzer range
static float mWorst[MS_MAXB], mMin[MS_MAXB];
static uint32_t mFmin[MS_MAXB];

static char __attribute__((section(".user_sdram"))) fbuf[6144];

//=====================================================================
// Small helpers
//---------------------------------------------------------------------
static uint32_t fmax_hz(void)
{
    uint32_t f = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    return f ? f : 1300000000ul;
}

//MHz without useless zeros : 144, 26.965, 5.3515, 0.1357
static void fmt_mhz(char *s, uint32_t hz)
{
    uint32_t m = hz / 1000000, r = hz % 1000000;
    if (r == 0)
    {
        sprintf(s, "%u", (unsigned)m);
        return;
    }
    sprintf(s, "%u.%06u", (unsigned)m, (unsigned)r);
    char *e = s + strlen(s) - 1;
    while (*e == '0')
        *e-- = 0;
}

//MHz with 3 decimals (or more if needed) : 144.000, 5.3515
static void fmt_mhz3(char *s, uint32_t hz)
{
    fmt_mhz(s, hz);
    char *d = strchr(s, '.');
    int nd = d ? (int)strlen(d + 1) : 0;
    if (!d)
        strcat(s, ".");
    while (nd++ < 3)
        strcat(s, "0");
}

static void fmt_range(char *s, uint32_t f0, uint32_t f1)
{
    char a[16], b[16];
    fmt_mhz(a, f0);
    fmt_mhz(b, f1);
    if (f0 == f1)
        strcpy(s, a);
    else
        sprintf(s, "%s-%s", a, b);
}

//Band name made from a frequency (MS_NAMELEN characters at most)
static void name_from_freq(char *dst, uint32_t hz)
{
    char t[24];
    fmt_mhz3(t, hz);
    t[MS_NAMELEN] = 0;
    strcpy(dst, t);
}

static int stars_of(float s)
{
    if (isnan(s) || s > 3.0f) return 1;
    if (s > 2.0f) return 2;
    if (s > 1.5f) return 3;
    if (s > 1.2f) return 4;
    return 5;
}

static void draw_star(int cx, int cy, int r, LCDColor c, int filled)
{
    float vx[10], vy[10];
    for (int k = 0; k < 10; k++)
    {
        float a = -1.5707963f + k * 0.6283185f;
        float rr = (k & 1) ? r * 0.45f : (float)r;
        vx[k] = cx + rr * cosf(a);
        vy[k] = cy + rr * sinf(a);
    }
    if (!filled)
    {
        for (int k = 0; k < 10; k++)
            LCD_LineAA(vx[k], vy[k], vx[(k + 1) % 10], vy[(k + 1) % 10], c, 1.0f);
        return;
    }
    for (int y = cy - r; y <= cy + r; y++)
    {
        float xs[10], fy = y + 0.5f;
        int n = 0;
        for (int k = 0; k < 10; k++)
        {
            int j = (k + 1) % 10;
            if ((vy[k] <= fy) != (vy[j] <= fy))
                xs[n++] = vx[k] + (fy - vy[k]) * (vx[j] - vx[k]) / (vy[j] - vy[k]);
        }
        for (int a = 1; a < n; a++)
            for (int b = a; b > 0 && xs[b - 1] > xs[b]; b--)
            {
                float t = xs[b]; xs[b] = xs[b - 1]; xs[b - 1] = t;
            }
        for (int a = 0; a + 1 < n; a += 2)
        {
            int xa = (int)ceilf(xs[a] - 0.5f), xb = (int)floorf(xs[a + 1] - 0.5f);
            if (xb >= xa)
                LCD_HLine(LCD_MakePoint(xa, y), xb - xa + 1, c);
        }
    }
}

static void draw_stars(int x, int y, float swr, int r, int step)
{
    static const float sw[6] = { 0, 4.f, 2.5f, 1.8f, 1.4f, 1.1f };
    int n = stars_of(swr);
    LCDColor c = UI_SwrColor(sw[n]);
    for (int k = 0; k < 5; k++)
        draw_star(x + k * step, y, r, k < n ? c : UI_GRID2, k < n);
}

static void swr_txt(char *s, float v)
{
    if (isnan(v) || v >= 99.f)
        strcpy(s, ">99");
    else if (v >= 10.f)
        sprintf(s, "%.0f", v);
    else
        sprintf(s, "%.1f", v);
}

//---------------------------------------------------------------------
// Buttons with a hit table
//---------------------------------------------------------------------
typedef struct { int x, y, w, h, id; } MS_HIT;
#define MAXHIT 48
static MS_HIT hits[MAXHIT];
static int nhits;

static void hit_add(int x, int y, int w, int h, int id)
{
    if (nhits < MAXHIT)
        hits[nhits++] = (MS_HIT){ x, y, w, h, id };
}

static void text_c(FONTS f, LCDColor c, int x0, int x1, int y, const char *s)
{
    int w = FONT_GetStrPixelWidth(f, s);
    FONT_Write(f, c, 0, (x0 + x1 + 1) / 2 - w / 2, y, s);
}

//Filled button x, y, w, h with a centred label
static void btn(int x, int y, int w, int h, const char *label, LCDColor fill, int id)
{
    LCD_FillRect(LCD_MakePoint(x, y), LCD_MakePoint(x + w - 1, y + h - 1), UI_BG);
    UI_FamilyFace(x + 2, y + 2, x + w - 3, y + h - 3, fill);
    FONTS f = FONT_FRAN;
    text_c(f, UI_TEXT1, x, x + w - 1, y + h / 2 - FONT_GetHeight(f) / 2, label);
    hit_add(x, y, w, h, id);
}

//Bottom bar button n (0..3) right of Home (x = 80 + 100 n)
static void bar_btn(int n, const char *label, LCDColor fill, int id)
{
    btn(80 + n * 100, 237, 100, 35, label, fill, id);
}

//Back (with the "?" key) at the left of the bottom bar
static void bar_back(const char *label, int w, int id)
{
    LCD_FillRect(LCD_MakePoint(0, 237), LCD_MakePoint(w - 1, 271), UI_BG);
    UI_Button(0, 237, w, 35, label, FONT_FRAN, UI_EXIT);
    hit_add(0, 237, w, 35, id);
}

static int hit_test(LCDPoint pt)
{
    for (int i = nhits - 1; i >= 0; i--)
        if ((int)pt.x >= hits[i].x && (int)pt.x < hits[i].x + hits[i].w &&
            (int)pt.y >= hits[i].y && (int)pt.y < hits[i].y + hits[i].h)
            return hits[i].id;
    return -1;
}

//Non blocking : id of the touched button (after release), -1 if none
static int ms_poll(void)
{
    LCDPoint pt;
    if (!TOUCH_Poll(&pt))
        return -1;
    int id = hit_test(pt);
    if (id >= 0)
        Beep(1);
    while (TOUCH_IsPressed())
        Sleep(10);
    Sleep(30);
    return id;
}

static int ms_wait(void)
{
    while (TOUCH_IsPressed())
        Sleep(10);
    for (;;)
    {
        autosleep_timer = 30000;
        int id = ms_poll();
        if (id >= 0)
            return id;
        Sleep(20);
    }
}

static void header(const char *title, const char *sub)
{
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(479, 29), UI_BAR);
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(3, 29), C_MULTI);
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 10, 7, title);
    if (sub && sub[0])
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 18 + FONT_GetStrPixelWidth(FONT_FRAN, title), 7, sub);
}

static void name_clean(char *dst, const char *src, int max);

//Keyboard for a name. 0 if Cancel; buf keeps its text if OK without change
static int ask_name(char *buf, int max, const char *title)
{
    char nb[MS_SETLEN + 1];
    strncpy(nb, buf, MS_SETLEN);
    nb[MS_SETLEN] = 0;
    KeyboardWindowEx(nb, max, title);
    if (KeyboardCancelled())
        return 0;
    if (nb[0])
        name_clean(buf, nb, max);
    return 1;
}

static void message(LCDColor c, const char *l1, const char *l2)
{
    LCD_FillAll(UI_BG);
    header("Multi SWR", "");
    FONT_Write(FONT_FRANBIG, c, 0, 12, 90, l1);
    if (l2)
        FONT_Write(FONT_FRAN, UI_TEXT1, 0, 12, 130, l2);
    Sleep(1800);
}

static int confirm(const char *l1, const char *l2, const char *yes)
{
    LCD_FillAll(UI_BG);
    header("Multi SWR", "");
    nhits = 0;
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 12, 70, l1);
    if (l2)
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 12, 92, l2);
    bar_back("Cancel", 140, 0);
    btn(330, 237, 150, 35, yes, strcmp(yes, "Delete") == 0 ? C_DEL : UI_OK, 1);
    return ms_wait() == 1;
}

//=====================================================================
// SD card : state, user sets
//---------------------------------------------------------------------
static int read_file(const char *path)
{
    FIL fp;
    UINT br = 0;
    fbuf[0] = 0;
    if (f_open(&fp, path, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return 0;
    FRESULT r = f_read(&fp, fbuf, sizeof(fbuf) - 1, &br);
    f_close(&fp);
    if (r != FR_OK)
        return 0;
    fbuf[br] = 0;
    return 1;
}

//Next line of fbuf (cut in place), 0 at the end
static char *next_line(char **p)
{
    if (!**p)
        return 0;
    char *l = *p;
    while (**p && **p != '\n')
        (*p)++;
    if (**p)
        *(*p)++ = 0;
    char *e = l + strlen(l);
    while (e > l && (e[-1] == '\r' || e[-1] == ' '))
        *--e = 0;
    return l;
}

//Writes fbuf to path through a temporary file (FatFs does not replace a file)
static int write_file(const char *path)
{
    char tmp[40], old[40];
    FIL fp;
    UINT bw;
    f_mkdir("/aa");
    f_mkdir(MS_DIR);
    strcpy(tmp, path);
    strcpy(old, path);
    strcpy(strrchr(tmp, '.'), ".TMP");
    strcpy(strrchr(old, '.'), ".OLD");
    if (f_open(&fp, tmp, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return 0;
    UINT len = strlen(fbuf);
    int ok = f_write(&fp, fbuf, len, &bw) == FR_OK && bw == len;
    if (f_close(&fp) != FR_OK || !ok)
    {
        f_unlink(tmp);
        return 0;
    }
    f_unlink(old);
    int exists = f_stat(path, NULL) == FR_OK;
    if (exists && f_rename(path, old) != FR_OK)
        return 0;
    if (f_rename(tmp, path) != FR_OK)
    {
        if (exists)
            f_rename(old, path);
        return 0;
    }
    f_unlink(old);
    return 1;
}

static void slot_path(char *s, int slot)
{
    sprintf(s, MS_DIR "/SET%02d.TXT", slot);
}

static void state_save(void)
{
    char *p = fbuf;
    p += sprintf(p, "# Multi SWR : last band set and view (written by the analyzer)\r\n");
    if (curBuiltin >= 0)
        p += sprintf(p, "last=B%d\r\n", curBuiltin);
    else
        p += sprintf(p, "last=U%d\r\n", curSlot);
    p += sprintf(p, "view=%d\r\n", listView);
    for (int i = 0; i < NPSETS; i++)
        p += sprintf(p, "on%d=%x\r\n", i, builtinOn[i]);
    write_file(MS_DIR "/STATE.TXT");
}

static void name_clean(char *dst, const char *src, int max)
{
    int n = 0;
    while (*src && n < max)
    {
        char c = *src++;
        if (c == ';' || c == '\r' || c == '\n' || (unsigned char)c < 32)
            c = ' ';
        dst[n++] = c;
    }
    dst[n] = 0;
}

static int slot_load(int slot, MS_SET *s)
{
    char path[40];
    memset(s, 0, sizeof(*s));
    s->osl = MS_NOOSL;
    slot_path(path, slot);
    if (!read_file(path))
    {   //power lost while saving : write_file had moved the old copy to .OLD
        char old[40];
        strcpy(old, path);
        strcpy(strrchr(old, '.'), ".OLD");
        if (!read_file(old) || f_rename(old, path) != FR_OK)
            return 0;
    }
    char *p = fbuf, *l;
    MS_BAND *last = 0;
    while ((l = next_line(&p)) != 0)
    {
        if (strncmp(l, "name=", 5) == 0)
            name_clean(s->name, l + 5, MS_SETLEN);
        else if (strncmp(l, "osl=", 4) == 0)
        {
            char c = l[4];
            if (c >= 'a' && c <= 'p')
                c -= 'a' - 'A';
            s->osl = (c >= 'A' && c <= 'P') ? c - 'A' : MS_NOOSL;
        }
        else if (strncmp(l, "check=", 6) == 0)
            name_clean(s->refDate, l + 6, 10);
        else if (strncmp(l, "band=", 5) == 0 && s->n < MS_MAXB)
        {   //band=NAME;START MHz;STOP MHz;ON
            char *f[4] = { 0 };
            char *q = l + 5;
            for (int k = 0; k < 4 && q; k++)
            {
                f[k] = q;
                q = strchr(q, ';');
                if (q)
                    *q++ = 0;
            }
            if (!f[1] || !f[2])
                continue;
            double a = atof(f[1]), b = atof(f[2]);
            if (a <= 0. || b <= 0. || a > 4000. || b > 4000.)
                continue;
            MS_BAND *bd = &s->b[s->n++];
            memset(bd, 0, sizeof(*bd));
            name_clean(bd->name, f[0], MS_NAMELEN);
            bd->f0 = (uint32_t)(a * 1e6 + 0.5);
            bd->f1 = (uint32_t)(b * 1e6 + 0.5);
            if (bd->f1 < bd->f0)
            {
                uint32_t t = bd->f0; bd->f0 = bd->f1; bd->f1 = t;
            }
            bd->on = f[3] ? atoi(f[3]) != 0 : 1;
            last = bd;
        }
        else if (strncmp(l, "ref=", 4) == 0 && last)
        {   //ref=WORST;BEST;F BEST MHz;SWR1,SWR2...SWR21
            char *q = l + 4;
            last->refWorst = atof(q);
            q = strchr(q, ';');
            if (!q) continue;
            last->refMin = atof(++q);
            q = strchr(q, ';');
            if (!q) continue;
            last->refFmin = (uint32_t)(atof(++q) * 1e6 + 0.5);
            q = strchr(q, ';');
            if (!q) continue;
            q++;
            for (int k = 0; k < MS_NPT && *q; k++)
            {
                float v = atof(q);
                last->refSwr[k] = (v >= 1.f && v < 600.f) ? (uint16_t)(v * 100.f + 0.5f) : 0;
                q = strchr(q, ',');
                if (!q) break;
                q++;
            }
            last->hasRef = 1;
        }
    }
    if (!s->name[0])
        sprintf(s->name, "Set %d", slot);
    return 1;
}

static int slot_save(int slot, const MS_SET *s)
{
    char path[40], a[16], b[16];
    char *p = fbuf;
    p += sprintf(p, "# Mini1300 Multi SWR band set. band=NAME;START MHz;STOP MHz;ON (1 or 0)\r\n");
    p += sprintf(p, "# ref= is the saved check of the band above it (worst SWR;best SWR;MHz;21 SWR values)\r\n");
    p += sprintf(p, "name=%s\r\n", s->name);
    if (s->osl >= 0)
        p += sprintf(p, "osl=%c\r\n", 'A' + s->osl);
    if (s->refDate[0])
        p += sprintf(p, "check=%s\r\n", s->refDate);
    for (int i = 0; i < s->n; i++)
    {
        const MS_BAND *bd = &s->b[i];
        fmt_mhz(a, bd->f0);
        fmt_mhz(b, bd->f1);
        p += sprintf(p, "band=%s;%s;%s;%d\r\n", bd->name, a, b, bd->on ? 1 : 0);
        if (bd->hasRef)
        {
            fmt_mhz(a, bd->refFmin);
            p += sprintf(p, "ref=%.2f;%.2f;%s;", bd->refWorst, bd->refMin, a);
            for (int k = 0; k < MS_NPT; k++)
                p += sprintf(p, k ? ",%.2f" : "%.2f", bd->refSwr[k] / 100.f);
            p += sprintf(p, "\r\n");
        }
    }
    slot_path(path, slot);
    return write_file(path);
}

static int slot_exists(int slot)
{
    char path[40];
    slot_path(path, slot);
    return f_stat(path, NULL) == FR_OK;
}

static int slot_free(void)
{
    for (int i = 1; i <= MS_MAXU; i++)
        if (!slot_exists(i))
            return i;
    return 0;
}

//The 5 "Antenna" groups of the old Multi SWR screen become user sets (once)
static int migrate_old(void)
{
    static const uint32_t def[5] = { 3600, 14000, 14000, 14000, 14000 };
    int made = 0;
    static MS_SET s;
    for (int g = 0; g < 5; g++)
    {
        uint32_t fr[5], bw[5];
        int n = 0, nz = 0;
        for (int j = 0; j < 5; j++)
        {
            CFG_PARAM_t pf = g == 0 ? CFG_PARAM_MULTI_F1 + j : CFG_PARAM_MULTI_2F1 + (g - 1) * 10 + j;
            CFG_PARAM_t pb = g == 0 ? CFG_PARAM_MULTI_BW1 + j : CFG_PARAM_MULTI_2BW1 + (g - 1) * 10 + j;
            fr[j] = CFG_GetParam(pf); //kHz
            uint32_t no = CFG_GetParam(pb);
            bw[j] = (no >= 5 && no <= BS1000M) ? BSVALUES[no] : 0; //kHz
            if (fr[j])
                nz++;
        }
        if (nz == 0 || (nz == 1 && fr[0] == def[g]))
            continue; //never changed
        memset(&s, 0, sizeof(s));
        s.osl = MS_NOOSL;
        sprintf(s.name, "Antenna %d (old)", g + 1);
        for (int j = 0; j < 5; j++)
        {
            if (!fr[j])
                continue;
            MS_BAND *b = &s.b[n++];
            uint64_t c = (uint64_t)fr[j] * 1000, h = (uint64_t)bw[j] * 500;
            b->f0 = (uint32_t)(c > h ? c - h : BAND_FMIN);
            b->f1 = (uint32_t)(c + h);
            b->on = 1;
            name_from_freq(b->name, (uint32_t)c);
        }
        s.n = n;
        int slot = slot_free();
        if (slot && slot_save(slot, &s))
            made = made ? made : slot;
    }
    return made;
}

//Built-in set i copied to d, bands on or off as chosen on the screen
static void builtin_to(int i, MS_SET *d)
{
    const MS_PSET *ps = &pSets[i];
    memset(d, 0, sizeof(*d));
    d->osl = MS_NOOSL;
    strcpy(d->name, ps->name);
    d->n = ps->n > MS_MAXB ? MS_MAXB : ps->n;
    for (int k = 0; k < d->n; k++)
    {
        strcpy(d->b[k].name, ps->b[k].name);
        d->b[k].f0 = ps->b[k].f0;
        d->b[k].f1 = ps->b[k].f1;
        d->b[k].on = (builtinOn[i] >> k) & 1;
    }
}

static void builtin_load(int i)
{
    builtin_to(i, &cur);
    curBuiltin = i;
    curSlot = -1;
}

static void builtin_defaults(void)
{
    for (int i = 0; i < NPSETS; i++)
    {
        builtinOn[i] = 0;
        for (int k = 0; k < pSets[i].n; k++)
            if (pSets[i].b[k].on)
                builtinOn[i] |= 1u << k;
    }
}

//Reads STATE.TXT (and copies the old groups the first time) and loads the last set
static void state_load(void)
{
    stateLoaded = 1;
    builtin_defaults();
    int last = 0, lastU = 0;
    if (f_stat(MS_DIR, NULL) != FR_OK)
    {   //first time
        f_mkdir("/aa");
        f_mkdir(MS_DIR);
        lastU = migrate_old();
    }
    else if (read_file(MS_DIR "/STATE.TXT"))
    {
        char *p = fbuf, *l;
        while ((l = next_line(&p)) != 0)
        {
            if (strncmp(l, "last=B", 6) == 0)
                last = atoi(l + 6), lastU = 0;
            else if (strncmp(l, "last=U", 6) == 0)
                lastU = atoi(l + 6);
            else if (strncmp(l, "view=", 5) == 0)
                listView = atoi(l + 5) ? 1 : 0;
            else if (l[0] == 'o' && l[1] == 'n')
            {
                int i = atoi(l + 2);
                char *e = strchr(l, '=');
                if (e && i >= 0 && i < NPSETS)
                    builtinOn[i] = (uint16_t)strtoul(e + 1, 0, 16);
            }
        }
    }
    if (lastU >= 1 && lastU <= MS_MAXU && slot_load(lastU, &cur))
    {
        curBuiltin = -1;
        curSlot = lastU;
        return;
    }
    builtin_load(last >= 0 && last < NPSETS ? last : 0);
}

static void state_load_once(void)
{
    if (stateLoaded)
        return;
    int b = curBuiltin, sl = curSlot;
    static MS_SET keep;
    keep = cur;
    state_load();
    cur = keep;
    curBuiltin = b;
    curSlot = sl;
}

static void results_clear(void)
{
    memset(mDone, 0, sizeof(mDone));
    page = 0;
}

//Selects the OSL file of a user set. Returns 0 if that file has no calibration
static int set_osl_apply(void)
{
    if (curBuiltin >= 0 || cur.osl < 0)
        return 1;
    if (OSL_SlotState(cur.osl, 0) == OSL_SLOT_EMPTY)
        return 0;
    if (OSL_GetSelected() != cur.osl)
        OSL_Select(cur.osl);
    return 1;
}

//=====================================================================
// Frequency keypad (MHz with decimals). Returns 1 and *hz if OK
//---------------------------------------------------------------------
static int freq_keypad(const char *title, uint32_t *hz)
{
    char s[16];
    fmt_mhz(s, *hz);
    int fresh = 1;
    static const char *keys[12] = { "7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", "<" };
    for (;;)
    {
        LCD_FillAll(UI_BG);
        header(title, "MHz");
        nhits = 0;
        double v = atof(s);
        uint32_t f = (uint32_t)(v * 1e6 + 0.5);
        int ok = s[0] && f >= BAND_FMIN && f <= fmax_hz();
        LCD_FillRoundRect(LCD_MakePoint(10, 38), LCD_MakePoint(300, 76), 5, UI_CARD);
        FONT_Write(FONT_FRANBIG, ok ? UI_TEXT1 : UI_BAD, 0, 20, 41, s[0] ? s : " ");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 240, 50, "MHz");
        char lim[48], a[16], b[16];
        fmt_mhz(a, BAND_FMIN);
        fmt_mhz(b, fmax_hz());
        sprintf(lim, "%s to %s MHz", a, b);
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 312, 50, lim);
        for (int k = 0; k < 12; k++)
            btn(10 + (k % 3) * 98, 82 + (k / 3) * 38, 96, 36, keys[k], UI_BTN, 10 + k);
        btn(310, 82, 160, 36, "Clear", UI_BTN, 30);
        bar_back("Cancel", 140, 0);
        if (ok)
            btn(330, 237, 150, 35, "OK", UI_OK, 1);
        int id = ms_wait();
        if (id == 0)
            return 0;
        if (id == 1 && ok)
        {
            *hz = f;
            return 1;
        }
        if (id == 30)
        {
            s[0] = 0;
            fresh = 0;
        }
        else if (id >= 10 && id < 22)
        {
            const char *k = keys[id - 10];
            if (fresh && k[0] != '<')
                s[0] = 0;
            fresh = 0;
            int n = strlen(s);
            if (k[0] == '<')
            {
                if (n)
                    s[n - 1] = 0;
            }
            else if (k[0] == '.')
            {
                if (!strchr(s, '.') && n < 12)
                    strcat(s, n ? "." : "0.");
            }
            else if (n < 12)
            {
                char *d = strchr(s, '.');
                if (!d || strlen(d + 1) < 6)
                    strcat(s, k);
            }
        }
    }
}

//=====================================================================
// Add bands of the built-in sets to a user set
//---------------------------------------------------------------------
static void add_from_builtin(MS_SET *e)
{
    static uint16_t sel[16];
    memset(sel, 0, sizeof(sel));
    int ps = 0;
    for (;;)
    {
        int nsel = 0;
        for (int i = 0; i < NPSETS; i++)
            for (int k = 0; k < pSets[i].n; k++)
                if ((sel[i] >> k) & 1)
                    nsel++;
        int room = MS_MAXB - e->n;
        char t[40], s[48];
        LCD_FillAll(UI_BG);
        sprintf(t, "Add to %s", e->name);
        sprintf(s, "%d selected, room for %d", nsel, room);
        header(t, s);
        nhits = 0;
        const MS_PSET *p = &pSets[ps];
        FONT_Write(FONT_FRAN, UI_ACCENT, 0, 10, 34, p->name);
        for (int k = 0; k < p->n; k++)
        {
            int y = 54 + k * 18, on = (sel[ps] >> k) & 1;
            LCD_FillRoundRect(LCD_MakePoint(12, y + 1), LCD_MakePoint(26, y + 15), 3, on ? UI_GOOD : UI_CARD);
            LCD_RoundRect(LCD_MakePoint(12, y + 1), LCD_MakePoint(26, y + 15), 3, UI_GRID2);
            if (on)
            {
                LCD_LineAA(15, y + 8, 18, y + 12, UI_TEXT1, 1.6f);
                LCD_LineAA(18, y + 12, 24, y + 4, UI_TEXT1, 1.6f);
            }
            char r[40];
            fmt_range(r, p->b[k].f0, p->b[k].f1);
            FONT_Write(FONT_FRAN, on ? UI_TEXT1 : UI_TEXT2, 0, 36, y, p->b[k].name);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 130, y, r);
            hit_add(0, y, 480, 18, 100 + k);
        }
        bar_back("Cancel", 120, 0);
        btn(120, 237, 120, 35, "< Set", LCD_RGB(0, 121, 107), 2);
        btn(240, 237, 120, 35, "Set >", LCD_RGB(0, 121, 107), 3);
        if (nsel)
        {
            sprintf(s, "Add %d", nsel);
            btn(360, 237, 120, 35, s, nsel <= room ? UI_OK : UI_BTN, 1);
        }
        int id = ms_wait();
        if (id == 0)
            return;
        if (id == 2)
            ps = (ps + NPSETS - 1) % NPSETS;
        else if (id == 3)
            ps = (ps + 1) % NPSETS;
        else if (id >= 100)
            sel[ps] ^= 1u << (id - 100);
        else if (id == 1)
        {
            if (nsel > room)
            {
                message(UI_WARN, "Too many bands", "A set holds 12 bands.");
                continue;
            }
            for (int i = 0; i < NPSETS; i++)
                for (int k = 0; k < pSets[i].n; k++)
                    if ((sel[i] >> k) & 1)
                    {
                        MS_BAND *b = &e->b[e->n++];
                        memset(b, 0, sizeof(*b));
                        strcpy(b->name, pSets[i].b[k].name);
                        b->f0 = pSets[i].b[k].f0;
                        b->f1 = pSets[i].b[k].f1;
                        b->on = 1;
                    }
            return;
        }
    }
}

//=====================================================================
// Editor of a user set. Returns 1 if saved
//---------------------------------------------------------------------
#define ED_ROWS 6

static int edit_set(int slot, MS_SET *src)
{
    static MS_SET e;
    e = *src;
    int pg = 0;
    for (;;)
    {
        int npg = e.n > ED_ROWS ? (e.n + ED_ROWS - 1) / ED_ROWS : 1;
        if (pg >= npg)
            pg = npg - 1;
        char t[40], s[40], a[16], b[16];
        LCD_FillAll(UI_BG);
        sprintf(t, "Edit set: %s", e.name);
        sprintf(s, "%d / %d bands", e.n, MS_MAXB);
        header(t, s);
        nhits = 0;
        if (npg > 1)
        {
            sprintf(s, "%d/%d >", pg + 1, npg);
            btn(400, 0, 80, 30, s, LCD_RGB(0, 121, 107), 9);
        }
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 10, 32, "Name");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 128, 32, "Start MHz");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 244, 32, "Stop MHz");
        for (int r = 0; r < ED_ROWS; r++)
        {
            int i = pg * ED_ROWS + r;
            if (i >= e.n)
                break;
            int y = 50 + r * 27;
            MS_BAND *bd = &e.b[i];
            fmt_mhz3(a, bd->f0);
            fmt_mhz3(b, bd->f1);
            LCD_FillRoundRect(LCD_MakePoint(6, y), LCD_MakePoint(118, y + 23), 3, C_FIELD);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, 12, y + 4, bd->name);
            LCD_FillRoundRect(LCD_MakePoint(124, y), LCD_MakePoint(234, y + 23), 3, C_FIELD);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, 130, y + 4, a);
            LCD_FillRoundRect(LCD_MakePoint(240, y), LCD_MakePoint(350, y + 23), 3, C_FIELD);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, 246, y + 4, b);
            LCD_FillRoundRect(LCD_MakePoint(356, y), LCD_MakePoint(416, y + 23), 3, bd->on ? UI_OK : UI_BTN);
            text_c(FONT_FRAN, UI_TEXT1, 356, 416, y + 4, bd->on ? "On" : "Off");
            LCD_FillRoundRect(LCD_MakePoint(422, y), LCD_MakePoint(474, y + 23), 3, C_DEL);
            text_c(FONT_FRAN, UI_TEXT1, 422, 474, y + 4, "Del");
            hit_add(6, y, 113, 24, 100 + i);
            hit_add(124, y, 111, 24, 200 + i);
            hit_add(240, y, 111, 24, 300 + i);
            hit_add(356, y, 61, 24, 400 + i);
            hit_add(422, y, 53, 24, 500 + i);
        }
        if (e.n < MS_MAXB)
        {
            btn(4, 210, 130, 26, "+ Add band", UI_BTN, 3);
            btn(136, 210, 160, 26, "+ From built-in", UI_BTN, 4);
        }
        if (e.osl >= 0)
        {
            const char *nm = OSL_GetSlotName(e.osl);
            sprintf(s, "OSL: %c %s", 'A' + e.osl, nm);
        }
        else
            strcpy(s, "OSL: any");
        s[22] = 0;
        btn(298, 210, 178, 26, s, LCD_RGB(0, 121, 107), 5);
        bar_back("Cancel", 120, 0);
        btn(120, 237, 120, 35, "Rename", LCD_RGB(94, 53, 177), 2);
        btn(360, 237, 120, 35, "Save", UI_OK, 1);
        int id = ms_wait();
        if (id == 0)
            return 0;
        if (id == 9)
            pg = (pg + 1) % npg;
        else if (id == 1)
        {
            if (!slot_save(slot, &e))
            {
                message(UI_BAD, "Not saved", "Check the SD card.");
                continue;
            }
            *src = e;
            return 1;
        }
        else if (id == 2)
        {
            ask_name(e.name, MS_SETLEN, "Name of the set");
        }
        else if (id == 3)
        {
            uint32_t f0 = e.n ? e.b[e.n - 1].f0 : 14000000, f1;
            if (!freq_keypad("New band: start", &f0))
                continue;
            f1 = f0;
            if (!freq_keypad("New band: stop", &f1))
                continue;
            MS_BAND *bd = &e.b[e.n];
            memset(bd, 0, sizeof(*bd));
            bd->f0 = f0 < f1 ? f0 : f1;
            bd->f1 = f0 < f1 ? f1 : f0;
            bd->on = 1;
            name_from_freq(bd->name, bd->f0);
            char nb[MS_NAMELEN + 1];
            strcpy(nb, bd->name);
            if (KeyboardWindowEx(nb, MS_NAMELEN, "Name of the band") && nb[0])
                name_clean(bd->name, nb, MS_NAMELEN);
            e.n++;
            pg = (e.n - 1) / ED_ROWS;
        }
        else if (id == 4)
            add_from_builtin(&e);
        else if (id == 5)
        {   //next OSL file that has a calibration (or none)
            int o = e.osl;
            for (int k = 0; k < 17; k++)
            {
                o = o >= 15 ? MS_NOOSL : o + 1;
                if (o < 0 || OSL_SlotState(o, 0) != OSL_SLOT_EMPTY)
                    break;
            }
            e.osl = o;
        }
        else if (id >= 100 && id < 600)
        {
            int i = id % 100, what = id / 100;
            if (i >= e.n)
                continue;
            MS_BAND *bd = &e.b[i];
            if (what == 1)
            {
                char nb[MS_NAMELEN + 1];
                strcpy(nb, bd->name);
                if (KeyboardWindowEx(nb, MS_NAMELEN, "Name of the band") && nb[0])
                    name_clean(bd->name, nb, MS_NAMELEN);
            }
            else if (what == 2 || what == 3)
            {
                uint32_t f = what == 2 ? bd->f0 : bd->f1;
                if (freq_keypad(what == 2 ? "Start of the band" : "Stop of the band", &f))
                {
                    if (what == 2) bd->f0 = f; else bd->f1 = f;
                    if (bd->f1 < bd->f0)
                    {
                        uint32_t t = bd->f0; bd->f0 = bd->f1; bd->f1 = t;
                    }
                    bd->hasRef = 0; //other band : the saved check no longer applies
                }
            }
            else if (what == 4)
                bd->on = !bd->on;
            else if (what == 5)
            {
                for (int k = i; k < e.n - 1; k++)
                    e.b[k] = e.b[k + 1];
                e.n--;
            }
        }
    }
}

//=====================================================================
// Band sets screen. Returns 1 if another set was loaded into cur
//---------------------------------------------------------------------
typedef struct { char name[MS_SETLEN + 1]; char date[12]; int n, osl, used; } MS_SUM;

static void sum_all(MS_SUM *sum)
{
    static MS_SET t;
    for (int i = 1; i <= MS_MAXU; i++)
    {
        MS_SUM *s = &sum[i - 1];
        memset(s, 0, sizeof(*s));
        if (!slot_load(i, &t))
            continue;
        s->used = 1;
        strcpy(s->name, t.name);
        strcpy(s->date, t.refDate);
        s->n = t.n;
        s->osl = t.osl;
    }
}

static int sets_screen(void)
{
    static MS_SUM sum[MS_MAXU];
    static MS_SET t;
    int tab = curBuiltin >= 0 ? 0 : 1;
    int focus = curBuiltin >= 0 ? curBuiltin : curSlot - 1;
    sum_all(sum);
    for (;;)
    {
        int nused = 0;
        for (int i = 0; i < MS_MAXU; i++)
            nused += sum[i].used;
        char s[48];
        LCD_FillAll(UI_BG);
        header("Band sets", "");
        nhits = 0;
        sprintf(s, "Built-in (%d)", NPSETS);
        btn(150, 0, 150, 30, s, tab == 0 ? LCD_RGB(94, 53, 177) : UI_BTN, 1);
        sprintf(s, "My sets (%d/%d)", nused, MS_MAXU);
        btn(304, 0, 172, 30, s, tab == 1 ? LCD_RGB(94, 53, 177) : UI_BTN, 2);
        if (tab == 0)
        {
            for (int i = 0; i < NPSETS; i++)
            {
                int x = 4 + (i % 2) * 238, y = 34 + (i / 2) * 50;
                const MS_PSET *p = &pSets[i];
                LCD_FillRoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 46), 6, UI_CARD);
                LCD_RoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 46), 6, i == focus ? UI_ACCENT : UI_GRID2);
                if (i == focus)
                    LCD_RoundRect(LCD_MakePoint(x + 1, y + 1), LCD_MakePoint(x + 232, y + 45), 5, UI_ACCENT);
                LCD_FillRect(LCD_MakePoint(x + 3, y + 7), LCD_MakePoint(x + 6, y + 39), p->col);
                FONT_Write(FONT_FRAN, UI_TEXT1, 0, x + 14, y + 5, p->name);
                FONT_Write(FONT_FRAN, UI_TEXT2, 0, x + 14, y + 25, p->sub);
                hit_add(x, y, 234, 47, 100 + i);
            }
        }
        else
        {
            for (int i = 0; i < MS_MAXU; i++)
            {
                int x = 4 + (i % 2) * 238, y = 34 + (i / 2) * 40;
                MS_SUM *u = &sum[i];
                if (!u->used)
                {
                    LCD_RoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 36), 5, UI_GRID);
                    text_c(FONT_FRAN, UI_ACCENT, x, x + 233, y + 10, "+  New set");
                    hit_add(x, y, 234, 37, 300 + i);
                    continue;
                }
                LCD_FillRoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 36), 5, UI_CARD);
                LCD_RoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 36), 5, i == focus ? UI_ACCENT : UI_GRID2);
                if (i == focus)
                    LCD_RoundRect(LCD_MakePoint(x + 1, y + 1), LCD_MakePoint(x + 232, y + 35), 4, UI_ACCENT);
                FONT_Write(FONT_FRAN, UI_TEXT1, 0, x + 10, y + 2, u->name);
                char d[40];
                int l = sprintf(d, "%d band%s", u->n, u->n > 1 ? "s" : "");
                if (u->osl >= 0)
                    l += sprintf(d + l, "  OSL %c", 'A' + u->osl);
                if (u->date[0] && strlen(u->date) >= 10)
                    sprintf(d + l, "  check %.2s/%.2s", u->date + 8, u->date + 5);
                FONT_Write(FONT_FRAN, UI_TEXT2, 0, x + 10, y + 18, d);
                hit_add(x, y, 234, 37, 200 + i);
            }
        }
        bar_back("Back", 100, 0);
        if (tab == 0)
        {
            btn(100, 237, 190, 35, "Load", UI_OK, 3);
            btn(290, 237, 190, 35, "Copy to my sets", LCD_RGB(191, 97, 22), 4);
        }
        else if (focus >= 0 && focus < MS_MAXU && sum[focus].used)
        {
            btn(100, 237, 95, 35, "Load", UI_OK, 3);
            btn(195, 237, 95, 35, "Edit", LCD_RGB(94, 53, 177), 5);
            btn(290, 237, 95, 35, "Copy", UI_BTN, 7);
            btn(385, 237, 95, 35, "Delete", C_DEL, 6);
        }
        int id = ms_wait();
        if (id == 0)
            return 0;
        if (id == 1 || id == 2)
        {
            int nt = id - 1;
            if (nt != tab)
            {
                tab = nt;
                focus = tab == 0 ? (curBuiltin >= 0 ? curBuiltin : 0) : (curBuiltin < 0 ? curSlot - 1 : -1);
                if (tab == 1 && focus < 0)
                    for (int i = 0; i < MS_MAXU; i++)
                        if (sum[i].used) { focus = i; break; }
            }
            continue;
        }
        if (id >= 100 && id < 100 + NPSETS)
        {
            int i = id - 100;
            if (i == focus)
                id = 3; //second tap : load
            else
            {
                focus = i;
                continue;
            }
        }
        if (id >= 200 && id < 200 + MS_MAXU)
        {
            int i = id - 200;
            if (i == focus)
                id = 3;
            else
            {
                focus = i;
                continue;
            }
        }
        if (id >= 300 && id < 300 + MS_MAXU)
        {   //new set
            int slot = id - 300 + 1;
            memset(&t, 0, sizeof(t));
            t.osl = MS_NOOSL;
            sprintf(t.name, "Antenna %d", slot);
            if (!ask_name(t.name, MS_SETLEN, "Name of the new set"))
                continue;
            if (edit_set(slot, &t))
            {
                focus = slot - 1;
                sum_all(sum);
            }
            continue;
        }
        if (id == 3)
        {
            if (tab == 0 && focus >= 0 && focus < NPSETS)
            {
                builtin_load(focus);
                return 1;
            }
            if (tab == 1 && focus >= 0 && focus < MS_MAXU && sum[focus].used && slot_load(focus + 1, &t))
            {
                cur = t;
                curBuiltin = -1;
                curSlot = focus + 1;
                return 1;
            }
            continue;
        }
        if (id == 4 && tab == 0 && focus >= 0 && focus < NPSETS)
        {   //copy a built-in set to a user set
            int slot = slot_free();
            if (!slot)
            {
                message(UI_WARN, "No room", "10 sets already. Delete one first.");
                continue;
            }
            builtin_to(focus, &t);
            if (!ask_name(t.name, MS_SETLEN, "Name of your copy"))
                continue;
            if (edit_set(slot, &t))
            {
                cur = t;
                curBuiltin = -1;
                curSlot = slot;
                return 1;
            }
            sum_all(sum);
            continue;
        }
        if (tab == 1 && focus >= 0 && focus < MS_MAXU && sum[focus].used)
        {
            int slot = focus + 1;
            if (id == 5 && slot_load(slot, &t))
            {
                if (edit_set(slot, &t))
                {
                    sum_all(sum);
                    if (curBuiltin < 0 && curSlot == slot)
                    {
                        cur = t;
                        return 1;
                    }
                }
            }
            else if (id == 7 && slot_load(slot, &t))
            {
                int ns = slot_free();
                if (!ns)
                {
                    message(UI_WARN, "No room", "10 sets already. Delete one first.");
                    continue;
                }
                t.name[MS_SETLEN - 2] = 0;
                strcat(t.name, " 2");
                if (!ask_name(t.name, MS_SETLEN, "Name of the copy"))
                    continue;
                if (!slot_save(ns, &t))
                    message(UI_BAD, "Not saved", "Check the SD card.");
                sum_all(sum);
                focus = ns - 1;
            }
            else if (id == 6)
            {
                sprintf(s, "Delete the set %s?", sum[focus].name);
                if (confirm(s, "Its bands and its saved check are removed from the SD card.", "Delete"))
                {
                    char path[40];
                    slot_path(path, slot);
                    if (f_unlink(path) != FR_OK)
                        message(UI_BAD, "Not deleted", "Check the SD card.");
                    strcpy(strrchr(path, '.'), ".OLD"); //else slot_load would bring the set back
                    f_unlink(path);
                    if (curBuiltin < 0 && curSlot == slot)
                    {
                        builtin_load(0);
                        sum_all(sum);
                        return 1;
                    }
                    sum_all(sum);
                }
            }
        }
    }
}

//=====================================================================
// Measuring screen
//---------------------------------------------------------------------
#define ROW_Y0   32
#define ROW_H    41
#define LST_Y0   47
#define LST_H    19
#define CV_X0    236
#define CV_X1    398

enum { ID_HOME = 0, ID_SNAP = 1, ID_SETS = 2, ID_VIEW = 3, ID_CHECK = 4, ID_COPY = 5, ID_PAGE = 6, ID_ROW = 100 };

static int per_page(void)
{
    return listView ? 10 : 5;
}

static int npages(void)
{
    int pp = per_page();
    return cur.n ? (cur.n + pp - 1) / pp : 1;
}

static void row_rect(int k, int *y0, int *y1)
{
    if (listView)
    {
        *y0 = LST_Y0 + k * LST_H;
        *y1 = *y0 + LST_H - 1;
    }
    else
    {
        *y0 = ROW_Y0 + k * ROW_H;
        *y1 = *y0 + ROW_H - 2;
    }
}

static float ref_swr(const MS_BAND *b, int k)
{
    return b->refSwr[k] / 100.f;
}

static void draw_curve(int i, int y0, int y1)
{
    const MS_BAND *b = &cur.b[i];
    LCD_FillRoundRect(LCD_MakePoint(CV_X0, y0), LCD_MakePoint(CV_X1, y1), 4, UI_CARD);
    float h = (float)(y1 - y0 - 6);
#define CV_Y(s) ((float)y1 - 3.f - ((fminf(fmaxf((s), 1.f), 3.f) - 1.f) / 2.f) * h)
    LCD_HLine(LCD_MakePoint(CV_X0 + 3, (int)CV_Y(2.f)), CV_X1 - CV_X0 - 6, UI_GRID2);
    float dx = (float)(CV_X1 - CV_X0 - 8) / (MS_NPT - 1);
    if (b->hasRef)
        for (int k = 1; k < MS_NPT; k++)
            if (b->refSwr[k - 1] && b->refSwr[k])
                LCD_LineAA(CV_X0 + 4 + (k - 1) * dx, CV_Y(ref_swr(b, k - 1)), CV_X0 + 4 + k * dx, CV_Y(ref_swr(b, k)), UI_TEXT2, 1.2f);
    if (mDone[i] == 1)
        for (int k = 1; k < MS_NPT; k++)
        {
            float s0 = mSwr[i][k - 1], s1 = mSwr[i][k];
            if (isnan(s0) || isnan(s1))
                continue;
            LCD_LineAA(CV_X0 + 4 + (k - 1) * dx, CV_Y(s0), CV_X0 + 4 + k * dx, CV_Y(s1), UI_SwrColor(fmaxf(s0, s1)), 2.0f);
        }
#undef CV_Y
}

static void draw_row(int i, int k, int busy)
{
    int y0, y1;
    char s[40], a[24];
    const MS_BAND *b = &cur.b[i];
    row_rect(k, &y0, &y1);
    LCD_BeginFrame();
    LCD_FillRect(LCD_MakePoint(0, y0), LCD_MakePoint(479, y1), listView ? ((k & 1) ? UI_BG : C_ROW2) : C_ROW);
    if (busy)
        LCD_FillRect(LCD_MakePoint(0, y0), LCD_MakePoint(2, y1), UI_ACCENT);
    LCDColor nc = b->on ? UI_TEXT1 : UI_TEXT2;
    fmt_range(a, b->f0, b->f1);
    if (listView)
    {
        FONT_Write(FONT_FRAN, nc, 0, 8, y0 + 1, b->name);
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 92, y0 + 1, a);
        if (!b->on)
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 250, y0 + 1, "off (tap to measure)");
        else if (mDone[i] == 2)
            FONT_Write(FONT_FRAN, UI_WARN, 0, 250, y0 + 1, "out of range");
        else if (mDone[i] == 1)
        {
            swr_txt(s, mWorst[i]);
            FONT_Write_RightAlign(FONT_FRAN, UI_SwrColor(mWorst[i]), 0, 228, y0 + 1, 280, s);
            draw_stars(294, y0 + 9, mWorst[i], 5, 12);
            swr_txt(s, mMin[i]);
            fmt_mhz3(a, mFmin[i]);
            strcat(s, " @ ");
            strcat(s, a);
            FONT_Write(FONT_FRAN, UI_SwrColor(mMin[i]), 0, 360, y0 + 1, s);
        }
        else
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 250, y0 + 1, "...");
        LCD_EndFrame();
        return;
    }
    FONT_Write(FONT_FRAN, nc, 0, 8, y0 + 2, b->name);
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 8, y0 + 21, a);
    if (!b->on)
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 140, y0 + 11, "off  (tap to measure)");
        LCD_EndFrame();
        return;
    }
    if (mDone[i] == 2)
    {
        FONT_Write(FONT_FRAN, UI_WARN, 0, 140, y0 + 11, "out of the analyzer range");
        LCD_EndFrame();
        return;
    }
    if (mDone[i] == 1)
    {
        swr_txt(s, mWorst[i]);
        FONT_Write_RightAlign(FONT_FRANBIG, UI_SwrColor(mWorst[i]), 0, 112, y0 + 3, 168, s);
        draw_stars(178, y0 + 12, mWorst[i], 5, 12);
    }
    if (b->hasRef)
    {
        swr_txt(a, b->refWorst);
        if (cur.refDate[0] && strlen(cur.refDate) >= 10)
            sprintf(s, "%.2s/%.2s %s", cur.refDate + 8, cur.refDate + 5, a);
        else
            sprintf(s, "ref %s", a);
        LCDColor rc = UI_TEXT2;
        if (mDone[i] == 1 && mWorst[i] > b->refWorst + 0.1f)
            rc = UI_WARN;
        FONT_Write(FONT_FRAN, rc, 0, 172, y0 + 21, s);
    }
    draw_curve(i, y0 + 2, y1 - 1);
    if (mDone[i] == 1)
    {
        swr_txt(a, mMin[i]);
        sprintf(s, "min %s", a);
        FONT_Write(FONT_FRAN, UI_SwrColor(mMin[i]), 0, 404, y0 + 2, s);
        fmt_mhz3(a, mFmin[i]);
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 404, y0 + 21, a);
    }
    LCD_EndFrame();
}

static void draw_bar(void)
{
    LCD_FillRect(LCD_MakePoint(0, 237), LCD_MakePoint(479, 271), UI_BG);
    UI_HomeButton(0, 237, 79, 271);
    hit_add(0, 237, 48, 35, ID_HOME);
    bar_btn(0, "Snapshot", LCD_RGB(191, 97, 22), ID_SNAP);
    bar_btn(1, "Band sets", LCD_RGB(94, 53, 177), ID_SETS);
    bar_btn(2, listView ? "View: list" : "View: curves", LCD_RGB(0, 121, 107), ID_VIEW);
    if (curBuiltin < 0)
        bar_btn(3, "Save check", UI_OK, ID_CHECK);
    else
        bar_btn(3, "Copy to mine", UI_BTN, ID_COPY);
}

static void draw_screen(int oslMissing)
{
    char s[48];
    LCD_FillAll(UI_BG);
    nhits = 0;
    if (curBuiltin >= 0)
        sprintf(s, "%d bands", cur.n);
    else if (cur.osl >= 0)
        sprintf(s, oslMissing ? "OSL %c is empty" : "OSL %c %s", 'A' + cur.osl, OSL_GetSlotName(cur.osl));
    else
        sprintf(s, "%d band%s", cur.n, cur.n > 1 ? "s" : "");
    s[30] = 0;
    header(cur.name, s);
    if (oslMissing)
        FONT_Write(FONT_FRAN, UI_WARN, 0, 18 + FONT_GetStrPixelWidth(FONT_FRAN, cur.name), 7, s);
    if (npages() > 1)
    {
        sprintf(s, "%d/%d  >", page + 1, npages());
        btn(400, 0, 80, 30, s, LCD_RGB(0, 121, 107), ID_PAGE);
    }
    if (listView)
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 8, 31, "Band");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 92, 31, "MHz");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 236, 31, "worst");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 360, 31, "best");
    }
    if (cur.n == 0)
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 20, 100, "This set has no band. Band sets > Edit to add some.");
    }
    int pp = per_page();
    for (int k = 0; k < pp; k++)
    {
        int i = page * pp + k;
        if (i >= cur.n)
            break;
        draw_row(i, k, 0);
        int y0, y1;
        row_rect(k, &y0, &y1);
        hit_add(0, y0, 480, y1 - y0 + 1, ID_ROW + i);
    }
    draw_bar();
}

//Measures band i (21 points). Returns the id of a touched button, or -1 when done
static int measure_band(int i, int k)
{
    MS_BAND *b = &cur.b[i];
    uint32_t fmx = fmax_hz();
    if (b->f0 < BAND_FMIN || b->f1 > fmx)
    {
        mDone[i] = 2;
        draw_row(i, k, 0);
        return -1;
    }
    draw_row(i, k, 1);
    int nsc = CFG_GetParam(CFG_PARAM_MEAS_NSCANS);
    float sw[MS_NPT];
    for (int p = 0; p < MS_NPT; p++)
    {
        uint32_t f = b->f0 + (uint32_t)(((uint64_t)(b->f1 - b->f0) * p) / (MS_NPT - 1));
        GEN_SetMeasurementFreq(f);
        Sleep(p == 0 ? 10 : 2);
        DSP_Measure(f, 1, 1, nsc);
        float s = DSP_CalcVSWR(DSP_MeasuredZ());
        sw[p] = isnan(s) ? 99.f : fminf(s, 99.f);
        autosleep_timer = 30000;
        int id = ms_poll();
        if (id >= 0)
            return id; //interrupted : the last complete result of the band stays
    }
    memcpy(mSwr[i], sw, sizeof(sw));
    float w = 1.f, m = 1e9f;
    uint32_t fm = b->f0;
    for (int p = 0; p < MS_NPT; p++)
    {
        if (mSwr[i][p] > w)
            w = mSwr[i][p];
        if (mSwr[i][p] < m)
        {
            m = mSwr[i][p];
            fm = b->f0 + (uint32_t)(((uint64_t)(b->f1 - b->f0) * p) / (MS_NPT - 1));
        }
    }
    mWorst[i] = roundf(w * 100.f) / 100.f; //same rounding as the saved check
    mMin[i] = roundf(m * 100.f) / 100.f;
    mFmin[i] = fm;
    mDone[i] = 1;
    draw_row(i, k, 0);
    return -1;
}

static void snapshot(void)
{
    Date_Time_Stamp();
    char *fname = SCREENSHOT_SelectFileName();
    if (fname && strlen(fname))
    {
        SCREENSHOT_DeleteOldest();
        if (CFG_GetParam(CFG_PARAM_SCREENSHOT_FORMAT))
            SCREENSHOT_SavePNG(fname);
        else
            SCREENSHOT_Save(fname);
    }
    Sleep(500);
    SCREENSHOT_ClearStamp();
    draw_bar();
}

static void today(char *s)
{
    DWORD ft = get_fattime();
    if (!ft)
    {
        s[0] = 0;
        return;
    }
    sprintf(s, "%04u-%02u-%02u", (unsigned)((ft >> 25) + 1980), (unsigned)((ft >> 21) & 15), (unsigned)((ft >> 16) & 31));
}

static void save_check(void)
{
    int n = 0;
    for (int i = 0; i < cur.n; i++)
        if (cur.b[i].on && mDone[i] == 1)
            n++;
    if (n == 0)
    {
        message(UI_WARN, "Nothing measured yet", "Wait until the bands have their stars.");
        return;
    }
    char s[96];
    sprintf(s, "Keep today's result of %d band%s of %s?", n, n > 1 ? "s" : "", cur.name);
    if (!confirm(s, "It becomes the reference: grey curve and date at the next check.", "Save check"))
        return;
    for (int i = 0; i < cur.n; i++)
    {
        MS_BAND *b = &cur.b[i];
        if (!b->on || mDone[i] != 1)
            continue;
        b->hasRef = 1;
        b->refWorst = mWorst[i];
        b->refMin = mMin[i];
        b->refFmin = mFmin[i];
        for (int p = 0; p < MS_NPT; p++)
            b->refSwr[p] = (uint16_t)(fminf(mSwr[i][p], 600.f) * 100.f + 0.5f);
    }
    today(cur.refDate);
    if (!slot_save(curSlot, &cur))
        message(UI_BAD, "Not saved", "Check the SD card.");
    else
        message(UI_GOOD, "Check saved", cur.refDate[0] ? cur.refDate : 0);
}

static void toggle_band(int i)
{
    if (i < 0 || i >= cur.n)
        return;
    cur.b[i].on = !cur.b[i].on;
    mDone[i] = 0;
    if (curBuiltin >= 0)
    {
        builtinOn[curBuiltin] ^= 1u << i;
        state_save();
    }
    else
        slot_save(curSlot, &cur);
}

static void copy_builtin(void)
{
    static MS_SET t;
    int slot = slot_free();
    if (!slot)
    {
        message(UI_WARN, "No room", "10 sets already. Delete one first.");
        return;
    }
    t = cur;
    if (!ask_name(t.name, MS_SETLEN, "Name of your copy"))
        return;
    if (edit_set(slot, &t))
    {
        cur = t;
        curBuiltin = -1;
        curSlot = slot;
        state_save();
    }
}

void MultiSWR_Proc(void)
{
    while (TOUCH_IsPressed())
        Sleep(10);
    state_load();
    results_clear();
    int oslMissing = !set_osl_apply();
    draw_screen(oslMissing);
    int next = 0; //next band to measure, index on the page
    for (;;)
    {
        int pp = per_page(), id = -1;
        //next band on this page that is on
        int i = -1;
        for (int t = 0; t < pp; t++)
        {
            int k = (next + t) % pp, j = page * pp + k;
            if (j < cur.n && cur.b[j].on)
            {
                i = j;
                next = k + 1;
                break;
            }
        }
        if (i >= 0)
            id = measure_band(i, i - page * pp);
        else
        {
            autosleep_timer = 30000;
            id = ms_poll();
            if (id < 0)
            {
                Sleep(20);
                continue;
            }
        }
        if (id < 0)
            continue;
        int redraw = 1;
        switch (id)
        {
        case ID_HOME:
            state_save();
            LCD_FillAll(UI_BG);
            return;
        case ID_SNAP:
            snapshot();
            redraw = 0;
            break;
        case ID_SETS:
            if (sets_screen())
            {
                results_clear();
                oslMissing = !set_osl_apply();
                state_save();
            }
            break;
        case ID_VIEW:
            listView = !listView;
            page = 0;
            state_save();
            break;
        case ID_PAGE:
            page = (page + 1) % npages();
            break;
        case ID_CHECK:
            if (curBuiltin < 0)
                save_check();
            break;
        case ID_COPY:
            if (curBuiltin >= 0)
            {
                copy_builtin();
                results_clear();
                oslMissing = !set_osl_apply();
            }
            break;
        default:
            if (id >= ID_ROW)
                toggle_band(id - ID_ROW);
            break;
        }
        next = 0;
        if (redraw)
            draw_screen(oslMissing);
    }
}

//=====================================================================
// 2.4.6 : band sets for other screens (Find Freq.)
//---------------------------------------------------------------------
int MS_GetBands(int idx, MS_BANDLIST *bl)
{
    static MS_SET t;
    memset(bl, 0, sizeof(*bl));
    if (idx >= 0 && idx < NPSETS)
    {
        state_load_once();
        builtin_to(idx, &t);
    }
    else if (idx > 100 && idx <= 100 + MS_MAXU)
    {
        if (!slot_load(idx - 100, &t))
            return 0;
    }
    else
        return 0;
    strcpy(bl->name, t.name);
    bl->n = t.n > MS_LIST_MAX ? MS_LIST_MAX : t.n;
    for (int k = 0; k < bl->n; k++)
    {
        strcpy(bl->bname[k], t.b[k].name);
        bl->f0[k] = t.b[k].f0;
        bl->f1[k] = t.b[k].f1;
        bl->on[k] = t.b[k].on;
    }
    return 1;
}

int MS_ChooseSet(const char *title, int idx)
{
    static MS_SUM sum[MS_MAXU];
    int ids[NPSETS + MS_MAXU], n = 0, pg = 0;
    sum_all(sum);
    for (int i = 0; i < NPSETS; i++)
        ids[n++] = i;
    for (int i = 0; i < MS_MAXU; i++)
        if (sum[i].used)
            ids[n++] = 101 + i;
    for (int k = 0; k < n; k++)
        if (ids[k] == idx)
            pg = k / 8;
    int focus = idx;
    for (;;)
    {
        int npg = (n + 7) / 8;
        char s[40];
        LCD_FillAll(UI_BG);
        header(title, "");
        nhits = 0;
        if (npg > 1)
        {
            sprintf(s, "%d/%d  >", pg + 1, npg);
            btn(400, 0, 80, 30, s, LCD_RGB(0, 121, 107), 9);
        }
        for (int k = 0; k < 8 && pg * 8 + k < n; k++)
        {
            int id = ids[pg * 8 + k];
            int x = 4 + (k % 2) * 238, y = 34 + (k / 2) * 50;
            const char *nm, *sub;
            char d[40];
            LCDColor col;
            if (id < 100)
            {
                nm = pSets[id].name;
                sub = pSets[id].sub;
                col = pSets[id].col;
            }
            else
            {
                MS_SUM *u = &sum[id - 101];
                nm = u->name;
                sprintf(d, "my set, %d band%s", u->n, u->n > 1 ? "s" : "");
                sub = d;
                col = UI_ACCENT;
            }
            LCD_FillRoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 46), 6, UI_CARD);
            LCD_RoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + 233, y + 46), 6, id == focus ? UI_ACCENT : UI_GRID2);
            if (id == focus)
                LCD_RoundRect(LCD_MakePoint(x + 1, y + 1), LCD_MakePoint(x + 232, y + 45), 5, UI_ACCENT);
            LCD_FillRect(LCD_MakePoint(x + 3, y + 7), LCD_MakePoint(x + 6, y + 39), col);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, x + 14, y + 5, nm);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, x + 14, y + 25, sub);
            hit_add(x, y, 234, 47, 1000 + id);
        }
        bar_back("Back", 100, 0);
        btn(330, 237, 150, 35, "Search", UI_OK, 1);
        int r = ms_wait();
        if (r == 0)
            return -1;
        if (r == 9)
            pg = (pg + 1) % npg;
        else if (r == 1 && focus >= 0)
            return focus;
        else if (r >= 1000)
        {
            if (r - 1000 == focus)
                return focus;
            focus = r - 1000;
        }
    }
}

static const uint16_t cbCh[40] = { //kHz - 26000
    965, 975, 985, 1005, 1015, 1025, 1035, 1055, 1065, 1075, 1085, 1105, 1115, 1125, 1135, 1155,
    1165, 1175, 1185, 1205, 1215, 1225, 1255, 1235, 1245, 1265, 1275, 1285, 1295, 1305, 1315, 1325,
    1335, 1345, 1355, 1365, 1375, 1385, 1395, 1405 };

void MS_BandName(uint32_t hz, char *out)
{
    out[0] = 0;
    //channels first
    if (hz >= 26960000 && hz <= 27410000)
        for (int k = 0; k < 40; k++)
        {
            int32_t d = (int32_t)hz - (int32_t)(26000000 + cbCh[k] * 1000);
            if (d > -4000 && d < 4000)
            {
                sprintf(out, "CB  ch %d", k + 1);
                return;
            }
        }
    if (hz >= 446000000 && hz <= 446200000)
    {
        int c = (int)(((int64_t)hz - 446006250 + 6250) / 12500) + 1;
        if (c >= 1 && c <= 16)
            sprintf(out, "PMR446  ch %d", c);
        else
            strcpy(out, "PMR446");
        return;
    }
    if (hz >= 433062500 && hz <= 434787500)
    {
        int c = (int)(((int64_t)hz - 433075000 + 12500) / 25000) + 1;
        if (c >= 1 && c <= 69)
        {
            sprintf(out, "LPD433  ch %d", c);
            return;
        }
    }
    //narrowest built-in band that contains hz
    uint32_t best = 0xFFFFFFFF;
    for (int i = 0; i < NPSETS; i++)
        for (int k = 0; k < pSets[i].n; k++)
        {
            const MS_PBAND *b = &pSets[i].b[k];
            if (hz >= b->f0 && hz <= b->f1 && b->f1 - b->f0 < best)
            {
                best = b->f1 - b->f0;
                strcpy(out, b->name);
            }
        }
}

//2.4.6 : the MHz keypad, also used by Frequency calibration
int MS_FreqKeypad(const char *title, uint32_t *hz)
{
    return freq_keypad(title, hz);
}
