/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <complex.h>
#include <string.h>
#include "config.h"
#include "help.h" //2.3
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "hit.h"
#include "dsp.h"
#include "gen.h"
#include "stm32f746xx.h"
#include "oslfile.h"
#include "stm32746g_discovery_lcd.h"
#include "match.h"
#include "num_keypad.h"
#include "screenshot.h"
#include "smith.h"
#include "measurement.h"
#include "panfreq.h"
#include "bitmaps/bitmaps.h"
#include "uitheme.h"

extern void Sleep(uint32_t ms);
extern void TRACK_Beep(int duration);
extern volatile uint32_t autosleep_timer;
static void MEAS_DrawScreen(void);
static void MEAS_Loop(void);
//==============================================================================
static uint8_t MeasRqExit = 0;
static uint8_t MeasRedrawWindow = 0;
static uint8_t fChanged = 0;
static uint8_t isMatch = 0;
static uint32_t meas_maxstep = 500000;
static float vswr500[100];
static float complex zFine500[100] = { 0 };
static uint8_t DrawFine;
static int parallel;
static unsigned int freqOld=0;

#define SCAN_ORIGIN_X 20
#define SCAN_ORIGIN_Y 209

uint8_t seconds;// W.Kiefer

static void ShowF()
{
    char str[50];
    unsigned int freq=(unsigned int)(CFG_GetParam(CFG_PARAM_MEAS_F) / 1000);
    if(freqOld==freq) return;
    freqOld=freq;
    if(freq >= 1000)
        sprintf(str, "F: %u.%03u MHz", freq / 1000, freq % 1000);
    else
        sprintf(str, "F: %u kHz", freq);

    LCD_FillRect(LCD_MakePoint(80, 35), LCD_MakePoint(214, 72), BackGrColor);
    FONT_Write(FONT_FRANBIG, LCD_RGB(255, 127, 39), BackGrColor, 0, 36, str);// WK
    GEN_SetMeasurementFreq(CFG_GetParam(CFG_PARAM_MEAS_F));
}

 void MeasureFrequency(void){
 char strfreq[32];

    if(TimeFlag>=999) {//test, if timer interrupt is working
        TimeFlag=0;
        seconds++;
        sprintf(strfreq, "Frequ: %u kHz ", (unsigned int)(Timer5Value));
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, 280, 230, strfreq);
        sprintf(strfreq, "Runtime: %d s", seconds);
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, 280, 250, strfreq);
    }
 }

void MEASUREMENT_ParSerial(void){
    if(parallel==1)parallel=0;
    else parallel=1;
    MeasRedrawWindow=1;
    while(TOUCH_IsPressed());
}

void DrawSmallSmith(int X0, int Y0, int R, float complex rx)
{
    LCD_FillRect(LCD_MakePoint(X0 - R - 20, Y0 - R - 5), LCD_MakePoint(LCD_GetWidth()-3, LCD_GetHeight()-5), BackGrColor);
    float complex G = OSL_GFromZ(rx, CFG_GetParam(CFG_PARAM_R0));
    if (isMatch)
    { //Draw LC match
        X0 = X0 - R - 20;
        Y0 -= R;
        MATCH_S matches[4];

        uint32_t nMatches = MATCH_Calc(rx, matches);
        if (0 == nMatches)
        {
            FONT_Write(FONT_FRAN, LCD_WHITE, BackGrColor, X0, Y0, "No LC match for this load");
        }
        else
        {
            uint32_t i;
            uint32_t fHz = CFG_GetParam(CFG_PARAM_MEAS_F);
            FONT_Print(FONT_FRAN, TextColor, BackGrColor, X0, Y0, "LC match for SRC Z0 = %d", CFG_GetParam(CFG_PARAM_R0));
            Y0 += FONT_GetHeight(FONT_FRAN) + 4;
            FONT_Write(FONT_FRAN, TextColor, BackGrColor, X0, Y0, "SRCpar   Ser   LoadPar");
            Y0 += FONT_GetHeight(FONT_FRAN) + 4;
            for (i = 0; i < nMatches; i++)
            {
                char strxpl[32];
                char strxps[32];
                char strxs[32];
                MATCH_XtoStr(fHz, matches[i].XPL, strxpl);
                MATCH_XtoStr(fHz, matches[i].XPS, strxps);
                MATCH_XtoStr(fHz, matches[i].XS, strxs);
                FONT_Print(FONT_FRAN, TextColor, BackGrColor, X0, Y0, "%s, %s, %s", strxps, strxs, strxpl);
                Y0 += FONT_GetHeight(FONT_FRAN) + 4;
            }

        }
        return;
    }

    SMITH_DrawGrid(X0, Y0, R, Color2, BackGrColor, SMITH_R50 | SMITH_Y50 | SMITH_R25 | SMITH_R10 | SMITH_R100 | SMITH_R200 |
                                     SMITH_J50 | SMITH_J100 | SMITH_J200 | SMITH_J25 | SMITH_J10);
    SMITH_DrawLabels(TextColor, BackGrColor, SMITH_R50 | SMITH_R25 | SMITH_R10 | SMITH_R100 | SMITH_R200 |
                     SMITH_J50 | SMITH_J100 | SMITH_J200 | SMITH_J25 | SMITH_J10);

    //Draw mini-scan points
uint32_t i;
int x, y;
float complex Gx = 0.f + 0.fi;
    //SMITH_ResetStartPoint();// WK

   for (i = 0; i < 100; i++)
    {
        if(TOUCH_IsPressed()) return;
        if(crealf(zFine500[i])!=9999.){
            Gx = OSL_GFromZ(zFine500[i], CFG_GetParam(CFG_PARAM_R0));
            SMITH_DrawG(i, Gx, CurvColor);
        }
        else SMITH_DrawG(800, Gx, CurvColor);// trick, to write lastoffsets
    }

    x = (int)(crealf(G) * R) + X0;
    y = Y0 - (int)(cimagf(G) * R);
    LCD_FillCircle(LCD_MakePoint(x, y), 5, LCD_WHITE);// Set Cursor (2.3 : point rond)
    LCD_FillCircle(LCD_MakePoint(x, y), 3, UI_SwrColor(DSP_CalcVSWR(rx)));
}
void InitScan500(void){
int l;
    for(l=0;l<100;l++){
        zFine500[l]=9999.f+0.f*I;
        vswr500[l]=9999.f;
    }
}

