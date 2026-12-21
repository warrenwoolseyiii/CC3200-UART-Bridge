#ifndef BRIDGE_H
#define BRIDGE_H

#include <stdint.h>
#include "command.h"
#include "config.h"
#include "transport.h"

/* target_cfg is the live target config, updated by command mode. */
void bridge_init(transport_t *host, transport_t *target, uart_cfg_t *target_cfg);
/* Must be called from command mode only; store operations pause the bridge. */
void bridge_set_store(const config_store_t *store);
void bridge_poll(uint32_t now_ms);

#endif
