/*
 *   KD8CEC
 *   EU1KY code from mainwind.c
 *
 *   Modified : by KD8CEC , Added feather for DEBUG
 *   This code can be used on terms of WTFPL Version 2 (http://www.wtfpl.net/).
 */

#include "usbd_cdcser.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "aauart.h"
#include "tcpcons.h"
#include "dsp.h"
#include "config.h"
#include "ctype.h"
#include "stdlib.h"
#include "gen.h"
#include <complex.h>

//==========================================================================================
// Serial remote control protocol state machine implementation (emulates RigExpert AA-170)
// Runs in main window only
//==========================================================================================
#define RXB_SIZE 64
#define FRX_MAX_STEPS 10000 //upper limit for frx<n>, avoids an endless blocking sweep

extern void Sleep(uint32_t);

//1.0G : the same protocol is served on the UART and on a TCP client (port 5025).
//Each channel has its own receive buffer; io points to the channel being handled.
typedef struct
{
    int (*getch)(void);
    void (*puts)(const char*);
    uint32_t (*busy)(void);
    char rxstr[RXB_SIZE+1];
    uint32_t rx_ctr;
    int lastWasCR;
    int nvMode;
} PROTO_CHAN;

static PROTO_CHAN chanUart = { AAUART_Getchar, AAUART_PutString, AAUART_IsBusy, {0}, 0, 0, 0 };
static PROTO_CHAN chanTcp = { TCPCONS_Getchar, TCPCONS_PutString, TCPCONS_IsBusy, {0}, 0, 0, 0 };
static PROTO_CHAN chanUsb = { CDCSER_Getchar, CDCSER_PutString, CDCSER_IsBusy, {0}, 0, 0, 0 }; //2.4.2 : USB FS (CN13)
static PROTO_CHAN *io = &chanUart;
#define rxstr (io->rxstr)
#define rx_ctr (io->rx_ctr)
#define nvMode (io->nvMode)
#define AAUART_Getchar() (io->getch())
#define AAUART_PutString(s) (io->puts(s))
#define AAUART_IsBusy() (io->busy())
static char* rxstr_p;
static uint32_t _fCenter = 10000000ul;
static uint32_t _fSweep = 100000ul;
static const char *ERR = "ERROR\r";
static const char *OK = "OK\r";

static char* _trim(char *str)
{
    char *end;
    while(isspace((int)*str))
        str++;
    if (*str == '\0')
        return str;
    end = str + strlen(str) - 1;
    while(end > str && isspace((int)*end))
        end--;
    *(end + 1) = '\0';
    return str;
}

static void Wait_proc(void){

    Sleep(500);
}

static int PROTOCOL_RxCmd(void)
{
#define lastWasCR (io->lastWasCR)
    int ch = AAUART_Getchar();
    if (ch == EOF)
        return 0;
    if (ch == '\n' && lastWasCR)
    {//LF of a CR+LF pair: not a second (empty) command
        lastWasCR = 0;
        return 0;
    }
    lastWasCR = (ch == '\r');
    if (ch == '\r' || ch == '\n')
    {
        // command delimiter
        if (!rx_ctr)
            rxstr[0] = '\0';
        rx_ctr = 0;
        return 1;
    }
    else if (ch == '\0') //ignore it
        return 0;
    else if (ch == '\t')
        ch = ' ';
    else if (rx_ctr >= (RXB_SIZE - 1)) //skip all characters that do not fit in the rx buffer
        return 0;
    //Store character to buffer
    rxstr[rx_ctr++] = (char)(ch & 0xFF);
    rxstr[rx_ctr] = '\0';
    return 0;
#undef lastWasCR
}


//==========================================================================================
// NanoVNA compatible shell (subset), so that NanoVNA-Saver can drive the analyzer.
// Added for Mini1300 1.0C. Commands: info, version, help, sweep, scan (with outmask),
// frequencies, data 0/1, bandwidth, pause, resume, cable.
// The analyzer is identified as "NanoVNA-H"; lines end with CR LF, each command ends with
// the "ch> " prompt. Once a NanoVNA command has been received, an empty line answers the
// prompt instead of ERROR. Any AA-600 command switches back to AA-600 behaviour.
//==========================================================================================
#define NV_MAX_POINTS 401
#define NV_Z0 50.0f

