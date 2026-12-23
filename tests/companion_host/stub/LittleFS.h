#pragma once
#include_next <LittleFS.h>
struct TestFs:PreviewLittleFs {size_t usedBytes(){return 1024;}size_t totalBytes(){return 4096;}};
inline TestFs testFs;
#define LittleFS testFs
