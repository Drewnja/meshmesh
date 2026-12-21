#pragma once
#include "Board.h"
#if defined(MM_BOARD_M9)
#include <Arduino.h>

// Single worker only. parse consumes the XML buffer and replaces the previous map.
namespace m9vector {
String query(double south,double west,double north,double east,int maxZoom);
bool parse(uint8_t* body,size_t length,String& error);
void render(int z,int x,int y,uint16_t* pixels);
void clear();
}
#endif