static uint32_t nvStart = 1000000ul;
static uint32_t nvStop = 30000000ul;
static uint32_t nvPoints = 101;
static uint32_t nvBandwidth = 0;        //0 = use MEAS_NSCANS
static uint32_t nvCount = 0;            //points stored by the last scan
static float complex __attribute__((section (".user_sdram"))) nvS11[NV_MAX_POINTS];
static char nvTx[160]; //2.0: room for any float printed with %.6f

static void nv_put(const char *str)
{
    while (AAUART_IsBusy())
        Sleep(0); //nvTx is still being transmitted
    strncpy(nvTx, str, sizeof(nvTx) - 1);
    nvTx[sizeof(nvTx) - 1] = '\0';
    AAUART_PutString(nvTx);
}

static void nv_prompt(void)
{
    nv_put("ch> ");
}

static uint32_t nv_freq(uint32_t i)
{
    if (nvPoints < 2)
        return nvStart;
    return nvStart + (uint32_t)(((uint64_t)(nvStop - nvStart) * i) / (nvPoints - 1));
}

static int nv_nscans(void)
{
    switch (nvBandwidth)
    {
    case 1000: return 1;
    case 333:  return 3;
    case 100:  return 5;
    case 33:   return 9;
    case 10:   return 15;
    default:   return (int)CFG_GetParam(CFG_PARAM_MEAS_NSCANS);
    }
}

static float complex nv_measure(uint32_t fhz)
{
    DSP_Measure(fhz, 1, 1, nv_nscans());
    float complex z = DSP_MeasuredZ();
    return (z - NV_Z0) / (z + NV_Z0);
}

//Parse up to 4 unsigned arguments after the command word. Returns their count.
static int nv_args(const char *p, uint32_t *a, int maxn)
{
    int n = 0;
    while (n < maxn)
    {
        while (*p == ' ')
            p++;
        if (*p == '\0')
            break;
        if (p[0] == '0' && p[1] == 'b')
            a[n++] = (uint32_t)strtoul(p + 2, (char **)&p, 2);
        else if (isdigit((int)*p))
            a[n++] = (uint32_t)strtoul(p, (char **)&p, 10);
        else
            break;
        while (*p && *p != ' ')
            p++;
    }
    return n;
}

static int nv_set_range(uint32_t *a, int n)
{
    if (n < 2 || a[0] < BAND_FMIN || a[1] < a[0] || a[1] > CFG_GetParam(CFG_PARAM_BAND_FMAX))
        return 0;
    nvStart = a[0];
    nvStop = a[1];
    nvCount = 0; //stored data no longer matches
    if (n >= 3)
    {
        if (a[2] < 1 || a[2] > NV_MAX_POINTS)
            return 0;
        nvPoints = a[2];
        nvCount = 0;
    }
    return 1;
}

static void nv_scan(uint32_t mask)
{
    char line[160]; //2.0: two %.6f of any float fit (was 80: stack overflow on absurd values)
    uint32_t i;
    for (i = 0; i < nvPoints; i++)
    {
        uint32_t f = nv_freq(i);
        line[0] = '\0';
        if (mask & 6)
        {
            nvS11[i] = nv_measure(f);
            nvCount = i + 1;
        }
        if (mask & 1)
            sprintf(line + strlen(line), "%lu ", (unsigned long)f);
        if (mask & 2)
            sprintf(line + strlen(line), "%.6f %.6f ", crealf(nvS11[i]), cimagf(nvS11[i]));
        if (mask & 4)
            strcat(line, "0.000000 0.000000 "); //no S21 path in SWR mode
        if (mask & 7)
        {
            strcat(line, "\r\n");
            nv_put(line);
            if (io == &chanUsb && CDCSER_OutputStopped())
                return;
        }
    }
}

