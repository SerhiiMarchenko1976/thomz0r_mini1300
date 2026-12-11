/*
 * Mini1300 : pilote Ethernet LwIP pour la STM32F746G-Discovery (MAC interne + PHY LAN8742A en RMII).
 * Mode interrogé (pas d'interruption) : NET_Poll() appelle ethernetif_input().
 * Descripteurs et tampons DMA en SDRAM (zone non cachée par le MPU), donc pas de gestion de cache.
 * Licence GPL v3.
 */
#include <string.h>
#include "stm32f7xx_hal.h"
#include "lwip/opt.h"
#include "lwip/pbuf.h"
#include "lwip/etharp.h"
#include "lwip/igmp.h"
#include "netif/ethernet.h"
#include "ethernetif.h"

#define IFNAME0 'e'
#define IFNAME1 'n'

/* Registres du LAN8742A */
#define LAN_PHY_ADDR        0x00
#define LAN_BCR             0x00
#define LAN_BSR             0x01
#define LAN_PHYSCSR         0x1F
#define LAN_BCR_RESET       0x8000
#define LAN_BCR_AUTONEG     0x1000
#define LAN_BCR_RESTART_AN  0x0200
#define LAN_BSR_LINK        0x0004
#define LAN_BSR_AN_DONE     0x0020
#define LAN_SCSR_HCDSPEED   0x001C   /* 001 10M HD, 101 10M FD, 010 100M HD, 110 100M FD */

ETH_HandleTypeDef heth;

static ETH_DMADescTypeDef __attribute__((section(".user_sdram"), aligned(32))) DMARxDscrTab[ETH_RXBUFNB];
static ETH_DMADescTypeDef __attribute__((section(".user_sdram"), aligned(32))) DMATxDscrTab[ETH_TXBUFNB];
static uint8_t __attribute__((section(".user_sdram"), aligned(32))) Rx_Buff[ETH_RXBUFNB][ETH_RX_BUF_SIZE];
static uint8_t __attribute__((section(".user_sdram"), aligned(32))) Tx_Buff[ETH_TXBUFNB][ETH_TX_BUF_SIZE];

static int eth_ok = 0;

void HAL_ETH_MspInit(ETH_HandleTypeDef *h)
{
    GPIO_InitTypeDef g;
    (void)h;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();

    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF11_ETH;

    /* PA1 REF_CLK, PA2 MDIO, PA7 CRS_DV */
    g.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &g);
    /* PC1 MDC, PC4 RXD0, PC5 RXD1 */
    g.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;
    HAL_GPIO_Init(GPIOC, &g);
    /* PG11 TX_EN, PG13 TXD0, PG14 TXD1 */
    g.Pin = GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14;
    HAL_GPIO_Init(GPIOG, &g);

    __HAL_RCC_ETH_CLK_ENABLE();
}

static void phy_write(uint16_t reg, uint32_t val)
{
    HAL_ETH_WritePHYRegister(&heth, reg, val);
}

static uint32_t phy_read(uint16_t reg)
{
    uint32_t v = 0;
    if (HAL_ETH_ReadPHYRegister(&heth, reg, &v) != HAL_OK)
        return 0xFFFF;
    return v;
}

