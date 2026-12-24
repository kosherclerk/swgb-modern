#pragma once
#include <vector>
namespace swgbm {
// The Vulkan surface format whose colors are shown as they are. A driver can list one
// format several times, once for each color space (Mesa on Wayland does): in any other
// than plain sRGB the picture came out pale. Numbers instead of Vulkan's names, so that
// tools/test/guard.cpp needs no Vulkan: B8G8R8A8_UNORM 44, R8G8B8A8_UNORM 37, SRGB_NONLINEAR 0.
template <class Format> Format PickSurfaceFormat(const std::vector<Format>& all) {
    for (const int want : {44, 37})
        for (auto& f : all) if ((int)f.format == want && (int)f.colorSpace == 0) return f;
    for (auto& f : all) if ((int)f.colorSpace == 0) return f;
    return all[0];
}
}
