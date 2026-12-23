#!/bin/sh
# The companion frames, the stored message queue and a model of MeshCore One, with synthetic data.
set -eu
cd "$(dirname "$0")/../.."
deps=.pio/libdeps/heltec_v4
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=gnu++17 -O1 -g -fsanitize=address,undefined -Wall -Wno-unused-function -Wno-unused-variable -DMM_HELTEC_V4=1 -DMM_COMPACT=1 -DMAX_CONTACTS=100 \
 -DARDUINO=10819 -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
 -Itests/companion_host/stub -Itests/companion_host -Itools/ui_preview/shim -Isrc -Iinclude -Ilib/CayenneLPP/src -Ilib/MeshProtocol \
 -I"$deps/ArduinoJson/src" tests/companion_host/main.cpp -o "$out/check"
"$out/check"
