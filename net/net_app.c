/**
 * @file    net_app.c
 * @brief   Network bring-up, PHY link monitor, services:
 *          UDP echo (7), TCP echo (7), iperf2 server (5001). lwIP raw API.
 */
#include "net_app.h"
#include "net_config.h"
#include "board.h"
#include "console.h"
#include "systick.h"
#include "eth_mac.h"
#include "phy_dp83848.h"
#include "ethernetif.h"
#include "tcp_echo.h"

#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "lwip/ip4_addr.h"
#include "lwip/apps/lwiperf.h"
#include "netif/ethernet.h"

static struct netif s_netif;
static bool         s_hw_ok;
static bool         s_link;
static uint32_t     s_t_link;
static uint32_t     s_udp_echo_count;

/* Locally administered unicast MAC derived from the 96-bit chip UID,
 * so two boards on the same network never share a MAC address. */
static void mac_from_uid(uint8_t mac[6])
{
    const uint32_t *uid = (const uint32_t *)UID_BASE;
    const uint32_t  h   = uid[0] ^ (uid[1] * 2654435761UL) ^ (uid[2] * 40503UL);

    mac[0] = 0x02U;                      /* locally administered, unicast */
    mac[1] = 0x80U;
    mac[2] = (uint8_t)(h >> 24);
    mac[3] = (uint8_t)(h >> 16);
    mac[4] = (uint8_t)(h >> 8);
    mac[5] = (uint8_t)h;
}

static void udp_echo_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                          const ip_addr_t *addr, u16_t port)
{
    (void)arg;
    if (p != NULL) {
        /* Send the whole chain back once (the vendor example re-sent tails) */
        (void)udp_sendto(pcb, p, addr, port);
        s_udp_echo_count++;
        pbuf_free(p);
    }
}

static void udp_echo_init(void)
{
    struct udp_pcb *pcb = udp_new();
    if ((pcb != NULL) && (udp_bind(pcb, IP_ADDR_ANY, NET_UDP_ECHO_PORT) == ERR_OK)) {
        udp_recv(pcb, udp_echo_recv, NULL);
        console_printf("UDP echo: listening on port %u\n", (unsigned)NET_UDP_ECHO_PORT);
    } else {
        console_printf("UDP echo: init failed\n");
    }
}

static void iperf_report(void *arg, enum lwiperf_report_type report_type,
                         const ip_addr_t *local_addr, u16_t local_port,
                         const ip_addr_t *remote_addr, u16_t remote_port,
                         u32_t bytes_transferred, u32_t ms_duration, u32_t bandwidth_kbitpsec)
{
    (void)arg;
    (void)local_addr;
    (void)local_port;
    (void)remote_port;

    if (report_type == LWIPERF_TCP_DONE_SERVER) {
        console_printf("iperf: %s -> %lu bytes in %lu ms = %lu.%02lu Mbit/s\n",
                       ipaddr_ntoa(remote_addr),
                       (unsigned long)bytes_transferred, (unsigned long)ms_duration,
                       (unsigned long)(bandwidth_kbitpsec / 1000U),
                       (unsigned long)((bandwidth_kbitpsec % 1000U) / 10U));
    } else {
        console_printf("iperf: test aborted (report type %d)\n", (int)report_type);
    }
}

static void services_init(void)
{
    udp_echo_init();

    if (tcp_echo_init(NET_TCP_ECHO_PORT)) {
        console_printf("TCP echo: listening on port %u\n", (unsigned)NET_TCP_ECHO_PORT);
    } else {
        console_printf("TCP echo: init failed\n");
    }

    if (lwiperf_start_tcp_server_default(iperf_report, NULL) != NULL) {
        console_printf("iperf2 server: port %u (PC: iperf -c <board ip>)\n",
                       (unsigned)LWIPERF_TCP_PORT_DEFAULT);
    } else {
        console_printf("iperf2 server: init failed\n");
    }
}

static void link_monitor(void)
{
    phy_link_t l;

    if (phy_get_link(BOARD_ETH_PHY_ADDR, &l) != PHY_OK) {
        return;
    }
    if (l.link && !s_link) {
        s_link = true;
        eth_mac_set_link(l.speed100, l.full_duplex);
        netif_set_link_up(&s_netif);
        board_led_set(LED2, true);
        console_printf("[%lu ms] LINK UP: %s %s-duplex\n", (unsigned long)systick_ms(),
                       l.speed100 ? "100 Mbit/s" : "10 Mbit/s",
                       l.full_duplex ? "full" : "half");
    } else if (!l.link && s_link) {
        s_link = false;
        netif_set_link_down(&s_netif);
        board_led_set(LED2, false);
        console_printf("[%lu ms] LINK DOWN\n", (unsigned long)systick_ms());
    } else {
        /* no change */
    }
}

