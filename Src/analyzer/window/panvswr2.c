/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <math.h>
#include <complex.h>
#include <string.h>

#include "LCD.h"
#include "help.h" //2.3
#include "main.h"

#include "touch.h"
#include "font.h"
#include "config.h"
#include "ff.h"
#include "crash.h"
#include "dsp.h"
#include "gen.h"
#include "oslfile.h"
#include "stm32746g_discovery_lcd.h"
#include "screenshot.h"
#include "panvswr2.h"
#include "uitheme.h"
#include "panfreq.h"
#include "smith.h"
#include "textbox.h"
#include "generator.h"
#include "FreqCounter.h"
#include "bitmaps/bitmaps.h"

#define X0 51
#define Y0 18
#define WWIDTH  400
#define WHEIGHT 188 //2.3 : était 200, 12 px rendus à la barre du bas (boutons de 34 px)
#define WY(offset) ((WHEIGHT + Y0) - (offset))
//#define WGRIDCOLOR LCD_RGB(80,80,80)
#define WGRIDCOLOR UI_GRID //2.3 (maquette) : grille fine
#define RED1 LCD_RGB(245,0,0)
#define RED2 LCD_RGB(235,0,0)


#define WGRIDCOLORBR LCD_RGB(160,160,96)
#define SMITH_CIRCLE_BG LCD_BLACK
#define SMITH_LINE_FG LCD_GREEN

#define BUTTON_BACKCOLOR LCD_RGB(87, 87, 87)


#define RX_FILE_HEADER_LEN 100

//#define MAX(a,b) (((a)>(b))?(a):(b))
//#define MIN(a,b) (((a)<(b))?(a):(b))

// Please read the article why smoothing looks beautiful but actually
// decreases precision, and averaging increases precision though looks ugly:
// http://www.microwaves101.com/encyclopedias/smoothing-is-cheating
// This analyzer draws both smoothed (bright) and averaged (dark) measurement
// results, you see them both.
#define SMOOTHWINDOW 3 //Must be odd!
#define SMOOTHOFS (SMOOTHWINDOW/2)
#define SMOOTHWINDOW_HI 7 //Must be odd!
#define SMOOTHOFS_HI (SMOOTHWINDOW_HI/2)
#define SM_INTENSITY 64
extern uint8_t rqDel;
extern void ShowF(void);
extern void TRACK_Beep(int duration);
void  DrawFootText(void);

typedef enum
{
    GRAPH_VSWR, GRAPH_VSWR_Z, GRAPH_VSWR_RX, GRAPH_RX, GRAPH_SMITH, GRAPH_S11
} GRAPHTYPE;

/*typedef struct
{
    uint32_t flo;
    uint32_t fhi;
} HAM_BANDS;
*/
static const HAM_BANDS hamBands[] =
{
    {1800ul,  2000ul},
    {3500ul,  3800ul},
    {7000ul,  7200ul},
    {10100ul, 10150ul},
    {14000ul, 14350ul},
    {18068ul, 18168ul},
    {21000ul, 21450ul},
    {24890ul, 24990ul},
    {28000ul, 29700ul},
    {50000ul, 52000ul},
    {144000ul, 146000ul},
    {222000ul, 225000ul},
    {430000ul, 440000ul},
};

static const uint32_t hamBandsNum = sizeof(hamBands) / sizeof(*hamBands);
static const uint32_t cx0 = 240; //Smith chart center
static const uint32_t cy0 = 113; //Smith chart center (2.3 : était 120)
static const int32_t smithradius = 94; //2.3 : était 100
static const char *modstr = " Sweep "; //2.3 (maquette) : était "EU1KY AA v." AAVERSION

static uint32_t modstrw = 0;
// ** WK ** / DL8MBY:

const char* BSSTR[] = {"2 kHz","4 kHz","10 kHz","20 kHz","40 kHz","100 kHz",\
"200 kHz", "400 kHz", "1000 kHz", "2 MHz", "4 MHz", "10 MHz", "20 MHz",\
 "30 MHz", "40 MHz", "100 MHz", "200 MHz", "250 Mhz", "300 MHz",\
"350 MHz", "400 MHz", "450 MHz", "500 MHz", "700 MHz", "1.0 Ghz"};
const char* BSSTR_HALF[] = {"1 kHz","2 kHz","5 kHz","10 kHz","20 kHz",\
"50 kHz","100 kHz", "200 kHz", "500 kHz", "1 MHz", "2 MHz", "5 MHz",\
 "10 MHz", "15 MHz", "20 MHz", "50 MHz", "100 MHz", "125 MHz", "150 MHz",\
 "175 MHz", "200 MHz", "225 MHz", "250 MHz", "350 MHz", "500 MHz"};
const uint32_t BSVALUES[] = {2,4,10,20,40,100,200, 400, 1000, 2000,\
4000, 10000, 20000, 30000, 40000, 100000, 200000, 250000, 300000,\
350000, 400000, 450000, 500000, 700000, 1000000};

/*const char* BSSTR[] = {
    "2 kHz","4 kHz","10 kHz","20 kHz","40 kHz","100 kHz","200 kHz", "400 kHz", "1000 kHz", "2 MHz", "4 MHz", "10 MHz", "20 MHz", "30 MHz", "40 MHz", "100 MHz"};
const char* BSSTR_HALF[] = {"1 kHz","2 kHz","5 kHz","10 kHz","20 kHz","50 kHz","100 kHz", "200 kHz", "500 kHz", "1 MHz", "2 MHz", "5 MHz", "10 MHz", "15 MHz", "20 MHz", "50 MHz"};
const uint32_t BSVALUES[] = {2,4,10,20,40,100,200, 400, 1000, 2000, 4000, 10000, 20000, 30000, 40000, 100000};
*/

extern uint8_t NotSleepMode;
static char autoMeasureSpeed = 0;
static uint32_t f1 = 14000000; //Scan range start frequency, in Hz
static BANDSPAN span = BS400;
static float fcur;// frequency at cursor position in kHz
static char buf[64];
static LCDPoint pt;
static float complex values[WWIDTH+1];
//2.4.5 : courbe de référence (bouton Ref), figée en gris pour comparer avant et après un réglage
static float complex refValues[WWIDTH+1];
static int refValid = 0;
static uint32_t refF1, refCenter;
static BANDSPAN refSpan;
#define REF_COLOR LCD_RGB(125, 130, 140)

//modified by KD8CEC for reduce memory usage rate
/*
static float complex SavedValues1[WWIDTH+1];
static float complex SavedValues2[WWIDTH+1];
static float complex SavedValues3[WWIDTH+1];
*/
uint32_t RXPHeader[5][5] = {};

static float complex *SavedValues1;
static float complex *SavedValues2;
static float complex *SavedValues3;

static int isStored;

static int isMeasured = 0;
static uint32_t cursorPos = WWIDTH / 2;
static GRAPHTYPE grType = GRAPH_VSWR;
static uint32_t isSaved = 0;
static uint32_t cursorChangeCount = 0;
static uint32_t autofast = 0;
static int loglog=0;// scale for SWR
extern volatile uint32_t autosleep_timer;

static void DrawRX();
static void DrawSmith();
static float complex SmoothRX(int idx, int useHighSmooth);
static TEXTBOX_t SWR_ctx;
static TEXTBOX_CTX_t SWR1;

void SWR_Exit(void);
static void SWR_2(void);
void SWR_Mute(void);
static void SWR_3(void);
void SWR_SetFrequency(void);
void SWR_SetFrequencyMuted(void);

void QuMeasure(void);
void QuCalibrate(void);
void DrawX_Scale(float maxRXi, float minRXi);
int sFreq, sCalib;

#define M_BGCOLOR LCD_RGB(0,0,64)    //Menu item background color
#define M_FGCOLOR LCD_RGB(255,255,0) //Menu item foreground color

//ianlee
static int redrawRequired;
static int Switch;
static int isM1Loaded, isM2Loaded, isM3Loaded;

static uint32_t Saving;
static int32_t FreqkHz;
static int32_t k;

#define MEMMODE_LOAD  0
#define MEMMODE_STORE 1
uint8_t memMode = 0;   //0 :Load Mode, 1 :Store Mode    //Memory Status

uint32_t last_TuneFreq = 0;


static const TEXTBOX_t tb_menuQuartz[] = {
    (TEXTBOX_t){.x0 = 10, .y0 = 180, .text =    "Set Frequency", .font = FONT_FRANBIG,.width = 180, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(33, 150, 243), .cb = SWR_SetFrequency , .cbparam = 1, .next = (void*)&tb_menuQuartz[1] },
    (TEXTBOX_t){.x0 = 200, .y0 = 180, .text =   "Calibrate OPEN", .font = FONT_FRANBIG,.width = 220, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(255, 152, 0), .cb = QuCalibrate , .cbparam = 1, .next = (void*)&tb_menuQuartz[2] },
    (TEXTBOX_t){.x0 = 80, .y0 = 230, .text =  "Start", .font = FONT_FRANBIG,.width = 100, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_GREEN, .cb = QuMeasure , .cbparam = 1, .next = (void*)&tb_menuQuartz[3] },
    (TEXTBOX_t){ .x0 = 0, .y0 = 230, .text = "Home", .font = FONT_FRANBIG, .width = 70, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))SWR_Exit, .cbparam = 1,},
};

static const TEXTBOX_t tb_menuQuartz2[] = {

    (TEXTBOX_t){.x0 = 270, .y0 = 230, .text =  "Start", .font = FONT_FRANBIG,.width = 100, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_GREEN, .cb = QuMeasure , .cbparam = 1, .next = (void*)&tb_menuQuartz2[1] },
    (TEXTBOX_t){.x0 = 80, .y0 = 230, .text =    "Set Frequency", .font = FONT_FRANBIG,.width = 180, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RGB(33, 150, 243), .cb = SWR_SetFrequency , .cbparam = 1, .next = (void*)&tb_menuQuartz2[2] },
    (TEXTBOX_t){ .x0 = 0, .y0 = 230, .text = "Home", .font = FONT_FRANBIG, .width = 70, .height = 34, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))SWR_Exit, .cbparam = 1,},
};


static const TEXTBOX_t tb_menuSWR[] = {
    (TEXTBOX_t){.x0 = 70, .y0 = 237, .text =    "", .font = FONT_FRANBIG,.width = 100, .height = 35, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = SWR_SetFrequencyMuted , .cbparam = 1, .next = (void*)&tb_menuSWR[1] },
   (TEXTBOX_t){.x0 = 280, .y0 = 237, .text =  "", .font = FONT_FRANBIG,.width = 100, .height = 35, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = SWR_2 , .cbparam = 1, .next = (void*)&tb_menuSWR[2] },
    (TEXTBOX_t){.x0 = 380, .y0 = 237, .text =  "", .font = FONT_FRANBIG,.width = 100, .height = 35, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = SWR_3 , .cbparam = 1, .next = (void*)&tb_menuSWR[3] },
    (TEXTBOX_t){.x0 = 190, .y0 = 237, .text =  "", .font = FONT_FRANBIG,.width = 100, .height = 35, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = SWR_Mute , .cbparam = 1, .next = (void*)&tb_menuSWR[4] },
    (TEXTBOX_t){ .x0 = 0, .y0 = 237, .text = "", .font = FONT_FRANBIG, .width = 80, .height = 35, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))SWR_Exit, .cbparam = 1,},
};

static uint32_t multi_fr[5]  = {1850,21200,27800,3670,7150};//Multi SWR frequencies in kHz
static uint32_t multi_bw[5]  = {200,1000,200,400,100};//Multi SWR bandwidth in kHz
static BANDSPAN multi_bwNo[5]  = {6,8,6,5,4};//Multi SWR bandwidth number
static int beep;

void Beep(int duration){
    if (BeepOn1==0) return;
    if(beep==0){
        beep=1;
        AUDIO1=1;
        UB_TIMER2_Init_FRQ(880);
        UB_TIMER2_Start();
        Sleep(100);
        AUDIO1=0;
       // UB_TIMER2_Stop();
    }
    if(duration==1) beep=0;
}

unsigned long GetUpper(int i){
if((i>=0)&&(i<=12))
    return 1000*hamBands[i].fhi;
return 0;
}
unsigned long GetLower(int i){
if((i>=0)&&(i<=12))
    return 1000*hamBands[i].flo;
return 0;
}

int GetBandNr(unsigned long freq){
int i, found=0;
    for(i=0;i<=12;i++){
        if(GetLower(i)>=freq){
            found=1;
            i--;
            break;
        }
    }
    if(found==1){
        if(GetUpper(i)>=freq)
            return i;
    }
    if((GetLower(12)<=freq)&&(GetUpper(12)>=freq)) return 12;
    return -1;// not in a Ham band
}


static int swroffset(float swr)
{
    int offs = (int)roundf(150. * WHEIGHT / 200. * log10f(swr)); //2.3 : échelle suivant la hauteur du graphique
    if (offs >= WHEIGHT)
        offs = WHEIGHT - 1;
    else if (offs < 0)
        offs = 0;
    return offs;
}

static int Z_offset(float Z)
{
    int offs = (int)roundf(50. * WHEIGHT / 200. * log10f(Z+1));
    if (offs >= WHEIGHT)
        offs = WHEIGHT - 1;
    else if (offs < 0)
        offs = 0;
    return offs;
}


static float S11Calc(float swr)
{
    float offs = 20 * log10f((swr-1)/(swr+1));
    return offs;
}

static int IsFinHamBands(uint32_t f_kHz)
{
    uint32_t i;
    for (i = 0; i < hamBandsNum; i++)
    {
        if ((f_kHz >= hamBands[i].flo) && (f_kHz <= hamBands[i].fhi))
            return 1;
    }
    return 0;
}

static void DrawCursor()
{
    int8_t i;
    LCDPoint p;
    if (!isMeasured)
        return;

    if (grType == GRAPH_SMITH)
    {
        float complex rx = values[cursorPos]; //SmoothRX(cursorPos, f1 > (CFG_GetParam(CFG_PARAM_BAND_FMAX) / 1000) ? 1 : 0);
        float complex g = OSL_GFromZ(rx, (float)CFG_GetParam(CFG_PARAM_R0));
        uint32_t x = (uint32_t)roundf(cx0 + crealf(g) * smithradius);
        uint32_t y = (uint32_t)roundf(cy0 - cimagf(g) * smithradius);
        p = LCD_MakePoint(x, y);
        for(i=-4;i<4;i++){
           p.x+=i;
           LCD_InvertPixel(p);
           p.x-=i;
        }
        for(i=-4;i<4;i++){
           p.y+=i;
           LCD_InvertPixel(p);
           p.y-=i;
        }
    }
    else
    {
        //Draw cursor line as inverted image
        p = LCD_MakePoint(X0 + cursorPos, Y0);
        while (p.y < Y0 + WHEIGHT){
            if((p.y % 20)<10)
                LCD_InvertPixel(p);
            p.y++;
        }

        LCD_FillRect((LCDPoint){X0 + cursorPos-3,Y0+WHEIGHT+1},(LCDPoint){X0 + cursorPos+3,Y0+WHEIGHT+3},BackGrColor);
        LCD_FillRect((LCDPoint){X0 + cursorPos-2,Y0+WHEIGHT+1},(LCDPoint){X0 + cursorPos+2,Y0+WHEIGHT+3},TextColor);
    }
    Sleep(5);

}

static void DrawCursorText()
{
    float complex rx = values[cursorPos]; //SmoothRX(cursorPos, f1 > (CFG_GetParam(CFG_PARAM_BAND_FMAX) / 1000) ? 1 : 0);
    float ga = cabsf(OSL_GFromZ(rx, (float)CFG_GetParam(CFG_PARAM_R0))); //G magnitude

    uint32_t fstart;
    if (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0)
        fstart = f1;
    else
        fstart = f1 - 500*BSVALUES[span];

    fcur = ((float)(fstart/1000. + (float)cursorPos * BSVALUES[span] / WWIDTH));///1000.;
    if (fcur * 1000.f > (float)(CFG_GetParam(CFG_PARAM_BAND_FMAX) + 1))
        fcur = 0.f;

    float Q = 0.f;
    if ((crealf(rx) > 0.1f) && (fabs(cimagf(rx)) > crealf(rx)))
        Q = fabs(cimagf(rx) / crealf(rx));
    if (Q > 2000.f)
        Q = 2000.f;
    LCD_FillRect(LCD_MakePoint(150, Y0 + WHEIGHT + 16),LCD_MakePoint(409 , Y0 + WHEIGHT + 30),BackGrColor);
    FONT_Print(FONT_FRAN, TextColor, BackGrColor, 60, Y0 + WHEIGHT + 16, "F: %.4f MHz  Z: %.1f%+.1fj   SWR: %.1f   MCL: %.2f dB   Q: %.1f       ",
               fcur / 1000.f, // 2.1 : en MHz (avant : kHz sans unitÃ©)
               crealf(rx),
               cimagf(rx),
               DSP_CalcVSWR(rx),
               (ga > 0.01f) ? (-10. * log10f(ga)) : 99.f, // Matched cable loss
               Q
              );
}

