/**
 * @file    phy_dp83848.c
 * @brief   TI DP83848 PHY driver.
 */
#include "phy_dp83848.h"
#include "eth_mac.h"
#include "systick.h"

#define PHY_RESET_TIMEOUT_MS  500U

int phy_scan(uint16_t *id1, uint16_t *id2)
{
    uint8_t  a;
    uint16_t r1;
    uint16_t r2;

    for (a = 0U; a < 32U; a++) {
        if ((eth_mdio_read(a, DP83848_PHYIDR1, &r1) == ETH_MAC_OK) &&
            (eth_mdio_read(a, DP83848_PHYIDR2, &r2) == ETH_MAC_OK) &&
            (r1 != 0xFFFFU) && (r1 != 0x0000U)) {
            *id1 = r1;
            *id2 = r2;
            return (int)a;
        }
    }
    return -1;
}

phy_status_t phy_init(uint8_t addr)
{
    uint16_t v;
    uint32_t t0;

    if (eth_mdio_read(addr, DP83848_PHYIDR1, &v) != ETH_MAC_OK) {
        return PHY_ERR_MDIO;
    }
    if (v != DP83848_ID1) {
        return PHY_ERR_BAD_ID;
    }

    /* Soft reset, self-clearing */
    if (eth_mdio_write(addr, DP83848_BMCR, DP83848_BMCR_RESET) != ETH_MAC_OK) {
        return PHY_ERR_MDIO;
    }
    t0 = systick_ms();
    do {
        if (eth_mdio_read(addr, DP83848_BMCR, &v) != ETH_MAC_OK) {
            return PHY_ERR_MDIO;
        }
        if ((uint32_t)(systick_ms() - t0) > PHY_RESET_TIMEOUT_MS) {
            return PHY_ERR_RESET_TIMEOUT;
        }
    } while ((v & DP83848_BMCR_RESET) != 0U);

    /* RMII strap must be latched (MII_MODE pin 39 pulled up on this board) */
    if (eth_mdio_read(addr, DP83848_RBR, &v) != ETH_MAC_OK) {
        return PHY_ERR_MDIO;
    }
    if ((v & DP83848_RBR_RMII_MODE) == 0U) {
        return PHY_ERR_NOT_RMII;
    }

    /* Enable and restart auto-negotiation (advertise defaults: 10/100 HD/FD) */
    if (eth_mdio_write(addr, DP83848_BMCR, DP83848_BMCR_ANEN | DP83848_BMCR_ANRESTART) != ETH_MAC_OK) {
        return PHY_ERR_MDIO;
    }
    return PHY_OK;
}

phy_status_t phy_get_link(uint8_t addr, phy_link_t *link)
{
    uint16_t s;

    if (eth_mdio_read(addr, DP83848_PHYSTS, &s) != ETH_MAC_OK) {
        return PHY_ERR_MDIO;
    }
    link->link        = (s & DP83848_PHYSTS_LINK) != 0U;
    link->speed100    = (s & DP83848_PHYSTS_SPEED10) == 0U;
    link->full_duplex = (s & DP83848_PHYSTS_DUPLEX) != 0U;
    link->an_done     = (s & DP83848_PHYSTS_ANDONE) != 0U;
    return PHY_OK;
}
