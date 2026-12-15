/**
 * @file    gpio.h
 * @brief   Minimal register-level GPIO helpers for STM32F4.
 */
#ifndef GPIO_H
#define GPIO_H

#include <stdint.h>
#include "stm32f4xx.h"

typedef enum {
    GPIO_MODE_IN  = 0U,
    GPIO_MODE_OUT = 1U,
    GPIO_MODE_AF  = 2U,
    GPIO_MODE_AN  = 3U
} gpio_mode_t;

typedef enum {
    GPIO_OT_PP = 0U,
    GPIO_OT_OD = 1U
} gpio_otype_t;

typedef enum {
    GPIO_SPEED_LOW    = 0U,
    GPIO_SPEED_MEDIUM = 1U,
    GPIO_SPEED_HIGH   = 2U,
    GPIO_SPEED_VHIGH  = 3U
} gpio_speed_t;

typedef enum {
    GPIO_PULL_NONE = 0U,
    GPIO_PULL_UP   = 1U,
    GPIO_PULL_DOWN = 2U
} gpio_pull_t;

/** Configure one pin. 'af' is used only when mode == GPIO_MODE_AF. */
static inline void gpio_config(GPIO_TypeDef *port, uint32_t pin,
                               gpio_mode_t mode, gpio_otype_t otype,
                               gpio_speed_t speed, gpio_pull_t pull,
                               uint32_t af)
{
    const uint32_t p2 = pin * 2U;

    if (mode == GPIO_MODE_AF) {
        volatile uint32_t *afr = &port->AFR[pin >> 3];
        const uint32_t p4 = (pin & 7U) * 4U;
        *afr = (*afr & ~(0xFUL << p4)) | ((af & 0xFUL) << p4);
    }
    port->OSPEEDR = (port->OSPEEDR & ~(3UL << p2)) | ((uint32_t)speed << p2);
    port->OTYPER  = (port->OTYPER  & ~(1UL << pin)) | ((uint32_t)otype << pin);
    port->PUPDR   = (port->PUPDR   & ~(3UL << p2)) | ((uint32_t)pull << p2);
    port->MODER   = (port->MODER   & ~(3UL << p2)) | ((uint32_t)mode << p2);
}

static inline void gpio_set(GPIO_TypeDef *port, uint32_t pin)
{
    port->BSRR = (1UL << pin);
}

static inline void gpio_clear(GPIO_TypeDef *port, uint32_t pin)
{
    port->BSRR = (1UL << (pin + 16U));
}

static inline uint32_t gpio_read(const GPIO_TypeDef *port, uint32_t pin)
{
    return (port->IDR >> pin) & 1UL;
}

static inline void gpio_toggle(GPIO_TypeDef *port, uint32_t pin)
{
    if ((port->ODR >> pin) & 1UL) {
        gpio_clear(port, pin);
    } else {
        gpio_set(port, pin);
    }
}

#endif /* GPIO_H */
