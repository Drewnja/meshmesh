#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include "Board.h"
#endif

#if defined(MM_BOARD_M9) && defined(ARDUINO_ARCH_ESP32) && !defined(MM_UI_PREVIEW)
#include <esp_heap_caps.h>
#include <new>
#define MM_M9_EXTERNAL_OBJECTS 1
// One allocation at startup, same lifetime and zero initialization as a global.
// Keep DMA and radio interrupt state out of this pool. Internal RAM is the
// fallback on a board whose PSRAM failed to initialize.
template<class T> T& m9Storage(){
 void* memory=heap_caps_calloc(1,sizeof(T),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 if(!memory)memory=heap_caps_calloc(1,sizeof(T),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 if(!memory)abort();
 return *new(memory) T{};
}
#else
#define MM_M9_EXTERNAL_OBJECTS 0
#endif
