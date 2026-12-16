#include <math.h>
#include <float.h>
#include <string.h>
#include "oslfile.h"
#include "ff.h"
#include "crash.h"
#include "config.h"
#include "font.h"
#include "LCD.h"
#include "gen.h"
#include "dsp.h"

#define MAX_OSLFILES 16
//2.4.2 : named profiles (see the end of the file)
static void OSL_WriteInf(int i);
static void OSL_NamesInvalidate(void);
#define OSL_BASE_R0 50.0f // Note: all OSL calibration coefficients are calculated using G based on 50 Ohms, not on CFG_PARAM_R0 !!!

extern void Sleep(uint32_t);

static float _nonz(float f) __attribute__((unused));
static float complex _cnonz(float complex f) __attribute__((unused));

typedef float complex COMPLEX;

//OSL calibration data structure
typedef union
{
    struct
    {
        float complex e00;    //e00 correction coefficient
        float complex e11;    //e11 correction coefficient
        float complex de;     //delta-e correction coefficient
    };
    struct
    {
        float complex gshort; //measured gamma for short load
        float complex gload;  //measured gamma for 50 Ohm load
        float complex gopen;  //measured gamma for open load
    };
} S_OSLDATA;

//Hardware error correction structure
typedef struct
{
    float mag0;    //Magnitude ratio correction coefficient
    float phase0;  //Phase correction value
} OSL_ERRCORR;

typedef enum
{
    OSL_FILE_EMPTY =  0x00,
    OSL_FILE_VALID =  0x01,
    OSL_FILE_SCANNED_SHORT = 0x02,
    OSL_FILE_SCANNED_LOAD = 0x04,
    OSL_FILE_SCANNED_OPEN = 0x08,
    OSL_FILE_SCANNED_ALL = OSL_FILE_SCANNED_SHORT | OSL_FILE_SCANNED_LOAD | OSL_FILE_SCANNED_OPEN
} OSL_FILE_STATUS;

//#define OSL_SCAN_STEP           (100000)
//#define OSL_SCAN_STEP           (150000)
#define OSL_SMALL_SCAN_STEP     (100000)
#define OSL_SCAN_STEP           (300000)
#define OSL_TABLES_IN_SDRAM     (0)

#define OSL_FREQUENCY_BORDER     (150000000)
// maximal possible entries:
//#define OSL_ENTRIES ((MAX_BAND_FREQ - BAND_FMIN) / OSL_SCAN_STEP + 1)
#define OSL_ENTRIES ((MAX_BAND_FREQ - OSL_FREQUENCY_BORDER) / OSL_SCAN_STEP + (OSL_FREQUENCY_BORDER-BAND_FMIN) / OSL_SMALL_SCAN_STEP +1)
// used entries:
#define OSL_NUM_VALID_ENTRIES ((CFG_GetParam(CFG_PARAM_BAND_FMAX) - OSL_FREQUENCY_BORDER)/OSL_SCAN_STEP +(OSL_FREQUENCY_BORDER-CFG_GetParam(CFG_PARAM_BAND_FMIN)) / OSL_SMALL_SCAN_STEP + 1)
int OSL_BandFits(void)
{
    return OSL_NUM_VALID_ENTRIES <= OSL_ENTRIES;
}

#define MID_IDX ((OSL_FREQUENCY_BORDER-CFG_GetParam(CFG_PARAM_BAND_FMIN))/OSL_SMALL_SCAN_STEP)

#if (1 == OSL_TABLES_IN_SDRAM)
#define MEMATTR_OSL __attribute__((section (".user_sdram")))
#else
#define MEMATTR_OSL
#endif

//=================================================
//FOR LC METER
//-------------------------------------------------
//100,000 ~ 30Mhz
//100Khz Step ->
#define LC_MAX_FREQ         (30000000)      //30Mhz
#define LC_MIN_FREQ         (100000  )      //100Khz
#define LC_OSL_SCAN_STEP    (100000  )      //100Khz
//added KD8CEC for LC Measure
#define LC_OSL_ENTRIES      (LC_MAX_FREQ / LC_OSL_SCAN_STEP + 2) //2 is buffer


static OSL_FILE_STATUS osl_file_status = OSL_FILE_EMPTY;

// En SDRAM (NOLOAD, mis à zéro par OSL_InitBuffers) pour libérer la RAM interne (réseau)
static OSL_ERRCORR __attribute__((section (".user_sdram"))) osl_errCorr[OSL_ENTRIES];
static S_OSLDATA __attribute__((section (".user_sdram"))) osl_data[OSL_ENTRIES];

static float *__attribute__((section (".user_sdram"))) WORK_BUFF[OSL_ENTRIES * sizeof(OSL_ERRCORR) / sizeof(float)];

void OSL_InitBuffers(void)
{
    memset(osl_errCorr, 0, sizeof(osl_errCorr));
    memset(osl_data, 0, sizeof(osl_data));
    memset(WORK_BUFF, 0, sizeof(WORK_BUFF));
}

int WorkBuffMode = 0;   //0: Not use, 1:OSL, 2:VNA, 3:LC, 4...
static OSL_ERRCORR *osl_txCorr = (OSL_ERRCORR *)WORK_BUFF;
static S_OSLDATA *lc_osl_data = (S_OSLDATA *)WORK_BUFF;

#ifdef _DEBUG_UART
void PrintOSLSize(void)
{
    DBG_Printf("1)err: OSL_ENTRIES:%u, OSL_ERRCORR:%u, osl_errCorr:%u", OSL_ENTRIES, sizeof(OSL_ERRCORR), sizeof(osl_errCorr));
    DBG_Printf("2)osl: OSL_ENTRIES:%u, S_OSLDATA:%u, osl_data:%u", OSL_ENTRIES, sizeof(S_OSLDATA), sizeof(osl_data));
    DBG_Printf("3)vna: OSL_ENTRIES:%u, OSL_ERRCORR:%u, osl_txCorr:%u", OSL_ENTRIES, sizeof(OSL_ERRCORR), sizeof(osl_txCorr));
    DBG_Printf("4)lc : LC_OSL_ENTRIES:%u, S_OSLDATA:%u, osl_txCorr:%u", LC_OSL_ENTRIES, sizeof(S_OSLDATA), sizeof(lc_osl_data));
}
#endif

static int32_t osl_file_loaded = -1;
static int32_t osl_err_loaded = 0;
static int32_t osl_tx_loaded = 0;       //TX Calibration (Network Analyzer)
static int32_t osl_lc_loaded = 0;       //LC Calibration

volatile int OSL_StopRequest = 0; // 2.2-1 : arrêt demandé pendant un balayage d'étalonnage

static const COMPLEX cmplus1 = 1.0f + 0.0fi;
static const COMPLEX cmminus1 = -1.0f + 0.0fi;

static int32_t OSL_LoadFromFile(void);

static uint32_t OSL_GetCalFreqByIdx(int32_t idx)
{
    if (idx < 0 || idx >= OSL_NUM_VALID_ENTRIES)
        return 0;
    if(idx<=MID_IDX)
        return CFG_GetParam(CFG_PARAM_BAND_FMIN) + idx * OSL_SMALL_SCAN_STEP;
    else
        return OSL_FREQUENCY_BORDER + (idx -MID_IDX)* OSL_SCAN_STEP;
}

//Fix by OM0IM: now returns floor instead of round in order to linearly interpolate
//HW calibration in OSL_CorrectErr(). This improves precision on low frequencies.
static int GetIndexForFreq(uint32_t fhz)
{
    int idx = -1;
    if (fhz < CFG_GetParam(CFG_PARAM_BAND_FMIN))
        return idx;
    if (fhz <= CFG_GetParam(CFG_PARAM_BAND_FMAX))
    {
        //idx = (int)roundf((float)fhz / OSL_SCAN_STEP) - BAND_FMIN / OSL_SCAN_STEP;
        if(fhz<=OSL_FREQUENCY_BORDER)
            idx = (int)(fhz / OSL_SMALL_SCAN_STEP) - CFG_GetParam(CFG_PARAM_BAND_FMIN) / OSL_SMALL_SCAN_STEP;
        else
            idx = (int)(fhz / OSL_SCAN_STEP) - OSL_FREQUENCY_BORDER / OSL_SCAN_STEP + MID_IDX;
        if (idx < 0 || idx >= OSL_ENTRIES || (uint32_t)idx >= OSL_NUM_VALID_ENTRIES)
            return -1;
    }
    return idx;
}

int32_t OSL_IsErrCorrLoaded(void)
{
    return osl_err_loaded;
}

void OSL_LoadErrCorr(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];

    osl_err_loaded = 0;

    sprintf(path, "%s/errcorr.osl", g_cfg_osldir);
    res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
    if (FR_OK != res)
        return;
    UINT br =  0;
    res = f_read(&fp, osl_errCorr, sizeof(*osl_errCorr) * OSL_NUM_VALID_ENTRIES, &br);
    f_close(&fp);
    if (FR_OK != res || (sizeof(*osl_errCorr) * OSL_NUM_VALID_ENTRIES != br))
        return;
    osl_err_loaded = 1;
}

