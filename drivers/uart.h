/**
 * @file    uart.h
 * @brief   USART1 console (PA9 TX / PA10 RX, AF7), polled TX, IRQ RX ring buffer.
 */
#ifndef UART_H
#define UART_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

void uart_console_init(uint32_t pclk2_hz, uint32_t baud);
void uart_console_putc(char c);
void uart_console_write(const char *s, size_t len);
void uart_console_puts(const char *s);

/** Returns true and stores a byte in *c if one was received. */
bool uart_console_getc(char *c);

#endif /* UART_H */
