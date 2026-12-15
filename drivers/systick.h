/**
 * @file    systick.h
 * @brief   1 ms system tick.
 */
#ifndef SYSTICK_H
#define SYSTICK_H

#include <stdint.h>
#include <stdbool.h>

void     systick_init(uint32_t hclk_hz);
uint32_t systick_ms(void);
void     systick_delay_ms(uint32_t ms);

/** Non-blocking periodic check for superloop tasks.
 *  Returns true once per period and re-arms *stamp. */
bool     systick_elapsed(uint32_t *stamp, uint32_t period_ms);

#endif /* SYSTICK_H */
