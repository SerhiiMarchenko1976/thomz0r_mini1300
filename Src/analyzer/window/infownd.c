/*
 * Mini1300 2.4.2 : écran Settings > Info.
 * Tout ce qu'on demande sur le forum quand quelqu'un pose une question : version exacte du firmware,
 * carte processeur, révision de la carte RF (saisie par l'utilisateur, l'appareil ne peut pas la lire),
 * quartz du Si5351, bande, carte SD, calibrations, réseau, batterie, température.
 * « Save to SD » écrit le tout dans /INFO1300.TXT, à joindre à un message ou à une issue.
 * Licence GPL v3.
 */
#include "usbd_cdcser.h"
#include <stdio.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "config.h"
#include "uitheme.h"
#include "help.h"
#include "keyboard.h"
#include "oslfile.h"
#include "netmain.h"
#include "httpsget.h"
#include "ff.h"
#include "stm32746g_discovery.h"
#include "stm32_ub_adc3_single.h"
#include "build_timestamp.h"
#include "infownd.h"

extern void Sleep(uint32_t);
extern uint32_t RTCpresent;

#define IC_HEAD    LCD_RGB(96, 125, 139)
#define X_SECT     8
#define X_LABEL    96
#define X_VALUE    196
#define Y0         42
#define ROW_H      19
#define BTN_Y      236
#define INFO_FILE  "/INFO1300.TXT"
#define RF_FILE    "/aa/rfboard.txt"

#ifndef HGREV_STR
#define HGREV_STR HGREVSTR(HGREV)
#endif

/* ---------- révision de la carte RF ---------- */

static char rfboard[INFO_RFBOARD_LEN + 1];

