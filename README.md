# CC3200 UART Bridge

Firmware for the TI **CC3200-LAUNCHXL**. The LaunchPad's USB COM port (UARTA0, fixed 115200 8N1) is relayed both ways to a target UART (UARTA1). The target baud rate and frame format are configurable at run time through an in-band command mode and can be saved to flash.

See [docs/DESIGN.md](docs/DESIGN.md) for architecture.

## Wiring

| LaunchPad pin | UART1 function | BoosterPack label | Connect to target |
|---|---|---|---|
| PIN_07 | TX | SPI_DOUT | target **RX** |
| PIN_08 | RX (internal pull-up) | SPI_CS | target **TX** |

- Common GND between the LaunchPad and the target.
- 3.3 V logic only. The pins are **not** 5 V tolerant.
- PIN_58/59 are ADC-routed on this board and not usable for UART1.

## Prerequisites

- `arm-none-eabi-gcc` on PATH, and `make`
- CC3200 SDK 1.5.0 (default `C:/ti/CC3200SDK_1.5.0/cc3200-sdk`; override with `make CC3200_SDK_ROOT=<path>`)
- Python with `cc3200tool` and `pyserial`:
  `pip install git+https://github.com/ALLTERCO/cc3200tool.git pyserial`
- Host tests: `gcc` (or `cc`/`clang`) on PATH, otherwise MSVC (found via `vswhere`, run by `test\run_tests.bat`)

## Build, flash, monitor, test

| Command | Action |
|---|---|
| `make` | Build `build/firmware.bin` |
| `make flash PORT=COMx` | Write the image to `/sys/mcuimg.bin` |
| `make monitor PORT=COMx` | Open miniterm at 115200 |
| `make test` | Build and run host unit tests |

`PORT` defaults to `COM3`.

Flashing: fit the SOP2 jumper, reset the board when `cc3200tool` prompts. To run the firmware, remove SOP2 and reset.

## Command mode

Send `+++` from the PC terminal with at least 1 s of idle before and 1 s of idle after (no Enter). The bridge replies `OK` and a `> ` prompt. Input is line based (CR, LF or CRLF); commands are case-insensitive; backspace works. Maximum line length is limited, and over-long lines give `ERR line too long`.

While in command mode, data is not forwarded in either direction. Target bytes arriving meanwhile are not serviced and may be dropped when the receive buffer overflows; drops are counted (`drop=` in `S`).

| Cmd | Syntax | Example | Effect |
|---|---|---|---|
| `B` | `B <300..3000000>` | `B 9600` | Set target baud |
| `F` | `F <5-8><N\|E\|O><1\|2>` | `F 7E1` | Set target data bits, parity, stop bits |
| `S` | `S` | `S` | Show config (`cfg <baud> <fmt>`), host/target counters (rx, tx, drop, overrun, framing, parity, break), `saved yes/no` |
| `C` | `C` | `C` | Clear counters |
| `W` | `W` | `W` | Save current config to flash |
| `R` | `R` | `R` | Restore defaults (115200 8N1) and erase the saved config |
| `X` | `X` | `X` | Exit to bridge mode |
| `?` | `?` | `?` | Print help |

Replies are `OK` or `ERR ...`. Changes by `B`/`F` take effect immediately but are not persistent until `W`.

Settings persist in `/cfg/bridge.cfg`. If the file is missing or invalid at boot, defaults (115200 8N1) apply.

## Diagnostics

Build with extra flags; changing flags rebuilds everything automatically:

- `make EXTRA_CFLAGS=-DBRIDGE_DIAG`: does not bridge. Each second it sends `U\r\n` on UARTA1 and prints to the COM port, in hex: UARTA1 counters (`tx rx fe oe br pe ov last`; `last=FFFFFFFF` means nothing received), pin mode/strength/type and pad registers for PIN_07/08 (`m07 m08 s07 t07 s08 t08 pad07 pad08`), and UARTA1 settings (`clk baud cfg ctl fr`).
- `make EXTRA_CFLAGS=-DPIN_DIAG`: board routing test, UART1 unused. Drives PIN_07 or PIN_08 as a GPIO output (toggling every 500 ms) and reads the other as input; direction swaps every 8 toggles. Prints `out=<n> in=<n>` lines plus pad registers. Jumper PIN_07 to PIN_08 to check routing.

Remove the flag (plain `make`) for normal firmware.

## Troubleshooting

- **No echo:** check the PIN_07/PIN_08 jumper or target wiring (TX/RX crossed correctly) and that the SOP2 jumper is removed, then reset.
- **Garbage:** floating RX (no target connected or no common GND) or baud/format mismatch with the target; use `+++`, then `S`, `B`, `F`.
- **COM port busy:** close the serial monitor before flashing.

## Layout

- `main.c`, `pinmux.c`, `board.c`: startup, pin mux, LED and timing
- `transport_uart.c`, `ringbuf.c`, `stats.c`: UART transport, ring buffers, counters
- `bridge.c`, `escape.c`, `command.c`: relay loop, `+++` detection, command parser
- `config_codec.c`, `config_store.c`: config encoding and flash file storage
- `test/`: host unit tests
- `docs/DESIGN.md`: architecture
