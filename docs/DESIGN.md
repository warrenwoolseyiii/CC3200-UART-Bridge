# CC3200-LAUNCHXL UART Bridge: Design

This document describes the firmware as implemented. For usage, see [README.md](../README.md).

## 1. Overview

The firmware relays bytes both ways between the LaunchPad's USB COM port and a target UART:

- **Host side:** UARTA0 connects to the on-board FTDI. It is fixed at 115200 8N1.
- **Target side:** UARTA1 is on the BoosterPack header. Its baud rate and frame format are configurable at run time.

A Hayes-style `+++` escape on the host stream switches the bridge into a line-based command mode. Command mode can reconfigure UARTA1 and save the settings to serial flash.

Platform:
- CC3200 SDK 1.5.0: driverlib, plus SimpleLink NONOS (used only for the file system)
- No RTOS: a single main loop plus UART and SysTick interrupts

```mermaid
flowchart LR
    PC[PC terminal] -- USB --> FTDI[FTDI on LaunchPad]
    FTDI -- PIN_55 TX / PIN_57 RX --> U0[UARTA0 115200 8N1]
    U0 --> ESC[escape detector]
    ESC -- data --> BR[bridge stages]
    ESC -- +++ with guard --> CMD[command parser]
    CMD -- B F R --> U1
    CMD -- W R S --> FS[SFLASH /cfg/bridge.cfg]
    CMD -- replies --> U0
    BR --> U1[UARTA1 configurable]
    U1 -- PIN_07 TX / PIN_08 RX --> TGT[Target 3.3 V]
    U1 --> BR
    BR --> U0
```

## 2. Hardware

### 2.1 Pin-out (as configured in `pinmux.c`)

| CC3200 pin | Mode | Function | Header label | Notes |
|---|---|---|---|---|
| PIN_55 | 3 | UARTA0 TX | (FTDI, on board) | Host COM port; also used for flashing |
| PIN_57 | 3 | UARTA0 RX | (FTDI, on board) | Host COM port |
| PIN_07 | 5 | UARTA1 TX | SPI_DOUT | Verified by board readback (`m07=5`) and a loopback test |
| PIN_08 | 5 | UARTA1 RX | SPI_CS | Verified by board readback (`m08=5`). Internal pull-up (`PIN_TYPE_STD_PU`, 2 mA) |
| PIN_64 | 0 | GPIO9 (GPIOA1 bit 1) | LED D7 (red) | Heartbeat: toggles every 500 ms, so it blinks at 1 Hz |

**The RX pull-up is required.** With the PIN_08 line floating (no target connected), the bridge received a stream of garbage bytes and break/framing errors.

**Baud accuracy:** UARTA1 is clocked at 80 MHz, and the fractional divider gives a register readback of **115190** for a 115200 request (about −0.01 %).

**Rejected pin options:**

| Pins | Reason |
|---|---|
| PIN_58/59 (ADC_CH1/CH2, header P3) | Tried first. Not usable as UART on this board: a GPIO toggle test showed no signal at the header. |
| PIN_01/02 | Shared with the I2C sensors and LEDs |
| PIN_16/17 | Used by JTAG |

### 2.2 Wiring

| LaunchPad | Target |
|---|---|
| PIN_07 (UART1 TX, SPI_DOUT) | Target RX |
| PIN_08 (UART1 RX, SPI_CS) | Target TX |
| GND | GND (required) |

- 3.3 V logic only. The pins are not 5 V tolerant.
- No hardware flow control.

### 2.3 Flashing jumper

- **To flash:** fit **SOP2**, reset the board, then flash over the FTDI COM port.
- **To run:** remove SOP2 and reset.

The flasher and the terminal cannot have the COM port open at the same time.

## 3. Firmware architecture

### 3.1 Modules

