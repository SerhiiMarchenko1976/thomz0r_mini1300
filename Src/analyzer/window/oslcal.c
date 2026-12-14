/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 *
 *   2.2-1: OSL and HW calibration rewritten as step-by-step assistants
 *   (instructions, progress with time left and Stop, check of each standard,
 *   final check on the load before saving, HW calibration protected by backups).
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <complex.h>
#include "config.h"
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "hit.h"
#include "textbox.h"
#include "oslfile.h"
#include "uitheme.h"
#include "dsp.h"
#include "gen.h"
#include "ff.h"
#include "help.h" //2.3

extern void Sleep(uint32_t);
extern uint32_t HAL_GetTick(void);
extern void NET_Poll(void);

static uint32_t rqExit = 0;
static uint32_t shortScanned = 0;
static uint32_t loadScanned = 0;
static uint32_t openScanned = 0;
static char progresstxt[16];
static int progressval;
static TEXTBOX_t hbEx;
static TEXTBOX_t hbScanShort;
static uint32_t hbScanShortIdx;
static TEXTBOX_t hbScanProgress;
static uint32_t hbScanProgressId;
static TEXTBOX_CTX_t osl_ctx = {0};
extern volatile uint32_t autosleep_timer;

static void _hit_ex(void)
{
    rqExit = 1;
}

static void progress_cb(uint32_t new_percent)
{
    if (new_percent == progressval || new_percent > 100)
        return;
    progressval = new_percent;
    sprintf(progresstxt, "%u%%", (unsigned int)progressval);
    TEXTBOX_SetText(&osl_ctx, hbScanProgressId, progresstxt);
    autosleep_timer = 30000; //CFG_GetParam(CFG_PARAM_LOWPWR_TIME);
}

//=====================================================================
// Small UI kit for the assistants (theme 2.x)
//---------------------------------------------------------------------
#define CAL_TEAL    LCD_RGB(0, 150, 136)
#define CAL_HWCOL   LCD_RGB(255, 87, 34)
#define CAL_WARN    LCD_RGB(255, 167, 38)
#define CAL_GOOD    LCD_RGB(102, 187, 106)
#define CAL_BAD     LCD_RGB(239, 83, 80)
#define KIT_ODD     LCD_RGB(200, 110, 0)
#define BTN_Y       238
#define BTN_H       34
#define MAXBTN      10

typedef struct { int x, y, w, h, id; } CALBTN;
static CALBTN btns[MAXBTN];
static int nbtns;

static void cal_screen(const char *title, LCDColor accent)
{
    LCD_FillAll(UI_BG);
    UI_Header(title, accent, 479);
    HELP_SetTopic(accent == CAL_HWCOL ? "HWCAL" : "OSL"); //2.3 : touche « ? » à côté de Cancel / Back
    nbtns = 0;
}

static void cal_btn(int x, int w, const char *label, LCDColor fill, int id)
{
    if (x == 0 && id == 0 && HELP_Topic() && strcmp(label, "Cancel") == 0)
    {   //2.3 : touche « ? » collée à droite de Cancel
        HELP_Key(HELP_Topic(), w - 40, BTN_Y + 2, w - 3, BTN_Y + BTN_H - 3);
        w -= 42;
    }
    UI_Button(x, BTN_Y, w, BTN_H, label, FONT_FRANBIG, fill);
    if (nbtns < MAXBTN)
        btns[nbtns++] = (CALBTN){ x, BTN_Y, w, BTN_H, id };
}

static void cal_btn_at(int x, int y, int w, int h, const char *label, LCDColor fill, int id)
{
    UI_Button(x, y, w, h, label, FONT_FRAN, fill);
    if (nbtns < MAXBTN)
        btns[nbtns++] = (CALBTN){ x, y, w, h, id };
}

static void cal_text(int y, LCDColor c, const char *s)
{
    FONT_Write(FONT_FRAN, c, UI_BG, 12, y, s);
}

static void cal_big(int y, LCDColor c, const char *s)
{
    FONT_Write(FONT_FRANBIG, c, UI_BG, 12, y, s);
}