static void DrawCursorTextWithS11()
{
    float complex rx = values[cursorPos]; //SmoothRX(cursorPos, f1 > (CFG_GetParam(CFG_PARAM_BAND_FMAX) / 1000) ? 1 : 0);
   // float ga = cabsf(OSL_GFromZ(rx, (float)CFG_GetParam(CFG_PARAM_R0))); //G magnitude

    uint32_t fstart;
    if (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0)
        fstart = f1;
    else
        fstart = f1 - 500*BSVALUES[span];// / 2;

    fcur = ((float)(fstart/1000. + (float)cursorPos * BSVALUES[span] / WWIDTH));///1000.;
    if (fcur * 1000.f > (float)(CFG_GetParam(CFG_PARAM_BAND_FMAX) + 1))
        fcur = 0.f;
    LCD_FillRect(LCD_MakePoint(150, Y0 + WHEIGHT + 16),LCD_MakePoint(409 , Y0 + WHEIGHT + 30),BackGrColor);
    FONT_Print(FONT_FRAN, TextColor, BackGrColor, 60, Y0 + WHEIGHT + 16, "F: %.4f MHz  Z: %.1f%+.1fj   SWR: %.1f   S11: %.2f dB          ",
               fcur / 1000.f, // 2.1 : en MHz (avant : kHz sans unitÃ©)
               crealf(rx),
               cimagf(rx),
               DSP_CalcVSWR(rx),
               S11Calc(DSP_CalcVSWR(rx))
              );

}

static void DrawSavedText(void)
{
    static const char* txt = "  Snapshot saved  ";
    FONT_Write(FONT_FRAN, LCD_WHITE, LCD_RGB(0, 60, 0), 165, 100, txt);
    //2.4.5 : the buttons come back at once; the message stays on the graph until the next redraw
    //(before: 2 s during which Home and the other buttons did not answer)
    autosleep_timer = CFG_GetParam(CFG_PARAM_LOWPWR_TIME); //the save took a while: no sleep right after
    SCREENSHOT_ClearStamp(); //2.4.5
    DrawFootText();
    //DrawAutoText();
}

//2.4.2 : curseur sur le ROS minimum après chaque balayage (réglage « Cursor on min. SWR »),
// Auto Cursor : minimum des mesures brutes.
//Un déplacement à la main (< >) garde le curseur pendant le mode Auto ; Scan ou une mémoire le replace.
static int manualCursor = 0;

static uint32_t MinSwrIndex(void)
{
    uint32_t best = 0;
    float bestSwr = 1e30f;
    // Comme le curseur et la valeur du minimum, utiliser les mesures brutes.
    for (uint32_t i = 0; i <= WWIDTH; i++)
    {
        float s = DSP_CalcVSWR(values[i]);
        if (!isnan(s) && s < bestSwr)
        {
            bestSwr = s;
            best = i;
        }
    }
    return best;
}

static void AutoCursor(int newSweep)
{
    if (!isMeasured || !CFG_GetParam(CFG_PARAM_AUTO_CURSOR))
        return;
    if (newSweep)
        manualCursor = 0;
    if (!manualCursor)
        cursorPos = MinSwrIndex();
}

static void DecrCursor()
{
    if (!isMeasured)
        return;
    manualCursor = 1;
    if (cursorPos == 0)
        return;
    LCD_BeginFrame();
    DrawCursor();
    cursorPos--;
    DrawCursor();
    if ((grType == GRAPH_S11) && (CFG_GetParam(CFG_PARAM_S11_SHOW) == 1))
    {
        DrawCursorTextWithS11();
    }

    else
    {
        DrawCursorText();
    }
    TEXTBOX_DrawContext(&SWR1);
    LCD_EndFrame();
    if (cursorChangeCount++ < 10)
        Sleep(100); //Slow down at first steps
    Sleep(5);
}

static void IncrCursor()
{
    if (!isMeasured)
        return;
    manualCursor = 1;
    if (cursorPos == WWIDTH)
        return;

    LCD_BeginFrame();
    DrawCursor();
    cursorPos++;
    DrawCursor();
    if ((grType == GRAPH_S11) && (CFG_GetParam(CFG_PARAM_S11_SHOW) == 1))
    {
        DrawCursorTextWithS11();
    }
    else
    {
        DrawCursorText();
    }
    TEXTBOX_DrawContext(&SWR1);
    LCD_EndFrame();
    if (cursorChangeCount++ < 10)
        Sleep(100); //Slow down at first steps

    Sleep(5);
}

static void DrawGrid(GRAPHTYPE grType)  //
{
    int i;
    LCD_FillAll(BackGrColor);

    FONT_Write(FONT_FRAN, LCD_WHITE, UI_C_SWEEP, X0+1, 0, modstr);
    //FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 2, 110, "<");
    //FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 460, 110, ">");
    uint32_t fstart;
    uint32_t pos = modstrw + 8+ X0;//WK
    if (grType == GRAPH_RX)// R/X
    {
        //  Print colored R/X
        FONT_Write(FONT_FRAN, CurvColor, BackGrColor, pos, 0, " R");
        pos += FONT_GetStrPixelWidth(FONT_FRAN, " R") + 1;
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, pos, 0, "/");
        pos += FONT_GetStrPixelWidth(FONT_FRAN, "/") + 1;
        FONT_Write(FONT_FRAN, LCD_BLACK, LCD_RED, pos, 0, "X");
        pos += FONT_GetStrPixelWidth(FONT_FRAN, "X") + 1;
    }

    if (grType == GRAPH_S11)
    {
        //  Print colored S11
        FONT_Write(FONT_FRAN, CurvColor, BackGrColor, pos, 0, " S11");
        pos += FONT_GetStrPixelWidth(FONT_FRAN, "S11") + 6;
    }

    if (0 == CFG_GetParam(CFG_PARAM_PAN_CENTER_F))  {
        fstart = f1;

        if (grType == GRAPH_VSWR)
            sprintf(buf, "VSWR graph: %.3f MHz + %s   (Z0 = %d)", (float)f1/1000000, BSSTR[span], CFG_GetParam(CFG_PARAM_R0));
        else if (grType == 3)
            sprintf(buf, " VSWR/|X| graph: %.3f MHz +%s (Z0 = %d)", (float)f1/1000000, BSSTR[span], CFG_GetParam(CFG_PARAM_R0));
        else
            sprintf(buf, " graph: %.3f MHz +%s", (float)f1/1000000, BSSTR[span]);
    }

    else     {
        fstart = f1 - 500*BSVALUES[span];

        if (grType == GRAPH_VSWR)
            sprintf(buf, " VSWR graph: %.3f MHz +/- %s (Z0 = %d)", (float)f1/1000000, BSSTR_HALF[span], CFG_GetParam(CFG_PARAM_R0));
        else if (grType == 3)
            sprintf(buf, " VSWR/|X| graph: %.3f MHz +/- %s (Z0 = %d)", (float)f1/1000000, BSSTR_HALF[span], CFG_GetParam(CFG_PARAM_R0));
        else
            sprintf(buf, " graph: %.3f MHz +/- %s", (float)f1/1000000, BSSTR_HALF[span]);
    }

    FONT_Write(FONT_FRAN, TextColor, BackGrColor, pos, 0, buf);//LCD_BLUE

    //Mark ham bands with colored background
    for (i = 0; i <= WWIDTH; i++)
    {
        uint32_t f = fstart/1000 + (i * BSVALUES[span]) / WWIDTH;
        if (IsFinHamBands(f))
        {
            LCD_VLine(LCD_MakePoint(X0 + i, Y0), WHEIGHT, Color3);// (0, 0, 64) darkblue << >> yellow
        }
    }

    //Draw F grid and labels
    int lmod = 5;
    int linediv = 10; //Draw vertical line every linediv pixels

    for (i = 0; i <= WWIDTH/linediv; i++)
    {
        int x = X0 + i * linediv;
        if ((i % lmod) == 0 || i == WWIDTH/linediv)
        {
            char fr[10];
            float flabel = ((float)(fstart/1000. + i * BSVALUES[span] / (WWIDTH/linediv)))/1000.f;
            if (flabel * 1000000.f > (float)(CFG_GetParam(CFG_PARAM_BAND_FMAX)+1))
                continue;
            if(flabel>999.99)
                sprintf(fr, "%.1f", ((float)(fstart/1000. + i * BSVALUES[span] / (WWIDTH/linediv)))/1000.f);
            else if(flabel>99.99)
                sprintf(fr, "%.2f", ((float)(fstart/1000. + i * BSVALUES[span] / (WWIDTH/linediv)))/1000.f);
            else
                sprintf(fr, "%.3f", ((float)(fstart/1000. + i * BSVALUES[span] / (WWIDTH/linediv)))/1000.f);// WK
            int w = FONT_GetStrPixelWidth(FONT_SDIGITS, fr);
           // FONT_Write(FONT_SDIGITS, LCD_WHITE, LCD_BLACK, x - w / 2, Y0 + WHEIGHT + 5, f);// WK
            FONT_Write(FONT_FRAN, TextColor, BackGrColor, x -8 - w / 2, Y0 + WHEIGHT +3, fr);
            LCD_VLine(LCD_MakePoint(x, Y0), WHEIGHT, WGRIDCOLOR);
            LCD_VLine(LCD_MakePoint(x+1, Y0), WHEIGHT, WGRIDCOLOR);// WK
        }
        else
        {
            LCD_VLine(LCD_MakePoint(x, Y0), WHEIGHT, WGRIDCOLOR);
        }
    }

    if ((grType == GRAPH_VSWR)||(grType == GRAPH_VSWR_Z)||(grType == GRAPH_VSWR_RX))
    {
        if(loglog==0){
            //Draw SWR grid and labels
            static const float swrs[]  = { 1.0, 1.1, 1.2, 1.3, 1.4, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10., 13., 16., 20.};
            static const char labels[] = { 1,  0,   0,   0,    0,   1,  1,   0,  1,  1,  1,  0,  1,  0,  0,   1,   1,   1,   1 };
            static const int nswrs = sizeof(swrs) / sizeof(float);
            for (i = 0; i < nswrs; i++)
            {
                int yofs = swroffset(swrs[i]);
                if (labels[i])
                {
                    char s[10];
                    if((int)(10*swrs[i])%10==0){// WK
                       if(swrs[i]>9.0)
                        sprintf(s, "%d", (int)swrs[i]);
                       else
                        sprintf(s, " % d", (int)swrs[i]);
                    }
                    else
                        sprintf(s, "%.1f", swrs[i]);
                   // FONT_Write(FONT_SDIGITS, LCD_WHITE, LCD_BLACK, X0 - 15, WY(yofs) - 2, s);
                    FONT_Write(FONT_FRAN, CurvColor, BackGrColor, X0 - 21, WY(yofs) - 12, s);
                }
                LCD_HLine(LCD_MakePoint(X0, WY(yofs)), WWIDTH, WGRIDCOLOR);
            }
        }
        else{
            static const float swrsl[]  = { 1.0, 1.1, 1.2, 1.3, 1.4, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10., 13., 16., 20.};
            static const char labelsl[] = { 1,  1,   1,   0,    0,   1,  1,   0,  1,  0,  1,  0,  0,  0,  0,   1,   0,   0,   1 };
            static const int nswrsl = sizeof(swrsl) / sizeof(float);
            for (i = 0; i < nswrsl; i++)
            {
                int yofs = swroffset(14*log10f(swrsl[i])+1);
                if (labelsl[i])
                {
                    char s[10];
                    if((int)(10*swrsl[i])%10==0){// WK
                       if(swrsl[i]>9.0)
                        sprintf(s, "%d", (int)swrsl[i]);
                       else
                        sprintf(s, " % d", (int)swrsl[i]);
                    }
                    else
                        sprintf(s, "%.1f", swrsl[i]);
                   // FONT_Write(FONT_SDIGITS, LCD_WHITE, LCD_BLACK, X0 - 15, WY(yofs) - 2, s);
                    FONT_Write(FONT_FRAN, CurvColor, BackGrColor, X0 - 21, WY(yofs) - 12, s);
                }
                LCD_HLine(LCD_MakePoint(X0, WY(yofs)), WWIDTH, WGRIDCOLOR);
            }
        }
        /*
        LCD_FillRect((LCDPoint){0 ,155},(LCDPoint){X0 -22,215},BackGrColor);

        LCD_Rectangle((LCDPoint){0 ,155},(LCDPoint){X0 -22,215},CurvColor);
        FONT_Write(FONT_FRAN, CurvColor, BackGrColor, 4, 160, "Log");
        if(loglog==1)
            FONT_Write(FONT_FRAN, CurvColor, BackGrColor, 4, 190, "Log");
            */
    }
    //2.4.5 : petit trait orange sur l'axe là où le Si5351 passe à l'harmonique 3 puis 5
    //(la mesure peut y faire un petit saut)
    {
        uint32_t fsw = CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ);
        for (int h = 0; h < 2; h++, fsw *= 3)
        {
            float pos = ((float)fsw - (float)fstart) / 1000.f * WWIDTH / BSVALUES[span];
            if (pos < 0.f || pos > WWIDTH)
                continue;
            int x = X0 + (int)roundf(pos);
            LCD_FillRect(LCD_MakePoint(x - 1, Y0 + WHEIGHT - 8), LCD_MakePoint(x, Y0 + WHEIGHT), UI_WARN);
            LCD_FillRect(LCD_MakePoint(x - 1, Y0), LCD_MakePoint(x, Y0 + 5), UI_WARN);
        }
    }
    LCD_FillRect((LCDPoint){X0 ,Y0+WHEIGHT+1},(LCDPoint){X0 + WWIDTH+2,Y0+WHEIGHT+3},BackGrColor);
}


#define RXFAST_DIVIDE_FREQ autoMeasureSpeed
//#define FAST_DIVIDE_FREQ autoMeasureSpeed

static void ScanRXFast(void)
{
    uint64_t i;
    uint32_t fstart;
    if (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0)
        fstart = f1;
    else
        fstart = f1 - 500*BSVALUES[span];
   // fstart *= 1000; //Convert to Hz

    DSP_Measure(fstart, 1, 1, 1); //Fake initial run to let the circuit stabilize

    for(i = 0; i <= WWIDTH; i += RXFAST_DIVIDE_FREQ)
    {
        uint32_t freq;
        freq = fstart + (i * BSVALUES[span] * 1000) / WWIDTH;
        if (freq == 0) //To overcome special case in DSP_Measure, where 0 is valid value
            freq = 1;
        DSP_Measure(freq, 1, 1, CFG_GetParam(CFG_PARAM_PAN_NSCANS));
        float complex rx = DSP_MeasuredZ();
        if (isnan(crealf(rx)) || isinf(crealf(rx)))
            rx = 0.0f + cimagf(rx) * I;
        if (isnan(cimagf(rx)) || isinf(cimagf(rx)))
            rx = crealf(rx) + 0.0fi;
        values[i] = rx;
        LCDPoint pt;
        if ((0 == (i % 32)) && TOUCH_Poll(&pt))
            break;
    }
    GEN_SetMeasurementFreq(0);
    isMeasured = 1;

    //Interpolate intermediate values
    for(i = 0; i <= WWIDTH; i++)
    {
        uint32_t fr = i % RXFAST_DIVIDE_FREQ;
        if (0 == fr)
            continue;

        int fi0, fi1, fi2;
        if (i < RXFAST_DIVIDE_FREQ)
        {
            fi0 = i - fr;
            fi1 = i + (RXFAST_DIVIDE_FREQ) - fr;
            fi2 = i + (RXFAST_DIVIDE_FREQ * 2)- fr;
        }
        else
        {
            fi0 = i - RXFAST_DIVIDE_FREQ - fr;
            fi1 = i - fr;
            fi2 = i + (RXFAST_DIVIDE_FREQ - fr);
        }
        float complex G0 = OSL_GFromZ(values[fi0], 50.f);
        float complex G1 = OSL_GFromZ(values[fi1], 50.f);
        float complex G2 = OSL_GFromZ(values[fi2], 50.f);
        float complex Gi = OSL_ParabolicInterpolation(G0, G1, G2, (float)fi0, (float)fi1, (float)fi2, (float)i);
        values[i] = OSL_ZFromG(Gi, 50.f);
    }
}

static uint32_t Fs, Fp;// in Hz
static float Cp, Rs;

