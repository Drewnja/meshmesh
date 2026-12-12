# T5 under Espressif QEMU: feasibility spike

Tested on macOS arm64 on 12 December 2026. **T5 firmware reaches its main loop and accepts the normal UART0
commands under ESP32-S3 QEMU with peripheral initialization skipped.** OPI PSRAM works. Normal hardware
initialization waits inside `paper::begin()` / FastEPD. This checks CPU/partial SoC emulation, not T5 hardware.
Display, touch, LoRa, Wi-Fi and BLE do not work in this experiment.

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

## Virtual mesh in QEMU

`t5_qemu` uses a paravirtual packet radio on UART1 (the second `-serial`), keeping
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
