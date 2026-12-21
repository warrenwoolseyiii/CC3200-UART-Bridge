#ifndef BRIDGE_H
#define BRIDGE_H

#include "transport.h"

void bridge_init(transport_t *host, transport_t *target);
void bridge_poll(void);

#endif
