/**
 * @file    phy_dp83848.h
 * @brief   TI DP83848 10/100 PHY management over MDIO.
 */
#ifndef PHY_DP83848_H
#define PHY_DP83848_H

#include <stdint.h>
#include <stdbool.h>

/* Registers */
#define DP83848_BMCR     0x00U   /* Basic Mode Control */
#define DP83848_BMSR     0x01U   /* Basic Mode Status */
#define DP83848_PHYIDR1  0x02U
#define DP83848_PHYIDR2  0x03U
#define DP83848_ANAR     0x04U
#define DP83848_ANLPAR   0x05U
#define DP83848_PHYSTS   0x10U   /* PHY Status */
#define DP83848_MICR     0x11U
#define DP83848_MISR     0x12U
#define DP83848_RBR      0x17U   /* RMII and Bypass */
#define DP83848_PHYCR    0x19U

/* BMCR bits */
#define DP83848_BMCR_RESET       (1U << 15)
#define DP83848_BMCR_LOOPBACK    (1U << 14)
#define DP83848_BMCR_SPEED100    (1U << 13)
#define DP83848_BMCR_ANEN        (1U << 12)
#define DP83848_BMCR_ANRESTART   (1U << 9)
#define DP83848_BMCR_FULLDUPLEX  (1U << 8)

/* PHYSTS bits */
#define DP83848_PHYSTS_LINK      (1U << 0)
#define DP83848_PHYSTS_SPEED10   (1U << 1)
#define DP83848_PHYSTS_DUPLEX    (1U << 2)
#define DP83848_PHYSTS_ANDONE    (1U << 4)

/* RBR bits */
#define DP83848_RBR_RMII_MODE    (1U << 5)

/* Expected ID: OUI 0x080017, model 0x09 */
#define DP83848_ID1              0x2000U
#define DP83848_ID2_MASK         0xFFF0U
#define DP83848_ID2              0x5C90U

typedef struct {
    bool link;
    bool speed100;
    bool full_duplex;
    bool an_done;
} phy_link_t;

typedef enum {
    PHY_OK = 0,
    PHY_ERR_MDIO,
    PHY_ERR_BAD_ID,
    PHY_ERR_RESET_TIMEOUT,
    PHY_ERR_NOT_RMII
} phy_status_t;

/** Scan MDIO addresses 0..31. Returns first address that answers with a
 *  valid ID (not 0x0000/0xFFFF), or -1. */
int          phy_scan(uint16_t *id1, uint16_t *id2);

/** Check ID, soft reset, verify RMII strap, start auto-negotiation. */
phy_status_t phy_init(uint8_t addr);

phy_status_t phy_get_link(uint8_t addr, phy_link_t *link);

#endif /* PHY_DP83848_H */
