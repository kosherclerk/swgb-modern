// Software renderer: palette conversion + scaling on the CPU, shown with GDI.
// Works everywhere (VMs, RDP, broken drivers). Only rows that changed are
// scaled, drawn over with the text layer and sent to the window; the work is
// split over the processor's cores.
#include "../renderer.h"
#include "softscale.h"
#include <algorithm>
#include <thread>

namespace swgbm {
namespace {

struct Dib {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* bits = nullptr;
    int w = 0, h = 0;
    ~Dib() { Free(); }
    void Free() {
        if (dc) DeleteDC(dc);
        if (bmp) DeleteObject(bmp);
        dc = nullptr; bmp = nullptr; bits = nullptr; w = h = 0;
    }
    bool Ensure(int nw, int nh) {
        if (nw == w && nh == h && bits) return false;
        Free();
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = nw;
        bi.bmiHeader.biHeight = -nh;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        dc = CreateCompatibleDC(nullptr);
        bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (bmp) SelectObject(dc, bmp);
        w = nw; h = nh;
        return true;
    }
};

// Splits rows over a few threads that stay: starting eight for every frame cost
// more than their work. (Windows events, not std::condition_variable: when the
// game exits, Windows ends the threads wherever they are.)
class Workers {
public:
    Workers() {
        const int n = (int)std::min(8u, std::max(1u, std::thread::hardware_concurrency())) - 1;
        go_ = CreateSemaphoreW(nullptr, 0, 64, nullptr);
        done_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        for (int i = 0; go_ && done_ && i < n; i++)
            if (HANDLE t = CreateThread(nullptr, 65536, Start, this, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) threads_.push_back(t);
    }
    ~Workers() {
        quit_ = true;
        if (!threads_.empty()) ReleaseSemaphore(go_, (LONG)threads_.size(), nullptr);
        for (HANDLE t : threads_) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
        if (go_) CloseHandle(go_);
        if (done_) CloseHandle(done_);
    }
    template <class F> void Rows(int n, F fn) {
        const int parts = (int)threads_.size() + 1;
        if (n < 256 || parts == 1) { fn(0, n); return; }
        chunk_ = (n + parts - 1) / parts; rows_ = n;
        fn_ = [](void* f, int a, int b) { (*(F*)f)(a, b); };
        arg_ = &fn;
        next_ = 0; left_ = parts - 1;
        ReleaseSemaphore(go_, parts - 1, nullptr);
        Work();
        WaitForSingleObject(done_, INFINITE);
    }

private:
    static DWORD WINAPI Start(void* p) { ((Workers*)p)->Loop(); return 0; }
    void Work() {
        for (LONG a; (a = InterlockedExchangeAdd(&next_, chunk_)) < rows_;) fn_(arg_, a, std::min<int>(rows_, a + chunk_));
    }
    void Loop() {
        for (;;) {
            WaitForSingleObject(go_, INFINITE);
            if (quit_) return;
            Work();
            if (!InterlockedDecrement(&left_)) SetEvent(done_);
        }
    }
    HANDLE go_ = nullptr, done_ = nullptr;
    std::vector<HANDLE> threads_;
    volatile bool quit_ = false;
    volatile LONG next_ = 0, left_ = 0;
    int chunk_ = 0, rows_ = 0;
    void (*fn_)(void*, int, int) = nullptr;
    void* arg_ = nullptr;
};

class SoftwareRenderer : public Renderer {
public:
    const char* Name() const override { return "Software (GDI)"; }
    bool Init(HWND hwnd) override { hwnd_ = hwnd; return true; }

