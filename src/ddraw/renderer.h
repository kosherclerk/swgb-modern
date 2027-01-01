// Renderer backend interface. The game renders 8-bit palettized frames on the CPU
// (emulated DirectDraw surfaces); a backend only has to show such a frame scaled
// into the window. GPU backends upload the indices as an R8 texture plus a 256
// entry palette, resolve the palette in pass 1 (at game resolution, so filtering
// operates on real colors) and scale/filter into the swapchain in pass 2.
#pragma once
#include "../common/common.h"
#include <vector>
#include <memory>
#include <algorithm>

namespace swgbm {

// PixelArt (internal, mouse-wheel zoom): crisp texels with 1-pixel
// anti-aliased edges at any non-integer scale; bilinear below 1x.
enum class Filter { Nearest = 0, Sharp = 1, Bilinear = 2, PixelArt = 3,
                    Bicubic = 4, Lanczos = 5 };   // shaders/upscale.inc
enum class ScaleMode { Aspect = 0, Integer = 1, Stretch = 2 };

struct Viewport { int x, y, w, h; };

// Rows of a picture that changed since the previous Present(): [dirtyY0, dirtyY1)
// and, if known, the parts of it that did. A unit at the top and the minimap at
// the bottom made every frame a full upload; texts did the same to the text layer.
struct ChangedRows {
    int dirtyY0 = 0, dirtyY1 = 0;
    std::vector<std::pair<int, int>> spans;   // ascending, apart; empty: the whole range
    template <class F> void DirtyRows(bool all, int height, F upload) const {
        if (all) upload(0, height);
        else if (dirtyY1 <= dirtyY0) return;
        else if (spans.empty()) upload(dirtyY0, dirtyY1);
        else for (const auto& s : spans) upload(s.first, s.second);
    }
};

struct Frame : ChangedRows {
    int width = 0, height = 0;          // game resolution, and `extra` rows
    // A window over the zoomed battlefield (dialoglayer.h) is shown at a scale of its own. Its
    // picture is in the last `extra` rows, from the left, with kPad more pixels of its edge on each
    // side for the filters. dialog: where it is in the game's picture; empty: there is none.
    // dialogPart: without the empty margin, from the corner of `dialog`.
    static constexpr int kPad = 4;
    int extra = 0;
    RECT dialog = {}, dialogPart = {};
    bool dialogMoved = false;           // opened, closed or moved since the last frame
    int Rows() const { return height - extra; }        // of the game's picture
    // A row of the game's picture with the window in it again, as the game has drawn it
    void DialogRow(int y, uint8_t* row) const {
        if (y < dialog.top || y >= dialog.bottom) return;
        memcpy(row + dialog.left, pixels.data() + (size_t)(Rows() + kPad + y - dialog.top) * width + kPad, dialog.right - dialog.left);
    }
    std::vector<uint8_t> pixels;        // width*height indices, tightly packed
    uint32_t palette[256];              // 0x00RRGGBB entries
    // Backends upload only the changed rows (none = indices unchanged).
    // paletteChanged is set when the palette differs. Both are "everything"
    // after a size change.
    bool paletteChanged = true;
    // In the rows above partY only the columns partX0..partX1 changed (zoom: the game
    // draws nothing beside them). Uploading more does no harm, the pixels are right.
    int partY = 0, partX0 = 0, partX1 = 0;
    template <class F> void DirtyParts(bool all, F upload) const {        // x0, y0, x1, y1
        DirtyRows(all, height, [&](int y0, int y1) {
            const int m = all ? y0 : std::min(y1, std::max(y0, partY));
            if (m > y0) upload(partX0, y0, partX1, m);
            if (y1 > m) upload(0, m, width, y1);
        });
    }
    bool Dirty() const { return dirtyY1 > dirtyY0 || paletteChanged || dialogMoved; }
    void MarkAll() { dirtyY0 = 0; dirtyY1 = height; spans.clear(); paletteChanged = true; partY = 0; }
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
    bool whole = false;     // no waiting, but no torn pictures either, where the renderer has the choice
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

// RGBA layer composited above the game image (intro videos, HD text).
// Pixels are premultiplied BGRA, width*height, top-down.
struct Overlay : ChangedRows {
    bool visible = false;
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
    void MarkAll() { dirtyY0 = 0; dirtyY1 = height; spans.clear(); }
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
    // Optional overlay; drawn after the game image in Present(). Backends that
    // do not override it simply show no overlay.
    virtual void SetOverlay(const Overlay* o) { overlay_ = o; }
    // Whether the last Present() could not show its frame (the window was just
    // changing): the presenter then sends everything again.
    bool TakeRetry() { const bool r = retry_; retry_ = false; return r; }

protected:
    bool retry_ = false;
    const Overlay* overlay_ = nullptr;
    // Overlay rect in client coordinates for a viewport.
    static void OverlayRect(const Overlay& o, const Frame& f, const Viewport& vp, float& x, float& y, float& w, float& h) {
        float sx = (float)vp.w / f.width, sy = (float)vp.h / f.height;
        x = vp.x + o.x * sx; y = vp.y + o.y * sy; w = o.w * sx; h = o.h * sy;
    }
};

// Keeps a waiting thread of the graphics driver (a DLL name) from using a whole
// core. Called by the renderer when its device exists.
void CalmDriver(const wchar_t* driver);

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
    int   pad[3];
    float uvRect[4];    // source u0, v0, width, height (fractions of the frame)
};

} // namespace swgbm
