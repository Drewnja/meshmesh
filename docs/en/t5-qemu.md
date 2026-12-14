# T5 under Espressif QEMU: feasibility spike

Tested on macOS arm64 on 12 December 2026. **T5 firmware reaches its main loop and accepts the normal UART0
commands under ESP32-S3 QEMU with peripheral initialization skipped.** OPI PSRAM works. Normal hardware
initialization waits inside `paper::begin()` / FastEPD. This checks CPU/partial SoC emulation, not T5 hardware.
Display, touch, LoRa, Wi-Fi and BLE did not work in the original boot spike.
The paravirtual screen and input are described under “Screen and touch in QEMU” below; this does not validate physical drivers.

## Versions and installation

Official QEMU `9.2.2 (esp_develop_9.2.2_20260417)`, macOS arm64 archive, SHA-256
`bb8c15810565d3df1665dc34962430885e11bc95575b228fb44698146be1e9d6`, verified against the
[ESP-IDF tools list](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/tools/idf-tools.html).
PlatformIO `espressif32@6.11.0`, Arduino-ESP32 2.0.17, PlatformIO esptool.py 4.5.1.
Base project commit `760a0c3b2da1f3b57a469d9bf2a2731652430165`, firmware 0.33.0. The measured experimental
image used the changes described here and revision `760a0c3…-dirty`. No release version was changed.

From the repository root, without changing system packages:

```sh
mkdir -p upstream/qemu logs artifacts
curl -L --fail -o upstream/qemu/qemu.tar.xz \
  https://github.com/espressif/qemu/releases/download/esp-develop-9.2.2-20260417/qemu-xtensa-softmmu-esp_develop_9.2.2_20260417-aarch64-apple-darwin.tar.xz
shasum -a 256 upstream/qemu/qemu.tar.xz
tar -xf upstream/qemu/qemu.tar.xz -C upstream/qemu
upstream/qemu/qemu/bin/qemu-system-xtensa --version
```

All installed files stay in ignored `upstream/`. Neither `idf_tools.py` nor a QEMU source build was needed.
The [Espressif ESP32-S3 QEMU guide](https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/esp32s3/README.md)
documents `-m` and `ssi_psram.is_octal`; check them again when changing versions.

## Build and run

Build the regular target with `.venv/bin/pio run -e t5`, the experimental one with
`.venv/bin/pio run -e t5_qemu`. The latter keeps DIO flash and `dio_opi` memory configuration, replaces USB CDC
with UART0 and adds `MM_BOOT_TRACE`, `MM_EMULATOR`, `MM_QEMU`. The regular target receives none of these flags.

```sh
.venv/bin/python "$HOME/.platformio/packages/tool-esptoolpy/esptool.py" \
  --chip esp32s3 merge_bin -o artifacts/t5-qemu.bin \
  --flash_mode dio --flash_freq 80m --flash_size 16MB --fill-flash-size 16MB \
  0x0 .pio/build/t5_qemu/bootloader.bin \
  0x8000 .pio/build/t5_qemu/partitions.bin \
  0xe000 "$HOME/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
  0x10000 .pio/build/t5_qemu/firmware.bin
chmod 600 artifacts/t5-qemu.bin
upstream/qemu/qemu/bin/qemu-system-xtensa \
  -nographic -machine esp32s3 -m 8M \
  -global driver=ssi_psram,property=is_octal,value=true \
  -drive file=artifacts/t5-qemu.bin,if=mtd,format=raw
```

The offsets match `tools/package.py`; the merged image is exactly 16,777,216 bytes. Replace `t5_qemu` with `t5`
for the regular image. Use blank generated flash, never a physical device dump. After first boot this image
contains the generated node key: keep it local with mode 0600.

Enter `status` after `READY`. This command multiplexes the monitor and UART on stdio; `Ctrl-A X` exits.
Automated tests used the same command plus `-monitor none`, stdin through a pipe, stdout/stderr to local logs,
and mandatory `SIGTERM`/`wait()` cleanup. Watchdogs remained enabled. UART0 was demonstrated; USB CDC and
connection to the Android app were not.

## Observed boot stages

