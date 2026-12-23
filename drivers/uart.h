/**
 * @file    uart.h
 * @brief   USART1 console (PA9 TX / PA10 RX, AF7), polled text TX, IRQ binary TX, IRQ RX ring buffer.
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

/* Binary block, sent in the background by interrupts. The data must stay
 * unchanged until uart_console_bin_busy() returns false. Text written in the
 * meantime is queued and sent after the block, so it never gets inside it. */
bool uart_console_bin_start(const uint8_t *data, uint32_t len);
bool uart_console_bin_busy(void);

/** Send the queued text once the block is out. Call from the superloop. */
void uart_console_poll(void);

#endif /* UART_H */
