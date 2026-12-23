# MeshCore apps (companion protocol)

Starting with this version, the stock MeshCore apps can connect to a board running MeshMesh: MeshCore,
MeshCore Open and other clients of the companion protocol, for example the `meshcore` Python library.
The app works with the board's own chats, contacts and channels. Chess, the pet, the dice, maps and
the radar stay in the MeshMesh app, on the web page and on the screen.

## Connecting

There is nothing to switch. On ESP32 the board advertises exactly like stock MeshCore: the packet holds the
Nordic UART service (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`) and the connection intervals, the scan response
the name `MeshCore-<node name> XXXX` and the TX power (the name is cut to 12 bytes, XXXX are the first 4 hex
digits of the node key: boards with the same name differ in the list of devices; on the mesh the node keeps its
plain name). Nothing else is advertised. Firmware 0.9.0–0.33.0 added the `MM` mark in the manufacturer data
(company 0xFFFF); with it the iPhone's system accessory picker used by MeshCore One (AccessorySetupKit) never
listed the board, though the official MeshCore app found it. Without the mark MeshCore One on the same iPhone
found and connected the board.

MeshCore apps find the board by the service and the name. The MeshMesh app scans for the Nordic UART service,
the `MM` mark (firmware 0.9.0–0.33.0) and its own service `7a9e0001-…` (firmware before 0.9.0); of the devices
found by the Nordic UART service it lists the `MeshCore-…` ones and tells MeshMesh from stock MeshCore after
connecting, by the `7a9e0001-…` service ("not MeshMesh: no MeshMesh BLE service"). A board with the new
firmware is found by the MeshMesh app with this change; earlier app versions look only for the mark and the old
service. On nRF52 (`src/nrf52/PortalNrf.cpp`) the `MM` mark stays for now and the name is cut to 15 bytes;
MeshCore One on iPhone has not been tried with them. One phone connects at a time.

Pairing is protected by the same PIN shown on the screen. The `MeshCore-…` name is shown in "Connections"
on the screen and on the web page. The radar counts Bluetooth devices named `MeshCore-` and `MeshMesh ` as
mesh nodes.

If the board is missing from **Add Device** in MeshCore One on iPhone, disconnect it from other clients.
If the board is already paired, open **Previously Paired → Set Up** in MeshCore One or forget the board
in the iPhone's Bluetooth settings and scan again. A board with firmware 0.9.0–0.33.0 (the `MM` mark in
the advert) does not show up in Add Device: it needs the firmware with the stock advert.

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
- Receiving: direct and channel messages wait for the app in a queue (12 frames, in RAM; on the
  Heltec V4 256 frames in PSRAM with a copy in `/meshmesh/app.queue` that survives a restart: `MM_APP_QUEUE`,
  `include/CompanionQueue.h`). On the V4 MeshCore One also gets what was written on the board to channels and rooms; a
  frame it had not confirmed comes again (it recognises the repeat). Direct messages written on the board are not sent. When it
  overflows, old channel messages go first. Messages appear on the screen as usual.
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

Advert paths (command 42 / response 22) and RX log (`0x88`) are ported from tzaugg/meshmesh
`0bf8509cb3fcf3823a4335e8e3bc4c67a8a16941` (MIT). Paths use a 16-entry RAM cache; frame
and queue limits, Credits and verification status are documented in [packets.md](packets.md).
