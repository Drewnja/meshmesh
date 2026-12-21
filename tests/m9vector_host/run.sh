#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
bin=$(mktemp)
trap 'rm -f "$bin"' EXIT
c++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Iinclude -Itools/ui_preview/shim -Itests/map_host src/M9Vector.cpp tests/m9vector_host/main.cpp -o "$bin"
"$bin"
