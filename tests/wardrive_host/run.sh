#!/bin/sh
# Trips of the M9 wardrive log and the coverage grid: synthetic points, an in-memory card, power cuts.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cp include/BlobStore.h "$out/" # its "Hardware.h" is then the one of this test
"${CXX:-c++}" -std=gnu++17 -O1 -g -Wall -Wextra ${WARDRIVE_FLAGS:--fsanitize=address,undefined} \
  -DARDUINO=10819 -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
  -DARDUINOJSON_ENABLE_STD_STRING=0 -DARDUINOJSON_ENABLE_STD_STREAM=0 \
  -Itests/wardrive_host -I"$out" -Itools/ui_preview/shim -Iinclude -Ilib/MeshProtocol -I.pio/libdeps/m9/ArduinoJson/src \
  tests/wardrive_host/main.cpp src/Wardrive.cpp src/WardriveTrips.cpp -o "$out/check"
pids=
for part in grid trips cuts0 cuts1 cuts2 big card log end reset;do "$out/check" "$part" & pids="$pids $!";done
for pid in $pids;do wait "$pid";done
