/*
 *   (c) Yury Kuchura
 *   kuchura@gmail.com
 *
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include <stdint.h>
#include <math.h>
#include <complex.h>
#include "arm_math.h"

#include "LCD.h"
#include "touch.h"
#include "font.h"
#include "config.h"
#include "crash.h"
#include "dsp.h"
#include "gen.h"
#include "oslfile.h"
#include "stm32746g_discovery_lcd.h"
#include "screenshot.h"
#include "tdr.h"
#include "hit.h"
#include "uitheme.h"
#include "sdram_heap.h"
#include "help.h" //2.3
#include <stdio.h>
#include <string.h>

extern void Sleep(uint32_t);

#define NUMTDRSAMPLES 512
//#define NUMTDRSAMPLES 256
#define X0 40
#define Y0 147
#define WWIDTH 400

//Modified by KD8CEC for reduce memory use rate
/*
static float time_domain[NUMTDRSAMPLES*2];
static float step_response[NUMTDRSAMPLES*2];
static float Ztv[NUMTDRSAMPLES*2];
static float complex freq_domain[NUMTDRSAMPLES];
*/
static float *time_domain;
static float *step_response;
static float *Ztv;
static float complex *freq_domain;

static uint32_t rqExit = 0;
static float normFactor = 1.f; //Factor for calculating graph magnitude scale. Calculated from maximum value in time domain.
static float normFactor_SR = 1.f;
static int TDR_cursorChangeCount;
static uint32_t TDR_isScanned = 0;
static uint32_t TDR_cursorPos = WWIDTH / 2;
static int TDR_Length = 150;// length of measure WK
static int MaxTDR_Length = 150;// length of measure WK
static int Vf;// copy of Parameter VF
static int variant;// 0: y linear, normiert  1: y^1/3


