// Host test of the on-screen touch keyboard (logic only, no drawing). Build and run from the repository root:
//   c++ -std=gnu++17 -Wall -Wextra -DMM_TKB_NO_DRAW -Itools/ui_preview/shim -Iinclude tests/touch_keyboard_test.cpp src/TouchKeyboard.cpp -o /tmp/tkb_test && /tmp/tkb_test
#include "TouchKeyboard.h"
#include <stdio.h>
#include <string>
HardwareSerialShim Serial;EspShim ESP;
using namespace touchkb;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int findText(const Keyboard& k, const char* t) {
  for (int i = 0; i < k.count(); i++) if (k.legend(i) == t) return i;
  return -1;
}
// Type one string through hit()+press() at key centers, returning the text produced.
static bool typeable(Keyboard& k, const char* t) {
  int i = findText(k, t);
  if (i < 0) return false;
  const Key& key = k.key(i);
  Event e = k.press(k.hit(key.x + key.w / 2, key.y + key.h / 2));
  return e.kind == Kind::Text && e.text == t;
}
static int find(const Keyboard& k, Type t) {
  for (int i = 0; i < k.count(); i++) if (k.key(i).type == t) return i;
  return -1;
}

static void geometry(int w, int h) {
  Keyboard k;
  k.begin(0, 540 - h, w, h);
  for (int ru = 0; ru < 2; ru++)
    for (int pg = 0; pg < 2; pg++) {
      k.setRussian(ru);
      k.reset();
      if (pg) k.press(find(k, Type::Symbols));
      CHECK(k.page() == (pg ? Page::Symbols : Page::Letters));
      int total = 0;
      for (int i = 0; i < k.count(); i++) {
        const Key& a = k.key(i);
        total += a.w * a.h;
        CHECK(a.w > 0 && a.h > 0);
        CHECK(a.x >= 0 && a.x + a.w <= w && a.y >= 540 - h && a.y + a.h <= 540);
        int cx = a.x + a.w / 2, cy = a.y + a.h / 2;
        CHECK(k.hit(cx, cy) == i);
        CHECK(k.hit(a.x, a.y) == i);                      // borders belong to their key
        CHECK(k.hit(a.x + a.w - 1, a.y + a.h - 1) == i);
        CHECK(k.hit(a.x + a.w - 1, a.y) == i);
        CHECK(k.hit(a.x, a.y + a.h - 1) == i);
        CHECK(k.hit(a.x + a.w, cy) != i);                 // one pixel outside is another key or a spacer
        CHECK(k.hit(cx, a.y + a.h) != i);
      }
      // Cells never overlap: no pixel is claimed twice (checked by area and by the pixel scan).
      int covered = 0;
      for (int y = 540 - h; y < 540; y++)
        for (int x = 0; x < w; x++) {
          int i = k.hit(x, y);
          if (i >= 0) { covered++; const Key& a = k.key(i); CHECK(x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h); }
        }
      CHECK(covered == total);
      CHECK(k.hit(-1, 540 - h) == -1 && k.hit(0, 540 - h - 1) == -1 && k.hit(w, 540 - 1) == -1 && k.hit(0, 540) == -1);
    }
  // Key sizes: 8 mm is 74 px at 0.108 mm/px.
  Keyboard r;
  r.begin(0, 540 - h, w, h);
  r.setRussian(true);
  CHECK(r.minKeyWidth() >= 74 || w < 888);
  CHECK(r.minKeyHeight() >= (h >= 300 ? 74 : 60));
  printf("  %dx%d: min key %dx%d px (%.1f x %.1f mm)\n", w, h, r.minKeyWidth(), r.minKeyHeight(), r.minKeyWidth() * 0.108, r.minKeyHeight() * 0.108);
}

