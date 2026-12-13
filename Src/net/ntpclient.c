/*
 * Mini1300 2.2-1 : client NTP minimal (LwIP raw, sans OS).
 * NTP_Request() lance une demande à pool.ntp.org (repli : la passerelle du réseau local).
 * NTP_Poll(), appelé par NET_Poll(), gère les délais, les nouvelles tentatives et la demande
 * automatique quand le réseau devient disponible (réglage CFG_PARAM_NTP_AUTO).
 * L'heure reçue est appliquée par le menu principal ou l'écran Date/Time (NTP_Take), jamais
 * depuis un rappel LwIP (horloge I2C et carte SD).
 * Licence GPL v3.
 */
#include <string.h>
#include "stm32f7xx_hal.h"
#include "lwip/udp.h"
#include "lwip/dns.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "netmain.h"
#include "ntpclient.h"
#include "config.h"

#define NTP_HOST     "pool.ntp.org"
#define NTP_PORT     123
#define NTP_TIMEOUT  3000
#define NTP_TRIES    3
#define NTP_1970     2208988800ul /* secondes entre 1900 et 1970 */

static struct udp_pcb *pcb = NULL;
static volatile int state = NTP_IDLE;
static uint32_t t0;
static int tries;
static int useGateway;
static ip_addr_t srv;
static uint32_t unixRx, tickRx;
static volatile int fresh;
static int autoDone;

static void ntp_send(void)
{
    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 48, PBUF_RAM);
    t0 = HAL_GetTick();
    state = NTP_WAIT;
    if (!p)
        return;
    uint8_t *b = (uint8_t *)p->payload;
    memset(b, 0, 48);
    b[0] = 0x23; /* LI 0, version 4, mode 3 (client) */
    udp_sendto(pcb, p, &srv, NTP_PORT);
    pbuf_free(p);
}

static void ntp_recv(void *arg, struct udp_pcb *upcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    (void)arg; (void)upcb; (void)addr;
    if (p && state == NTP_WAIT && port == NTP_PORT && p->tot_len >= 48)
    {
        uint8_t b[48];
        pbuf_copy_partial(p, b, 48, 0);
        uint32_t sec = ((uint32_t)b[40] << 24) | ((uint32_t)b[41] << 16) | ((uint32_t)b[42] << 8) | b[43];
        if ((b[0] & 7) == 4 && b[1] != 0 && sec > NTP_1970)
        {
            unixRx = sec - NTP_1970 + (b[44] >= 0x80 ? 1 : 0);
            tickRx = HAL_GetTick();
            fresh = 1;
            state = NTP_OK;
        }
    }
    if (p)
        pbuf_free(p);
}

static int use_gateway(void)
{
    struct netif *n = netif_default;
    if (useGateway || !n || ip4_addr_isany_val(*netif_ip4_gw(n)))
        return 0;
    useGateway = 1;
    ip_addr_copy(srv, n->gw);
    ntp_send();
    return 1;
}

static void dns_cb(const char *name, const ip_addr_t *ipaddr, void *arg)
{
    (void)name; (void)arg;
    if (state != NTP_DNS)
        return;
    if (ipaddr)
    {
        ip_addr_copy(srv, *ipaddr);
        ntp_send();
    }
    else if (!use_gateway())
        state = NTP_FAIL;
}

int NTP_Request(void)
{
    if (!NET_IsUp())
    {
        state = NTP_FAIL;
        return 0;
    }
    if (!pcb)
    {
        pcb = udp_new();
        if (!pcb)
        {
            state = NTP_FAIL;
            return 0;
        }
        udp_bind(pcb, IP_ADDR_ANY, 0);
        udp_recv(pcb, ntp_recv, NULL);
    }
    /* sans serveur DNS donné par le DHCP : la passerelle (la plupart des box font aussi DNS) */
    struct netif *n = netif_default;
    if (n && ip_addr_isany(dns_getserver(0)) && !ip4_addr_isany_val(*netif_ip4_gw(n)))
        dns_setserver(0, &n->gw);
    tries = 1;
    useGateway = 0;
    fresh = 0;
    t0 = HAL_GetTick();
    state = NTP_DNS;
    err_t e = dns_gethostbyname(NTP_HOST, &srv, dns_cb, NULL);
    if (e == ERR_OK)
        ntp_send();
    else if (e != ERR_INPROGRESS && !use_gateway())
        state = NTP_FAIL;
    return 1;
}

void NTP_Poll(void)
{
    if (!NET_IsUp())
    {
        autoDone = 0; /* nouvelle demande automatique au prochain branchement */
        return;
    }
    if (!autoDone && CFG_GetParam(CFG_PARAM_NTP_AUTO))
    {
        autoDone = 1;
        NTP_Request();
        return;
    }
    if ((state == NTP_DNS || state == NTP_WAIT) && HAL_GetTick() - t0 > NTP_TIMEOUT)
    {
        if (state == NTP_WAIT && tries < NTP_TRIES)
        {
            tries++;
            ntp_send();
        }
        else if (!use_gateway())
            state = NTP_FAIL;
        else
            tries = NTP_TRIES; /* la passerelle n'a droit qu'à un essai */
    }
}

int NTP_State(void)
{
    return state;
}

int NTP_Take(uint32_t *unixNow)
{
    if (!fresh)
        return 0;
    fresh = 0;
    *unixNow = unixRx + (HAL_GetTick() - tickRx) / 1000;
    return 1;
}

/* ---------- heure de Paris (CET/CEST) ---------- */

static void civil_from_days(int32_t z, int *y, int *m, int *d)
{   /* algorithme de H. Hinnant, jours depuis le 1er janvier 1970 */
    z += 719468;
    int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int32_t yy = (int32_t)yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yy + (*m <= 2));
}

static int32_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int32_t era = (y >= 0 ? y : y - 399) / 400;
    uint32_t yoe = (uint32_t)(y - era * 400);
    uint32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

/* dernier dimanche du mois, à 01:00 UTC, en secondes Unix */
static uint32_t last_sunday_1utc(int y, int m)
{
    int32_t last = days_from_civil(y, m + 1, 1) - 1;
    int wd = (int)((last + 4) % 7); /* 0 = dimanche (1970-01-01 était un jeudi) */
    return (uint32_t)(last - wd) * 86400u + 3600u;
}

void NTP_ToParis(uint32_t utc, int *y, int *mo, int *d, int *h, int *mi, int *s, int *summer)
{
    int yy, mm, dd;
    civil_from_days((int32_t)(utc / 86400), &yy, &mm, &dd);
    int dst = (utc >= last_sunday_1utc(yy, 3) && utc < last_sunday_1utc(yy, 10));
    uint32_t loc = utc + 3600u * (dst ? 2 : 1);
    civil_from_days((int32_t)(loc / 86400), y, mo, d);
    uint32_t r = loc % 86400;
    *h = (int)(r / 3600);
    *mi = (int)(r / 60 % 60);
    *s = (int)(r % 60);
    if (summer)
        *summer = dst;
}
