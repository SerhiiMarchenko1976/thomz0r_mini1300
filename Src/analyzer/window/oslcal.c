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
#include "keyboard.h" //2.4.2
#include "oslcal.h" //2.4.5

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
#define MAXBTN      30 //2.4.2 : 16 files + buttons on the profiles screen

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
{   //2.4.1 : smaller font if the big one does not fit the screen
    FONT_Write(FONT_GetStrPixelWidth(FONT_FRANBIG, s) > 456 ? FONT_FRAN : FONT_FRANBIG, c, UI_BG, 12, y, s);
}

extern uint32_t HAL_GetTick(void);

const char *OSL_CalWarning(char *s)
{
    int sel = OSL_GetSelected();
    int st = sel >= 0 ? OSL_SlotState(sel, 0) : OSL_SLOT_EMPTY;
    uint32_t t = HAL_GetTick();
    if (st == OSL_SLOT_OTHERCFG)
        sprintf(s, "Band limits changed since file %s was made: redo the OSL calibration.", OSL_GetSelectedName());
    else if (st == OSL_SLOT_OTHERHW)
        sprintf(s, "HW calibration changed since file %s was made: redo the OSL calibration.", OSL_GetSelectedName());
    else if (t < CAL_WARMUP_MS)
        sprintf(s, "On for %lu min only: let it warm up %lu min more before calibrating.",
                (unsigned long)(t / 60000), (unsigned long)((CAL_WARMUP_MS - t) / 60000 + 1));
    else
        return 0;
    return s;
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
static uint32_t lastScanN;  //dev : averaging used for that scan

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
    {
        lastScanMs = HAL_GetTick() - scanT0;
        lastScanN = CFG_GetParam(CFG_PARAM_OSL_NSCANS);
    }
    while (TOUCH_IsPressed())
        Sleep(10);
}

static uint32_t cal_npoints(void)
{
    uint32_t fmin = CFG_GetParam(CFG_PARAM_BAND_FMIN), fmax = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    return (fmax - 150000000ul) / 300000ul + (150000000ul - fmin) / 100000ul + 1;
}

//Dev : estimated duration of one standard scan with n scans averaged, in ms. One point takes
//about 16.5 ms + 11.5 ms per scan (measured on the Mini1300); the last real scan, when
//known, corrects the estimate.
static uint32_t cal_scan_ms(uint32_t n)
{
    float per = 16.5f + 11.5f * (float)n;
    if (lastScanMs && lastScanN)
        per *= ((float)lastScanMs / (float)cal_npoints()) / (16.5f + 11.5f * (float)lastScanN);
    return (uint32_t)(per * (float)cal_npoints());
}

static void fmt_ms(char *s, uint32_t ms)
{
    uint32_t sec = (ms + 500) / 1000;
    sprintf(s, "%u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
}

static int renewRef; //dev : this calibration will replace the reference

//=====================================================================
// OSL calibration assistant
//---------------------------------------------------------------------
static const char *stdName[3] = { "SHORT", "LOAD", "OPEN" };

static const uint32_t rShortV[] = { 0, 5, 10 };
static const uint32_t rLoadV[]  = { 50, 75, 100, 150 };
static const uint32_t rOpenV[]  = { 300, 333, 500, 750, 1000, 999999 };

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

//=====================================================================
//2.4.2 : named OSL profiles. 16 files A to P, each with a name (cable, adapter...)
//---------------------------------------------------------------------
#define PR_Y0   36
#define PR_DY   25
#define PR_H    23
#define PR_W    232

static void prof_row(int i, int focus)
{
    char s[24], d[16];
    const char *name = OSL_GetSlotName(i);
    int st = OSL_SlotState(i, d);
    int x = (i < 8) ? 6 : 242, y = PR_Y0 + (i % 8) * PR_DY;
    LCDColor bg = focus ? CAL_TEAL : UI_BTN;
    LCD_FillRoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + PR_W - 1, y + PR_H - 1), 4, bg);
    if (i == OSL_GetSelected()) //file in use: white frame
        LCD_Rectangle(LCD_MakePoint(x, y), LCD_MakePoint(x + PR_W - 1, y + PR_H - 1), LCD_WHITE);
    s[0] = 'A' + i;
    s[1] = 0;
    FONT_Write(FONT_FRAN, i == OSL_GetSelected() ? CAL_GOOD : LCD_WHITE, bg, x + 6, y + 3, s);
    //state, right aligned
    const char *t;
    LCDColor tc = UI_TEXT2;
    switch (st)
    {
    case OSL_SLOT_EMPTY:    t = "empty"; break;
    case OSL_SLOT_OTHERHW:  t = "other HW"; tc = CAL_WARN; break;
    case OSL_SLOT_OTHERCFG: t = "other band"; tc = CAL_BAD; break;
    default:                t = d[0] ? d + 2 : "saved"; break; //YY-MM-DD
    }
    int tw = FONT_GetStrPixelWidth(FONT_FRAN, t);
    FONT_Write(FONT_FRAN, focus ? LCD_WHITE : tc, bg, x + PR_W - 6 - tw, y + 3, t);
    //name, cut to fit before the state
    if (name[0])
    {
        strcpy(s, name);
        while (s[0] && FONT_GetStrPixelWidth(FONT_FRAN, s) > PR_W - 36 - tw)
            s[strlen(s) - 1] = 0;
        FONT_Write(FONT_FRAN, LCD_WHITE, bg, x + 24, y + 3, s);
    }
    else if (st != OSL_SLOT_EMPTY)
        FONT_Write(FONT_FRAN, UI_TEXT2, bg, x + 24, y + 3, "(no name)");
    if (nbtns < MAXBTN)
        btns[nbtns++] = (CALBTN){ x, y, PR_W, PR_H, 100 + i };
}

static void prof_message(LCDColor c, const char *l1, const char *l2);

//Keyboard for the name of file i. Returns 1 if changed
static int prof_rename(int i)
{
    char buf[OSL_NAME_LEN + 1], hdr[24];
    strcpy(buf, OSL_GetSlotName(i));
    sprintf(hdr, "Name of file %c", 'A' + i);
    if (!KeyboardWindowEx(buf, OSL_NAME_LEN, hdr))
        return 0;
    if (OSL_SetSlotName(i, buf))
        return 1;
    prof_message(CAL_BAD, "Name not saved", "Check the SD card.");
    return 0;
}

//Yes / No question, returns 1 for yes
static int prof_confirm(const char *title, const char *l1, const char *l2, const char *yes)
{
    cal_screen(title, CAL_TEAL);
    cal_text(70, LCD_WHITE, l1);
    if (l2)
        cal_text(92, UI_TEXT2, l2);
    cal_btn(0, 140, "Cancel", UI_EXIT, 0);
    cal_btn(320, 160, yes, strcmp(yes, "Delete") == 0 ? KIT_ODD : UI_OK, 1);
    return cal_wait() == 1;
}

static void prof_message(LCDColor c, const char *l1, const char *l2)
{
    cal_screen("OSL profiles", CAL_TEAL);
    cal_big(90, c, l1);
    if (l2)
        cal_text(130, LCD_WHITE, l2);
    Sleep(2000);
}

