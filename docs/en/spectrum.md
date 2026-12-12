# Spectrum analyser

ESP32 only: the Spectrum tile on M9, T-Deck and T5; USB/BLE commands on other ESP32 boards.
Excluded from nRF52 builds. This measures instantaneous RSSI and is not a calibrated instrument.
The single transceiver cannot receive mesh messages while scanning. Repeater and room modes
never lend it; pending transmissions and network searches take priority when acquiring it.
Leaving, pausing, locking or turning off the screen restores the MeshCore radio settings.

Left/right moves the cursor; up/down changes the span; OK pauses; DEL clears peak hold;
W toggles the waterfall. Mesh span: 863–870 MHz (or ±3.5 MHz around a frequency outside
that band), 25 kHz steps, 62.5 kHz measurement bandwidth. Full span: 150–960 MHz,
1 MHz steps, 500 kHz bandwidth. The antenna and hardware filtering limit useful coverage.
Short packets appear only when their frequency is being measured.

`spectrum` returns state JSON; `spectrum start|stop` controls scanning;
`spectrum mesh|full` selects the span. Scanning pauses while the screen is off.
Each loop yields after roughly 5 ms of measurements (one point can extend the slice).
LR1110 uses XOSC standby, a 1 ms settling delay and three readings 200 μs apart.
SX1262 reads `getRSSI(false)` with the same delays; settling time, accuracy, usable span
and sweep speed have not been measured on SX1262. No boards are available for validation.

T5 retains the M9 ×2 layout: waterfall frames use `Hint::Gray` (4 bpp, full refresh with
clearing); trace-only frames use the ordinary monochrome UI policy. Real-panel operation
has not been verified and frequent flashing is possible.

Credits: port of MIT-licensed BasOnTech/meshcore-murmur-firmware,
commit `88ed33fb37ce52582bdbb8fc56e45993acc6979e`; original LR1110 implementation by BasOnTech / Claude.
