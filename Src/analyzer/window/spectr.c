/*
 *   (c) Wolfgang Kiefer, DH1AKF, 2018
 *   woki@online.de
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <math.h>
#include "arm_math.h"
#include <complex.h>
#include <string.h>

#include "LCD.h"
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
#include "panfreq.h"
#include "textbox.h"
#include "spectr.h"
#include "fftwnd.h"
#include "sdram_heap.h"
#include "uitheme.h" //2.3 (maquette)
#include "help.h" //2.3
#include "multiswr.h" //2.4.6
extern void NET_Poll(void);

extern void Beep(int duration);
extern uint32_t HAL_GetTick(void);
extern volatile uint32_t autosleep_timer;

extern int16_t audioBuf[(NSAMPLES + NDUMMY) * 2];
extern void GEN_SetLOFreq(uint32_t frqu1);
extern unsigned long GetUpper(int i);
extern unsigned long GetLower(int i);
//extern float rfft_mags[NSAMPLES/2]; //not extern, just static in fftwnd.c
float *rfft_mags;

extern float rfft_input[NSAMPLES];
extern float rfft_output[NSAMPLES];
extern const float complex *prfft;
extern float windowfunc[NSAMPLES];

int SpectrumExec(int graph);

#define Fieldw1 70
#define FieldH 36

static const uint32_t Scale_Factors[]={10,8,10,10,8,10,10,8,10,10,8,10,10,8,10,10};
static int16_t maxMag;
static int16_t mag;
static int m, AreaSelected, cycl3;
static unsigned long upper, lower;
static BANDSPAN span;
static int selector, sExit;
static int auto1, sScan_Meas, sRepaint;
static LCDPoint pt;
static int FreqFound;
static uint32_t f1;// kHz
static unsigned long actFreq;
static uint32_t  power00;
static float SumVal;


static void Calc_fft_audiobuf(int ch)
{
    //Only one channel
    int i;
    arm_rfft_fast_instance_f32 S;

    int16_t* pBuf = &audioBuf[NDUMMY + (ch != 0)];
    for(i = 0; i < NSAMPLES; i++)
    {

        rfft_input[i] = (float)*pBuf* windowfunc[i];// Blackman window
        pBuf += 2;
    }

    arm_rfft_fast_init_f32(&S, NSAMPLES);
    arm_rfft_fast_f32(&S, rfft_input, rfft_output, 0);

    for (i = 0; i < NSAMPLES/2; i++)
    {
        float complex binf = prfft[i];
        rfft_mags[i] = cabsf(binf) / (NSAMPLES/2);
    }
}

static float Maxmag, Average;

int CalcMaxBin(unsigned long frqu1){
int n,idxmax = -1;
float Val;

    if(frqu1!=0)// 0: don't toggle frequency
        GEN_SetLOFreq(frqu1);
    DSP_Sample();
    Calc_fft_audiobuf(0);
    //Calculate max magnitude bin
    SumVal=0.0;
    for (n = 4; n < 193; n++)// 400 Hz .. 18 kHz
    {
        Val=rfft_mags[n];
        SumVal+=Val;
        if (Val > Maxmag)// over full search area
        {
            Maxmag = Val;
            idxmax = n;
        }
    }
                    // calculate noise background:
    if (idxmax < 0) //2.4.6 : nothing above Maxmag : no peak (rfft_mags[-2] was read)
        return 0;
    SumVal-=Maxmag;//exclude maximum
    SumVal-=fabsf(rfft_mags[idxmax-1]);// exclude neighbors of maximum
    SumVal-=fabsf(rfft_mags[idxmax+1]);
    Average=(2*Average+SumVal/186)/3;

    if(Maxmag>2*Average)// Maximum minus medium value/ Maximum
        return idxmax;
    else return 0;// no peak in the bin's
}


static int counter;
//static char string1[40];
static unsigned long fx;
static int binx, found;
static int ffVotes;         //2.4.6 : agreement of the last precise reading
#define FF_VOTES_OK 6

static const int dBs[]={10,0,-10,-20,-30,-40,-50,-60,-70};
//static uint32_t color;// for testing purposes
static float signal;
static int breaker;

//=====================================================================
// 2.4.6 : Find Freq. screen redone. Three searches (My range, Band set = sets of Multi SWR,
// All HF), result with the band / channel, level bar; Set range, Repeat, Show spectrum,
// Self-test. The search itself (SpectrumExec) is unchanged.
//---------------------------------------------------------------------
#define FF_MYRANGE  0
#define FF_BANDSET  1
#define FF_ALLHF    2
#define C_FIND      LCD_RGB(76, 175, 80)
#define C_SEL       LCD_RGB(94, 53, 177)

static int ffMode = FF_MYRANGE;
static int ffSet = 4;                 //PMR / LPD
static int ffRepeat, ffTest, ffSpectrum;
static unsigned long rLo = 3500000ul, rHi = 3900000ul;  //My range, Hz
static int ffBand, ffNBands;          //progress of a band set search
static const char *ffWhat = "";       //name of the band being searched
static uint32_t ffLastProg;
static MS_BANDLIST ffList;

typedef struct { int x, y, w, h, id; } FF_HIT;
static FF_HIT ffHits[16];
static int ffNHits;

static void ff_hit(int x, int y, int w, int h, int id)
{
    if (ffNHits < 16)
        ffHits[ffNHits++] = (FF_HIT){ x, y, w, h, id };
}

static int ff_hit_test(LCDPoint p)
{
    for (int i = ffNHits - 1; i >= 0; i--)
        if ((int)p.x >= ffHits[i].x && (int)p.x < ffHits[i].x + ffHits[i].w &&
            (int)p.y >= ffHits[i].y && (int)p.y < ffHits[i].y + ffHits[i].h)
            return ffHits[i].id;
    return -1;
}

static void ff_text_c(FONTS f, LCDColor c, int x0, int x1, int y, const char *s)
{
    FONT_Write(f, c, 0, (x0 + x1 + 1) / 2 - FONT_GetStrPixelWidth(f, s) / 2, y, s);
}

static void ff_btn(int n, const char *label, LCDColor fill, int id)
{
    int x = 80 + n * 100;
    LCD_FillRect(LCD_MakePoint(x, 237), LCD_MakePoint(x + 99, 271), UI_BG);
    UI_FamilyFace(x + 2, 239, x + 97, 269, fill);
    ff_text_c(FONT_FRAN, UI_TEXT1, x, x + 99, 246, label);
    ff_hit(x, 237, 100, 35, id);
}

static void fmt_hz(char *s, unsigned long hz)
{   //MHz, 3 decimals, rounded to the nearest kHz (as the old One Band)
    hz += 500ul;
    sprintf(s, "%lu.%03lu", hz / 1000000ul, (hz / 1000ul) % 1000ul);
}

static void ff_header(void)
{
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(479, 29), UI_BAR);
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(3, 29), C_FIND);
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 10, 7, "Find Freq.");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 100, 7, "strongest signal on the RF socket");
}

static void ff_modes(void)
{
    char a[24], b[24], s[64];
    for (int i = 0; i < 3; i++)
    {
        int y = 36 + i * 62, on = (i == ffMode);
        const char *t, *sub;
        if (i == FF_MYRANGE)
        {
            fmt_hz(a, rLo);
            fmt_hz(b, rHi);
            sprintf(s, "%s - %s", a, b);
            t = "My range";
            sub = s;
        }
        else if (i == FF_BANDSET)
        {
            t = "Band set  >";
            sub = MS_GetBands(ffSet, &ffList) ? ffList.name : "(choose)";
        }
        else
        {
            t = "All HF";
            sub = "0.5 - 30 MHz";
        }
        LCD_FillRect(LCD_MakePoint(4, y), LCD_MakePoint(156, y + 56), UI_BG);
        LCD_FillRoundRect(LCD_MakePoint(4, y), LCD_MakePoint(156, y + 56), 6, on ? C_SEL : UI_CARD);
        LCD_RoundRect(LCD_MakePoint(4, y), LCD_MakePoint(156, y + 56), 6, on ? UI_TEXT1 : UI_GRID2);
        FONT_Write(FONT_FRAN, UI_TEXT1, 0, 12, y + 6, t);
        FONT_Write(FONT_FRAN, on ? UI_TEXT1 : UI_TEXT2, 0, 12, y + 30, sub);
        ff_hit(4, y, 153, 57, 10 + i);
    }
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BG, 6, 222, "Tap = search");
}

static void ff_bar(void)
{
    int n = 0; //forget the old bar buttons
    for (int i = 0; i < ffNHits; i++)
        if (ffHits[i].y < 237)
            ffHits[n++] = ffHits[i];
    ffNHits = n;
    LCD_FillRect(LCD_MakePoint(0, 237), LCD_MakePoint(479, 271), UI_BG);
    UI_HomeButton(0, 237, 79, 271);
    ff_hit(0, 237, 48, 35, 0);
    ff_btn(0, "Set range", C_SEL, 1);
    ff_btn(1, ffRepeat ? "Repeat: on" : "Repeat", ffRepeat ? UI_OK : UI_BTN, 2);
    ff_btn(2, ffSpectrum ? "Show number" : "Show spectrum", LCD_RGB(0, 121, 107), 3);
    ff_btn(3, ffTest ? "Self-test: on" : "Self-test", ffTest ? UI_EXIT : UI_BTN, 4);
}

static void ff_panel(void)
{
    LCD_FillRoundRect(LCD_MakePoint(164, 36), LCD_MakePoint(474, 228), 8, UI_CARD);
}

static void ff_hint(void)
{
    ff_panel();
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 50, "Choose a search on the left.");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 74, "Signal above about -40 dBm on the RF socket.");
    FONT_Write(FONT_FRAN, UI_WARN, 0, 178, 98, "Never connect a transmitter directly:");
    FONT_Write(FONT_FRAN, UI_WARN, 0, 178, 116, "use antennas at a distance, or an attenuator.");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 150, "Self-test: the analyzer sends itself 3.5 MHz.");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 168, "Then All HF should find about 3.500 MHz.");
}

static void ff_draw(void)
{
    LCD_FillAll(BackGrColor);
    ffNHits = 0;
    ff_header();
    ff_modes();
    ff_bar();
}

//Called by SpectrumExec(0) during a search
static void FF_Progress(unsigned long f)
{
    NET_Poll(); //keeps the network alive during a long search
    uint32_t t = HAL_GetTick();
    if (t - ffLastProg < 150)
        return;
    ffLastProg = t;
    char a[20], s[48];
    float span = (float)(upper - lower) + 36000.f;
    float p = span > 0 ? ((float)(upper + 18000) - (float)f) / span : 0;
    if (p < 0) p = 0;
    if (p > 1) p = 1;
    if (ffNBands > 1)
        p = (ffBand + p) / ffNBands;
    LCD_BeginFrame();
    ff_panel();
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 46, "Searching...");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, 68, ffWhat);
    fmt_hz(a, f);
    sprintf(s, "%s MHz", a);
    FONT_Write(FONT_FRANBIG, UI_TEXT1, 0, 178, 90, s);
    LCD_FillRoundRect(LCD_MakePoint(178, 140), LCD_MakePoint(460, 152), 4, LCD_RGB(40, 44, 56));
    if (p > 0.02f)
        LCD_FillRoundRect(LCD_MakePoint(178, 140), LCD_MakePoint(178 + (int)(282 * p), 152), 4, UI_ACCENT);
    if (ffNBands > 1)
    {
        sprintf(s, "band %d of %d", ffBand + 1, ffNBands);
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 160, s);
    }
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 200, "Touch the screen to stop");
    LCD_EndFrame();
}

//Level of the found signal, dBm (not calibrated), and voltage in mV. 0 if below the trigger
static int ff_level(float mag, unsigned long f, float *mv, float *dbm)
{
    unsigned long fmaxSIhz = CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ);
    float pm = mag * 5.0f;
    if (f > fmaxSIhz)
        pm *= 1.5f;
    if (pm <= 164.0f) //~ -40 dBm
        return 0;
    if (pm > 500.0f)
        pm = pm * 0.0149f - 0.5587f;
    else
        pm = pm * 0.0137f - 0.0462f;
    *mv = pm;
    *dbm = 10.0f * log10f(pm * pm / 50000.0f);
    return 1;
}

static void ff_result(int ok, unsigned long fsig, float mag)
{
    char s[48], a[24];
    float mv, dbm;
    LCD_BeginFrame();
    ff_panel();
    if (!ok || !ff_level(mag, fsig, &mv, &dbm))
    {
        FONT_Write(FONT_FRANBIG, UI_TEXT2, 0, 178, 60, "No signal found");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 110, "Nothing above about -40 dBm here.");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 130, "Transmit closer, or check the range.");
        LCD_EndFrame();
        return;
    }
    FONT_Write(FONT_FRAN, UI_GOOD, 0, 178, 42, "Found");
    fmt_hz(a, fsig);
    FONT_Write(FONT_FRANBIG, UI_TEXT1, 0, 178, 62, a);
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 182 + FONT_GetStrPixelWidth(FONT_FRANBIG, a), 76, "MHz");
    MS_BandName(fsig, s);
    if (s[0])
        FONT_Write(FONT_FRANBIG, UI_ACCENT, 0, 178, 104, s);
    if (mv >= 1000.f)
        sprintf(s, "P %.0f dBm     U %.2f V", dbm, mv / 1000.f);
    else
        sprintf(s, "P %.0f dBm     U %.1f mV", dbm, mv);
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, 144, s);
    float p = (dbm + 60.f) / 60.f;
    if (p < 0.02f) p = 0.02f;
    if (p > 1.f) p = 1.f;
    LCD_FillRoundRect(LCD_MakePoint(178, 168), LCD_MakePoint(460, 180), 4, LCD_RGB(40, 44, 56));
    LCD_FillRoundRect(LCD_MakePoint(178, 168), LCD_MakePoint(178 + (int)(282 * p), 180), 4, dbm > -10.f ? UI_BAD : UI_WARN);
    {   //scale under the bar : -60 at the left end, 0 dBm at the right end
        static const int dv[4] = { -60, -40, -20, 0 };
        for (int k = 0; k < 4; k++)
        {
            char l[12];
            sprintf(l, k == 3 ? "%d dBm" : "%d", dv[k]);
            int x = 178 + 282 * (dv[k] + 60) / 60, w = FONT_GetStrPixelWidth(FONT_FRAN, l);
            x = k == 0 ? x : (k == 3 ? x - w : x - w / 2);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, x, 184, l);
        }
    }
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 206, "Level not calibrated: to compare only");
    LCD_EndFrame();
}

//2.4.6 : puts the LO 8 kHz above the candidate c. The real signal must then be
//in the bin of 8 kHz (85). Returns 1 with the refined frequency in *fr.
static int ff_check(unsigned long c, unsigned long *fr)
{
    unsigned long lo = c + 8000ul;
    Maxmag = 0;
    int b = CalcMaxBin(lo);
    if (b == 0 || b < 81 || b > 89)
        return 0;
    *fr = lo - (unsigned long)(b * 93.75f + 0.5f);
    return 1;
}

//2.4.6 : estimate independent of the mixer side. The LO is moved in 3 kHz steps
//over +-45 kHz around c. Each peak gives two candidates (LO-b, LO+b); the real
//signal is the candidate found again at most steps (*nv), and their mean is returned.

static unsigned long ff_vote(unsigned long c, int *nv)
{
    static float cand[62];
    int nc = 0, best = -1, bn = 0;
    *nv = 0;
    if (c < 50000ul) //the LO steps go 45 kHz below c
        return 0;
    for (int i = -15; i <= 15; i++)
    {
        unsigned long lo = c + 3000ul * (unsigned long)(i + 15) - 45000ul;
        Maxmag = 0;
        int b = CalcMaxBin(lo);
        if (b)
        {
            cand[nc++] = (float)lo - b * 93.75f;
            cand[nc++] = (float)lo + b * 93.75f;
        }
    }
    for (int i = 0; i < nc; i++)
    {
        int n = 0;
        for (int j = 0; j < nc; j++)
            if (fabsf(cand[j] - cand[i]) < 400.f)
                n++;
        if (n > bn) { bn = n; best = i; }
    }
    *nv = bn;
    if (best < 0)
        return 0;
    double sum = 0; int n = 0;
    for (int j = 0; j < nc; j++)
        if (fabsf(cand[j] - cand[best]) < 400.f) { sum += cand[j]; n++; }
    return (unsigned long)(sum / n + 0.5);
}

//Search between lo and hi (Hz). Returns -1 if stopped by a touch, 1 if a peak, 0 if none.
//*fs = frequency of the peak, *mag = its magnitude
static int ff_search(unsigned long lo, unsigned long hi, unsigned long *fs, float *mag)
{
    lower = lo;
    upper = hi;
    Maxmag = 0.5;
    int res = SpectrumExec(0);
    if (res == -1)
        return -1;
    if (res < 2)
        return 0;
    if (fx > 100000000ul || hi - lo > 300000ul)
    {   //fine search around the peak (as the old One Band / Full Scale)
        unsigned long w = fx > 100000000ul ? 20000ul : 100000ul;
        lower = fx > w ? fx - w : 0;
        upper = fx + w;
        res = SpectrumExec(0);
        if (res == -1)
            return -1;
    }
    float m = Maxmag;
    long off = (long)(binx * 93.75f);
    unsigned long c1 = (unsigned long)((long)fx - off), c2 = (unsigned long)((long)fx + off), fr;
    //The mixer cannot tell a signal below the LO from one above it (image).
    //Check the expected side first, then the image, by listening 8 kHz above.
    int chk = 0, nv = 0;
    if (ff_check(c1, &fr))
        chk = 1;
    else if (ff_check(c2, &fr))
        chk = 2;
    *fs = chk ? fr : c1;
    unsigned long fv = ff_vote(*fs, &nv);
    ffVotes = nv;
    if (!chk && nv < FF_VOTES_OK)
        return 0; //neither check agrees : noise, not a signal
    if (nv >= FF_VOTES_OK && fv)
        *fs = fv; //averaged over many LO steps: the most precise
    *mag = m;
    return 1;
}

//Runs the search of the current mode. -1 if stopped
static int ff_run(void)
{
    unsigned long fbest = 0, f;
    float mbest = 0, m;
    int any = 0, r;
    ffLastProg = 0;
    if (ffMode == FF_BANDSET)
    {
        if (!MS_GetBands(ffSet, &ffList))
            return 0;
        int idx[MS_LIST_MAX], n = 0;
        unsigned long fmx = CFG_GetParam(CFG_PARAM_BAND_FMAX);
        for (int k = 0; k < ffList.n; k++)
            if (ffList.on[k] && ffList.f1[k] >= 500000ul && (!fmx || ffList.f0[k] <= fmx))
                idx[n++] = k;
        ffNBands = n;
        for (ffBand = 0; ffBand < n; ffBand++)
        {
            int k = idx[ffBand];
            unsigned long lo = ffList.f0[k], hi = ffList.f1[k];
            if (hi - lo < 20000ul)
            {   //a channel : search a little around it
                unsigned long c = (lo + hi) / 2;
                lo = c - 10000ul;
                hi = c + 10000ul;
            }
            ffWhat = ffList.bname[k];
            lower = lo;
            upper = hi;
            ffLastProg = 0;
            FF_Progress(hi + 18000ul); //shows the band before its search starts
            r = ff_search(lo, hi, &f, &m);
            if (r < 0)
                return -1;
            if (r > 0 && m > 1.1f * mbest)
            {
                mbest = m;
                fbest = f;
                any = 1;
            }
        }
    }
    else
    {
        ffNBands = 1;
        ffBand = 0;
        ffWhat = ffMode == FF_ALLHF ? "All HF" : "My range";
        lower = ffMode == FF_ALLHF ? 500000ul : rLo;
        upper = ffMode == FF_ALLHF ? 30000000ul : rHi;
        FF_Progress(upper + 18000ul);
        r = ffMode == FF_ALLHF ? ff_search(500000ul, 30000000ul, &fbest, &mbest) : ff_search(rLo, rHi, &fbest, &mbest);
        if (r < 0)
            return -1;
        any = r > 0;
    }
    ff_result(any, fbest, mbest);
    return any;
}

//2.4.6 : My range is kept on the SD (/aa/findfreq.txt : "lo hi" in Hz)
#define FF_RANGE_FILE "/aa/findfreq.txt"
static void ff_range_load(void)
{
    FIL f;
    char b[40];
    UINT n = 0;
    if (f_open(&f, FF_RANGE_FILE, FA_READ) != FR_OK)
        return;
    f_read(&f, b, sizeof(b) - 1, &n);
    f_close(&f);
    b[n] = 0;
    unsigned long lo, hi;
    if (sscanf(b, "%lu %lu", &lo, &hi) == 2 && lo >= 100000ul && hi > lo && hi <= 1500000000ul)
    {
        rLo = lo;
        rHi = hi;
    }
}

static void ff_range_save(void)
{
    FIL f;
    char b[40];
    UINT n;
    int len = sprintf(b, "%lu %lu\n", rLo, rHi);
    if (f_open(&f, FF_RANGE_FILE, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        return;
    f_write(&f, b, (UINT)len, &n);
    f_close(&f);
}

static void ff_set_range(void)
{
    if (span > 15)
        span = 15;
    PanFreqWindow(&f1, &span);
    if (CFG_GetParam(CFG_PARAM_PAN_CENTER_F) && span >= 5)
    {
        rHi = (f1 + BSVALUES[span] / 2) * 1000ul;
        rLo = (f1 - BSVALUES[span] / 2) * 1000ul;
    }
    else
    {
        rLo = f1 * 1000ul;
        rHi = (f1 + BSVALUES[span]) * 1000ul;
    }
    if (rLo < 100000ul)
        rLo = 100000ul;
    ffMode = FF_MYRANGE;
    ff_range_save();
}

static void ff_set_test(int on)
{
    ffTest = on;
    GEN_SetF0Freq(on ? 3500000ul : 0);
}


int Delta(int binMax0, int binMax1, int binMax2){
    breaker=0;
    if((binMax0+binMax1+binMax2==0)){
            breaker=9;
            return 0;
    }
    if((binMax0!=0)&&(binMax1!=0)){
        if((binMax1<=16)&&(binMax0-binMax1>=158)&&(binMax0-binMax1<=162)){
            //color=LCD_COLOR_LIGHTMAGENTA;
            return -binMax0;
        }
        else if((binMax1>=164)&&(binMax1-binMax0>=158)&&(binMax1-binMax0<=162)){// ????****
            //color=LCD_COLOR_YELLOW;
            return binMax0;
        }
    }
     if((binMax1!=0)&&(binMax2!=0)){
        if((binMax2-binMax1>=14)&&(binMax2-binMax1<=18)){
            //color=LCD_COLOR_GREEN;
            return binMax2-176;
        }
        else{
            if((binMax1-binMax2>=14)&&(binMax1-binMax2<=18))
            //color=LCD_COLOR_BLUE;
            return -(176+binMax2);
        }
    }
    if((binMax0>=32)&&(binMax1+binMax2 ==0)){
        //color=LCD_COLOR_RED;
        return binMax0;
    }
    if((binMax0!=0)&&((binMax1!=0)||(binMax2!=0))){
        //color=LCD_COLOR_LIGHTYELLOW;
        return -binMax0;
       }


    if((binMax0+binMax1 ==0)&&(binMax2>=176)){
        //color=LCD_COLOR_LIGHTGREEN;
        return -(binMax2+176);
    }

    if((binMax0!=0)&&(binMax2!=0)&&(binMax0+binMax2>=174)&&(binMax0+binMax2<=178)){
        //color=LCD_COLOR_ORANGE;
        return binMax2-176;
    }
    //No pattern recognised: handle it like "no signal" instead of returning garbage
    breaker=9;
    return 0;
}

void ShowSpectLine(int x){
int y,h;
    h=LCD_GetHeight();

    if((x<480)&&(x>29)&&(signal>0)){
        y = (int) 60 * log10f(signal);
        y = (int)(h- 23 - y);
        if(y<0) y=0;
        if (y >h-69) y=h-69;
        LCD_Line(LCD_MakePoint(x , h-70), LCD_MakePoint(x , y), UI_CURVE);//TextColor
        LCD_Line(LCD_MakePoint(x , y+1), LCD_MakePoint(x , 2), BackGrColor);
    }
}

int SpectrumExec(int graph){

float sum1, flabel, Scalefact,Scalefact1,MaxiMag,steps,MaxMag0,MaxMag1,MaxMag2, Faktor, Faktor1, testFreq, fraction;
int AggregatedPoints,x,lastX,y,l,h,w,k, x0, delta, n, KeyBreaker, case1, UpSb;
int found=0, yofs, LastX, pos;
uint32_t power, t;
unsigned long FLow;
char s[20];
char f[25];
int MaxiBin, binMax0, binMax1, binMax2, linediv, lmod;
unsigned long MaxiFreq, fmaxSIhz = CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ);

    KeyBreaker=0;
    Maxmag=0.0;
    MaxiMag=0.0;
    Average=0.0;
    h=LCD_GetHeight();
    LastX=LCD_GetWidth()+1;
    steps=(upper-lower)/17500.0f;// in 17.5 kHz steps
    if(graph==1){
        if(Scale_Factors[span]==8) {
            linediv=11;
            lmod=40;
        }
        else {
            linediv=9;
            lmod=50;
        }
        k=linediv*lmod;
    }
    else k=450;
    Faktor1=steps*94/k;
    Faktor=(float)((float)k/(upper-lower));
    AggregatedPoints=(steps+225)/k;// number of measures, aggregated to 1 point (rounded)
    if(AggregatedPoints<=1) AggregatedPoints=1;

    if(graph==1){
        fraction=(float)((upper-lower)/Scale_Factors[span])/5000000.f;
        k=470-k;
        for (n = 0; n <= lmod; n++) {//Scale_Factors[span]
            x = k + n * linediv;
            if (n % 5 == 0){
                if (n % 10 == 0){
                    flabel = (float)(lower/1000000.f + n*fraction);// ??
                    if(fraction<0.001)
                        sprintf(f, "%.4f", flabel);
                    else if(flabel>99.99)
                        sprintf(f, "%.2f", flabel);
                    else if(flabel>9.99)
                        sprintf(f, "%.2f", flabel);
                    else
                        sprintf(f, "%.3f", flabel);

                    w = FONT_GetStrPixelWidth(FONT_SDIGITS, f);
                    l= x -8 - w / 2;
                    if(l<0)l=0;

                    if(l+w>460) l=460-w;
                    FONT_Write(FONT_FRAN, TextColor, BackGrColor, l, 210, f);
                    LCD_VLine(LCD_MakePoint(x-1, 205), 5, UI_BAD);
                    LCD_VLine(LCD_MakePoint(x+1, 205), 5, UI_BAD);
                }
                LCD_VLine(LCD_MakePoint(x, 205), 5, UI_BAD);
            }
            else
            {
                LCD_VLine(LCD_MakePoint(x, 205), 5, UI_WARN);
            }
        }
        if(upper-lower<50000){
            GEN_SetLOFreq(lower);
            Faktor=(float)(upper-lower)/40000;
                if(Faktor==1){
                    if(TOUCH_IsPressed()) {
                        if (TOUCH_Poll(&pt))  return -1;
                    }
                    DSP_Sample();
                    Calc_fft_audiobuf(0);
                    for (n = 0; n < 225; n++)// 0 Hz .. 20.625 kHz
                    {
                        signal=rfft_mags[n];
                        x=30+n*0.975f;
                        ShowSpectLine(x);
                    }
                    GEN_SetLOFreq(upper);
                    if(TOUCH_IsPressed()) {
                        if (TOUCH_Poll(&pt))  return -1;
                    }
                    DSP_Sample();
                    Calc_fft_audiobuf(0);
                    for (n = 0; n < 225; n++)// 0 Hz .. 20.625 kHz
                    {
                        signal=rfft_mags[n];
                        x=470-n*0.975f;
                        ShowSpectLine(x);
                    }
                }
                else if(Faktor==0.5f){
                    if(TOUCH_IsPressed()) {
                        if (TOUCH_Poll(&pt))  return -1;
                    }
                    DSP_Sample();
                    Calc_fft_audiobuf(0);
                    for (n = 0; n < 225; n++)// 0 Hz .. 20.625 kHz
                    {
                        signal=rfft_mags[n];
                        x=30+2*n*0.975f;
                        ShowSpectLine(x);
                    }
                }

                else{
                    for(k=0;k<1/Faktor;k++){
                        GEN_SetLOFreq(lower+k*97.5*Faktor);
                        if(TOUCH_IsPressed()) {
                            if (TOUCH_Poll(&pt))  return -1;
                        }
                        DSP_Sample();
                        Calc_fft_audiobuf(0);
                        for (n = 0; n < 2*225*Faktor; n++)// 0 Hz .. 20.625 kHz
                        {
                            signal=rfft_mags[n];
                            x=30+((float)n/Faktor+k)*0.975f;
                            ShowSpectLine(x);
                        }
                    }
                }

                for (n = 0; n < 7; n++) {// paint vertical scale
                    yofs = n*27+16;
                    sprintf(s, "%d", (int)dBs[n]);
                    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 5, yofs-9, s);
                    LCD_HLine(LCD_MakePoint(30, yofs), 450, UI_GRID);
                }
        return 2;
        }
    }
    k=0;
    Maxmag=0;
    Average=0.;
    if(AggregatedPoints>1){
        for(actFreq=upper+18000;actFreq>=lower-18000; ){// 3 ms per step
            sum1=0.;
            for(l=0;l<AggregatedPoints;l++){
                if(TOUCH_IsPressed()) {
                    if (TOUCH_Poll(&pt))  return -1;
                }
                sum1=0.0;//Maxmag/1000;//++++++++++++++++++++++++++++++++++++++++++
                binMax0=CalcMaxBin(actFreq);
                if(Maxmag>sum1)sum1=Maxmag;
                if(Maxmag>MaxiMag){
                    MaxiMag=Maxmag;
                    MaxiBin=binMax0;
                    MaxiFreq=actFreq;
                }
                actFreq-=17500ul;
            }// end inner "for"

            if(TOUCH_IsPressed()) {
                if (TOUCH_Poll(&pt))  return -1;
            }
            Maxmag=0;
            actFreq+=17500ul;
            if(actFreq>fmaxSIhz) sum1*=1.5;
            signal=sum1;
            x=470-(int)((double)(upper-actFreq)*Faktor);
            if(graph==1){
                if((x>470-linediv*lmod)&&(x!=LastX)){
                    ShowSpectLine(x);
                    LastX=x;
                }
            }
            else{
                k++;
                if(k>3){ //2.4.6 : FF_Progress limits itself to ~7 updates a second
                    k=0;
                    FF_Progress(actFreq); //2.4.6
                }
            }
            actFreq-=17500ul;
            if(x<28) break;
        }// end for{}
    }

    else{
        breaker=0;
        LastX=LCD_GetWidth()+1;
        for(actFreq=upper+18000;actFreq>=lower-18000; ){// 3 ms per step
            if(TOUCH_IsPressed()) {
                if (TOUCH_Poll(&pt))  return -1;
            }
            Maxmag=0;
            binMax0=CalcMaxBin(actFreq);
            MaxMag0=Maxmag;
            Maxmag=0;
            binMax1=CalcMaxBin(actFreq-15000);
            MaxMag1=Maxmag;
            Maxmag=0;
            binMax2=CalcMaxBin(actFreq-16500);
            MaxMag2=Maxmag;
            if(MaxMag0>MaxMag1) signal=MaxMag0;
            else signal=MaxMag1;
            if(MaxMag2>signal) signal=MaxMag2;
            if(MaxMag0<signal*0.6) binMax0=0;
            if(MaxMag1<signal*0.6) binMax1=0;
            if(MaxMag2<signal*0.6) binMax2=0;
            delta=Delta(binMax0,binMax1,binMax2);
            if(breaker==9) signal=Average;
            breaker=0;
            if(signal>MaxiMag){
                MaxiMag=signal;
                MaxiBin=-delta;
                MaxiFreq=actFreq;
            }
            x=470-(int)((double)(upper-actFreq-delta*93.75f)*Faktor+0.5f);
            if(graph==1){
                if(actFreq>fmaxSIhz) signal*=1.5;
                if(x<LastX){
                    for(n=x;n<LastX;n++){
                        if((n<470)&&(n>29)) {
                            LCD_VLine(LCD_MakePoint(n,2), 201, BackGrColor);//delete old content
                        }
                        else break;
                    }
                }
                LastX=x;
                ShowSpectLine(x);
            }
            else{
                k++;
                if(k>3){ //2.4.6 : FF_Progress limits itself to ~7 updates a second
                    k=0;
                    FF_Progress(actFreq); //2.4.6
                }
            }
            actFreq-=52500;
        }// end "for"

    }
    if(graph==1){
        for (n = 0; n < 7; n++) {// paint vertical scale
            yofs = n*27+16;
            sprintf(s, "%d", (int)dBs[n]);
            FONT_Write(FONT_FRAN, TextColor, BackGrColor, 5, yofs-9, s);
            LCD_HLine(LCD_MakePoint(30, yofs), 450, UI_GRID);
        }
    }
    MaxMag0=MaxiMag;

    binx=CalcMaxBin(MaxiFreq-16000);//5000
    if(binx!=0){
        if(Maxmag>MaxiMag){
            MaxiMag=Maxmag;
            MaxiFreq=MaxiFreq-16000;
            MaxiBin=binx;
        }
    }
    binx=CalcMaxBin(MaxiFreq+14000);//2500
   if(binx!=0){
        if(Maxmag>MaxiMag){
            MaxiMag=Maxmag;
            MaxiFreq=MaxiFreq+14000;
            MaxiBin=binx;
        }
    }
    binx=CalcMaxBin(MaxiFreq+8000);//1000
    if(binx!=0){
        if(Maxmag>MaxiMag){
            MaxiMag=Maxmag;
            MaxiFreq=MaxiFreq+8000;
            MaxiBin=binx;
        }
    }
    if(MaxiFreq>fmaxSIhz) signal=1.5 * MaxiMag;
    else signal=MaxiMag;
    fx=MaxiFreq;
    binx=MaxiBin;
    if(graph==1){
        x=470-(int)((double)(upper-MaxiFreq+binx*93.75f)*Faktor+0.5f);
        testFreq=(float)(fx-(int)(float)(binx*93.75f+0.05))/1000;
        if(testFreq<100000)
            sprintf(f,"%.1f kHz ", (float)testFreq);
        else sprintf(f,"%.2f MHz ", (float)testFreq/1000);
        if(x<235) k=235;
        else k=45;
        if(signal>164)// trigger value
            FONT_Write(FONT_FRANBIG, TextColor, BackGrColor, k, 10, f);
        ShowSpectLine(x);// correction
    }
    Maxmag=MaxiMag;
    found=1;
    return 2;
}


//Spectrum of My range (or of the band set's first band), drawn by SpectrumExec(1)
static int ff_spectrum_once(void)
{
    if (ffMode == FF_BANDSET && MS_GetBands(ffSet, &ffList) && ffList.n)
    {
        lower = ffList.f0[0];
        upper = ffList.f1[0];
    }
    else if (ffMode == FF_ALLHF)
    {
        lower = 500000ul;
        upper = 30000000ul;
    }
    else
    {
        lower = rLo;
        upper = rHi;
    }
    for (span = 0; span < 15 && BSVALUES[span] * 1000ul < upper - lower; span++)
        ;
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(479, 232), BackGrColor);
    breaker = 0;
    return SpectrumExec(1);
}

void SPECTR_FindFreq(void)
{
    LCDPoint p;
    rfft_mags = (float *)SDRH_malloc(sizeof(float) * NSAMPLES / 2);
    if (f1 == 0)
    {
        span = 7;
        f1 = CFG_GetParam(CFG_PARAM_PAN_CENTER_F) == 0 ? 3500 : 3700;
    }
    GEN_Init();
    SetColours();
    ff_range_load();
    ff_set_test(0);
    ffRepeat = 0;
    ffSpectrum = 0;
    ff_draw();
    ff_hint();
    while (TOUCH_IsPressed())
        Sleep(10);
    int running = 0; //1 : a search to (re)start
    uint32_t tNext = 0;
    for (;;)
    {
        int id = -1;
        if (running && (int32_t)(HAL_GetTick() - tNext) >= 0)
        {
            int r = ffSpectrum ? ff_spectrum_once() : ff_run();
            if (r == -1)
            {   //stopped by a touch : that touch is the next command
                running = 0;
                if (ffSpectrum)
                    ff_bar();
                else
                {
                    ff_panel();
                    FONT_Write(FONT_FRANBIG, UI_TEXT2, 0, 178, 60, "Stopped");
                    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 110, "Tap a search on the left to start again.");
                }
                while (TOUCH_IsPressed())
                    Sleep(10);
                continue;
            }
            if (ffSpectrum)
                ff_bar();
            if (!ffRepeat)
                running = 0;
            tNext = HAL_GetTick() + 1000;
        }
        if (TOUCH_Poll(&p))
        {
            id = ff_hit_test(p);
            if (id >= 0)
                Beep(1);
            while (TOUCH_IsPressed())
                Sleep(10);
        }
        else
            Sleep(20);
        autosleep_timer = 30000;
        if (id < 0)
            continue;
        switch (id)
        {
        case 0: //Home
            ff_set_test(0);
            SDRH_free(rfft_mags);
            return;
        case 1: //Set range
            ff_set_range();
            ffSpectrum = 0;
            ff_draw();
            ff_hint();
            running = 1;
            tNext = 0;
            break;
        case 2: //Repeat
            ffRepeat = !ffRepeat;
            ff_bar();
            if (ffRepeat)
            {
                running = 1;
                tNext = 0;
            }
            else
                running = 0;
            break;
        case 3: //spectrum / number
            ffSpectrum = !ffSpectrum;
            if (ffSpectrum)
            {
                ffNHits = 0;
                LCD_FillAll(BackGrColor);
                ff_bar();
            }
            else
            {
                ff_draw();
                ff_hint();
            }
            running = 1;
            tNext = 0;
            break;
        case 4: //Self-test
            ff_set_test(!ffTest);
            ff_bar();
            break;
        case 10:
        case 11:
        case 12:
            if (id == 11)
            {
                int s = MS_ChooseSet("Find Freq.: search in which band set?", ffSet);
                if (s >= 0)
                    ffSet = s;
                ff_draw();
                if (s < 0)
                {
                    ff_hint();
                    break;
                }
            }
            ffMode = id - 10;
            ffSpectrum = 0;
            ff_modes();
            running = 1;
            tNext = 0;
            break;
        }
    }
}

//=====================================================================
// 2.4.6 : Frequency calibration. A signal of known frequency (PMR446 channel, beacon,
// carrier of a calibrated transmitter...) is measured like Find Freq. does; the error
// gives the true frequency of the Si5351 crystal, saved as "Si5351 correction".
//---------------------------------------------------------------------
#define CAL_TEAL_C  LCD_RGB(0, 150, 136)
static uint32_t fcRef = 446006250ul;    //PMR446 ch 1

static int fc_pmr_ch(uint32_t hz)
{   //1..16 if hz is a PMR446 channel, else 0
    if (hz < 446006250ul || hz > 446193750ul || (hz - 446006250ul) % 12500ul)
        return 0;
    return (int)((hz - 446006250ul) / 12500ul) + 1;
}

static int fc_trim(void)
{
    return (int)(int16_t)CFG_GetParam(CFG_PARAM_SI5351_CORR);
}

static void fc_mhz5(char *s, uint32_t hz)
{
    sprintf(s, "%lu.%05lu", (unsigned long)(hz / 1000000ul), (unsigned long)((hz % 1000000ul) / 10ul));
}

static void fc_trim_txt(char *s, int t)
{
    uint32_t x = CFG_GetParam(CFG_PARAM_SI5351_XTAL_FREQ);
    sprintf(s, "%+d Hz (%+.1f ppm)", t, x ? t * 1e6 / (double)x : 0.0);
}

static void fc_draw(int canSave)
{
    char a[24], s[48];
    HELP_SetTopic("FREQCAL"); //before UI_HomeButton, which draws the "?" of the current topic
    LCD_FillAll(BackGrColor);
    ffNHits = 0;
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(479, 29), UI_BAR);
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(3, 29), CAL_TEAL_C);
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 10, 7, "Frequency calibration");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 170, 7, "trim the crystal with a known signal");
    //Reference
    LCD_FillRoundRect(LCD_MakePoint(4, 36), LCD_MakePoint(156, 92), 6, UI_CARD);
    LCD_RoundRect(LCD_MakePoint(4, 36), LCD_MakePoint(156, 92), 6, UI_GRID2);
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 12, 42, "Reference, MHz");
    fc_mhz5(a, fcRef);
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 12, 66, a);
    ff_hit(4, 36, 153, 57, 20);
    //PMR446 channel - / +
    int ch = fc_pmr_ch(fcRef);
    LCD_FillRoundRect(LCD_MakePoint(4, 98), LCD_MakePoint(156, 154), 6, UI_CARD);
    LCD_RoundRect(LCD_MakePoint(4, 98), LCD_MakePoint(156, 154), 6, UI_GRID2);
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 12, 104, "PMR446 channel");
    if (ch)
        sprintf(s, "<  Channel %d  >", ch);
    else
        strcpy(s, "<  none  >");
    ff_text_c(FONT_FRAN, UI_TEXT1, 4, 156, 128, s);
    ff_hit(4, 98, 76, 57, 21);
    ff_hit(80, 98, 77, 57, 22);
    //Measure
    LCD_FillRoundRect(LCD_MakePoint(4, 160), LCD_MakePoint(156, 216), 6, C_FIND);
    ff_text_c(FONT_FRANBIG, UI_TEXT1, 4, 156, 172, "Measure");
    ff_hit(4, 160, 153, 57, 23);
    //bar
    LCD_FillRect(LCD_MakePoint(0, 237), LCD_MakePoint(479, 271), UI_BG);
    UI_HomeButton(0, 237, 79, 271);
    ff_hit(0, 237, 48, 35, 0);
    if (canSave)
        ff_btn(0, "Save", UI_OK, 24);
    ff_btn(1, "Undo", UI_BTN, 25);
}

static void fc_hint(int trim0)
{
    char s[48];
    ff_panel();
    int y = 44;
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, y, "1. Set the exact frequency of a signal");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, y += 18, "    you trust (e.g. a PMR446 channel).");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, y += 22, "2. Transmit it near the analyzer, with");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, y += 18, "    an antenna on RF, never by cable.");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, y += 22, "3. Tap Measure and keep transmitting.");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, y += 24, "Do not speak (a plain carrier is best).");
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, y += 18, "Let the analyzer warm up first.");
    fc_trim_txt(s, fc_trim());
    FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 188, "Crystal trim now:");
    FONT_Write(FONT_FRAN, UI_TEXT1, 0, 300, 188, s);
    if (fc_trim() != trim0)
    {
        fc_trim_txt(s, trim0);
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 206, "Before:");
        FONT_Write(FONT_FRAN, UI_TEXT2, 0, 300, 206, s);
    }
}

void SPECTR_FreqCalWnd(void)
{
    LCDPoint p;
    char a[24], s[64];
    rfft_mags = (float *)SDRH_malloc(sizeof(float) * NSAMPLES / 2);
    GEN_Init();
    SetColours();
    GEN_SetF0Freq(0);
    const int trim0 = fc_trim();
    int newTrim = 0, canSave = 0;
    uint32_t xtal = CFG_GetParam(CFG_PARAM_SI5351_XTAL_FREQ);
    fc_draw(0);
    fc_hint(trim0);
    while (TOUCH_IsPressed())
        Sleep(10);
    for (;;)
    {
        int id = -1;
        if (TOUCH_Poll(&p))
        {
            id = ff_hit_test(p);
            if (id >= 0)
                Beep(1);
            while (TOUCH_IsPressed())
                Sleep(10);
        }
        else
            Sleep(20);
        autosleep_timer = 30000;
        if (id < 0)
            continue;
        if (id == 0)
            break;
        if (id == 20)
        {
            uint32_t f = fcRef;
            if (MS_FreqKeypad("Reference frequency", &f))
                fcRef = f;
            canSave = 0;
            fc_draw(0);
            fc_hint(trim0);
        }
        else if (id == 21 || id == 22)
        {
            int ch = fc_pmr_ch(fcRef);
            if (!ch)
                ch = id == 21 ? 16 : 1;
            else
                ch = id == 21 ? (ch == 1 ? 16 : ch - 1) : (ch == 16 ? 1 : ch + 1);
            fcRef = 446006250ul + 12500ul * (uint32_t)(ch - 1);
            canSave = 0;
            fc_draw(0);
            fc_hint(trim0);
        }
        else if (id == 23)
        {
            unsigned long f = 0;
            float m = 0;
            canSave = 0;
            fc_draw(0);
            ffWhat = "Reference";
            ffNBands = 1;
            ffBand = 0;
            ffLastProg = 0;
            ffVotes = 0;
            unsigned long lo = fcRef > 60000ul ? fcRef - 60000ul : 0, hi = fcRef + 60000ul;
            lower = lo;
            upper = hi;
            FF_Progress(hi + 18000ul);
            int r = ff_search(lo, hi, &f, &m);
            fc_draw(0);
            ff_panel();
            if (r < 0)
            {
                FONT_Write(FONT_FRANBIG, UI_TEXT2, 0, 178, 60, "Stopped");
                while (TOUCH_IsPressed())
                    Sleep(10);
                continue;
            }
            float mv, dbm;
            if (r == 0 || !ff_level(m, f, &mv, &dbm))
            {
                FONT_Write(FONT_FRANBIG, UI_TEXT2, 0, 178, 60, "No signal found");
                FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 110, "Nothing within 60 kHz of the reference.");
                FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 130, "Transmit closer, and check the frequency.");
                continue;
            }
            int t0 = fc_trim();
            double err = (double)f - (double)fcRef;          //Hz, as read with the trim t0
            double ppm = -err * 1e6 / (double)fcRef;          //crystal error : + = faster than set
            double xNew = ((double)xtal + t0) * (double)fcRef / (double)f;
            long nt = lround(xNew - (double)xtal);
            //the calculation, line by line
            const int LX = 176, VX = 254;
            int ok = ffVotes >= FF_VOTES_OK, far = fabs(ppm) > 200.0 || nt < -32000 || nt > 32000;
            int right = fabs(ppm) < 0.3;
            fc_mhz5(a, fcRef);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 40, "Reference");
            sprintf(s, "%s MHz", a);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, VX, 40, s);
            fc_mhz5(a, (uint32_t)f);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 57, "Measured");
            sprintf(s, "%s MHz", a);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, VX, 57, s);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 74, "Error");
            sprintf(s, "%+.0f Hz = %+.2f ppm", err, -ppm);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, VX, 74, s);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 91, "Crystal");
            sprintf(s, "%lu -> %.0f Hz", (unsigned long)((long)xtal + t0), xNew);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, VX, 91, s);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 108, "Trim");
            if (right || !ok || far)
                sprintf(s, "%+d Hz", t0);
            else
                sprintf(s, "%+d -> %+ld Hz", t0, nt);
            FONT_Write(FONT_FRAN, (right || !ok || far) ? UI_TEXT1 : UI_GOOD, 0, VX, 108, s);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 125, "Effect");
            sprintf(s, "2 m %.1f kHz, 70 cm %.1f kHz", fabs(ppm) * 145e-3, fabs(ppm) * 435e-3);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, VX, 125, s);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 142, "Signal");
            sprintf(s, "%.0f dBm", dbm);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, VX, 142, s);
            if (!ok)
            {
                FONT_Write(FONT_FRAN, UI_WARN, 0, LX, 170, "Unsteady reading: measure again,");
                FONT_Write(FONT_FRAN, UI_WARN, 0, LX, 188, "transmit closer, and do not speak.");
            }
            else if (far)
            {
                FONT_Write(FONT_FRAN, UI_BAD, 0, LX, 170, "Too far for a crystal error:");
                FONT_Write(FONT_FRAN, UI_BAD, 0, LX, 188, "check the reference frequency.");
            }
            else if (right)
                FONT_Write(FONT_FRAN, UI_GOOD, 0, LX, 170, "Already right (under 0.3 ppm).");
            else
            {
                newTrim = (int)nt;
                canSave = 1;
                FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 170, "Tap Save to keep the new trim, then");
                FONT_Write(FONT_FRAN, UI_TEXT2, 0, LX, 188, "Measure again: about 0 ppm.");
                ff_btn(0, "Save", UI_OK, 24);
            }
        }
        else if (id == 24 && canSave)
        {
            CFG_SetParam(CFG_PARAM_SI5351_CORR, (uint32_t)(uint16_t)(int16_t)newTrim);
            CFG_Flush();
            canSave = 0;
            fc_draw(0);
            fc_hint(trim0);
            ff_panel();
            FONT_Write(FONT_FRANBIG, UI_GOOD, 0, 178, 50, "Saved");
            fc_trim_txt(s, newTrim);
            FONT_Write(FONT_FRAN, UI_TEXT1, 0, 178, 96, s);
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 124, "Tap Measure again to check:");
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 142, "the error should be about 0 ppm.");
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 170, "Undo puts back the trim you had");
            FONT_Write(FONT_FRAN, UI_TEXT2, 0, 178, 188, "when you opened this screen.");
        }
        else if (id == 25)
        {
            if (fc_trim() != trim0)
            {
                CFG_SetParam(CFG_PARAM_SI5351_CORR, (uint32_t)(uint16_t)(int16_t)trim0);
                CFG_Flush();
            }
            canSave = 0;
            fc_draw(0);
            fc_hint(trim0);
        }
    }
    GEN_SetF0Freq(0);
    HELP_SetTopic(0);
    SDRH_free(rfft_mags);
    while (TOUCH_IsPressed())
        Sleep(10);
}

