#!/usr/bin/env bash
# Builds ddraw.dll and dsound.dll (32-bit) with llvm-mingw.
set -e
cd "$(dirname "$0")"
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
CXX="$LLVM/bin/i686-w64-mingw32-clang++"
OUT="${OUT:-build/out}"; OBJ="${OBJ:-build/obj}"   # sanitize.sh builds beside the normal build
mkdir -p $OUT $OBJ
CXXFLAGS="-O2 -std=c++23 -Wall -Wno-unused-function -Wno-missing-braces -Wno-missing-exception-spec -fno-exceptions -DUNICODE_CFG ${EXTRA_CXXFLAGS}"
LDFLAGS="-shared ${LINK_KIND:--static -s} -Wl,--enable-stdcall-fixup -Wl,--kill-at"
VKSDK="${VULKAN_SDK:-$(ls -d /c/VulkanSDK/*/ 2>/dev/null | head -1)}"
DDRAW_SRC="src/common/common.cpp $(ls src/ddraw/*.cpp src/ddraw/backends/*.cpp | grep -v novulkan)"
if [ -n "$VKSDK" ] && [ -x "$VKSDK/Bin/glslangValidator.exe" ]; then
  python tools/gen_shaders.py "$VKSDK/Bin/glslangValidator.exe"
  CXXFLAGS="$CXXFLAGS -Ibuild -I$VKSDK/Include"
else
  python tools/gen_shaders.py
  echo "Vulkan SDK not found: building without the Vulkan backend"
  DDRAW_SRC="$(echo $DDRAW_SRC | sed 's#src/ddraw/backends/vulkan.cpp##') src/ddraw/backends/novulkan.cpp"
fi
JOBS=${JOBS:-$(( $(nproc) / 2 > 1 ? $(nproc) / 2 : 1 ))}   # half the cores
export CXX CXXFLAGS
# compile <folder> <sources...>: objects side by side, any error stops the build
compile() {
  local dir=$OBJ/$1; shift
  rm -rf "$dir"; mkdir -p "$dir"
  printf '%s\n' "$@" | xargs -P "$JOBS" -I{} sh -c '$CXX $CXXFLAGS -c "{}" -o "'"$dir"'/$(basename "{}" .cpp).o"'
}
echo "== ddraw.dll"
compile ddraw $DDRAW_SRC
$CXX $OBJ/ddraw/*.o src/ddraw/ddraw.def -o $OUT/ddraw.dll $LDFLAGS -Wl,-Map=$OUT/ddraw.map -lgdi32 -luser32 -lole32 -luuid -ldxguid -lwinmm -ldwmapi -ldxguid -lopengl32 -lpsapi -lvfw32 -lmfuuid -lwindowscodecs -lcabinet
echo "== dsound.dll"
compile dsound src/common/common.cpp src/dsound/*.cpp
$CXX $OBJ/dsound/*.o src/dsound/dsound.def -o $OUT/dsound.dll $LDFLAGS -lole32 -luuid -lwinmm -lavrt -lksuser -ldxguid -luuid
ls -la $OUT