// 2.2-1 : balayage seul (en mémoire) ; OSL_StoreErrCorr() l'enregistre avec copies de sécurité,
// OSL_LoadErrCorr() l'annule. Renvoie 0 si arrêté par OSL_StopRequest.
int OSL_ScanErrCorrNoStore(void(*progresscb)(uint32_t))
{
    uint32_t i;
    OSL_StopRequest = 0;
    for (i = 0; i < OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t freq = OSL_GetCalFreqByIdx(i);
        GEN_SetMeasurementFreq(freq);
        DSP_Measure(freq, 0, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS));

        osl_errCorr[i].mag0 = 1.0f / DSP_MeasuredDiff();
        osl_errCorr[i].phase0 = DSP_MeasuredPhase();
        if (progresscb)
            progresscb((i * 100) / OSL_NUM_VALID_ENTRIES);
        if (OSL_StopRequest)
            break;
    }
    GEN_SetMeasurementFreq(0);
    if (OSL_StopRequest)
    {
        OSL_StopRequest = 0;
        OSL_LoadErrCorr(); // on revient à la calibration enregistrée
        return 0;
    }
    osl_err_loaded = 1;
    return 1;
}

static int OSL_FileExists(const char *path)
{
    FILINFO fi;
    return f_stat(path, &fi) == FR_OK;
}

static int OSL_CopyFile(const char *src, const char *dst)
{
    FIL fs, fd;
    static uint8_t buf[512];
    UINT br, bw;
    if (f_open(&fs, src, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return 0;
    if (dst && f_open(&fd, dst, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
    {
        f_close(&fs);
        return 0;
    }
    int ok = 1;
    for (;;)
    {
        if (f_read(&fs, buf, sizeof(buf), &br) != FR_OK) { ok = 0; break; }
        if (br == 0)
        {
            ok = f_tell(&fs) == f_size(&fs);
            break;
        }
        if (dst && (f_write(&fd, buf, br, &bw) != FR_OK || bw != br)) { ok = 0; break; }
    }
    if (f_close(&fs) != FR_OK) ok = 0;
    if (!dst) return ok;
    if (f_close(&fd) != FR_OK) ok = 0;
    FILINFO fi; //2.4.2 : the copy keeps the date of the calibration
    if (ok && f_stat(src, &fi) == FR_OK)
        f_utime(dst, &fi);
    return ok;
}

// bit 0 : copie d'usine (errfact.osl) ; bit 1 : copie précédente (errprev.osl) ; bit 2 : errcorr.osl
int OSL_ErrCorrFiles(void)
{
    TCHAR path[64];
    int r = 0;
    sprintf(path, "%s/errfact.osl", g_cfg_osldir);
    if (OSL_FileExists(path)) r |= 1;
    sprintf(path, "%s/errprev.osl", g_cfg_osldir);
    if (OSL_FileExists(path)) r |= 2;
    sprintf(path, "%s/errcorr.osl", g_cfg_osldir);
    if (OSL_FileExists(path)) r |= 4;
    return r;
}

// Enregistre la calibration matérielle en mémoire. Avant d'écraser errcorr.osl : copie d'usine
// (une seule fois, la première) et copie précédente (à chaque fois).
void OSL_StoreErrCorr(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64], bak[64];
    f_mkdir(g_cfg_osldir);
    sprintf(path, "%s/errcorr.osl", g_cfg_osldir);
    if (OSL_FileExists(path))
    {
        sprintf(bak, "%s/errfact.osl", g_cfg_osldir);
        if (!OSL_FileExists(bak))
            OSL_CopyFile(path, bak);
        sprintf(bak, "%s/errprev.osl", g_cfg_osldir);
        OSL_CopyFile(path, bak);
    }
    res = f_open(&fp, path, FA_WRITE | FA_CREATE_ALWAYS);
    if (FR_OK != res)
        CRASHF("Failed to open file %s for write: error %d", path, res);
    UINT bw;
    res = f_write(&fp, osl_errCorr, sizeof(*osl_errCorr) * OSL_NUM_VALID_ENTRIES, &bw);
    if (FR_OK != res || bw != sizeof(*osl_errCorr) * OSL_NUM_VALID_ENTRIES)
        CRASHF("Failed to write file %s: error %d", path, res);
    f_close(&fp);
    osl_err_loaded = 1;
}

// Échange errcorr.osl et errprev.osl, puis recharge. Renvoie 1 si fait.
int OSL_RestorePrevErrCorr(void)
{
    TCHAR cur[64], prev[64], tmp[64];
    sprintf(cur, "%s/errcorr.osl", g_cfg_osldir);
    sprintf(prev, "%s/errprev.osl", g_cfg_osldir);
    sprintf(tmp, "%s/errtmp.osl", g_cfg_osldir);
    if (!OSL_FileExists(prev))
        return 0;
    f_unlink(tmp);
    if (OSL_FileExists(cur) && f_rename(cur, tmp) != FR_OK)
        return 0;
    if (f_rename(prev, cur) != FR_OK)
    {
        f_rename(tmp, cur);
        return 0;
    }
    if (OSL_FileExists(tmp))
        f_rename(tmp, prev);
    OSL_LoadErrCorr();
    return 1;
}

// Valeurs de la calibration matérielle en mémoire à la fréquence f : rapport en dB, phase en degrés
int OSL_GetErrCorrAt(uint32_t fhz, float *db, float *deg)
{
    int idx = GetIndexForFreq(fhz);
    if (idx < 0 || idx >= (int)OSL_NUM_VALID_ENTRIES || !osl_err_loaded)
        return 0;
    float m = osl_errCorr[idx].mag0;
    *db = (m > 0.f) ? 20.f * log10f(m) : -99.f;
    *deg = osl_errCorr[idx].phase0 * 180.f / (float)M_PI;
    return 1;
}

// Ancienne fonction : balayage puis enregistrement
void OSL_ScanErrCorr(void(*progresscb)(uint32_t))
{
    if (OSL_ScanErrCorrNoStore(progresscb))
        OSL_StoreErrCorr();
}

//Linear interpolation added by OM0IM
//Reworked: interpolate between the exact calibration frequencies of idx and idx+1
//(no read past the last entry, correct fraction at the 150 MHz step border),
//and take the shortest way around +/-pi when interpolating the phase.
void OSL_CorrectErr(uint32_t fhz, float *magdif, float *phdif)
{
    if (!osl_err_loaded)
        return;
    int idx = GetIndexForFreq(fhz);
    int nEntries = (int)OSL_NUM_VALID_ENTRIES;
    if (idx < 0 || idx >= nEntries || nEntries > OSL_ENTRIES)
        return;

    float mag = osl_errCorr[idx].mag0;
    float phase = osl_errCorr[idx].phase0;
    if (idx + 1 < nEntries)
    {
        uint32_t f0 = OSL_GetCalFreqByIdx(idx);
        uint32_t f1 = OSL_GetCalFreqByIdx(idx + 1);
        if (f1 > f0 && fhz > f0)
        {
            float frac = (float)(fhz - f0) / (float)(f1 - f0);
            if (frac > 1.0f)
                frac = 1.0f;
            mag += (osl_errCorr[idx + 1].mag0 - mag) * frac;
            float dph = osl_errCorr[idx + 1].phase0 - phase;
            if (dph > M_PI)
                dph -= 2 * M_PI;
            else if (dph < -M_PI)
                dph += 2 * M_PI;
            phase += dph * frac;
        }
    }
    *magdif *= mag;
    *phdif -= phase;
}


//---------------------------------------------------------------------------------

// Function to calculate determinant of 3x3 matrix
// Input: 3x3 matrix [[a, b, c],
//                    [m, n, k],
//                    [u, v, w]]
static COMPLEX Determinant3(const COMPLEX a, const COMPLEX b, const COMPLEX c,
                            const COMPLEX m, const COMPLEX n, const COMPLEX k,
                            const COMPLEX u, const COMPLEX v, const COMPLEX w)
{
    return a * n * w + b * k * u + m * v * c - c * n * u - b * m * w - a * k * v;
}

//Cramer's rule implementation (see Wikipedia article)
//Solves three equations with three unknowns
static void CramersRule(const COMPLEX a11, const COMPLEX a12, const COMPLEX a13, const COMPLEX b1,
                        const COMPLEX a21, const COMPLEX a22, const COMPLEX a23, const COMPLEX b2,
                        const COMPLEX a31, const COMPLEX a32, const COMPLEX a33, const COMPLEX b3,
                        COMPLEX* pResult)
{
    COMPLEX div = Determinant3(a11, a12, a13, a21, a22, a23, a31, a32, a33);
    div = _cnonz(div);
    pResult[0] = Determinant3(b1, a12, a13, b2, a22, a23, b3, a32, a33) / div;
    pResult[1] = Determinant3(a11, b1, a13, a21, b2, a23, a31, b3, a33) / div;
    pResult[2] = Determinant3(a11, a12, b1, a21, a22, b2, a31, a32, b3) / div;
}

//Ensure f is nonzero (to be safely used as denominator)
static float _nonz(float f)
{
    if (0.f == f || -0.f == f)
        return 1e-30; //Small, but much larger than __FLT_MIN__ to avoid INF result
    return f;
}

static float complex _cnonz(float complex f)
{
    if (0.f == cabsf(f))
        return 1e-30 + 0.fi; //Small, but much larger than __FLT_MIN__ to avoid INF result
    return f;
}

//Parabolic interpolation
// Let (x1,y1), (x2,y2), and (x3,y3) be the three "nearest" points and (x,y)
// be the "concerned" point, with x2 < x < x3. If (x,y) is to lie on the
// parabola through the three points, you can express y as a quadratic function
// of x in the form:
//    y = a*(x-x2)^2 + b*(x-x2) + y2
// where a and b are:
//    a = ((y3-y2)/(x3-x2)-(y2-y1)/(x2-x1))/(x3-x1)
//    b = ((y3-y2)/(x3-x2)*(x2-x1)+(y2-y1)/(x2-x1)*(x3-x2))/(x3-x1)
float complex OSL_ParabolicInterpolation(float complex y1, float complex y2, float complex y3, //values for frequencies x1, x2, x3
                               float x1, float x2, float x3,       //frequencies of respective y values
                               float x) //Frequency between x2 and x3 where we want to interpolate result
{
    float complex a = ((y3-y2)/(x3-x2)-(y2-y1)/(x2-x1))/(x3-x1);
    float complex b = ((y3-y2)/(x3-x2)*(x2-x1)+(y2-y1)/(x2-x1)*(x3-x2))/(x3-x1);
    float complex res = a * powf(x - x2, 2.) + b * (x - x2) + y2;
    return res;
}

int32_t OSL_GetSelected(void)
{
    return (int32_t)CFG_GetParam(CFG_PARAM_OSL_SELECTED);
}

int32_t OSL_IsSelectedValid(void)
{
    if (-1 == OSL_GetSelected() || osl_file_status != OSL_FILE_VALID)
        return 0;
    return 1;
}

const char* OSL_GetSelectedName(void)
{
    static char fn[2];
    if (OSL_GetSelected() < 0 || OSL_GetSelected() >= MAX_OSLFILES)
        return "None";
    fn[0] = (char)(OSL_GetSelected() + (int32_t)'A');
    fn[1] = '\0';
    return fn;
}

void OSL_Select(int32_t index)
{
    if (index >= 0 && index < MAX_OSLFILES)
        CFG_SetParam(CFG_PARAM_OSL_SELECTED, index);
    else
        CFG_SetParam(CFG_PARAM_OSL_SELECTED, ~0);
    CFG_Flush();
    OSL_LoadFromFile();
}

int OSL_ScanShort(void(*progresscb)(uint32_t))
{
    if (OSL_GetSelected() < 0)
    {
        CRASH("OSL_ScanShort called without OSL file selected");
    }

    osl_file_status &= ~OSL_FILE_VALID;
    OSL_StopRequest = 0;

    int i;
    for (i = 0; i < OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t oslCalFreqHz = OSL_GetCalFreqByIdx(i);
        if (oslCalFreqHz == 0)
            break;
        if (i == 0)
            DSP_Measure(oslCalFreqHz, 1, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS)); //First run is fake to let the filter stabilize

        DSP_Measure(oslCalFreqHz, 1, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS));

        COMPLEX rx = DSP_MeasuredZ();
        COMPLEX gamma = OSL_GFromZ(rx, OSL_BASE_R0);

        osl_data[i].gshort = gamma;
        if (progresscb)
            progresscb((i * 100) / OSL_NUM_VALID_ENTRIES);
        if (OSL_StopRequest)
            break;
    }
    GEN_SetMeasurementFreq(0);
    if (OSL_StopRequest)
    {   // 2.2-1 : arrêté, l'étalon n'est pas compté comme mesuré
        OSL_StopRequest = 0;
        osl_file_status &= ~OSL_FILE_SCANNED_SHORT;
        return 0;
    }
    osl_file_status |= OSL_FILE_SCANNED_SHORT;
    return 1;
}

int OSL_ScanLoad(void(*progresscb)(uint32_t))
{
    if (OSL_GetSelected() < 0)
    {
        CRASH("OSL_ScanLoad called without OSL file selected");
    }

    osl_file_status &= ~OSL_FILE_VALID;
    OSL_StopRequest = 0;

    int i;
    for (i = 0; i < OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t oslCalFreqHz = OSL_GetCalFreqByIdx(i);
        if (oslCalFreqHz == 0)
            break;
        if (i == 0)
            DSP_Measure(oslCalFreqHz, 1, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS)); //First run is fake to let the filter stabilize

        DSP_Measure(oslCalFreqHz, 1, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS));

        COMPLEX rx = DSP_MeasuredZ();
        COMPLEX gamma = OSL_GFromZ(rx, OSL_BASE_R0);

        osl_data[i].gload = gamma;
        if (progresscb)
            progresscb((i * 100) / OSL_NUM_VALID_ENTRIES);
        if (OSL_StopRequest)
            break;
    }
    GEN_SetMeasurementFreq(0);
    if (OSL_StopRequest)
    {   // 2.2-1 : arrêté, l'étalon n'est pas compté comme mesuré
        OSL_StopRequest = 0;
        osl_file_status &= ~OSL_FILE_SCANNED_LOAD;
        return 0;
    }
    osl_file_status |= OSL_FILE_SCANNED_LOAD;
    return 1;
}

