/**
 * @file    net_app.h
 * @brief   Network bring-up, link monitor and services (superloop API).
 */
#ifndef NET_APP_H
#define NET_APP_H

#include <stdbool.h>
#include <stdint.h>

/** MAC + PHY + lwIP init, static IP, UDP echo. Returns false if the
 *  Ethernet hardware is not usable (no REF_CLK / no PHY). */
bool net_init(uint32_t hclk_hz);

/** Call as often as possible from the superloop: RX frames, lwIP timers,
 *  PHY link monitor. */
void net_poll(void);

bool net_link_up(void);

void net_print_status(void);
void net_dump_phy(void);

#endif /* NET_APP_H */
