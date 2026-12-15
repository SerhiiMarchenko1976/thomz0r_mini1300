#include "config.h"
#include "help.h" //2.3
#include "uitheme.h"
#include "ff.h"
#include "crash.h"
#include "gen.h"
#include <string.h>

//Bit copy between float and uint32_t without breaking strict aliasing rules
static inline uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, sizeof(u)); return u; }
static inline float u2f(uint32_t u) { float f; memcpy(&f, &u, sizeof(f)); return f; }
#include <stdint.h>

static uint32_t g_cfg_array[CFG_NUM_PARAMS] = { 0 };
static uint32_t g_cfg_def[CFG_NUM_PARAMS] = { 0 }; //2.4 : valeurs par défaut (usine)
const char *g_aa_dir = "/aa";
static const char *g_cfg_dir = "/aa/config";
static const char *g_cfg_fpath = "/aa/config/config.bin";
const char *g_cfg_osldir = "/aa/osl";
static uint32_t resetRequired = 0;
 uint8_t ColourSelection;
 bool FatLines;
 int BeepOn1;
 uint32_t rqExit;
 uint32_t BackGrColor;
 uint32_t CurvColor;
 uint32_t TextColor;
 uint32_t Color1;
 uint32_t Color2;
 uint32_t Color3;
 uint32_t Color4;
 uint32_t Color5;

typedef enum
{
    CFG_PARAM_T_U8,  //8-bit unsigned
    CFG_PARAM_T_U16, //16-bit unsigned
    CFG_PARAM_T_U32, //32-bit unsigned
    CFG_PARAM_T_S8,  //8-bit signed
    CFG_PARAM_T_S16, //16-bit signed
    CFG_PARAM_T_S32, //32-bit signed
    CFG_PARAM_T_F32, //32-bit float
    CFG_PARAM_T_CH,  //char**[]
} CFG_PARAM_TYPE_t;

typedef struct
{
    CFG_PARAM_t id;                    //ID of the configuration parameter, see CFG_PARAM_t
    const char *idstring;              //Short parameter name to be displayed
    uint32_t nvalues;                  //Number of values in allowed values array. Can be 0 if not relevant.
    const int32_t *values;             //Array of integer values that can be selected for parameter. Length is specified in .values
    const char **strvalues;            //Array of alternative string representations for values that can be selected for parameter. Length of the array must be in .values
    CFG_PARAM_TYPE_t type;             //Parameter value type, see CFG_PARAM_TYPE_t
    const char *dstring;               //Detailed description of the parameter
    uint32_t repeatdelay;              //Nonzero if continuous tap of value should be detected. Number of ms to sleep between callbacks
    uint32_t (*isvalid)(void);         //Optional callback that can be defined. This function should return zero if parameter should not be displayed.
    uint32_t resetRequired;            //Nonzero if reset is required to apply parameter
} CFG_CHANGEABLE_PARAM_DESCR_t;

//Integer array macro
#define CFG_IARR(...) (const int32_t[]){__VA_ARGS__}
//Character array macro
#define CFG_SARR(...) (const char*[]){__VA_ARGS__}
//Float array macro
#define CFG_FARR(...) (const float[]){__VA_ARGS__}

/*
//Callback that returns nonzero if Si5351 frequency synthesizer is selected
static uint32_t isSi5351(void)
{
    return (uint32_t)(CFG_SYNTH_SI5351 == CFG_GetParam(CFG_PARAM_SYNTH_TYPE));
}

//Callback that returns nonzero if ADF4350 frequency synthesizer is selected
static uint32_t isADF4350(void)
{
    return (uint32_t)(CFG_SYNTH_ADF4350 == CFG_GetParam(CFG_PARAM_SYNTH_TYPE));
}

//Callback that returns nonzero if ADF4351 frequency synthesizer is selected
static uint32_t isADF4351(void)
{
    return (uint32_t)(CFG_SYNTH_ADF4351 == CFG_GetParam(CFG_PARAM_SYNTH_TYPE));
}
*/

static uint32_t isShowHidden(void)
{
    return 1 == CFG_GetParam(CFG_PARAM_SHOW_HIDDEN);
}