//Waits for a touch on one of the buttons, returns its id
static int cal_wait(void)
{
    LCDPoint pt;
    while (TOUCH_IsPressed())
        Sleep(10);
    for (;;)
    {
        autosleep_timer = 30000;
        if (TOUCH_Poll(&pt))
        {
            for (int i = 0; i < nbtns; i++)
            {
                if ((int)pt.x >= btns[i].x && (int)pt.x < btns[i].x + btns[i].w &&
                    (int)pt.y >= btns[i].y && (int)pt.y < btns[i].y + btns[i].h)
                {
                    while (TOUCH_IsPressed())
                        Sleep(10);
                    Sleep(50);
                    return btns[i].id;
                }
            }
        }
        Sleep(20);
    }
}

//---------------------------------------------------------------------
// Scan progress: bar, percent, time left, Stop button (polled at every point)
//---------------------------------------------------------------------
#define PB_X 20
#define PB_Y 150
#define PB_W 440
#define PB_H 24
static uint32_t scanT0;
static int scanLastPct;
static uint32_t lastScanMs; //duration of the last full scan, for the estimate

static void scan_cb(uint32_t pct)
{
    LCDPoint pt;
    static uint32_t ncb;
    autosleep_timer = 30000;
    if ((++ncb & 15) == 0)
        NET_Poll(); //network (and remote touch) stays alive during the scan
    if (!OSL_StopRequest && TOUCH_Poll(&pt) && pt.x >= 360 && pt.y >= BTN_Y)
    {
        OSL_StopRequest = 1;
        LCD_FillRect(LCD_MakePoint(PB_X, PB_Y - 26), LCD_MakePoint(PB_X + PB_W, PB_Y - 4), UI_BG);
        FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, PB_X, PB_Y - 24, "Stopping...");
    }
    if ((int)pct == scanLastPct || pct > 100 || OSL_StopRequest)
        return;
    scanLastPct = pct;
    int w = (PB_W - 4) * (int)pct / 100;
    if (w > 0)
        LCD_FillRect(LCD_MakePoint(PB_X + 2, PB_Y + 2), LCD_MakePoint(PB_X + 2 + w, PB_Y + PB_H - 2), CAL_TEAL);
    char s[64];
    uint32_t el = HAL_GetTick() - scanT0;
    if (pct >= 3)
    {
        uint32_t left = (uint32_t)((uint64_t)el * (100 - pct) / pct / 1000);
        sprintf(s, "%u %%   about %u:%02u left", (unsigned)pct, (unsigned)(left / 60), (unsigned)(left % 60));
    }
    else
        sprintf(s, "%u %%", (unsigned)pct);
    LCD_FillRect(LCD_MakePoint(PB_X, PB_Y - 26), LCD_MakePoint(PB_X + PB_W, PB_Y - 4), UI_BG);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, PB_X, PB_Y - 24, s);
}

static void scan_begin(const char *title, LCDColor accent, const char *what)
{
    cal_screen(title, accent);
    cal_big(50, LCD_WHITE, what);
    cal_text(84, UI_TEXT2, "Do not touch the cable or the standard during the scan.");
    LCD_Rectangle(LCD_MakePoint(PB_X, PB_Y), LCD_MakePoint(PB_X + PB_W, PB_Y + PB_H), UI_TEXT2);
    cal_btn(360, 120, "Stop", UI_EXIT, 0);
    scanT0 = HAL_GetTick();
    scanLastPct = -1;
    OSL_StopRequest = 0;
    scan_cb(0);
}

static void scan_end(int completed)
{
    if (completed)
        lastScanMs = HAL_GetTick() - scanT0;
    while (TOUCH_IsPressed())
        Sleep(10);
}

static uint32_t cal_npoints(void)
{
    uint32_t fmin = CFG_GetParam(CFG_PARAM_BAND_FMIN), fmax = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    return (fmax - 150000000ul) / 300000ul + (150000000ul - fmin) / 100000ul + 1;
}

static void fmt_z(char *s, const char *pre, float complex z)
{
    float r = crealf(z), x = cimagf(z);
    if (fabsf(r) > 9999.f || fabsf(x) > 9999.f || isnan(r) || isnan(x))
        sprintf(s, "%sZ very high (open)", pre);
    else
        sprintf(s, "%sZ = %.1f %c j%.1f Ohm", pre, r, x < 0.f ? '-' : '+', fabsf(x));
}

