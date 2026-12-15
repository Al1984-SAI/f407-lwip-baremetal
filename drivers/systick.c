/**
 * @file    systick.c
 * @brief   1 ms system tick. Also provides sys_now() for lwIP (NO_SYS=1).
 */
#include "systick.h"
#include "stm32f4xx.h"

static volatile uint32_t s_ms;

void systick_init(uint32_t hclk_hz)
{
    s_ms = 0U;
    SysTick->LOAD = (hclk_hz / 1000U) - 1U;
    SysTick->VAL  = 0U;
    NVIC_SetPriority(SysTick_IRQn, 15U);    /* lowest: only a counter */
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}

uint32_t systick_ms(void)
{
    return s_ms;
}

void systick_delay_ms(uint32_t ms)
{
    const uint32_t start = s_ms;
    while ((uint32_t)(s_ms - start) < ms) {
    }
}

bool systick_elapsed(uint32_t *stamp, uint32_t period_ms)
{
    const uint32_t now = s_ms;
    if ((uint32_t)(now - *stamp) >= period_ms) {
        *stamp = now;
        return true;
    }
    return false;
}

/* lwIP time base (declared in lwip/sys.h when NO_SYS=1) */
uint32_t sys_now(void)
{
    return s_ms;
}

void SysTick_Handler(void)
{
    s_ms++;
}
