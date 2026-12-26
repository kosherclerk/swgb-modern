#!/usr/bin/env bash
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
mkdir -p build/ftol
"$LLVM/bin/i686-w64-mingw32-clang++" -O1 -std=c++23 -static tools/test/ftol.cpp -o build/ftol/ftol.exe && build/ftol/ftol.exe
