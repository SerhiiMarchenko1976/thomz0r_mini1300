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
static void Exit1(void);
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

static TEXTBOX_CTX_t menu3_ctx;

// MenuRTC
static TEXTBOX_CTX_t menuRTC_ctx;
// Oscillator test
static TEXTBOX_CTX_t osci_ctx;

// Voltage
static int  VoltCase, Volt_max_Display, Volt_min_Display, Volt_max_Factor;
static uint32_t color1, color2;

int BattVoltage, Batt;
float VoltFloat, percent;
int cntr,CountMax;

static void Colours(void);
static void Colours_StatusLine(void);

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

static int usb_intro(void)
{
    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_HeaderH("USB Transfer", LCD_RGB(0, 188, 212), 479, 30);
    LCD_FillRoundRect(LCD_MakePoint(4, 36), LCD_MakePoint(475, 230), 8, UI_CARD);
    usb_line(44,  "The SD card becomes a drive on the computer.", UI_TEXT1);
    usb_line(70,  "1. Plug a USB cable into the USB HS port of the", UI_TEXT1);
    usb_line(88,  "    board (not the ST-Link port).", UI_TEXT1);
    usb_line(114, "2. Tap Start USB: the drive appears on the computer.", UI_TEXT1);
    usb_line(140, "3. Copy the help (HELP folder), get the snapshots and", UI_TEXT1);
    usb_line(158, "    .s1p files, back up the calibration (aa folder).", UI_TEXT1);
    usb_line(184, "4. Eject the drive on the computer, then tap Done.", UI_TEXT1);
    usb_line(208, "Measurements stop during the transfer.", UI_TEXT2);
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
        if (pt.x < 76)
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
        usb_line(72, "Plug the cable into the USB HS port of the board.", UI_TEXT1);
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
    HELP_SetTopic("SNAPSHOT"); //2.3 : touche « ? » à côté de Home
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

    if((date<=19800101)||(date>20803112))return 7;
    sprintf(txt, "%08u", date);// date
    dd=atoi(&txt[6]);
    if((dd==0)||(dd>31)) return 1;// day false
    strncpy(txt1,&txt[4],2);// test month 0..12
    txt1[2]=0;
    mm=atoi(txt1);
    if((mm==0)||(mm>12))  return 2;// month false
    strncpy(txt1,&txt[4],4);// test month 0..12
    txt1[4]=0;
    yyyy=atoi(txt1);
    if(mm==2){
        if((yyyy%4==0)&&(yyyy%100!=0)){// leap-year ?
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
        default:
            if(dd>31) return 6;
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
//2.4 : pastille orange en haut à droite quand un firmware plus récent est publié sur GitHub
//(toucher le haut de l'écran à droite ouvre Settings > Update)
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
char text1[20];

    if(NoDate==1) return;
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

    //1.0G : network state in place of the build stamp
    const char *ns = NET_StatusString();
    if (strcmp(ns, "absent") != 0)
    {
        if (strcmp(ns, "cable") == 0) ns = "no cable";
        else if (strcmp(ns, "dhcp") == 0) ns = "DHCP...";
        LCD_FillRect(LCD_MakePoint(27, 256), LCD_MakePoint(214, 270), STATUS_BG);
        sprintf(text1, "LAN: %s", ns);
        FONT_Write(FONT_FRAN, LCD_RGB(170, 176, 190), STATUS_BG, 27, 257, text1);
    }
}


void Measure_LCR_Proc(void);
void AudioDSP_Proc(void);
void RecPlayAudio_Proc(void);

#ifdef _DEBUG_UART
extern void PrintOSLSize(void);
#endif

// ================================================================================================
// Main window procedure (never returns)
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
    LCD_DrawBitmap(LCD_MakePoint(0, 0), mainimg_bmp, mainimg_bmp_size);


    while (TOUCH_IsPressed());

    //Initialize textbox context
    TEXTBOX_InitContext(&main_ctx);

    //modified by KD8CEC
    hbTimestamp = (TEXTBOX_t) {.x0 = 27, .y0 = 257, .text = "" AAVERSION "," BUILD_TIMESTAMP, .font = FONT_FRAN,
                            .fgcolor = LCD_GRAY, .bgcolor = STATUS_BG };
    TEXTBOX_Append(&main_ctx, &hbTimestamp);

    //Draw context
    TEXTBOX_DrawContext(&main_ctx);

    PROTOCOL_Reset();
    InitVoltage();

    FONT_Write(FONT_FRAN, LCD_WHITE, 0, 420, 9, AAVERSION_CECV); HELP_SetTopic(0); //2.3 : pas d'aide sur le menu principal
    MainBadge(); //2.4 : pastille « nouveau firmware »

    counter11=98;
    UPD_Init(); //2.4 : version annoncée par la dernière vérification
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
                touchIndex = 99; //2.4 : pastille de mise à jour

            if (touchIndex > -1)
            {
                TRACK_Beep(1);
                while(TOUCH_IsPressed());
                HELP_ClearZone(); //2.3 : the main menu "?" must not stay active in the next screen

                switch (touchIndex)
                {

                //LINE 1
                case BTN_SINGLE :
                    HELP_SetTopic("SINGLE"); //2.3 : touche « ? » de la barre du bas
                    Single_Frequency_Proc();
                    break;
                case BTN_SWEEP  :
                    HELP_SetTopic("SWEEP"); //2.3 : touche « ? » de la barre du bas
                    PANVSWR2_Proc();
                    break;
                case BTN_MULTISWR :
                    HELP_SetTopic("MULTI"); //2.3 : touche « ? » de la barre du bas
                    MultiSWR_Proc();
                    break;
                case BTN_TUNESWR :
                    HELP_SetTopic("TUNE"); //2.3 : touche « ? » de la barre du bas
                    Tune_SWR_Proc();
                    break;
                case BTN_TDR :
                    HELP_SetTopic("TDR"); //2.3 : touche « ? » de la barre du bas
                    TDR_Proc();
                    break;

                //LINE 2
                case BTN_FIND :
                    HELP_SetTopic("FINDFREQ"); //2.3 : touche « ? » de la barre du bas
                    SPECTR_FindFreq();
                    break;
                case BTN_QUARTZ :
                    HELP_SetTopic("QUARTZ"); //2.3 : touche « ? » de la barre du bas
                    Quartz_proc();
                    break;
                case BTN_RFGEN :
                    HELP_SetTopic("RFGEN"); //2.3 : touche « ? » de la barre du bas
                    GENERATOR_Window_Proc();
                    break;
                case BTN_SNAPSHOT :
                    HELP_SetTopic("SNAPSHOT"); //2.3 : touche « ? » de la barre du bas
                    Reload_Proc();
                    break;
                case BTN_USB :
                    HELP_SetTopic("VOICE"); //2.3 : touche « ? » de la barre du bas
                    RecPlayAudio_Proc();
                    break;

                case BTN_LC :
                    HELP_SetTopic("LCMETER"); //2.3 : touche « ? » de la barre du bas
                    Measure_LCR_Proc();
                    break;

                //LINE 3
                case BTN_CONFIG :
                    HELP_SetTopic(0);
                    MenuSettings();
                    break;
                case BTN_DSP :
                    //FFTWND_Proc();
                    HELP_SetTopic("AUDIODSP"); //2.3 : touche « ? » de la barre du bas
                    AudioDSP_Proc();
                    break;

                case BTN_TRACKER :
                    HELP_SetTopic("S21"); //2.3 : touche « ? » de la barre du bas
                    Track_Proc();
                    break;

                case 99 : //2.4 : pastille de mise à jour
                    HELP_SetTopic("UPDATE");
                    UPDWND_Proc();
                    break;

                case BTN_WSPR :
                    HELP_SetTopic("WSPR"); //2.3 : touche « ? » de la barre du bas
                    WeakSignal_Proc();
                    break;
                }

                while(TOUCH_IsPressed());

                Sleep(50);
                //Redraw main window
                BSP_LCD_SelectLayer(1);
                LCD_DrawBitmap(LCD_MakePoint(0, 0), mainimg_bmp, mainimg_bmp_size);
                TEXTBOX_DrawContext(&main_ctx);
                LCD_ShowActiveLayerOnly();
                PROTOCOL_Reset();

                //Write Version Number
                FONT_Write(FONT_FRAN, LCD_WHITE, 0, 420, 9, AAVERSION_CECV); HELP_SetTopic(0); //2.3 : pas d'aide sur le menu principal
    MainBadge(); //2.4 : pastille « nouveau firmware »

                Voltage();  //reduce delay time for display voltage information
                DisplayVoltage();
            }   //end of if (check touch)

        }

        PROTOCOL_Handler();
        NET_Poll();
        if (NTP_ApplyIfReady())   //2.2-1 : clock set by NTP
            DateTime();
        if (UPD_AutoPoll())       //2.4 : vérification automatique sur GitHub
            MainBadge();
        if (HTTPD_Process())   //2.0 : measurements requested over the network and network audio
        {//redraw the main window after the network audio screen
            BSP_LCD_SelectLayer(1);
            LCD_DrawBitmap(LCD_MakePoint(0, 0), mainimg_bmp, mainimg_bmp_size);
            TEXTBOX_DrawContext(&main_ctx);
            LCD_ShowActiveLayerOnly();
            PROTOCOL_Reset();
            FONT_Write(FONT_FRAN, LCD_WHITE, 0, 420, 9, AAVERSION_CECV); HELP_SetTopic(0); //2.3 : pas d'aide sur le menu principal
    MainBadge(); //2.4 : pastille « nouveau firmware »
            Voltage();
            DisplayVoltage();
            DateTime();
        }
    }
}
#define XXa 2