| File | Responsibility |
|---|---|
| `main.c` | Sets up the vector table, interrupts and MCU init (`PRCMCC3200MCUInit`). Order: pinmux, `board_init`, `config_load`. Then it opens both transports, sends the banner `uart bridge <date>`, and runs the main loop, which calls `bridge_poll(board_millis())` and the LED heartbeat. Also contains the diagnostic builds (§6.4). |
| `pinmux.c` | Enables the peripheral clocks and sets pin modes for UARTA0, UARTA1 and the LED GPIO. Applies the PIN_08 pull-up. |
| `board.c` | SysTick at 1 ms (`80000000/1000`), the `board_millis()` counter, and LED set/toggle. |
| `transport.h` | Non-blocking interface: `read`, `write` (returns the number of bytes accepted), `available`, `configure(uart_cfg_t)`, and `ctx`. |
| `transport_uart.c` | UART implementation of the transport, the RX ISR, and per-port RX rings. Ports are `TRANSPORT_UARTA0` and `TRANSPORT_UARTA1`. |
| `ringbuf.c` | Single-producer/single-consumer byte ring. Size is a power of two, using a mask and free-running head/tail. |
| `bridge.c` | Relay core: escape hook, command-mode switch, and the staging buffers. |
| `escape.c` | `+++` guard-time state machine. |
| `command.c` | Command-line editor and executor. |
| `config.h` | `uart_cfg_t`, baud limits, and host/target defaults. |
| `config_codec.c` | Serialized config record and CRC-32. Pure C, tested on the host. |
| `config_store.c` | SimpleLink file storage: load, save, erase, exists. |
| `simplelink_handlers.c` | Empty SimpleLink event handlers, needed only so the driver links. Wi-Fi is not used. |
| `stats.c` | Per-port counters `g_port_stats[2]`: index 0 is the host, index 1 is the target. |

### 3.2 Receive path

- Each UART has its FIFO enabled with RX/TX trigger levels of 1/8. It uses the `RX`, `RT` (receive timeout) and `OE` interrupts.
- The ISR drains the hardware FIFO into that port's ring:
  - **1024 bytes per UART** (`UART_RX_BUF_SIZE`).
  - If the ring is full, the byte is dropped and `rx_overflow` is incremented (shown as `drop=` in `S`).
  - Otherwise `rx_bytes` is incremented.
- The ISR then reads and clears the error flags, incrementing `rx_overrun`, `rx_framing`, `rx_parity` and `rx_break` as appropriate. Data bytes are passed through regardless of these errors.
- The ISR never transmits. There is no TX ring.

### 3.3 Non-blocking bridge (`bridge_poll`)

Each direction has a 64-byte staging buffer (`STAGE_SIZE`) with `head`/`len`.

**Host → target:**
1. `escape_poll` runs first. It releases held `+` bytes after silence and can detect a completed guard.
2. Host bytes are then read one at a time and passed through `escape_feed`. This continues while the stage can reserve `ESCAPE_MAX_OUT` (4) bytes. If needed, the stage compacts with `memmove`.
3. The stage is flushed to the target with a non-blocking `write` (`UARTCharPutNonBlocking`).

**Target → host:** when the stage is empty, up to 64 bytes are read from the target ring and then flushed to the host.

**Backpressure:** if a TX FIFO is full, the unwritten bytes stay in the stage. The stage then stops reading from the source ring, so the source ring fills. Once the ring is full, the ISR drops new bytes and counts them. There is no flow control, so a sustained rate mismatch shows up as `drop=` counts rather than a hang.

**Command mode:** host bytes go only to `command_feed`. No data is forwarded in either direction, and the target ring is not serviced, so target bytes may overflow and are counted as drops.

### 3.4 Timing

`board_millis()` is a 32-bit millisecond counter incremented by SysTick. All intervals use unsigned subtraction (`now - last`), so wraparound is safe. The escape guard and the LED heartbeat both use it.

## 4. Escape detection and command mode

### 4.1 Guard-time algorithm (`escape.c`)

Constants:
- `GUARD_MS = 1000`
- `ESC_CHAR = '+'`
- `ESC_COUNT = 3`

"Silent" means at least 1000 ms since the last host byte. It is also true when no byte has been seen yet (after `escape_init`).

