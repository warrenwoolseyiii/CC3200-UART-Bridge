#include "stats.h"

port_stats_t g_port_stats[STATS_PORT_COUNT];
bridge_stats_t g_bridge_stats;

void stats_reset(unsigned int idx)
{
    port_stats_t *s = &g_port_stats[idx];
    s->rx_bytes = 0;
    s->tx_bytes = 0;
    s->rx_overflow = 0;
    s->rx_overrun = 0;
    s->rx_framing = 0;
    s->rx_parity = 0;
    s->rx_break = 0;
}