void SetColours(void){
 if(ColourSelection==1){// Daylight
        BackGrColor=LCD_WHITE;
        CurvColor=LCD_COLOR_DARKGREEN;// dark blue
        TextColor=LCD_BLACK;
        Color1=LCD_COLOR_DARKGREEN;//LCD_COLOR_DARKBLUE;
        Color2=LCD_COLOR_DARKGRAY;
        Color3=LCD_YELLOW;// -ham bands area at daylight
        Color4=LCD_MakeRGB(128,255,128);//Light green

    }
    else{// Inhouse
        BackGrColor=UI_BG; //2.0: theme A background
        CurvColor=UI_CURVE;    //2.3 (maquette)
        TextColor=LCD_WHITE;
        Color1=LCD_RGB(100, 181, 246);
        Color2=UI_TEXT2;
        Color3=UI_BAND;        // ham bands area
        Color4=LCD_MakeRGB(0, 64, 0);// very dark green
    }
    CFG_SetParam(CFG_PARAM_Daylight,ColourSelection);
    CFG_Flush();
}

static void Daylight(void){
    ColourSelection=1;
    SetColours();// includes "CFG_Flush"
    Colours_StatusLine();
}

static void Inhouse(void){
    ColourSelection=0;
    SetColours();
    Colours_StatusLine();
}
static void Fatlines(void){
    Colours_StatusLine();
    FatLines=true;
    CFG_SetParam(CFG_PARAM_Fatlines,1);
    CFG_Flush();
}


