// Interface text in its own layer (see textoverlay.h).
//
// The one rule: a text is shown redrawn only where the game's buffer still
// holds exactly what that text's draw call left there. Everything else stays
// the way the game drew it. `expect` is that content for the text's whole box
// (letters and surroundings); later texts drawn over it update it, so at a
// screen copy each text is checked with a plain compare.
#include "textoverlay.h"
#include "ddraw_impl.h"
#include "zoom.h"
#include <algorithm>
#include <memory>
#include <stddef.h>
#include <math.h>

namespace swgbm {
namespace {

// What the presenter needs to draw a text. Immutable once made, except for the
// image cache, which only the presenter thread touches.
struct Look {
    TextOverlay::Draw d;
    int x = 0, y = 0, w = 0, h = 0;        // box in the surface (line coordinates refer to it)
    float sKx = 0, sKy = 0;                // image cache: the text at this scale
    int sw = 0, sh = 0, sPad = 0;
    std::vector<uint8_t> sprite;           // coverage, sw*sh
};

struct Item {
    const DDSurface* surf = nullptr;
    int x = 0, y = 0, w = 0, h = 0;
    uint64_t sig = 0;                      // text, font, colour, place
    std::shared_ptr<Look> look;
    std::vector<uint8_t> letter;           // 1 = letter pixel, still on top (0: none, or a later text is over it)
    std::vector<uint8_t> expect, bg;       // buffer content after the draw; picture under the letters
    int letters = 0;
    // result of the last screen copy
    bool shown = false;
    int offX = 0, offY = 0;                // surface -> frame
    std::shared_ptr<std::vector<uint8_t>> gone;   // w*h, 1 = no longer the text's (null: all intact)
    uint64_t goneHash = 0;
    bool partly = false;                   // not shown, but letters of it are still on screen
    DWORD seen = 0;                        // GetTickCount when last shown
};

struct Visible {                           // published with the frame
    std::shared_ptr<Look> look;
    std::shared_ptr<std::vector<uint8_t>> gone, letter;   // letter: only without HD text
    int fx, fy;                            // frame position of the box
};

bool g_hd = false;
std::vector<Item> g_items;                 // in drawing order (all under State().lock)
std::vector<Visible> g_visible;            // texts of the current screen picture
unsigned g_serial = 1;                     // changes with g_visible
uint64_t g_visibleHash = 0;
// presenter's copy, taken together with the frame (Latch)
std::vector<Visible> g_latched;
unsigned g_latchedSerial = 0, g_builtSerial = 0;

struct RowRef { int item, next; };
std::vector<int> g_rowHead;                // display row -> first RowRef (-1 none)
std::vector<RowRef> g_rowRefs;
std::vector<uint8_t> g_rowBuf;

struct Guard {
    Guard() { EnterCriticalSection(&State().lock); }
    ~Guard() { LeaveCriticalSection(&State().lock); }
};

bool IsZoomScreen(const DDSurface* s) {
    return s && !s->IsPrimary() && Zoom::Splits(s->w_, s->h_);
}

double Now() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / f.QuadPart;
}

inline uint64_t Mix(uint64_t h, uint64_t v) { return (h ^ v) * 0x9E3779B97F4A7C15ull ^ (h >> 29); }

uint64_t Signature(const Item& it, const TextOverlay::Draw& d) {
    uint64_t h = Mix(Mix(Mix(1, (uint64_t)(uint32_t)it.x << 32 | (uint32_t)it.y), (uint64_t)(uint32_t)it.w << 32 | (uint32_t)it.h), d.ink);
    h = Mix(Mix(Mix(h, d.align), (uint32_t)d.charExtra), d.blend);
    const uint8_t* f = (const uint8_t*)&d.font;
    for (size_t i = 0; i < offsetof(LOGFONTW, lfFaceName) && i + 4 <= sizeof(LOGFONTW); i += 4) { uint32_t v; memcpy(&v, f + i, 4); h = Mix(h, v); }
    for (const wchar_t* c = d.font.lfFaceName; c < d.font.lfFaceName + LF_FACESIZE && *c; c++) h = Mix(h, *c);
    for (const auto& l : d.lines) {
        h = Mix(Mix(h, (uint64_t)(uint32_t)l.x << 32 | (uint32_t)l.y), l.opts);
        for (wchar_t c : l.text) h = Mix(h, c);
    }
    return h;
}

// Is pixel (x,y) of the text's box still the text's? It and its neighbourhood
// must hold what the draw left there: a single pixel can match by chance (the
// black of a shadow and of unexplored map). A neighbourhood of that one colour
// proves nothing; then the text as a whole decides (mostly = Mostly()).
// cur = buffer, row pitch cp.
bool Intact(const Item& it, const uint8_t* cur, int cp, int x, int y, bool mostly) {
    const uint8_t v = it.expect[(size_t)y * it.w + x];
    if (cur[(size_t)y * cp + x] != v) return false;
    int bad = 0, dark = 0, proof = 0;
    for (int yy = std::max(0, y - 2); yy <= std::min(it.h - 1, y + 2); yy++)
        for (int xx = std::max(0, x - 2); xx <= std::min(it.w - 1, x + 2); xx++) {
            const uint8_t e = it.expect[(size_t)yy * it.w + xx];
            const uint8_t c = cur[(size_t)yy * cp + xx];
            if (c == e) proof += e != v;
            else if (c == 0) dark++;      // the game darkens boxes and fog by blacking out every other pixel
            else bad++;
        }
    return bad == 0 && dark <= 13 && (proof >= 3 || mostly);
}
bool Mostly(const Item& it, const uint8_t* cur, int cp) {
    int same = 0;
    for (int y = 0; y < it.h; y++) for (int x = 0; x < it.w; x++) same += cur[(size_t)y * cp + x] == it.expect[(size_t)y * it.w + x];
    return same * 50 >= it.w * it.h * 49;
}

// Cuts the text's box down to a part of it (box coordinates).
void Crop(Item& it, int x0, int y0, int x1, int y1) {
    if (x0 <= 0 && y0 <= 0 && x1 >= it.w && y1 >= it.h) return;
    const int w = x1 - x0, h = y1 - y0;
    for (auto* v : {&it.letter, &it.expect, &it.bg}) {
        if (v->empty()) continue;
        for (int y = 0; y < h; y++) memmove(&(*v)[(size_t)y * w], &(*v)[(size_t)(y0 + y) * it.w + x0], w);
        v->resize((size_t)w * h);
    }
    it.x += x0; it.y += y0; it.w = w; it.h = h;
}
RECT Letters(const Item& it) {
    RECT r = {it.w, it.h, 0, 0};
    for (int y = 0; y < it.h; y++) for (int x = 0; x < it.w; x++)
        if (it.letter[(size_t)y * it.w + x]) { r.left = std::min<LONG>(r.left, x); r.right = std::max<LONG>(r.right, x + 1); r.top = std::min<LONG>(r.top, y); r.bottom = y + 1; }
    return r;
}

bool SameBox(const Item& it, const uint8_t* cur, int cp) {
    for (int y = 0; y < it.h; y++) if (memcmp(cur + (size_t)y * cp, &it.expect[(size_t)y * it.w], it.w)) return false;
    return true;
}

// A text away from the edges of the battlefield (a dialog, "Game Paused") belongs to
// the zoomed picture: it follows the zoom in place and size.
bool Centred(int fx, int fy, int w, int h) {
    const int bw = Zoom::InternalW(), bh = Zoom::InternalH() - Zoom::PanelH();
    // interface texts sit at an edge of the battlefield; anything else (every
    // line of a dialog, also its outer ones) is part of the picture
    const int edge = 48;
    return fy < bh && fx >= edge && fy >= edge && fx + w <= bw - edge && fy + h <= bh - edge;
}

// Where a battlefield text goes on the shown (zoomed) battlefield: same
// distance from the nearest edge (left/right/top/bottom) or from the centre.
// Panel texts stay where they are relative to the panel.
void Place(int w, int h, int fx, int fy, int& dx, int& dy) {
    const int bw = Zoom::InternalW(), bh = Zoom::InternalH() - Zoom::PanelH();
    const int dw = Zoom::DisplayW(), dbh = Zoom::DisplayH() - Zoom::PanelH();
    if (fy >= bh) { dx = fx; dy = fy - bh + dbh; return; }
    float cx = fx + w * 0.5f, cy = fy + h * 0.5f;
    dx = cx < bw * 0.35f ? fx : cx > bw * 0.65f ? fx + (dw - bw) : fx + (dw - bw) / 2;
    dy = cy < bh * 0.35f ? fy : cy > bh * 0.65f ? fy + (dbh - bh) : fy + (dbh - bh) / 2;
}

// ---------------------------------------------------------------- HD drawing
struct Canvas {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* bits = nullptr;
    int w = 0, h = 0;
    bool Ensure(int nw, int nh) {
        if (bits && nw <= w && nh <= h) return true;
        if (!dc) dc = CreateCompatibleDC(nullptr);
        if (bmp) { DeleteObject(bmp); bmp = nullptr; bits = nullptr; }
        w = std::max(nw, w); h = std::max(nh, h);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!bmp) return false;
        SelectObject(dc, bmp);
        return true;
    }
} g_canvas;

