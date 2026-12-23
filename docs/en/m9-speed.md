# M9 Wi-Fi speed test

**Settings → Advanced settings → Wi-Fi speed test** measures downloads, either from the internet over HTTPS or from a PC on the same network over HTTP. A test starts only when you press **OK** on this screen. Upload speed is not measured.

## Controls

- **←/→** selects the server: Cloudflare, Selectel, Hetzner or **PC on this network**.
- **OK** starts and stops a test. Without Wi-Fi it opens the network list, and **Back** returns to the test.
- **E** edits the PC address. Digits work without Sym: W is 1, E 2, R 3, S 4, D 5, F 6, Z 7, X 8 and C 9. The 0 key is separate. Space or M enters a dot, H a colon.
- **Back** stops a running test. Press it again to close the screen. Leaving the screen or locking the device also stops the test.

During a test the large number is the speed over the last second. At the end it is the average for the whole download. **Peak** is the best second. **Answer** is the time from the request to the response headers, not a ping. **Streams** is the number of connections. Each graph column covers 0.25 s and the dashed line marks the average. The signal level is the access point's RSSI. Speeds count payload only, in millions of bits per second, without TCP, TLS or Wi-Fi headers.

## Limits

- A download runs for up to 10 s and up to 25 MB from the internet or 40 MB from a PC, whichever comes first. A few hundred kilobytes beyond the limit may already be in transit.
- The result shows how fast the M9 receives data, not the speed of your internet plan. The Arduino core has a 5,760-byte TCP window per connection, which caps one connection at 5760 × 8 / RTT, or 2.3 Mbit/s with a 20 ms RTT. The test opens 3 HTTPS or 4 HTTP connections. With less than 16 KB of free internal RAM it opens fewer extra connections, which may lower the result.
- BLE traffic and Wi-Fi modem sleep reduce the speed. Modem sleep must stay on because the ESP32-S3 restarted without it when BLE was active (see `AGENTS.md`).
- Certificate validation needs the date, so the HTTPS test does not start until the clock is set. Validation cannot be turned off, and redirects are not followed.
- The server sees your network's public IP address and `User-Agent: MeshMesh/<version> (speed test)`. Settings, keys and location are not sent.

## Testing against a PC

```sh
python3 tools/m9_speed.py
```

Only Python 3 is required. The tool prints the PC's local address to enter on the M9. Port 8765 can be omitted. It answers only `GET /speed?bytes=N` with random data from memory, opens no files, accepts only local clients and stops after 30 minutes (`--minutes`). Use `--bind` and `--port` to change the address and port. If the M9 gets no answer, check that the PC is on the same network, that its firewall allows incoming connections to Python and that client isolation is off on the access point. Connect the PC to the router by cable if possible. Otherwise the data crosses the same radio channel twice.

The M9 accepts private IPv4 addresses only (10/8, 172.16/12, 192.168/16, 169.254/16). The connection is unencrypted and carries random data.

## Implementation

`include/M9Speed.h` holds the meter, response parser and download loop. `src/M9Speed.cpp` opens the connections and `src/UiM9Speed.inc` draws the screen. Measurement runs on core 0 in the `internet` task that also downloads map tiles. TLS memory comes from PSRAM, and map downloads wait until the test ends. The loop serving LoRa and the screen only reads a copy of the report. The task regularly yields to IDLE to avoid triggering the 5 s watchdog. A stop takes effect at once during the download. DNS, connection and TLS setup must first finish or time out (up to 6 s for TCP and 10 s for TLS). If the access point or radar takes over Wi-Fi, the test ends with an error.

Read the last result over USB with `internet speed` (read-only JSON).

## Verification

- `bash tests/m9speed_host/run.sh` checks the meter, HTTP responses, addresses, dropped connections, stopping, the PC tool and a loopback download from it.
- `M9_SPEED_CHECK=1 bash tools/ui_preview/build.sh m9 OUT` runs the screen scenario in `scenario_speed.inc` with a simulated network.

On 23 December 2026 the certificates of all three servers were validated from a PC over TLS 1.2 using the roots in `include/RootCerts.h`. On M9 firmware `575a7be`, three HTTPS connections to Cloudflare averaged 2.82 Mbit/s over 10 s. The lowest sampled free internal RAM was 118,924 bytes. BLE transfers and ACK delivery under load remain untested.
