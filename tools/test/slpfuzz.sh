#!/usr/bin/env bash
# usage: tools/test/slpfuzz.sh [seconds] [slp.cpp] [seed]
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
T=build/slpfuzz; mkdir -p $T
"$LLVM/bin/x86_64-w64-mingw32-clang++" -O1 -g -std=c++23 -fsanitize=address tools/test/slpfuzz.cpp "${2:-src/ddraw/slp.cpp}" -o $T/slpfuzz.exe || exit 2
cp "$LLVM"/x86_64-w64-mingw32/bin/*.dll $T/ 2>/dev/null
$T/slpfuzz.exe ${1:-10} ${3:-1} 2>&1 | grep -E "^ok|FAIL|ERROR|#[0-3] " | head -6; exit ${PIPESTATUS[0]}
