/*
 * Mini1300 2.0 : audio et PTT par le réseau.
 *
 * Mode « Audio réseau », lancé par /api/audio?on=1 depuis le menu principal :
 *  - le codec est configuré comme pour Audio DSP / Voice Keyer (entrée micro numérique 2, sortie casque, 16 kHz),
 *  - l'audio capté part en UDP vers le client, l'audio reçu du client sort sur le casque,
 *  - le PTT (PB4, comme le Voice Keyer) suit l'indicateur des paquets du client.
 * Paquets UDP, port 5026, dans les deux sens :
 *    octets 0-1 'M','A' ; 2 drapeaux (bit 0 = PTT) ; 3 numéro de séquence ;
 *    puis échantillons mono 16 bits signés, petit-boutiste, 16 kHz (au plus 512).
 * Sécurités : PTT relâché si plus de paquet depuis 400 ms ; mode quitté si plus de paquet depuis 10 s,
 * par /api/audio?on=0, ou par le bouton Exit de l'écran.
 *
 * 2.2-1 : pendant l'écran Audio DSP, /api/audio?on=1 répond tout de suite et le son filtré de l'écran
 * (celui du casque) part vers le client dans les mêmes paquets ; l'audio reçu du client est ignoré.
 * Arrêt par /api/audio?on=0, à la sortie de l'écran ou si plus de paquet du client depuis 10 s.
 *
 * PTT seul (sans audio, utilisable dans tous les écrans) : /api/ptt?on=1 doit être renouvelé au moins toutes
 * les 2 s, sinon le PTT retombe (NETAUDIO_Poll, appelé par NET_Poll).
 * Licence GPL v3.
 */
#include <string.h>
#include <stdio.h>
#include "stm32f7xx_hal.h"
#include "stm32746g_discovery_audio.h"
#include "lwip/udp.h"
#include "netmain.h"
#include "netaudio.h"
#include "audioirq.h"
#include "gpio_control.h"
#include "stm32746g_discovery_lcd.h"
#include "LCD.h"
#include "font.h"
#include "touch.h"
#include "dsp.h"

#define HALF_SAMPLES   128              /* échantillons mono par demi-tampon DMA (8 ms) */
#define DMA_INT16      (HALF_SAMPLES * 4) /* stéréo, deux moitiés */
#define PLAY_RING      8192             /* 512 ms à 16 kHz */
#define PLAY_TARGET    1024             /* latence visée : 64 ms */
#define PKT_MAX        512

extern volatile uint8_t Audio_Status;

static int16_t __attribute__((section(".user_sdram"), aligned(32))) bufIn[DMA_INT16];
static int16_t __attribute__((section(".user_sdram"), aligned(32))) bufOut[DMA_INT16];
static int16_t __attribute__((section(".user_sdram"))) ring[PLAY_RING];
static volatile uint32_t rHead = 0, rTail = 0;
static int primed = 0;

static struct udp_pcb *upcb = NULL;
static ip_addr_t peer;
static u16_t peerPort = 0;
static volatile uint32_t lastRx = 0;
static volatile int pttReq = 0;
static volatile int stopReq = 0;
static int running = 0;
static uint8_t txSeq = 0;

static int16_t txAcc[2 * HALF_SAMPLES];
static uint32_t txCount = 0;
static uint32_t lvlIn = 0, lvlOut = 0;
static uint32_t pktRx = 0, pktTx = 0, underruns = 0;

/* 2.2-1 : écoute de l'écran Audio DSP */
static volatile int dspScreen = 0;
static volatile int dspMon = 0;

/* PTT par HTTP */
static int httpPtt = 0;
static uint32_t httpPttUntil = 0;

static uint32_t ring_fill(void)
{
    return (rHead - rTail) & (PLAY_RING - 1);
}