//=====================================================================
// OSL calibration assistant
//---------------------------------------------------------------------
static const char *stdName[3] = { "SHORT", "LOAD", "OPEN" };

static const uint32_t rShortV[] = { 0, 5, 10 };
static const uint32_t rLoadV[]  = { 50, 75, 100, 150 };
static const uint32_t rOpenV[]  = { 300, 333, 500, 750, 1000, 999999 };
static const uint32_t nScansV[] = { 1, 3, 5, 7, 9, 11, 15 };

static uint32_t cycle(const uint32_t *v, int n, uint32_t cur)
{
    for (int i = 0; i < n; i++)
        if (v[i] == cur)
            return v[(i + 1) % n];
    return v[0];
}

static void ohm_txt(char *s, uint32_t r)
{
    if (r >= 10000)
        strcpy(s, "open");
    else
        sprintf(s, "%u Ohm", (unsigned)r);
}

//Does the OSL file of index i exist on the SD card?
static int osl_file_exists(int i)
{
    char path[64];
    FILINFO fi;
    sprintf(path, "%s/%c.osl", g_cfg_osldir, 'A' + i);
    return f_stat(path, &fi) == FR_OK;
}

//0 = Cancel, 1 = Start
static int osl_intro(void)
{
    char s[96], a[16], b[16], c[16];
    for (;;)
    {
        cal_screen("OSL Calibration  -  1/5  Settings", CAL_TEAL);
        int sel = OSL_GetSelected();
        if (sel < 0)
        {
            cal_text(44, CAL_WARN, "No calibration file selected: tap File to choose one (A to P).");
            sprintf(s, "File: none");
        }
        else
            sprintf(s, "File: %s (%s)", OSL_GetSelectedName(), osl_file_exists(sel) ? "will be replaced" : "new");
        //values that differ from a standard kit (short 0, load 50, open) are shown in orange
        int oddS = CFG_GetParam(CFG_PARAM_OSL_RSHORT) != 0;
        int oddL = CFG_GetParam(CFG_PARAM_OSL_RLOAD) != 50;
        int oddO = CFG_GetParam(CFG_PARAM_OSL_ROPEN) < 10000;
        if (sel >= 0 && (oddS || oddL || oddO))
            cal_text(44, CAL_WARN, "Orange: not a standard kit value. Is it really your kit?");
        cal_btn_at(12, 64, 228, 30, s, UI_BTN, 10);
        ohm_txt(a, CFG_GetParam(CFG_PARAM_OSL_RSHORT));
        sprintf(s, "Short: %s", a);
        cal_btn_at(248, 64, 220, 30, s, oddS ? KIT_ODD : UI_BTN, 11);
        ohm_txt(b, CFG_GetParam(CFG_PARAM_OSL_RLOAD));
        sprintf(s, "Load: %s", b);
        cal_btn_at(12, 100, 228, 30, s, oddL ? KIT_ODD : UI_BTN, 12);
        ohm_txt(c, CFG_GetParam(CFG_PARAM_OSL_ROPEN));
        sprintf(s, "Open: %s", c);
        cal_btn_at(248, 100, 220, 30, s, oddO ? KIT_ODD : UI_BTN, 13);
        cal_text(140, UI_TEXT2, "Tap a value to change it: it must match your calibration kit.");
        cal_text(160, LCD_WHITE, "3 standards in turn: short, open, load. On the port, or at the cable end.");
        sprintf(s, "Each scan measures %u frequencies, %.1f to %u MHz, averaging %u.",
                (unsigned)cal_npoints(), CFG_GetParam(CFG_PARAM_BAND_FMIN) / 1e6f,
                (unsigned)(CFG_GetParam(CFG_PARAM_BAND_FMAX) / 1000000ul), (unsigned)CFG_GetParam(CFG_PARAM_OSL_NSCANS));
        cal_text(180, LCD_WHITE, s);
        cal_text(200, UI_TEXT2, "Nothing is saved before the final check (step 5).");
        cal_btn(0, 120, "Cancel", UI_EXIT, 0);
        sprintf(s, "Avg %u", (unsigned)CFG_GetParam(CFG_PARAM_OSL_NSCANS));
        cal_btn(180, 120, s, UI_BTN, 14);
        if (sel >= 0)
            cal_btn(360, 120, "Start", UI_OK, 1);

        switch (cal_wait())
        {
        case 0:
            return 0;
        case 1:
            return 1;
        case 10:
            OSL_Select(sel < 0 ? 0 : (sel + 1) % 16); //saves the choice and loads that file
            break;
        case 11:
            CFG_SetParam(CFG_PARAM_OSL_RSHORT, cycle(rShortV, 3, CFG_GetParam(CFG_PARAM_OSL_RSHORT)));
            CFG_Flush();
            break;
        case 12:
            CFG_SetParam(CFG_PARAM_OSL_RLOAD, cycle(rLoadV, 4, CFG_GetParam(CFG_PARAM_OSL_RLOAD)));
            CFG_Flush();
            break;
        case 13:
            CFG_SetParam(CFG_PARAM_OSL_ROPEN, cycle(rOpenV, 6, CFG_GetParam(CFG_PARAM_OSL_ROPEN)));
            CFG_Flush();
            break;
        case 14:
            CFG_SetParam(CFG_PARAM_OSL_NSCANS, cycle(nScansV, 7, CFG_GetParam(CFG_PARAM_OSL_NSCANS)));
            CFG_Flush();
            break;
        }
    }
}

