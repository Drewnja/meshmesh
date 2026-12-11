#pragma once
// E-paper driver of the LilyGO T5 E-Paper S3 Pro H752-01 (ED047TC1 960x540, TPS65185, FastEPD BB_PANEL_EPDIY_V7).
// The compositor hands finished landscape frames to show(): 8-bit gray, 1 byte per pixel, 0 = black,
// 255 = white, row-major, width*height bytes. show() copies the frame and returns; a task on core 0 draws it
// (the last frame wins), so the radio, USB and BLE never wait for the panel. Refresh policy, quantization and
// band diff: include/PaperFrame.h, docs/t5-paper.md.
#include <stdint.h>
namespace paper {
constexpr int Width=960,Height=540;
enum class Hint:uint8_t{Auto,Mono,Gray}; // Auto: 4 bpp only when the frame needs it (paperframe::needsGray)
bool begin();                 // power up the panel driver and start the task; false: no panel (or no PSRAM)
bool ready();                 // begin() succeeded
void show(const uint8_t* gray,int w,int h,Hint hint=Hint::Auto); // queue a frame (w,h must be 960x540)
void clear();                 // next refresh is a full one with the slow flashing clear (ghosting cleanup)
void sleep();                 // wait for a running refresh, then make sure the panel HV is off; before deep sleep
bool idle();                  // nothing queued and nothing drawing
const char* model();          // "ED047TC1 FastEPD EPDIY_V7" or "none"
struct Stats{uint32_t frames,bands,fullMono,fullGray,errors,lastMs;};
Stats stats();                // counters for diagnostics
// Stage-2 seam, kept for HardwareT5::flush until the compositor (stage 4) replaces it: a 320x240 RGB565 frame,
// converted to gray and scaled x2 into the 640x480 area at the top left of the panel (the rest stays white).
void show(const uint16_t* rgb565,int w,int h);
}
