/*
 * Mini1300 2.4.2 : port série USB natif (classe CDC ACM) sur la prise USB FS (CN13).
 *
 * L'ordinateur y voit un port série (macOS : /dev/cu.usbmodem…, Linux : /dev/ttyACM0,
 * Windows : COMx, pilote intégré). Mêmes identifiants USB qu'un NanoVNA (0483:5740),
 * pour que les logiciels qui le cherchent le trouvent. La vitesse choisie côté ordinateur
 * est sans effet. Le protocole est celui du port série et du port TCP 5025
 * (AA-600 / NanoVNA, aa600emul.c), traité dans la boucle du menu principal.
 *
 * La prise USB HS (CN12, USB Transfer) et la prise du ST-Link ne sont pas concernées :
 * la pile USB est instanciée une seconde fois (id 1 = FS, voir usbd_conf.c).
 * Licence GPL v3.
 */
#include <string.h>
#include "stm32f7xx_hal.h"
#include "usbd_core.h"
#include "usbd_ctlreq.h"
#include "usbd_ioreq.h"
#include "usbd_cdcser.h"

#define CDC_VID         0x0483
#define CDC_PID         0x5740
#define EP_OUT          0x01
#define EP_IN           0x81
#define EP_CMD          0x82
#define PKT             64
#define CFG_LEN         67

#define RXQ 2048
#define TXQ 4096

static USBD_HandleTypeDef hUsbFS;
static volatile uint8_t rxq[RXQ], txq[TXQ];
static volatile uint32_t rxh, rxt, txh, txt;
static uint8_t rxpkt[PKT] __attribute__((aligned(4)));
static uint8_t txpkt[PKT] __attribute__((aligned(4)));
static volatile int txBusy, rxPaused, lastLen, newClient, dtr, started;
static uint8_t lineCoding[7] __attribute__((aligned(4))) = { 0x00, 0x96, 0x00, 0x00, 0, 0, 8 }; /* 38400 8N1 */
static uint8_t strDesc[0x80] __attribute__((aligned(4)));
static uint8_t serialDesc[2 + 2 * 12] __attribute__((aligned(4)));

/* ---------- descripteurs ---------- */

static uint8_t devDesc[USB_LEN_DEV_DESC] __attribute__((aligned(4))) = {
    0x12, USB_DESC_TYPE_DEVICE, 0x00, 0x02, /* USB 2.0 */
    0x02, 0x00, 0x00,                       /* classe CDC */
    USB_MAX_EP0_SIZE,
    LOBYTE(CDC_VID), HIBYTE(CDC_VID), LOBYTE(CDC_PID), HIBYTE(CDC_PID),
    0x00, 0x02,                             /* bcdDevice 2.00 */
    USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR, 1
};

static uint8_t langDesc[4] __attribute__((aligned(4))) = { 4, USB_DESC_TYPE_STRING, 0x09, 0x04 };

static uint8_t cfgDesc[CFG_LEN] __attribute__((aligned(4))) = {
    9, USB_DESC_TYPE_CONFIGURATION, CFG_LEN, 0, 2, 1, 0, 0xC0, 0x32,
    /* interface 0 : communication */
    9, USB_DESC_TYPE_INTERFACE, 0, 0, 1, 0x02, 0x02, 0x01, 0,
    5, 0x24, 0x00, 0x10, 0x01,              /* header, CDC 1.10 */
    5, 0x24, 0x01, 0x00, 0x01,              /* call management */
    4, 0x24, 0x02, 0x02,                    /* ACM : line coding, control line state */
    5, 0x24, 0x06, 0x00, 0x01,              /* union 0 -> 1 */
    7, USB_DESC_TYPE_ENDPOINT, EP_CMD, USBD_EP_TYPE_INTR, 8, 0, 0x10,
    /* interface 1 : données */
    9, USB_DESC_TYPE_INTERFACE, 1, 0, 2, 0x0A, 0x00, 0x00, 0,
    7, USB_DESC_TYPE_ENDPOINT, EP_OUT, USBD_EP_TYPE_BULK, PKT, 0, 0,
    7, USB_DESC_TYPE_ENDPOINT, EP_IN, USBD_EP_TYPE_BULK, PKT, 0, 0,
};

static uint8_t qualDesc[USB_LEN_DEV_QUALIFIER_DESC] __attribute__((aligned(4))) = {
    USB_LEN_DEV_QUALIFIER_DESC, USB_DESC_TYPE_DEVICE_QUALIFIER, 0x00, 0x02, 0x02, 0x00, 0x00, 0x40, 0x01, 0x00
};

