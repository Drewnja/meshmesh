// The T5 e-paper frame from the M9 canvas: x2 interface, the key strip and the on-screen keyboard (T5Screen.h).
// Built for the T5 and for the host preview (tools/ui_preview/build.sh t5).
#if defined(MM_BOARD_T5)
#include "T5Screen.h"
#include "T5Touch.h"
#include "UiIcons.h"
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <math.h>
#include <algorithm>


namespace t5screen {
View view;
namespace {
// M9 key codes (Ui.cpp enum Key).
enum : int { Enter = 13, Erase = 8, KeyMsg = 0x81, KeyHome = 0x82, KeyAt = 0x83, KeyAdv = 0x84, KeyMap = 0x85, KeyBack = 0x86,
             KeyMic = 0x88, KeySet = 0x90, KeyLeft = 0xb4, KeyUp = 0xb5, KeyDown = 0xb6, KeyRight = 0xb7 };
enum class Look : uint8_t { Text, Up, Down, Left, Right, Icon };
struct StripKey { int16_t x, y, w, h; int code; const char* label; Look look; Icon icon; };
constexpr int MaxStrip = 18;
StripKey strip[MaxStrip];
int stripCount = 0;
GFXcanvas8* canvas = nullptr;
U8G2_FOR_ADAFRUIT_GFX font;
touchkb::Keyboard kb;
uint8_t curve[256];
bool composed = false;
// The layout of a composed frame, for hit() (T5Screen.h: sequence / displayed). Four frames: one on the panel, one
// waiting, and slack for frames composed while a refresh runs (Ui.cpp skips composing then, so two are normal).
struct Layout {
  uint32_t seq = 0, at = 0;          // compose sequence (0: empty slot), millis() of compose
  bool keyboard = false, rotated = false, native = false, portrait = false;
  int top = 0;                       // first canvas row
  int stripCount = 0;
  StripKey strip[MaxStrip];
  touchkb::Keyboard kb;
};
constexpr int Layouts = 4;
Layout layouts[Layouts];
uint32_t seqNow = 0, seqShown = 0;
const Layout& newest() { return layouts[seqNow % Layouts]; }
const Layout& onPanel() {
  const Layout& l = layouts[seqShown % Layouts];
  return seqShown && l.seq == seqShown ? l : newest();
}

void add(int x, int y, int w, int h, int code, const char* label, Look look = Look::Text, Icon icon = IcChat) {
  if (stripCount < MaxStrip) strip[stripCount++] = {int16_t(x), int16_t(y), int16_t(w), int16_t(h), code, label, look, icon};
}
// The strip for the frame being composed: rows of whole cells, no gaps (as the keyboard: every pixel is a key).
void layoutStrip(bool keyboard) {
  stripCount = 0;
  const int x = StripX, w2 = StripW / 2, w3 = StripW / 3;
  if (keyboard) {  // 320x240 beside the window: the keyboard has its own Enter, erase and language keys
    add(x, 0, w2, 120, KeyBack, "BACK");
    add(x + w2, 0, StripW - w2, 120, KeyUp, "", Look::Up);
    add(x, 120, w2, 120, Enter, "OK");
    add(x + w2, 120, StripW - w2, 120, KeyDown, "", Look::Down);
    return;
  }
  const int h = Height / 6;  // 90 px rows
  add(x, 0, w2, h, KeyBack, "BACK");
  add(x + w2, 0, StripW - w2, h, KeyHome, "HOME");
  add(x, h, w2, h, KeyMsg, "MSG", Look::Icon, IcChat);
  add(x + w2, h, StripW - w2, h, KeyMap, "MAP", Look::Icon, IcPin);
  add(x, 2 * h, w3, h, Erase, "DEL");
  add(x + w3, 2 * h, w3, h, KeyUp, "", Look::Up);
  add(x + 2 * w3, 2 * h, StripW - 2 * w3, h, KeyKeyboard, "KBD");
  add(x, 3 * h, w3, h, KeyLeft, "", Look::Left);
  add(x + w3, 3 * h, w3, h, Enter, "OK");
  add(x + 2 * w3, 3 * h, StripW - 2 * w3, h, KeyRight, "", Look::Right);
  add(x, 4 * h, w3, h, KeySet, "CTRL", Look::Icon, IcGear);
  add(x + w3, 4 * h, w3, h, KeyDown, "", Look::Down);
  add(x + 2 * w3, 4 * h, StripW - 2 * w3, h, KeyAdv, "ADV", Look::Icon, IcRadio);
  add(x, 5 * h, w2, Height - 5 * h, KeyMic, "LOCK", Look::Icon, IcLock);
  add(x + w2, 5 * h, StripW - w2, Height - 5 * h, KeyAt, "RU/EN");
}
void drawKey(const StripKey& k) {
  auto& g = *canvas;
  bool off = (k.code == KeyKeyboard && (!view.textPage || view.keyboard)) || (k.code == KeyAt && (!view.textPage || view.langLocked));
  uint16_t ink = off ? 128 : 0;  // a disabled key: one uniform 50% tone (a regular pattern in 1 bit)
  int x = k.x + 5, y = k.y + 5, w = k.w - 10, h = k.h - 10, cx = k.x + k.w / 2, cy = k.y + k.h / 2;
  g.fillRoundRect(x, y, w, h, 10, 255);
  for (int i = 0; i < 3; i++) g.drawRoundRect(x + i, y + i, w - 2 * i, h - 2 * i, 10 - i, ink);
  const int s = 18;
  switch (k.look) {
    case Look::Up: g.fillTriangle(cx - s, cy + s / 2, cx + s, cy + s / 2, cx, cy - s, ink); return;
    case Look::Down: g.fillTriangle(cx - s, cy - s / 2, cx + s, cy - s / 2, cx, cy + s, ink); return;
    case Look::Left: g.fillTriangle(cx + s / 2, cy - s, cx + s / 2, cy + s, cx - s, cy, ink); return;
    case Look::Right: g.fillTriangle(cx - s / 2, cy - s, cx - s / 2, cy + s, cx + s, cy, ink); return;
    default: break;
  }
  const char* label = k.code == KeyAt ? (view.russian ? "RU" : "EN") : k.label;
  bool big = k.code == Enter, stacked = k.look == Look::Icon && k.w < 150;  // a third of the strip: icon over the name
  font.setFont(big ? u8g2_font_helvB24_tr : stacked ? u8g2_font_helvB14_tr : u8g2_font_helvB18_tr);
  font.setFontMode(1);
  font.setForegroundColor(ink);
  int tw = font.getUTF8Width(label), asc = font.getFontAscent();
  if (stacked) {
    drawIcon(g, k.icon, cx, cy - 12, 13, ink, 255, 128);
    font.setCursor(cx - tw / 2, cy + 26);
  } else if (k.look == Look::Icon) {
    drawIcon(g, k.icon, k.x + 34, cy, 14, ink, 255, 128);
    font.setCursor(k.x + 58 + (k.w - 58 - 10 - tw) / 2, cy + asc / 2);
  } else
    font.setCursor(cx - tw / 2, cy + asc / 2);
  font.print(label);
}
}  // namespace

namespace {
inline int lum(uint16_t c) {
  int r = (c >> 11) * 255 / 31, g = (c >> 5 & 63) * 255 / 63, b = (c & 31) * 255 / 31;
  return (r * 77 + g * 150 + b * 29) >> 8;
}
// The M9 colours by luminance: the background and black bars (l <= 19), the surfaces - cards, bubbles, focus fills, hint
// chips (l 20..72), the colours (accents, dim and faint text, l 73..199: ink on paper, a fill on a badge) and the light ink of
// M9 (text and icons, l >= 200: black on paper, but white where it stands on a colour fill, like the number of a badge).
enum Cls : uint8_t { Bg, Surf, Ink, Light };
inline Cls cls(uint16_t c) { int l = lum(c); return l <= 19 ? Bg : l <= 72 ? Surf : l < 200 ? Ink : Light; }
}  // namespace

uint8_t gray(uint16_t c, bool natural) {
  int l = lum(c);
  int v = natural ? l : curve[255 - l];
  return uint8_t((v * 15 + 127) / 255 * 17);  // 16 levels, as the panel shows them
}
// The interface in pure black and white (1 bit: a Bayer-dithered gray is a noisy pattern on text and cards, and any
// frame with many mid tones would need the flashing 4-bpp refresh): ink black, backgrounds white, a surface white with a
// 1 canvas px (2 panel px) black outline where it meets the background.
static uint8_t mono(const uint16_t* in, int cx, int cy) {
  switch (cls(in[cx])) {
    case Bg: return 255;
    case Ink: return 0;
    case Light:  // light ink: white on a colour fill (an Ink pixel within 2 px), otherwise black text
      for (int d = 1; d <= 2; d++) {
        if (cx - d >= 0 && cls(in[cx - d]) == Ink) return 255;
        if (cx + d < CanvasW && cls(in[cx + d]) == Ink) return 255;
        if (cy - d >= 0 && cls(in[cx - d * CanvasW]) == Ink) return 255;
        if (cy + d < CanvasH && cls(in[cx + d * CanvasW]) == Ink) return 255;
      }
      return 0;
    default: break;
  }
  if (cx > 0 && cls(in[cx - 1]) == Bg) return 0;
  if (cx < CanvasW - 1 && cls(in[cx + 1]) == Bg) return 0;
  if (cy > 0 && cls(in[cx - CanvasW]) == Bg) return 0;
  if (cy < CanvasH - 1 && cls(in[cx + CanvasW]) == Bg) return 0;
  return 255;
}

bool begin() {
  if (canvas) return true;
  // Inverted luminance through a darkening curve: the M9 ink (0xe4e9ee) black, dim text dark gray, cards light gray,
  // the background (0x080c11) and the black bars pure white.
  for (int v = 0; v < 256; v++) curve[v] = v >= 236 ? 255 : uint8_t(lroundf(255.f * powf(v / 255.f, 1.6f)));
  canvas = new GFXcanvas8(Width, Height);
  if (!canvas || !canvas->getBuffer()) { delete canvas; canvas = nullptr; return false; }
  font.begin(*canvas);
  kb.begin(0, KeyboardY, Width, KeyboardH);
  return true;
}
touchkb::Keyboard& keyboard() { return kb; }
const uint8_t* frame() { return composed && canvas ? canvas->getBuffer() : nullptr; }
int windowTop() { return newest().top; }
bool keyboardShown() { return newest().keyboard; }
bool portrait() { return onPanel().portrait; }
bool rotated() { return onPanel().rotated; }
uint32_t sequence() { return seqNow; }
void displayed(uint32_t seq) { seqShown = seq; }
touchkb::Event press(int index) {
  touchkb::Keyboard k = onPanel().kb;  // the keyboard as it was drawn
  k.setPressed(-1);
  touchkb::Event e = k.press(index);
  kb = k;                              // its new state becomes the live one (t5View re-applies the language rule)
  return e;
}

const uint8_t* compose(const uint16_t* src) {
  if (!begin()) return nullptr;
  auto& g = *canvas;
  uint8_t* px = g.getBuffer();
  memset(px, 255, Width * Height);
  const bool shownKeyboard = view.keyboard;
  int rows = shownKeyboard ? WindowRows : CanvasH, y0 = shownKeyboard ? 0 : UiTop;
  const int top = shownKeyboard ? constrain(view.focusBottom + 1 - WindowRows, 0, CanvasH - WindowRows) : 0;
  g.setRotation(view.portrait ? 1 : 0);
  if (kb.w() != g.width()) kb.begin(0, view.portrait ? 512 : KeyboardY, g.width(), view.portrait ? 448 : KeyboardH);
  if (view.native && shownKeyboard) {
    view.native(g);
    kb.draw(g, font);
  } else if (view.portrait) {
    // Shared 4:3 applications keep their aspect ratio. Write rotated columns directly.
    if (!view.native || view.shared) for (int x=0; x<Height; ++x) {
      int cx=x*CanvasW/Height;
      uint8_t* out=px+x*Width+Width-1;
      for (int y=0; y<405; ++y) {
        int cy=y*CanvasH/405;
        const uint16_t* in=src+cy*CanvasW;
        bool nat=cx>=view.natX && cx<view.natX+view.natW && cy>=view.natY && cy<view.natY+view.natH;
        out[-y]=nat?gray(in[cx],true):mono(in,cx,cy);
      }
    }
    if (view.native) view.native(g);
    else {
      layoutStrip(shownKeyboard);
      for (int i=0; i<stripCount; ++i) {
        auto& k=strip[i];
        if (shownKeyboard) { k.x=i*135; k.w=135; k.y=408; k.h=100; }
        else {
          int row=k.y/90;
          int left=(k.x-StripX)*Height/StripW;
          k.w=(k.x+k.w-StripX)*Height/StripW-left;
          k.x=left; k.y=408+row*92; k.h=92;
        }
        drawKey(k);
      }
      if (shownKeyboard) kb.draw(g,font);
    }
  } else {
    if (!view.native || view.shared) for (int r = 0; r < rows; r++) {
      int cy = top + r;
      const uint16_t* in = src + cy * CanvasW;
      uint8_t* out = px + (y0 + r * Scale) * Width;
      bool natRow = view.natW > 0 && cy >= view.natY && cy < view.natY + view.natH;
      for (int cx = 0; cx < CanvasW; cx++) {
        bool nat = natRow && cx >= view.natX && cx < view.natX + view.natW;
        uint8_t v = nat ? gray(in[cx], true) : mono(in, cx, cy);
        out[cx * 2] = out[cx * 2 + 1] = v;
      }
      memcpy(out + Width, out, UiW);
    }
    if (view.native) view.native(g);
    else {
      // The interface and the strip apart: a 2 px rule; the keyboard has its own top edge.
      g.fillRect(UiW, 0, 2, shownKeyboard ? KeyboardY : Height, 0);
      if (!shownKeyboard) {
        g.drawFastHLine(0, UiTop - 1, UiW, 0);
        g.drawFastHLine(0, UiTop + UiH, UiW, 0);
      }
      layoutStrip(shownKeyboard);
      for (int i = 0; i < stripCount; i++) drawKey(strip[i]);
      if (shownKeyboard) {
        g.fillRect(0, KeyboardY - 2, Width, 2, 0);
        kb.draw(g, font);
      }
    }
  }
  g.setRotation(0);
  if (view.rotate) std::reverse(px, px + Width * Height);  // 180 degrees = the bytes in reverse order
  composed = true;
  // Remember how this frame is laid out, for touches while it is the one on the panel.
  Layout& l = layouts[++seqNow % Layouts];
  if (!seqNow) l = layouts[++seqNow % Layouts];  // 0 means "none": skip it on wrap-around
  l.seq = seqNow; l.at = millis(); l.keyboard = shownKeyboard; l.rotated = view.rotate; l.top = view.native ? 0 : top;
  l.native = !!view.native; l.portrait = view.portrait;
  if (l.portrait) l.top = 0;
  l.stripCount = view.native ? 0 : stripCount; std::copy(strip, strip + stripCount, l.strip); l.kb = kb;
  return px;
}

Area hit(int px, int py, int& a, int& b) {
  a = b = 0;
  const Layout& l = onPanel();
  if (l.rotated) { px = Width - 1 - px; py = Height - 1 - py; }  // the point of the frame before it was turned
  if (px < 0 || py < 0 || px >= Width || py >= Height) return Area::None;
  if (l.portrait != newest().portrait) return Area::None;
  if (l.portrait) { int x = py; py = Width - 1 - px; px = x; }
  if (l.keyboard && l.kb.inside(px, py)) {
    a = l.kb.hit(px, py);
    return a < 0 ? Area::None : Area::Keyboard;
  }
  if (l.native) {
    if (&l != &newest() && millis() - newest().at < 2000) return Area::None;
    a = px; b = py;
    return Area::Native;
  }
  for (int i = 0; i < l.stripCount; i++) {  // strip keys are fixed M9 key codes: valid whatever the page now
    const StripKey& k = l.strip[i];
    if (px >= k.x && px < k.x + k.w && py >= k.y && py < k.y + k.h) { a = k.code; return Area::Key; }
  }
  if (l.portrait) {
    if (py>=405 || (&l!=&newest() && millis()-newest().at<2000)) return Area::None;
    a=px*CanvasW/Height; b=py*CanvasH/405;
    return Area::Ui;
  }
  if (px >= UiW) return Area::None;
  int y0 = l.keyboard ? 0 : UiTop, rows = l.keyboard ? WindowRows : CanvasH;
  if (py < y0 || py >= y0 + rows * Scale) return Area::None;
  // The interface under the finger is older than the one the UI now holds: its rows and tiles may have moved.
  const Layout& n = newest();
  if (&l != &n && millis() - n.at < 2000) return Area::None;
  a = px / Scale;
  b = l.top + (py - y0) / Scale;
  return Area::Ui;
}
}  // namespace t5screen
#endif  // MM_BOARD_T5
