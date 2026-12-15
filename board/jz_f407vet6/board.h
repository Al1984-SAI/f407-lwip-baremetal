/**
 * @file    board.h
 * @brief   JZ-F407VET6 development board: pin map and board-level API.
 *
 * Source: vendor schematic STM32F407VET6.SchDoc (2017/10/18).
 *   HSE   : 25 MHz crystal (X1)
 *   ETH   : DP83848IVV, RMII, external 50 MHz oscillator (Y2) -> PA1 + PHY X1
 *           PHY address 0x01 (PHYAD0 internal pull-up), PHY RESET_N tied to NRST
 *   LEDs  : PE13/PE14/PE15, active LOW (anode -> 3.3 V via resistor)
 *   Keys  : PE10/PE11/PE12, active LOW (3.3k pull-up, switch to GND)
 *   USART1: PA9/PA10 -> MAX232 -> DB9 (console)
 *   USART2: PD5/PD6, DE+/RE on PD7 -> MAX3485 (RS-485)
 *   CAN1  : PD1 TX / PD0 RX (AF9), TJA1050, 120R via J3
 *   CAN2  : PB6 TX / PB5 RX (AF9), TJA1050, 120R via J4
 *   SPI2  : PB10 SCK / PC2 MISO / PC3 MOSI, W25Q128 CS on PE3
 *   I2C1  : PB8 SCL / PB9 SDA, AT24C02
 */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include <stdbool.h>
#include "stm32f4xx.h"

#define BOARD_HSE_HZ        25000000UL
#define BOARD_SYSCLK_HZ     168000000UL
#define BOARD_HCLK_HZ       168000000UL
#define BOARD_PCLK1_HZ      42000000UL
#define BOARD_PCLK2_HZ      84000000UL

/* Ethernet */
#define BOARD_ETH_PHY_ADDR  0x01U

typedef enum {
    LED1 = 0,   /* PE13 */
    LED2 = 1,   /* PE14 */
    LED3 = 2    /* PE15 */
} board_led_t;

typedef enum {
    KEY1 = 0,   /* PE10 */
    KEY2 = 1,   /* PE11 */
    KEY3 = 2    /* PE12 */
} board_key_t;

/** Configure clocks: HSE 25 MHz -> PLL -> 168 MHz, USB/SDIO 48 MHz.
 *  Returns false if HSE or PLL failed to start (then runs on HSI 16 MHz). */
bool board_clock_init(void);

void board_gpio_init(void);

void board_led_set(board_led_t led, bool on);
void board_led_toggle(board_led_t led);
bool board_key_pressed(board_key_t key);

#endif /* BOARD_H */