static uint32_t isShowHiddenSi(void)
{
    //return (1 == CFG_GetParam(CFG_PARAM_SHOW_HIDDEN)) && (CFG_SYNTH_SI5351 == CFG_GetParam(CFG_PARAM_SYNTH_TYPE));
    return (1 == CFG_GetParam(CFG_PARAM_SHOW_HIDDEN));
}
//Array of user changeable parameters descriptors
static const CFG_CHANGEABLE_PARAM_DESCR_t cfg_ch_descr_table[] =
{
    {
        .id = CFG_PARAM_OSL_SELECTED,
        .idstring = "OSL_SELECTED",
        .nvalues = 17,
        .values = CFG_IARR(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, -1),
        .strvalues = CFG_SARR("A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","None"),
        .type = CFG_PARAM_T_S32,
        .dstring = "Selected OSL file"
    },

/*
    {
        .id = CFG_PARAM_SYNTH_TYPE,
        .idstring = "SYNTH_TYPE",
        .nvalues = 4,
        .values = CFG_IARR(CFG_SYNTH_SI5351, CFG_SYNTH_ADF4350, CFG_SYNTH_ADF4351, CFG_SYNTH_SI5338A),
        .strvalues = CFG_SARR("Si5351A", "2x ADF4350", "2x ADF4351", "Si5338A"),
        .type = CFG_PARAM_T_U32,
        .dstring = "Frequency synthesizer type used.",
        .isvalid = isShowHidden,
        .resetRequired = 1,
    },
*/
    {
        .id = CFG_PARAM_R0,
        .idstring = "Z0",
        .nvalues = 6,
        .values = CFG_IARR(28, 50, 75, 100, 150, 300),
        .type = CFG_PARAM_T_U32,
        .dstring = "Selected base impedance (Z0) for Smith Chart and VSWR"
    },
    {
        .id = CFG_PARAM_SI5351_XTAL_FREQ,
        .idstring = "SI5351_XTAL_FREQ",
        .nvalues = 6,
        .values = CFG_IARR(25000000ul, 26000000ul, 27000000ul, 30000000ul, 32000000ul, 33000000ul ),
        .type = CFG_PARAM_T_U32,
        .dstring = "Si5351 XTAL frequency, Hz",
        .isvalid = isShowHiddenSi,
    },
    {
        .id = CFG_PARAM_SI5351_BUS_BASE_ADDR,
        .idstring = "SI5351_BUS_BASE_ADDR",
        .nvalues = 4,
        .values = CFG_IARR( 0x00,  0xC0, 0xC4, 0xCE),
        .strvalues = CFG_SARR("Autodetect", "C0h", "C4h", "CEh"),
        .type = CFG_PARAM_T_U8,
        .dstring = "Si5351 i2c bus base address (default C0h)",
        .isvalid = isShowHiddenSi,
    },
    {
        .id = CFG_PARAM_SI5351_CORR,
        .idstring = "SI5351_CORR",
        .type = CFG_PARAM_T_S16,
        .dstring = "Si5351 XTAL frequency correction, Hz",
        .isvalid = isShowHiddenSi,
        .repeatdelay = 2,   // Modifed for more speed adjust
    },
    {
        .id = CFG_PARAM_SI5351_MAX_FREQ,
        .idstring = "SI5351_MAX_FREQ",
        .type = CFG_PARAM_T_U32,
        .nvalues = 6,// was 2
        .strvalues = CFG_SARR("160 MHz", "200 MHz", "260 MHz", "270 MHz", "280 MHz", "290 MHz"),
        .values = CFG_IARR(160000000ul, 200000000ul, 260000000ul, 270000000ul, 280000000ul, 290000000ul),
        .dstring = "Maximum frequency that Si5351 can output (160/200/270/280/290 MHz)",
        .isvalid = isShowHiddenSi,
    },
    {
        .id = CFG_PARAM_SI5351_CAPS,
        .idstring = "SI5351_CAPS",
        .type = CFG_PARAM_T_U8,
        .nvalues = 3,
        .strvalues = CFG_SARR("6 pF", "8 pF", "10 pF"),
        .values = CFG_IARR(1, 2, 3),
        .dstring = "Crystal Internal Load Capacitance. Recalibrate F if changed.",
        .isvalid = isShowHiddenSi,
        .resetRequired = 1
    },
    {
        .id = CFG_PARAM_OSL_RLOAD,
        .idstring = "OSL_RLOAD",
        .nvalues = 4,
        .values = CFG_IARR(50, 75, 100, 150),
        .type = CFG_PARAM_T_U32,
        .dstring = "LOAD R for OSL calibration, Ohm"
    },
    {
        .id = CFG_PARAM_OSL_RSHORT,
        .idstring = "OSL_RSHORT",
        .nvalues = 3,
        .values = CFG_IARR(0, 5, 10),
        .type = CFG_PARAM_T_U32,
        .dstring = "SHORT R for OSL calibration, Ohm"
    },
    {
        .id = CFG_PARAM_OSL_ROPEN,
        .idstring = "OSL_ROPEN",
        .nvalues = 6,
        .values = CFG_IARR(    300,   333,   500,   750,   1000,   999999),
        .strvalues = CFG_SARR("300", "333", "500", "750", "1000", "Open"),
        .type = CFG_PARAM_T_U32,
        .dstring = "OPEN R for OSL calibration, Ohm"
    },
    {
        .id = CFG_PARAM_OSL_NSCANS,
        .idstring = "OSL_NSCANS",
        .nvalues = 7,
        .values = CFG_IARR(1, 3, 5, 7, 9, 11, 15),
        .type = CFG_PARAM_T_U32,
        .dstring = "Number of scans to average during OSL calibration at each F"
    },
    {
        .id = CFG_PARAM_MEAS_NSCANS,
        .idstring = "MEAS_NSCANS",
        .nvalues = 7,
        .values = CFG_IARR(1, 3, 5, 7, 9, 11, 15),
        .type = CFG_PARAM_T_U32,
        .dstring = "Number of scans to average in measurement window"
    },
    {
        .id = CFG_PARAM_PAN_NSCANS,
        .idstring = "PAN_NSCANS",
        .nvalues = 7,
        .values = CFG_IARR(1, 3, 5, 7, 9, 11, 15),
        .type = CFG_PARAM_T_U32,
        .dstring = "Number of scans to average in panoramic window"
    },

    {
        .id = CFG_PARAM_PAN_AUTOSPEED,
        .idstring = "PAN AUTO SPEED",
        .nvalues = 7,
        .values = CFG_IARR(4, 8, 10, 12, 14, 16, 20),
        .type = CFG_PARAM_T_U32,
        .dstring = "Automatic measuring speed in panoramic"
    },
    {
        .id = CFG_PARAM_S21_AUTOSPEED,
        .idstring = "S21 AUTO SPEED",
        .nvalues = 7,
        .values = CFG_IARR(4, 8, 10, 12, 14, 16, 20),
        .type = CFG_PARAM_T_U32,
        .dstring = "Automatic measuring speed in VNA |S21| Gain"
    },
    {
        .id = CFG_PARAM_LIN_ATTENUATION,
        .idstring = "LIN_ATTENUATION",
        .nvalues = 11,
        .values = CFG_IARR(0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30),
        .type = CFG_PARAM_T_U8,
        .dstring = "Linear audio inputs attenuation, dB. Requires reset.",
        .isvalid = isShowHidden,
        .resetRequired = 1
    },
    {
        .id = CFG_PARAM_BRIDGE_RM,
        .idstring = "BRIDGE_RM",
        .nvalues = 4,
        .values = (int32_t*)CFG_FARR(1.f, 2.f, 5.1f, 10.f),
        .type = CFG_PARAM_T_F32,
        .dstring = "Bridge Rm value, Ohm",
        .isvalid = isShowHidden
    },
    {
        .id = CFG_PARAM_BRIDGE_RADD,
        .idstring = "BRIDGE_RADD",
        .nvalues = 7,
        .values = (int32_t*)CFG_FARR(33.f, 51.f, 75.f, 100.f, 120.f, 150.f, 200.f),
        .type = CFG_PARAM_T_F32,
        .dstring = "Bridge Radd value, Ohm",
        .isvalid = isShowHidden
    },
    {
        .id = CFG_PARAM_PAN_CENTER_F,
        .idstring = "PAN_CENTER_F",
        .nvalues = 2,
        .values = CFG_IARR(0, 1),
        .strvalues = CFG_SARR("Start F", "Center F"),
        .type = CFG_PARAM_T_U32,
        .dstring = "Select setting start or center F in panoramic window."
    },
    {
        .id = CFG_PARAM_COM_PORT,
        .idstring = "COM_PORT",
        .nvalues = 2,
        .values = CFG_IARR(COM1, COM2),
        .strvalues = CFG_SARR("COM1 (ST-Link)", "COM2 (on the shield)"),
        .type = CFG_PARAM_T_U32,
        .dstring = "Select serial port to be used for remote control. Requires reset.",
        .isvalid = isShowHidden,
        .resetRequired = 1
    },
    {
        .id = CFG_PARAM_COM_SPEED,
        .idstring = "COM_SPEED",
        .nvalues = 5,
        .values = CFG_IARR(9600, 19200, 38400, 57600, 115200),
        .type = CFG_PARAM_T_U32,
        .dstring = "Serial port baudrate. Requires reset.",
        .isvalid = isShowHidden,
        .resetRequired = 1
    },
    {
        .id = CFG_PARAM_LOWPWR_TIME,
        .idstring = "LOW POWER TIMER",
        .nvalues = 6,
        .values = CFG_IARR(0, 30000, 60000, 120000, 180000, 300000),
        .strvalues = CFG_SARR("Off", "30s", "1 min", "2 min", "3 min", "5 min"),
        .type = CFG_PARAM_T_U32,
        .dstring = "Enter low power mode (display off) after this period of inactivity. Tap to wake up."
    },
    {
        .id = CFG_PARAM_S11_SHOW,
        .idstring = "S11_GRAPH_SHOW",
        .type = CFG_PARAM_T_U32,
        .nvalues = 2,
        .values = CFG_IARR(    0,     1),
        .strvalues = CFG_SARR("No", "Yes"),
        .dstring = "Set to Yes to show S11 graph in the panoramic window",
    },
    {
        .id = CFG_PARAM_S1P_TYPE,
        .idstring = "S1P FILE TYPE",
        .type = CFG_PARAM_T_U32,
        .nvalues = 3,
        .values = CFG_IARR(CFG_S1P_TYPE_S_MA, CFG_S1P_TYPE_S_RI, CFG_S1P_TYPE_Z_RI),
        .strvalues = CFG_SARR("S MA R 50", "S RI R 50", "Z RI R 50"),
        .dstring = "Touchstone S1P file type saved with screenshot. Default is S MA R 50.",
    },
    {
        .id = CFG_PARAM_BAND_FMIN,
        .idstring = "BAND_FMIN",
        .type = CFG_PARAM_T_U32,
        .nvalues = 5,// ** WK **
        .values = CFG_IARR(100000ul, 200000ul, 300000ul, 400000ul, 500000ul),// ** WK **
        .strvalues = CFG_SARR("100 kHz", "200 kHz*", "300 kHz*", "400 kHz*", "500 kHz*"),// ** WK **
        .isvalid = isShowHidden,
        .dstring = "Lower frequency band limit. If changed, full recalibration is required.",
        .resetRequired = 1
    },
    {
        .id = CFG_PARAM_BAND_FMAX,
        .idstring = "BAND_FMAX",
        .type = CFG_PARAM_T_U32,
        .nvalues = 16,// ** WK **
        .values = CFG_IARR(150000000ul, 200000000ul, 300000000ul, 450000000ul, 480000000ul, 500000000ul, 550000000ul,\
                            590000000ul, 600000000ul, 810000000ul, 870000000ul, 1000000000ul, 1300000000ul, 1350000000ul, 1400000000ul, 1450000000ul),// ** WK **
        .strvalues = CFG_SARR("150 MHz", "200 MHz*", "300 MHz*", "450 MHz*", "480 MHz*", "500 MHz*", "550 MHz*",\
                              "590 MHz*","600 MHz*","810 MHz*","870 MHz*","1000 MHz*","1300 MHz*","1350 MHz*","1400 MHz*","1450 MHz*"),// ** WK **
        .isvalid = isShowHidden,
        .dstring = "Upper frequency band limit. If changed, full recalibration is required.",
        .resetRequired = 1
    },
    {
        .id = CFG_PARAM_SCREENSHOT_FORMAT,
        .idstring = "SCREENSHOT_FORMAT",
        .type = CFG_PARAM_T_U32,
        .nvalues = 2,
        .values = CFG_IARR(0, 1),
        .strvalues = CFG_SARR("BMP", "PNG"),
        .isvalid = isShowHidden,
        .dstring = "Screenshot file format",
    },
    {
        .id = CFG_PARAM_TDR_VF,
        .idstring = "TDR Vf",
        .dstring = "Velocity factor for TDR, percent (1..100)",
        .type = CFG_PARAM_T_U8,
        .repeatdelay = 100,
    },
    {
        .id = CFG_PARAM_CABLE_LEN_CM,
        .idstring = "CABLE_LEN",
        .nvalues = 31,
        .values = CFG_IARR(0, 5, 10, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100, 120, 150, 200, 250, 300, 400,
                           500, 600, 700, 800, 900, 1000, 1200, 1500, 2000, 2500, 3000),
        .type = CFG_PARAM_T_U32,
        .dstring = "Coax length (cm) removed from measurements, uses TDR Vf. 0 = off",
    },
    {
        .id = CFG_PARAM_SHOW_HIDDEN,
        .idstring = "SHOW_HIDDEN",
        .type = CFG_PARAM_T_U32,
        .nvalues = 2,
        .values = CFG_IARR(0, 1),
        .strvalues = CFG_SARR("No", "Yes"),
        .dstring = "Show hidden menu parameters.",
    },
};

