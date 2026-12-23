#!/bin/sh
# The start-up screen of the M9 (src/BootSplash.cpp) without a board. run.sh OUTDIR also saves first/middle/last.png,
# a sheet and an animation of a made-up start-up (needs Python with PIL).
set -eu
cd "$(dirname "$0")/../.."
lib=.pio/libdeps/m9
gfx="$lib/Adafruit GFX Library";if [ -d "$gfx/src" ];then gfx="$gfx/src";fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags="-DARDUINO=10819 -DMM_UI_PREVIEW=1 -include tests/m9splash_host/clock.h"
cc -c -O1 -w "$lib/U8g2_for_Adafruit_GFX/src/u8g2_fonts.c" -o "$tmp/fonts.o"
for file in "$gfx/Adafruit_GFX.cpp" "$lib/U8g2_for_Adafruit_GFX/src/U8g2_for_Adafruit_GFX.cpp";do
  c++ -std=gnu++17 -O1 -w -DARDUINO=10819 -Itools/ui_preview/shim -Iinclude "-I$gfx" "-I$lib/U8g2_for_Adafruit_GFX/src" -c "$file" -o "$tmp/$(basename "$file").o"
done
c++ -std=gnu++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wno-unused-parameter -Wno-unknown-pragmas \
  $flags -Itools/ui_preview/shim -Iinclude "-I$gfx" "-I$lib/U8g2_for_Adafruit_GFX/src" \
  src/BootSplash.cpp tests/m9splash_host/main.cpp "$tmp"/*.o -lz -o "$tmp/check"
if [ $# -eq 0 ];then exec "$tmp/check";fi
mkdir -p "$1" "$tmp/shots"
"$tmp/check" "$tmp/shots"
python3 tests/m9splash_host/frames.py "$tmp/shots" "$1"
