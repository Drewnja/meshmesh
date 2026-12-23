#pragma once
#include <ArduinoJson.h>
#include "Board.h"
// A JSON document of a command or a page request. The M9 keeps the pool out of the 8 KB loop stack: blocks over 256
// bytes come from PSRAM there (main.cpp), and a failed allocation reads as an overflowed document. The other boards
// keep it on the stack: without PSRAM a free block of this size is not certain.
#if defined(MM_BOARD_M9)
template<size_t Bytes> struct RequestJson:DynamicJsonDocument{RequestJson():DynamicJsonDocument(Bytes){}};
#else
template<size_t Bytes> using RequestJson=StaticJsonDocument<Bytes>;
#endif