The regular target built successfully and passed ROM/bootloader (`mode:DIO`, `entry 0x403c98b8`). Its application
console uses USB CDC, so missing UART output after this point does not establish an application hang.
An intermediate UART0/boot-trace build without peripheral stubs reached:

```text
MeshMesh 0.33.0 / LilyGO T5 E-Paper S3 Pro / reset=1
BOOT config
BOOT clock
BOOT hardware
T5: PCA9535 did not answer; the radio stays unpowered
T5: canvas ready, psram=8386199, entering paper init
```

The marker after `paper::begin();flush();` never appeared during a 12-second observation; an earlier equivalent
run lasted 20 seconds. OPI PSRAM and canvas allocation had already succeeded. The exact internal FastEPD call
was not identified. A GDB snapshot showed both CPUs in their idle hooks, consistent with a blocked task, but
this is not the blocked task's stack. This QEMU machine has no T5 I2C controller, general-purpose SPI2/3 or
LCD_CAM implementation. FastEPD calls `esp_lcd_new_i80_bus()` and `esp_lcd_new_panel_io_i80()`; the evidence does
not isolate the wait to either LCD_CAM or the missing TPS65185 alone.

With `MM_QEMU`, the hardware layer creates the real canvas and mounts LittleFS while skipping I2C/SPI/SD/GPS,
frontlight, FastEPD and GT911; physical key/battery polling is skipped too. Panel/touch remain unavailable.
The radio reports `RADIOLIB_ERR_CHIP_NOT_FOUND`. Existing `MM_EMULATOR` permits MeshCore backend initialization;
portal startup, automatic BLE startup and Internet servicing are skipped. This is a boot experiment: commands
manually starting radio/radar/Wi-Fi/BLE were not tested and may access absent devices.

```text
LittleFS: blank partition, creating storage
QEMU T5: psram=8386199 fs=1; panel/touch/I2C/SPI/GPS skipped
BOOT chess
BOOT radio
BOOT pet
BOOT dice
BOOT maps
BOOT navigation
BOOT portal
BOOT ui
BOOT selftest
SELFTEST crypto/UTF-8/tamper PASS
READY: USB commands are available; type help
```

`BOOT portal` is only a stage marker; `portalBegin()` is skipped. The existing generic `READY: USB…` message
refers to UART0 here. Initial LittleFS errors precede expected blank-storage creation. `No core dump partition
found` reports the missing dump partition, not a crash.

First `status`: `storage=true`, `radio=false`, `radio_error=-2`, `touch=false`, `wifi=false`, `ble=false`,
`paper_frames=0`, free heap 188,116 bytes, free PSRAM 7,669,063 bytes. Application SHA-256 from `status`:
`8AD32ADE31F66462D3964C24E5ACB784E9E11ECB31807FEE8F6B6A7DFE244C1F`. Node identifiers and keys are omitted.
A second launch of the same flash preserved LittleFS and advanced the boot counter to 2. Three status replies
at uptime 4/29/59 all reported boot 2, reset reason 1, storage true, heap 188,316, PSRAM 7,669,063, with no restart.
The regular `t5` target also rebuilt successfully after adding the conditional code. All test QEMU processes stopped.

No quad/no-PSRAM fallback was needed. `ESP.getPsramSize()` reports usable heap slightly below physical 8 MiB.
Without PSRAM, the 153,600-byte RGB565 canvas, 960×540 composition and three 518,400-byte panel planes do not
fit internal RAM; a reduced graphics mode would be necessary. QEMU timing/power/performance does not establish
hardware behavior: `slow_ms` was already disproportionate to uptime. No current consumption was measured.

## Missing models and alternatives