//Half of Kaiser Bessel Derived (beta=3.5) window
static const float halfKBDwnd[] =
{
    0.99999436304 , 0.999949268201 , 0.999859083001 , 0.999723816398 , 0.999543481825 , 0.999318097191 , 0.999047684879 , 0.998732271741 ,
    0.998371889095 , 0.997966572724 , 0.997516362868 , 0.997021304218 , 0.996481445916 , 0.995896841543 , 0.995267549113 , 0.994593631069 ,
    0.993875154272 , 0.993112189992 , 0.992304813902 , 0.991453106066 , 0.990557150929 , 0.989617037306 , 0.988632858372 , 0.987604711648 ,
    0.986532698992 , 0.985416926582 , 0.984257504904 , 0.98305454874 , 0.981808177151 , 0.980518513461 , 0.979185685243 , 0.977809824304 ,
    0.976391066665 , 0.974929552546 , 0.973425426348 , 0.971878836631 , 0.970289936102 , 0.96865888159 , 0.966985834026 , 0.965270958426 ,
    0.963514423869 , 0.961716403473 , 0.959877074374 , 0.957996617707 , 0.956075218577 , 0.954113066041 , 0.952110353079 , 0.950067276575 ,
    0.947984037286 , 0.945860839822 , 0.943697892616 , 0.9414954079 , 0.939253601676 , 0.936972693691 , 0.934652907407 , 0.932294469974 ,
    0.9298976122 , 0.927462568525 , 0.924989576986 , 0.922478879191 , 0.919930720286 , 0.917345348927 , 0.914723017246 , 0.912063980819 ,
    0.909368498635 , 0.906636833063 , 0.903869249818 , 0.901066017929 , 0.898227409703 , 0.895353700693 , 0.892445169662 , 0.889502098546 ,
    0.886524772423 , 0.883513479473 , 0.880468510944 , 0.877390161113 , 0.874278727253 , 0.871134509591 , 0.867957811274 , 0.864748938329 ,
    0.861508199624 , 0.858235906832 , 0.854932374389 , 0.851597919456 , 0.848232861879 , 0.844837524149 , 0.841412231361 , 0.837957311176 ,
    0.834473093776 , 0.830959911826 , 0.827418100429 , 0.82384799709 , 0.820249941666 , 0.816624276333 , 0.812971345533 , 0.809291495941 ,
    0.805585076414 , 0.801852437954 , 0.798093933658 , 0.794309918679 , 0.790500750182 , 0.786666787295 , 0.78280839107 , 0.778925924436 ,
    0.775019752152 , 0.771090240765 , 0.767137758564 , 0.763162675534 , 0.759165363309 , 0.75514619513 , 0.751105545796 , 0.747043791617 ,
    0.74296131037 , 0.738858481252 , 0.734735684835 , 0.730593303013 , 0.726431718965 , 0.722251317099 , 0.718052483011 , 0.713835603434 ,
    0.709601066192 , 0.705349260155 , 0.701080575189 , 0.696795402108 , 0.692494132627 , 0.688177159317 , 0.683844875555 , 0.679497675473 ,
    0.675135953919 , 0.670760106399 , 0.666370529037 , 0.661967618523 , 0.657551772066 , 0.653123387346 , 0.648682862468 , 0.644230595912 ,
    0.639766986483 , 0.63529243327 , 0.630807335591 , 0.626312092948 , 0.62180710498 , 0.617292771415 , 0.612769492021 , 0.60823766656 ,
    0.603697694737 , 0.599149976159 , 0.59459491028 , 0.59003289636 , 0.585464333414 , 0.580889620164 , 0.576309154997 , 0.571723335912 ,
    0.567132560478 , 0.562537225783 , 0.557937728393 , 0.553334464298 , 0.548727828872 , 0.544118216825 , 0.539506022157 , 0.534891638108 ,
    0.530275457121 , 0.525657870789 , 0.521039269811 , 0.51642004395 , 0.511800581985 , 0.507181271668 , 0.502562499676 , 0.497944651573 ,
    0.493328111759 , 0.488713263431 , 0.484100488535 , 0.479490167727 , 0.474882680326 , 0.470278404275 , 0.465677716093 , 0.461080990836 ,
    0.456488602056 , 0.451900921754 , 0.447318320343 , 0.442741166606 , 0.43816982765 , 0.433604668874 , 0.429046053918 , 0.424494344632 ,
    0.419949901029 , 0.415413081252 , 0.410884241527 , 0.40636373613 , 0.401851917346 , 0.39734913543 , 0.392855738572 , 0.388372072855 ,
    0.38389848222 , 0.379435308429 , 0.374982891028 , 0.370541567311 , 0.366111672282 , 0.361693538624 , 0.357287496659 , 0.352893874316 ,
    0.348512997094 , 0.344145188033 , 0.339790767672 , 0.335450054026 , 0.331123362543 , 0.32681100608 , 0.322513294865 , 0.318230536467 ,
    0.313963035767 , 0.309711094925 , 0.305475013349 , 0.301255087667 , 0.297051611696 , 0.292864876411 , 0.288695169924 , 0.284542777444 ,
    0.28040798126 , 0.276291060707 , 0.272192292142 , 0.268111948915 , 0.264050301347 , 0.260007616701 , 0.255984159157 , 0.25198018979 ,
    0.247995966544 , 0.244031744206 , 0.240087774389 , 0.236164305502 , 0.232261582733 , 0.228379848025 , 0.224519340055 , 0.220680294213 ,
    0.216862942583 , 0.21306751392 , 0.209294233634 , 0.20554332377 , 0.201815002987 , 0.198109486544 , 0.194426986283 , 0.190767710607 ,
    0.187131864468 , 0.18351964935 , 0.179931263253 , 0.176366900678 , 0.172826752616 , 0.169311006528 , 0.165819846336 , 0.16235345241 ,
    0.158912001554 , 0.155495666994 , 0.152104618371 , 0.148739021723 , 0.14539903948 , 0.142084830453 , 0.138796549824 , 0.135534349139
};

static const float KBD_td_factor = 1.571921; //1.43502708f; //Factor for the above window to normalize time-domain cumulative power to 1.0

