# CC3200-LAUNCHXL Serial Bridge: Design

Status: design only. No code exists yet. CCS is still being installed, so nothing here has been built or tested on hardware.

> **Verify first:** The pin and jumper details below are from memory of the CC3200 datasheet (SWAS032) and the LaunchPad user guide/schematic (SWRU372). Before wiring anything, check every one of them against the schematic for your board revision. Use TI PinMux Tool to generate `pinmux.c`.

## 0. Goals

| Phase | Function |
|---|---|
| 1 | USB (FTDI, UARTA0) <-> UARTA1 (header pins) byte relay, configurable baud/format |
| 2 (design only) | Wi-Fi TCP socket <-> UARTA1, reusing the same relay core |

Stack: CC3200 SDK 1.x (driverlib + simplelink), no-RTOS, TI Code Composer Studio.

```mermaid
flowchart LR
    PC[PC COM port] -- USB --> FTDI[FTDI on LaunchPad]
    FTDI -- UARTA0 PIN_55 PIN_57 --> CC[CC3200 relay core]
    CC -- UARTA1 PIN_07 PIN_08 --> TGT[Target device 3.3V]
    WIFI[Phase 2 TCP client] -. SimpleLink socket .-> CC
```

## 1. Hardware

### 1.1 UARTA0 (PC side)
Fixed by the board: **PIN_55 = UART0_TX**, **PIN_57 = UART0_RX**, mode 3. These go to the FTDI chip and show up as the LaunchPad's "CC3200 UART" COM port. The same port is used for flashing, so the bridge only owns it after boot.

### 1.2 UARTA1 (target side): candidate pins

| Option | TX | RX | Mux mode | Conflicts on LaunchPad |
|---|---|---|---|---|
| A | PIN_01 (GPIO10) | PIN_02 (GPIO11) | 7 | **Shared with the I2C bus** (onboard TMP006/BMA222 sensors and their pull-ups) **and with LEDs D6 (yellow) and D5 (green)**. The sensor and LED loading can corrupt the UART lines. |
| **B (chosen)** | **PIN_07 (GPIO16)** | **PIN_08 (GPIO17)** | 5 (to be confirmed against the datasheet) | These reach the BoosterPack header as SPI_DOUT (PIN_07) and SPI_CS (PIN_08). No onboard LEDs or sensors use them. |

**Decision: Option B (PIN_07 TX, PIN_08 RX, mode 5).**

Caveats for Option B (check against the schematic):
- The mux mode 5 assignment is from memory and has not been confirmed against the datasheet. Verify the UART1_TX/UART1_RX mode for PIN_07/PIN_08 before relying on it.
- Some board revisions route these pins through series parts or solder jumpers. Find the header position for PIN_07 and PIN_08 and confirm continuity with a meter.
- If Option B does not work on your board, fall back to Option A. With Option A, remove the LED jumpers and do not use the I2C sensors. Only `pinmux.c` changes.

### 1.3 Wiring

| LaunchPad | Target |
|---|---|
| PIN_07 (UART1_TX, header SPI_DOUT) | Target RX |
| PIN_08 (UART1_RX, header SPI_CS) | Target TX |
| GND | GND (required) |

- **The CC3200 uses 3.3V logic and its pins are NOT 5V tolerant.** For a 5V target, put a level shifter or a divider on the target TX -> PIN_08 line.
- Do not power the target from the LaunchPad unless its current draw is known to be small.
- No hardware flow control in Phase 1 (RTS/CTS not routed).

### 1.4 SOP jumpers and flashing
- **Flashing:** fit the **SOP2 jumper (J15)**, press reset, then flash with CCS UniFlash (serial-flash `/sys/mcuimg.bin`) over the FTDI COM port.
- **Running from flash:** remove SOP2 and press reset.
- **Debugging with CCS/JTAG:** SOP2 removed; use the default 4-wire JTAG jumpers.
- While UniFlash has the COM port open, the bridge terminal must be closed, and the reverse.

## 2. Firmware architecture

### 2.1 Data path
```mermaid
flowchart LR
    U0RX[UART0 RX ISR] --> RB0[ring rx0]
    U1RX[UART1 RX ISR] --> RB1[ring rx1]
    RB0 --> PUMP[main loop pump]
    RB1 --> PUMP
    PUMP --> ESC[escape parser on PC stream]
    ESC --> T1[transport target write]
    PUMP --> T0[transport host write]
```

