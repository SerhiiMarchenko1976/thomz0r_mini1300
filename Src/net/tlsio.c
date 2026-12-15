/*
 * Mini1300 2.4 : connexion TCP cliente pour le client HTTPS (voir tlsio.h).
 * Les données reçues restent dans les pbufs de LwIP (file d'attente) jusqu'à leur lecture ;
 * la fenêtre TCP n'est rouverte (tcp_recved) qu'une fois les octets lus.
 * Toutes les fonctions s'appellent depuis le contexte principal, jamais depuis un rappel LwIP.
 * Licence GPL v3.
 */
#include <string.h>
#include "stm32f7xx_hal.h"
#include "lwip/tcp.h"
#include "lwip/dns.h"
#include "lwip/netif.h"
#include "netmain.h"
#include "tlsio.h"

static struct tcp_pcb *pcb = NULL;
static struct pbuf *rxq = NULL;   /* données reçues pas encore lues */
static uint16_t rxoff = 0;        /* octets déjà lus dans le premier pbuf */
static volatile int connected, failed, remoteClosed;
static volatile int dnsDone;
static ip_addr_t addr;
static TIO_IdleFn idleFn = NULL;

void TIO_SetIdle(TIO_IdleFn fn)
{
    idleFn = fn;
}

int TIO_Idle(void)
{
    if (idleFn)
        return idleFn();
    NET_Poll();
    return 0;
}

static void dns_cb(const char *name, const ip_addr_t *ip, void *arg)
{
    (void)name; (void)arg;
    if (ip)
    {
        ip_addr_copy(addr, *ip);
        dnsDone = 1;
    }
    else
        dnsDone = -1;
}

static err_t recv_cb(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    (void)arg; (void)tpcb;
    if (!p)
    {   /* fin de connexion côté serveur */
        remoteClosed = 1;
        return ERR_OK;
    }
    if (err != ERR_OK)
    {
        pbuf_free(p);
        return ERR_OK;
    }
    if (rxq)
        pbuf_cat(rxq, p);
    else
    {
        rxq = p;
        rxoff = 0;
    }
    return ERR_OK;
}

static void err_cb(void *arg, err_t err)
{
    (void)arg; (void)err;
    pcb = NULL;   /* déjà libéré par LwIP */
    failed = 1;
}

static err_t connected_cb(void *arg, struct tcp_pcb *tpcb, err_t err)
{
    (void)arg; (void)tpcb;
    if (err == ERR_OK)
        connected = 1;
    else
        failed = 1;
    return ERR_OK;
}

static void drop_rx(void)
{
    if (rxq)
        pbuf_free(rxq);
    rxq = NULL;
    rxoff = 0;
}

void TIO_Close(void)
{
    if (pcb)
    {
        tcp_arg(pcb, NULL);
        tcp_recv(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_sent(pcb, NULL);
        if (tcp_close(pcb) != ERR_OK)
            tcp_abort(pcb);
        pcb = NULL;
    }
    drop_rx();
}

int TIO_Open(const char *host, uint16_t port, uint32_t timeoutMs)
{
    TIO_Close();
    if (!NET_IsUp())
        return TIO_ERR_NONET;
    connected = failed = remoteClosed = 0;
    /* sans serveur DNS donné par le DHCP : la passerelle (comme pour NTP) */
    struct netif *n = netif_default;
    if (n && ip_addr_isany(dns_getserver(0)) && !ip4_addr_isany_val(*netif_ip4_gw(n)))
        dns_setserver(0, &n->gw);
    dnsDone = 0;
    uint32_t t0 = HAL_GetTick();
    err_t e = dns_gethostbyname(host, &addr, dns_cb, NULL);
    if (e == ERR_OK)
        dnsDone = 1;
    else if (e != ERR_INPROGRESS)
        return TIO_ERR_DNS;
    while (dnsDone == 0)
    {
        if (TIO_Idle())
            return TIO_ERR_ABORT;
        if (HAL_GetTick() - t0 > timeoutMs)
            return TIO_ERR_DNS;
    }
    if (dnsDone < 0)
        return TIO_ERR_DNS;

    pcb = tcp_new();
    if (!pcb)
        return TIO_ERR_MEM;
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, recv_cb);
    tcp_err(pcb, err_cb);
    if (tcp_connect(pcb, &addr, port, connected_cb) != ERR_OK)
    {
        TIO_Close();
        return TIO_ERR_CONNECT;
    }
    t0 = HAL_GetTick();
    while (!connected)
    {
        if (TIO_Idle())
        {
            TIO_Close();
            return TIO_ERR_ABORT;
        }
        if (failed || HAL_GetTick() - t0 > timeoutMs)
        {
            TIO_Close();
            return TIO_ERR_CONNECT;
        }
    }
    return TIO_OK;
}

int TIO_Send(const uint8_t *buf, size_t len)
{
    if (failed || !pcb)
        return TIO_ERR_CLOSED;
    size_t room = tcp_sndbuf(pcb);
    if (room == 0 || tcp_sndqueuelen(pcb) >= TCP_SND_QUEUELEN - 2)
    {
        tcp_output(pcb);
        return 0;
    }
    if (len > room)
        len = room;
    if (len > 0xFFFF)
        len = 0xFFFF;
    if (tcp_write(pcb, buf, (u16_t)len, TCP_WRITE_FLAG_COPY) != ERR_OK)
    {
        tcp_output(pcb);
        return 0;
    }
    tcp_output(pcb);
    return (int)len;
}

int TIO_Recv(uint8_t *buf, size_t len)
{
    size_t got = 0;
    while (rxq && got < len)
    {
        uint16_t avail = rxq->len - rxoff;
        uint16_t n = (uint16_t)(len - got < avail ? len - got : avail);
        memcpy(buf + got, (uint8_t *)rxq->payload + rxoff, n);
        got += n;
        rxoff += n;
        if (rxoff >= rxq->len)
        {
            struct pbuf *next = rxq->next;
            if (next)
                pbuf_ref(next);
            pbuf_free(rxq);   /* libère seulement le premier pbuf de la chaîne */
            rxq = next;
            rxoff = 0;
        }
    }
    if (got && pcb)
        tcp_recved(pcb, (u16_t)got);
    if (got)
        return (int)got;
    if (failed || remoteClosed || !pcb)
        return TIO_ERR_CLOSED;
    return 0;
}
