#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/.."
SDK="../mpc-plugin-builder-sdk"; ZIGPY="$SDK/.sdk-tools/zigenv/Scripts/python.exe"
mkdir -p build
"$ZIGPY" -m ziglang c++ -std=c++17 -O2 -Wall -Wextra -target x86_64-windows-gnu -Isrc tools/core_test.cpp src/vendor_tides.cpp -o build/core_test.exe
./build/core_test.exe
