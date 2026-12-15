/**
 * @file    eth_mac.h
 * @brief   STM32F407 Ethernet MAC: RMII pins, clocks, reset and MDIO (SMI) access.
 *
 * Step 1 scope: hardware bring-up and PHY management only.
 * DMA descriptors and frame RX/TX are added together with the lwIP port.
 */
#ifndef ETH_MAC_H
#define ETH_MAC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    ETH_MAC_OK = 0,
    ETH_MAC_ERR_NO_REFCLK,   /* DMA soft reset never finished: no 50 MHz REF_CLK */
    ETH_MAC_ERR_MDIO_TIMEOUT
} eth_mac_status_t;

/** Configure RMII GPIO (AF11), select RMII in SYSCFG, enable and reset the MAC,
 *  set MDC clock range for HCLK. */
eth_mac_status_t eth_mac_hw_init(uint32_t hclk_hz);

eth_mac_status_t eth_mdio_read(uint8_t phy_addr, uint8_t reg, uint16_t *value);
eth_mac_status_t eth_mdio_write(uint8_t phy_addr, uint8_t reg, uint16_t value);

#endif /* ETH_MAC_H */
