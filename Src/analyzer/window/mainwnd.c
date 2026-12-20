/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   Modified by KD8CEC
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */


#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "font.h"
#include "touch.h"
#include "mainwnd.h"

#include "textbox.h"
#include "config.h"
#include "oslfile.h"
#include "fftwnd.h"
#include "generator.h"
#include "measurement.h"
#include "oslcal.h"
#include "panvswr2.h"
#include "panfreq.h"
#include "main.h"
#include "usbd_storage.h"
#include "ff_gen_drv.h"
#include "sd_diskio.h"
#include "crash.h"
#include "dsp.h"
#include "gen.h"
#include "aauart.h"
#include "build_timestamp.h"
#include "infownd.h"
#include "tdr.h"
#include "screenshot.h"
#include "spectr.h"
#include "stm32_ub_adc3_single.h"
#include "DS3231.h"

//KD8CEC
#include "guicontrol.h"
#include "uitheme.h"
#include "ntpclient.h"
#include "aaprotocol.h"
#include "netmain.h"
#include "httpd_mini.h"
#include "netmain.h"
#include "httpd_mini.h"

//#include "trackspectr.h"
#include "help.h" //2.3
#include "updater.h" //2.4
#include "updatewnd.h" //2.4
extern void Track_Proc(void);
extern void TRACK_Beep(int duration);
extern void Sleep(uint32_t);
extern void WeakSignal_Proc(void);
void DisplayVoltage();

static uint32_t date, time;
uint32_t RTCpresent;

void Voltage(void);
void InitVoltage(void);

// MainWnd
static TEXTBOX_CTX_t main_ctx;
static TEXTBOX_t hbTimestamp;

// MenuTools,  MenuSettings
static TEXTBOX_CTX_t menu1_ctx;
static void MenuSettings(void);

// MenuCalibration
static TEXTBOX_CTX_t menu2_ctx;
static void MenuCalibration(void);


// MenuRTC
static TEXTBOX_CTX_t menuRTC_ctx;
// Oscillator test
static TEXTBOX_CTX_t osci_ctx;

// Voltage
static int  Volt_max_Display, Volt_min_Display, Volt_max_Factor;

int BattVoltage, Batt;
float VoltFloat, percent;
int cntr,CountMax;


#define M_BGCOLOR LCD_RGB(0,0,64)    //Menu item background color
#define STATUS_BG LCD_RGB(30, 33, 42) //Status bar of the main menu image (mac/menu/genmenu.py)
#define M_FGCOLOR LCD_RGB(255,255,0) //Menu item foreground color

#define COL1 10  //Column 1 x coordinate
#define COL2 230 //Column 2 x coordinate

static USBD_HandleTypeDef USBD_Device;
extern char SDPath[4];
extern FATFS SDFatFs;
extern uint8_t second;
static FILINFO fno;
static int voltage;
static bool rqExit1;

//2.4 : USB Transfer in two steps (explanation, then transfer) and no restart when leaving:
//the SD card is mounted again and the configuration, the calibration and the help are read again.
static void usb_line(int y, const char *s, LCDColor c)
{
    FONT_Write(FONT_FRAN, c, UI_CARD, 18, y, s);
}

//2.4.4 : drawing of the Mini1300 seen from above, with the sockets of its front edge
//(ST-Link, USB FS, USB HS, LAN, audio); USB HS in green with its cable to the computer.
#define USB_GREEN LCD_RGB(102, 187, 106)

static void usb_drawing(void)
{
    const LCDColor caseC = LCD_RGB(24, 24, 28), metal = LCD_RGB(160, 160, 165);
    //ANT socket on the back edge
    LCD_FillRect(LCD_MakePoint(110, 34), LCD_MakePoint(136, 46), LCD_RGB(190, 190, 190));
    LCD_FillRect(LCD_MakePoint(115, 31), LCD_MakePoint(131, 34), LCD_RGB(150, 150, 150));
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 140, 31, "ANT");
    //case and screen
    LCD_FillRoundRect(LCD_MakePoint(14, 46), LCD_MakePoint(232, 176), 8, caseC);
    LCD_RoundRect(LCD_MakePoint(14, 46), LCD_MakePoint(232, 176), 8, UI_TEXT2);
    FONT_Write(FONT_FRAN, LCD_WHITE, caseC, 123 - FONT_GetStrPixelWidth(FONT_FRAN, "Mini1300") / 2, 49, "Mini1300");
    LCD_FillRect(LCD_MakePoint(40, 67), LCD_MakePoint(206, 148), LCD_RGB(16, 32, 64));
    LCD_Rectangle(LCD_MakePoint(40, 67), LCD_MakePoint(206, 148), UI_TEXT2);
    //front edge, seen in perspective
    for (int y = 176; y <= 196; y++)
    {
        int d = (y - 176) * 6 / 20;
        LCD_HLine(LCD_MakePoint(14 + d, y), 218 - 2 * d + 1, LCD_RGB(40, 40, 46));
    }
    LCD_Line(LCD_MakePoint(14, 176), LCD_MakePoint(20, 196), UI_TEXT2);
    LCD_Line(LCD_MakePoint(232, 176), LCD_MakePoint(226, 196), UI_TEXT2);
    LCD_HLine(LCD_MakePoint(20, 196), 207, UI_TEXT2);
    //sockets, with their name above them on the case
    static const struct { const char *name; int x, w, h; } s[] = {
        { "ST-Link", 30, 16, 6 }, { "FS", 72, 16, 6 }, { "HS", 104, 16, 6 }, { "LAN", 142, 24, 11 } };
    for (int i = 0; i < 4; i++)
    {
        int y0 = 186 - s[i].h / 2;
        LCDColor c = i == 0 ? LCD_RGB(212, 175, 55) : (i == 3 ? LCD_RGB(60, 60, 66) : metal);
        LCD_FillRect(LCD_MakePoint(s[i].x, y0), LCD_MakePoint(s[i].x + s[i].w, y0 + s[i].h), c);
        if (i == 3)
            LCD_Rectangle(LCD_MakePoint(s[i].x, y0), LCD_MakePoint(s[i].x + s[i].w, y0 + s[i].h), metal);
        int w = FONT_GetStrPixelWidth(FONT_FRAN, s[i].name);
        FONT_Write(FONT_FRAN, i == 2 ? USB_GREEN : UI_TEXT2, caseC, s[i].x + s[i].w / 2 - w / 2, 155, s[i].name);
    }
    for (int x = 190; x <= 208; x += 18)
    {
        LCD_FillCircle(LCD_MakePoint(x, 186), 4, LCD_RGB(10, 10, 12));
        LCD_Circle(LCD_MakePoint(x, 186), 4, UI_TEXT2);
    }
    FONT_Write(FONT_FRAN, UI_TEXT2, caseC, 199 - FONT_GetStrPixelWidth(FONT_FRAN, "Audio") / 2, 155, "Audio");
    //USB HS framed in green, cable down to the computer
    for (int k = 0; k < 2; k++)
        LCD_RoundRect(LCD_MakePoint(98 - k, 178 - k), LCD_MakePoint(126 + k, 194 + k), 4, USB_GREEN);
    LCD_FillRect(LCD_MakePoint(111, 196), LCD_MakePoint(113, 210), USB_GREEN);
    LCD_FillRoundRect(LCD_MakePoint(90, 210), LCD_MakePoint(134, 228), 3, LCD_RGB(16, 32, 64));
    LCD_RoundRect(LCD_MakePoint(90, 210), LCD_MakePoint(134, 228), 3, UI_TEXT2);
    for (int y = 228; y <= 233; y++)
        LCD_HLine(LCD_MakePoint(84 + (y - 228), y), 57 - 2 * (y - 228), LCD_RGB(60, 60, 66));
    FONT_Write(FONT_FRAN, USB_GREEN, UI_BG, 142, 212, "to the computer");
}

static int usb_intro(void)
{
    const int x = 246;
    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_HeaderH("USB Transfer", LCD_RGB(0, 188, 212), 479, 30);
    usb_drawing();
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 36, "The SD card becomes a drive");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 52, "on the computer.");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 72, "1. Plug the cable into the");
    FONT_Write(FONT_FRAN, USB_GREEN, UI_BG, x, 88, "   USB HS socket (green).");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 106, "2. Tap Start USB.");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 124, "3. Copy HELP, snapshots,");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 140, "   .s1p, calibration (aa).");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 158, "4. Eject on the computer,");
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BG, x, 174, "   then tap Done.");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 196, "ST-Link: firmware. FS: serial");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x, 212, "port for PC programs (AA-600).");
    UI_ButtonSel(0, 238, 120, 34, "Back", FONT_FRAN, UI_BTN, 0);
    UI_ButtonSel(330, 238, 150, 34, "Start USB", FONT_FRAN, LCD_GREEN, 0);
    LCD_EndFrame();
    LCDPoint pt;
    for (;;)
    {
        Sleep(10);
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed()) Sleep(10);
        if (pt.y < 236)
            continue;
        if (pt.x < 120)
            return 0;
        if (pt.x >= 330)
            return 1;
    }
}

static void usb_state(int st)
{
    LCD_BeginFrame();
    LCD_FillRoundRect(LCD_MakePoint(4, 36), LCD_MakePoint(475, 150), 8, UI_CARD);
    if (st == USBD_STATE_CONFIGURED)
    {
        usb_line(48, "Connected", UI_GOOD);
        usb_line(72, "The SD card is in use by the computer.", UI_TEXT1);
    }
    else
    {
        usb_line(48, "Waiting for the computer", UI_WARN);
        usb_line(72, "Plug the cable into the USB HS socket (green on the", UI_TEXT1);
        usb_line(90, "first screen), not into ST-Link nor FS.", UI_TEXT1);
    }
    usb_line(110, "When done: eject the drive on the computer,", UI_TEXT2);
    usb_line(128, "then tap Done.", UI_TEXT2);
    LCD_EndFrame();
}