bool net_init(uint32_t hclk_hz)
{
    int          addr;
    uint16_t     id1 = 0U;
    uint16_t     id2 = 0U;
    phy_status_t ps;
    ip4_addr_t   ip;
    ip4_addr_t   mask;
    ip4_addr_t   gw;

    s_hw_ok = false;
    s_link  = false;

    if (eth_mac_hw_init(hclk_hz) != ETH_MAC_OK) {
        console_printf("ETH: DMA reset timeout -> no 50 MHz REF_CLK on PA1 (check Y2)\n");
        return false;
    }
    addr = phy_scan(&id1, &id2);
    if (addr != (int)BOARD_ETH_PHY_ADDR) {
        console_printf("ETH: PHY not found at addr %u (scan result %d)\n",
                       (unsigned)BOARD_ETH_PHY_ADDR, addr);
        return false;
    }
    ps = phy_init(BOARD_ETH_PHY_ADDR);
    if (ps != PHY_OK) {
        console_printf("ETH: PHY init error %d\n", (int)ps);
        return false;
    }
    console_printf("ETH: DP83848 ID 0x%04X:0x%04X at addr %u, RMII, autoneg started\n",
                   id1, id2, (unsigned)BOARD_ETH_PHY_ADDR);

    lwip_init();

    IP4_ADDR(&ip,   NET_IP_ADDR0, NET_IP_ADDR1, NET_IP_ADDR2, NET_IP_ADDR3);
    IP4_ADDR(&mask, NET_NETMASK0, NET_NETMASK1, NET_NETMASK2, NET_NETMASK3);
    IP4_ADDR(&gw,   NET_GW_ADDR0, NET_GW_ADDR1, NET_GW_ADDR2, NET_GW_ADDR3);

    mac_from_uid(s_netif.hwaddr);      /* ethernetif_init() programs it into the MAC */

    if (netif_add(&s_netif, &ip, &mask, &gw, NULL, ethernetif_init, ethernet_input) == NULL) {
        console_printf("lwIP: netif_add failed\n");
        return false;
    }
#if LWIP_NETIF_HOSTNAME
    netif_set_hostname(&s_netif, NET_HOSTNAME);
#endif
    netif_set_default(&s_netif);
    netif_set_up(&s_netif);
    netif_set_link_down(&s_netif);     /* link_monitor() raises it */

    console_printf("lwIP %s: IP %s", LWIP_VERSION_STRING, ip4addr_ntoa(&ip));
    console_printf(" mask %s", ip4addr_ntoa(&mask));
    console_printf(" gw %s\n", ip4addr_ntoa(&gw));
    console_printf("MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
                   s_netif.hwaddr[0], s_netif.hwaddr[1], s_netif.hwaddr[2],
                   s_netif.hwaddr[3], s_netif.hwaddr[4], s_netif.hwaddr[5]);

    services_init();

    s_hw_ok  = true;
    s_t_link = systick_ms();
    return true;
}

void net_poll(void)
{
    if (!s_hw_ok) {
        return;
    }
    ethernetif_poll(&s_netif);
    sys_check_timeouts();
    if (systick_elapsed(&s_t_link, NET_LINK_POLL_MS)) {
        link_monitor();
    }
}

bool net_link_up(void)
{
    return s_link;
}

void net_print_status(void)
{
    const eth_mac_stats_t *st = eth_mac_stats();

    console_printf("link %s | rx %lu err %lu rbus %lu | tx %lu busy %lu\n",
                   s_link ? "UP" : "DOWN",
                   (unsigned long)st->rx_frames, (unsigned long)st->rx_errors,
                   (unsigned long)st->rx_buf_unavail,
                   (unsigned long)st->tx_frames, (unsigned long)st->tx_busy);
    console_printf("udp echo %lu pkts | tcp echo %lu conn, %lu bytes\n",
                   (unsigned long)s_udp_echo_count,
                   (unsigned long)tcp_echo_connections(), (unsigned long)tcp_echo_bytes());
}

void net_dump_phy(void)
{
    static const uint8_t regs[] = {
        DP83848_BMCR, DP83848_BMSR, DP83848_PHYIDR1, DP83848_PHYIDR2,
        DP83848_ANAR, DP83848_ANLPAR, DP83848_PHYSTS, DP83848_RBR, DP83848_PHYCR
    };
    uint32_t i;
    uint16_t v;

    for (i = 0U; i < sizeof(regs); i++) {
        if (eth_mdio_read(BOARD_ETH_PHY_ADDR, regs[i], &v) == ETH_MAC_OK) {
            console_printf("  reg 0x%02X = 0x%04X\n", regs[i], v);
        } else {
            console_printf("  reg 0x%02X = <timeout>\n", regs[i]);
        }
    }
}