//Scan VSWR in +/- 500 kHz range around measurement frequency with 100 kHz step, to draw a small graph below the measurement
void Scan500(int i, int k)
{
DSP_RX  RX;
    int fq = (int)CFG_GetParam(CFG_PARAM_MEAS_F) + (5*i+k - 50) * 10000;
    if (fq >= BAND_FMIN)// f >= 100 kHz
    {
        GEN_SetMeasurementFreq(fq);
        Sleep(2);// was 10
        DSP_Measure(fq, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
        RX=zFine500[5*i+k] = DSP_MeasuredZ();
        vswr500[5*i+k] = DSP_CalcVSWR(RX);
    }
    else
    {
        vswr500[5*i+k] = 9999.f;
    }
    LCD_BeginFrame(); //2.3 : barre de progression dessinée dans la couche cachée (pas de scintillement)
    LCD_Line(LCD_MakePoint(SCAN_ORIGIN_X, SCAN_ORIGIN_Y+20), LCD_MakePoint(SCAN_ORIGIN_X + i * 10, SCAN_ORIGIN_Y+20), UI_C_SINGLE);
    LCD_EndFrame();
}

static float MeasMagDif;
static int lastSig, lastMatch; //2.3 : derniers états affichés
//Display measured data
static void MeasurementModeDraw(DSP_RX rx)
{
float VSWR = DSP_CalcVSWR(rx);
float r= fabsf(crealf(rx));
float im= cimagf(rx);
float rp,xp,Cppf,Lpuh;
if(r>0.05) rp=r+im*(im/r); else rp=10000.0;
if(im*im>0.0025) xp=im+r*(r/im); else xp=10000.0f; // EU1KY 1.05 : xp (pas im)
if(parallel==1){
    r=rp;
    im=xp;
}
char str[40] = "";
    MeasMagDif=DSP_MeasuredDiffdB();
    sprintf(str, "Magnitude diff %.2f dB     ", MeasMagDif);
    LCD_FillRect(LCD_MakePoint(0,63),LCD_MakePoint(275,153),BackGrColor);
    LCD_FillRoundRect(LCD_MakePoint(0,64),LCD_MakePoint(274,152),8,UI_CARD); //2.3 (maquette) : bloc de valeurs
    if(parallel==1){
        if(r >= 5000.0f) sprintf(str, "Rp > 5k ");
        else if (r >= 999.5f)
            sprintf(str, "Rp:%.1f k ", r / 1000.0f);
        else if (r >= 99.5f)
            sprintf(str, "Rp: %.1f ", r);
        else
            sprintf(str, "Rp: %.2f ", r);
        if(fabsf(im) >= 5000.0f) sprintf(&str[strlen(str)], "|Xp| > 5k");
        else if (fabsf(im) > 999.5f)
            sprintf(&str[strlen(str)], "Xp:%.1f k", im / 1000.0f);
        else if (fabsf(im) >= 199.5f)
            sprintf(&str[strlen(str)], "Xp: %.1f", im);
        else
            sprintf(&str[strlen(str)], "Xp: %.2f", im);
    } else{
        if(r >= 5000.0f) sprintf(str, "Rs > 5k ");
        else if (r >= 999.5f)
            sprintf(str, "Rs:%.1f k ", r / 1000.0f);
        else if (r >= 99.5f)
            sprintf(str, "Rs: %.1f ", r);
        else
            sprintf(str, "Rs: %.2f ", r);
        if(fabsf(im) >= 5000.0f) sprintf(&str[strlen(str)], "|Xs| > 5k");
        else if (fabsf(im) > 999.5f)
            sprintf(&str[strlen(str)], "Xs:%.1f k", im / 1000.0f);
        else if (fabsf(im) >= 199.5f)
            sprintf(&str[strlen(str)], "Xs: %.1f", im);
        else
            sprintf(&str[strlen(str)], "Xs: %.2f", im);
    }

    FONT_Write(FONT_FRANBIG, TextColor, UI_CARD, 8, 117, str);

    //2.3 (maquette) : ROS en très gros, coloré (vert <= 1.5, orange <= 3, rouge)
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 10, 70, "SWR");
    sprintf(str, "Z0 %d", (int)CFG_GetParam(CFG_PARAM_R0));
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 10, 90, str);
    if(VSWR>99.0 || isnan(VSWR))
        strcpy(str, "99+");
    else if (VSWR >= 10.0)
        sprintf(str, "%.1f", VSWR);
    else
        sprintf(str, "%.2f", VSWR);
    FONT_Write(FONT_BDIGITS, UI_SwrColor(VSWR), UI_CARD, 52, 66, str);

    if(im>=0){
    //calculate equivalent capacity and inductance (if XX is big enough)
        if((im > 1.0) && (im < 5000.0f))// XX > 2.0 && XX < 1500.
        {
            float Luh = 1e6 * fabsf(im) / (2.0 * 3.1415926 * GEN_GetLastFreq());
            if(parallel==1)
                sprintf(str, "Lp %.2f uH", Luh);
            else sprintf(str, "Ls %.2f uH", Luh);
        }
        else {
            if(parallel==1)
                sprintf(str, "Lp: n/a");
            else sprintf(str, "Ls: n/a");
        }
    }
    else {
        if ((im < -1.0) && (im > -5000.0f))
        {
            float Cpf = 1e12 / (2.0 * 3.1415926 * GEN_GetLastFreq() * fabs(im));
            if(parallel==1)
                sprintf(str, "Cp %.0f pF", Cpf);
            else sprintf(str, "Cs %.0f pF", Cpf);
        }
        else {
            if(parallel==1)
                sprintf(str, "Cp: n/a");
            else sprintf(str, "Cs: n/a");
        }
    }
    FONT_Write(FONT_FRAN, Color1, UI_CARD, 172, 80, str);
    //Calculated matched cable loss at this frequency
    LCD_FillRect(LCD_MakePoint(0, 158), LCD_MakePoint(274, 158 + FONT_GetHeight(FONT_FRAN)), BackGrColor); // 2.2 : ligne plus longue
    float complex g = OSL_GFromZ(rx, CFG_GetParam(CFG_PARAM_R0));
    float ga = cabsf(g); //G amplitude
    if (ga > 0.01)
    {
        char strl[64];
        float cl = -10. * log10f(ga);
        if (cl < 0.001f)
            cl = 0.f;
        sprintf(strl, "MCL: %.2f dB  |Z|: %.1f", cl, cabsf(rx));
        // 2.2 (EU1KY) : longueur Ã©lectrique d'une ligne ouverte, en degrÃ©s.
        // Seulement pour une ligne courte et peu perdante (|G| > 0.9).
        if (ga > 0.9f)
        {
            float complex fi = clogf(g) / (-2.f * I);
            float deg = crealf(fi) * 180.f / (float)M_PI;
            if (deg < 0.f)
                deg += 180.f;
            sprintf(&strl[strlen(strl)], "  Line: %.1f deg", deg);
        }
        FONT_Write(FONT_FRAN, Color1, BackGrColor, 0, 158, strl);
    }
}