static void USBD_Proc()
{
    while(TOUCH_IsPressed());
    HELP_SetTopic("USB");
    if (!usb_intro())
    {
        HELP_SetTopic(0);
        return;
    }

    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_HeaderH("USB Transfer", LCD_RGB(0, 188, 212), 479, 30);
    UI_ButtonSel(330, 238, 150, 34, "Done", FONT_FRAN, LCD_GREEN, 0);
    LCD_EndFrame();

    FATFS_UnLinkDriver(SDPath);
    BSP_SD_DeInit();
    Sleep(100);

    USBD_Init(&USBD_Device, &MSC_Desc, 0);
    USBD_RegisterClass(&USBD_Device, USBD_MSC_CLASS);
    USBD_MSC_RegisterStorage(&USBD_Device, &USBD_DISK_fops);
    USBD_Start(&USBD_Device);

    //USBD works in interrupts only, no need to leave CPU running in main.
    int shown = -1;
    for(;;)
    {
        Sleep(50); //To enter low power if necessary
        int st = USBD_Device.dev_state == USBD_STATE_CONFIGURED ? USBD_STATE_CONFIGURED : 0;
        if (st != shown)
        {
            usb_state(st);
            shown = st;
        }
        LCDPoint coord;
        if (TOUCH_Poll(&coord))
        {
            while(TOUCH_IsPressed());
            if (coord.x >= 330 && coord.y >= 236)
                break;
        }
    }
    //Done: give the SD card back to the analyser, without a restart
    USBD_Stop(&USBD_Device);
    USBD_DeInit(&USBD_Device);
    BSP_SD_DeInit();
    Sleep(100);
    if (FATFS_LinkDriver(&SD_Driver, SDPath) != 0 || f_mount(&SDFatFs, (TCHAR const*)SDPath, 1) != FR_OK)
    {   //should not happen: fall back to the old way
        BSP_LCD_DisplayOff();
        NVIC_SystemReset();
    }
    CFG_Init();          //configuration, maybe changed on the computer
    BeepOn1 = CFG_GetParam(CFG_PARAM_BeepOn);
    OSL_ReloadAll();     //calibration files
    InitVoltage();
    HELP_SetTopic(0);    //the help files are read again when opened
}


//static TCHAR    fileNames[13][13]; remarked by KD8CEC
//static uint16_t Pointer;
static uint16_t  Line;
static uint16_t  Pmax;
static uint8_t EndFlag;

static uint16_t rqExit, rqExitR, newLoad, FileNo;
volatile int Page;

#define TBX0 190
#define Fieldw1 70
#define TBX1 300
#define Fieldw2 60
#define FieldH 36
#define TBY 90

void(Delete(void)){

    SCREENSHOT_DeleteFile(Line%12);

     newLoad=1;
}

void(ShowP(void)){

    SCREENSHOT_ShowPicture(Line%12);
    newLoad=1;
}

void(Next(void)){
uint16_t idx=Line%12;
    LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),BackGrColor);

    if(idx>=11)  {
        FileNo+=12;
        Page+=1;
        Line=0;
        newLoad=1;
        return;
    }
    if(idx>=Pmax-1) {
        EndFlag=0;
        Page=1;
        Line=0;
        FileNo=0;
        newLoad=1;
        return;
    }
    Line++;
    idx=Line%12;
    LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),UI_ACCENT); //2.3 (maquette)
}

void(NextPage(void)){
uint16_t idx=Line%12;
    LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),BackGrColor);
    newLoad=1;
    if(EndFlag==1 ){
        EndFlag=0;
        Page=1;
        FileNo=0;
    }
    else     {
        FileNo+=12;
        Page+=1;
    }
    Line=0;
}

void(Prev(void)){
uint16_t idx=Line%12;

    LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),BackGrColor);// delete the "cursor"
    if((idx==0)&&(Page==1)){
        do{
            Pmax=SCREENSHOT_SelectFileNames(12*(Page-1));
            Page++;
            FileNo+=12;
        }
        while (11<Pmax);// up from first element --> go to end
        Page--;
        EndFlag=1;
        newLoad=1;
    }
    else if(idx>0) {
        Line--;
        idx=Line%12;
        LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),UI_ACCENT); //2.3 (maquette)
    }
    else{
        Page--;
        FileNo-=12;
        newLoad=1;
    }
}

void Exit(void){
    rqExitR=1;
    InitVoltage();
}

static const TEXTBOX_t tb_reload[] = {
    (TEXTBOX_t){ .x0 = TBX0+200, .y0 = 10, .text = "Up", .font = FONT_FRANBIG, .width = Fieldw1, .height = FieldH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_BLACK, .cb = (void(*)(void))Prev, .cbparam = 1, .next = (void*)&tb_reload[1] },
    (TEXTBOX_t){ .x0 = TBX0+200, .y0 = 10+FieldH+1, .text = "Down", .font = FONT_FRANBIG, .width = Fieldw1, .height = FieldH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_BLACK, .cb = (void(*)(void))Next, .cbparam = 1,  .next = (void*)&tb_reload[2] },
    (TEXTBOX_t){ .x0 = TBX0+186, .y0 = 234, .text = "Delete", .font = FONT_FRANBIG, .width = Fieldw1+20, .height = FieldH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_RED, .cb = (void(*)(void))Delete, .cbparam = 1,  .next = (void*)&tb_reload[3] },
    (TEXTBOX_t){ .x0 = TBX0+200, .y0 = TBY+18, .text = "Show", .font = FONT_FRANBIG, .width = Fieldw1, .height = FieldH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_GREEN, .cb = (void(*)(void))ShowP, .cbparam = 1,  .next = (void*)&tb_reload[4] },
    (TEXTBOX_t){ .x0 = 2, .y0 = 234, .text = "Home", .font = FONT_FRANBIG, .width = 70, .height = FieldH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit, .cbparam = 1, .next =(void*)&tb_reload[5] },
    (TEXTBOX_t){ .x0 = 80, .y0 = 234, .text = "Next Page", .font = FONT_FRANBIG, .width = 150, .height = FieldH, .center = 1,
                 .border = 1, .fgcolor = LCD_WHITE, .bgcolor = UI_C_SNAPSHOT, .cb = (void(*)(void))NextPage, .cbparam = 1,},

};

void Reload_Proc(void){// WK ***************************************************************************************
    TEXTBOX_CTX_t fctx;
    LCDPoint pt;
    char str[16];
    uint32_t idx;

    SetColours();
    rqExitR=0;
    FileNo=0;
    Page=1;
    Line=0;
    LCD_FillAll(BackGrColor);
    TEXTBOX_InitContext(&fctx);
    TEXTBOX_Append(&fctx, (TEXTBOX_t*)tb_reload); //Append the very first element of the list in the flash.
                                                      //It is enough since all the .next fields are filled at compile time.
    HELP_SetTopic("SNAPSHOT"); //2.3 : touche Â« ? Â» Ã  cÃ´tÃ© de Home
    TEXTBOX_DrawContext(&fctx);
    UI_HeaderH("Snapshots", UI_C_SNAPSHOT, 380, 30);// 2.0
    newLoad=0;
    EndFlag=0;

    if(SCREENSHOT_SelectFileNames(0)<11) EndFlag=1;
    LCD_Rectangle(LCD_MakePoint(0,31), LCD_MakePoint(280,16+32),UI_ACCENT); //2.3 (maquette)
    sprintf(str,"Page: %d",Page);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 250, 235, str);
    do{
        Pmax=SCREENSHOT_SelectFileNames(12*(Page-1));
        Page++;
        FileNo+=12;
    }
    while (11<Pmax);// --> go to end
    Page--;
    EndFlag=1;
    newLoad=1;
    if(Pmax>0) Line+=Pmax-1;// 2.0: no file -> stay on line 0 (was 65535, cursor drawn over the title)
    idx=Line%12;
    LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),UI_ACCENT); //2.3 (maquette)

    for(;;)
    {
        if (TEXTBOX_HitTest(&fctx))
        {
            Sleep(50);
        }
        if (rqExitR)
        {
            LCD_FillAll(BackGrColor);
            break;
        }
        Sleep(10);
        if(newLoad==1)
        {
            newLoad=0;

            LCD_FillRect(LCD_MakePoint(0,31), LCD_MakePoint(290,234),BackGrColor);

            TEXTBOX_InitContext(&fctx);
            TEXTBOX_Append(&fctx, (TEXTBOX_t*)tb_reload); //Append the very first element of the list in the flash.
            TEXTBOX_DrawContext(&fctx);
            UI_HeaderH("Snapshots", UI_C_SNAPSHOT, 380, 30);// 2.0
            Pmax=SCREENSHOT_SelectFileNames(12*(Page-1));
            if(11>Pmax) EndFlag=1;
            LCD_Rectangle(LCD_MakePoint(0,Line*16+31), LCD_MakePoint(280,(Line%12)*16+16+32),UI_ACCENT); //2.3 (maquette)
            sprintf(str,"Page: %d",Page);
            FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 250, 235, str);
        }

        //Check Touch FileName
        if (TOUCH_Poll(&pt))
        {
            if (pt.x < 300 && pt.y > 32 && pt.y < ((Pmax) * 16 + 32 ) )
            {
                TRACK_Beep(1);
                //Select
                while(TOUCH_IsPressed());

                idx=Line%12;
                LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),BackGrColor);
                int newIdx = (pt.y - 32) / 16;
                idx = newIdx;
                //Line = Page * 12 + idx;
                Line = idx;
                LCD_Rectangle(LCD_MakePoint(0,idx*16+31), LCD_MakePoint(280,idx*16+16+32),UI_ACCENT); //2.3 (maquette)
            }

        }

    }
}