static void low_level_init(struct netif *netif)
{
    static uint8_t mac[6];
    uint32_t uid0 = *(volatile uint32_t *)(UID_BASE);
    uint32_t uid1 = *(volatile uint32_t *)(UID_BASE + 4);
    uint32_t uid2 = *(volatile uint32_t *)(UID_BASE + 8);
    uint32_t h = uid0 ^ (uid1 * 2654435761u) ^ (uid2 * 40503u);

    /* Adresse MAC « administrée localement » tirée de l'identifiant unique du STM32 */
    mac[0] = 0x02; mac[1] = 0x4D; /* 'M' */
    mac[2] = (uint8_t)(h >> 24); mac[3] = (uint8_t)(h >> 16);
    mac[4] = (uint8_t)(h >> 8);  mac[5] = (uint8_t)h;

    heth.Instance = ETH;
    heth.Init.MACAddr = mac;
    heth.Init.AutoNegotiation = ETH_AUTONEGOTIATION_DISABLE; /* négociation gérée ici, sans bloquer */
    heth.Init.Speed = ETH_SPEED_100M;
    heth.Init.DuplexMode = ETH_MODE_FULLDUPLEX;
    heth.Init.RxMode = ETH_RXPOLLING_MODE;
    heth.Init.ChecksumMode = ETH_CHECKSUM_BY_HARDWARE;
    heth.Init.MediaInterface = ETH_MEDIA_INTERFACE_RMII;
    heth.Init.PhyAddress = LAN_PHY_ADDR;

    if (HAL_ETH_Init(&heth) != HAL_OK)
    {
        eth_ok = 0;
        return;
    }
    eth_ok = 1;

    /* Laisser passer le multicast (mDNS) */
    heth.Instance->MACFFR |= ETH_MACFFR_PAM;

    HAL_ETH_DMATxDescListInit(&heth, DMATxDscrTab, &Tx_Buff[0][0], ETH_TXBUFNB);
    HAL_ETH_DMARxDescListInit(&heth, DMARxDscrTab, &Rx_Buff[0][0], ETH_RXBUFNB);

    netif->hwaddr_len = ETH_HWADDR_LEN;
    memcpy(netif->hwaddr, mac, 6);
    netif->mtu = 1500;
    netif->flags |= NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_IGMP;

    HAL_ETH_Start(&heth);

    /* Relancer l'auto-négociation (HAL_ETH_Init a forcé 100M FD) */
    phy_write(LAN_BCR, LAN_BCR_AUTONEG | LAN_BCR_RESTART_AN);
}

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
    struct pbuf *q;
    uint32_t framelength = 0, bufferoffset = 0, byteslefttocopy, payloadoffset;
    __IO ETH_DMADescTypeDef *DmaTxDesc = heth.TxDesc;
    uint8_t *buffer = (uint8_t *)(heth.TxDesc->Buffer1Addr);
    err_t errval = ERR_OK;
    (void)netif;

    if (!eth_ok)
        return ERR_IF;

    for (q = p; q != NULL; q = q->next)
    {
        if ((DmaTxDesc->Status & ETH_DMATXDESC_OWN) != (uint32_t)RESET)
        {
            errval = ERR_USE;
            goto error;
        }
        byteslefttocopy = q->len;
        payloadoffset = 0;
        while ((byteslefttocopy + bufferoffset) > ETH_TX_BUF_SIZE)
        {
            memcpy(buffer + bufferoffset, (uint8_t *)q->payload + payloadoffset, ETH_TX_BUF_SIZE - bufferoffset);
            DmaTxDesc = (ETH_DMADescTypeDef *)(DmaTxDesc->Buffer2NextDescAddr);
            if ((DmaTxDesc->Status & ETH_DMATXDESC_OWN) != (uint32_t)RESET)
            {
                errval = ERR_USE;
                goto error;
            }
            buffer = (uint8_t *)(DmaTxDesc->Buffer1Addr);
            byteslefttocopy -= (ETH_TX_BUF_SIZE - bufferoffset);
            payloadoffset += (ETH_TX_BUF_SIZE - bufferoffset);
            framelength += (ETH_TX_BUF_SIZE - bufferoffset);
            bufferoffset = 0;
        }
        memcpy(buffer + bufferoffset, (uint8_t *)q->payload + payloadoffset, byteslefttocopy);
        bufferoffset += byteslefttocopy;
        framelength += byteslefttocopy;
    }
    __DSB();
    HAL_ETH_TransmitFrame(&heth, framelength);
    /* Relance systématique du DMA d'émission : HAL ne le fait que si TBUS est déjà levé, et le
       descripteur (en SDRAM) peut devenir visible juste après que le DMA s'est suspendu. Sans
       cela, la trame ne part qu'avec la suivante (ping à +500 ms). */
    __DSB();
    heth.Instance->DMATPDR = 0;

error:
    /* Reprise après un sous-débit du DMA d'émission */
    if ((heth.Instance->DMASR & ETH_DMASR_TUS) != (uint32_t)RESET)
    {
        heth.Instance->DMASR = ETH_DMASR_TUS;
        heth.Instance->DMATPDR = 0;
    }
    return errval;
}

static struct pbuf *low_level_input(struct netif *netif)
{
    struct pbuf *p = NULL, *q;
    uint32_t len, bufferoffset = 0, payloadoffset, byteslefttocopy, i;
    uint8_t *buffer;
    __IO ETH_DMADescTypeDef *dmarxdesc;
    (void)netif;

    if (HAL_ETH_GetReceivedFrame(&heth) != HAL_OK)
        return NULL;

    len = heth.RxFrameInfos.length;
    buffer = (uint8_t *)heth.RxFrameInfos.buffer;