static void udp_rx(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    (void)arg; (void)pcb;
    uint8_t hdr[4];
    if (p->tot_len < 4 || pbuf_copy_partial(p, hdr, 4, 0) != 4 || hdr[0] != 'M' || hdr[1] != 'A')
    {
        pbuf_free(p);
        return;
    }
    ip_addr_copy(peer, *addr);
    peerPort = port;
    lastRx = HAL_GetTick();
    pttReq = hdr[2] & 1;
    pktRx++;
    if (running)
    {
        uint32_t n = (p->tot_len - 4) / 2;
        if (n > PKT_MAX) n = PKT_MAX;
        int16_t s[PKT_MAX];
        pbuf_copy_partial(p, s, (u16_t)(n * 2), 4);
        for (uint32_t i = 0; i < n; i++)
        {
            if (ring_fill() >= PLAY_RING - 1)
                rTail = (rTail + 1) & (PLAY_RING - 1); /* trop plein : on jette le plus ancien */
            ring[rHead] = s[i];
            rHead = (rHead + 1) & (PLAY_RING - 1);
        }
    }
    pbuf_free(p);
}

void NETAUDIO_Init(void)
{
    upcb = udp_new();
    if (!upcb) return;
    if (udp_bind(upcb, IP_ADDR_ANY, NETAUDIO_PORT) != ERR_OK)
    {
        udp_remove(upcb);
        upcb = NULL;
        return;
    }
    udp_recv(upcb, udp_rx, NULL);
}

void NETAUDIO_SetPtt(int on, uint32_t holdMs)
{
    if (on)
    {
        httpPtt = 1;
        httpPttUntil = HAL_GetTick() + (holdMs ? holdMs : 2000);
        SET_PTT(1);
    }
    else if (httpPtt)
    {
        httpPtt = 0;
        SET_PTT(0);
    }
}

void NETAUDIO_Poll(void)
{
    if (httpPtt && (int32_t)(HAL_GetTick() - httpPttUntil) > 0)
    {
        httpPtt = 0;
        SET_PTT(0); /* le client a cessé de renouveler : sécurité */
    }
}

void NETAUDIO_Stop(void)
{
    stopReq = 1;
    dspMon = 0;
}

int NETAUDIO_IsRunning(void)
{
    return running;
}

int NETAUDIO_Status(char *buf, int len)
{
    return snprintf(buf, len, "{\"audio\":%s,\"ptt\":%s,\"rx_pkts\":%lu,\"tx_pkts\":%lu,\"underruns\":%lu}",
                    (running || dspMon) ? "true" : "false", ptt_status ? "true" : "false",
                    (unsigned long)pktRx, (unsigned long)pktTx, (unsigned long)underruns);
}

/* ---------- écran ---------- */

#define BG     LCD_RGB(18, 20, 26)
#define BAR    LCD_RGB(30, 33, 42)
#define EXIT_X0 380
#define EXIT_Y0 222
#define EXIT_X1 470
#define EXIT_Y1 262

static void draw_static(void)
{
    BSP_LCD_SelectLayer(0);
    LCD_FillAll(BG);
    BSP_LCD_SelectLayer(1);
    LCD_FillAll(BG);
    LCD_ShowActiveLayerOnly();
    LCD_FillRect(LCD_MakePoint(0, 0), LCD_MakePoint(479, 34), BAR);
    FONT_Write(FONT_FRANBIG, LCD_WHITE, BAR, 10, 2, "Network audio");
    FONT_Write(FONT_FRAN, LCD_RGB(170, 176, 190), BAR, 220, 10, "UDP 5026  -  controlled from the app");
    FONT_Write(FONT_FRAN, LCD_RGB(170, 176, 190), BG, 20, 60, "To the computer (mic / input)");
    FONT_Write(FONT_FRAN, LCD_RGB(170, 176, 190), BG, 20, 120, "From the computer (headphone output)");
    LCD_FillRoundRect(LCD_MakePoint(EXIT_X0, EXIT_Y0), LCD_MakePoint(EXIT_X1, EXIT_Y1), 6, LCD_RGB(244, 67, 54));
    FONT_Write(FONT_FRAN, LCD_WHITE, LCD_RGB(244, 67, 54), EXIT_X0 + 30, EXIT_Y0 + 12, "Exit");
}

static void draw_level(int y, uint32_t lvl, LCDColor col)
{
    /* lvl : crête 0..32767, échelle logarithmique grossière sur 440 px */
    int w = 0;
    while (lvl > 16 && w < 440) { lvl = (lvl * 7) / 8; w += 8; }
    if (w > 440) w = 440;
    if (w > 0)
        LCD_FillRect(LCD_MakePoint(20, y), LCD_MakePoint(20 + w, y + 22), col);
    if (w < 440)
        LCD_FillRect(LCD_MakePoint(20 + w + 1, y), LCD_MakePoint(460, y + 22), LCD_RGB(40, 44, 56));
}