//Returns 1 if the command was a NanoVNA command (and has been answered)
static int NV_Handle(char *cmd)
{
    char line[160];
    uint32_t a[4];
    char *arg = strchr(cmd, ' ');
    size_t len = arg ? (size_t)(arg - cmd) : strlen(cmd);
    if (!arg)
        arg = cmd + len;

#define NV_IS(w) (len == strlen(w) && 0 == strncmp(cmd, w, len))
    if (NV_IS("info"))
    {
        nv_put("Board: NanoVNA-H compatible (Mini1300, EU1KY AA)\r\n");
        nv_put("Firmware: EU1KY AA v3 mod DH1AKF & KD8CEC, CEC v." AAVERSION_CECV "\r\n");
        sprintf(line, "Range: %lu-%lu Hz, S11 only\r\n", (unsigned long)BAND_FMIN,
                (unsigned long)CFG_GetParam(CFG_PARAM_BAND_FMAX));
        nv_put(line);
    }
    else if (NV_IS("version"))
        nv_put("1.2.0-Mini1300-" AAVERSION_CECV "\r\n");
    else if (NV_IS("help"))
        nv_put("Commands: info version help sweep scan frequencies data bandwidth pause resume cable\r\n");
    else if (NV_IS("pause") || NV_IS("resume"))
        ;
    else if (NV_IS("sweep"))
    {
        int n = nv_args(arg, a, 3);
        if (n == 0)
        {
            sprintf(line, "%lu %lu %lu\r\n", (unsigned long)nvStart, (unsigned long)nvStop, (unsigned long)nvPoints);
            nv_put(line);
        }
        else if (!nv_set_range(a, n))
            nv_put("error\r\n");
    }
    else if (NV_IS("scan"))
    {
        int n = nv_args(arg, a, 4);
        if (!nv_set_range(a, n))
            nv_put("error\r\n");
        else
            nv_scan(n >= 4 ? a[3] : 0x2); //without outmask: measure, print nothing
    }
    else if (NV_IS("frequencies"))
    {
        uint32_t i;
        for (i = 0; i < nvPoints; i++)
        {
            sprintf(line, "%lu\r\n", (unsigned long)nv_freq(i));
            nv_put(line);
        }
    }
    else if (NV_IS("data"))
    {
        int n = nv_args(arg, a, 1);
        uint32_t ch = n ? a[0] : 0;
        uint32_t i;
        if (nvCount != nvPoints)
        {//no complete scan yet with the current settings: measure now
            nv_scan(0x2);
        }
        for (i = 0; i < nvPoints; i++)
        {
            if (ch == 0)
                sprintf(line, "%.6f %.6f\r\n", crealf(nvS11[i]), cimagf(nvS11[i]));
            else
                strcpy(line, "0.000000 0.000000\r\n");
            nv_put(line);
        }
    }
    else if (NV_IS("bandwidth"))
    {
        int n = nv_args(arg, a, 1);
        if (n == 0)
        {
            sprintf(line, "bandwidth %lu {10|33|100|333|1000}\r\n", (unsigned long)(nvBandwidth ? nvBandwidth : 1000));
            nv_put(line);
        }
        else
            nvBandwidth = a[0]; //nothing printed: NanoVNA-Saver treats any answer as an error
    }
    else if (NV_IS("cable"))
    {//Port extension: length of coax to subtract, in cm (uses TDR Vf)
        int n = nv_args(arg, a, 1);
        if (n == 1 && a[0] <= 3000)
        {
            CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, a[0]);
            CFG_TryFlush(); //2.0: no halt without an SD card
        }
        sprintf(line, "cable %lu cm, Vf %lu%%\r\n", (unsigned long)CFG_GetParam(CFG_PARAM_CABLE_LEN_CM),
                (unsigned long)CFG_GetParam(CFG_PARAM_TDR_VF));
        nv_put(line);
    }
    else
        return 0;
#undef NV_IS
    nvMode = 1;
    nv_prompt();
    return 1;
}

void PROTOCOL_Reset(void)
{
    io = &chanUart;
    rxstr[0] = '\0';
    rx_ctr = 0;
    //Purge contents of RX buffer
    while (EOF != AAUART_Getchar());
    io = &chanUart;
}

static void PROTOCOL_HandleChan(void);

void PROTOCOL_Handler(void)
{
    io = &chanUart;
    PROTOCOL_HandleChan();
    if (TCPCONS_TakeNewClient())
    {//2.0: a new TCP client starts in AA-600 mode with an empty line
        io = &chanTcp; //rx_ctr, rxstr and nvMode are macros on io
        rx_ctr = 0;
        rxstr[0] = '\0';
        nvMode = 0;
        io->lastWasCR = 0;
        io = &chanUart;
    }
    if (TCPCONS_IsConnected())
    {
        io = &chanTcp;
        for (int i = 0; i < 256 && TCPCONS_Available(); i++)
            PROTOCOL_HandleChan();
        TCPCONS_Flush();
    }
    //2.4.2 : port série USB natif (prise FS, CN13), même protocole ; un port ouvert repart en mode AA-600
    if (CDCSER_TakeNewClient())
    {
        io = &chanUsb;
        rx_ctr = 0;
        rxstr[0] = '\0';
        nvMode = 0;
        io->lastWasCR = 0;
    }
    if (CDCSER_IsConnected())
    {
        io = &chanUsb;
        for (int i = 0; i < 256 && CDCSER_Available(); i++)
            PROTOCOL_HandleChan();
    }
    io = &chanUart;
}

