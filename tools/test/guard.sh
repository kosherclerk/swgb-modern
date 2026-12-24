#!/usr/bin/env bash
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
mkdir -p build/guard
"$LLVM/bin/i686-w64-mingw32-clang++" -std=c++23 -static tools/test/guard.cpp -o build/guard/guard.exe && cd build/guard && ./guard.exe