- **RX:** each UART has its RX FIFO enabled with a low trigger level (e.g. 1/8) plus the receive-timeout interrupt. The ISR drains the hardware FIFO into that UART's ring buffer, increments a counter, and returns. The ISR never transmits.
- **Ring buffer:** single-producer (ISR) / single-consumer (main loop), power-of-two size (default 1024 bytes per direction), `volatile` head/tail indexes, and no locks. The structure is valid because only one side writes each index.
- **Main-loop pump:** a non-blocking loop that runs forever:
  1. Pop bytes from `rx0`, feed them through the escape parser, and write the surviving bytes to the target transport.
  2. Pop bytes from `rx1` and write them to the host transport.
  3. Service config/LED/stats tasks.
- **TX:** the pump writes only while `UARTSpaceAvail()` (TX FIFO not full) is true. It never calls the blocking `UARTCharPut`. If the TX FIFO is full, the remaining bytes stay in the source ring, which applies natural backpressure.

### 2.2 Overflow policy
- **Ring full in the ISR:** drop the **newest** byte, increment `overflow_count[dir]`, and keep draining the FIFO so the hardware overrun flag does not stay set.
- **Hardware overrun error (OE):** read and clear it in the ISR, then increment `hw_overrun[dir]`.
- **Error flags (framing, parity, break):** count them. Data still passes through.
- **Visibility:** the escape command `S` prints the counters. An optional LED blinks on overflow.
- **Throughput:** the bridge has no flow control, so if the two sides run at mismatched bauds, the slower direction eventually overflows. This is documented behaviour, not a bug.

## 3. Configuration

### 3.1 Options considered
| Option | Pros | Cons |
|---|---|---|
| Compile-time only | Trivial | Rebuild and reflash for every change |
| Physical buttons/jumpers | No PC tool needed | Few combinations, no feedback |
| **Compile-time default + runtime escape command, optional save to SFLASH** | Change settings from the same terminal, no reflash, survives reset | Needs an escape parser |
| Separate config UART/CLI mode | Clean separation | Requires a second COM port that the board does not have |

### 3.2 Chosen approach
1. **Compile-time defaults** in `config.h`: target UART 115200 8N1. The host UART is fixed at 115200 because the FTDI virtual port ignores the PC's baud setting and the CC3200 side is what matters.
2. **Runtime escape sequence on the PC port** (Hayes style, guard time):
   - Detected when there is ≥1 s of idle, then `+++`, then ≥1 s of idle. After that the bridge enters **command mode**. Any other timing passes `+++` through, so binary traffic is safe.
   - Commands are line-based ASCII:
     - `B <baud>`
     - `F 8N1|7E1|...`
     - `S` (stats)
     - `W` (save)
     - `R` (restore defaults)
     - `X` (exit to bridge)
   - In command mode, `rx1` keeps buffering, and data from it is discarded once the ring is full.
3. **Optional persistence:** `W` writes a small versioned, CRC-checked struct to the SimpleLink serial flash file `/cfg/bridge.cfg` (`sl_FsOpen/Write/Close`). At boot, the firmware loads the file if it is valid and otherwise uses the defaults. This requires `sl_Start()`, which Phase 2 needs anyway.

**Why this approach:** it needs no extra hardware and no reflash, and it uses the only PC interface the board has. The guard-time rule keeps arbitrary binary data transparent. Persistence is optional and isolated, so Phase 1 can ship without it.

## 4. Project layout

```
cc3200-serial-bridge/          (CCS project root)
  .project, .cproject, .ccsproject
  cc3200v1p32.cmd              linker script (copied from an SDK example)
  startup_ccs.c                vector table (SDK)
  main.c                       board init, transport wiring, pump loop
  pinmux.c / pinmux.h          generated by TI PinMux Tool (UART0 55/57, UART1 07/08)
  ringbuf.c / ringbuf.h        SPSC byte ring
  transport.h                  transport interface (below)
  transport_uart.c / .h        UART transport over driverlib + ISR + ring
  bridge.c / bridge.h          relay core: pump(host, target) + escape hook
  escape.c / escape.h          +++ guard-time detector and command parser
  config.c / config.h          defaults, apply, load/save SFLASH
  stats.c / stats.h            counters
  board.c / board.h            clock, systick ms timer, LEDs
  (Phase 2) transport_tcp.c / wifi.c
docs/DESIGN.md
README.md
```

