// Text layer test: a stand-in for the game that drives the real ddraw.dll.
//
// It draws the way the engine does (GDI text into an 8-bit back buffer, black
// shadow first, often over the previous text without clearing; the whole buffer
// copied 1:1 to the screen surface) with random maps, unexplored black, fog
// checkerboards, scrolling, dialogs, fades and a cursor - and keeps the same
// picture WITHOUT text, so the correct result is always known:
//   - every pixel of the screen surface must be the picture without text, or
//     exactly what the game drew there (text left as the game drew it);
//     anything else is a ghost;
//   - every text the layer shows must really be in the game's buffer.
// usage: fakegame <steps> <seed> | fakegame cut | fakegame alt   (ddraw.dll and SWGBModern.ini beside it)
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <vector>
#include <string>

static const int W = 640, H = 480;
static LPDIRECTDRAWSURFACE prim, back, aux;
static std::vector<BYTE> truth(W * H), saved;
static unsigned rngState = 1;
static int rnd(int n) { rngState = rngState * 1664525u + 1013904223u; return (int)((rngState >> 8) % (unsigned)n); }

// a colour of the surface's own table (PALETTEINDEX would mean the DC's palette: always black)
static COLORREF INDEX(int i) { return 0x10FF0000 | i; }

struct Text { int x, y; std::string s; int color; bool shadow; bool on; int font; };
static std::vector<Text> texts;
static HFONT fonts[3];
typedef int(WINAPI* ShownFn)(RECT*, int);

struct Pix { LPDIRECTDRAWSURFACE s; BYTE* p; int pitch;
    Pix(LPDIRECTDRAWSURFACE x) : s(x) { DDSURFACEDESC d = {}; d.dwSize = sizeof(d); s->Lock(nullptr, &d, DDLOCK_WAIT, nullptr); p = (BYTE*)d.lpSurface; pitch = d.lPitch; }
    ~Pix() { s->Unlock(p); }
    BYTE& at(int x, int y) { return p[y * pitch + x]; } };

static BYTE mapPixel(int kind, int x, int y, int ox, int oy) {
    int mx = x + ox, my = y + oy;
    unsigned h = (unsigned)(mx / 3 * 7349 + my / 2 * 9151); h ^= h >> 7;
    BYTE terrain = (BYTE)(20 + h % 60);
    switch (kind) {
    case 0: return terrain;                                                   // map
    case 1: return 0;                                                         // unexplored
    case 2: return ((x ^ y) & 1) ? 0 : terrain;                               // fog checkerboard
    default: return (mx / 90 + my / 70) % 3 == 0 ? 0 : (mx / 90 + my / 70) % 3 == 1 ? terrain : ((x ^ y) & 1) ? 0 : terrain;  // mixed
    }
}
static int mapKind = 0, mapX = 0, mapY = 0;

// (re)draws the map in a rectangle, in the buffer and in the truth
static void drawMap(RECT r) {
    Pix b(back);
    for (int y = r.top; y < r.bottom; y++) for (int x = r.left; x < r.right; x++) b.at(x, y) = truth[y * W + x] = mapPixel(mapKind, x, y, mapX, mapY);
}
static void drawTextGdi(const Text& t) {
    HDC dc;
    if (back->GetDC(&dc) != DD_OK) return;
    HGDIOBJ of = SelectObject(dc, fonts[t.font]);
    SetBkMode(dc, TRANSPARENT);
    for (int pass = t.shadow ? 0 : 1; pass < 2; pass++) {
        SetTextColor(dc, INDEX(pass ? t.color : 0));
        int o = pass ? 0 : 1;
        if (t.s.size() > 24) { RECT r = {t.x - o, t.y + o, t.x + 260 - o, t.y + 60 + o}; DrawTextA(dc, t.s.c_str(), -1, &r, DT_WORDBREAK); }
        else TextOutA(dc, t.x - o, t.y + o, t.s.c_str(), (int)t.s.size());
    }
    SelectObject(dc, of);
    back->ReleaseDC(dc);
}
// Scores and messages: drawn once into a small surface of their own, which is
// copied with a colour key onto the screen every frame, over itself.
struct Panel { LPDIRECTDRAWSURFACE s; int x, y, used; bool on; };
static const int PW = 250, PH = 20;
static void drawPanel(Panel& p, const char* text, int color) {
    DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = 1;
    p.s->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    HDC dc; p.s->GetDC(&dc);
    HGDIOBJ of = SelectObject(dc, fonts[1]);
    SetBkMode(dc, TRANSPARENT);
    SIZE sz; GetTextExtentPoint32A(dc, text, (int)strlen(text), &sz); p.used = sz.cx + 4;
    for (int pass = 0; pass < 2; pass++) { SetTextColor(dc, INDEX(pass ? color : 0)); RECT r = {2 - 1 + pass, 1 + 1 - pass, PW, PH}; DrawTextA(dc, text, -1, &r, 0); }
    SelectObject(dc, of);
    p.s->ReleaseDC(dc);
}
static void copyPanel(Panel& p) {
    RECT s = {0, 0, std::min(PW, p.used), PH - 1}, d = {p.x, p.y, p.x + s.right, p.y + s.bottom};
    back->Blt(&d, p.s, &s, DDBLT_KEYSRC | DDBLT_WAIT, nullptr);
}
static RECT boxOf(const Text& t) { RECT r = {t.x - 3, t.y - 3, std::min<LONG>(W, t.x + 264), std::min<LONG>(H, t.y + (t.s.size() > 24 ? 66 : 30))}; return r; }