| Device | Needed to execute its normal driver | Application-level alternative |
| --- | --- | --- |
| PCA9535 `0x20` | SoC I2C controller; input/output/polarity/config registers, IRQ and power rails | Fixed rails and virtual buttons |
| TPS65185 `0x68` | I2C power/VCOM/status and power-good transitions | Immediate virtual panel power success |
| GT911 `0x5D`, fallback `0x14` | 16-bit I2C register addresses, reset/INT, config, points and ready clearing | Panel-coordinate events via mailbox/UART |
| BQ27220 `0x55` | I2C voltage/current/charge commands | Fixed readings or battery scenarios |
| BQ25896 `0x6B` | I2C USB/charging status; writes as needed later | Virtual supply states |
| PCF8563 `0x51` | I2C BCD time, lost-power/start | Normal application time command |
| SPI SX1262 | SoC SPI2/3; CS/RESET/BUSY/DIO1, commands, FIFO, IRQ and timing | MeshCore packet transport bypassing RadioLib |
| FastEPD / ED047TC1 | LCD_CAM i80, GDMA, completion interrupts, panel signals and power | Completed composed framebuffer |

GPS can use synthetic UART1 NMEA. SPI SD needs its controller/card model; QEMU SDMMC does not replace SPI SD.
QEMU's virtual RGB display is not LCD_CAM and cannot run FastEPD unchanged. `open_eth` is not Wi-Fi/BLE emulation.

## Further work estimates

These are engineering estimates for one developer familiar with ESP-IDF/QEMU, not implemented results.

- **Paravirtual display/touch:** 1–2 working days for a first framebuffer/click demonstration, 3–5 days for a
  useful interactive mode including gestures, keyboard, displayed-frame sequence handling, documentation and
  checks. Keep `Ui.cpp`/`T5Screen.cpp`, replace `paper::show()` delivery and `t5touch::read()` input. Existing QEMU
  MMIO RGB supports 16/32 bpp but is limited to 800×600, versus T5 960×540: extend it or show a scaled copy.
  Add pointer input separately or use a mailbox/UART. This does not validate FastEPD, VCOM, ghosting or real touch.
- **SX1262 over UDP:** about 2–3 weeks for limited two-node advert/DM/ACK, 4–6 weeks for a useful multi-node
  environment. Also implement general-purpose ESP32-S3 SPI2/3; the inspected machine only has flash/PSRAM SPI.
  Required behavior includes SX1262 commands, BUSY, DIO1/IRQ, RX/TX FIFO, PacketStatus, frequency/BW/SF/CR,
  timeout/CAD and UDP delivery scheduling, followed by loss/duplicates/airtime/collisions and reproducible seeds.
  UDP broadcast alone does not test the SX1262 driver. An alternative MeshCore packet transport bypassing
  RadioLib should take roughly 3–5 days, but is not an SX1262 model.

The one-day spike established boot feasibility; a full board emulator is a larger project. Local ignored logs:
`logs/t5-qemu-stock.log`, `t5-qemu-uart.log`, `t5-qemu-trace.log`, `t5-qemu-backtrace.log`, `t5-qemu-stub.log`,
`t5-qemu-smoke.log`; build logs `t5-qemu-build.log`, `t5-qemu-experimental-build.log`,
`t5-qemu-stock-recheck-build.log`. Logs and binaries are not committed.

## Screen and touch in QEMU

The `t5-qemu-screen` branch adds a paravirtual panel under `MM_QEMU` only. Production `Ui.cpp`, `T5Screen.cpp`
and `TouchKeyboard.cpp` are unchanged. `paper::show()` sends the original 960×540 8-bit gray compositor image
and its `PaperFrame::preview` representation (dithered monochrome or 16 levels). After transmission the virtual
panel completes immediately: `paper::shown()` returns the compose sequence used for touch hit testing.
This does not model FastEPD, e-paper refresh timings or ghosting.

UART allocation in QEMU: **UART0 console, UART1 multiplexed screen/input and virtual radio**. UART1 replaces GPS;
`setGps()` cannot reopen it. The regular `t5` target retains its physical drivers and GPS. This branch does not
change `src/MeshRadio.cpp`; using the radio experiment together requires integrating the two branches.

```sh
python3 tools/qemu/run_t5.py
# optional: --qemu /path/to/qemu-system-xtensa --port 8765 --console-port 5555 --uart-port 5556
# another terminal:
python3 tools/qemu/screen_smoke.py
```