HFONT MakeFont(const LOGFONTW& base, float ky, float kx, int widthOverride) {
    LOGFONTW lf = base;
    lf.lfHeight = (LONG)lroundf(base.lfHeight * ky);
    if (!lf.lfHeight) lf.lfHeight = base.lfHeight < 0 ? -1 : 1;
    lf.lfWidth = widthOverride ? widthOverride : (LONG)lroundf(base.lfWidth * kx);
    lf.lfQuality = ANTIALIASED_QUALITY;
    return CreateFontIndirectW(&lf);
}

// The text of one item, redrawn at kx x ky into it.sprite (coverage). Each line
// starts where GDI started it and uses the scaled font's own spacing, so it
// reads like text drawn at that size; a line that would come out wider than the
// original scaled up is narrowed to fit (layout and centring stay the same).
void RenderSprite(Look& it, float kx, float ky) {
    it.sKx = kx; it.sKy = ky;
    it.sPad = (int)ceilf(3 * ky);
    it.sw = (int)ceilf(it.w * kx) + 2 * it.sPad;
    it.sh = (int)ceilf(it.h * ky) + 2 * it.sPad;
    it.sprite.assign((size_t)it.sw * it.sh, 0);
    if (!g_canvas.Ensure(it.sw, it.sh)) return;
    HDC dc = g_canvas.dc;
    for (int y = 0; y < it.sh; y++) memset(g_canvas.bits + (size_t)y * g_canvas.w, 0, (size_t)it.sw * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    const UINT align = it.d.align & ~TA_UPDATECP;
    SetTextAlign(dc, align);
    SetTextCharacterExtra(dc, (int)lroundf(it.d.charExtra * kx));
    // 1x metrics of the original font (baseline of top-aligned lines)
    HFONT f1 = CreateFontIndirectW(&it.d.font);
    HGDIOBJ old = SelectObject(dc, f1);
    TEXTMETRICW tm1 = {};
    GetTextMetricsW(dc, &tm1);
    HFONT fh = MakeFont(it.d.font, ky, kx, 0);
    SelectObject(dc, fh);
    TEXTMETRICW tmh = {};
    GetTextMetricsW(dc, &tmh);
    for (const auto& l : it.d.lines) {
        if (l.text.empty()) continue;
        int w1 = 0;
        for (int a : l.adv) w1 += a;
        const bool glyphs = (l.opts & ETO_GLYPH_INDEX) != 0;
        SIZE nat = {};
        if (glyphs) GetTextExtentPointI(dc, (LPWORD)l.text.data(), (int)l.text.size(), &nat);
        else GetTextExtentPoint32W(dc, l.text.data(), (int)l.text.size(), &nat);
        HFONT narrow = nullptr;
        const float target = w1 * kx;
        if (w1 > 0 && nat.cx > target + std::max(1.0f, kx)) {
            int avg = std::max(1, (int)lroundf(tmh.tmAveCharWidth * target / nat.cx));
            narrow = MakeFont(it.d.font, ky, kx, avg);
            SelectObject(dc, narrow);
        }
        int X = (int)lroundf((l.x - it.x) * kx) + it.sPad;
        int Y;
        if (align & (TA_BASELINE | TA_BOTTOM)) Y = (int)lroundf((l.y - it.y) * ky) + it.sPad;
        else Y = (int)lroundf((l.y - it.y + tm1.tmAscent) * ky) - tmh.tmAscent + it.sPad;
        RECT clip, *pc = nullptr;
        UINT opts = l.opts & (ETO_GLYPH_INDEX | ETO_RTLREADING);
        if (l.opts & ETO_CLIPPED) {
            clip = {(LONG)lroundf((l.clip.left - it.x) * kx) + it.sPad, (LONG)lroundf((l.clip.top - it.y) * ky) + it.sPad,
                    (LONG)lroundf((l.clip.right - it.x) * kx) + it.sPad, (LONG)lroundf((l.clip.bottom - it.y) * ky) + it.sPad};
            pc = &clip;
            opts |= ETO_CLIPPED;
        }
        ExtTextOutW(dc, X, Y, opts, pc, l.text.data(), (UINT)l.text.size(), nullptr);
        if (narrow) { SelectObject(dc, fh); DeleteObject(narrow); }
    }
    GdiFlush();
    SelectObject(dc, old);
    DeleteObject(fh);
    DeleteObject(f1);
    for (int y = 0; y < it.sh; y++) {
        const uint32_t* r = g_canvas.bits + (size_t)y * g_canvas.w;
        uint8_t* o = it.sprite.data() + (size_t)y * it.sw;
        for (int x = 0; x < it.sw; x++) o[x] = (uint8_t)((r[x] >> 8) & 0xFF);
    }
}

inline void Blend(uint32_t& d, uint32_t rgb, int a) {   // premultiplied "over"
    if (a <= 0) return;
    if (a >= 255) { d = 0xFF000000u | rgb; return; }
    uint32_t r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    uint32_t dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255, da = d >> 24;
    dr = (r * a + dr * (255 - a)) / 255; dg = (g * a + dg * (255 - a)) / 255; db = (b * a + db * (255 - a)) / 255;
    da = a + da * (255 - a) / 255;
    d = da << 24 | dr << 16 | dg << 8 | db;
}

// The same colour again over itself (a text whose parts came one by one while
// it was scrolled in): the stronger of both, not both added up, which made
// the smoothed edges bolder.
inline void BlendText(uint32_t& d, uint32_t rgb, int a) {
    const uint32_t da = d >> 24;
    if (da) {
        const uint32_t r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
        if (d == (da << 24 | (r * da / 255) << 16 | (g * da / 255) << 8 | (b * da / 255))) {
            if ((uint32_t)a <= da) return;
            d = 0;
        }
    }
    Blend(d, rgb, a);
}

// zoom level indicator (top right), drawn with GDI once per value and size
struct Label {
    int value = -1, size = 0, w = 0, h = 0;
    std::vector<uint8_t> a;
    void Make(int pct, int px) {
        if (pct == value && px == size) return;
        value = pct; size = px;
        int bw = px * 12, bh = px * 2;
        if (!g_canvas.Ensure(bw, bh)) return;
        HDC dc = g_canvas.dc;
        for (int y = 0; y < bh; y++) memset(g_canvas.bits + (size_t)y * g_canvas.w, 0, (size_t)bw * 4);
        HFONT f = CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Arial");
        HGDIOBJ of = SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        SetTextAlign(dc, TA_TOP | TA_LEFT);
        SetTextCharacterExtra(dc, 0);
        wchar_t t[32];
        swprintf(t, 32, L"Zoom %d%%", pct);
        SIZE sz;
        GetTextExtentPoint32W(dc, t, (int)wcslen(t), &sz);
        TextOutW(dc, 2, 2, t, (int)wcslen(t));
        GdiFlush();
        w = std::min(bw, (int)sz.cx + 6); h = std::min(bh, (int)sz.cy + 6);
        a.assign((size_t)w * h, 0);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) a[(size_t)y * w + x] = (uint8_t)((g_canvas.bits[(size_t)y * g_canvas.w + x] >> 8) & 0xFF);
        SelectObject(dc, of); DeleteObject(f);
    }
} g_label;

} // namespace