static int lastConnected = -1;

static void draw_dynamic(void)
{
    char t[64];
    draw_level(82, lvlIn, LCD_RGB(33, 150, 243));
    draw_level(142, lvlOut, LCD_RGB(0, 168, 150));
    LCDColor pc = ptt_status ? LCD_RGB(244, 67, 54) : LCD_RGB(55, 71, 79);
    LCD_FillRoundRect(LCD_MakePoint(20, 182), LCD_MakePoint(160, 212), 6, pc);
    FONT_Write(FONT_FRAN, LCD_WHITE, pc, 52, 190, ptt_status ? "PTT  TX" : "PTT  RX");
    int connected = peerPort && (HAL_GetTick() - lastRx) < 1000;
    if (connected)
        snprintf(t, sizeof(t), "Client %s", ipaddr_ntoa(&peer));
    else
        snprintf(t, sizeof(t), "Waiting for the computer...");
    if (connected != lastConnected)
    {/* le texte change de longueur : effacer l'ancien */
        LCD_FillRect(LCD_MakePoint(176, 184), LCD_MakePoint(372, 212), BG);
        lastConnected = connected;
    }
    FONT_Write(FONT_FRAN, LCD_WHITE, BG, 180, 190, t);
    snprintf(t, sizeof(t), "Packets %lu / %lu   Gaps %lu      ", (unsigned long)pktTx, (unsigned long)pktRx,
             (unsigned long)underruns);
    FONT_Write(FONT_FRAN, LCD_RGB(170, 176, 190), BG, 20, 236, t);
}

/* ---------- envoi au client ---------- */

static void send_acc(void)
{
    if (upcb && peerPort && (HAL_GetTick() - lastRx) < 2000)
    {
        struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 4 + txCount * 2, PBUF_RAM);
        if (p)
        {
            uint8_t *d = (uint8_t *)p->payload;
            d[0] = 'M'; d[1] = 'A'; d[2] = ptt_status ? 1 : 0; d[3] = txSeq++;
            memcpy(d + 4, txAcc, txCount * 2);
            if (udp_sendto(upcb, p, &peer, peerPort) == ERR_OK)
                pktTx++;
            pbuf_free(p);
        }
    }
    txCount = 0;
}

/* ---------- 2.2-1 : écoute de l'écran Audio DSP ---------- */

void NETAUDIO_DspBegin(void)
{
    dspMon = 0;
    txCount = 0;
    dspScreen = 1;
}

void NETAUDIO_DspEnd(void)
{
    dspScreen = 0;
    dspMon = 0;
    txCount = 0;
}

int NETAUDIO_DspActive(void)
{
    return dspScreen;
}

void NETAUDIO_DspStart(void)
{
    txCount = 0;
    lastRx = HAL_GetTick();
    dspMon = 1;
}

void NETAUDIO_DspFeed(const int16_t *stereo, int frames)
{
    if (!dspMon)
        return;
    if (HAL_GetTick() - lastRx > 10000)
    {
        dspMon = 0; /* plus de client */
        return;
    }
    for (int i = 0; i < frames; i++)
    {
        txAcc[txCount++] = stereo[i * 2]; /* voie gauche, comme le mode audio réseau */
        if (txCount >= 2 * HALF_SAMPLES)
            send_acc();
    }
}

/* ---------- traitement d'un demi-tampon ---------- */

static void process_half(int16_t *in, int16_t *out)
{
    uint32_t pin = 0, pout = 0;
    /* capture : voie gauche, comme Audio DSP */
    for (int i = 0; i < HALF_SAMPLES; i++)
    {
        int16_t s = in[i * 2];
        txAcc[txCount++] = s;
        uint32_t a = s < 0 ? -s : s;
        if (a > pin) pin = a;
    }
    if (txCount >= 2 * HALF_SAMPLES)
        send_acc();
    /* lecture : tampon de gigue */
    if (!primed && ring_fill() >= PLAY_TARGET)
        primed = 1;
    for (int i = 0; i < HALF_SAMPLES; i++)
    {
        int16_t s = 0;
        if (primed)
        {
            if (ring_fill() > 0)
            {
                s = ring[rTail];
                rTail = (rTail + 1) & (PLAY_RING - 1);
            }
            else
            {
                primed = 0;
                underruns++;
            }
        }
        out[i * 2] = s;
        out[i * 2 + 1] = s;
        uint32_t a = s < 0 ? -s : s;
        if (a > pout) pout = a;
    }
    /* trop de retard accumulé : on rattrape */
    if (ring_fill() > 3 * PLAY_TARGET)
        rTail = (rHead - PLAY_TARGET) & (PLAY_RING - 1);
    lvlIn = (lvlIn * 7 + pin) / 8 > pin ? (lvlIn * 7 + pin) / 8 : pin;
    lvlOut = (lvlOut * 7 + pout) / 8 > pout ? (lvlOut * 7 + pout) / 8 : pout;
}

