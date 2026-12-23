#!/bin/sh
# M9 Wi-Fi speed test: the shared measurement code, the PC tool, and both together over loopback.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d);server=""
trap 'if [ -n "$server" ];then kill "$server" 2>/dev/null||true;fi;rm -rf "$out"' EXIT
c++ -std=gnu++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Iinclude tests/m9speed_host/main.cpp -o "$out/speed"
"$out/speed"
python3 tools/m9_speed.py --selftest
port=$(python3 -c "import socket;s=socket.socket();s.bind(('127.0.0.1',0));print(s.getsockname()[1])")
python3 tools/m9_speed.py --bind 127.0.0.1 --port "$port" --minutes 1 >"$out/log" &
server=$!
for _ in 1 2 3 4 5 6 7 8 9 10;do grep -q Address "$out/log"&&break;sleep 0.3;done
"$out/speed" --connect "$port"
