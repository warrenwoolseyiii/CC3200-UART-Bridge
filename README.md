# CC3200 UART Bridge

Firmware for the TI **CC3200-LAUNCHXL** that turns the board into a USB <-> UART bridge. The LaunchPad's USB COM port is relayed both ways to a target UART whose baud rate and frame format are configurable at run time through an in-band command mode and can be saved to flash.

## Quick start and usage

1. **Flash** a prebuilt or self-built `build/firmware.bin` (see [Developer](#developer)).
2. **Wire the target** as described in [Recommended hookup](#recommended-hookup--connection-guide).
3. **Open the COM port** at 115200 8N1: `make monitor PORT=COMx` or any terminal.
4. On reset the board prints `uart bridge <build date>`.

Data passes through transparently. The PC side is always 115200 8N1; the target baud and format are set separately (default 115200 8N1).

### Command mode

Send `+++` with at least 1 s of idle before and 1 s of idle after. Do not press Enter. The bridge replies `OK` and shows a `> ` prompt.

- Input is line based (CR, LF or CRLF); commands are case-insensitive; backspace works.
- Lines longer than 31 characters give `ERR line too long`.
- While in command mode, no data is forwarded in either direction. Target bytes arriving meanwhile may be dropped (counted as `drop=`).

| Cmd | Syntax | Example | Effect |
|---|---|---|---|
| `B` | `B <300..3000000>` | `B 9600` | Set target baud. Reply `OK` or `ERR usage: B <300..3000000>` |
| `F` | `F <5-8><N\|E\|O><1\|2>` | `F 7E1` | Set target data bits, parity, stop bits. Reply `OK` or `ERR usage: F <5-8><N\|E\|O><1\|2>, e.g. 8N1` |
| `S` | `S` | `S` | Show `cfg <baud> <fmt>`, `host` and `target` counters (`rx tx drop overrun framing parity break`), and `saved yes` / `saved no` |
| `C` | `C` | `C` | Clear counters. Reply `OK` |
| `W` | `W` | `W` | Save current config to flash. Reply `OK` or `ERR save <code>` |
| `R` | `R` | `R` | Restore defaults (115200 8N1) and erase the saved config. Reply `OK` or `ERR erase <code>` |
| `X` | `X` | `X` | Print `exit` and return to bridge mode |
| `?` | `?` | `?` | Print help |

Other replies: `ERR unknown command, ? for help`, `ERR target rejected config`.

### Typical session

Change the target to 9600 7E1, save, and exit:

```text
(wait 1 s) +++ (wait 1 s)
OK
> B 9600
OK
> F 7E1
OK
> S
cfg 9600 7E1
host rx=... tx=... drop=0 overrun=0 framing=0 parity=0 break=0
target rx=... tx=... drop=0 overrun=0 framing=0 parity=0 break=0
saved no
> W
OK
> X
exit
```

`B` and `F` take effect immediately but are **only persistent after `W`**. If the saved config is missing or invalid at boot, the defaults (115200 8N1) apply.

## Recommended hookup / connection guide

| LaunchPad header label | CC3200 pin | UART1 function | Target |
|---|---|---|---|
| SPI_DOUT | PIN_07 | TX | target **RX** |
| SPI_CS | PIN_08 | RX | target **TX** |
| GND | GND | | target **GND** |

```mermaid
flowchart LR
    subgraph LP[CC3200-LAUNCHXL]
        TX[SPI_DOUT / PIN_07 - UART1 TX]
        RX[SPI_CS / PIN_08 - UART1 RX]
        G1[GND]
    end
    subgraph T[Target]
        TRX[RX]
        TTX[TX]
        G2[GND]
    end
    TX --> TRX
    TTX --> RX
    G1 --- G2
```

- **3.3 V logic only.** The pins are not 5 V tolerant; use a level shifter for 5 V targets.
- A common ground is required.
- Do not power the target from the LaunchPad unless the board's current budget allows it.
- There is no hardware flow control.

**Loopback self-test:** jumper SPI_DOUT to SPI_CS. Characters typed in the terminal are echoed back.

**SOP2 jumper:** fitted to flash; removed to run the firmware (then reset).

## Developer

### Prerequisites

- `arm-none-eabi-gcc` on PATH, and `make`
- CC3200 SDK 1.5.0, default `C:/ti/CC3200SDK_1.5.0/cc3200-sdk`; override with `make CC3200_SDK_ROOT=<path>`
- Python venv with `cc3200tool` and `pyserial`:
  `pip install git+https://github.com/ALLTERCO/cc3200tool.git pyserial`
- Host tests: `gcc`, `cc` or `clang` on PATH, otherwise MSVC (found via `vswhere` by `test\run_tests.bat`)

### Building

| Command | Action |
|---|---|
| `make` | Build `build/firmware.bin` |
| `make clean` | Remove `build/` |

### Flashing

1. Fit the SOP2 jumper.
2. Run `make flash PORT=COMx` (`PORT` defaults to `COM3`). It writes `/sys/mcuimg.bin`.
3. Reset the board when `cc3200tool` prompts.
4. Remove SOP2 and reset to run.

### Monitoring

`make monitor PORT=COMx` opens pyserial miniterm at 115200.

### Tests

`make test` builds and runs the host unit tests.

### Debugging

Diagnostic builds are selected with `EXTRA_CFLAGS`. Changing the flags rebuilds everything automatically. Use plain `make` for normal firmware.

**`make EXTRA_CFLAGS=-DBRIDGE_DIAG`** does not bridge. Each second it sends `U\r\n` on UARTA1 and prints three lines to the COM port, values in 8-digit hex:

| Line | Fields | Meaning |
|---|---|---|
| Counters | `tx rx fe oe br pe ov last` | UARTA1 sent/received bytes, framing/overrun/break/parity errors, ring overflow, last byte received. `last=FFFFFFFF` means nothing has been received. |
| Pins | `m07 m08 s07 t07 s08 t08 pad07 pad08` | Pin mode, strength, type and pad register for PIN_07/08. `m07=` and `m08=` should be `00000005` (UART1). |
| UART | `clk baud cfg ctl fr` | UARTA1 clock, baud, config, control and flag registers. |

With a jumper from SPI_DOUT to SPI_CS, `rx` should track `tx` and `last=0000000A`. With nothing attached `rx` stays 0.

**`make EXTRA_CFLAGS=-DPIN_DIAG`** is a board routing test; UART1 is unused and the saved config is not loaded. It drives PIN_07 or PIN_08 as a GPIO output (toggling every 500 ms) and reads the other as a pulled-down input. The direction swaps every 8 toggles. Each swap prints a header (`07>08` or `08>07`) with `pad07 pad08 iso` registers, and each toggle prints `out=<n> in=<n>`. With SPI_DOUT jumpered to SPI_CS, `in` follows `out`; if `in` stays 0, the signal is not reaching the pin.

**Counters in normal builds:** in command mode, `S` shows per-port `drop` (receive buffer overflow), `overrun`, `framing`, `parity` and `break` counts. Use `C` to clear them before a test.

### Troubleshooting

- **No echo:** check the SPI_DOUT/SPI_CS jumper or the target wiring (TX/RX crossed), that SOP2 is removed, then reset.
- **Garbage:** floating RX (no target or no common GND), or a baud/format mismatch. Use `+++`, then `S`, `B`, `F`.
- **COM port busy:** close the serial monitor before flashing; only one program can hold the port.
- **Flash connect timeout:** make sure SOP2 is fitted and reset the board when prompted. The first `timed out while waiting for ack` message is normal.

## Design

Architecture, pin selection, escape detection, config storage and build details are documented in [docs/DESIGN.md](docs/DESIGN.md).
