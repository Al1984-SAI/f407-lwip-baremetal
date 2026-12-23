/**
 * @file    main.c
 * @brief   lwIP demo + text command console for the MCP servo server.
 *
 * Console: USART1 (DB9 via MAX232), 115200 8N1. One command per line (Enter):
 *   S<deg> - move servo, 0..180      -> "OK <deg>"
 *   SOFF   - release servo           -> "OK OFF"
 *   S?     - current servo angle     -> "S <deg>" or "S OFF"
 *   P?     - PIR motion sensor       -> "P1" (motion) or "P0"
 *   s      - link state and MAC/DMA counters
 *   r      - dump PHY registers
 * Errors: "ERR RANGE", "ERR CMD".
 *
 * Servo: PD12 (TIM4_CH1). PIR SR505 output: PD13.
 * LED1 blinks at 1 Hz (superloop alive), LED2 = Ethernet link up.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "board.h"
#include "systick.h"
#include "uart.h"
#include "console.h"
#include "gpio.h"
#include "servo.h"
#include "net_app.h"
#include "net_config.h"

#define FW_NAME     "f407-lwip-baremetal"
#define FW_VERSION  "0.4.0"

#define PIR_PORT    GPIOD
#define PIR_PIN     13U

#define CMD_BUF_SIZE 16U

#define HELP_TEXT   "Commands: S<0..180>, SOFF, S?, P?, s = status, r = PHY registers\n"

/* Parse 1..3 decimal digits and nothing else */
static bool parse_angle(const char *s, int32_t *out)
{
    int32_t  v = 0;
    uint32_t n;

    for (n = 0U; s[n] != '\0'; n++) {
        if ((s[n] < '0') || (s[n] > '9') || (n >= 3U)) {
            return false;
        }
        v = (v * 10) + (int32_t)(s[n] - '0');
    }
    *out = v;
    return n > 0U;
}

static void command_execute(const char *cmd, bool net_ok)
{
    int32_t deg;

    if (strcmp(cmd, "S?") == 0) {
        deg = servo_get_angle();
        if (deg < 0) {
            console_printf("S OFF\n");
        } else {
            console_printf("S %ld\n", (long)deg);
        }
    } else if (strcmp(cmd, "SOFF") == 0) {
        servo_off();
        console_printf("OK OFF\n");
    } else if ((cmd[0] == 'S') && parse_angle(&cmd[1], &deg)) {
        if (servo_set_angle(deg)) {
            console_printf("OK %ld\n", (long)deg);
        } else {
            console_printf("ERR RANGE\n");
        }
    } else if (strcmp(cmd, "P?") == 0) {
        console_printf("P%lu\n", (unsigned long)gpio_read(PIR_PORT, PIR_PIN));
    } else if (strcmp(cmd, "s") == 0) {
        if (net_ok) {
            net_print_status();
        }
    } else if (strcmp(cmd, "r") == 0) {
        if (net_ok) {
            net_dump_phy();
        }
    } else if ((strcmp(cmd, "h") == 0) || (strcmp(cmd, "?") == 0)) {
        console_printf(HELP_TEXT);
    } else {
        console_printf("ERR CMD\n");
    }
}

/* Collect characters into a line, execute it on CR or LF */
static void console_poll(bool net_ok)
{
    static char     line[CMD_BUF_SIZE];
    static uint32_t len;
    static bool     overflow;
    char c;

    while (uart_console_getc(&c)) {
        if ((c == '\r') || (c == '\n')) {
            if (overflow) {
                console_printf("ERR CMD\n");
            } else if (len > 0U) {
                line[len] = '\0';
                command_execute(line, net_ok);
            }
            len = 0U;
            overflow = false;
        } else if (len < (CMD_BUF_SIZE - 1U)) {
            line[len] = c;
            len++;
        } else {
            overflow = true;    /* drop the whole line */
        }
    }
}

int main(void)
{
    bool     clk_ok;
    bool     net_ok;
    uint32_t t_led = 0U;

    clk_ok = board_clock_init();
    systick_init(SystemCoreClock);
    board_gpio_init();
    servo_init(SystemCoreClock);
    gpio_config(PIR_PORT, PIR_PIN, GPIO_MODE_IN, GPIO_OT_PP,
                GPIO_SPEED_LOW, GPIO_PULL_DOWN, 0U);
    uart_console_init(clk_ok ? BOARD_PCLK2_HZ : SystemCoreClock, 115200U);

    console_printf("\n\n=== %s v%s ===\n", FW_NAME, FW_VERSION);
    console_printf("SYSCLK: %lu Hz %s\n", (unsigned long)SystemCoreClock,
                   clk_ok ? "(HSE 25 MHz + PLL)" : "(HSE/PLL FAILED, running on HSI)");

    net_ok = net_init(SystemCoreClock);
    if (net_ok) {
        console_printf("Try: ping %d.%d.%d.%d\n",
                       NET_IP_ADDR0, NET_IP_ADDR1, NET_IP_ADDR2, NET_IP_ADDR3);
    }
    console_printf(HELP_TEXT);

    for (;;) {
        net_poll();
        console_poll(net_ok);

        if (systick_elapsed(&t_led, 500U)) {
            board_led_toggle(LED1);
        }
    }
}
