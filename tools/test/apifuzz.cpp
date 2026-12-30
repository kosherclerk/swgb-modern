// Random use of both DLLs, built with sanitizers (see sanitize.sh): surfaces of
// any size, copies partly or fully outside, stretched, mirrored, with colour
// keys and onto themselves, GDI, palettes, resolution changes, window sizes,
// settings saved meanwhile; sounds of any format, started, moved, freed.
// The sanitizer ends it at the first wrong access. It checks itself only that the DLLs give back
// what they open: handles, and objects of the screen and of windows.
// usage: apifuzz <seconds> <seed>   (DLLs and SWGBModern.ini beside it)
#include <windows.h>
#include <ddraw.h>
#include <dsound.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <vector>

static unsigned state;
static int rnd(int n) { state = state * 1664525u + 1013904223u; return (int)((state >> 8) % (unsigned)n); }
static const int kModes[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 1024}, {1366, 768}, {1920, 1080}};
struct Surf { LPDIRECTDRAWSURFACE s; int w, h; };
static LPDIRECTDRAW dd;
static HWND hwnd;
static std::vector<Surf> surf;      // [0] is the screen, [1] the game's picture
static LPDIRECTDRAWPALETTE pal;
static char base[4096];

static RECT rect(int w, int h) {
    if (!rnd(4)) return {0, 0, w, h};
    RECT r = {rnd(w * 3 / 2) - w / 4, rnd(h * 3 / 2) - h / 4, 0, 0};
    r.right = r.left + rnd(rnd(2) ? 40 : w); r.bottom = r.top + rnd(rnd(2) ? 40 : h);
    return r;
}
static LPDIRECTDRAWSURFACE make(int w, int h) {
    DDSURFACEDESC d = {}; d.dwSize = sizeof(d);
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT; d.dwWidth = w; d.dwHeight = h; d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    LPDIRECTDRAWSURFACE s = nullptr;
    dd->CreateSurface(&d, &s, nullptr);
    return s;
}
static void mode() {
    for (auto& s : surf) if (s.s) s.s->Release();
    surf.clear();
    const int* m = kModes[rnd(6)];
    dd->SetDisplayMode(m[0], m[1], 8);
    DDSURFACEDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DDSD_CAPS; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    LPDIRECTDRAWSURFACE p = nullptr;
    dd->CreateSurface(&d, &p, nullptr);
    p->SetPalette(pal);
    surf = {{p, m[0], m[1]}, {make(m[0], m[1]), m[0], m[1]}};
}
static void draw() {
    // the screen seldom: a copy to it waits for the picture to be shown
    Surf& a = surf[rnd(30) ? 1 + rnd((int)surf.size() - 1) : 0]; Surf& b = surf[rnd((int)surf.size())];
    RECT r = rect(a.w, a.h), q = rect(b.w, b.h);
    switch (rnd(11)) {
    case 0: { DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = rnd(256); a.s->Blt(&r, nullptr, nullptr, DDBLT_COLORFILL, &fx); break; }
    case 1: case 2: {                                        // stretched, mirrored, keyed
        DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwDDFX = rnd(2) * DDBLTFX_MIRRORLEFTRIGHT | rnd(2) * DDBLTFX_MIRRORUPDOWN;
        fx.ddckSrcColorkey.dwColorSpaceLowValue = rnd(256); fx.ddckSrcColorkey.dwColorSpaceHighValue = rnd(256);
        a.s->Blt(rnd(5) ? &r : nullptr, b.s, rnd(5) ? &q : nullptr, rnd(2) * DDBLT_DDFX | rnd(2) * DDBLT_KEYSRC | (rnd(3) ? 0 : DDBLT_KEYSRCOVERRIDE), &fx); break; }
    case 3: case 4: a.s->BltFast(rnd(a.w * 2) - a.w / 2, rnd(a.h * 2) - a.h / 2, b.s, rnd(4) ? &q : nullptr, rnd(2) * DDBLTFAST_SRCCOLORKEY); break;
    case 5: { RECT f = q; OffsetRect(&f, rnd(40) - 20, rnd(40) - 20); b.s->Blt(&f, b.s, &q, 0, nullptr); break; }   // the view scrolls
    case 6: {                                                // direct access
        DDSURFACEDESC d = {}; d.dwSize = sizeof(d);
        if (FAILED(a.s->Lock(nullptr, &d, DDLOCK_WAIT, nullptr))) break;
        for (int i = 0; i < 40; i++) { const int y = rnd(a.h); memset((BYTE*)d.lpSurface + y * d.lPitch, rnd(256), a.w); }
        a.s->Unlock(nullptr); break; }
    case 7: case 8: {                                        // text
        HDC dc; if (FAILED(a.s->GetDC(&dc))) break;
        HFONT f = CreateFontA(-(6 + rnd(30)), 0, 0, 0, rnd(2) ? 700 : 400, rnd(8) == 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
        HGDIOBJ o = SelectObject(dc, f); SetBkMode(dc, rnd(3) ? TRANSPARENT : OPAQUE); SetTextColor(dc, 0x10FF0000 | rnd(256));
        const int n = rnd(10) ? rnd(60) : rnd(4000); const char* t = base + rnd(90);
        if (rnd(2)) TextOutA(dc, r.left, r.top, t, n); else DrawTextA(dc, t, n, &r, rnd(2) * DT_WORDBREAK | rnd(2) * DT_CENTER);
        SelectObject(dc, o); DeleteObject(f); a.s->ReleaseDC(dc); break; }
    case 9: {
        PALETTEENTRY e[256]; for (auto& x : e) x = {(BYTE)rnd(256), (BYTE)rnd(256), (BYTE)rnd(256), 0};
        const int at = rnd(256); pal->SetEntries(0, at, rnd(256 - at) + 1, e); break; }
    case 10: {
        DDCOLORKEY k = {(DWORD)rnd(256), (DWORD)rnd(256)};
        if (rnd(2)) a.s->SetColorKey(DDCKEY_SRCBLT | rnd(2) * DDCKEY_COLORSPACE, rnd(4) ? &k : nullptr);
        else if (surf.size() < 24) { const int w = 1 + rnd(rnd(6) ? 200 : 2500), h = 1 + rnd(rnd(6) ? 200 : 1400); if (auto s = make(w, h)) surf.push_back({s, w, h}); }
        else { const int i = 2 + rnd((int)surf.size() - 2); surf[i].s->Release(); surf.erase(surf.begin() + i); }
        break; }
    }
    if (!rnd(60)) surf[0].s->Blt(nullptr, surf[1].s, nullptr, DDBLT_WAIT, nullptr);   // a frame
}
static void settings() {
    static const char* filters[] = {"nearest", "sharp", "bilinear", "bicubic", "lanczos", "?"};
    static const char* scales[] = {"aspect", "integer", "stretch"};
    char f[8]; const char* ini = ".\\SWGBModern.ini";
    WritePrivateProfileStringA("Display", "Filter", filters[rnd(6)], ini);
    WritePrivateProfileStringA("Display", "ScaleMode", scales[rnd(3)], ini);
    sprintf(f, "%d", rnd(2)); WritePrivateProfileStringA("Display", "VSync", f, ini);
}

static LPDIRECTSOUND ds;
static std::vector<LPDIRECTSOUNDBUFFER> snd;
static HANDLE note;
static void sound() {
    if (snd.size() < 40 && !rnd(3)) {
        WAVEFORMATEX f = {WAVE_FORMAT_PCM, (WORD)(1 + rnd(2)), (DWORD)(rnd(4) ? 22050 : 100 + rnd(199000)), 0, 0, (WORD)(rnd(2) ? 16 : 8), 0};
        f.nBlockAlign = f.nChannels * f.wBitsPerSample / 8; f.nAvgBytesPerSec = f.nSamplesPerSec * f.nBlockAlign;
        DSBUFFERDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN | DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLPOSITIONNOTIFY;
        d.dwBufferBytes = 4 + rnd(rnd(3) ? 200 : 100000); d.lpwfxFormat = &f;
        LPDIRECTSOUNDBUFFER b = nullptr;
        if (!snd.empty() && !rnd(3)) ds->DuplicateSoundBuffer(snd[rnd((int)snd.size())], &b); else ds->CreateSoundBuffer(&d, &b, nullptr);
        if (b) snd.push_back(b);
        return;
    }
    if (snd.empty()) return;
    const int i = rnd((int)snd.size()); auto b = snd[i];
    DSBCAPS c = {sizeof(c)}; b->GetCaps(&c); const int size = (int)c.dwBufferBytes;
    switch (rnd(9)) {
    case 0: case 1: b->Play(0, 0, rnd(2) * DSBPLAY_LOOPING); break;
    case 2: b->Stop(); break;
    case 3: b->SetCurrentPosition(rnd(size + 8)); break;
    case 4: b->SetFrequency(rnd(5) ? 100 + rnd(199900) : 0); break;
    case 5: b->SetVolume(-rnd(10001)); b->SetPan(rnd(20001) - 10000); break;
    case 6: { void *p = nullptr, *q = nullptr; DWORD n = 0, m = 0; if (SUCCEEDED(b->Lock(rnd(size), rnd(size + 1), &p, &n, &q, &m, rnd(2) * DSBLOCK_FROMWRITECURSOR))) { memset(p, rnd(256), n); if (q) memset(q, rnd(256), m); b->Unlock(p, n, q, m); } break; }
    case 7: { IDirectSoundNotify* t = nullptr; b->QueryInterface(IID_IDirectSoundNotify, (void**)&t); if (t) { DSBPOSITIONNOTIFY p[2] = {{(DWORD)rnd(size), note}, {(DWORD)DSBPN_OFFSETSTOP, note}}; t->SetNotificationPositions(rnd(3), p); t->Release(); } break; }
    case 8: b->Release(); snd.erase(snd.begin() + i); break;
    }
}

// What the program has open while no surface but the first two and no sound is there.
struct Open { DWORD handles = 0, gdi = 0, user = 0, mb = 0; };
static Open open_() {
    for (auto b : snd) b->Release();
    snd.clear();
    Open o; GetProcessHandleCount(GetCurrentProcess(), &o.handles);
    o.gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS); o.user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    PROCESS_MEMORY_COUNTERS_EX pm = {}; pm.cb = sizeof(pm); K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof(pm));
    o.mb = (DWORD)(pm.PrivateUsage >> 20);
    return o;
}
// the smallest numbers of a part of the run
static Open least(const std::vector<Open>& all, size_t from, size_t to) {
    Open o = all[from];
    for (size_t i = from; i < to; i++) o = {std::min(o.handles, all[i].handles), std::min(o.gdi, all[i].gdi), std::min(o.user, all[i].user), std::min(o.mb, all[i].mb)};
    return o;
}