    if (len > 0)
        p = pbuf_alloc(PBUF_RAW, (u16_t)len, PBUF_POOL);

    dmarxdesc = heth.RxFrameInfos.FSRxDesc;
    if (p != NULL)
    {
        for (q = p; q != NULL; q = q->next)
        {
            byteslefttocopy = q->len;
            payloadoffset = 0;
            while ((byteslefttocopy + bufferoffset) > ETH_RX_BUF_SIZE)
            {
                memcpy((uint8_t *)q->payload + payloadoffset, buffer + bufferoffset, ETH_RX_BUF_SIZE - bufferoffset);
                dmarxdesc = (ETH_DMADescTypeDef *)(dmarxdesc->Buffer2NextDescAddr);
                buffer = (uint8_t *)(dmarxdesc->Buffer1Addr);
                byteslefttocopy -= (ETH_RX_BUF_SIZE - bufferoffset);
                payloadoffset += (ETH_RX_BUF_SIZE - bufferoffset);
                bufferoffset = 0;
            }
            memcpy((uint8_t *)q->payload + payloadoffset, buffer + bufferoffset, byteslefttocopy);
            bufferoffset += byteslefttocopy;
        }
    }

    /* Rendre les descripteurs au DMA */
    dmarxdesc = heth.RxFrameInfos.FSRxDesc;
    for (i = 0; i < heth.RxFrameInfos.SegCount; i++)
    {
        dmarxdesc->Status |= ETH_DMARXDESC_OWN;
        dmarxdesc = (ETH_DMADescTypeDef *)(dmarxdesc->Buffer2NextDescAddr);
    }
    heth.RxFrameInfos.SegCount = 0;
    __DSB();
    heth.Instance->DMARPDR = 0; /* même précaution en réception */

    if ((heth.Instance->DMASR & ETH_DMASR_RBUS) != (uint32_t)RESET)
    {
        heth.Instance->DMASR = ETH_DMASR_RBUS;
        heth.Instance->DMARPDR = 0;
    }
    return p;
}

int ethernetif_input(struct netif *netif)
{
    int n = 0;
    struct pbuf *p;
    if (!eth_ok)
        return 0;
    while (n < 8 && (p = low_level_input(netif)) != NULL)
    {
        if (netif->input(p, netif) != ERR_OK)
            pbuf_free(p);
        n++;
    }
    return n;
}

int ethernetif_link_poll(struct netif *netif)
{
    uint32_t bsr, scsr, maccr;
    if (!eth_ok)
        return 0;
    bsr = phy_read(LAN_BSR);
    if (bsr == 0xFFFF)
        return netif_is_link_up(netif);
    bsr = phy_read(LAN_BSR); /* bit de lien verrouillé : deuxième lecture = état actuel */
    if ((bsr & LAN_BSR_LINK) && (bsr & LAN_BSR_AN_DONE))
    {
        if (!netif_is_link_up(netif))
        {
            scsr = phy_read(LAN_PHYSCSR) & LAN_SCSR_HCDSPEED;
            maccr = heth.Instance->MACCR & ~(ETH_MACCR_FES | ETH_MACCR_DM);
            if (scsr & 0x0008) maccr |= ETH_MACCR_FES; /* 100 Mbit/s */
            if (scsr & 0x0010) maccr |= ETH_MACCR_DM;  /* duplex intégral */
            heth.Instance->MACCR = maccr;
            (void)heth.Instance->MACCR;
            HAL_Delay(1);
            heth.Instance->MACCR = maccr;
            netif_set_link_up(netif);
        }
    }
    else if (netif_is_link_up(netif))
    {
        netif_set_link_down(netif);
    }
    return netif_is_link_up(netif);
}

#if LWIP_IGMP
static err_t igmp_mac_filter(struct netif *netif, const ip4_addr_t *group, enum netif_mac_filter_action action)
{
    (void)netif; (void)group; (void)action;
    return ERR_OK; /* tout le multicast est déjà accepté (PAM) */
}
#endif

err_t ethernetif_init(struct netif *netif)
{
    netif->name[0] = IFNAME0;
    netif->name[1] = IFNAME1;
    netif->output = etharp_output;
    netif->linkoutput = low_level_output;
#if LWIP_IGMP
    netif_set_igmp_mac_filter(netif, igmp_mac_filter);
#endif
    low_level_init(netif);
    return ERR_OK;
}

int ethernetif_present(void)
{
    return eth_ok;
}