//One standard: 0 = cancel, 1 = done (scanned and accepted)
//which: 0 short, 1 load, 2 open ; step: number shown (2..4)
static int osl_step(int which, int step)
{
    char s[96], t[64];
    const char *note = NULL;
    for (;;)
    {
        //Prompt
        sprintf(t, "OSL Calibration  -  %d/5  %s", step, stdName[which]);
        cal_screen(t, CAL_TEAL);
        sprintf(s, "Connect the %s standard", stdName[which]);
        cal_big(50, LCD_WHITE, s);
        cal_text(84, LCD_WHITE, "where you want to measure: on the analyser port, or at the end");
        cal_text(104, LCD_WHITE, "of your cable to remove it. Tighten it, then press Start.");
        if (which == 1)
        {
            char r[16];
            ohm_txt(r, CFG_GetParam(CFG_PARAM_OSL_RLOAD));
            sprintf(s, "Load expected: %s. It stays connected for the final check.", r);
            cal_text(134, UI_TEXT2, s);
        }
        if (lastScanMs)
        {
            sprintf(s, "This scan takes about %u:%02u.", (unsigned)(lastScanMs / 60000), (unsigned)(lastScanMs / 1000 % 60));
            cal_text(160, UI_TEXT2, s);
        }
        if (note)
            cal_text(186, CAL_WARN, note);
        cal_btn(0, 120, "Cancel", UI_EXIT, 0);
        cal_btn(360, 120, "Start", UI_OK, 1);
        if (cal_wait() == 0)
            return 0;

        //Scan
        sprintf(s, "Scanning the %s...", stdName[which]);
        scan_begin(t, CAL_TEAL, s);
        int ok = (which == 0) ? OSL_ScanShort(scan_cb) : (which == 1) ? OSL_ScanLoad(scan_cb) : OSL_ScanOpen(scan_cb);
        scan_end(ok);
        if (!ok)
        {
            note = "Stopped: this standard was not recorded.";
            continue;
        }

        //Check, with the previous calibration of this file
        float complex g = 0;
        int found = OSL_CheckStandard(which, &g);
        cal_screen(t, CAL_TEAL);
        int bad = (found >= 0 && found != which);
        float complex zp = OSL_ZFromG(g, 50.f); //at 1 MHz, with the previous calibration
        float rl = (float)CFG_GetParam(CFG_PARAM_OSL_RLOAD);
        int off = (!bad && found == 1 && cabsf(zp - rl) > 0.2f * rl); //load far from its value
        if (off)
            bad = 1;
        if (found < 0)
        {
            sprintf(s, "%s recorded", stdName[which]);
            cal_big(46, LCD_WHITE, s);
            cal_text(80, UI_TEXT2, "No previous calibration in this file: it cannot be checked now.");
            cal_text(98, UI_TEXT2, "Step 5 lets you check the result with each standard.");
        }
        else if (off)
        {
            sprintf(s, "LOAD reads %.1f Ohm, expected %.0f", crealf(zp), rl);
            cal_big(46, CAL_WARN, s);
            fmt_z(s, "With the previous calibration, at 1 MHz: ", zp);
            cal_text(80, UI_TEXT2, s);
            cal_text(98, LCD_WHITE, "Check the load and the Load value in step 1, then Redo.");
            cal_text(116, LCD_WHITE, "If you trust this load more than the old calibration, Keep it.");
        }
        else if (bad)
        {
            sprintf(s, "This looks like the %s!", stdName[found]);
            cal_big(46, CAL_BAD, s);
            sprintf(s, "Expected the %s. Check what is connected, then Redo.", stdName[which]);
            cal_text(80, LCD_WHITE, s);
            cal_text(98, LCD_WHITE, "If you are sure, Keep it (e.g. very different cable than before).");
        }
        else
        {
            sprintf(s, "%s OK", stdName[which]);
            cal_big(46, CAL_GOOD, s);
            fmt_z(s, "With the previous calibration, at 1 MHz: ", zp);
            cal_text(80, UI_TEXT2, s);
        }
        cal_btn(0, 120, "Cancel", UI_EXIT, 0);
        cal_btn(180, 120, "Redo", UI_BTN, 2);
        cal_btn(360, 120, bad ? "Keep" : "Next", bad ? CAL_WARN : UI_OK, 1);
        int r = cal_wait();
        if (r == 0)
            return 0;
        if (r == 1)
            return 1;
        note = NULL;
    }
}

