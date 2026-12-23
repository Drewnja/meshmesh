#!/bin/sh
# The M9 node catalogue (src/NodeBook.cpp) with an in-memory SD card and synthetic nodes.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=gnu++17 -O1 -g -Wall -Wextra ${NODEBOOK_FLAGS:--fsanitize=address,undefined} \
  -Itests/nodebook_host -Itools/ui_preview/shim -Iinclude \
  tests/nodebook_host/main.cpp src/NodeBook.cpp -o "$out/check"
"$out/check"
