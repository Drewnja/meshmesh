# SlideKB: a keyboard for the Heltec V4 in the MeshSlide case

> Translated from the Russian original [docs/slidekb.md](../slidekb.md); when they differ, the original is current.

MeshSlide ([Prokuon/MeshSlide](https://github.com/Prokuon/MeshSlide)) is Prokyon's case for the Heltec WiFi LoRa 32 V4;
side modules attach to it through a magnetic 8-pin pogo connector. SlideKB is the keyboard module: an M5Stack
CardKB v1.1 inside (ATmega8A, 50 keys, I2C address 0x5F, 3.3 V supply). While the keyboard is attached, the Heltec V4
uses the joystick interface, like the GAT562 ([gat562.md](gat562.md)), and messages are typed on the keys. Without it
the board behaves as before — one PRG button.

The flag is `MM_CARDKB` (`include/Board.h`), the address is `keyboardAddress` in `include/BoardPins.h`, key codes are in
`include/CardKb.h`, polling in `src/HardwareHeltec.cpp` (`kbByte`, `readKey`, `tick`), the interface in `src/UiHeltec.cpp`
(`joy()`, `kbSync`, `kbKey`, `writeHere`), the chat in `src/UiCompose.inc` and `src/UiCardKb.inc`, the simulator
scenario in `tools/ui_preview/scenario_slidekb.inc`. The implementation is original; no code from MeshInk (GPL-3.0)
is used.

**Verified in the screen simulator and by building; not yet verified on hardware.** A user guide with screenshots is
[slidekb-guide.html](../slidekb-guide.html) (Russian only, one file).

## MeshSlide connector

| Pogo pin | Signal | On the Heltec V4 | SlideKB |
|---|---|---|---|
| 1 | GND | ground | used |
| 2 | SCL | GPIO18, OLED bus | used |
| 3 | SDA | GPIO17, OLED bus | used |
| 4–7 | GPIO1–GPIO4 | GPIO1 — battery voltage read (`pins::battery`), GPIO2 — PA_EN, LoRa amplifier enable (`pins::femEnable`) | not used |
| 8 | 3V3 | always-on 3.3 V (see “Power”) | used |

SlideKB uses only pins 1, 2, 3 and 8. The SlideRotary and SlideTriple modules use GPIO1–4, so they must not be
connected to a Heltec V4 as they are: they would interfere with the battery reading and the amplifier control.

## Build

`MM_CARDKB` is on wherever `MM_HELTEC_V4` is defined: the `heltec_v4` and `heltec_v4_r8` targets (the second inherits
the first one's flags). The preview builds of the GAT562 and T114, which are also built as a V4, do not get the flag
(the `!MM_JOYSTICK && !MM_HIRES` condition). `MM_KEYS` = `MM_JOYSTICK || MM_CARDKB` — code shared by the joystick and
the keyboard (the “Write…” items, `writeHere`). Images of the other boards are unchanged; for the T114 and GAT562
they are byte-identical.

The strings of `src/UiCardKb.inc` are translated in `i18n/firmware` into all languages; the nRF52 image tables leave
them out (the `CARDKB` set in `tools/i18n.py`).

## Attaching and detaching

| What | How |
|---|---|
| Looking for the keyboard | at boot and every 2 s while it is absent |
| Polling | every 15 ms, one byte (`Wire.requestFrom(0x5F,1)`); 0 — no key pressed |
| Keyboard considered detached | after three failed reads in a row |
| Bus clock | 100 kHz for the keyboard; the SSD1306 driver (0x3C) sets 400 kHz for its own transfers and restores 100 kHz |

The keyboard shares the I2C bus with the OLED. A key pressed during boot is dropped. The keyboard can be attached and
detached at any time: the screen wakes and shows “Keyboard connected” or “Keyboard unplugged” (if the chat was open
with text at that moment — “Draft kept”). Switching modes closes the menu, a pending double click, an open counter or
dice page and radio editing; an open game stays open, but the selected piece and the cursor are reset.

How to check:

- the USB log at boot: `HW Heltec … keyboard=1`;
- `status`: `keyboard` (true/false), `key_count`, `last_key`; while the keyboard is absent, `absent` contains 1 — this is
  not a fault;
- `ui`: `keyboard_mode` — the interface is driven by the keyboard; in the chat also `compose`, `draft`, `draft_bytes`,
  `compose_to`, `cursor`, `reaction` (picked in the details, −1 — none), `alerts` (the chat's rule), `alerts_open`, `alerts_choice`, `chat_count` (messages in the chat), `chat_focus` (the picked one, 0 — the newest, −1 — none),
  `chat_scroll` (scroll in pixels from the newest), `chat_unseen` (new ones below the picked one); in a search or input line `field` (`chat`, `node`, `join`, `name`), `line`, `matches`, `match`, `match_message` (history row of a found message, −1 — a chat);
  in a menu `menu_item`, on “Nodes” `node`.

## Controls

| Key | Action |
|---|---|
| ← / → | previous / next screen; in the chat — the cursor |
| ↑ / ↓ | within a screen: messages, nodes, menu items; in the chat — messages |
| Enter | OK: the screen's or menu's action; on home — the inbox, in the inbox — the selected chat |
| Esc | back; in the chat — first back to the newest message |
| Tab | menu (a hold of OK on the joystick); in the chat — another chat by name or complete an `@` mention |
| Del | back; in the chat — erase a character |
| letter, digit, symbol | on home: chat search seeded with the key. In the inbox: type into the selected chat. On “Nodes”: type to the selected chat contact |
| Fn + key | nothing yet |
| PRG: click | next screen |
| PRG: hold | OK |
| PRG: 5 s | nothing: power off is “Settings → Turn off…”, as without the keyboard |

With a keyboard attached, “Messages” shows three inbox rows with the chat name, the start of the latest
message and an unread count. Active conversations appear newest first, followed by empty channels.
Up/down select a row and Enter opens it. Opening a chat clears its badge;
read marks are kept in `/meshmesh/read.bin` over a restart. A muted chat has an outlined badge. Without a keyboard,
PRG still browses individual messages. If the screen is off, the first key only wakes it.

Menu items that exist only with the keyboard:

| Where | Item | What it does |
|---|---|---|
| home, “Messages” | “Find chat…” | a search line over the channels and chat contacts, from two letters also over message text; Enter opens the chat, for a found message — at it |
| “Nodes” | “Find node…” | a search over every node (repeaters and rooms too); Enter shows the chosen node |
| “Nodes”, “Messages” | “Add to favorites” / “Unfavorite” | favourites: on Nodes — any node shown (contact, repeater, room), in the chats — the contact or room of the chosen chat |
| home | “Join #channel…” | the name of a MeshCore hashtag channel (`#` is already there); Enter joins, the key comes from the name |
| “Settings” | “Node name…” | edit the name (up to 24 bytes) with the same `set` command the web page uses |

Favourite nodes have a star and come first on “Nodes”; a favourite chat contact is in the chats before its first message,
and a new node never replaces a favourite in a full contact list. The item also works without the keyboard (the menu of
“Nodes”, PRG held). The mark (`Peer::favorite`, `MM_FAVORITES`) is kept in `/meshmesh/favorites.bin` and shared with the
MeshCore app, which sees it in the contact and can set or clear it. Over USB: `favorite NODE_ID [on|off]`; `nodes` has
`favorite`. Before, the app saw every chat contact as a favourite: the board sent its own protection from replacement.

The search ignores case and `#`, lists names that start with the typed text first, then those where a word starts with
it, then other matches. Latin letters also find Cyrillic names by transliteration: `dru` — “Друзья”, `igor` — “Игорь”
(`kbLatin`). ↑/↓ choose in the list, Del erases a letter, Esc goes back. On the right of a row: `#` for a channel,
`rpt`, `room`, `sensor` for nodes.

Without the keyboard PRG works as before: click — next screen, hold — action or menu, double click — back if enabled.

## Chat

The chat works as in messengers. At the top — `<` and the chat name (while text is typed, the UTF-8 bytes left on the
right), below it — messages in bubbles, at the bottom — the input field.

- Received messages are on the left in a frame, your own on the right, filled. Your own have a mark on their left: dots —
  queued, a check mark — sent, two check marks — delivered (ACK), `!` — no ACK. In a channel the sender's name stands
  above a run of messages from the same person. The last bubble of a run has a “tail”.
- The newest is at the bottom above the field. A new message (yours or someone else's) slides in smoothly from below.
- ↑ / ↓ — pick a message: it gets a frame, and the header shows who wrote it (for your own — the state: queued, sent,
  delivered, no ACK), the route and the time. The screen glides to the picked message in about 0.25 s, slowing down
  at the end. A message taller than the screen scrolls in parts, then the next one is picked. While an old message is
  picked, new ones do not move the screen: a `▼N` counter appears at the bottom right.
- Enter on the selected message opens details with status, time, hop count, stored path and reception metrics
  when available. Up/down scroll and Esc returns to the selected message. ← / → pick a
  reaction, R replies with a quote (sections below). Tab in details mentions a channel
  sender or copies your own message into an empty draft.
- Esc with a message picked — back to the newest, once more — leave the chat; the draft is kept.
- The input field is up to three lines of small font and grows as you type; when longer, three lines around the cursor
  are shown, ▲ / ▼ on the right when there is text above or below. An empty field hints the keys:
  “Tab: chats  OK: alerts”, with a message picked — what Enter will do.
- A letter, ← / →, Del, Tab — the screen returns to the newest and the key acts on the input field.
- ← / → — move the cursor through the text (whole UTF-8 characters); letters go in at the cursor, Del erases the
  character before it.
- Tab — another chat by name (as “Find chat…”); the typed text moves to it.
- `@` and the start of a name, then Tab — a contact mention `@[Name] ` in the MeshCore format; Tab again — the next
  matching contact. No match — “No matches”.
- `:name:` — an emoji, as in Slack and Discord: when the closing colon is typed, the code turns into the picture. An
  unknown name stays text. Names: `smile`, `grin`, `joy`, `rofl`, `wink`, `blush`, `heart_eyes`, `kiss`, `yum`, `tongue`, `thinking`, `neutral`, `smirk`, `unamused`, `eyeroll`, `sleep`, `mask`, `cool`, `nerd`, `sad`, `cry`, `sob`, `scream`, `angry`, `rage`, `skull`, `poop`, `ghost`, `alien`, `robot`, `broken_heart`, `100`, `boom`, `zzz`, `wave`, `ok`, `+1`, `-1`, `clap`, `pray`, `muscle`, `eyes`, `shrug`, `facepalm`, `moon`, `fire`, `rain`, `rainbow`, `ocean`, `tree`, `dog`, `cat`, `fox`, `bear`, `beer`, `wine`, `pizza`, `cake`, `tada`, `gift`, `trophy`, `dice`, `game`, `music`, `camera`, `phone`, `antenna`, `signal`, `battery`, `bulb`, `pin`, `map`, `compass`, `bell`, `key`, `lock`, `tools`, `car`, `bike`, `rocket`, `house`, `sos`, `red`, `green`, `flag`, `finish`.

- Enter on an empty field — the notifications of this chat (below).
- Enter — send. The chat stays open, the field is cleared and the message appears at the bottom. The byte limit depends
  on the chat (a channel has less room by the node name); if the text is longer, Enter answers “Message is full”.
- When the message reaches its limit, the extra character is not typed and “Message is full” appears.
- Fn does nothing in the chat yet. Home over USB (0x82) closes the chat and discards the draft.

The chat shows what is in the board's history (up to 64 messages across all chats). While the screen scrolls, it is
redrawn every 20 ms instead of 150 ms; on the OLED over I2C at 400 kHz that is about 20 frames per second.

There is one draft per board, tied to its recipient: the same chat opened again restores the text, another
chat starts empty and the old draft is lost. If the keyboard is detached while typing, the chat closes
and the draft stays; once the keyboard is attached again, the same chat opens with it.

### Reactions and quotes

Reactions use the format of MeshCore One: an ordinary message whose second line is a hash of the target's text and
time (`src/UiM9Reactions.inc`). A reaction takes no line in the chat and is not counted as unread: it is shown under
the bubble, equal ones add up (`👍2`), one per person. When the target is not in the board's history, it stays as a line
“👍 reaction”. Apps that do not know the format show it as an ordinary message.

In the details of someone else's message ← / → pick one of six (👍 ❤️ 🔥 😂 😮 👎), Enter sends it, Esc drops the choice.
The board does not react to your own messages, room posts and messages without the sender's time. A reaction to your
message is told by a short notice, without a popup.

R in the details puts `@[Name] «start of the message» ` before the draft; in a direct chat without the name.

### Notifications of a chat

Enter on an empty field: “As in settings”, “All messages”, “Mentions only”, “Mute” and a pause of 2, 6, 8 or 24 hours.
The chat's rule overrides the channel's and the board's settings for the popup, waking the screen and the LED; messages
still reach the chat and its badge. A pause ends by the clock and returns the earlier rule; its end is shown on the right
of the header. The rules are in `/meshmesh/alerts.bin`; the phone has its own.

### The phone app

The queue for a MeshCore app holds up to 256 messages in PSRAM and survives a restart (`/meshmesh/app.queue`).
MeshCore One also gets what you wrote to channels and rooms on the keyboard ([companion.md](companion.md)).

## Games

Chess, checkers and sea battle are played as with the joystick while the keyboard is attached: arrows move the
cursor, Enter picks or moves, Esc goes back, Tab opens the game menu. If the keyboard is detached during a game, the
game stays open and the hints switch to the button.

## CardKB codes

CardKB sends one byte per key press. Some codes match ours (Enter 13, Backspace 8, arrows 0xB4–0xB7), but Fn + key
gives 0x80–0xAF — where MeshMesh keeps its virtual keys (0x82 Home, 0x86 Back, 0xA3 hold). `cardkb::translate` maps
the codes so that an Fn key never acts as one of them.

| CardKB code | To the interface |
|---|---|
| 0x1B Esc | 0x86 (back) |
| 0x08, 0x7F | 8 (erase) |
| 0x09 Tab | 0x109 (internal code) |
| 0x0D, 0x0A | 13 (Enter) |
| 0xB4–0xB7 | unchanged (arrows) |
| 0x20–0x7E | unchanged (letters, digits, symbols, space) |
| 0x80–0xAF (Fn) | 0x100 \| code (0x180–0x1AF) |
| 0x00, 0xFF and the rest | ignored |

With the stock CardKB firmware Shift + `,`/`.` gives the same `,`/`.`; `<` and `>` are on Sym.

## Input language

Input is English (Latin) only for now; Russian messages are still shown as usual. Russian input is the next stage;
the layout has not been chosen. The firmware layout must match the key legends one to one. The Fn codes
(0x180–0x1AF) and Tab in the chat are left free for it.

## Power: the keyboard drains a switched-off node

Judging by the schematic, pogo pin 8 is wired to the always-on VDD_3V3 rail, not to the switchable Vext:

| What | Source |
|---|---|
| Header pins J3-2/3 are VDD_3V3 from LDO U1 (CE6260B33M), whose EN is tied to its input: the rail never switches off | Heltec datasheet “WiFi LoRa 32 V4” Rev 1.4 (September 2025), schematic V4.2, p. 15 |
| Vext is a separate LDO U2, enabled by GPIO36 (LOW — on) | same; in code `pins::peripheralPower` (36; 40 on `heltec_v4_r8`) |
| Deep sleep — about 20 µA | datasheet |
| CardKB draws roughly 3–5 mA | not measured |
| Which pad pin 8 is actually soldered to on our unit | not checked; check by continuity to J3-2/3 |

MeshSlide has no power switch: “off” means the firmware's deep sleep. The keyboard stays powered all that time, and
the 1000 mAh battery goes flat in roughly 8–14 days.

**Detach the keyboard before storing the node** — it is held by a magnet.

The alternative is to rewire pin 8 to Ve (J2-3/4). The keyboard would then switch off with Vext. But:

- Vext also powers the OLED. Today the firmware turns Vext on at boot and off only when the node powers down, so the
  keyboard would work as before. If Vext is later switched off to save power (for example while the screen is dark),
  the firmware will have to keep it on while the keyboard is in use.
- Every MeshSlide module on that connector, not only SlideKB, would then be powered from Vext.

## What has been verified

- Screen simulator: `tools/ui_preview/build.sh heltec OUTDIR [LANG]` with the scenario
  `tools/ui_preview/scenario_slidekb.inc` — code translation, attaching and detaching, arrow navigation, Tab and Esc
  in the menu, a letter on home, typing from “Messages” and “Nodes”, line wrapping, Del, the draft after Esc and after
  detaching the keyboard, sending with Enter without leaving the chat, opening a selected chat and clearing its unread badge, picking
  messages with ↑/↓ with scrolling (a long one in parts), Esc to the newest, Enter on a message (details and Tab actions), the counter of new messages below the picked one, frames of the smooth scrolling (`heltec-kb-glide-*`),
  the cursor and menu of a chess game, the PRG button after detaching, Tab and letters in the radio editor (nothing), Del there (leaves, as Esc),
  the selected row of “Quick send”, the cursor with ←/→, insertion and Del, `:fire:` and an unknown code, `@hel` + Tab and
  the next Tab, Tab finding the recipient (a Cyrillic name by Latin letters), “No matches”, “Find node…”, “Join #channel…”, “Node name…”. Screenshots are `heltec-kb-*`, every screen with the keyboard hints `heltec-kbtour-*`.
- All earlier one-button scenarios pass with the keyboard detached.
- Firmware builds of the affected boards.

Not verified: nothing on hardware — the firmware with the keyboard has not been flashed; a real CardKB on the bus
shared with the OLED, hot plugging through the pogo pins, the current draw and the wiring of pin 8 have not been
checked. Checkers and sea battle with the keyboard are not covered by the scenario.