//Backups of the whole calibration folder (for a firmware change)
static void prof_backups(void)
{
    int nums[6];
    char dates[6][20];
    char s[64];
    for (;;)
    {
        int n = OSL_BackupList(nums, dates, 6);
        cal_screen("OSL profiles  -  Backups", CAL_TEAL);
        cal_text(40, LCD_WHITE, "Save copies all calibrations (A to P, names, HW, S21) to the SD card,");
        cal_text(56, LCD_WHITE, "in /aa/oslbak. Do it before trying another firmware.");
        cal_text(72, UI_TEXT2, n ? "Tap a backup to restore it (the current state is saved first):" : "No backup yet.");
        for (int k = 0; k < n; k++)
        {
            sprintf(s, "BAK%02d   %s", nums[k], dates[k]);
            cal_btn_at(12 + (k % 2) * 232, 92 + (k / 2) * 40, 224, 34, s, UI_BTN, 10 + k);
        }
        cal_btn(0, 140, "Back", UI_EXIT, 0);
        cal_btn(300, 180, "Save now", UI_OK, 1);
        int r = cal_wait();
        if (r == 0)
            return;
        if (r == 1)
        {
            int b = OSL_BackupAll();
            if (b > 0)
            {
                sprintf(s, "Saved as /aa/oslbak/BAK%02d", b);
                prof_message(CAL_GOOD, "Backup done", s);
            }
            else
                prof_message(CAL_BAD, "Backup failed", b < 0 ? "99 backups: delete old ones on a computer." : "Check the SD card.");
        }
        else if (r >= 10 && r < 10 + n)
        {
            int num = nums[r - 10];
            sprintf(s, "Restore backup BAK%02d (%s)?", num, dates[r - 10]);
            if (!prof_confirm("OSL profiles  -  Restore", s, "All calibration files are replaced. The current state is saved first.", "Restore"))
                continue;
            int b = OSL_BackupAll();
            if (b <= 0)
            {
                prof_message(CAL_BAD, "Not restored", "The current state could not be saved first.");
                continue;
            }
            int result = OSL_BackupRestore(num);
            if (result > 0)
            {
                sprintf(s, "Previous state saved as BAK%02d.", b);
                prof_message(CAL_GOOD, "Backup restored", s);
            }
            else if (result < 0)
            {
                sprintf(s, "State reloaded. Previous state in BAK%02d.", b);
                prof_message(CAL_BAD, "Restore incomplete", s);
            }
            else
                prof_message(CAL_BAD, "Not restored", "Backup empty or unreadable.");
        }
    }
}

//Profiles screen. pick = 1 : called from the OSL assistant to choose the file (returns after Use)
void OSL_ProfilesWnd(int pick)
{
    int focus = OSL_GetSelected();
    int copyFrom = -1;
    char s[80];
    if (focus < 0)
        focus = 0;
    while (TOUCH_IsPressed())
        Sleep(10);
    for (;;)
    {
        cal_screen(copyFrom >= 0 ? "OSL profiles  -  Copy to..." : "OSL profiles", CAL_TEAL);
        for (int i = 0; i < 16; i++)
            prof_row(i, i == focus);
        if (copyFrom >= 0)
        {
            cal_btn_at(0, BTN_Y, 156, BTN_H, "Cancel copy", UI_EXIT, 1);
            sprintf(s, "Tap the file to copy %c to", 'A' + copyFrom);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 170, BTN_Y + 10, s);
        }
        else
        {
            cal_btn_at(0, BTN_Y, 110, BTN_H, "Back", UI_EXIT, 0);
            HELP_BarButton("OSLPROF", 112, BTN_Y, 44, BTN_H); //� ? � � droite de Back, comme sur les autres �crans
            cal_btn_at(160, BTN_Y, 76, BTN_H, "Use", UI_OK, 2);
            cal_btn_at(240, BTN_Y, 76, BTN_H, "Rename", UI_BTN, 3);
            cal_btn_at(320, BTN_Y, 50, BTN_H, "Copy", UI_BTN, 4);
            cal_btn_at(374, BTN_Y, 52, BTN_H, "Delete", UI_BTN, 5);
            cal_btn_at(430, BTN_Y, 50, BTN_H, "Backup", UI_BTN, 6);
        }
        int r = cal_wait();
        if (r >= 100)
        {
            int i = r - 100;
            if (copyFrom >= 0)
            {
                if (i == copyFrom)
                    continue;
                if (OSL_SlotState(i, 0) != OSL_SLOT_EMPTY)
                {
                    sprintf(s, "Replace file %c %s with a copy of %c?", 'A' + i, OSL_GetSlotName(i), 'A' + copyFrom);
                    if (!prof_confirm("OSL profiles  -  Copy", s, "The calibration of the destination is lost.", "Replace"))
                        continue;
                }
                if (!OSL_SlotCopy(copyFrom, i))
                    prof_message(CAL_BAD, "Copy failed", "Check the SD card.");
                copyFrom = -1;
                focus = i;
            }
            else if (i == focus && pick)
            {   //second tap on the same file in the assistant: use it
                OSL_Select(i);
                return;
            }
            else
                focus = i;
            continue;
        }
        switch (r)
        {
        case 0:
            return;
        case 1:
            copyFrom = -1;
            break;
        case 2:
            OSL_Select(focus);
            if (OSL_SlotState(focus, 0) == OSL_SLOT_OTHERCFG)
                prof_message(CAL_WARN, "Other band or invalid profile", "Slot selected. Recalibrate before use.");
            if (pick)
                return;
            break;
        case 3:
            prof_rename(focus);
            break;
        case 4:
            if (OSL_SlotState(focus, 0) == OSL_SLOT_EMPTY)
                prof_message(CAL_WARN, "Nothing to copy", "This file has no calibration.");
            else
                copyFrom = focus;
            break;
        case 5:
            if (OSL_SlotState(focus, 0) == OSL_SLOT_EMPTY && !OSL_GetSlotName(focus)[0])
                break;
            sprintf(s, "Delete file %c %s?", 'A' + focus, OSL_GetSlotName(focus));
            if (prof_confirm("OSL profiles  -  Delete", s, "Its calibration and its name are removed from the SD card.", "Delete"))
            {
                if (!OSL_SlotDelete(focus))
                    prof_message(CAL_BAD, "Delete failed", "Check the SD card.");
            }
            break;
        case 6:
            prof_backups();
            break;
        }
    }
}

