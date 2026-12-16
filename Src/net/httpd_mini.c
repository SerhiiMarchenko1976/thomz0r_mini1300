/*
 * Mini1300 : API réseau JSON sur HTTP (LwIP raw, port 80), une requête par connexion.
 * Pas de page web dans le firmware : l'interface est l'application Mac/PC mini1300-app (github.com/thomz0r/mini1300-app).
 *
 * Réponses immédiates (servies depuis NET_Poll, dans n'importe quel écran) :
 *   /api/info            état de l'appareil (JSON)
 *   /api/screen          image de l'écran (RGB565 compressé RLE, voir la page web)
 *   /api/touch?x=&y=&ms= appui virtuel (150 ms par defaut, maximum 3000 ms)
 * Réponses différées (traitées par HTTPD_Process() dans la boucle du menu principal,
 * car elles utilisent le générateur et la chaîne de mesure) :
 *   /api/sweep?f1=&f2=&n=   balayage, renvoie f, R, X (JSON)
 *   /api/measure?f=         mesure en un point
 *   /api/gen?f=             générateur sur f (Hz), f=0 l'arrête
 *   /api/config?cable=&nscans=  cable (0..3000 cm), moyennes (1,3,5,7,9,11,15)
 *   /api/rf?f=&mode=off|on diagnostic du bruit ou de la mesure RF
 *   /api/cal                etat des calibrations
 *   /api/oslfile?n=&off=    lecture par blocs, A..P = 0..15, HW = 16..18, offset en octets
 *   /api/sdput?p=&off=&d=  HELP_DEV_UPLOAD uniquement, bloc hexadecimal sous HELP/
 *   /api/audio?on=1         mode audio réseau (voir netaudio.c) ; on=0 l'arrête (immédiat)
 * Pendant l'écran Audio DSP, /api/audio?on=1 est immédiat : le son filtré de l'écran part vers le client (2.2-1).
 * Immédiat aussi : /api/audio (état), /api/ptt?on=0|1&ms= (PTT seul, à renouveler avant ms, 2 s par défaut)
 * Si le menu principal n'est pas affiché, ces requêtes reçoivent 503 et un message.
 * Licence GPL v3.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <complex.h>
#include <math.h>
#include "stm32f7xx_hal.h"
#include "lwip/tcp.h"
#include "netmain.h"
#include "netaudio.h"
#include "httpd_mini.h"
#include "config.h"
#include "dsp.h"
#include "gen.h"
#include "oslfile.h"
#include "ff.h"
#include "stm32746g_discovery.h"
#include "infownd.h"

#define HTTP_PORT     80
#define NSLOTS        4
#define REQ_MAX       1536   /* ligne de requête + en-têtes (contrôle Sec-Fetch-Site) */
#define BODY_MAX      (48 * 1024)
#define SWEEP_MAX     801
#define SCREEN_W      480
#define SCREEN_H      272
#define JOB_WAIT_MS   1500   /* menu principal absent depuis plus longtemps : 503 */

extern void Sleep(uint32_t);
extern uint32_t NET_MaxGap;

typedef enum { ST_FREE = 0, ST_READ, ST_JOB, ST_SEND, ST_CLOSING } SLOT_STATE;
typedef enum { JOB_NONE = 0, JOB_SWEEP, JOB_MEASURE, JOB_RF, JOB_GEN, JOB_CONFIG, JOB_AUDIO, JOB_CAL, JOB_FILE, JOB_SDPUT } JOB_KIND;

typedef struct
{
    SLOT_STATE st;
    struct tcp_pcb *pcb;
    char req[REQ_MAX + 1];
    uint32_t reqlen;
    char hdr[256];
    uint32_t hdrlen, hdrsent;
    const uint8_t *body;
    uint32_t bodylen, bodysent;
    uint32_t t0;
    JOB_KIND job;
    uint32_t a1, a2, a3;
    int screen; /* ce créneau utilise le tampon d'écran */
    int crosssite; /* en-tête Sec-Fetch-Site: cross-site reçu */
} SLOT;

static SLOT slots[NSLOTS];
static char __attribute__((section(".user_sdram"))) bodybuf[NSLOTS][BODY_MAX];
static uint16_t __attribute__((section(".sdram_b1"))) scrbuf[SCREEN_W * SCREEN_H * 2 + 8];
static int scrbusy = 0;
static volatile uint32_t mainAlive = 0;
static SLOT *jobSlot = NULL;   /* créneau dont le travail est en cours (HTTPD_Process) */
#define jobRunning (jobSlot != NULL)

/* ---------- utilitaires ---------- */

