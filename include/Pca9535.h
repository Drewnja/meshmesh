#pragma once
// PCA9535 16-bit I2C expander of the LilyGO T5 E-Paper S3 Pro (address pins::pcaAddress, docs/t5-hardware.md).
// One owner for all users: LoRa/GPS supply (IO0_0), the panel's TPS65185 control pins and the side button.
// The output and direction registers are cached, every change is a read-modify-write of the cache plus one
// write, so a user never clobbers another's pins. Pin numbers are linear: port 0 = 0..7, port 1 = 8..15.
// Thread-safe (the panel task and the main loop share the bus). Wire must be started by the caller.
#include <Arduino.h>
namespace pca {
// The chip answered; sets the T5 default directions and LORA_EN to `rail` in the same writes (the output register is
// written before the pin becomes an output, so the rail never glitches); idempotent (a second call changes nothing).
bool begin(bool rail=true);
bool present();            // begin() found the expander
bool set(int pin,bool level);   // output level (cached); the pin must be an output
bool mode(int pin,bool output); // direction (cached); outputs keep their last level
bool get(int pin);         // input level, read from the chip; false when absent
int poll(int pin,uint32_t waitMs); // as get() for pollers: -1 when the bus stays busy for waitMs (i2c::TryGuard)
uint16_t outputs();        // cached output levels, for diagnostics
uint16_t directions();     // cached direction bits (1 = input), for diagnostics
// The I2C bus lock (recursive). Every user of Wire on the T5 (GT911, RTC, BQ chips, the panel's TPS65185)
// takes it around its transactions; set/get/mode take it themselves. The panel driver holds it around
// FastEPD calls, which write the expander and the TPS65185 directly and may restart Wire (PaperT5.cpp).
void take();
void give();
// Another writer (FastEPD) changed the chip: take over its bits under `mask` into the caches so the next
// set()/mode() write does not undo them. Call while holding take().
void adopt(uint16_t mask,uint16_t outBits,uint16_t dirBits);
}