//Settings > Calibration > Profiles
void OSL_ProfilesMenu(void)
{
    OSL_ProfilesWnd(0);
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
        {   //2.4.2 : with the name of the file; tap it to open the profiles
            sprintf(s, "File: %s %s (%s)", OSL_GetSelectedName(), OSL_GetSlotName(sel), osl_file_exists(sel) ? "replaced" : "new");
            if (FONT_GetStrPixelWidth(FONT_FRAN, s) > 220)
                sprintf(s, "File: %s %s", OSL_GetSelectedName(), OSL_GetSlotName(sel));
        }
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
        {   //2.4.5 : appareil encore froid, ou bande changée depuis le fichier : à la place de l'aide
            char w[100];
            if (OSL_CalWarning(w))
                cal_text(136, CAL_WARN, w);
            else
                cal_text(136, UI_TEXT2, "Tap a value to change it: it must match your calibration kit.");
        }
        ohm_txt(b, CFG_GetParam(CFG_PARAM_OSL_RLOAD));
        sprintf(s, "Check your LOAD with an ohmmeter: it must read %s.", b);
        cal_text(154, oddL ? CAL_WARN : LCD_WHITE, s);
        //Dev : averaging chosen here, with the time it takes
        {
            static const uint32_t nv[3] = { 1, 3, 5 };
            static const char *nl[3] = { "good", "better", "best" };
            uint32_t cur = CFG_GetParam(CFG_PARAM_OSL_NSCANS);
            for (int k = 0; k < 3; k++)
            {
                char d[12];
                fmt_ms(d, cal_scan_ms(nv[k]));
                sprintf(s, "Avg %u = %s  %s", (unsigned)nv[k], nl[k], d);
                cal_btn_at(12 + 154 * k, 172, 148, 28, s, cur == nv[k] ? UI_OK : UI_BTN, 20 + k);
            }
            char d[12];
            fmt_ms(d, 3 * cal_scan_ms(cur));
            sprintf(s, "Time per standard. Whole calibration (3 standards): about %s.", d);
            cal_text(204, UI_TEXT2, s);
        }
        int ref = OSL_RefState();
        if (ref == 1)
            cal_text(220, renewRef ? CAL_WARN : UI_TEXT2, renewRef ? "This calibration will REPLACE the reference calibration."
                                                                  : "Each standard is checked with the reference calibration.");
        else if (ref == 2)
            cal_text(220, CAL_WARN, "Hardware calibration changed: this one becomes the new reference.");
        else
            cal_text(220, CAL_WARN, "First calibration: it becomes the reference. Check the Load value!");
        cal_btn(0, 120, "Cancel", UI_EXIT, 0);
        if (ref == 1)
            cal_btn(180, 120, renewRef ? "Ref: renew" : "Ref: keep", UI_BTN, 14);
        if (sel >= 0)
            cal_btn(360, 120, "Start", UI_OK, 1);

        int r = cal_wait();
        switch (r)
        {
        case 0:
            return 0;
        case 1:
            return 1;
        case 10:
            OSL_ProfilesWnd(1); //2.4.2 : choose the file by its name (saves the choice and loads that file)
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
            renewRef = !renewRef;
            break;
        case 20: case 21: case 22:
        {
            static const uint32_t nv[3] = { 1, 3, 5 };
            CFG_SetParam(CFG_PARAM_OSL_NSCANS, nv[r - 20]);
            CFG_Flush();
            break;
        }
        }
    }
}

//Dev : details of a standard check, for those who want the numbers
static void osl_details(int which, uint32_t fjump)
{
    static const uint32_t fq[] = { 1000000, 3500000, 14000000, 30000000, 145000000, 435000000, 1000000000 };
    char s[96];
    int src = OSL_CheckSource();
    sprintf(s, "%s  -  details", stdName[which]);
    cal_screen(s, CAL_TEAL);
    cal_text(40, LCD_WHITE, src == 1 ? "Measured standard, corrected with the REFERENCE calibration:" :
                            src == 0 ? "Measured standard, corrected with the PREVIOUS calibration of this file:" :
                                       "No calibration to compare with (no reference, empty file).");
    int y = 62;
    if (src >= 0)
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 20, y, "MHz");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 110, y, "R");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 210, y, "X");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 310, y, "|G|");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 390, y, "angle");
        y += 16;
        for (unsigned i = 0; i < sizeof(fq) / sizeof(fq[0]); i++)
        {
            float complex g;
            if (fq[i] > CFG_GetParam(CFG_PARAM_BAND_FMAX) || !OSL_CheckStdAt(which, fq[i], &g))
                continue;
            float complex z = OSL_ZFromG(g, 50.f);
            sprintf(s, "%.1f", fq[i] / 1e6f);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 20, y, s);
            if (cabsf(g) > 0.98f && crealf(g) > 0.f)
                strcpy(s, "high");
            else
                sprintf(s, "%.1f", crealf(z));
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 110, y, s);
            sprintf(s, "%.1f", cimagf(z));
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 210, y, s);
            sprintf(s, "%.3f", cabsf(g));
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 310, y, s);
            sprintf(s, "%.1f", cargf(g) * 180.f / (float)M_PI);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 390, y, s);
            y += 15;
        }
    }
    y += 6;
    if (fjump)
        sprintf(s, "Contact: jump in the scan at %.2f MHz.", fjump / 1e6f);
    else
        strcpy(s, "Contact: no jump in the scan (up to 500 MHz).");
    cal_text(y, fjump ? CAL_WARN : UI_TEXT2, s);
    char r[16];
    ohm_txt(r, CFG_GetParam(CFG_PARAM_OSL_RLOAD));
    sprintf(s, "Kit values: short %u, load %s, open %s. Averaging %u.", (unsigned)CFG_GetParam(CFG_PARAM_OSL_RSHORT), r,
            CFG_GetParam(CFG_PARAM_OSL_ROPEN) >= 10000 ? "open" : "set", (unsigned)CFG_GetParam(CFG_PARAM_OSL_NSCANS));
    cal_text(y + 18, UI_TEXT2, s);
    cal_btn(360, 120, "Back", UI_BTN, 1);
    cal_wait();
}

//Dev : nearest usual kit value to a measured load (else the rounded value)
static uint32_t load_suggest(float r)
{
    static const uint32_t v[] = { 50, 75, 100, 150 };
    for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++)
        if (fabsf(r - (float)v[i]) <= 0.1f * (float)v[i])
            return v[i];
    if (r < 1.f)
        r = 1.f;
    return (uint32_t)(r + 0.5f);
}

//2.4.1 : drawing of the Mini1300 with the standard screwed on the ANT socket, and its circuit
static void osl_text_wrap(int x, int *y, int w, LCDColor c, const char *txt)
{
    char line[96];
    while (*txt)
    {
        int n = 0, last = 0;
        while (txt[n] && n < (int)sizeof(line) - 1)
        {
            memcpy(line, txt, n + 1);
            line[n + 1] = 0;
            if (FONT_GetStrPixelWidth(FONT_FRAN, line) > w)
                break;
            if (txt[n] == ' ')
                last = n;
            n++;
        }
        if (txt[n] && last)
            n = last;
        memcpy(line, txt, n);
        line[n] = 0;
        FONT_Write(FONT_FRAN, c, UI_BG, x, *y, line);
        *y += 18;
        txt += n;
        while (*txt == ' ')
            txt++;
    }
}

