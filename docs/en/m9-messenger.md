# ThinkNode M9 chats and maps

Press **M** on the home screen to toggle device sound. A crossed-out bell in the status bar means sound is off. The choice survives a restart. Popups and per-chat notification rules stay unchanged. A yellow battery means battery saver is active.

In the melody list **I / O** adjust the buzzer level from 10% to 100% and preview the highlighted tone. The level is saved independently of the chosen melody and the **M** mute switch. PWM levels are approximate. Press **O** again at 100% to select **MAX**. This mode drives all audible notes at full level and shifts low melodies up by whole octaves toward the 4 kHz buzzer resonance. Press **I** to restore the original pitch and dynamics.

In **Settings → Melodies**, press **W** to jump to Whoosh 6.6.7. Use **←/→** to page through the bank, **Space** to preview or stop and **OK** to choose. 000 is silent. Pitches follow the supplied notes and timings match the WAV files. These presets are read-only. The ten original RTTTL presets and eight user slots keep their IDs.

## My profile

The My profile tile appears at the end of the home screen. It shows the device name and full MeshCore public key. Press **OK** to show the QR code. On the other phone, open the contact QR scanner in MeshCore One, check the name and key, then confirm. Press **Back** to return to the profile.

The `meshcore://contact/add` link contains only the name, public key and node type. It omits location, channel keys and the private key. Showing the code sends no radio advertisement.

On the device web page, open **Nodes → Add contact by link**, paste a MeshCore contact link, check the name, role and public key, then press **Add**. Existing contacts open without being imported again. The search boxes filter the node list and chats, including messages loaded in the browser.

Start typing in Chats, Contacts or Nodes. Press **/** or Space first to search for a word starting with a shortcut key (**C** in Chats, **F/P** in Contacts and Nodes). Try **mayak** for **Маяк**. In Melodies press **/** to search by name or number. Back closes the search.

## Notification shade

Press the single speech bubble below and to the left of the D-pad to toggle the shade in any app while unlocked. **N** also opens it on Home. Double-tap space to switch input languages. Press **@** (Sym + P) on Home for diagnostics.

The top banner shows the author, conversation and text. Press the double bubble **MSG** while it is visible to open the message. Banners stay hidden when locked. Turning off popups still lets you review notifications in the shade.

To connect from home, select the connected Wi-Fi tile in the shade and hold **OK**. The network card shows the web address and password. Use HTTP on a trusted network. The address can change with the network and the password changes on reboot.

- **Up / Down** move between tiles, brightness and messages. Select a tile with **Left / Right**, toggle it with **OK** or hold **OK** to open its settings. On the brightness bar use **Left / Right** to adjust the backlight.
- **OK** expands a stack. On an individual alert it opens the chat.
- **Left** offers an eight-hour or permanent mute for the chat or entire channel. Restore alerts on the chat card.
- **Right** dismisses the selected alert or a whole collapsed stack. The shade holds 64 messages. At boot it silently restores unread messages from active history using the same chat rules as the badge. Dismissed alerts can return on reboot if the chat is still unread. Messages and read receipts stay intact.

## Home screen

Hold **OK** on an icon on the home screen or inside a folder. The header, grid and labels stay in place. Icons start to wiggle and the selected icon follows the arrow keys immediately. Press **OK** to drop it or pick up another one. **Home** saves changes and exits editing.

- **D** asks whether to hide the icon. **OK** confirms and **Back** cancels. Hiding an app preserves its data.
- **H** shows hidden apps. By default these are Quick Send and Quick Counter. Select a hidden icon and press **D** to restore it.
- **F** opens a folder so you can rearrange the icons inside. **R** offers to restore the default order and remove custom folders.

## Advanced settings

Open **Settings → Advanced settings**. From the first settings row press **↑** twice, then **OK**.

- **Advanced display settings** offers panel controls and four animation tests. **Back** stops a test. Press it again to return to Advanced settings.
- **Advanced SD card settings** lets you limit the read clock and test writing with readback verification.
- **[Wi-Fi speed test](m9-speed.md)** measures downloads from the internet or a computer on your LAN.
- **Device resources** shows memory, CPU frequency and a chart. Press **←/→** to switch pages.

Chats combines direct conversations and joined channels, newest visible message first. Sent messages count too. Empty channels follow, with Add a channel at the bottom. Before clock sync the list uses local message order. The list uses the 64 recent messages in memory. Search also covers the SD archive.