static uint8_t second1;

uint8_t TestDate(void){
int dd,mm,yyyy,hh,mi;
char txt[10], txt1[5];

    if((date<=19800101)||(date>20801231))return 7;
    sprintf(txt, "%08u", date);// date
    dd=atoi(&txt[6]);
    if((dd==0)||(dd>31)) return 1;// day false
    strncpy(txt1,&txt[4],2);// test month 0..12
    txt1[2]=0;
    mm=atoi(txt1);
    if((mm==0)||(mm>12))  return 2;// month false
    strncpy(txt1,&txt[0],4);// test year
    txt1[4]=0;
    yyyy=atoi(txt1);
    if(mm==2){
        if(((yyyy%4==0)&&(yyyy%100!=0))||(yyyy%400==0)){// leap-year ?
            if(dd>29) return 3;
        }
        else if(dd>28) return 4;
    }
    switch(mm){
        case 4:
        case 6:
        case 9:
        case 11:
            if(dd>30) return 5;
            break;
        default:
            if(dd>31) return 6;
            break;
    }
    return 0;
}

void SetInternTime(uint32_t timx){
    secondsCounter=second1+(timx%100)*60+(timx/100)*3600;
}
void NextDay(void){
    if(NoDate==1) return;
    date+=1;
    if(TestDate()==0) return;
    date = date-(date%100)+101;// month +1; day =1
    if(TestDate()==0) return;
    date = date-(date%10000)+10101;// year +1; moth = day = 1
}

uint32_t GetInternTime(uint8_t *secondsx){
uint32_t minutes;
    if(secondsCounter>=86400){// 24 * 3600
        NextDay();
        CFG_SetParam(CFG_PARAM_Date,date);
        CFG_Flush();
        secondsCounter-=86400;
    }
    minutes=secondsCounter/60;
    *secondsx=(uint8_t)(secondsCounter%60);
    return (minutes%60+(minutes/60)*100);
}


//KD8CEC : RESIZE FONT AND CHANGE POSITION
//2.4 : pastille orange en haut Ã  droite quand un firmware plus rÃ©cent est publiÃ© sur GitHub
//(toucher le haut de l'Ã©cran Ã  droite ouvre Settings > Update)
static void MainBadge(void)
{
    if (!UPD_FirmwareAvailable())
        return;
    LCD_FillCircle(LCD_MakePoint(406, 17), 6, LCD_RGB(255, 152, 0));
    LCD_Circle(LCD_MakePoint(406, 17), 6, LCD_WHITE);
}

static void DateTime(void){
uint32_t mon;
short AMPM1;
char text1[32];

    //2.4.6 : network state first, also when the clock has no date (the IP was missing then)
    const char *ns = NET_StatusString();
    if (strcmp(ns, "absent") != 0)
    {
        if (strcmp(ns, "cable") == 0) ns = "no cable";
        else if (strcmp(ns, "dhcp") == 0) ns = "DHCP...";
        LCD_FillRect(LCD_MakePoint(27, 256), LCD_MakePoint(214, 270), STATUS_BG);
        sprintf(text1, "LAN: %s", ns);
        FONT_Write(FONT_FRAN, LCD_RGB(170, 176, 190), STATUS_BG, 27, 257, text1);
    }
    if(NoDate==1){ //2.4.6 : same layout without a date
        FONT_Write(FONT_FRAN, CurvColor, STATUS_BG, 220, 257, "---- -- --  ");
        FONT_Write(FONT_FRAN, CurvColor, STATUS_BG, 305, 257, "--:--:-- ");
        return;
    }
    if(RTCpresent){
        getTime(&time, &second1,&AMPM1,0);
        getDate(&date);

    }
    else{

        time=GetInternTime(&second1);
        date=CFG_GetParam(CFG_PARAM_Date);
    }
    mon=date%10000;
    sprintf(text1, "%04d %02d %02d  ", date/10000,mon / 100, mon % 100);
    FONT_Write(FONT_FRAN, CurvColor, STATUS_BG, 220, 257, text1);

    sprintf(text1, "%02d:%02d:%02d ", time/100, time % 100, second1);

    FONT_Write(FONT_FRAN, CurvColor, STATUS_BG, 305, 257, text1);
}


void Measure_LCR_Proc(void);
void AudioDSP_Proc(void);
void RecPlayAudio_Proc(void);

#ifdef _DEBUG_UART
extern void PrintOSLSize(void);
#endif

// ================================================================================================
// Main window procedure (never returns)
//2.4.1 : no OSL calibration recorded -> a popup before the measuring screens.
//Returns 1 to go on to the measurement, 0 when the user went to Settings > Calibration.
static int calNagSeen = 0; //"OK, got it" pressed: not asked again until the next start
static int CalNag(void)
{
    if (calNagSeen || (OSL_GetSelected() >= 0 && OSL_IsSelectedValid()))
        return 1;
    const int x0 = 50, y0 = 60, x1 = 430, y1 = 216;
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 8, UI_BG);
    LCD_RoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 8, LCD_RGB(255, 167, 38));
    FONT_Write(FONT_FRANBIG, LCD_RGB(255, 167, 38), UI_BG, x0 + 16, y0 + 10, "Device not calibrated");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x0 + 16, y0 + 50, "Measurements may be wrong.");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x0 + 16, y0 + 70, "An OSL calibration needs the SHORT, OPEN, LOAD kit.");
    UI_Button(x0 + 16, y1 - 50, 160, 36, "Go calibrate", FONT_FRAN, LCD_GREEN);
    UI_Button(x1 - 176, y1 - 50, 160, 36, "OK, got it", FONT_FRAN, UI_ACCENT);
    while (TOUCH_IsPressed());
    for (;;)
    {
        LCDPoint pt;
        Sleep(10);
        if (!TOUCH_Poll(&pt) || pt.y < y1 - 50 || pt.y > y1 - 14)
            continue;
        if (pt.x >= x0 + 16 && pt.x <= x0 + 176)
        {
            TRACK_Beep(1);
            while (TOUCH_IsPressed());
            MenuCalibration(); //Settings > Calibration
            return 0;
        }
        if (pt.x >= x1 - 176 && pt.x <= x1 - 16)
        {
            TRACK_Beep(1);
            while (TOUCH_IsPressed());
            calNagSeen = 1;
            return 1;
        }
    }
}

//2.4.6 : the crystal of the Si5351 never trimmed (correction 0) -> a popup before Find Freq.,
//once per start, like the OSL one. A real crystal is never exactly on 27 MHz.
static int freqNagSeen = 0;
static int FreqNag(void)
{
    if (freqNagSeen || (int16_t)CFG_GetParam(CFG_PARAM_SI5351_CORR) != 0)
        return 1;
    const int x0 = 50, y0 = 60, x1 = 430, y1 = 216;
    LCD_FillRoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 8, UI_BG);
    LCD_RoundRect(LCD_MakePoint(x0, y0), LCD_MakePoint(x1, y1), 8, LCD_RGB(255, 167, 38));
    FONT_Write(FONT_FRANBIG, LCD_RGB(255, 167, 38), UI_BG, x0 + 16, y0 + 10, "Frequency not calibrated");
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, x0 + 16, y0 + 50, "The frequencies found may be a little off.");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x0 + 16, y0 + 70, "Trim the crystal once with a known signal,");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, x0 + 16, y0 + 88, "for example a PMR446 talkie.");
    UI_Button(x0 + 16, y1 - 50, 160, 36, "Go calibrate", FONT_FRAN, LCD_GREEN);
    UI_Button(x1 - 176, y1 - 50, 160, 36, "OK, got it", FONT_FRAN, UI_ACCENT);
    while (TOUCH_IsPressed());
    for (;;)
    {
        LCDPoint pt;
        Sleep(10);
        if (!TOUCH_Poll(&pt) || pt.y < y1 - 50 || pt.y > y1 - 14)
            continue;
        if (pt.x >= x0 + 16 && pt.x <= x0 + 176)
        {
            TRACK_Beep(1);
            while (TOUCH_IsPressed());
            SPECTR_FreqCalWnd(); //Settings > Calibration > Frequency calibration
            return 0;
        }
        if (pt.x >= x1 - 176 && pt.x <= x1 - 16)
        {
            TRACK_Beep(1);
            while (TOUCH_IsPressed());
            freqNagSeen = 1;
            return 1;
        }
    }
}

