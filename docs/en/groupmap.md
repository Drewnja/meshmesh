# MeshCore group map

On M9, open the map and press **G**. Left and Right cycle channels, **N** pages through objects and **S** requests a sync. Press **+**, choose a type, pan and place points with **OK**. **DEL** undoes a point. Press **D** to finish a line or zone. In review, **N** edits the label and **OK** publishes. On an existing object, **E** opens the editor and **DEL** asks for confirmation.

On T5, open **Map → Group map**. Tap Channel to cycle through joined channels. The initial selection is **Public**. For a closed group, choose a channel with a secret key. Anyone who knows a hashtag can derive its key.

1. Tap Add. Choose Camp, Water, Danger, Meet, Car, Flag, Route or Zone. If there is no map center, first load an area or obtain a position.
2. Tap once per vertex. A second tap moves a pin. Swipe to pan. A route needs two points and a zone three. Adding a thirteenth point simplifies the line while retaining the endpoints. Add intermediate vertices for steps larger than 0.32767° on either axis.
3. Tap Done and optionally enter a name of up to 16 UTF-8 bytes. Check the first coordinates and the destination channel. Only Send queues the object. This feature never broadcasts background GPS fixes.
4. Tap a map icon or list row. The card shows the last editor’s key prefix and time. Edit opens the geometry and then the name. Remove requires confirmation. Retry after a pause if the radio is busy. Check both device clocks.

The device page and app display objects from all channels with their channel names on the next map refresh. M9 draws the selected channel’s geometry. T-Deck marks the first point. nRF52 and stock MeshCore clients show readable chat text. Chat history can retain coordinates after map deletion. Any member can forward them, change or remove an object. **Authors are unauthenticated**. Independently verify information used in safety-critical navigation.

## mm1 format

One ordinary MeshCore channel message. An example with fictional coordinates is `📍 Camp 0.00120,0.00340 Base [mm1:…]`. The icon and space precede Camp, Water, Danger, Meet, Car, Flag, Route, Zone or Delete (codes 0–8). Only pins have a space followed by decimal coordinates with five fractional digits. Next come a space, a possibly empty label, a space and the unpadded Base64url block. At most 134 text bytes even with a 24-byte sender name. The receiver checks the visible text against the binary fields.

| Offset | Little-endian field |
|---|---|
| 0 | uint64 ID, high 32 bits from the creator’s public key prefix, low 32 random |
| 8 | uint32 editor key prefix |
| 12 | uint32 Unix modification time |
| 16 | uint16 version starting at 1 |
| 18 | high nibble type, low nibble point count (0 for deletion) |
| 19 | first latitude and longitude as int32 in 10⁻⁵ degrees, subsequent signed int16 deltas on the same axes |

The key is (channel, ID). The larger (version, editor) pair wins. Repeats are ignored. Objects expire 24 hours after the last edit, tombstones last an extra 10 minutes. Packets more than 5 minutes ahead are rejected. ESP32 stores up to 64 records including tombstones. New objects are skipped at capacity. After a two-second delay the device saves a CRC32 snapshot using a temporary LittleFS file and rename. Without storage the changes stay in RAM.

Sync sends `📍 Map sync [mm1?]`. After publishing or requesting sync, a node may respond on the last such channel until reboot, including other members’ objects and tombstones. The initial delay is 5–20 seconds, then one object every 30 seconds. Requests are accepted at most once per 15 minutes. Manual transmissions are spaced at least 12 seconds apart. Channel messages have no ACK. Loss, simultaneous responses or full storage can leave replicas inconsistent. For larger groups choose a dedicated channel with infrequent changes.

## Checks

`groupmap` and `groupmap 4` read pages of four objects (next is 0 at the end). HTTP and app use `GET /api/groupmap?from=0`. The ESP32 console accepts `groupmap {"channel":0,"kind":0,"lat":120,"lon":340,"label":"Base"}` (index 0 is Public), then the same channel and an id string with label or delete=true. Use sync=true to request a refresh.

```sh
c++ -std=c++17 -Iinclude -Ilib/MeshProtocol tests/groupmap_test.cpp src/GroupMap.cpp -o /tmp/groupmap && /tmp/groupmap
.venv/bin/pio run -e t5_qemu
python3 tools/qemu/groupmap_check.py --base-port 22400
tools/ui_preview/build.sh t5 artifacts/groupmap 'ru en'
```