// The tooltip: its box is darkened with the checkerboard (over whatever is
// there, also over its own text from the last frame) and the text drawn again.
static Text tip = {12, 404, "Shows the entire gameplay area on a smaller scale. To navigate, click a location, or drag the white box.", 255, true, false, 0};
static void drawTip() {
    { Pix b(back); for (int y = 400; y < 470; y++) for (int x = 8; x < 300; x++) if (!((x ^ y) & 1)) b.at(x, y) = truth[y * W + x] = 0; }
    drawTextGdi(tip);
}

// The engine scrolls by copying strips of a surface onto itself; ddraw.dll joins
// them. Random runs of strips (in order, against it, with gaps, mixed with
// other access) must give what copying them one at a time gives.
static int shiftTest() {
    std::vector<BYTE> want(W * H), row(W * H);
    { Pix p(aux); for (int i = 0; i < W * H; i++) p.at(i % W, i / W) = want[i] = (BYTE)rnd(256); }
    int wrong = 0;
    for (int run = 0; run < 1500; run++) {
        int dx = rnd(49) - 24, dy = rnd(3) ? 0 : rnd(33) - 16, w = 1 + rnd(24), top = 30 + rnd(60), h = 20 + rnd(300), n = 1 + rnd(24);
        bool right = rnd(8) ? dx <= 0 : dx > 0;
        int x = right ? 30 : W - 30 - w, over = rnd(3) ? 0 : rnd(std::min(w, abs(dx) + 3));   // strips overlapping a little
        for (int i = 0; i < n && x >= 26 && x + w <= W - 26; i++, x += right ? w - over : over - w) {
            if (rnd(40) == 0) x += right ? 1 : -1;                              // a gap
            RECT d = {x, top, x + w, top + h}, s = {x - dx, top - dy, x + w - dx, top + h - dy};
            aux->Blt(&d, aux, &s, DDBLT_WAIT, nullptr);
            for (int y = 0; y < h; y++) memcpy(&row[y * w], &want[(s.top + y) * W + s.left], w);
            for (int y = 0; y < h; y++) memcpy(&want[(top + y) * W + x], &row[y * w], w);
            if (rnd(60) == 0) { DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = 7; RECT f = {50, 50, 90, 90}; aux->Blt(&f, nullptr, nullptr, DDBLT_COLORFILL, &fx); for (int y = 50; y < 90; y++) memset(&want[y * W + 50], 7, 40); }
        }
        if (rnd(3)) continue;                                                   // straight on to the next run
        Pix p(aux); bool same = true;
        for (int y = 0; y < H && same; y++) same = !memcmp(&p.at(0, y), &want[y * W], W);
        if (!same) { wrong++; for (int y = 0; y < H; y++) memcpy(&want[y * W], &p.at(0, y), W); }
    }
    return wrong;
}