static void Thinlines(void){
    Colours_StatusLine();
    FatLines=false;
    CFG_SetParam(CFG_PARAM_Fatlines,0);
    CFG_Flush();
}

static void BeepOn(void){
    Colours_StatusLine();
    BeepOn1=1;
    CFG_SetParam(CFG_PARAM_BeepOn,1);
    CFG_Flush();
}

static void BeepOff(void){
    Colours_StatusLine();
    BeepOn1=0;
    CFG_SetParam(CFG_PARAM_BeepOn,0);
    CFG_Flush();
}

static void Exit1(void){
    rqExit1=true;
    InitVoltage();
}

static const TEXTBOX_t tb_col[] = {
    (TEXTBOX_t){ .x0 = XXa, .y0 = 72, .text = "Daylight", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(255, 152, 0), .cb = (void(*)(void))Daylight, .cbparam = 1, .next = (void*)&tb_col[1] },
    (TEXTBOX_t){ .x0 = XXa, .y0 = 122, .text = "Inhouse", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(33, 150, 243), .cb = (void(*)(void))Inhouse, .cbparam = 1, .next = (void*)&tb_col[2] },
    (TEXTBOX_t){ .x0 = XXa, .y0 = 172, .text = "Fat Lines", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(156, 39, 176), .cb = (void(*)(void))Fatlines, .cbparam = 1, .next = (void*)&tb_col[3] },
    (TEXTBOX_t){ .x0 = XXa, .y0 = 222, .text = "Thin Lines", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(103, 58, 183), .cb = (void(*)(void))Thinlines, .cbparam = 1, .next = (void*)&tb_col[4] },
    (TEXTBOX_t){ .x0 = XXa+240, .y0 = 122, .text = "Beep On", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(67, 160, 71), .cb = (void(*)(void))BeepOn, .cbparam = 1, .next = (void*)&tb_col[5] },
    (TEXTBOX_t){ .x0 = XXa+240, .y0 = 172, .text = "Beep Off", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = UI_BTN, .cb = (void(*)(void))BeepOff, .cbparam = 1, .next = (void*)&tb_col[6] },
    (TEXTBOX_t){ .x0 = 240, .y0 = 222, .text = "Back", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit1, .cbparam = 1,  },
};