int main(int argc, char** argv) {
    const DWORD ms = (argc > 1 ? atoi(argv[1]) : 10) * 1000;
    state = argc > 2 ? atoi(argv[2]) : 1;
    for (int i = 0; i < (int)sizeof(base) - 1; i++) base[i] = rnd(7) ? (char)(33 + rnd(223)) : rnd(30) ? ' ' : '\n';
    auto newDraw = (HRESULT(WINAPI*)(GUID*, LPDIRECTDRAW*, IUnknown*))GetProcAddress(LoadLibraryA(".\\ddraw.dll"), "DirectDrawCreate");
    auto newSound = (HRESULT(WINAPI*)(LPCGUID, LPDIRECTSOUND*, LPUNKNOWN))GetProcAddress(LoadLibraryA(".\\dsound.dll"), "DirectSoundCreate");
    auto capture = (LONG(WINAPI*)(BOOL))GetProcAddress(GetModuleHandleA("ddraw.dll"), "SwgbmCapture");
    std::vector<Open> opens;
    if (!newDraw || !newSound) { printf("FAIL: a DLL is missing\n"); return 2; }
    WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "apifuzz"; wc.hInstance = GetModuleHandleA(nullptr);
    RegisterClassA(&wc);
    hwnd = CreateWindowExA(WS_EX_NOACTIVATE, "apifuzz", "apifuzz", WS_POPUP, 0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
    newDraw(nullptr, &dd, nullptr); newSound(nullptr, &ds, nullptr);
    note = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    dd->SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    PALETTEENTRY e[256]; for (auto& x : e) x = {(BYTE)rnd(256), (BYTE)rnd(256), (BYTE)rnd(256), 0};
    dd->CreatePalette(DDPCAPS_8BIT, e, &pal, nullptr);
    mode();
    int calls = 0;
    DWORD resized = 0, saved = 0, moded = GetTickCount();
    for (const DWORD t0 = GetTickCount(); GetTickCount() - t0 < ms;) {
        MSG m; while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        for (int i = 0; i < 60; i++, calls++) { draw(); sound(); }     // the mod makes the message loop sleep
        const DWORD now = GetTickCount();
        if (now - resized > 150) { resized = now; SetWindowPos(hwnd, nullptr, 0, 0, 1 + rnd(1500), 1 + rnd(1000), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
        if (now - saved > 700) { saved = now; settings(); }
        if (now - moded > 1200) { moded = now; mode(); opens.push_back(open_()); if (capture && opens.size() < 30 && opens.size() % 3 == 0) capture(TRUE); }
    }
    bool grows = false;
    if (const size_t n = opens.size(); n >= 8) {
        const Open a = least(opens, n / 4, n / 2), b = least(opens, n - n / 4, n);
        grows = b.handles > a.handles + 40 || b.gdi > a.gdi + 20 || b.user > a.user + 20;
        printf("handles %lu -> %lu, GDI %lu -> %lu, windows %lu -> %lu, memory %lu -> %lu MB\n", a.handles, b.handles, a.gdi, b.gdi, a.user, b.user, a.mb, b.mb);
    }
    printf("%s seed %s: %d calls, %ld captures\n", grows ? "FAIL (more and more is open)" : "ok", argc > 2 ? argv[2] : "1", calls, capture ? capture(FALSE) : 0); fflush(stdout);
    TerminateProcess(GetCurrentProcess(), grows);
}
