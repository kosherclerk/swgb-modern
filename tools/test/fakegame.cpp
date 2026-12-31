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
// usage: fakegame <steps> <seed> | fakegame cut|messages|leftovers|recording [seed]   (ddraw.dll and SWGBModern.ini beside it)
#include <windows.h>
#include <ddraw.h>
#include <psapi.h>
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
static LPDIRECTDRAW ddraw;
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
// The presenter thread shows a picture some time later, on a busy PC much later:
// waits until colour index c is beside all twelve lines and nothing changes any more.
// Windows of other tests may cover this one: on Windows Server 2022 that part was
// missing until Windows asked for it again, about 0.1 s after they were gone.
static std::vector<DWORD> shownPicture(HWND hwnd, int& w, int& h, int c) {
    const DWORD want = (DWORD)(BYTE)(c * 37) << 16 | (DWORD)(BYTE)(c * 91) << 8 | (BYTE)(c * 53);
    std::vector<DWORD> last, now;
    for (int tries = 0, same = 0; tries < 200; tries++, Sleep(25)) {
        last.swap(now); now = windowPicture(hwnd, w, h);
        const int left = std::max(0, (w - W * h / H) / 2);                      // black bars at the sides
        bool there = now == last;
        for (int i = 0; i < 12 && there; i++) there = (now[(size_t)((10 + i * 38 + 20) * h / H) * w + left + 8] & 0xFFFFFF) == want;
        same = there ? same + 1 : 0;
        if (same == 6) return now;
    }
    printf("the window did not show the picture within 5 s\n");
    return now;
}
static int cutTest(HWND hwnd) {
    const char* lines[] = {"Unique Units: Dark Trooper (Trooper), Probot (Scout), Tall Building", "Strong Units: Troopers and Mechs, Heavy Weapons; Fortress Bonus: Build",
                           "Airbase Units cost 5% less in Tech Level 3, 15% less in Level 4; Units", "Civilization Bonus: Ore miners work 10% faster, Power Droids, Kitts."};
    int wrong = 0, letters = 0, w, h;
    // Windows loses a part of the window's picture and asks for it again (colour 30, not
    // the 60 of the texts below: a part that is still missing then shows)
    { Pix b(back); for (int y = 0; y < H; y++) memset(&b.at(0, y), 30, W); }
    prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
    const auto whole = shownPicture(hwnd, w, h, 30);
    { HDC dc = GetDC(hwnd); RECT r = {w / 4, h / 4, w / 2, h / 2}; FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); GdiFlush(); ReleaseDC(hwnd, dc);
      // not this program's own call: the mod takes that for the game's
      ((BOOL(WINAPI*)(HWND, const RECT*, BOOL))GetProcAddress(GetModuleHandleA("user32"), "InvalidateRect"))(hwnd, &r, FALSE); }
    if (shownPicture(hwnd, w, h, 30) != whole) { printf("FAIL a lost part of the window is not drawn again\n"); fflush(stdout); return 1; }
    for (int ink : {255, 0})
    for (int cut = 5; cut <= 11; cut++) {     // rows left above the cover (4: one row of the letters, shown in the game's own font)
        { Pix b(back); for (int y = 0; y < H; y++) memset(&b.at(0, y), 60, W); }
        HDC dc; back->GetDC(&dc); HGDIOBJ of = SelectObject(dc, fonts[0]); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, INDEX(ink));
        for (int i = 0; i < 12; i++) TextOutA(dc, 20 + i * 3, 10 + i * 38, lines[i % 4], (int)strlen(lines[i % 4]));
        SelectObject(dc, of); back->ReleaseDC(dc);
        prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
        const auto before = shownPicture(hwnd, w, h, 60);
        { Pix b(back); for (int i = 0; i < 12; i++) for (int y = 10 + i * 38 + cut; y < 10 + i * 38 + 24; y++) memset(&b.at(0, y), 90, W); }
        prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
        const auto after = shownPicture(hwnd, w, h, 90);
        if (after.size() != before.size()) { printf("FAIL text partly covered: the window changed its size to %dx%d\n", w, h); fflush(stdout); return 1; }
        const int wrongBefore = wrong; int x0 = w, y0 = h, x1 = 0, y1 = 0; size_t first = 0;
        for (int i = 0; i < 12; i++)
            for (int y = (10 + i * 38) * h / H; y < (10 + i * 38 + cut) * h / H - 1; y++)
                for (int x = 0; x < w; x++) { const size_t k = (size_t)y * w + x; if (before[k] != after[k]) { if (y0 == h) first = k; x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); } letters += before[k] != before[0]; wrong += before[k] != after[k]; }
        if (wrong > wrongBefore) printf("ink %d, %d rows left: %d pixels changed within %d,%d-%d,%d; the first %06lx -> %06lx\n", ink, cut, wrong - wrongBefore, x0, y0, x1, y1, before[first], after[first]);
    }
    printf("%s text partly covered: %d of %d letter pixels above the cover changed (window %dx%d)\n", wrong || letters < 10000 ? "FAIL" : "ok", wrong, letters, w, h);
    fflush(stdout);
    return wrong || letters < 10000;
}