//2.0: theme A header and a status line instead of the yellow labels
static void Colours_StatusLine(void){
    char s[80];
    LCD_FillRect(LCD_MakePoint(0, UI_HEADER_H + 2), LCD_MakePoint(479, UI_HEADER_H + 26), UI_BG);
    sprintf(s, "Now: %s colours,  %s lines,  beep %s", ColourSelection == 0 ? "inhouse" : "daylight",
            FatLines == true ? "fat" : "thin", BeepOn1 == 1 ? "on" : "off");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 30, 44, s);
}

static void Colours_Status(void){
    LCD_FillAll(UI_BG);
    UI_Header("Colours / Beep", LCD_RGB(156, 39, 176), 479);
    HELP_SetTopic("COLOURS"); //2.3 : touche « ? » à côté de Back
    Colours_StatusLine();
}

static void Colours(void){

    while(TOUCH_IsPressed());
    SetColours();
    rqExit1=false;
    TEXTBOX_CTX_t fctx;
    Colours_Status();


    TEXTBOX_InitContext(&fctx);
    TEXTBOX_Append(&fctx, (TEXTBOX_t*)tb_col); //Append the very first element of the list in the flash.
                                                      //It is enough since all the .next fields are filled at compile time.
    TEXTBOX_DrawContext(&fctx);


    for(;;)
    {
        Sleep(0); //for autosleep to work
        if (TEXTBOX_HitTest(&fctx))
        {
            Sleep(50);
            if (rqExit1)
            {
                rqExit1=false;
                while (TOUCH_IsPressed());
                return;
            }
            Sleep(50);
        }
        Sleep(0);
    }
}


