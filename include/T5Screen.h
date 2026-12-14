#pragma once
// Native pages draw directly on the frame. The following diagram describes Alternative UI.
// Compositor of the LilyGO T5 E-Paper S3 Pro frame (docs/t5-plan.md, stage 4). The M9 interface (Ui.cpp) keeps
// drawing into its 320x240 RGB565 canvas; compose() turns it into the 960x540 landscape 8-bit gray frame that
// paper::show takes (0 black, 255 white, 1 byte a pixel, rows top to bottom):
//
//   normal                                   text input (chat composer, an edited field)
//   +----------------------------+---------+  +----------------------------+---------+
//   | 30 px margin               | BACK HOME|  | canvas rows top..top+119   | BACK  ^ |
//   | canvas x2 (nearest), 640x480| MSG  MAP |  | x2: 640x240, the text field|  OK   v |
//   |                            | DEL ^ KBD|  +----------------------------+---------+
//   |                            | <  OK  > |  | on-screen keyboard 960x300 (TouchKeyboard.h): |
//   |                            | CTRL v ADV|  | keys 75 px high (8 mm), 80 px wide on the RU  |
//   | 30 px margin               | LOCK RU/EN|  | top row                                       |
//   +----------------------------+---------+  +----------------------------------------------+
//
// Rotation (View::rotate): the finished 960x540 frame is turned half a circle in place (that is a byte reversal, since the
// frame is 1 byte a pixel); hit() maps the panel point back before it looks at the strip, the keyboard and the canvas.
//
// Integer x2 keeps the 6x13 / 10x20 bitmap fonts crisp (12x26 px letters). The strip holds the M9 function row:
// a tap on a key is uiKey(code) with the M9 key code. Colours: the M9 dark theme is inverted into black on white
// (luminance, then a darkening curve and 16 gray levels for the panel); the area set in View::natural (map tiles)
// keeps its own luminance. The module knows no UI state: Ui.cpp fills `view` before each hardware.flush().
#include <Arduino.h>
#include <stdint.h>
#include "TouchKeyboard.h"

#include "Paper.h" // paper::show takes the composed frame

class GFXcanvas8;
namespace t5screen {
constexpr int Width = 960, Height = 540, Scale = 2;
constexpr int CanvasW = 320, CanvasH = 240;
constexpr int UiW = CanvasW * Scale, UiH = CanvasH * Scale, UiTop = (Height - UiH) / 2;  // 640x480 at y 30
constexpr int StripX = UiW, StripW = Width - UiW;                                       // 320 px on the right
constexpr int KeyboardH = 300, KeyboardY = Height - KeyboardH;                          // 4 rows of 75 px
constexpr int WindowRows = KeyboardY / Scale;  // canvas rows shown above the keyboard: 120
// Strip key codes that are not M9 keys.
constexpr int KeyKeyboard = 0x1f0;  // brings the hidden keyboard back

struct View {
  void (*native)(GFXcanvas8&) = nullptr;
  bool portrait = false;  // layout of this frame, chosen independently for text entry
  bool shared = false;  // draw a shared application canvas before its touch actions

  bool grayFrame = false; // image frame (spectrum waterfall); trace-only remains 1-bit
  bool keyboard = false;    // show the keyboard and the window over the text field
  bool textPage = false;    // a text field is open (the KBD key is live)
  int focusBottom = 239;    // keyboard: the last canvas row of the text field (the window ends there)
  int16_t natX = 0, natY = 0, natW = 0, natH = 0;  // canvas area in its real colours (map tiles), not inverted
  bool russian = true;      // the RU/EN key legend
  bool rotate = false;      // the whole frame is turned 180 degrees (USB on the other side), touch is mapped back
  bool langLocked = false;  // the field takes Latin only (keys, passwords, commands): RU/EN drawn disabled
};
extern View view;

bool begin();                       // the frame and fonts (PSRAM on the board); false: no memory
touchkb::Keyboard& keyboard();      // placed at 0,KeyboardY 960x300
const uint8_t* compose(const uint16_t* canvas);  // the whole frame from the canvas and `view`
const uint8_t* frame();             // the last composed frame (nullptr before the first)
int windowTop();                    // first canvas row of the last composed frame (0 without the keyboard)
bool keyboardShown();               // the last composed frame has the keyboard
bool portrait();                     // orientation on the panel for swipe mapping
bool rotated();                     // the frame on the panel is turned 180 degrees: hit() takes panel points of it, swipes flip

// Touch is hit-tested against the frame the panel shows, not the newest composed one: an e-paper refresh takes
// hundreds of ms, and a finger aims at what it sees. compose() numbers frames (sequence(), handed to paper::show as
// the tag) and keeps the layout of the last few: strip, keyboard (a copy with its page, Shift and language), window
// and rotation. displayed(tag) says which one is on the panel (paper::shown(); 0 or an unknown tag: the newest).
uint32_t sequence();                // the number of the last composed frame
void displayed(uint32_t seq);       // the frame on the panel now

enum class Area : uint8_t { None, Ui, Key, Keyboard, Native };
// A panel point of the displayed frame: Ui -> a,b canvas x,y; Key -> a = key code (M9 or KeyKeyboard);
// Keyboard -> a = key index of that frame's keyboard, for press(); None: a margin or a gap, or a canvas tap on a frame
// older than the newest one (the interface under the finger has changed since: like the M9 "dirty" guard), unless
// the newest frame has waited for the panel for more than 2 s (a failing panel must not lock the interface).
Area hit(int px, int py, int& a, int& b);
// Applies a key index from hit() as the keyboard of the displayed frame: the live keyboard() takes that frame's
// state (page, Shift, language) first, so a letter typed during a refresh is the one that was drawn under the finger.
touchkb::Event press(int index);

uint8_t gray(uint16_t rgb565, bool natural);  // the colour mapping (exposed for the checks)
}  // namespace t5screen