//Draw a small (100x30 pixels) VSWR graph for data collected by Scan500()
static void MeasurementModeGraph(DSP_RX in)
{
    LCDPoint p1,p2;
    int idx = 0;
    float vswr;

    LCD_FillRect(LCD_MakePoint(SCAN_ORIGIN_X,   SCAN_ORIGIN_Y -  9), LCD_MakePoint(SCAN_ORIGIN_X + 200, SCAN_ORIGIN_Y + 21), BackGrColor); // Graph rectangle
    LCD_Line(LCD_MakePoint(SCAN_ORIGIN_X + 100, SCAN_ORIGIN_Y +  1), LCD_MakePoint(SCAN_ORIGIN_X + 100, SCAN_ORIGIN_Y + 11), UI_GRID2);  // Measurement frequency line
    LCD_Line(LCD_MakePoint(SCAN_ORIGIN_X + 50,  SCAN_ORIGIN_Y +  1), LCD_MakePoint(SCAN_ORIGIN_X + 50,  SCAN_ORIGIN_Y + 11), UI_GRID2);
    LCD_Line(LCD_MakePoint(SCAN_ORIGIN_X + 150, SCAN_ORIGIN_Y +  1), LCD_MakePoint(SCAN_ORIGIN_X + 150, SCAN_ORIGIN_Y + 11), UI_GRID2);
    LCD_Line(LCD_MakePoint(SCAN_ORIGIN_X,       SCAN_ORIGIN_Y + 17), LCD_MakePoint(SCAN_ORIGIN_X + 200, SCAN_ORIGIN_Y + 17), UI_GRID2);   // VSWR 2.0 line
    for (idx = 0; idx < 100; idx++)
    {
        if(TOUCH_IsPressed()) return;
        vswr = vswr500[idx];
        if(vswr!=9999.0){
            if (vswr > 12.0 || isnan(vswr) || isinf(vswr) || vswr < 1.0) //Graph limit is VSWR 3.0
                vswr = 12.0;
            vswr=10.2f*log10f(vswr);// smooth curve ** WK **                                               //Including uninitialized values
            if(idx==0)
                p1=LCD_MakePoint(SCAN_ORIGIN_X + (idx - 1) *2, SCAN_ORIGIN_Y + 11 - (int)((vswr * 30-140)/11));
            else
            {
                p2=LCD_MakePoint(SCAN_ORIGIN_X + idx * 2, SCAN_ORIGIN_Y + 11 - (int)((vswr * 30-140)/11));
                LCD_LineAA(p1.x, p1.y, p2.x, p2.y, CurvColor, 1.8f); //2.3 : trait lissé
                p1=p2;
            }
        }
        else if (idx==0)  p1=LCD_MakePoint(SCAN_ORIGIN_X -2, SCAN_ORIGIN_Y -9);
    }
}

static void MEASUREMENT_Exit(void)
{
    MeasRqExit = 1;
}

static void FDecr(uint32_t step)
{
    uint32_t MeasurementFreq = CFG_GetParam(CFG_PARAM_MEAS_F);
    if(MeasurementFreq > step && MeasurementFreq % step != 0)
    {
        MeasurementFreq -= (MeasurementFreq % step);
        CFG_SetParam(CFG_PARAM_MEAS_F, MeasurementFreq);
        fChanged = 1;
    }
    if(MeasurementFreq < BAND_FMIN)
    {
        MeasurementFreq = BAND_FMIN;
        CFG_SetParam(CFG_PARAM_MEAS_F, MeasurementFreq);
        fChanged = 1;
    }
    if(MeasurementFreq > BAND_FMIN)
    {
        if(MeasurementFreq > step && (MeasurementFreq - step) >= BAND_FMIN)
        {
            MeasurementFreq = MeasurementFreq - step;
            CFG_SetParam(CFG_PARAM_MEAS_F, MeasurementFreq);
            fChanged = 1;
        }
    }
    Sleep(500);
}

static void FIncr(uint32_t step)
{
    uint32_t MeasurementFreq = CFG_GetParam(CFG_PARAM_MEAS_F);
    if(MeasurementFreq > step && MeasurementFreq % step != 0)
    {
        MeasurementFreq += (MeasurementFreq % step);
        CFG_SetParam(CFG_PARAM_MEAS_F, MeasurementFreq);
        fChanged = 1;
    }
    if(MeasurementFreq < BAND_FMIN)
    {
        MeasurementFreq = BAND_FMIN;
        CFG_SetParam(CFG_PARAM_MEAS_F, MeasurementFreq);
        fChanged = 1;
    }
    if(MeasurementFreq < CFG_GetParam(CFG_PARAM_BAND_FMAX))
    {
        if ((MeasurementFreq + step) > CFG_GetParam(CFG_PARAM_BAND_FMAX))
            MeasurementFreq = CFG_GetParam(CFG_PARAM_BAND_FMAX);
        else
            MeasurementFreq = MeasurementFreq + step;
        CFG_SetParam(CFG_PARAM_MEAS_F, MeasurementFreq);
        fChanged = 1;
    }
    Sleep(500);
}

