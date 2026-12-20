# SlideKB: a keyboard for the Heltec V4 in the MeshSlide case

> Translated from the Russian original [docs/slidekb.md](../slidekb.md); when they differ, the original is current.

MeshSlide ([Prokuon/MeshSlide](https://github.com/Prokuon/MeshSlide)) is Prokyon's case for the Heltec WiFi LoRa 32 V4;
side modules attach to it through a magnetic 8-pin pogo connector. SlideKB is the keyboard module: an M5Stack
CardKB v1.1 inside (ATmega8A, 50 keys, I2C address 0x5F, 3.3 V supply). While the keyboard is attached, the Heltec V4
uses the joystick interface, like the GAT562 ([gat562.md](gat562.md)), and messages are typed on the keys. Without it
the board behaves as before — one PRG button.

The flag is `MM_CARDKB` (`include/Board.h`), the address is `keyboardAddress` in `include/BoardPins.h`, key codes are in
`include/CardKb.h`, polling in `src/HardwareHeltec.cpp` (`kbByte`, `readKey`, `tick`), the interface in `src/UiHeltec.cpp`
(`joy()`, `kbSync`, `kbKey`, `writeHere`), the editor in `src/UiCompose.inc` and `src/UiCardKb.inc`, the simulator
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
detached at any time: the screen wakes and shows “Keyboard connected” or “Keyboard unplugged” (if the editor was open
with text at that moment — “Draft kept”). Switching modes closes the menu, a pending double click, an open counter or
dice page and radio editing; an open game stays open, but the selected piece and the cursor are reset.

How to check:

- the USB log at boot: `HW Heltec … keyboard=1`;
- `status`: `keyboard` (true/false), `key_count`, `last_key`; while the keyboard is absent, `absent` contains 1 — this is
  not a fault;
- `ui`: `keyboard_mode` — the interface is driven by the keyboard; in the editor also `compose`, `draft`, `draft_bytes`,
  `compose_to`, `cursor`; in a search or input line `field` (`chat`, `node`, `join`, `name`), `line`, `matches`, `match`;
  in a menu `menu_item`, on “Nodes” `node`.

## Controls

| Key | Action |
|---|---|
| ← / → | previous / next screen; in the editor — the cursor |
| ↑ / ↓ | within a screen: messages, nodes, menu items; in the editor — the recipient |
| Enter | OK: the screen's or menu's action |
| Esc | back |
| Tab | menu (a hold of OK on the joystick); in the editor — find the recipient or complete an `@` mention |
| Del | back; in the editor — erase a character |
| letter, digit, symbol | on “Messages” — a new message to the chat shown, starting with that letter; on “Nodes” — the same to the contact if it is a chat contact; on other screens (including home) — nothing |
| Fn + key | nothing yet |
| PRG: click | next screen |
| PRG: hold | OK |
| PRG: 5 s | nothing: power off is “Settings → Turn off…”, as without the keyboard |

On “Messages” a letter opens the chat the shown message belongs to: a channel, a contact or, if there are no messages,
the public channel. The menu has “Write to channel…” on home (in normal mode), “Write reply…” or “Write to channel…”
on “Messages”, “Write message…” for a chat contact on “Nodes”. If the screen is off, the first key only wakes it.

Menu items that exist only with the keyboard:

| Where | Item | What it does |
|---|---|---|
| home, “Messages” | “Find chat…” | a search line over the channels and chat contacts; Enter opens the editor for the chosen one |
| “Nodes” | “Find node…” | a search over every node (repeaters and rooms too); Enter shows the chosen node |
| home | “Join #channel…” | the name of a MeshCore hashtag channel (`#` is already there); Enter joins, the key comes from the name |
| “Settings” | “Node name…” | edit the name (up to 24 bytes) with the same `set` command the web page uses |

The search ignores case and `#`, lists names that start with the typed text first, then those where a word starts with
it, then other matches. Latin letters also find Cyrillic names by transliteration: `dru` — “Друзья”, `igor` — “Игорь”
(`kbLatin`). ↑/↓ choose in the list, Del erases a letter, Esc goes back. On the right of a row: `#` for a channel,
`rpt`, `room`, `sensor` for nodes.

Without the keyboard PRG works as before: click — next screen, hold — action or menu, double click — back if enabled.

## Editor

The 128×64 screen: at the top “To <name>”, an inverted `EN` badge and the UTF-8 bytes left; below, three lines of text
wrapped by words with a cursor, ▲ / ▼ on the right when there is text above or below; at the bottom
“Tab: find  ^v: next” while there is no text, then “Enter: send  Esc: back”.

- ← / → — move the cursor through the text (whole UTF-8 characters); letters go in at the cursor, Del erases the
  character before it.
- Tab — find the recipient by name (as “Find chat…”); the chosen chat gets the typed text.
- `@` and the start of a name, then Tab — a contact mention `@[Name] ` in the MeshCore format; Tab again — the next
  matching contact. No match — “No matches”.
- `:name:` — an emoji, as in Slack and Discord: when the closing colon is typed, the code turns into the picture. An
  unknown name stays text. Names: `smile`, `grin`, `joy`, `rofl`, `wink`, `blush`, `heart_eyes`, `kiss`, `yum`, `tongue`, `thinking`, `neutral`, `smirk`, `unamused`, `eyeroll`, `sleep`, `mask`, `cool`, `nerd`, `sad`, `cry`, `sob`, `scream`, `angry`, `rage`, `skull`, `poop`, `ghost`, `alien`, `robot`, `broken_heart`, `100`, `boom`, `zzz`, `wave`, `ok`, `+1`, `-1`, `clap`, `pray`, `muscle`, `eyes`, `shrug`, `facepalm`, `moon`, `fire`, `rain`, `rainbow`, `ocean`, `tree`, `dog`, `cat`, `fox`, `bear`, `beer`, `wine`, `pizza`, `cake`, `tada`, `gift`, `trophy`, `dice`, `game`, `music`, `camera`, `phone`, `antenna`, `signal`, `battery`, `bulb`, `pin`, `map`, `compass`, `bell`, `key`, `lock`, `tools`, `car`, `bike`, `rocket`, `house`, `sos`, `red`, `green`, `flag`, `finish`.

- ↑ / ↓ — change the recipient: round all channels (Public first), then the chat contacts in the “Nodes” order. The
  text stays and goes to the new recipient; the byte count is recalculated and may turn negative (a channel is shorter
  by the node name) — then Enter answers “Message is full”.

- Enter — send. After a successful send the draft is cleared; a channel message or a reply from “Messages” returns
  to “Messages”.
- Del — erase one UTF-8 character.
- Esc — leave, the draft is kept.
- When the message reaches its limit, the extra character is not typed and “Message is full” appears.
- Fn does nothing in the editor yet. Home over USB (0x82) closes the editor and discards the draft.

There is one draft per board, tied to its recipient: the editor opened for the same chat restores the text, for
another chat it starts empty and the old draft is lost. If the keyboard is detached while typing, the editor closes
and the draft stays; once the keyboard is attached again, the same chat opens with it.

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
(0x180–0x1AF) and Tab in the editor are left free for it.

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
  detaching the keyboard, sending with Enter, choosing the recipient with ↑/↓ keeping the text, the cursor and menu of a
  chess game, the PRG button after detaching, Tab and letters in the radio editor (nothing), Del there (leaves, as Esc),
  the selected row of “Quick send”, the cursor with ←/→, insertion and Del, `:fire:` and an unknown code, `@hel` + Tab and
  the next Tab, Tab finding the recipient (a Cyrillic name by Latin letters), “No matches”, “Find node…”, “Join #channel…”, “Node name…”. Screenshots are `heltec-kb-*`, every screen with the keyboard hints `heltec-kbtour-*`.
- All earlier one-button scenarios pass with the keyboard detached.
- Firmware builds of the affected boards.

Not verified: nothing on hardware — the firmware with the keyboard has not been flashed; a real CardKB on the bus
shared with the OLED, hot plugging through the pogo pins, the current draw and the wiring of pin 8 have not been
checked. Checkers and sea battle with the keyboard are not covered by the scenario.
