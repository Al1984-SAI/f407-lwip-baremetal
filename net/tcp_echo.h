/**
 * @file    tcp_echo.h
 * @brief   TCP echo server (RFC 862) on lwIP raw API.
 */
#ifndef TCP_ECHO_H
#define TCP_ECHO_H

#include <stdint.h>
#include <stdbool.h>

bool     tcp_echo_init(uint16_t port);
uint32_t tcp_echo_bytes(void);
uint32_t tcp_echo_connections(void);

#endif /* TCP_ECHO_H */
