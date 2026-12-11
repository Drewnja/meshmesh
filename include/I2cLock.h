#pragma once
// One lock for the I2C bus of the LilyGO T5 (Wire, SDA 39 / SCL 40): the PCA9535 (panel task and main loop), the
// GT911 touch, the PCF8563, the BQ27220 and the BQ25896 all share it. Recursive: a user holding it may call another.
// Header only; nothing but the T5 uses it. Usage: `i2c::Guard g;` around one complete transaction (write + read).
// FastEPD's einkPower holds the lock for tens of ms (it waits for the TPS65185 rails): periodic pollers (touch, gauge,
// charger, side key) take it with TryGuard and skip their cycle when it is busy; configuration and the panel block.
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
namespace i2c {
inline SemaphoreHandle_t handle(){static SemaphoreHandle_t h=xSemaphoreCreateRecursiveMutex();return h;}
struct Guard{
  Guard(){xSemaphoreTakeRecursive(handle(),portMAX_DELAY);}
  ~Guard(){xSemaphoreGiveRecursive(handle());}
  Guard(const Guard&)=delete;Guard& operator=(const Guard&)=delete;
};
// Try for up to `ms`; check ok() (or the bool) before touching Wire. Released by the destructor only when taken.
struct TryGuard{
  bool taken;
  explicit TryGuard(uint32_t ms=5):taken(xSemaphoreTakeRecursive(handle(),pdMS_TO_TICKS(ms))==pdTRUE){}
  ~TryGuard(){if(taken)xSemaphoreGiveRecursive(handle());}
  explicit operator bool() const{return taken;}
  TryGuard(const TryGuard&)=delete;TryGuard& operator=(const TryGuard&)=delete;
};
}