static void osl_drawing(int which)
{
    static const LCDColor col[3] = { CAL_BAD, CAL_GOOD, CAL_WARN }; //SHORT, LOAD, OPEN
    const LCDColor steel = LCD_RGB(190, 190, 190), dark = LCD_RGB(120, 120, 120), caseC = LCD_RGB(24, 24, 28);
    LCDColor c = col[which];
    //case, front view
    LCD_FillRoundRect(LCD_MakePoint(16, 140), LCD_MakePoint(186, 230), 8, caseC);
    LCD_RoundRect(LCD_MakePoint(16, 140), LCD_MakePoint(186, 230), 8, UI_TEXT2);
    FONT_Write(FONT_FRAN, LCD_WHITE, caseC, 72, 143, "Mini1300");
    LCD_FillRect(LCD_MakePoint(42, 162), LCD_MakePoint(176, 222), LCD_RGB(16, 32, 64));
    LCD_Rectangle(LCD_MakePoint(42, 162), LCD_MakePoint(176, 222), UI_TEXT2);
    for (int k = 0; k < 3; k++)
        LCD_Rectangle(LCD_MakePoint(23, 165 + k * 19), LCD_MakePoint(35, 179 + k * 19), UI_TEXT2);
    //sockets: VNA (SMA), ANT (N) with the standard on it
    LCD_FillRect(LCD_MakePoint(56, 128), LCD_MakePoint(64, 140), LCD_RGB(212, 175, 55));
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 24, 124, "VNA");
    LCD_FillRect(LCD_MakePoint(112, 126), LCD_MakePoint(136, 140), steel);
    FONT_Write(FONT_FRAN, UI_ACCENT, UI_BG, 146, 124, "ANT");
    //the standard: knurled body, black band with its name
    int x0 = 96, x1 = 152, y0 = 52, y1 = 126;
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 6, steel);
    for (int yy = y0 + 4; yy < y1 - 4; yy += 5)
    {
        LCD_Line(LCD_MakePoint(x0 + 3, yy), LCD_MakePoint(x0 + 9, yy + 5), dark);
        LCD_Line(LCD_MakePoint(x1 - 9, yy), LCD_MakePoint(x1 - 3, yy + 5), dark);
    }
    LCD_FillRect(LCD_MakePoint(x0, 80), LCD_MakePoint(x1, 98), LCD_BLACK);
    int w = FONT_GetStrPixelWidth(FONT_FRAN, stdName[which]);
    FONT_Write(FONT_FRAN, LCD_WHITE, LCD_BLACK, (x0 + x1 - w) / 2, 81, stdName[which]);
    LCD_RoundRect(LCD_MakePoint(x0 - 2, y0 - 2), LCD_MakePoint(x1 + 2, y1), 7, c);
    //its circuit, on the left
    int tx = 18, ya = 62, yb = 96, xe = 70;
    LCD_Circle(LCD_MakePoint(tx, ya), 4, LCD_WHITE);
    LCD_Circle(LCD_MakePoint(tx, yb), 4, LCD_WHITE);
    if (which == 2)
    {   //open
        LCD_Line(LCD_MakePoint(tx + 4, ya), LCD_MakePoint(xe, ya), LCD_WHITE);
        LCD_Line(LCD_MakePoint(tx + 4, yb), LCD_MakePoint(xe, yb), LCD_WHITE);
    }
    else
    {
        LCD_Line(LCD_MakePoint(tx + 4, ya), LCD_MakePoint(xe, ya), LCD_WHITE);
        LCD_Line(LCD_MakePoint(tx + 4, yb), LCD_MakePoint(xe, yb), LCD_WHITE);
        if (which == 0)
            LCD_Line(LCD_MakePoint(xe, ya), LCD_MakePoint(xe, yb), LCD_WHITE);
        else
        {   //resistor
            LCD_Line(LCD_MakePoint(xe, ya), LCD_MakePoint(xe, ya + 7), LCD_WHITE);
            LCD_Rectangle(LCD_MakePoint(xe - 5, ya + 7), LCD_MakePoint(xe + 5, yb - 7), LCD_WHITE);
            LCD_Line(LCD_MakePoint(xe, yb - 7), LCD_MakePoint(xe, yb), LCD_WHITE);
        }
    }
    char v[16];
    if (which == 0)
        strcpy(v, "0 Ohm");
    else if (which == 2)
        strcpy(v, "open");
    else
        ohm_txt(v, CFG_GetParam(CFG_PARAM_OSL_RLOAD));
    FONT_Write(FONT_FRAN, c, UI_BG, tx - 4, 104, v);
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
        //2.4.1 : drawing on the left, text on the right
        osl_drawing(which);
        {
            const int X = 204, W = 470 - 204;
            int y = 40;
            sprintf(s, "Connect the %s", stdName[which]);
            FONT_Write(FONT_FRANBIG, LCD_WHITE, UI_BG, X, y, s);
            y += 38;
            osl_text_wrap(X, &y, W, LCD_WHITE, "Screw it where you want to measure: on the ANT socket, or at the end of your cable to remove the cable. Tighten it, then press Start.");
            y += 6;
            if (which == 1)
            {   //Dev : the declared value: a wrong one gives wrong impedances everywhere
                char r[16];
                ohm_txt(r, CFG_GetParam(CFG_PARAM_OSL_RLOAD));
                sprintf(s, "Declared LOAD: %s", r);
                FONT_Write(FONT_FRAN, CFG_GetParam(CFG_PARAM_OSL_RLOAD) != 50 ? CAL_WARN : LCD_WHITE, UI_BG, X, y, s);
                y += 18;
                osl_text_wrap(X, &y, W, UI_TEXT2, "It must really be this value (check it with an ohmmeter).");
            }
            char d[12];
            fmt_ms(d, lastScanMs ? lastScanMs : cal_scan_ms(CFG_GetParam(CFG_PARAM_OSL_NSCANS)));
            sprintf(s, "This scan takes about %s.", d);
            if (y < 196)
                y = 196;
            FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X, y, s);
            if (note)
                FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, X, y + 18, note);
        }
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

        //Checks (dev): kind of standard and LOAD value with the reference calibration
        //(or the previous one of the file), contact during the scan.
        uint32_t fjump = OSL_JumpCheck(which);
        int src = OSL_CheckSource();
        float rl = (float)CFG_GetParam(CFG_PARAM_OSL_RLOAD);
        for (;;)
        {
            float complex g = 0, zl = 0;
            int found = OSL_CheckStandard(which, &g);
            int swapped = (found >= 0 && found != which);
            int loadOff = 0;
            if (!swapped && which == 1 && OSL_CheckLoadZ(&zl))
                loadOff = cabsf(zl - rl) > 0.15f * rl;
            uint32_t sug = loadOff ? load_suggest(crealf(zl)) : 0;
            int warn = swapped || loadOff || fjump;
            cal_screen(t, CAL_TEAL);
            if (swapped)
            {
                sprintf(s, "This looks like the %s!", stdName[found]);
                cal_big(46, CAL_BAD, s);
                sprintf(s, "Expected the %s. Check what is connected, then Redo.", stdName[which]);
                cal_text(80, LCD_WHITE, s);
                cal_text(98, LCD_WHITE, "If you are sure, Keep it (e.g. very different cable than before).");
            }
            else if (loadOff && src == 1)
            {
                sprintf(s, "Your load reads %.1f Ohm, not %.0f", crealf(zl), rl);
                cal_big(46, CAL_WARN, s);
                cal_text(80, LCD_WHITE, "Checked with the reference calibration: the Load value set in");
                sprintf(s, "step 1 (%.0f Ohm) is probably wrong. Tap Set %u to correct it.", rl, (unsigned)sug);
                cal_text(98, LCD_WHITE, s);
                cal_text(116, UI_TEXT2, "Or check the load and its connector, then Redo.");
            }
            else if (loadOff)
            {
                sprintf(s, "Old calibration reads %.1f Ohm, not %.0f", crealf(zl), rl);
                cal_big(46, CAL_WARN, s);
                cal_text(80, LCD_WHITE, "The old calibration of this file or the Load value is wrong.");
                sprintf(s, "Measure your load with an ohmmeter. About %.0f Ohm: the old", rl);
                cal_text(98, LCD_WHITE, s);
                cal_text(116, LCD_WHITE, "calibration was wrong, tap Keep. About the value read here:");
                sprintf(s, "tap Set %u (the Load value of step 1 was wrong).", (unsigned)sug);
                cal_text(134, LCD_WHITE, s);
            }
            else if (fjump)
            {
                //2.4.1 : title on two lines, it was cut at the right
                sprintf(s, "%s recorded,", stdName[which]);
                cal_big(46, CAL_WARN, s);
                sprintf(s, "but the signal jumped at %.2f MHz.", fjump / 1e6f);
                FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, 12, 80, s);
                cal_text(100, LCD_WHITE, "A connector may have moved during the scan.");
                cal_text(118, LCD_WHITE, "Tighten it and Redo. Keep it if nothing moved.");
            }
            else if (found < 0)
            {
                sprintf(s, "%s recorded", stdName[which]);
                cal_big(46, LCD_WHITE, s);
                cal_text(80, UI_TEXT2, "No previous calibration: it cannot be compared now.");
                if (which == 1)
                {
                    sprintf(s, "Be sure your load really is %.0f Ohm (ohmmeter).", rl);
                    cal_text(98, CAL_WARN, s);
                }
            }
            else
            {
                if (which == 1)
                    sprintf(s, "LOAD OK: reads %.1f Ohm", crealf(zl));
                else
                    sprintf(s, "%s OK", stdName[which]);
                cal_big(46, CAL_GOOD, s);
                cal_text(80, UI_TEXT2, src == 1 ? "Checked with the reference calibration." : "Checked with the previous calibration of this file.");
            }
            cal_btn(0, 110, "Cancel", UI_EXIT, 0);
            cal_btn(114, 80, "Redo", UI_BTN, 2);
            cal_btn(198, 90, "Details", UI_BTN, 4);
            if (loadOff)
            {
                sprintf(s, "Set %u", (unsigned)sug);
                cal_btn(292, 96, s, src == 1 ? UI_OK : UI_BTN, 3);
                cal_btn(392, 88, "Keep", src == 1 ? CAL_WARN : UI_BTN, 1);
            }
            else
                cal_btn(292, 188, warn ? "Keep" : "Next", warn ? CAL_WARN : UI_OK, 1);
            int r = cal_wait();
            if (r == 0)
                return 0;
            if (r == 1)
                return 1;
            if (r == 3)
            {   //the raw scan stays valid: the coefficients are computed at step 5 with the new value
                CFG_SetParam(CFG_PARAM_OSL_RLOAD, sug);
                CFG_Flush();
                return 1;
            }
            if (r == 4)
            {
                osl_details(which, fjump);
                continue;
            }
            break; //Redo
        }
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
    //Dev : right after the calibration, the load always reads its declared value (it is the
    //load that set it), so that reading proves nothing. What is checked here: the values stay
    //the same after unplugging and reconnecting the load (contact), and, for those who want,
    //another known part.
    static float complex zfirst[8];
    int nmeas = 0, moved = 0;
    float complex zcur[8];
    uint32_t cable = CFG_GetParam(CFG_PARAM_CABLE_LEN_CM);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0); //check at the calibration plane, without port extension
    for (;;)
    {
        cal_screen("OSL Calibration  -  5/5  Check", CAL_TEAL);
        if (nmeas == 0)
        {
            sprintf(s, "LOAD connected: it reads %.0f Ohm, as declared (expected).", rl);
            cal_text(40, LCD_WHITE, s);
            cal_text(58, CAL_WARN, "Now unplug the LOAD, plug it back and tap Measure (contact check).");
        }
        else
        {
            cal_text(40, LCD_WHITE, "Measured again. Pros: you can also connect another known part");
            cal_text(58, UI_TEXT2, "(e.g. a 100 Ohm resistor, the SHORT or the OPEN) and tap Measure.");
        }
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
            if (n < 8)
                zcur[n] = z;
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
        if (nLoad == n && n)
        {   //contact: compare with the first load reading (G vs the declared load)
            if (nmeas == 0)
                memcpy(zfirst, zcur, sizeof(zfirst));
            else
            {
                moved = 0;
                for (int k = 0; k < n && k < 8; k++)
                    if (cabsf((zcur[k] - rl) / (zcur[k] + rl) - (zfirst[k] - rl) / (zfirst[k] + rl)) > 0.03f)
                        moved = 1;
            }
        }
        const char *v;
        LCDColor vc;
        if (nShort == n && n)
        { v = "Reads as a SHORT: correct if the SHORT is connected."; vc = CAL_GOOD; }
        else if (nOpen == n && n)
        { v = "Reads as an OPEN: correct if the OPEN is connected."; vc = CAL_GOOD; }
        else if (nLoad != n)
        { v = "Mixed reading: check the connected standard, or redo."; vc = CAL_WARN; }
        else if (worst > 1.30f) { v = "Poor: check the standards and the kit values, then redo."; vc = CAL_BAD; }
        else if (worst > 1.10f) { v = "Acceptable, but check the load and connectors."; vc = CAL_WARN; }
        else if (nmeas == 0) { v = "Unplug and reconnect the load, then tap Measure."; vc = LCD_WHITE; }
        else if (moved) { v = "Values moved after reconnecting: check the connector, Redo all."; vc = CAL_WARN; }
        else { v = "Same values after reconnecting: good calibration, you can save it."; vc = CAL_GOOD; }
        FONT_Write(FONT_FRAN, vc, UI_BG, 12, 96 + 15 * n + 6, v);

        cal_btn(0, 100, "Cancel", UI_EXIT, 0);
        cal_btn(106, 118, "Redo all", UI_BTN, 2);
        cal_btn(230, 124, "Measure", UI_BTN, 3);
        cal_btn(360, 120, "Save", vc == CAL_GOOD ? UI_OK : UI_BTN, 1);
        int r = cal_wait();
        if (r == 3)
            nmeas++;
        if (r != 3)
            CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable);
        if (r == 0 || r == 2)
            return r;
        if (r == 1)
        {
            OSL_SaveCalculated();
            int newRef = (OSL_RefState() != 1 || renewRef) && OSL_RefSaveCurrent();
            renewRef = 0;
            cal_screen("OSL Calibration", CAL_TEAL);
            if (!OSL_GetSlotName(OSL_GetSelected())[0])
                prof_rename(OSL_GetSelected()); //2.4.2 : name it now (cable, adapter...), Cancel = no name
            sprintf(s, "Saved to file %s %s", OSL_GetSelectedName(), OSL_GetSlotName(OSL_GetSelected()));
            cal_big(90, CAL_GOOD, s);
            cal_text(130, LCD_WHITE, "All measurements now use this calibration.");
            if (newRef)
                cal_text(150, UI_TEXT2, "It is also the new reference: next calibrations are checked with it.");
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

//2.4.4 : drawing of the RF board: bridge, JP8 (WORK row joined by a trace on clone boards,
//HW CAL row unused), coax to the ANT socket with a 50 Ohm load screwed on it
static void hw_drawing(void)
{
    const LCDColor pcb = LCD_RGB(46, 125, 50), dark = LCD_RGB(27, 94, 32), cu = LCD_RGB(255, 179, 0);
    const LCDColor pad = LCD_RGB(224, 192, 104), coax = LCD_RGB(184, 115, 51);
    LCD_FillRoundRect(LCD_MakePoint(8, 36), LCD_MakePoint(204, 198), 6, UI_CARD);
    LCD_FillRoundRect(LCD_MakePoint(14, 44), LCD_MakePoint(138, 160), 5, pcb);
    FONT_Write(FONT_FRAN, LCD_WHITE, pcb, 20, 46, "RF board");
    LCD_FillRoundRect(LCD_MakePoint(22, 68), LCD_MakePoint(72, 100), 3, dark);
    LCD_RoundRect(LCD_MakePoint(22, 68), LCD_MakePoint(72, 100), 3, LCD_RGB(165, 214, 167));
    FONT_Write(FONT_FRAN, LCD_WHITE, dark, 28, 76, "bridge");
    //traces: bridge -> WORK left pad, WORK right pad -> coax
    LCD_LineAA(72, 84, 88, 84, cu, 2.f);
    LCD_LineAA(88, 84, 88, 118, cu, 2.f);
    LCD_LineAA(106, 118, 106, 96, cu, 2.f);
    LCD_LineAA(106, 96, 138, 96, cu, 2.f);
    //JP8: WORK row joined, HW CAL row open
    LCD_LineAA(88, 118, 106, 118, cu, 3.f);
    LCD_FillCircle(LCD_MakePoint(88, 118), 4, pad);
    LCD_FillCircle(LCD_MakePoint(106, 118), 4, pad);
    LCD_Circle(LCD_MakePoint(88, 138), 4, LCD_WHITE);
    LCD_Circle(LCD_MakePoint(106, 138), 4, LCD_WHITE);
    FONT_Write(FONT_FRAN, LCD_WHITE, pcb, 86, 144, "JP8");
    //coax, N socket, load
    LCD_FillRect(LCD_MakePoint(138, 93), LCD_MakePoint(160, 99), coax);
    LCD_FillRect(LCD_MakePoint(160, 86), LCD_MakePoint(175, 105), LCD_RGB(160, 160, 160));
    LCD_FillRoundRect(LCD_MakePoint(176, 88), LCD_MakePoint(200, 103), 2, CAL_WARN);
    FONT_Write(FONT_FRAN, LCD_BLACK, CAL_WARN, 180, 88, "50");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 158, 108, "ANT");
    FONT_Write(FONT_FRAN, cu, UI_CARD, 14, 164, "WORK: PCB trace");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 14, 180, "HW CAL: not used");
}

