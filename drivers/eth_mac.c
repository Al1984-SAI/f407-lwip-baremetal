/**
 * @file    eth_mac.c
 * @brief   STM32F407 Ethernet MAC/DMA driver (register level).
 *
 * RMII pin map (JZ-F407VET6, all AF11):
 *   PA1  REF_CLK   (50 MHz from external oscillator Y2)
 *   PA2  MDIO
 *   PA7  CRS_DV
 *   PC1  MDC
 *   PC4  RXD0
 *   PC5  RXD1
 *   PB11 TX_EN
 *   PB12 TXD0
 *   PB13 TXD1
 *
 * DMA descriptors and buffers must live in SRAM1/SRAM2 (not CCM RAM).
 */
#include <stddef.h>
#include "eth_mac.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define ETH_AF                 11U
#define DMA_RESET_TIMEOUT      0x00200000UL
#define MDIO_TIMEOUT           0x0004FFFFUL
#define TX_FLUSH_TIMEOUT       0x00100000UL

/* Normal descriptor bits (RM0090 33.6.7 / 33.6.8) */
#define DESC_OWN               (1UL << 31)

#define TDES0_IC               (1UL << 30)
#define TDES0_LS               (1UL << 29)
#define TDES0_FS               (1UL << 28)
#define TDES0_TCH              (1UL << 20)
#define TDES1_TBS1_MASK        0x1FFFUL

#define RDES0_FL_SHIFT         16U
#define RDES0_FL_MASK          (0x3FFFUL << RDES0_FL_SHIFT)
#define RDES0_ES               (1UL << 15)
#define RDES0_FS               (1UL << 9)
#define RDES0_LS               (1UL << 8)
#define RDES1_RCH              (1UL << 14)
#define RDES1_RBS1_MASK        0x1FFFUL

#define ETH_FCS_LEN            4U

typedef struct {
    volatile uint32_t des0;   /* status / OWN */
    volatile uint32_t des1;   /* control + buffer size */
    volatile uint32_t des2;   /* buffer 1 address */
    volatile uint32_t des3;   /* next descriptor address (chained mode) */
} eth_desc_t;

typedef struct {
    GPIO_TypeDef *port;
    uint32_t      pin;
} eth_pin_t;

static const eth_pin_t s_rmii_pins[] = {
    { GPIOA, 1U  }, { GPIOA, 2U  }, { GPIOA, 7U  },
    { GPIOC, 1U  }, { GPIOC, 4U  }, { GPIOC, 5U  },
    { GPIOB, 11U }, { GPIOB, 12U }, { GPIOB, 13U },
};

static __ALIGNED(4) eth_desc_t s_rx_desc[ETH_MAC_RX_DESC_CNT];
static __ALIGNED(4) eth_desc_t s_tx_desc[ETH_MAC_TX_DESC_CNT];
static __ALIGNED(4) uint8_t    s_rx_buf[ETH_MAC_RX_DESC_CNT][ETH_MAC_BUF_SIZE];
static __ALIGNED(4) uint8_t    s_tx_buf[ETH_MAC_TX_DESC_CNT][ETH_MAC_BUF_SIZE];

static uint32_t         s_rx_idx;
static uint32_t         s_tx_idx;
static uint32_t         s_mdc_cr;
static eth_mac_stats_t  s_stats;

/* ------------------------------------------------------------------------- */
/* MAC registers sit in the 25/50 MHz RMII clock domain: a write needs a few
 * clocks to settle. Read back, wait, write again (same as ST's ETH driver). */
static void mac_reg_write(volatile uint32_t *reg, uint32_t value)
{
    volatile uint32_t i;
    *reg = value;
    value = *reg;
    for (i = 0U; i < 200U; i++) {
    }
    *reg = value;
}

static uint32_t mdc_clock_range(uint32_t hclk_hz)
{
    /* RM0090: MDC must be <= 2.5 MHz */
    if (hclk_hz < 35000000UL) {
        return ETH_MACMIIAR_CR_Div16;
    } else if (hclk_hz < 60000000UL) {
        return ETH_MACMIIAR_CR_Div26;
    } else if (hclk_hz < 100000000UL) {
        return ETH_MACMIIAR_CR_Div42;
    } else if (hclk_hz < 150000000UL) {
        return ETH_MACMIIAR_CR_Div62;
    } else {
        return ETH_MACMIIAR_CR_Div102;
    }
}

/* ---- bring-up ------------------------------------------------------------ */

