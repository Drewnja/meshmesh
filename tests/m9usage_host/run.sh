#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

for preview in 1 0; do
  "${CXX:-c++}" -std=gnu++17 -Wall -Wextra -Werror -DMM_UI_PREVIEW="$preview" \
    -Itools/ui_preview/shim -Itests/m9usage_host -Iinclude -Isrc \
    tests/m9usage_host/main.cpp -o "$out/check"
  "$out/check"
done