//0 exit, 1 jumper method, 3 50 Ohm load method, 2 restore previous
static int hw_intro(void)
{
    char s[96];
    int fl = OSL_ErrCorrFiles();
    const int x = 214;
    cal_screen("HW Calibration  -  setup", CAL_HWCOL);
    hw_drawing();
    FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, x, 40, "Clone boards: WORK is a PCB trace.");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 56, "No jumper to move.");
    if (HAL_GetTick() < CAL_WARMUP_MS)
    {   //2.4.5 : temps passé depuis l'allumage
        sprintf(s, "1. Warm up 15 min (now: %lu min).", (unsigned long)(HAL_GetTick() / 60000));
        FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, x, 78, s);
    }
    else
        FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 78, "1. Warm up 15 minutes.");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 94, "2. Screw a good 50 Ohm load on");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 110, "    ANT (51 Ohm is fine).");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 126, "3. Touch 50 Ohm load, do not move");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 142, "    the load during the scan.");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x, 158, "4. Then redo the OSL calibration.");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 178, "Original EU1KY board: move the");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 192, "jumper to HW CAL, no load.");
    sprintf(s, "HW cal now: %s.   Backups: factory %s, previous %s.",
            (fl & 4) ? (OSL_IsErrCorrLoaded() ? "loaded" : "invalid") : "none",
            (fl & 1) ? "yes" : "no", (fl & 2) ? "yes" : "no");
    cal_text(212, UI_TEXT2, s);
    cal_btn(0, 100, "Back", UI_EXIT, 0);
    if (fl & 2)
        cal_btn_at(104, BTN_Y, 80, BTN_H, "Restore", UI_BTN, 2);
    cal_btn_at(188, BTN_Y, 150, BTN_H, "Jumper (orig. EU1KY)", UI_BTN, 1);
    cal_btn_at(342, BTN_Y, 138, BTN_H, "50 Ohm load", CAL_WARN, 3);
    return cal_wait();
}

