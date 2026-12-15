/**
 * @file    console.c
 * @brief   printf-style console output (blocking, superloop context only).
 */
#include <stdarg.h>
#include <stdio.h>
#include "console.h"
#include "uart.h"

#define CONSOLE_BUF_SIZE 256

void console_printf(const char *fmt, ...)
{
    static char buf[CONSOLE_BUF_SIZE];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (n > 0) {
        if (n >= (int)sizeof(buf)) {
            n = (int)sizeof(buf) - 1;
        }
        uart_console_write(buf, (size_t)n);
    }
}