The launcher uses `.venv/bin/pio` or `~/.platformio/penv/bin/pio`, builds `t5_qemu`, merges a fresh 16 MiB image
at `artifacts/t5-qemu-screen.bin` (0600; storage starts empty on each launch), starts QEMU and the HTTP bridge.
Override the checkout-relative default QEMU path with `--qemu` or `MM_QEMU_BIN`. Open `http://127.0.0.1:8765/`; UART0 is
TCP `127.0.0.1:5555`. Every socket binds loopback only. Ctrl-C/SIGTERM terminates the launcher's QEMU process.
For your own QEMU second serial device on TCP 5556, run
`uart_mux.py --uart 5556 --screen 5557 --radio 5558`, then `screen_bridge.py --uart-port 5557`.
Only the mux owns UART1.

The stdlib-only bridge shares the page and HTTP handler from `tools/ui_preview/live.py`: click/tap, long press,
swipe, BOOT/side short/hold, keyboard and IME. Gestures enter `t5touch::read()` in panel coordinates; buttons enter
`Hardware::readKey()` as the same key codes. Text calls `uiInsertText`, just like the live simulator, rather than
synthesizing letter taps. The production on-screen keyboard can also be clicked. The gesture API has no separate
release event: the browser classifies a gesture on release, matching GT911 tap/swipe-on-lift semantics. A long
press sends one hold on release. Physical button timing/debounce and GT911 are not tested. The live simulator's
language/rotation controls are hidden; use the production settings UI. The raw checkbox switches between original
and quantized images. State shows sequence, frame count, average fps, UART bytes and frame age (not transport latency).

UART1 protocol: `MMSF`, little-endian `seq:u32,w:u16,h:u16,depth:u8,payload_bytes:u32`, followed by RLE triples
`run:u16,value:u8` (run 1…65535). Depth 8 is the original image; 1/4 is an already expanded panel image. Frames are
complete and do not depend on a previous plane. State replies use `MMSJ,len:u32,JSON` (`uiStatus`). Input consists
of UTF-8 lines limited to 1000 bytes: `touch t|h|u|d|l|r X Y`, `key INTEGER`, `text UTF8`, `state`. Embedded newlines
are rejected. Nominal UART speed is 4 Mbaud. Transmission is synchronous and complex images may delay the main
loop: this is a UI tool, not a radio real-time test, and it does not model physical UART throughput limits.

The headless smoke waits for a frame, taps Chats → `threads`, checks that the PNG changes, opens a chat, types text,
and returns with BACK. UART0 `status`/`ui` independently confirm touch and page state. PNGs in
`logs/qemu-screen-*.png` are checked for 960×540 dimensions. Images, logs and keys stay outside Git. This is not
hardware validation of the T5.


Implementation verification (12 December 2026): `t5`, `t5_qemu`, `m9`, and `heltec_t114` built successfully.
T114 uses 700432 flash bytes and 63336 RAM bytes according to PlatformIO. Compared with `f50b522`, ELF
text/data/bss were identical: 698012/2420/233100. The first final-UART-code smoke took 8.72 seconds after UI
readiness, with MSG confirmed in 3.68 seconds; the repeat took 13.49 seconds and 0.82 seconds respectively
(including clearing the existing draft). These are observations on a busy QEMU host, not throughput limits.
The first seven complete frame pairs used approximately 794086 UART bytes instead of 7257600 uncompressed
bytes. Side lock/unlock, opening the production keyboard and tapping `q` also passed; images were inspected
locally. PNG dimensions are 960×540. Local evidence is under `logs/qemu-screen-*.log` and
`logs/qemu-screen-t114-size.txt`, excluded from Git.

The last run after updating the diagnostic line and adding the transport metric passed: MSG 0.41 seconds,
whole smoke 1.92 seconds; reading the last monochrome UART1 frame took about 95 ms. Eight frame pairs arrived
in the first 7.1 host seconds (about 1.12 pairs/s), using 924092 UART bytes. `wire ms` measures magic-to-payload
read time, excluding PNG encoding; it is not physical panel latency.
## Virtual mesh in QEMU