// Eight messages with outlines (five texts each), copied onto the battlefield in every
// frame, as Expanding Fronts does it. How long the copies take when everything under them
// was redrawn, and when only a part was: that took 13 times as long up to 2.1.5, and a
// battle with many messages ran at 40 pictures per second.
static int messageTest(void (WINAPI* work)(LONG*, LONG*)) {
    const char* lines[] = {"Morn advanced to Tech Level 4.", "Boss Whorl: Run you cowards!", "Barriss Offee advanced to Tech Level 4.", "Essara Till: Your situation is hopeless!"};
    LPDIRECTDRAWSURFACE s[8];
    DDSURFACEDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT; d.dwWidth = 400; d.dwHeight = 20; d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    for (int i = 0; i < 8; i++) {
        ddraw->CreateSurface(&d, &s[i], nullptr);
        DDCOLORKEY ck = {1, 1}; s[i]->SetColorKey(DDCKEY_SRCBLT, &ck);
        DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = 1;
        s[i]->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        HDC dc; s[i]->GetDC(&dc); HGDIOBJ of = SelectObject(dc, fonts[1]); SetBkMode(dc, TRANSPARENT);
        const int at[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0}};
        for (int k = 0; k < 5; k++) { SetTextColor(dc, INDEX(k == 4 ? 200 + i : 0)); TextOutA(dc, 4 + at[k][0], 2 + at[k][1], lines[i % 4], (int)strlen(lines[i % 4])); }
        SelectObject(dc, of); s[i]->ReleaseDC(dc);
    }
    double ms[2] = {};
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f);
    for (int run = 0; run < 3; run++)
        for (int part = 0; part < 2; part++) {
            double sum = 0;
            for (int n = 0; n < 60; n++) {
                { Pix p(back); const int x0 = part ? 40 + n * 3 % 90 : 0, x1 = part ? x0 + 30 : W; for (int y = 0; y < 200; y++) for (int x = x0; x < x1; x++) p.at(x, y) = (BYTE)(10 + rnd(180)); }
                QueryPerformanceCounter(&a);
                for (int i = 0; i < 8; i++) { RECT from = {0, 0, 400, 20}, to = {5, 5 + i * 20, 405, 25 + i * 20}; back->Blt(&to, s[i], &from, DDBLT_KEYSRC | DDBLT_WAIT, nullptr); }
                QueryPerformanceCounter(&b); sum += (double)(b.QuadPart - a.QuadPart) * 1000 / f.QuadPart;
                prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
            }
            sum /= 60; if (!run || sum < ms[part]) ms[part] = sum;
        }
    const bool slow = ms[1] > ms[0] * 8 && ms[1] > 1;
    printf("%s eight messages: %.2f ms per picture, %.2f ms when a part of the picture under them changed\n", slow ? "FAIL" : "ok", ms[0], ms[1]);
    // The view scrolls: the picture moves with the texts on it, the new edge is drawn, and the texts
    // are drawn at their old places again. Nothing about them changed, so nothing is to be done.
    // The version before drew all bands and made all images again in every frame.
    LONG was[2] = {}, now[2] = {};
    if (work) for (int n = 0; n < 60; n++) {
        if (n == 10) { Sleep(300); work(&was[0], &was[1]); }
        RECT from = {4, 0, W, 400}, to = {0, 0, W - 4, 400}; back->Blt(&to, back, &from, DDBLT_WAIT, nullptr);
        { Pix p(back); for (int y = 0; y < 400; y++) for (int x = W - 4; x < W; x++) p.at(x, y) = (BYTE)(10 + rnd(180));
          for (int y = 0; y < 170; y++) for (int x = 0; x < 410; x++) p.at(x, y) = (BYTE)(10 + rnd(180)); }
        // the last one is like a text of the panel: drawn again only now and then, so the order of the texts changes
        for (int i = 0; i < 8; i++) {
            if (i == 7 && n % 2) continue;
            const int y = i == 7 ? 420 : 5 + i * 20;
            RECT f2 = {0, 0, 400, 20}, t2 = {5, y, 405, y + 20}; back->Blt(&t2, s[i], &f2, DDBLT_KEYSRC | DDBLT_WAIT, nullptr);
        }
        prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr); Sleep(20);
    }
    if (work) { Sleep(300); work(&now[0], &now[1]); }
    const LONG bands = now[0] - was[0], images = now[1] - was[1];
    const bool again = !work || bands > 20 || images > 5;
    printf("%s scrolling under eight messages: %ld bands and %ld images drawn again in 50 pictures\n", again ? "FAIL" : "ok", bands, images);
    fflush(stdout);
    return slow || again;
}