static float max1, Zmax ;
int max_idx;
//Scan 255 samples from 500 KHz up to 127.5 MHz step 500KHz
static void TDR_Scan(void)
{
float c, d, e, Z0;
int i, fstep, maxCount;
    Z0=(float)CFG_GetParam(CFG_PARAM_R0);
    DSP_Measure(BAND_FMIN, 1, 1, 1); //Fake initial run to let the circuit stabilize

    freq_domain[0] = 0.f+0.fi; //bin 0 is zero
    maxCount=NUMTDRSAMPLES/2;

    if(TDR_Length==300) {
        fstep=250000;
        maxCount=NUMTDRSAMPLES;
    }
    else if(TDR_Length==150) fstep=500000;
    else fstep=1000000;

    float complex g1 = 0.f, g2 = 0.f; //Raw G of the first two points, to estimate G at DC
    for (i = 1; i < maxCount; i++)
    {
        uint32_t freqHz = i * fstep;
        DSP_Measure(freqHz, 1, 1, CFG_GetParam(CFG_PARAM_PAN_NSCANS));
        float complex G = OSL_GFromZ(DSP_MeasuredZ(), (float)CFG_GetParam(CFG_PARAM_R0));
        if (i == 1)
            g1 = G;
        else if (i == 2)
            g2 = G;
        if(TDR_Length==300){
            //Dev : 512 points on a 256-entry half window. Odd points lie between entries
            //i/2 and i/2+1 (was i/2-1 and i/2, which read halfKBDwnd[-1] for i = 1).
            if(i%2==0)
                freq_domain[i] = G * halfKBDwnd[i/2];
            else if (i/2 + 1 < (int)(sizeof(halfKBDwnd) / sizeof(halfKBDwnd[0])))
                freq_domain[i] = G * (halfKBDwnd[i/2]+halfKBDwnd[i/2+1])/2.0f;
            else
                freq_domain[i] = G * halfKBDwnd[i/2];
        }
        else freq_domain[i] = G * halfKBDwnd[i];
        LCD_SetPixel(LCD_MakePoint(X0 + i/2 + 72, 145), UI_ACCENT);
        LCD_SetPixel(LCD_MakePoint(X0 + i/2 + 72, 146), UI_ACCENT);
        LCD_SetPixel(LCD_MakePoint(X0 + i/2 + 72, 147), UI_ACCENT);
        LCD_SetPixel(LCD_MakePoint(X0 + i/2 + 72, 148), UI_ACCENT);
    }
    GEN_SetMeasurementFreq(0);

    //Dev : G at DC (bin 0) is not measured. It used to be forced to 0, which made the
    //step response drift back to 0 (hence the old |difference| integration trick).
    //G(0) is real: extrapolate magnitude and unwrapped phase linearly from the first
    //two points (a line mostly turns the phase), then keep the real part.
    {
        float m0 = 2.f * cabsf(g1) - cabsf(g2);
        if (m0 < 0.f) m0 = 0.f;
        if (m0 > 1.f) m0 = 1.f;
        float p1 = cargf(g1);
        float dp = cargf(g2) - p1;
        if (dp > (float)M_PI) dp -= 2.f * (float)M_PI;
        else if (dp < -(float)M_PI) dp += 2.f * (float)M_PI;
        freq_domain[0] = m0 * cosf(p1 - dp) * halfKBDwnd[0] + 0.fi; //imaginary part = Nyquist bin = 0
    }

    // Do IRFFT
    arm_rfft_fast_instance_f32 S;
    arm_rfft_fast_init_f32(&S, maxCount*2);
    arm_rfft_fast_f32(&S, (float32_t*)freq_domain, time_domain, 1);

    //Time domain data (impulse response, sum = G at DC) is in time_domain now.
    //Dev : the step response is the running sum of the impulse response (as in
    //NanoVNA-Saver). It starts 4 samples before t = 0 (end of the circular buffer)
    //to keep the part of the t = 0 peak that the window spreads to negative times.
    int n2 = maxCount * 2;
    float acc = 0.f;
    for (i = n2 - 4; i < n2; i++)
        acc += time_domain[i];
    Zmax=max1 = -9999999.f;
    float max_SR = -9999999.f;
    for (i = 0; i < n2; i++)
    {
        acc += time_domain[i];
        step_response[i] = acc;
        time_domain[i] *= KBD_td_factor; //Normalization to compensate windowing (impulse display)
        d = fabs(time_domain[i]);
        if (d > max1){
            max1 = d;
            max_idx=i;
        }

        if(step_response[i] >= 1.f)
            step_response[i] = 0.99999f;
        if(step_response[i] <= -1.f)
            step_response[i] = -0.99999f;

        c = fabs(step_response[i]);
        if (c > max_SR){
            max_SR = c;
        }

        // calculate Z of the cable
        e=Ztv[i] = Z0 * (1.f + step_response[i])/(1.f - step_response[i]);
        if(e > 2999.f)
            Ztv[i] = 2999.f;

        if (e > Zmax){
            Zmax = e;
        }
    }
    normFactor = 1.f ;
   // normFactor = 1.f / fabs(max1);
    normFactor_SR = 1.f / fabs(max_SR);
    TDR_cursorPos=max_idx*MaxTDR_Length/TDR_Length;
}

static void TDR_Exit(void)
{
    rqExit = 1;
}

static void TDR_DrawButtons(void)
{
    LCD_FillRect(LCD_MakePoint(0, 239), LCD_MakePoint(479, 271), BackGrColor);
    //2.3 : Home �largi (maison + touche � ? � faciles � toucher), m�mes boutons
    UI_Button(0, 241, 84, 31, "Home", FONT_FRANBIG, UI_EXIT);
    UI_Button(86, 241, 78, 31, "Chg.Vf", FONT_FRANBIG, UI_BTN);
    UI_Button(166, 241, 62, 31, "Save", FONT_FRANBIG, UI_BTN);
    UI_Button(230, 241, 88, 31, "Line Z0", FONT_FRANBIG, UI_BTN);
    UI_Button(320, 241, 80, 31, "Scan", FONT_FRANBIG, UI_C_TDR);
    UI_Button(402, 241, 78, 31, "Variant", FONT_FRAN, UI_BTN);
}

