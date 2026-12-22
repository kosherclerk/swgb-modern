#!/usr/bin/env bash
# Text layer test without the game: fakegame.exe drives the built ddraw.dll
# with random screens and checks every frame (see fakegame.cpp).
# usage: tools/test/textlayer.sh cut [folder with ddraw.dll]   (text partly covered)
#        tools/test/textlayer.sh alt [folder with ddraw.dll]   (alternative text rendering)
#        tools/test/textlayer.sh [steps] [seeds...]   (default: 400 steps, 6 seeds, in parallel)
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
T=build/fakegame-${2:-1}; case "$1" in cut|alt) T=build/fakegame-$1;; esac; mkdir -p $T
"$LLVM/bin/i686-w64-mingw32-clang++" -O2 -std=c++17 -static -Wno-writable-strings tools/test/fakegame.cpp -o $T/fakegame.exe -lgdi32 -luser32 || exit 2
cp build/out/ddraw.dll $T/ || exit 2
if [ "$1" = cut ]; then
  [ -n "$2" ] && { cp "$2/ddraw.dll" $T/ || exit 2; }
  printf '[Display]\nRenderer=software\nMode=windowed\nWindowWidth=1600\nWindowHeight=1200\nVSync=0\n[Enhancements]\nHDText=1\n[Debug]\nLog=0\n' > $T/SWGBModern.ini
  cd $T && timeout 60 ./fakegame.exe cut; exit $?
fi
if [ "$1" = alt ]; then
  [ -n "$2" ] && { cp "$2/ddraw.dll" $T/ || exit 2; }
  printf '[Display]\nRenderer=software\nMode=windowed\nWindowWidth=640\nWindowHeight=480\nVSync=0\n[Enhancements]\nAltText=1\n[Debug]\nLog=0\n' > $T/SWGBModern.ini
  cd $T && timeout 60 ./fakegame.exe alt; exit $?
fi
STEPS=${1:-400}; shift
SEEDS="${*:-1 2 3 4 5 6}"
fail=0
for hd in 1; do
  printf '[Display]\nRenderer=software\nMode=windowed\nWindowWidth=640\nWindowHeight=480\nVSync=0\n[Enhancements]\nHDText=%s\n[Debug]\nLog=0\n' $hd > $T/SWGBModern.ini
  pids=()   # one process per seed, side by side
  for s in $SEEDS; do (cd $T && timeout 60 ./fakegame.exe $STEPS $s) & pids+=($!); done
  for p in "${pids[@]}"; do wait $p || fail=1; done
done
exit $fail
