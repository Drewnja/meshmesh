#pragma once
#include <Arduino.h>
#include "Board.h"

#if defined(MM_BOARD_M9)
#include <new>
#if !MM_UI_PREVIEW
#include <ff.h>
#include <sd_diskio.h>
#endif

namespace m9files {

struct Usage {
  bool running=false, done=false;
  uint32_t files=0, dirs=0, skipped=0;
  uint64_t bytes=0, category[6]={};
};

// Use from the app loop, including its UI, HTTP and USB handlers.
// Categories: maps, documents, media, archives, system, other.
// Byte totals are logical file sizes; dirs excludes the SD root.
const Usage& usage();
void scanStart();
// Cancel the scan and invalidate its totals and cached folder sizes.
void scanStop();
void scanTick();

// Absolute SD path, for example "/Documents" or "/". Returns true only for
// a complete cached subtree. Restart the scan to refresh results after writes.
bool folderSize(const String& path,uint64_t& bytes);

}
#endif
