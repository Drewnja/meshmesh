#pragma once
// GT911 touch panel of the LilyGO T5 E-Paper S3 Pro (src/T5Touch.cpp, docs/t5-hardware.md).
namespace t5touch{
bool begin();                // reset sequence, address 0x5D (0x14 fallback); false: the controller did not answer
char read(int& x,int& y);    // gesture as Hardware::readTouch of the T-Deck: 't' tap, 'h' hold, 'u','d','l','r' swipe; x,y in panel pixels 960x540
}