void TextOverlay::Configure(bool hd) { g_hd = hd; }

bool TextOverlay::Wanted(const DDSurface* s) {
    // any surface: scores, chat and messages are drawn into small ones of
    // their own and copied into the back buffer
    return s && !s->IsPrimary() && (g_hd || Zoom::On());
}

// A text arrives in a surface (box it.x..., before/after = the box around the
// draw or copy). mask: the pixels it wrote, 2 where known holds
// the picture under them, which the text brought along (a copy); else that is
// what was there before.
static void Insert(Item&& it, const uint8_t* before, const uint8_t* after, const uint8_t* mask, const uint8_t* known, TextOverlay::Draw&& d) {
    const DDSurface* s = it.surf;
    const int x = it.x, y = it.y, w = it.w, h = it.h;
    const size_t n = (size_t)w * h;
    // The game draws or copies most texts again every frame. With the same
    // result over the same picture (or over itself) the record stays; it only
    // moves to the end, as the list is in drawing order.
    it.sig = Signature(it, d);
    for (size_t k = g_items.size(); k-- > 0;) {
        const Item& o = g_items[k];
        if (o.surf != s || o.sig != it.sig) continue;
        bool same = true;
        for (int yy = 0; yy < o.h && same; yy++) {
            const size_t in = (size_t)(o.y - y + yy) * w + (o.x - x), at = (size_t)yy * o.w;
            same = !memcmp(after + in, &o.expect[at], o.w);
            if (same && memcmp(before + in, &o.expect[at], o.w))
                for (int xx = 0; xx < o.w && same; xx++)
                    if (o.letter[at + xx]) same = before[in + xx] == o.bg[at + xx] || before[in + xx] == o.expect[at + xx];
        }
        if (same) { std::rotate(g_items.begin() + k, g_items.begin() + k + 1, g_items.end()); return; }
        break;
    }
    it.letter.assign(n, 0);
    it.letters = 0;
    it.bg.assign(before, before + n);
    static std::vector<uint8_t> inherited;
    inherited.assign(n, 0);
    if (known) for (size_t i = 0; i < n; i++) if (mask[i] == 2) { it.bg[i] = known[i]; inherited[i] = 1; }
    // Letters drawn over an earlier text that is still there: what is under
    // them is what was under that text. Then the earlier text's expected
    // content follows the new pixels, and the letters it lost are the new
    // text's now.
    for (int k = (int)g_items.size() - 1; k >= 0; k--) {
        Item& o = g_items[k];
        if (o.surf != s) continue;
        const int x0 = std::max(x, o.x), x1 = std::min(x + w, o.x + o.w), y0 = std::max(y, o.y), y1 = std::min(y + h, o.y + o.h);
        if (x1 <= x0 || y1 <= y0) continue;
        // the earlier text's box as it was before this draw
        static std::vector<uint8_t> was;
        was.resize((size_t)o.w * o.h);
        for (int yy = 0; yy < o.h; yy++) memcpy(&was[(size_t)yy * o.w], s->bits_ + (size_t)(o.y + yy) * s->pitch_ + o.x, o.w);
        for (int yy = y0; yy < y1; yy++) memcpy(&was[(size_t)(yy - o.y) * o.w + (x0 - o.x)], before + (size_t)(yy - y) * w + (x0 - x), x1 - x0);
        const bool all = SameBox(o, was.data(), o.w), mostly = all || Mostly(o, was.data(), o.w);
        static std::vector<uint8_t> mine;
        mine.assign((size_t)o.w * o.h, 0);
        for (int yy = y0; yy < y1; yy++)
            for (int xx = x0; xx < x1; xx++) {
                const size_t i = (size_t)(yy - y) * w + (xx - x), j = (size_t)(yy - o.y) * o.w + (xx - o.x);
                if (!mask[i]) continue;                           // not touched by the new text
                if (!(all || Intact(o, was.data(), o.w, xx - o.x, yy - o.y, mostly))) continue;
                if (o.letter[j] && !inherited[i]) { it.bg[i] = o.bg[j]; inherited[i] = 1; }
                mine[j] = 1;
            }
        for (int yy = y0; yy < y1; yy++)
            for (int xx = x0; xx < x1; xx++) {
                const size_t i = (size_t)(yy - y) * w + (xx - x), j = (size_t)(yy - o.y) * o.w + (xx - o.x);
                if (!mine[j]) continue;
                const bool newLetter = before[i] != after[i] || inherited[i];
                if (o.letter[j] && newLetter) { o.letter[j] = 0; o.letters--; }
                o.expect[j] = after[i];
            }
    }
    // letters: pixels of the ink the call wrote, or that an earlier text had
    // in the same colour; the rest of that colour is the picture's own
    for (size_t i = 0; i < n; i++)
        if (mask[i] && (before[i] != after[i] || inherited[i])) { it.letter[i] = 1; it.letters++; }
    if (!it.letters) return;
    it.expect.assign(after, after + n);
    it.seen = GetTickCount();
    // the same text again (most are drawn every frame): keep its image
    for (size_t k = g_items.size(); k-- > 0;)
        if (g_items[k].surf == s && g_items[k].sig == it.sig) { it.look = g_items[k].look; break; }
    // only the letters and a little around them matter
    const RECT r = Letters(it);
    Crop(it, std::max<int>(0, r.left - 3), std::max<int>(0, r.top - 3), std::min<int>(w, r.right + 3), std::min<int>(h, r.bottom + 3));
    if (it.look && (it.look->x != it.x || it.look->y != it.y || it.look->w != it.w || it.look->h != it.h)) { d = it.look->d; it.look.reset(); }
    if (!it.look) {
        it.look = std::make_shared<Look>();
        Look& l = *it.look;
        l.d = std::move(d); l.x = it.x; l.y = it.y; l.w = it.w; l.h = it.h;
    }
    // texts with nothing left on top are over
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [&](const Item& o) { return o.surf == s && (o.letters <= 0 || o.sig == it.sig); }), g_items.end());
    if (g_items.size() >= 256) g_items.erase(g_items.begin());
    g_items.push_back(std::move(it));
}