//Final check: corrected measurement of the load at a few frequencies.
//0 cancel, 1 saved, 2 redo all
static int osl_verify(void)
{
    static const uint32_t fq[] = { 1800000, 7100000, 14100000, 28500000, 50100000, 145000000, 435000000, 1296000000 };
    char s[96];
    float rl = (float)CFG_GetParam(CFG_PARAM_OSL_RLOAD);

    OSL_CalculateNoStore(); //coefficients in memory only
    uint32_t cable = CFG_GetParam(CFG_PARAM_CABLE_LEN_CM);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0); //check at the calibration plane, without port extension
    for (;;)
    {
        cal_screen("OSL Calibration  -  5/5  Check", CAL_TEAL);
        sprintf(s, "LOAD connected: R close to %.0f Ohm, X close to 0, SWR close to 1.00.", rl);
        cal_text(40, LCD_WHITE, s);
        cal_text(58, UI_TEXT2, "To double-check, connect the SHORT or the OPEN and tap Measure.");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 40, 82, "MHz");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 140, 82, "R");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 240, 82, "X");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 330, 82, "SWR");
        float worst = 1.f;
        int y = 96, n = 0, nShort = 0, nOpen = 0, nLoad = 0;
        for (unsigned i = 0; i < sizeof(fq) / sizeof(fq[0]); i++)
        {
            if (fq[i] < CFG_GetParam(CFG_PARAM_BAND_FMIN) || fq[i] > CFG_GetParam(CFG_PARAM_BAND_FMAX))
                continue;
            autosleep_timer = 30000;
            DSP_Measure(fq[i], 1, 1, CFG_GetParam(CFG_PARAM_OSL_NSCANS));
            float complex z = DSP_MeasuredZ();
            float complex g = (z - rl) / (z + rl);
            float ag = cabsf(g);
            float complex g50 = (z - 50.f) / (z + 50.f);
            if (cabsf(g50) > 0.6f)
            {
                if (crealf(g50) < 0.f) nShort++; else nOpen++;
            }
            else
                nLoad++;
            float swr = (ag < 0.999f) ? (1.f + ag) / (1.f - ag) : 999.f;
            if (swr > worst)
                worst = swr;
            LCDColor c = swr <= 1.10f ? CAL_GOOD : swr <= 1.30f ? CAL_WARN : CAL_BAD;
            if (cabsf(g50) > 0.6f)
                c = LCD_WHITE;
            sprintf(s, "%.1f", fq[i] / 1e6f);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 40, y, s);
            sprintf(s, "%.1f", crealf(z));
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 140, y, s);
            sprintf(s, "%.1f", cimagf(z));
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 240, y, s);
            if (swr > 99.f)
                strcpy(s, ">99");
            else
                sprintf(s, "%.2f", swr);
            FONT_Write(FONT_FRAN, c, UI_BG, 330, y, s);
            y += 15;
            n++;
        }
        GEN_SetMeasurementFreq(0);
        const char *v;
        LCDColor vc;
        if (nShort == n && n)
        { v = "Reads as a SHORT: correct if the SHORT is connected."; vc = CAL_GOOD; }
        else if (nOpen == n && n)
        { v = "Reads as an OPEN: correct if the OPEN is connected."; vc = CAL_GOOD; }
        else if (nLoad != n)
        { v = "Mixed reading: check the connected standard, or redo."; vc = CAL_WARN; }
        else if (worst <= 1.10f) { v = "Good calibration: you can save it."; vc = CAL_GOOD; }
        else if (worst <= 1.30f) { v = "Acceptable, but check the load and connectors."; vc = CAL_WARN; }
        else { v = "Poor: check the standards and the kit values, then redo."; vc = CAL_BAD; }
        FONT_Write(FONT_FRAN, vc, UI_BG, 12, 96 + 15 * n + 6, v);

        cal_btn(0, 100, "Cancel", UI_EXIT, 0);
        cal_btn(106, 118, "Redo all", UI_BTN, 2);
        cal_btn(230, 124, "Measure", UI_BTN, 3);
        cal_btn(360, 120, "Save", vc == CAL_GOOD ? UI_OK : UI_BTN, 1);
        int r = cal_wait();
        if (r != 3)
            CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable);
        if (r == 0 || r == 2)
            return r;
        if (r == 1)
        {
            OSL_SaveCalculated();
            cal_screen("OSL Calibration", CAL_TEAL);
            sprintf(s, "Saved to file %s", OSL_GetSelectedName());
            cal_big(90, CAL_GOOD, s);
            cal_text(130, LCD_WHITE, "All measurements now use this calibration.");
            Sleep(2000);
            return 1;
        }
    }
}