// HD text partly under something: what is above the cover must stay as it was,
// although the smooth letters are not exactly where the game's are. Enlarged
// window (see textlayer.sh); its picture before and after covering is compared.
static std::vector<DWORD> windowPicture(HWND hwnd, int& w, int& h) {
    Sleep(250);                                                                 // shown by the presenter thread
    for (MSG m; PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageA(&m);
    // the real size: the mod answers this program's own calls with the game's
    RECT r = {}; ((BOOL(WINAPI*)(HWND, RECT*))GetProcAddress(GetModuleHandleA("user32"), "GetClientRect"))(hwnd, &r); w = r.right; h = r.bottom;
    HDC dc = CreateCompatibleDC(nullptr); BITMAPINFO bi = {}; void* bits = nullptr;
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32};
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ o = SelectObject(dc, b);
    PrintWindow(hwnd, dc, 3); GdiFlush();
    std::vector<DWORD> px((DWORD*)bits, (DWORD*)bits + (size_t)w * h);
    SelectObject(dc, o); DeleteObject(b); DeleteDC(dc);
    return px;
}
static int cutTest(HWND hwnd) {
    const char* lines[] = {"Unique Units: Dark Trooper (Trooper), Probot (Scout), Tall Building", "Strong Units: Troopers and Mechs, Heavy Weapons; Fortress Bonus: Build",
                           "Airbase Units cost 5% less in Tech Level 3, 15% less in Level 4; Units", "Civilization Bonus: Ore miners work 10% faster, Power Droids, Kitts."};
    int wrong = 0, letters = 0, w, h;
    for (int ink : {255, 0})
    for (int cut = 5; cut <= 11; cut++) {     // rows left above the cover (4: one row of the letters, shown in the game's own font)
        { Pix b(back); for (int y = 0; y < H; y++) memset(&b.at(0, y), 60, W); }
        HDC dc; back->GetDC(&dc); HGDIOBJ of = SelectObject(dc, fonts[0]); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, INDEX(ink));
        for (int i = 0; i < 12; i++) TextOutA(dc, 20 + i * 3, 10 + i * 38, lines[i % 4], (int)strlen(lines[i % 4]));
        SelectObject(dc, of); back->ReleaseDC(dc);
        prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
        const auto before = windowPicture(hwnd, w, h);
        { Pix b(back); for (int i = 0; i < 12; i++) for (int y = 10 + i * 38 + cut; y < 10 + i * 38 + 24; y++) memset(&b.at(0, y), 90, W); }
        prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
        const auto after = windowPicture(hwnd, w, h);
        for (int i = 0; i < 12; i++)
            for (int y = (10 + i * 38) * h / H; y < (10 + i * 38 + cut) * h / H - 1; y++)
                for (int x = 0; x < w; x++) { const size_t k = (size_t)y * w + x; if (getenv("VERBOSE") && before[k] != after[k]) printf("cut %d line %d: %d,%d %06lx -> %06lx\n", cut, i, x, y, before[k], after[k]); letters += before[k] != before[0]; wrong += before[k] != after[k]; }
    }
    printf("%s text partly covered: %d of %d letter pixels above the cover changed (window %dx%d)\n", wrong || letters < 10000 ? "FAIL" : "ok", wrong, letters, w, h);
    fflush(stdout);
    return wrong || letters < 10000;
}

// Alternative text rendering: the letters are pixels of the picture. However often
// a text is drawn over itself, in whatever colours, over a picture changed in places
// or not, it must look as if drawn once over the picture as it is now.
static int altTest(LPDIRECTDRAW dd) {
    DDSURFACEDESC sd = {}; sd.dwSize = sizeof(sd); sd.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT; sd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    const char* words[] = {"Objectives have changed.", "Mini-map", "200", "Tech Level 1", "Shows the entire gameplay area on a smaller scale. To navigate, click a location, or drag the white box."};
    for (int i = 0; i < 8; i++) texts.push_back({10 + (i % 2) * 310, 10 + (i / 2) * 110, words[i % 5], 255, i % 3 != 0, true, i % 3});
    long long wrong = 0, letters = 0, soft = 0;
    LPDIRECTDRAWSURFACE real = back;
    for (int step = 0; step < 300; step++) {
        const int what = rnd(4);
        if (!step || what == 0) { mapKind = rnd(4); mapX = rnd(1000); mapY = rnd(1000); drawMap({0, 0, W, H}); }
        else if (what == 1) { for (auto& t : texts) if (rnd(2)) drawMap(boxOf(t)); }
        else if (what == 2) for (auto& t : texts) if (rnd(2)) t.color = 200 + rnd(56);
        for (auto& t : texts) drawTextGdi(t);
        sd.dwWidth = W; sd.dwHeight = H; LPDIRECTDRAWSURFACE once; dd->CreateSurface(&sd, &once, nullptr);
        { Pix o(once); for (int y = 0; y < H; y++) memcpy(&o.at(0, y), &truth[y * W], W); }
        back = once; for (auto& t : texts) drawTextGdi(t); back = real;
        { Pix a(real), o(once);
          for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const BYTE g = o.at(x, y), t = truth[y * W + x];
            letters += g != t; wrong += a.at(x, y) != g;
            if (g != t && g) { bool ink = false; for (auto& u : texts) ink |= g == u.color; soft += !ink; } } }
        once->Release();
    }
    // a small picture with a transparent colour: no edge may be mixed with that colour,
    // also in one drawn before the colour is set (as the game does with the scores)
    int rim = 0, outline = 0;
    for (int late = 0; late < 2; late++) {
        Panel p = {}; sd.dwWidth = PW; sd.dwHeight = PH; dd->CreateSurface(&sd, &p.s, nullptr);
        DDCOLORKEY ck = {1, 1}; if (!late) p.s->SetColorKey(DDCKEY_SRCBLT, &ck);
        drawPanel(p, "New Centrif: 660/660", 0);
        { Pix b(p.s); for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) { rim += b.at(x, y) > 1; outline += !b.at(x, y); } }
        p.s->Release();
    }
    const bool bad = wrong * 1000 > letters || letters < 100000 || soft * 10 < letters || rim || outline < 200;
    printf("%s alternative text: %lld of %lld letter pixels differ after drawing again, %lld smooth, %d on the rim of a transparent picture (%d letter pixels)\n", bad ? "FAIL" : "ok", wrong, letters, soft, rim, outline);
    fflush(stdout);
    return bad;
}

