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
static uint32_t autoNext; /* prochaine demande automatique (tick) */
static int quiet;        /* 2.4 : heure demandée pour TLS seulement, l'horloge n'est pas réglée */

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
            fresh = !quiet;
            state = NTP_OK;
            autoNext = tickRx + 24ul * 3600ul * 1000ul; /* resynchronisation quotidienne (heure d'été) */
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

int NTP_RequestQuiet(void)
{   /* 2.4 : l'heure sert à vérifier les dates des certificats, sans régler l'horloge (case NTP décochée) */
    int r = NTP_Request();
    quiet = 1;
    return r;
}

int NTP_Request(void)
{
    quiet = 0;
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
    if (CFG_GetParam(CFG_PARAM_NTP_AUTO) && state != NTP_DNS && state != NTP_WAIT &&
        (!autoDone || (int32_t)(HAL_GetTick() - autoNext) >= 0))
    {   /* au branchement, puis toutes les 24 h ; après un échec, nouvel essai 10 min plus tard */
        autoDone = 1;
        autoNext = HAL_GetTick() + 10ul * 60ul * 1000ul;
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

/* 2.4 : heure UTC actuelle d'après la dernière réponse NTP (0 si aucune réponse depuis le démarrage) */
int NTP_UtcNow(uint32_t *unixNow)
{
    if (!unixRx)
        return 0;
    *unixNow = unixRx + (HAL_GetTick() - tickRx) / 1000;
    return 1;
}

/* ---------- heure locale : décalage UTC + règle d'heure d'été ---------- */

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

/* jour de la semaine : 0 = dimanche (1970-01-01 était un jeudi) */
static int weekday(int32_t days)
{
    return (int)(((days % 7) + 11) % 7);
}

/* n-ième dimanche du mois (n = 0 : le dernier), en jours depuis 1970 */
static int32_t sunday_of(int y, int m, int n)
{
    if (n == 0)
    {
        int32_t last = days_from_civil(y, m + 1 > 12 ? 1 : m + 1, 1) - 1;
        if (m == 12)
            last = days_from_civil(y + 1, 1, 1) - 1;
        return last - weekday(last);
    }
    int32_t first = days_from_civil(y, m, 1);
    return first + (7 - weekday(first)) % 7 + 7 * (n - 1);
}

int NTP_IsSummer(uint32_t utc, int32_t ofsMin, int rule)
{
    int y, m, d;
    if (rule == 1)
    {   /* Europe : du dernier dimanche de mars au dernier dimanche d'octobre, 01:00 UTC */
        civil_from_days((int32_t)(utc / 86400), &y, &m, &d);
        uint32_t a = (uint32_t)sunday_of(y, 3, 0) * 86400u + 3600u;
        uint32_t b = (uint32_t)sunday_of(y, 10, 0) * 86400u + 3600u;
        return utc >= a && utc < b;
    }
    if (rule == 2)
    {   /* Amérique du Nord : 2e dimanche de mars 02:00 locale, 1er dimanche de novembre 02:00 locale (heure d'été) */
        int64_t std = (int64_t)utc + (int64_t)ofsMin * 60;
        civil_from_days((int32_t)(std / 86400), &y, &m, &d);
        int64_t a = (int64_t)sunday_of(y, 3, 2) * 86400 + 7200;
        int64_t b = (int64_t)sunday_of(y, 11, 1) * 86400 + 3600;
        return std >= a && std < b;
    }
    return 0;
}

void NTP_ToLocal(uint32_t utc, int32_t ofsMin, int rule, int *y, int *mo, int *d, int *h, int *mi, int *s, int *summer)
{
    int dst = NTP_IsSummer(utc, ofsMin, rule);
    int64_t loc = (int64_t)utc + (int64_t)ofsMin * 60 + (dst ? 3600 : 0);
    civil_from_days((int32_t)(loc / 86400), y, mo, d);
    uint32_t r = (uint32_t)(loc % 86400);
    *h = (int)(r / 3600);
    *mi = (int)(r / 60 % 60);
    *s = (int)(r % 60);
    if (summer)
        *summer = dst;
}
