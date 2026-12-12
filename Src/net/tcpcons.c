/*
 * Mini1300 : protocole série (AA-600 / NanoVNA) sur TCP, port 5025, un client à la fois.
 * Les rappels LwIP ne font que remplir le tampon de réception ; les commandes sont traitées
 * par PROTOCOL_Handler() dans la boucle du menu principal, comme pour le port série.
 * Licence GPL v3.
 */
#include <stdio.h>
#include <string.h>
#include "lwip/tcp.h"
#include "netmain.h"
#include "tcpcons.h"

#define RXQ 2048
static struct tcp_pcb *client = NULL;
static uint8_t rxq[RXQ];
static volatile uint32_t rxh = 0, rxt = 0;
static int newClient = 0; /* 2.0 : le protocole remet son état à zéro pour chaque client */

/* renvoie ERR_ABRT si la connexion a dû être interrompue (à propager depuis un rappel) */
static err_t cons_close(struct tcp_pcb *pcb)
{
    err_t r = ERR_OK;
    if (!pcb) return r;
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_err(pcb, NULL);
    if (tcp_close(pcb) != ERR_OK)
    {
        tcp_abort(pcb);
        r = ERR_ABRT;
    }
    if (pcb == client)
        client = NULL;
    return r;
}

static void cons_err(void *arg, err_t err)
{
    (void)err;
    if (arg == client)
        client = NULL; /* pcb déjà libéré par LwIP */
}

static err_t cons_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)arg;
    if (p == NULL || err != ERR_OK)
    {
        if (p) pbuf_free(p);
        return cons_close(pcb);
    }
    uint16_t accepted = 0;
    for (struct pbuf *q = p; q; q = q->next)
    {
        const uint8_t *d = (const uint8_t *)q->payload;
        for (uint16_t i = 0; i < q->len; i++)
        {
            uint32_t n = (rxh + 1) % RXQ;
            if (n == rxt) break; /* plein : le reste est perdu */
            rxq[rxh] = d[i];
            rxh = n;
        }
        accepted += q->len;
    }
    tcp_recved(pcb, accepted);
    pbuf_free(p);
    return ERR_OK;
}

static err_t cons_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;
    if (err != ERR_OK || newpcb == NULL)
        return ERR_VAL;
    if (client)
        cons_close(client); /* le nouveau client remplace l'ancien */
    client = newpcb;
    rxh = rxt = 0;
    newClient = 1;
    tcp_setprio(newpcb, TCP_PRIO_NORMAL);
    tcp_nagle_disable(newpcb);
    tcp_arg(newpcb, newpcb);
    tcp_recv(newpcb, cons_recv);
    tcp_err(newpcb, cons_err);
    return ERR_OK;
}

void TCPCONS_Init(void)
{
    struct tcp_pcb *pcb = tcp_new();
    if (!pcb) return;
    if (tcp_bind(pcb, IP_ADDR_ANY, TCPCONS_PORT) != ERR_OK)
    {
        tcp_close(pcb);
        return;
    }
    pcb = tcp_listen(pcb);
    tcp_accept(pcb, cons_accept);
}

int TCPCONS_TakeNewClient(void)
{
    int n = newClient;
    newClient = 0;
    return n;
}

int TCPCONS_IsConnected(void)
{
    return client != NULL;
}

int TCPCONS_Available(void)
{
    return rxh != rxt;
}

int TCPCONS_Getchar(void)
{
    if (rxh == rxt)
        return EOF;
    int c = rxq[rxt];
    rxt = (rxt + 1) % RXQ;
    return c;
}

void TCPCONS_PutString(const char *s)
{
    uint32_t len = strlen(s), t0 = NET_Ticks();
    while (len && client)
    {
        if (NET_Ticks() - t0 > 5000)
        {/* client bloqué ou mémoire LwIP épuisée : on abandonne la connexion */
            struct tcp_pcb *pcb = client;
            client = NULL;
            tcp_arg(pcb, NULL);
            tcp_recv(pcb, NULL);
            tcp_err(pcb, NULL);
            tcp_abort(pcb);
            return;
        }
        uint32_t room = tcp_sndbuf(client);
        if (room == 0 || tcp_sndqueuelen(client) >= TCP_SND_QUEUELEN - 2)
        {
            tcp_output(client);
            NET_Poll();
            continue;
        }
        uint32_t n = len < room ? len : room;
        if (tcp_write(client, s, (u16_t)n, TCP_WRITE_FLAG_COPY) != ERR_OK)
        {
            tcp_output(client);
            NET_Poll();
            continue;
        }
        t0 = NET_Ticks(); /* progression : le délai repart */
        s += n;
        len -= n;
    }
    if (client)
        tcp_output(client);
}

uint32_t TCPCONS_IsBusy(void)
{
    return 0; /* TCPCONS_PutString copie les données : jamais occupé */
}

void TCPCONS_Flush(void)
{
    if (client)
        tcp_output(client);
}