`t5_qemu` uses a paravirtual packet radio multiplexed with the screen on UART1 (the second `-serial`; the mux exposes screen on base+200), keeping
UART0 for console commands. This is **not an SX1262 or RadioLib model**. Stock
MeshCore handles packets, encryption, routing and ACKs. `status` reports
`radio=true`, `radio_virtual=true`; the hub supplies RSSI/SNR.

```sh
python3 tools/qemu/run_mesh.py --build --fresh -n 3
# UART0 consoles A/B/C: TCP localhost ports 19000/19001/19002
# Stop the launcher before this check; it creates fresh test flash images.
python3 tools/qemu/mesh_check.py
```

Use `--qemu PATH` to override the developer-local default executable path.
`--base-port` changes the console base port; radio UARTs use base+100.
Each node has a separate 16 MiB flash under `artifacts/qemu/`, mode 0600.
`--fresh` replaces test identities/NVS/history; without it the old image persists.
After rebuilding, use `--fresh` to run the new firmware. Images and logs are ignored
by Git. The flash directory is locked to prevent concurrent launchers in one tree. Ctrl-C or SIGTERM cleans up the child QEMU processes and hub.
The launcher uses `tcg,thread=single` because this macOS QEMU build crashed during
startup with multithreaded TCG.

`--topology FILE` takes directed links, for example
`{"A":{"B":{"rssi":-90,"snr":7}},"B":{"A":{},"C":{}},"C":{"B":{}}}`.
Missing links block delivery; omitted topology means all-to-all. Empty links default
to -85 dBm/9 dB. `--loss 10 --latency 50 --seed 42` controls percentage loss and
latency in milliseconds. The seed reproduces loss decisions for the same packet
arrival order, not QEMU scheduling. Frequency, bandwidth, SF and CR must match.

UART frames contain `MR`, u8 type, u16 LE body length, body and CRC16-CCITT
(initial 0xffff), u16 LE. Type 1 announces four u32 LE values (frequency Hz,
bandwidth Hz, SF, CR), repeated every simulated second. Type 2 carries a raw TX
packet; type 3 carries RX with two i16 LE RSSI/SNR values in quarter dB before the
packet. TX completion uses estimated LoRa airtime with the current profile and
MeshMesh preamble. There is no collision, CAD, noise, SPI or SX1262 IRQ model.
Real RF timing and hardware compatibility are not validated; simulated time may
run much slower than wall time.

Verified on 12 December 2026: `mesh_check.py` passed with three fresh flash images
and A–B–C links: advert discovery, A→B DM/ACK, A→C DM/ACK with a nonempty relay
path, channel reception on B/C, unique history records, unchanged boot counters,
increasing RX/TX on all nodes, increasing B relay count, and diagnostic_rx=0.
All test processes exited. `t5_qemu`, `t5`, `m9` and `heltec_t114` built successfully.
T114 text/data/bss matched the `f50b522` baseline (698012/2420/233100), with 700432
flash bytes used. No physical device installation or RF validation was performed.

## Combined screen and radio transport