static void ScanRX(int selector)
{
    char str[15];
    float complex rx, rx0;
    float newX, oldX, MaxX, absX;
    uint32_t i, k, sel, imax;
    uint32_t fstart, freq1, deltaF;

    f1=CFG_GetParam(CFG_PARAM_PAN_F1);
    if (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0)
        fstart = f1;
    else
        fstart = f1 - 500*BSVALUES[span]; // 2;
    //fstart *= 1000; //Convert to Hz

    freq1=fstart-150000;
    if(freq1<100000)freq1=100000;
    DSP_Measure(freq1, 1, 1, 3); //Fake initial run to let the circuit stabilize
    rx0 = DSP_MeasuredZ();
    Sleep(20);

    DSP_Measure(freq1, 1, 1, 3);

    rx0 = DSP_MeasuredZ();

    float r= fabsf(crealf(rx0));//calculate Cp (quartz)
    float im= cimagf(rx0);
    float xp=1.0f;

    if(im * im > 0.0025)
        xp = im + r * (r / im);// else xp=im=-10000.0f;// ??

    Cp=-1/( 6.2832 *freq1* xp);

    if(selector==1)
        return;

    deltaF=(BSVALUES[span] * 1000) / WWIDTH;
    MaxX=0;
    sel=0;
    oldX=0.f; //Dev : was read uninitialised at the first point
    float oldR=0.f;
    uint32_t oldF=fstart;
    uint32_t fpMax=0;
    k = CFG_GetParam(CFG_PARAM_PAN_NSCANS);

    int beforeDispTag = -1;
    int newDispTag = 0;
    for(i = 0; i <= WWIDTH; i++)
    {
        if(i % 40 == 0)
        {
            //FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 450, 0, "TS");
            //Sleep(50);
            newDispTag = ! newDispTag;
            if (newDispTag)
            {
                FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 450, 0, "TS");
            }
            else
            {
                FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 450, 0, "dP");
            }
        }

        //Sleep(10);
        freq1 = fstart + i * deltaF;
        if (freq1 == 0) //To overcome special case in DSP_Measure, where 0 is valid value
            freq1 = 1;
        DSP_Measure(freq1, 1, 1, k);
        rx = DSP_MeasuredZ();

        if (isnan(crealf(rx)) || isinf(crealf(rx))){
            if(i>0) rx = crealf(values[i-1]) + cimagf(rx) * I;
            else rx = 0.0f + cimagf(rx) * I;
        }
        if (isnan(cimagf(rx)) || isinf(cimagf(rx))){
            if(i>0) rx = crealf(rx) + cimagf(values[i-1]) * I;
            else rx = crealf(rx) + 99999.0f * I;
            if(sel==1){
                Fp=freq1;// first pole above Fs
                sel=3;
            }
        }
        else{
            newX=cimagf(rx);
            absX=fabsf(newX);
            if((sel==0)&&(i>0)&&(newX>=0)&&(oldX<0)){// serial frequency of a quartz
                //Dev : X = 0 interpolated between the two points (was: the point after it)
                float t = -oldX / (newX - oldX);
                Fs = oldF + (uint32_t)(t * (float)(freq1 - oldF) + 0.5f);
                Rs = oldR + t * (crealf(rx) - oldR);
                sel=1;
            }
            else if ((sel==1||sel==2)&&(newX<0)&&(oldX>=0)){// parallel frequency: X back below 0
                //Dev : X = 0 interpolated between the two points (was: the point after max X)
                float t = oldX / (oldX - newX);
                Fp = oldF + (uint32_t)(t * (float)(freq1 - oldF) + 0.5f);
                sel=3;
            }
            else if ((sel==1)||(sel==2)){
                if(absX>MaxX){
                    MaxX=absX;
                    imax=i;
                    sel=2;// increasing X
                }
                else if(sel==2){
                    if((newX<MaxX)&&(i==imax+1)){// first decrease of X
                        //Dev : only a fallback now (lossy crystal where X stays > 0);
                        //the X = 0 crossing above, when found, is more precise
                        fpMax=freq1;
                    }
                }
            }
        }
        //FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 450, 0, "dP");
        //Sleep(10);
        values[i] = rx;
        oldX=newX;
        oldR=crealf(rx);
        oldF=freq1;
        LCD_SetPixel(LCD_MakePoint(X0 + i, 135), LCD_BLUE);// progress line
        LCD_SetPixel(LCD_MakePoint(X0 + i, 136), LCD_BLUE);
    }
    if (sel==2 && fpMax!=0)
        Fp=fpMax; //Dev : no X = 0 crossing found, keep the old estimate
    FONT_Write(FONT_FRAN, LCD_RED, LCD_BLACK, 420, 0, "     ");
    GEN_SetMeasurementFreq(0);
    isMeasured = 1;
}

//Calculates average R and X of SMOOTHWINDOW measurements around frequency
//In the beginning and the end of measurement data missing measurements are replaced
//with first and last measurement respectively.
static float complex SmoothRX(int idx, int useHighSmooth)
{
    int i;
    float complex sample;
    float resr = 0.0f;
    float resx = 0.0f;
    int smoothofs;
    int smoothwindow;
    if (useHighSmooth)
    {
        smoothofs = SMOOTHOFS_HI;
        smoothwindow = SMOOTHWINDOW_HI;
    }
    else
    {
        smoothofs = SMOOTHOFS;
        smoothwindow = SMOOTHWINDOW;
    }
    for (i = -smoothofs; i <= smoothofs; i++)
    {
        if ((idx + i) < 0)
            sample = values[0];
        else if ((idx + i) >= (WWIDTH - 1))
            sample = values[WWIDTH - 1];
        else
            sample  = values[idx + i];
        resr += crealf(sample);
        resx += cimagf(sample);
    }
    resr /= smoothwindow;
    resx /= smoothwindow;
    return resr + resx * I;
}
static uint32_t MinIndex;

//2.4.5 : la référence n'est tracée que sur la même plage de fréquences
static int RefShown(void)
{
    return refValid && refF1 == f1 && refSpan == span && refCenter == CFG_GetParam(CFG_PARAM_PAN_CENTER_F);
}

static int SwrOffsetOf(float swr)
{
    return loglog ? swroffset(14 * log10f(swr) + 1) : swroffset(swr);
}

static void DrawRefVSWR(void)
{
    int last = 0;
    for (int i = 0; i <= WWIDTH; i++)
    {
        float s = DSP_CalcVSWR(refValues[i]);
        if (isnan(s))
            s = 99.f;
        int o = SwrOffsetOf(s);
        if (i > 0)
            LCD_LineAA(X0 + i - 1, WY(last), X0 + i, WY(o), REF_COLOR, 1.4f);
        last = o;
    }
}

//2.4.5 : largeur de bande (kHz) où le ROS reste sous s, autour du minimum imin.
//*open = 1 si la courbe sort de l'écran avant de repasser au-dessus de s (largeur réelle plus grande).
static float SwrAt(int i)
{
    float s = DSP_CalcVSWR(values[i]);
    return isnan(s) ? 99.f : s;
}

static float SwrBandwidth(int imin, float s, int *open)
{
    *open = 0;
    if (!(SwrAt(imin) < s))
        return 0.f;
    float lo, hi;
    int i;
    for (i = imin; i > 0 && SwrAt(i - 1) < s; i--)
        ;
    if (i == 0)
    {
        lo = 0.f;
        *open = 1;
    }
    else
    {
        float a = SwrAt(i - 1), b = SwrAt(i);
        lo = (i - 1) + ((a > b) ? (a - s) / (a - b) : 1.f);
    }
    for (i = imin; i < WWIDTH && SwrAt(i + 1) < s; i++)
        ;
    if (i == WWIDTH)
    {
        hi = WWIDTH;
        *open = 1;
    }
    else
    {
        float a = SwrAt(i), b = SwrAt(i + 1);
        hi = i + ((b > a) ? (s - a) / (b - a) : 0.f);
    }
    return (hi - lo) * BSVALUES[span] / WWIDTH;
}

static void FormatBw(char *t, const char *label, float bw, int open)
{
    if (bw <= 0.f)
        sprintf(t, "%s: --", label);
    else if (bw >= 1000.f)
        sprintf(t, "%s: %s%.3f MHz", label, open ? ">" : "", bw / 1000.f);
    else
        sprintf(t, "%s: %s%.1f kHz", label, open ? ">" : "", bw);
}

static void DrawVSWR(void)
{
    FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, X0 -48, Y0+2, "SWR");

    if (!isMeasured)
        return;
    float MaxZ, MinZ, factorA, factorB;
    int lastoffset = 0;
    int lastoffset_sm = 0;
    int i, x;
    float swr_float, swr_float_sm;
    int offset_log, offset_log_sm;
    int offset;
    int offset_sm;
    if (RefShown())
        DrawRefVSWR(); //2.4.5 : sous la courbe mesurée
    for(i = 0; i <= WWIDTH; i++)
    {
        swr_float=DSP_CalcVSWR(values[i]);
        swr_float_sm = DSP_CalcVSWR(SmoothRX(i,  f1 > (CFG_GetParam(CFG_PARAM_BAND_FMAX) ) ? 1 : 0));
        offset_log=14*log10f(swr_float)+1;
        if(loglog==1){
            offset=swroffset(offset_log);
            offset_sm=swroffset(14*log10f(swr_float_sm)+1);
        }
        else{
            offset=swroffset(swr_float);
            offset_sm=swroffset(swr_float_sm);
        }
        int x = X0 + i;
        if(i == 0)
        {
            LCD_SetPixel(LCD_MakePoint(x, WY(offset_sm)), CurvColor);
        }
        else
        {
            LCD_LineAA(x - 1, WY(lastoffset_sm), x, WY(offset_sm), CurvColor, 1.8f); //2.3 : trait lissé
        }
        lastoffset = offset;
        lastoffset_sm = offset_sm;
    }

    /*
    FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, X0 -46, Y0+ 0, "S");
    FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, X0 -50, Y0+30, "W");
    FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, X0 -46, Y0+60, "R");
    */

    MinIndex = MinSwrIndex(); //2.4.2 : vrai minimum (valeurs), plus le pixel le plus bas ; le curseur n'est plus déplacé ici
    if (MinIndex <= WWIDTH)
    {   //2.3 (maquette) : ROS minimum en gros, en haut à droite du graphique
        float mswr = DSP_CalcVSWR(values[MinIndex]);
        uint32_t fs = (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0) ? f1 : f1 - 500 * BSVALUES[span];
        float fmin = (fs / 1000.f + (float)MinIndex * BSVALUES[span] / WWIDTH) / 1000.f;
        char t[32];
        //2.4.5 : bloc agrandi : largeur de bande ROS < 2 et < 1,5 autour du minimum, et Q de l'antenne
        int bx = X0 + WWIDTH - 160, by = Y0 + 4;
        int open2, open15;
        float bw2 = SwrBandwidth(MinIndex, 2.0f, &open2);
        float bw15 = SwrBandwidth(MinIndex, 1.5f, &open15);
        LCD_FillRoundRect(LCD_MakePoint(bx, by), LCD_MakePoint(bx + 156, by + 78), 6, UI_CARD);
        if (mswr > 99.f)
            strcpy(t, ">99");
        else
            sprintf(t, "%.2f", mswr);
        FONT_Write(FONT_FRANBIG, UI_SwrColor(mswr), UI_CARD, bx + 8, by + 1, t);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, bx + 74, by + 6, "min");
        //Q = f0 (s - 1) / (BW sqrt(s)) : circuit résonant adapté, largeur prise à ROS s
        float q = 0.f;
        if (bw2 > 0.f && !open2)
            q = fmin * 1000.f * (2.0f - 1.f) / (bw2 * sqrtf(2.0f));
        else if (bw15 > 0.f && !open15)
            q = fmin * 1000.f * (1.5f - 1.f) / (bw15 * sqrtf(1.5f));
        if (q > 0.f)
        {
            sprintf(t, "Q %.0f", q);
            FONT_Write(FONT_FRAN, UI_TEXT1, UI_CARD, bx + 104, by + 6, t);
        }
        sprintf(t, "%.4f MHz", fmin);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, bx + 8, by + 27, t);
        FormatBw(t, "SWR<2", bw2, open2);
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_CARD, bx + 8, by + 44, t);
        FormatBw(t, "SWR<1.5", bw15, open15);
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_CARD, bx + 8, by + 60, t);
    }
    if(grType==GRAPH_VSWR_Z){
        float impedance;
        int yofs, yofs_sm;
        lastoffset = 0;
        lastoffset_sm = 0;
        MaxZ=0;
        MinZ=999999.;
        for(i = 0; i <= WWIDTH; i++)
        {
            impedance = cimagf(values[i])*cimagf(values[i])+crealf(values[i])*crealf(values[i]);
            impedance=sqrtf(impedance);
            if (impedance < MinZ)
                MinZ=impedance ;
            if (impedance > MaxZ)
                MaxZ=impedance ;
        }
        if(MinZ<2) MinZ=2;
        if(MaxZ/MinZ<2) {
            MaxZ=1.5f*MinZ;
            MinZ=0.5f*MinZ;
        }
        factorA=(float)WHEIGHT/(MaxZ-MinZ);
        factorB=-(float)WHEIGHT*MinZ/(MaxZ-MinZ);
        for(i = 0; i <= WWIDTH; i++)
        {
            impedance = cimagf(values[i])*cimagf(values[i])+crealf(values[i])*crealf(values[i]);
            impedance=sqrtf(impedance);
            yofs=factorA*impedance+factorB;
            x = X0 + i;
            if(i == 0)
            {
                LCD_SetPixel(LCD_MakePoint(x, WY(yofs)), LCD_RED);
                LCD_SetPixel(LCD_MakePoint(x, WY(yofs)+1), LCD_RED);
            }
            else
            {
                LCD_LineAA(x - 1, WY(lastoffset), x, WY(yofs), UI_BAD, 1.8f);

            }
            lastoffset = yofs;
            lastoffset_sm = yofs_sm;
        }
    DrawX_Scale(MaxZ,  MinZ);
    FONT_Write(FONT_FRANBIG, LCD_RED, BackGrColor, X0 +405, Y0+40, "|Z|");
    }
    else if (grType==GRAPH_VSWR_RX){
        DrawRX(0,1);
    }
}

static void LoadBkups()
{
    //Load saved frequency and span values from config file
    uint32_t fbkup = CFG_GetParam(CFG_PARAM_PAN_F1);
    if (fbkup != 0 && fbkup >= BAND_FMIN && fbkup <= CFG_GetParam(CFG_PARAM_BAND_FMAX) && (fbkup % 100) == 0)
    {
        f1 = fbkup;
    }
    else
    {
        f1 = 14000000;
        CFG_SetParam(CFG_PARAM_PAN_F1, f1);
        CFG_SetParam(CFG_PARAM_PAN_SPAN, BS400);
        CFG_Flush();
    }

    int spbkup = CFG_GetParam(CFG_PARAM_PAN_SPAN);
    if (spbkup <= BS1000M)// DL8MBY
    {
        span = (BANDSPAN)spbkup;
    }
    else
    {
        span = BS400;
        CFG_SetParam(CFG_PARAM_PAN_SPAN, span);
        CFG_Flush();
    }

    autoMeasureSpeed = CFG_GetParam(CFG_PARAM_PAN_AUTOSPEED);
}

/*
static void DrawHelp(void)
{
    FONT_Write(FONT_FRAN, LCD_PURPLE, LCD_BLACK, 160,  20, "(Tap here to set F and Span)");
    FONT_Write(FONT_FRAN, LCD_PURPLE, LCD_BLACK, 160, 110, "(Tap here change graph type)");
}
*/


/*
   This function is based on:
   "Nice Numbers for Graph Labels" article by Paul Heckbert
   from "Graphics Gems", Academic Press, 1990
   nicenum: find a "nice" number approximately equal to x.
   Round the number if round=1, take ceiling if round=0
 */
static float nicenum(float x, int round)
{
    int expv;   /* exponent of x */
    float f;    /* fractional part of x */
    float nf;   /* nice, rounded fraction */

    expv = floorf(log10f(x));
    f = x / powf(10., expv);    /* between 1 and 10 */
    if (round)
    {
        if (f < 1.5)
            nf = 1.;
        else if (f < 3.)
            nf = 2.;
        else if (f < 7.)
            nf = 5.;
        else
            nf = 10.;
    }
    else
    {
        if (f <= 1.)
            nf = 1.;
        else if (f <= 2.)
            nf = 2.;
        else if (f <= 5.)
            nf = 5.;
        else
            nf = 10.;
    }
    return nf * powf(10., expv);
}

static void DrawS11()
{
    int i;
    int j;
    if (!isMeasured)
        return;
    //Find min value among scanned S11 to set up scale
    float minS11 = 0.f;
    for (i = 0; i <= WWIDTH; i++)
    {
        if (S11Calc(DSP_CalcVSWR(values[i])) < minS11)
            minS11 = S11Calc(DSP_CalcVSWR(values[i]));
    }

    if (minS11 < -60.f)
        minS11 = -60.f;

    int nticks = 14; //Max number of intermediate ticks of labels
    float range = nicenum(-minS11, 0);
    float d = nicenum(range / (nticks - 1), 1);
    float graphmin = floorf(minS11 / d) * d;
    float graphmax = 0.f;
    float grange = graphmax - graphmin;
    float nfrac = MAX(-floorf(log10f(d)), 0);  // # of fractional digits to show
    char str[20];
    if (nfrac > 4) nfrac = 4;
    sprintf(str, "%%.%df", (int)nfrac);             // simplest axis labels

    //Draw horizontal lines and labels
    int yofs = 0;
    int yofs_sm = 0;
    float labelValue;

#define S11OFFS(s11) ((int)roundf(((s11 - graphmin) * WHEIGHT) / grange) + 1)

    for (labelValue = graphmin; labelValue < graphmax + (.5 * d); labelValue += d)
    {
        sprintf(buf, str, labelValue); //Get label string in buf
        yofs = S11OFFS(labelValue);
        FONT_Write(FONT_FRAN, TextColor, BackGrColor,  X0 - 21, WY(yofs) - 12, buf);// FONT_SDIGITS WK
        if (roundf(labelValue) == 0)
            LCD_HLine(LCD_MakePoint(X0, WY(S11OFFS(0.f))), WWIDTH, WGRIDCOLOR);
        else
            LCD_HLine(LCD_MakePoint(X0, WY(yofs)), WWIDTH, WGRIDCOLOR);

    }
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, X0 +410, Y0,    "S ");
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, X0 +410, Y0+26, "1 ");
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, X0 +410, Y0+52, "1 ");
    uint16_t lasty = 0;
    int MaxJ, maxY=0;
    for(j = 0; j <= WWIDTH; j++)
    {
        int offset = roundf((WHEIGHT / (-graphmin)) * S11Calc(DSP_CalcVSWR(values[j])));

        uint16_t y = WY(offset + WHEIGHT);
        if (y > (WHEIGHT + Y0))
            y = WHEIGHT + Y0;
        int x = X0 + j;
        if(maxY<y){
            maxY=y;
            MaxJ=j;
        }
        if(j == 0)
        {
            LCD_SetPixel(LCD_MakePoint(x, y), CurvColor);
        }
        else
        {
            LCD_LineAA(x - 1, lasty, x, y, CurvColor, 1.8f);
        }
        lasty = y;
    }
    DrawCursor(); //2.4.2 : le curseur n'est plus déplacé au dessin (AutoCursor après le balayage)
}

