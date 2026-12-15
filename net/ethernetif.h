/**
 * @file    ethernetif.h
 * @brief   lwIP netif glue for the STM32F407 MAC driver.
 */
#ifndef ETHERNETIF_H
#define ETHERNETIF_H

#include "lwip/netif.h"
#include "lwip/err.h"

/** netif init callback for netif_add(). Expects netif->hwaddr already set. */
err_t ethernetif_init(struct netif *netif);

/** Move all received frames from the DMA ring into lwIP. Superloop context. */
void  ethernetif_poll(struct netif *netif);

#endif /* ETHERNETIF_H */
