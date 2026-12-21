#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=gnu++17 -Wall -Wextra -Werror -DMM_UI_PREVIEW=1 \
  -Itools/ui_preview/shim -Iinclude -Ilib/MeshProtocol \
  src/M9Files.cpp tests/m9files_host/main.cpp -o "$out/check"
"$out/check"