static void TDR_Title(void)
{
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(3, 13), UI_C_TDR);
    FONT_Write(FONT_FRAN, UI_C_TDR, BackGrColor, 8, 0, "TDR  -  Time Domain Reflectometer");
}

static void TDR_Screenshot (void)
{
    char* fname = 0;
    fname = SCREENSHOT_SelectFileName();

     if(strlen(fname)==0) return;

    SCREENSHOT_DeleteOldest();

    LCD_FillRect((LCDPoint){70,241}, (LCDPoint){479,271}, BackGrColor);
    Date_Time_Stamp();
    if (CFG_GetParam(CFG_PARAM_SCREENSHOT_FORMAT))
        SCREENSHOT_SavePNG(fname);
    else
        SCREENSHOT_Save(fname);
    TDR_DrawButtons();
}

static void TDR_DrawCursorText(void)
{
    LCD_BeginFrame(); // 2.1
    FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, 4, Y0 +20, "<");
    FONT_Write(FONT_FRANBIG, CurvColor, BackGrColor, 462, Y0 +20, ">");
    float val = time_domain[(uint16_t)(TDR_cursorPos*((float)TDR_Length/(float)MaxTDR_Length))];
    float ns = (float)(TDR_cursorPos) * (2000.f/512.f)*((float)TDR_Length/(float)MaxTDR_Length); //2000 ns is the period of 500 kHz scan step, 512 is number of equivalent time domain samples
    if(TDR_Length==300) ns*=1.f;
    else if(TDR_Length<150) ns/=2.f;
    float vf = (float) Vf/ 100.f;// use the local copy of VF
    if (vf < 0.01f || vf > 1.00f)
        vf = 0.66f;
    float lenm = vf * (0.299792458f * ns) * 0.5f;
    LCD_FillRect(LCD_MakePoint(0,15), LCD_MakePoint(306, 27), BackGrColor);
    FONT_Print(FONT_FRAN, TextColor, BackGrColor, 0, 15, "T: %.1f ns, Mag: %.5f  Vf=%.2f      Distance: ",
               ns, val, vf);
    LCD_FillRect(LCD_MakePoint(0,28), LCD_MakePoint(280, 59), BackGrColor); //2.3 : �tait 306 (bouton d'aide � droite)

    float Zt = (float)CFG_GetParam(CFG_PARAM_R0) * (1 + step_response[(uint16_t)(TDR_cursorPos*(TDR_Length/(float)MaxTDR_Length))])/(1 - step_response[(uint16_t)(TDR_cursorPos*(TDR_Length/(float)MaxTDR_Length))]);
    if(Zt > 2999.f)
        Zt = 2999.f;
    //FONT_Print(FONT_FRAN, LCD_YELLOW, LCD_BLACK, 0, 31, "Z: %.1f   %.5f", Zt, step_response[(uint16_t)(TDR_cursorPos*(TDR_Length/(float)MaxTDR_Length))]);

    FONT_Print(FONT_FRANBIG, UI_BAD, BackGrColor, 0, 28, "Z: %.1f Ohm", Zt);
    FONT_Print(FONT_FRANBIG, TextColor, BackGrColor, 170, 28, "%.2f m", lenm);
    LCD_RoundRect(LCD_MakePoint(X0-4, Y0 - 90), LCD_MakePoint(X0 + WWIDTH - 1, Y0 + 90), 4, UI_GRID2); //2.3 (maquette) : cadre discret (�tait blanc)
    LCD_EndFrame();
}


static void TDR_DrawCursor(void)
{
    LCDPoint p;
    if (!TDR_isScanned)
        return;

    //Draw cursor line as inverted image
    if(TDR_Length==300)
        p = LCD_MakePoint(X0 + TDR_cursorPos/2, Y0 - 90);
    else
        p = LCD_MakePoint(X0 + TDR_cursorPos, Y0 - 90);
    while (p.y < Y0 + 90)
    {
        LCD_InvertPixel(p);
        p.y++;
    }
}
static const int yi[]={89,74,59,44,35,20,0};
static const char texti[7][3]={"600","300","150"," 75"," 50"," 25","Ohm" };