static int q_get(const char *query, const char *key, char *out, int outsz)
{
    int kl = strlen(key);
    const char *p = query;
    while (p && *p)
    {
        if (strncmp(p, key, kl) == 0 && p[kl] == '=')
        {
            p += kl + 1;
            int i = 0;
            while (*p && *p != '&' && *p != ' ' && i < outsz - 1)
                out[i++] = *p++;
            out[i] = '\0';
            return 1;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return 0;
}

static uint32_t q_u32(const char *query, const char *key, uint32_t def)
{
    char v[24];
    if (!q_get(query, key, v, sizeof(v)))
        return def;
    return (uint32_t)strtoul(v, NULL, 10);
}

/* l'en-tête Sec-Fetch-Site vaut-il cross-site ? (recherche insensible à la casse) */
static int has_crosssite(const char *req)
{
    static const char key[] = "\nsec-fetch-site:";
    for (const char *p = req; *p; p++)
    {
        int i = 0;
        while (key[i] && p[i] && (p[i] | 0x20) == (key[i] | 0x20))
            i++;
        if (key[i] == '\0')
        {
            p += i;
            while (*p == ' ')
                p++;
            return strncmp(p, "cross-site", 10) == 0;
        }
    }
    return 0;
}

static void slot_free(SLOT *s)
{
    if (s->screen)
        scrbusy = 0;
    memset(s, 0, sizeof(*s));
    s->st = ST_FREE;
}

/* renvoie ERR_ABRT si la connexion a dû être interrompue (à propager depuis un rappel) */
static err_t slot_close(SLOT *s)
{
    err_t r = ERR_OK;
    struct tcp_pcb *pcb = s->pcb;
    if (pcb)
    {
        tcp_arg(pcb, NULL);
        tcp_recv(pcb, NULL);
        tcp_sent(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_poll(pcb, NULL, 0);
        if (tcp_close(pcb) != ERR_OK)
        {
            tcp_abort(pcb);
            r = ERR_ABRT;
        }
    }
    slot_free(s);
    return r;
}

/* interruption franche : rien ne sera retransmis depuis un tampon qui va être réutilisé */
static err_t slot_abort(SLOT *s)
{
    struct tcp_pcb *pcb = s->pcb;
    if (pcb)
    {
        tcp_arg(pcb, NULL);
        tcp_recv(pcb, NULL);
        tcp_sent(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_poll(pcb, NULL, 0);
        tcp_abort(pcb);
    }
    slot_free(s);
    return pcb ? ERR_ABRT : ERR_OK;
}

static void slot_push(SLOT *s)
{
    struct tcp_pcb *pcb = s->pcb;
    if (!pcb || s->st != ST_SEND)
        return;
    while (s->hdrsent < s->hdrlen)
    {
        uint32_t room = tcp_sndbuf(pcb), n = s->hdrlen - s->hdrsent;
        if (room == 0) break;
        if (n > room) n = room;
        if (tcp_write(pcb, s->hdr + s->hdrsent, (u16_t)n, TCP_WRITE_FLAG_COPY | TCP_WRITE_FLAG_MORE) != ERR_OK)
            break;
        s->hdrsent += n;
    }
    while (s->hdrsent == s->hdrlen && s->bodysent < s->bodylen)
    {
        uint32_t room = tcp_sndbuf(pcb), n = s->bodylen - s->bodysent;
        if (room < 536 && room < n) break;
        if (n > room) n = room;
        if (n > 0xFFFF) n = 0xFFFF;
        if (tcp_sndqueuelen(pcb) >= TCP_SND_QUEUELEN - 4) break;
        /* le corps reste valide jusqu'à la fermeture : pas de copie */
        if (tcp_write(pcb, s->body + s->bodysent, (u16_t)n,
                      (s->bodysent + n < s->bodylen) ? TCP_WRITE_FLAG_MORE : 0) != ERR_OK)
            break;
        s->bodysent += n;
    }
    tcp_output(pcb);
}

static void respond(SLOT *s, int code, const char *ctype, const void *body, uint32_t len, int gzip)
{
    const char *txt = code == 200 ? "OK" : code == 404 ? "Not Found" : code == 400 ? "Bad Request" :
                      code == 403 ? "Forbidden" : "Service Unavailable";
    s->hdrlen = snprintf(s->hdr, sizeof(s->hdr),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\n%sCache-Control: no-store\r\n"
        "Connection: close\r\n\r\n",
        code, txt, ctype, (unsigned long)len, gzip ? "Content-Encoding: gzip\r\n" : "");
    s->hdrsent = 0;
    s->body = (const uint8_t *)body;
    s->bodylen = len;
    s->bodysent = 0;
    s->st = ST_SEND;
    slot_push(s);
}

static void respond_json(SLOT *s, int code, int len)
{
    if (len < 0) len = 0;
    if (len >= BODY_MAX) len = BODY_MAX - 1;
    respond(s, code, "application/json", bodybuf[s - slots], (uint32_t)len, 0);
}

static void respond_busy(SLOT *s)
{
    char *b = bodybuf[s - slots];
    int n = snprintf(b, BODY_MAX, "{\"error\":\"busy\",\"msg\":\"Revenez au menu principal du Mini1300 pour mesurer\"}");
    respond_json(s, 503, n);
}

/* ---------- réponses immédiates ---------- */

static uint32_t screen_rle(void)
{
    /* couche visible : la plus haute activée */
    const uint32_t *fb;
    if (LTDC_Layer2->CR & LTDC_LxCR_LEN)
        fb = (const uint32_t *)LTDC_Layer2->CFBAR;
    else
        fb = (const uint32_t *)LTDC_Layer1->CFBAR;
    uint32_t n = 0, i = 0, total = SCREEN_W * SCREEN_H;
    scrbuf[n++] = SCREEN_W;
    scrbuf[n++] = SCREEN_H;
    while (i < total)
    {
        uint32_t c = fb[i];
        uint16_t c565 = (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
        uint32_t run = 1;
        while (i + run < total && run < 0xFFFF)
        {
            uint32_t d = fb[i + run];
            uint16_t d565 = (uint16_t)(((d >> 8) & 0xF800) | ((d >> 5) & 0x07E0) | ((d >> 3) & 0x001F));
            if (d565 != c565) break;
            run++;
        }
        scrbuf[n++] = (uint16_t)run;
        scrbuf[n++] = c565;
        i += run;
    }
    return n * 2;
}

static void api_info(SLOT *s)
{
    char *b = bodybuf[s - slots];
    int alive = (NET_Ticks() - mainAlive) < JOB_WAIT_MS;
    int n = snprintf(b, BODY_MAX,
        "{\"model\":\"Mini1300\",\"version\":\"%s\",\"ip\":\"%s\",\"host\":\"%s.local\","
        "\"fmin\":%lu,\"fmax\":%lu,\"r0\":%lu,\"cable_cm\":%lu,\"vf\":%lu,\"nscans\":%lu,"
        "\"main\":%s,\"busy\":%s,\"uptime\":%lu,\"maxgap\":%lu,\"i2c_recov\":%lu,"
        "\"build\":\"%s\",\"commit\":\"%s\",\"rfboard\":\"%s\",\"xtal\":%lu}",
        AAVERSION_CECV, NET_IpString(), NET_HOSTNAME,
        (unsigned long)CFG_GetParam(CFG_PARAM_BAND_FMIN), (unsigned long)CFG_GetParam(CFG_PARAM_BAND_FMAX),
        (unsigned long)CFG_GetParam(CFG_PARAM_R0), (unsigned long)CFG_GetParam(CFG_PARAM_CABLE_LEN_CM),
        (unsigned long)CFG_GetParam(CFG_PARAM_TDR_VF), (unsigned long)CFG_GetParam(CFG_PARAM_MEAS_NSCANS),
        alive ? "true" : "false", jobRunning ? "true" : "false", (unsigned long)(NET_Ticks() / 1000), (unsigned long)NET_MaxGap,
        (unsigned long)BSP_I2C_GetRecoveries(),
        INFO_BuildDate(), INFO_Commit(), INFO_RfBoard(), (unsigned long)CFG_GetParam(CFG_PARAM_SI5351_XTAL_FREQ)); //2.4.2
    NET_MaxGap = 0;
    respond_json(s, 200, n);
}

static void handle_request(SLOT *s)
{
    char *line = s->req, *path, *query, *sp;
    if (strncmp(line, "GET ", 4) != 0)
    {
        respond(s, 400, "text/plain", "GET seulement\n", 14, 0);
        return;
    }
    if (s->crosssite)
    {/* requête lancée par une page web d'un autre site : refusée (le navigateur l'annonce) */
        respond(s, 403, "text/plain", "Interdit\n", 9, 0);
        return;
    }
    path = line + 4;
    sp = strchr(path, ' ');
    if (sp) *sp = '\0';
    query = strchr(path, '?');
    if (query) *query++ = '\0';
    else query = "";

    if (strcmp(path, "/api/info") == 0)
    {
        api_info(s);
        return;
    }
    if (strcmp(path, "/api/screen") == 0)
    {
        if (scrbusy)
        {
            respond_busy(s);
            return;
        }
        scrbusy = 1;
        s->screen = 1;
        uint32_t len = screen_rle();
        respond(s, 200, "application/octet-stream", scrbuf, len, 0);
        return;
    }
    if (strcmp(path, "/api/touch") == 0)
    {
        uint32_t x = q_u32(query, "x", 9999), y = q_u32(query, "y", 9999), ms = q_u32(query, "ms", 150);
        char *b = bodybuf[s - slots];
        if (x >= SCREEN_W || y >= SCREEN_H || ms > 3000)
        {
            respond_json(s, 400, snprintf(b, BODY_MAX, "{\"error\":\"x,y\"}"));
            return;
        }
        NET_TouchInject((uint16_t)x, (uint16_t)y, ms);
        respond_json(s, 200, snprintf(b, BODY_MAX, "{\"ok\":true}"));
        return;
    }

    if (strcmp(path, "/api/ptt") == 0)
    {
        char *b = bodybuf[s - slots];
        uint32_t on = q_u32(query, "on", 0), ms = q_u32(query, "ms", 2000);
        if (ms > 10000) ms = 10000;
        NETAUDIO_SetPtt(on != 0, ms);
        respond_json(s, 200, NETAUDIO_Status(b, BODY_MAX));
        return;
    }
    if (strcmp(path, "/api/audio") == 0 && q_u32(query, "on", 2) != 1)
    {
        char *b = bodybuf[s - slots];
        if (q_u32(query, "on", 2) == 0)
            NETAUDIO_Stop();
        respond_json(s, 200, NETAUDIO_Status(b, BODY_MAX));
        return;
    }

    if (strcmp(path, "/api/audio") == 0 && NETAUDIO_DspActive())
    {   /* 2.2-1 : écran Audio DSP ouvert : on écoute son son filtré, sans quitter l'écran */
        char *b = bodybuf[s - slots];
        NETAUDIO_DspStart();
        respond_json(s, 200, snprintf(b, BODY_MAX, "{\"audio\":true,\"port\":%d,\"dsp\":true}", NETAUDIO_PORT));
        return;
    }

    JOB_KIND k = JOB_NONE;
    if (strcmp(path, "/api/sweep") == 0)
    {
        k = JOB_SWEEP;
        s->a1 = q_u32(query, "f1", 1000000);
        s->a2 = q_u32(query, "f2", 30000000);
        s->a3 = q_u32(query, "n", 101);
    }
    else if (strcmp(path, "/api/measure") == 0)
    {
        k = JOB_MEASURE;
        s->a1 = q_u32(query, "f", 14000000);
    }
    else if (strcmp(path, "/api/rf") == 0)
    {
        char mode[8], freq[12];
        k = JOB_RF;
        s->a1 = 0;
        if (q_get(query, "f", freq, sizeof(freq)) && strlen(freq) <= 10 &&
            strspn(freq, "0123456789") == strlen(freq) &&
            (strlen(freq) < 10 || strcmp(freq, "4294967295") <= 0) && /* pas de d�bordement en 32 bits */
            q_get(query, "mode", mode, sizeof(mode)) &&
            (!strcmp(mode, "off") || !strcmp(mode, "on")))
        {
            s->a1 = q_u32(query, "f", 0);
            s->a2 = !strcmp(mode, "on");
        }
    }
    else if (strcmp(path, "/api/gen") == 0)
    {
        k = JOB_GEN;
        s->a1 = q_u32(query, "f", 0);
    }
    else if (strcmp(path, "/api/audio") == 0)
    {
        k = JOB_AUDIO;
    }
    else if (strcmp(path, "/api/cal") == 0)
    {   /* 2.2-1 : état des calibrations, lecture seule */
        k = JOB_CAL;
    }
    else if (strcmp(path, "/api/oslfile") == 0)
    {   /* 2.2-1 : copie de sauvegarde d'un fichier de calibration, lecture seule, par blocs de 32 Ko.
           n = 0..15 (A..P), 16 errcorr, 17 errprev, 18 errfact */
        k = JOB_FILE;
        s->a1 = q_u32(query, "n", 99);
        s->a2 = q_u32(query, "off", 0);
    }
#ifdef HELP_DEV_UPLOAD
    else if (strcmp(path, "/api/sdput") == 0)
    {   /* 2.3 DEV seulement (jamais dans un firmware diffusé) : écrit un fichier sous /HELP par blocs hex */
        k = JOB_SDPUT;
        s->a3 = (uint32_t)(query - s->req);
    }
#endif
    else if (strcmp(path, "/api/config") == 0)
    {
        k = JOB_CONFIG;
        s->a1 = q_u32(query, "cable", 0xFFFFFFFFul);
        char scans[4];
        s->a2 = UINT32_MAX;
        if (q_get(query, "nscans", scans, sizeof(scans)))
        {
            s->a2 = strtoul(scans, NULL, 10);
            if (strlen(scans) > 2 || strspn(scans, "0123456789") != strlen(scans) ||
                !CFG_ValidScans(s->a2))
            {
                char *b = bodybuf[s - slots];
                respond_json(s, 400, snprintf(b, BODY_MAX, "{\"error\":\"nscans : 1,3,5,7,9,11,15\"}"));
                return;
            }
        }
    }
    if (k != JOB_NONE)
    {
        s->job = k;
        s->st = ST_JOB;
        s->t0 = NET_Ticks();
        return;
    }
    respond(s, 404, "text/plain", "Introuvable\n", 12, 0);
}

/* ---------- rappels LwIP ---------- */

static void cb_err(void *arg, err_t err)
{
    SLOT *s = (SLOT *)arg;
    (void)err;
    if (s)
    {
        s->pcb = NULL; /* déjà libéré */
        if (s == jobSlot)
            s->st = ST_CLOSING; /* le travail en cours libérera le créneau */
        else
            slot_free(s);
    }
}

static err_t cb_sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
    SLOT *s = (SLOT *)arg;
    (void)len;
    if (!s) return ERR_OK;
    slot_push(s);
    if (s->st == ST_SEND && s->hdrsent == s->hdrlen && s->bodysent == s->bodylen && tcp_sndqueuelen(pcb) == 0)
        return slot_close(s);
    return ERR_OK;
}

static err_t cb_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    SLOT *s = (SLOT *)arg;
    if (!s)
    {
        if (p) pbuf_free(p);
        return ERR_OK;
    }
    if (p == NULL || err != ERR_OK)
    {
        if (p) pbuf_free(p);
        if (s == jobSlot)
        {/* le travail en cours fermera la connexion à la fin */
            s->st = ST_CLOSING;
            return ERR_OK;
        }
        return slot_close(s);
    }
    if (s->st == ST_READ)
    {
        for (struct pbuf *q = p; q; q = q->next)
        {
            uint32_t n = q->len;
            if (s->reqlen + n > REQ_MAX) n = REQ_MAX - s->reqlen;
            memcpy(s->req + s->reqlen, q->payload, n);
            s->reqlen += n;
        }
        s->req[s->reqlen] = '\0';
        char *end = strstr(s->req, "\r\n\r\n");
        char *eol1 = strstr(s->req, "\r\n");
        /* requête HTTP/0.9 (une seule ligne, sans en-têtes) : servie dès la fin de ligne */
        int simple = eol1 && (strstr(s->req, " HTTP/") == NULL || strstr(s->req, " HTTP/") > eol1);
        if (end || simple || s->reqlen >= REQ_MAX)
        {
            s->crosssite = has_crosssite(s->req);
            char *eol = strstr(s->req, "\r\n");
            if (eol) *eol = '\0';
            handle_request(s);
        }
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}

static err_t cb_poll(void *arg, struct tcp_pcb *pcb)
{
    SLOT *s = (SLOT *)arg;
    (void)pcb;
    if (!s) return ERR_OK;
    if (s->st == ST_READ && NET_Ticks() - s->t0 > 10000)
        return slot_close(s);
    else if (s->st == ST_SEND)
    {
        slot_push(s);
        if (NET_Ticks() - s->t0 > 60000)
            return slot_abort(s);
    }
    else if (s->st == ST_CLOSING && s != jobSlot)
        return slot_close(s); /* filet de sécurité : jamais de créneau orphelin */
    return ERR_OK;
}

static err_t cb_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
    (void)arg;
    if (err != ERR_OK || !pcb)
        return ERR_VAL;
    SLOT *s = NULL;
    for (int i = 0; i < NSLOTS; i++)
        if (slots[i].st == ST_FREE) { s = &slots[i]; break; }
    if (!s)
    {
        tcp_abort(pcb);
        return ERR_ABRT;
    }
    s->st = ST_READ;
    s->pcb = pcb;
    s->reqlen = 0;
    s->t0 = NET_Ticks();
    tcp_arg(pcb, s);
    tcp_recv(pcb, cb_recv);
    tcp_sent(pcb, cb_sent);
    tcp_err(pcb, cb_err);
    tcp_poll(pcb, cb_poll, 2);
    tcp_nagle_disable(pcb);
    return ERR_OK;
}

void HTTPD_Init(void)
{
    memset(slots, 0, sizeof(slots));
    struct tcp_pcb *pcb = tcp_new();
    if (!pcb) return;
    if (tcp_bind(pcb, IP_ADDR_ANY, HTTP_PORT) != ERR_OK)
    {
        tcp_close(pcb);
        return;
    }
    pcb = tcp_listen(pcb);
    tcp_accept(pcb, cb_accept);
}

/* Appelé par NET_Poll : réponses 503 si le menu principal n'est pas là */
void HTTPD_Poll(void)
{
    if (jobRunning)
        return;
    uint32_t now = NET_Ticks();
    for (int i = 0; i < NSLOTS; i++)
    {
        SLOT *s = &slots[i];
        if (s->st == ST_JOB && now - mainAlive > JOB_WAIT_MS && now - s->t0 > 300)
            respond_busy(s);
    }
}

/* ---------- travaux différés (menu principal) ---------- */

static int json_sweep(SLOT *s)
{
    uint32_t f1 = s->a1, f2 = s->a2, n = s->a3;
    uint32_t fmax = CFG_GetParam(CFG_PARAM_BAND_FMAX);
    char *b = bodybuf[s - slots];
    if (f1 < CFG_GetParam(CFG_PARAM_BAND_FMIN)) f1 = CFG_GetParam(CFG_PARAM_BAND_FMIN); /* comme avant : debut ramene a la limite basse reglee */
    if (f2 > fmax) f2 = fmax;
    if (n < 2) n = 2;
    if (n > SWEEP_MAX) n = SWEEP_MAX;
    if (f2 <= f1)
        return -snprintf(b, BODY_MAX, "{\"error\":\"f1 doit etre < f2\"}");

    /* trois tableaux : f (kHz entiers), r et x */
    static float rr[SWEEP_MAX], xx[SWEEP_MAX];
    static uint32_t ff[SWEEP_MAX];
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t f = f1 + (uint32_t)(((uint64_t)(f2 - f1) * i) / (n - 1));
        DSP_Measure(f, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
        float complex z = DSP_MeasuredZ();
        ff[i] = f;
        rr[i] = crealf(z);
        xx[i] = cimagf(z);
        if ((i & 7) == 7)
            NET_Poll(); /* garder le réseau vivant pendant le balayage */
        if (s->st == ST_CLOSING)
            return 0;
    }
    int p = snprintf(b, BODY_MAX, "{\"r0\":%lu,\"f\":[", (unsigned long)CFG_GetParam(CFG_PARAM_R0));
    for (uint32_t i = 0; i < n && p < BODY_MAX - 32; i++)
        p += snprintf(b + p, BODY_MAX - p, i ? ",%lu" : "%lu", (unsigned long)ff[i]);
    p += snprintf(b + p, BODY_MAX - p, "],\"r\":[");
    for (uint32_t i = 0; i < n && p < BODY_MAX - 32; i++)
        p += snprintf(b + p, BODY_MAX - p, i ? ",%.2f" : "%.2f", rr[i]);
    p += snprintf(b + p, BODY_MAX - p, "],\"x\":[");
    for (uint32_t i = 0; i < n && p < BODY_MAX - 32; i++)
        p += snprintf(b + p, BODY_MAX - p, i ? ",%.2f" : "%.2f", xx[i]);
    p += snprintf(b + p, BODY_MAX - p, "]}");
    return p;
}

static void run_job(SLOT *s)
{
    char *b = bodybuf[s - slots];
    int n = 0;
    switch (s->job)
    {
    case JOB_SWEEP:
        n = json_sweep(s);
        break;
    case JOB_MEASURE:
    {
        uint32_t f = s->a1;
        if (f < CFG_GetParam(CFG_PARAM_BAND_FMIN) || f > CFG_GetParam(CFG_PARAM_BAND_FMAX))
        {
            n = -snprintf(b, BODY_MAX, "{\"error\":\"frequence hors bande\"}");
            break;
        }
        DSP_Measure(f, 1, 1, CFG_GetParam(CFG_PARAM_MEAS_NSCANS));
        float complex z = DSP_MeasuredZ();
        n = snprintf(b, BODY_MAX, "{\"f\":%lu,\"r\":%.3f,\"x\":%.3f,\"r0\":%lu}", (unsigned long)f,
                     crealf(z), cimagf(z), (unsigned long)CFG_GetParam(CFG_PARAM_R0));
        break;
    }
    case JOB_RF:
    {
        uint32_t f = s->a1;
        if (f < CFG_GetParam(CFG_PARAM_BAND_FMIN) || f > CFG_GetParam(CFG_PARAM_BAND_FMAX))
        {
            n = -snprintf(b, BODY_MAX, "{\"error\":\"mode on/off ou frequence invalide\"}");
            break;
        }
        unsigned div = GEN_TuneDiagnostic(f, s->a2);
        unsigned long att = CFG_GetParam(CFG_PARAM_LIN_ATTENUATION);
        DSP_Sample(); // discard settling frame
        if (s->a2)
        {
            DSP_RX raw = DSP_DiagnosticZ(0); // reuse tuned frequency
            DSP_RX z = DSP_MeasuredZ();
            GEN_SetMeasurementFreq(0);
            if (!isfinite(crealf(raw)) || !isfinite(cimagf(raw)) ||
                !isfinite(crealf(z)) || !isfinite(cimagf(z)))
            {
                n = -snprintf(b, BODY_MAX, "{\"error\":\"mesure invalide\"}");
                break;
            }
            n = snprintf(b, BODY_MAX, "{\"f\":%lu,\"rawR\":%.6f,\"rawX\":%.6f,"
                         "\"r\":%.6f,\"x\":%.6f,\"hw\":%d,\"osl\":%d,\"div\":%u,\"att\":%lu}",
                         (unsigned long)f, crealf(raw), cimagf(raw), crealf(z), cimagf(z),
                         !!OSL_IsErrCorrLoaded(), !!OSL_IsSelectedValid(), div, att);
        }
        else
        {
            DSP_Noise d[2];
            DSP_DiagnosticNoise(d);
            GEN_SetMeasurementFreq(0);
            n = snprintf(b, BODY_MAX, "{\"f\":%lu,\"rmsI\":%.5f,\"peakI\":%.5f,"
                         "\"hzI\":%.2f,\"ifI\":%.5f,\"rmsV\":%.5f,\"peakV\":%.5f,"
                         "\"hzV\":%.2f,\"ifV\":%.5f,\"div\":%u,\"att\":%lu}",
                         (unsigned long)f, d[0].rms, d[0].peak, d[0].peakHz, d[0].band,
                         d[1].rms, d[1].peak, d[1].peakHz, d[1].band, div, att);
        }
        break;
    }
    case JOB_GEN:
    {
        uint32_t f = s->a1;
        if (f != 0 && (f < CFG_GetParam(CFG_PARAM_BAND_FMIN) || f > CFG_GetParam(CFG_PARAM_BAND_FMAX)))
        {
            n = -snprintf(b, BODY_MAX, "{\"error\":\"frequence hors bande\"}");
            break;
        }
        GEN_SetMeasurementFreq(f);
        n = snprintf(b, BODY_MAX, "{\"gen\":%lu}", (unsigned long)f);
        break;
    }
    case JOB_CONFIG:
    {
        if (s->a1 != 0xFFFFFFFFul && s->a1 > 3000)
        {
            n = -snprintf(b, BODY_MAX, "{\"error\":\"cable : 0 a 3000 cm\"}");
            break;
        }
        if (s->a1 != 0xFFFFFFFFul)
            CFG_SetParam(CFG_PARAM_CABLE_LEN_CM, s->a1);
        if (s->a2 != UINT32_MAX)
            CFG_SetParam(CFG_PARAM_MEAS_NSCANS, s->a2);
        int saved = CFG_TryFlush(); /* sans carte SD : appliqué mais pas enregistré, sans arrêt */
        n = snprintf(b, BODY_MAX, "{\"cable_cm\":%lu,\"nscans\":%lu,\"saved\":%s}",
                     (unsigned long)CFG_GetParam(CFG_PARAM_CABLE_LEN_CM),
                     (unsigned long)CFG_GetParam(CFG_PARAM_MEAS_NSCANS), saved ? "true" : "false");
        break;
    }
#ifdef HELP_DEV_UPLOAD
    case JOB_SDPUT:
    {
        const char *q = s->req + s->a3;
        char name[48], path[56], hex[1100];
        uint32_t off = q_u32(q, "off", 0);
        FIL fp;
        UINT bw = 0;
        int ok = q_get(q, "p", name, sizeof(name)) && q_get(q, "d", hex, sizeof(hex)) && strncmp(name, "HELP/", 5) == 0;
        for (char *c = name; ok && *c; c++)
            if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '/' || *c == '.' || *c == '_'))
                ok = 0;
        if (ok)
        {
            sprintf(path, "/%s", name);
            for (char *c = path + 1; *c; c++)
                if (*c == '/') { *c = 0; f_mkdir(path); *c = '/'; }
            int nb = strlen(hex) / 2;
            for (int i = 0; i < nb; i++)
            {
                unsigned v;
                sscanf(hex + 2 * i, "%2x", &v);
                hex[i] = (char)v;
            }
            ok = f_open(&fp, path, off ? (FA_WRITE | FA_OPEN_EXISTING) : (FA_WRITE | FA_CREATE_ALWAYS)) == FR_OK;
            if (ok)
            {
                ok = f_lseek(&fp, off) == FR_OK && f_write(&fp, hex, nb, &bw) == FR_OK && (int)bw == nb;
                f_close(&fp);
            }
        }
        n = snprintf(b, BODY_MAX, "{\"ok\":%s,\"n\":%u}", ok ? "true" : "false", (unsigned)bw);
        if (!ok) n = -n;
        break;
    }
#endif
    case JOB_FILE:
    {
        static const char *hw[3] = { "errcorr", "errprev", "errfact" };
        char path[64];
        FIL fp;
        UINT br = 0;
        if (s->a1 < 16)
            sprintf(path, "%s/%c.osl", g_cfg_osldir, (char)('A' + s->a1));
        else if (s->a1 < 19)
            sprintf(path, "%s/%s.osl", g_cfg_osldir, hw[s->a1 - 16]);
        else
        {
            n = -snprintf(b, BODY_MAX, "{\"error\":\"n = 0..18\"}");
            break;
        }
        if (f_open(&fp, path, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        {
            n = -snprintf(b, BODY_MAX, "{\"error\":\"absent\"}");
            break;
        }
        if (f_lseek(&fp, s->a2) != FR_OK || f_read(&fp, b, 32768, &br) != FR_OK)
            br = 0;
        f_close(&fp);
        if (s->st == ST_CLOSING || s->pcb == NULL)
        {
            slot_close(s);
            return;
        }
        respond(s, 200, "application/octet-stream", b, br, 0);
        return;
    }
    case JOB_CAL:
    {   /* lecture seule : fichier OSL choisi, calibration matérielle à quelques fréquences, copies de sécurité */
        static const uint32_t fq[] = { 1000000, 7000000, 14000000, 30000000, 50000000, 145000000, 435000000, 1000000000 };
        int fl = OSL_ErrCorrFiles();
        n = snprintf(b, BODY_MAX, "{\"osl\":\"%s\",\"osl_name\":\"%s\",\"osl_valid\":%s,\"hw_loaded\":%s,"
                     "\"hw_factory_copy\":%s,\"hw_prev_copy\":%s,\"hw\":[",
                     OSL_GetSelectedName(), OSL_GetSlotName(OSL_GetSelected()), OSL_IsSelectedValid() ? "true" : "false",
                     OSL_IsErrCorrLoaded() ? "true" : "false", (fl & 1) ? "true" : "false", (fl & 2) ? "true" : "false");
        int first = 1;
        for (unsigned i = 0; i < sizeof(fq) / sizeof(fq[0]); i++)
        {
            float db, deg;
            if (fq[i] > CFG_GetParam(CFG_PARAM_BAND_FMAX) || !OSL_GetErrCorrAt(fq[i], &db, &deg))
                continue;
            n += snprintf(b + n, BODY_MAX - n, "%s{\"f\":%lu,\"db\":%.2f,\"deg\":%.1f}", first ? "" : ",",
                          (unsigned long)fq[i], db, deg);
            first = 0;
        }
        n += snprintf(b + n, BODY_MAX - n, "]}");
        break;
    }
    default:
        break;
    }
    if (s->st == ST_CLOSING || s->pcb == NULL)
    {/* client parti pendant le travail : fermer la connexion si elle existe encore */
        slot_close(s);
        return;
    }
    if (n < 0)
        respond_json(s, 400, -n);
    else
        respond_json(s, 200, n);
}

/* Appelé par la boucle du menu principal (contexte sûr pour mesurer).
   Renvoie 1 si l'écran du menu doit être redessiné (après le mode audio). */
int HTTPD_Process(void)
{
    int redraw = 0;
    mainAlive = NET_Ticks();
    for (int i = 0; i < NSLOTS; i++)
    {
        SLOT *s = &slots[i];
        if (s->st == ST_JOB && s->job == JOB_AUDIO)
        {
            char *b = bodybuf[s - slots];
            s->job = JOB_NONE;
            respond_json(s, 200, snprintf(b, BODY_MAX, "{\"audio\":true,\"port\":%d}", NETAUDIO_PORT));
            mainAlive = 0; /* pendant l'audio, les mesures demandées reçoivent 503 */
            NETAUDIO_Run();
            mainAlive = NET_Ticks();
            redraw = 1;
            continue;
        }
        if (s->st == ST_JOB)
        {
            s->t0 = NET_Ticks(); /* l'envoi a 60 s à partir de maintenant */
            jobSlot = s;
            run_job(s);
            jobSlot = NULL;
            mainAlive = NET_Ticks();
        }
        else if (s->st == ST_CLOSING)
            slot_close(s);
    }
    return redraw;
}

int HTTPD_JobPending(void)
{
    for (int i = 0; i < NSLOTS; i++)
        if (slots[i].st == ST_JOB)
            return 1;
    return 0;
}