void MainWnd(void)
{
//uint8_t i;
int counter11;

    //By KD8CEC
    #ifdef _DEBUG_UART
    DBGUART_Init();
    DBG_Str("Debug Start for Antenna Analyzer!!! \r\n");
    #endif

    SetColours();
    BSP_LCD_SelectLayer(0);
    SetColours();

    //modified by KD8CEC
    //LCD_FillAll(LCD_BLACK);
    SetColours();

    //KD8CEC
    BSP_LCD_SelectLayer(1);
    LCD_ShowActiveLayerOnly();
    LCD_DrawPng(LCD_MakePoint(0, 0), mainimg_png, mainimg_png_size);


    while (TOUCH_IsPressed());

    //Initialize textbox context
    TEXTBOX_InitContext(&main_ctx);

    //modified by KD8CEC
    hbTimestamp = (TEXTBOX_t) {.x0 = 27, .y0 = 257, .text = "", .font = FONT_FRAN, //2.4.6 : no build stamp in the status bar (LAN state there)
                            .fgcolor = LCD_GRAY, .bgcolor = STATUS_BG };
    TEXTBOX_Append(&main_ctx, &hbTimestamp);

    //Draw context
    TEXTBOX_DrawContext(&main_ctx);

    PROTOCOL_Reset();
    InitVoltage();

    FONT_Write(FONT_FRAN, LCD_WHITE, 0, 420, 9, AAVERSION_CECV); HELP_SetTopic(0); //2.3 : pas d'aide sur le menu principal
    MainBadge(); //2.4 : pastille Â« nouveau firmware Â»

    counter11=98;
    UPD_Init(); //2.4 : version annoncÃ©e par la derniÃ¨re vÃ©rification
    MainBadge();

    for(;;)
    {

        Voltage();
        if (++counter11>100){
            DateTime();
            counter11=0;
        }
        Sleep(10); //for autosleep to work

        //KD8CEC
        LCDPoint pt;
        if (TOUCH_Poll(&pt))
        {
            int touchIndex = GetTouchIndex(pt, buttonsArea, BUTTON_COUNT);
            if (touchIndex < 0 && pt.y < 34 && pt.x >= 390 && UPD_FirmwareAvailable())
                touchIndex = 99; //2.4 : pastille de mise Ã  jour

            if (touchIndex > -1)
            {
                TRACK_Beep(1);
                while(TOUCH_IsPressed());
                HELP_ClearZone(); //2.3 : the main menu "?" must not stay active in the next screen

                switch (touchIndex)
                {

                //LINE 1
                case BTN_SINGLE :
                    HELP_SetTopic("SINGLE"); //2.3 : touche Â« ? Â» de la barre du bas
                    if (CalNag())
                        Single_Frequency_Proc();
                    break;
                case BTN_SWEEP  :
                    HELP_SetTopic("SWEEP"); //2.3 : touche Â« ? Â» de la barre du bas
                    if (CalNag())
                        PANVSWR2_Proc();
                    break;
                case BTN_MULTISWR :
                    HELP_SetTopic("MULTI"); //2.3 : touche Â« ? Â» de la barre du bas
                    if (CalNag())
                        MultiSWR_Proc();
                    break;
                case BTN_TUNESWR :
                    HELP_SetTopic("TUNE"); //2.3 : touche Â« ? Â» de la barre du bas
                    if (CalNag())
                        Tune_SWR_Proc();
                    break;
                case BTN_TDR :
                    HELP_SetTopic("TDR"); //2.3 : touche Â« ? Â» de la barre du bas
                    if (CalNag())
                        TDR_Proc();
                    break;

                //LINE 2
                case BTN_FIND :
                    HELP_SetTopic("FINDFREQ"); //2.3 : touche Â« ? Â» de la barre du bas
                    if (FreqNag()) //2.4.6
                        SPECTR_FindFreq();
                    break;
                case BTN_QUARTZ :
                    HELP_SetTopic("QUARTZ"); //2.3 : touche Â« ? Â» de la barre du bas
                    Quartz_proc();
                    break;
                case BTN_RFGEN :
                    HELP_SetTopic("RFGEN"); //2.3 : touche Â« ? Â» de la barre du bas
                    GENERATOR_Window_Proc();
                    break;
                case BTN_SNAPSHOT :
                    HELP_SetTopic("SNAPSHOT"); //2.3 : touche Â« ? Â» de la barre du bas
                    Reload_Proc();
                    break;
                case BTN_USB :
                    HELP_SetTopic("VOICE"); //2.3 : touche Â« ? Â» de la barre du bas
                    RecPlayAudio_Proc();
                    break;

                case BTN_LC :
                    HELP_SetTopic("LCMETER"); //2.3 : touche Â« ? Â» de la barre du bas
                    Measure_LCR_Proc();
                    break;

                //LINE 3
                case BTN_CONFIG :
                    HELP_SetTopic(0);
                    MenuSettings();
                    break;
                case BTN_DSP :
                    //FFTWND_Proc();
                    HELP_SetTopic("AUDIODSP"); //2.3 : touche Â« ? Â» de la barre du bas
                    AudioDSP_Proc();
                    break;

                case BTN_TRACKER :
                    HELP_SetTopic("S21"); //2.3 : touche Â« ? Â» de la barre du bas
                    Track_Proc();
                    break;

                case 99 : //2.4 : pastille de mise Ã  jour
                    HELP_SetTopic("UPDATE");
                    UPDWND_Proc();
                    break;

                case BTN_WSPR :
                    HELP_SetTopic("WSPR"); //2.3 : touche Â« ? Â» de la barre du bas
                    WeakSignal_Proc();
                    break;
                }

                while(TOUCH_IsPressed());

                Sleep(50);
                //Redraw main window
                BSP_LCD_SelectLayer(1);
                LCD_DrawPng(LCD_MakePoint(0, 0), mainimg_png, mainimg_png_size);
                TEXTBOX_DrawContext(&main_ctx);
                LCD_ShowActiveLayerOnly();
                PROTOCOL_Reset();

                //Write Version Number
                FONT_Write(FONT_FRAN, LCD_WHITE, 0, 420, 9, AAVERSION_CECV); HELP_SetTopic(0); //2.3 : pas d'aide sur le menu principal
    MainBadge(); //2.4 : pastille Â« nouveau firmware Â»

                Voltage();  //reduce delay time for display voltage information
                DisplayVoltage();
            }   //end of if (check touch)

        }

        PROTOCOL_Handler();
        NET_Poll();
        if (NTP_ApplyIfReady())   //2.2-1 : clock set by NTP
            DateTime();
        if (UPD_AutoPoll())       //2.4 : vÃ©rification automatique sur GitHub
            MainBadge();
        if (HTTPD_Process())   //2.0 : measurements requested over the network and network audio
        {//redraw the main window after the network audio screen
            BSP_LCD_SelectLayer(1);
            LCD_DrawPng(LCD_MakePoint(0, 0), mainimg_png, mainimg_png_size);
            TEXTBOX_DrawContext(&main_ctx);
            LCD_ShowActiveLayerOnly();
            PROTOCOL_Reset();
            FONT_Write(FONT_FRAN, LCD_WHITE, 0, 420, 9, AAVERSION_CECV); HELP_SetTopic(0); //2.3 : pas d'aide sur le menu principal
    MainBadge(); //2.4 : pastille Â« nouveau firmware Â»
            Voltage();
            DisplayVoltage();
            DateTime();
        }
    }
}

//2.4 : dark theme only (Daylight removed)
void SetColours(void){
    BackGrColor=UI_BG;
    CurvColor=UI_CURVE;
    TextColor=LCD_WHITE;
    Color1=LCD_RGB(100, 181, 246);
    Color2=UI_TEXT2;
    Color3=UI_BAND;        // ham bands area
    Color4=LCD_MakeRGB(0, 64, 0);// very dark green
}


void InitVoltage(void){

    Volt_max_Display=CFG_GetParam(CFG_PARAM_Volt_max_Display);
    Volt_min_Display=CFG_GetParam(CFG_PARAM_Volt_min_Display);
    Volt_max_Factor=CFG_GetParam(CFG_PARAM_Volt_max_Factor);
    if(Volt_max_Factor==0)Volt_max_Factor=614.f;// default factor
    BattVoltage=0;
    CountMax=100;
    cntr=0;
    SetColours();
}

//KD8CEC : for Visible Voltage indicator from hidden by other screen
void DisplayVoltage()
{
    char text1[24]; //2.0: was 10, the text below needs 12 (stack overflow on every refresh)
    LCDColor vbg;

    //Modified by KD8CEC for users request
    //sprintf(text1,"%5.2fV %3f", VoltFloat, percent);
    //strcat(text1,"%");
    //sprintf(text1,"%5.2fV %3.0f%% ", VoltFloat, percent);
    //2019.03.26 removed % mark
    snprintf(text1, sizeof(text1), "%5.2fV %3.0f ", VoltFloat, percent);

    //vbg=BackGrColor;
    vbg = STATUS_BG;  //
    if (Volt_max_Display == 0)
    {   //2.3 : affichage de la tension coupÃ© : rien (avant : Â« 0.00V 0 Â» en rouge)
        LCD_FillRect(LCD_MakePoint(397, 257), LCD_MakePoint(479, 271), STATUS_BG);
        return;
    }

    if(percent<=25){
        vbg=LCD_RED;
    }
    else if(percent<=50){
        vbg = LCD_RGB(127, 127, 0);//LCD_YELLOW
    }

    FONT_Write(FONT_FRAN, TextColor, vbg, 399, 257, text1);

}

//KD8CEC : RESIZE FONT AND CHANGE POSITION
void Voltage(void)
{
    char text1[24]; //2.0: was 10
    int VoltRaw;
    if(Volt_max_Display == 0)
        return;

    cntr++;
    VoltRaw = UB_ADC3_SINGLE_Read_MW(ADC_PF9);

    if(VoltRaw <= 0){
        snprintf(text1, sizeof(text1), "Error: %d ", VoltRaw);
        FONT_Write(FONT_FRAN, TextColor, LCD_RED, 340, 230, text1);
        return;
    }
    BattVoltage+=VoltRaw;
    if(cntr>=CountMax){
        Batt=BattVoltage/CountMax;// value for calibration
        VoltFloat=(float)Batt/Volt_max_Factor;//614.f  563.0f
        cntr=0;
        CountMax=3200,
        BattVoltage=0;

        if(VoltFloat>(float)Volt_max_Display/1000.0f) {
                percent=100;
        }
        else
            //percent=(int)(VoltFloat*100.f-300.f);
            percent=(int)100.f*((1000.f*VoltFloat-(float)Volt_min_Display)/(Volt_max_Display-Volt_min_Display));

        DisplayVoltage();
    }
}