//2.4.4 : before a scan with a load, read ANT at 14 MHz.
//2.4.5 : the raw reading of the bridge is far from 50 Ohm on some boards (564 Ohm with a good
//load on a MINI1300-V11). Read it as the measuring screens do (HW calibration and OSL file in
//use), after a first reading that lets the generator settle. A wrong value usually means the
//current calibration is old: no alarming number then, only what to check.
//Returns 1 to start, 0 to go back.
static int hw_check_load(void)
{
    char s[96];
    cal_screen("HW Calibration  -  start", CAL_HWCOL);
    cal_big(50, LCD_WHITE, "Checking the load on ANT...");
    int hw = OSL_IsErrCorrLoaded() ? 1 : 0;
    int osl = hw && OSL_GetSelected() >= 0 && OSL_IsSelectedValid();
    uint32_t cable = CFG_GetParam(CFG_PARAM_CABLE_LEN_CM);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0); //at the calibration plane
    DSP_Measure(14000000, hw, osl, 1); //the generator settles
    DSP_Measure(14000000, hw, osl, 5);
    DSP_RX z = DSP_MeasuredZ();
    GEN_SetMeasurementFreq(0);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable);
    float ag = cabsf((z - 50.f) / (z + 50.f));
    int ok = hw && isfinite(ag) && ag < 0.33f; //about 25 to 100 Ohm
    cal_screen("HW Calibration  -  start", CAL_HWCOL);
    if (ok)
    {
        cal_big(50, CAL_GOOD, "A 50 Ohm load is on ANT.");
        cal_text(92, LCD_WHITE, "Seen by the calibration in use. Keep it screwed tight."); //no number: not reliable before the scan
    }
    else
    {
        cal_big(50, LCD_WHITE, "Screw the 50 Ohm load on ANT.");
        cal_text(92, LCD_WHITE, hw ? "The calibration in use cannot confirm it (it may be old): check by eye."
                                   : "No HW calibration yet: check it by eye.");
    }
    cal_text(116, UI_TEXT2, "Keep the load still during the scan.");
    cal_text(134, UI_TEXT2, "The scan does not change anything until you press Save.");
    cal_btn(0, 120, "Back", UI_BTN, 0);
    cal_btn(330, 150, "Start", CAL_WARN, 1);
    return cal_wait() == 1;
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
        int load = (r == 3);
        if (load)
        {
            if (!hw_check_load())
                continue;
        }
        else
        {
            cal_screen("HW Calibration  -  start", CAL_HWCOL);
            cal_big(60, LCD_WHITE, "Is the HW calibration jumper set?");
            cal_text(100, UI_TEXT2, "Nothing on ANT.");
            cal_text(118, UI_TEXT2, "The scan does not change anything until you press Save.");
            cal_btn(0, 120, "Back", UI_BTN, 0);
            cal_btn(360, 120, "Start", CAL_WARN, 1);
            if (cal_wait() == 0)
                continue;
        }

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
            FONT_Write(FONT_FRAN, CAL_BAD, UI_BG, 12, y, load ? "Values out of range: is the load on ANT? Do not save."
                                                              : "Values out of range: is the jumper set? Do not save.");
        else if (diff)
            FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, 12, y, load ? "Very different from the current one: check the load."
                                                               : "Very different from the current one: check the jumper.");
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
            cal_text(110, LCD_WHITE, "The previous one is kept as errprev.osl.");
            cal_text(130, LCD_WHITE, load ? "Remove the load, then redo the OSL calibration."
                                          : "Put the jumper back on WORK, then redo the OSL calibration.");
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
//2.4 : one screen that says what to do (drawing of the Mini1300 with ANT and VNA joined),
//whether the calibration is done (with its date), and Start / Redo.
#define TX_RX 246 //right column

