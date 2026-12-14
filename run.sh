#!/usr/bin/env bash
# Black Hole Simulator - build & run on Linux (needs cmake, a C++17 compiler and X11/GL dev packages:
#   sudo apt install cmake g++ libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev)
set -e
cd "$(dirname "$0")"
[ "$1" = "clean" ] && { rm -rf build; shift; }
[ -f build/CMakeCache.txt ] || cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
exec ./build/BlackHoleSim "$@"