static void MEASUREMENT_FDecr_500k(void)
{
    FDecr(meas_maxstep);
}
static void MEASUREMENT_FDecr_100k(void)
{
    FDecr(100000);
}
static void MEASUREMENT_FDecr_10k(void)
{
    FDecr(10000);
}
static void MEASUREMENT_FIncr_10k(void)
{
    FIncr(10000);
}
static void MEASUREMENT_FIncr_100k(void)
{
    FIncr(100000);
}
static void MEASUREMENT_FIncr_500k(void)
{
    FIncr(meas_maxstep);
}
static void MEASUREMENT_SmithMatch(void)
{
    isMatch = !isMatch;
    MeasRedrawWindow=1;
    while(TOUCH_IsPressed());// WK
    Sleep(10);
}

static uint32_t fx = 14000000ul; //Scan range start frequency, in Hz
static uint32_t fxkHz;//Scan range start frequency, in kHz
static BANDSPAN pBs1;

static void MEASUREMENT_SetFreq(void)
{
//    while(TOUCH_IsPressed()); WK
    fx=CFG_GetParam(CFG_PARAM_MEAS_F);
    fxkHz=fx/1000;
    if (PanFreqWindow(&fxkHz, &pBs1))
    {
        //Span or frequency has been changed
        CFG_SetParam(CFG_PARAM_MEAS_F, fxkHz*1000);
    }
   // uint32_t val = NumKeypad(CFG_GetParam(CFG_PARAM_MEAS_F)/1000, BAND_FMIN/1000, CFG_GetParam(CFG_PARAM_BAND_FMAX)/1000, "Set measurement frequency, kHz");
    CFG_Flush();
    fChanged=1;
    Sleep(200);
}

//=====================================================================
//2.4.5 : page Cable : facteur de vélocité d'après une longueur connue, longueur des stubs 1/4 et 1/2 onde
//et contrôle d'un stub coupé (bout libre). Mesures dans le plan de calibration (sans la longueur de câble
//des réglages). Un câble ouvert au bout a son |Z| le plus bas quand il fait 1/4 d'onde.
//---------------------------------------------------------------------
#define CAB_C     299792458.f
#define CAB_N     80     //points du balayage grossier
#define CAB_NF    21     //points de l'affinage
#define CAB_BTN_Y 190
#define CAB_BTN_H 32

static uint32_t cabLenCm = 1000; //longueur entrée pour mesurer le VF
static float cabVfMeas = 0.f;    //VF mesuré, pas encore enregistré
static uint32_t cabFq = 0;       //fréquence 1/4 d'onde trouvée
static int cabStub = 0;          //0 : pas de contrôle, 1 : 1/4 onde, 2 : 1/2 onde, -1 : pas de creux
static uint32_t cabStubF = 0;

static float cab_absz(uint32_t f)
{
    autosleep_timer = 30000;
    DSP_Measure(f, 1, 1, 1);
    float a = cabsf(DSP_MeasuredZ());
    return isfinite(a) ? a : 1e6f;
}

//Fréquence (Hz) du |Z| le plus bas entre fa et fb, 0 si pas de creux net dans la plage
static uint32_t cab_find_min(uint32_t fa, uint32_t fb)
{
    uint32_t fmin = CFG_GetParam(CFG_PARAM_BAND_FMIN), fmax = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    if (fa < fmin) fa = fmin;
    if (fb > fmax) fb = fmax;
    if (fb <= fa + CAB_N)
        return 0;
    float zmin = 1e9f, za = 0.f, zb = 0.f;
    int imin = 0;
    for (int i = 0; i < CAB_N; i++)
    {
        float z = cab_absz(fa + (uint32_t)((uint64_t)(fb - fa) * i / (CAB_N - 1)));
        if (i == 0) za = z;
        if (i == CAB_N - 1) zb = z;
        if (z < zmin) { zmin = z; imin = i; }
    }
    if (imin == 0 || imin == CAB_N - 1 || zmin > 25.f || za < 2.f * zmin || zb < 2.f * zmin)
        return 0;
    uint32_t step = (fb - fa) / (CAB_N - 1), f0 = fa + step * imin;
    uint32_t ga = f0 - step, best = f0;
    zmin = 1e9f;
    for (int i = 0; i < CAB_NF; i++)
    {
        uint32_t f = ga + (uint32_t)((uint64_t)(2 * step) * i / (CAB_NF - 1));
        float z = cab_absz(f);
        if (z < zmin) { zmin = z; best = f; }
    }
    return best;
}

static void cab_busy(const char *t)
{
    LCD_FillRect(LCD_MakePoint(140, 120), LCD_MakePoint(340, 150), UI_CARD);
    LCD_RoundRect(LCD_MakePoint(140, 120), LCD_MakePoint(340, 150), 6, UI_ACCENT);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_CARD, 240 - FONT_GetStrPixelWidth(FONT_FRAN, t) / 2, 127, t);
}

