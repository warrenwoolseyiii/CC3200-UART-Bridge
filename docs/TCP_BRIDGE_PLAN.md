# Feature plan: serial <-> TCP (Wi-Fi) bridge

Status: proposal, not implemented. This plan is grounded in the current code (see [DESIGN.md](DESIGN.md) §7). Items marked **(assumption)** have not been verified in this repo or in the CC3200 SDK 1.5.0 sources.

## 1. Summary and motivation

Today the bridge relays UARTA0 (USB/FTDI, fixed at 115200 8N1) to and from UARTA1 (the target, configurable). This feature makes the target UART reachable over Wi-Fi through a raw TCP socket, so `nc`, `telnet`, PuTTY "Raw" or `socat` can be used without a USB cable. USB keeps working. The CC3200's NWP and the prebuilt `libsimplelink_nonos.a` are already linked for config storage, so no new library is needed.

## 2. Goals and non-goals

**Goals**
- Raw TCP server on a configurable port (default 2323) that bridges to UARTA1.
- Station mode using saved credentials, plus an AP mode for provisioning and as a fallback.
- Wi-Fi settings can be configured and saved through the existing command mode.
- No regression in USB-only operation. With Wi-Fi disabled, behaviour is the same as today.

**Non-goals (first version)**
- TLS
- More than one concurrent client
- RFC 2217 (listed as an optional later item)
- Web UI / HTTP provisioning
- OTA
- IPv6
- Telnet option negotiation: bytes are passed through raw, and IAC is not interpreted.

## 3. User-facing behaviour

| Topic | Behaviour |
|---|---|
| Wi-Fi mode | `off` (the default, so existing units are unchanged), `sta`, or `ap`. In `sta`, the board joins the saved AP. If it has not connected within N seconds **(N to be decided, e.g. 30 s)**, it can fall back to AP mode with SSID `uart-bridge-XXXX` (last MAC bytes) so it can be provisioned. |
| Port | TCP listen port, 2323 by default. Configurable from 1 to 65535. |
| Client policy | **Only one client at a time. A new client replaces the old one.** The old socket is closed and the new one is accepted. Reason: a half-dead client (Wi-Fi loss with no FIN) would otherwise lock everyone out until keepalive times out, and the person reconnecting is usually the same user. |
| USB while a TCP client is connected | **TCP becomes the host and USB becomes console-only.** USB still accepts `+++` for command mode and receives status messages (`tcp connect a.b.c.d`, `tcp close`), but target data is not forwarded to USB. Reason: muxing two writers into one target interleaves keystrokes unpredictably and would need either a TX fan-out or a second staging buffer per direction. A read-only USB "monitor" mirror is a cheap later extension. When the client disconnects, USB becomes the host again. |
| LEDs | D7 (red) keeps the 1 Hz heartbeat. **(assumption)** D5/D6 (yellow/green, GPIO10/GPIO11 / PIN_01/PIN_02) are free when the I2C sensors are not used. Green: off = no Wi-Fi, blinking = connecting, solid = IP acquired. Yellow: on while a TCP client is connected. DESIGN.md notes that PIN_01/02 are shared with I2C, which this firmware does not use. |
| Command mode | Reachable from **USB always**, and **from TCP as well**: the same `+++` guard applies to the active host stream. A TCP-only user has no other way to change the baud. TCP command mode can be disabled through a config flag (see open questions). |

### New commands

The current parser uses one letter, and `CMD_LINE_MAX` is 32. An SSID can be 32 bytes and a WPA2 key 63 bytes, so `CMD_LINE_MAX` must grow to about 100. **(assumption: RAM cost is negligible.)**

| Cmd | Syntax | Effect |
|---|---|---|
| `N` | `N <ssid>` | Set the station SSID (rest of the line, spaces allowed) |
| `K` | `K <key>` / `K` | Set the WPA2 key; an empty key means an open network. The key is never echoed back by `S`. |
| `M` | `M OFF\|STA\|AP` | Wi-Fi mode |
| `P` | `P <port>` | TCP port |
| `I` | `I` | IP status: mode, state, SSID, IP, RSSI, client address |
| `S` | (extended) | Adds a `wifi` line and a `tcp` counters line |