#define COL3 380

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
    {   //2.3 : affichage de la tension coupé : rien (avant : « 0.00V 0 » en rouge)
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


void minus10(void){
    while(TOUCH_IsPressed());
    if(VoltCase==1)
    Volt_max_Display-=10;
    else Volt_min_Display-=10;
}
void minus100(void){
    while(TOUCH_IsPressed());
    if(VoltCase==1)
    Volt_max_Display-=100;
    else Volt_min_Display-=100;
}
void minus1000(void){
    while(TOUCH_IsPressed());
    if(VoltCase==1)
    Volt_max_Display-=1000;
    else Volt_min_Display-=1000;
}

void plus10(void){
    while(TOUCH_IsPressed());
    if(VoltCase==1)
        Volt_max_Display+=10;
    else Volt_min_Display+=10;
}
void plus100(void){
    while(TOUCH_IsPressed());
    if(VoltCase==1)
        Volt_max_Display+=100;
    else Volt_min_Display+=100;
}
void plus1000(void){
    while(TOUCH_IsPressed());
    if(VoltCase==1)
        Volt_max_Display+=1000;
    else Volt_min_Display+=1000;
}

void VoltCase1(void){
    while(TOUCH_IsPressed());
    VoltCase=1;
    //2.3 (maquette) : contour arrondi clair sur le choix actif (était un cadre rouge / jaune)
    LCD_RoundRect(LCD_MakePoint(COL1,160),LCD_MakePoint(COL1+200,160+34),6,UI_TEXT1);
    LCD_RoundRect(LCD_MakePoint(COL2,160),LCD_MakePoint(COL2+200,160+34),6,UI_BG);
}
void VoltCase2(void){
    while(TOUCH_IsPressed());
    VoltCase=2;
    LCD_RoundRect(LCD_MakePoint(COL1,160),LCD_MakePoint(COL1+200,160+34),6,UI_BG);
    LCD_RoundRect(LCD_MakePoint(COL2,160),LCD_MakePoint(COL2+200,160+34),6,UI_TEXT1);
}

static int rqExit3;

static void Exit3(void){
    rqExit3=1; //2.3 : InitVoltage() relisait la config ici, avant l'enregistrement : MaxV / MinV modifiés étaient perdus
}

void ShowVoltage(void){
char str1[30];

    sprintf(str1,"MaxV: %.3f ", (float)Volt_max_Display/1000.f);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 120, 10, str1);

    sprintf(str1,"MinV: %.3f ", (float)Volt_min_Display/1000.f);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 120, 45, str1);//60
    sprintf(str1,"MaxFact: %d ", Volt_max_Factor);
    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 120, 80, str1);

    //2.3 (maquette) : contour clair quand l'affichage est coupé, rien sinon (était rouge / jaune)
    LCD_RoundRect(LCD_MakePoint(COL2,210),LCD_MakePoint(COL2+240,210+34),6,Volt_max_Display==0 ? UI_TEXT1 : UI_BG);
}

void VoltOff(void){
    while(TOUCH_IsPressed());
    CFG_SetParam(CFG_PARAM_Volt_max_Display,0);
    Volt_max_Display=0;
    ShowVoltage();
    Sleep(2000);
    rqExit3=1;
}

void SetMax(void){
    while(TOUCH_IsPressed());
    Volt_max_Factor=(int)((float)Batt*1000.f/Volt_max_Display);
    CFG_SetParam(CFG_PARAM_Volt_max_Factor, Volt_max_Factor);
    ShowVoltage();
    LCD_RoundRect(LCD_MakePoint(110,110),LCD_MakePoint(330,144),6,UI_TEXT1); //2.3 (maquette)
    Sleep(2000);
    rqExit3=1;
}

