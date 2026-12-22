// Software renderer: palette conversion + scaling on the CPU, shown with GDI.
// Works everywhere (VMs, RDP, broken drivers).
//  - Nearest: exact integer-mapped scaling straight into a viewport-sized DIB;
//    only rows whose source rows changed are recomputed, in parallel.
//  - Sharp: nearest pre-scale to the largest
//    integer factor, then GDI HALFTONE for the small remaining fraction.
//  - Bilinear: game-size conversion, GDI HALFTONE stretch.
#include "../renderer.h"
#include <algorithm>
#include <thread>
#include <emmintrin.h>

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
        Filter mode = opt.filter == Filter::Bilinear ? Filter::Bilinear : opt.filter == Filter::Nearest ? Filter::Nearest : Filter::Sharp;
        const bool regions = !opt.regions.empty();   // zoom: convert at game size, GDI scales each region
        if (regions) mode = Filter::Bilinear;
        int k = std::max(1, std::min(vp.w / f.width, vp.h / f.height)); // integer prescale (Sharp)
        int tw, th;
        if (mode == Filter::Nearest) { tw = vp.w; th = vp.h; }
        else if (mode == Filter::Sharp) { tw = f.width * k; th = f.height * k; }
        else { tw = f.width; th = f.height; }
        bool full = buf_.Ensure(tw, th) || f.paletteChanged || mode != lastMode_ || f.width != lastFw_ || f.height != lastFh_;
        lastMode_ = mode; lastFw_ = f.width; lastFh_ = f.height;
        if (!buf_.bits) return false;

        // map destination rows/cols to source rows/cols (nearest; by pixel centres,
        // like the graphics card does)
        if ((int)ymap_.size() != th || full) {
            ymap_.resize(th);
            xmap_.resize(tw);
            for (int y = 0; y < th; y++) ymap_[y] = (int)((int64_t)(2 * y + 1) * f.height / (2 * th));
            for (int x = 0; x < tw; x++) xmap_[x] = (int)((int64_t)(2 * x + 1) * f.width / (2 * tw));
        }
        int y0 = full ? 0 : f.dirtyY0, y1 = full ? f.height : f.dirtyY1;
        int shown0 = 0, shown1 = 0;              // the rows of buf_ that changed
        if (y1 > y0) {
            // destination rows whose source row is in [y0, y1)
            const int d0 = (int)(std::lower_bound(ymap_.begin(), ymap_.end(), y0) - ymap_.begin());
            const int d1 = (int)(std::lower_bound(ymap_.begin(), ymap_.end(), y1) - ymap_.begin());
            const uint8_t* px = f.pixels.data();
            const uint32_t* pal = f.palette;
            uint32_t* dst = buf_.bits;
            int fw = f.width;
            const int twice = tw == 2 * fw;      // 1920x1080 on a 4K screen
            shown0 = d0; shown1 = d1;
            workers_.Rows(d1 - d0, [&](int a, int b) {
                std::vector<uint32_t> line(fw);
                for (int y = d0 + a; y < d0 + b; y++) {
                    uint32_t* d = dst + (size_t)y * tw;
                    if (y > d0 + a && ymap_[y] == ymap_[y - 1]) { memcpy(d, d - tw, (size_t)tw * 4); continue; }
                    const uint8_t* s = px + (size_t)ymap_[y] * fw;
                    if (tw == fw) { for (int x = 0; x < fw; x++) d[x] = pal[s[x]]; continue; }
                    for (int x = 0; x < fw; x++) line[x] = pal[s[x]];
                    int x = 0;
                    if (twice)
                        for (; x + 4 <= fw; x += 4) {
                            const __m128i v = _mm_loadu_si128((const __m128i*)&line[x]);
                            _mm_storeu_si128((__m128i*)(d + 2 * x), _mm_unpacklo_epi32(v, v));
                            _mm_storeu_si128((__m128i*)(d + 2 * x + 4), _mm_unpackhi_epi32(v, v));
                        }
                    for (x *= 2; x < tw; x++) d[x] = line[xmap_[x]];
                }
            });
        }

        HDC win = GetDC(hwnd_);
        if (!win) return true;
        // Several layers (regions, text) are put together off screen and shown in
        // one step; drawn straight to the window the text flickered.
        const bool compose = (regions || (overlay_ && overlay_->visible)) && (back_.Ensure(cw, ch), back_.bits);
        HDC dc = compose ? back_.dc : win;
        auto show = [&] {
            if (compose) BitBlt(win, 0, 0, cw, ch, back_.dc, 0, 0, SRCCOPY);
            ReleaseDC(hwnd_, win);
        };
        HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
        RECT r;
        if (regions) {
            // the regions cover the viewport: paint only the margins (no flash of black)
            if (vp.y > 0) { r = {0, 0, cw, vp.y}; FillRect(dc, &r, black); }
            if (vp.y + vp.h < ch) { r = {0, vp.y + vp.h, cw, ch}; FillRect(dc, &r, black); }
            if (vp.x > 0) { r = {0, vp.y, vp.x, vp.y + vp.h}; FillRect(dc, &r, black); }
            if (vp.x + vp.w < cw) { r = {vp.x + vp.w, vp.y, cw, vp.y + vp.h}; FillRect(dc, &r, black); }
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            if (!(overlay_ && overlay_->visible && overlay_->hideFrame))
                for (const Region& rg : opt.regions)
                    StretchBlt(dc, rg.x, rg.y, rg.w, rg.h, buf_.dc, (int)(rg.u0 * tw + 0.5f), (int)(rg.v0 * th + 0.5f),
                               (int)((rg.u1 - rg.u0) * tw + 0.5f), (int)((rg.v1 - rg.v0) * th + 0.5f), SRCCOPY);
            lastCompose_ = true;
            DrawOverlay(dc, f, vp);
            show();
            if (opt.vsync) {
                static auto flush2 = (HRESULT(WINAPI*)())GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush");
                if (flush2) flush2();
            }
            return true;
        }
        if (vp.y > 0) { r = {0, 0, cw, vp.y}; FillRect(dc, &r, black); }
        if (vp.y + vp.h < ch) { r = {0, vp.y + vp.h, cw, ch}; FillRect(dc, &r, black); }
        if (vp.x > 0) { r = {0, vp.y, vp.x, vp.y + vp.h}; FillRect(dc, &r, black); }
        if (vp.x + vp.w < cw) { r = {vp.x + vp.w, vp.y, cw, vp.y + vp.h}; FillRect(dc, &r, black); }
        if (overlay_ && overlay_->visible && overlay_->hideFrame) {
            r = {vp.x, vp.y, vp.x + vp.w, vp.y + vp.h};
            FillRect(dc, &r, black);
        } else if (tw == vp.w && th == vp.h) {
            // straight to the window: what did not change is there already
            const bool part = !compose && !lastCompose_ && cw == lastCw_ && ch == lastCh_;
            const int a = part ? shown0 : 0, b = part ? shown1 : th;
            if (b > a) BitBlt(dc, vp.x, vp.y + a, vp.w, b - a, buf_.dc, 0, a, SRCCOPY);
        } else {
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchBlt(dc, vp.x, vp.y, vp.w, vp.h, buf_.dc, 0, 0, tw, th, SRCCOPY);
        }
        lastCompose_ = compose; lastCw_ = cw; lastCh_ = ch;
        DrawOverlay(dc, f, vp);
        show();
        if (opt.vsync) {
            static auto flush = (HRESULT(WINAPI*)())GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush");
            if (flush) flush();
        }
        return true;
    }

