#!/usr/bin/env bash
# Text layer test without the game: fakegame.exe drives the built ddraw.dll
# with random screens and checks every frame (see fakegame.cpp).
# usage: tools/test/textlayer.sh cut [folder with ddraw.dll]   (text partly covered)
#        tools/test/textlayer.sh messages [folder with ddraw.dll]   (how long eight messages take)
#        tools/test/textlayer.sh leftovers [folder with ddraw.dll]   (nothing stays of a hint that is gone)
#        tools/test/textlayer.sh tree [folder with ddraw.dll]   (nothing stays of a name that was scrolled out, names cut at the edge fit together)
#        tools/test/textlayer.sh recording [folder with ddraw.dll]   (how much memory the recording of diagnostics takes)
#        tools/test/textlayer.sh [steps] [seeds...]   (default: 400 steps, 6 seeds, in parallel)
#        DLLS=<folder> tests another build
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
own=; case "$1" in cut|messages|leftovers|tree|recording) own=1;; esac
T=build/fakegame-${2:-1}; [ -n "$own" ] && T=build/fakegame-$1; mkdir -p $T
"$LLVM/bin/i686-w64-mingw32-clang++" -O2 -std=c++23 -static -Wno-writable-strings tools/test/fakegame.cpp -o $T/fakegame.exe -lgdi32 -luser32 || exit 2
cp "${DLLS:-build/out}/ddraw.dll" $T/ || exit 2
if [ -n "$own" ]; then
  [ -n "$2" ] && { cp "$2/ddraw.dll" $T/ || exit 2; }
  printf '[Display]\nRenderer=software\nMode=windowed\nWindowWidth=1600\nWindowHeight=1200\nVSync=0\n[Enhancements]\nHDText=1\n[Debug]\nLog=0\n' > $T/SWGBModern.ini
  if [ $1 = recording ]; then
    printf 'Diagnostics=1\nCaptureSeconds=5\n' >> $T/SWGBModern.ini
    rm -rf $T/SWGBModern/logs/captures
    (cd $T && timeout 100 ./fakegame.exe $1) || exit 1
    # a capture has the seconds before the key as well as those after it
    [ -n "$2" ] && exit 0
    python - $T/SWGBModern/logs/captures/*/summary.txt <<'PY'
import re, sys
frames, seconds, stills = re.search(r'(\d+) video frames \((-?[\d.]+) s\), (\d+) stills', open(sys.argv[1], encoding='utf-8', errors='replace').read()).groups()
bad = float(seconds) < 9 or int(frames) < 45
print('%s the capture: %s pictures in %s of 10 seconds, %s stills' % ('FAIL' if bad else 'ok', frames, seconds, stills)); sys.exit(bad)
PY
    exit $?
  fi
  cd $T && timeout 60 ./fakegame.exe $1; exit $?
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
