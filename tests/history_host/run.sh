#!/bin/sh
# The M9 message archive (src/HistoryArchive.cpp) with synthetic messages, on folders that stand for the card and LittleFS.
set -eu
cd "$(dirname "$0")/../.."
deps=.pio/libdeps/m9
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# The path fields of a log row come from the production code.
sed -n '/^static String hexOf/,/^void MeshRadio::tickEchoes/p' src/MeshRadio.cpp | sed '$d' > "$out/path.inc"
grep -q 'void MeshRadio::pathRead' "$out/path.inc"
gfx="$deps/Adafruit GFX Library"; if [ -d "$gfx/src" ]; then gfx="$gfx/src"; fi
all(){ bad=0; for p in $pids; do wait "$p" || bad=1; done; pids=; [ $bad = 0 ] || exit 1; }
pids=
cc -c -O1 -w "$deps/U8g2_for_Adafruit_GFX/src/u8g2_fonts.c" -o "$out/fonts.o" & pids="$pids $!"
c++ -std=gnu++17 -O1 -w -DARDUINO=10819 -Itools/ui_preview/shim -c "$gfx/Adafruit_GFX.cpp" -o "$out/gfx.o" & pids="$pids $!"
for f in tests/history_host/main.cpp src/HistoryArchive.cpp src/HistoryStorage.cpp src/History.cpp src/M9Files.cpp "$deps/U8g2_for_Adafruit_GFX/src/U8g2_for_Adafruit_GFX.cpp"; do
  "${CXX:-c++}" -c -std=gnu++17 -O1 -g -Wall -Wextra ${SANITIZE:+-fsanitize=$SANITIZE} -DARDUINO=10819 -DMM_UI_PREVIEW=1 -DMM_HISTORY_HOST=1 \
    -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
    -DARDUINOJSON_ENABLE_STD_STRING=0 -DARDUINOJSON_ENABLE_STD_STREAM=0 \
    -I"$out" -Itests/history_host -Itests/history_host/shim -Itools/ui_preview/shim -Iinclude -Ilib/MeshProtocol -isystem "$deps/ArduinoJson/src" \
    -isystem "$deps/Adafruit GFX Library" -isystem "$deps/Adafruit GFX Library/src" -isystem "$deps/U8g2_for_Adafruit_GFX/src" -isystem "$deps/Crypto" \
    "$f" -o "$out/$(basename "$f").o" & pids="$pids $!"
done
all
"${CXX:-c++}" ${SANITIZE:+-fsanitize=$SANITIZE} "$out"/*.o -o "$out/check"
for part in 0 1 2 3 4 5; do perl -e 'alarm 60;exec @ARGV' "$out/check" "$out" $part & pids="$pids $!"; done
all