private:
    void DrawOverlay(HDC dc, const Frame& f, const Viewport& vp) {
        const Overlay* o = overlay_;
        if (!o || !o->visible || o->width <= 0 || o->height <= 0) return;
        bool full = ov_.Ensure(o->width, o->height);
        if (!ov_.bits) return;
        o->DirtyRows(full, [&](int y0, int y1) {
            memcpy(ov_.bits + (size_t)y0 * o->width, o->pixels.data() + (size_t)y0 * o->width, (size_t)(y1 - y0) * o->width * 4);
        });
        float x, y, w, h;
        OverlayRect(*o, f, vp, x, y, w, h);
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        SetStretchBltMode(dc, HALFTONE);
        GdiAlphaBlend(dc, (int)x, (int)y, (int)(w + 0.5f), (int)(h + 0.5f), ov_.dc, 0, 0, o->width, o->height, bf);
    }

    Dib ov_, back_;
    HWND hwnd_ = nullptr;
    Dib buf_;
    std::vector<int> xmap_, ymap_;
    Filter lastMode_ = Filter::Nearest;
    int lastFw_ = 0, lastFh_ = 0;
    int lastCw_ = 0, lastCh_ = 0;
    bool lastCompose_ = true;       // the last picture was not buf_ alone
    Workers workers_;
};

} // namespace

std::unique_ptr<Renderer> CreateSoftwareRenderer() { return std::make_unique<SoftwareRenderer>(); }

} // namespace swgbm