static void cab_draw(void)
{
    char s[64];
    uint32_t f = CFG_GetParam(CFG_PARAM_MEAS_F);
    float vf = CFG_GetParam(CFG_PARAM_TDR_VF) / 100.f;
    float q = vf * CAB_C / (4.f * f) * 100.f; //1/4 d'onde dans le câble, cm

    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_Header("Cable and stubs", UI_C_SINGLE, 479);
    HELP_SetTopic("CABLE");

    //Facteur de vélocité
    UI_Card(6, 42, 236, 228);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 48, "Velocity factor (VF)");
    sprintf(s, "%.2f", vf);
    FONT_Write(FONT_FRANBIG, LCD_WHITE, UI_CARD, 16, 66, s);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 90, 74, "in use");
    if (cabVfMeas > 0.f)
    {
        sprintf(s, "%lu cm, 1/4 wave at %.3f MHz", (unsigned long)cabLenCm, cabFq / 1e6f);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 104, s);
        sprintf(s, "Measured VF: %.3f", cabVfMeas);
        FONT_Write(FONT_FRAN, (cabVfMeas < 0.4f || cabVfMeas > 1.0f) ? UI_WARN : UI_GOOD, UI_CARD, 16, 124, s);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 146, "Save: use it here, in TDR");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 162, "and for the cable length.");
    }
    else if (cabFq == 1)
        FONT_Write(FONT_FRAN, UI_WARN, UI_CARD, 16, 104, "No clear dip: is the far end open?");
    else
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 104, "Connect a cable of known length,");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 120, "far end open (nothing on it),");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 16, 136, "then Measure VF.");
    }
    UI_Button(10, CAB_BTN_Y, 112, CAB_BTN_H, "Measure VF", FONT_FRAN, UI_F_RUN);
    UI_Button(124, CAB_BTN_Y, 110, CAB_BTN_H, cabVfMeas > 0.f ? "Save VF" : "Enter VF", FONT_FRAN, cabVfMeas > 0.f ? UI_OK : UI_BTN);

    //Stubs
    UI_Card(242, 42, 474, 228);
    sprintf(s, "Stubs at %.3f MHz", f / 1e6f);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 252, 48, s);
    sprintf(s, "1/4 wave: %.1f cm", q);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_CARD, 252, 68, s);
    sprintf(s, "1/2 wave: %.1f cm", 2.f * q);
    FONT_Write(FONT_FRAN, LCD_WHITE, UI_CARD, 252, 86, s);
    sprintf(s, "In air: 1/4 = %.1f cm", q / vf);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 252, 104, s);
    if (cabStub > 0)
    {
        float ft = cabStub == 1 ? (float)f : f / 2.f;
        float cut = cabStub * vf * CAB_C / 4.f * (1.f / cabStubF - 1.f / ft) * 100.f; //cm de trop
        sprintf(s, "%s stub: dip at %.3f MHz", cabStub == 1 ? "1/4" : "1/2", cabStubF / 1e6f);
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 252, 128, s);
        LCDColor c = UI_WARN;
        if (fabsf(cut) < 0.003f * cabStub * q)
        {
            strcpy(s, "On frequency");
            c = UI_GOOD;
        }
        else if (cut > 0.f)
            sprintf(s, "Cut %.1f cm", cut);
        else
            sprintf(s, "Too short by %.1f cm", -cut);
        FONT_Write(FONT_GetStrPixelWidth(FONT_FRANBIG, s) > 214 ? FONT_FRAN : FONT_FRANBIG, c, UI_CARD, 252, 146, s);
    }
    else if (cabStub < 0)
        FONT_Write(FONT_FRAN, UI_WARN, UI_CARD, 252, 128, "No dip within +/-40 %");
    else
    {
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 252, 128, "Connect the stub, far end open,");
        FONT_Write(FONT_FRAN, UI_TEXT2, UI_CARD, 252, 144, "then Check it.");
    }
    UI_Button(246, CAB_BTN_Y, 112, CAB_BTN_H, "Check 1/4", FONT_FRAN, UI_F_RUN);
    UI_Button(360, CAB_BTN_Y, 112, CAB_BTN_H, "Check 1/2", FONT_FRAN, UI_F_RUN);

    UI_Button(0, 237, 140, 35, "Back", FONT_FRANBIG, UI_EXIT);
    UI_FamilyButton(160, 237, 120, 35, "Frequency", FONT_FRAN);
    LCD_EndFrame();
}

//Enregistre les réglages avec la vraie longueur de câble (elle est à 0 pendant la page Cable)
static void cab_flush(uint32_t cable)
{
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable);
    CFG_Flush();
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0);
}

static int cab_hit(LCDPoint p, int x, int y, int w, int h)
{
    return (int)p.x >= x && (int)p.x < x + w && (int)p.y >= y && (int)p.y < y + h;
}

static void MEAS_CableWnd(void)
{
    uint32_t cable = CFG_GetParam(CFG_PARAM_CABLE_LEN_CM);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0); //dans le plan de calibration, sans la longueur de câble
    LCDPoint pt;
    cabStub = 0;
    while (TOUCH_IsPressed())
        Sleep(10);
    cab_draw();
    for (;;)
    {
        Sleep(10);
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed())
            Sleep(10);
        if (cab_hit(pt, 0, 237, 96, 35))
            break; //Back (le « ? » à sa droite est géré par l'aide)
        else if (cab_hit(pt, 10, CAB_BTN_Y, 112, CAB_BTN_H))
        {   //Measure VF : longueur, puis recherche du 1/4 d'onde pour un VF entre 0,38 et 1,02
            LCD_FillAll(UI_BG);
            uint32_t l = NumKeypad(cabLenCm, 5, 99999, "Cable length, cm");
            if (l >= 5)
            {
                cabLenCm = l;
                cab_draw();
                cab_busy("Measuring...");
                float fq1 = CAB_C / (4.f * l / 100.f); //1/4 d'onde à VF 1
                uint32_t fq = cab_find_min((uint32_t)(0.38f * fq1), (uint32_t)(1.02f * fq1));
                GEN_SetMeasurementFreq(0);
                cabFq = fq ? fq : 1;
                cabVfMeas = fq ? 4.f * (l / 100.f) * fq / CAB_C : 0.f;
            }
            cab_draw();
        }
        else if (cab_hit(pt, 124, CAB_BTN_Y, 110, CAB_BTN_H))
        {
            if (cabVfMeas > 0.f)
            {   //Save VF
                int v = (int)lroundf(cabVfMeas * 100.f);
                if (v >= 1 && v <= 100)
                {
                    CFG_SetParam(CFG_PARAM_TDR_VF, v);
                    cab_flush(cable);
                }
                cabVfMeas = 0.f;
                cabFq = 0;
            }
            else
            {   //Enter VF
                LCD_FillAll(UI_BG);
                uint32_t v = NumKeypad(CFG_GetParam(CFG_PARAM_TDR_VF), 1, 100, "VF, %");
                if (v >= 1 && v <= 100)
                {
                    CFG_SetParam(CFG_PARAM_TDR_VF, v);
                    cab_flush(cable);
                }
            }
            cab_draw();
        }
        else if (cab_hit(pt, 246, CAB_BTN_Y, 112, CAB_BTN_H) || cab_hit(pt, 360, CAB_BTN_Y, 112, CAB_BTN_H))
        {   //Check 1/4 ou 1/2 : creux à F (1/4) ou à F/2 (1/2 onde = 1/4 d'onde à F/2)
            int m = pt.x >= 360 ? 2 : 1;
            uint32_t ft = CFG_GetParam(CFG_PARAM_MEAS_F) / m;
            cab_busy("Measuring...");
            uint32_t fq = cab_find_min((uint32_t)(0.6f * ft), (uint32_t)(1.4f * ft));
            GEN_SetMeasurementFreq(0);
            cabStub = fq ? m : -1;
            cabStubF = fq;
            cab_draw();
        }
        else if (cab_hit(pt, 160, 237, 120, 35))
        {   //Frequency : même fréquence que Single Frequency
            uint32_t fk = CFG_GetParam(CFG_PARAM_MEAS_F) / 1000;
            BANDSPAN bs = BS400;
            CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable); //PanFreqWindow enregistre aussi les réglages
            int ok = PanFreqWindow(&fk, &bs);
            if (ok)
                CFG_SetParam(CFG_PARAM_MEAS_F, fk * 1000);
            cab_flush(cable);
            if (ok)
                cabStub = 0;
            cab_draw();
        }
    }
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, cable);
    HELP_SetTopic("SINGLE");
}

