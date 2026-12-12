# Chat mute, replies and resends

Ported from qsmits/meshmesh while retaining games, server modes, languages and all boards.

- M9/T-Deck/T5 channel card: **M — Mute**, `[x]` means muted. Incoming messages produce
  no beep, screen/LED wake or popup. The channel row retains its unread badge, while the
  global total excludes it. Compact boards use the device page or
  `channel do {"action":"policy","channel":"ALL","muted":1}` (0 unmutes).
- Device page/Android: the same flag is under Channel → Device notifications. The page
  applies it to notifications and unread totals; loading channels updates Android's copy
  of the alert rules. An open page polls channel metadata every 15 seconds. Background
  phone notifications have not been tested on a phone.
- In the chat list, **ADV — Read all** saves the screen's read marks in one file without
  deleting history. The page has a Read all button; its read marks remain independent
  from the device screen. The compact interface clears its counter when entering messages.
- In a channel chat, **ADV — Reply** prepends `@[name] ` for the bottom visible incoming
  message (scroll to choose an earlier one), without duplicating the prefix or exceeding
  the message limit. The channel-card footer action remains available. The page already
  supported replies to a selected message.
- Incoming copies with the same sender, chat and text within 10 minutes merge into the
  earlier row. Own channel posts rebuilt by a bridge with our name count as heard copies.
  This is a name/text heuristic, not identity proof or an ACK; it never sets DELIVERED.
  Before clock setup the interval uses uptime. Heard counts are saved later without
  adding a row or incoming alert. Identical text in a different chat remains separate.

## Contacts

M9, T-Deck and T5 hold up to 100 contacts, with matching `MAX_CONTACTS` in MeshCore and
UI; other boards remain at 24. Invitation, chess, tournament and dice contact pickers are
expanded too; the maximum tournament participant count is unchanged.

Contacts use LittleFS `/meshmesh/contacts.bin`, format 2 for 100 slots. Format 1 (24 slots)
is migrated; the new checksum is computed before removing a legacy NVS copy. Large lists
are never written to NVS: without MeshMesh LittleFS, `contacts_saved=false` and the old
copy is retained. Read/write buffers are heap allocated; format validation uses static
`Expected`/`Capacity` constants, avoiding the large temporary that caused qsmits' startup
crash. The 24-contact boards retain their existing file format.

Mute uses channel-policy file version 2. Reading version 1 preserves notification modes,
priorities and limits with mute off; old padding bytes are never interpreted as a setting.

M9/T-Deck/T5 scenarios cover replies, mute effects/totals, Read all, reaching the 100th
node and opening a channel card with 100 contacts. Real-storage migration and physical
boot have not been tested: no boards are available.

Credits: qsmits/meshmesh (MIT):
`011b7ec94e13d0eeb701455de02211f0186ecbcc` (mute),
`eff61671b30c4dc20ec4524828ae7513e7b84043` (unread total),
`686b0121c013a33192a120072e9406e93e983d93` (Read all),
`865dc245b4d56d8c612c1958be82b4996c12351c` (reply),
`c2208d67b1a6dd2aac848b4b96211277fb9b5bea` (resends),
`c81bfac30fae31e564125bae6116ad13abd92b58` (own echoes),
`292aa60138cae643393eea83af2257e2c8be9456` (100 contacts),
`8fa1084b70f54f880d7d3ffe0bb0080a8c27b7b3` (startup fix).
