#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
crypto=.pio/libdeps/m9/Crypto
mkdir -p artifacts/bin
c++ -std=c++17 -O1 -I"$crypto" tests/reactions_test.cpp "$crypto"/{Crypto,SHA256,Hash}.cpp -o artifacts/bin/reactions
artifacts/bin/reactions