static uint8_t *d_dev(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; *len = sizeof(devDesc); return devDesc; }
static uint8_t *d_lang(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; *len = sizeof(langDesc); return langDesc; }
static uint8_t *d_str(const char *t, uint16_t *len) { USBD_GetString((uint8_t *)t, strDesc, len); return strDesc; }
static uint8_t *d_mfc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return d_str("EU1KY Mini1300", len); }
static uint8_t *d_prod(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return d_str("Mini1300 antenna analyzer", len); }
static uint8_t *d_cfg(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return d_str("CDC", len); }
static uint8_t *d_itf(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return d_str("Mini1300 serial", len); }
static uint8_t *d_serial(USBD_SpeedTypeDef s, uint16_t *len)
{   /* numéro de série tiré de l'identifiant unique du STM32 */
    (void)s;
    uint32_t v[2] = { *(uint32_t *)(UID_BASE) + *(uint32_t *)(UID_BASE + 8), *(uint32_t *)(UID_BASE + 4) };
    serialDesc[0] = sizeof(serialDesc);
    serialDesc[1] = USB_DESC_TYPE_STRING;
    for (int i = 0; i < 12; i++)
    {
        uint32_t n = i < 8 ? (v[0] >> (28 - 4 * i)) & 0xF : (v[1] >> (28 - 4 * (i - 8))) & 0xF;
        serialDesc[2 + 2 * i] = n < 10 ? '0' + n : 'A' + n - 10;
        serialDesc[3 + 2 * i] = 0;
    }
    *len = sizeof(serialDesc);
    return serialDesc;
}

static USBD_DescriptorsTypeDef cdcDesc = { d_dev, d_lang, d_mfc, d_prod, d_serial, d_cfg, d_itf };

/* ---------- échanges ---------- */

static uint32_t rx_room(void) { return (rxt + RXQ - rxh - 1) % RXQ; }

static void arm_rx(USBD_HandleTypeDef *pdev)
{
    if (rx_room() >= PKT)
    {
        rxPaused = 0;
        USBD_LL_PrepareReceive(pdev, EP_OUT, rxpkt, PKT);
    }
    else
        rxPaused = 1;
}

/* appelé sous interruption USB FS, ou avec elle masquée */
static void kick_tx(USBD_HandleTypeDef *pdev)
{
    if (txBusy || pdev->dev_state != USBD_STATE_CONFIGURED)
        return;
    uint32_t n = 0;
    while (n < PKT && txt != txh)
    {
        txpkt[n++] = txq[txt];
        txt = (txt + 1) % TXQ;
    }
    if (n == 0)
    {
        if (lastLen == PKT)
        {   /* paquet plein en dernier : un paquet vide termine le transfert */
            lastLen = 0;
            txBusy = 1;
            USBD_LL_Transmit(pdev, EP_IN, txpkt, 0);
        }
        return;
    }
    lastLen = n;
    txBusy = 1;
    USBD_LL_Transmit(pdev, EP_IN, txpkt, n);
}

//Appel dans l'interruption USB ou sous IRQ USB masquée.
static void reset_queues(void)
{
    rxh = rxt = txh = txt = 0;
    txBusy = lastLen = 0;
}

static int outputStopped;

static uint8_t c_init(USBD_HandleTypeDef *pdev, uint8_t cfgidx)
{
    (void)cfgidx;
    USBD_LL_OpenEP(pdev, EP_IN, USBD_EP_TYPE_BULK, PKT);
    USBD_LL_OpenEP(pdev, EP_OUT, USBD_EP_TYPE_BULK, PKT);
    USBD_LL_OpenEP(pdev, EP_CMD, USBD_EP_TYPE_INTR, 8);
    reset_queues();
    arm_rx(pdev);
    return USBD_OK;
}

static uint8_t c_deinit(USBD_HandleTypeDef *pdev, uint8_t cfgidx)
{
    (void)cfgidx;
    USBD_LL_CloseEP(pdev, EP_IN);
    USBD_LL_CloseEP(pdev, EP_OUT);
    USBD_LL_CloseEP(pdev, EP_CMD);
    reset_queues();
    rxPaused = newClient = dtr = 0;
    return USBD_OK;
}