//OSL calibration window **********************************************************************************************
void OSL_CalWnd(void)
{
    static const int order[3] = { 0, 2, 1 }; //short, open, then load (kept for the final check)
    while (TOUCH_IsPressed())
        Sleep(10);
    int scanned = 0;
    for (;;)
    {
        int res = 0;
        if (osl_intro())
        {
            int k;
            OSL_SnapshotForCheck(); //current calibration of the file, to check each new standard
            for (k = 0; k < 3; k++)
            {
                scanned = 1;
                if (!osl_step(order[k], k + 2))
                    break;
            }
            if (k == 3)
            {
                res = osl_verify();
                if (res == 2)
                    continue; //redo all, from the settings screen
            }
        }
        if (scanned && res != 1)
            OSL_Select(OSL_GetSelected()); //discard: reload the saved file
        GEN_SetMeasurementFreq(0);
        CFG_Init();
        while (TOUCH_IsPressed())
            Sleep(10);
        return;
    }
}

//=====================================================================
// Hardware error correction (advanced): protected by backups
//---------------------------------------------------------------------
static const uint32_t hwFq[] = { 1000000, 14000000, 50000000, 145000000, 435000000, 1000000000 };
#define HWN (sizeof(hwFq) / sizeof(hwFq[0]))

//0 exit, 1 continue, 2 restore previous
static int hw_intro(void)
{
    char s[96];
    int fl = OSL_ErrCorrFiles();
    cal_screen("HW Calibration  -  advanced", CAL_HWCOL);
    cal_big(42, CAL_WARN, "Only for a new or repaired analyser!");
    cal_text(76, LCD_WHITE, "It replaces the hardware correction used by every measurement");
    cal_text(94, LCD_WHITE, "and by every OSL file. For normal use, run OSL Calibration.");
    cal_text(118, LCD_WHITE, "Before you start: put the analyser in HW calibration mode");
    cal_text(136, LCD_WHITE, "(jumper or bridge, see the build manual).");
    cal_text(160, LCD_WHITE, "After a new HW calibration, redo the OSL calibration.");
    sprintf(s, "Current: %s.   Backups on the SD card: factory %s, previous %s.",
            (fl & 4) ? (OSL_IsErrCorrLoaded() ? "loaded" : "invalid") : "none",
            (fl & 1) ? "yes" : "no", (fl & 2) ? "yes" : "no");
    cal_text(188, UI_TEXT2, s);
    cal_text(206, UI_TEXT2, "Before saving, the current one is copied (factory copy kept once).");
    cal_btn(0, 100, "Back", UI_EXIT, 0);
    if (fl & 2)
        cal_btn(140, 180, "Restore previous", UI_BTN, 2);
    cal_btn(360, 120, "Continue", CAL_WARN, 1);
    return cal_wait();
}

