#pragma once
// Frame logic of the T5 e-paper driver (Paper.h), free of Arduino and FastEPD so the host test
// (tests/paper_frame_test.cpp) and the simulator (tools/ui_preview) see exactly what the panel gets.
// Input: 8-bit grayscale, 1 byte per pixel, 0 = black, 255 = white, row-major, stride = width.
// Output formats match FastEPD at rotation 0 (BB_PANEL_EPDIY_V7, native 960x540 landscape):
//   1 bpp: MSB = leftmost pixel, bit 1 = white, stride (w+7)/8;
//   4 bpp: two pixels per byte, the even (left) pixel in the HIGH nibble, 0 = black .. 15 = white, stride (w+1)/2.
#include <stdint.h>
#include <stddef.h>
namespace paperframe {
constexpr int Width=960,Height=540;

// Ordered (Bayer 4x4) dither to 1 bpp. Deterministic and position-bound: the same input gives the same bits,
// so unchanged rows stay unchanged and the row diff of the 8-bit frames is the diff of what the panel shows.
// 0 stays black and 255 white; mid grays (UI highlights, anti-aliased edges) become patterns.
uint8_t ditherBit(uint8_t gray,int x,int y);              // 1 = white
void toMono(const uint8_t* gray,int w,int h,uint8_t* out); // dithered 1 bpp, out (w+7)/8*h bytes
void toThreshold(const uint8_t* gray,int w,int h,uint8_t* out,uint8_t level=128); // plain threshold: gray>=level -> white
void toGray4(const uint8_t* gray,int w,int h,uint8_t* out); // 16 levels (gray>>4), out (w+1)/2*h bytes

// What the panel will show for a pixel, back in 8-bit gray (for the simulator).
enum class Depth:uint8_t{Mono,Gray4};
uint8_t shown(uint8_t gray,int x,int y,Depth d);
void preview(const uint8_t* gray,int w,int h,Depth d,uint8_t* out); // out: w*h bytes

// Does the frame need 16 levels? True when more than GrayPermille of its pixels are mid tones (GrayLow..GrayHigh):
// a map or a picture. UI frames (black text, white background, a few anti-aliased edges and highlight bars)
// stay 1 bpp, which refreshes fast and without the full-screen flash a 4-bpp update needs.
constexpr uint8_t GrayLow=40,GrayHigh=215;
constexpr int GrayPermille=80;
bool needsGray(const uint8_t* gray,int w,int h);

// Changed bands between two frames: inclusive row and column ranges. Rows that differ are grouped; groups
// whose gap is at most `gap` unchanged rows merge into one band (a few extra rows cost less than another
// refresh pass). At most `max` bands: the rest merge into the last one. Returns the number of bands.
struct Band{int y0,y1,x0,x1;};
int bands(const uint8_t* before,const uint8_t* after,int w,int h,Band* out,int max,int gap=16);

// Refresh policy (PaperT5.cpp follows it; documented in docs/t5-paper.md).
enum class Action:uint8_t{
  None,        // nothing changed
  Bands,       // 1 bpp, only the changed bands (each a clipped short black/white pass)
  FullMono,    // 1 bpp, whole screen with the flashing clear: removes ghosting
  FullGray     // 4 bpp, whole screen with the flashing clear
};
struct State{int sinceFull=0;bool lastGray=false;};
constexpr int BandsPerFull=24;   // partial refreshes before a cleaning full one
constexpr int FullRowsPercent=50; // changed rows above this share of the height: one full refresh instead
// changedRows: the summed height of the bands; gray: needsGray() of the new frame; force: a requested clear.
Action plan(State& s,int nBands,int changedRows,int height,bool gray,bool force);
}
