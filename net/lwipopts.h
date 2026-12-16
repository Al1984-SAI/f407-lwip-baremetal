/**
 * @file    lwipopts.h
 * @brief   lwIP 2.1.x configuration: NO_SYS=1, raw API, superloop.
 */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

/* ---- System -------------------------------------------------------------- */
#define NO_SYS                          1
#define SYS_LIGHTWEIGHT_PROT            0   /* lwIP is called only from the superloop */
#define LWIP_NETCONN                    0
#define LWIP_SOCKET                     0
#define LWIP_TIMERS                     1   /* sys_check_timeouts() from the superloop */

/* ---- Memory -------------------------------------------------------------- */
#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (16 * 1024)
#define MEMP_NUM_PBUF                   16
#define MEMP_NUM_UDP_PCB                6
#define MEMP_NUM_TCP_PCB                10  /* echo x4 + iperf + TIME_WAIT */
#define MEMP_NUM_TCP_PCB_LISTEN         4
#define MEMP_NUM_TCP_SEG                32
#define MEMP_NUM_SYS_TIMEOUT            (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 2)
#define PBUF_POOL_SIZE                  20
#define PBUF_POOL_BUFSIZE               1536   /* one Ethernet frame per pool pbuf */

/* ---- Link layer ---------------------------------------------------------- */
#define LWIP_ARP                        1
#define LWIP_ETHERNET                   1
#define ARP_TABLE_SIZE                  10
#define ARP_QUEUEING                    1
#define ETH_PAD_SIZE                    0

/* ---- IPv4 / ICMP / UDP / TCP --------------------------------------------- */
#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ICMP                       1
#define LWIP_RAW                        0
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define TCP_MSS                         1460
#define TCP_WND                         (8 * TCP_MSS)   /* iperf RX throughput */
#define TCP_SND_BUF                     (4 * TCP_MSS)
#define TCP_SND_QUEUELEN                ((4 * TCP_SND_BUF) / TCP_MSS)
#define IP_REASSEMBLY                   0
#define IP_FRAG                         0

#define LWIP_DHCP                       0   /* step 4 */
#define LWIP_AUTOIP                     0
#define LWIP_IGMP                       0
#define LWIP_DNS                        0

/* ---- Netif --------------------------------------------------------------- */
#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_HOSTNAME             1

/* ---- Checksums: software for now (MAC IPCO/CIC offload is a later step) -- */
#define CHECKSUM_GEN_IP                 1
#define CHECKSUM_GEN_UDP                1
#define CHECKSUM_GEN_TCP                1
#define CHECKSUM_GEN_ICMP               1
#define CHECKSUM_CHECK_IP               1
#define CHECKSUM_CHECK_UDP              1
#define CHECKSUM_CHECK_TCP              1
#define CHECKSUM_CHECK_ICMP             1

/* ---- Statistics / debug -------------------------------------------------- */
#define LWIP_STATS                      0
#define LWIP_DEBUG                      0

#endif /* LWIPOPTS_H */
