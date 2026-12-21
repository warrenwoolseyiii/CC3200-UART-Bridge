#ifndef TRANSPORT_H
#define TRANSPORT_H

#include <stddef.h>
#include <stdint.h>
#include "config.h"

/* All operations are non-blocking. Each takes the transport's ctx pointer. */
typedef struct transport {
    size_t (*read)(void *ctx, uint8_t *buf, size_t max);
    size_t (*write)(void *ctx, const uint8_t *buf, size_t len); /* returns bytes accepted */
    size_t (*available)(void *ctx);                             /* bytes ready to read */
    int    (*configure)(void *ctx, const uart_cfg_t *cfg);      /* 0 on success, -1 if invalid */
    void  *ctx;
} transport_t;

#endif
