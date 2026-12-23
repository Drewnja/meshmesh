#pragma once
// Included before everything: the shim has no microseconds, and its delay() does not move the clock.
#include "Arduino.h"
uint32_t micros();
void testDelay(uint32_t ms);
#define delay testDelay
