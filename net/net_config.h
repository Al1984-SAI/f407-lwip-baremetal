/**
 * @file    net_config.h
 * @brief   Network settings (static IPv4 until DHCP is added).
 *
 * Default setup: board cable plugged directly into the PC Ethernet port.
 *   PC Ethernet adapter: 192.168.10.1 / 255.255.255.0, no gateway
 *   Board:               192.168.10.10
 * Use a subnet different from the PC Wi-Fi network (192.168.1.x).
 */
#ifndef NET_CONFIG_H
#define NET_CONFIG_H

#define NET_IP_ADDR0        192
#define NET_IP_ADDR1        168
#define NET_IP_ADDR2        10
#define NET_IP_ADDR3        10

#define NET_NETMASK0        255
#define NET_NETMASK1        255
#define NET_NETMASK2        255
#define NET_NETMASK3        0

#define NET_GW_ADDR0        192
#define NET_GW_ADDR1        168
#define NET_GW_ADDR2        10
#define NET_GW_ADDR3        1

#define NET_HOSTNAME        "f407-lwip"

/* Echo servers (RFC 862) */
#define NET_UDP_ECHO_PORT   7
#define NET_TCP_ECHO_PORT   7

/* PHY link poll period */
#define NET_LINK_POLL_MS    200U

#endif /* NET_CONFIG_H */