//2.4 : Accu Settings in the style of Configuration: one line per setting, factory value below,
//orange when changed. Back forgets the changes, Save keeps them, Reset puts back the factory values.
#define ACCU_DEF_MAX 4200
#define ACCU_DEF_MIN 3300
#define ACCU_DEF_FAC 614
static int accu_on, accu_max, accu_min, accu_fac;
static float accu_raw;

static void accu_line(int i)
{
    char v[24], d[24];
    switch (i)
    {
    case 0:
        CFGW_Row(0, "Show battery voltage", "Voltage and % in the status bar", accu_on ? "On" : "Off", "On", !accu_on, 0);
        break;
    case 1:
        sprintf(v, "%d.%02d V", accu_max / 1000, (accu_max % 1000) / 10);
        CFGW_Row(1, "Full battery", "Voltage shown as 100 %", v, "4.20 V", accu_max != ACCU_DEF_MAX, 0);
        break;
    case 2:
        sprintf(v, "%d.%02d V", accu_min / 1000, (accu_min % 1000) / 10);
        CFGW_Row(2, "Empty battery", "Voltage shown as 0 %", v, "3.30 V", accu_min != ACCU_DEF_MIN, 0);
        break;
    case 3:
        sprintf(v, "Factor %d", accu_fac);
        sprintf(d, "%d", ACCU_DEF_FAC);
        CFGW_Row(3, "Calibration factor", "Converts the reading into volts", v, d, accu_fac != ACCU_DEF_FAC, 0);
        break;
    case 4:
        sprintf(v, "%.2f V", accu_fac ? accu_raw / accu_fac : 0.f);
        CFGW_Row(4, "Calibrate when full", "When fully charged", 0, 0, 0, 0);
        {   //reading now, left of the button
            int y = 32 + 4 * 34;
            char t[32];
            sprintf(t, "Now %s", v);
            FONT_Write(FONT_FRAN, UI_ACCENT, UI_CARD, 210, y + 7, t);
            UI_ButtonSel(298, y + 2, 173, 28, "Set as full", FONT_FRAN, UI_F_RUN, 0);
        }
        break;
    }
}

static void accu_draw(void)
{
    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_HeaderH("Battery", UI_C_SETTINGS, 479, 30);
    for (int i = 0; i < 5; i++)
        accu_line(i);
    UI_ButtonSel(0, 238, 120, 34, "Back", FONT_FRAN, UI_BTN, 0);
    UI_ButtonSel(278, 238, 90, 34, "Reset", FONT_FRAN, LCD_RED, 0);
    UI_ButtonSel(370, 238, 110, 34, "Save", FONT_FRAN, LCD_GREEN, 0);
    LCD_EndFrame();
}

static void accu_read(void)
{
    float r = 0.f;
    for (int k = 0; k < 4; k++)
        r += UB_ADC3_SINGLE_Read_MW(ADC_PF9);
    accu_raw = r / 4.f;
}

static void MenuAccu(void){
    while(TOUCH_IsPressed());
    HELP_SetTopic("ACCU"); //2.3 : touche Â« ? Â» Ã  cÃ´tÃ© de Back
    int mx = CFG_GetParam(CFG_PARAM_Volt_max_Display);
    accu_on = mx != 0;
    accu_max = mx ? mx : ACCU_DEF_MAX;
    accu_min = CFG_GetParam(CFG_PARAM_Volt_min_Display);
    accu_fac = CFG_GetParam(CFG_PARAM_Volt_max_Factor);
    if (accu_fac == 0) accu_fac = ACCU_DEF_FAC;
    accu_read();
    accu_draw();
    uint32_t tread = HAL_GetTick();
    LCDPoint pt;
    for (;;)
    {
        Sleep(10);
        if (HAL_GetTick() - tread > 1000)
        {   //live reading
            tread = HAL_GetTick();
            accu_read();
            LCD_BeginFrame(); accu_line(4); LCD_EndFrame();
        }
        if (!TOUCH_Poll(&pt))
            continue;
        if (pt.y >= 236)
        {
            while (TOUCH_IsPressed()) Sleep(10);
            if (pt.x < 76)
                break; //Back: nothing saved
            if (pt.x >= 278 && pt.x < 368)
            {
                if (CFGW_Dialog("Reset to the factory values (shown as def.).", "The calibration factor is kept. Save to apply.",
                                "Reset", "Cancel", 0) == 1)
                {
                    accu_on = 1; accu_max = ACCU_DEF_MAX; accu_min = ACCU_DEF_MIN;
                }
                accu_draw();
            }
            else if (pt.x >= 370)
            {   //Save
                CFG_SetParam(CFG_PARAM_Volt_max_Display, accu_on ? accu_max : 0);
                CFG_SetParam(CFG_PARAM_Volt_min_Display, accu_min);
                CFG_SetParam(CFG_PARAM_Volt_max_Factor, accu_fac);
                CFG_Flush();
                InitVoltage();
                break;
            }
            continue;
        }
        int line = (pt.y - 32) / 34;
        if (pt.y < 32 || line > 4)
            continue;
        int dir = (pt.x >= 290 && pt.x < 340) ? -1 : (pt.x >= 430 ? 1 : 0);
        if (line == 4)
        {
            while (TOUCH_IsPressed()) Sleep(10);
            if (pt.x >= 298)
            {   //the battery is full now: this reading is Full battery
                accu_read();
                if (accu_raw > 100.f)
                    accu_fac = (int)(accu_raw * 1000.f / accu_max + 0.5f);
                LCD_BeginFrame(); accu_line(3); accu_line(4); LCD_EndFrame();
            }
            continue;
        }
        if (!dir)
        {
            while (TOUCH_IsPressed()) Sleep(10);
            continue;
        }
        int rep = 0;
        uint32_t t0 = HAL_GetTick();
        do
        {
            int st = rep > 10 ? 100 : 10;
            if (line == 0) accu_on = !accu_on;
            else if (line == 1) { accu_max += dir * st; if (accu_max < 3000) accu_max = 3000; if (accu_max > 15000) accu_max = 15000; }
            else if (line == 2) { accu_min += dir * st; if (accu_min < 2000) accu_min = 2000; if (accu_min > accu_max - 100) accu_min = accu_max - 100; }
            else if (line == 3) { accu_fac += dir * (rep > 10 ? 10 : 1); if (accu_fac < 100) accu_fac = 100; if (accu_fac > 2000) accu_fac = 2000; }
            LCD_BeginFrame(); accu_line(line); accu_line(4); LCD_EndFrame();
            if (rep == 0)
                while (TOUCH_IsPressed() && HAL_GetTick() - t0 < 450) Sleep(10);
            else
                Sleep(line == 0 ? 400 : 70);
            rep++;
        } while (TOUCH_IsPressed());
    }
    HELP_SetTopic(0); //Back / Save : retour Ã  l'Ã©cran Settings (un cran)
}

extern uint32_t NumKeypad(uint32_t initial, uint32_t min_value, uint32_t max_value, const char* header_text);
static uint32_t date2, time2;
static uint32_t rtctime;

bool TestRTCpresent(void){
unsigned char second1, secondOld;
short AMPM;

    getTime(&rtctime, &secondOld, &AMPM, 0);// time from RTC
    getDate(&date2);
    Sleep(1500);
    getTime(&rtctime, &second1, &AMPM, 0);
    getDate(&date2);

    if(second1!=secondOld){
         RTCpresent=true;
    }
    else RTCpresent=false;
    return RTCpresent;
}

static void MenuRTC_Manual(void){// Date/Time real time clock (manual entry)
unsigned char seconOld;
uint32_t date3,time3;
short AMPM;
char txt[20];
int k;

    while(TOUCH_IsPressed());// wait for release
    if(NoDate==1) date=20181001;
    else if(!TestRTCpresent()){
        date3=CFG_GetParam(CFG_PARAM_Date);
        time3=CFG_GetParam(CFG_PARAM_Time);

        if((date3<=19800101)||(date3>20803112)) {
            date3 = 20181001;
            time3 = 1012;
        }
        date=date3;
        time3=GetInternTime(&second);
        if(time3>2359) time3=1200;
        time=time3;
    }
    LCD_FillAll(UI_BG); //2.3 (maquette)
    date3=NumKeypad(date,19800101,20801231,"Date") ;
    if(date3!=0) date=date3;// Cancel ??
    else {
        CFG_SetParam(CFG_PARAM_Date, date3); // no date
        CFG_Flush();// write config data into file
        rqExitR=1;// back to main menu
        return;
    }
    if(RTCpresent){
        setDate(date);
    }
    time=NumKeypad(time,0,2359,"Time") ;
    if(RTCpresent==1){
        setTime(time, 0, 0, 0);
    }
    else{
        SetInternTime(time);
    }

    for(k=0;k<2;k++){
        if(RTCpresent==1){
            getTime(&time, &second, &AMPM, 0);
            getDate(&date2);
        }
        else{
            time=GetInternTime(&second);
        }
        sprintf(txt, "Time: %04d : %02d ",time, second);
        FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 240, 80, txt);
        sprintf(txt, "Date: %08d ",date);
        FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 240, 120, txt);
        Sleep(1000);
    }

    CFG_SetParam(CFG_PARAM_Date, date);
    CFG_SetParam(CFG_PARAM_Time, time);
    CFG_Flush();// write config data into file
    rqExitR=1;// back to main menu
}

//2.2-1 : clock set by NTP, local time = UTC offset (15 min steps) + summer time rule ===================
static int ntpLastOk = 0;        //1 when the clock was set by NTP since power on
static char ntpLastTxt[24] = "";
static const char *dstName[3] = { "none", "Europe", "N. America" };