int main() {
  const char* ruLo = "абвгдеёжзийклмнопрстуфхцчшщъыьэюя";
  const char* ruUp = "АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ";
  auto each = [](const char* s, auto fn) {
    for (const char* p = s; *p;) { int n = uint8_t(*p) < 0x80 ? 1 : 2; fn(std::string(p, n)); p += n; }
  };

  geometry(960, 270);
  geometry(960, 300);
  geometry(540, 448);
  for (int w : {540,960}) {
    Keyboard symbols;
    symbols.begin(0,w==540?512:240,w,w==540?448:300);
    symbols.press(find(symbols,Type::Symbols));
    for (char c=33;c<=126;c++) if (!isalpha(c)) {
      char symbol[]={c,0};
      CHECK(typeable(symbols,symbol));
    }
  }

  Keyboard k;
  k.begin(0, 240, 960, 300);
  k.setRussian(true);
  CHECK(k.russian());

  // All 33 Russian letters, both cases: lower directly, upper through one-shot Shift.
  int count = 0;
  each(ruLo, [&](const std::string& s) { CHECK(typeable(k, s.c_str())); count++; });
  CHECK(count == 33);
  count = 0;
  each(ruUp, [&](const std::string& s) {
    int sh = find(k, Type::Shift);
    CHECK(k.press(sh).changed && k.shift() == ShiftState::Once);
    CHECK(typeable(k, s.c_str()));
    CHECK(k.shift() == ShiftState::Off);  // one-shot returns to lower case after a letter
    count++;
  });
  CHECK(count == 33);

  // Caps: double tap keeps capitals, third tap releases.
  int sh = find(k, Type::Shift);
  k.press(sh); k.press(sh);
  CHECK(k.shift() == ShiftState::Caps);
  CHECK(typeable(k, "Ж") && typeable(k, "Ё") && k.shift() == ShiftState::Caps);
  k.press(sh);
  CHECK(k.shift() == ShiftState::Off);
  CHECK(typeable(k, "ж"));

  // Space, punctuation, erase, enter, hide.
  CHECK(k.press(find(k, Type::Space)).text == " ");
  CHECK(typeable(k, ",") && typeable(k, "."));
  CHECK(k.press(find(k, Type::Erase)).kind == Kind::Erase);
  CHECK(k.press(find(k, Type::Enter)).kind == Kind::Enter);
  CHECK(k.press(find(k, Type::Hide)).kind == Kind::Hide);
  CHECK(k.press(-1).kind == Kind::None && k.press(999).kind == Kind::None);

  // Language toggle: the key flips RU<->EN, the setter does the same, Latin letters exist, Yo goes away.
  CHECK(k.press(find(k, Type::Lang)).changed);
  CHECK(!k.russian());
  CHECK(findText(k, "ё") < 0 && findText(k, "ж") < 0);
  each("abcdefghijklmnopqrstuvwxyz", [&](const std::string& s) { CHECK(typeable(k, s.c_str())); });
  each("ABCDEFGHIJKLMNOPQRSTUVWXYZ", [&](const std::string& s) {
    k.press(find(k, Type::Shift));
    CHECK(typeable(k, s.c_str()));
  });
  k.setRussian(true);
  CHECK(findText(k, "ё") >= 0);
  k.setRussian(false);
  k.setRussian(false);
  CHECK(!k.russian());

  // Symbols page: digits and symbols, back to letters keeps the language, shift is cleared on switching.
  k.press(find(k, Type::Shift));
  int sym = find(k, Type::Symbols);
  CHECK(k.press(sym).changed && k.page() == Page::Symbols && k.shift() == ShiftState::Off);
  each("0123456789-/:;()$&@\"#%*+=_?!',.", [&](const std::string& s) { CHECK(typeable(k, s.c_str())); });
  CHECK(find(k, Type::Shift) < 0 && find(k, Type::Erase) >= 0 && find(k, Type::Enter) >= 0 && find(k, Type::Hide) >= 0);
  CHECK(k.press(find(k, Type::Lang)).changed && k.russian() && k.page() == Page::Symbols);
  k.press(find(k, Type::Symbols));
  CHECK(k.page() == Page::Letters && k.russian() && findText(k, "ж") >= 0);

  // reset() clears page and Shift but not the language; begin() re-lays-out for a new region.
  k.press(find(k, Type::Shift));
  k.press(find(k, Type::Symbols));
  k.reset();
  CHECK(k.page() == Page::Letters && k.shift() == ShiftState::Off && k.russian());
  k.begin(0, 270, 960, 270);
  CHECK(k.hit(480, 400) >= 0 && k.key(0).y == 270);

  // Pressed highlight is state only and is cleared by press().
  k.setPressed(3);
  CHECK(k.pressed() == 3);
  k.press(3);
  CHECK(k.pressed() == -1);

  // Every text produced is valid UTF-8 of one or two bytes per letter.
  for (int i = 0; i < k.count(); i++) { String t = k.legend(i); CHECK(t.length() <= 2); }

  printf(fails ? "touch_keyboard_test: %d FAILED\n" : "touch_keyboard_test: OK\n", fails);
  return fails ? 1 : 0;
}
