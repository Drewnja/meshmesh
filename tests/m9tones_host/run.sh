#!/bin/sh
# RTTTL parser, melody library and player (src/M9Tones.cpp) with a simulated timer and buzzer; no board.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=gnu++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wno-missing-field-initializers -Werror \
  -Itests/m9tones_host/fake -Itools/ui_preview/shim -Iinclude \
  src/M9Tones.cpp tests/m9tones_host/main.cpp -o "$out/check"
TONES_FILE="$out/tones.bin" "$out/check"
"$out/check" "$out/tones.bin"
"$out/check" "$out/tones.bin" damaged