void DrawX_Scale(float MaxZ, float MinZ){
float labelValue, d, factorA, factorB;
int yofs;
char str[20];
int nticks = 7; //Max number of intermediate ticks of labels 8
float range_i = nicenum(MaxZ - MinZ, 0);
    d = nicenum(range_i / (nticks - 1), 1);
    float graphmin_i = floorf(MinZ / d) * d;
    float graphmax_i = MaxZ*0.95;//ceilf(MaxZ / d) * d;
    float grange_i = graphmax_i - graphmin_i;
    float nfrac_i = MAX(-floorf(log10f(d)), 0);  // # of fractional digits to show

    if (nfrac_i > 3) nfrac_i = 3;
    sprintf(str, "%%.%df", (int)nfrac_i);             // simplest axis labels

    //Draw  labels
    yofs = 0;

    factorA=(float)WHEIGHT/(MaxZ-MinZ);
    factorB=-(float)WHEIGHT*MinZ/(MaxZ-MinZ);
    for (labelValue = graphmin_i; labelValue < graphmax_i + (.5 * d); labelValue += d)
    {
        if (graphmax_i >=10000 )
            sprintf(buf, "%.0f k", labelValue/1000);
        else
            sprintf(buf, str, labelValue); //Get label string in buf
        yofs=factorA*labelValue+factorB;

        FONT_Write(FONT_FRAN, LCD_RED, BackGrColor, 440, WY(yofs) - 12, buf);
    }

}

static void DrawRX(int SelQu, int SelEqu)// SelQu=1, if quartz measurement  SelEqu=1, if equal scales
{
#define LimitR 1999.f
    float LimitX;
    int i, imax;
    int x, RXX0;
    if (!isMeasured)
        return;
    //Find min and max values among scanned R and X to set up scale

    if(SelQu==0) {
        LimitX=LimitR;
        RXX0=X0;
    }
    else {
        LimitX= 99999.f;
        RXX0=21;
    }
    float minRXr = 1000000.f, minRXi = 1000000.f;
    float maxRXr = -1000000.f, maxRXi = -1000000.f;
    for (i = 0; i <= WWIDTH; i++)
    {
        if (crealf(values[i]) < minRXr)
            minRXr = crealf(values[i]);
        if (cimagf(values[i]) < minRXi)
            minRXi = cimagf(values[i]);
        if (crealf(values[i]) > maxRXr)
            maxRXr = crealf(values[i]);
        if (cimagf(values[i]) > maxRXi){
            maxRXi = cimagf(values[i]);
            if(cimagf(values[i+1])<=maxRXi)
                imax=i;
        }
    }


    if (minRXr < -LimitR)
        minRXr = -LimitR;
    if (maxRXr > LimitR)
        maxRXr = LimitR;

    if (minRXi < -LimitX)// 1999.f or 49999.f
        minRXi = -LimitX;
    if (maxRXi > LimitX)
        maxRXi = LimitX;

    if(SelEqu==1){
        if(maxRXr<maxRXi)
            maxRXr=maxRXi;
        else   maxRXi=maxRXr;
        if(minRXr>minRXi)
            minRXr=minRXi;
        else   minRXi=minRXr;
    }
    if(maxRXr-minRXr<40){
        maxRXr+=20;
        minRXr-=10;
    }
    if(maxRXi-minRXi<40){
        maxRXi+=20;
        minRXi-=10;
    }

    int nticks = 8; //Max number of intermediate ticks of labels
    float range_r = nicenum(maxRXr - minRXr, 0);

    float d = nicenum(range_r / (nticks - 1), 1);
    float graphmin_r = floorf(minRXr / d) * d;
    float graphmax_r = ceilf(maxRXr / d) * d;
    float grange_r = graphmax_r - graphmin_r;
    float nfrac_r = MAX(-floorf(log10f(d)), 0);  // # of fractional digits to show
    char str[20];
    if (nfrac_r > 4) nfrac_r = 4;
    sprintf(str, "%%.%df", (int)nfrac_r);             // simplest axis labels

    //Draw horizontal lines and labels
    int yofs = 0;
    int yofs_sm = 0;
    float labelValue;

#define RXOFFS(rx) ((int)roundf(((rx - graphmin_r) * WHEIGHT) / grange_r) + 1)
    int32_t RCurvColor;
    if(SelEqu==0)  RCurvColor = CurvColor;
    else RCurvColor = TextColor;
    for (labelValue = graphmin_r; labelValue < graphmax_r + (.5 * d); labelValue += d)
    {
        yofs = RXOFFS(labelValue);
        sprintf(buf, str, labelValue); //Get label string in buf
        if(SelEqu==0)// print only if we don't have equal scales
            FONT_Write(FONT_FRAN,RCurvColor, BackGrColor, 27, WY(yofs) - 12, buf);// WK
        if (roundf(labelValue) == 0)
            LCD_HLine(LCD_MakePoint(RXX0, WY(RXOFFS(0.f))), WWIDTH, WGRIDCOLORBR);
        else
            LCD_HLine(LCD_MakePoint(RXX0, WY(yofs)), WWIDTH, WGRIDCOLOR);
    }
    if(SelQu==0){
        FONT_Write(FONT_FRANBIG, RCurvColor, BackGrColor, RXX0 +412, Y0, "R");
        FONT_Write(FONT_FRANBIG, TextColor, LCD_RED, RXX0 +412, Y0+46, "X");
    }
    //Now draw R graph
    int lastoffset = 0;
    int lastoffset_sm = 0;

    for(i = 0; i <= WWIDTH; i++)
    {
        float r = crealf(values[i]);
        if (r < -LimitR)
            r = -LimitR;
        else if (r > LimitR)
            r = LimitR;
        yofs = RXOFFS(r);
        r = crealf(SmoothRX(i,  f1 > (CFG_GetParam(CFG_PARAM_BAND_FMAX) ) ? 1 : 0));
        if (r < -LimitR)
            r = -LimitR;
        else if (r > LimitR)
            r = LimitR;
        yofs_sm = RXOFFS(r);
        x = RXX0 + i;
        if(i == 0)
        {
            LCD_SetPixel(LCD_MakePoint(x, WY(yofs)), RCurvColor);
            LCD_SetPixel(LCD_MakePoint(x, WY(yofs_sm)), RCurvColor);
        }
        else
        {
            LCD_LineAA(x - 1, WY(lastoffset), x, WY(yofs), RCurvColor, 1.0f); //2.3 : mesure brute, fine
            LCD_LineAA(x - 1, WY(lastoffset_sm), x, WY(yofs_sm), RCurvColor, 1.8f);
        }
        lastoffset = yofs;
        lastoffset_sm = yofs_sm;
    }
    float range_i = nicenum(maxRXi - minRXi, 0);
    d = nicenum(range_i / (nticks - 1), 1);
    float graphmin_i = floorf(minRXi / d) * d;
    float graphmax_i = ceilf(maxRXi / d) * d;
    float grange_i = graphmax_i - graphmin_i;
    float nfrac_i = MAX(-floorf(log10f(d)), 0);  // # of fractional digits to show

    if (nfrac_i > 4) nfrac_i = 4;
    sprintf(str, "%%.%df", (int)nfrac_i);             // simplest axis labels

    //Draw  labels
    yofs = 0;
    yofs_sm = 0;
   // draw right scale:
    for (labelValue = graphmin_i; labelValue < graphmax_i + (.5 * d); labelValue += d)
    {
        if (graphmax_i >=10000 )
            sprintf(buf, "%.0f k", labelValue/1000);
        else
            sprintf(buf, str, labelValue); //Get label string in buf

        yofs = ((int)roundf(((labelValue - graphmin_i) * WHEIGHT) / grange_i) + 1);

        FONT_Write(FONT_FRAN, LCD_RED, BackGrColor, 440, WY(yofs) - 12, buf);// WK
    }

    //Now draw X graph
    lastoffset = 0;
    lastoffset_sm = 0;
    for(i = 0; i <= WWIDTH; i++)
    {
        float ix = cimagf(values[i]);
        if (ix < -LimitX)
            ix = -LimitX;
        else if (ix > LimitX)
            ix = LimitX;

        yofs = ((int)roundf(((ix - graphmin_i) * WHEIGHT) / grange_i) + 1);

        ix = cimagf(SmoothRX(i,  f1 > (CFG_GetParam(CFG_PARAM_BAND_FMAX) ) ? 1 : 0));
        if (ix < -LimitX)
            ix = -LimitX;
        else if (ix > LimitX)
            ix = LimitX;
        yofs_sm = ((int)roundf(((ix - graphmin_i) * WHEIGHT) / grange_i) + 1);
        x = RXX0 + i;
        if(i == 0)
        {
            LCD_SetPixel(LCD_MakePoint(x, WY(yofs)), LCD_RED);//LCD_RGB(SM_INTENSITY, 0, 0
            LCD_SetPixel(LCD_MakePoint(x, WY(yofs_sm)), LCD_RED);
        }
        else
        {
            LCD_LineAA(x - 1, WY(lastoffset), x, WY(yofs), UI_BAD, 1.0f);
            LCD_LineAA(x - 1, WY(lastoffset_sm), x, WY(yofs_sm), UI_BAD, 1.8f);

        }
        lastoffset = yofs;
        lastoffset_sm = yofs_sm;
    }
}

static void DrawSmith(void)
{
    int i;

    LCD_FillAll(BackGrColor);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_C_SWEEP, 1, 0, modstr);
    if (0 == CFG_GetParam(CFG_PARAM_PAN_CENTER_F))
        sprintf(buf, "Smith chart: %.3f MHz + %s, red pt. is end. Z0 = %d.", (float)f1/1000000, BSSTR[span], CFG_GetParam(CFG_PARAM_R0));
    else
        sprintf(buf, "Smith chart: %.3f MHz +/- %s, red pt. is end. Z0 = %d.", (float)f1/1000000, BSSTR_HALF[span], CFG_GetParam(CFG_PARAM_R0));
    FONT_Write(FONT_FRAN, TextColor, BackGrColor, modstrw + 10, 0, buf);

    SMITH_DrawGrid(cx0, cy0, smithradius, WGRIDCOLOR, BackGrColor, SMITH_R50 | SMITH_R25 | SMITH_R10 | SMITH_R100 | SMITH_R200 | SMITH_R500 |
                                 SMITH_J50 | SMITH_J100 | SMITH_J200 | SMITH_J25 | SMITH_J10 | SMITH_J500 | SMITH_SWR2 | SMITH_Y50);

    float r0f = (float)CFG_GetParam(CFG_PARAM_R0);


    SMITH_DrawLabels(TextColor, BackGrColor, SMITH_R10 | SMITH_R25 | SMITH_R50 | SMITH_R100 | SMITH_R200 | SMITH_R500 |
                                      SMITH_J10 | SMITH_J25 | SMITH_J50 | SMITH_J100 | SMITH_J200 | SMITH_J500);

    //Draw measured data
    if (isMeasured)
    {
        uint32_t lastx = 0;
        uint32_t lasty = 0;
        for(i = 0; i <= WWIDTH; i++)
        {
            float complex g = OSL_GFromZ(values[i], r0f);
            lastx = (uint32_t)roundf(cx0 + crealf(g) * smithradius);
            lasty = (uint32_t)roundf(cy0 - cimagf(g) * smithradius);
            SMITH_DrawG(i, g, CurvColor);
        }
        //Mark the end of sweep range with red cross
        SMITH_DrawGEndMark(LCD_RED);
    }
}

static void RedrawWindow()
{
    isSaved = 0;
    LCD_BeginFrame(); // 2.1 : dessin dans la couche cachÃ©e, plus de scintillement

    if ((grType == GRAPH_VSWR)||(grType == GRAPH_VSWR_Z)||(grType == GRAPH_VSWR_RX))
    {
        DrawGrid(GRAPH_VSWR);
        DrawVSWR();
        DrawCursor();
    }
    else if (grType == GRAPH_RX)
    {
        DrawGrid(GRAPH_RX);
        DrawRX(0,0);// 1
    }
    else if (grType == GRAPH_S11)
    {
        DrawGrid(GRAPH_S11);
        DrawS11();
        DrawCursor();
    }
    else
        DrawSmith();
    DrawCursor();
    if ((isMeasured) && (grType != GRAPH_S11))
    {
        DrawCursorText();
        DrawFootText();
    }
    else if ((isMeasured) && (CFG_GetParam(CFG_PARAM_S11_SHOW) == 1) && (grType == GRAPH_S11))
    {
        DrawCursorTextWithS11();
        DrawFootText();
    }
    else
    {
        DrawFootText();
    }
    LCD_EndFrame();
}


static void save_snapshot(void)
{
    static const TCHAR *sndir = "/aa/snapshot";
    char path[64];
    char wbuf[256];
    char* fname = 0;
    uint32_t i = 0;
    FRESULT fr = FR_OK;

    if (!isMeasured || isSaved)
        return;

    Date_Time_Stamp();

    fname = SCREENSHOT_SelectFileName();

    if(strlen(fname)==0) return;

    SCREENSHOT_DeleteOldest();
    if (CFG_GetParam(CFG_PARAM_SCREENSHOT_FORMAT))
        SCREENSHOT_SavePNG(fname);
    else
        SCREENSHOT_Save(fname);

    //Now write measured data to S1P file
    sprintf(path, "%s/%s.s1p", sndir, fname);
    FIL fo = { 0 };
    UINT bw;
    fr = f_open(&fo, path, FA_CREATE_ALWAYS | FA_WRITE);
    if (FR_OK != fr)
        CRASHF("Failed to open file %s", path);
    if (CFG_S1P_TYPE_S_RI == CFG_GetParam(CFG_PARAM_S1P_TYPE))
    {
        sprintf(wbuf, "! Touchstone file by EU1KY antenna analyzer\r\n"
                "# MHz S RI R 50\r\n"
                "! Format: Frequency S-real S-imaginary (normalized to 50 Ohm)\r\n");
    }
    else if (CFG_S1P_TYPE_S_MA == CFG_GetParam(CFG_PARAM_S1P_TYPE))
    {
        sprintf(wbuf, "! Touchstone file by EU1KY antenna analyzer\r\n"
                "# MHz S MA R 50\r\n"
                "! Format: Frequency S-magnitude S-angle (normalized to 50 Ohm, angle in degrees)\r\n");
    }
    else // CFG_S1P_TYPE_Z_RI
    {
        sprintf(wbuf, "! Touchstone file by EU1KY antenna analyzer\r\n"
                "# MHz Z RI R 50\r\n"
                "! Format: Frequency Z-real Z-imaginary (normalized to 50 Ohm)\r\n");
    }
    fr = f_write(&fo, wbuf, strlen(wbuf), &bw);
    if (FR_OK != fr) goto CRASH_WR;

    uint32_t fstart;
    if (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0)
        fstart = f1;
    else
        fstart = f1 - 500*BSVALUES[span];

    for (i = 0; i < WWIDTH; i++)
    {
        float complex g = OSL_GFromZ(values[i], 50.f);
        float fmhz = ((float)fstart/1000.f + (float)i * BSVALUES[span] / WWIDTH) / 1000.0f;
        if (CFG_S1P_TYPE_S_RI == CFG_GetParam(CFG_PARAM_S1P_TYPE))
        {
            sprintf(wbuf, "%.6f %.6f %.6f\r\n", fmhz, crealf(g), cimagf(g));
        }
        else if (CFG_S1P_TYPE_S_MA == CFG_GetParam(CFG_PARAM_S1P_TYPE))
        {
            g = OSL_GtoMA(g); //Convert G to magnitude and angle in degrees
            sprintf(wbuf, "%.6f %.6f %.6f\r\n", fmhz, crealf(g), cimagf(g));
        }
        else // CFG_S1P_TYPE_Z_RI
        {
            sprintf(wbuf, "%.6f %.6f %.6f\r\n", fmhz, crealf(values[i]) / 50.f, cimagf(values[i]) / 50.f);
        }
        fr = f_write(&fo, wbuf, strlen(wbuf), &bw);
        if (FR_OK != fr) goto CRASH_WR;
    }
    f_close(&fo);

    //Stored RawData for RXP Converter by KD8CEC
    //250 : Finxed FilePaht
    //sprintf(path, "%s/%s.yhw", sndir, fname);
    //StoreRXP(250, values, path);

    isSaved = 1;
//    BSP_LCD_SelectLayer(0);
//    DrawSavedText();
//    BSP_LCD_SelectLayer(1);
    DrawSavedText();
    return;
CRASH_WR:
    CRASHF("Failed to write to file %s", path);
}

uint32_t  GetFrequency(uint32_t f0)
{   // fo in kHz
    uint32_t fkhz=f0;

    (void)PanFreqWindow(&fkhz, &span); //fkhz is only changed when the user confirms
    return fkhz;
}

bool  rqExitSWR;
uint8_t SWRLimit;

void SWR_Exit(void){
    rqExitSWR=true;
}

int Tone;
//2.4.5 : sens du son. 0 : plus grave quand le ROS baisse (comme avant) ; 1 : plus aigu quand le ROS baisse
static int toneUp = 0;
static float tuneSwr = 1.f; //dernier ROS mesuré par Tune SWR

//Hauteur du son (Hz) pour un ROS donné
static uint32_t TuneToneFreq(float swr)
{
    if (isnan(swr) || swr > 99.f)
        swr = 99.f;
    if (swr < 1.f)
        swr = 1.f;
    float f = 6.0f * 200.0f * log10f(10.0f * log10f(swr) + 5.0f) - 250.0f; //590 Hz (ROS 1) ... 1160 Hz (ROS 10)
    if (toneUp)
        f = 1750.f - f; //1160 Hz (ROS 1) ... 590 Hz (ROS 10)
    if (f < 200.f)
        f = 200.f;
    return (uint32_t)f;
}