### 4.1 Transport abstraction
```c
typedef struct transport {
    const char *name;
    int  (*open)(struct transport *t, const bridge_cfg_t *cfg);
    void (*close)(struct transport *t);
    int  (*apply_cfg)(struct transport *t, const bridge_cfg_t *cfg); /* baud/format; no-op for TCP */
    size_t (*read)(struct transport *t, uint8_t *buf, size_t max);  /* non-blocking */
    size_t (*write)(struct transport *t, const uint8_t *buf, size_t len); /* non-blocking, returns accepted */
    int  (*poll)(struct transport *t);   /* housekeeping, e.g. accept() for TCP */
    void *ctx;
} transport_t;
```
`bridge_pump(host, target)` only calls `read` and `write`. If the target transport did not accept every byte, the pump keeps the rest pending and tries again on the next pass.

- **Phase 1:** host = `uart0`, target = `uart1`.
- **Phase 2:** host = `tcp`, target = `uart1`, or the UART host and TCP host are selectable or mirrored.

## 5. Phase 2 outline (Wi-Fi TCP bridge, not implemented)

- **SimpleLink init:**
  - `sl_Start()`, then choose a role:
    - **Station:** connect to the AP from the stored profile (`sl_WlanProfileAdd`) and get an address by DHCP.
    - **AP:** SSID `CC3200-BRIDGE-xxxx` with WPA2, using the device's DHCP server at 192.168.1.1.
  - Store the role and credentials in the config file. They are set with new escape commands, `M STA|AP` and `N <ssid> <key>`.
- **No-RTOS:** call `_SlNonOsMainLoopTask()` from the pump loop on every pass.
- **TCP server:** port **2323** (configurable). The socket is non-blocking (`SL_SO_NONBLOCKING`); `accept` and `recv` are polled from `transport_tcp.poll/read`.
- **Single-client policy:**
  - Only one connection is active at a time.
  - A new connection while one is active is **rejected**: the new socket is accepted, then closed immediately. This is preferred to preempting the existing session.
  - On disconnect, the bridge returns to listening.
  - Optional idle timeout.
- **Telnet:** raw TCP only; no telnet IAC negotiation. Remote escape `+++` uses the same parser.
- **Coexistence:** UART0 stays available as a debug/config console while TCP is the host.

## 6. Phase 1 implementation tasks (ordered, each verifiable once CCS is installed)

1. **Skeleton project:** import an SDK `uart_demo` (or `blinky`) into CCS and rename it `cc3200-serial-bridge`. *Verify:* it builds, flashes with SOP2 fitted, and runs after reset with SOP2 removed.
2. **Pinmux:** generate `pinmux.c` for UART0 (55/57) and UART1 (07/08, mode 5). *Verify:* toggle PIN_07 as GPIO first and probe the header with a meter or scope to confirm its position.
3. **Board timer:** add a SysTick 1 ms tick in `board.c`, plus an LED heartbeat. *Verify:* the LED blinks at 1 Hz.
4. **ringbuf module** with host-independent unit tests (push, pop, full, empty, wrap). *Verify:* the tests pass (or run them on target and print over UART0).
5. **transport_uart, polled TX:** `open`/`apply_cfg`/`write` for both UARTs. *Verify:* a banner on the PC terminal; the target side, with a loopback jumper from PIN_07 to PIN_08, reads its own data back.
6. **RX interrupts:** FIFO, RX and timeout ISR into the ring, plus error counters. *Verify:* paste a large block into the terminal and confirm it echoes back intact through the loopback.
7. **bridge_pump:** relay in both directions through the transport interface. *Verify:* PC terminal <-> USB-serial adapter on PIN_07/08 at 115200; send a file both ways and compare checksums.
8. **Overflow handling:** drop-newest policy plus counters. *Verify:* set mismatched bauds (e.g. host 921600, target 9600) and confirm the counters increase and the board does not hang.
9. **escape parser:** `+++` guard-time detection, `B`/`F`/`S`/`X` commands, live `apply_cfg`. *Verify:* change to 9600 7E1 at runtime and confirm the adapter at the new settings receives correctly; binary data containing `+++` without the guard times passes through.
10. **Config persistence:** `sl_Start`, plus `W`/`R` and load at boot with CRC/version. *Verify:* save, power-cycle, confirm the settings survive; corrupt the file and confirm the defaults are used.
11. **Docs:** update README with wiring, flashing and command reference. *Verify:* follow the README from a clean setup.
