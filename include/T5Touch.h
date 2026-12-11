#pragma once
// GT911 touch of the LilyGO T5 E-Paper S3 Pro (src/T5Touch.cpp, docs/t5-hardware.md).
// read(): the gestures of the T-Deck's Hardware::readTouch (src/HardwareTDeck.cpp) - 't' tap at x,y, 'h' hold
// (once, while the finger stays) at x,y, 'u','d','l','r' swipe (x,y: where it started, if known) - but in the
// coordinates of the landscape panel: x 0..959, y 0..539. 0: nothing new. Polled from the main loop.
// Hardware::readTouch (src/HardwareT5.cpp) passes them on unchanged; uiTouch (src/Ui.cpp) routes them through
// the compositor (T5Screen.h): the interface area, the key strip or the on-screen keyboard.
namespace t5touch {
bool begin();             // reset sequence, address 0x5D (0x14 fallback); false: the controller did not answer
char read(int& x,int& y);
}
