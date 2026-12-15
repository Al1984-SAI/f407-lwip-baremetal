/**
 * @file    main.c
 * @brief   Step 1: board bring-up and DP83848 diagnostics over MDIO.
 *
 * Console: USART1 (DB9 via MAX232), 115200 8N1.
 * Expected output:
 *   clock 168 MHz, ETH MAC reset OK (50 MHz REF_CLK present),
 *   PHY found at address 1, ID 2000:5C9x, RMII mode,
 *   link state printed on every change (plug/unplug the cable).
 * LED1 blinks at 1 Hz (superloop alive), LED2 = link up.
 */
#include <stdint.h>
#include <stdbool.h>
#include "board.h"
#include "systick.h"
#include "uart.h"
#include "console.h"
#include "eth_mac.h"
#include "phy_dp83848.h"

#define FW_NAME     "f407-lwip-baremetal"
#define FW_VERSION  "0.1.0"

static const char *phy_status_str(phy_status_t s)
{
    switch (s) {
    case PHY_OK:                return "OK";
    case PHY_ERR_MDIO:          return "MDIO timeout";
    case PHY_ERR_BAD_ID:        return "unexpected PHY ID";
    case PHY_ERR_RESET_TIMEOUT: return "PHY reset timeout";
    case PHY_ERR_NOT_RMII:      return "PHY not strapped to RMII";
    default:                    return "?";
    }
}

static void dump_phy_regs(uint8_t addr)
{
    static const uint8_t regs[] = {
        DP83848_BMCR, DP83848_BMSR, DP83848_PHYIDR1, DP83848_PHYIDR2,
        DP83848_ANAR, DP83848_ANLPAR, DP83848_PHYSTS, DP83848_RBR, DP83848_PHYCR
    };
    uint32_t i;
    uint16_t v;

    for (i = 0U; i < sizeof(regs); i++) {
        if (eth_mdio_read(addr, regs[i], &v) == ETH_MAC_OK) {
            console_printf("  reg 0x%02X = 0x%04X\n", regs[i], v);
        } else {
            console_printf("  reg 0x%02X = <timeout>\n", regs[i]);
        }
    }
}

int main(void)
{
    bool         clk_ok;
    bool         eth_ok = false;
    int          phy_addr;
    uint16_t     id1 = 0U;
    uint16_t     id2 = 0U;
    phy_link_t   link = { false, false, false, false };
    bool         last_link = false;
    uint32_t     t_led = 0U;
    uint32_t     t_phy = 0U;
    char         c;

    clk_ok = board_clock_init();
    systick_init(SystemCoreClock);
    board_gpio_init();
    uart_console_init(clk_ok ? BOARD_PCLK2_HZ : SystemCoreClock, 115200U);

    console_printf("\n\n=== %s v%s ===\n", FW_NAME, FW_VERSION);
    console_printf("SYSCLK: %lu Hz %s\n", (unsigned long)SystemCoreClock,
                   clk_ok ? "(HSE 25 MHz + PLL)" : "(HSE/PLL FAILED, running on HSI)");

    switch (eth_mac_hw_init(SystemCoreClock)) {
    case ETH_MAC_OK:
        console_printf("ETH MAC: reset OK, RMII REF_CLK present\n");
        eth_ok = true;
        break;
    case ETH_MAC_ERR_NO_REFCLK:
        console_printf("ETH MAC: DMA reset timeout -> no 50 MHz REF_CLK on PA1 (check Y2)\n");
        break;
    default:
        console_printf("ETH MAC: init error\n");
        break;
    }

    if (eth_ok) {
        phy_addr = phy_scan(&id1, &id2);
        if (phy_addr < 0) {
            console_printf("PHY: not found on MDIO (check PA2/PC1, R42 pull-up)\n");
        } else {
            phy_status_t ps;
            console_printf("PHY: found at addr %d, ID 0x%04X:0x%04X %s\n", phy_addr, id1, id2,
                           ((id1 == DP83848_ID1) && ((id2 & DP83848_ID2_MASK) == DP83848_ID2))
                               ? "(DP83848)" : "(unknown)");
            if (phy_addr != (int)BOARD_ETH_PHY_ADDR) {
                console_printf("PHY: WARNING address differs from schematic (%u)\n",
                               (unsigned)BOARD_ETH_PHY_ADDR);
            }
            ps = phy_init((uint8_t)phy_addr);
            console_printf("PHY: init %s\n", phy_status_str(ps));
            dump_phy_regs((uint8_t)phy_addr);
        }
    }

    console_printf("Keys: 'r' = dump PHY registers\n");

    for (;;) {
        if (systick_elapsed(&t_led, 500U)) {
            board_led_toggle(LED1);
        }

        if (eth_ok && systick_elapsed(&t_phy, 200U)) {
            if (phy_get_link(BOARD_ETH_PHY_ADDR, &link) == PHY_OK) {
                if (link.link != last_link) {
                    last_link = link.link;
                    board_led_set(LED2, link.link);
                    if (link.link) {
                        console_printf("[%lu ms] LINK UP: %s %s-duplex%s\n",
                                       (unsigned long)systick_ms(),
                                       link.speed100 ? "100 Mbit/s" : "10 Mbit/s",
                                       link.full_duplex ? "full" : "half",
                                       link.an_done ? ", autoneg done" : "");
                    } else {
                        console_printf("[%lu ms] LINK DOWN\n", (unsigned long)systick_ms());
                    }
                }
            }
        }

        if (uart_console_getc(&c)) {
            if ((c == 'r') && eth_ok) {
                dump_phy_regs(BOARD_ETH_PHY_ADDR);
            }
        }
    }
}