void INFO_LoadRfBoard(void)
{
    FIL fp;
    UINT br = 0;
    char b[64];
    rfboard[0] = 0;
    if (f_open(&fp, RF_FILE, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return;
    memset(b, 0, sizeof(b));
    f_read(&fp, b, sizeof(b) - 1, &br);
    f_close(&fp);
    int n = 0;
    for (char *p = b; *p && *p != '\r' && *p != '\n' && n < INFO_RFBOARD_LEN; p++)
        if (*p >= 32 && *p < 127 && *p != '"' && *p != '\\') //ASCII only, safe in the JSON of /api/info
            rfboard[n++] = *p;
    rfboard[n] = 0;
}

static int SaveRfBoard(void)
{
    FIL fp;
    UINT bw = 0;
    if (!rfboard[0])
        return f_unlink(RF_FILE) == FR_OK;
    f_mkdir(g_aa_dir);
    if (f_open(&fp, RF_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return 0;
    UINT len = strlen(rfboard);
    int ok = f_write(&fp, rfboard, len, &bw) == FR_OK && bw == len &&
             f_write(&fp, "\r\n", 2, &bw) == FR_OK && bw == 2;
    return f_close(&fp) == FR_OK && ok;
}

const char *INFO_RfBoard(void) { return rfboard; }
const char *INFO_Commit(void) { return HGREV_STR; }
const char *INFO_BuildDate(void) { return BUILD_TIMESTAMP; }

/* ---------- mesures internes ---------- */

//CPU temperature (°C x 10) from the internal sensor of the STM32F746 (ADC1, channels 17 and 18),
//corrected with the factory calibration values (30 and 110 °C at 3.3 V) and VREFINT.
#define TS_CAL1     (*(const uint16_t *)0x1FF0F44CU)
#define TS_CAL2     (*(const uint16_t *)0x1FF0F44EU)
#define VREFINT_CAL (*(const uint16_t *)0x1FF0F44AU)

static uint32_t adc1_read(uint32_t ch)
{
    static ADC_HandleTypeDef h;
    static int init = 0;
    if (!init)
    {
        __HAL_RCC_ADC1_CLK_ENABLE();
        h.Instance = ADC1;
        h.Init.ClockPrescaler = ADC3s_VORTEILER; //same as ADC3 (common prescaler)
        h.Init.Resolution = ADC_RESOLUTION_12B;
        h.Init.ScanConvMode = DISABLE;
        h.Init.ContinuousConvMode = DISABLE;
        h.Init.DiscontinuousConvMode = DISABLE;
        h.Init.NbrOfDiscConversion = 0;
        h.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
        h.Init.ExternalTrigConv = ADC_EXTERNALTRIGCONV_T1_CC1;
        h.Init.DataAlign = ADC_DATAALIGN_RIGHT;
        h.Init.NbrOfConversion = 1;
        h.Init.DMAContinuousRequests = DISABLE;
        h.Init.EOCSelection = DISABLE;
        if (HAL_ADC_Init(&h) != HAL_OK)
            return 0;
        init = 1;
    }
    ADC_ChannelConfTypeDef c;
    memset(&c, 0, sizeof(c));
    c.Channel = ch;
    c.Rank = 1;
    c.SamplingTime = ADC_SAMPLETIME_480CYCLES;
    if (HAL_ADC_ConfigChannel(&h, &c) != HAL_OK)
        return 0;
    ADC1->SQR3 = ch & 0x1F; //the HAL also writes the 0x10000000 flag of ADC_CHANNEL_TEMPSENSOR into SQR3
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++)
    {
        HAL_ADC_Start(&h);
        if (HAL_ADC_PollForConversion(&h, 10) != HAL_OK)
            return 0;
        sum += HAL_ADC_GetValue(&h);
    }
    HAL_ADC_Stop(&h);
    return sum / 16;
}

static int cpu_temp_x10(int *ok)
{
    uint32_t vref = adc1_read(ADC_CHANNEL_VREFINT);
    uint32_t ts = adc1_read(ADC_CHANNEL_TEMPSENSOR);
    *ok = 0;
    if (!vref || !ts || TS_CAL2 <= TS_CAL1 || TS_CAL1 == 0xFFFF || VREFINT_CAL == 0xFFFF)
        return 0;
    //reading at 3.3 V = ts * VREFINT_CAL / vref
    float t30 = (float)ts * (float)VREFINT_CAL / (float)vref;
    float t = 30.f + (t30 - (float)TS_CAL1) * 80.f / (float)(TS_CAL2 - TS_CAL1);
    *ok = 1;
    return (int)(t * 10.f + (t >= 0 ? 0.5f : -0.5f));
}

/* ---------- liste des lignes ---------- */

enum { K_SECT = 0, K_TEXT, K_GOOD, K_WARN, K_BAD };

typedef struct
{
    uint8_t kind;
    char label[18];
    char value[64];
} INFO_LINE;

#define MAXLINES 40
static INFO_LINE lines[MAXLINES];
static int nlines;
static int pageStart[8], npages;
#define ROWS_PER_PAGE 10

static void sect(const char *name)
{
    if (nlines >= MAXLINES) return;
    lines[nlines].kind = K_SECT;
    snprintf(lines[nlines].label, sizeof(lines[0].label), "%s", name);
    lines[nlines].value[0] = 0;
    nlines++;
}

static INFO_LINE *add(int kind, const char *label)
{
    static INFO_LINE dummy;
    if (nlines >= MAXLINES) return &dummy;
    INFO_LINE *l = &lines[nlines++];
    l->kind = kind;
    snprintf(l->label, sizeof(l->label), "%s", label);
    l->value[0] = 0;
    return l;
}
#define LINE(kind, label, ...) snprintf(add(kind, label)->value, sizeof(lines[0].value), __VA_ARGS__)

static const char *mhz(uint32_t hz, char *b)
{
    if (hz % 1000000 == 0)
        sprintf(b, "%lu MHz", (unsigned long)(hz / 1000000));
    else if (hz % 1000 == 0)
        sprintf(b, "%lu kHz", (unsigned long)(hz / 1000));
    else
        sprintf(b, "%lu Hz", (unsigned long)hz);
    return b;
}

static void fdate(const FILINFO *fi, char *b)
{
    sprintf(b, "%04u-%02u-%02u %02u:%02u", (fi->fdate >> 9) + 1980, (fi->fdate >> 5) & 15, fi->fdate & 31,
            fi->ftime >> 11, (fi->ftime >> 5) & 63);
}

static void collect(void)
{
    char a[24], b[24], d[24];
    FILINFO fi;
    nlines = 0;
    npages = 0;

    /* ---- page 1 : firmware et matériel ---- */
    pageStart[npages++] = nlines;
    sect("Firmware");
    LINE(K_TEXT, "Version", "%s (%s)", AAVERSION_CECV, HGREV_STR); //version and commit: precise enough

    sect("Hardware");
    {
        uint32_t id = DBGMCU->IDCODE, rev = id >> 16;
        const char *r = rev == 0x1000 ? "A" : rev == 0x1001 ? "Z" : "?";
        LINE(K_TEXT, "CPU board", "STM32F7%s, rev %s (%04lX), flash %u KB", (id & 0xFFF) == 0x449 ? "46" : "??",
             r, (unsigned long)rev, *(const uint16_t *)FLASHSIZE_BASE);
        const uint32_t *uid = (const uint32_t *)UID_BASE;
        LINE(K_TEXT, "CPU ID", "%08lX%08lX%08lX", (unsigned long)uid[2], (unsigned long)uid[1], (unsigned long)uid[0]);
    }
    if (rfboard[0])
        LINE(K_GOOD, "RF board", "%s (entered by you)", rfboard);
    else
        LINE(K_WARN, "RF board", "not entered: touch RF board below");
    LINE(K_TEXT, "Si5351 XTAL", "%s, corr. %d Hz, %s", mhz(CFG_GetParam(CFG_PARAM_SI5351_XTAL_FREQ), a),
         (int)(int16_t)CFG_GetParam(CFG_PARAM_SI5351_CORR),
         CFG_GetParam(CFG_PARAM_SI5351_CAPS) == 1 ? "6 pF" : CFG_GetParam(CFG_PARAM_SI5351_CAPS) == 2 ? "8 pF" : "10 pF");
    LINE(K_TEXT, "Band", "%s to %s (Si5351 max %s)", mhz(CFG_GetParam(CFG_PARAM_BAND_FMIN), a),
         mhz(CFG_GetParam(CFG_PARAM_BAND_FMAX), b), mhz(CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ), d));
    LINE(K_TEXT, "Clock", "%s", RTCpresent ? "DS3231 module" : "internal (no DS3231)");

    /* ---- page 2 : carte SD et calibrations ---- */
    pageStart[npages++] = nlines;
    sect("SD card");
    {
        FATFS *fs;
        DWORD fre = 0;
        if (f_getfree("0:", &fre, &fs) == FR_OK)
        {
            uint32_t tot = (uint32_t)((uint64_t)(fs->n_fatent - 2) * fs->csize / 2048); //MB, sectors of 512 bytes
            uint32_t fr = (uint32_t)((uint64_t)fre * fs->csize / 2048);
            LINE(K_GOOD, "Card", "present, %lu MB, FAT%s", (unsigned long)tot, fs->fs_type == FS_FAT32 ? "32" : "16");
            LINE(fr < 10 ? K_WARN : K_TEXT, "Free", "%lu MB", (unsigned long)fr);
        }
        else
            LINE(K_BAD, "Card", "not found or not readable");
        LINE(f_stat(g_aa_dir, &fi) == FR_OK ? K_TEXT : K_BAD, "/aa folder", "%s",
             f_stat(g_aa_dir, &fi) == FR_OK ? "present" : "missing (settings and calibrations)");
        LINE(K_TEXT, "Help pages", "%s", f_stat("/HELP", &fi) == FR_OK ? "/HELP present" : "not installed");
    }

    sect("Calibration");
    {
        int fl = OSL_ErrCorrFiles();
        char ds[24] = "";
        char p[40];
        sprintf(p, "%s/errcorr.osl", g_cfg_osldir);
        if (f_stat(p, &fi) == FR_OK)
            fdate(&fi, ds);
        if (OSL_IsErrCorrLoaded())
            LINE(K_GOOD, "HW", "loaded, %s", ds);
        else
            LINE(K_BAD, "HW", "not done");
        LINE(K_TEXT, "HW copies", "previous: %s, first: %s", (fl & 2) ? "yes" : "no", (fl & 1) ? "yes" : "no");
        int sel = OSL_GetSelected();
        if (sel >= 0 && OSL_IsSelectedValid())
        {
            int st = OSL_SlotState(sel, d);
            const char *nm = OSL_GetSlotName(sel);
            const char *w = st == OSL_SLOT_OTHERHW ? ", other HW: redo it" : st == OSL_SLOT_OTHERCFG ? ", other band" : "";
            LINE(st == OSL_SLOT_OK || st == OSL_SLOT_NOINFO ? K_GOOD : K_WARN, "OSL", "file %s%s%s, %s%s",
                 OSL_GetSelectedName(), nm[0] ? " " : "", nm, d, w);
        }
        else
            LINE(K_BAD, "OSL", "not calibrated");
        LINE(K_TEXT, "OSL kit", "R0 %lu, load %lu ohm, cable ext. %lu cm",
             (unsigned long)CFG_GetParam(CFG_PARAM_R0), (unsigned long)CFG_GetParam(CFG_PARAM_OSL_RLOAD),
             (unsigned long)CFG_GetParam(CFG_PARAM_CABLE_LEN_CM));
        if (OSL_TXCorrDate(ds))
            LINE(K_GOOD, "S21", "done, %s", ds);
        else
            LINE(K_TEXT, "S21", "not done");
    }

    /* ---- page 3 : état ---- */
    pageStart[npages++] = nlines;
    sect("Status");
    {
        const char *st = NET_StatusString();
        if (NET_IsUp())
            LINE(K_GOOD, "Ethernet", "%s (%s.local)", NET_IpString(), NET_HOSTNAME);
        else if (!strcmp(st, "absent"))
            LINE(K_TEXT, "Ethernet", "no Ethernet chip");
        else if (!strcmp(st, "cable"))
            LINE(K_TEXT, "Ethernet", "no cable");
        else
            LINE(K_WARN, "Ethernet", "cable, waiting for DHCP");
        LINE(CDCSER_IsConnected() ? K_GOOD : K_TEXT, "USB serial", "%s", //2.4.2 : prise USB FS (CN13)
             CDCSER_IsConnected() ? "connected (USB FS socket)" : "not connected (USB FS socket)");
        LINE(K_TEXT, "Time", "%s", HG_TimeKnown() ? "set by NTP" : (RTCpresent ? "DS3231" : "internal clock"));

        uint32_t fac = CFG_GetParam(CFG_PARAM_Volt_max_Factor);
        if (fac == 0) fac = 614;
        uint32_t raw = UB_ADC3_SINGLE_Read_MW(ADC_PF9);
        float v = (float)raw / (float)fac;
        LINE(K_TEXT, "Battery", "%.2f V (ADC %lu)%s", v, (unsigned long)raw,
             CFG_GetParam(CFG_PARAM_Volt_max_Display) == 0 ? ", display off" : "");

        int ok, t = cpu_temp_x10(&ok);
        if (ok)
            LINE(t > 700 ? K_WARN : K_TEXT, "CPU temp.", "%d.%d C", t / 10, (t < 0 ? -t : t) % 10);
        else
            LINE(K_TEXT, "CPU temp.", "not available");
        uint32_t rc = BSP_I2C_GetRecoveries();
        LINE(rc ? K_WARN : K_TEXT, "I2C recov.", "%lu%s", (unsigned long)rc, rc ? " (bus unblocked, see help)" : "");
        uint32_t up = HAL_GetTick() / 1000;
        if (up < 15 * 60) //2.4.5 : temps de chauffe avant une calibration
            LINE(K_WARN, "Uptime", "%lu min (warming up, %lu min left)", (unsigned long)(up / 60),
                 (unsigned long)(15 - up / 60));
        else
            LINE(K_GOOD, "Uptime", "%lu h %02lu min (warm)", (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60));
    }
    pageStart[npages] = nlines;
}

/* ---------- affichage ---------- */

static int page;

static LCDColor kcolor(int k)
{
    return k == K_GOOD ? UI_GOOD : k == K_WARN ? UI_WARN : k == K_BAD ? UI_BAD : UI_TEXT1;
}

static void draw_status(const char *msg, LCDColor c)
{
    LCD_FillRect(LCD_MakePoint(0, BTN_Y - 20), LCD_MakePoint(479, BTN_Y - 2), UI_BG);
    if (msg)
        FONT_Write(FONT_FRAN, c, UI_BG, X_SECT, BTN_Y - 19, msg);
}

static void draw_all(void)
{
    char t[32];
    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    sprintf(t, "Info (%d/%d)", page + 1, npages);
    UI_Header(t, IC_HEAD, 479);
    HELP_SetTopic("INFO");
    int y = Y0;
    for (int i = pageStart[page]; i < pageStart[page + 1] && y < BTN_Y - 20; i++)
    {
        INFO_LINE *l = &lines[i];
        if (l->kind == K_SECT)
        {
            if (y > Y0) y += 3;
            FONT_Write(FONT_FRAN, UI_ACCENT, UI_BG, X_SECT, y, l->label);
            continue; //the first line of the section is written on the same row
        }
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X_LABEL, y, l->label);
        //cut to the screen width
        char v[sizeof(l->value)];
        strcpy(v, l->value);
        int len = (int)strlen(v);
        while (len > 3 && FONT_GetStrPixelWidth(FONT_FRAN, v) > 476 - X_VALUE)
        {
            len--;
            strcpy(v + len - 3, "...");
        }
        FONT_Write(FONT_FRAN, kcolor(l->kind), UI_BG, X_VALUE, y, v);
        y += ROW_H;
    }
    UI_Button(0, BTN_Y, 100, 34, "Back", FONT_FRANBIG, UI_EXIT);
    UI_Button(106, BTN_Y, 104, 34, "Next page", FONT_FRAN, UI_BTN);
    UI_Button(216, BTN_Y, 120, 34, "RF board", FONT_FRAN, UI_F_VIEW);
    UI_Button(342, BTN_Y, 138, 34, "Save to SD", FONT_FRAN, UI_F_FILE);
    LCD_EndFrame();
}

/* ---------- rapport texte ---------- */

static int save_report(void)
{
    FIL fp;
    UINT bw;
    char b[128];
    if (f_open(&fp, INFO_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return 0;
    DWORD ft = get_fattime();
    int n = snprintf(b, sizeof(b), "Mini1300 info, %04lu-%02lu-%02lu %02lu:%02lu\r\n",
                     (unsigned long)((ft >> 25) + 1980), (unsigned long)((ft >> 21) & 15), (unsigned long)((ft >> 16) & 31),
                     (unsigned long)((ft >> 11) & 31), (unsigned long)((ft >> 5) & 63));
    n += snprintf(b + n, sizeof(b) - n, "Firmware built %s\r\n", BUILD_TIMESTAMP);
    int ok = (unsigned)n < sizeof(b) && f_write(&fp, b, n, &bw) == FR_OK && bw == (UINT)n;
    for (int i = 0; i < nlines && ok; i++)
    {
        if (lines[i].kind == K_SECT)
            n = snprintf(b, sizeof(b), "\r\n[%s]\r\n", lines[i].label);
        else
            n = snprintf(b, sizeof(b), "%-12s %s\r\n", lines[i].label, lines[i].value);
        ok = (unsigned)n < sizeof(b) && f_write(&fp, b, n, &bw) == FR_OK && bw == (UINT)n;
    }
    return f_close(&fp) == FR_OK && ok;
}

/* ---------- écran « RF board » ---------- */

static void rf_draw(int failed)
{
    static const char *txt[] = {
        "The analyzer cannot read it: look at the RF board (the board",
        "with the RF sockets, on top of the Discovery board).",
        "1. Read the marking printed on it, e.g. Mini1300-V11.",
        "2. Find the Si5351 chip (e.g. U4) and its crystal (e.g. Y1,",
        "    27 MHz). It must match Configuration > Si5351 XTAL.",
        "3. Note where the second coax (S2) goes.",
        "4. Take photos of both sides for a forum post or an issue.",
    };
    char t[48];
    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_Header("RF board revision", IC_HEAD, 479);
    HELP_SetTopic("RFBOARD");
    for (unsigned i = 0; i < sizeof(txt) / sizeof(txt[0]); i++)
        FONT_Write(FONT_FRAN, i < 2 ? UI_TEXT2 : UI_TEXT1, UI_BG, X_SECT, 42 + i * 19 + (i >= 2 ? 6 : 0), txt[i]);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X_SECT, 190, "Your board:");
    snprintf(t, sizeof(t), "%s", rfboard[0] ? rfboard : "(not entered)");
    FONT_Write(FONT_FRANBIG, rfboard[0] ? UI_ACCENT : UI_WARN, UI_BG, 100, 180, t);
    UI_Button(0, BTN_Y, 100, 34, "Back", FONT_FRANBIG, UI_EXIT);
    if (failed)
        FONT_Write(FONT_FRAN, UI_BAD, UI_BG, X_SECT, 215, "Could not save RF board. Check SD card.");
    UI_Button(216, BTN_Y, 120, 34, "Clear", FONT_FRAN, UI_BTN);
    UI_Button(342, BTN_Y, 138, 34, "Enter", FONT_FRAN, UI_OK);
    LCD_EndFrame();
}

static void rf_screen(void)
{
    LCDPoint pt;
    while (TOUCH_IsPressed())
        Sleep(10);
    rf_draw(0);
    for (;;)
    {
        Sleep(20);
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed())
            Sleep(10);
        if (pt.y < BTN_Y)
            continue;
        if (pt.x < 100)
            return;
        if (pt.x >= 216 && pt.x < 336 && rfboard[0])
        {
            rfboard[0] = 0;
            int failed = !SaveRfBoard();
            if (failed) INFO_LoadRfBoard();
            rf_draw(failed);
        }
        else if (pt.x >= 342)
        {
            char b[INFO_RFBOARD_LEN + 1];
            int failed = 0;
            strcpy(b, rfboard);
            if (KeyboardWindowEx(b, INFO_RFBOARD_LEN, "RF board"))
            {
                strcpy(rfboard, b);
                //same filter as when reading the file
                int n = 0;
                for (char *p = b; *p; p++)
                    if (*p >= 32 && *p < 127 && *p != '"' && *p != '\\')
                        rfboard[n++] = *p;
                rfboard[n] = 0;
                while (n > 0 && rfboard[n - 1] == ' ')
                    rfboard[--n] = 0;
                failed = !SaveRfBoard();
                if (failed) INFO_LoadRfBoard();
            }
            while (TOUCH_IsPressed())
                Sleep(10);
            rf_draw(failed);
        }
    }
}

/* ---------- Settings > Info ---------- */

void INFO_Proc(void)
{
    LCDPoint pt;
    while (TOUCH_IsPressed())
        Sleep(10);
    page = 0;
    collect();
    draw_all();
    for (;;)
    {
        Sleep(20);
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed())
            Sleep(10);
        if (pt.y < BTN_Y)
            continue;
        if (pt.x < 100)
        {
            HELP_SetTopic(0);
            return;
        }
        if (pt.x >= 106 && pt.x < 210)
        {
            page = (page + 1) % npages;
            collect(); //status values change
            draw_all();
        }
        else if (pt.x >= 216 && pt.x < 336)
        {
            rf_screen();
            collect();
            draw_all();
        }
        else if (pt.x >= 342)
        {
            collect();
            draw_all();
            if (save_report())
                draw_status("Saved to " INFO_FILE " on the SD card.", UI_GOOD);
            else
                draw_status("Could not write " INFO_FILE " (SD card?).", UI_BAD);
        }
    }
}