void OSL_CalErrCorr(void)
{
    char s[96];
    float oldDb[HWN], oldDeg[HWN];
    int oldOk[HWN];
    while (TOUCH_IsPressed())
        Sleep(10);
    for (;;)
    {
        int r = hw_intro();
        if (r == 0)
            break;
        if (r == 2)
        {
            cal_screen("HW Calibration  -  restore", CAL_HWCOL);
            cal_text(60, LCD_WHITE, "Swap the current HW calibration with the previous copy?");
            cal_text(80, UI_TEXT2, "You can swap back the same way.");
            cal_btn(0, 120, "No", UI_BTN, 0);
            cal_btn(360, 120, "Swap", CAL_WARN, 1);
            if (cal_wait() == 1)
            {
                int ok = OSL_RestorePrevErrCorr();
                cal_screen("HW Calibration  -  restore", CAL_HWCOL);
                cal_big(90, ok ? CAL_GOOD : CAL_BAD, ok ? "Previous HW calibration restored" : "Restore failed");
                Sleep(2000);
            }
            continue;
        }
        //Confirm the mode
        cal_screen("HW Calibration  -  start", CAL_HWCOL);
        cal_big(60, LCD_WHITE, "Is the HW calibration jumper set?");
        cal_text(100, UI_TEXT2, "The scan does not change anything until you press Save.");
        cal_btn(0, 120, "Back", UI_BTN, 0);
        cal_btn(360, 120, "Start", CAL_WARN, 1);
        if (cal_wait() == 0)
            continue;

        for (unsigned i = 0; i < HWN; i++)
            oldOk[i] = OSL_GetErrCorrAt(hwFq[i], &oldDb[i], &oldDeg[i]);

        scan_begin("HW Calibration  -  scan", CAL_HWCOL, "Scanning...");
        int ok = OSL_ScanErrCorrNoStore(scan_cb);
        scan_end(ok);
        if (!ok)
        {
            cal_screen("HW Calibration", CAL_HWCOL);
            cal_big(90, CAL_WARN, "Stopped: nothing was changed");
            Sleep(2000);
            continue;
        }

        //Result: compare with the previous values
        cal_screen("HW Calibration  -  result", CAL_HWCOL);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 20, 40, "MHz");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 110, 40, "new dB");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 200, 40, "new deg");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 300, 40, "old dB");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 390, 40, "old deg");
        int y = 58, bad = 0, diff = 0;
        for (unsigned i = 0; i < HWN; i++)
        {
            float db, deg;
            if (hwFq[i] > CFG_GetParam(CFG_PARAM_BAND_FMAX) || !OSL_GetErrCorrAt(hwFq[i], &db, &deg))
                continue;
            if (isnan(db) || isnan(deg) || isinf(db) || fabsf(db) > 80.f)
                bad = 1;
            if (oldOk[i])
            {
                float dph = fabsf(deg - oldDeg[i]);
                if (dph > 180.f)
                    dph = 360.f - dph;
                if (fabsf(db - oldDb[i]) > 3.f || dph > 30.f)
                    diff = 1;
            }
            sprintf(s, "%.0f", hwFq[i] / 1e6f);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 20, y, s);
            sprintf(s, "%.2f", db);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 110, y, s);
            sprintf(s, "%.1f", deg);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 200, y, s);
            if (oldOk[i])
            {
                sprintf(s, "%.2f", oldDb[i]);
                FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 300, y, s);
                sprintf(s, "%.1f", oldDeg[i]);
                FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 390, y, s);
            }
            y += 18;
        }
        y += 6;
        if (bad)
            FONT_Write(FONT_FRAN, CAL_BAD, UI_BG, 12, y, "Values out of range: is the jumper set? Do not save.");
        else if (diff)
            FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, 12, y, "Very different from the current one: check the jumper.");
        else
            FONT_Write(FONT_FRAN, CAL_GOOD, UI_BG, 12, y, "Values look plausible.");
        cal_btn(0, 140, "Discard", UI_EXIT, 0);
        if (!bad)
            cal_btn(360, 120, "Save", CAL_WARN, 1); //no Save with values out of range
        if (cal_wait() == 1)
        {
            OSL_StoreErrCorr();
            cal_screen("HW Calibration", CAL_HWCOL);
            cal_big(70, CAL_GOOD, "HW calibration saved");
            cal_text(110, LCD_WHITE, "The previous one is kept as errcorr_prev.osl.");
            cal_text(130, LCD_WHITE, "Remove the jumper, then redo the OSL calibration.");
            Sleep(3000);
            break;
        }
        OSL_LoadErrCorr(); //discard: back to the saved one
        cal_screen("HW Calibration", CAL_HWCOL);
        cal_big(90, UI_TEXT2, "Discarded: nothing was changed");
        Sleep(1500);
    }
    GEN_SetMeasurementFreq(0);
    while (TOUCH_IsPressed())
        Sleep(10);
}