static void TDR_DrawGrid(void)
{
int i;
char text0[4];
    text0[3]=0;
    LCD_FillRect(LCD_MakePoint(0, Y0 - 90 - 2), LCD_MakePoint(LCD_GetWidth() - 1, Y0 + 90 + 2), BackGrColor);
    LCD_FillRect(LCD_MakePoint(0,30), LCD_MakePoint(306, 60), BackGrColor);
    LCD_RoundRect(LCD_MakePoint(X0-4, Y0 - 90), LCD_MakePoint(X0 + WWIDTH - 1, Y0 + 90), 4, UI_GRID2); //2.3 (maquette) : cadre discret (�tait blanc)
    LCD_Line(LCD_MakePoint(X0, Y0), LCD_MakePoint(X0 + WWIDTH - 1, Y0), UI_GRID2);
    //2.0: theme A range buttons on the HITRECT areas, the active one in the TDR colour
    LCD_FillRect(LCD_MakePoint(308, Y0 - 135), LCD_MakePoint(479, Y0 - 106), BackGrColor);
    UI_ButtonSel(308, Y0 - 135, 40, 30, "10m", FONT_FRAN, TDR_Length == 10 ? UI_C_TDR : UI_BTN, TDR_Length == 10);
    UI_ButtonSel(348, Y0 - 135, 40, 30, "50m", FONT_FRAN, TDR_Length == 50 ? UI_C_TDR : UI_BTN, TDR_Length == 50);
    UI_ButtonSel(388, Y0 - 135, 46, 30, "150m", FONT_FRAN, TDR_Length == 150 ? UI_C_TDR : UI_BTN, TDR_Length == 150);
    UI_ButtonSel(434, Y0 - 135, 46, 30, "300m", FONT_FRAN, TDR_Length == 300 ? UI_C_TDR : UI_BTN, TDR_Length == 300);
    for(i=0;i<7;i++){
        LCD_Line(LCD_MakePoint(X0, Y0-yi[i]), LCD_MakePoint(X0 + WWIDTH - 1, Y0-yi[i]), UI_GRID2);
        strncpy(text0,texti[i],3);
        FONT_Write(FONT_FRAN, UI_TEXT2, BackGrColor, X0 + WWIDTH+2, Y0-yi[i]-10, text0);
    }
}

static void TDR_DecrCursor(void)
{
    if (!TDR_isScanned)
        return;
    if (TDR_cursorPos == 0)
        return;
    LCD_BeginFrame(); // 2.1
    TDR_DrawCursor();
    TDR_cursorPos--;
    TDR_DrawCursor();
    TDR_DrawCursorText();
    LCD_EndFrame();
    if (TDR_cursorChangeCount++ < 10)
        Sleep(100); //Slow down at first steps
}




static void TDR_AdvCursor(void)
{
     uint32_t wd;
    if (!TDR_isScanned)
        return;
    if(TDR_Length==300)
        wd = (WWIDTH*2 - 1);
    else
        wd = (WWIDTH - 1);
    if (TDR_cursorPos >= wd)
        return;
    LCD_BeginFrame(); // 2.1
    TDR_DrawCursor();
    TDR_cursorPos++;
    TDR_DrawCursor();
    TDR_DrawCursorText();
    LCD_EndFrame();
    if (TDR_cursorChangeCount++ < 10)
        Sleep(100); //Slow down at first steps
}

static void TDR_DrawGraph(void)
{
    uint32_t i, factor;
    uint32_t lasty = Y0;
    uint32_t lastz = Y0;
    uint32_t y;
    uint32_t z;
    normFactor=1.f;
    Zmax=600;// 600 Ohm
    if(TDR_Length==300) factor=2;
    else factor=1;
    for (i = 0; i*MaxTDR_Length/(TDR_Length*factor) <= WWIDTH+1; i++)
    {
        //Dev : computed in float and clamped to the frame before the conversion to int
        //(NaN or 3e38 in the buffers used to give coordinates billions of pixels away)
        float td = time_domain[i] * normFactor;
        float fy, fz;
        if (!isfinite(td))
            td = 0.f;
        if(variant==1)
            fy = (td >= 0.f) ? Y0 - powf(td, 1.f/3.f) * 90.f : Y0 + powf(-td, 1.f/3.f) * 90.f;
        else
            fy = Y0 - td * 90.f;
        float zt = Ztv[i];
        if (!isfinite(zt) || zt > Zmax)
            fz = Y0 - 87;
        else if (zt < 1.f)
            fz = Y0 + 49.5f; //log10(Z) < 0: bottom of the Z scale
        else
            fz = Y0 - (log10f(zt) * 50.f - 49.5f);//logarithmic scale
        if (fy < Y0 - 90) fy = Y0 - 90;
        if (fy > Y0 + 90) fy = Y0 + 90;
        if (fz < Y0 - 90) fz = Y0 - 90;
        if (fz > Y0 + 90) fz = Y0 + 90;
        y = (uint32_t)fy;
        z = (uint32_t)fz;

        if (0 != i)
        {
            //2.3 (maquette) : traits liss�s
            float xa = X0 + (i-1)*MaxTDR_Length/(TDR_Length*factor), xb = X0 + i*MaxTDR_Length/(TDR_Length*factor);
            LCD_LineAA(xa, lasty, xb, y, Color1, 2.0f);
            LCD_LineAA(xa, lastz, xb, z, UI_BAD, 2.0f);

        }
        lasty = y;
	lastz = z;
    }
    FONT_Print(FONT_FRAN, TextColor, BackGrColor, 0, Y0 - 90+1, "%.3f", 1./normFactor);// WK
    FONT_Print(FONT_FRAN, TextColor, BackGrColor, 0, Y0 + 90 - 15, "%.3f", -1./normFactor);
    //FONT_Print(FONT_FRAN, LCD_RED, BackGrColor, 445, Y0 - 90+1, "%.3f", 1./normFactor_SR);
    //FONT_Print(FONT_FRAN, LCD_RED, BackGrColor, 440, Y0 + 90 - 15, "%.3f", -1./normFactor_SR);

   /* FONT_Print(FONT_SDIGITS, LCD_WHITE, LCD_BLACK, 10, Y0 - 100, "%.5f", 1./normFactor);
    FONT_Print(FONT_SDIGITS, LCD_WHITE, LCD_BLACK, 5, Y0 + 100 - 5, "%.5f", -1./normFactor);*/
}

