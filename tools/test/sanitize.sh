#!/usr/bin/env bash
# Both DLLs with AddressSanitizer and UndefinedBehaviorSanitizer: random calls in
# every renderer (apifuzz.cpp) and the text layer test. No game, no sound (volume 0);
# small windows flicker on the screen.   usage: tools/test/sanitize.sh [seconds] [seed]
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
SEC=${1:-15}; SEED=${2:-1}; S=build/sanitize
OUT=$S OBJ=$S/obj LINK_KIND="-g -fsanitize=address,undefined" \
  EXTRA_CXXFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize=alignment,vptr,function -DSWGBM_TEST_LATE_GPU" \
  ./build.sh > $S.log 2>&1 || { tail -20 $S.log; exit 2; }
cp "$LLVM"/i686-w64-mingw32/bin/{libc++,libclang_rt.asan_dynamic-i386,libunwind,libwinpthread-1}.dll $S/
for t in apifuzz fakegame; do
  "$LLVM/bin/i686-w64-mingw32-clang++" -O1 -g -std=c++23 -w -fsanitize=address tools/test/$t.cpp -o $S/$t.exe -lgdi32 -luser32 -ldxguid || exit 2
done
export UBSAN_OPTIONS=print_stacktrace=1
run() {   # name, renderer, program and arguments
  local n=$1 r=$2 T=$S/run-$1; shift 2
  mkdir -p $T; rm -rf $T/SWGBModern; cp $S/*.dll $S/$1 $T/
  printf '[Display]\nRenderer=%s\nMode=windowed\nWindowWidth=640\nWindowHeight=480\nVSync=0\n[Audio]\nVolume=0\n[Enhancements]\nHDText=1\n[Debug]\nLog=1\nDiagnostics=1\nCaptureSeconds=1\nProfile=%s\n[Video]\nPlayIntro=0\n' $r $([ $r = d3d11 ] && echo 1 || echo 0) > $T/SWGBModern.ini
  (cd $T; timeout $((SEC * 3 + 60)) ./"$@" > out.txt 2>&1); local code=$?
  local bad=$(grep -c "runtime error\|ERROR: AddressSanitizer" $T/out.txt)
  # a late graphics card is waited for; "present failed" means that its memory was used too early
  [ $n = late-d3d12 ] && grep -q "present failed" $T/SWGBModern/logs/SWGBModern.log && bad=1
  if [ $code = 0 ] && [ $bad = 0 ]; then echo "ok    $n: $(tail -1 $T/out.txt)"; return 0; fi
  echo "FAIL  $n (exit $code), $*"; grep -m3 -A9 "runtime error\|ERROR: AddressSanitizer" $T/out.txt | cut -c1-170; tail -4 $T/SWGBModern/logs/SWGBModern.log; return 1
}
pids=(); i=0; fail=0
for r in software d3d11 d3d12 vulkan d3d10 opengl; do run fuzz-$r $r apifuzz.exe $SEC $((SEED + i)) & pids+=($!); i=$((i + 1)); done
SWGBM_LATE_GPU=1 run late-d3d12 d3d12 apifuzz.exe $SEC $((SEED + 6)) & pids+=($!)
run text software fakegame.exe 60 $((SEED + 1)) & pids+=($!)
run leftovers software fakegame.exe leftovers & pids+=($!)
for p in "${pids[@]}"; do wait $p || fail=1; done
exit $fail
