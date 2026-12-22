#!/bin/bash
# cross.sh  Builds build/games/bb-town.so for a Pi on this Mac, in seconds,
# in place of the Pi's own build (make, with g++), which takes minutes there. Needs Homebrew's llvm and a Pi sysroot:
#   BB_SYSROOT=<dir with usr/include and usr/lib of a 64-bit Pi OS>
#   BB_LLD=<an ld.lld>
set -euo pipefail
cd "$(dirname "$0")/../.."
sysroot=${BB_SYSROOT:?set BB_SYSROOT to a Pi sysroot}
lld=${BB_LLD:?set BB_LLD to an ld.lld}
cc=(/opt/homebrew/opt/llvm/bin/clang++ --target=aarch64-linux-gnu --sysroot="$sysroot" --gcc-toolchain="$sysroot/usr"
    -mcpu=cortex-a53 -Iinclude -fPIC -fvisibility=hidden -pthread -std=c++17 -Wall -Wextra)
out=build/bb-cross
mkdir -p "$out" build/games
# The Makefile's flags for a C++ game (GAME_CXXFLAGS).
flags=(-O3 -ffp-contract=off -fno-math-errno)
"${cc[@]}" "${flags[@]}" -c games/bb-town/engine/video.cpp -o "$out/video.o" &
"${cc[@]}" "${flags[@]}" -c games/bb-town/game.cpp -o "$out/game.o" &
wait %1
wait %2
# GL comes from the console's process, which has it loaded.
"${cc[@]}" --ld-path="$lld" -shared "$out/game.o" "$out/video.o" -o build/games/bb-town.so -lm
ls -l build/games/bb-town.so | awk '{print $5, "bytes"}'