// The hint at the bottom of the battlefield ("Right-click to collect carbon...", with a black
// outline) and the panel below, which is black and nearly black lines. The cursor goes over
// both: what is under it is saved in a surface of its own and put back. A single black pixel
// of the hint was found again on every black line the cursor came to. In a real battle there
// were 2800 such texts after 45 minutes, and the game ran at 20 pictures per second.
static int leftoverTest(ShownFn shown) {
    const int CW = 30, CH = 25, P = 400;          // the cursor; the panel's first row
    LPDIRECTDRAWSURFACE under; DDSURFACEDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    d.dwWidth = CW; d.dwHeight = CH; d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN; ddraw->CreateSurface(&d, &under, nullptr);
    const BYTE stone[] = {0, 0, 255, 255, 0x8D, 0x8B, 0x7E, 0x1C};      // the panel's edge has white and black pixels
    { Pix b(back); for (int y = P; y < H; y++) for (int x = 0; x < W; x++) b.at(x, y) = y < P + 24 ? stone[rnd(8)] : y % 4 < 2 ? 1 : 0; }
    const char* hint = "Right-click to collect carbon. Build a Carbon Processing Center nearby to collect carbon faster.";
    static RECT rs[8192];
    int most = 0;
    for (int turn = 0; turn < 120; turn++) {
        const int x0 = rnd(520), slow = 3 + rnd(12);
        for (int n = 0; n < 40; n++) {
            const bool on = n < 6 + turn % 12;                 // the hint goes away while the cursor is on it
            { Pix b(back); for (int y = 340; y < P; y++) for (int x = 0; x < W; x++) b.at(x, y) = (BYTE)(rnd(5) ? 20 + rnd(60) : 0); }
            if (on) {
                HDC dc; back->GetDC(&dc); HGDIOBJ of = SelectObject(dc, fonts[1]); SetBkMode(dc, TRANSPARENT);
                const int at[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0}};
                for (int k = 0; k < 5; k++) { SetTextColor(dc, INDEX(k == 4 ? 255 : 0)); TextOutA(dc, 5 + at[k][0], P - 17 + at[k][1], hint, (int)strlen(hint)); }
                SelectObject(dc, of); back->ReleaseDC(dc);
            }
            const bool far_ = n >= 24;
            const int cx = far_ ? rnd(W - CW) : std::max(0, std::min(W - CW, x0 + rnd(9) - 4)), cy = far_ ? P + rnd(H - P - CH) : std::min(H - CH, P - 50 + n * slow / 2);
            RECT cur = {cx, cy, cx + CW, cy + CH}, all = {0, 0, CW, CH}, screen = {0, 0, W, H};
            under->Blt(&all, back, &cur, DDBLT_WAIT, nullptr);
            { Pix b(back); for (int y = 0; y < CH; y++) for (int x = 0; x < CW - y; x++) b.at(cx + x, cy + y) = 200; }
            prim->Blt(&screen, back, &screen, DDBLT_WAIT, nullptr);
            back->Blt(&cur, under, &all, DDBLT_WAIT, nullptr);
            if (n > 35) most = std::max(most, shown(rs, 8192));
        }
    }
    // the panel and the last cursor have no text
    printf("%s leftovers of a hint: %d texts shown while there is none\n", most ? "FAIL" : "ok", most);
    fflush(stdout);
    return most > 0;
}

