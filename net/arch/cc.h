/**
 * @file    arch/cc.h
 * @brief   lwIP compiler/platform abstraction for Cortex-M4 (GCC and IAR).
 */
#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stddef.h>

/* Cortex-M is little endian */
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif

/* Struct packing */
#if defined(__ICCARM__)
#define PACK_STRUCT_BEGIN  __packed
#define PACK_STRUCT_STRUCT
#define PACK_STRUCT_END
#define PACK_STRUCT_FIELD(x) x
#elif defined(__GNUC__)
#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_STRUCT __attribute__((packed))
#define PACK_STRUCT_END
#define PACK_STRUCT_FIELD(x) x
#endif

/* Diagnostics go to the USART1 console */
void console_printf(const char *fmt, ...);

#define LWIP_PLATFORM_DIAG(x)   do { console_printf x; } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { console_printf("lwIP assert: %s (%s:%d)\n", \
                                     (x), __FILE__, __LINE__); for (;;) { } } while (0)

#endif /* LWIP_ARCH_CC_H */
