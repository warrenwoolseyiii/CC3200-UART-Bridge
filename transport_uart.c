#include "hw_types.h"
#include "hw_ints.h"
#include "hw_memmap.h"
#include "interrupt.h"
#include "prcm.h"
#include "rom_map.h"
#include "uart.h"
#include "ringbuf.h"
#include "stats.h"
#include "transport_uart.h"

#define UART_RX_BUF_SIZE 1024u

typedef struct {
    transport_t    iface;
    unsigned long  base;
    unsigned long  prcm;
    ringbuf_t      rx;
    uint8_t        rx_storage[UART_RX_BUF_SIZE];
    unsigned int   stats_idx;
} uart_port_t;

static uart_port_t s_ports[2];

static void uart_isr(uart_port_t *p);
static void uart_a0_isr(void) { uart_isr(&s_ports[0]); }
static void uart_a1_isr(void) { uart_isr(&s_ports[1]); }

static const struct {
    unsigned long base;
    unsigned long prcm;
    unsigned long int_num;
    void (*handler)(void);
} s_hw[2] = {
    { UARTA0_BASE, PRCM_UARTA0, INT_UARTA0, uart_a0_isr },
    { UARTA1_BASE, PRCM_UARTA1, INT_UARTA1, uart_a1_isr },
};

static void uart_isr(uart_port_t *p)
{
    port_stats_t *st = &g_port_stats[p->stats_idx];
    unsigned long flags = UARTIntStatus(p->base, true);
    UARTIntClear(p->base, flags);

    while (UARTCharsAvail(p->base)) {
        uint8_t c = (uint8_t)UARTCharGetNonBlocking(p->base);
        if (ringbuf_put(&p->rx, c))
            st->rx_bytes++;
        else
            st->rx_overflow++;
    }

    unsigned long err = UARTRxErrorGet(p->base);
    if (err != 0) {
        if (err & UART_RXERROR_OVERRUN)  st->rx_overrun++;
        if (err & UART_RXERROR_FRAMING)  st->rx_framing++;
        if (err & UART_RXERROR_PARITY)   st->rx_parity++;
        if (err & UART_RXERROR_BREAK)    st->rx_break++;
        UARTRxErrorClear(p->base);
    }
}

static size_t port_read(void *ctx, uint8_t *buf, size_t max)
{
    uart_port_t *p = (uart_port_t *)ctx;
    uint32_t n = ringbuf_peek(&p->rx, buf, (uint32_t)max);
    ringbuf_skip(&p->rx, n);
    return n;
}

static size_t port_write(void *ctx, const uint8_t *buf, size_t len)
{
    uart_port_t *p = (uart_port_t *)ctx;
    size_t n = 0;
    while (n < len && UARTCharPutNonBlocking(p->base, buf[n]))
        n++;
    g_port_stats[p->stats_idx].tx_bytes += (uint32_t)n;
    return n;
}

static size_t port_available(void *ctx)
{
    uart_port_t *p = (uart_port_t *)ctx;
    return (size_t)ringbuf_count(&p->rx);
}

static int port_configure(void *ctx, const uart_cfg_t *cfg)
{
    uart_port_t *p = (uart_port_t *)ctx;
    unsigned long wlen;
    unsigned long par;
    unsigned long stop;

    switch (cfg->data_bits) {
    case 5: wlen = UART_CONFIG_WLEN_5; break;
    case 6: wlen = UART_CONFIG_WLEN_6; break;
    case 7: wlen = UART_CONFIG_WLEN_7; break;
    case 8: wlen = UART_CONFIG_WLEN_8; break;
    default: return -1;
    }

    switch (cfg->parity) {
    case UART_PARITY_NONE: par = UART_CONFIG_PAR_NONE; break;
    case UART_PARITY_EVEN: par = UART_CONFIG_PAR_EVEN; break;
    case UART_PARITY_ODD:  par = UART_CONFIG_PAR_ODD;  break;
    default: return -1;
    }

    switch (cfg->stop_bits) {
    case 1: stop = UART_CONFIG_STOP_ONE; break;
    case 2: stop = UART_CONFIG_STOP_TWO; break;
    default: return -1;
    }

    if (cfg->baud == 0)
        return -1;

    MAP_UARTConfigSetExpClk(p->base, MAP_PRCMPeripheralClockGet(p->prcm),
                            cfg->baud, wlen | par | stop);
    return 0;
}

transport_t *transport_uart_open(transport_uart_id_t id, const uart_cfg_t *cfg)
{
    uart_port_t *p = &s_ports[id];

    p->base = s_hw[id].base;
    p->prcm = s_hw[id].prcm;
    p->stats_idx = (unsigned int)id;
    ringbuf_init(&p->rx, p->rx_storage, UART_RX_BUF_SIZE);

    p->iface.read = port_read;
    p->iface.write = port_write;
    p->iface.available = port_available;
    p->iface.configure = port_configure;
    p->iface.ctx = p;

    if (port_configure(p, cfg) != 0)
        return NULL;

    UARTFIFOEnable(p->base);
    UARTFIFOLevelSet(p->base, UART_FIFO_TX1_8, UART_FIFO_RX1_8);
    UARTIntRegister(p->base, s_hw[id].handler);
    UARTIntClear(p->base, UART_INT_RX | UART_INT_RT | UART_INT_OE);
    UARTIntEnable(p->base, UART_INT_RX | UART_INT_RT | UART_INT_OE);
    MAP_IntEnable(s_hw[id].int_num);

    return &p->iface;
}
