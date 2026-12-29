#!/bin/sh
# Runs all PC tests at the same time, in about a minute. No watch needed.
# Needs clang++, Node.js, Chrome or Edge, and the ArduinoJson library.   Usage: sh tests/run.sh
cd "$(dirname "$0")/.." || exit 1
out=$(mktemp -d); json="${ARDUINOJSON:-}"; parts="signals alerts falls records demo family review nonsense screens rest restart"
for d in "$HOME/OneDrive/Documents" "$HOME/Documents" "$HOME"; do [ -z "$json" ] && [ -d "$d/Arduino/libraries/ArduinoJson/src" ] && json="$d/Arduino/libraries/ArduinoJson/src"; done
node tools/build_page.js || exit 1
build() { clang++ -std=c++17 -O2 -Wall -Wno-dangling-else -D_CRT_SECURE_NO_WARNINGS -I "$json" "tests/$1.cpp" -o "$out/$1.exe"; }
( node tests/test_page.js; echo "page exit $?" ) > "$out/page.log" 2>&1 &
( build test_pulse && "$out/test_pulse.exe"; echo "pulse exit $?" ) > "$out/pulse.log" 2>&1 &
( build test_falls && "$out/test_falls.exe"; echo "arm exit $?" ) > "$out/arm.log" 2>&1 &
if build test_core; then for t in $parts; do ( "$out/test_core.exe" $t; echo "$t exit $?" ) > "$out/$t.log" 2>&1 & done; else echo "core exit 1" > "$out/core.log"; fi
wait
for t in $parts pulse arm page; do cat "$out/$t.log"; done
if grep -qE "exit [1-9]" "$out"/*.log; then rm -r "$out"; echo "SOME TESTS FAILED"; exit 1; fi
rm -r "$out"; echo "ALL TESTS PASSED"