    bool Present(const Frame& f, const Viewport& vp, int cw, int ch, const PresentOptions& opt) override {
        if (vp.w <= 0 || vp.h <= 0) return true;
        const std::vector<Region> regions = RegionsFor(vp, opt);
        bool all = pic_.Ensure(vp.w, vp.h) || f.paletteChanged || f.width != fw_ || f.height != fh_ || !SameRegions(regions);
        if (!pic_.bits) return false;
        if (all) Plan(regions, f, vp);
        rows_.clear();
        f.DirtyRows(all, f.height, [&](int y0, int y1) {
            for (const Part& p : parts_) {
                int from, to;
                p.y.Uses(y0, y1, from, to);
                from = std::max(from, p.y0); to = std::min(to, p.y1);
                if (from < to) rows_.push_back({p.top + from, p.top + to});
            }
        });

        // the text layer has the viewport's pixels; a video is stretched over it
        const Overlay* o = overlay_ && overlay_->visible && overlay_->width > 0 && overlay_->height > 0 ? overlay_ : nullptr;
        float ox = 0, oy = 0, ow = 0, oh = 0;
        if (o) OverlayRect(*o, f, vp, ox, oy, ow, oh);
        const RECT at = {(int)(ox + .5f) - vp.x, (int)(oy + .5f) - vp.y, (int)(ow + .5f), (int)(oh + .5f)};
        const bool exact = o && !at.left && !at.top && at.right == vp.w && at.bottom == vp.h && o->width == vp.w && o->height == vp.h;
        const int layer = !o ? 0 : (exact ? 1 : 2) + (o->hideFrame ? 2 : 0);
        if (exact) {
            blank_.resize(vp.h);
            o->DirtyRows(layer != layer_, o->height, [&](int y0, int y1) {
                rows_.push_back({y0, y1});
                std::fill(blank_.begin() + y0, blank_.begin() + y1, 0);
            });
        }
        // Nothing changed, yet a picture is wanted: the window may have lost it.
        if (rows_.empty() || layer != layer_ || layer == 2 || layer == 4 || cw != cw_ || ch != ch_ || memcmp(&vp, &vp_, sizeof(vp))) all = true;
        layer_ = layer; cw_ = cw; ch_ = ch; vp_ = vp;
        if (all) rows_.assign(1, {0, vp.h});
        Merge();
        const bool hide = o && o->hideFrame;
        for (const auto& r : rows_)
            workers_.Rows(r.second - r.first, [&](int a, int b) {
                if (hide) memset(pic_.bits + (size_t)(r.first + a) * vp.w, 0, (size_t)(b - a) * vp.w * 4);
                else for (const Part& p : parts_) Scale(f, p, r.first + a, r.first + b, exact ? o : nullptr);
                if (hide && exact) for (int y = r.first + a; y < r.first + b; y++) Text(*o, y, 0, vp.w);
            });
        if (o && !exact) DrawStretched(*o, at);

        HDC win = GetDC(hwnd_);
        if (!win) return true;
        if (all) {
            HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
            const RECT margins[4] = {{0, 0, cw, vp.y}, {0, vp.y + vp.h, cw, ch}, {0, vp.y, vp.x, vp.y + vp.h}, {vp.x + vp.w, vp.y, cw, vp.y + vp.h}};
            for (const RECT& m : margins) if (m.right > m.left && m.bottom > m.top) FillRect(win, &m, black);
        }
        // Every row goes to the window finished; layer by layer the text flickered.
        for (const auto& r : rows_) BitBlt(win, vp.x, vp.y + r.first, vp.w, r.second - r.first, pic_.dc, 0, r.first, SRCCOPY);
        ReleaseDC(hwnd_, win);
        if (opt.vsync) {
            static auto flush = (HRESULT(WINAPI*)())GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush");
            if (flush) flush();
        }
        return true;
    }

private:
    struct Part { ScaleAxis x, y; int left, top, x0, x1, y0, y1; };   // a region; [x0,x1) x [y0,y1) of it is in the picture

