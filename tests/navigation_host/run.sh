#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
deps=.pio/libdeps/m9
bin=$(mktemp -d)
trap 'rm -rf "$bin"' EXIT
c++ -std=gnu++17 -O1 -Wall -Wextra -DARDUINO=10819 -DMM_UI_PREVIEW=1 \
  -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 \
  -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -Itools/ui_preview/shim -Iinclude \
  -I"$deps/ArduinoJson/src" -I"$deps/Adafruit GFX Library" -I"$deps/Adafruit GFX Library/src" \
  -I"$deps/U8g2_for_Adafruit_GFX/src" tests/navigation_host/check.cpp src/Navigation.cpp \
  "$deps/U8g2_for_Adafruit_GFX/src/U8g2_for_Adafruit_GFX.cpp" -o "$bin/check"
"$bin/check"