// A captured text draw: ink = the colour GDI wrote.
void TextOverlay::Record(DDSurface* s, int x, int y, int w, int h, const uint8_t* before, const uint8_t* after, Draw&& d) {
    if (w <= 0 || h <= 0) return;
    Guard g;
    static std::vector<uint8_t> mask;
    mask.resize((size_t)w * h);
    for (size_t i = 0; i < mask.size(); i++) mask[i] = after[i] == (uint8_t)d.ink;
    Item it;
    it.surf = s; it.x = x; it.y = y; it.w = w; it.h = h;
    Insert(std::move(it), before, after, mask.data(), nullptr, std::move(d));
}

// ---------------------------------------------------------------- surface to surface
namespace {
struct Moving { Item it; std::shared_ptr<Look> look; uint32_t blend; int ink; std::vector<uint8_t> mask, before; int srcX = 0, srcY = 0; };
std::vector<Moving> g_moving;
}

bool TextOverlay::TransferBegin(const DDSurface* src, DDSurface* dst, const RECT& d, const RECT& s, bool keyed, int keyLo, int keyHi) {
    g_moving.clear();
    if (g_items.empty() || src == dst || !Wanted(dst)) return false;
    const int dx = d.left - s.left, dy = d.top - s.top;
    bool own = false;
    for (const Item& o : g_items) own = own || o.surf == src;
    for (const Item& o : g_items) {
        if (o.x >= s.right || o.y >= s.bottom || o.x + o.w <= s.left || o.y + o.h <= s.top) continue;
        const bool fade = !own;
        // a picture blended from a surface with texts (a text fading in: the
        // campaign briefing) has that surface's picture around the letters
        if (fade ? keyed || o.surf == dst || o.surf->w_ != src->w_ || o.surf->h_ != src->h_ : o.surf != src) continue;
        if (!SameBox(o, o.surf->bits_ + (size_t)o.y * o.surf->pitch_ + o.x, o.surf->pitch_)) continue;
        Moving m = {o, o.look, o.look->d.blend, o.look->d.ink, {}, {}};
        m.it.look.reset();
        const uint8_t* cur = src->bits_ + (size_t)o.y * src->pitch_ + o.x;
        if (fade) {
            int around = 0, same = 0, hist[256] = {}, most = 0;
            for (int y = 0; y < o.h; y++)
                for (int x = 0; x < o.w; x++) {
                    const size_t i = (size_t)y * o.w + x;
                    const uint8_t v = cur[(size_t)y * src->pitch_ + x];
                    if (o.letter[i]) hist[v]++; else { around++; same += v == o.expect[i]; }
                }
            if (!around || same * 50 < around * 49) continue;
            const DDPalette* pal = src->pal_ ? src->pal_ : State().primaryPal;
            uint32_t r = 0, g = 0, b = 0;
            for (int v = 0; v < 256; v++) {
                if (hist[v] > hist[most]) most = v;
                if (pal && hist[v]) { r += pal->entries_[v].peRed * hist[v]; g += pal->entries_[v].peGreen * hist[v]; b += pal->entries_[v].peBlue * hist[v]; }
            }
            m.ink = most;
            m.blend = 0xFF000000u | (r / o.letters) << 16 | (g / o.letters) << 8 | (b / o.letters);
        } else if (keyed) {   // transparent pixels are not copied
            for (size_t i = 0; i < o.expect.size(); i++)
                if (o.expect[i] >= keyLo && o.expect[i] <= keyHi && m.it.letter[i]) { m.it.letter[i] = 0; m.it.letters--; }
        }
        if (m.it.letters <= 0) continue;
        const RECT r = Letters(m.it);   // all letters are copied, or the text is not followed
        if (o.x + r.left < s.left || o.y + r.top < s.top || o.x + r.right > s.right || o.y + r.bottom > s.bottom) continue;
        Crop(m.it, std::max<int>(0, s.left - o.x), std::max<int>(0, s.top - o.y), std::min<int>(o.w, s.right - o.x), std::min<int>(o.h, s.bottom - o.y));
        Item& it = m.it;
        // lines are relative to the look's box; the text may have moved since (Shift)
        m.srcX = it.x - (o.x - o.look->x); m.srcY = it.y - (o.y - o.look->y);
        it.surf = dst; it.x += dx; it.y += dy;
        if (it.x < 0 || it.y < 0 || it.x + it.w > dst->w_ || it.y + it.h > dst->h_) continue;
        m.mask.resize(it.letter.size());
        m.before.resize(it.letter.size());
        for (size_t i = 0; i < m.mask.size(); i++) m.mask[i] = !it.letter[i] ? 0 : keyed && it.bg[i] >= keyLo && it.bg[i] <= keyHi ? 1 : 2;   // 1: over the destination's picture
        for (int y = 0; y < it.h; y++) memcpy(&m.before[(size_t)y * it.w], dst->bits_ + (size_t)(it.y + y) * dst->pitch_ + it.x, it.w);
        g_moving.push_back(std::move(m));
    }
    return !g_moving.empty();
}