// The technology tree: cards in rows, a name on each, all in one color. The game scrolls it by
// moving the picture and drawing only the new edge. A name that goes out at the edge has no new
// place: at its old one there is now another card. When the distance is close to that between
// two cards, some strokes of both names are at the same pixels, and the old name was taken for
// still being there: pieces of it were shown over the new one.
struct Tree {
    enum { CW = 63, GAP = 67, ROW = 110, TOP = 40, N = 60 };
    const char* names[16] = {"Power", "Core", "Factory", "Temple", "Fortress", "Troop", "Center", "Heavy", "Weapons", "Prefab", "Shelter", "Droid", "Energy", "Trooper", "Repeater", "Fighter"};
    std::vector<int> name = std::vector<int>(N * 4 * 2);
    int view = 0;
    LPDIRECTDRAWSURFACE card = nullptr;           // if there is one, each card is drawn in it and copied
    bool asGame = false;                          // the new part is a column wider, and a name in it is drawn as a whole (seen in Expanding Fronts)
    Tree() { for (int& n : name) n = rnd(16); }
    // draws what is between the two columns; whole: cards there completely
    void cards(int left, int right, bool whole = true) {
        for (int i = 0; i < N && whole; i++) {
            const int x = i * GAP - view;
            if (x < left && x + CW > left) left = std::max(x, 0);
            if (x < right && x + CW > right) right = std::min(x + CW, W);
        }
        RECT edge = {left, 0, right, H};
        DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = 60; back->Blt(&edge, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        for (int row = 0; row < 4; row++) for (int i = 0; i < N; i++) {
            const int x = i * GAP - view, y = TOP + row * ROW;
            RECT r = {std::max(x, left), y, std::min(x + CW, right), y + 70};
            if (r.left >= r.right) continue;
            const LPDIRECTDRAWSURFACE to = card ? card : back;
            const int tx = card ? 0 : x, ty = card ? 0 : y;
            RECT screen = {0, 0, W, H}, all = {0, 0, CW, 70}, part = {r.left - x, 0, r.right - x, 70};
            fx.dwFillColor = 90; to->Blt(card ? &all : &r, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
            HDC dc; to->GetDC(&dc); HGDIOBJ of = SelectObject(dc, fonts[0]); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, INDEX(255));
            HRGN clip = CreateRectRgnIndirect(card ? &all : asGame ? &screen : &edge); SelectClipRgn(dc, clip);
            for (int line = 0; line < 2; line++) { const char* n = names[name[(row * N + i) * 2 + line]]; TextOutA(dc, tx + 2, ty + 38 + line * 11, n, (int)strlen(n)); }
            SelectClipRgn(dc, nullptr); DeleteObject(clip); SelectObject(dc, of); to->ReleaseDC(dc);
            if (card) back->Blt(&r, card, &part, DDBLT_WAIT, nullptr);
        }
    }
    // the picture that is there is moved, and only the new part at the edge is drawn
    void scroll(int by, bool whole = true) {
        view += by;
        RECT from = {std::max(by, 0), 0, W + std::min(by, 0), H}, to = {from.left - by, 0, from.right - by, H};
        back->Blt(&to, back, &from, DDBLT_WAIT, nullptr);
        if (by > 0) cards(W - by - asGame, W, whole); else cards(0, -by + asGame, whole);
    }
};
static int treeTest(ShownFn shown) {
    Tree tree; int& view = tree.view;
    const int N = Tree::N, GAP = Tree::GAP, CW = Tree::CW;
    tree.cards(0, W);
    static RECT rs[8192];
    int bad = 0, seen = 0, missing = 0;
    for (int step = 0; step < 700; step++) {
        int by = rnd(3) ? (1 + rnd(3)) * GAP + rnd(7) - 3 : 1 + rnd(200);    // mostly near the distance of two cards
        if (rnd(2)) by = -by;
        if (view + by < 0 || view + by > N * GAP - W) by = -by;
        if (view + by < 0 || view + by > N * GAP - W) continue;
        tree.scroll(by);
        RECT screen = {0, 0, W, H};
        prim->Blt(&screen, back, &screen, DDBLT_WAIT, nullptr);
        const int n = shown(rs, 8192);
        for (int row = 0; row < 4; row++) for (int i = 0; i < N; i++) for (int line = 0; line < 2; line++) {
            const int x = i * GAP - view, y = Tree::TOP + row * Tree::ROW + 38 + line * 11 + 6;
            if (x < 8 || x + CW > W - 8) continue;
            int here = 0;
            for (int k = 0; k < n; k++) here += rs[k].left < x + CW && rs[k].right > x && rs[k].top <= y && rs[k].bottom > y;
            seen++; bad += here > 1; missing += !here;
        }
    }
    printf("%s scrolling the technology tree: of %d names %d with pieces of another one, %d missing\n", bad || missing ? "FAIL" : "ok", seen, bad, missing);
    fflush(stdout);
    return bad || missing;
}

// The same tree, scrolled in steps of half a card and drawn again as a whole: the window must
// show the same both times. The two parts of a name that was cut at the edge were a pixel
// apart up to 2.1.5, as the window is 2.5 times as large as the picture. And with cards that
// are copied, the last pixels of a name were in the game's own font.
static int treeCutTest(HWND hwnd, bool whole, LPDIRECTDRAWSURFACE card = nullptr, bool asGame = false) {
    Tree tree; tree.card = card; tree.asGame = asGame;
    int mark = 100, w = 0, h = 0, bad = 0, seen = 0;
    auto show = [&] {                             // waits until the bar at the top has its new colour
        mark ^= 1;
        DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = mark; RECT bar = {0, 0, W, 12}; back->Blt(&bar, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        RECT screen = {0, 0, W, H}; prim->Blt(&screen, back, &screen, DDBLT_WAIT, nullptr);
        const DWORD want = (DWORD)(BYTE)(mark * 37) << 16 | (DWORD)(BYTE)(mark * 91) << 8 | (BYTE)(mark * 53);
        std::vector<DWORD> now, last;
        for (int n = 0; n < 500; n++, Sleep(4)) {
            last.swap(now); now = windowPicture(hwnd, w, h);
            if (now == last && (now[(size_t)w * 4 + w / 2] & 0xFFFFFF) == want) return now;
        }
        printf("the window did not show the picture within 2 s\n"); bad++;
        return now;
    };
    tree.view = 1500; tree.cards(0, W); show();
    for (int step = 0; step < 80; step++) {
        tree.scroll((step % 40 < 20 ? -33 : 33) + (rnd(4) ? 0 : rnd(5) - 2), whole);
        if (step % 4 != 3) { RECT screen = {0, 0, W, H}; prim->Blt(&screen, back, &screen, DDBLT_WAIT, nullptr); continue; }
        const auto scrolled = show(); tree.cards(0, W); const auto fresh = show();
        int n = 0; for (size_t q = (size_t)w * 40; q < fresh.size(); q++) n += ((scrolled[q] ^ fresh[q]) & 0xFFFFFF) != 0;
        seen++; bad += n > 0;
    }
    printf("%s names cut at the edge (%s): %d of %d pictures differ from a fresh one\n", bad ? "FAIL" : "ok", whole ? "cards drawn whole" : card ? "parts of cards copied" : asGame ? "a column more, whole names" : "cards drawn in parts", bad, seen);
    fflush(stdout);
    return bad;
}

// Diagnostics at 3840x2160 while the view scrolls: the pictures of the last seconds are kept in
// memory. A third of each picture is noise, which can't be made smaller. Without a limit the
// recording took more than 1 GB, and the game has 2 to 4 GB in all.
static int recordingTest(LPDIRECTDRAW dd, LPDIRECTDRAWPALETTE pal, LONG(WINAPI* capture)(BOOL)) {
    const int BW = 3840, BH = 2160;
    prim->Release(); back->Release();
    dd->SetDisplayMode(BW, BH, 8);
    DDSURFACEDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DDSD_CAPS; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    dd->CreateSurface(&d, &prim, nullptr); prim->SetPalette(pal);
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT; d.dwWidth = BW; d.dwHeight = BH; d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    dd->CreateSurface(&d, &back, nullptr);
    std::vector<BYTE> map((size_t)BW * (BH / 3 + 64));
    for (BYTE& b : map) b = (BYTE)rnd(256);
    auto memory = [] { PROCESS_MEMORY_COUNTERS_EX pm = {}; pm.cb = sizeof(pm); K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof(pm)); return (int)(pm.PrivateUsage >> 20); };
    const int before = memory();
    int most = 0;
    const DWORD t0 = GetTickCount();
    bool pressed = false;
    LONG saved = 0;
    // 8 s, then the capture: 5 s before and after the key, and the time to write it
    for (int n = 0; GetTickCount() - t0 < 75000 && !saved; n++) {
        { Pix p(back); const int from = rnd(64); for (int y = 0; y < BH / 3; y++) memcpy(&p.at(0, y), &map[(size_t)(y + from) * BW], BW); }
        prim->Blt(nullptr, back, nullptr, DDBLT_WAIT, nullptr);
        most = std::max(most, memory() - before);
        if (!pressed && GetTickCount() - t0 > 8000) { pressed = true; if (capture) capture(TRUE); }
        if (!capture && GetTickCount() - t0 > 13000) break;      // versions without this test's way to press the key
        if (capture) saved = capture(FALSE);
        Sleep(10);
    }
    const bool bad = most > 400 || (capture && !saved);
    printf("%s recording at %dx%d: %d MB, %ld captures saved\n", bad ? "FAIL" : "ok", BW, BH, most, saved);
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
    LPDIRECTDRAWSURFACE saved; d.dwWidth = d.dwHeight = 24; dd->CreateSurface(&d, &saved, nullptr);
    PALETTEENTRY pe[256];
    for (int i = 0; i < 256; i++) pe[i] = {(BYTE)(i * 37), (BYTE)(i * 91), (BYTE)(i * 53), 0};
    pe[0] = {0, 0, 0, 0}; pe[255] = {255, 255, 255, 0};
    LPDIRECTDRAWPALETTE pal; dd->CreatePalette(DDPCAPS_8BIT, pe, &pal, nullptr); prim->SetPalette(pal);
    fonts[0] = CreateFontA(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
    fonts[1] = CreateFontA(-12, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
    fonts[2] = CreateFontA(-19, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
    ddraw = dd;
    if (argc > 1 && !strcmp(argv[1], "messages")) TerminateProcess(GetCurrentProcess(), messageTest((void (WINAPI*)(LONG*, LONG*))GetProcAddress(dll, "SwgbmTextWork")));
    if (argc > 1 && !strcmp(argv[1], "leftovers")) TerminateProcess(GetCurrentProcess(), leftoverTest(shown));
    if (argc > 1 && !strcmp(argv[1], "tree")) {
        LPDIRECTDRAWSURFACE card; d.dwWidth = Tree::CW; d.dwHeight = 70; dd->CreateSurface(&d, &card, nullptr);
        TerminateProcess(GetCurrentProcess(), treeTest(shown) + treeCutTest(hwnd, true) + treeCutTest(hwnd, false) + treeCutTest(hwnd, false, card) + treeCutTest(hwnd, false, nullptr, true));
    }
    if (argc > 1 && !strcmp(argv[1], "recording")) TerminateProcess(GetCurrentProcess(), recordingTest(dd, pal, (LONG(WINAPI*)(BOOL))GetProcAddress(dll, "SwgbmCapture")));
    if (argc > 1 && !strcmp(argv[1], "cut")) TerminateProcess(GetCurrentProcess(), cutTest(hwnd));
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
    long long ghostPx = 0, ghostSteps = 0, badTexts = 0, textPx = 0, lowPx = 0, dirtPx = 0, leftPx = 0; int firstBad = -1; const char* op = ""; char firstOp[64] = "";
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
        // the cursor: what is under it is saved in a surface of its own, it is drawn
        // into the buffer for the copy, then the saved part is put back
        int cx = rnd(W - 24), cy = rnd(H - 24); std::vector<BYTE> tunder(24 * 24);
        RECT cur = {cx, cy, cx + 24, cy + 24}, all24 = {0, 0, 24, 24};
        saved->Blt(&all24, back, &cur, 0, nullptr);
        { Pix b(back); for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { tunder[y * 24 + x] = truth[(cy + y) * W + cx + x]; if (x <= y) b.at(cx + x, cy + y) = truth[(cy + y) * W + cx + x] = 10; } }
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
                        bool excused = false; POINT q = {x, y}; RECT near_ = {cx - 3, cy - 3, cx + 27, cy + 27}, o;
                        auto look = [&](RECT b) { if (PtInRect(&b, q) && IntersectRect(&o, &b, &near_)) excused = true; };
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
        back->Blt(&cur, saved, &all24, 0, nullptr);
        for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) truth[(cy + y) * W + cx + x] = tunder[y * 24 + x];
        if (apart) {   // the cursor is gone: no bit of a game letter may stay
            prim->Blt(&all, back, &all, 0, nullptr);
            Pix p(prim), b(back);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) leftPx += b.at(x, y) != truth[y * W + x] && p.at(x, y) == b.at(x, y);
        }
        MSG m; while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
    // apart (as on the game's screens): next to nothing may be left; overlapping
    // texts can hide what is under them
    const bool dirty = dirtPx * 1000 > textPx * (apart ? 1 : 20) || leftPx * 1000 > textPx;
    printf("%s seed %s: %d steps, ghost pixels %lld in %lld steps, stray texts %lld, low-res left %.2f%% (%.1f%% with those under the cursor, %lld px after it left)%s%s\n",
           ghostPx * 1000 > steps * 10 || badTexts || dirty ? "FAIL" : "ok", argc > 2 ? argv[2] : "1", steps, ghostPx, ghostSteps, badTexts, textPx ? dirtPx * 100.0 / textPx : 0.0, textPx ? lowPx * 100.0 / textPx : 0.0, leftPx,
           firstBad >= 0 ? ", first at " : "", firstBad >= 0 ? firstOp : "");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), ghostPx * 1000 > steps * 10 || badTexts || dirty ? 1 : 0);
}
