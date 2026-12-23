#!/bin/sh
# Production tile handling, a deterministic network worker and an in-memory SD.
set -eu
cd "$(dirname "$0")/../.."
deps=.pio/libdeps/t5
mkdir -p artifacts/bin
for board in t5 m9; do
  flags=""
  if [ "$board" = t5 ]; then flags="-DMM_BOARD_T5=1"; fi
  c++ -std=gnu++17 -O1 -DARDUINO=10819 $flags -DARDUINOJSON_ENABLE_PROGMEM=0 \
   -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
   -Itests/map_host -Itools/ui_preview/shim -Iinclude -Ilib/MeshProtocol -I"$deps/ArduinoJson/src" \
   -I"$deps/Adafruit GFX Library/src" tests/map_host/check.cpp src/Maps.cpp \
   "$deps/Adafruit GFX Library/src/Adafruit_GFX.cpp" -o artifacts/bin/maps-host-$board
  artifacts/bin/maps-host-$board
done
c++ -std=gnu++17 -O1 -DARDUINO=10819 -DARDUINOJSON_ENABLE_PROGMEM=0 \
 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
 -Itests/map_host -Itools/ui_preview/shim -Iinclude -I"$deps/ArduinoJson/src" \
 tests/map_host/terrain.cpp src/MapPng.cpp -lz -o artifacts/bin/maps-host-terrain
artifacts/bin/maps-host-terrain
c++ -std=gnu++17 -O1 -Wall tests/map_host/http.cpp -o artifacts/bin/maps-host-http
artifacts/bin/maps-host-http
c++ -std=gnu++17 -O1 -Wall -Iinclude tests/map_host/camera.cpp -o artifacts/bin/maps-host-camera
artifacts/bin/maps-host-camera
