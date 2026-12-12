#pragma once
#if defined(MM_QEMU)
#include <stdint.h>
namespace qemuscreen {
void begin();
void frame(const uint8_t* pixels,uint32_t seq,uint8_t depth);
int key();
char touch(int& x,int& y);
}
#endif
