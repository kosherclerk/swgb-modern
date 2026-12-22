// The Vulkan renderer under the Vulkan SDK's validation layer (64-bit only, so
// the renderer's source is built for it here): frames, text layer, zoom regions,
// resizing, minimizing, vsync on and off.   Run by vkcheck.sh.
#include "../../src/ddraw/renderer.h"
#include <stdio.h>
#include <algorithm>
using namespace swgbm;
void swgbm::CalmDriver(const wchar_t*) {}

int main() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"vkcheck";
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(WS_EX_NOACTIVATE, wc.lpszClassName, L"Vulkan check", WS_OVERLAPPEDWINDOW, 60, 60, 700, 520, nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    int bad = 0, retries = 0;
    for (int life = 0; life < 2; life++) {
        auto r = CreateVulkanRenderer();
        if (!r->Init(w)) { printf("Vulkan is not available\n"); return 2; }
        Frame f; Overlay o; PresentOptions opt;
        for (int i = 0; i < 400; i++) {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            const int fw = i < 200 ? 800 : 1280, fh = i < 200 ? 600 : 720;
            bool all = i == 0;
            if (f.width != fw) { f.width = fw; f.height = fh; f.pixels.assign((size_t)fw * fh, 0); all = true; }
            if (i % 40 == 20) SetWindowPos(w, nullptr, 0, 0, 500 + i, 400 + i / 2, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (i == 150) ShowWindow(w, SW_SHOWMINNOACTIVE);
            if (i == 160) ShowWindow(w, SW_SHOWNOACTIVATE);
            if (i % 50 == 49) opt.vsync = !opt.vsync;
            opt.filter = (Filter)(i / 10 % 8);
            r->WaitForNextFrame();
            f.dirtyY0 = i * 7 % (fh - 50); f.dirtyY1 = f.dirtyY0 + (i % 3 ? 50 : 0); f.paletteChanged = i % 5 == 0;
            for (int y = f.dirtyY0; y < f.dirtyY1; y++) memset(&f.pixels[(size_t)y * fw], i, fw);
            for (int c = 0; c < 256; c++) f.palette[c] = (uint32_t)(c * 0x010203 + i);
            RECT rc; GetClientRect(w, &rc);
            const int cw = rc.right, ch = rc.bottom;
            if (cw <= 0 || ch <= 0) { Sleep(5); continue; }
            const Viewport vp = {cw / 10, 0, cw - cw / 5, ch};
            o.visible = i % 60 > 10;
            if (o.width != vp.w || o.height != vp.h) { o.width = vp.w; o.height = vp.h; o.pixels.assign((size_t)vp.w * vp.h, 0x40000040); o.MarkAll(); }
            else { o.dirtyY0 = 0; o.dirtyY1 = vp.h; o.spans = {{0, 32}, {64, 96}, {vp.h - 20, vp.h}}; }
            o.w = (float)fw; o.h = (float)fh; o.hideFrame = i % 90 == 80;
            if (!o.visible || i % 60 == 11) o.MarkAll();
            opt.regions.clear();
            if (i % 30 > 20) opt.regions = {{vp.x, 0, vp.w, ch / 2, 0, 0, 1, .7f, Filter::PixelArt}, {vp.x, ch / 2, vp.w, ch - ch / 2, 0, .7f, 1, 1, Filter::Sharp}};
            if (all) f.MarkAll();
            r->SetOverlay(&o);
            if (!r->Present(f, vp, cw, ch, opt)) { printf("frame %d failed\n", i); bad++; break; }
            if (r->TakeRetry()) { retries++; f.MarkAll(); }
        }
    }
    printf("drawn, %d failed, %d sent again\n", bad, retries);
    return bad != 0;
}
