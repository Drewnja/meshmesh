#pragma once
// One lock for the I2C bus of the LilyGO T5 (Wire, SDA 39 / SCL 40): the PCA9535 (panel task and main loop), the
// GT911 touch, the PCF8563, the BQ27220 and the BQ25896 all share it. Recursive: a user holding it may call another.
// Header only; nothing but the T5 uses it. Usage: `i2c::Guard g;` around one complete transaction (write + read).
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
namespace i2c {
inline SemaphoreHandle_t handle(){static SemaphoreHandle_t h=xSemaphoreCreateRecursiveMutex();return h;}
struct Guard{
  Guard(){xSemaphoreTakeRecursive(handle(),portMAX_DELAY);}
  ~Guard(){xSemaphoreGiveRecursive(handle());}
  Guard(const Guard&)=delete;Guard& operator=(const Guard&)=delete;
};
}
