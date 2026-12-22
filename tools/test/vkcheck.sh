#!/usr/bin/env bash
# The Vulkan renderer under the validation layer of the Vulkan SDK (see vkcheck.cpp).
cd "$(dirname "$0")/../.."
LLVM="${LLVM_MINGW:-$(ls -d /c/Users/*/AppData/Local/Microsoft/WinGet/Packages/MartinStorsjo.LLVM-MinGW*/llvm-mingw-* 2>/dev/null | head -1)}"
SDK="${VULKAN_SDK:-$(ls -d /c/VulkanSDK/*/ 2>/dev/null | head -1)}"
[ -f "$SDK/Bin/VkLayer_khronos_validation.json" ] || { echo "no Vulkan SDK: skipped"; exit 0; }
D=build/vkcheck; mkdir -p $D
"$LLVM/bin/x86_64-w64-mingw32-clang++" -O1 -std=c++17 -static -w -Ibuild -I"$SDK/Include" tools/test/vkcheck.cpp src/ddraw/backends/vulkan.cpp src/common/common.cpp -o $D/vkcheck.exe -lgdi32 -luser32 -lole32 -lshell32 || exit 1
export VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_PATH="$(cygpath -w "$SDK/Bin")" VK_KHRONOS_VALIDATION_VALIDATE_SYNC=1
timeout 100 $D/vkcheck.exe > $D/out.txt 2>&1; code=$?
tail -1 $D/out.txt
n=$(grep -c "Validation \(Error\|Warning\)\|VUID-\|SYNC-HAZARD" $D/out.txt)
[ "$n" = 0 ] || { grep -o "VUID-[A-Za-z0-9-]*\|SYNC-HAZARD[A-Z-]*" $D/out.txt | sort | uniq -c; exit 1; }
exit $code