Wi-Fi changes take effect on `W` + reset, or immediately through a restart of the Wi-Fi state machine. **(Recommendation: apply immediately; `W` persists.)** `R` also resets the Wi-Fi fields to their defaults (mode `off`).

## 4. Architecture changes

```mermaid
flowchart LR
    USB[UARTA0 USB] --> SEL{host select}
    TCP[transport_tcp] --> SEL
    SEL --> BR[bridge_poll + escape + command]
    BR --> U1[UARTA1 target]
    U1 --> BR
    NWP[SimpleLink NWP always on] --> TCP
    NWP --> NET[net state machine]
    NET -- events --> TCP
    CS[config_store] -- reuses running NWP --> NWP
    MAIN[main loop] --> SLT[_SlNonOsMainLoopTask]
    MAIN --> NET
    MAIN --> BR
```

1. **`transport_tcp.c`** implements [`transport_t`](../transport.h:9):
   - The listen socket is set non-blocking with `sl_SetSockOpt(SL_SO_NONBLOCKING)`. `net_poll()` calls `sl_Accept`, and `SL_EAGAIN` means no client is waiting.
   - `read`/`available`: `sl_Recv` fills a 1 KB RX ring (matching `UART_RX_BUF_SIZE`) from `net_poll()`, and `read` drains the ring. `available` is the ring count.
   - `write`: calls `sl_Send` non-blocking and returns the number of bytes accepted. `SL_EAGAIN` returns 0, so the bytes stay in the bridge stage, which is the existing backpressure path in [`stage_flush()`](../bridge.c:40).
   - `configure`: returns 0 as a no-op, because the host side has no line coding.
   - Stats use a third `g_port_stats` slot (`tcp`).
2. **NWP lifecycle.** [`config_store.c`](../config_store.c:21) calls `sl_Start`/`sl_Stop` around every operation. This becomes a small `nwp.c` with `nwp_start()`/`nwp_acquire()`/`nwp_release()`, a reference count, and a flag recording whether Wi-Fi is active. When Wi-Fi is on, the NWP stays up and the store operations reuse it. When Wi-Fi is off, the current start/stop behaviour is kept. `sl_Start` returns the role. If the saved role differs from the requested mode, `sl_WlanSetMode` + `sl_Stop` + `sl_Start` are needed.
3. **Event handlers and state machine.** [`simplelink_handlers.c`](../simplelink_handlers.c:25) gets real `SimpleLinkWlanEventHandler` (connect/disconnect) and `SimpleLinkNetAppEventHandler` (`SL_NETAPP_IPV4_IPACQUIRED_EVENT`, and in AP mode `SL_NETAPP_IP_LEASED_EVENT`) handlers. They only set volatile flags. A `net_poll(now)` state machine runs in the main loop:
   `OFF -> STARTING -> CONNECTING -> CONNECTED(IP) -> LISTENING -> CLIENT`. On disconnect it closes the sockets and goes back to `CONNECTING` with a backoff. If the timeout expires, it goes to `AP`.
4. **Bridge host switching.** Add `bridge_set_host(transport_t *)` (or `bridge_poll` takes the active host). On a switch: flush or clear the `s_t2h`/`s_h2t` stages, call `escape_init`, leave command mode, and point `s_cmd.host` at the new host. The console notice is written to USB.
   - **Blocking risk:** `put()` in [`command.c`](../command.c:17) spins until `write` accepts all bytes. Over TCP, `SL_EAGAIN` or a dead peer could hang the loop. `put()` needs a bounded retry count or a drop-after-timeout path for TCP hosts.