void TextOverlay::TransferEnd(DDSurface* dst) {
    std::vector<uint8_t> after, known;
    for (Moving& m : g_moving) {
        Item& it = m.it;
        Draw d = m.look->d;
        const int dx = it.x - m.srcX, dy = it.y - m.srcY;
        d.blend = m.blend; d.ink = m.ink;
        for (Line& l : d.lines) { l.x += dx; l.y += dy; OffsetRect(&l.clip, dx, dy); }
        after.resize(it.letter.size());
        for (int y = 0; y < it.h; y++) memcpy(&after[(size_t)y * it.w], dst->bits_ + (size_t)(it.y + y) * dst->pitch_ + it.x, it.w);
        known.swap(it.bg);
        Item fresh;
        fresh.surf = dst; fresh.x = it.x; fresh.y = it.y; fresh.w = it.w; fresh.h = it.h;
        Insert(std::move(fresh), m.before.data(), after.data(), m.mask.data(), known.data(), std::move(d));
    }
    g_moving.clear();
}

void TextOverlay::Shift(const DDSurface* s, const RECT& d, int dx, int dy) {
    if (g_items.empty() || (!dx && !dy)) return;
    const RECT from = {d.left - dx, d.top - dy, d.right - dx, d.bottom - dy};
    for (Item& it : g_items) {
        if (it.surf != s) continue;
        const RECT part = {std::max<LONG>(0, from.left - it.x), std::max<LONG>(0, from.top - it.y),
                           std::min<LONG>(it.w, from.right - it.x), std::min<LONG>(it.h, from.bottom - it.y)};
        if (part.right <= part.left || part.bottom <= part.top) continue;
        if (!SameBox(it, s->bits_ + (size_t)it.y * s->pitch_ + it.x, s->pitch_)) continue;   // no longer (only) the text's
        if (part.left > 0 || part.top > 0 || part.right < it.w || part.bottom < it.h) {
            // cut off at the edge of the scrolled area: from now on only that part of the text
            int letters = 0;
            for (LONG y = part.top; y < part.bottom; y++) for (LONG x = part.left; x < part.right; x++) letters += it.letter[(size_t)y * it.w + x];
            if (!letters) continue;
            auto l = std::make_shared<Look>();
            l->d = it.look->d;
            l->x = it.look->x + part.left; l->y = it.look->y + part.top;
            l->w = part.right - part.left; l->h = part.bottom - part.top;
            const RECT box = {l->x, l->y, l->x + l->w, l->y + l->h};
            for (Line& line : l->d.lines) {
                RECT c = box;
                if (line.opts & ETO_CLIPPED) IntersectRect(&c, &line.clip, &box);
                line.clip = c; line.opts |= ETO_CLIPPED;
            }
            Crop(it, part.left, part.top, part.right, part.bottom);
            it.look = std::move(l); it.letters = letters;
        }
        it.x += dx; it.y += dy;   // the look (and its image) stays: it is relative to its box
        it.sig = Mix(Mix(it.sig, (uint64_t)(uint32_t)it.x << 32 | (uint32_t)it.y), (uint64_t)(uint32_t)it.w << 32 | (uint32_t)it.h);
    }
}

