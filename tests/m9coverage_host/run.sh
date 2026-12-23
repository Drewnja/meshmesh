#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=gnu++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined \
 -Iinclude -Itools/ui_preview/shim -I.pio/libdeps/m9/ArduinoJson/src tests/m9coverage_host/main.cpp -o "$out/check"
(cd "$out"; ./check)