Press **/** in the chat list to search names and history. Latin input also matches transliterated Cyrillic text. Press **OK** to open a result in context.

Press **OK** with an empty composer to open a channel or contact card. Settings inherits channel and device rules. Choose all notifications, mentions only, mute, or a pause of 2, 6, 8 or 24 hours. A pause requires a clock and restores the previous mode when it expires. Rules live in LittleFS on the device. Phone notifications are independent. Individual chats retain their unread counts.

Press **Up** to select a message. **Up/Down** scroll through long text before moving to the next message. **Back** returns to the latest messages. Arrivals stay unread while you browse history.

**OK** opens details including time, route and available RSSI and SNR. For an incoming message, **Left/Right** choose an emoji and **OK** queues the reaction immediately. **R** prepares a quoted reply. Channels and direct chats use the [MeshCore One text format](https://github.com/Avi0n/MeshCoreOne/blob/main/docs/Reactions.md). Reaction counts appear below the message. M9 saves the sender timestamp to match reactions to new outgoing messages. Older outgoing records lack this field. Room posts and self-reactions are unsupported.

The **folded map** key on the right below the display opens the selected message’s route, or the latest one without a selection. **Up/Down** browse hops including unknown hashes, ambiguous matches and nodes without positions. When at least one other node has coordinates, **OK** switches between the diagram and map. Dashes mark gaps in the route. **N/P** cycle through located stops and **F** fits the route. **Back** returns to chat.

In a draft, **Left/Right** move the cursor. **Right** at the end toggles the last letter’s case. Double space switches layouts. Type `:fire:` for 🔥. After `@` and a name prefix, the advert key completes the first matching name.

On the map, **I** zooms out and **O** zooms in without Sym. Arrows pan. **M** opens tools, **W** opens connections, **P** cycles located nodes and **G** opens the [group map](groupmap.md). Saving a view requires all visible tiles on SD. Press **A** for the radio atlas and **OK** to pick points. The current position supplies the start when available. Press **A** or **B** to pick again. Arrows select an antenna, **I/O** or **−/+** adjust height and **OK** switches between profile and map. Predictions require [elevation tiles](maps-format.md). RX points show independent Wardrive observations.

In MeshGazette, **C** selects channels. **Left/Right** browse up to seven local editions. **Up/Down** select stories or network statistics. **OK** opens the original message if it remains in history.

## Files on microSD

Open **Files** in the launcher to browse the SD root. Existing uploads remain in `/Files`. A lock marks protected entries. Maps and system directories are protected against edits. On the device you can view the active chat log at `/meshmesh/history.jsonl`, MMT1 tiles and area manifests. USB and LAN still restrict reads under `/meshmesh`. Enabling sharing grants access to ordinary files across the card.

Press **S** for usage by category and **R** to rescan. The background scan reads metadata up to 32 levels deep. An exclamation mark indicates skipped entries. SD usage includes cluster rounding and directories. The web file manager shows the same breakdown and a plain text preview of the first 3072 bytes.

Over Wi-Fi, M9 caches tiles viewed on the device under `/meshmesh/maps`. Save view bookmarks cached tiles. To prepare a region, use the map area builder in the main web interface or app and select device SD.

- **Up/Down** select an entry. **OK** opens a folder or previews a file. **Back** closes the current dialog or returns to the parent folder.
- **N** creates a folder, **M** opens actions and **R** refreshes the list. Deletion defaults to Cancel. Only files and empty folders can be deleted.
- **W** opens network access. When Wi-Fi is off, **OK** opens Connections. Join a home Wi-Fi network or enable the M9 access point. Go back and press **OK** to turn sharing on. On a computer on the same network open the displayed address ending in `/files` and enter the password shown on M9. On the M9 access point the URL is `http://192.168.4.1/files`.
- The page supports drag and drop, multi-file upload and download. Use a trusted network because HTTP traffic is unencrypted. If both Wi-Fi interfaces are active, both serve the page. **W → OK** turns off sharing. Sharing also ends on reboot, loss of both Wi-Fi interfaces or after 15 minutes without requests.

For USB, open Files on the unlocked M9. Wi-Fi can stay off. Device paths start with `/` at the SD root.

```sh
.venv/bin/python tools/m9_files.py ls
.venv/bin/python tools/m9_files.py put notes.txt /notes.txt
.venv/bin/python tools/m9_files.py get /notes.txt copy.txt
```

Transfers are limited to 64 MiB per file. Listings use pages of 12 with a 1024-entry scan limit. Names allow 96 bytes and paths 240 bytes of UTF-8. Existing files are never overwritten. Only one upload runs at a time and the final name is assigned on completion. Uploads expire after 30 seconds without data. Power loss during a write can leave a hidden temporary file on the card.

## Map and radio

- I/O zoom out and in. V selects OSM, night and monochrome palettes, Yandex or the SD library. Set the Yandex key over USB with `tiles yandex <key>`. Keep this command out of logs. Each Yandex style uses its own SD cache for up to 30 days. D checks cached tiles and downloads missing ones for the selected square.
- D selects a square. Pan with arrows, resize with I/O and set maximum zoom with Z/X. OK starts the Wi-Fi download, BACK keeps it running and DEL cancels. M9 requests OSM geometry from Overpass and renders up to 400 tiles locally. Responses are limited to 1.5 MiB. Reduce the square in dense areas. Cancellation can leave unlisted files. The elevation profile fetches missing data over Wi-Fi and caches it on SD.
- P enables node selection with arrows. OK opens details. Management accesses remote repeater or room commands. In Trace Path, OK adds a repeater, U removes the last one, T sends and H shows SNR. F opens separate flood discovery. Press OK to send.
- H on the map toggles Live Map. It replays local packet log events with illustrative timing. Unknown positions break the line.

### Repeater communication

In Management, **1/3** indicates the current attempt. The M9 makes up to three attempts for login, status, trace and path discovery, including the initial request. The response timer starts when transmission finishes. The final login or status attempt uses flood to bypass a stale route. Administrative commands never retry automatically.

After three unanswered login attempts the M9 checks repeater reachability separately with a trace. A successful trace still requires a server reply to confirm login. A trace from the node card preserves one- and two-byte hashes. For a saved route with three-byte intermediate hashes, select repeaters manually in Trace Path.

The USB command `remote` reports `login_tries`, `status_tries`, and the trace fields `tries` and `elapsed_ms`. In `status`, `radio_tx_rx_us` and `radio_tx_rx_max_us` report the latest and maximum time in microseconds from the transmit completion interrupt to a successful receiver restart. The `radio_deaf_long` counter tracks delays over 100 ms after receive or transmit events. The `radio_rx_restart_errors` counter tracks failed receiver restarts.

## Navigation and files

To calibrate, keep the unit flat and turn it slowly through a full circle. When the ring fills, press OK. BACK retains the old calibration.

Files displays PNG, baseline JPEG, the first GIF frame, non-RLE BMP, PGM/PPM, QOI and MMT1 up to 4 MiB. I/O zoom. In text, arrows scroll lines and pages, T/E jump to the beginning and end, and H toggles hex. The index covers up to 65,536 lines. Secret masking is heuristic.

## Contacts and offline maps

Press C in Chats to list people without repeaters or rooms. OK opens a direct chat and Right shows details. Use arrows to navigate the action grid. Receiving an advert adds a contact. ADV in Contacts announces your node. ADV in Chats marks messages as read.

Selecting a Trace Path hop centers the map when its position is known. Offline, Yandex reads its own cache. OSM checks the SD cache first, then saved regions at the same zoom. On Overpass failures the area request can reach maps.vk.com, overpass.private.coffee and overpass-api.de. Use D to download OSM for permanent offline use.

D checks all requested zoom levels on SD. Fully cached squares can be added to the library without Wi-Fi. If OSM tiles are missing, M9 requests geometry for the full area from Overpass.

### Map tile sources

The top of the M9 map shows progress for tiles at the requested zoom. For example, `SD+Wi-Fi 3/6` means that three out of six tiles are ready and both sources are in use. Scaled placeholders from adjacent zoom levels do not count as ready.

The bottom shows where visible tiles came from. **RAM** indicates tiles already in memory, **SD** indicates local reads and **Wi-Fi** indicates network downloads. A downloaded tile keeps its Wi-Fi label after being cached on SD until the view changes. Press **M** for the most recent SD and network timings. The separate SD fraction counts tiles already saved on the card. NTP indicates that HTTPS is waiting for the clock.

Use `map perf` over USB. The `sd_ms` and `net_ms` values measure the last successful tile read or download until ready in memory. The `http_ms` and `png_ms` values refer to the latest tile request, including failures. The `first_ms` and `full_ms` values appear when the first exact tile and the full set are drawn on the canvas. They include queue and redraw delays up to LCD transfer. Timing restarts when the tile set changes. This command skips SD space queries and omits coordinates, URLs and keys.

By default M9 reads the SD card at 20 MHz. With Auto or 26.7 MHz selected, it switches the card to High Speed mode (CMD6) and compares the same sectors with a 20 MHz reference, first at 40 MHz, then at 26.7. Some cards accept this mode but return no valid data in it at any clock. M9 then returns the card to its default mode with CMD6 or by restarting the card itself, without remounting it or losing open files, and reads at 20 MHz. The card is remembered, and the mode is not tried again at startup. To repeat the check, select Auto again. Every block is checked by CRC. A failed read is repeated in full at the next lower clock, down to 4 MHz, and the clock stays lowered until the next check. A bad sector reported by the card itself does not lower the clock. Writes never run above 20 MHz, and a card without CRC support works at 4 MHz only. The display clock stays unchanged.

A 192 KB sector cache in PSRAM speeds up file lookups in tile folders. Writes drop the sectors they touch. In `map perf`, `sd_hz` is the actual SPI clock of the last data read, `sd_read_hz` and `sd_write_hz` are the clocks of the next operations, `sd_hs` is High Speed mode, `sd_errors` counts lowered clocks since the last check, and `sd_hits` and `sd_misses` describe the cache.

**Settings → Advanced settings → Advanced SD card settings.** Read clock sets the limit: Auto (up to 40 MHz), 26.7, 20 or 4 MHz (4 MHz slows writes too). **OK** checks the card at the new clock and saves the choice. Speed test writes one new `meshmesh-sdtest-*.tmp` file of up to 4 MB, reads it at the working clock, reads it again at the safe clock and compares every byte. Speeds count card transfer time only, with 1 MB = 1,000,000 bytes. Check also includes the comparison itself. **BACK** or **OK** stops the test. The file is removed after the test, a stop or an error. After a power cut M9 removes it at the next start with the same card, once the number inside matches. No new test starts on that card until the old file is gone. The test opens no other files. If the card returns wrong data, the read limit drops to 20 MHz at once and is saved. If the data is wrong at 20 MHz too, reads and writes move to 4 MHz. Read clock can raise it again after a new check.

To check over USB, run `python3 tools/m9_sd_check.py`. By default it only reads: 1.5 MB of sectors are compared at 20 MHz and at the working clock. `--write` adds the file test. Only numbers leave the device. Firmware commands: `map sd`, `map sd test`, `map sd bench`, `map sd stop`, `map sd speed auto|26|20|4`. In the `map sd` reply, `hs_trial` is the result of the latest High Speed trial, `hs_ms` its duration, `hs_reads` the card's answer at each clock (`r1` and `token` are the bytes received), and `rollbacks` counts exits from the mode during operation.

Checks without a device: `bash tests/m9sd_host/run.sh` (the driver with a simulated card and a noisy bus, clock selection, the file test) and `M9_SD_CHECK=1 bash tools/ui_preview/build.sh m9 OUT` (the screen). Speeds shown in the preview are made up. On the device, 20 MHz has been checked: the 4 MB file test passed. The card in that device accepted High Speed but could no longer be read, even at 4 MHz. On M9 firmware `575a7be`, recovery to 20 MHz took 100 ms. Two sector comparisons and a 4 MiB file test passed immediately afterwards. Reads at 40 MHz have not been confirmed on a real card.

## Start-up screen

Five mesh nodes form the letter M. Light runs along it as start-up stages finish, and stops if start-up stops. The start-up code draws the frames between its stages: the screen, SD card and LoRa share one SPI bus, so there is no second task and no wait for the picture. The backlight turns on with the first finished frame. A five-note melody plays for 0.6 s at power-on. It stays silent when muted and on software restarts.

The code is `src/BootSplash.cpp`. Run `python3 tests/m9splash_host/bake.py` on the host to build the background and 24 pixel deltas. The device decompresses them once and frees the temporary buffer before entering the UI. Stages are marked by `splash::step` in `src/Hardware.cpp` and `src/main.cpp`. To check without a board, run `sh tests/m9splash_host/run.sh`. With a folder argument it also saves frames and a GIF of a made-up start-up. On the device, the `SPLASH` line in the USB log gives frame times.

## Lock and power

Press ▼ to lock. In full motion mode a wave of light spreads from the lock. The backlight fades to minimum over 1.7 seconds and holds there for 0.2 seconds before sleep. On wake the M9 replaces the frame before raising brightness over 120 ms.

In **Settings → Battery saver**, use the arrows to choose on, off or a threshold between 10% and 50%, then press **OK**. The default is 20%. Five consecutive low readings enable the saver. Recovery takes 60 readings at least ten percentage points above the threshold. The battery estimate depends on voltage under load.

After four idle seconds the saver dims to 40% of the selected brightness. It caps the screen timeout at 15 seconds and respects a disabled timeout. Press a key to restore brightness. The UI draws at most 10 frames per second and the panel scans at 40 Hz. Page transitions, scrolling inertia, card motion and animated map movement stop. Backlight fades remain smooth. Leaving saver mode restores the selected panel rate and animation settings. LoRa, Wi-Fi, BLE and GPS retain their settings. See [Melodies](m9-tones.md) for sounds.

## Saved nodes and archive

**Nodes** combines active contacts and catalogue entries. Press **←/→** to switch between all nodes, people, repeaters, rooms and favorites. Press **C** in **Chats** to go straight to people. The catalogue holds up to 4096 nodes on SD or 512 in internal storage without a card.

Press **F** on a row or node card to toggle the gold star. From All, press **←** once to see favorites. Stars belong to the local catalogue and protect nodes from automatic catalogue eviction. They do not occupy extra companion slots. The list keeps your selection as announcements arrive. Reopen Contacts to see the latest arrivals at the top.

Viewing a card or conversation leaves the standard 100-entry companion table intact. M9 also uses people and rooms from the loaded catalogue to receive and send direct messages. Packet handling uses memory, and SD preserves the catalogue across boots. Sending via a short companion prefix requires an unambiguous match. Repeater management, games and some other actions still need a main table slot. Use **To contacts** to add a node manually. When full, M9 can replace an unused repeater whose key and route are safely stored. The catalogue cannot retain routes longer than 24 bytes. Messages without a route use flood.

Press **/** in **Chats**. Search shows recent matches immediately, then checks the SD archive eight records at a time. Search by text or name, including transliteration. Each chat is scanned newest first. Left channels and reaction records are skipped. The ellipsis means scanning is in progress. A **+** beside the count means you can scroll down past the last row for more results. **SD !** indicates incomplete archive results. **OK** opens the matching message in context. Press **Back** to return to recent messages and again to return to the results.