static const uint32_t cfg_ch_descr_table_num = sizeof(cfg_ch_descr_table) / sizeof(CFG_CHANGEABLE_PARAM_DESCR_t);

//changed by wk
/*
void CFG_Init_additions(void){// wk 21.01.2019
    CFG_SetParam(CFG_PARAM_BAND_FMIN, 100000ul);
    CFG_SetParam(CFG_PARAM_BAND_FMAX, 1300000000ul); //2.4 : le Mini1300 monte à 1300 MHz (était 600)
    CFG_SetParam(CFG_PARAM_SI5351_MAX_FREQ, 200000000ul);
    CFG_SetParam(CFG_PARAM_SI5351_CAPS, 3);
    CFG_SetParam(CFG_PARAM_TDR_VF, 66);
    CFG_SetParam(CFG_PARAM_MULTI_F1, 3600000);
    CFG_SetParam(CFG_PARAM_MULTI_BW1, 100000);
    CFG_SetParam(CFG_PARAM_Volt_max_Display, 4200); //2.3 : 4,20 V (Li-ion chargé)
    CFG_SetParam(CFG_PARAM_Volt_min_Display, 3300); //2.4 : LiPo vide vers 3,3 V (était 3,10)
    CFG_SetParam(CFG_PARAM_Daylight,0);              // Daylight (1)  Inhouse  (0)
    CFG_SetParam(CFG_PARAM_Fatlines,0);              // Fat Lines (1) Thin Lines (0)
    CFG_SetParam(CFG_PARAM_BeepOn,1);                // Beep on (1) Beep off (0)
    CFG_SetParam(CFG_PARAM_Date,20180919);           // Date yyyymmdd
    CFG_SetParam(CFG_PARAM_Time,1930);
}
*/