static void MEASUREMENT_Cable(void)
{
    MEAS_CableWnd();
    LCD_FillRect(LCD_MakePoint(0,0), LCD_MakePoint(479,271), BackGrColor);
    MEAS_DrawScreen();
    freqOld = 0;
    fChanged = 1;
    MeasRedrawWindow = 1;
}

//2.4.5 : barre du bas dans une fonction, redessinée après une capture.
//Boutons plus étroits pour faire place à Cable.
static void MEAS_DrawBottomMenu(void)
{
    UI_HomeButton(0, 237, (0) + 79, (237) + 34); //2.3 : bouton Home commun (était imgbtn_home2)
    //couleurs de famille dessinées directement (UI_Button prend l'orange des fichiers pour un rouge voulu)
    static const char *const lb[2] = { "Freq", "Snapshot" };
    static const int bx[2] = { 80, 146 }, bw[2] = { 66, 72 };
    for (int b = 0; b < 2; b++)
    {
        UI_FamilyFace(bx[b] + 2, 239, bx[b] + bw[b] - 3, 269, UI_FamilyColor(lb[b]));
        FONT_Write(FONT_FRAN, LCD_WHITE, 0, bx[b] + (bw[b] - FONT_GetStrPixelWidth(FONT_FRAN, lb[b])) / 2,
                   254 - FONT_GetHeight(FONT_FRAN) / 2, lb[b]);
    }
    UI_Button(218, 237, 60, 35, "Cable", FONT_FRAN, UI_C_SINGLE);
}

static void MEASUREMENT_Screenshot(void)
{
    char* fname = 0;
    fname = SCREENSHOT_SelectFileName();

     if(strlen(fname)==0) return;

    SCREENSHOT_DeleteOldest();
    Date_Time_Stamp();
    if (CFG_GetParam(CFG_PARAM_SCREENSHOT_FORMAT))
        SCREENSHOT_SavePNG(fname);
    else
        SCREENSHOT_Save(fname);
    SCREENSHOT_ClearStamp(); //2.4.5 : la date et le nom du fichier effaçaient les boutons du bas
    MEAS_DrawBottomMenu();
}

static const struct HitRect MeasHitArr[] =// Set frequency...
{
    //        x0,  y0, width, height, callback
    HITRECT(   0, 236,  80,  35, MEASUREMENT_Exit),
    HITRECT(  80, 236,  66,  35, MEASUREMENT_SetFreq),
    HITRECT( 146, 236,  72,  35, MEASUREMENT_Screenshot),
    HITRECT( 218, 236,  60,  35, MEASUREMENT_Cable), //2.4.5
    HITRECT(   0,   0,  80, 35, MEASUREMENT_FDecr_500k),
    HITRECT(  80,   0,  80, 35, MEASUREMENT_FDecr_100k),
    HITRECT( 160,   0,  80, 35, MEASUREMENT_FDecr_10k),
    HITRECT( 240,   0,  80, 35, MEASUREMENT_FIncr_10k),
    HITRECT( 320,   0,  80, 35, MEASUREMENT_FIncr_100k),
    HITRECT( 400,   0,  80, 35, MEASUREMENT_FIncr_500k),
    HITRECT( 278, 90, 201, 181, MEASUREMENT_SmithMatch),
    HITRECT( 278, 58, 100, 34, MEASUREMENT_SmithMatch),
    HITRECT( 0, 63, 244, 89, MEASUREMENT_ParSerial),
    HITEND
};

/*
void ShowIncDec(void){
    FONT_Write(FONT_FRANBIG, Color1, BackGrColor,5, 2, "-0.5M");
    FONT_Write(FONT_FRANBIG, Color1, BackGrColor,87, 2, "-0.1M");
    FONT_Write(FONT_FRANBIG, Color1, BackGrColor,169, 2, "-10k");
    FONT_Write(FONT_FRANBIG, Color1, BackGrColor,249, 2, "+10k");
    FONT_Write(FONT_FRANBIG, Color1, BackGrColor,320, 2, "+0.1M");
    FONT_Write(FONT_FRANBIG, Color1, BackGrColor,402, 2, "+0.5M");
}
*/

//Measurement mode window. To change it to VSWR tap the lower part of display.
//To change frequency, in steps of +/- 500, 100 and 10 kHz, tap top part of the display,
//the step depends on how far you tap from the center.

