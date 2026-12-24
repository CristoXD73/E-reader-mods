#!/bin/bash
# Tests the reader's game on this Mac. Pictures of every animation go to test/out.
set -e -o pipefail
cd "$(dirname "$0")"; mkdir -p out
F="-std=c++20 -O1 -g -Wall -Wextra -fsanitize=address,undefined"
rm -f out/rules out/film out/play out/ink                                     # an old program must never stand in for one that does not compile
pids=(); for t in rules film play ink; do clang++ $F $t.cpp ../src/*.cpp -o out/$t & pids+=($!); done
for p in "${pids[@]}"; do wait "$p"; done
out/rules > out/rules.json
/System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers/jsc -m rules.mjs
out/play & play=$!
out/film; out/ink
for b in out/*.bmp; do sips -s format png "$b" --out "${b%.bmp}.png" >/dev/null; done
wait $play
