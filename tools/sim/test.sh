#!/bin/bash
# Tests the rules of the timer. Needs a C++ compiler, no board.
set -e
D="$(cd "$(dirname "$0")" && pwd)"; OUT="$(mktemp -d)"
"${CXX:-c++}" -std=c++17 -O2 -I "$D" "$D/sim.cpp" -o "$OUT/sim"
"$OUT/sim" test