int OSL_ScanOpen(void(*progresscb)(uint32_t))
{
    if (OSL_GetSelected() < 0)
    {
        CRASH("OSL_ScanOpen called without OSL file selected");
    }

    osl_file_status &= ~OSL_FILE_VALID;
    OSL_StopRequest = 0;

    int i;
    for (i = 0; i < OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t oslCalFreqHz = OSL_GetCalFreqByIdx(i);
        if (oslCalFreqHz == 0)
            break;
        if (i == 0)
            DSP_Measure(oslCalFreqHz, 1, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS)); //First run is fake to let the filter stabilize

        DSP_Measure(oslCalFreqHz, 1, 0, CFG_GetParam(CFG_PARAM_OSL_NSCANS));

        COMPLEX rx = DSP_MeasuredZ();
        COMPLEX gamma = OSL_GFromZ(rx, OSL_BASE_R0);

        osl_data[i].gopen = gamma;
        if (progresscb)
            progresscb((i * 100) / OSL_NUM_VALID_ENTRIES);
        if (OSL_StopRequest)
            break;
    }
    GEN_SetMeasurementFreq(0);
    if (OSL_StopRequest)
    {   // 2.2-1 : arrêté, l'étalon n'est pas compté comme mesuré
        OSL_StopRequest = 0;
        osl_file_status &= ~OSL_FILE_SCANNED_OPEN;
        return 0;
    }
    osl_file_status |= OSL_FILE_SCANNED_OPEN;
    return 1;
}

static void OSL_StoreFile(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];

    if ((-1 == OSL_GetSelected()) || (osl_file_status != OSL_FILE_VALID))
        return;
    sprintf(path, "%s/%s.osl", g_cfg_osldir, OSL_GetSelectedName());
    f_mkdir(g_cfg_osldir);
    res = f_open(&fp, path, FA_WRITE | FA_CREATE_ALWAYS);
    if (FR_OK != res)
        CRASHF("Failed to open file %s for write: error %d", path, res);
    UINT bw;
    res = f_write(&fp, osl_data, sizeof(osl_data), &bw);
    if (FR_OK != res || bw != sizeof(osl_data))
        CRASHF("Failed to write file %s: error %d", path, res);
    f_close(&fp);
    OSL_WriteInf(OSL_GetSelected()); //2.4.2
}

static int32_t OSL_LoadFromFile(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];
    if (-1 == OSL_GetSelected())
    {
        osl_file_status = OSL_FILE_EMPTY;
        osl_file_loaded = -1;
        return -1;
    }

    osl_file_loaded = OSL_GetSelected();
    if (OSL_SlotState(osl_file_loaded, NULL) == OSL_SLOT_OTHERCFG)
    {
        osl_file_status = OSL_FILE_EMPTY;
        return 2;
    }

    sprintf(path, "%s/%s.osl", g_cfg_osldir, OSL_GetSelectedName());
    res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
    if (FR_OK != res)
    {
        osl_file_status = OSL_FILE_EMPTY;
        return 1;
    }
    UINT br =  0;
    res = f_read(&fp, osl_data, sizeof(*osl_data) * OSL_NUM_VALID_ENTRIES, &br);
    f_close(&fp);
    if (FR_OK != res || (sizeof(*osl_data) * OSL_NUM_VALID_ENTRIES != br))
    {
        osl_file_status = OSL_FILE_EMPTY;
        return 2;
    }
    osl_file_status = OSL_FILE_VALID;
    return 0;
}

//for using other source file, without flush
int32_t OSL_ChangeCurrentOSL(int oslIndex)
{
    CFG_SetParam(CFG_PARAM_OSL_SELECTED, 1);
    return OSL_LoadFromFile();
}



// 2.2-1 : contrôle d'un étalon mesuré. Les mesures brutes du Mini1300 sont très éloignées des valeurs
// idéales (un court-circuit brut lit environ +1.6) : on les corrige avec la calibration précédente
// (copiée par OSL_SnapshotForCheck), puis : |G| moyen de 0,5 à 30 MHz petit -> charge,
// sinon signe de Re(G) de 0,1 à 1 MHz (peu de rotation due au câble) -> court-circuit ou ouvert.
// Renvoie 0 court-circuit, 1 charge, 2 ouvert ; -1 sans calibration précédente. g1 : G corrigé vers 1 MHz.
static S_OSLDATA __attribute__((section (".user_sdram"))) osl_prev[OSL_ENTRIES];
static int osl_prev_valid = 0;

static int osl_prev_isref = 0;

//Dev : reference calibration. REF.osl is a copy of a calibration validated once, REF.inf
//keeps the hash of the hardware calibration (errcorr) it was made with: the reference is
//only valid with the same hardware calibration. Each new standard is checked with the
//reference first (an old calibration of the file can be wrong, e.g. made with a wrong
//Load value: it then misleads the check), with the previous file only if there is none.
static uint32_t OSL_ErrCorrHash(void)
{
    if (!osl_err_loaded)
        return 0;
    const uint8_t *p = (const uint8_t *)osl_errCorr;
    uint32_t n = sizeof(OSL_ERRCORR) * OSL_NUM_VALID_ENTRIES;
    uint32_t h = 2166136261u; //FNV-1a
    for (uint32_t i = 0; i < n; i++)
    {
        h ^= p[i];
        h *= 16777619u;
    }
    return h ? h : 1;
}

