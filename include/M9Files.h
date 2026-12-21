#pragma once
#include <Arduino.h>
#include "Board.h"

#if defined(MM_BOARD_M9)
#include "M9Usage.h"
namespace m9files {

struct Entry { String name; uint32_t size=0; bool dir=false; };
struct Listing { Entry items[12]; unsigned count=0; bool more=false; uint64_t total=0,used=0; };

// Call from the app loop (including its UI and HTTP handlers). Paths are
// absolute from the SD root. Directory renames stay within the same parent.
bool available();
bool protectedPath(const String& path);
bool privatePath(const String& path);
const char* error();
bool list(const String& path,unsigned offset,Listing& out);
bool mkdir(const String& path);
// Both paths are absolute. Existing destinations are never replaced.
bool rename(const String& path,const String& to);
bool remove(const String& path);
// Returns at most 4096 bytes. n==0 at EOF or for capacity==0 (size query).
bool read(const String& path,uint32_t offset,uint8_t* data,size_t capacity,size_t& n,uint32_t& size);
// Device screen only. Keep the USB and LAN endpoints on read().
bool localReadable(const String& path);
bool readLocal(const String& path,uint32_t offset,uint8_t* data,size_t capacity,size_t& n,uint32_t& size);
// One upload at a time, with contiguous 1..4096 byte chunks. Call tick()
// periodically so temporary files are removed after 30 seconds of inactivity.
bool begin(const String& path,uint32_t size,String& token);
bool append(const String& token,uint32_t offset,const uint8_t* data,size_t n);
bool finish(const String& token);
void cancel();
void tick();

}
#endif