static void TDR_DoScan (void)
{
    TDR_DrawGrid();
    FONT_Write(FONT_FRANBIG, UI_WARN, BackGrColor, 180, 100, "  Scanning...  ");
    TDR_Scan();
    TDR_isScanned = 1;
    LCD_BeginFrame(); // 2.1 : double tampon
    TDR_DrawGrid();
    TDR_DrawGraph();
    TDR_DrawCursor();
    TDR_DrawCursorText();
    LCD_EndFrame();
}

static void TDR_10m(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    TDR_Length=10;
    MaxTDR_Length=75;
    TDR_DoScan();
}

static void TDR_50m(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    TDR_Length=50;
    MaxTDR_Length=75;
    TDR_DoScan();
}

static void TDR_155m(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    MaxTDR_Length=150;
    TDR_Length=150;
    TDR_DoScan();
}

static void TDR_310m(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    MaxTDR_Length=300;
    TDR_Length=300;
    TDR_DoScan();
}

void ShowVf(void){
    float vf = (float) Vf/ 100.f;
    FONT_Print(FONT_FRANBIG, TextColor, BackGrColor, 210, 200, "%.2f ", vf);
}

static void Vf_plus(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    if(Vf<100)Vf++;
    ShowVf();
}
static void Vf_minus(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    if(Vf>2)Vf--;
    ShowVf();
}

static void Vf_storePerm(void)
{
    CFG_SetParam(CFG_PARAM_TDR_VF, Vf);
    CFG_Flush();
    rqExit = 1;
}
static void Vf_Exit(void)
{
    rqExit = 1;
}

static const struct HitRect hitVfArr[] =
{
    //        x0,  y0, width, height, callback
    HITRECT(   0, 200,  40,     35, Vf_minus),
    HITRECT( 440, 200,  40,     35, Vf_plus),
    HITRECT( 100, 241,  140,     31, Vf_storePerm),
    HITRECT( 320, 241,  120,     31, Vf_Exit),
    HITRECT(   0, 241,  60,     31, Vf_Exit),
 HITEND
};

static void TDR_Vf(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    rqExit=0;
    Vf=CFG_GetParam(CFG_PARAM_TDR_VF);
    LCD_Push();
    LCD_FillAll(BackGrColor);
    UI_Header("Velocity factor Vf (0...1)", UI_C_TDR, 479);
    UI_Button(0, 200, 40, 35, "<", FONT_FRANBIG, UI_BTN);
    UI_Button(440, 200, 40, 35, ">", FONT_FRANBIG, UI_BTN);
    UI_Button(0, 241, 60, 31, "Back", FONT_FRANBIG, UI_EXIT);
    UI_Button(100, 241, 140, 31, "Store permanent", FONT_FRAN, UI_C_TDR);
    UI_Button(320, 241, 120, 31, "Store volatile", FONT_FRAN, UI_BTN);
    ShowVf();
     for(;;)
    {
        LCDPoint pt;
        if (TOUCH_Poll(&pt))
        {
            HitTest(hitVfArr, pt.x, pt.y);
            if (rqExit)
            {
                rqExit=0;
                LCD_Pop();

                while(TOUCH_IsPressed());
                TDR_DrawCursorText();
                Sleep(200);
                return;
            }
        }
        Sleep(20);
    }
}

static void TDR_Variant(void){
    while(TOUCH_IsPressed());
    Sleep(100);
    if(variant==0){// Daylight){
        variant=1;
    }
    else{
        variant=0;
    }
    LCD_BeginFrame(); // 2.1 : double tampon
    TDR_DrawGrid();
    TDR_DrawGraph();
    TDR_DrawCursor();
    TDR_DrawCursorText();
    LCD_EndFrame();
    Sleep(500);
}

