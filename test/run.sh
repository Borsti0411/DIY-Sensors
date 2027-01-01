#!/bin/sh
# Host tests: build the firmware's logic with small Arduino stand-ins (shim/) and run it on the PC.
# Usage: sh test/run.sh   (needs g++)
set -e
cd "$(dirname "$0")"
mkdir -p build
for t in wake_test settings_test preview_test alarms_test; do
  g++ -std=c++17 -Ishim -w "$t.cpp" -o "build/$t"
  printf '%-15s ' "$t"; "./build/$t" | tail -n 1
done
