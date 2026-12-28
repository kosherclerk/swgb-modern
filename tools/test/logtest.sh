#!/usr/bin/env bash
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
mkdir -p build/logtest
"$LLVM/bin/i686-w64-mingw32-clang++" -O1 -std=c++23 -static -DUNICODE tools/test/logtest.cpp "${COMMON:-src/common/common.cpp}" -lversion -lshell32 -lole32 -o build/logtest/logtest.exe &&
  build/logtest/logtest.exe settings tools/test/settings.txt && build/logtest/logtest.exe || exit 1
# both DLLs say which version they are, and it is the launcher's
want=$(grep -oP '(?<=<Version>)[^<]+' src/launcher/SWGBModern.csproj)
for dll in ddraw dsound; do
  [ -f "build/out/$dll.dll" ] || { echo "FAIL  no $dll.dll"; exit 1; }
  got=$(python tools/dllversion.py "build/out/$dll.dll")
  [ "${got%% *}" = "$want" ] && echo "ok    $dll.dll is $got" || { echo "FAIL  $dll.dll is '$got', the launcher $want"; exit 1; }
done