eth_mac_status_t eth_mac_hw_init(uint32_t hclk_hz)
{
    uint32_t i;

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;

    /* RMII must be selected BEFORE the MAC clocks are enabled (RM0090 8.2.4) */
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    SYSCFG->PMC |= SYSCFG_PMC_MII_RMII_SEL;

    for (i = 0U; i < (sizeof(s_rmii_pins) / sizeof(s_rmii_pins[0])); i++) {
        gpio_config(s_rmii_pins[i].port, s_rmii_pins[i].pin, GPIO_MODE_AF, GPIO_OT_PP,
                    GPIO_SPEED_VHIGH, GPIO_PULL_NONE, ETH_AF);
    }

    RCC->AHB1ENR |= RCC_AHB1ENR_ETHMACEN | RCC_AHB1ENR_ETHMACTXEN | RCC_AHB1ENR_ETHMACRXEN;
    (void)RCC->AHB1ENR;
    RCC->AHB1RSTR |= RCC_AHB1RSTR_ETHMACRST;
    (void)RCC->AHB1RSTR;
    RCC->AHB1RSTR &= ~RCC_AHB1RSTR_ETHMACRST;

    /* DMA software reset: completes only when REF_CLK (50 MHz) is present */
    ETH->DMABMR |= ETH_DMABMR_SR;
    for (i = 0U; ((ETH->DMABMR & ETH_DMABMR_SR) != 0U) && (i < DMA_RESET_TIMEOUT); i++) {
    }
    if ((ETH->DMABMR & ETH_DMABMR_SR) != 0U) {
        return ETH_MAC_ERR_NO_REFCLK;
    }

    s_mdc_cr = mdc_clock_range(hclk_hz);
    return ETH_MAC_OK;
}

static eth_mac_status_t mdio_wait_idle(void)
{
    uint32_t t;
    for (t = 0U; ((ETH->MACMIIAR & ETH_MACMIIAR_MB) != 0U) && (t < MDIO_TIMEOUT); t++) {
    }
    return ((ETH->MACMIIAR & ETH_MACMIIAR_MB) != 0U) ? ETH_MAC_ERR_MDIO_TIMEOUT : ETH_MAC_OK;
}

eth_mac_status_t eth_mdio_read(uint8_t phy_addr, uint8_t reg, uint16_t *value)
{
    if (mdio_wait_idle() != ETH_MAC_OK) {
        return ETH_MAC_ERR_MDIO_TIMEOUT;
    }
    ETH->MACMIIAR = (((uint32_t)phy_addr << 11) & ETH_MACMIIAR_PA)
                  | (((uint32_t)reg << 6) & ETH_MACMIIAR_MR)
                  | s_mdc_cr
                  | ETH_MACMIIAR_MB;                 /* MW = 0: read */
    if (mdio_wait_idle() != ETH_MAC_OK) {
        return ETH_MAC_ERR_MDIO_TIMEOUT;
    }
    *value = (uint16_t)(ETH->MACMIIDR & 0xFFFFU);
    return ETH_MAC_OK;
}

eth_mac_status_t eth_mdio_write(uint8_t phy_addr, uint8_t reg, uint16_t value)
{
    if (mdio_wait_idle() != ETH_MAC_OK) {
        return ETH_MAC_ERR_MDIO_TIMEOUT;
    }
    ETH->MACMIIDR = value;
    ETH->MACMIIAR = (((uint32_t)phy_addr << 11) & ETH_MACMIIAR_PA)
                  | (((uint32_t)reg << 6) & ETH_MACMIIAR_MR)
                  | s_mdc_cr
                  | ETH_MACMIIAR_MW
                  | ETH_MACMIIAR_MB;
    return mdio_wait_idle();
}

/* ---- data path ----------------------------------------------------------- */

static void descriptors_init(void)
{
    uint32_t i;

    for (i = 0U; i < ETH_MAC_RX_DESC_CNT; i++) {
        s_rx_desc[i].des1 = RDES1_RCH | (ETH_MAC_BUF_SIZE & RDES1_RBS1_MASK);
        s_rx_desc[i].des2 = (uint32_t)&s_rx_buf[i][0];
        s_rx_desc[i].des3 = (uint32_t)&s_rx_desc[(i + 1U) % ETH_MAC_RX_DESC_CNT];
        s_rx_desc[i].des0 = DESC_OWN;                  /* owned by DMA */
    }
    for (i = 0U; i < ETH_MAC_TX_DESC_CNT; i++) {
        s_tx_desc[i].des0 = TDES0_TCH;                 /* owned by CPU */
        s_tx_desc[i].des1 = 0U;
        s_tx_desc[i].des2 = (uint32_t)&s_tx_buf[i][0];
        s_tx_desc[i].des3 = (uint32_t)&s_tx_desc[(i + 1U) % ETH_MAC_TX_DESC_CNT];
    }
    s_rx_idx = 0U;
    s_tx_idx = 0U;

    ETH->DMARDLAR = (uint32_t)&s_rx_desc[0];
    ETH->DMATDLAR = (uint32_t)&s_tx_desc[0];
}