static void tx_drawing(void)
{
    //cable between the two sockets, above the case
    float px = 0, py = 0;
    for (int k = 0; k <= 24; k++)
    {
        float t = 3.14159265f * k / 24.f;
        float x = 105.f + 47.f * cosf(t), y = 92.f - 44.f * sinf(t);
        if (k)
            LCD_LineAA(px, py, x, y, LCD_RGB(196, 150, 110), 3.f);
        px = x; py = y;
    }
    //sockets: VNA (SMA, left), ANT (N, middle)
    LCD_FillRect(LCD_MakePoint(53, 88), LCD_MakePoint(63, 106), LCD_RGB(212, 175, 55));
    LCD_FillRect(LCD_MakePoint(138, 84), LCD_MakePoint(166, 106), LCD_RGB(190, 190, 190));
    LCD_FillRect(LCD_MakePoint(143, 80), LCD_MakePoint(161, 84), LCD_RGB(150, 150, 150));
    FONT_Write(FONT_FRAN, UI_ACCENT, UI_BG, 18, 80, "VNA");
    FONT_Write(FONT_FRAN, UI_ACCENT, UI_BG, 172, 80, "ANT");
    //case, seen from the front
    LCD_FillRoundRect(LCD_MakePoint(16, 106), LCD_MakePoint(228, 228), 8, LCD_RGB(24, 24, 28));
    LCD_RoundRect(LCD_MakePoint(16, 106), LCD_MakePoint(228, 228), 8, UI_TEXT2);
    FONT_Write(FONT_FRAN, LCD_WHITE, LCD_RGB(24, 24, 28), 88, 110, "Mini1300");
    LCD_FillRect(LCD_MakePoint(46, 132), LCD_MakePoint(214, 214), LCD_RGB(16, 32, 64));
    LCD_Rectangle(LCD_MakePoint(46, 132), LCD_MakePoint(214, 214), UI_TEXT2);
    for (int k = 0; k < 3; k++) //the three panels on the left of the case
        LCD_Rectangle(LCD_MakePoint(24, 136 + k * 26), LCD_MakePoint(40, 156 + k * 26), UI_TEXT2);
}

static void tx_tick(int x, int y, LCDColor c)
{
    LCD_FillCircle(LCD_MakePoint(x, y), 9, c);
    LCD_LineAA(x - 4.5f, y, x - 1.f, y + 4.f, LCD_WHITE, 2.f);
    LCD_LineAA(x - 1.f, y + 4.f, x + 5.f, y - 4.f, LCD_WHITE, 2.f);
}

//state: 0 never done, 1 done earlier, 2 just done, 3 measuring
static void tx_panel(int state)
{
    char d[24], s[40];
    LCD_FillRect(LCD_MakePoint(TX_RX - 4, 34), LCD_MakePoint(479, 236), UI_BG);
    int x = TX_RX;
    if (state == 3)
    {
        FONT_Write(FONT_FRANBIG, LCD_WHITE, UI_BG, x, 44, "Measuring...");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 84, "Do not touch the cable.");
        LCD_Rectangle(LCD_MakePoint(x, 140), LCD_MakePoint(472, 162), UI_TEXT2);
        return;
    }
    if (state == 0)
    {
        FONT_Write(FONT_FRAN, CAL_WARN, UI_BG, x, 40, "Not calibrated yet");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 70, "1. Join ANT and VNA with");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 88, "    a short cable.");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 112, "2. Touch Start and wait.");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 136, "3. Remove the cable:");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 154, "    S21 Gain is ready.");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 186, "Needed once, and again");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 204, "after a HW calibration.");
        return;
    }
    tx_tick(x + 9, 52, CAL_GOOD);
    FONT_Write(FONT_FRANBIG, CAL_GOOD, UI_BG, x + 26, 38, state == 2 ? "Done" : "Calibrated");
    if (OSL_TXCorrDate(d))
    {
        sprintf(s, "Saved %s", d);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 74, s);
    }
    if (state == 2)
    {
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 104, "Remove the cable.");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 122, "S21 Gain is ready to use.");
    }
    else
    {
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 104, "Nothing to do:");
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 122, "S21 Gain is ready to use.");
    }
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 160, "Redo only after a HW");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 178, "calibration, with ANT and");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 196, "VNA joined by the cable.");
}

static void tx_bar(int state)
{
    LCD_FillRect(LCD_MakePoint(0, 237), LCD_MakePoint(479, 271), UI_BG);
    if (state != 3)
    {
        UI_ButtonSel(0, 238, 120, 34, "Back", FONT_FRAN, UI_BTN, 0);
        UI_ButtonSel(330, 238, 150, 34, state == 0 ? "Start" : "Redo", FONT_FRAN, state == 0 ? LCD_GREEN : UI_BTN, 0);
    }
}

static int txPct;
static void tx_progress(uint32_t pct)
{
    autosleep_timer = 30000;
    if ((int)pct == txPct || pct > 100)
        return;
    txPct = pct;
    int w = (472 - TX_RX - 4) * (int)pct / 100;
    if (w > 0)
        LCD_FillRect(LCD_MakePoint(TX_RX + 2, 142), LCD_MakePoint(TX_RX + 2 + w, 160), CAL_TEAL);
    char s[16];
    sprintf(s, "%u %%", (unsigned)pct);
    LCD_FillRect(LCD_MakePoint(TX_RX, 112), LCD_MakePoint(472, 134), UI_BG);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, TX_RX, 114, s);
}

