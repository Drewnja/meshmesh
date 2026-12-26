#pragma once
#include <stdint.h>
// A timer and an LEDC channel under the control of main.cpp.
typedef int esp_err_t;
constexpr esp_err_t ESP_OK=0;
enum esp_timer_dispatch_t {ESP_TIMER_TASK};
struct esp_timer_create_args_t {void (*callback)(void*);void* arg;esp_timer_dispatch_t dispatch_method;const char* name;bool skip_unhandled_events;};
struct esp_timer;typedef esp_timer* esp_timer_handle_t;
esp_err_t esp_timer_create(const esp_timer_create_args_t*,esp_timer_handle_t*);
esp_err_t esp_timer_start_once(esp_timer_handle_t,uint64_t us);
esp_err_t esp_timer_stop(esp_timer_handle_t);
int64_t esp_timer_get_time();
uint32_t ledcSetup(uint8_t,uint32_t,uint8_t);
void ledcWrite(uint8_t,uint32_t);
uint32_t ledcWriteTone(uint8_t channel,uint32_t hz);
void ledcAttachPin(uint8_t pin,uint8_t channel);
void ledcDetachPin(uint8_t pin);
