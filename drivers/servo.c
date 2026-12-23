/**
 * @file    servo.c
 * @brief   Hobby servo driver: TIM4_CH1 PWM on PD12 (register level).
 */
#include "servo.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define SERVO_PERIOD_US 20000U      /* 50 Hz */

static int32_t s_angle = -1;

/* APB1 timer clock: PCLK1 if the APB1 prescaler is 1, otherwise 2 x PCLK1 */
static uint32_t tim_apb1_clock(uint32_t hclk_hz)
{
    const uint32_t ppre1 = (RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos;

    if (ppre1 < 4U) {
        return hclk_hz;
    }
    return (hclk_hz >> (ppre1 - 3U)) * 2U;
}

void servo_init(uint32_t hclk_hz)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    (void)RCC->APB1ENR;

    TIM4->CR1   = 0U;
    TIM4->PSC   = (tim_apb1_clock(hclk_hz) / 1000000U) - 1U;    /* 1 us tick */
    TIM4->ARR   = SERVO_PERIOD_US - 1U;
    TIM4->CCR1  = 0U;                                           /* no pulses */
    /* PWM mode 1 with preload: a new width applies from the next period */
    TIM4->CCMR1 = TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1PE;
    TIM4->CCER  = TIM_CCER_CC1E;
    TIM4->EGR   = TIM_EGR_UG;
    TIM4->CR1   = TIM_CR1_ARPE | TIM_CR1_CEN;

    /* Connect the pin last, when the timer already drives a clean low level */
    gpio_config(GPIOD, 12U, GPIO_MODE_AF, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_DOWN, 2U);
    s_angle = -1;
}

bool servo_set_angle(int32_t deg)
{
    if ((deg < SERVO_ANGLE_MIN) || (deg > SERVO_ANGLE_MAX)) {
        return false;
    }
    TIM4->CCR1 = SERVO_PULSE_MIN_US
               + (((uint32_t)deg * (SERVO_PULSE_MAX_US - SERVO_PULSE_MIN_US)) / 180U);
    s_angle = deg;
    return true;
}

void servo_off(void)
{
    TIM4->CCR1 = 0U;
    s_angle = -1;
}

int32_t servo_get_angle(void)
{
    return s_angle;
}