// ---------------------------------------------------------------------------
// 2.2 : Z0 d'une ligne ouverte (d'après la fonction expérimentale d'EU1KY).
// En montant en fréquence, X d'une ligne ouverte passe de - à + au quart d'onde
// (Z -> 0). On encadre ce passage, on l'affine par dichotomie au kHz, puis on
// mesure à la moitié de cette fréquence (huitième d'onde) : Z = -j Z0.
// ---------------------------------------------------------------------------
#define Z0_FMAX 150000000ul
#define Z0_MINGAMMA 0.7f

static uint32_t z0LastF;
static float complex z0LastZ;

static int Z0_Measure(uint32_t f, float complex *z)
{
    DSP_Measure(f, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
    *z = DSP_MeasuredZ();
    z0LastF = f;
    z0LastZ = *z;
    return cabsf(OSL_GFromZ(*z, CFG_GetParam(CFG_PARAM_R0))) >= Z0_MINGAMMA;
}

static void Z0_Message(int y, LCDColor color, const char *txt)
{
    LCD_FillRect(LCD_MakePoint(0, y), LCD_MakePoint(479, y + FONT_GetHeight(FONT_FRANBIG)), BackGrColor);
    FONT_Write(FONT_FRANBIG, color, BackGrColor, 10, y, txt);
}

// 0 = ok ; 1 = pas une ligne ouverte ; 2 = trop de pertes ; 3 = au-delà de 150 MHz ; 4 = interrompu ;
// 5 = bout en court-circuit
static int Z0_Search(uint32_t *fq, float complex *z8)
{
    float complex z;
    uint32_t flo = 2 * BAND_FMIN, fhi;
    char str[48];
    int n = 0;

    Z0_Measure(flo, &z); // première mesure après mise en route du générateur : ignorée
    Sleep(50);
    int ok = Z0_Measure(flo, &z);
    if (cabsf(z) < 0.5f * CFG_GetParam(CFG_PARAM_R0))
        return 5; // à 200 kHz une ligne ouverte (< 300 m) a une impédance élevée : bout en court-circuit ?
    if (!ok)
        return 2;
    if (cimagf(z) > 0.f)
        return 1; // une ligne ouverte est capacitive sous le quart d'onde

    // Pas de 2 % : le pôle suivant est au double de la fréquence du quart d'onde,
    // on ne peut donc pas sauter le passage par zéro.
    for (;;)
    {
        fhi = flo + flo / 50;
        if (fhi < flo + 10000ul)
            fhi = flo + 10000ul;
        if (fhi > Z0_FMAX)
            return 3;
        if (!Z0_Measure(fhi, &z))
            return 2;
        if (cimagf(z) > 0.f)
            break;
        flo = fhi;
        if (TOUCH_IsPressed())
            return 4;
        if ((++n % 8) == 0)
        {
            sprintf(str, "Searching... %.2f MHz", fhi / 1e6f);
            Z0_Message(100, TextColor, str);
        }
    }

    // X(flo) < 0 < X(fhi) : dichotomie jusqu'à 1 kHz
    while (fhi - flo > 1000ul)
    {
        uint32_t fm = flo + (fhi - flo) / 2;
        if (!Z0_Measure(fm, &z))
            return 2;
        if (cimagf(z) > 0.f)
            fhi = fm;
        else
            flo = fm;
    }
    *fq = flo + (fhi - flo) / 2;

    if (!Z0_Measure(*fq / 2, z8))
        return 2;
    return 0;
}

static void TDR_LineZ0(void)
{
    uint32_t fq = 0;
    float complex z8 = 0;
    char str[64];

    while(TOUCH_IsPressed());
    Sleep(100);
    LCD_Push();
    LCD_FillAll(BackGrColor);
    UI_Header("Line Z0  -  open-ended cable", UI_C_TDR, 479);
    FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 30, "Connect the cable with its far end open. Touch the screen to stop.");
    Z0_Message(100, TextColor, "Searching...");

    int res = Z0_Search(&fq, &z8);
    GEN_SetMeasurementFreq(0);

    LCD_FillRect(LCD_MakePoint(0, 60), LCD_MakePoint(479, 238), BackGrColor);
    switch (res)
    {
    case 0:
    {
        float z0 = -cimagf(z8);
        float vf = (float)Vf / 100.f;
        sprintf(str, "Z0 = %.1f Ohm", z0);
        Z0_Message(70, UI_GOOD, str);
        sprintf(str, "Quarter wave at %.3f MHz", fq / 1e6f);
        Z0_Message(110, TextColor, str);
        sprintf(str, "Length with Vf %.2f: %.2f m", vf, vf * 299.792458f / (4.f * fq / 1e6f));
        Z0_Message(150, TextColor, str);
        if (crealf(z8) > 0.f && fabsf(cimagf(z8)) < 5.f * crealf(z8))
        {
            sprintf(str, "Lossy line, Q = %.1f", fabsf(cimagf(z8)) / crealf(z8));
            Z0_Message(190, UI_WARN, str);
        }
        break;
    }
    case 1:
        Z0_Message(100, UI_BAD, "Load is not an open line");
        break;
    case 2:
        Z0_Message(100, UI_BAD, "Load is not a line, too lossy");
        break;
    case 3:
        Z0_Message(100, UI_BAD, "Above 150 MHz: line too short?");
        break;
    case 5:
        Z0_Message(100, UI_BAD, "Far end looks shorted: open it");
        break;
    default:
        Z0_Message(100, UI_WARN, "Stopped");
        break;
    }
    if (res != 0)
    {
        sprintf(str, "Last measurement: %.3f MHz, Z = %.1f %c j%.1f Ohm", z0LastF / 1e6f,
                crealf(z0LastZ), cimagf(z0LastZ) < 0.f ? '-' : '+', fabsf(cimagf(z0LastZ)));
        FONT_Write(FONT_FRAN, TextColor, BackGrColor, 10, 150, str);
    }
    UI_Button(0, 241, 70, 31, "Back", FONT_FRANBIG, UI_EXIT);

    while(TOUCH_IsPressed());
    Sleep(200);
    while(!TOUCH_IsPressed())
        Sleep(50);
    while(TOUCH_IsPressed());
    LCD_Pop();
    Sleep(100);
}