| State | Input | Action |
|---|---|---|
| IDLE | `+` while silent | Hold it; go to PLUS with count 1 |
| IDLE | any other byte, or `+` not silent | Forward |
| PLUS | `+` within 1 s | count++; at 3, go to GUARD |
| PLUS | `+` after ≥1 s | Release held `+`s as data, then start again with count 1 |
| PLUS | other byte | Release held `+`s, forward the byte, go to IDLE |
| GUARD | byte within 1 s | Release `+++`, forward the byte, go to IDLE |
| GUARD | byte after ≥1 s | Raise `ESC_COMMAND`; the byte goes to the command parser |
| any | `escape_poll` after ≥1 s silence | PLUS: release the held `+`s. GUARD: raise `ESC_COMMAND`. |

The leading guard is measured from the previous byte. The `+` characters must each arrive less than 1 s apart. On exit (`X`), `escape_reset` sets the last-byte time to now, so a new leading guard is required. At most 4 bytes are output per call (`ESCAPE_MAX_OUT`). A `+++` without the guard periods passes through unchanged.

### 4.2 Command set (`command.c`)

Line handling:
- Entering command mode prints `\r\nOK\r\n> `.
- A line ends on CR, LF or CRLF; the LF of a CRLF pair is skipped.
- Characters are echoed. Backspace (0x08) and DEL (0x7F) erase.
- Other bytes outside 0x20–0x7E are ignored.
- The line buffer is `CMD_LINE_MAX = 32`, so lines hold up to 31 characters. A longer line gives `ERR line too long`.
- Commands are a single case-insensitive letter. Anything other than a space or end of line after the letter is rejected as an unknown command.

| Cmd | Syntax | Effect / reply |
|---|---|---|
| `B` | `B <300..3000000>` (decimal) | Sets the target baud and applies it immediately. Replies `OK`, or `ERR usage: B <300..3000000>` |
| `F` | `F <5-8><N\|E\|O><1\|2>` (parity is case-insensitive) | Sets the target data bits, parity and stop bits. Replies `OK`, or `ERR usage: ...` |
| `S` | `S` | Prints `cfg <baud> <d><P><s>`, then `host`/`target` lines with `rx tx drop overrun framing parity break`, then `saved yes\|no` |
| `C` | `C` | Clears both ports' counters, then replies `OK` |
| `W` | `W` | `config_save`. Replies `OK` or `ERR save <code>` |
| `R` | `R` | Applies the defaults (115200 8N1) to the target, then erases the file. Replies `OK` or `ERR erase <code>` |
| `X` | `X` | Prints `exit` and returns to bridging |
| `?` | `?` | Prints help |

If the target driver rejects a config, the reply is `ERR target rejected config` and the live config is left unchanged. Changes made with `B`/`F` are not persistent until `W`.

## 5. Config persistence

### 5.1 Record (`config_codec.c`)

The record is 16 bytes, little-endian (`CONFIG_CODEC_SIZE`):

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `0x31475342` ("BSG1") |
| 4 | 1 | version (`1`) |
| 5 | 1 | data_bits |
| 6 | 1 | parity (0 N, 1 E, 2 O) |
| 7 | 1 | stop_bits |
| 8 | 4 | baud |
| 12 | 4 | CRC-32 (reflected, poly `0xEDB88320`, init/xorout `0xFFFFFFFF`) over bytes 0–11 |

Decoding checks, in this order:
1. Length
2. Magic
3. Version
4. CRC
5. Field ranges: baud 300–3000000, data bits 5–8, parity ≤ 2, stop bits 1–2

### 5.2 Storage (`config_store.c`)

The file is `/cfg/bridge.cfg` in SimpleLink serial flash. Each operation (`config_load`, `config_save`, `config_erase`, `config_exists`) calls `sl_Start(NULL,NULL,NULL)`, accesses the file, then calls `sl_Stop(0)`. Wi-Fi is never started.

**Save:**
1. Validate the config.
2. Encode it.
3. `sl_FsDel`.
4. `sl_FsOpen` with `FS_MODE_OPEN_CREATE(16, NO_SIGNATURE_TEST | COMMIT)`.
5. `sl_FsWrite`.
6. `sl_FsClose`.

Errors are reported as `-1` invalid, `-2` start, `-3` open, `-4` write, `-5` close.