void TextOverlay::Forget(const DDSurface* s) {
    Guard g;
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [&](const Item& o) { return o.surf == s; }), g_items.end());
}

// ---------------------------------------------------------------- screen copy
bool TextOverlay::Prepare(const DDSurface* src, RECT& d, RECT& s, int pw, int ph) {
    if (g_items.empty() && g_visible.empty()) return false;
    const bool full = (int64_t)(d.right - d.left) * (d.bottom - d.top) * 2 >= (int64_t)pw * ph;
    const int offX = d.left - s.left, offY = d.top - s.top;
    const DWORD now = GetTickCount();
    bool any = false, changedOutside = false;
    for (Item& it : g_items) {
        if (it.surf != src) { if (full) it.shown = false; continue; }
        // zoom without HD text: only the texts at the battlefield's edges
        if (!g_hd && (!IsZoomScreen(src) || it.y + offY >= Zoom::InternalH() - Zoom::PanelH() || Centred(it.x + offX, it.y + offY, it.w, it.h))) { it.shown = false; it.seen = now; continue; }
        any = true;
        const uint8_t* cur = src->bits_ + (size_t)it.y * src->pitch_ + it.x;
        const bool was = it.shown;
        it.partly = false;
        it.offX = offX; it.offY = offY;
        if (SameBox(it, cur, src->pitch_)) { it.gone.reset(); it.goneHash = 0; it.shown = true; it.seen = now; }
        else {
            int hold = 0;
            for (int y = 0; y < it.h; y++) for (int x = 0; x < it.w; x++) { const size_t i = (size_t)y * it.w + x; hold += it.letter[i] && cur[(size_t)y * src->pitch_ + x] == it.expect[i]; }
            it.shown = false;
            if (hold * 2 >= it.letters) {   // something is drawn over it (cursor, menu): the rest stays
                auto gone = std::make_shared<std::vector<uint8_t>>((size_t)it.w * it.h, 0);
                const bool mostly = Mostly(it, cur, src->pitch_);
                uint64_t h = 1; hold = 0;
                for (int y = 0; y < it.h; y++)
                    for (int x = 0; x < it.w; x++) {
                        const size_t i = (size_t)y * it.w + x;
                        if (!Intact(it, cur, src->pitch_, x, y, mostly)) { (*gone)[i] = 1; h = Mix(h, i); } else hold += it.letter[i];
                    }
                it.shown = hold * 2 >= it.letters;
                it.partly = !it.shown && hold * 4 >= it.letters;
                it.gone = gone; it.goneHash = h;
                if (it.shown) it.seen = now;
            }
        }
        if (was != it.shown && (it.x < s.left || it.y < s.top || it.x + it.w > s.right || it.y + it.h > s.bottom)) changedOutside = true;
    }
    if (!any && !full) return false;
    // a text over a part of an earlier one that stays the game's (its shadow)
    // stays the game's too: no mix of both looks
    for (size_t a = 0; a < g_items.size(); a++) {
        const Item& o = g_items[a];
        if (o.surf != src || !o.partly) continue;
        for (size_t b = a + 1; b < g_items.size(); b++) {
            Item& t = g_items[b];
            if (t.surf != src || !t.shown) continue;
            const int iw = std::min(o.x + o.w, t.x + t.w) - std::max(o.x, t.x), ih = std::min(o.y + o.h, t.y + t.h) - std::max(o.y, t.y);
            if (iw > 0 && ih > 0 && iw * ih * 2 > t.w * t.h) t.shown = false;
        }
    }
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [&](const Item& it) { return it.surf == src && !it.shown && now - it.seen > 1500; }), g_items.end());
    if (changedOutside && src->w_ == pw && src->h_ == ph && offX == 0 && offY == 0) s = d = {0, 0, pw, ph};
    // publish
    uint64_t h = 7;
    for (const Item& it : g_items) if (it.shown) h = Mix(Mix(Mix(h, it.sig), it.goneHash), (uint64_t)(uint32_t)it.offX << 32 | (uint32_t)it.offY);
    if (h != g_visibleHash) {
        g_visibleHash = h; g_serial++;
        g_visible.clear();
        for (const Item& it : g_items) {
            if (!it.shown) continue;
            Visible v = {it.look, it.gone, nullptr, it.x + it.offX, it.y + it.offY};
            if (!g_hd) v.letter = std::make_shared<std::vector<uint8_t>>(it.letter);
            g_visible.push_back(std::move(v));
        }
    }
    g_rowHead.assign(ph, -1);
    g_rowRefs.clear();
    for (size_t k = 0; k < g_items.size(); k++) {
        const Item& it = g_items[k];
        if (it.surf != src || !it.shown) continue;
        for (int y = std::max(0, it.y + offY); y < std::min(ph, it.y + offY + it.h); y++) { g_rowRefs.push_back({(int)k, g_rowHead[y]}); g_rowHead[y] = (int)g_rowRefs.size() - 1; }
    }
    return !g_rowRefs.empty();
}