void DrawTuneButtonText(void)
{
    //2.4.5 : le bouton du son a trois états : Sound Down, Sound Up, Sound Off
    LCD_DrawBitmap(LCD_MakePoint(180,237), imgbtn_empty2, imgbtn_empty2_size);
    FONT_Write(FONT_FRAN, TextColor, 0, 180 + 20, 237 + 10, !Tone ? "Sound Off" : toneUp ? "Sound Up" : "Sound Down");
    LCD_FillRoundRect(LCD_MakePoint(180 + 5, 237 + 8),
                 LCD_MakePoint(180 + 15, 237 + 27), 4, Tone ? UI_C_SINGLE : LCD_RGB(70, 76, 90)); //2.3 (maquette)

    FONT_Write(FONT_FRAN, TextColor, 0, 280 + 20, 237 + 10, "SWR > 2.0");
    LCD_FillRoundRect(LCD_MakePoint(280 + 5, 237 + 8),
                 LCD_MakePoint(280 + 15, 237 + 27), 4, SWRLimit == 2 ? UI_BAD : LCD_RGB(70, 76, 90)); //2.3 (maquette)

    FONT_Write(FONT_FRAN, TextColor, 0, 380 + 20, 237 + 10, "SWR > 3.0");
    LCD_FillRoundRect(LCD_MakePoint(380 + 5, 237 + 8),
                 LCD_MakePoint(380 + 15, 237 + 27), 4, SWRLimit == 3 ? UI_BAD : LCD_RGB(70, 76, 90)); //2.3 (maquette)

}

void SWR_Mute(void){
    //2.4.5 : Sound Down -> Sound Up -> Sound Off -> Sound Down
    if(Tone==0){
        Tone=1;//tone
        toneUp=0;
        SWRLimit=1;
        last_TuneFreq = TuneToneFreq(tuneSwr);
        UB_TIMER2_Init_FRQ(last_TuneFreq);
        UB_TIMER2_Start();
    }
    else if (!toneUp) {
        toneUp=1;
        last_TuneFreq = TuneToneFreq(tuneSwr);
        UB_TIMER2_Init_FRQ(last_TuneFreq);
        UB_TIMER2_Start();
    }
    else {
        Tone=0;//no tone
        UB_TIMER2_Stop();
    }
    while(TOUCH_IsPressed());
    DrawTuneButtonText();
}

void SWR_2(void){
    //if(SWRLimit==3)
    //    LCD_Rectangle((LCDPoint){380, 210}, (LCDPoint){476, 244}, 0xffffff00);//yellow
    if(SWRLimit == 2)
    {
        SWRLimit=1;
        //LCD_Rectangle((LCDPoint){280, 210}, (LCDPoint){380, 244}, 0xffffff00);
    }
    else {
        SWRLimit=2;
        //LCD_Rectangle((LCDPoint){280, 210}, (LCDPoint){380, 244}, 0xffff0000);
    }

    //Draw Text
    DrawTuneButtonText();

    while(TOUCH_IsPressed());
    Sleep(50);

    if(Tone==1)
    {
        UB_TIMER2_Init_FRQ(last_TuneFreq);
        UB_TIMER2_Start();
    }
}

void SWR_3(void){
    //if(SWRLimit==2) LCD_Rectangle((LCDPoint){280, 210}, (LCDPoint){380, 244}, 0xffffff00);
    if(SWRLimit==3){
        SWRLimit=1;
        //LCD_Rectangle((LCDPoint){380, 210}, (LCDPoint){476, 244}, 0xffffff00);
    }
    else {
        SWRLimit=3;
        //LCD_Rectangle((LCDPoint){380, 210}, (LCDPoint){476, 244}, 0xffff0000);// red
    }
    DrawTuneButtonText();

    while(TOUCH_IsPressed());
    Sleep(50);
    if(Tone==1)
    {
        UB_TIMER2_Init_FRQ(last_TuneFreq);
        UB_TIMER2_Start();
    }
}

static void ShowFr(void)
{
    char str[20];
    uint8_t i,j;
    unsigned int freq=(unsigned int)(CFG_GetParam(CFG_PARAM_MEAS_F) / 1000);
    sprintf(str, "F: %u MHz  ", freq);
    if(freq>999){// WK
        for(i=3;i<10;i++){
            if(str[i]==' ') break;// search space before "kHz"
        }
        for(j=i+3;j>i-4;j--){
           str[j+1]=str[j];
        }
        str[i-3]='.';
        str[i+5]=0;
    }
    LCD_FillRect(LCD_MakePoint(0, 44), LCD_MakePoint(200,115), BackGrColor);
    FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, 16, 52, "Frequency"); //2.3 (maquette)
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 14, 70, &str[3]);// WK
}

//2.3 (maquette) : jauge graduée du ROS (échelle logarithmique 1 ... 10)
#define TG_X0 24
#define TG_X1 455
#define TG_Y  150
static int TuneGaugeX(float swr)
{
    if (!(swr >= 1.f)) swr = 1.f;
    if (swr > 10.f) swr = 10.f;
    return TG_X0 + (int)(log10f(swr) * (TG_X1 - TG_X0));
}

static void DrawTuneGauge(float swr)
{
    static const float ticks[] = {1.f, 1.5f, 2.f, 3.f, 5.f, 10.f};
    static const char* const lbl[] = {"1", "1.5", "2", "3", "5", "10"};
    LCD_FillRect(LCD_MakePoint(0, 116), LCD_MakePoint(479, 210), BackGrColor);
    //zones de couleur, discrètes, sous la piste
    LCD_FillRect(LCD_MakePoint(TG_X0, TG_Y - 14), LCD_MakePoint(TuneGaugeX(1.5f), TG_Y - 11), UI_GOOD);
    LCD_FillRect(LCD_MakePoint(TuneGaugeX(1.5f) + 1, TG_Y - 14), LCD_MakePoint(TuneGaugeX(3.f), TG_Y - 11), UI_WARN);
    LCD_FillRect(LCD_MakePoint(TuneGaugeX(3.f) + 1, TG_Y - 14), LCD_MakePoint(TG_X1, TG_Y - 11), UI_BAD);
    //piste et remplissage
    LCD_FillRoundRect(LCD_MakePoint(TG_X0, TG_Y), LCD_MakePoint(TG_X1, TG_Y + 22), 11, UI_CARD);
    int xv = TuneGaugeX(swr);
    if (xv < TG_X0 + 11) xv = TG_X0 + 11;
    if (xv > TG_X1 - 11) xv = TG_X1 - 11;
    LCD_FillRoundRect(LCD_MakePoint(TG_X0, TG_Y), LCD_MakePoint(xv + 11, TG_Y + 22), 11, UI_SwrColor(swr));
    LCD_FillCircle(LCD_MakePoint(xv, TG_Y + 11), 14, LCD_WHITE);
    LCD_FillCircle(LCD_MakePoint(xv, TG_Y + 11), 9, UI_SwrColor(swr));
    //graduations
    for (int i = 0; i < 6; i++)
    {
        int x = TuneGaugeX(ticks[i]);
        LCD_VLine(LCD_MakePoint(x, TG_Y + 27), 6, UI_TEXT2);
        FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, x - FONT_GetStrPixelWidth(FONT_FRAN, lbl[i]) / 2, TG_Y + 36, lbl[i]);
    }
}

uint32_t fxs = 3600000ul; //Scan range start frequency, in Hz
uint32_t fxkHzs;//Scan range start frequency, in kHz
BANDSPAN *pBss;

void SWR_SetFrequency(void)
{
//    while(TOUCH_IsPressed()); WK
    fxs=CFG_GetParam(CFG_PARAM_MEAS_F);
    fxkHzs=fxs/1000;
    span=BS400;

    if (PanFreqWindow(&fxkHzs, (BANDSPAN*)&span))
    {
        //Span or frequency has been changed
        CFG_SetParam(CFG_PARAM_MEAS_F, fxkHzs * 1000);

        f1 = fxkHzs * 1000;
       // span=(BANDSPAN)pBss;
    }
    CFG_Flush();
  //  redrawWindow = 1;
    Sleep(200);
    ShowFr();
    sFreq=1;
}


void SWR_SetFrequencyMuted(void){
    int ToneSaved = Tone;
    Tone = 0;
    SWR_SetFrequency();

    Tone = ToneSaved;

    if (Tone)
    {
        UB_TIMER2_Init_FRQ(last_TuneFreq);
        UB_TIMER2_Start();
    }
}

void setup_GPIO(void) // GPIO I Pin 2 for buzzer
{
  GPIO_InitTypeDef gpioInitStructure;

  __HAL_RCC_GPIOI_CLK_ENABLE();
  gpioInitStructure.Pin = GPIO_PIN_2;
  gpioInitStructure.Mode = GPIO_MODE_OUTPUT_PP;
  gpioInitStructure.Pull = GPIO_NOPULL;
  gpioInitStructure.Speed = GPIO_SPEED_MEDIUM;
  HAL_GPIO_Init(GPIOI, &gpioInitStructure);
  HAL_GPIO_WritePin(GPIOI, GPIO_PIN_2, 0);
  //AUDIO1=0;
}

static uint32_t freqChg;

//2.4.2 : Tune SWR, résonance et sens de réglage (raccourcir / rallonger).
//Petit balayage autour de la fréquence visée ; la résonance est prise au ROS minimum,
//sans se fier au signe de X (inversé selon le câble et la longueur électrique).
#define TR_SPAN_PCT  10.f   //balayage grossier : f ± 10 %
#define TR_NC        41     //points du balayage grossier (pas de 0,5 %)
#define TR_NF        21     //points du balayage fin autour du minimum
#define TR_OK_PCT    0.25f  //écart considéré comme « sur la fréquence »
#define TR_NODIP     8.f    //ROS minimum au-dessus : pas de résonance nette
#define TR_PERIOD    4000   //ms entre deux recherches
static uint32_t trF;        //fréquence de résonance trouvée (Hz), 0 = pas encore
static float trDepth;       //Ecart du ROS sur le balayage large
static float trSwr;         //ROS à la résonance
static int trEdge;          //-1 : minimum au bord bas, +1 : au bord haut, 0 : dans la plage
static uint32_t trTarget;   //fréquence visée lors de la recherche

static float TR_Swr(uint32_t f)
{
    DSP_Measure(f, 1, 1, 1);
    float v = DSP_CalcVSWR(DSP_MeasuredZ());
    return (isnan(v) || v > 99.f) ? 99.f : v;
}

//Balaye [fa, fb] sur n points, lissage sur 3 points, renvoie l'indice du minimum.
static int TR_Sweep(uint32_t fa, uint32_t fb, int n, float* sw)
{
    float raw[TR_NC];
    for (int i = 0; i < n; i++)
        raw[i] = TR_Swr(fa + (uint32_t)((uint64_t)(fb - fa) * i / (n - 1)));
    int imin = 0;
    for (int i = 0; i < n; i++)
    {
        int a = i > 0 ? i - 1 : i, b = i < n - 1 ? i + 1 : i;
        sw[i] = (raw[a] + raw[i] + raw[b]) / 3.f;
        if (sw[i] < sw[imin]) imin = i;
    }
    return imin;
}

static void TuneResonance(uint32_t f0)
{
    float sw[TR_NC];
    uint32_t fmax = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    uint32_t d = (uint32_t)(f0 * (TR_SPAN_PCT / 100.f));
    uint32_t fa = f0 > BAND_FMIN + d ? f0 - d : BAND_FMIN;
    uint32_t fb = f0 + d < fmax ? f0 + d : fmax;
    if (fb <= fa) { trF = 0; return; }
    int i = TR_Sweep(fa, fb, TR_NC, sw);
    uint32_t step = (fb - fa) / (TR_NC - 1);
    trEdge = (i == 0) ? -1 : (i == TR_NC - 1) ? 1 : 0;
    uint32_t fr = fa + step * i;
    trSwr = sw[i];
    trDepth = 0.f;
    for (int k = 0; k < TR_NC; k++)
        trDepth = fmaxf(trDepth, sw[k] - trSwr);
    if (!trEdge)
    {
        //affinage : ± un pas grossier autour du minimum
        float swf[TR_NC];
        uint32_t ga = fr - step, gb = fr + step;
        int j = TR_Sweep(ga, gb, TR_NF, swf);
        fr = ga + (uint32_t)((uint64_t)(gb - ga) * j / (TR_NF - 1));
        trSwr = swf[j];
    }
    trF = trEdge < 0 ? fa : trEdge > 0 ? fb : fr;
    trTarget = f0;
}

static void DrawResonance(void)
{
    char l[48], r[32];
    uint32_t c = UI_TEXT2;
    LCD_FillRect(LCD_MakePoint(0, 204), LCD_MakePoint(479, 235), BackGrColor);
    if (!trF)
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, 16, 212, "Searching resonance...");
        return;
    }
    float dev = ((float)trF / (float)trTarget - 1.f) * 100.f; //écart en %
    if (trSwr > TR_NODIP || trDepth < 0.10f)
    {
        strcpy(l, "No clear dip");
        strcpy(r, "");
    }
    else
    {
        if (trEdge < 0)
            sprintf(l, "Resonance below %.3f MHz", trF / 1e6f);
        else if (trEdge > 0)
            sprintf(l, "Resonance above %.3f MHz", trF / 1e6f);
        else
            sprintf(l, "Resonance %.3f MHz, SWR %.2f", trF / 1e6f, trSwr);
        if (!trEdge && fabsf(dev) < TR_OK_PCT)
        {
            strcpy(r, "On frequency");
            c = UI_GOOD;
        }
        else
        {
            //la longueur électrique varie comme 1/f : résonance basse = antenne trop longue
            if (trEdge)
                sprintf(r, "%s > %.1f %%", trEdge < 0 ? "SHORTEN" : "LENGTHEN", fabsf(dev));
            else
                sprintf(r, "%s ~%.1f %%", dev < 0 ? "SHORTEN" : "LENGTHEN", fabsf(dev));
            c = UI_WARN;
        }
    }
    FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, 16, 212, l);
    if (r[0])
        FONT_Write_RightAlign(FONT_FRAN, c, BackGrColor, 280, 212, 463, r);
}

uint8_t AUDIO1=1;

void Tune_SWR_Proc(void){// -----------------------------------------------------------------------

    GPIO_PinState OUTGpio;
    char str[20];
    float vswrf, vswrf_old, SwrDiff;
    uint32_t vswLog=0, Timer;
    uint32_t vswr10, vsw_old, k=0;
    TEXTBOX_CTX_t SWR1_ctx;

    Tone=1;//tone on
    //2.4.5 : toneUp garde le choix fait lors de la dernière visite (Sound Down au démarrage)
    SWRLimit=1;
    setup_GPIO();// GPIO I Pin 2 for buzzer
    freqChg=0;
    rqExitSWR=false;
    SetColours();
    LCD_FillAll(BackGrColor);
    UI_Header("Tune SWR", UI_C_TUNE, 479); //2.3 (maquette)
    DrawTuneGauge(1.f);
    while(TOUCH_IsPressed());
    fxs=CFG_GetParam(CFG_PARAM_MEAS_F);
    fxkHzs=fxs/1000;
    ShowFr();
    TEXTBOX_InitContext(&SWR1_ctx);
    AUDIO1=1;
    trF = 0;
    DrawResonance();
    uint32_t trNext = 0; //2.4.2 : recherche de la résonance tout de suite
    vswrf_old = -1.f;

    tuneSwr = 1.f;
    last_TuneFreq = TuneToneFreq(1.f); //2.4.5 : était 400 Hz
    UB_TIMER2_Init_FRQ(last_TuneFreq); //100...1000 Hz
    UB_TIMER2_Start();

    //HW calibration menu

    //Changed Buttons Layout to Bitmap style for Users request
    //KD8CEC
    TEXTBOX_Append(&SWR1_ctx, (TEXTBOX_t*)tb_menuSWR);
    //TEXTBOX_DrawContext(&SWR1_ctx);

    /*
    FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, 6, 236, " Exit");
    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 92, 250, "Set frequency");
    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 182, 250, "Save snapshot ");
    */
    //Draw Bottom Menu (Main Menu)
    UI_HomeButton(0, 237, (0) + 79, (237) + 34); //2.3 : bouton Home commun (était imgbtn_home2)
    UI_EmptyBtn(80, 237, "Set Frequency"); //2.3 : couleur de famille (était imgbtn_empty2)
    FONT_Write(FONT_FRAN, TextColor, 0, 80 + 10, 237 + 10, "Set Frequency");
    LCD_DrawBitmap(LCD_MakePoint(280,237), imgbtn_empty2, imgbtn_empty2_size);
    LCD_DrawBitmap(LCD_MakePoint(380,237), imgbtn_empty2, imgbtn_empty2_size);
    DrawTuneButtonText();


    for(;;)
    {
        Sleep(0); //for autosleep to work
        if (TEXTBOX_HitTest(&SWR1_ctx))
        {
            if (rqExitSWR)
            {
                Tone=0;
                //UB_TIMER2_Init_FRQ(1000);
                rqExitSWR=false;
                GEN_SetMeasurementFreq(0);
                return;
            }

            if(freqChg==1)
            {
               ShowFr();
               freqChg=0;
            }
            if (fxkHzs * 1000 != trTarget) //2.4.2 : nouvelle fréquence visée
            {
                trF = 0;
                DrawResonance();
                trNext = 0;
            }
            Sleep(50);
        }

        //2.4.2 : résonance et sens de réglage, toutes les TR_PERIOD ms
        if ((int32_t)(HAL_GetTick() - trNext) >= 0)
        {
            TuneResonance(fxkHzs * 1000);
            trNext = HAL_GetTick() + TR_PERIOD;
            vswrf_old = -1.f; //force l'affichage complet
            k = 5;
        }

        k++;
        if(k>=5)
        {
            k=0;
            DSP_Measure(fxkHzs*1000, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
            vswrf = DSP_CalcVSWR(DSP_MeasuredZ());
            SwrDiff=vswrf_old-vswrf;
            if(SwrDiff<0)SwrDiff=-SwrDiff;

            if((SwrDiff>0.01*vswrf)){// Difference more than 3 %
                vswrf_old=vswrf;

                vswr10=10.0*vswrf;

                if(SWRLimit==2){
                    if(vswr10>20) Tone=1;
                    else Tone=0;
                }

                if(SWRLimit==3){
                    if(vswr10>30) Tone=1;
                    else Tone=0;
                }

                tuneSwr = vswrf;
                last_TuneFreq = TuneToneFreq(vswrf); //2.4.5 : sens au choix (Sound Down / Up)
                if(Tone==1)
                {
                    UB_TIMER2_Init_FRQ(last_TuneFreq); //100...1000 Hz
                    UB_TIMER2_Start();
                }
                else
                    UB_TIMER2_Stop();

                //2.3 (maquette) : grand chiffre coloré et jauge graduée
                if (vswrf > 99.f || isnan(vswrf))
                    strcpy(str, "99+");
                else
                    sprintf(str, "%.2f", vswrf);
                LCD_BeginFrame(); // 2.1
                LCD_FillRect(LCD_MakePoint(201, 44), LCD_MakePoint(479,115), BackGrColor);
                FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, 262, 52, "SWR");
                FONT_Write_RightAlign(FONT_BDIGITS, UI_SwrColor(vswrf), BackGrColor, 300, 62, 455, str);
                DrawTuneGauge(vswrf);
                DrawResonance(); //2.4.2
                LCD_EndFrame();
            }
        }
        Sleep(1);//5
    }
}

