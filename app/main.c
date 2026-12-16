/**
 * @file    main.c
 * @brief   Step 3: lwIP 2.1 (NO_SYS=1) on DP83848 RMII: ping, UDP/TCP echo, iperf2 server.
 *
 * Console: USART1 (DB9 via MAX232), 115200 8N1.
 *   's' - link state and MAC/DMA counters
 *   'r' - dump PHY registers
 * LED1 blinks at 1 Hz (superloop alive), LED2 = Ethernet link up.
 */
#include <stdint.h>
#include <stdbool.h>
#include "board.h"
#include "systick.h"
#include "uart.h"
#include "console.h"
#include "net_app.h"
#include "net_config.h"

#define FW_NAME     "f407-lwip-baremetal"
#define FW_VERSION  "0.3.0"

static void console_poll(bool net_ok)
{
    char c;

    if (!uart_console_getc(&c)) {
        return;
    }
    switch (c) {
    case 's':
        if (net_ok) {
            net_print_status();
        }
        break;
    case 'r':
        if (net_ok) {
            net_dump_phy();
        }
        break;
    case '?':
    case 'h':
        console_printf("Keys: s = status/counters, r = PHY registers\n");
        break;
    default:
        break;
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
    uart_console_init(clk_ok ? BOARD_PCLK2_HZ : SystemCoreClock, 115200U);

    console_printf("\n\n=== %s v%s ===\n", FW_NAME, FW_VERSION);
    console_printf("SYSCLK: %lu Hz %s\n", (unsigned long)SystemCoreClock,
                   clk_ok ? "(HSE 25 MHz + PLL)" : "(HSE/PLL FAILED, running on HSI)");

    net_ok = net_init(SystemCoreClock);
    if (net_ok) {
        console_printf("Try: ping %d.%d.%d.%d\n",
                       NET_IP_ADDR0, NET_IP_ADDR1, NET_IP_ADDR2, NET_IP_ADDR3);
    }
    console_printf("Keys: s = status/counters, r = PHY registers\n");

    for (;;) {
        net_poll();
        console_poll(net_ok);

        if (systick_elapsed(&t_led, 500U)) {
            board_led_toggle(LED1);
        }
    }
}