//CFG module initialization
void CFG_Init(void)
{
    //Set defaults for all parameters
    CFG_SetParam(CFG_PARAM_VERSION, *(uint32_t*)AAVERSION);
    CFG_SetParam(CFG_PARAM_PAN_F1, 14000000ul);
    CFG_SetParam(CFG_PARAM_PAN_SPAN, 1ul);
    CFG_SetParam(CFG_PARAM_MEAS_F, 14000000ul);
    CFG_SetParam(CFG_PARAM_SYNTH_TYPE, 0);
    CFG_SetParam(CFG_PARAM_SI5351_XTAL_FREQ, 27000000ul);
    CFG_SetParam(CFG_PARAM_SI5351_BUS_BASE_ADDR, 0xC0); // wk 22.01.2019  (Changed Default value)
    CFG_SetParam(CFG_PARAM_SI5351_CORR, 0);
    CFG_SetParam(CFG_PARAM_OSL_SELECTED, 0ul);// wk 21.01.2019
    CFG_SetParam(CFG_PARAM_R0, 50);
    CFG_SetParam(CFG_PARAM_OSL_RLOAD, 50);
    CFG_SetParam(CFG_PARAM_OSL_RSHORT, 0);      //2.2-2: standard kit (short 0, load 50, open)
    CFG_SetParam(CFG_PARAM_OSL_ROPEN, 999999);
    CFG_SetParam(CFG_PARAM_OSL_NSCANS, 1);
    CFG_SetParam(CFG_PARAM_MEAS_NSCANS, 1);
    CFG_SetParam(CFG_PARAM_PAN_NSCANS, 1);
    CFG_SetParam(CFG_PARAM_LIN_ATTENUATION, 6);
    CFG_SetParam(CFG_PARAM_F_LO_DIV_BY_TWO, 0);
    CFG_SetParam(CFG_PARAM_GEN_F, 14000000ul);
    CFG_SetParam(CFG_PARAM_PAN_CENTER_F, 0);
    float tmp = 5.1f;
    CFG_SetParam(CFG_PARAM_BRIDGE_RM, f2u(tmp));
    tmp = 200.f;
    CFG_SetParam(CFG_PARAM_BRIDGE_RADD, f2u(tmp));
    tmp = 51.f;
    CFG_SetParam(CFG_PARAM_BRIDGE_RLOAD, f2u(tmp));
    CFG_SetParam(CFG_PARAM_COM_PORT, COM1);
    CFG_SetParam(CFG_PARAM_COM_SPEED, 38400);
    CFG_SetParam(CFG_PARAM_LOWPWR_TIME, 0);
    CFG_SetParam(CFG_PARAM_3RD_HARMONIC_ENABLED, 0);
    CFG_SetParam(CFG_PARAM_S11_SHOW, 1);
    CFG_SetParam(CFG_PARAM_S1P_TYPE, 0);
    CFG_SetParam(CFG_PARAM_SHOW_HIDDEN, 0);
    CFG_SetParam(CFG_PARAM_SCREENSHOT_FORMAT, 0);

    CFG_SetParam(CFG_PARAM_BAND_FMIN, 100000ul);
    CFG_SetParam(CFG_PARAM_BAND_FMAX, 1300000000ul); //2.4 : le Mini1300 monte à 1300 MHz (était 600)
    CFG_SetParam(CFG_PARAM_SI5351_MAX_FREQ, 200000000ul);
    CFG_SetParam(CFG_PARAM_SI5351_CAPS, 3);
    CFG_SetParam(CFG_PARAM_TDR_VF, 66);
    CFG_SetParam(CFG_PARAM_Volt_max_Display, 4200); //2.3 : 4,20 V (Li-ion chargé)
    CFG_SetParam(CFG_PARAM_Volt_min_Display, 3300); //2.4 : LiPo vide vers 3,3 V (était 3,10)

    CFG_SetParam(CFG_PARAM_Daylight,0);              // Daylight (1)  Inhouse  (0)
    CFG_SetParam(CFG_PARAM_Fatlines,0);              // Fat Lines (1) Thin Lines (0)
    CFG_SetParam(CFG_PARAM_BeepOn,1);                // Beep on (1) Beep off (0)
    CFG_SetParam(CFG_PARAM_Date,20190322);           // Date yyyymmdd
    CFG_SetParam(CFG_PARAM_Time,1930);

    //Added by wk 2019
    CFG_SetParam(CFG_PARAM_MULTI_F1, 3600);
    CFG_SetParam(CFG_PARAM_MULTI_BW1, 100000);


    //Added by KD8CEC
    CFG_SetParam(CFG_PARAM_LC_OSL_SELECTED, 0); //~0ul);    //OSL file for LC meter
    CFG_SetParam(CFG_PARAM_LC_INDEX, 3); //~0ul);      //3~5Mhz

    CFG_SetParam(CFG_PARAM_S21_F1, 14000000ul);
    CFG_SetParam(CFG_PARAM_S21_SPAN, 1ul);

    //Antenna Select
    CFG_SetParam(CFG_PARAM_MULTI_ANT, 0);       //Default Antenna Index is 0

    CFG_SetParam(CFG_PARAM_MULTI_2F1, 14000);
    CFG_SetParam(CFG_PARAM_MULTI_2BW1, 100000);

    CFG_SetParam(CFG_PARAM_MULTI_3F1, 14000);
    CFG_SetParam(CFG_PARAM_MULTI_3BW1, 100000);

    CFG_SetParam(CFG_PARAM_MULTI_4F1, 14000);
    CFG_SetParam(CFG_PARAM_MULTI_4BW1, 100000);

    CFG_SetParam(CFG_PARAM_MULTI_5F1, 14000);
    CFG_SetParam(CFG_PARAM_MULTI_5BW1, 100000);

    CFG_SetParam(CFG_PARAM_PAN_AUTOSPEED, 8);
    CFG_SetParam(CFG_PARAM_S21_AUTOSPEED, 8);
    CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, 0);
    CFG_SetParam(CFG_PARAM_NTP_AUTO, 1);
    CFG_SetParam(CFG_PARAM_UTC_OFS, 0);
    CFG_SetParam(CFG_PARAM_DST_RULE, 0);
    CFG_SetParam(CFG_PARAM_HELP_LANG, 0);
    CFG_SetParam(CFG_PARAM_UPD_AUTO, 1);
    memcpy(g_cfg_def, g_cfg_array, sizeof(g_cfg_def)); //2.4 : valeurs d'usine, affichées dans l'écran Configuration

    //Load parameters from file on SD card
    FRESULT res;
    FIL fo = { 0 };

    FILINFO finfo;
    res = f_stat(g_cfg_fpath, &finfo);
    if (FR_NOT_ENABLED == res || FR_NOT_READY == res)
        CRASH("No SD card");
    if (FR_OK == res)
    {
        //Configuration file has been found on the SD card
        if (0 == finfo.fsize)
        {
            //Configuration file is empty - flush default configuration to it
            CFG_Flush();
        }
        //Open configuration file for reading
        res = f_open(&fo, g_cfg_fpath, FA_READ);
        if (finfo.fsize < sizeof(g_cfg_array))
        {
            //The configuration file on the SD card is smaller than configuration structure
            //Read partially
            UINT br;
            f_read(&fo, g_cfg_array, finfo.fsize, &br);
            f_close(&fo);
            //Replace configuration version to current
            CFG_SetParam(CFG_PARAM_VERSION, *(uint32_t*)AAVERSION);
            //And write extended file
            CFG_Flush();
        }
        else
        {
            //The configuration file on the SD card is equal or bigger in size than configuration structure
            //Read the whole structure
            UINT br;
            f_read(&fo, g_cfg_array, sizeof(g_cfg_array), &br);
            f_close(&fo);
            //Replace configuration version to current, but don't flush it
            CFG_SetParam(CFG_PARAM_VERSION, *(uint32_t*)AAVERSION);
        }

    }
    else
    {
        //Configuration file has not been found on the SD card
        res = f_mkdir(g_aa_dir);
        res = f_mkdir(g_cfg_dir);
        CFG_Flush();
        return;
    }
    //Verify critical parameters
    if (CFG_SYNTH_SI5351 == CFG_GetParam(CFG_PARAM_SYNTH_TYPE))
    {
        if (CFG_GetParam(CFG_PARAM_BAND_FMAX) > MAX_BAND_FREQ)
            CFG_SetParam(CFG_PARAM_BAND_FMAX, MAX_BAND_FREQ);
        if (CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ) != 160000000ul
            && CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ) != 200000000ul
            && CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ) != 260000000ul
            && CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ) != 270000000ul
            && CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ) != 280000000ul
            && CFG_GetParam(CFG_PARAM_SI5351_MAX_FREQ) != 290000000ul)
            CFG_SetParam(CFG_PARAM_SI5351_MAX_FREQ, 160000000ul);
    }

    if ((CFG_GetParam(CFG_PARAM_BAND_FMIN) >= 500000ul)) CFG_SetParam(CFG_PARAM_BAND_FMIN, 500000ul);
    if ((CFG_GetParam(CFG_PARAM_BAND_FMAX) <= BAND_FMIN) || (CFG_GetParam(CFG_PARAM_BAND_FMAX) % 1000000 != 0))
        CFG_SetParam(CFG_PARAM_BAND_FMAX, 150000000ul);
    if (CFG_GetParam(CFG_PARAM_TDR_VF) < 1 || CFG_GetParam(CFG_PARAM_TDR_VF) > 100)
        CFG_SetParam(CFG_PARAM_TDR_VF, 66);

    if (CFG_GetParam(CFG_PARAM_PAN_AUTOSPEED) < 4 || CFG_GetParam(CFG_PARAM_PAN_AUTOSPEED) > 20)
        CFG_SetParam(CFG_PARAM_PAN_AUTOSPEED, 8);

    if (CFG_GetParam(CFG_PARAM_S21_AUTOSPEED) < 4 || CFG_GetParam(CFG_PARAM_S21_AUTOSPEED) > 20)
        CFG_SetParam(CFG_PARAM_S21_AUTOSPEED, 8);
}

