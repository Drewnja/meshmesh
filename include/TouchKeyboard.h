#pragma once
// On-screen touch keyboard for boards without keys (LilyGO T5 E-Paper S3 Pro, 960x540). No board code, no NVS.
//
// Integration (a later stage; this module does not touch src/Ui.cpp):
//  * M9 UI today turns Latin key codes into Russian letters phonetically in keyboard(key) (src/Ui.cpp) and appends
//    the result to `edit`/`composer`. The touch keyboard produces ready UTF-8, so the UI needs a text-insert path
//    next to the key-code path: on a touch inside kb.region call
//        int k=kb.hit(x,y); Event e=kb.press(k);
//        Text  -> same checks as the key-code path (spaceSwitch is not needed: the language key switches input),
//                 `if(composer.length()+e.text.length()<=limit) composer+=e.text; else notice(limit)`;
//        Erase -> composer.remove(meshmesh::previousCharacter(composer.c_str(),composer.length()));
//        Enter -> the same action as the Enter key code;   Hide -> leave editing / hide the keyboard;
//        e.changed -> redraw the keyboard only (partial e-paper update of the keyboard region).
//    The phonetic keyboard() conversion must be bypassed for this path (the language is held here, not in
//    keyboardRussian). Persist the language by reading kb.russian() and restoring it with kb.setRussian(): the module
//    never touches NVS. kb.reset() on opening the editor clears the page and Shift but keeps the language.
//  * Draw with the UI's U8g2 instance (already begun on `g`): kb.draw(g,font,fontData). Only black/white is used.
//    For the pressed highlight call setPressed(k) -> draw -> press(k) -> setPressed(-1), or just press then redraw.
//
// Geometry: begin(x,y,w,h) in panel pixels; four equal rows (five for symbols) (3 letter rows + bottom row), columns by unit width, so
// every pixel of the region belongs to exactly one key (no dead zones between keys; drawing only insets the visuals).
// Key size trade-off: a 4.7" 960x540 panel is ~0.108 mm/px, so 8 mm = 74 px. The RU top row has 12 keys:
// 960/12 = 80 px (8.6 mm) on a full-width region; narrower regions go below 8 mm (the 11- and 9-key rows are wider).
// Height: 4 rows give h/4: 300 px -> 75 px (8.1 mm), 270 px -> 67 px (7.3 mm, under 8 mm). A 5-row layout with a
// digit row would give only 54-60 px, so digits and punctuation share a dedicated five-row page.
// Yo (Ё) has its own key in the bottom row of the Russian letter page (long press is poor on e-paper).
#include <Arduino.h>
#include <stdint.h>

class Adafruit_GFX;
class U8G2_FOR_ADAFRUIT_GFX;

namespace touchkb {

enum class Type : uint8_t { None, Char, Shift, Erase, Enter, Hide, Lang, Symbols, Space };
enum class Kind : uint8_t { None, Text, Erase, Enter, Hide };
enum class Page : uint8_t { Letters, Symbols };
enum class ShiftState : uint8_t { Off, Once, Caps };

struct Key {
  int16_t x = 0, y = 0, w = 0, h = 0;   // the whole cell: cells tile the region without gaps
  Type type = Type::None;
  char lower[5] = {}, upper[5] = {};    // UTF-8 text typed by a Char/Space key
};

struct Event {
  Kind kind = Kind::None;
  String text;           // Kind::Text: UTF-8 to insert
  bool changed = false;  // the keyboard state changed: redraw
};

class Keyboard {
public:
  static constexpr int MaxKeys = 48, Rows = 4;
  void begin(int x, int y, int w, int h);
  int x() const { return rx; }
  int y() const { return ry; }
  int w() const { return rw; }
  int h() const { return rh; }
  bool inside(int px, int py) const { return px >= rx && py >= ry && px < rx + rw && py < ry + rh; }

  bool russian() const { return ru; }
  void setRussian(bool v);
  Page page() const { return pg; }
  ShiftState shift() const { return sh; }
  void setShift(ShiftState s) { sh = s; }
  void reset();  // letters page, Shift off, no pressed key; the language stays

  int count() const { return n; }
  const Key& key(int i) const { return keys[i]; }
  int hit(int px, int py) const;   // index of the key under the point, -1 outside or on a spacer
  Event press(int index);          // applies the key; -1/spacer -> empty Event
  void setPressed(int index) { down = index; }
  int pressed() const { return down; }
  int minKeyWidth() const;         // smallest real key width / height in pixels
  int minKeyHeight() const;
  String legend(int index) const;  // text typed by the key now (Shift applied), "" for a function key

#ifndef MM_TKB_NO_DRAW
  // font = a U8g2 font with Cyrillic (default u8g2_font_inr24_t_cyrillic). Draws black on white, pressed key inverted.
  void draw(Adafruit_GFX& g, U8G2_FOR_ADAFRUIT_GFX& f, const uint8_t* font = nullptr) const;
#endif

private:
  void layout();
  Key keys[MaxKeys];
  int n = 0, rx = 0, ry = 0, rw = 0, rh = 0, down = -1;
  bool ru = true;
  Page pg = Page::Letters;
  ShiftState sh = ShiftState::Off;
};

}  // namespace touchkb
