#!/bin/sh
# Real M9 remote sessions, packet queue and wire path helpers. The radio and clock are simulated.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
lib=.pio/libdeps/m9
mc=lib/MeshCore/src
"${CXX:-c++}" -std=gnu++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined \
 -DARDUINO=10819 -DMM_UI_PREVIEW=1 -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 \
 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_STD_STRING=0 -DARDUINOJSON_ENABLE_STD_STREAM=0 \
 -Itests/m9remote_host -Itools/ui_preview/shim -Iinclude -I"$lib/ArduinoJson/src" -isystem "$mc" -I"$lib/Crypto" \
 tests/m9remote_host/main.cpp "$mc/Packet.cpp" "$mc/helpers/StaticPoolPacketManager.cpp" \
 "$lib/Crypto/SHA256.cpp" "$lib/Crypto/Hash.cpp" "$lib/Crypto/Crypto.cpp" -o "$out/check"
"$out/check"