static int32_t TZ_Offset(void)
{
    int32_t o = (int32_t)CFG_GetParam(CFG_PARAM_UTC_OFS);
    if (o < -720 || o > 840 || o % 15)
        o = 0;
    return o;
}

static int TZ_Rule(void)
{
    uint32_t r = CFG_GetParam(CFG_PARAM_DST_RULE);
    return r <= 2 ? (int)r : 0;
}

static void TZ_Text(char *s, int32_t o)
{
    int32_t a = o < 0 ? -o : o;
    sprintf(s, "UTC%c%02d:%02d", o < 0 ? '-' : '+', (int)(a / 60), (int)(a % 60));
}

//Applies the time received by NTP, if any. Main context only (I2C RTC, SD card). Returns 1 if applied.
int NTP_ApplyIfReady(void)
{
    uint32_t utc;
    if (!NTP_Take(&utc))
        return 0;
    int y, mo, d, h, mi, sec, summer;
    NTP_ToLocal(utc, TZ_Offset(), TZ_Rule(), &y, &mo, &d, &h, &mi, &sec, &summer);
    if (y < 2020 || y > 2079)
        return 0;
    uint32_t dt = (uint32_t)(y * 10000 + mo * 100 + d), tm = (uint32_t)(h * 100 + mi);
    date = dt;
    time = tm;
    NoDate = 0;
    if (RTCpresent)
    {
        setDate(dt);
        setTime(tm, (unsigned char)sec, 0, 0);
    }
    else
        secondsCounter = (uint32_t)(h * 3600 + mi * 60 + sec);
    CFG_SetParam(CFG_PARAM_Date, dt);
    CFG_SetParam(CFG_PARAM_Time, tm);
    CFG_TryFlush();
    ntpLastOk = 1;
    char z[16];
    TZ_Text(z, TZ_Offset() + (summer ? 60 : 0));
    sprintf(ntpLastTxt, "%02d:%02d %s", h, mi, z);
    return 1;
}

static void ReadClock(uint32_t *d, uint32_t *t, uint8_t *sec)
{
    short ampm;
    if (RTCpresent)
    {
        getTime(t, sec, &ampm, 0);
        getDate(d);
    }
    else
    {
        *t = GetInternTime(sec);
        *d = date;
    }
}

static void MenuRTC_Zone(void)
{
    char z[40];
    TZ_Text(z, TZ_Offset());
    LCD_FillRect(LCD_MakePoint(164, 140), LCD_MakePoint(296, 170), UI_BG);
    int w = FONT_GetStrPixelWidth(FONT_FRANBIG, z);
    FONT_Write(FONT_FRANBIG, LCD_WHITE, UI_BG, 230 - w / 2, 142, z);
    sprintf(z, "Summer: %s", dstName[TZ_Rule()]);
    UI_Button(346, 138, 130, 34, z, FONT_FRAN, UI_BTN);
}

static void MenuRTC_Draw(void)
{
    LCD_FillAll(UI_BG);
    UI_Header("Date / Time", LCD_RGB(255, 152, 0), 479);
    HELP_SetTopic("DATETIME"); //2.3 : touche Â« ? Â» Ã  cÃ´tÃ© de Back
    UI_Button(20, 94, 210, 38, "Set by NTP", FONT_FRANBIG, UI_OK);
    UI_Button(250, 94, 210, 38, "Set manually", FONT_FRANBIG, UI_BTN);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 22, 147, "Time zone");
    UI_Button(118, 138, 46, 34, "-", FONT_FRANBIG, UI_BTN);
    UI_Button(296, 138, 46, 34, "+", FONT_FRANBIG, UI_BTN);
    MenuRTC_Zone();
    LCDPoint p1 = LCD_MakePoint(22, 184), p2 = LCD_MakePoint(46, 208);
    LCD_FillRect(p1, p2, UI_BG);
    LCD_Rectangle(p1, p2, LCD_WHITE);
    if (CFG_GetParam(CFG_PARAM_NTP_AUTO))
        LCD_FillRect(LCD_MakePoint(27, 189), LCD_MakePoint(41, 203), UI_OK);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_BG, 58, 189, "Set automatically by NTP when Ethernet is connected");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 110, 248, "Server: pool.ntp.org (or the network gateway)");
    UI_Button(0, 238, 100, 34, "Back", FONT_FRANBIG, UI_EXIT);
}

static void MenuRTC_Status(const char *msg, LCDColor c)
{
    LCD_FillRect(LCD_MakePoint(0, 214), LCD_MakePoint(479, 234), UI_BG);
    FONT_Write(FONT_FRAN, c, UI_BG, 22, 216, msg);
}

static void MenuRTC(void){// Date/Time: NTP or manual entry (2.2-1)
    LCDPoint pt;
    char txt[64];
    uint32_t d, t, lastShown = 0xFFFFFFFF;
    uint8_t sec;
    int waiting = 0, dirty = 0;
    uint32_t tWait = 0;

    while(TOUCH_IsPressed());
    MenuRTC_Draw();
    if (ntpLastOk)
    {
        sprintf(txt, "Set by NTP at %s.", ntpLastTxt);
        MenuRTC_Status(txt, UI_TEXT2);
    }
    for (;;)
    {
        Sleep(20);
        if (NTP_ApplyIfReady())
        {
            sprintf(txt, "Clock set by NTP (%s).", ntpLastTxt);
            MenuRTC_Status(txt, LCD_RGB(102, 187, 106));
            waiting = 0;
            lastShown = 0xFFFFFFFF;
        }
        if (waiting && NTP_State() == NTP_FAIL)
        {
            MenuRTC_Status("No answer from the time server. Check the network.", LCD_RGB(239, 83, 80));
            waiting = 0;
        }
        if (waiting && HAL_GetTick() - tWait > 15000)
        {
            MenuRTC_Status("No answer from the time server.", LCD_RGB(239, 83, 80));
            waiting = 0;
        }
        //Clock, refreshed every second
        ReadClock(&d, &t, &sec);
        if (t * 100 + sec != lastShown && NoDate != 1)
        {
            lastShown = t * 100 + sec;
            sprintf(txt, "%04u-%02u-%02u   %02u:%02u:%02u", (unsigned)(d / 10000), (unsigned)(d / 100 % 100),
                    (unsigned)(d % 100), (unsigned)(t / 100), (unsigned)(t % 100), (unsigned)sec);
            LCD_FillRect(LCD_MakePoint(0, 40), LCD_MakePoint(479, 88), UI_BG);
            FONT_Write(FONT_FRANBIG, LCD_WHITE, UI_BG, 22, 48, txt);
            sprintf(txt, "LAN: %s", NET_StatusString());
            FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 330, 54, txt);
        }
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed())
            Sleep(10);
        int ask = 0;
        if (pt.y >= 238 && pt.x < 100)
        {   //Back: to Settings
            if (dirty)
                CFG_Flush();
            return;
        }
        if (pt.y >= 94 && pt.y < 132 && pt.x >= 20 && pt.x < 230)
            ask = 1;                                   //Set by NTP
        else if (pt.y >= 94 && pt.y < 132 && pt.x >= 250 && pt.x < 460)
        {   //Manual entry (keypads), then back to the main menu as before
            if (dirty)
                CFG_Flush();
            MenuRTC_Manual();
            return;
        }
        else if (pt.y >= 138 && pt.y < 174 && pt.x >= 118 && pt.x < 342)
        {   //Time zone - / +, steps of 15 min, UTC-12:00 .. UTC+14:00
            int32_t o = TZ_Offset() + (pt.x < 230 ? -15 : 15);
            if (o < -720) o = 840;
            if (o > 840) o = -720;
            CFG_SetParam(CFG_PARAM_UTC_OFS, (uint32_t)o);
            dirty = 1;
            MenuRTC_Zone();
            ask = 2;
        }
        else if (pt.y >= 138 && pt.y < 174 && pt.x >= 346)
        {   //Summer time rule
            CFG_SetParam(CFG_PARAM_DST_RULE, (uint32_t)((TZ_Rule() + 1) % 3));
            dirty = 1;
            MenuRTC_Zone();
            ask = 2;
        }
        else if (pt.y >= 180 && pt.y < 212 && pt.x < 470)
        {   //Automatic NTP check box
            CFG_SetParam(CFG_PARAM_NTP_AUTO, CFG_GetParam(CFG_PARAM_NTP_AUTO) ? 0 : 1);
            CFG_Flush();
            MenuRTC_Draw();
            lastShown = 0xFFFFFFFF;
        }
        if (ask == 1 || (ask == 2 && NET_IsUp()))
        {   //after a zone change, the clock is set again by NTP (when the network is there)
            if (!NET_IsUp())
                MenuRTC_Status("No network: connect the Ethernet cable.", LCD_RGB(239, 83, 80));
            else
            {
                NTP_Request();
                waiting = 1;
                tWait = HAL_GetTick();
                MenuRTC_Status("Asking pool.ntp.org...", LCD_WHITE);
            }
        }
        else if (ask == 2)
            MenuRTC_Status("Zone saved. Connect the Ethernet, or set the time manually.", UI_TEXT2);
    }
}

//2.0: theme A, one colour per item, header bar (y shifted by 34)
static void HelpIndex(void)
{
    HELP_SettingsScreen(); //2.3 : langue de l'aide + sommaire
}

static void MenuUpdate(void)
{
    HELP_SetTopic("UPDATE");
    UPDWND_Proc();
    HELP_SetTopic(0);
}

static uint32_t  SImax, fmax, f5;
char str1[60];

