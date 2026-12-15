/*
 * Mini1300 2.4 : écran Settings > Update.
 * Montre la version publiée sur GitHub, l'état de l'aide, des manuels et des certificats,
 * lance une vérification (avec installation des fichiers) et règle la vérification automatique.
 * Licence GPL v3.
 */
#include <stdio.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "config.h"
#include "uitheme.h"
#include "help.h"
#include "netmain.h"
#include "httpsget.h"
#include "updater.h"
#include "updatewnd.h"

extern void Sleep(uint32_t);

#define UC_HEAD   LCD_RGB(0, 137, 123)
#define X_LABEL   14
#define X_VALUE   128
#define Y_STATUS  176
#define BAR_Y     196
#define BTN_Y     236

static int running;

static void row(int y, const char *label, const char *value, LCDColor c)
{
    LCD_FillRect(LCD_MakePoint(0, y), LCD_MakePoint(479, y + 18), UI_BG);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X_LABEL, y, label);
    FONT_Write(FONT_FRAN, c, UI_BG, X_VALUE, y, value);
}

static void draw_info(const UPD_Status *s)
{
    char t[120];
    /* firmware */
    if (!s->fwLatest[0])
        snprintf(t, sizeof(t), "%s installed (latest: not checked yet)", AAVERSION_CECV);
    else if (s->fwNewer)
        snprintf(t, sizeof(t), "%s installed, %s available", AAVERSION_CECV, s->fwLatest);
    else
        snprintf(t, sizeof(t), "%s installed, up to date (latest %s)", AAVERSION_CECV, s->fwLatest);
    row(44, "Firmware", t, s->fwNewer ? UI_WARN : (s->fwLatest[0] ? UI_GOOD : UI_TEXT1));
    if (s->fwNewer)
    {
        row(62, "", s->fwNote[0] ? s->fwNote : "", UI_TEXT1);
        row(80, "", "", UI_TEXT1);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, X_LABEL, 80, "Install it with the web flasher: thomz0r.github.io/mini1300-firmware/flasher");
    }
    else
    {
        row(62, "", "", UI_TEXT1);
        row(80, "", "", UI_TEXT1);
    }
    /* fichiers */
    if (s->files)
        snprintf(t, sizeof(t), "%d files on GitHub: %d up to date, %d new or changed%s", s->files, s->filesOk,
                 s->filesNew, s->filesFailed ? ", some failed" : "");
    else
        snprintf(t, sizeof(t), "Help pages, pictures, languages, manuals");
    row(106, "Help, manuals", t, s->filesFailed ? UI_WARN : UI_TEXT1);
    /* certificats */
    if (s->rootsNew)
        snprintf(t, sizeof(t), "%d root certificates, updated on the SD card", s->rootsNew);
    else if (s->roots)
        snprintf(t, sizeof(t), "%d root certificates (%s)", s->roots, s->rootsSD ? "SD card" : "built-in, no /UPDATE/ROOTS.PEM");
    else
        snprintf(t, sizeof(t), "%s", "/UPDATE/ROOTS.PEM on the SD card");
    row(124, "Certificates", t, UI_TEXT1);
    snprintf(t, sizeof(t), "LAN: %s    Time: %s", NET_StatusString(), HG_TimeKnown() ? "NTP OK" : "no NTP answer yet");
    row(142, "Network", t, NET_IsUp() ? UI_TEXT1 : UI_WARN);
}

static void draw_status(const UPD_Status *s)
{
    LCD_FillRect(LCD_MakePoint(0, Y_STATUS), LCD_MakePoint(479, BAR_Y + 10), UI_BG);
    LCDColor c = s->state == UPD_FAIL ? UI_BAD : (s->state == UPD_OK ? UI_GOOD : UI_TEXT1);
    FONT_Write(FONT_FRAN, c, UI_BG, X_LABEL, Y_STATUS, s->msg);
    if (s->state == UPD_BUSY && s->dlTotal)
    {
        uint32_t w = 452u * (s->dlDone > s->dlTotal ? s->dlTotal : s->dlDone) / s->dlTotal;
        LCD_FillRect(LCD_MakePoint(X_LABEL, BAR_Y), LCD_MakePoint(X_LABEL + 452, BAR_Y + 8), UI_CARD);
        if (w)
            LCD_FillRect(LCD_MakePoint(X_LABEL, BAR_Y), LCD_MakePoint(X_LABEL + w, BAR_Y + 8), UI_ACCENT);
    }
}