uint32_t CFG_GetParam(CFG_PARAM_t param)
{
    assert_param(param >= 0 && param < CFG_NUM_PARAMS);
    return g_cfg_array[param];
}

void CFG_SetParam(CFG_PARAM_t param, uint32_t value)
{
    assert_param(param >= 0 && param < CFG_NUM_PARAMS);
    g_cfg_array[param] = value;
}

void CFG_Flush(void)
{
#ifdef _DEBUG_UART
        DBG_Str("Flush !!!");
#endif

    FRESULT res;
    FIL fo = { 0 };
    res = f_open(&fo, g_cfg_fpath, FA_OPEN_ALWAYS | FA_WRITE);
    if (FR_OK == res)
    {
        UINT bw;
        CFG_SetParam(CFG_PARAM_VERSION, *(uint32_t*)AAVERSION);
        res = f_write(&fo, g_cfg_array, sizeof(g_cfg_array), &bw);
        res = f_close(&fo);
    }
    else
    {
        CRASHF("CFG_Flush: Failed to open config file. Err = %d", res);
    }
}

//2.0: used by remote commands (network, NanoVNA shell): no "SYSTEM HALTED" without an SD card
int CFG_TryFlush(void)
{
    FIL fo = { 0 };
    UINT bw;
    if (f_open(&fo, g_cfg_fpath, FA_OPEN_ALWAYS | FA_WRITE) != FR_OK)
        return 0;
    CFG_SetParam(CFG_PARAM_VERSION, *(uint32_t*)AAVERSION);
    FRESULT res = f_write(&fo, g_cfg_array, sizeof(g_cfg_array), &bw);
    if (f_close(&fo) != FR_OK || res != FR_OK || bw != sizeof(g_cfg_array))
        return 0;
    return 1;
}

static uint32_t CFG_GetNextValue(uint32_t param_idx, uint32_t param_value)
{
    if (param_idx >= cfg_ch_descr_table_num)
        return param_value + 1;

    const CFG_CHANGEABLE_PARAM_DESCR_t *pd = &cfg_ch_descr_table[param_idx];
    if (0 == pd->nvalues)
    {
        //If no default values specified:
        return param_value + 1;
    }

    uint32_t i;
    for (i = 0; i < pd->nvalues; i++)
    {
        if (param_value == pd->values[i])
        {
            //Value is among the defaults
            if (i == pd->nvalues - 1)
                return pd->values[0]; //Wrap around the last one
            return pd->values[i + 1];
        }
    }
    //Oops, if we get here then the value is not among default ones
    //Just return the last default value
    return pd->values[pd->nvalues - 1];
}

static uint32_t CFG_GetPrevValue(uint32_t param_idx, uint32_t param_value)
{
    if (param_idx >= cfg_ch_descr_table_num)
        return param_value - 1;

    const CFG_CHANGEABLE_PARAM_DESCR_t *pd = &cfg_ch_descr_table[param_idx];
    if (0 == pd->nvalues)
    {
        //If no default values specified:
        return param_value - 1;
    }

    uint32_t i;
    for (i = 0; i < pd->nvalues; i++)
    {
        if (param_value == pd->values[i])
        {
            //Value is among the defaults
            if (i == 0)
                return pd->values[pd->nvalues - 1]; //Wrap around 0
            return pd->values[i - 1];
        }
    }
    //Oops, if we get here then the value is not among default ones
    //Just return the first default value
    return pd->values[0];
}

//Get string representation of parameter
const char * CFG_GetStringValue(uint32_t param_idx)
{
    if (param_idx >= cfg_ch_descr_table_num)
        return "";

    const CFG_CHANGEABLE_PARAM_DESCR_t *pd = &cfg_ch_descr_table[param_idx];

    uint32_t uval = CFG_GetParam(pd->id); //Current parameter value
    uint32_t i;

    if (0 != pd->strvalues)
    {
        for (i = 0; i < pd->nvalues; i++)
        {
            if (uval == pd->values[i])
                return pd->strvalues[i]; //Found string for default value
        }
    }

    //Print value to the static buffer and return it
    static char tstr[32];

    switch (pd->type)
    {
    case CFG_PARAM_T_U8:
        sprintf(tstr, "%u (%02Xh)", (unsigned int)((uint8_t)uval), (unsigned int)((uint8_t)uval));
        break;
    case CFG_PARAM_T_U16:
        sprintf(tstr, "%u", (unsigned int)((uint16_t)uval));
        break;
    case CFG_PARAM_T_U32:
        sprintf(tstr, "%u", (unsigned int)((uint32_t)uval));
        break;
    case CFG_PARAM_T_S8:
        sprintf(tstr, "%d", (int)((int8_t)uval));
        break;
    case CFG_PARAM_T_S16:
        sprintf(tstr, "%d", (int)((int16_t)uval));
        break;
    case CFG_PARAM_T_S32:
        sprintf(tstr, "%d", (int)((int32_t)uval));
        break;
    case CFG_PARAM_T_F32:
        sprintf(tstr, "%f", u2f(uval));
        break;
    case CFG_PARAM_T_CH:
        memcpy(tstr, &uval, 4);
        tstr[5] = '\0';
        break;
    default:
        return "";
    }
    return tstr;
}