const uint8_t* TextOverlay::Patch(int dy, const uint8_t* row, int dx0, int w) {
    if (dy < 0 || dy >= (int)g_rowHead.size() || g_rowHead[dy] < 0) return row;
    if ((int)g_rowBuf.size() < w) g_rowBuf.resize(w);
    memcpy(g_rowBuf.data(), row, w);
    for (int r = g_rowHead[dy]; r >= 0; r = g_rowRefs[r].next) {
        const Item& it = g_items[g_rowRefs[r].item];
        const size_t base = (size_t)(dy - it.offY - it.y) * it.w;
        const int left = it.x + it.offX - dx0;
        const uint8_t* gone = it.gone ? it.gone->data() + base : nullptr;
        for (int x = std::max(0, -left); x < std::min(it.w, w - left); x++)
            if (it.letter[base + x] && !(gone && gone[x])) g_rowBuf[left + x] = it.bg[base + x];
    }
    return g_rowBuf.data();
}

int TextOverlay::Shown(RECT* out, int max) {
    Guard g;
    int n = 0;
    for (const Visible& v : g_visible) if (n < max) out[n++] = {v.fx, v.fy, v.fx + v.look->w, v.fy + v.look->h};
    return n;
}

// Presenter thread, inside the frame snapshot: the texts that belong to it.
void TextOverlay::Latch() {
    if (g_latchedSerial == g_serial) return;
    g_latchedSerial = g_serial;
    g_latched = g_visible;
}