uint32_t TestLoopOsci(uint32_t f_begin, uint32_t f_stop){
uint32_t fhz1,step;
unsigned char liney;
    if(f_begin>600000000) {
            step=5000000;
            liney=100;
    }
    else {
        step=1000000;
        liney=40;
    }
    for(fhz1=f_begin;fhz1<=f_stop; fhz1+=step){
        GEN_SetMeasurementFreq(fhz1);
        sprintf(str1, "Fosc : %d MHz", fhz1/1000000);
        FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, 0, liney, str1);
        Sleep(20);
        DSP_Measure2();
        //if (DSP_MeasuredMagVmv() > 1.f)
        if (DSP_MeasuredMagVmv() > 0.3f)// was 0.3
            FONT_Write(FONT_FRAN, Color1, BackGrColor, 0, 160, "Signal OK   ");
        else {
            FONT_Write(FONT_FRAN, Color1, BackGrColor, 0, 160, "No Signal ");
            break;
        }
    }
    return fhz1;
}

void hit_save1(void){
    CFG_SetParam(CFG_PARAM_SI5351_MAX_FREQ,fmax);
    CFG_SetParam(CFG_PARAM_BAND_FMAX,f5);
    CFG_Flush();
    rqExit=1;
}
void hit_ex1(void){
    CFG_SetParam(CFG_PARAM_SI5351_MAX_FREQ,SImax);
    CFG_Flush();
    rqExit=1;
}

uint32_t SI5351_MAX_FREQ[]={160000000,200000000,260000000,270000000,280000000,290000000,300000000};

//2.3 (maquette) : vrais boutons (Ã©taient des rectangles jaune / gris sans bord)
TEXTBOX_t hbEx1 = (TEXTBOX_t){.x0 = 10, .y0 = 200, .text = " Cancel and exit ", .font = FONT_FRANBIG, .border = 1,
                            .fgcolor = LCD_WHITE, .bgcolor = UI_EXIT, .cb = hit_ex1 };
TEXTBOX_t hbSave1 = (TEXTBOX_t){.x0 = 300, .y0 = 200, .text = " Save and exit ", .font = FONT_FRANBIG, .border = 1,
                            .fgcolor = LCD_WHITE, .bgcolor = UI_OK, .cb = hit_save1 };

void OsciTest(void){// ************************************************************************************************
uint32_t fmax1,fmax2,fmax3,k;
    rqExit=0;
    while(TOUCH_IsPressed());
    TEXTBOX_InitContext(&osci_ctx);
    TEXTBOX_Append(&osci_ctx, &hbEx1);
    TEXTBOX_Append(&osci_ctx, &hbSave1);
    LCD_FillAll(UI_BG); //2.3 (maquette)
    UI_Header("Oscillator Test (Fmax)", UI_C_SNAPSHOT, 479);
    HELP_SetTopic("OSCTEST"); //2.3 : touche Â« ? Â» Ã  cÃ´tÃ© de Cancel
    TEXTBOX_DrawContext(&osci_ctx);
    GEN_Init();
    SImax=CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ);
    CFG_SetParam(CFG_PARAM_SI5351_MAX_FREQ,300000000);
    fmax1=TestLoopOsci(200000000, 300000000);
    Sleep(2000);
    fmax2=TestLoopOsci((fmax1*9)/10, 300000000);
    Sleep(2000);
    fmax3=TestLoopOsci((fmax2*9)/10, 300000000);
    Sleep(2000);
    if(fmax2>fmax3) fmax=fmax3;//
    else fmax=fmax2;
    if(fmax1<fmax) fmax=fmax1;
    fmax-=2000000;
    if(fmax>290000000) fmax=290000000;
    fmax1=TestLoopOsci((fmax/2)*9, 5*fmax);
    Sleep(2000);
    fmax2=TestLoopOsci((fmax/2)*9, 5*fmax);
    Sleep(2000);
    fmax3=TestLoopOsci((fmax/2)*9, 5*fmax);
    Sleep(2000);
    if(fmax1<fmax2) f5=fmax1; else f5=fmax2;//calculate the minimum
    if(fmax3<f5) f5=fmax3;
    GEN_SetMeasurementFreq(0);// oscillator off
    if(5*fmax>f5)fmax=f5/5;
    //else f5=5*fmax;
    for(k=1;k<6;k++){// search for highest value in list, take the lower neighbor
        if(fmax<SI5351_MAX_FREQ[k]){
            fmax=SI5351_MAX_FREQ[k-1];
            break;
        }
    }
    f5=5*fmax;
    sprintf(str1, "FMAX(S15351) %d MHz, MAX_FREQ %d MHz", fmax/1000000, f5/1000000);
    FONT_Write(FONT_FRAN, CurvColor, BackGrColor, 0, 140, str1);
    Sleep(1000);

    for(;;) {
        if (TEXTBOX_HitTest(&osci_ctx))
        {
            if (rqExit)
            {
                return;
            }
            Sleep(50);
        }
        Sleep(0);
    }
}



//=====================================================================
// 2.4.4 : Settings simplifié. Deux grandes tuiles (Configuration, Calibration), deux groupes
// de boutons (Device, Information) et un écran Expert pour le matériel et les tests.
// Snapshots est déjà sur le menu principal ; DSP (spectre FI) passe dans Expert.
//---------------------------------------------------------------------
#define TILE_W 225
#define TILE_H 48

//Tuile : nom en haut, état en dessous ("Not calibrated" en rouge sur une étiquette blanche)
static void MenuTile(int x, int y, LCDColor c, const char *name, const char *state)
{
    LCD_FillRoundRect(LCD_MakePoint(x, y), LCD_MakePoint(x + TILE_W - 1, y + TILE_H - 1), 6, c);
    FONT_Write(FONT_FRAN, LCD_WHITE, c, x + 10, y + 5, name);
    if (strcmp(state, "Not calibrated") == 0)
    {
        int w = FONT_GetStrPixelWidth(FONT_FRAN, state);
        LCD_FillRoundRect(LCD_MakePoint(x + 6, y + 24), LCD_MakePoint(x + 14 + w, y + 42), 4, LCD_WHITE);
        FONT_Write(FONT_FRAN, LCD_RGB(211, 47, 47), LCD_WHITE, x + 10, y + 25, state);
    }
    else
        FONT_Write(FONT_FRAN, LCD_WHITE, c, x + 10, y + 25, state);
}

//État de la calibration OSL, pour les tuiles
static void CalState(char *st)
{
    if (OSL_GetSelected() >= 0 && OSL_IsSelectedValid())
    {   //2.4.2 : with the name of the file
        const char *nm = OSL_GetSlotName(OSL_GetSelected());
        if (nm[0])
            sprintf(st, "Calibrated (%s %s)", OSL_GetSelectedName(), nm);
        else
            sprintf(st, "Calibrated (file %s)", OSL_GetSelectedName());
    }
    else
        strcpy(st, "Not calibrated");
}

//Boucle commune des trois écrans : un appui sur une tuile ou un bouton lance son écran,
//puis l'écran est redessiné ; Back / Home (Exit) revient à l'écran précédent.
//live : tension de la batterie en bas à droite (écran Settings)
static void MenuLoop(TEXTBOX_CTX_t *ctx, void (*draw)(void), int live)
{
    for (;;)
    {
        if (live)
            Voltage();
        Sleep(0); //for autosleep to work
        if (TEXTBOX_HitTest(ctx))
        {
            Voltage();
            Sleep(0);
            if (rqExitR)
            {
                rqExitR = false;
                return;
            }
            draw();
            Sleep(50);
        }
        Sleep(0);
    }
}

//Calibration -----------------------------------------------------------
static void MenuKitCable(void)
{
    CFG_ParamWndSet(CFG_WND_CAL);
}

static void MenuExpert(void);

static const TEXTBOX_t tb_menu2[] = {
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 10, .y0 = 104, .width = TILE_W, .height = TILE_H, .cb = OSL_CalWnd, .cbparam = 1, .next = (void*)&tb_menu2[1] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 245, .y0 = 104, .width = TILE_W, .height = TILE_H, .cb = OSL_CalTXCorr, .cbparam = 1, .next = (void*)&tb_menu2[2] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 10, .y0 = 160, .width = TILE_W, .height = TILE_H, .cb = OSL_ProfilesMenu, .cbparam = 1, .next = (void*)&tb_menu2[3] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 245, .y0 = 160, .width = TILE_W, .height = TILE_H, .cb = SPECTR_FreqCalWnd, .cbparam = 1, .next = (void*)&tb_menu2[4] }, //2.4.6 : Frequency calibration (Kit and cable is at the bottom)
    (TEXTBOX_t){ .x0 = COL1, .y0 = 226, .text = "Back" /*2.3 : revient à Settings*/, .font = FONT_FRAN, .width = 110, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit, .cbparam = 1, .next = (void*)&tb_menu2[5] },
    //2.4.5 : Identify : dit si l'étalon branché est SHORT, OPEN ou LOAD
    (TEXTBOX_t){ .x0 = 128, .y0 = 226, .text = "Identify", .font = FONT_FRAN, .width = 104, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = UI_BTN, .cb = OSL_IdentifyWnd, .cbparam = 1, .next = (void*)&tb_menu2[6] },
    //2.4.6 : Kit and cable moved here, its tile is now Frequency calibration
    (TEXTBOX_t){ .x0 = 239, .y0 = 226, .text = "Kit and cable", .font = FONT_FRAN, .width = 104, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = UI_BTN, .cb = MenuKitCable, .cbparam = 1, .next = (void*)&tb_menu2[7] },
    //2.4.4 : Expert (matériel, tests) depuis Calibration, à la place qu'il avait dans Settings (demande de Tom)
    (TEXTBOX_t){ .x0 = 350, .y0 = 226, .text = "Expert...", .font = FONT_FRAN, .width = 120, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = UI_WARN, .cb = MenuExpert, .cbparam = 1, },
};

