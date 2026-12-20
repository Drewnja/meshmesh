# Power saving

Since 0.4.0 every board uses shared event waits (`src/Power.cpp`) in normal chat, repeater and
room roles. With the screen off, a ready idle radio and no active radar/CSI or diagnostic probes,
the application task waits up to 20 ms instead of polling every 2 ms. A LoRa interrupt notifies
it without waiting for the timeout. Buttons, GPS and USB are serviced between waits. USB/BLE
commands or buttons retain the fast loop for 1 s, allowing Android's 8 s background polling
interval to leave idle time. Transmission and queued sends retain the fast loop.

This blocks a FreeRTOS task, rather than forcibly powering down the CPU. Other tasks and BLE/Wi-Fi
continue running. Actual CPU sleep depends on the core, drivers, USB and peripherals. ESP32 keeps
its existing 80 MHz and repeater/room light sleep under their original conditions. Clock changes
remain forbidden with active Wi-Fi/Bluetooth. Native USB attached to a computer blocks ESP32
light sleep, but does not block task waits. Light-sleep IRQ handling is unchanged.

`status` fields `idle_waits`, `idle_wait_ms` and `idle_radio_events` count task waits, their elapsed
time and LoRa notifications received while waiting. They do not measure current or CPU sleep.
`sleeps`, `sleep_ms` and `slow_ms` remain separate ESP32 counters. A lit screen and active use
retain the fast loop.

Run `python tools/power_check.py --port PORT --peer PEER_PORT`. It temporarily changes only the
screen timeout, checks real advert reception during idle, USB and simulated UI wake-up, then
restores the setting. `nrf52_power_check.py` remains as a compatibility entry point.
`python tools/power_pair_check.py PORT1 PORT2` checks three direct messages and ACKs in each
direction without receiver USB polling until ACK, then restores the original roles. See `verification.md`
for results tied to particular images and remaining limitations.

## Power off

Since 0.8.0 the device can be switched off in software: "Turn off..." in the Settings menu of the
one-button boards, T114 and GAT562 (confirm by holding again or a second OK), the "Turn off" row in the
M9 and T-Deck settings (OK twice), the "Turn off the device" button in the Settings of the web page and the
app, and the USB command `poweroff`. After 1.5 s (the reply leaves; a packet on air gets up to 5 s more)
the firmware flushes delayed writes (contacts, chess, tournaments, the pet, server logins and posts), shows
"Device is off" and how to turn it on for 3 s, puts the transceiver to sleep, turns the screen, GPS and
peripheral supply off and switches off:

| Board | Off | On |
|---|---|---|
| Heltec V4, V3, Wireless Tracker, Vision Master E213, T3-S3, T-LoRa, XIAO S3, T-Deck | ESP32 deep sleep, pin levels held | hold PRG/BOOT (T-Deck: the trackball pressed) for about a second |
| Station G2, ThinkNode M2 | ESP32 deep sleep | RESET: the button is not on an RTC pin and cannot wake it |
| ThinkNode M9 | ESP32 deep sleep | RESET or the power slider: the M9 has no button on a GPIO |
| T-Beam, T-Beam Supreme | the AXP PMU cuts every rail (deep sleep without a PMU) | the board's PWR key |
| GAT562, T114, T096, fakeTec | soft off: the CPU sleeps in System ON waiting for the button, the rest is off | hold the joystick centre / USER (fakeTec: the button on P1.00, without one RESET) until the LED lights (~1 s), then release |

On the ESP32 a short press wakes the board only for a moment: without a 0.7 s hold after the start it goes
back to sleep. RESET always turns it on. The nRF52 does not use System OFF: leaving it is a reset with the
button still held, and the T114 bootloader takes USER held at reset for its Bluetooth OTA update mode
(`HT-n5262-OTA`, no USB). The board stayed there, and a RESET at that moment ended in lost storage
(`verification.md`). So the nRF52 sleeps in System ON (FreeRTOS polls the button every 50 ms, Bluetooth is
silent, the BLE setting is kept) and restarts the ordinary way once the button is released. A switched-off
nRF52 keeps its USB port but does not answer commands. A USB update needs the board on; on the nRF52 the
bootloader is also reachable by a double RESET. On the classic ESP32 (T-Beam, T-LoRa) IRAM is
full and the deep sleep code did not fit: these builds stub out (`src/NoLedc.cpp`) the LEDC calls of
RadioLib's `tone()`, which only AFSK uses. The current while off has not been measured.