5. **Backpressure.** If `sl_Send` makes a partial send, the remainder stays in the 64-byte stage. If the TCP side stalls, the UARTA1 ring (1 KB) overflows and is counted as `drop=`, which is the existing semantics. In the other direction, the bridge stops reading the TCP RX ring when the stage is full, and `net_poll` stops calling `sl_Recv` when the ring is full. The TCP window then throttles the sender, so no bytes are lost on that side.
6. **Config record v2.** [`config_codec.c`](../config_codec.c:4) is currently 16 bytes with version 1.
   - v2 appends: Wi-Fi mode (1 byte), flags (1 byte: TCP command mode allowed, AP fallback), port (2 bytes), SSID length + 32 bytes, security type (1 byte), key length + 64 bytes, reserved bytes, and a CRC. About 120 bytes.
   - Decode accepts v1 (UART fields only, Wi-Fi defaults to `off`) and v2. Encode always writes v2. `sl_FsOpen` create size becomes the v2 size. Because of delete-then-write, the file is simply re-created.
   - **Security trade-off:** the key is stored in plaintext in serial flash. Anyone with physical or flash-tool access can read it. Alternative: let the NWP keep credentials through `sl_WlanProfileAdd` (stored by the NWP, **(assumption)** not readable back through the API). **Recommendation: use `sl_WlanProfileAdd`.** The record then stores only the mode/port/flags, plus the SSID for display.
7. **Build.**
   - Add `transport_tcp.c`, `nwp.c` and `net.c` to `SRCS`. The headers are already on the include path.
   - The main loop must call `_SlNonOsMainLoopTask()` on every iteration. **(assumption)** The prebuilt `libsimplelink_nonos.a` is compiled with the async event handlers enabled. The existing handlers link, which suggests it is, but this needs checking.
   - **Size (assumption, estimates):**
     - The current image is dominated by driverlib and the SimpleLink FS paths. Socket and WLAN APIs add roughly 10–20 KB of code.
     - RAM additions: TCP RX ring 1 KB, extra line buffer about 100 B, net state < 200 B, config v2 buffer about 128 B. Total < 2 KB.
     - Both should stay well under the ~176 KB application limit of `blinky.ld`. Measure with `arm-none-eabi-size` at each milestone. `-O0` inflates the image; switch to `-Os` if it gets close to the limit.

## 5. Implementation milestones

Each milestone builds, passes `make test`, and can be merged on its own.

1. **NWP refactor with no behaviour change.** Add `nwp.c` with a reference-counted start/stop, and route `config_store` through it.
   *Accept:* `W`/`R`/`S` behave as before; host tests pass; the image size is recorded.
2. **Station connect with IP shown.** Add hard-coded or build-flag credentials, the main loop calls `_SlNonOsMainLoopTask`, real event handlers, `net_poll`, and the `I` command / `wifi` line in `S`.
   *Accept:* the board gets an IP and `S` shows it; the USB bridge is unaffected (loopback test, `drop=0`).
3. **TCP echo server.** Non-blocking listen, accept and recv/send echo on port 2323, inside `net.c`.
   *Accept:* `nc <ip> 2323` echoes; replace-on-new-client works.
4. **`transport_tcp` and bridge host switching.**
   *Accept:* with the target loopback jumper, TCP keystrokes echo; USB shows connect/close notices; USB becomes the host again after the client closes; `+++` works over TCP.
5. **Commands and persistence.** Add `N K M P I`, enlarge `CMD_LINE_MAX`, codec v2 with v1 migration, credentials through a WLAN profile, and bounded `put()`.
   *Accept:* configure from USB, `W`, reset, and the board reconnects automatically; a v1 file loads with Wi-Fi off.
6. **AP mode and provisioning.** `M AP`, the fallback timeout, and the TCP server in AP mode (default 192.168.1.1 **(assumption)**).
   *Accept:* a laptop joins the AP and `nc 192.168.1.1 2323` bridges.