//2.4.1 : why and when to calibrate, above the tiles (2.4.4 : shorter)
static void MenuCalibration_Text(void)
{
    static const char *txt[2] = {
        "Calibration removes the errors of the analyzer, connectors and cable, so the SWR and impedance you read are true.",
        "Redo it when you change the cable or adapter, or if a 50 Ohm load no longer reads about 50 Ohm." };
    int y = 37;
    for (int p = 0; p < 2; p++)
    {
        const char *t = txt[p];
        while (*t)
        {
            char line[100];
            int n = 0, last = 0;
            while (t[n] && n < 98)
            {
                memcpy(line, t, n + 1);
                line[n + 1] = 0;
                if (FONT_GetStrPixelWidth(FONT_FRAN, line) > 460)
                    break;
                if (t[n] == ' ')
                    last = n;
                n++;
            }
            if (t[n] && last)
                n = last;
            memcpy(line, t, n);
            line[n] = 0;
            FONT_Write(FONT_FRAN, p ? UI_TEXT2 : UI_TEXT1, UI_BG, 10, y, line);
            y += 16;
            t += n;
            while (*t == ' ')
                t++;
        }
    }
}

static void MenuCalibration_Draw(void)
{
    const LCDColor green = LCD_RGB(67, 160, 71), teal = LCD_RGB(0, 121, 107);
    char st[48], d[32];
    LCD_FillAll(UI_BG);
    UI_Header("Calibration", LCD_RGB(0, 150, 136), 479);
    HELP_SetTopic("CALIB"); //2.3 : touche « ? » à côté de Back
    MenuCalibration_Text();
    TEXTBOX_DrawContext(&menu2_ctx);
    CalState(st);
    MenuTile(10, 104, green, "OSL Calibration (with the kit)", st);
    if (OSL_TXCorrDate(d))
        sprintf(st, "Calibrated %s", d);
    else
        strcpy(st, "Not calibrated");
    MenuTile(245, 104, green, "|S21| Gain Calibration (VNA)", st);
    MenuTile(10, 160, teal, "Calibration files", "OSL files A to P, one per cable");
    {   //2.4.6 : crystal trim of the Si5351
        int t = (int)(int16_t)CFG_GetParam(CFG_PARAM_SI5351_CORR);
        uint32_t x = CFG_GetParam(CFG_PARAM_SI5351_XTAL_FREQ);
        if (t)
            sprintf(st, "Trim %+d Hz (%+.1f ppm)", t, x ? t * 1e6 / (double)x : 0.0);
        else
            strcpy(st, "Not calibrated");
    }
    MenuTile(245, 160, teal, "Frequency calibration", st);
    {   //2.4.5 : bande changée depuis la calibration, ou appareil allumé depuis moins de 15 min
        char w[100];
        if (OSL_CalWarning(w))
            FONT_Write(FONT_FRAN, UI_WARN, UI_BG, 10, 209, w);
    }
}

static void MenuCalibration(void){
    while(TOUCH_IsPressed());
    rqExit1=false;
    TEXTBOX_InitContext(&menu2_ctx);
    TEXTBOX_Append(&menu2_ctx, (TEXTBOX_t*)tb_menu2);
    MenuCalibration_Draw();
    InitVoltage();
    MenuLoop(&menu2_ctx, MenuCalibration_Draw, 0);
}

//Expert ----------------------------------------------------------------
static TEXTBOX_CTX_t menu3_ctx;

static void MenuHwValues(void)
{
    CFG_ParamWndSet(CFG_WND_EXPERT);
}

static void MenuIfSpectrum(void)
{
    HELP_SetTopic(0); //l'écran a déjà sa touche « ? » (aide FFT)
    FFTWND_Proc();
}

static const TEXTBOX_t tb_menu3[] = {
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 10, .y0 = 88, .width = TILE_W, .height = TILE_H, .cb = OSL_CalErrCorr, .cbparam = 1, .next = (void*)&tb_menu3[1] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 245, .y0 = 88, .width = TILE_W, .height = TILE_H, .cb = MenuHwValues, .cbparam = 1, .next = (void*)&tb_menu3[2] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 10, .y0 = 144, .width = TILE_W, .height = TILE_H, .cb = OsciTest, .cbparam = 1, .next = (void*)&tb_menu3[3] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 245, .y0 = 144, .width = TILE_W, .height = TILE_H, .cb = MenuIfSpectrum, .cbparam = 1, .next = (void*)&tb_menu3[4] },
    (TEXTBOX_t){ .x0 = COL1, .y0 = 226, .text = "Back", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit, .cbparam = 1,},
};

static void MenuExpert_Draw(void)
{
    const LCDColor grey = LCD_RGB(84, 96, 104);
    LCD_FillAll(UI_BG);
    UI_Header("Expert", UI_WARN, 479);
    HELP_SetTopic("EXPERT");
    FONT_Write(FONT_FRAN, UI_WARN, UI_BG, 10, 40, "Hardware settings and tests, to build or repair the analyser.");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 10, 58, "Normal use never needs them. For the measures, use Calibration.");
    TEXTBOX_DrawContext(&menu3_ctx);
    MenuTile(10, 88, grey, "HW Calibration", "Bridge: 50 Ohm load or jumper");
    MenuTile(245, 88, grey, "Hardware values", "Si5351, band, bridge, serial");
    MenuTile(10, 144, grey, "Oscillator Test", "Max frequency of the synthesizer");
    MenuTile(245, 144, grey, "IF spectrum (DSP)", "I and V channels, FFT");
}

static void MenuExpert(void)
{
    while (TOUCH_IsPressed());
    if (CFGW_Dialog("Expert: hardware settings and tests.", "A wrong value gives wrong measures.",
                    "Continue", "Cancel", 0) != 1)
        return;
    TEXTBOX_InitContext(&menu3_ctx);
    TEXTBOX_Append(&menu3_ctx, (TEXTBOX_t*)tb_menu3);
    MenuExpert_Draw();
    InitVoltage();
    MenuLoop(&menu3_ctx, MenuExpert_Draw, 0);
}

//Settings --------------------------------------------------------------
#define SET_BW 148  //small buttons: 3 per line
#define SET_BX(i) (10 + (i) * (SET_BW + 7))

static const TEXTBOX_t tb_menu1[] = {
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 10, .y0 = 40, .width = TILE_W, .height = TILE_H, .cb = CFG_ParamWnd, .cbparam = 1, .next = (void*)&tb_menu1[1] },
    (TEXTBOX_t){.type = TEXTBOX_TYPE_HITRECT, .x0 = 245, .y0 = 40, .width = TILE_W, .height = TILE_H, .cb = MenuCalibration, .cbparam = 1, .next = (void*)&tb_menu1[2] },
    //Device
    (TEXTBOX_t){ .x0 = SET_BX(0), .y0 = 110, .text = "Date/Time", .font = FONT_FRAN, .width = SET_BW, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(255, 152, 0), .cb = MenuRTC, .cbparam = 1, .next = (void*)&tb_menu1[3] },
    (TEXTBOX_t){ .x0 = SET_BX(1), .y0 = 110, .text = "Battery", .font = FONT_FRAN, .width = SET_BW, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(139, 195, 74), .cb = MenuAccu, .cbparam = 1, .next = (void*)&tb_menu1[4] },
    (TEXTBOX_t){ .x0 = SET_BX(2), .y0 = 110, .text = "Update", .font = FONT_FRAN, .width = SET_BW, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(0, 137, 123), .cb = MenuUpdate, .cbparam = 0, .next = (void*)&tb_menu1[5] },
    //Information
    (TEXTBOX_t){ .x0 = SET_BX(0), .y0 = 170, .text = "Info", .font = FONT_FRAN, .width = SET_BW, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(96, 125, 139), .cb = INFO_Proc, .cbparam = 0, .next = (void*)&tb_menu1[6] },
    (TEXTBOX_t){ .x0 = SET_BX(1), .y0 = 170, .text = "USB Transfer", .font = FONT_FRAN, .width = SET_BW, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(0, 172, 193), .cb = USBD_Proc, .cbparam = 1, .next = (void*)&tb_menu1[7] },
    //2.3 : aide générale (sommaire, choix de la langue)
    (TEXTBOX_t){ .x0 = SET_BX(2), .y0 = 170, .text = "Help", .font = FONT_FRAN, .width = SET_BW, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = UI_ACCENT, .cb = HelpIndex, .cbparam = 0, .next = (void*)&tb_menu1[8] },
    (TEXTBOX_t){ .x0 = 30, .y0 = 230, .text = "Home", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit, .cbparam = 1, },
};

static void MenuSettings_Draw(void){
    char st[48];
    LCD_FillAll(UI_BG);
    UI_Header("Settings", UI_C_SETTINGS, 479);
    HELP_SetTopic(0); //2.3 : pas d'aide sur l'écran Settings (Help est un bouton)
    TEXTBOX_DrawContext(&menu1_ctx);
    MenuTile(10, 40, LCD_RGB(33, 150, 243), "Configuration", "Screen, sound, measures, files");
    CalState(st);
    MenuTile(245, 40, LCD_RGB(67, 160, 71), "Calibration", st);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 12, 92, "Device");
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 12, 152, "Information");
}

static void MenuSettings(void){
    while(TOUCH_IsPressed());
    rqExit1=false;
    TEXTBOX_InitContext(&menu1_ctx);
    TEXTBOX_Append(&menu1_ctx, (TEXTBOX_t*)tb_menu1);
    MenuSettings_Draw();
    InitVoltage();
    MenuLoop(&menu1_ctx, MenuSettings_Draw, 1);
}
