# MeshCore apps (companion protocol)

Starting with this version, the stock MeshCore apps can connect to a board running MeshMesh: MeshCore,
MeshCore Open and other clients of the companion protocol, for example the `meshcore` Python library.
The app works with the board's own chats, contacts and channels. Chess, the pet, the dice, maps and
the radar stay in the MeshMesh app, on the web page and on the screen.

## Connecting

The board advertises Nordic UART (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`)
and the name `MeshCore-<name> XXXX`. The suffix contains the first four hex digits
of the node key. M9 includes TX power in the scan response, leaving 12 UTF-8 bytes
for the name. Other boards allow 15 bytes. The mesh name stays unchanged.
For MeshCore One discovery, M9 omits the `MM` manufacturer marker. Older MeshMesh
apps that only look for this marker and the private service need an update.
The updated app checks for service `7a9e0001-…` after connecting. Only one phone
can connect at a time.

Pairing is protected by the same PIN shown on the screen. The `MeshCore-…` name is shown in "Connections"
on the screen and on the web page. The radar counts Bluetooth devices named `MeshCore-` and `MeshMesh ` as
mesh nodes.

The same protocol works over USB, as on the stock firmware: the byte `<`, a 2-byte length (low byte
first), then the frame; replies come as `>`, the length, the frame. Text USB commands keep working.
The first text command closes the link with the app, so frames never mix with text.

## What works

Protocol version 10 (`examples/companion_radio` of MeshCore companion-v1.17.1), code in `src/Companion.inc`.

- Device and node information: name, key, radio parameters, power.
- Contacts: the list (also only those changed since a given mark), lookup by key, adding, editing,
  removing, path reset, exporting and importing a contact card, sending a contact's card to nearby nodes.
- Direct messages. The app retries on its own; the board makes one attempt per request. A retry of
  the same message does not add a new history row. The delivery acknowledgement (ACK) reaches the app
  as on the stock firmware, also after its timeout has passed.
- Channels: the list by number, joining by key or hashtag, leaving. Public stays first.
- Receiving: direct and channel messages wait for the app in a queue (12 frames, in RAM). When it
  overflows, old channel messages go first. Messages appear on the screen as usual. On the M9 the queue is
  larger and survives a restart, see below.
- Node advert (flooded or zero-hop), time (read and set), name, radio parameters, power, relaying,
  path hash size (since 0.11.0, `CMD_SET_PATH_HASH_MODE`: mode 0–2 = 1–3 bytes; the same setting as
  “Path hash size” on the board), battery and storage, core, radio and packet statistics, restart.
- Messages sent from the app are kept in the board's history and shown on the screen and the web page.
- Since 0.10.0, MeshCore repeaters and rooms (stock ones and MeshMesh in a server mode): login with a
  password (admin, member, guest), CLI commands and their replies, status, telemetry and binary requests
  (neighbours, access list), anonymous requests, room posts with ACK and the room's posts (signed messages
  with their author), connection check and logout. CLI replies and room posts reach the app only: the
  screen and the web page do not show them yet.
- Since 0.10.0, path trace through given repeaters (hashes and the SNR of each hop) and path discovery to
  a node (a flooded telemetry request; both paths go to the app and are not stored as the route). The
  board's own telemetry is its battery voltage.
- Since 0.15.0, regions (`docs/en/regions.md`): the default region (`CMD_SET_DEFAULT_FLOOD_SCOPE` 63,
  `CMD_GET_DEFAULT_FLOOD_SCOPE` 64; the same "Region" as in the board's radio settings), the session region
  (`CMD_SET_FLOOD_SCOPE_KEY` 54: a key, a reset or the "unscoped" flag; it holds while the app is connected) and
  zero-hop control packets (`CMD_SEND_CONTROL_DATA` 55, answers as `PUSH_CODE_CONTROL_DATA` 0x8E) for the app's
  region search.

The clock. A repeater or room drops a request whose time is not newer than the client's previous one
(replay protection). The official apps set the board's clock when they connect; if the clock is not set
and the app has already sent a message with its own time, the board's next requests are refused until
the clock is set. The room's "read up to" mark is kept on the board only until a restart: after it the
room may send past posts again.

Input limits are those of the screen: radio parameters within MeshMesh settings (863–870 MHz,
BW 62.5/125/250/500 kHz), the name up to 24 bytes of UTF-8, a channel name by the rules of `docs/channels.md`.

## M9: history and contacts on connect

Compared with the sources of MeshCore One (commit `afbd9d9a`) and stock MeshCore (`0ec90837`); the code is in
`src/Companion.inc` and `include/CompanionQueue.h`. After connecting, the app reads contacts and channels, then takes the
message queue.

- The queue holds up to 256 frames in `/meshmesh/app.queue` (LittleFS, written about 2 s after a change). Messages
  received without the phone arrive even after a restart. CLI replies are not written to storage: they may hold passwords.
- MeshCore One also gets what was written on the M9: channel messages once they are on air, room posts once the room
  confirmed them. Nothing is transmitted again, and what the app wrote is not returned to it.
- Direct messages written on the M9 do not appear in MeshCore One over standard BLE. A direct message frame carries only the sender's key,
  and the app stores it as incoming from that contact. Neither protocol version 10 nor 14 has a "sent from the device"
  frame, and our message must not pass for one from the other person. This needs support in the app.
- The app shows an own channel message as incoming under the node's name: it counts as unread and may notify. An own room
  post is shown as outgoing.
- A frame counts as received when the app asks for the next one. If the link drops before that, MeshCore One gets it again
  and discards the repeat. Other clients do not recognise repeats, so they get each frame once, as from the stock firmware,
  and do not get what was written on the M9. The app is recognised by the name `MeshC` in `CMD_APP_START`.
- On its first connection MeshCore One gets, once, the messages received earlier that the board has in memory (up to the
  last 64 rows). A message deleted in the app may come back then. Stock MeshCore One does not request the SD archive.
- The first contact list after a restart is complete, later ones hold only the changes. Removing a contact in the app keeps
  the node in the M9 catalogue and on its map.
- A channel message from the app goes on air with the app's time, so that the app recognises repeats by repeaters.

## M9 outgoing direct messages

**Stock MeshCore One.** First pair the M9 in the app so the device is known. Disconnect from the M9. On a Bluetooth-enabled computer run

```sh
.venv/bin/python tools/ble_device.py --node NAME --output backups/m9-direct.mc1backup mc1-export
```

Use a unique part of the node name and a fresh filename. Transfer the file privately to the phone. While disconnected, open backup and restore in MeshCore One settings, select import and review the summary. The app matches the device and contacts by public key. Importing the same file again does not duplicate its messages.

The file contains incoming and outgoing DMs in the SD archive for the current identity with known contact keys. Channels, rooms, queued sends and messages sent from the app are excluded. Imported messages are marked read. The file contains unencrypted names, public keys and text, created with mode 0600. It excludes private keys, the actual PIN and network settings. Keep a separate full phone backup. The computer needs memory for the export. Import limits are 50 MiB compressed and 512 MiB uncompressed.

**Automatic BLE copies in an optional local build.** On macOS install Xcode, XcodeGen, SwiftGen and GNU Make. The script requires a clean checkout of the exact MeshCore One revision below. Installing on an iPhone requires signing in Xcode.

```sh
git clone https://github.com/Avi0n/MeshCoreOne.git upstream/mc1-m9-auto
git -C upstream/mc1-m9-auto checkout --detach afbd9d9a08e1484a87087f64da26ab54115239b9
python3 tools/mc1/prepare.py upstream/mc1-m9-auto
MC1_SOURCE="$PWD/upstream/mc1-m9-auto" sh tests/mc1_host/run.sh
cd upstream/mc1-m9-auto
gmake generate
open MC1.xcodeproj
```

The client requests the extension with ID `M9DM1` in `CMD_APP_START`. After the normal queue, M9 offers terminal outgoing DMs to known active contacts from the last 64 messages across all chats. Delivery requires an ACK. Copies travel over the companion link only. Reconnecting may restore a recently deleted message within this window. Unknown, blocked or ambiguous contacts are skipped. For older messages this build automatically reads the archive after regular sync.

The client reads 16 messages per page for known direct conversations and channels including Public. It checks contact public keys and derives channel IDs from keys already on the phone. Archived messages are marked read and do not trigger alerts. Rooms, unknown or blocked contacts, sends from the phone and records without a sender timestamp are excluded. This transfers text and direction. It does not reconstruct radio metrics, edit history, structured reactions or attachments.

The app checkpoints each conversation after saving the page. A disconnect replays the incomplete page. If a sector is damaged or a send is pending, the client saves available rows and retries the affected page on the next sync. A changed initial record or a shorter archive starts a new scan. Sync is additive, so reloading can restore messages deleted on the phone.

A separate pass reads the node catalogue in blocks of 32 even when only internal storage is available. Unchanged blocks return just a fingerprint. Passive nodes go into discovery, leaving active contacts unchanged. This optional client build raises the discovered node limit to 8192. Deletion on one side does not delete data on the other.

Fragment `7c 4d 39` carries a transfer ID and sequence number (4 bytes each, little-endian). Request zero adds `chats`, `ID BEFORE COUNT` or `nodes FIRST FINGERPRINT`. Responses echo the header followed by more (0), end (1) or error (2) and up to 164 bytes. Each fragment needs a separate request. A 15-second idle timeout releases the reader.

Frame `7d 4d 39` carries status (3 or 4), the first 8 recipient key bytes, the 4-byte little-endian sender timestamp and UTF-8 text. Both methods use the first 16 bytes of SHA-256 over two 8-byte key prefixes (sender then recipient), timestamp in the same format and text as the outgoing message UUID. Stock clients are never offered this frame.

## What is missing

The board answers these commands with "unsupported" (`ERR_CODE_UNSUPPORTED_CMD`):

- raw packets, channel data, data signing;
- answers to other nodes' telemetry requests (as on stock firmware by default: "deny"), so a path
  discovery to a MeshMesh node in the normal mode gets no answer; repeaters and rooms answer;
- coordinates for the advert set from the app (the position comes from the board's GPS), other
  parameters (telemetry mode, extra ACKs, manual contact adding), auto-add settings, receive delay,
  PIN change;
- exporting and importing the private key (answered "disabled", as on stock firmware without that option).

Chess moves arriving over the radio are not passed to the app: they are service messages.
Channels with 256-bit keys are not supported by MeshCore either.

In the repeater and room modes only the device information request answers: those modes have no chats.

## Verification

- `pio run` for all 15 boards.
- QEMU emulator (ESP32, board `tlora_v2_1_6`, built with `MM_EMULATOR`; no radio in the emulator):
  the third-party `meshcore` 2.3.15 Python library, over a TCP bridge to the UART, gets device and node
  information, the contact list, channels (reading, joining `#mmtest`), time (read and set), battery and
  storage, the exported card, statistics, and adds, finds, resets the path of and removes a contact;
  an unsupported command answers with an error. Text commands work after frames.
- The Heltec V4 and T114 over USB frames (`tools/companion_check.py`, both ways): direct messages with
  ACKs, replies, Public, one copy on the peer.
- 0.10.0, the `meshcore` 2.3.15 library on the Heltec V4 over USB, the T114 as a room and as a repeater:
  admin login, status, CLI (`ver`, `get name`), room and repeater telemetry (voltage, temperature), a room
  post with ACK, the room's post with its author, the board's own telemetry, path trace through the T114
  (6 of 6 in a row), path discovery to the repeater. A wrong password: the repeater does not answer and
  the app waits for its timeout (as with stock firmware).
- Not checked from a phone over Bluetooth.
- The M9 queue and sync: `tests/companion_host/run.sh`, the frames of `src/Companion.inc` against a model of MeshCore One
  with synthetic data. Not checked with a board and the real app.

Advert paths (command 42 / response 22) and RX log (`0x88`) are ported from tzaugg/meshmesh
`0bf8509cb3fcf3823a4335e8e3bc4c67a8a16941` (MIT). Paths use a 16-entry RAM cache; frame
and queue limits, Credits and verification status are documented in [packets.md](packets.md).