7. **Robustness.** Reconnect with backoff, client drop detection, TCP keepalive (`SL_SO_KEEPALIVE`), handling `sl_Send` errors, and NWP fatal/reset events.
   *Accept:* the hardware tests in §6 pass.
8. **Docs.** Update README (usage, commands, security note) and DESIGN (§3, §5, §7).

## 6. Test plan

**Host unit tests (`make test`)**
- `test_transport_tcp`: a fake `sl_*` socket layer, using `transport_tcp` behind a small `net_sock_ops` vtable so it can be tested on the host. Cover: partial send, `EAGAIN` → write returns 0, recv into a full ring stops, peer close → state `LISTENING`, replace-on-new-client.
- `test_config_codec`: add v2 round-trip, v1 → v2 migration defaults, rejection of a bad SSID/key length, and CRC over the full v2 record.
- `test_bridge`: host switch mid-stream (stages cleared, escape reset, command output goes to the new host).
- `test_command`: `N/K/M/P/I` parsing, key not echoed in `S`, long lines up to the new `CMD_LINE_MAX`.
- `test_net`, optional: drive the state machine with injected events and a fake clock.

**Hardware tests**
- Throughput: target at 115200 with continuous data for 10 minutes in each direction over TCP, `drop=0`. Repeat at 921600 and record where drops start.
- Client disconnect/reconnect, and a second client replacing the first.
- Pull a laptop out of Wi-Fi range (no FIN): keepalive frees the slot.
- AP loss: power off the router; the board reconnects after the router returns; the USB bridge keeps working throughout.
- `W`/`S` while a TCP client is connected: no NWP restart and the session survives.
- Wi-Fi `off`: behaviour is identical to the current firmware (regression).

## 7. Risks and open questions

- **NWP service pack.** The board's current SP version is unknown. ServicePack 1.0.1.15-2.16.0.1 has been downloaded but not flashed. Older SPs have known Wi-Fi/socket bugs. Recommend flashing the SP (with `cc3200tool`, **(assumption)** supported) before milestone 2, and printing the version from `sl_DevGet` in `I`.
- **`sl_Start` blocking time.** It can take hundreds of ms, more if it has to change role. At boot this is fine; at runtime it stalls `bridge_poll`, and the UART rings can overflow (an already-known limit). With the NWP always on, the per-command stall that `S`/`W`/`R` cause today goes away.
- **`sl_WlanConnect` / `sl_Socket` blocking.** These are synchronous command/response calls to the NWP **(assumption: tens of ms)**. Measure them and keep them out of the hot path.
- **NWP RAM.** The NWP has its own RAM, so the application RAM impact is mainly the buffers listed above. The number of NWP sockets is limited **(assumption: 8)**.
- **Power.** Wi-Fi raises current draw substantially, to about 100+ mA peaks **(assumption)**. This matters if the board is powered from a weak USB port. There is no low-power policy in the first version.
- **Credential security.** Plaintext keys in flash (see §4.6), raw TCP with no authentication, and command mode over TCP lets anyone on the LAN change the target settings. Mitigations: a flag to disable TCP command mode, and a documented "trusted LAN only" requirement.
- **3.3 V target.** The electrical interface is unchanged. Wi-Fi TX bursts can add ripple on the LaunchPad's 3.3 V rail **(assumption)**. If the target is powered from the LaunchPad, check this.
- **Open:** should `+++` from USB be allowed while a TCP client is active? (Recommended: yes, as an operator override.) What should the default fallback timeout be? Should the AP have a passphrase (open vs WPA2 with a printed default)?

## 8. Optional later items

- RFC 2217 (Telnet COM-port control) for remote baud/format changes, mapped to `transport.configure` on UARTA1.
- mDNS / DNS-SD discovery (`sl_NetAppMDNSRegisterService`, e.g. `_uart-bridge._tcp`).
- More than one client (broadcast target → clients; arbitrated writes).
- TLS through SimpleLink secure sockets.
- A USB read-only monitor mirror while TCP is the host.