static const TEXTBOX_t volt_menu[] = {
    (TEXTBOX_t){.x0 = COL1, .y0 = 10, .text =  " -0.01 ", .font = FONT_FRANBIG,.width = 90, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = minus10 , .cbparam = 1, .next = (void*)&volt_menu[1] },
    (TEXTBOX_t){.x0 = COL3, .y0 = 10, .text =  " +0.01 ", .font = FONT_FRANBIG,.width = 90, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = plus10 , .cbparam = 1, .next = (void*)&volt_menu[2] },
    (TEXTBOX_t){.x0 = COL1, .y0 = 60, .text =  " -0.1 ", .font = FONT_FRANBIG,.width = 90, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = minus100 , .cbparam = 1, .next = (void*)&volt_menu[3] },
    (TEXTBOX_t){.x0 = COL3, .y0 = 60, .text =  " +0.1 ", .font = FONT_FRANBIG,.width = 90, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = plus100 , .cbparam = 1, .next = (void*)&volt_menu[4] },
    (TEXTBOX_t){.x0 = COL1, .y0 = 110, .text =  " -1.0 ", .font = FONT_FRANBIG,.width = 90, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = minus1000 , .cbparam = 1, .next = (void*)&volt_menu[5] },
    (TEXTBOX_t){.x0 = COL3, .y0 = 110, .text =  " +1.0 ", .font = FONT_FRANBIG,.width = 90, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = plus1000 , .cbparam = 1, .next = (void*)&volt_menu[6] },
    (TEXTBOX_t){.x0 = 110, .y0 = 110, .text =    "Set Max Value", .font = FONT_FRANBIG,.width = 220, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = SetMax , .cbparam = 1, .next = (void*)&volt_menu[7] },
    (TEXTBOX_t){.x0 = COL1, .y0 = 160, .text =    " Volt Max Displ  ", .font = FONT_FRANBIG,.width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = VoltCase1 , .cbparam = 1, .next = (void*)&volt_menu[8] },
    (TEXTBOX_t){.x0 = COL2, .y0 = 160, .text =  " Volt Min Displ ", .font = FONT_FRANBIG,.width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = VoltCase2 , .cbparam = 1, .next = (void*)&volt_menu[9] },
    (TEXTBOX_t){ .x0 = COL2, .y0 = 210, .text = "Voltage Display Off", .font = FONT_FRANBIG, .width = 240, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = VoltOff , .cbparam = 1,.next = (void*)&volt_menu[10]},
    (TEXTBOX_t){ .x0 = COL1, .y0 = 210, .text = "Home", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit3, .cbparam = 1,},
};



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
    UI_HeaderH("Accu Settings", UI_C_SETTINGS, 479, 30);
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
    HELP_SetTopic("ACCU"); //2.3 : touche « ? » à côté de Back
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
    HELP_SetTopic(0); //Back / Save : retour à l'écran Settings (un cran)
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
    HELP_SetTopic("DATETIME"); //2.3 : touche « ? » à côté de Back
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

static const TEXTBOX_t tb_menu1[] = {
    //2.4 : Colours/Beep retiré (Beep et épaisseur des courbes dans Configuration, page 4)
    (TEXTBOX_t){.x0 = 30, .y0 = 42, .text =  " Configuration ", .font = FONT_FRANBIG,.width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(33, 150, 243), .cb = CFG_ParamWnd , .cbparam = 1, .next = (void*)&tb_menu1[1] },
    (TEXTBOX_t){.x0 = 30, .y0 = 80, .text =    " Calibration  ", .font = FONT_FRANBIG,.width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(0, 150, 136), .cb = MenuCalibration , .cbparam = 1, .next = (void*)&tb_menu1[2] },
    (TEXTBOX_t){.x0 = 30, .y0 = 118, .text =  " DSP ", .font = FONT_FRANBIG,.width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(103, 58, 183), .cb = FFTWND_Proc , .cbparam = 1, .next = (void*)&tb_menu1[3] },
    (TEXTBOX_t){ .x0 = 250, .y0 = 42, .text = " Accu Settings ", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(139, 195, 74) /*2.3 maquette : vert clair, le vert franc reste plein (était 76,175,80)*/, .cb = MenuAccu , .cbparam = 1,.next = (void*)&tb_menu1[4]},
    (TEXTBOX_t){ .x0 = 250, .y0 = 80, .text = " Date/Time ", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(255, 152, 0), .cb = MenuRTC , .cbparam = 1,.next = (void*)&tb_menu1[5]},

    (TEXTBOX_t){ .x0 = 250, .y0 = 118, .text = "Snapshots", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(63, 81, 181), .cb = Reload_Proc, .cbparam = 1,.next = (void*)&tb_menu1[6]},

    (TEXTBOX_t){ .x0 = 250, .y0 = 156, .text = "USB Transfer", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(0, 172, 193), .cb = USBD_Proc , .cbparam = 1,.next = (void*)&tb_menu1[7]},

    (TEXTBOX_t){ .x0 = 30, .y0 = 234, .text = "Home", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit, .cbparam = 1,.next = (void*)&tb_menu1[8]},
    //2.3 : aide générale (sommaire, choix de la langue)
    (TEXTBOX_t){ .x0 = 250, .y0 = 194, .text = "Help", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = UI_ACCENT, .cb = HelpIndex, .cbparam = 0, .next = (void*)&tb_menu1[9]},
    //2.4 : mises à jour depuis GitHub
    (TEXTBOX_t){ .x0 = 30, .y0 = 156, .text = "Update", .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(0, 137, 123), .cb = MenuUpdate, .cbparam = 0,},
};