**Boot:** `config_load` runs before either UART is opened. If the file is missing, the read is short, or the record fails to decode, the compiled default `CONFIG_TARGET_UART` (115200 8N1) is used.

**Known limits:**
- Save is delete-then-write. A power loss between the two steps loses the saved config, and the defaults are used at the next boot.
- `W`, `R` and `S` (which checks whether the file exists) block the main loop while SimpleLink starts and stops. UART interrupts stay enabled, but the rings are not drained during that time, so a burst of RX data can overflow and be counted as `drop=`.

## 6. Build, test, flash

### 6.1 Firmware build (`Makefile`)

| Item | Value |
|---|---|
| Toolchain | `arm-none-eabi-gcc`, `-mthumb -mcpu=cortex-m4 -std=c99 -g -O0`, gc-sections |
| SDK | `CC3200_SDK_ROOT` (default `C:/ti/CC3200SDK_1.5.0/cc3200-sdk`) |
| Libraries | SDK prebuilt `driverlib/gcc/exe/libdriver.a` and `simplelink/gcc/exe/libsimplelink_nonos.a` |
| Startup / linker | SDK `example/common/startup_gcc.c` and `example/blinky/gcc/blinky.ld`, entry `ResetISR` |
| Output | `build/firmware.axf`, converted to `build/firmware.bin` |

**Flag stamp:** `build/cflags.stamp` records the effective `CFLAGS`, including `EXTRA_CFLAGS`. The stamp is rewritten only when the flags change, and every object depends on it. Changing flags (for example switching a diagnostic build on or off) therefore rebuilds everything.

### 6.2 Host tests

`make test` builds and runs the following unit tests:

| Test | Code under test |
|---|---|
| `test_ringbuf` | `ringbuf` |
| `test_escape` | `escape` |
| `test_config_codec` | `config_codec` |
| `test_command` | `command` + `stats` |
| `test_bridge` | `bridge` + `escape` + `command` + `stats` |

The tests use host `gcc`, `cc` or `clang` (`-Wall -Wextra -Werror`) if one is on PATH. Otherwise, `test\run_tests.bat` finds MSVC via `vswhere`, then builds with `cl /W4 /WX` into `build\host\`. Hardware-dependent files (`transport_uart`, `config_store`, `board`, `pinmux`) are not covered by host tests.

### 6.3 Flash and monitor

- `make flash PORT=COMx` runs `cc3200tool -p COMx --reset prompt write_file build/firmware.bin /sys/mcuimg.bin`. Fit SOP2 first, and reset the board when prompted.
- `make monitor PORT=COMx` runs pyserial miniterm at 115200.
- `PORT` defaults to `COM3`.

### 6.4 Diagnostic builds

- **`make EXTRA_CFLAGS=-DBRIDGE_DIAG`:** does not bridge. Every second it sends `U\r\n` on UARTA1, then prints in hex:
  - UARTA1 counters (`tx rx fe oe br pe ov last`)
  - Pin mode/strength/type and pad registers for PIN_07/08 (`m07 m08 s07 t07 s08 t08 pad07 pad08`)
  - UART settings (`clk baud cfg ctl fr`)

  The `m07/m08=5` readback and the 115190 baud readback came from this build.
- **`make EXTRA_CFLAGS=-DPIN_DIAG`:** UART1 is not used. It drives one of PIN_07/PIN_08 as a GPIO output, toggling every 500 ms, and reads the other as a pulled-down input. The direction swaps every 8 toggles, and each toggle prints `out=<n> in=<n>`. Use it with a PIN_07–PIN_08 jumper to check board routing. In this build, `config_load` is skipped.

## 7. Future extension: Wi-Fi TCP host (not implemented)

A TCP transport could replace UARTA0 as the host side behind `transport.h`. It would implement non-blocking `read`/`write`/`available` over a SimpleLink socket, with `configure` as a no-op, and `bridge_init(tcp, uart1, ...)` would stay unchanged. This would also need:
- `sl_Start` to be kept running instead of the per-operation start/stop in `config_store.c`
- `_SlNonOsMainLoopTask()` to be serviced from the main loop
- real SimpleLink event handlers
