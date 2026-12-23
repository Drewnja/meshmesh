#!/bin/sh
# Zero-hop discovery for the M9 coverage log (src/M9Discovery.cpp): no radio, synthetic positions and keys.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=gnu++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -DMM_UI_PREVIEW=1 -DM9_DISCOVERY_TEST \
  -Itests/m9discovery_host -Itools/ui_preview/shim -Iinclude \
  tests/m9discovery_host/main.cpp src/M9Discovery.cpp -o "$out/check"
"$out/check"