Scroll up past recent messages to load older ones. **SD** indicates the archive position. **Back** returns to the latest messages. RAM holds 64 recent records and a window of up to 64 archived records while open. The background import can recover only records still in the old logs.

The SD card holds the catalogue in `/meshmesh/nodes.bin` and chats in `/meshmesh/history/*.mha` at 512 bytes per message. These are plaintext private data. The web file manager blocks access. Without SD, internal storage buffers messages until full. Check `archive_sd`, `archive_spooled`, `archive_full`, `archive_dropped` and `archive_set_aside` in `status`. The last counter tracks damaged files retained separately for recovery.

Over MeshMesh USB or BLE, `archive chats` lists conversations. `archive ALL - 64` gives up to 64 recent Public messages. Substitute a chat ID for ALL and the previous response's `first` for the dash until it reaches zero. See [MeshCore One support](companion.md) for client protocol limits.

To export the whole archive to a computer over one BLE connection, run `.venv/bin/python tools/ble_device.py --node NAME --output backups/m9-history.jsonl archive-export` with part of your M9 name. Each JSON line contains the chat ID and a message with its direction. A missing record leaves the previous export intact. Conversations follow catalogue order and messages run oldest to newest within each chat. Messages arriving after the catalogue read are included next time. MeshCore One does not automatically import this file.

## Normal operation and battery use

With the screen lit and battery saver off, M9 waits on settled pages until the next keyboard poll (up to 15 ms, or 7 ms when online). This also works with a connected phone. A LoRa interrupt or a BLE command ends the wait. Animations, BLE transfers, ringtone playback and compass calibration retain the fast loop. Brightness and panel refresh settings stay unchanged.

The launcher, folders and static lock screen check visible data once a second and skip unchanged redraws. Input and radio events are handled independently. Low-battery saver has its own settings.

Open the launcher with saver off and a screen timeout longer than the test. Run `python tools/power_check.py --port PORT --normal 15`. The script leaves the board alone between two snapshots and reports changes in wait, wake, packet, redraw and skipped-update counters. The initial USB command briefly speeds up the loop. Counters do not measure current or CPU sleep time.

## Wardrive

[Trips, coverage and antenna comparison](wardrive.md). To publish over home Wi-Fi, select MeshCoreTel before recording. Upload requires separate confirmation.