const char * CFG_GetStringDescr(uint32_t param_idx)
{
    if (param_idx >= cfg_ch_descr_table_num)
        return "";
    return cfg_ch_descr_table[param_idx].dstring;
}

const char * CFG_GetStringName(uint32_t param_idx)
{
    if (param_idx >= cfg_ch_descr_table_num)
        return "";
    return cfg_ch_descr_table[param_idx].idstring;
}

//===============================================================================
// Configuration window (2.4) : settings grouped in pages, one line per setting
// with a short explanation, the value, < > arrows and the factory default below.
// A changed value is shown in orange. The Expert pages (hardware values) open
// after a confirmation. Back discards the changes, Save keeps them.
//===============================================================================
#include "LCD.h"
#include "touch.h"
#include "font.h"
extern void Sleep(uint32_t);
extern uint8_t NotSleepMode;

typedef enum { CU_NONE, CU_OHM, CU_HZ, CU_SHZ, CU_CM, CU_PCT, CU_DB, CU_BAUD } CFG_UNIT_t;

typedef struct
{
    CFG_PARAM_t id;
    const char *name;   //short name
    const char *help;   //one line: what it does
    uint8_t unit;       //CFG_UNIT_t
    int32_t step, vmin, vmax; //only for settings without a list of values
} CFG_ITEM_t;

typedef struct
{
    const char *title;
    uint8_t expert;
    uint8_t n;
    const CFG_ITEM_t *items;
} CFG_PAGE_t;

#define CFG_ITEMS(...) (const CFG_ITEM_t[]){__VA_ARGS__}

static const CFG_PAGE_t cfg_pages[] =
{
    { "Measurement", 0, 6, CFG_ITEMS(
        { CFG_PARAM_R0,            "Reference Z0",        "SWR and Smith chart use this Z0", CU_OHM },
        { CFG_PARAM_MEAS_NSCANS,   "Averaging, Single F", "More: steadier, but slower", CU_NONE },
        { CFG_PARAM_PAN_NSCANS,    "Averaging, Sweep",    "More: smoother curve, but slower", CU_NONE },
        { CFG_PARAM_PAN_CENTER_F,  "Sweep frequency",     "Enter the start or centre freq.", CU_NONE },
        { CFG_PARAM_S11_SHOW,      "S11 in Sweep",        "Return loss graph in Type", CU_NONE },
        { CFG_PARAM_PAN_AUTOSPEED, "Auto speed, Sweep",   "Speed of the Auto mode", CU_NONE },
    ) },
    { "Calibration", 0, 6, CFG_ITEMS(
        { CFG_PARAM_OSL_SELECTED,  "Calibration file",    "OSL set in use, one per cable", CU_NONE },
        { CFG_PARAM_OSL_RLOAD,     "Kit: load",           "Value of the load standard", CU_OHM },
        { CFG_PARAM_OSL_RSHORT,    "Kit: short",          "Value of the short standard", CU_OHM },
        { CFG_PARAM_OSL_ROPEN,     "Kit: open",           "Value of the open standard", CU_OHM },
        { CFG_PARAM_OSL_NSCANS,    "Averaging, calib.",   "Measures per point when calibrating", CU_NONE },
        { CFG_PARAM_CABLE_LEN_CM,  "Cable length",        "Cable removed from the measures", CU_CM },
    ) },
    { "Tools and files", 0, 4, CFG_ITEMS(
        { CFG_PARAM_S21_AUTOSPEED, "Auto speed, S21",     "Speed of the Auto mode in S21 Gain", CU_NONE },
        { CFG_PARAM_TDR_VF,        "TDR velocity factor", "Velocity factor of the cable", CU_PCT, 1, 1, 100 },
        { CFG_PARAM_S1P_TYPE,      "Touchstone format",   "Format of the saved .s1p files", CU_NONE },
        { CFG_PARAM_SCREENSHOT_FORMAT, "Snapshot format", "Format of the screen snapshots", CU_NONE },
    ) },
    { "Screen and sound", 0, 2, CFG_ITEMS(
        { CFG_PARAM_LOWPWR_TIME,   "Sleep after",         "Screen off when not used", CU_NONE },
        { CFG_PARAM_BeepOn,        "Beep",                "Sound on each touch", CU_NONE },
    ) },
    { "Expert: Si5351", 1, 6, CFG_ITEMS(
        { CFG_PARAM_SI5351_XTAL_FREQ,     "Si5351 crystal",    "Must match the crystal on the board", CU_HZ },
        { CFG_PARAM_SI5351_CORR,          "Si5351 correction", "Fine frequency trim", CU_SHZ, 1, -32000, 32000 },
        { CFG_PARAM_SI5351_CAPS,          "Si5351 crystal load", "Recalibrate F if changed", CU_NONE },
        { CFG_PARAM_SI5351_MAX_FREQ,      "Si5351 max freq.",  "Highest output of the Si5351", CU_NONE },
        { CFG_PARAM_SI5351_BUS_BASE_ADDR, "Si5351 address",    "I2C address of the Si5351", CU_NONE },
        { CFG_PARAM_LIN_ATTENUATION,      "Audio attenuation", "Codec input. Restarts the device", CU_DB },
    ) },
    { "Expert: board", 1, 6, CFG_ITEMS(
        { CFG_PARAM_BAND_FMIN,    "Lower band limit",  "Full recalibration if changed", CU_HZ, 100000, 100000, 500000 },
        { CFG_PARAM_BAND_FMAX,    "Upper band limit",  "Full recalibration if changed", CU_HZ },
        { CFG_PARAM_BRIDGE_RM,    "Bridge Rm",         "Hardware value of the bridge", CU_OHM },
        { CFG_PARAM_BRIDGE_RADD,  "Bridge Radd",       "Hardware value of the bridge", CU_OHM },
        { CFG_PARAM_COM_PORT,     "Serial port",       "Remote control. Restarts the device", CU_NONE },
        { CFG_PARAM_COM_SPEED,    "Serial speed",      "Remote control. Restarts the device", CU_BAUD },
    ) },
};
#define CFG_NPAGES ((int)(sizeof(cfg_pages) / sizeof(cfg_pages[0])))

//Settings that are not in cfg_ch_descr_table
static const CFG_CHANGEABLE_PARAM_DESCR_t cfg_extra_descr[] =
{
    { .id = CFG_PARAM_BeepOn,   .nvalues = 2, .values = CFG_IARR(0, 1), .strvalues = CFG_SARR("Off", "On"),  .type = CFG_PARAM_T_U32 },
};