void eth_mac_start(const uint8_t mac[6])
{
    uint32_t t;

    /* MAC address 0 */
    mac_reg_write(&ETH->MACA0HR, ((uint32_t)mac[5] << 8) | (uint32_t)mac[4]);
    mac_reg_write(&ETH->MACA0LR, ((uint32_t)mac[3] << 24) | ((uint32_t)mac[2] << 16)
                               | ((uint32_t)mac[1] << 8)  |  (uint32_t)mac[0]);

    /* Filter: perfect unicast match + broadcast. Multicast: pass all
     * (needed later for IGMP/mDNS; harmless now). */
    mac_reg_write(&ETH->MACFFR, ETH_MACFFR_PAM);

    /* MAC config: 100M full duplex until the PHY reports the real link.
     * IPCO off: checksums are computed by lwIP in software. */
    mac_reg_write(&ETH->MACCR, ETH_MACCR_FES | ETH_MACCR_DM);

    /* DMA bus mode: address-aligned fixed bursts of 32 beats, RX:TX = 2:1 */
    ETH->DMABMR = ETH_DMABMR_AAB | ETH_DMABMR_FB | ETH_DMABMR_USP
                | ETH_DMABMR_RDP_32Beat | ETH_DMABMR_PBL_32Beat | ETH_DMABMR_RTPR_2_1;

    descriptors_init();

    /* DMA operation mode: store-and-forward both directions, operate on second frame */
    ETH->DMAOMR = ETH_DMAOMR_RSF | ETH_DMAOMR_TSF | ETH_DMAOMR_OSF;

    /* Polled driver: no DMA interrupts */
    ETH->DMAIER = 0U;

    /* Enable MAC TX, flush TX FIFO, enable MAC RX, start DMA */
    mac_reg_write(&ETH->MACCR, ETH->MACCR | ETH_MACCR_TE);
    ETH->DMAOMR |= ETH_DMAOMR_FTF;
    for (t = 0U; ((ETH->DMAOMR & ETH_DMAOMR_FTF) != 0U) && (t < TX_FLUSH_TIMEOUT); t++) {
    }
    mac_reg_write(&ETH->MACCR, ETH->MACCR | ETH_MACCR_RE);
    ETH->DMAOMR |= ETH_DMAOMR_ST | ETH_DMAOMR_SR;
}

void eth_mac_set_link(bool speed100, bool full_duplex)
{
    uint32_t cr = ETH->MACCR & ~(ETH_MACCR_FES | ETH_MACCR_DM);
    if (speed100) {
        cr |= ETH_MACCR_FES;
    }
    if (full_duplex) {
        cr |= ETH_MACCR_DM;
    }
    mac_reg_write(&ETH->MACCR, cr);
}

const uint8_t *eth_mac_rx_get(uint16_t *len)
{
    for (;;) {
        eth_desc_t *d = &s_rx_desc[s_rx_idx];
        const uint32_t st = d->des0;
        uint32_t fl;

        if ((st & DESC_OWN) != 0U) {
            return NULL;                          /* nothing received */
        }
        fl = (st & RDES0_FL_MASK) >> RDES0_FL_SHIFT;
        if (((st & RDES0_ES) != 0U) ||
            ((st & (RDES0_FS | RDES0_LS)) != (RDES0_FS | RDES0_LS)) ||
            (fl <= ETH_FCS_LEN)) {
            s_stats.rx_errors++;
            eth_mac_rx_release();                 /* drop and look at the next one */
            continue;
        }
        *len = (uint16_t)(fl - ETH_FCS_LEN);
        s_stats.rx_frames++;
        return (const uint8_t *)d->des2;
    }
}

void eth_mac_rx_release(void)
{
    s_rx_desc[s_rx_idx].des0 = DESC_OWN;
    s_rx_idx = (s_rx_idx + 1U) % ETH_MAC_RX_DESC_CNT;

    /* DMA suspends when it ran out of descriptors: resume it */
    if ((ETH->DMASR & ETH_DMASR_RBUS) != 0U) {
        ETH->DMASR = ETH_DMASR_RBUS;
        ETH->DMARPDR = 0U;
        s_stats.rx_buf_unavail++;
    }
}

uint8_t *eth_mac_tx_buffer(void)
{
    const eth_desc_t *d = &s_tx_desc[s_tx_idx];
    if ((d->des0 & DESC_OWN) != 0U) {
        s_stats.tx_busy++;
        return NULL;
    }
    return (uint8_t *)d->des2;
}

void eth_mac_tx_send(uint16_t len)
{
    eth_desc_t *d = &s_tx_desc[s_tx_idx];

    d->des1 = (uint32_t)len & TDES1_TBS1_MASK;
    __DMB();
    d->des0 = TDES0_TCH | TDES0_FS | TDES0_LS | DESC_OWN;
    __DSB();

    s_tx_idx = (s_tx_idx + 1U) % ETH_MAC_TX_DESC_CNT;
    s_stats.tx_frames++;

    /* Kick the TX DMA (it suspends when it finds a CPU-owned descriptor) */
    if ((ETH->DMASR & ETH_DMASR_TBUS) != 0U) {
        ETH->DMASR = ETH_DMASR_TBUS;
    }
    ETH->DMATPDR = 0U;
}

const eth_mac_stats_t *eth_mac_stats(void)
{
    return &s_stats;
}