/* attend la prochaine moitié de tampon DMA prête ; renvoie AUDIO_TRANSFER_HALF / _COMPLETE, ou NONE après 50 ms */
static uint8_t wait_audio(void)
{
    uint32_t t0 = HAL_GetTick();
    while (HAL_GetTick() - t0 < 50)
    {
        __disable_irq();
        uint8_t st = Audio_Status;
        Audio_Status = AUDIO_TRANSFER_NONE;
        __enable_irq();
        if (st == AUDIO_TRANSFER_HALF || st == AUDIO_TRANSFER_COMPLETE)
            return st;
        NET_Poll();
    }
    return AUDIO_TRANSFER_NONE;
}

/* Boucle du mode audio : ne rend la main qu'à la fin de la session */
void NETAUDIO_Run(void)
{
    LCDPoint pt;
    uint32_t lastDraw = 0;

    running = 1;
    stopReq = 0;
    rHead = rTail = 0;
    primed = 0;
    txCount = 0;
    lastRx = HAL_GetTick();
    lastConnected = -1;
    draw_static();

    memset(bufIn, 0, sizeof(bufIn));
    memset(bufOut, 0, sizeof(bufOut));
    BSP_AUDIO_IN_OUT_Init(INPUT_DEVICE_DIGITAL_MICROPHONE_2, OUTPUT_DEVICE_HEADPHONE, 100, I2S_AUDIOFREQ_16K);
    Audio_Status = AUDIO_TRANSFER_NONE;
    BSP_AUDIO_IN_Record((uint16_t *)bufIn, DMA_INT16);
    BSP_AUDIO_OUT_SetAudioFrameSlot(CODEC_AUDIOFRAME_SLOT_02);
    BSP_AUDIO_OUT_Play((uint16_t *)bufOut, DMA_INT16 * 2);
    BSP_AUDIO_IN_SetVolume(100);
    BSP_AUDIO_OUT_SetVolume(80);
    BSP_AUDIO_OUT_SetMute(AUDIO_MUTE_OFF);

    while (!stopReq)
    {
        /* la moitié traitée est celle que le DMA vient de finir, quel que soit l'ordre des événements */
        uint8_t st = wait_audio();
        if (st == AUDIO_TRANSFER_HALF)
            process_half(&bufIn[0], &bufOut[0]);
        else if (st == AUDIO_TRANSFER_COMPLETE)
            process_half(&bufIn[DMA_INT16 / 2], &bufOut[DMA_INT16 / 2]);

        uint32_t now = HAL_GetTick();
        /* PTT suivi des paquets, relâché si le flux s'arrête */
        int want = pttReq && (now - lastRx) < 400;
        if (!httpPtt && want != ptt_status)
            SET_PTT(want ? 1 : 0);
        if (now - lastRx > 10000)
            break; /* plus de client */
        if (now - lastDraw > 120)
        {
            lastDraw = now;
            draw_dynamic();
            if (TOUCH_Poll(&pt) && pt.x >= EXIT_X0 && pt.y + 5 >= EXIT_Y0)
                break;
        }
    }

    SET_PTT(0);
    httpPtt = 0;
    BSP_AUDIO_OUT_SetMute(AUDIO_MUTE_ON);
    BSP_AUDIO_OUT_Stop(CODEC_PDWN_SW);
    BSP_AUDIO_IN_Stop(CODEC_PDWN_SW);
    DSP_Init(); /* rend le codec à la mesure */
    while (TOUCH_IsPressed());
    running = 0;
}
