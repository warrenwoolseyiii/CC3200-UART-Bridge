#ifndef STATS_H
#define STATS_H

#include <stdint.h>

typedef struct {
    uint32_t rx_bytes;
    uint32_t tx_bytes;
    uint32_t rx_overflow;   /* bytes dropped because the RX ring was full */
    uint32_t rx_overrun;    /* hardware FIFO overrun */
    uint32_t rx_framing;
    uint32_t rx_parity;
    uint32_t rx_break;
} port_stats_t;

#define STATS_PORT_COUNT 2u

extern port_stats_t g_port_stats[STATS_PORT_COUNT];

typedef struct {
    uint32_t h2t_fwd;      /* bytes the bridge wrote to the target */
    uint32_t t2h_fwd;      /* bytes the bridge wrote to the host */
    uint32_t h2t_pending;  /* bytes staged, not yet written */
    uint32_t t2h_pending;
} bridge_stats_t;

extern bridge_stats_t g_bridge_stats;

/* idx must be less than STATS_PORT_COUNT */
void stats_reset(unsigned int idx);

#endif
