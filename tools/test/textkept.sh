#!/usr/bin/env bash
# The calculation of what is left of a text, against a simple version (see textkept.cpp).
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
mkdir -p build/textkept
"$LLVM/bin/i686-w64-mingw32-clang++" -O2 -std=c++23 -msse2 -static tools/test/textkept.cpp -o build/textkept/textkept.exe || exit 1
build/textkept/textkept.exe & build/textkept/textkept.exe long || exit 1
wait $!
