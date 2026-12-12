# Packet log

ESP32 keeps the last 64 received/transmitted packets (including relays) in RAM, in all
three roles. M9/T-Deck/T5: Packets tile; up/down selects, OK opens details, BACK returns
to the list, ADV freezes/resumes it. Details keep a copy so incoming traffic cannot move
the selection. T5 retains the M9 ×2 layout. USB/BLE: `packets [N]`. Device page/Android:
Modules shows up to 30 entries, refreshed with diagnostics; opening a detail pauses
refreshing. The log, screen and command are excluded on nRF52 to conserve flash.

Entries show RX/TX, MeshCore type, flood/direct, region, hop count, first 6 path bytes,
SNR/RSSI, length and an identified sender/channel. Advert details show node type, public
key prefix, timestamp and position; trace shows the first hash byte of up to 8 nodes and
SNR for up to 6 hops; direct shows sender/destination key bytes. Parsing public fields
does not verify signatures or decryption. Encrypted message contents are not exposed.
Names are truncated at UTF-8 boundaries. The log is not persisted and clears on restart.

Companion (including nRF52) caches 16 incoming advert paths and implements command 42 /
response 22. A zero-hop path succeeds without hash bytes. RX push `0x88` carries SNR ×4,
RSSI and the raw packet. It is omitted without a linked app, near queue capacity, or for
packets over 173 bytes: the current companion frame limit is 176 bytes, so incomplete
packets are never presented as complete. Reply queue space is reserved. Paths are not
persisted. The official MeshCore phone app's Path UI has not been validated on hardware:
no boards are available.

Builds and simulators do not validate radio exchange, physical SNR/RSSI or the official
app running with a real device.

Credits: BasOnTech/meshcore-murmur-firmware (MIT), commits
`599bb0c1effc35e2efc3e6f0cb2a4a33c07e5b50`,
`bd930ac14c5e22235ede1d0220deba04ce089c06`; companion paths/RX log from tzaugg/meshmesh
(MIT), commit `0bf8509cb3fcf3823a4335e8e3bc4c67a8a16941`.