    // The upscalers need a graphics card; Sharp stands in for them.
    static Filter Usable(Filter f) { return f == Filter::Nearest || f == Filter::Bilinear || f == Filter::PixelArt ? f : Filter::Sharp; }
    bool SameRegions(const std::vector<Region>& r) const {
        return r.size() == regions_.size() && std::equal(r.begin(), r.end(), regions_.begin(), [](const Region& a, const Region& b) {
            return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && a.u0 == b.u0 && a.v0 == b.v0 && a.u1 == b.u1 && a.v1 == b.v1 && a.filter == b.filter;
        });
    }
    void Plan(const std::vector<Region>& regions, const Frame& f, const Viewport& vp) {
        fw_ = f.width; fh_ = f.height; regions_ = regions;
        parts_.clear();
        for (const Region& r : regions) {
            if (r.w <= 0 || r.h <= 0) continue;
            Part p;
            p.left = r.x - vp.x; p.top = r.y - vp.y;
            p.x0 = std::max(0, -p.left); p.x1 = std::min(r.w, vp.w - p.left);
            p.y0 = std::max(0, -p.top); p.y1 = std::min(r.h, vp.h - p.top);
            if (p.x0 >= p.x1 || p.y0 >= p.y1) continue;
            p.x.Build(r.w, f.width, r.u0, r.u1, Usable(r.filter));
            p.y.Build(r.h, f.height, r.v0, r.v1, Usable(r.filter));
            parts_.push_back(std::move(p));
        }
    }
    // Draws the picture's rows [y0, y1) of a region, each at once with its text:
    // a second pass over a 4K picture costs as much again.
    void Scale(const Frame& f, const Part& p, int y0, int y1, const Overlay* text) {
        const int n = p.x1 - p.x0;
        std::vector<uint32_t> line(f.width), scaled[2];
        int have[2] = {-1, -1};
        auto row = [&](int y, int keep) -> const uint32_t* {   // a game row, scaled across
            if (have[0] == y) return scaled[0].data();
            if (have[1] == y) return scaled[1].data();
            const int i = have[0] == keep ? 1 : 0;
            scaled[i].resize(n);
            const uint8_t* s = f.pixels.data() + (size_t)y * f.width;
            for (int x = 0; x < f.width; x++) line[x] = f.palette[s[x]];
            ScaleRow(scaled[i].data(), line.data(), p.x, p.x0, p.x1);
            have[i] = y;
            return scaled[i].data();
        };
        for (int y = std::max(y0 - p.top, p.y0), end = std::min(y1 - p.top, p.y1); y < end; y++) {
            const uint32_t* top = row(p.y.a[y], p.y.b[y]);
            const uint32_t* below = row(p.y.b[y], p.y.a[y]);
            MixRows(pic_.bits + (size_t)(p.top + y) * pic_.w + p.left + p.x0, top, below, p.y.w[y], n);
            if (text) Text(*text, p.top + y, p.left + p.x0, n);
        }
    }
    void Text(const Overlay& o, int y, int x, int n) {
        if (blank_[y]) return;
        const bool drawn = BlendRow(pic_.bits + (size_t)y * pic_.w + x, o.pixels.data() + (size_t)y * o.width + x, n);
        if (n == o.width) blank_[y] = !drawn;
    }
    // rows_ in order, each row once; neighbours go together.
    void Merge() {
        std::sort(rows_.begin(), rows_.end());
        size_t n = 0;
        for (const auto& r : rows_) {
            if (n && r.first <= rows_[n - 1].second + 8) rows_[n - 1].second = std::max(rows_[n - 1].second, r.second);
            else rows_[n++] = r;
        }
        rows_.resize(n);
    }
    void DrawStretched(const Overlay& o, const RECT& at) {
        const bool full = ov_.Ensure(o.width, o.height);
        if (!ov_.bits) return;
        o.DirtyRows(full, o.height, [&](int y0, int y1) {
            memcpy(ov_.bits + (size_t)y0 * o.width, o.pixels.data() + (size_t)y0 * o.width, (size_t)(y1 - y0) * o.width * 4);
        });
        const BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        SetStretchBltMode(pic_.dc, HALFTONE);
        GdiAlphaBlend(pic_.dc, at.left, at.top, at.right, at.bottom, ov_.dc, 0, 0, o.width, o.height, bf);
        GdiFlush();
    }

    HWND hwnd_ = nullptr;
    Dib pic_, ov_;                            // what the window shows; a video
    std::vector<uint8_t> blank_;              // rows of the text layer known to be empty
    std::vector<Region> regions_;             // pic_ was made with these, from a frame of fw_ x fh_
    std::vector<Part> parts_;
    int fw_ = 0, fh_ = 0;
    std::vector<std::pair<int, int>> rows_;   // of the picture, to be shown
    Viewport vp_ = {};                        // the last picture's place
    int cw_ = 0, ch_ = 0, layer_ = -1;
    Workers workers_;
};

} // namespace

std::unique_ptr<Renderer> CreateSoftwareRenderer() { return std::make_unique<SoftwareRenderer>(); }

} // namespace swgbm
