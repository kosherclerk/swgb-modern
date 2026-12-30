#!/usr/bin/env bash
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
mkdir -p build/largebattle
"$LLVM/bin/i686-w64-mingw32-clang++" -O2 -std=c++23 -msse2 -static tools/test/largebattle.cpp -o build/largebattle/largebattle.exe && build/largebattle/largebattle.exe