static uint8_t c_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
    static uint8_t alt = 0;
    switch (req->bmRequest & USB_REQ_TYPE_MASK)
    {
    case USB_REQ_TYPE_CLASS:
        switch (req->bRequest)
        {
        case 0x20: /* SET_LINE_CODING */
            USBD_CtlPrepareRx(pdev, lineCoding, sizeof(lineCoding));
            break;
        case 0x21: /* GET_LINE_CODING */
            USBD_CtlSendData(pdev, lineCoding, sizeof(lineCoding));
            break;
        case 0x22: /* SET_CONTROL_LINE_STATE : bit 0 = DTR (port ouvert) */
        {
            int d = req->wValue & 1;
            if (d != dtr)
            {
                if (txBusy)
                    USBD_LL_FlushEP(pdev, EP_IN);
                reset_queues();
                if (rxPaused)
                    arm_rx(pdev);
                newClient = d;
            }
            dtr = d;
            break;
        }
        default: /* SEND_BREAK et autres : acceptés sans effet */
            break;
        }
        break;
    default:
        if (req->bRequest == USB_REQ_GET_INTERFACE)
            USBD_CtlSendData(pdev, &alt, 1);
        else if (req->bRequest != USB_REQ_SET_INTERFACE)
        {
            USBD_CtlError(pdev, req);
            return USBD_FAIL;
        }
        break;
    }
    return USBD_OK;
}

static uint8_t c_dataout(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if (epnum != EP_OUT)
        return USBD_OK;
    uint32_t n = USBD_LL_GetRxDataSize(pdev, epnum);
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t h = (rxh + 1) % RXQ;
        if (h == rxt) break;
        rxq[rxh] = rxpkt[i];
        rxh = h;
    }
    arm_rx(pdev);
    return USBD_OK;
}

static uint8_t c_datain(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    if ((epnum | 0x80) == EP_IN)
    {
        txBusy = 0;
        kick_tx(pdev);
    }
    return USBD_OK;
}

static uint8_t *c_cfgdesc(uint16_t *len) { *len = sizeof(cfgDesc); return cfgDesc; }
static uint8_t *c_qualdesc(uint16_t *len) { *len = sizeof(qualDesc); return qualDesc; }

static USBD_ClassTypeDef cdcClass = {
    c_init, c_deinit, c_setup, NULL, NULL, c_datain, c_dataout, NULL, NULL, NULL,
    c_cfgdesc, c_cfgdesc, c_cfgdesc, c_qualdesc,
};

/* ---------- interface pour le firmware ---------- */

void CDCSER_Init(void)
{
    if (started)
        return;
    USBD_Init(&hUsbFS, &cdcDesc, 1); /* id 1 : prise USB FS (usbd_conf.c) */
    USBD_RegisterClass(&hUsbFS, &cdcClass);
    USBD_Start(&hUsbFS);
    started = 1;
}

int CDCSER_IsConnected(void)
{
    return started && hUsbFS.dev_state == USBD_STATE_CONFIGURED; /* sans DTR : certains logiciels ne le lèvent pas */
}

int CDCSER_TakeNewClient(void)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    int n = newClient;
    newClient = 0;
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return n;
}

int CDCSER_Available(void)
{
    return !newClient && rxh != rxt;
}

int CDCSER_Getchar(void)
{
    int c = -1;
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    if (CDCSER_Available())
    {
        c = rxq[rxt];
        rxt = (rxt + 1) % RXQ;
        if (rxPaused && rx_room() >= PKT)
            arm_rx(&hUsbFS);
    }
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return c;
}

void CDCSER_BeginCommand(void)
{
    outputStopped = 0;
}

int CDCSER_OutputStopped(void)
{
    return outputStopped || newClient || !CDCSER_IsConnected();
}

void CDCSER_PutString(const char *s)
{
    uint32_t t0 = HAL_GetTick();
    while (*s && !CDCSER_OutputStopped())
    {
        HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
        if (!CDCSER_OutputStopped())
        {
            while (*s && (txh + 1) % TXQ != txt)
            {
                txq[txh] = (uint8_t)*s++;
                txh = (txh + 1) % TXQ;
                t0 = HAL_GetTick();
            }
            kick_tx(&hUsbFS);
            if (*s && HAL_GetTick() - t0 >= 1000)
            {
                txh = txt = 0;
                outputStopped = 1;
            }
        }
        HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    }
}

uint32_t CDCSER_IsBusy(void)
{
    return 0;
}