static const struct HitRect hitArr[] =
{
    //        x0,  y0, width, height, callback
    HITRECT(   0, 241,  84,     31, TDR_Exit),
    HITRECT(  86, 241,  78,     31, TDR_Vf),
    HITRECT( 166, 241,  62,     31, TDR_Screenshot),
    HITRECT( 230, 241,  88,     31, TDR_LineZ0),
    HITRECT( 320, 241,  80,     31, TDR_DoScan),
    HITRECT( 402, 241,  78,     31, TDR_Variant),
    HITRECT( 308, Y0 - 135,  40,     30, TDR_10m),
    HITRECT( 348, Y0 - 135,  40,     30, TDR_50m),
    HITRECT( 388, Y0 - 135,  46,     30, TDR_155m),
    HITRECT( 434, Y0 - 135,  46,     30, TDR_310m),
    HITRECT( 430, Y0 + 20,   60,     72, TDR_AdvCursor),
    HITRECT(   0, Y0 + 20,   60,     72, TDR_DecrCursor),
    HITEND
};

void TDR_Proc(void)
{
    rqExit = 0;
    SetColours();

    //Prepare Memory
    time_domain = (float *)SDRH_malloc(sizeof(float) * NUMTDRSAMPLES * 2);
    step_response = (float *)SDRH_malloc(sizeof(float) * NUMTDRSAMPLES * 2);
    Ztv = (float *)SDRH_malloc(sizeof(float) * NUMTDRSAMPLES * 2);
    freq_domain = (float complex *)SDRH_malloc(sizeof(float complex) * NUMTDRSAMPLES);
    //Dev : these buffers were freed when leaving the screen and other screens may have
    //used the memory since (NaN, 3e38...): redrawing the old scan from them hung the
    //analyzer in TDR_DrawGraph (a line billions of pixels long). Start without a scan.
    TDR_isScanned = 0;

    TDR_cursorChangeCount = 0;
    BSP_LCD_SelectLayer(1);
    LCD_FillAll(BackGrColor);
    LCD_ShowActiveLayerOnly();

    while(TOUCH_IsPressed());

    BSP_LCD_SelectLayer(0);
    LCD_FillAll(BackGrColor);
    BSP_LCD_SelectLayer(1);
    LCD_FillAll(BackGrColor);
    LCD_ShowActiveLayerOnly();

    TDR_Title();
    TDR_DrawButtons();

    Vf=CFG_GetParam(CFG_PARAM_TDR_VF);
    TDR_DrawGrid();
     if (TDR_isScanned)
    {
        TDR_DrawGraph();
        TDR_DrawCursor();
        TDR_DrawCursorText();
    }

    for(;;)
    {
        LCDPoint pt;
        if (TOUCH_Poll(&pt))
        {
            HitTest(hitArr, pt.x, pt.y);
            if (rqExit)
            {
                GEN_SetMeasurementFreq(0);
                Sleep(20);
               // while(TOUCH_IsPressed());

               //Release memory
                SDRH_free(time_domain);
                SDRH_free(step_response);
                SDRH_free(Ztv);
                SDRH_free(freq_domain);

                return;
            }
        }
        else
        {
            TDR_cursorChangeCount = 0;
        }
        Sleep(20);
    }

}