static const CFG_CHANGEABLE_PARAM_DESCR_t *cfg_descr(CFG_PARAM_t id)
{
    for (uint32_t i = 0; i < cfg_ch_descr_table_num; i++)
        if (cfg_ch_descr_table[i].id == id)
            return &cfg_ch_descr_table[i];
    for (uint32_t i = 0; i < sizeof(cfg_extra_descr) / sizeof(cfg_extra_descr[0]); i++)
        if (cfg_extra_descr[i].id == id)
            return &cfg_extra_descr[i];
    return 0;
}

static void cfg_fmt(const CFG_ITEM_t *it, uint32_t v, char *s)
{
    const CFG_CHANGEABLE_PARAM_DESCR_t *pd = cfg_descr(it->id);
    if (pd && pd->strvalues && it->unit != CU_HZ)
        for (uint32_t i = 0; i < pd->nvalues; i++)
            if (v == (uint32_t)pd->values[i])
            {
                strcpy(s, pd->strvalues[i]);
                return;
            }
    if (pd && pd->type == CFG_PARAM_T_F32)
    {
        float f = u2f(v);
        sprintf(s, (f - (int)f) != 0.f ? "%.1f Ohm" : "%.0f Ohm", f);
        return;
    }
    switch (it->unit)
    {
    case CU_OHM:  sprintf(s, "%lu Ohm", (unsigned long)v); break;
    case CU_CM:   sprintf(s, "%lu cm", (unsigned long)v); break;
    case CU_PCT:  sprintf(s, "%lu %%", (unsigned long)v); break;
    case CU_DB:   sprintf(s, "%lu dB", (unsigned long)v); break;
    case CU_BAUD: sprintf(s, "%lu bd", (unsigned long)v); break;
    case CU_SHZ:  sprintf(s, "%d Hz", (int)(int16_t)v); break;
    case CU_HZ:
        if (v % 1000000ul == 0)   sprintf(s, "%lu MHz", (unsigned long)(v / 1000000ul));
        else if (v % 1000ul == 0) sprintf(s, "%lu kHz", (unsigned long)(v / 1000ul));
        else                      sprintf(s, "%lu Hz", (unsigned long)v);
        break;
    default:      sprintf(s, "%lu", (unsigned long)v); break;
    }
}

//Next (dir 1) or previous (dir -1) value. rep > 10 : bigger steps (finger kept on the arrow)
static uint32_t cfg_step(const CFG_ITEM_t *it, uint32_t v, int dir, int rep)
{
    const CFG_CHANGEABLE_PARAM_DESCR_t *pd = cfg_descr(it->id);
    if (it->step == 0 && pd && pd->nvalues)
    {
        uint32_t n = pd->nvalues;
        for (uint32_t i = 0; i < n; i++)
            if (v == (uint32_t)pd->values[i])
                return (uint32_t)pd->values[dir > 0 ? (i + 1) % n : (i + n - 1) % n];
        return (uint32_t)pd->values[0];
    }
    int32_t step = it->step ? it->step : 1;
    if (rep > 10)
        step *= 10;
    int32_t x = (it->unit == CU_SHZ) ? (int32_t)(int16_t)v : (int32_t)v;
    x += dir * step;
    if (it->step)
    {
        x -= x % it->step;
        if (x < it->vmin) x = it->vmin;
        if (x > it->vmax) x = it->vmax;
    }
    return (it->unit == CU_SHZ) ? (uint32_t)(uint16_t)(int16_t)x : (uint32_t)x;
}

#define CFGW_Y0    32      //first line
#define CFGW_DY    34      //line pitch
#define CFGW_BAR   238     //bottom bar
#define CFGW_VX    383     //centre of the value column

static int cfg_page;
static int cfg_expert_ok;
static uint32_t cfg_entry[CFG_NUM_PARAMS]; //values when the window was opened

static void cfg_center(int y, const char *s, LCDColor c)
{
    int w = FONT_GetStrPixelWidth(FONT_FRAN, s);
    FONT_Write(FONT_FRAN, c, UI_CARD, CFGW_VX - w / 2, y, s);
}

//2.4 : one setting line (also used by the Accu Settings screen). btn == 0 : < > arrows, else one button
void CFGW_Row(int i, const char *name, const char *help, const char *val, const char *def, int changed, const char *btn)
{
    int y = CFGW_Y0 + i * CFGW_DY;
    LCD_FillRoundRect(LCD_MakePoint(4, y), LCD_MakePoint(475, y + CFGW_DY - 3), 6, UI_CARD);
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_CARD, 12, y, name);
    int n = strlen(help);
    while (n > 1)
    {   //keep the help line left of the arrows
        char t[64];
        strncpy(t, help, n < 63 ? n : 63); t[n < 63 ? n : 63] = 0;
        if (FONT_GetStrPixelWidth(FONT_FRAN, t) <= 282) break;
        n--;
    }
    FONT_Write_N(FONT_FRAN, UI_TEXT2, UI_CARD, 12, y + 15, help, n);
    if (btn)
        UI_ButtonSel(298, y + 2, 173, CFGW_DY - 6, btn, FONT_FRAN, UI_F_RUN, 0);
    else
        for (int k = 0; k < 2; k++)
        {
            int x = k ? 440 : 298;
            LCD_FillRoundRect(LCD_MakePoint(x, y + 3), LCD_MakePoint(x + 30, y + CFGW_DY - 6), 5, UI_BTN);
            FONT_Write(FONT_FRAN, UI_TEXT1, UI_BTN, x + 11, y + 6, k ? ">" : "<");
        }
    if (val)
        cfg_center(y, val, changed ? UI_WARN : UI_TEXT1);
    if (def)
    {
        char t[40];
        snprintf(t, sizeof(t), "def. %s", def);
        cfg_center(y + 15, t, changed ? UI_WARN : UI_TEXT2);
    }
}

static void cfg_draw_line(int i)
{
    const CFG_ITEM_t *it = &cfg_pages[cfg_page].items[i];
    uint32_t v = CFG_GetParam(it->id), d = g_cfg_def[it->id];
    char s[24], t[24];
    cfg_fmt(it, v, s);
    cfg_fmt(it, d, t);
    CFGW_Row(i, it->name, it->help, s, t, v != d, 0);
}

static void cfg_bar(void)
{
    UI_ButtonSel(0, CFGW_BAR, 120, 34, "Back", FONT_FRAN, UI_BTN, 0);
    UI_ButtonSel(122, CFGW_BAR, 76, 34, "< Page", FONT_FRAN, UI_BTN, 0);
    UI_ButtonSel(200, CFGW_BAR, 76, 34, "Page >", FONT_FRAN, UI_BTN, 0);
    UI_ButtonSel(278, CFGW_BAR, 90, 34, "Reset", FONT_FRAN, LCD_RED, 0);
    UI_ButtonSel(370, CFGW_BAR, 110, 34, "Save", FONT_FRAN, LCD_GREEN, 0);
}