void OSL_CalTXCorr(void)
{
    char d[24];
    shortScanned = 0; //To prevent OSL file reloading at exit
    openScanned = 0;
    loadScanned = 0;
    while (TOUCH_IsPressed());
    HELP_SetTopic("S21CAL"); //2.3 : touche « ? » à côté de Back
    int state = OSL_TXCorrDate(d) ? 1 : 0;
    LCD_FillAll(UI_BG);
    UI_Header("|S21| Gain Calibration", UI_C_S21, 479);
    tx_drawing();
    tx_panel(state);
    tx_bar(state);
    LCDPoint pt;
    for (;;)
    {
        Sleep(20);
        autosleep_timer = 30000;
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed()) Sleep(10);
        if (pt.y < 236)
            continue;
        if (pt.x < 76)
            break;
        if (pt.x >= 330)
        {
            tx_panel(3);
            tx_bar(3);
            txPct = -1;
            tx_progress(0);
            OSL_ScanTXCorr(tx_progress);
            tx_progress(100);
            Sleep(400);
            state = 2;
            tx_panel(state);
            tx_bar(state);
            while (TOUCH_IsPressed()) Sleep(10);
        }
    }
    HELP_SetTopic(0);
}

//=====================================================================
//2.4.5 : Identify: tells which standard is connected (SHORT, OPEN or LOAD) and what it reads.
//Measured again and again at 3 low frequencies, where a cable turns the phase little.
//---------------------------------------------------------------------
#define ID_NF 3

//0 short, 1 load, 2 open, -1 unclear (phase near +/-90 degrees: long cable without calibration)
static int id_kind(float complex z)
{
    float complex g = (z - 50.f) / (z + 50.f);
    float ag = cabsf(g);
    if (!isfinite(ag))
        return -1;
    if (ag < 0.6f)
        return 1;
    if (fabsf(crealf(g)) < 0.5f * ag)
        return -1;
    return crealf(g) < 0.f ? 0 : 2;
}

static float id_swr(float complex z)
{
    float ag = cabsf((z - 50.f) / (z + 50.f));
    return (isfinite(ag) && ag < 0.999f) ? (1.f + ag) / (1.f - ag) : 999.f;
}

void OSL_IdentifyWnd(void)
{
    static const uint32_t fq0[ID_NF] = { 3600000, 7100000, 14100000 };
    uint32_t fq[ID_NF];
    uint32_t fmin = CFG_GetParam(CFG_PARAM_BAND_FMIN), fmax = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    for (int i = 0; i < ID_NF; i++)
    {
        fq[i] = fq0[i];
        if (fq[i] < fmin) fq[i] = fmin;
        if (fq[i] > fmax) fq[i] = fmax;
    }
    uint32_t cable = CFG_GetParam(CFG_PARAM_CABLE_LEN_CM);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0); //read at the calibration plane, without port extension
    int osl = OSL_GetSelected() >= 0 && OSL_IsSelectedValid();
    char s[96];
    LCDPoint pt;
    while (TOUCH_IsPressed())
        Sleep(10);
    for (;;)
    {
        float complex z[ID_NF];
        int kind[ID_NF];
        for (int i = 0; i < ID_NF; i++)
        {
            autosleep_timer = 30000;
            DSP_Measure(fq[i], 1, 1, 3);
            z[i] = DSP_MeasuredZ();
            kind[i] = id_kind(z[i]);
        }
        int k = kind[0];
        for (int i = 1; i < ID_NF; i++)
            if (kind[i] != k)
                k = -2; //readings do not agree
        float swr = id_swr(z[1]);

        LCD_BeginFrame();
        cal_screen("Identify a standard", CAL_TEAL);
        HELP_SetTopic("IDENTIFY");
        const int X = 204, W = 470 - 204;
        LCDColor vc;
        const char *v;
        if (k == 0)       { v = "SHORT"; vc = CAL_BAD; }
        else if (k == 2)  { v = "OPEN"; vc = CAL_WARN; }
        else if (k == 1)
        {
            if (swr <= 1.2f) { v = "LOAD 50 Ohm"; vc = CAL_GOOD; }
            else
            {
                sprintf(s, "LOAD, about %.0f Ohm", crealf(z[1]));
                v = s; vc = CAL_WARN;
            }
        }
        else              { v = "Not sure"; vc = LCD_WHITE; }
        if (k >= 0)
            osl_drawing(k);
        else
        {
            int y = 60;
            osl_text_wrap(16, &y, 170, UI_TEXT2, "Screw a standard on ANT, or at the end of your cable.");
        }
        FONT_Write(FONT_FRANBIG, vc, UI_BG, X, 40, v);
        int y = 78;
        if (k == 1 && swr > 1.2f)
            osl_text_wrap(X, &y, W, LCD_WHITE, "It is a load, but not 50 Ohm (or the calibration is wrong).");
        else if (k == -1)
            osl_text_wrap(X, &y, W, LCD_WHITE, "Very high or very low, but neither a clear SHORT nor OPEN: long cable, adapter, or nothing well connected.");
        else if (k == -2)
            osl_text_wrap(X, &y, W, LCD_WHITE, "The readings do not agree between frequencies: tighten the connector.");
        else
            osl_text_wrap(X, &y, W, UI_TEXT2, "Swap the standard: the reading follows by itself.");
        y = y < 120 ? 120 : y + 4;
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X, y, "MHz");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X + 60, y, "R");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X + 130, y, "X");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X + 200, y, "SWR");
        y += 16;
        for (int i = 0; i < ID_NF; i++)
        {
            float r = crealf(z[i]), x = cimagf(z[i]), sw = id_swr(z[i]);
            sprintf(s, "%.1f", fq[i] / 1e6f);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, X, y, s);
            if (fabsf(r) >= 10000.f) strcpy(s, ">10k"); else sprintf(s, "%.1f", r);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, X + 60, y, s);
            if (fabsf(x) >= 10000.f) strcpy(s, x < 0 ? "<-10k" : ">10k"); else sprintf(s, "%.1f", x);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, X + 130, y, s);
            if (sw > 99.f) strcpy(s, ">99"); else sprintf(s, "%.2f", sw);
            FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, X + 200, y, s);
            y += 16;
        }
        if (osl)
            sprintf(s, "With calibration file %c.", 'A' + (int)OSL_GetSelected());
        else
            strcpy(s, "No OSL calibration: values are approximate.");
        FONT_Write(FONT_FRAN, osl ? UI_TEXT2 : CAL_WARN, UI_BG, X, y + 4, s);
        cal_btn(0, 140, "Back", UI_EXIT, 0);
        LCD_EndFrame();

        //about 0.3 s between readings; Back leaves
        int quit = 0;
        for (int t = 0; t < 15 && !quit; t++)
        {
            if (TOUCH_Poll(&pt) && (int)pt.x < btns[0].w && (int)pt.y >= BTN_Y)
                quit = 1;
            else
                Sleep(20);
        }
        if (quit)
            break;
    }
    GEN_SetMeasurementFreq(0);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable);
    while (TOUCH_IsPressed())
        Sleep(10);
    HELP_SetTopic(0);
}
