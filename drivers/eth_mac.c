/**
 * @file    eth_mac.c
 * @brief   STM32F407 Ethernet MAC bring-up and MDIO access (register level).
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
 */
#include "eth_mac.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define ETH_AF                 11U
#define DMA_RESET_TIMEOUT      0x00200000UL
#define MDIO_TIMEOUT           0x0004FFFFUL

typedef struct {
    GPIO_TypeDef *port;
    uint32_t      pin;
} eth_pin_t;

static const eth_pin_t s_rmii_pins[] = {
    { GPIOA, 1U  }, { GPIOA, 2U  }, { GPIOA, 7U  },
    { GPIOC, 1U  }, { GPIOC, 4U  }, { GPIOC, 5U  },
    { GPIOB, 11U }, { GPIOB, 12U }, { GPIOB, 13U },
};

static uint32_t s_mdc_cr;   /* MACMIIAR CR field for current HCLK */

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

eth_mac_status_t eth_mac_hw_init(uint32_t hclk_hz)
{
    uint32_t i;

    /* GPIO clocks */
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

    /* MAC clocks + peripheral reset pulse */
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