void Single_Frequency_Proc(void)
{
    float delta, r, im;
    uint32_t fbkup,f_mess;
    int l,j=0,k, firstRun;
    uint32_t speedcnt = 0;
    bool first = true;
    DSP_RX rx, rx0, rmid;
    LCDPoint pt;
    parallel=0;// selects parallel/serial calculation
    int Cycles=0;
    DrawFine=0;
    MeasRqExit = 0;
    MeasRedrawWindow = 0;
    fChanged = 1;
    isMatch = 0;
    SetColours();
    BSP_LCD_SelectLayer(0);
    LCD_FillAll(BackGrColor);
    BSP_LCD_SelectLayer(1);
    LCD_FillAll(BackGrColor);
    LCD_ShowActiveLayerOnly();

    //Load saved middle frequency value from BKUP registers 2, 3
    //to MeasurementFreq
    while(TOUCH_IsPressed());
    fbkup = CFG_GetParam(CFG_PARAM_MEAS_F);
    if (!(fbkup >= BAND_FMIN &&
          fbkup <= CFG_GetParam(CFG_PARAM_BAND_FMAX) &&
          (fbkup % 1000) == 0))
    {
        CFG_SetParam(CFG_PARAM_MEAS_F, 14000000ul);
        CFG_Flush();
    }

    LCD_FillRect(LCD_MakePoint(0,0), LCD_MakePoint(479,271), BackGrColor); // Graph rectangle
    FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, 120, 60, "Single Frequency Mode");
    Sleep(1000);
    LCD_FillRect(LCD_MakePoint(120,60), LCD_MakePoint(479,140), BackGrColor); // Graph rectangle
    if (-1 == OSL_GetSelected())
    {
        FONT_Write(FONT_FRANBIG, LCD_RED, BackGrColor, 80, 120, "No calibration file selected!");
        Sleep(200);
    }

    MEAS_DrawScreen();

    freqOld=0;//to ensure that frequency is shown in next step
    ShowF();

//   LCD_Rectangle(LCD_MakePoint(SCAN_ORIGIN_X - 1, SCAN_ORIGIN_Y-10), LCD_MakePoint(SCAN_ORIGIN_X + 201, SCAN_ORIGIN_Y + 22), LCD_BLUE);
    firstRun=0;
    InitScan500();
    //ShowHitRect(MeasHitArr);
    //ShowIncDec();

    MEAS_Loop();
}

//2.4.5 : parties fixes de l'écran, redessinées au retour de la page Cable
static void MEAS_DrawScreen(void)
{
    //Changed Buttons Layout to Bitmap style for Users request
    //KD8CEC
    //Draw Bottom Menu (Main Menu)
    MEAS_DrawBottomMenu();

    //Draw Top Menu
    LCD_DrawBitmap(LCD_MakePoint(  0, 0), imgbtn_empty80, imgbtn_empty80_size);
    LCD_DrawBitmap(LCD_MakePoint( 80, 0), imgbtn_empty80, imgbtn_empty80_size);
    LCD_DrawBitmap(LCD_MakePoint(160, 0), imgbtn_empty80, imgbtn_empty80_size);
    LCD_DrawBitmap(LCD_MakePoint(240, 0), imgbtn_empty80, imgbtn_empty80_size);
    LCD_DrawBitmap(LCD_MakePoint(320, 0), imgbtn_empty80, imgbtn_empty80_size);
    LCD_DrawBitmap(LCD_MakePoint(400, 0), imgbtn_empty80, imgbtn_empty80_size);

    //#define FREQ_FONT_COLOR LCD_RGB(2, 16, 77)
    #define FREQ_FONT_COLOR LCD_RGB(253, 229, 227)
    {   //2.3 (maquette) : libellés centrés, unité kHz
        static const char* const stp[6] = {"-500 kHz", "-100 kHz", "-10 kHz", "+10 kHz", "+100 kHz", "+500 kHz"};
        for (int b = 0; b < 6; b++)
            FONT_Write(FONT_FRAN, LCD_WHITE, 0, b * 80 + 40 - FONT_GetStrPixelWidth(FONT_FRAN, stp[b]) / 2, 10, stp[b]);
    }

    //Draw Smitchchart area
    LCD_RoundRect(LCD_MakePoint(278, 90), LCD_MakePoint(278 + 200 -1, 90 + 179-1),8,UI_GRID2); //2.3 (maquette)
    LCD_RoundRect(LCD_MakePoint(278, 65), LCD_MakePoint(278 + 99  -1, 58 + 30 -1),6,UI_GRID2);
    //LCD_Rectangle(LCD_MakePoint(0, 63), LCD_MakePoint(0 + 244 -1, 63 + 86 -1),LCD_RGB(150,150,150));
    //LCD_Rectangle(LCD_MakePoint(r->x1+1,r->y1+1), LCD_MakePoint(r->x2-2,r->y2-2),LCD_RGB(150,150,150));
}