static void PROTOCOL_HandleChan(void)
{
    if (!PROTOCOL_RxCmd())
        return;
    if (io == &chanUsb)
        CDCSER_BeginCommand();
    //Command received
    rxstr_p = _trim(rxstr);
    strlwr(rxstr_p);

    if (rxstr_p[0] == '\0') //empty command
    {
        if (nvMode)
            nv_prompt();
        else
            AAUART_PutString(ERR);
        return;
    }

    if (NV_Handle(rxstr_p))
        return;
    nvMode = 0; //AA-600 command from here on

    if (0 == strcmp("ver", rxstr_p))
    {
        AAUART_PutString("AA-600 401\r");
        return;
    }

    if (0 == strcmp("on", rxstr_p))
    {
        GEN_SetMeasurementFreq(GEN_GetLastFreq());
        AAUART_PutString(OK);
        return;
    }

    if (0 == strcmp("off", rxstr_p))
    {
        GEN_SetMeasurementFreq(0);
        AAUART_PutString(OK);
        return;
    }

    if (rxstr_p == strstr(rxstr_p, "am"))
    {//Amplitude setting
        AAUART_PutString(OK);
        return;
    }

    if (rxstr_p == strstr(rxstr_p, "ph"))
    {//Phase setting
        AAUART_PutString(OK);
        return;
    }

    if (rxstr_p == strstr(rxstr_p, "de"))
    {//Set delay
        AAUART_PutString(OK);
        return;
    }

    if (rxstr_p == strstr(rxstr_p, "fq"))
    {
        uint32_t FHz = 0;
        if(isdigit((int)rxstr_p[2]))
        {
            FHz = (uint32_t)strtoul(&rxstr_p[2], NULL, 10);
        }
        else
        {
            AAUART_PutString(ERR);
            return;
        }

        if (FHz < BAND_FMIN || FHz > CFG_GetParam(CFG_PARAM_BAND_FMAX))
        {
            AAUART_PutString(ERR);
        }
        else
        {
            _fCenter = FHz;
            AAUART_PutString(OK);
        }
        return;
    }

    if (rxstr_p == strstr(rxstr_p, "sw"))
    {
        uint32_t sw = 0;
        if(isdigit((int)rxstr_p[2]))
        {
            sw = (uint32_t)strtoul(&rxstr_p[2], NULL, 10);
        }
        else
        {
            AAUART_PutString(ERR);
            return;
        }
        _fSweep = sw;
        AAUART_PutString(OK);
        return;
    }

    if (rxstr_p == strstr(rxstr_p, "frx"))
    {
        uint32_t steps = 0;
        uint32_t fint;
        uint32_t fstep;

        if(isdigit((int)rxstr_p[3]))
        {
            steps = (uint32_t)strtoul(&rxstr_p[3], NULL, 10);
        }
        else
        {
            AAUART_PutString(ERR);
            return;
        }
        if (steps == 0 || steps > FRX_MAX_STEPS)
        {
            AAUART_PutString(ERR);
            return;
        }
        if (_fSweep / 2 > _fCenter)
            fint = BAND_FMIN;
        else
            fint = _fCenter - _fSweep / 2;
        fstep = _fSweep / steps;
        steps += 1;
        char txstr[64];
        while (steps--)
        {
            DSP_RX rx;

            DSP_Measure(fint, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
            rx = DSP_MeasuredZ();
            while(AAUART_IsBusy())
                Sleep(0); //prevent overwriting the data being transmitted
            sprintf(txstr, "%.6f,%.2f,%.2f\r", ((float)fint) / 1000000., crealf(rx), cimagf(rx));
            AAUART_PutString(txstr);
            if (io == &chanUsb && CDCSER_OutputStopped())
                return;
            fint += fstep;
        }
        AAUART_PutString(OK);

        return;
    }
    AAUART_PutString(ERR);
}