//0 no reference, 1 valid, 2 made with another hardware calibration
int OSL_RefState(void)
{
    TCHAR path[64];
    FIL fp;
    char buf[64];
    UINT br = 0;
    sprintf(path, "%s/REF.osl", g_cfg_osldir);
    if (!OSL_FileExists(path))
        return 0;
    sprintf(path, "%s/REF.inf", g_cfg_osldir);
    if (f_open(&fp, path, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return 2;
    memset(buf, 0, sizeof(buf));
    f_read(&fp, buf, sizeof(buf) - 1, &br);
    f_close(&fp);
    unsigned long h = 0;
    if (sscanf(buf, "hw=%lx", &h) != 1)
        return 2;
    return ((uint32_t)h == OSL_ErrCorrHash()) ? 1 : 2;
}

//Copies the saved file of the selected calibration to REF.osl (after OSL_SaveCalculated)
int OSL_RefSaveCurrent(void)
{
    TCHAR src[64], dst[64];
    FIL fp;
    UINT bw;
    char buf[64];
    if (OSL_GetSelected() < 0)
        return 0;
    sprintf(src, "%s/%s.osl", g_cfg_osldir, OSL_GetSelectedName());
    sprintf(dst, "%s/REF.osl", g_cfg_osldir);
    if (!OSL_CopyFile(src, dst))
        return 0;
    sprintf(dst, "%s/REF.inf", g_cfg_osldir);
    if (f_open(&fp, dst, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return 0;
    sprintf(buf, "hw=%08lx load=%lu file=%s\n", (unsigned long)OSL_ErrCorrHash(),
            (unsigned long)CFG_GetParam(CFG_PARAM_OSL_RLOAD), OSL_GetSelectedName());
    f_write(&fp, buf, strlen(buf), &bw);
    f_close(&fp);
    return 1;
}

void OSL_SnapshotForCheck(void)
{
    osl_prev_valid = 0;
    osl_prev_isref = 0;
    if (OSL_GetSelected() >= 0)
        OSL_LoadFromFile(); //the saved file, even after an unsaved run ("Redo all")
    if (OSL_RefState() == 1)
    {
        TCHAR path[64];
        FIL fp;
        UINT br = 0;
        UINT n = sizeof(S_OSLDATA) * OSL_NUM_VALID_ENTRIES;
        sprintf(path, "%s/REF.osl", g_cfg_osldir);
        if (f_open(&fp, path, FA_READ | FA_OPEN_EXISTING) == FR_OK)
        {
            f_read(&fp, osl_prev, n, &br);
            f_close(&fp);
            if (br == n)
            {
                osl_prev_valid = 1;
                osl_prev_isref = 1;
                return;
            }
        }
    }
    if (!OSL_IsSelectedValid())
        return;
    memcpy(osl_prev, osl_data, sizeof(S_OSLDATA) * OSL_NUM_VALID_ENTRIES);
    osl_prev_valid = 1;
}

//1 if the checks use the reference calibration, 0 the previous file, -1 nothing
int OSL_CheckSource(void)
{
    if (!osl_prev_valid)
        return -1;
    return osl_prev_isref;
}

//Measured standard (raw) corrected with the reference / previous calibration, at fhz
//(nearest calibration point). Returns 0 if there is nothing to check with.
int OSL_CheckStdAt(int which, uint32_t fhz, float complex *g)
{
    if (!osl_prev_valid)
        return 0;
    int i = GetIndexForFreq(fhz);
    if (i < 0 || i >= (int)OSL_NUM_VALID_ENTRIES)
        return 0;
    COMPLEX gm = (which == 0) ? osl_data[i].gshort : (which == 1) ? osl_data[i].gload : osl_data[i].gopen;
    *g = (gm - osl_prev[i].e00) / _cnonz(gm * osl_prev[i].e11 - osl_prev[i].de);
    return 1;
}

//Value of the measured LOAD seen by the reference / previous calibration: mean corrected G
//from 0.5 to 14 MHz (little cable rotation, good signal), as an impedance vs 50 Ohm.
int OSL_CheckLoadZ(float complex *z)
{
    if (!osl_prev_valid)
        return 0;
    COMPLEX sum = 0;
    int n = 0;
    for (int i = 0; i < (int)OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t f = OSL_GetCalFreqByIdx(i);
        if (f < 500000ul)
            continue;
        if (f > 14000000ul)
            break;
        COMPLEX gm = osl_data[i].gload;
        sum += (gm - osl_prev[i].e00) / _cnonz(gm * osl_prev[i].e11 - osl_prev[i].de);
        n++;
    }
    if (n == 0)
        return 0;
    *z = OSL_ZFromG(sum / n, OSL_BASE_R0);
    return 1;
}

//Contact check on a raw scan: a jump between two neighbour points much larger than the
//usual step (connector moved during the scan). Points around the synthesizer mode changes
//and the 150 MHz step change are skipped. Up to 500 MHz (weak signal above).
//Returns the frequency of the biggest jump, 0 if none.
//2.4.1 : a connector that moves gives one step much larger than the steps around it.
//Not below 1 MHz (the frequency doubles there from one point to the next, the raw
//signal changes a lot), not across the band changes of the synthesizer.
static float osl_jump_step(int which, uint32_t i)
{
    COMPLEX a = (which == 0) ? osl_data[i].gshort : (which == 1) ? osl_data[i].gload : osl_data[i].gopen;
    COMPLEX b = (which == 0) ? osl_data[i+1].gshort : (which == 1) ? osl_data[i+1].gload : osl_data[i+1].gopen;
    float d = cabsf(b - a);
    return isnan(d) ? 0.f : d;
}

static int osl_jump_skip(uint32_t i)
{
    uint32_t fsw1 = CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ), fsw2 = 3 * fsw1;
    uint32_t f0 = OSL_GetCalFreqByIdx(i), f1 = OSL_GetCalFreqByIdx(i + 1);
    return f0 < 1000000ul ||
           (f0 <= OSL_FREQUENCY_BORDER && f1 >= OSL_FREQUENCY_BORDER) ||
           (f0 <= fsw1 + 1000000ul && f1 >= fsw1 - 1000000ul) ||
           (f0 <= fsw2 + 1000000ul && f1 >= fsw2 - 1000000ul);
}

uint32_t OSL_JumpCheck(int which)
{
    uint32_t n = OSL_NUM_VALID_ENTRIES;
    float sum = 0.f;
    uint32_t cnt = 0;
    for (uint32_t i = 0; i + 1 < n && OSL_GetCalFreqByIdx(i + 1) <= 500000000ul; i++)
        if (!osl_jump_skip(i))
        {
            sum += osl_jump_step(which, i);
            cnt++;
        }
    float thr = (cnt ? 15.f * sum / cnt : 0.f);
    if (thr < 0.05f)
        thr = 0.05f;
    float worst = 0.f;
    uint32_t fworst = 0;
    for (uint32_t i = 0; i + 1 < n && OSL_GetCalFreqByIdx(i + 1) <= 500000000ul; i++)
    {
        if (osl_jump_skip(i))
            continue;
        float d = osl_jump_step(which, i);
        if (d <= thr || d <= worst)
            continue;
        //the steps around it (up to 2 on each side)
        float nb = 0.f;
        for (int k = -2; k <= 2; k++)
        {
            int m = (int)i + k;
            if (k == 0 || m < 0 || (uint32_t)m + 1 >= n)
                continue;
            float e = osl_jump_step(which, (uint32_t)m);
            if (e > nb)
                nb = e;
        }
        if (d > 4.f * nb)
        {
            worst = d;
            fworst = OSL_GetCalFreqByIdx(i + 1);
        }
    }
    return fworst;
}

int OSL_CheckStandard(int which, float complex *g1)
{
    if (!osl_prev_valid)
        return -1;
    float magSum = 0.f, reSum = 0.f;
    int nMag = 0, nRe = 0;
    for (int i = 0; i < (int)OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t f = OSL_GetCalFreqByIdx(i);
        if (f > 30000000ul)
            break;
        COMPLEX gm = (which == 0) ? osl_data[i].gshort : (which == 1) ? osl_data[i].gload : osl_data[i].gopen;
        COMPLEX gc = (gm - osl_prev[i].e00) / _cnonz(gm * osl_prev[i].e11 - osl_prev[i].de);
        if (f <= 1000000ul)
        {
            reSum += crealf(gc);
            nRe++;
            if (g1)
                *g1 = gc;
        }
        if (f >= 500000ul)
        {
            magSum += cabsf(gc);
            nMag++;
        }
    }
    if (nMag == 0 || nRe == 0)
        return -1;
    if (magSum / nMag < 0.6f)
        return 1;
    return (reSum / nRe < 0.f) ? 0 : 2;
}

// Calcul des coefficients en mémoire, sans enregistrer (pour vérifier avant) ; OSL_SaveCalculated() enregistre.
void OSL_CalculateNoStore(void)
{
    if (OSL_GetSelected() < 0)
    {
        CRASH("OSL_Calculate called without OSL file selected");
    }

    if ((osl_file_status & OSL_FILE_SCANNED_ALL) != OSL_FILE_SCANNED_ALL)
    {
        CRASH("OSL_Calculate called without scanning all loads");
    }

    float r = (float)CFG_GetParam(CFG_PARAM_OSL_RLOAD);
    COMPLEX gammaLoad = (r - OSL_BASE_R0) / (r + OSL_BASE_R0) + 0.0fi;
    r = CFG_GetParam(CFG_PARAM_OSL_RSHORT);
    COMPLEX gammaShort = (r - OSL_BASE_R0) / (r + OSL_BASE_R0) + 0.0fi;
    r = CFG_GetParam(CFG_PARAM_OSL_ROPEN);
    COMPLEX gammaOpen = (r - OSL_BASE_R0) / (r + OSL_BASE_R0) + 0.0fi;

    //Calculate calibration coefficients from measured reflection coefficients
    int i;
    for (i = 0; i < OSL_NUM_VALID_ENTRIES; i++)
    {
        S_OSLDATA* pd = &osl_data[i];
        COMPLEX result[3]; //[e00, e11, de]
        COMPLEX a12 = gammaShort * pd->gshort;
        COMPLEX a22 = gammaLoad * pd->gload;
        COMPLEX a32 = gammaOpen * pd->gopen;
        COMPLEX a13 = cmminus1 * gammaShort;
        COMPLEX a23 = cmminus1 * gammaLoad;
        COMPLEX a33 = cmminus1 * gammaOpen;
        CramersRule( cmplus1, a12, a13, pd->gshort,
                     cmplus1, a22, a23, pd->gload,
                     cmplus1, a32, a33, pd->gopen,
                     result);
        pd->e00 = result[0];
        pd->e11 = result[1];
        pd->de = result[2];
    }

    osl_file_status = OSL_FILE_VALID;
    osl_file_loaded = OSL_GetSelected();
}

void OSL_SaveCalculated(void)
{
    OSL_StoreFile();
}

//Calculate OSL correction coefficients and write to flash in place of original values
void OSL_Calculate(void)
{
    OSL_CalculateNoStore();
    OSL_StoreFile();
}

float complex OSL_GFromZ(float complex Z, float Rbase)
{
    float complex Z0 = Rbase + 0.0 * I;
    float complex G = (Z - Z0) / (Z + Z0);
    if (isnan(crealf(G)) || isnan(cimagf(G)))
    {
        return 0.99999999f+0.0fi;
    }
    return G;
}

float complex OSL_ZFromG(float complex G, float Rbase)
{
    float gr2  = powf(crealf(G), 2);
    float gi2  = powf(cimagf(G), 2);
    float dg = _nonz(powf((1.0f - crealf(G)), 2) + gi2);

    float r = Rbase * (1.0f - gr2 - gi2) / dg;
    if (r < 0.0f) //Sometimes it overshoots a little due to limited calculation accuracy
        r = 0.0f;
    float x = Rbase * 2.0f * cimagf(G) / dg;
    return r + x * I;
}

//Correct measured G (vs OSL_BASE_R0) using selected OSL calibration file
static float complex OSL_CorrectG(uint32_t fhz, float complex gMeasured)
{
    if (fhz < CFG_GetParam(CFG_PARAM_BAND_FMIN) || fhz > CFG_GetParam(CFG_PARAM_BAND_FMAX)) //We can't do anything with frequencies beyond the range
    {
        return gMeasured;
    }

    if (OSL_GetSelected() >= 0 && osl_file_loaded != OSL_GetSelected()) //Reload OSL file if needed
        OSL_LoadFromFile();

    if (OSL_GetSelected() < 0 || !OSL_IsSelectedValid())
    {
        return gMeasured;
    }

    int i, k=0;
    S_OSLDATA oslData;
    i = GetIndexForFreq(fhz);
    int nEntries = (int)OSL_NUM_VALID_ENTRIES;
    if (i < 0 || i >= nEntries || nEntries > OSL_ENTRIES)
        return gMeasured;
    if (fhz == OSL_GetCalFreqByIdx(i))
    {
        oslData = osl_data[i];
        k = 1;
    }
    if (i >= nEntries - 1 && k == 0)
    {
        oslData = osl_data[nEntries - 1];
    }
    else if ((i == 0)&&(k==0))
    {//Corner case. Linearly interpolate two OSL factors for two nearby records
     //(there is no third point for this interval)
        float prop = ((float)(fhz - OSL_GetCalFreqByIdx(0))) / (float)(OSL_SMALL_SCAN_STEP); //proportion
        oslData.e00 = (osl_data[1].e00 - osl_data[0].e00) * prop + osl_data[0].e00;
        oslData.e11 = (osl_data[1].e11 - osl_data[0].e11) * prop + osl_data[0].e11;
        oslData.de = (osl_data[1].de - osl_data[0].de) * prop + osl_data[0].de;
    }
    else if (k==0)
    {//We have three OSL points near fhz, thus using parabolic interpolation
        float f1, f2, f3;
        f1 = (float)OSL_GetCalFreqByIdx(i - 1);
        f2 = (float)OSL_GetCalFreqByIdx(i);
        f3 = (float)OSL_GetCalFreqByIdx(i + 1);
        oslData.e00 = OSL_ParabolicInterpolation(osl_data[i-1].e00, osl_data[i].e00, osl_data[i+1].e00,
                                             f1, f2, f3, (float)(fhz));
        oslData.e11 = OSL_ParabolicInterpolation(osl_data[i-1].e11, osl_data[i].e11, osl_data[i+1].e11,
                                             f1, f2, f3, (float)(fhz));
        oslData.de = OSL_ParabolicInterpolation(osl_data[i-1].de, osl_data[i].de, osl_data[i+1].de,
                                             f1, f2, f3, (float)(fhz));

    }
    //At this point oslData contains correction structure for given frequency fhz

    COMPLEX gResult = gMeasured * oslData.e11 - oslData.de; //Denominator
    gResult = (gMeasured - oslData.e00) / _cnonz(gResult);
    return gResult;
}

//Port extension (Mini1300 1.0C): remove a lossless coax of CFG_PARAM_CABLE_LEN_CM, velocity
//factor CFG_PARAM_TDR_VF, between the calibration plane and the antenna.
//G at the antenna = G measured * exp(+j * 4*pi*f*L / (Vf*c))
static COMPLEX OSL_PortExtension(uint32_t fhz, COMPLEX g)
{
    uint32_t lcm = CFG_GetParam(CFG_PARAM_CABLE_LEN_CM);
    if (lcm == 0)
        return g;
    uint32_t vf = CFG_GetParam(CFG_PARAM_TDR_VF);
    if (vf < 1 || vf > 100)
        vf = 66;
    float tau = ((float)lcm * 0.01f) / (((float)vf * 0.01f) * 299792458.0f); //one-way delay, s
    float phi = 4.0f * (float)M_PI * (float)fhz * tau;
    phi = fmodf(phi, 2.0f * (float)M_PI); //keep float precision for long cables / high f
    return g * (cosf(phi) + sinf(phi) * I);
}

float complex OSL_CorrectZ(uint32_t fhz, float complex zMeasured)
{
    COMPLEX g = OSL_GFromZ(zMeasured, OSL_BASE_R0);
    g = OSL_CorrectG(fhz, g);
    g = OSL_PortExtension(fhz, g);
    if (crealf(g) > 1.0f)
        g = 1.0f + cimagf(g)*I;
    else if (crealf(g) < -1.0f)
        g = -1.0f + cimagf(g)*I;
    if (cimagf(g) > 1.0f)
        g = crealf(g) + 1.0f * I;
    else if (cimagf(g) < -1.0f)
        g = crealf(g) - 1.0f * I;
    g = OSL_ZFromG(g, OSL_BASE_R0);
    return g;
}

//Convert G to magnitude (-1 .. 1) and angle in degrees (-180 .. 180)
//returning complex just for convenience, with magnitude in its real part, and angle in imaginary
float complex OSL_GtoMA(float complex G)
{
    float mag = cabsf(G);
    if (0.f == fabs(mag)) //Handle special case where atan2 is undefined
        return 0.f + 0.fi;
    float phaseDegrees = cargf(G) * 180. / M_PI;
    return mag + phaseDegrees * I;
}


//===========================================================
//KD8CEC'S CALIBRATION
//for S21 Gain, LC Meter
//-----------------------------------------------------------


//===========================================================
//Network Analyzer (S21 Gain)Calibration
//KD8CEC
//-----------------------------------------------------------
int32_t OSL_IsTXCorrLoaded(void)
{
    return osl_tx_loaded && WorkBuffMode == 2;
}

void OSL_LoadTXCorr(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];

    osl_tx_loaded = 0;
    WorkBuffMode = 0;

    sprintf(path, "%s/txcorr.osl", g_cfg_osldir);
    res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
    if (FR_OK != res)
        return;
    UINT br =  0;
    res = f_read(&fp, osl_txCorr, sizeof(*osl_txCorr) * OSL_NUM_VALID_ENTRIES, &br);
    f_close(&fp);
    if (FR_OK != res || (sizeof(*osl_txCorr) * OSL_NUM_VALID_ENTRIES != br))
        return;
    osl_tx_loaded = 1;
    WorkBuffMode = 2;
}

void OSL_ScanTXCorr(void(*progresscb)(uint32_t))
{
    uint32_t i;
    float trackCalValue;
    WorkBuffMode = 0;

    for (i = 0; i < OSL_NUM_VALID_ENTRIES; i++)
    {
        uint32_t freq = OSL_GetCalFreqByIdx(i);

        //GEN_SetTXFreq(freq);    //TX Via S2
        DSP_MeasureTrack(freq, 0, 0, 1);
        trackCalValue = DSP_MeasureTrackCal();

        if (trackCalValue < 0.0000001)// was 0.3
        {
            CRASH("No signal");
        }

        osl_txCorr[i].mag0 = trackCalValue;
        osl_txCorr[i].phase0 = 0;

        if (progresscb)
            progresscb((i * 100) / OSL_NUM_VALID_ENTRIES);
    }
    GEN_SetMeasurementFreq(0);

    //Store to file
    FRESULT res;
    FIL fp;
    TCHAR path[64];
    sprintf(path, "%s/txcorr.osl", g_cfg_osldir);
    f_mkdir(g_cfg_osldir);
    res = f_open(&fp, path, FA_WRITE | FA_CREATE_ALWAYS);
    if (FR_OK != res)
        CRASHF("Failed to open file %s for write: error %d", path, res);

    UINT bw;
    res = f_write(&fp, osl_txCorr, sizeof(*osl_txCorr) * OSL_NUM_VALID_ENTRIES, &bw);
    if (FR_OK != res || bw != sizeof(*osl_txCorr) * OSL_NUM_VALID_ENTRIES)
        CRASHF("Failed to write file %s: error %d", path, res);
    f_close(&fp);
    osl_tx_loaded = 1;
    WorkBuffMode = 2;
}

//Linear interpolation added by OM0IM
//void OSL_CorrectTX(uint32_t fhz, float *magdif, float *phdif)
void OSL_CorrectTX(uint32_t fhz, float *magdif)
{
    if (!osl_tx_loaded)
        return;

    if (WorkBuffMode != 2)
        return;

    int idx = GetIndexForFreq(fhz);
    if (idx < 0 || idx >= OSL_ENTRIES || (uint32_t)idx >= OSL_NUM_VALID_ENTRIES)
        return;
    *magdif *= osl_txCorr[idx].mag0;
}

float OSL_TXTodB(uint32_t fhz, float magdif)
{
    if (!OSL_IsTXCorrLoaded() || !isfinite(magdif) || magdif <= 0.f)
        return NAN;
    int idx = GetIndexForFreq(fhz);
    if (idx < 0 || (uint32_t)idx >= OSL_NUM_VALID_ENTRIES || idx >= OSL_ENTRIES)
        return NAN;
    float mag0 = osl_txCorr[idx].mag0;
    if (!isfinite(mag0) || mag0 <= 0.f)
        return NAN;
    return 20.0 * log10((double)magdif / mag0);
}
//-----------------------------------------------------------------------------

//===========================================================
//LC Meter Calibration
//KD8CEC
//-----------------------------------------------------------

uint8_t lc_cal_status = 0;
#define LC_CAL_SHORT 1
#define LC_CAL_LOAD  2
#define LC_CAL_OPEN  4

#define LC_CAL_COUNT 3 //Count of Calibration for LC Meter


int32_t OSL_IsLCCorrLoaded(void)
{
    return osl_lc_loaded;
}

int GetLCOSLFreq(uint32_t targetIndex)
{
    return  targetIndex * LC_OSL_SCAN_STEP + LC_MIN_FREQ;
}

int GetLCOSLIndex(uint32_t targetFrequency)
{
    return (targetFrequency - LC_MIN_FREQ) /  LC_OSL_SCAN_STEP;
}

int32_t LC_OSL_GetSelected(void)
{
    return (int32_t)CFG_GetParam(CFG_PARAM_LC_OSL_SELECTED);
}

void LC_OSL_ScanShort(void)
{
    if (LC_OSL_GetSelected() < 0)
    {
        CRASH("LC Meter for OSL_ScanShort called without OSL file selected");
    }

    WorkBuffMode = 0;

    //osl_file_status &= ~OSL_FILE_VALID;
    int i;
    for (i = 0; i < LC_OSL_ENTRIES; i++)
    {
        uint32_t oslCalFreqHz = GetLCOSLFreq(i);

        if (oslCalFreqHz == 0)
            break;

        if (i == 0)
            DSP_Measure(oslCalFreqHz, 1, 0, LC_CAL_COUNT); //First run is fake to let the filter stabilize

        DSP_Measure(oslCalFreqHz, 1, 0, LC_CAL_COUNT);

        COMPLEX rx = DSP_MeasuredZ();
        COMPLEX gamma = OSL_GFromZ(rx, OSL_BASE_R0);

        lc_osl_data[i].gshort = gamma;
    }

    GEN_SetMeasurementFreq(0);
    lc_cal_status |= LC_CAL_SHORT;
}

void LC_OSL_ScanLoad(void)
{
    if (LC_OSL_GetSelected() < 0)
    {
        CRASH("LC Meter for OSL_ScanShort called without OSL file selected");
    }

    WorkBuffMode = 0;
    int i;
    for (i = 0; i < LC_OSL_ENTRIES; i++)
    {
        //uint32_t oslCalFreqHz = GetLCMeasureFreq(i);
        uint32_t oslCalFreqHz = GetLCOSLFreq(i);

        if (oslCalFreqHz == 0)
            break;
        if (i == 0)
            DSP_Measure(oslCalFreqHz, 1, 0, LC_CAL_COUNT); //First run is fake to let the filter stabilize

        DSP_Measure(oslCalFreqHz, 1, 0, LC_CAL_COUNT);

        COMPLEX rx = DSP_MeasuredZ();
        COMPLEX gamma = OSL_GFromZ(rx, OSL_BASE_R0);

        lc_osl_data[i].gload = gamma;
    }
    GEN_SetMeasurementFreq(0);
    lc_cal_status |= LC_CAL_LOAD;
}

void LC_OSL_ScanOpen(void)
{
    if (LC_OSL_GetSelected() < 0)
    {
        CRASH("LC Meter for OSL_ScanShort called without OSL file selected");
    }

    int i;

    WorkBuffMode = 0;
    for (i = 0; i < LC_OSL_ENTRIES; i++)
    {
        //uint32_t oslCalFreqHz = GetLCMeasureFreq(i);
        uint32_t oslCalFreqHz = GetLCOSLFreq(i);

        if (oslCalFreqHz == 0)
            break;

        if (i == 0)
            DSP_Measure(oslCalFreqHz, 1, 0, LC_CAL_COUNT); //First run is fake to let the filter stabilize

        DSP_Measure(oslCalFreqHz, 1, 0, LC_CAL_COUNT);

        COMPLEX rx = DSP_MeasuredZ();
        COMPLEX gamma = OSL_GFromZ(rx, OSL_BASE_R0);

        lc_osl_data[i].gopen = gamma;
    }

    GEN_SetMeasurementFreq(0);
    lc_cal_status |= LC_CAL_OPEN;
}

const char* LC_OSL_GetSelectedName(void)
{
    static char fn[2];
    fn[0] = (char)(LC_OSL_GetSelected() + (int32_t)'A');
    fn[1] = '\0';
    return fn;
}

static void LC_OSL_StoreFile(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];

    WorkBuffMode = 0;
    //if ((-1 == OSL_GetSelected()) || (osl_file_status != OSL_FILE_VALID))
    //    return;
    sprintf(path, "%s/%s.lc", g_cfg_osldir, LC_OSL_GetSelectedName());
    f_mkdir(g_cfg_osldir);
    res = f_open(&fp, path, FA_WRITE | FA_CREATE_ALWAYS);
    if (FR_OK != res)
        CRASHF("Failed to open file %s for write: error %d", path, res);
    UINT bw;
    res = f_write(&fp, lc_osl_data, sizeof(*lc_osl_data) * LC_OSL_ENTRIES, &bw);
    if (FR_OK != res || bw != sizeof(*lc_osl_data) * LC_OSL_ENTRIES)
        CRASHF("Failed to write file %s: error %d", path, res);
    f_close(&fp);
    WorkBuffMode = 3;
}

int32_t LC_OSL_LoadFromFile(void)
{
    FRESULT res;
    FIL fp;
    TCHAR path[64];

    osl_lc_loaded = 0;
    lc_cal_status = 0;

    if (-1 == LC_OSL_GetSelected())
    {
        return -1;
    }

    //osl_file_loaded = OSL_GetSelected(); //It's OK here, at least we tried to load it

    sprintf(path, "%s/%s.lc", g_cfg_osldir, LC_OSL_GetSelectedName());
    res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
    if (FR_OK != res)
    {
        lc_cal_status = 0;
        return 1;
    }

    WorkBuffMode = 0;
    UINT br =  0;
    res = f_read(&fp, lc_osl_data, sizeof(*lc_osl_data) * LC_OSL_ENTRIES, &br);
    f_close(&fp);
    if (FR_OK != res || (sizeof(*lc_osl_data) * LC_OSL_ENTRIES != br))
    {
        lc_cal_status = 0;
        return 2;
    }
    lc_cal_status = 0x80;
    osl_lc_loaded = 1;
    WorkBuffMode = 3;

    return 0;
}

//Calculate OSL correction coefficients and write to flash in place of original values
void LC_OSL_Calculate(void)
{
    if (LC_OSL_GetSelected() < 0)
    {
        CRASH("LC Meter for OSL_ScanShort called without OSL file selected");
    }

    //ianlee
    float r = (float)CFG_GetParam(CFG_PARAM_OSL_RLOAD); //50ohm
    COMPLEX gammaLoad = (r - OSL_BASE_R0) / (r + OSL_BASE_R0) + 0.0fi;  //50 - 50 / 50 + 50 + i
    r = CFG_GetParam(CFG_PARAM_OSL_RSHORT);
    COMPLEX gammaShort = (r - OSL_BASE_R0) / (r + OSL_BASE_R0) + 0.0fi; //50 - 50 / 50 + 50 + i
    r = CFG_GetParam(CFG_PARAM_OSL_ROPEN);
    COMPLEX gammaOpen = (r - OSL_BASE_R0) / (r + OSL_BASE_R0) + 0.0fi;  //50 - 50 / 50 + 50 + i

    int i;
    for (i = 0; i < LC_OSL_ENTRIES; i++)
    {
        S_OSLDATA* pd = &lc_osl_data[i];
        COMPLEX result[3]; //[e00, e11, de]
        COMPLEX a12 = gammaShort * pd->gshort;  //adj gammashort
        COMPLEX a22 = gammaLoad * pd->gload;    //adj gammaLoad
        COMPLEX a32 = gammaOpen * pd->gopen;    //adj gammaOpen

        /*
        static const COMPLEX cmplus1 = 1.0f + 0.0fi;
        static const COMPLEX cmminus1 = -1.0f + 0.0fi;
        */
        COMPLEX a13 = cmminus1 * gammaShort;
        COMPLEX a23 = cmminus1 * gammaLoad;
        COMPLEX a33 = cmminus1 * gammaOpen;

        CramersRule( cmplus1, a12, a13, pd->gshort,
                     cmplus1, a22, a23, pd->gload,
                     cmplus1, a32, a33, pd->gopen,
                     result);

        pd->e00 = result[0];
        pd->e11 = result[1];
        pd->de = result[2];
    }

    LC_OSL_StoreFile();
}


void LC_OSL_Save(void)
{
    if (!(lc_cal_status & LC_CAL_SHORT && lc_cal_status & LC_CAL_LOAD && lc_cal_status & LC_CAL_OPEN))
        return;

    LC_OSL_Calculate();

    lc_cal_status = 0x80;
    osl_lc_loaded = 1;
}


//======================================================
//Calibration for LC
//------------------------------------------------------

int32_t LC_OSL_IsSelectedValid(void)
{
    if (-1 == LC_OSL_GetSelected() || lc_cal_status != 0x80)
        return 0;

    return 1;
}


//Correct measured G (vs OSL_BASE_R0) using selected OSL calibration file
static float complex LC_OSL_CorrectG(uint32_t fhz, float complex gMeasured)
{
    //if (OSL_GetSelected() >= 0 && osl_file_loaded != OSL_GetSelected()) //Reload OSL file if needed
    //    OSL_LoadFromFile();
    if (LC_OSL_GetSelected() < 0 || ! LC_OSL_IsSelectedValid())
    {
        return gMeasured;
    }

    int i, k=0;

    int lcIndex = GetLCOSLIndex(fhz);

    S_OSLDATA oslData;
    oslData = lc_osl_data[lcIndex];

    //At this point oslData contains correction structure for given frequency fhz
    COMPLEX gResult = gMeasured * oslData.e11 - oslData.de; //Denominator
    gResult = (gMeasured - oslData.e00) / _cnonz(gResult);
    return gResult;
}

float complex LC_OSL_CorrectZ(uint32_t fhz, float complex zMeasured)
{
    if (WorkBuffMode != 3)
    {
        return zMeasured;
    }

    COMPLEX g = OSL_GFromZ(zMeasured, OSL_BASE_R0);

    g = LC_OSL_CorrectG(fhz, g);

    if (crealf(g) > 1.0f)
        g = 1.0f + cimagf(g)*I;
    else if (crealf(g) < -1.0f)
        g = -1.0f + cimagf(g)*I;
    if (cimagf(g) > 1.0f)
        g = crealf(g) + 1.0f * I;
    else if (cimagf(g) < -1.0f)
        g = crealf(g) - 1.0f * I;

    g = OSL_ZFromG(g, OSL_BASE_R0);
    return g;
}


//2.4 : after USB Transfer the computer may have changed the calibration files: read them again
void OSL_ReloadAll(void)
{
    int tx = osl_tx_loaded, lc = osl_lc_loaded;
    OSL_NamesInvalidate(); //2.4.2 : names.txt may have changed too
    osl_file_loaded = -1;
    OSL_LoadErrCorr();
    OSL_Select(CFG_GetParam(CFG_PARAM_OSL_SELECTED));
    if (tx)
        OSL_LoadTXCorr();
    if (lc)
        LC_OSL_LoadFromFile();
}

//2.4 : date of the |S21| calibration file, 0 if there is none
int OSL_TXCorrDate(char *s)
{
    FILINFO fi;
    TCHAR path[64];
    sprintf(path, "%s/txcorr.osl", g_cfg_osldir);
    if (f_stat(path, &fi) != FR_OK)
        return 0;
    sprintf(s, "%04u-%02u-%02u %02u:%02u", (fi.fdate >> 9) + 1980, (fi.fdate >> 5) & 15, fi.fdate & 31,
            fi.ftime >> 11, (fi.ftime >> 5) & 63);
    return 1;
}

//=====================================================================
//2.4.2 : named OSL profiles
// - names of the slots A..P in /aa/osl/names.txt ("A=RG58 1M"), editable on a computer
// - X.inf next to each X.osl: hardware calibration hash and band, written with the file
// - delete / copy of a slot, backup of the whole /aa/osl folder to /aa/oslbak/BAKnn
// The .osl files themselves are unchanged: other firmwares can still read them.
//---------------------------------------------------------------------
static char osl_names[MAX_OSLFILES][OSL_NAME_LEN + 1];
static int osl_names_loaded = 0;
static const char *osl_bakdir = "/aa/oslbak";

static void OSL_NameClean(char *dst, const char *src)
{
    int n = 0;
    while (*src == ' ' || *src == '\t')
        src++;
    while (*src && *src != '\r' && *src != '\n' && n < OSL_NAME_LEN)
    {
        char c = *src++;
        if (c < 32 || c > 126 || c == '"' || c == '\\')
            c = '_';
        dst[n++] = c;
    }
    while (n > 0 && dst[n - 1] == ' ')
        n--;
    dst[n] = 0;
}

static int OSL_RemoveFile(const char *path)
{
    FRESULT res = f_unlink(path);
    return res == FR_OK || res == FR_NO_FILE;
}

static void OSL_NamesLoad(void)
{
    static char buf[1024];
    TCHAR path[64];
    FIL fp;
    UINT br = 0;
    memset(osl_names, 0, sizeof(osl_names));
    sprintf(path, "%s/names.txt", g_cfg_osldir);
    FRESULT res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
    osl_names_loaded = res == FR_NO_FILE || res == FR_NO_PATH;
    if (res != FR_OK)
        return;
    res = f_read(&fp, buf, sizeof(buf) - 1, &br);
    if (f_close(&fp) != FR_OK || res != FR_OK)
        return;
    osl_names_loaded = 1;
    buf[br] = 0;
    char *p = buf;
    while (*p)
    {
        char *line = p;
        while (*p && *p != '\n')
            p++;
        if (*p)
            *p++ = 0;
        char c = line[0];
        if (c >= 'a' && c <= 'p')
            c -= 'a' - 'A';
        if (c >= 'A' && c < 'A' + MAX_OSLFILES && line[1] == '=')
            OSL_NameClean(osl_names[c - 'A'], line + 2);
    }
}

static void OSL_NamesInvalidate(void)
{
    osl_names_loaded = 0;
}

const char *OSL_GetSlotName(int i)
{
    if (i < 0 || i >= MAX_OSLFILES)
        return "";
    if (!osl_names_loaded)
        OSL_NamesLoad();
    return osl_names[i];
}

static int OSL_NamesStore(void)
{
    char line[OSL_NAME_LEN + 8];
    TCHAR path[64];
    FIL fp;
    UINT bw;
    f_mkdir("/aa");
    f_mkdir(g_cfg_osldir);
    TCHAR tmp[64], old[64];
    sprintf(path, "%s/names.txt", g_cfg_osldir);
    sprintf(tmp, "%s/names.tmp", g_cfg_osldir);
    sprintf(old, "%s/names.old", g_cfg_osldir);
    if (f_open(&fp, tmp, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return 0;
    static const char hdr[] = "# Names of the OSL calibration files A to P (A.osl ...), one per line: A=NAME\r\n";
    int ok = f_write(&fp, hdr, sizeof(hdr) - 1, &bw) == FR_OK && bw == sizeof(hdr) - 1;
    for (int i = 0; i < MAX_OSLFILES; i++)
    {
        if (!osl_names[i][0])
            continue;
        sprintf(line, "%c=%s\r\n", 'A' + i, osl_names[i]);
        if (f_write(&fp, line, strlen(line), &bw) != FR_OK || bw != strlen(line))
        {
            ok = 0;
            break;
        }
    }
    if (f_close(&fp) != FR_OK || !ok)
    {
        f_unlink(tmp);
        return 0;
    }
    //FatFs ne remplace pas un fichier existant.
    FRESULT res = f_stat(path, NULL);
    if (res != FR_OK && res != FR_NO_FILE)
        return 0;
    int exists = res == FR_OK;
    if (exists && (!OSL_RemoveFile(old) || f_rename(path, old) != FR_OK))
        return 0;
    if (f_rename(tmp, path) != FR_OK)
    {
        if (exists) f_rename(old, path);
        return 0;
    }
    return !exists || OSL_RemoveFile(old);
}

int OSL_SetSlotName(int i, const char *name)
{
    if (i < 0 || i >= MAX_OSLFILES)
        return 0;
    if (!osl_names_loaded)
        OSL_NamesLoad();
    if (!osl_names_loaded)
        return 0;
    OSL_NameClean(osl_names[i], name);
    if (OSL_NamesStore())
        return 1;
    OSL_NamesInvalidate();
    return 0;
}

//X.inf : what the calibration was made with
static void OSL_WriteInf(int i)
{
    TCHAR path[64];
    FIL fp;
    UINT bw;
    char buf[128];
    sprintf(path, "%s/%c.inf", g_cfg_osldir, 'A' + i);
    if (f_open(&fp, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return;
    sprintf(buf, "hw=%08lx fmin=%lu fmax=%lu n=%lu fw=%s load=%lu\r\n", (unsigned long)OSL_ErrCorrHash(),
            (unsigned long)CFG_GetParam(CFG_PARAM_BAND_FMIN), (unsigned long)CFG_GetParam(CFG_PARAM_BAND_FMAX),
            (unsigned long)OSL_NUM_VALID_ENTRIES, AAVERSION_CECV, (unsigned long)CFG_GetParam(CFG_PARAM_OSL_RLOAD));
    f_write(&fp, buf, strlen(buf), &bw);
    f_close(&fp);
}

//State of a slot: OSL_SLOT_EMPTY, _OK, _OTHERHW (made with another HW calibration),
//_OTHERCFG (other band or file too short), _NOINFO (no X.inf: older firmware). date: "YYYY-MM-DD" or ""
int OSL_SlotState(int i, char *date)
{
    TCHAR path[64];
    FILINFO fi;
    FIL fp;
    char buf[128];
    UINT br = 0;
    if (date)
        date[0] = 0;
    if (i < 0 || i >= MAX_OSLFILES)
        return OSL_SLOT_EMPTY;
    sprintf(path, "%s/%c.osl", g_cfg_osldir, 'A' + i);
    if (f_stat(path, &fi) != FR_OK)
        return OSL_SLOT_EMPTY;
    if (date && fi.fdate)
        sprintf(date, "%04u-%02u-%02u", (fi.fdate >> 9) + 1980, (fi.fdate >> 5) & 15, fi.fdate & 31);
    if (fi.fsize < sizeof(S_OSLDATA) * OSL_NUM_VALID_ENTRIES)
        return OSL_SLOT_OTHERCFG;
    sprintf(path, "%s/%c.inf", g_cfg_osldir, 'A' + i);
    FRESULT res = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
    if (res == FR_NO_FILE)
        return OSL_SLOT_NOINFO;
    if (res != FR_OK)
        return OSL_SLOT_OTHERCFG;
    memset(buf, 0, sizeof(buf));
    res = f_read(&fp, buf, sizeof(buf) - 1, &br);
    unsigned long h, fmin, fmax, n;
    if (f_close(&fp) != FR_OK || res != FR_OK ||
        sscanf(buf, "hw=%lx fmin=%lu fmax=%lu n=%lu", &h, &fmin, &fmax, &n) != 4 ||
        fmin != CFG_GetParam(CFG_PARAM_BAND_FMIN) ||
        fmax != CFG_GetParam(CFG_PARAM_BAND_FMAX) || n != OSL_NUM_VALID_ENTRIES)
        return OSL_SLOT_OTHERCFG;
    if ((uint32_t)h != OSL_ErrCorrHash())
        return OSL_SLOT_OTHERHW;
    return OSL_SLOT_OK;
}

int OSL_SlotDelete(int i)
{
    TCHAR path[64];
    if (i < 0 || i >= MAX_OSLFILES)
        return 0;
    sprintf(path, "%s/%c.osl", g_cfg_osldir, 'A' + i);
    if (!OSL_RemoveFile(path))
        return 0;
    sprintf(path, "%s/%c.inf", g_cfg_osldir, 'A' + i);
    int ok = OSL_RemoveFile(path) && OSL_SetSlotName(i, "");
    if (i == OSL_GetSelected())
        OSL_LoadFromFile();
    return ok;
}

int OSL_SlotCopy(int src, int dst)
{
    TCHAR s[64], d[64];
    if (src < 0 || src >= MAX_OSLFILES || dst < 0 || dst >= MAX_OSLFILES || src == dst)
        return 0;
    sprintf(s, "%s/%c.osl", g_cfg_osldir, 'A' + src);
    sprintf(d, "%s/%c.osl", g_cfg_osldir, 'A' + dst);
    char name[OSL_NAME_LEN + 1];
    strcpy(name, OSL_GetSlotName(src));
    if (!osl_names_loaded)
        return 0;
    int ok = OSL_CopyFile(s, d);
    if (ok)
    {
        sprintf(s, "%s/%c.inf", g_cfg_osldir, 'A' + src);
        sprintf(d, "%s/%c.inf", g_cfg_osldir, 'A' + dst);
        FRESULT res = f_stat(s, NULL);
        ok = res == FR_NO_FILE ? OSL_RemoveFile(d) : res == FR_OK && OSL_CopyFile(s, d);
    }
    if (dst == OSL_GetSelected())
        OSL_LoadFromFile();
    return ok && OSL_SetSlotName(dst, name);
}

//Sans destination, lire chaque fichier jusqu'au bout avant restauration.
static int OSL_CopyDir(const char *src, const char *dst)
{
    DIR dir;
    FILINFO fno;
    TCHAR s[64], d[64];
    int n = 0;
    FRESULT res;
    if (f_opendir(&dir, src) != FR_OK)
        return -1;
    while ((res = f_readdir(&dir, &fno)) == FR_OK && fno.fname[0])
    {
        if (fno.fattrib & AM_DIR)
            continue;
        sprintf(s, "%s/%s", src, fno.fname);
        if (dst) sprintf(d, "%s/%s", dst, fno.fname);
        if (!OSL_CopyFile(s, dst ? d : NULL))
        {
            n = -1;
            break;
        }
        if (fno.fsize) n++;
    }
    return f_closedir(&dir) == FR_OK && res == FR_OK ? n : -1;
}

//Les sauvegardes couvrent tous les fichiers, sans les sous-dossiers.
static int OSL_ClearDir(const char *path)
{
    DIR dir;
    FILINFO fi;
    TCHAR file[64];
    FRESULT res = f_opendir(&dir, path);
    if (res != FR_OK)
        return 0;
    while ((res = f_readdir(&dir, &fi)) == FR_OK && fi.fname[0])
    {
        if (fi.fattrib & AM_DIR)
            continue;
        //la copie d'usine de la calibration matérielle n'est jamais effacée
        if (strcasecmp(fi.fname, "errfact.osl") == 0)
            continue;
        sprintf(file, "%s/%s", path, fi.fname);
        res = f_unlink(file);
        if (res != FR_OK)
            break;
    }
    return f_closedir(&dir) == FR_OK && res == FR_OK;
}

//Saves the whole calibration folder to /aa/oslbak/BAKnn. Returns nn (1..99), 0 on error, -1 if full
int OSL_BackupAll(void)
{
    TCHAR path[64];
    int num;
    f_mkdir("/aa");
    f_mkdir(osl_bakdir);
    for (num = 1; num < 100; num++)
    {
        sprintf(path, "%s/BAK%02d", osl_bakdir, num);
        if (!OSL_FileExists(path))
            break;
    }
    if (num >= 100)
        return -1;
    TCHAR tmp[64];
    sprintf(tmp, "%s/TMPBAK", osl_bakdir);
    FRESULT res = f_mkdir(tmp);
    if (res != FR_OK && (res != FR_EXIST || !OSL_ClearDir(tmp)))
        return 0;
    if (OSL_CopyDir(g_cfg_osldir, tmp) <= 0 || f_rename(tmp, path) != FR_OK)
        return 0;
    return num;
}

//Lists the backups, newest (highest number) first. nums[k], dates[k] "YYYY-MM-DD HH:MM"
int OSL_BackupList(int *nums, char (*dates)[20], int max)
{
    DIR dir;
    FILINFO fno;
    int n = 0;
    if (f_opendir(&dir, osl_bakdir) != FR_OK)
        return 0;
    while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0])
    {
        int v;
        if (!(fno.fattrib & AM_DIR) || strncmp(fno.fname, "BAK", 3) != 0 || sscanf(fno.fname + 3, "%d", &v) != 1)
            continue;
        //insert sorted, highest number first, keep the max newest
        int k = n;
        while (k > 0 && nums[k - 1] < v)
            k--;
        if (k >= max)
            continue;
        int last = (n < max) ? n : max - 1;
        for (int j = last; j > k; j--)
        {
            nums[j] = nums[j - 1];
            strcpy(dates[j], dates[j - 1]);
        }
        nums[k] = v;
        if (fno.fdate)
            sprintf(dates[k], "%04u-%02u-%02u %02u:%02u", (fno.fdate >> 9) + 1980, (fno.fdate >> 5) & 15, fno.fdate & 31,
                    fno.ftime >> 11, (fno.ftime >> 5) & 63);
        else
            strcpy(dates[k], "no date");
        if (n < max)
            n++;
    }
    f_closedir(&dir);
    return n;
}

//0 : sauvegarde inutilisable, -1 : dossier potentiellement incomplet.
int OSL_BackupRestore(int num)
{
    TCHAR path[64];
    if (num < 1 || num > 99)
        return 0;
    sprintf(path, "%s/BAK%02d", osl_bakdir, num);
    int n = OSL_CopyDir(path, NULL);
    if (n <= 0)
        return 0;
    int ok = OSL_ClearDir(g_cfg_osldir) && OSL_CopyDir(path, g_cfg_osldir) == n;
    OSL_ReloadAll();
    return ok ? 1 : -1;
}
