#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
bin=$(mktemp)
trap 'rm -f "$bin"' EXIT
c++ -DMM_BOARD_T5=1 -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Iinclude -Itools/ui_preview/shim -Itests/map_host src/T5Vector.cpp tests/t5vector_host/main.cpp -o "$bin"
"$bin"