static void MEAS_Loop(void)
{
    float delta, r, im;
    uint32_t f_mess;
    int l,k;
    uint32_t speedcnt = 0;
    bool first = true;
    DSP_RX rx, rx0, rmid;
    LCDPoint pt;
//MEASUREMENT_REDRAW:
    for(;;){
        while (TOUCH_Poll(&pt))
        {
            if(HitTest(MeasHitArr, pt.x, pt.y)==1){ //any button pressed?
                if (fChanged)
                {
                    MeasRedrawWindow = 1;
                    ShowF();
                }
                if (MeasRqExit+MeasRedrawWindow) break;
            }
            speedcnt++;
            if (speedcnt < 20)
                Sleep(100);
            else
                Sleep(30);
            if (speedcnt > 50)
                meas_maxstep = 2000000;
        }

        MeasRedrawWindow = 0;
        lastSig = lastMatch = 0; //2.3 : réécrire « Signal OK » / « LC match » après un redessin
        LCD_BeginFrame(); // 2.1 : double tampon
        LCD_FillRect(LCD_MakePoint(SCAN_ORIGIN_X, SCAN_ORIGIN_Y-9), LCD_MakePoint(SCAN_ORIGIN_X + 200, SCAN_ORIGIN_Y + 21), BackGrColor); // Graph rectangle
        LCD_RoundRect(LCD_MakePoint(SCAN_ORIGIN_X - 5, SCAN_ORIGIN_Y-10), LCD_MakePoint(SCAN_ORIGIN_X + 201, SCAN_ORIGIN_Y + 22), 4, UI_GRID2);
        FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, SCAN_ORIGIN_X - 20, SCAN_ORIGIN_Y - 35, "SWR 1 to 12, F +/- 500 kHz, step 10 kHz      ");
        ShowF();
        if (-1 == OSL_GetSelected())
        {
            FONT_Write(FONT_FRAN, LCD_RED, BackGrColor, 385, 54, "No OSL");// WK
        }
        else
        {
            OSL_CorrectZ(BAND_FMIN, 0+0*I); //To force lazy loading OSL file if it has not been loaded yet
            if (OSL_IsSelectedValid())
            {
                FONT_Print(FONT_FRAN, Color1, BackGrColor, 385, 54, "OSL: %s, OK", OSL_GetSelectedName());// WK
            }
            else
            {
                FONT_Print(FONT_FRAN, LCD_YELLOW, BackGrColor, 385, 54, "OSL: %s, BAD", OSL_GetSelectedName());// WK
            }
        }

        if (OSL_IsErrCorrLoaded())
        {
            FONT_Write(FONT_FRAN, Color1, BackGrColor, 385, 70, "HW cal: OK");// WK
        }
        else
        {
            FONT_Write(FONT_FRAN, LCD_RED, BackGrColor, 385, 70, "HW cal: NO");// WK
        }
        f_mess=CFG_GetParam(CFG_PARAM_MEAS_F);
        GEN_SetMeasurementFreq(f_mess);
        DSP_Measure(f_mess, 1, 1, 1);
        Sleep(2);
        rmid= rx = DSP_MeasuredZ();

        DrawSmallSmith(380, 180, 80, rx);
        MeasurementModeDraw(rx);
        LCD_EndFrame();

        if(MeasMagDif>=10.5f){
            Sleep(1000);
        }
        speedcnt = 0;// ********************** ??
    //Main window cycle
        l=k=0;
        while(! MeasRedrawWindow)
        {
            while (TOUCH_Poll(&pt))
            {
                if(HitTest(MeasHitArr, pt.x, pt.y)==1){ //any button pressed?
                    if (fChanged)
                    {
                        MeasRedrawWindow = 1;
                        ShowF();
                    }
                    if (MeasRqExit + MeasRedrawWindow) break;
                }
                speedcnt++;
                if (speedcnt < 20)
                    Sleep(100);
                else
                    Sleep(30);
                if (speedcnt > 50)
                    meas_maxstep = 2000000;
            }
            Scan500(l++,k);

            f_mess=CFG_GetParam(CFG_PARAM_MEAS_F);
            GEN_SetMeasurementFreq(f_mess);
            Sleep(2);
            DSP_Measure(f_mess, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
            rx0= DSP_MeasuredZ();
            if(first || (l==1)){
                first=false;
                rmid= rx0;
            }
            else{
                r = crealf(rx0);
                im = cimagf(rx0);
                rmid= 0.95*crealf(rmid)+0.05f*r + I*(0.95f*cimagf(rmid)+0.05f*im);
            }
            if(l>=20) {
                l=0;
                k=(k+2)%5;//0 2 4 1 3 0...

                LCD_BeginFrame(); // 2.1 : tout l'affichage d'un coup, dans la couche cachÃ©e
                MeasurementModeDraw(rmid);
                if(MeasMagDif<10.5f){
                    DrawSmallSmith(380, 180, 80, rx);
                    MeasurementModeGraph(rx);
                }
                LCD_EndFrame();
                if(MeasMagDif>=10.5f) Sleep(10);// open - nothing connected
            }

           // DSP_Measure(CFG_GetParam(CFG_PARAM_MEAS_F), 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
           // rx0 = DSP_MeasuredZ();
            delta = fabsf(crealf(rx0)-crealf(rx));
            delta+=fabsf(cimagf(rx0)-cimagf(rx));
            delta=delta/(crealf(rx0)+crealf(rx));
            if(delta>0.4){// was 0.06
                //2.3 : grosse variation d'impédance : on affiche tout de suite la nouvelle valeur, sans effacer
                //l'écran ni le petit graphe (avant : redessin complet et graphe repris à zéro à chaque tour)
                rx=rx0;
                rmid=rx0;
                LCD_BeginFrame();
                MeasurementModeDraw(rx0);
                if(MeasMagDif<10.5f)
                    DrawSmallSmith(380, 180, 80, rx0);
                LCD_EndFrame();
            }
            //if (DSP_MeasuredMagVmv() < 1.)
            {   //2.3 : « Signal OK » et « LC match » réécrits seulement quand ils changent
                int sig = DSP_MeasuredMagVmv() < 0.3f ? 1 : 2;
                if (sig != lastSig)
                    FONT_Write(FONT_FRAN, sig == 1 ? LCD_RED : Color1, BackGrColor, 385, 38, sig == 1 ? "No signal  " : "Signal OK  ");// WK
                lastSig = sig;
                int mt = isMatch ? 2 : 1;
                if (mt != lastMatch)
                {
                    LCD_FillRect(LCD_MakePoint(281, 67), LCD_MakePoint(383, 85), BackGrColor); //effacer l'ancien libellé (« Smith diagram » est plus long)
                    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 295, 68, isMatch ? "Smith diagram " : "LC match      ");
                }
                lastMatch = mt;
            }
            if(isMatch)
                MeasureFrequency();
            uint32_t speedcnt = 0;
            meas_maxstep = 500000;

            while (TOUCH_Poll(&pt))
            {
                if(HitTest(MeasHitArr, pt.x, pt.y)==1){ //any button pressed?
                    if (fChanged)
                    {
                        MeasRedrawWindow = 1;
                        ShowF();
                    }
                    if (MeasRqExit+MeasRedrawWindow) break;
                }
                speedcnt++;
                if (speedcnt < 20)
                    Sleep(100);
                else
                    Sleep(30);
                if (speedcnt > 50)
                    meas_maxstep = 2000000;
            }

            if (MeasRqExit)
            {
                GEN_SetMeasurementFreq(0);
                TRACK_Beep(1);

                return;
            }
            speedcnt = 0;
            meas_maxstep = 500000;
            if (fChanged)
            {
                MeasRedrawWindow = 1;
                InitScan500();
                CFG_Flush();
                fChanged = 0;
            }
            Sleep(5);
        }
    }
}