static void MenuSettings_Draw(void){
    LCD_FillAll(UI_BG);
    UI_Header("Settings", UI_C_SETTINGS, 479);
    HELP_SetTopic(0); //2.3 : pas d'aide sur l'écran Settings
    TEXTBOX_DrawContext(&menu1_ctx);
}

static void MenuSettings(void){
    while(TOUCH_IsPressed());
    rqExit1=false;
    //Initialize textbox context
    TEXTBOX_InitContext(&menu1_ctx);
//HW calibration menu
    TEXTBOX_Append(&menu1_ctx, (TEXTBOX_t*)tb_menu1);
    MenuSettings_Draw();
    InitVoltage();
 for(;;)
    {
        Voltage();
        Sleep(0); //for autosleep to work
        if (TEXTBOX_HitTest(&menu1_ctx))
        {
            Sleep(0);
            if (rqExitR)
            {
                rqExitR=false;
                return;
            }
            MenuSettings_Draw();
            Sleep(50);
        }
        Sleep(0);
    }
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

//2.3 (maquette) : vrais boutons (étaient des rectangles jaune / gris sans bord)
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
    HELP_SetTopic("OSCTEST"); //2.3 : touche « ? » à côté de Cancel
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



static const TEXTBOX_t tb_menu2[] = {
    (TEXTBOX_t){.x0 = COL1, .y0 = 44, .text =  "OSL Calibration (with the kit)", .font = FONT_FRANBIG,.width = 440, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(0, 150, 136), .cb = OSL_CalWnd , .cbparam = 1, .next = (void*)&tb_menu2[1] },
    (TEXTBOX_t){.x0 = COL1, .y0 = 88, .text =    "HW Calibration (first run only!)", .font = FONT_FRANBIG,.width = 440, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(255, 87, 34), .cb = OSL_CalErrCorr , .cbparam = 1, .next = (void*)&tb_menu2[2] },
    (TEXTBOX_t){.x0 = COL1, .y0 = 132, .text =   "|S21| Gain Calibration for VNA", .font = FONT_FRANBIG,.width = 440, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(255, 152, 0), .cb = OSL_CalTXCorr , .cbparam = 1, .next = (void*)&tb_menu2[3] },
    (TEXTBOX_t){.x0 = COL1, .y0 = 176, .text =  "Oscillator Test (Fmax)", .font = FONT_FRANBIG,.width = 440, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(63, 81, 181), .cb = OsciTest , .cbparam = 1, .next = (void*)&tb_menu2[4] },
    (TEXTBOX_t){ .x0 = COL1, .y0 = 226, .text = "Back" /*2.3 : revient à Settings*/, .font = FONT_FRANBIG, .width = 200, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))Exit, .cbparam = 1,},
};

static void MenuCalibration(void){
    while(TOUCH_IsPressed());
    rqExit1=false;
    LCD_FillAll(UI_BG);
    UI_Header("Calibration", LCD_RGB(0, 150, 136), 479);
    HELP_SetTopic("CALIB"); //2.3 : touche « ? » à côté de Back
    //Initialize textbox context
    TEXTBOX_InitContext(&menu2_ctx);
//HW calibration menu
    TEXTBOX_Append(&menu2_ctx, (TEXTBOX_t*)tb_menu2);
    TEXTBOX_DrawContext(&menu2_ctx);
    InitVoltage();
 for(;;)
    {
        Sleep(0); //for autosleep to work
        if (TEXTBOX_HitTest(&menu2_ctx))
        {
            Voltage();
            Sleep(0);
            LCD_FillAll(UI_BG);
            UI_Header("Calibration", LCD_RGB(0, 150, 136), 479);
            HELP_SetTopic("CALIB"); //2.3 : touche « ? » à côté de Back
            TEXTBOX_DrawContext(&menu2_ctx);
            if (rqExitR)
            {
                rqExitR=false;
                return;
            }
            Sleep(50);
        }
        Sleep(0);
    }
}
