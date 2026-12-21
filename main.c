#include <stdint.h>
#include <stddef.h>
#include "hw_types.h"
#include "hw_ints.h"
#include "hw_memmap.h"
#include "interrupt.h"
#include "prcm.h"
#include "rom.h"
#include "rom_map.h"
#include "uart.h"
#include "gpio.h"
#include "hw_uart.h"
#include "hw_ocp_shared.h"
#include "pin.h"
#include "pinmux.h"
#include "board.h"
#include "config.h"
#include "config_store.h"
#include "command.h"
#include "transport.h"
#include "transport_uart.h"
#include "bridge.h"
#include "stats.h"

extern void (* const g_pfnVectors[])(void);

static void BoardInit(void)
{
    MAP_IntVTableBaseSet((unsigned long)&g_pfnVectors[0]);
    MAP_IntMasterEnable();
    MAP_IntEnable(FAULT_SYSTICK);
    PRCMCC3200MCUInit();
}

static void WriteAll(transport_t *t, const uint8_t *buf, size_t len)
{
    size_t off = 0;
    while (off < len)
        off += t->write(t->ctx, buf + off, len - off);
}

#if defined(BRIDGE_DIAG) || defined(PIN_DIAG)
#define DIAG_PAD_BASE (OCP_SHARED_BASE + OCP_SHARED_O_GPIO_PAD_CONFIG_0)
#define DIAG_PAD_07   16u           /* pad index for PIN_07 (pin.c g_ulPinToPadMap) */
#define DIAG_PAD_08   17u           /* pad index for PIN_08 */

static void DiagHex(transport_t *t, const char *tag, uint32_t v)
{
    char s[24];
    size_t n = 0;
    while (*tag)
        s[n++] = *tag++;
    for (int i = 28; i >= 0; i -= 4)
        s[n++] = "0123456789ABCDEF"[(v >> i) & 0xF];
    s[n++] = ' ';
    WriteAll(t, (const uint8_t *)s, n);
}

#ifdef BRIDGE_DIAG
/*
 * Diagnostic build: once a second send a test pattern on UARTA1, then print
 * UARTA1 counters, pad configuration and UART settings. Does not bridge.
 */
static void DiagReport(transport_t *host, transport_t *target)
{
    static const uint8_t pattern[] = { 'U', '\r', '\n' };
    static uint32_t last_rx = 0xFFFFFFFFu;   /* none received yet */
    uint8_t b;
    unsigned long clk = MAP_PRCMPeripheralClockGet(PRCM_UARTA1);
    unsigned long baud = 0, cfg = 0, str, type;

    /* Drain RX so the last byte seen is current. */
    while (target->read(target->ctx, &b, 1) == 1)
        last_rx = b;

    /* tx counter counts only what the FIFO accepted. */
    WriteAll(target, pattern, sizeof(pattern));

    const port_stats_t *s = &g_port_stats[1];
    DiagHex(host, "tx=", s->tx_bytes);
    DiagHex(host, "rx=", s->rx_bytes);
    DiagHex(host, "fe=", s->rx_framing);
    DiagHex(host, "oe=", s->rx_overrun);
    DiagHex(host, "br=", s->rx_break);
    DiagHex(host, "pe=", s->rx_parity);
    DiagHex(host, "ov=", s->rx_overflow);
    DiagHex(host, "last=", last_rx);          /* FFFFFFFF = nothing received */
    WriteAll(host, (const uint8_t *)"\r\n", 2);

    DiagHex(host, "m07=", MAP_PinModeGet(PIN_07));
    DiagHex(host, "m08=", MAP_PinModeGet(PIN_08));
    PinConfigGet(PIN_07, &str, &type);
    DiagHex(host, "s07=", str);
    DiagHex(host, "t07=", type);
    PinConfigGet(PIN_08, &str, &type);
    DiagHex(host, "s08=", str);
    DiagHex(host, "t08=", type);
    DiagHex(host, "pad07=", HWREG(DIAG_PAD_BASE + 4u * DIAG_PAD_07));
    DiagHex(host, "pad08=", HWREG(DIAG_PAD_BASE + 4u * DIAG_PAD_08));
    WriteAll(host, (const uint8_t *)"\r\n", 2);

    UARTConfigGetExpClk(UARTA1_BASE, clk, &baud, &cfg);
    DiagHex(host, "clk=", clk);
    DiagHex(host, "baud=", baud);
    DiagHex(host, "cfg=", cfg);
    DiagHex(host, "ctl=", HWREG(UARTA1_BASE + UART_O_CTL));
    DiagHex(host, "fr=", HWREG(UARTA1_BASE + UART_O_FR));
    WriteAll(host, (const uint8_t *)"\r\n", 2);
}
#endif /* BRIDGE_DIAG */