int main(int argc, char** argv) {
    int steps = argc > 1 ? atoi(argv[1]) : 2000;
    rngState = argc > 2 ? (unsigned)atoi(argv[2]) : 1;
    HMODULE dll = LoadLibraryA("ddraw.dll");
    auto create = (HRESULT(WINAPI*)(GUID*, LPDIRECTDRAW*, IUnknown*))GetProcAddress(dll, "DirectDrawCreate");
    auto shown = (ShownFn)GetProcAddress(dll, "SwgbmTextShown");
    if (!create || !shown) { printf("FAIL: ddraw.dll without DirectDrawCreate/SwgbmTextShown\n"); return 2; }
    WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "fakegame"; wc.hInstance = GetModuleHandleA(nullptr);
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowExA(0, "fakegame", "fakegame", WS_POPUP, 0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
    LPDIRECTDRAW dd; create(nullptr, &dd, nullptr);
    dd->SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    dd->SetDisplayMode(W, H, 8);
    DDSURFACEDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DDSD_CAPS; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    dd->CreateSurface(&d, &prim, nullptr);
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT; d.dwWidth = W; d.dwHeight = H; d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    dd->CreateSurface(&d, &back, nullptr); dd->CreateSurface(&d, &aux, nullptr);
    PALETTEENTRY pe[256];
    for (int i = 0; i < 256; i++) pe[i] = {(BYTE)(i * 37), (BYTE)(i * 91), (BYTE)(i * 53), 0};
    pe[0] = {0, 0, 0, 0}; pe[255] = {255, 255, 255, 0};
    LPDIRECTDRAWPALETTE pal; dd->CreatePalette(DDPCAPS_8BIT, pe, &pal, nullptr); prim->SetPalette(pal);
    fonts[0] = CreateFontA(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
    fonts[1] = CreateFontA(-12, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
    fonts[2] = CreateFontA(-19, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
    if (argc > 1 && !strcmp(argv[1], "cut")) TerminateProcess(GetCurrentProcess(), cutTest(hwnd));
    if (argc > 1 && !strcmp(argv[1], "alt")) TerminateProcess(GetCurrentProcess(), altTest(dd));
    const char* words[] = {"Objectives have changed.", "Mini-map", "200", "4/5", "Tech Level 1", "New Centrif: 660/660", "Command Center",
                           "Shows the entire gameplay area on a smaller scale. To navigate, click a location, or drag the white box."};
    // even seeds: texts apart, like the game's screens; odd: overlapping (stress)
    const bool apart = rngState % 2 == 0;
    for (int i = 0; i < 12; i++) texts.push_back({apart ? 8 + (i % 2) * 312 + rnd(30) : 8 + (i % 3) * 200 + rnd(20), apart ? 6 + (i / 2) * 79 + rnd(6) : 8 + (i / 3) * 110 + rnd(20), words[rnd(apart && i % 2 ? 7 : 8)], 200 + rnd(56), rnd(4) != 0, false, rnd(3)});
    Panel panels[3];
    for (int i = 0; i < 3; i++) {
        d.dwWidth = PW; d.dwHeight = PH; dd->CreateSurface(&d, &panels[i].s, nullptr);
        DDCOLORKEY ck = {1, 1}; panels[i].s->SetColorKey(DDCKEY_SRCBLT, &ck);
        panels[i].x = 370; panels[i].y = apart ? 60 + i * 158 : 100 + i * 23; panels[i].on = false;
    }
    if (int bad = shiftTest()) { printf("FAIL shifts in place: %d of 1500 differ\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); }
    drawMap({0, 0, W, H});
    long long ghostPx = 0, ghostSteps = 0, badTexts = 0, textPx = 0, lowPx = 0, dirtPx = 0; int firstBad = -1; const char* op = ""; char firstOp[64] = "";
    for (int step = 0; step < steps; step++) {
        int what = rnd(100);
        if (what < 45) {          // scroll: the map is redrawn, then every text, over the fresh map
            op = "scroll"; mapX += rnd(33) - 16; mapY += rnd(33) - 16; if (rnd(12) == 0) mapKind = rnd(4);
            drawMap({0, 0, W, H});
            for (auto& t : texts) if (t.on) drawTextGdi(t);
        } else if (what < 60) {   // a text is drawn again over itself, not cleared
            op = "redraw"; for (auto& t : texts) if (t.on && rnd(3) == 0) drawTextGdi(t);
        } else if (what < 72) {   // a text appears
            op = "show"; int k = rnd((int)texts.size()); Text& t = texts[k]; if (!t.on && !(apart && k == 10)) { t.on = true; t.s = words[rnd(apart && k % 2 ? 7 : 8)]; t.color = 200 + rnd(56); drawMap(boxOf(t)); drawTextGdi(t); }
        } else if (what < 82) {   // a text goes: its area is redrawn
            op = "hide"; Text& t = texts[rnd((int)texts.size())]; if (t.on) { t.on = false; drawMap(boxOf(t)); for (auto& u : texts) if (u.on) drawTextGdi(u); }
        } else if (what < 90) {   // new colour, over the old text (blinking messages)
            op = "recolour"; Text& t = texts[rnd((int)texts.size())]; if (t.on) { t.color = 200 + rnd(56); drawTextGdi(t); }
        } else if (what < 95) {   // only part of the map is redrawn (animated units); texts there again
            op = "partial"; int x = rnd(W - 120), y = rnd(H - 90); mapKind = mapKind; drawMap({x, y, x + 120, y + 90}); for (auto& t : texts) if (t.on) drawTextGdi(t);
        } else {                  // screen change: everything gone, black or another picture
            op = "clear"; for (auto& t : texts) t.on = false; mapKind = rnd(4); mapX = rnd(1000); drawMap({0, 0, W, H});
        }
        for (auto& p : panels) {
            if (rnd(14) == 0) {
                if (p.on && rnd(2)) { p.on = false; drawMap({p.x, p.y, p.x + PW, p.y + PH}); for (auto& t : texts) if (t.on) drawTextGdi(t); }
                else { if (p.on) { drawMap({p.x, p.y, p.x + PW, p.y + PH}); for (auto& t : texts) if (t.on) drawTextGdi(t); } p.on = true; drawPanel(p, words[rnd(7)], 200 + rnd(56)); }
            }
        }
        for (auto& p : panels) if (p.on) copyPanel(p);
        if (apart) {
            if (rnd(25) == 0) { tip.on = !tip.on; drawMap({4, 396, 304, 474}); for (auto& p : panels) if (p.on) copyPanel(p); }
            if (tip.on) drawTip();
        }
        if (apart) texts[10].on = false;   // the tooltip's place
        // the cursor: drawn into the buffer for the copy, removed after it
        int cx = rnd(W - 24), cy = rnd(H - 24); std::vector<BYTE> under(24 * 24), tunder(24 * 24);
        { Pix b(back); for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { under[y * 24 + x] = b.at(cx + x, cy + y); tunder[y * 24 + x] = truth[(cy + y) * W + cx + x]; if (x <= y) b.at(cx + x, cy + y) = truth[(cy + y) * W + cx + x] = 10; } }
        RECT all = {0, 0, W, H};
        prim->Blt(&all, back, &all, 0, nullptr);
        {
            Pix p(prim), b(back); int bad = 0;
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                BYTE s = p.at(x, y), g = b.at(x, y), t = truth[y * W + x];
                if (g != t) {
                    textPx++;
                    if (s == g) {
                        lowPx++;
                        // left over although no cursor is on that text: dirt
                        bool excused = false; POINT q = {x, y}; RECT cur = {cx - 3, cy - 3, cx + 27, cy + 27}, o;
                        auto look = [&](RECT b) { if (PtInRect(&b, q) && IntersectRect(&o, &b, &cur)) excused = true; };
                        for (auto& t : texts) if (t.on) look(boxOf(t));
                        for (auto& p : panels) if (p.on) look({p.x, p.y, p.x + PW, p.y + PH});
                        if (tip.on) look({4, 396, 304, 474});
                        if (!excused && ++dirtPx % 40 == 1 && dirtPx < 400 && getenv("DIRT")) {
                            printf("step %d %s: %d over %d at %d,%d kind %d tip %d;", step, op, g, t, x, y, mapKind, (int)tip.on);
                            for (auto& u : texts) { RECT b = boxOf(u); if (u.on && PtInRect(&b, q)) printf(" text '%.10s' c%d at %d,%d", u.s.c_str(), u.color, u.x, u.y); }
                            for (auto& p : panels) if (p.on && x >= p.x && x < p.x + PW && y >= p.y && y < p.y + PH) printf(" panel at %d,%d", p.x, p.y);
                            printf("\n");
                        }
                        if (getenv("LOWRES") && lowPx < 4) printf("step %d %s: low-res at %d,%d (%d over %d), map kind %d, cursor %d,%d\n", step, op, x, y, g, t, mapKind, cx, cy);
                    }
                }
                if (s != g && s != t) {
                    if (!ghostPx && bad < 3 && getenv("VERBOSE")) {
                        printf("step %d %s: ghost at %d,%d shown %d, game %d, right %d, map kind %d, cursor %d,%d; texts here:", step, op, x, y, s, g, t, mapKind, cx, cy);
                        for (size_t k = 0; k < texts.size(); k++) { RECT bx = boxOf(texts[k]); POINT q = {x, y}; if (texts[k].on && PtInRect(&bx, q)) printf(" [%d '%.12s' colour %d shadow %d at %d,%d]", (int)k, texts[k].s.c_str(), texts[k].color, texts[k].shadow, texts[k].x, texts[k].y); }
                        printf("\n");
                    }
                    bad++;
                }
            }
            if (bad) { ghostPx += bad; ghostSteps++; if (firstBad < 0) { firstBad = step; snprintf(firstOp, 64, "%s", op); } }
        }
        RECT rs[256]; int n = shown(rs, 256);
        for (int i = 0; i < n; i++) {   // a shown text must overlap one that is on
            bool ok = false; for (auto& t : texts) { RECT o, bx = boxOf(t); if (t.on && IntersectRect(&o, &bx, &rs[i])) ok = true; }
            for (auto& p : panels) { RECT o, bx = {p.x, p.y, p.x + PW, p.y + PH}; if (p.on && IntersectRect(&o, &bx, &rs[i])) ok = true; }
            { RECT o, bx = {4, 396, 304, 474}; if (tip.on && IntersectRect(&o, &bx, &rs[i])) ok = true; }
            if (!ok) { badTexts++; if (firstBad < 0) { firstBad = step; snprintf(firstOp, 64, "%s (stray text)", op); } }
        }
        { Pix b(back); for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { b.at(cx + x, cy + y) = under[y * 24 + x]; truth[(cy + y) * W + cx + x] = tunder[y * 24 + x]; } }
        MSG m; while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
    // apart (as on the game's screens): next to nothing may be left; overlapping
    // texts can hide what is under them
    const bool dirty = dirtPx * 1000 > textPx * (apart ? 1 : 20);
    printf("%s seed %s: %d steps, ghost pixels %lld in %lld steps, stray texts %lld, low-res left %.2f%% (%.1f%% with those under the cursor)%s%s\n",
           ghostPx * 1000 > steps * 10 || badTexts || dirty ? "FAIL" : "ok", argc > 2 ? argv[2] : "1", steps, ghostPx, ghostSteps, badTexts, textPx ? dirtPx * 100.0 / textPx : 0.0, textPx ? lowPx * 100.0 / textPx : 0.0,
           firstBad >= 0 ? ", first at " : "", firstBad >= 0 ? firstOp : "");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), ghostPx * 1000 > steps * 10 || badTexts || dirty ? 1 : 0);
}