//================================================================================================
//BEGIN OF Multi SWR
//------------------------------------------------------------------------------------------------
#define BACK_COLOR UI_BAR //2.3 (maquette) : était LCD_RGB(30, 33, 42) /*2.3 maquette, Ã©tait (10,52,74)*/
#define HIGHLIGHT_TEXT LCD_RGB(255, 127, 39)
#define MULTISWR_LINEHEIGHT 41

#include "bitmaps/bitmaps.h"
#include "sdram_heap.h"

#define msMenus_Length   5
#define MENU_EXIT   0
#define MENU_SNAP   1
#define MENU_ANT0   2
#define MENU_PDOWN  3   //Probe Select Down
#define MENU_PUP    4   //Probe Select Up

const int msMenus[msMenus_Length][4] = {
#define RIGHT_MENU_TOP  90
//BOTTOM MENU
{0,   237,     0 + 80,    280},    //Exit
{80,  237,    80 + 100,   280},    //L / C
{180, 237,   180 + 100,   280},    //Screen Shot
{280, 237,   280 + 100,   280},    //Prior Probe
{380, 237,   380 + 100,   280},    //Next Probe

};

 #define XX0 230
 #define YY0 42

//2.4.5 : note de 1 à 5 étoiles par bande, d'après le pire ROS entre les bords de la bande
static uint8_t multiStars[5]; //0 = pas encore mesurée

static int SwrStars(float s)
{
    if (isnan(s) || s > 3.0f) return 1;
    if (s > 2.0f) return 2;
    if (s > 1.5f) return 3;
    if (s > 1.2f) return 4;
    return 5;
}

static void DrawStar(int cx, int cy, int r, LCDColor c, int filled)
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
        for (int a = 1; a < n; a++) //tri par insertion (10 points au plus)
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

static void DrawStars(int line)
{
    int y = YY0 + 22 + line * MULTISWR_LINEHEIGHT;
    LCD_FillRect(LCD_MakePoint(146, y - 7), LCD_MakePoint(220, y + 7), BackGrColor);
    int n = multiStars[line];
    if (n == 0 || multi_fr[line] == 0)
        return;
    static const float sw[6] = { 0, 4.f, 2.5f, 1.8f, 1.4f, 1.1f };
    LCDColor c = UI_SwrColor(sw[n]);
    for (int k = 0; k < 5; k++)
        DrawStar(158 + k * 14, y, 6, k < n ? c : UI_GRID2, k < n);
}

int TouchTest()
{
     if (TOUCH_Poll(&pt))
     {
         //Check Bottom Menu
         if (pt.y > 237)
         {
            return 99;
         }

        if(pt.x < (XX0 - 8))
        {   // select the pressed field:
            Beep(1);
            if(pt.y < YY0 + MULTISWR_LINEHEIGHT * 1) return 0;
            if(pt.y < YY0 + MULTISWR_LINEHEIGHT * 2) return 1;
            if(pt.y < YY0 + MULTISWR_LINEHEIGHT * 3) return 2;
            if(pt.y < YY0 + MULTISWR_LINEHEIGHT * 4) return 3;
            if(pt.y < YY0 + MULTISWR_LINEHEIGHT * 5) return 4;
        }
     }
     return -1;
 }


//Scan R-50 / X in +/- 200 kHz range around measurement frequency with 10 kHz step, to draw a small graph besides the measurement
static int8_t lastR;// WK
static int8_t lastX;
static int rMax;
static int xMax;
static bool reverse1;
static float complex z200[21] = { 0 };

int Scan200(uint8_t line, int index1)
{
    int touch;
    int32_t r;
    int32_t x;
    int8_t idx;
    int fq;// frequency in Hz
    if(multi_fr[line]==0) return -1;// nothing to do
    char tmpBuff[20];

    uint32_t lineOffset = MULTISWR_LINEHEIGHT * line;

    if(index1==0)
    {
        rMax=0;
        xMax=0;

        for(idx=0;idx<21;idx++)
        {
            fq = (int)multi_fr[line]*1000 + (idx - 10) * multi_bw[line]*50;
            touch=TouchTest();
            if(touch!=-1) return touch;

            if (fq > 0)
            {
                GEN_SetMeasurementFreq(fq);
                Sleep(2);
                DSP_Measure(fq, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
                z200[idx] = DSP_MeasuredZ();
                r = (int32_t)crealf(z200[idx]);
                if(r<0) r=-r;
                if(rMax<r)rMax=r;
                x = (int32_t)cimagf(z200[idx]);
                if(x<0) x=-x;
                if(x>1000)x=1000;
                if(xMax<x) xMax=x;
            }
        }
        if(rMax<100)rMax=100;
        if(xMax<100)xMax=100;
        {   //2.4.5 : étoiles d'après le pire ROS de la bande
            float worst = 1.f;
            for (idx = 0; idx < 21; idx++)
            {
                if ((int)multi_fr[line] * 1000 + (idx - 10) * (int)multi_bw[line] * 50 <= 0)
                    continue;
                float s = DSP_CalcVSWR(z200[idx]);
                if (isnan(s) || s > worst)
                    worst = isnan(s) ? 99.f : s;
            }
            multiStars[line] = SwrStars(worst);
        }
        r=(int32_t)((crealf(z200[0])-50.0)*20.0/rMax);
        //if(r<0) r=-r;
        //if(r>40) r=40;
        if(r>16) r=16;
        if(r<-16) r=-16;

        lastR=r;
        x=(int32_t)((cimagf(z200[0]))*16.0/xMax);
        if(x>16)x=16;
        if(x<-16) x=-16;
        lastX=x;
        r=(int32_t)(crealf(z200[10]));
        if(r>999) r=999;
        x=(int32_t)(cimagf(z200[10]));
        if(x>999) x=999;
        if(x<-999) x=-999;

        //LCD_FillRect((LCDPoint){XX0+137, YY0 + lineOffset}, (LCDPoint){XX0+210, YY0 + 29 + lineOffset}, BackGrColor);

        /*
        FONT_Print(FONT_FRAN, HIGHLIGHT_TEXT, BackGrColor, XX0+138, 35 + lineOffset, " %u Ohm", r);// r
        FONT_Print(FONT_FRAN, Color1, BackGrColor, XX0+138, 55 + lineOffset, "%d *j Ohm", x);// x
        */
        LCD_BeginFrame(); // 2.1
        LCD_FillRect((LCDPoint){XX0+137, YY0 - 8 + lineOffset}, (LCDPoint){479, YY0 + 29 + lineOffset}, BackGrColor); //2.3 : efface aussi le haut du texte

        sprintf(tmpBuff, "%u Ohm", r);
        FONT_Write_RightAlign(FONT_FRAN, HIGHLIGHT_TEXT, BackGrColor, 375, 35 + lineOffset, 450, tmpBuff);

        sprintf(tmpBuff, "%d *j Ohm", x);
        FONT_Write_RightAlign(FONT_FRAN, Color1, BackGrColor, 375, 52 + lineOffset, 450, tmpBuff);
        //FONT_Write(FONT_FRAN, Color1, BackGrColor, 375, 52 + lineOffset, tmpBuff);


        LCD_FillRect((LCDPoint){XX0-5, YY0-10  + lineOffset}, (LCDPoint){XX0+135, YY0 + 29 + lineOffset}, BackGrColor);
//        BSP_LCD_SelectLayer(BSP_LCD_GetActiveLayer());
        //2.3 (maquette) : cadre arrondi discret, axes fins
        LCD_FillRoundRect(LCD_MakePoint(XX0-5, YY0-9+lineOffset), LCD_MakePoint(XX0+135, YY0 + 29 + lineOffset), 5, UI_CARD);
        LCD_HLine(LCD_MakePoint(XX0-2, YY0+10+lineOffset), 135, UI_GRID2);
        LCD_VLine(LCD_MakePoint(XX0+70, YY0-6+lineOffset), 33, UI_GRID2);
        DrawStars(line); //2.4.5
        LCD_EndFrame();
    }
    else
    {
        touch=TouchTest();
        if(touch!=-1) return touch;
        r=(int)((crealf(z200[index1])-50.0) * 20.0 / rMax);// -50.0
        //if(r<0) r=-r;
        //if(r > 40) r=40;
        //if(r > 30) r=30;
        if(r>16) r=16;
        if(r<-16) r=-16;


        x=(int)((cimagf(z200[index1]))*16.0/xMax);
        if(x>16)x=16;
        if(x<-16) x=-16;

        if(index1!=0){
            if(reverse1){
                LCD_LineAA(XX0+index1*6, YY0+10+lineOffset-lastR, XX0+index1*6+6, YY0+10+lineOffset-r, HIGHLIGHT_TEXT, 2.2f); //2.3 : trait lisse
            }

            LCD_LineAA(XX0+index1*6, YY0+10+lineOffset-lastX, XX0+index1*6+6, YY0+10+lineOffset-x, Color1, 2.2f); //2.3 : trait lisse

            if(!reverse1){
                LCD_LineAA(XX0+index1*6, YY0+10+lineOffset-lastR, XX0+index1*6+6, YY0+10+lineOffset-r, HIGHLIGHT_TEXT, 2.2f); //2.3 : trait lisse
            }
            lastR=r;
            lastX=x;
        }
    }
    return -1;
}


char str[6];
int i;

uint32_t freqx;// kHz

int ShowFreq(int indx)
{
    uint32_t dp;
    uint32_t mhz;
    uint32_t bw1;
    char tmpBuff[20];

    if(indx > 4) return -1;

    uint32_t lineOffset = MULTISWR_LINEHEIGHT * indx;
    freqx=multi_fr[indx];
    bw1=multi_bw[indx];

    dp = (freqx % 1000) ;
    mhz = freqx / 1000;

    LCD_FillRect((LCDPoint){2, YY0-9+lineOffset}, (LCDPoint){XX0-6, YY0 + 30 + lineOffset}, BackGrColor);
    LCD_Rectangle((LCDPoint){2, YY0-9+ lineOffset}, (LCDPoint){XX0-8, YY0 + 30 + lineOffset}, LCD_BLACK);

    if(freqx == 0)
    {
        LCD_FillRect((LCDPoint){2, YY0-9+lineOffset}, (LCDPoint){480, YY0 + 30 + lineOffset}, BackGrColor);
        LCD_Rectangle((LCDPoint){2, YY0-9+lineOffset}, (LCDPoint){XX0-8, YY0 + 29 + lineOffset}, TextColor);
        return -1;
    }

    LCD_FillRect((LCDPoint){XX0+230, YY0+5 + lineOffset}, (LCDPoint){XX0+288, YY0 + 20 + lineOffset}, BackGrColor);// clear bandwidth

    sprintf(tmpBuff, "%u.%03u", mhz, dp);
    FONT_Write_RightAlign(FONT_FRANBIG, TextColor, BackGrColor, 4, YY0 - 10 + lineOffset, 135, tmpBuff);

    sprintf(tmpBuff, "+-%u KHz", bw1/2);
    //FONT_Print(FONT_FRAN, LCD_RGB(77, 77, 77), 0, 50, YY0 + 15 + lineOffset, "+-%u k", bw1/2);// bandwidth
    FONT_Write_RightAlign(FONT_FRAN, LCD_RGB(77, 77, 77), 0, 4, YY0 + 15 + lineOffset, 135, tmpBuff);

    return indx;
}

void ShowResult(int indx)
{
    float VSWR;
    float complex z0;

    // 2.1 : mesure d'abord, puis ligne redessinÃ©e d'un coup (avant, la valeur du ROS restait
    // effacÃ©e pendant toute la mesure)
    if ((indx > 4) || (multi_fr[indx] == 0))
    {
        ShowFreq(indx); // efface la ligne vide
        return;
    }
    freqx = multi_fr[indx];
    GEN_SetMeasurementFreq(multi_fr[indx]*1000);
    Sleep(10);
    DSP_Measure(freqx*1000, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
    z0 = DSP_MeasuredZ();
    VSWR = DSP_CalcVSWR(z0);
    if(VSWR>99.0)
        sprintf(str, "%.0f", VSWR);
    else
        sprintf(str, "%.1f", VSWR);

    LCD_BeginFrame();
    ShowFreq(indx);
    FONT_Write_RightAlign(FONT_FRANBIG, UI_SwrColor(VSWR), BackGrColor, 145, YY0 - 10 + indx * MULTISWR_LINEHEIGHT, 210, str); //2.3 : ROS coloré
    DrawStars(indx); //2.4.5 : dernière note, mise à jour après le balayage de la bande
    LCD_EndFrame();
}


void SetFreAndBandByAntennaIndex(uint32_t antIndex)
{
    //Display Antenna Index
    char tmpBuff[10];
    sprintf(tmpBuff, "ANT:%d", antIndex + 1);
    LCD_FillRect((LCDPoint){380,0}, (LCDPoint){478,29}, BACK_COLOR);
    FONT_Write(FONT_FRANBIG, TextColor, 0, 380, 0, tmpBuff);
    memset(multiStars, 0, sizeof(multiStars)); //2.4.5 : autre antenne, notes à refaire

    if (antIndex == 0)
    {
        multi_fr[0]=CFG_GetParam(CFG_PARAM_MULTI_F1);//  in kHz
        multi_fr[1]=CFG_GetParam(CFG_PARAM_MULTI_F2);
        multi_fr[2]=CFG_GetParam(CFG_PARAM_MULTI_F3);//  in kHz
        multi_fr[3]=CFG_GetParam(CFG_PARAM_MULTI_F4);//  in kHz
        multi_fr[4]=CFG_GetParam(CFG_PARAM_MULTI_F5);//  in kHz
        multi_bwNo[0]=CFG_GetParam(CFG_PARAM_MULTI_BW1);
        multi_bwNo[1]=CFG_GetParam(CFG_PARAM_MULTI_BW2);
        multi_bwNo[2]=CFG_GetParam(CFG_PARAM_MULTI_BW3);
        multi_bwNo[3]=CFG_GetParam(CFG_PARAM_MULTI_BW4);
        multi_bwNo[4]=CFG_GetParam(CFG_PARAM_MULTI_BW5);
    }
    else
    {
        antIndex--; //for decrease offset
        multi_fr[0]=CFG_GetParam(CFG_PARAM_MULTI_2F1 + antIndex * 10);
        multi_fr[1]=CFG_GetParam(CFG_PARAM_MULTI_2F2 + antIndex * 10);
        multi_fr[2]=CFG_GetParam(CFG_PARAM_MULTI_2F3 + antIndex * 10);
        multi_fr[3]=CFG_GetParam(CFG_PARAM_MULTI_2F4 + antIndex * 10);
        multi_fr[4]=CFG_GetParam(CFG_PARAM_MULTI_2F5 + antIndex * 10);
        multi_bwNo[0]=CFG_GetParam(CFG_PARAM_MULTI_2BW1 + antIndex * 10);
        multi_bwNo[1]=CFG_GetParam(CFG_PARAM_MULTI_2BW2 + antIndex * 10);
        multi_bwNo[2]=CFG_GetParam(CFG_PARAM_MULTI_2BW3 + antIndex * 10);
        multi_bwNo[3]=CFG_GetParam(CFG_PARAM_MULTI_2BW4 + antIndex * 10);
        multi_bwNo[4]=CFG_GetParam(CFG_PARAM_MULTI_2BW5 + antIndex * 10);
    }

    if(multi_bwNo[0]>=5)
        multi_bw[0]=BSVALUES[multi_bwNo[0]];//  in kHz
    else  multi_bw[0] = 0;
    if(multi_bwNo[1]>=5)
        multi_bw[1]=BSVALUES[multi_bwNo[1]];//  in kHz
    else  multi_bw[1] = 0;
    if(multi_bwNo[2]>=5)
        multi_bw[2]=BSVALUES[multi_bwNo[2]];//  in kHz
    else  multi_bw[2] = 0;
    if(multi_bwNo[3]>=5)
        multi_bw[3]=BSVALUES[multi_bwNo[3]];//  in kHz
    else  multi_bw[3] = 0;
    if(multi_bwNo[4]>=5)
        multi_bw[4]=BSVALUES[multi_bwNo[4]];//  in kHz
    else  multi_bw[4] = 0;
}

void DrawMultiSWRMenus()
{
    //Bottom Menu
    UI_HomeButton(msMenus[MENU_EXIT   ][BUTTON_LEFT], msMenus[MENU_EXIT   ][BUTTON_TOP], (msMenus[MENU_EXIT   ][BUTTON_LEFT]) + 79, (msMenus[MENU_EXIT   ][BUTTON_TOP]) + 34); //2.3 : bouton Home commun (était imgbtn_home2)
    UI_EmptyBtn(msMenus[MENU_SNAP   ][BUTTON_LEFT], msMenus[MENU_SNAP   ][BUTTON_TOP], "Snapshot"); //2.3 : couleur de famille (était imgbtn_empty2)
    UI_EmptyBtn(msMenus[MENU_ANT0   ][BUTTON_LEFT], msMenus[MENU_ANT0   ][BUTTON_TOP], "Antenna 1"); //2.3 : couleur de famille (était imgbtn_empty2)
    UI_EmptyBtn(msMenus[MENU_PDOWN  ][BUTTON_LEFT], msMenus[MENU_PDOWN  ][BUTTON_TOP], "Antenna Prior"); //2.3 : couleur de famille (était imgbtn_empty2)
    UI_EmptyBtn(msMenus[MENU_PUP    ][BUTTON_LEFT], msMenus[MENU_PUP    ][BUTTON_TOP], "Antenna Next"); //2.3 : couleur de famille (était imgbtn_empty2)

    //Draw Text on Empty Button
    FONT_Write(FONT_FRAN, TextColor, 0, msMenus[MENU_SNAP][BUTTON_LEFT] + 10, msMenus[MENU_SNAP][BUTTON_TOP] + 10, "Snapshot");
    FONT_Write(FONT_FRAN, TextColor, 0, msMenus[MENU_ANT0][BUTTON_LEFT] + 10, msMenus[MENU_ANT0][BUTTON_TOP] + 10, "Antenna 1");
    FONT_Write(FONT_FRAN, TextColor, 0, msMenus[MENU_PDOWN][BUTTON_LEFT] + 10, msMenus[MENU_PDOWN][BUTTON_TOP] + 10, "Antenna Prior");
    FONT_Write(FONT_FRAN, TextColor, 0, msMenus[MENU_PUP][BUTTON_LEFT] + 10, msMenus[MENU_PUP][BUTTON_TOP] + 10, "Antenna Next");
}

static void save_MultiSwrSnapShot(void)
{
    char* fname = 0;
    Date_Time_Stamp();

    fname = SCREENSHOT_SelectFileName();

    if(strlen(fname)==0) return;

    SCREENSHOT_DeleteOldest();
    if (CFG_GetParam(CFG_PARAM_SCREENSHOT_FORMAT))
        SCREENSHOT_SavePNG(fname);
    else
        SCREENSHOT_Save(fname);

    Sleep(500);
    SCREENSHOT_ClearStamp(); //2.4.5
    DrawMultiSWRMenus();
}


void MultiSWR_Proc(void){// WK ******************************************************************************
    int redrawRequired = 0;
    int touch;
    int fx;// in kHz
    uint32_t activeLayer;
    int i,j;

    while(TOUCH_IsPressed());
    SetColours();
    reverse1=true;

    LCD_FillAll(BackGrColor);
    LCD_FillRect((LCDPoint){0,0}, (LCDPoint){478,29}, BACK_COLOR);

    LCD_FillRect((LCDPoint){0,0}, (LCDPoint){3,29}, LCD_RGB(103, 58, 183)); //2.3 (maquette) : en-tête au thème
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 100, 7, "MHz");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 175, 7, "SWR");
    FONT_Write(FONT_FRAN, HIGHLIGHT_TEXT, 0, 255, 7, "R");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 266, 7, "/");
    FONT_Write(FONT_FRAN, Color1, 0, 274, 7, "X");

    SetFreAndBandByAntennaIndex(CFG_GetParam(CFG_PARAM_MULTI_ANT));
    DrawMultiSWRMenus();


    for(j=0;j<=4;j++){
        ShowFreq(j);// show stored frequencies and bandwidths
    }
    Sleep(500);

    for(;;)
    {
        for(j=0;j<5;j++)
        {
            if(j==0) reverse1=!reverse1;
            ShowResult(j);

            for(i=0;i<21;i++)
            {
                touch = TouchTest(); //if all fr[i]==0
                if(touch==-1) touch = Scan200(j,i);   // no touch

                //Check Bottom Menu
                //Check Bottom Menus
                if (TOUCH_Poll(&pt))
                {
                    int touchIndex = GetTouchIndex(pt, msMenus, msMenus_Length);
                    //int fChanged = 0;

                    //Play Beep
                    if (touchIndex != -1)
                    {
                        TRACK_Beep(1);
                        while(TOUCH_IsPressed());
                    }

                    if (touchIndex == MENU_EXIT)    //EXIT
                    {
                       LCD_FillAll(BackGrColor);
                       Sleep(100);
                       CFG_Flush();
                       return;
                    }
                    else if (touchIndex == MENU_SNAP)
                    {
                        save_MultiSwrSnapShot();
                    }
                    else if (touchIndex == MENU_ANT0)
                    {
                        uint32_t tmpIndex = 0;
                        CFG_SetParam(CFG_PARAM_MULTI_ANT, tmpIndex);
                        CFG_Flush();
                        SetFreAndBandByAntennaIndex(CFG_GetParam(CFG_PARAM_MULTI_ANT));
                    }
                    else if (touchIndex == MENU_PDOWN)    //Antenna Down
                    {
                        uint32_t tmpIndex = CFG_GetParam(CFG_PARAM_MULTI_ANT);
                        if (tmpIndex == 0)
                            tmpIndex = 4;
                        else
                            tmpIndex--;

                        CFG_SetParam(CFG_PARAM_MULTI_ANT, tmpIndex);
                        CFG_Flush();
                        SetFreAndBandByAntennaIndex(CFG_GetParam(CFG_PARAM_MULTI_ANT));
                    }
                    else if (touchIndex == MENU_PUP)    //Antenna Up
                    {
                        uint32_t tmpIndex = CFG_GetParam(CFG_PARAM_MULTI_ANT);
                        if (tmpIndex == 4)
                            tmpIndex = 0;
                        else
                            tmpIndex++;

                        CFG_SetParam(CFG_PARAM_MULTI_ANT, tmpIndex);
                        CFG_Flush();
                        SetFreAndBandByAntennaIndex(CFG_GetParam(CFG_PARAM_MULTI_ANT));
                    }
                }   //end of Touch Poll


                if(touch >= 0 && touch < 10 ){// new manual frequency input (touch = line 1..5
                    //fx=GetFrequency(multi_fr[touch]);// manual frequency input
                    span = 6;
                    fx = GetFrequency(14000);// manual frequency input
                    multi_fr[touch] = fx;
                    multi_bwNo[touch] = span;
                    multi_bw[touch] = BSVALUES[span];
                    multiStars[touch] = 0; //2.4.5 : nouvelle bande, note à refaire

                    uint32_t antIndex = CFG_GetParam(CFG_PARAM_MULTI_ANT);
                    switch (touch){
                        case 0:
                            //because of different start offset CFG_PARAM_MULTI_F1 with CFG_PARAM_MULTI_2F1
                            if (antIndex == 0)
                            {
                                CFG_SetParam(CFG_PARAM_MULTI_F1, fx);
                                CFG_SetParam(CFG_PARAM_MULTI_BW1, span);
                            }
                            else
                            {
                                antIndex--; //for decrease offset
                                CFG_SetParam(CFG_PARAM_MULTI_2F1 + (10 * antIndex), fx);
                                CFG_SetParam(CFG_PARAM_MULTI_2BW1 + (10 * antIndex), span);
                            }

                            break;
                        case 1:
                            if (antIndex == 0)
                            {
                                CFG_SetParam(CFG_PARAM_MULTI_F2, fx);
                                CFG_SetParam(CFG_PARAM_MULTI_BW2, span);
                            }
                            else
                            {
                                antIndex--; //for decrease offset
                                CFG_SetParam(CFG_PARAM_MULTI_2F2 + (10 * antIndex), fx);
                                CFG_SetParam(CFG_PARAM_MULTI_2BW2 + (10 * antIndex), span);
                            }
                            break;
                        case 2:
                            if (antIndex == 0)
                            {
                                CFG_SetParam(CFG_PARAM_MULTI_F3, fx);
                                CFG_SetParam(CFG_PARAM_MULTI_BW3, span);
                            }
                            else
                            {
                                antIndex--; //for decrease offset
                                CFG_SetParam(CFG_PARAM_MULTI_2F3 + (10 * antIndex), fx);
                                CFG_SetParam(CFG_PARAM_MULTI_2BW3 + (10 * antIndex), span);
                            }
                            break;

                        case 3:
                            if (antIndex == 0)
                            {
                                CFG_SetParam(CFG_PARAM_MULTI_F4, fx);
                                CFG_SetParam(CFG_PARAM_MULTI_BW4, span);
                            }
                            else
                            {
                                antIndex--; //for decrease offset
                                CFG_SetParam(CFG_PARAM_MULTI_2F4 + (10 * antIndex), fx);
                                CFG_SetParam(CFG_PARAM_MULTI_2BW4 + (10 * antIndex), span);
                            }
                            break;
                        case 4:
                            if (antIndex == 0)
                            {
                                CFG_SetParam(CFG_PARAM_MULTI_F5, fx);
                                CFG_SetParam(CFG_PARAM_MULTI_BW5, span);
                            }
                            else
                            {
                                antIndex--; //for decrease offset
                                CFG_SetParam(CFG_PARAM_MULTI_2F5 + (10 * antIndex), fx);
                                CFG_SetParam(CFG_PARAM_MULTI_2BW5 + (10 * antIndex), span);
                            }
                            break;
                    }

                    ShowFreq(touch);// show new frequency and bandwidth
                    if(j<0) j=0;
                    break;
                }

            }
        }
    }
}

