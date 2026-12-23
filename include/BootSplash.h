#pragma once
// Start-up screen of the ThinkNode M9: five mesh nodes joined into an "M". Light runs along the letter as the start-up
// really advances. Frames are drawn by the start-up code itself between its steps: the SD card and the LR1110 share
// the SPI bus with the panel, so there is no second task, and nothing waits for the picture.
#include "Board.h"
#if defined(MM_BOARD_M9)
#include <stdint.h>
namespace splash {
void begin();               // the first frame, complete by itself; needs the canvas and the panel
void step(uint8_t percent); // a stage is finished; at most one short frame, no bus transaction may be open
void wait(uint32_t ms);     // delay() for the waits the hardware needs anyway; never longer than delay()
void end();                 // the finished mark, right before the interface draws its first page

// Pixels only (tests/m9splash_host): the window of a 320x240 RGB565 frame. at: 0..1 of the way along the letter.
void paint(uint16_t* frame,int x,int y,int w,int h,float at,bool done);
struct Stats {uint32_t frames=0,firstUs=0,frameUs=0,maxUs=0,shownMs=0;};
const Stats& stats();
}
#endif
