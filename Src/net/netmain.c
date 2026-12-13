/*
 * Mini1300 : initialisation et service du réseau (LwIP en mode NO_SYS, API raw).
 * NET_Poll() est appelé depuis Sleep() et la boucle du menu principal. Il est protégé contre
 * la réentrance et ne doit jamais être appelé depuis un rappel LwIP ou une interruption.
 * Licence GPL v3.
 */
#include <stdio.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"
#include "lwip/dhcp.h"
#include "lwip/ip4_addr.h"
#include "lwip/apps/mdns.h"
#include "netif/ethernet.h"
#include "ethernetif.h"
#include "tcpcons.h"
#include "httpd_mini.h"
#include "netaudio.h"
#include "netmain.h"
#include "ntpclient.h"

static struct netif gnetif;
static int inited = 0;
static volatile int polling = 0;
static uint32_t lastLink = 0;
static char ipstr[20] = "";
static int mdns_ok = 0;
static uint32_t lastPoll = 0;
uint32_t NET_MaxGap = 0;   /* diagnostic : plus long intervalle entre deux NET_Poll (ms) */

static volatile uint32_t vt_until = 0;
static volatile uint16_t vt_x, vt_y;

uint32_t sys_now(void)
{
    return HAL_GetTick();
}

uint32_t NET_Ticks(void)
{
    return HAL_GetTick();
}

static void status_cb(struct netif *n)
{
    if (!ip4_addr_isany_val(*netif_ip4_addr(n)))
    {
        ip4addr_ntoa_r(netif_ip4_addr(n), ipstr, sizeof(ipstr));
        if (!mdns_ok)
        {
            mdns_resp_add_netif(n, NET_HOSTNAME, 120);
            mdns_resp_add_service(n, "Mini1300", "_http", DNSSD_PROTO_TCP, 80, 120, NULL, NULL);
            mdns_ok = 1;
        }
        else
            mdns_resp_announce(n);
    }
    else
        ipstr[0] = '\0';
}

static void link_cb(struct netif *n)
{
    if (netif_is_link_up(n))
    {
        netif_set_up(n);
        dhcp_start(n);
    }
    else
    {
        dhcp_release_and_stop(n);
        netif_set_down(n);
        ipstr[0] = '\0';
    }
}

void NET_Init(void)
{
    ip4_addr_t z;
    ip4_addr_set_zero(&z);
    lwip_init();
    if (netif_add(&gnetif, &z, &z, &z, NULL, ethernetif_init, ethernet_input) == NULL)
        return;
    netif_set_default(&gnetif);
    netif_set_hostname(&gnetif, NET_HOSTNAME);
    netif_set_status_callback(&gnetif, status_cb);
    netif_set_link_callback(&gnetif, link_cb);
    mdns_resp_init();
    TCPCONS_Init();
    HTTPD_Init();
    NETAUDIO_Init();
    inited = ethernetif_present();
}

void NET_Poll(void)
{
    if (!inited || polling)
        return;
    polling = 1;
    uint32_t t = HAL_GetTick();
    if (lastPoll && t - lastPoll > NET_MaxGap)
        NET_MaxGap = t - lastPoll;
    lastPoll = t;
    ethernetif_input(&gnetif);
    sys_check_timeouts();
    uint32_t now = HAL_GetTick();
    if (now - lastLink >= 250)
    {
        lastLink = now;
        ethernetif_link_poll(&gnetif);
    }
    HTTPD_Poll();
    NETAUDIO_Poll();
    NTP_Poll();
    polling = 0;
}

int NET_IsUp(void)
{
    return inited && netif_is_link_up(&gnetif) && ipstr[0] != '\0';
}

const char *NET_IpString(void)
{
    return ipstr;
}

const char *NET_StatusString(void)
{
    if (!inited) return "absent";
    if (!netif_is_link_up(&gnetif)) return "cable";
    if (ipstr[0] == '\0') return "dhcp";
    return ipstr;
}

void NET_TouchInject(uint16_t x, uint16_t y, uint32_t ms)
{
    vt_x = x;
    vt_y = y;
    vt_until = HAL_GetTick() + ms;
}

int NET_TouchVirtual(uint16_t *x, uint16_t *y)
{
    if ((int32_t)(vt_until - HAL_GetTick()) > 0)
    {
        *x = vt_x;
        *y = vt_y;
        return 1;
    }
    return 0;
}