//================================================================================================
//END OF Multi SWR
//------------------------------------------------------------------------------------------------

void DrawLoadStoreStatus(void);

void DrawFootText(void){
    TEXTBOX_DrawContext(&SWR1);
    UI_Button(0, 100, 25, 28, "<", FONT_FRAN, UI_BTN); //2.3 (maquette) : mêmes zones, boutons arrondis
    UI_Button(0, 132, 25, 28, ">", FONT_FRAN, UI_BTN);

    //2.3 : une seule barre (plus de pages Menu1 / Menu2)
    TEXTBOX_SetText(&SWR1, 4, loglog ? "LogLog" : "Log");
    DrawLoadStoreStatus();
    //2.4.5 : cadre gris clair quand une référence est figée
    {
        LCDColor rc = RefShown() ? UI_ACCENT : BackGrColor;
        LCD_RoundRect(LCD_MakePoint(0, 66), LCD_MakePoint(24, 94), 6, rc);
        LCD_RoundRect(LCD_MakePoint(1, 67), LCD_MakePoint(23, 93), 5, rc);
    }

}

void ZoomMinus(void){
    if(span>0)
    {
        span--;
        redrawRequired = 1;
    }
}
void ZoomPlus(void){
    if(span<BS1000M)// DL8MBY
    {
        span++;
        redrawRequired = 1;
    }
}

void SWR_Exit0(void){//                     Button 0
    rqExitSWR=true;// exit program
}

void Store(void){//             Button 2
    int k;
    autofast=0;

    if(Switch==0)
    {
        if (memMode == MEMMODE_LOAD)
        {
            //Change to Store Mode
            if(isMeasured == 1)
            {
                Saving=1;
                isStored=1;
                memMode = MEMMODE_STORE;
            }
        }
        else
        {
            //Change to Load Mode
            memMode = MEMMODE_LOAD;
        }
    }
    DrawLoadStoreStatus();
    redrawRequired = 1;
}

void DiagType(void){//                      Button3
int k;
    autofast=0;
    // toggle Diagram Type
    if (grType == GRAPH_VSWR)
        grType = GRAPH_VSWR_Z;
    else if (grType == GRAPH_VSWR_Z)
        grType = GRAPH_VSWR_RX;
    else if (grType == GRAPH_VSWR_RX)
        grType = GRAPH_RX;
    else if ((grType == GRAPH_RX) && (CFG_GetParam(CFG_PARAM_S11_SHOW) == 1))
        grType = GRAPH_S11;
    else if ((grType == GRAPH_RX) && (CFG_GetParam(CFG_PARAM_S11_SHOW) == 0))
        grType = GRAPH_SMITH;
    else if (grType == GRAPH_S11)
        grType = GRAPH_SMITH;
    else
        grType = GRAPH_VSWR;
    redrawRequired = 1;

}

void Save_Snap(void){// Save Snap             Button4
    autofast=0;
    save_snapshot();
}

void Auto_Fast(void){// Auto(fast)            Button5
    if(Switch==0){
        if(autofast==0){
            autofast = 1;
        }
        else {
            autofast=0;
        }
    }
    else if(Switch==1){
        if(loglog==0) loglog=1;
        else loglog=0;
    redrawRequired=1;
    }
}

//Use by Frequency Sweep Measurement
void Frequency(void){
    FreqkHz=f1/1000;
    if(PanFreqWindow(&FreqkHz, &span)) {
        //Span or frequency has been changed
        f1=1000*FreqkHz;
        isMeasured = 0;
    }
    redrawRequired = 1;
}

void Scan(void){// Scan  or  Frequency        Button6

    if((Switch==0)){
        if (0 == autofast) {
            FONT_Write(FONT_FRANBIG, LCD_RED, LCD_BLACK, 180, 100, "  Scanning...  ");
            ScanRX(0);
            AutoCursor(1);
        }
        else  {
            autofast = 0;
        }

        redrawRequired = 1;
    }
    else{
       Frequency();
    }
}

//Save Measure data to uSD Card by KD8CEC
static void StoreRXP(uint8_t memoryIndex, float complex * loadMemSpace)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];
    uint32_t tmpHeader[100] = { 0 };        //TempHeader

    sprintf(path, "%s/rx%03d.yhw", g_aa_dir, memoryIndex);
    f_mkdir(g_aa_dir);
    res = f_open(&fp, path, FA_WRITE | FA_CREATE_ALWAYS);
    if (FR_OK != res)
        CRASHF("Failed to open file %s for write: error %d", path, res);
    UINT bw;

    //Write Header
    tmpHeader[0]=57;    //magic
    tmpHeader[1] = modstrw;
    tmpHeader[2] = f1;
    tmpHeader[3] = span;

    //just use before reboot
    RXPHeader[memoryIndex][0] = tmpHeader[1];
    RXPHeader[memoryIndex][1] = tmpHeader[2];
    RXPHeader[memoryIndex][2] = tmpHeader[3];

    uint32_t loadLength = sizeof(uint32_t) * (RX_FILE_HEADER_LEN);
    res = f_write(&fp, tmpHeader, loadLength, &bw);

    if (FR_OK != res || bw != loadLength)
        CRASHF("Failed to write Header %s: error %d", path, res);

    loadLength = sizeof(float complex) * (WWIDTH+1);
    res = f_write(&fp, loadMemSpace, loadLength, &bw);

    if (FR_OK != res || bw != loadLength)
        CRASHF("Failed to write Data %s: error %d", path, res);
    f_close(&fp);
}

//Load Stored File
uint8_t LoadRXP(uint8_t memoryIndex, float complex * loadMemSpace)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];
    uint32_t tmpHeader[100] = { 0 };        //TempHeader

    sprintf(path, "%s/rx%03d.yhw", g_aa_dir, memoryIndex);
    res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);

    if (FR_OK != res)
    {
        return 1;
    }

    //Read Header
    UINT br =  0;
    uint32_t loadLength = sizeof(uint32_t) * (RX_FILE_HEADER_LEN);
    res = f_read(&fp, tmpHeader, loadLength, &br);

    if (FR_OK != res || (loadLength != br))
    {
        f_close(&fp);
        return 2;
    }

    //Read Data
    loadLength = sizeof(float complex) * (WWIDTH+1);
    res = f_read(&fp, loadMemSpace, loadLength, &br);
    f_close(&fp);

    if (FR_OK != res || (loadLength != br))
    {
        return 2;
    }

    /*
    modstrw = tmpHeader[1];
    f1 = tmpHeader[2];
    span = tmpHeader[3];
    */
    //memoryIndex = 1 ~ 10; 0 is current if need
    RXPHeader[memoryIndex][0] = tmpHeader[1];
    RXPHeader[memoryIndex][1] = tmpHeader[2];
    RXPHeader[memoryIndex][2] = tmpHeader[3];

    return 0;
}


void Mem1(void){//                                  M1
    if (memMode == MEMMODE_LOAD && isM1Loaded)
    {
        //Load Data
        memcpy(values, SavedValues1, (WWIDTH+1)*8);

        modstrw = RXPHeader[1][0];
        f1 = RXPHeader[1][1];
        span = RXPHeader[1][2];
        isMeasured = 1;
        AutoCursor(1); //2.4.2
        redrawRequired = 1;
    }

    if (memMode == MEMMODE_STORE && isMeasured)
    {
        memcpy(SavedValues1, values, (WWIDTH+1)*8);
        LCD_Rectangle(LCD_MakePoint(454, 100), LCD_MakePoint(479, 125),0xffff0000);//  Red
        StoreRXP(1, SavedValues1);
        isM1Loaded = 1;
    }

    while(TOUCH_IsPressed());
    DrawLoadStoreStatus();
}

