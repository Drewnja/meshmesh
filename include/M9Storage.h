#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include "Board.h"
#endif

#include <stddef.h>
#include <new>
#if defined(MM_BOARD_M9) && defined(ARDUINO_ARCH_ESP32) && !defined(MM_UI_PREVIEW)
#include <esp_heap_caps.h>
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
// A table with the type of a plain array: sizeof and range loops keep working.
template<class T,size_t N> struct M9Table{T items[N];};
template<class T,size_t N> T (&m9Table())[N]{return m9Storage<M9Table<T,N>>().items;}
#else
#define MM_M9_EXTERNAL_OBJECTS 0
#endif
