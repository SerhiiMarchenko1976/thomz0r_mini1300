/* Mini1300 : adaptation LwIP pour ARM GCC sans OS */
#ifndef ARCH_CC_H
#define ARCH_CC_H
#include <stdint.h>
#include <stdlib.h>
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif
#define LWIP_PLATFORM_DIAG(x)   do { } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { } while (0)
#define LWIP_RAND()             ((u32_t)rand())
#define LWIP_NO_UNISTD_H        1
#endif