bool TextOverlay::Build(std::vector<uint32_t>& px, int cw, int ch, int frameW, int frameH, const uint32_t* palette, int& y0, int& y1, bool& any) {
    if (cw <= 0 || ch <= 0 || frameW <= 0 || frameH <= 0) return false;
    const bool zoomed = Zoom::Splits(frameW, frameH);
    if (!g_hd && !zoomed) {   // the layer is not used (no memory for it either)
        bool had = !px.empty();
        std::vector<uint32_t>().swap(px);
        y0 = y1 = 0; any = false;
        return had;
    }
    const int dispW = zoomed ? Zoom::DisplayW() : frameW, dispH = zoomed ? Zoom::DisplayH() : frameH;
    const float kx = (float)cw / dispW, ky = (float)ch / dispH;
    double since = zoomed ? Now() - Zoom::LastChange() : 99;
    const float labelA = zoomed && (Zoom::Animating() || since < 1.5) ? 1.0f : since < 2.0 ? (float)(1.0 - (since - 1.5) / 0.5) : 0.0f;
    static float lastLabelA = -1, lastKx = 0, lastKy = 0, lastZoom = 0;
    const float zoomNow = zoomed ? Zoom::Current() : 1.0f;
    static int lastPct = -1;
    static uint32_t lastPal[256];
    const int pct = (int)floorf(Zoom::Current() * 100.0f + 0.5f);
    bool palChanged = memcmp(lastPal, palette, sizeof(lastPal)) != 0;
    bool changed = g_latchedSerial != g_builtSerial || labelA != lastLabelA || (labelA > 0 && pct != lastPct) || px.size() != (size_t)cw * ch ||
                   kx != lastKx || ky != lastKy || palChanged || zoomNow != lastZoom;
    if (!changed) return false;
    g_builtSerial = g_latchedSerial; lastLabelA = labelA; lastPct = pct; lastKx = kx; lastKy = ky; lastZoom = zoomNow;
    memcpy(lastPal, palette, sizeof(lastPal));
    // only the rows drawn last time are cleared and reported, with the rows
    // drawn now
    static int lastY0 = 0, lastY1 = 0;
    const bool fresh = px.size() != (size_t)cw * ch;
    if (fresh) { px.assign((size_t)cw * ch, 0); lastY0 = 0; lastY1 = ch; }
    else if (lastY1 > lastY0) memset(px.data() + (size_t)lastY0 * cw, 0, (size_t)(lastY1 - lastY0) * cw * 4);
    int ny0 = ch, ny1 = 0;
    auto rows = [&](int a, int b) { a = std::max(a, 0); b = std::min(b, ch); if (b > a) { ny0 = std::min(ny0, a); ny1 = std::max(ny1, b); } };
    any = false;
    // the zoomed battlefield's texts stay out of the panel and vice versa
    const int panelTop = zoomed ? (int)lroundf((dispH - Zoom::PanelH()) * ky) : ch;
    for (const Visible& v : g_latched) {
        Look& it = *v.look;
        const int fx = v.fx, fy = v.fy;
        float z = 1, ox, oy;                       // the text's own scale; its box on the canvas
        if (zoomed && Centred(fx, fy, it.w, it.h)) {
            float gx, gy;
            Zoom::GameToDisplay((float)fx, (float)fy, gx, gy);
            z = zoomNow;
            ox = gx * kx; oy = gy * ky;
        } else {
            int dx = fx, dy = fy;
            if (zoomed) Place(it.w, it.h, fx, fy, dx, dy);
            ox = dx * kx; oy = dy * ky;
        }
        const float tkx = kx * z, tky = ky * z;
        const bool inPanel = zoomed && fy >= Zoom::InternalH() - Zoom::PanelH();
        const int yLo = inPanel ? panelTop : 0, yHi = inPanel ? ch : panelTop;
        const uint8_t* gone = v.gone ? v.gone->data() : nullptr;
        any = true;
        if (g_hd) {
            const uint32_t ink = it.d.blend ? it.d.blend & 0xFFFFFF : palette[it.d.ink & 255] & 0xFFFFFF;
            if (it.sKx != tkx || it.sKy != tky || it.sprite.empty()) RenderSprite(it, tkx, tky);
            const int bx = (int)lroundf(ox) - it.sPad, by = (int)lroundf(oy) - it.sPad;
            rows(by, by + it.sh);
            for (int y = std::max(0, yLo - by); y < std::min(it.sh, yHi - by); y++) {
                const uint8_t* a = it.sprite.data() + (size_t)y * it.sw;
                uint32_t* d = px.data() + (size_t)(by + y) * cw + bx;
                const int gy = std::max(0, std::min(it.h - 1, (int)floorf((by + y - oy) / tky)));
                for (int x = std::max(0, -bx); x < std::min(it.sw, cw - bx); x++) {
                    if (!a[x]) continue;
                    // hidden where the game drew something over the text
                    if (gone && gone[(size_t)gy * it.w + std::max(0, std::min(it.w - 1, (int)floorf((bx + x - ox) / tkx)))]) continue;
                    BlendText(d[x], ink, a[x]);
                }
            }
        } else if (v.letter) {
            // the game's own pixels, unscaled (zoom)
            const uint32_t c = 0xFF000000u | (palette[it.d.ink & 255] & 0xFFFFFF);
            rows((int)floorf(oy), (int)ceilf(oy + it.h * tky) + 1);
            for (int y = 0; y < it.h; y++) {
                const int ty0 = std::max((int)lroundf(oy + y * tky), yLo), ty1 = std::min({(int)lroundf(oy + (y + 1) * tky), yHi, ch});
                for (int x = 0; x < it.w; x++) {
                    const size_t i = (size_t)y * it.w + x;
                    if (!(*v.letter)[i] || (gone && gone[i])) continue;
                    const int tx0 = std::max((int)lroundf(ox + x * tkx), 0), tx1 = std::min((int)lroundf(ox + (x + 1) * tkx), cw);
                    for (int ty = ty0; ty < ty1; ty++) for (int tx = tx0; tx < tx1; tx++) px[(size_t)ty * cw + tx] = c;
                }
            }
        }
    }
    if (labelA > 0) {
        g_label.Make(pct, std::max(8, (int)lroundf(22 * ky)));
        int lx = cw - g_label.w - (int)lroundf(12 * kx), ly = (int)lroundf(8 * ky);
        rows(ly - 4, ly + g_label.h + 4);
        for (int pass = 0; pass < 2; pass++)   // dark outline, then white text
            for (int y = 0; y < g_label.h; y++)
                for (int x = 0; x < g_label.w; x++) {
                    int a = g_label.a[(size_t)y * g_label.w + x];
                    if (!a) continue;
                    if (pass == 0) {
                        int r = std::max(1, (int)lroundf(ky));
                        for (int oy = -r; oy <= r; oy++) for (int ox = -r; ox <= r; ox++) {
                            int tx = lx + x + ox, ty = ly + y + oy;
                            if (tx >= 0 && tx < cw && ty >= 0 && ty < panelTop) Blend(px[(size_t)ty * cw + tx], 0x000000, (int)(a * labelA * 0.8f));
                        }
                    } else {
                        int tx = lx + x, ty = ly + y;
                        if (tx >= 0 && tx < cw && ty >= 0 && ty < panelTop) Blend(px[(size_t)ty * cw + tx], 0xFFFFFF, (int)(a * labelA));
                    }
                }
        any = true;
    }
    y0 = std::min(lastY0, ny0); y1 = std::max(lastY1, ny1);
    if (fresh) { y0 = 0; y1 = ch; }
    lastY0 = ny0; lastY1 = ny1;
    if (lastY1 <= lastY0) lastY0 = lastY1 = 0;
    return y1 > y0;
}

} // namespace swgbm

// For tools/test/fakegame.cpp: boxes (frame pixels) of the texts shown now.
extern "C" int WINAPI SwgbmTextShown(RECT* out, int max) { return swgbm::TextOverlay::Shown(out, max); }
