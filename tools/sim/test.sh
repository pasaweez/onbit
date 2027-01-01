#!/bin/bash
# Tests the rules of the timer and of the clock mode. Needs a C++ compiler, no board.
set -e
D="$(cd "$(dirname "$0")" && pwd)"; OUT="$(mktemp -d)"
"${CXX:-c++}" -std=c++17 -O2 -I "$D" "$D/sim.cpp" -o "$OUT/sim"
"$OUT/sim" test
"${CXX:-c++}" -std=c++17 -O2 "$D/farm.cpp" -o "$OUT/farm"
"$OUT/farm" "$D/../../firmware/art/farm.pix" test
