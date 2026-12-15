/**
 * @file    ethernetif.c
 * @brief   lwIP netif glue: copy-based RX/TX between pbufs and DMA buffers.
 */
#include <string.h>
#include "ethernetif.h"
#include "eth_mac.h"
#include "lwip/pbuf.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"

#define IFNAME0 'e'
#define IFNAME1 '0'

/* Max frames handled per poll call, keeps the superloop responsive */
#define RX_BUDGET_PER_POLL  8U

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
    uint8_t *buf;
    (void)netif;

    if (p->tot_len > ETH_MAC_MAX_FRAME) {
        return ERR_BUF;
    }
    buf = eth_mac_tx_buffer();
    if (buf == NULL) {
        return ERR_MEM;               /* TX ring full, lwIP/TCP will retry */
    }
    (void)pbuf_copy_partial(p, buf, p->tot_len, 0U);
    eth_mac_tx_send(p->tot_len);
    return ERR_OK;
}

err_t ethernetif_init(struct netif *netif)
{
    netif->name[0]    = IFNAME0;
    netif->name[1]    = IFNAME1;
    netif->output     = etharp_output;
    netif->linkoutput = low_level_output;
    netif->mtu        = 1500U;
    netif->hwaddr_len = ETH_HWADDR_LEN;
    netif->flags      = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;

    eth_mac_start(netif->hwaddr);
    return ERR_OK;
}

void ethernetif_poll(struct netif *netif)
{
    uint32_t n;

    for (n = 0U; n < RX_BUDGET_PER_POLL; n++) {
        uint16_t       len;
        const uint8_t *frame = eth_mac_rx_get(&len);
        struct pbuf   *p;

        if (frame == NULL) {
            break;
        }
        p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);
        if (p != NULL) {
            (void)pbuf_take(p, frame, len);
        }
        eth_mac_rx_release();          /* buffer copied: give it back to DMA now */

        if (p != NULL) {
            if (netif->input(p, netif) != ERR_OK) {
                pbuf_free(p);
            }
        }
    }
}