**An empty battery (GAT562, T114, since 0.27.0).** Every start writes the settings (the boot counter) into the
storage's first 4 KB page, which also holds its root: the page is erased and written again. A nearly empty cell
sags under the start's load, the board resets between the erase and the write, the page stays blank and the
storage no longer mounts ("No storage"; key, history and settings gone; probably how the T114 lost it on 9 and 20 October: its last writes were from a repeater on battery). Now,
without USB power, the board does not start on a battery below 3.4 V: it goes straight to the soft off without
touching the storage. A running board turns off the ordinary way once the battery stays below 3.3 V for 30 s
(a transmission sags it only for a moment). From that off state it turns on by itself when USB power appears
(charging), or with the button held. On USB power, and without a battery reading (below 2.5 V: no cell),
nothing changes. The thresholds follow LiPo discharge, not measurements of our boards; a reset in the middle
of a write by other means (RESET, a pulled supply) can still damage the storage.
The fakeTec has no such guard (`MM_NO_BATTERY_GUARD`): home-made boards may lack the battery divider, and an
unconnected ADC input could keep the board from starting.

**Heltec V4 discharge (20 December 2026).** The V4 has no protection against deep discharge (V4.3 schematic: only
against reverse polarity), so the firmware provides it (`MM_ESP_GUARD` in `src/Power.cpp`). With the battery below
3.3 V for 30 s the board turns off into deep sleep ("Battery low" screen); holding PRG turns it on, but only with
3.4 V or more (otherwise the LED blinks three times and it sleeps again). Below 3.2 V for 10 s it enters a sleep the
button no longer ends ("Battery empty"). From either, every 15 or 60 minutes it looks at the battery for a moment and
turns on by itself while charging (3.75 V and up); RESET always starts it. Asleep, the screen, GPS, amplifier, radio
and the battery divider (GPIO37) are off. While the board is plugged into a computer the guard does not act. The
divider multiplier is 4.96: Meshtastic's 4.9 × 1.045 read 4.33 V where the CN3165 charger holds 4.20 V ±1 %. The
thresholds follow LiPo discharge; a run-down battery and the sleep current have not been tested.

[EasySkyMesh](https://github.com/IoTThinks/EasySkyMesh/wiki/PowerSaving#3-test-results) informed this
work. RXPS (duty-cycled LoRa reception) and scheduled GPS power cycling are not implemented.
LoRa reception remains continuous. MeshMesh current and battery-life gains are unmeasured;
other firmware's measurements do not establish our results. Community boards need owner testing.

## Firmware 0.19.0 / Android 0.12.0 settings

[Notifications, quick replies, channel priority and retention, periodic time and counting](notifications.md).

## GPS rest and normal-mode light sleep (T5 branch)

M9 and T5 rest their GPS with a set clock, screen off and wardrive stopped: after a stable
fix for 5 seconds or a 5-minute search. Rest lasts 5 minutes, doubling after failed searches
to at most 15 minutes. Screen activity, an unset clock or wardrive wakes it. A previous fix
is held for up to 10 minutes; wardrive requires a fresh fix. On M9 a working IMU with no
acceleration change above 0.04 g between 1-second samples extends rest to at most an hour.
T5 has no IMU and only uses timed rest. `status` exposes `gps_resting`, `gps_held`,
`gps_wakes`, `gps_still_rests`. M9 retains its 9600-baud fallback across GPS wakes; T5 uses
its existing receiver standby/wake commands.

Normal-mode light sleep requires the screen and GPS off, no companion connection,
Wi-Fi/Bluetooth controller or pending transmission. Existing boot, recent-command and
native USB guards remain. A 100 ms timer polls keys; the radio IRQ wakes immediately.
T5 additionally requires the panel task idle. The IRQ critical section and restoration of
`GPIO_INTR_POSEDGE` remain; CPU frequency never changes under Wi-Fi/BT. BLE companion
is kept enabled: a running Bluetooth controller prevents sleep.

The current M9 driver cannot reliably detect USB power, so normal sleep on M9 (and T-Deck)
requires `power usbsleep on` until reboot; `off` cancels it. On T5 this permits sleep on USB
power, while an attached native USB host still prevents it. USB-UART hosts must send CR
and wait about 50 ms before a command: waking bytes can be lost.

This is a code port without hardware validation: current consumption, GPS standby/wake,
fix acquisition, motion detection and radio operation after sleep are unverified (no boards).

Credits: BasOnTech/meshcore-murmur-firmware (MIT), commits
`7b3f09e7874d12f83d3494f13dc16beddf744054`,
`2e238c8466b153fd1e734815857ae2cd25f70a99`,
`5ac36ecd030643367cc543adcd303b0f185af80c`.
