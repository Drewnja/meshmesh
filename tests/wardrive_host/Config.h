#pragma once
#include <Arduino.h>
struct Config {bool gps=true;float frequency=868.731f,bandwidth=62.5f;uint8_t sf=8,cr=6;int8_t power=14;};
extern Config config;