void Mem2(void){//                                  M2
    if (memMode == MEMMODE_LOAD && isM2Loaded)
    {
        //Load Data
        memcpy(values, SavedValues2, (WWIDTH+1)*8);

        modstrw = RXPHeader[2][0];
        f1 = RXPHeader[2][1];
        span = RXPHeader[2][2];
        isMeasured = 1;
        AutoCursor(1); //2.4.2
        redrawRequired = 1;
    }

    if (memMode == MEMMODE_STORE && isMeasured)
    {
        memcpy(SavedValues2, values, (WWIDTH+1)*8);
        LCD_Rectangle(LCD_MakePoint(454, 100), LCD_MakePoint(479, 125),0xffff0000);//  Red
        StoreRXP(2, SavedValues2);
        isM2Loaded = 1;
    }
    while(TOUCH_IsPressed());
    DrawLoadStoreStatus();
}

void Mem3(void){//                                      M3
    if (memMode == MEMMODE_LOAD && isM3Loaded)
    {
        //Load Data
        memcpy(values, SavedValues3, (WWIDTH+1)*8);

        modstrw = RXPHeader[3][0];
        f1 = RXPHeader[3][1];
        span = RXPHeader[3][2];
        isMeasured = 1;
        AutoCursor(1); //2.4.2
        redrawRequired = 1;
    }

    if (memMode == MEMMODE_STORE && isMeasured)
    {
        memcpy(SavedValues3, values, (WWIDTH+1)*8);
        LCD_Rectangle(LCD_MakePoint(454, 100), LCD_MakePoint(479, 125),0xffff0000);//  Red
        StoreRXP(3, SavedValues3);
        isM3Loaded = 1;
    }

    while(TOUCH_IsPressed());
    DrawLoadStoreStatus();
}


static void DrawHelp(void)
{
    FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, 160,  20, "Tap here to set F and Span");
    FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, 160, 110, "Tap here to change graph type");
}

//2.3 : barre du bas sur une ligne, boutons de 34 px (Home + « ? », puis 6 boutons de 62 px)
#define SWB_Y 238
#define SWB_H 33
#define SWB_W 61
#define SWB_X(i) (92 + (i) * 65)
//2.4.5 : Ref fige la courbe à l'écran (grise) ; un second appui l'efface
static void Ref_Btn(void)
{
    autofast = 0;
    if (RefShown()) //une référence d'une autre plage est remplacée, pas effacée
        refValid = 0;
    else if (isMeasured)
    {
        memcpy(refValues, values, sizeof(refValues));
        refF1 = f1;
        refSpan = span;
        refCenter = CFG_GetParam(CFG_PARAM_PAN_CENTER_F);
        refValid = 1;
    }
    redrawRequired = 1;
}
static void Log_Btn(void)
{
    autofast = 0;
    loglog = !loglog;
    redrawRequired = 1;
}
static const TEXTBOX_t tb_PANVSWR[] = {
   (TEXTBOX_t){ .x0 = 0, .y0 = SWB_Y, .text = "Home", .font = FONT_FRAN, .width = 89, .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = LCD_RED, .cb = (void(*)(void))SWR_Exit0, .cbparam = 1,.next = (void*)&tb_PANVSWR[1]},
   (TEXTBOX_t){.x0 = SWB_X(0), .y0 = SWB_Y, .text = "Scan", .font = FONT_FRAN,.width = SWB_W, .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Scan , .cbparam = 1, .next = (void*)&tb_PANVSWR[2] },
   (TEXTBOX_t){.x0 = SWB_X(1), .y0 = SWB_Y, .text ="Auto", .font = FONT_FRAN,.width = SWB_W, .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Auto_Fast, .cbparam = 1, .next = (void*)&tb_PANVSWR[3] },
   (TEXTBOX_t){.x0 = SWB_X(2), .y0 = SWB_Y, .text ="Type", .font = FONT_FRAN,.width = SWB_W, .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = DiagType , .cbparam = 1, .next = (void*)&tb_PANVSWR[4] },
   (TEXTBOX_t){.x0 = SWB_X(3), .y0 = SWB_Y, .text ="Log", .font = FONT_FRAN,.width = SWB_W, .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Log_Btn , .cbparam = 1, .next = (void*)&tb_PANVSWR[5] },
   (TEXTBOX_t){.x0 = SWB_X(4), .y0 = SWB_Y, .text ="Load", .font = FONT_FRAN,.width = SWB_W, .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Store , .cbparam = 1, .next = (void*)&tb_PANVSWR[6] },
   (TEXTBOX_t){.x0 = SWB_X(5), .y0 = SWB_Y, .text ="Snap", .font = FONT_FRAN,.width = 479 - SWB_X(5), .height = SWB_H, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Save_Snap , .cbparam = 1, .next = (void*)&tb_PANVSWR[7] },
   (TEXTBOX_t){.x0 = 0, .y0 = 181, .text = "Z-", .font = FONT_FRAN,.width = 24, .height = 25, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = ZoomMinus , .cbparam = 1, .next = (void*)&tb_PANVSWR[8] },
   (TEXTBOX_t){.x0 = 454, .y0 = 181, .text = "Z+", .font = FONT_FRAN,.width = 24, .height = 25, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = ZoomPlus , .cbparam = 1, .next = (void*)&tb_PANVSWR[9] },
   (TEXTBOX_t){.x0 = 454, .y0 = 100, .text ="M1", .font = FONT_FRAN,.width = 24, .height = 25, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Mem1 , .cbparam = 1, .next = (void*)&tb_PANVSWR[10] },
   (TEXTBOX_t){.x0 = 454, .y0 = 127, .text ="M2", .font = FONT_FRAN,.width = 24, .height = 25, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Mem2 , .cbparam = 1, .next = (void*)&tb_PANVSWR[11] },
   (TEXTBOX_t){.x0 = 454, .y0 = 154, .text ="M3", .font = FONT_FRAN,.width = 24, .height = 25, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Mem3 , .cbparam = 1, .next = (void*)&tb_PANVSWR[12] },
   (TEXTBOX_t){.x0 = 0, .y0 = 66, .text ="Ref", .font = FONT_FRAN,.width = 24, .height = 28, .center = 1,
                 .border = 1, .fgcolor = M_FGCOLOR, .bgcolor = M_BGCOLOR, .cb = Ref_Btn , .cbparam = 1, },

};

//Stored and Load using SD-Card by KD8CEC
//ianlee
#define LOAD_EMPTY      LCD_GRAY
#define LOAD_EXISTS     LCD_BLUE
#define STORE_EMPTY     LCD_YELLOW
#define STORE_EXISTS    LCD_RED

void DrawLoadStoreStatus()
{
    //if (Switch != 0)
    //    return;

    if (memMode == MEMMODE_LOAD)  //Load
    {
        TEXTBOX_SetText(&SWR1,5,"Load");

    }
    else
    {
        TEXTBOX_SetText(&SWR1,5,"Store");
        LCD_RoundRect(LCD_MakePoint(SWB_X(4), SWB_Y), LCD_MakePoint(SWB_X(4) + SWB_W, SWB_Y + SWB_H), 6, LCD_RED);//  Red
    }

    TEXTBOX_SetText(&SWR1,9,"M1");
    TEXTBOX_SetText(&SWR1,10,"M2");
    TEXTBOX_SetText(&SWR1,11,"M3");

    int memoryDrawColor = 0;

    if (memMode == MEMMODE_LOAD)
    {
        memoryDrawColor = isM1Loaded ? LOAD_EXISTS : LOAD_EMPTY;
    }
    else
    {
        memoryDrawColor = isM1Loaded ? STORE_EXISTS : STORE_EMPTY;
    }

    LCD_Rectangle(LCD_MakePoint(454, 100), LCD_MakePoint(478, 125), memoryDrawColor);//  Red

    if (memMode == MEMMODE_LOAD)
    {
        memoryDrawColor = isM2Loaded ? LOAD_EXISTS : LOAD_EMPTY;
    }
    else
    {
        memoryDrawColor = isM2Loaded ? STORE_EXISTS : STORE_EMPTY;
    }

    LCD_Rectangle(LCD_MakePoint(454, 127), LCD_MakePoint(478, 152), memoryDrawColor);//  Red

    if (memMode == MEMMODE_LOAD)
    {
        memoryDrawColor = isM3Loaded ? LOAD_EXISTS : LOAD_EMPTY;
    }
    else
    {
        memoryDrawColor = isM3Loaded ? STORE_EXISTS : STORE_EMPTY;
    }

    LCD_Rectangle(LCD_MakePoint(454, 154), LCD_MakePoint(478, 179), memoryDrawColor);
}


void PANVSWR2_Proc(void)// **************************************************************************+*********
{
    autofast=0;
    Saving=0;
    redrawRequired=0;
    SetColours();
    Switch=0;// menu 1
    //SWRTone=0;
    isStored=0;
    LCD_FillAll(BackGrColor);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 120, 100, "Panoramic scan mode");
    Sleep(1000);
    while(TOUCH_IsPressed());

    //ianlee
    //Managment Memory
    //Alloccate memory

    //Check Saved File
    isM1Loaded = 0;
    isM2Loaded = 0;
    isM3Loaded = 0;

    SavedValues1 = (float complex *)SDRH_malloc(sizeof(float complex) * (WWIDTH+1));
    SavedValues2 = (float complex *)SDRH_malloc(sizeof(float complex) * (WWIDTH+1));
    SavedValues3 = (float complex *)SDRH_malloc(sizeof(float complex) * (WWIDTH+1));

    //Check Exists Stored File and Load Stored RXP
    if (LoadRXP(1, SavedValues1) == 0)
    {
        isM1Loaded = 1;
    }

    if (LoadRXP(2, SavedValues2) == 0)
    {
        isM2Loaded = 1;
    }

    if (LoadRXP(3, SavedValues3) == 0)
    {
        isM3Loaded = 1;
    }

    DrawLoadStoreStatus();
    LoadBkups();

    grType = GRAPH_VSWR;

    if (0 == modstrw)
    {
        modstrw = FONT_GetStrPixelWidth(FONT_FRAN, modstr);
    }

    if (!isMeasured)
    {
        DrawGrid(1);
        DrawHelp();
        isSaved = 0;
    }
    else
        RedrawWindow();

    TEXTBOX_InitContext(&SWR1);

    {   //2.3 : copie en RAM, TEXTBOX_SetText (Load/Store, Menu1/2...) ne peut pas modifier la table en flash
        static TEXTBOX_t tb_ram[sizeof(tb_PANVSWR) / sizeof(tb_PANVSWR[0])];
        const int n = sizeof(tb_PANVSWR) / sizeof(tb_PANVSWR[0]);
        for (int i = 0; i < n; i++)
        {
            tb_ram[i] = tb_PANVSWR[i];
            tb_ram[i].next = (i + 1 < n) ? (void*)&tb_ram[i + 1] : 0;
        }
        TEXTBOX_Append(&SWR1, tb_ram);
    }
    TEXTBOX_DrawContext(&SWR1);
    DrawFootText();

    for(;;)
    {
        Sleep(0); //for autosleep to work
        if (TOUCH_Poll(&pt))
        {
            if(pt.y<60) Frequency();//              Special Functions (unvisible)
            else if((pt.y<180)&&(pt.x>60)&&(pt.x<400))
            {
                DiagType();
                Sleep(500);
            }
            else if((pt.x>=0)&&(pt.x<=24))
            {
                if((pt.y>=100)&&(pt.y<=128))//       "<"
                    DecrCursor();
                else if((pt.y>=132)&&(pt.y<=160))// ">"
                    IncrCursor();
                else
                    Sleep(100);
            }

        }
        else
        {
            cursorChangeCount = 0;
            beep=0;
        }

        if (TEXTBOX_HitTest(&SWR1))  {
            if (rqExitSWR) {
                rqExitSWR=false;
                while(TOUCH_IsPressed());
                autofast = 0;
                Sleep(100);

                SDRH_free(SavedValues1);
                SDRH_free(SavedValues2);
                SDRH_free(SavedValues3);

                NotSleepMode = 0;
                return;
            }
        }

        if(redrawRequired!=0){
            LCD_BeginFrame();
            RedrawWindow();
            DrawFootText();
            LCD_EndFrame();
            redrawRequired=0;
        }
        if(autofast==0)
            LCD_RoundRect(LCD_MakePoint(SWB_X(1), SWB_Y), LCD_MakePoint(SWB_X(1) + SWB_W, SWB_Y + SWB_H), 6, BackGrColor);
        else {
            LCD_RoundRect(LCD_MakePoint(SWB_X(1), SWB_Y), LCD_MakePoint(SWB_X(1) + SWB_W, SWB_Y + SWB_H), 6, LCD_RED);//  Red
            ScanRXFast();
            AutoCursor(0);
            redrawRequired=1;
        }
        NotSleepMode = autofast;
    }
}



TEXTBOX_CTX_t Quartz_ctx;
float C0;

void QuCalibrate(void){
    //If you do not want to force the frequency setting step, remove or add comment mark following 5 lines.
    //by KD8CEC
    if(sFreq==0){
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 50, "First set estimated Frequency ");
        Sleep(2000);
        return;
    }
    else    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 50, "                                   ");
    if(span>BS1000) span=BS1000;// maximum: 1 MHz
    ScanRX(1);//only compute C0
    C0=Cp;
    sprintf(str, "C0 = %.2f pF", 1e12*C0);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 200, 100, str);
    sCalib=1;
    LCD_FillRect(LCD_MakePoint(10,180),LCD_MakePoint(440,215),BackGrColor);
    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 180, "Now insert the Quartz");
    Sleep(2000);
    TEXTBOX_InitContext(&Quartz_ctx);
    TEXTBOX_Append(&Quartz_ctx, (TEXTBOX_t*)tb_menuQuartz2);
    TEXTBOX_DrawContext(&Quartz_ctx);
}

void QuMeasure(void){
int i;
char str[10];
float Cs,Ls,Q;

    if(sFreq==0) {
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 50, "First set estimated Frequency ");
        Sleep(2000);
        return;
    }
    else    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 50, "                                   ");
    if(sCalib==0) {
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 50, "First do Calibration without quartz");
        Sleep(2000);
        return;
    }
    else    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 50, "                                         ");
    LCD_FillRect(LCD_MakePoint(10,180),LCD_MakePoint(440,215),BackGrColor);
    if(span>BS1000) span=BS1000;// maximum: 1 MHz
    //test((char) span);//Testpunkt
    ScanRX(0);
    Cp-=C0;
    sprintf(str, "Cp = %.2f  ", 1e12*Cp);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 200, 140, str);
    sprintf(str, "Fs = %d  ", Fs);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 200, 60, str);
    sprintf(str, "Fp = %d  ", Fp);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 200, 100, str);

    Sleep(2000);
    DrawGrid(GRAPH_RX);
    DrawRX(1,0);
    //Sleep(2000);

    //========================================================================================================
    //04/13/2019 by KD8CEC, user request
    //Wait for Touch
    FONT_Write(FONT_FRANBIG, LCD_RED, BackGrColor, 50, 235, "Touch the screen to the next step");
    while (! TOUCH_Poll(&pt) )
    {
    }
    //-------------------------------------------------------------------------------------------------------

    span=BS10;// second measurement
    f1=Fs;
    ScanRX(0);
    Cp-=C0;
    LCD_FillAll(BackGrColor);// LCD_BLACK WK
    UI_Header("Quartz Data", UI_C_QUARTZ, 479);
    sprintf(str, "Fs = %d  ", Fs);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 20, 60, str);
    sprintf(str, "Fp = %d  ", Fp);
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 240, 60, str);
    if(Fs!=0){
        sprintf(str, "Cp = %.2f pF ", 1e12*Cp);
        FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 240, 100, str);

        if(Fp!=0){
            Cs=2.0f*Cp*(Fp-Fs)/Fs;
            sprintf(str, "Cs = %.4f pF ", 1e12*Cs);
            FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 20, 100, str);
            Ls=1/(Cs*39.478f*Fs*Fs);
            sprintf(str, "Ls = %.1f mH ", 1e3*Ls);
            FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 20, 140, str);
            sprintf(str, "Rs = %.1f Ohm", Rs);
            FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 20, 180, str);
            Q=(1/Rs)*sqrtf(Ls/Cs);
            sprintf(str, "Q = %.0f   ", Q);
            FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 240, 180, str);
        }
    }
    Sleep(4000);
    TEXTBOX_InitContext(&Quartz_ctx);
    TEXTBOX_Append(&Quartz_ctx, (TEXTBOX_t*)tb_menuQuartz2);
    TEXTBOX_DrawContext(&Quartz_ctx);
    while(!TOUCH_IsPressed());
   // rqExitSWR=true;
}

void Quartz_proc(void){
    char str[20];
    uint32_t width, vswLog=0;
    uint32_t k;

    if(span==0) span=BS1000;// +- 500 kHz
    sFreq=0;
    sCalib=0;
    freqChg=0;
    rqExitSWR=false;
    SetColours();
    LCD_FillAll(BackGrColor);
    UI_Header("Quartz Data", UI_C_QUARTZ, 479);
    Sleep(1000);
    while(TOUCH_IsPressed());
    fxs=CFG_GetParam(CFG_PARAM_MEAS_F);
    fxkHzs=fxs/1000;
    ShowFr();
    TEXTBOX_InitContext(&Quartz_ctx);

//HW calibration menu
    TEXTBOX_Append(&Quartz_ctx, (TEXTBOX_t*)tb_menuQuartz);
    TEXTBOX_DrawContext(&Quartz_ctx);
    while(TOUCH_IsPressed());

    for(;;)
    {
        if (TOUCH_Poll(&pt))
        {
            if (pt.x < 70 && pt.y > 230)
            {
                rqExitSWR=false;
                TRACK_Beep(1);
                return;
            }

            //Sleep(0); //for autosleep to work
            if (TEXTBOX_HitTest(&Quartz_ctx))
            {
                if(freqChg==1){
                   ShowFr();
                   freqChg=0;
                }
                Sleep(50);
            }
        }
        else{
            rqExitSWR = 0;
        }
        k++;
        if(k>=5){
            k=0;


        }
        Sleep(5);
    }
}

