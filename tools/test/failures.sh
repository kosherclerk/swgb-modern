#!/usr/bin/env bash
# What the mod does when something fails (see failures.cpp): a crash at the very start leaves a
# dump, and a renderer that can't make its objects is replaced instead of showing a black picture.
# usage: tools/test/failures.sh [folder with ddraw.dll]
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
T=build/failures; mkdir -p $T
"$LLVM/bin/i686-w64-mingw32-clang++" -O2 -std=c++23 -static tools/test/failures.cpp -o $T/failures.exe -luser32 || exit 2
one() {   # name, arguments: a folder of its own
  local d=$T/$1; shift
  rm -rf $d/SWGBModern; mkdir -p $d; cp $T/failures.exe "$DLL/ddraw.dll" $d/ || return 2
  printf '[Display]\nRenderer=d3d11\nMode=windowed\nWindowWidth=640\nWindowHeight=480\n[Enhancements]\nHDText=0\n[Debug]\nLog=1\n' > $d/SWGBModern.ini
  (cd $d && timeout 40 ./failures.exe "$@")
}
DLL="${1:-build/out}"
fail=0
one early early > /dev/null 2>&1
if grep -q "CRASH: .*written" $T/early/SWGBModern/logs/SWGBModern.log 2>/dev/null && ls $T/early/SWGBModern/logs/"crash dumps"/*.dmp > /dev/null 2>&1
then echo "ok a crash before the first call to DirectDraw leaves a dump"
else echo "FAIL a crash before the first call to DirectDraw leaves no dump"; fail=1; fi
pids=()
for n in 0 1 2 3 4; do one refuse$n refuse $n > $T/refuse$n.txt & pids+=($!); done
for n in 0 1 2 3 4; do
  wait ${pids[$n]}; code=$?; said=$(tr -d '\r' < $T/refuse$n.txt)
  [ $code = 4 ] && { echo "$said"; continue; }
  if [ $code = 0 ] && grep "Renderer: using" $T/refuse$n/SWGBModern/logs/SWGBModern.log | tail -1 | grep -q fallback
  then echo "ok $said, another renderer is used"
  else echo "FAIL $said (code $code), Direct3D 11 stays in use"; fail=1; fi
done
exit $fail