#ifdef PIN_DIAG
/*
 * Board routing test, UART1 not used. Drives one of PIN_07/PIN_08 (GPIO16/GPIO17,
 * GPIOA2 bits 0/1) as a GPIO output and reads the other as an input with
 * pull-down, toggling every 500 ms. Direction swaps every 8 toggles.
 */
#define DIAG_BIT_07 0x01u
#define DIAG_BIT_08 0x02u

static void PinDiagSetup(transport_t *host, int fwd)
{
    unsigned long out_pin = fwd ? PIN_07 : PIN_08;
    unsigned long in_pin  = fwd ? PIN_08 : PIN_07;
    uint8_t out_bit = fwd ? DIAG_BIT_07 : DIAG_BIT_08;
    uint8_t in_bit  = fwd ? DIAG_BIT_08 : DIAG_BIT_07;

    /* Make the old output an input before driving the new one. */
    MAP_GPIODirModeSet(GPIOA2_BASE, in_bit, GPIO_DIR_MODE_IN);
    MAP_PinTypeGPIO(in_pin, PIN_MODE_0, false);
    MAP_PinConfigSet(in_pin, PIN_STRENGTH_2MA, PIN_TYPE_STD_PD);
    MAP_PinTypeGPIO(out_pin, PIN_MODE_0, false);
    MAP_GPIODirModeSet(GPIOA2_BASE, out_bit, GPIO_DIR_MODE_OUT);

    static const char *const hdr[] = { "\r\n08>07 ", "\r\n07>08 " };
    WriteAll(host, (const uint8_t *)hdr[fwd], 8);
    DiagHex(host, "pad07=", HWREG(DIAG_PAD_BASE + 4u * DIAG_PAD_07));
    DiagHex(host, "pad08=", HWREG(DIAG_PAD_BASE + 4u * DIAG_PAD_08));
    DiagHex(host, "iso=", HWREG(0x4402E144));
    WriteAll(host, (const uint8_t *)"\r\n", 2);
}

static void PinDiagRun(transport_t *host)
{
    uint32_t last = 0;
    uint32_t n = 0;
    int fwd = 1;
    int level = 0;

    MAP_PRCMPeripheralClkEnable(PRCM_GPIOA2, PRCM_RUN_MODE_CLK);
    PinDiagSetup(host, fwd);

    while (1)
    {
        if (board_millis() - last < 500)
            continue;
        last += 500;
        board_led_toggle();

        if (n && (n % 8) == 0)
        {
            fwd = !fwd;
            PinDiagSetup(host, fwd);
        }
        n++;

        uint8_t out_bit = fwd ? DIAG_BIT_07 : DIAG_BIT_08;
        uint8_t in_bit  = fwd ? DIAG_BIT_08 : DIAG_BIT_07;
        level = !level;
        MAP_GPIOPinWrite(GPIOA2_BASE, out_bit, level ? out_bit : 0);
        /* Let the line settle through the jumper before sampling. */
        for (volatile int i = 0; i < 1000; i++)
            ;
        int in = MAP_GPIOPinRead(GPIOA2_BASE, in_bit) ? 1 : 0;

        char s[] = "out=0 in=0\r\n";
        s[4] = '0' + level;
        s[9] = '0' + in;
        WriteAll(host, (const uint8_t *)s, sizeof(s) - 1);
    }
}
#endif /* PIN_DIAG */
#endif /* BRIDGE_DIAG || PIN_DIAG */

static const config_store_t g_config_store = {
    config_save,
    config_erase,
    config_exists
};

int main(void)
{
    static const uart_cfg_t host_cfg = CONFIG_HOST_UART;
#ifndef PIN_DIAG
    static uart_cfg_t target_cfg = CONFIG_TARGET_UART;
#endif

    BoardInit();
    PinMuxConfig();
    board_init();

#ifndef PIN_DIAG
    /* Runs before any UART RX interrupt is enabled. Falls back to defaults on failure. */
    (void)config_load(&target_cfg);
#endif

    transport_t *host = transport_uart_open(TRANSPORT_UARTA0, &host_cfg);

    static const char banner[] = "uart bridge " __DATE__ "\r\n";
    WriteAll(host, (const uint8_t *)banner, sizeof(banner) - 1);

#ifdef PIN_DIAG
    PinDiagRun(host);
#else
    transport_t *target = transport_uart_open(TRANSPORT_UARTA1, &target_cfg);
    bridge_init(host, target, &target_cfg);
    bridge_set_store(&g_config_store);
#endif

    uint32_t last = 0;
#ifdef BRIDGE_DIAG
    uint32_t last_diag = 0;
#endif
    while (1)
    {
#ifdef BRIDGE_DIAG
        if (board_millis() - last_diag >= 1000)
        {
            last_diag += 1000;
            DiagReport(host, target);
        }
#else
        bridge_poll(board_millis());
#endif

        if (board_millis() - last >= 500)
        {
            last += 500;
            board_led_toggle();
        }
    }
    return 0;
}
