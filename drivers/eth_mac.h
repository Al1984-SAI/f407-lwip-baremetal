/**
 * @file    eth_mac.h
 * @brief   STM32F407 Ethernet MAC/DMA driver (RMII), register level.
 *
 * - Bring-up: RMII pins, SYSCFG RMII select, MAC reset, MDIO (SMI) access.
 * - Data path: chained normal DMA descriptors, one frame per buffer,
 *   copy-based RX/TX API (no lwIP dependency in this file).
 * - Polled operation: no ETH interrupt; the superloop calls the RX API.
 */
#ifndef ETH_MAC_H
#define ETH_MAC_H

#include <stdint.h>
#include <stdbool.h>

#define ETH_MAC_RX_DESC_CNT   8U
#define ETH_MAC_TX_DESC_CNT   4U
#define ETH_MAC_BUF_SIZE      1536U     /* >= 1518 + VLAN, multiple of 4 */
#define ETH_MAC_MAX_FRAME     1514U     /* without FCS, MAC appends CRC */

typedef enum {
    ETH_MAC_OK = 0,
    ETH_MAC_ERR_NO_REFCLK,   /* DMA soft reset never finished: no 50 MHz REF_CLK */
    ETH_MAC_ERR_MDIO_TIMEOUT
} eth_mac_status_t;

typedef struct {
    uint32_t rx_frames;
    uint32_t rx_errors;      /* ES set or frame split over descriptors */
    uint32_t rx_buf_unavail; /* RBUS events: all RX descriptors were full */
    uint32_t tx_frames;
    uint32_t tx_busy;        /* no free TX descriptor */
} eth_mac_stats_t;

/* ---- bring-up and PHY management ---------------------------------------- */

/** RMII GPIO (AF11), SYSCFG RMII select, MAC clocks, reset, MDC range. */
eth_mac_status_t eth_mac_hw_init(uint32_t hclk_hz);

eth_mac_status_t eth_mdio_read(uint8_t phy_addr, uint8_t reg, uint16_t *value);
eth_mac_status_t eth_mdio_write(uint8_t phy_addr, uint8_t reg, uint16_t value);

/* ---- data path ----------------------------------------------------------- */

/** Program MAC address, descriptors, filters and start MAC + DMA.
 *  Call after eth_mac_hw_init(). Link parameters default to 100M full. */
void eth_mac_start(const uint8_t mac[6]);

/** Apply the negotiated link parameters to MACCR (call on every link-up). */
void eth_mac_set_link(bool speed100, bool full_duplex);

/** Returns a pointer to the next received frame and its length (without FCS),
 *  or NULL if none. The buffer stays valid until eth_mac_rx_release(). */
const uint8_t *eth_mac_rx_get(uint16_t *len);

/** Give the current RX descriptor back to the DMA. */
void eth_mac_rx_release(void);

/** Returns a free TX buffer (ETH_MAC_BUF_SIZE bytes) or NULL if the ring is full. */
uint8_t *eth_mac_tx_buffer(void);

/** Send 'len' bytes previously written to the buffer from eth_mac_tx_buffer(). */
void eth_mac_tx_send(uint16_t len);

const eth_mac_stats_t *eth_mac_stats(void);

#endif /* ETH_MAC_H */