//=====================================================================
//TX Calibration for Network Analyzer
//KD8CEC
//---------------------------------------------------------------------
static void _hit_tx_scan(void) // ************************************************************************
{
    progressval = 100;
    progress_cb(0);

    hbScanShort.bgcolor = LCD_RGB(128, 128, 0);
    TEXTBOX_DrawContext(&osl_ctx);

    OSL_ScanTXCorr(progress_cb);

    hbScanShort.bgcolor = LCD_RGB(0, 128, 0);
    TEXTBOX_SetText(&osl_ctx, hbScanShortIdx, "  Success  ");

    progresstxt[0] = '\0';
    TEXTBOX_SetText(&osl_ctx, hbScanProgressId, progresstxt);
    TEXTBOX_DrawContext(&osl_ctx);
}

void OSL_CalTXCorr(void)
{
    rqExit = 0;
    shortScanned = 0; //To prevent OSL file reloading at exit
    openScanned = 0;  //To prevent OSL file reloading at exit
    loadScanned = 0;  //To prevent OSL file reloading at exit
    progresstxt[0] = '\0';

    //2.3 (maquette) : fond sombre, bandeau de titre, boutons (était noir, texte rouge, rectangles jaunes)
    LCD_FillAll(UI_BG);
    while (TOUCH_IsPressed());

    UI_Header("TX (S2) Strength Calibration", UI_C_S21, 479);
    HELP_SetTopic("S21CAL"); //2.3 : touche « ? » à côté de Back
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, 10, 50, "Connect S1 and S2 with coaxial cable and hit Start button");

    TEXTBOX_InitContext(&osl_ctx);

    TEXTBOX_t hbEx = {.x0 = 10, .y0 = 220, .text = " Back ", .font = FONT_FRANBIG, .border = 1,
                            .fgcolor = LCD_WHITE, .bgcolor = UI_EXIT, .cb = _hit_ex };
    TEXTBOX_Append(&osl_ctx, &hbEx);

    //Reusing hbScanShort
    hbScanShort = (TEXTBOX_t){.x0 = 100, .y0 = 120, .text = " Start TX calibration ", .font = FONT_FRANBIG, .border = 1,
                            .fgcolor = LCD_WHITE, .bgcolor = UI_C_S21, .cb = _hit_tx_scan };
    hbScanShortIdx = TEXTBOX_Append(&osl_ctx, &hbScanShort);

    hbScanProgress = (TEXTBOX_t){.x0 = 350, .y0 = 75, .text = progresstxt, .font = FONT_FRANBIG, .nowait = 1,
                                 .fgcolor = UI_ACCENT, .bgcolor = UI_BG };
    hbScanProgressId = TEXTBOX_Append(&osl_ctx, &hbScanProgress);

    TEXTBOX_DrawContext(&osl_ctx);

    for(;;)
    {
        if (TEXTBOX_HitTest(&osl_ctx))
        {
            if (rqExit)
                return;
            Sleep(50);
        }
        Sleep(0);
    }
}