static void cfg_draw(void)
{
    const CFG_PAGE_t *pg = &cfg_pages[cfg_page];
    char s[24];
    LCD_BeginFrame();
    LCD_FillAll(UI_BG);
    UI_HeaderH(pg->title, pg->expert ? UI_WARN : UI_C_SETTINGS, 479, 30);
    sprintf(s, "%d/%d", cfg_page + 1, CFG_NPAGES);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BAR, 470 - FONT_GetStrPixelWidth(FONT_FRAN, s), 7, s);
    FONT_Write(FONT_FRAN, UI_TEXT2, UI_BAR, 330, 7, "Configuration");
    for (int i = 0; i < pg->n; i++)
        cfg_draw_line(i);
    cfg_bar();
    LCD_EndFrame();
}

//2.4 : small dialog (also used by Accu Settings). Returns the button pressed (1..nb), 0 for none.
int CFGW_Dialog(const char *l1, const char *l2, const char *b1, const char *b2, const char *b3)
{
    const char *b[3] = { b1, b2, b3 };
    int nb = b3 ? 3 : 2;
    int bw = (400 - 10 * (nb + 1)) / nb;
    LCD_BeginFrame();
    LCD_FillRoundRect(LCD_MakePoint(36, 62), LCD_MakePoint(443, 206), 10, UI_GRID2);
    LCD_FillRoundRect(LCD_MakePoint(40, 66), LCD_MakePoint(439, 202), 8, UI_BAR);
    FONT_Write(FONT_FRAN, UI_TEXT1, UI_BAR, 56, 80, l1);
    if (l2)
        FONT_Write(FONT_FRAN, UI_TEXT1, UI_BAR, 56, 102, l2);
    for (int i = 0; i < nb; i++)
        UI_ButtonSel(40 + 10 + i * (bw + 10), 152, bw, 38, b[i], FONT_FRAN,
                     i == nb - 1 ? UI_BTN : (strncmp(b[i], "Reset", 5) == 0 ? LCD_RED : UI_F_VIEW), 0);
    LCD_EndFrame();
    while (TOUCH_IsPressed()) Sleep(10);
    LCDPoint pt;
    for (;;)
    {
        Sleep(10);
        if (!TOUCH_Poll(&pt))
            continue;
        while (TOUCH_IsPressed()) Sleep(10);
        if (pt.y < 148 || pt.y > 196)
            continue;
        for (int i = 0; i < nb; i++)
            if (pt.x >= 40 + 10 + i * (bw + 10) && pt.x < 40 + 10 + i * (bw + 10) + bw)
                return i + 1;
    }
}

static void cfg_goto(int p)
{
    if (p < 0) p = CFG_NPAGES - 1;
    if (p >= CFG_NPAGES) p = 0;
    if (cfg_pages[p].expert && !cfg_expert_ok)
    {
        if (CFGW_Dialog("Hardware settings: change them only if you", "know why. A wrong value gives wrong measures.",
                       "Continue", "Cancel", 0) != 1)
        {
            cfg_draw();
            return;
        }
        cfg_expert_ok = 1;
    }
    cfg_page = p;
    cfg_draw();
}

static void cfg_reset(void)
{
    int r = CFGW_Dialog("Reset to the factory values (shown as def.).",
                       "Calibration files are kept. Save to apply.",
                       "Reset page", "Reset all", "Cancel");
    if (r == 1)
    {
        const CFG_PAGE_t *pg = &cfg_pages[cfg_page];
        for (int i = 0; i < pg->n; i++)
            CFG_SetParam(pg->items[i].id, g_cfg_def[pg->items[i].id]);
    }
    else if (r == 2)
    {   //factory settings, but keep the clock and the measured calibration values
        uint32_t date = CFG_GetParam(CFG_PARAM_Date), time = CFG_GetParam(CFG_PARAM_Time);
        uint32_t vfac = CFG_GetParam(CFG_PARAM_Volt_max_Factor), corr = CFG_GetParam(CFG_PARAM_SI5351_CORR);
        memcpy(g_cfg_array, g_cfg_def, sizeof(g_cfg_array));
        CFG_SetParam(CFG_PARAM_Date, date);
        CFG_SetParam(CFG_PARAM_Time, time);
        CFG_SetParam(CFG_PARAM_Volt_max_Factor, vfac);
        CFG_SetParam(CFG_PARAM_SI5351_CORR, corr);
    }
    cfg_draw();
}

static void cfg_save(void)
{
    int reset = 0;
    for (uint32_t i = 0; i < cfg_ch_descr_table_num; i++)
        if (cfg_ch_descr_table[i].resetRequired && CFG_GetParam(cfg_ch_descr_table[i].id) != cfg_entry[cfg_ch_descr_table[i].id])
            reset = 1;
    CFG_Flush();
    BeepOn1 = CFG_GetParam(CFG_PARAM_BeepOn);
    GEN_Init();
    if (reset)
    {
        Sleep(200);
        NVIC_SystemReset();
    }
}

void CFG_ParamWnd(void)
{
    while (TOUCH_IsPressed());
    memcpy(cfg_entry, g_cfg_array, sizeof(cfg_entry));
    CFG_SetParam(CFG_PARAM_BeepOn, BeepOn1 ? 1 : 0);
    cfg_page = 0;
    cfg_expert_ok = 0;
    HELP_SetTopic("CONFIG");
    cfg_draw();
    NotSleepMode = 1;
    LCDPoint pt;
    for (;;)
    {
        Sleep(10);
        if (!TOUCH_Poll(&pt))
            continue;
        if (pt.y >= CFGW_BAR - 2)
        {
            while (TOUCH_IsPressed()) Sleep(10);
            if (pt.x < 76)
            {   //Back: forget the changes
                memcpy(g_cfg_array, cfg_entry, sizeof(g_cfg_array));
                break;
            }
            if (pt.x >= 122 && pt.x < 198) cfg_goto(cfg_page - 1);
            else if (pt.x >= 200 && pt.x < 276) cfg_goto(cfg_page + 1);
            else if (pt.x >= 278 && pt.x < 368) cfg_reset();
            else if (pt.x >= 370) { cfg_save(); break; }
            continue;
        }
        int line = (pt.y - CFGW_Y0) / CFGW_DY;
        if (pt.y < CFGW_Y0 || line >= cfg_pages[cfg_page].n)
            continue;
        int dir = (pt.x >= 290 && pt.x < 340) ? -1 : (pt.x >= 430 ? 1 : 0);
        if (!dir)
        {
            while (TOUCH_IsPressed()) Sleep(10);
            continue;
        }
        const CFG_ITEM_t *it = &cfg_pages[cfg_page].items[line];
        int rep = 0;
        uint32_t t0 = HAL_GetTick();
        do
        {
            CFG_SetParam(it->id, cfg_step(it, CFG_GetParam(it->id), dir, rep));
            LCD_BeginFrame();
            cfg_draw_line(line);
            LCD_EndFrame();
            if (rep == 0)
                while (TOUCH_IsPressed() && HAL_GetTick() - t0 < 450) Sleep(10);
            else
                Sleep(it->step ? 70 : 250);
            rep++;
        } while (TOUCH_IsPressed());
    }
    NotSleepMode = 0;
    HELP_SetTopic(0);
}
