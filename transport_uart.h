#ifndef TRANSPORT_UART_H
#define TRANSPORT_UART_H

#include "transport.h"

typedef enum {
    TRANSPORT_UARTA0 = 0,
    TRANSPORT_UARTA1 = 1
} transport_uart_id_t;

/* Returns NULL if cfg is invalid. Pins and clocks must already be configured. */
transport_t *transport_uart_open(transport_uart_id_t id, const uart_cfg_t *cfg);

#endif
