// Renderer backend interface. The game renders 8-bit palettized frames on the CPU
// (emulated DirectDraw surfaces); a backend only has to show such a frame scaled
// into the window. GPU backends upload the indices as an R8 texture plus a 256
// entry palette, resolve the palette in pass 1 (at game resolution, so filtering
// operates on real colors) and scale/filter into the swapchain in pass 2.
#pragma once
#include "../common/common.h"
#include <vector>
#include <memory>

namespace swgbm {

// PixelArt (internal, mouse-wheel zoom): crisp texels with 1-pixel
// anti-aliased edges at any non-integer scale; bilinear below 1x.
enum class Filter { Nearest = 0, Sharp = 1, Bilinear = 2, PixelArt = 3,
                    Bicubic = 4, Lanczos = 5, Fsr = 6, XbrFsr = 7 };   // shaders/upscale.inc
enum class ScaleMode { Aspect = 0, Integer = 1, Stretch = 2 };

struct Viewport { int x, y, w, h; };

struct Frame {
    int width = 0, height = 0;          // game resolution
    std::vector<uint8_t> pixels;        // width*height indices, tightly packed
    uint32_t palette[256];              // 0x00RRGGBB entries
    // Rows [dirtyY0, dirtyY1) changed since the previous Present(); backends
    // upload only those (empty range = indices unchanged). paletteChanged set
    // when the palette differs. Both are "everything" after a size change.
    int dirtyY0 = 0, dirtyY1 = 0;
    bool paletteChanged = true;
    bool Dirty() const { return dirtyY1 > dirtyY0 || paletteChanged; }
    void MarkAll() { dirtyY0 = 0; dirtyY1 = height; paletteChanged = true; }
};

// Part of the game frame drawn into part of the window (mouse-wheel zoom draws
// the battlefield and the command panel as two regions).
struct Region {
    int x = 0, y = 0, w = 0, h = 0;          // destination, client pixels
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;    // source, fraction of the frame
    Filter filter = Filter::Nearest;
};

struct PresentOptions {
    Filter filter = Filter::Nearest;
    bool vsync = true;
    float sharpness = 0.5f;             // of the FSR filter, 0-1
    // Empty: the whole frame into the viewport. Otherwise these regions.
    std::vector<Region> regions;
};

// The regions to draw for a frame (the whole frame into vp unless the
// presenter set regions).
inline std::vector<Region> RegionsFor(const Viewport& vp, const PresentOptions& opt) {
    if (!opt.regions.empty()) return opt.regions;
    Region r;
    r.x = vp.x; r.y = vp.y; r.w = vp.w; r.h = vp.h;
    r.filter = opt.filter;
    return {r};
}

// RGBA layer composited above the game image (intro videos, HD text, HD menu
// backgrounds). Pixels are premultiplied BGRA, width*height, top-down.
struct Overlay {
    bool visible = false;
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
    int dirtyY0 = 0, dirtyY1 = 0;      // rows to upload (like Frame)
    // The parts of them that changed, if known: texts at the top and the bottom
    // of a 4K screen made every change a 33 MB upload.
    std::vector<std::pair<int, int>> spans;
    void MarkAll() { dirtyY0 = 0; dirtyY1 = height; spans.clear(); }
    template <class F> void DirtyRows(bool all, F upload) const {
        if (all) upload(0, height);
        else if (dirtyY1 <= dirtyY0) return;
        else if (spans.empty()) upload(dirtyY0, dirtyY1);
        else for (const auto& s : spans) upload(s.first, s.second);
    }
    // Destination in game-frame coordinates (scaled with the frame); a
    // fullscreen video uses {0,0,frame w,frame h}.
    float x = 0, y = 0, w = 0, h = 0;
    bool hideFrame = false;            // draw black instead of the game image (videos)
};

class Renderer {
public:
    virtual ~Renderer() {}
    virtual const char* Name() const = 0;
    // Called on the presenter thread. Return false if the API is unavailable so
    // the presenter can fall back to the next backend.
    virtual bool Init(HWND hwnd) = 0;
    // Draw frame into viewport (client coordinates); clear the rest black.
    virtual bool Present(const Frame& f, const Viewport& vp, int clientW, int clientH,
                         const PresentOptions& opt) = 0;
    // Optional: block until the swapchain can accept another frame (low
    // latency: the presenter then snapshots the freshest game frame).
    virtual void WaitForNextFrame() {}
    // Whether identical frames may be skipped (some drivers behave better
    // with a steady present cadence).
    virtual bool SkipIdenticalFrames() const { return true; }
    // Optional overlay; drawn after the game image in Present(). Backends that
    // do not override it simply show no overlay.
    virtual void SetOverlay(const Overlay* o) { overlay_ = o; }

protected:
    const Overlay* overlay_ = nullptr;
    // Overlay rect in client coordinates for a viewport.
    static void OverlayRect(const Overlay& o, const Frame& f, const Viewport& vp, float& x, float& y, float& w, float& h) {
        float sx = (float)vp.w / f.width, sy = (float)vp.h / f.height;
        x = vp.x + o.x * sx; y = vp.y + o.y * sy; w = o.w * sx; h = o.h * sy;
    }
};

std::unique_ptr<Renderer> CreateSoftwareRenderer();
std::unique_ptr<Renderer> CreateD3D11Renderer();
std::unique_ptr<Renderer> CreateD3D10Renderer();
std::unique_ptr<Renderer> CreateD3D12Renderer();
std::unique_ptr<Renderer> CreateOpenGLRenderer();
std::unique_ptr<Renderer> CreateVulkanRenderer();

// Shaders (sources in src/ddraw/shaders): bytecode for Direct3D 10/11/12, GLSL
// text for OpenGL; Vulkan includes SPIR-V built from the same GLSL.
extern const unsigned char kDxVertex[], kDxPalette[], kDxScale[], kDxOverlay[];
extern const unsigned kDxVertexSize, kDxPaletteSize, kDxScaleSize, kDxOverlaySize;
extern const char* g_glslVertex;
extern const char* g_glslPaletteFrag;
extern const char* g_glslScaleFrag;
extern const char* g_glslOverlayFrag;

// Constant block shared by all GPU backends for the scale pass (std140 compatible)
struct ScaleConstants {
    float srcSize[4];   // w, h, 1/w, 1/h of game frame
    float dstSize[4];   // viewport w, h, 1/w, 1/h
    int   filter;       // Filter enum
    float sharpness;
    float pad[2];
    float uvRect[4];    // source u0, v0, width, height (fractions of the frame)
};

} // namespace swgbm