Espressif QEMU `esp-develop-9.2.2-20260417` creates UART2 but comments out
its `serial_hd(2)` connection in [hw/xtensa/esp32s3.c](https://github.com/espressif/qemu/blob/esp-develop-9.2.2-20260417/hw/xtensa/esp32s3.c#L540). The third `-serial` is silent.
`QemuUart` therefore owns Serial1, separates CRC-checked radio input from screen
commands, and locks each complete screen/radio write. `tools/qemu/uart_mux.py`
splits MMSF/MMSJ screen frames and CRC-checked MR radio frames on the host.
UART0 is the console (base port); UART1 is the shared QEMU TCP connection
(base+300), with screen at base+200 and radio at base+100.

```sh
python3 tools/qemu/run_mesh.py --fresh -n 2 --screens --http-base 8765
```

Screens A/B use HTTP ports 8765/8766. The launcher closes bridges, mux sockets,
QEMU and the hub on exit. `run_t5.py` uses the same mux for a single screen.
The default QEMU path remains checkout-relative; override it with `MM_QEMU_BIN`.

Combined transport verification (12 December 2026): `t5_qemu`, `t5` and `heltec_t114`
built successfully. T114 remains 700432 bytes flash / 63336 bytes RAM. A–B–C mesh and
screen smoke were exercised. With two screen-enabled nodes, a DM entered through
screen A's HTTP API and sent by the production UI arrived in B's chat with ACK and
no reboot. B's frame was inspected; PNGs remain under ignored `logs/`. No physical
hardware was tested.

## Native macOS window

On macOS with `swiftc`, launchers open an AppKit window by default:

```sh
python3 tools/qemu/run_t5.py
python3 tools/qemu/run_mesh.py -n 3 --screens
python3 tools/qemu/run_t5.py --viewer browser
```

Both launchers accept `--viewer native|browser`; browser is the default outside macOS
or without swiftc. Each node gets its own window, titled T5 A, T5 B, etc.
`tools/qemu/T5Viewer.swift` is automatically built with `swiftc -O` into the ignored
`artifacts/bin/t5viewer` when missing or outdated. No Xcode project or third-party
libraries are required. The viewer uses screen_bridge's loopback HTTP API for PNGs,
state and input: its `--port` means the **HTTP port**, not the mux screen TCP port.
The bridge remains the sole mux screen client; browser and native clients can coexist.
The viewer retries HTTP requests after disconnects, and the bridge reconnects to its
screen TCP port. The mux also reconnects to UART1 if QEMU restarts on the same TCP port.
The launcher itself ends its session when QEMU exits; launching again opens a new window.

The resizable 960×540 window starts at 1×, preserves aspect ratio and uses nearest-neighbour
scaling. An in-window control area provides Back, Home, Lock and Side hold buttons
with icons and tooltips, Panel/Raw selection and scale buttons. Controls return keyboard
focus to the panel after activation. View menu: 0.5× (⌘−), 1× (⌘0), 2× (⌘+), raw/panel (⌘R).
The window and browser follow the orientation of the active screen or keyboard. You can also rotate the panel left (⌘[) or right (⌘]) in View. Clicks and swipes follow the image. Rotation applies only to this window.
The title shows frame sequence, mode and source average fps, or reconnecting.
Click sends tap, a press lasting at least 0.6 seconds sends hold, and a drag of at least
30 panel pixels sends swipe along its dominant axis. Coordinates account for scale and
letterboxing; gestures are sent on release. Text uses macOS text input, including
Cyrillic and IME composition. Return sends OK, Delete DEL, Escape BACK; arrows navigate.
Input menu: BOOT/back (⌘B), BOOT hold/home (⌘H), side/LOCK (⌘L), side hold (⌘K).
Launcher Ctrl-C/SIGTERM closes its windows and processes. Closing the single run_t5
window also ends that session; closing one mesh window leaves other nodes running.

With a launcher running, test frame reception and a Chats tap without manual input:

```sh
mkdir -p logs
artifacts/bin/t5viewer --port 8765 --title 'T5 selftest' --selftest --frames 2 --dump-png logs/native-t5.png
```

Within 120 seconds, selftest waits for frames, selects the role if needed, returns home,
taps Chats, verifies the threads page and changed PNG, saves it and exits 0.
`--frames` sets the minimum number of distinct frame sequences received; 2 suffices for
this scenario. Binaries and PNGs stay out of Git. This checks HTTP input, not physical
mouse events, keyboard layouts or window appearance. `tools/ui_preview/live.py` remains
a browser simulator; it has no separate `--native` flag yet.

Native viewer verification (12 December 2026): `swiftc -O` and `t5_qemu` build passed;
selftest received frames and confirmed MSG → threads. Repeated `screen_smoke.py` passed
(tap 0.408 s); `mesh_check.py` confirmed adverts, direct/relayed DM with ACK,
channel delivery and no diagnostic injection. The first smoke following selftest hit
the existing asynchronous state/PNG race: state was already home while PNG still showed
threads. A fresh-session repeat passed. Mux reconnect was tested with synthetic UART TCP.
This is emulation, without hardware verification or manual IME/mouse checks.
Two native `run_mesh.py --screens` windows, selftest with the button panel and
window content rendering (`--dump-window logs/native-t5-window.png`) were also checked.
QEMU, viewer and hub processes were stopped afterwards.
