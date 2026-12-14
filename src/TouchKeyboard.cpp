// Compiled for the T5 and for the host preview/tests only: the other boards have no touch keyboard.
#if defined(MM_BOARD_T5) || defined(MM_UI_PREVIEW) || defined(MM_TKB_NO_DRAW)
#include "TouchKeyboard.h"
#include <string.h>
#ifndef MM_TKB_NO_DRAW
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>
#endif

namespace touchkb {
namespace {

// A row cell before geometry: width in tenths of a unit, widths are normalised per row.
struct Cell {
  Type type = Type::None;
  char lower[5] = {}, upper[5] = {};
  int units = 10;
};
struct Row {
  Cell cells[16];
  int n = 0;
  Cell& add(Type t, int units) {
    Cell& c = cells[n++];
    c.type = t;
    c.units = units;
    return c;
  }
  void text(Type t, const char* lo, const char* up, int units) {
    Cell& c = add(t, units);
    strlcpy(c.lower, lo, sizeof c.lower);
    strlcpy(c.upper, up, sizeof c.upper);
  }
  // Every UTF-8 letter of `lo` is a key; `up` holds the matching capitals in the same order.
  void chars(const char* lo, const char* up) {
    while (*lo && n < 15) {
      int a = utf8len(lo), b = utf8len(up);
      char l[5] = {}, u[5] = {};
      memcpy(l, lo, a);
      memcpy(u, up, b);
      text(Type::Char, l, u, 10);
      lo += a;
      up += b;
    }
  }
  static int utf8len(const char* s) {
    uint8_t c = uint8_t(*s);
    return c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
  }
};

const char RuLo1[] = "йцукенгшщзхъ", RuUp1[] = "ЙЦУКЕНГШЩЗХЪ";
const char RuLo2[] = "фывапролджэ", RuUp2[] = "ФЫВАПРОЛДЖЭ";
const char RuLo3[] = "ячсмитьбю", RuUp3[] = "ЯЧСМИТЬБЮ";

void rule(Row& r, int tenths) { r.add(Type::None, tenths); }
}  // namespace

void Keyboard::begin(int x, int y, int w, int h) {
  rx = x;
  ry = y;
  rw = w > 0 ? w : 1;
  rh = h > 0 ? h : 1;
  down = -1;
  layout();
}

void Keyboard::setRussian(bool v) {
  if (ru == v) return;
  ru = v;
  down = -1;
  layout();
}

void Keyboard::reset() {
  pg = Page::Letters;
  sh = ShiftState::Off;
  down = -1;
  layout();
}

void Keyboard::layout() {
  // Both orientations include the rest of printable ASCII for passwords and commands.
  const int rowCount = pg == Page::Symbols ? Rows + 1 : Rows;
  Row rows[Rows + 1];
  if (pg == Page::Letters) {
    if (ru) {
      rows[0].chars(RuLo1, RuUp1);
      rule(rows[1], 5);
      rows[1].chars(RuLo2, RuUp2);
      rule(rows[1], 5);
      rows[2].add(Type::Shift, 15);
      rows[2].chars(RuLo3, RuUp3);
      rows[2].add(Type::Erase, 15);
    } else {
      rows[0].chars("qwertyuiop", "QWERTYUIOP");
      rule(rows[1], 5);
      rows[1].chars("asdfghjkl", "ASDFGHJKL");
      rule(rows[1], 5);
      rows[2].add(Type::Shift, 15);
      rows[2].chars("zxcvbnm", "ZXCVBNM");
      rows[2].add(Type::Erase, 15);
    }
    Row& b = rows[3];
    b.add(Type::Symbols, 15);
    b.add(Type::Lang, 15);
    if (ru) b.text(Type::Char, "ё", "Ё", 10);
    b.text(Type::Char, ",", ",", 10);
    b.text(Type::Space, " ", " ", ru ? 30 : 40);
    b.text(Type::Char, ".", ".", 10);
    b.add(Type::Enter, 20);
    b.add(Type::Hide, 10);
  } else {
    rows[0].chars("1234567890", "1234567890");
    rows[1].chars("-/:;()$&@\"", "-/:;()$&@\"");
    rows[2].chars("#%*+=_?!'", "#%*+=_?!'");
    rows[2].add(Type::Erase, 15);
    const char extra[] = "[]{}<>\\|^`~";
    rows[3].chars(extra, extra);
    Row& b = rows[rowCount - 1];
    b.add(Type::Symbols, 15);
    b.add(Type::Lang, 15);
    b.text(Type::Char, ",", ",", 10);
    b.text(Type::Space, " ", " ", 30);
    b.text(Type::Char, ".", ".", 10);
    b.add(Type::Enter, 20);
    b.add(Type::Hide, 10);
  }
  n = 0;
  for (int r = 0; r < rowCount; r++) {
    int total = 0;
    for (int i = 0; i < rows[r].n; i++) total += rows[r].cells[i].units;
    int y0 = ry + r * rh / rowCount, y1 = ry + (r + 1) * rh / rowCount, cum = 0;
    for (int i = 0; i < rows[r].n; i++) {
      const Cell& c = rows[r].cells[i];
      int x0 = rx + cum * rw / total;
      cum += c.units;
      int x1 = rx + cum * rw / total;
      if (c.type == Type::None || n >= MaxKeys) continue;  // spacer: a gap, no key
      Key& k = keys[n++];
      k.x = x0;
      k.y = y0;
      k.w = x1 - x0;
      k.h = y1 - y0;
      k.type = c.type;
      memcpy(k.lower, c.lower, sizeof k.lower);
      memcpy(k.upper, c.upper, sizeof k.upper);
    }
  }
}

int Keyboard::hit(int px, int py) const {
  if (!inside(px, py)) return -1;
  for (int i = 0; i < n; i++)
    if (px >= keys[i].x && px < keys[i].x + keys[i].w && py >= keys[i].y && py < keys[i].y + keys[i].h) return i;
  return -1;
}

String Keyboard::legend(int i) const {
  if (i < 0 || i >= n) return String();
  const Key& k = keys[i];
  if (k.type != Type::Char && k.type != Type::Space) return String();
  return String(sh == ShiftState::Off ? k.lower : k.upper);
}

Event Keyboard::press(int i) {
  Event e;
  if (i < 0 || i >= n) return e;
  const Key& k = keys[i];
  down = -1;
  switch (k.type) {
    case Type::Char:
    case Type::Space:
      e.kind = Kind::Text;
      e.text = legend(i);
      if (sh == ShiftState::Once) {
        sh = ShiftState::Off;
        e.changed = true;
      }
      break;
    case Type::Shift:
      sh = sh == ShiftState::Off ? ShiftState::Once : sh == ShiftState::Once ? ShiftState::Caps : ShiftState::Off;
      e.changed = true;
      break;
    case Type::Erase: e.kind = Kind::Erase; break;
    case Type::Enter: e.kind = Kind::Enter; break;
    case Type::Hide: e.kind = Kind::Hide; break;
    case Type::Lang:
      ru = !ru;
      layout();
      e.changed = true;
      break;
    case Type::Symbols:
      pg = pg == Page::Letters ? Page::Symbols : Page::Letters;
      sh = ShiftState::Off;
      layout();
      e.changed = true;
      break;
    default: break;
  }
  return e;
}

int Keyboard::minKeyWidth() const {
  int m = 0x7fff;
  for (int i = 0; i < n; i++) m = keys[i].w < m ? keys[i].w : m;
  return n ? m : 0;
}
int Keyboard::minKeyHeight() const {
  int m = 0x7fff;
  for (int i = 0; i < n; i++) m = keys[i].h < m ? keys[i].h : m;
  return n ? m : 0;
}

#ifndef MM_TKB_NO_DRAW
namespace {
void thick(Adafruit_GFX& g, int x0, int y0, int x1, int y1, int t, uint16_t c) {
  for (int a = -t / 2; a <= t / 2; a++) {
    g.drawLine(x0 + a, y0, x1 + a, y1, c);
    g.drawLine(x0, y0 + a, x1, y1 + a, c);
  }
}
void icon(Adafruit_GFX& g, const Key& k, ShiftState sh, uint16_t fg, uint16_t bg) {
  int cx = k.x + k.w / 2, cy = k.y + k.h / 2, s = (k.w < k.h ? k.w : k.h) / 5;
  switch (k.type) {
    case Type::Shift:
      if (sh == ShiftState::Off) {
        g.fillTriangle(cx, cy - s, cx - s, cy, cx + s, cy, fg);
        g.fillRect(cx - s / 2, cy, s + 1, s, fg);
        g.fillTriangle(cx, cy - s + 5, cx - s + 5, cy - 1, cx + s - 5, cy - 1, bg);
        g.fillRect(cx - s / 2 + 3, cy - 1, s - 5, s - 2, bg);
      } else {
        g.fillTriangle(cx, cy - s, cx - s, cy, cx + s, cy, fg);
        g.fillRect(cx - s / 2, cy, s + 1, s, fg);
      }
      break;
    case Type::Erase: {
      int l = cx - s - s / 2, r = cx + s;
      g.fillTriangle(l, cy, cx - s / 2, cy - s, cx - s / 2, cy + s, fg);
      g.fillRect(cx - s / 2, cy - s, r - cx + s / 2, 2 * s + 1, fg);
      thick(g, cx - s / 4, cy - s / 2, cx + s / 2, cy + s / 2, 3, bg);
      thick(g, cx - s / 4, cy + s / 2, cx + s / 2, cy - s / 2, 3, bg);
      break;
    }
    case Type::Enter:
      thick(g, cx + s, cy - s, cx + s, cy, 4, fg);
      thick(g, cx - s, cy, cx + s, cy, 4, fg);
      g.fillTriangle(cx - s - s / 2, cy, cx - s + 2, cy - s / 2, cx - s + 2, cy + s / 2, fg);
      break;
    case Type::Hide:
      thick(g, cx - s, cy - s / 2, cx, cy + s / 2, 4, fg);
      thick(g, cx, cy + s / 2, cx + s, cy - s / 2, 4, fg);
      break;
    case Type::Space:
      thick(g, cx - k.w / 3, cy + s / 2, cx + k.w / 3, cy + s / 2, 3, fg);
      break;
    default: break;
  }
}
}  // namespace

void Keyboard::draw(Adafruit_GFX& g, U8G2_FOR_ADAFRUIT_GFX& f, const uint8_t* font) const {
  const uint16_t black = 0x0000, white = 0xffff;
  g.fillRect(rx, ry, rw, rh, white);
  f.setFont(font ? font : u8g2_font_inr24_t_cyrillic);
  f.setFontMode(1);
  for (int i = 0; i < n; i++) {
    const Key& k = keys[i];
    bool inv = i == down || (k.type == Type::Shift && sh == ShiftState::Caps);
    uint16_t fg = inv ? white : black, bg = inv ? black : white;
    int x = k.x + 2, y = k.y + 2, w = k.w - 4, h = k.h - 4;  // visual inset; the touch cell stays whole
    if (inv) g.fillRoundRect(x, y, w, h, 6, black);
    else {
      g.fillRoundRect(x, y, w, h, 6, white);
      g.drawRoundRect(x, y, w, h, 6, black);
      g.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 5, black);
    }
    String label;
    if (k.type == Type::Char) label = sh == ShiftState::Off ? k.lower : k.upper;
    else if (k.type == Type::Symbols) label = pg == Page::Letters ? "?123" : (ru ? "АБВ" : "ABC");
    else if (k.type == Type::Lang) label = ru ? "RU" : "EN";
    if (label.length()) {
      // Narrow portrait modifier keys need a smaller legend.
      if (rw == 540) {
        f.setFont(k.type == Type::Symbols ? u8g2_font_10x20_t_cyrillic : u8g2_font_inr24_t_cyrillic);
        f.setFontMode(1);
      }
      f.setForegroundColor(fg);
      f.setBackgroundColor(bg);
      int tw = f.getUTF8Width(label.c_str());
      int asc = f.getFontAscent(), desc = f.getFontDescent();  // desc is negative
      f.setCursor(k.x + (k.w - tw) / 2, k.y + (k.h + asc + desc) / 2);
      f.print(label.c_str());
    } else icon(g, k, sh, fg, bg);
  }
}
#endif

}  // namespace touchkb
#endif // MM_BOARD_T5 || MM_UI_PREVIEW || MM_TKB_NO_DRAW
