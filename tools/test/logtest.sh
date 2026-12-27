#!/usr/bin/env bash
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
mkdir -p build/logtest
"$LLVM/bin/i686-w64-mingw32-clang++" -O1 -std=c++23 -static -DUNICODE tools/test/logtest.cpp "${COMMON:-src/common/common.cpp}" -lversion -lshell32 -lole32 -o build/logtest/logtest.exe && build/logtest/logtest.exe
