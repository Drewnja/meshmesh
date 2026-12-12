#pragma once
#if defined(MM_QEMU)
#include <Arduino.h>
namespace qemuuart {
void begin();
void lock();
void unlock();
void write(const void*, size_t);
int read(bool radio);
}
#endif
