#!/bin/sh
# Production tile handling, a deterministic network worker and an in-memory SD.
set -eu
cd "$(dirname "$0")/../.."
deps=.pio/libdeps/t5
mkdir -p artifacts/bin
c++ -std=gnu++17 -O1 -DARDUINO=10819 -DMM_BOARD_T5=1 -DARDUINOJSON_ENABLE_PROGMEM=0 \
 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
 -Itests/map_host -Itools/ui_preview/shim -Iinclude -Ilib/MeshProtocol -I"$deps/ArduinoJson/src" \
 -I"$deps/Adafruit GFX Library/src" tests/map_host/check.cpp src/Maps.cpp \
 "$deps/Adafruit GFX Library/src/Adafruit_GFX.cpp" -o artifacts/bin/maps-host
artifacts/bin/maps-host
c++ -std=gnu++17 -O1 -DARDUINO=10819 -DMM_BOARD_T5=1 -DARDUINOJSON_ENABLE_PROGMEM=0 \
 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
 -Itests/map_host -Itools/ui_preview/shim -Iinclude -I"$deps/ArduinoJson/src" \
 tests/map_host/terrain.cpp src/MapPng.cpp -lz -o artifacts/bin/maps-host-terrain
artifacts/bin/maps-host-terrain
