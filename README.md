# CC3200 Serial Bridge

Serial bridge firmware for the TI **CC3200-LAUNCHXL** (CC3200 SDK 1.x, no-RTOS, Code Composer Studio).

- **Phase 1:** USB (onboard FTDI, UARTA0) <-> UARTA1 on header pins PIN_07 (TX, header label SPI_DOUT) / PIN_08 (RX, header label SPI_CS), mux mode 5 (to be confirmed against the datasheet). Bytes are relayed both ways and the baud/format can be configured.
- **Phase 2 (planned):** Wi-Fi TCP server <-> UARTA1, using the same relay core.

**Status:** design phase. No code has been built yet. See [docs/DESIGN.md](docs/DESIGN.md).

> The LaunchPad uses **3.3V logic and its pins are not 5V tolerant.** Connect GND between the LaunchPad and the target.

> **Note:** This repo was originally created for an MSP430 project. Renaming it (e.g. to `cc3200-serial-bridge`) is recommended.

## Build and flash

- `make` builds `build/firmware.bin`.
- One-time install: `pip install git+https://github.com/ALLTERCO/cc3200tool.git`
- `make flash PORT=COM5` writes `build/firmware.bin` to `/sys/mcuimg.bin` (persistent).
- `make monitor PORT=COM5` opens a serial terminal on the UART at 115200 (miniterm from pyserial).
- Before flashing: fit the SOP2 jumper, then reset the board (the tool prompts for reset); remove SOP2 and reset again to run the firmware.
- Note: CCS 21's DSLite has no CC3200 device support, so RAM loading via DSLite is not provided.
