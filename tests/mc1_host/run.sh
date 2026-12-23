#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
pkg="${MC1_SOURCE:-$PWD/upstream/mc1-m9}/MC1Services"
file="$pkg/Tests/MC1ServicesTests/M9ArchiveTests.swift"
test -d "$pkg" && test ! -e "$file" || { echo 'Need an MC1 checkout with a free test path';exit 1; }
d=$(mktemp -d)
extra=
trap 'rm -f "$file" ${extra:+"$extra"}; rm -rf "$d"' EXIT
export M9_FIXTURE="$d/example.mc1backup"
.venv/bin/python tests/mc1_host/fixture.py "$M9_FIXTURE"
cp tests/mc1_host/M9ArchiveTests.swift "$file"
if test -f "$pkg/Sources/MC1Services/Services/M9Direct.swift"; then
  export M9_FRAME_PATH="$d/frame"
  sh tests/companion_host/run.sh
  test ! -e "$pkg/Tests/MC1ServicesTests/M9DirectTests.swift"
  extra="$pkg/Tests/MC1ServicesTests/M9DirectTests.swift"
  cp tests/mc1_host/M9DirectTests.swift "$extra"
  if test -f "$pkg/Sources/MC1Services/Services/M9Archive.swift"; then
    export M9_PAGES="$d"
    SANITIZE=address,undefined bash tests/history_host/run.sh
    bash tests/nodebook_host/run.sh
    cat tests/mc1_host/M9PageTests.swift >> "$extra"
  fi
fi
swift test -j 5 --package-path "$pkg" --filter m9ArchiveRoundTrip