static void draw_auto(void)
{
    LCDPoint p1 = LCD_MakePoint(X_LABEL, 210), p2 = LCD_MakePoint(X_LABEL + 20, 230);
    LCD_FillRect(p1, p2, UI_BG);
    LCD_Rectangle(p1, p2, LCD_WHITE);
    if (CFG_GetParam(CFG_PARAM_UPD_AUTO))
        LCD_FillRect(LCD_MakePoint(X_LABEL + 5, 215), LCD_MakePoint(X_LABEL + 15, 225), UI_OK);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, X_LABEL + 30, 212, "Check and install automatically when Ethernet is connected");
}

static void draw_buttons(void)
{
    UI_Button(0, BTN_Y, 100, 34, "Back", FONT_FRANBIG, UI_EXIT);
    if (running)
        UI_Button(300, BTN_Y, 170, 34, "Stop", FONT_FRANBIG, UI_EXIT);
    else
        UI_Button(300, BTN_Y, 170, 34, "Check now", FONT_FRANBIG, UI_OK);
}

static void draw_all(void)
{
    LCD_FillAll(UI_BG);
    UI_Header("Update from GitHub", UC_HEAD, 479);
    HELP_SetTopic("UPDATE");
    draw_info(UPD_GetStatus());
    draw_status(UPD_GetStatus());
    draw_auto();
    draw_buttons();
}

/* rappel pendant la mise à jour : affichage, et Stop */
static int progress(const UPD_Status *s)
{
    static int lastFiles = -1;
    if (s->filesNew + s->filesFailed != lastFiles || s->state != UPD_BUSY)
    {
        lastFiles = s->filesNew + s->filesFailed;
        draw_info(s);
    }
    draw_status(s);
    LCDPoint pt;
    if (TOUCH_Poll(&pt) && pt.y >= BTN_Y && pt.x >= 300)
        return 1;
    return 0;
}

void UPDWND_Proc(void)
{
    LCDPoint pt;
    uint32_t lastInfo = HAL_GetTick();
    while (TOUCH_IsPressed())
        Sleep(10);
    running = 0;
    draw_all();
    for (;;)
    {
        Sleep(20);
        if (HAL_GetTick() - lastInfo > 1000)
        {   /* réseau et heure NTP peuvent changer pendant qu'on regarde */
            lastInfo = HAL_GetTick();
            draw_info(UPD_GetStatus());
        }
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed())
            Sleep(10);
        if (pt.y >= BTN_Y && pt.x < 100)
            return;
        if (pt.y >= BTN_Y && pt.x >= 300)
        {
            if (!NET_IsUp())
            {
                LCD_FillRect(LCD_MakePoint(0, Y_STATUS), LCD_MakePoint(479, BAR_Y + 10), UI_BG);
                FONT_Write(FONT_FRAN, UI_BAD, UI_BG, X_LABEL, Y_STATUS, "No network: connect the Ethernet cable.");
                continue;
            }
            running = 1;
            draw_buttons();
            UPD_Run(progress, 0);
            while (TOUCH_IsPressed())
                Sleep(10);
            running = 0;
            draw_all();
            continue;
        }
        if (pt.y >= 204 && pt.y < BTN_Y)
        {
            CFG_SetParam(CFG_PARAM_UPD_AUTO, CFG_GetParam(CFG_PARAM_UPD_AUTO) ? 0 : 1);
            CFG_Flush();
            draw_auto();
        }
    }
}
