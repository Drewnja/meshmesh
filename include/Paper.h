#pragma once
// Seam between the shared interface and the e-paper driver of the LilyGO T5 (docs/t5-plan.md).
// HardwareT5::flush() hands the finished 320x240 RGB565 frame to show(); stage 3 implements it in
// PaperT5.cpp (FastEPD, its own task: the last frame wins, changed bands only, the radio never waits).
#include <stdint.h>
namespace paper {
bool begin();                                          // power up the panel driver; false: no panel
bool ready();                                          // begin() succeeded
void show(const uint16_t* rgb565,int w,int h);         // queue a frame; returns at once
void clear();                                          // full clear refresh, on request
}
