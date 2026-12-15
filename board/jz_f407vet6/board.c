/**
 * @file    board.c
 * @brief   JZ-F407VET6 clock tree, LEDs and keys.
 */
#include "board.h"
#include "gpio.h"

#define HSE_STARTUP_TIMEOUT   0x00100000UL
#define PLL_LOCK_TIMEOUT      0x00100000UL

/* PLL: 25 MHz / M(25) = 1 MHz VCO input
 *      1 MHz * N(336) = 336 MHz VCO
 *      336 / P(2) = 168 MHz SYSCLK
 *      336 / Q(7) =  48 MHz USB OTG / SDIO / RNG */
#define PLL_M   25U
#define PLL_N   336U
#define PLL_P   2U
#define PLL_Q   7U

typedef struct {
    GPIO_TypeDef *port;
    uint32_t      pin;
} pin_t;

static const pin_t s_leds[] = {
    { GPIOE, 13U },
    { GPIOE, 14U },
    { GPIOE, 15U },
};

static const pin_t s_keys[] = {
    { GPIOE, 10U },
    { GPIOE, 11U },
    { GPIOE, 12U },
};

bool board_clock_init(void)
{
    uint32_t t;

    /* 1. Start HSE */
    RCC->CR |= RCC_CR_HSEON;
    for (t = 0U; ((RCC->CR & RCC_CR_HSERDY) == 0U) && (t < HSE_STARTUP_TIMEOUT); t++) {
    }
    if ((RCC->CR & RCC_CR_HSERDY) == 0U) {
        RCC->CR &= ~RCC_CR_HSEON;
        SystemCoreClock = 16000000UL;
        return false;
    }

    /* 2. Regulator voltage scale 1 (required for 168 MHz) */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    PWR->CR |= PWR_CR_VOS;

    /* 3. Flash: 5 wait states @ 3.3 V / 168 MHz, caches + prefetch */
    FLASH->ACR = FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_5WS;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_5WS) {
    }

    /* 4. Bus prescalers: AHB /1, APB1 /4 (42 MHz), APB2 /2 (84 MHz) */
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))
              | RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;

    /* 5. Configure and start main PLL from HSE */
    RCC->CR &= ~RCC_CR_PLLON;
    RCC->PLLCFGR = (PLL_M << RCC_PLLCFGR_PLLM_Pos)
                 | (PLL_N << RCC_PLLCFGR_PLLN_Pos)
                 | (((PLL_P >> 1U) - 1U) << RCC_PLLCFGR_PLLP_Pos)
                 | RCC_PLLCFGR_PLLSRC_HSE
                 | (PLL_Q << RCC_PLLCFGR_PLLQ_Pos);
    RCC->CR |= RCC_CR_PLLON;
    for (t = 0U; ((RCC->CR & RCC_CR_PLLRDY) == 0U) && (t < PLL_LOCK_TIMEOUT); t++) {
    }
    if ((RCC->CR & RCC_CR_PLLRDY) == 0U) {
        SystemCoreClock = 16000000UL;
        return false;
    }

    /* 6. Switch SYSCLK to PLL */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }

    SystemCoreClock = BOARD_SYSCLK_HZ;
    return true;
}

void board_gpio_init(void)
{
    uint32_t i;

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN
                  | RCC_AHB1ENR_GPIODEN | RCC_AHB1ENR_GPIOEEN;
    (void)RCC->AHB1ENR;

    for (i = 0U; i < (sizeof(s_leds) / sizeof(s_leds[0])); i++) {
        gpio_set(s_leds[i].port, s_leds[i].pin);            /* off (active low) */
        gpio_config(s_leds[i].port, s_leds[i].pin, GPIO_MODE_OUT, GPIO_OT_PP,
                    GPIO_SPEED_LOW, GPIO_PULL_NONE, 0U);
    }
    for (i = 0U; i < (sizeof(s_keys) / sizeof(s_keys[0])); i++) {
        gpio_config(s_keys[i].port, s_keys[i].pin, GPIO_MODE_IN, GPIO_OT_PP,
                    GPIO_SPEED_LOW, GPIO_PULL_UP, 0U);
    }
}

void board_led_set(board_led_t led, bool on)
{
    if (on) {
        gpio_clear(s_leds[led].port, s_leds[led].pin);
    } else {
        gpio_set(s_leds[led].port, s_leds[led].pin);
    }
}

void board_led_toggle(board_led_t led)
{
    gpio_toggle(s_leds[led].port, s_leds[led].pin);
}

bool board_key_pressed(board_key_t key)
{
    return gpio_read(s_keys[key].port, s_keys[key].pin) == 0U;
}
