// Interface text in its own layer (see textoverlay.h).
//
// The one rule: a text is shown redrawn only where the game's buffer still
// holds exactly what that text's draw call left there. Everything else stays
// the way the game drew it. `expect` is that content for the text's whole box
// (letters and surroundings); later texts drawn over it update it, so at a
// screen copy each text is checked with a plain compare. Where something covers
// a text, exactly those pixels are left out; the rest of it stays redrawn.
#include "textoverlay.h"
#include "textkept.h"
#include "ddraw_impl.h"
#include "zoom.h"
#include <array>
#include <algorithm>
#include <memory>
#include <stddef.h>
#include <math.h>

namespace swgbm {
using namespace TextBox;
namespace {

// What the presenter needs to draw a text. Immutable once made, except for the
// image cache, which only the presenter thread touches.
struct Look {
    TextOverlay::Draw d;
    int x = 0, y = 0, w = 0, h = 0;        // box in the surface (line coordinates refer to it)
    float sKx = 0, sKy = 0;                // image cache: the text at this scale
    int sw = 0, sh = 0, sPad = 0;
    float inX = 0, inY = 0;                // where its first line starts in it, not rounded
    std::vector<uint8_t> sprite;           // coverage, sw*sh
    RECT ink = {};                         // the part of it with letters
};

struct Item {
    const DDSurface* surf = nullptr;
    int x = 0, y = 0, w = 0, h = 0;
    uint64_t sig = 0;                      // text, font, colour, place
    std::shared_ptr<Look> look;
    std::vector<uint8_t> letter;           // 1 = letter pixel, still on top (0: none, or a later text is over it)
    std::vector<uint8_t> lost;             // 1 = replaced by something else for good (empty: nothing)
    std::vector<uint8_t> over;             // 1 = a later text's pixel, in another colour (empty: none)
    std::vector<uint8_t> expect, bg;       // buffer content after the draw; picture under the letters
    int letters = 0;
    bool piece = false;                    // cut from a text, where only a part of it was copied
    bool moved = false;                    // carried along when the picture under it was scrolled
    // result of the last screen copy
    bool shown = false;
    bool dialog = false;                   // it is in the window over the battlefield (SetDialog)
    int offX = 0, offY = 0;                // surface -> frame
    std::shared_ptr<std::vector<uint8_t>> gone;   // w*h, 1 = no longer the text's (null: all intact)
    uint64_t goneHash = 0;
    DWORD seen = 0;                        // GetTickCount when last shown
};

struct Visible {                           // published with the frame
    std::shared_ptr<Look> look;
    std::shared_ptr<std::vector<uint8_t>> gone, letter;   // letter: only without HD text
    int fx, fy;                            // frame position of the box
    uint64_t sig, goneHash;                // as in Item
    bool dialog;
};

bool g_hd = false;
RECT g_box = {};                           // see SetBox
std::vector<Item> g_items;                 // in drawing order (all under State().lock)
std::vector<Visible> g_visible;            // texts of the current screen picture
unsigned g_serial = 1;                     // changes with g_visible
uint64_t g_visibleHash = 0;
RECT g_dialog = {}, g_latchedDialog = {};  // see SetDialog
TextOverlay::Pointer g_pointer, g_latchedPointer;
// presenter's copy, taken together with the frame (Latch)
std::vector<Visible> g_latched;
unsigned g_latchedSerial = 0, g_builtSerial = 0;
volatile LONG g_bandsDrawn = 0, g_imagesMade = 0;   // for the test

struct RowRef { int item, next; };
std::vector<int> g_rowHead;                // display row -> first RowRef (-1 none)
std::vector<RowRef> g_rowRefs;
std::vector<uint8_t> g_rowBuf;

struct Guard : Locked { Guard() : Locked(State().lock) {} };

bool IsZoomScreen(const DDSurface* s) {
    return s && !s->IsPrimary() && Zoom::Splits(s->w_, s->h_);
}

inline uint64_t Mix(uint64_t h, uint64_t v) { return (h ^ v) * 0x9E3779B97F4A7C15ull ^ (h >> 29); }

uint64_t Signature(const Item& it, const TextOverlay::Draw& d) {
    uint64_t h = Mix(Mix(Mix(1, (uint64_t)(uint32_t)it.x << 32 | (uint32_t)it.y), (uint64_t)(uint32_t)it.w << 32 | (uint32_t)it.h), d.ink);
    h = Mix(Mix(Mix(h, d.align), (uint32_t)d.charExtra), d.blend);
    if (!IsRectEmpty(&d.box)) h = Mix(Mix(h, (uint64_t)(uint32_t)d.box.left << 32 | (uint32_t)d.box.top), (uint64_t)(uint32_t)d.box.right << 32 | (uint32_t)d.box.bottom);
    const uint8_t* f = (const uint8_t*)&d.font;
    for (size_t i = 0; i < offsetof(LOGFONTW, lfFaceName) && i + 4 <= sizeof(LOGFONTW); i += 4) { uint32_t v; memcpy(&v, f + i, 4); h = Mix(h, v); }
    for (const wchar_t* c = d.font.lfFaceName; c < d.font.lfFaceName + LF_FACESIZE && *c; c++) h = Mix(h, *c);
    for (const auto& l : d.lines) {
        h = Mix(Mix(h, (uint64_t)(uint32_t)l.x << 32 | (uint32_t)l.y), l.opts);
        for (wchar_t c : l.text) h = Mix(h, c);
    }
    return h;
}

// The rest of a partly covered text is all there is of it from now on.
void Reduce(Item& it, const std::vector<uint8_t>& keep) {
    if (it.lost.empty()) it.lost.assign(keep.size(), 0);
    for (size_t i = 0; i < keep.size(); i++) {
        if (keep[i]) continue;
        it.lost[i] = 1;
        if (it.letter[i]) { it.letter[i] = 0; it.letters--; }
    }
}
// Only the part of the text inside box is drawn.
void ClipLines(TextOverlay::Draw& d, const RECT& box) {
    for (TextOverlay::Line& l : d.lines) {
        RECT c = box;
        if (l.opts & ETO_CLIPPED) IntersectRect(&c, &l.clip, &box);
        l.clip = c; l.opts |= ETO_CLIPPED;
    }
}

// Cuts the text's box down to a part of it (box coordinates).
void Crop(Item& it, int x0, int y0, int x1, int y1) {
    if (x0 <= 0 && y0 <= 0 && x1 >= it.w && y1 >= it.h) return;
    const int w = x1 - x0, h = y1 - y0;
    for (auto* v : {&it.letter, &it.lost, &it.over, &it.expect, &it.bg}) {
        if (v->empty()) continue;
        for (int y = 0; y < h; y++) memmove(&(*v)[(size_t)y * w], &(*v)[(size_t)(y0 + y) * it.w + x0], w);
        v->resize((size_t)w * h);
    }
    it.x += x0; it.y += y0; it.w = w; it.h = h;
}
// The part of the box that has letters.
RECT Letters(const Item& it) {
    RECT r = {it.w, it.h, 0, 0};
    for (int y = 0; y < it.h; y++) {
        const uint8_t* l = &it.letter[(size_t)y * it.w];
        const auto* first = (const uint8_t*)memchr(l, 1, it.w);
        if (!first) continue;
        int last = it.w - 1;
        while (!l[last]) last--;
        r.left = std::min<LONG>(r.left, (LONG)(first - l)); r.right = std::max<LONG>(r.right, last + 1);
        r.top = std::min<LONG>(r.top, y); r.bottom = y + 1;
    }
    return r;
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
        const HBITMAP old = bmp;
        bits = nullptr;
        w = std::max(nw, w); h = std::max(nh, h);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!bmp) { bmp = old; return false; }
        SelectObject(dc, bmp);
        if (old) DeleteObject(old);   // only possible once it is no longer selected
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
    InterlockedIncrement(&g_imagesMade);
    it.sKx = kx; it.sKy = ky;
    it.sPad = (int)ceilf(3 * ky);
    it.sw = (int)ceilf(it.w * kx) + 2 * it.sPad;
    it.sh = (int)ceilf(it.h * ky) + 2 * it.sPad;
    it.sprite.assign((size_t)it.sw * it.sh, 0);
    it.ink = {};
    it.inX = it.inY = 0;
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
        if (w1 > 0 && nat.cx > target * 1.05f + 1) {
            int avg = std::max(1, (int)lroundf(tmh.tmAveCharWidth * target / nat.cx));
            narrow = MakeFont(it.d.font, ky, kx, avg);
            SelectObject(dc, narrow);
        }
        // Still a little too wide: closer letters, so the next piece of a line
        // that is drawn in pieces (bold words) starts at the right distance.
        static std::vector<int> ends, dx;
        const int n = (int)l.text.size();
        ends.resize(n);
        const bool fits = glyphs ? GetTextExtentExPointI(dc, (LPWORD)l.text.data(), n, 0, nullptr, ends.data(), &nat)
                                 : GetTextExtentExPointW(dc, l.text.data(), n, 0, nullptr, ends.data(), &nat);
        const bool closer = fits && w1 > 0 && nat.cx > target && !(l.opts & ETO_RTLREADING);
        if (closer) {
            dx.resize(n);
            for (int i = 0, at = 0; i < n; i++) { const int e = (int)lroundf(ends[i] * target / nat.cx); dx[i] = e - at; at = e; }
        }
        const bool low = align & (TA_BASELINE | TA_BOTTOM);
        const float inX = (l.x - it.x) * kx, inY = (l.y - it.y + (low ? 0 : tm1.tmAscent)) * ky;
        const int X = (int)lroundf(inX) + it.sPad, Y = (int)lroundf(inY) - (low ? 0 : tmh.tmAscent) + it.sPad;
        if (&l == &it.d.lines[0]) { it.inX = inX; it.inY = inY; }
        RECT clip, *pc = nullptr;
        UINT opts = l.opts & (ETO_GLYPH_INDEX | ETO_RTLREADING);
        if (l.opts & ETO_CLIPPED) {
            // one pixel more at the sides: the other part of a cut text may be rounded the other way
            clip = {(LONG)lroundf((l.clip.left - it.x) * kx) + it.sPad - 1, (LONG)lroundf((l.clip.top - it.y) * ky) + it.sPad,
                    (LONG)lroundf((l.clip.right - it.x) * kx) + it.sPad + 1, (LONG)lroundf((l.clip.bottom - it.y) * ky) + it.sPad};
            pc = &clip;
            opts |= ETO_CLIPPED;
        }
        ExtTextOutW(dc, X, Y, opts, pc, l.text.data(), (UINT)n, closer ? dx.data() : nullptr);
        if (narrow) { SelectObject(dc, fh); DeleteObject(narrow); }
    }
    GdiFlush();
    SelectObject(dc, old);
    DeleteObject(fh);
    DeleteObject(f1);
    for (int y = 0; y < it.sh; y++) {
        const uint32_t* r = g_canvas.bits + (size_t)y * g_canvas.w;
        uint8_t* o = it.sprite.data() + (size_t)y * it.sw;
        int a = it.sw, b = 0;
        for (int x = 0; x < it.sw; x++) if ((o[x] = (uint8_t)((r[x] >> 8) & 0xFF))) { a = std::min(a, x); b = x + 1; }
        const RECT row = {a, y, b, y + 1};
        if (b > a) UnionRect(&it.ink, &it.ink, &row);
    }
}

// Where the image of a text starts on the canvas, its box being at `box`. The place of the
// first line (`in` the image) is rounded, not that of the box: scrolling cuts a text into
// parts with a box each, and they came to lie a pixel apart.
int SpriteAt(const Look& it, float box, float in) { return (int)lroundf(box + in) - (int)lroundf(in) - it.sPad; }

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
void TextOverlay::SetBox(const RECT& box) { g_box = box; }

bool TextOverlay::Wanted(const DDSurface* s) {
    // any surface: scores, chat and messages are drawn into small ones of
    // their own and copied into the back buffer
    return s && !s->IsPrimary() && (g_hd || Zoom::On());
}

// The technology tree's cards draw a line in pieces, each one letter too long:
// "Create M", then "Mounted Trooper" in bold from that M on. In the game's font
// the second letter hides the first; redrawn, both would show. Takes that last
// letter from the earlier text.
static void DropRepeated(Item& o, const TextOverlay::Draw& next) {
    const TextOverlay::Draw& d = o.look->d;
    if (d.lines.size() != 1 || next.lines.size() != 1 || d.align || next.align) return;
    const TextOverlay::Line &a = d.lines[0], &b = next.lines[0];
    if (a.text.size() < 2 || a.adv.size() != a.text.size() || b.text.empty() || a.text.back() != b.text[0]) return;
    if (((a.opts | b.opts) & (ETO_GLYPH_INDEX | ETO_RTLREADING)) || a.y + o.y - o.look->y != b.y || d.ink != next.ink) return;
    int start = a.x + o.x - o.look->x;
    for (size_t i = 0; i + 1 < a.adv.size(); i++) start += a.adv[i];
    if (abs(start - b.x) > 2) return;
    auto l = std::make_shared<Look>();
    l->d = d; l->x = o.look->x; l->y = o.look->y; l->w = o.look->w; l->h = o.look->h;
    l->d.lines[0].text.pop_back(); l->d.lines[0].adv.pop_back();
    o.look = std::move(l);
    o.sig = Mix(o.sig, 5);   // drawn again, it is whole again
}

// A text arrives in a surface (box it.x..., before/after = the box around the
// draw or copy). mask: its letters, 2 where known holds the picture under them,
// which the text brought along (a copy), or 3, which it had already (TakeOver); else
// that is what was there before.
// The images of the texts drawn last. While the view scrolls, the engine moves the
// picture together with its texts and draws them again at the old places: the record
// has moved away by then, but its image still fits.
class Images {
public:
    std::shared_ptr<Look> Find(uint64_t sig) {
        for (Entry& e : all_) if (e.look && e.sig == sig) { e.used = ++clock_; return e.look; }
        return nullptr;
    }
    void Add(uint64_t sig, const std::shared_ptr<Look>& look) {
        Entry* to = &all_[0];
        for (Entry& e : all_) {
            if (e.look && e.sig == sig) { to = &e; break; }
            if (e.used < to->used) to = &e;
        }
        *to = {sig, ++clock_, look};
    }
private:
    struct Entry { uint64_t sig = 0, used = 0; std::shared_ptr<Look> look; };
    std::array<Entry, 128> all_;
    uint64_t clock_ = 0;
};
static Images g_images;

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
        if (o.surf != s || o.sig != it.sig || !o.lost.empty()) continue;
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
    if (known) Known(mask, it.bg.data(), inherited.data(), known, (int)n);
    // Letters drawn over an earlier text that is still there: what is under
    // them is what was under that text. Then the earlier text's expected
    // content follows the new pixels, and the letters it lost are the new
    // text's now.
    for (int k = (int)g_items.size() - 1; k >= 0; k--) {
        Item& o = g_items[k];
        if (o.surf != s) continue;
        const int x0 = std::max(x, o.x), x1 = std::min(x + w, o.x + o.w), y0 = std::max(y, o.y), y1 = std::min(y + h, o.y + o.h);
        if (x1 <= x0 || y1 <= y0) continue;
        DropRepeated(o, d);
        bool touched = false;
        for (int yy = y0; yy < y1 && !touched; yy++)
            touched = Any(mask + (size_t)(yy - y) * w + (x0 - x), x1 - x0);
        if (!touched) continue;
        // the earlier text's box as it was before this draw
        static std::vector<uint8_t> was;
        was.resize((size_t)o.w * o.h);
        for (int yy = 0; yy < o.h; yy++) memcpy(&was[(size_t)yy * o.w], s->bits_ + (size_t)(o.y + yy) * s->pitch_ + o.x, o.w);
        for (int yy = y0; yy < y1; yy++) memcpy(&was[(size_t)(yy - o.y) * o.w + (x0 - o.x)], before + (size_t)(yy - y) * w + (x0 - x), x1 - x0);
        static std::vector<uint8_t> keep;
        const Still still = Kept(o, was.data(), o.w, keep);
        // While the camera moves, a text leaves such a record in every frame: the
        // picture took it along, then the game drew over it and drew the text again.
        if (still == Still::None && o.moved) { o.letters = 0; continue; }
        if (still != Still::Part) keep.assign((size_t)o.w * o.h, still != Still::None);
        if (still != Still::None && o.over.empty()) o.over.assign((size_t)o.w * o.h, 0);
        const bool whole = o.lost.empty();
        if (whole && (still == Still::None || still == Still::Part)) o.lost.assign((size_t)o.w * o.h, 0);
        const uint8_t ink = (uint8_t)o.look->d.ink;
        const int across = x1 - x0;
        for (int yy = y0; yy < y1; yy++) {
            const size_t i = (size_t)(yy - y) * w + (x0 - x), j = (size_t)(yy - o.y) * o.w + (x0 - o.x);
            if (still != Still::None) Uncover(mask + i, &keep[j], &o.letter[j], &inherited[i], &it.bg[i], &o.bg[j], across);
            o.letters -= Count(&o.letter[j], across);
            Clear(mask + i, &o.letter[j], across);
            o.letters += Count(&o.letter[j], across);
            if (still != Still::None) Follow(mask + i, &keep[j], after + i, &o.expect[j], &o.over[j], ink, across);
            if (!o.lost.empty()) Lose(mask + i, &keep[j], &o.lost[j], across);
        }
        if (whole && !o.lost.empty() && !memchr(o.lost.data(), 1, o.lost.size())) o.lost.clear();
    }
    { uint8_t* __restrict l = it.letter.data(); for (size_t i = 0; i < n; i++) l[i] = mask[i] != 0; }
    it.letters = Count(it.letter.data(), n);
    if (!it.letters) return;
    it.expect.assign(after, after + n);
    it.seen = GetTickCount();
    // the same text again (most are drawn every frame): keep its image
    for (size_t k = g_items.size(); !it.look && k-- > 0;)
        if (g_items[k].surf == s && g_items[k].sig == it.sig) { it.look = g_items[k].look; break; }
    if (!it.look) it.look = g_images.Find(it.sig);
    // only the letters and a little around them matter
    const RECT r = Letters(it);
    Crop(it, std::max<int>(0, r.left - 3), std::max<int>(0, r.top - 3), std::min<int>(w, r.right + 3), std::min<int>(h, r.bottom + 3));
    if (it.look && (it.look->x != it.x || it.look->y != it.y || it.look->w != it.w || it.look->h != it.h)) { d = it.look->d; it.look.reset(); }
    if (!it.look) {
        it.look = std::make_shared<Look>();
        Look& l = *it.look;
        l.d = std::move(d); l.x = it.x; l.y = it.y; l.w = it.w; l.h = it.h;
        g_images.Add(it.sig, it.look);
    }
    // texts with nothing left on top are over
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [&](const Item& o) { return o.surf == s && (o.letters <= 0 || o.sig == it.sig); }), g_items.end());
    // Scrolling leaves many texts behind that are no longer anywhere. Never drop
    // a text for its age: scores are drawn once, into a small surface that is
    // copied to the screen from then on.
    static size_t purgeAt = 128;
    if (g_items.size() >= purgeAt) {
        static std::vector<uint8_t> keep;
        g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [](const Item& o) {
            return Kept(o, o.surf->bits_ + (size_t)o.y * o.surf->pitch_ + o.x, o.surf->pitch_, keep) == Still::None; }), g_items.end());
        purgeAt = std::max<size_t>(128, g_items.size() * 2);
    }
    g_items.push_back(std::move(it));
}

// A captured text draw; mask: its letters.
void TextOverlay::Record(DDSurface* s, int x, int y, int w, int h, const uint8_t* before, const uint8_t* after, const uint8_t* mask, Draw&& d) {
    if (w <= 0 || h <= 0) return;
    Guard g;
    Item it;
    it.surf = s; it.x = x; it.y = y; it.w = w; it.h = h;
    d.box = g_box;
    Insert(std::move(it), before, after, mask, nullptr, std::move(d));
}

// ---------------------------------------------------------------- surface to surface
namespace {
struct Moving { Item it; std::shared_ptr<Look> look; uint32_t blend; int ink; std::vector<uint8_t> mask, before; int srcX = 0, srcY = 0; bool cut = false; uint64_t sig = 0; std::shared_ptr<Look> known; };
std::vector<Moving> g_moving;
}

bool TextOverlay::TransferBegin(const DDSurface* src, DDSurface* dst, const RECT& d, const RECT& s, bool keyed, int keyLo, int keyHi) {
    g_moving.clear();
    if (g_items.empty() || src == dst || !Wanted(dst)) return false;
    const int dx = d.left - s.left, dy = d.top - s.top;
    const uint8_t lo = (uint8_t)keyLo, hi = (uint8_t)keyHi;
    bool own = false;
    for (const Item& o : g_items) own = own || o.surf == src;
    for (const Item& o : g_items) {
        if (o.x >= s.right || o.y >= s.bottom || o.x + o.w <= s.left || o.y + o.h <= s.top) continue;
        const bool fade = !own;
        // a picture blended from a surface with texts (a text fading in: the
        // campaign briefing) has that surface's picture around the letters
        if (fade ? keyed || o.surf == dst || o.surf->w_ != src->w_ || o.surf->h_ != src->h_ : o.surf != src) continue;
        static std::vector<uint8_t> keep;
        const Still still = Kept(o, o.surf->bits_ + (size_t)o.y * o.surf->pitch_ + o.x, o.surf->pitch_, keep);
        if (still <= Still::Unseen || (fade && still != Still::All)) continue;
        Moving m = {{}, o.look, o.look->d.blend, o.look->d.ink, {}, {}};
        m.it.x = o.x; m.it.y = o.y; m.it.w = o.w; m.it.h = o.h;
        m.it.letter = o.letter; m.it.letters = o.letters; m.it.lost = o.lost; m.it.bg = o.bg; m.it.piece = o.piece;   // all that TransferEnd needs
        if (still == Still::Part) Reduce(m.it, keep);
        const uint8_t* cur = src->bits_ + (size_t)o.y * src->pitch_ + o.x;
        if (fade) {
            int around = 0, same = 0, hist[256] = {}, most = 0;
            for (int y = 0; y < o.h; y++)
                for (int x = 0; x < o.w; x++) {
                    const size_t i = (size_t)y * o.w + x;
                    const uint8_t v = cur[(size_t)y * src->pitch_ + x];
                    if (o.letter[i]) hist[v]++; else { around++; same += v == o.expect[i]; }
                }
            if (!around || o.letters <= 0 || same * 50 < around * 49) continue;
            const DDPalette* pal = src->pal_ ? src->pal_ : State().primaryPal;
            uint32_t r = 0, g = 0, b = 0;
            for (int v = 0; v < 256; v++) {
                if (hist[v] > hist[most]) most = v;
                if (pal && hist[v]) { r += pal->entries_[v].peRed * hist[v]; g += pal->entries_[v].peGreen * hist[v]; b += pal->entries_[v].peBlue * hist[v]; }
            }
            m.ink = most;
            m.blend = 0xFF000000u | (r / o.letters) << 16 | (g / o.letters) << 8 | (b / o.letters);
        } else if (keyed) {   // transparent pixels are not copied
            const uint8_t* __restrict e = o.expect.data();
            uint8_t* __restrict l = m.it.letter.data();
            for (size_t i = 0, n = o.expect.size(); i < n; i++) l[i] &= (e[i] < lo) | (e[i] > hi);
            m.it.letters = Count(l, m.it.letter.size());
        }
        if (m.it.letters <= 0) continue;
        const RECT r = Letters(m.it);
        m.cut = o.x + r.left < s.left || o.y + r.top < s.top || o.x + r.right > s.right || o.y + r.bottom > s.bottom;   // only a part is copied
        Crop(m.it, std::max<int>(0, s.left - o.x), std::max<int>(0, s.top - o.y), std::min<int>(o.w, s.right - o.x), std::min<int>(o.h, s.bottom - o.y));
        Item& it = m.it;
        if (m.cut && !(it.letters = Count(it.letter.data(), it.letter.size()))) continue;
        it.piece = it.piece || m.cut;
        // lines are relative to the look's box; the text may have moved since (Shift)
        m.srcX = it.x - (o.x - o.look->x); m.srcY = it.y - (o.y - o.look->y);
        it.surf = dst; it.x += dx; it.y += dy;
        if (it.x < 0 || it.y < 0 || it.x + it.w > dst->w_ || it.y + it.h > dst->h_) continue;
        m.mask.resize(it.letter.size());
        m.before.resize(it.letter.size());
        CopyMask(it.letter.data(), it.bg.data(), m.mask.data(), keyed, lo, hi, (int)m.mask.size());
        for (int y = 0; y < it.h; y++) memcpy(&m.before[(size_t)y * it.w], dst->bits_ + (size_t)(it.y + y) * dst->pitch_ + it.x, it.w);
        g_moving.push_back(std::move(m));
    }
    return !g_moving.empty();
}

// The cursor: the game saves what is under it, and puts it back before it moves
// on. A text's own pixels that come back to their place, with the same picture under
// them, are not a new text. Taken
// for one, they cut the text into pieces wherever the cursor passes, and on a
// screen that is not redrawn (a dialog) it stays like that.
static bool PutBack(const Moving& m, const DDSurface* dst) {
    const Item& it = m.it;
    const auto& a = m.look->d.lines;
    for (const Item& o : g_items) {
        if (o.surf != dst || it.x < o.x || it.y < o.y || it.x + it.w > o.x + o.w || it.y + it.h > o.y + o.h) continue;
        const auto& b = o.look->d.lines;
        if (o.look->d.ink != m.ink || o.look->d.blend != m.blend || a.size() != b.size()) continue;
        bool same = true;
        for (size_t i = 0; i < a.size() && same; i++)
            same = a[i].text == b[i].text && a[i].x + it.x - m.srcX == b[i].x + o.x - o.look->x && a[i].y + it.y - m.srcY == b[i].y + o.y - o.look->y;
        for (int y = 0; y < it.h && same; y++) {
            const size_t i = (size_t)y * it.w, j = (size_t)(it.y + y - o.y) * o.w + (it.x - o.x);
            if (!o.lost.empty() && memchr(&o.lost[j], 1, it.w)) { same = false; break; }
            const uint8_t *l = &it.letter[i], *k = &m.mask[i], *b = &it.bg[i], *ol = &o.letter[j], *ob = &o.bg[j], *oe = &o.expect[j];
            const uint8_t* now = dst->bits_ + (size_t)(it.y + y) * dst->pitch_ + it.x;
            uint8_t other = 0;
            for (int x = 0; x < it.w; x++) other |= l[x] & ((k[x] != 2) | (ol[x] ^ 1) | (ob[x] != b[x]) | (oe[x] != now[x]));
            same = !other;
        }
        if (same) return true;
    }
    return false;
}

// A message on the battlefield is copied there again in every frame, as five texts: four
// outlines and the text itself. The game redraws only the parts of the battlefield that
// changed, so the last frame's five are often still there in part. To find out which parts
// takes long, and Insert asked it for each new text about each old one: with eight messages
// that was half of the game's time. But the new ones cover the old ones completely, so only
// the picture under the old letters matters. So it is asked once, for all five as one text.
// Where that is still there, the new letters get the picture under it (mask 3), and the old
// records are not needed any more.
static bool SamePlace(const Moving& m, const Item& o) {
    const Item& it = m.it;
    return o.surf == it.surf && o.sig == m.sig && o.x >= it.x && o.y >= it.y && o.x + o.w <= it.x + it.w && o.y + o.h <= it.y + it.h;
}
// The common part of two boxes: at(x, y, width) for each of its rows.
template <class F> static void Common(const Item& a, const Item& b, F at) {
    const int x0 = std::max(a.x, b.x), x1 = std::min(a.x + a.w, b.x + b.w);
    if (x1 > x0) for (int y = std::max(a.y, b.y); y < std::min(a.y + a.h, b.y + b.h); y++) at(x0, y, x1 - x0);
}
static void TakeOver() {
    bool unchanged = true;                   // then the records just stay (Insert)
    for (Moving& m : g_moving) {
        const auto o = std::find_if(g_items.rbegin(), g_items.rend(), [&](const Item& i) { return SamePlace(m, i); });
        if (o == g_items.rend()) { unchanged = false; continue; }
        m.known = o->look;                   // with its image
        unchanged = unchanged && o->lost.empty();
        for (int y = 0; y < o->h && unchanged; y++)
            unchanged = !memcmp(&m.before[(size_t)(o->y - m.it.y + y) * m.it.w + (o->x - m.it.x)], &o->expect[(size_t)y * o->w], o->w);
    }
    if (unchanged) return;
    static std::vector<Item> old;            // in drawing order
    old.clear();
    for (size_t k = 0; k < g_items.size();) {
        if (std::none_of(g_moving.begin(), g_moving.end(), [&](const Moving& m) { return SamePlace(m, g_items[k]); })) { k++; continue; }
        old.push_back(std::move(g_items[k]));
        g_items.erase(g_items.begin() + k);
    }
    while (!old.empty()) {
        static std::vector<Item> part;       // a text and its outlines
        part.clear();
        part.push_back(std::move(old.back())); old.pop_back();
        Item all;
        all.look = part[0].look;
        RECT box = {part[0].x, part[0].y, part[0].x + part[0].w, part[0].y + part[0].h};
        for (size_t k = old.size(); k-- > 0;) {
            const RECT r = {old[k].x, old[k].y, old[k].x + old[k].w, old[k].y + old[k].h};
            RECT both;
            const auto &a = old[k].look->d.lines, &b = all.look->d.lines;
            if (a.size() != b.size() || a.empty() || a[0].text != b[0].text || !IntersectRect(&both, &r, &box)) continue;
            UnionRect(&box, &box, &r);
            part.push_back(std::move(old[k])); old.erase(old.begin() + k);
        }
        all.x = box.left; all.y = box.top; all.w = box.right - box.left; all.h = box.bottom - box.top;
        const size_t n = (size_t)all.w * all.h;
        all.letter.assign(n, 0); all.lost.assign(n, 1); all.expect.assign(n, 0); all.bg.assign(n, 0);
        static std::vector<uint8_t> cur, keep;
        cur.assign(n, 0);
        auto in = [](const Item& it, int x, int y) { return (size_t)(y - it.y) * it.w + (x - it.x); };
        for (size_t k = part.size(); k-- > 0;) {   // the first drawn first
            const Item& o = part[k];
            if (o.look->d.ink) all.look = o.look;
            Common(o, all, [&](int x, int y, int w) {
                const size_t i = in(all, x, y), j = in(o, x, y);
                for (int c = 0; c < w; c++) {
                    const bool gone = !o.lost.empty() && o.lost[j + c];
                    if (!gone && all.lost[i + c]) { all.lost[i + c] = 0; all.expect[i + c] = o.expect[j + c]; }
                    if (o.letter[j + c]) { all.letter[i + c] = 1; all.expect[i + c] = o.expect[j + c]; all.bg[i + c] = o.bg[j + c]; }
                }
            });
        }
        for (const Moving& m : g_moving) Common(m.it, all, [&](int x, int y, int w) { memcpy(&cur[in(all, x, y)], &m.before[in(m.it, x, y)], w); });
        const Still still = Kept(all, cur.data(), all.w, keep, true);
        if (still <= Still::Unseen) continue;
        if (still == Still::All) keep.assign(n, 1);
        for (size_t i = 0; i < n; i++) keep[i] &= all.letter[i];
        for (Moving& m : g_moving) Common(m.it, all, [&](int x, int y, int w) {
            const size_t i = in(m.it, x, y), j = in(all, x, y);
            for (int c = 0; c < w; c++) if (keep[j + c] && m.mask[i + c] == 1) { m.mask[i + c] = 3; m.it.bg[i + c] = all.bg[j + c]; }
        });
    }
}

void TextOverlay::TransferEnd(DDSurface* dst) {
    g_moving.erase(std::remove_if(g_moving.begin(), g_moving.end(), [&](const Moving& m) { return PutBack(m, dst); }), g_moving.end());
    // The copy brought all texts at once. They are recorded one after another,
    // as if drawn in that order: first the picture without them...
    static std::vector<uint8_t> before, after, known;
    static std::vector<std::vector<uint8_t>> final;
    if (final.size() < g_moving.size()) final.resize(g_moving.size());
    auto row = [&](const Item& it, int y) { return dst->bits_ + (size_t)(it.y + y) * dst->pitch_ + it.x; };
    for (size_t k = 0; k < g_moving.size(); k++) {
        const Item& it = g_moving[k].it;
        final[k].resize(it.letter.size());
        for (int y = 0; y < it.h; y++) memcpy(&final[k][(size_t)y * it.w], row(it, y), it.w);
    }
    static std::vector<Draw> draws;
    draws.clear();
    for (Moving& m : g_moving) {
        const Item& it = m.it;
        Draw d = m.look->d;
        const int dx = it.x - m.srcX, dy = it.y - m.srcY;
        d.blend = m.blend; d.ink = m.ink;
        for (Line& l : d.lines) { l.x += dx; l.y += dy; OffsetRect(&l.clip, dx, dy); }
        if (!IsRectEmpty(&d.box)) OffsetRect(&d.box, dx, dy);
        if (m.cut) ClipLines(d, {it.x, it.y, it.x + it.w, it.y + it.h});
        m.sig = Signature(it, d);
        draws.push_back(std::move(d));
    }
    TakeOver();
    for (const Moving& m : g_moving)
        for (int y = 0; y < m.it.h; y++) {
            const size_t i = (size_t)y * m.it.w;
            Under(&m.mask[i], row(m.it, y), &m.it.bg[i], &m.before[i], m.it.w);
        }
    for (size_t k = 0; k < g_moving.size(); k++) {   // ...then the letters of each
        Moving& m = g_moving[k];
        Item& it = m.it;
        before.resize(it.letter.size());
        for (int y = 0; y < it.h; y++) memcpy(&before[(size_t)y * it.w], row(it, y), it.w);
        after = before;
        PutWhere(m.mask.data(), after.data(), final[k].data(), (int)after.size());
        for (int y = 0; y < it.h; y++) memcpy(row(it, y), &after[(size_t)y * it.w], it.w);
        known.swap(it.bg);
        Item fresh;
        fresh.surf = dst; fresh.x = it.x; fresh.y = it.y; fresh.w = it.w; fresh.h = it.h;
        fresh.lost = std::move(it.lost); fresh.piece = it.piece; fresh.look = std::move(m.known);
        Insert(std::move(fresh), before.data(), after.data(), m.mask.data(), known.data(), std::move(draws[k]));
    }
    g_moving.clear();
}

// The picture under a text is moved: the text goes along, or what of it is inside `from`.
// False: nothing of it does.
static bool Carry(Item& it, const DDSurface* s, const RECT& from, int dx, int dy) {
    const RECT part = {std::max<LONG>(0, from.left - it.x), std::max<LONG>(0, from.top - it.y),
                       std::min<LONG>(it.w, from.right - it.x), std::min<LONG>(it.h, from.bottom - it.y)};
    if (part.right <= part.left || part.bottom <= part.top) return false;
    static std::vector<uint8_t> keep;
    const Still still = Kept(it, s->bits_ + (size_t)it.y * s->pitch_ + it.x, s->pitch_, keep);
    if (still <= Still::Unseen) return false;
    if (still == Still::Part) { Reduce(it, keep); it.sig = Mix(it.sig, 3); }
    if (part.left > 0 || part.top > 0 || part.right < it.w || part.bottom < it.h) {
        // cut off at the edge of the scrolled area: from now on only that part of the text
        int letters = 0;
        for (LONG y = part.top; y < part.bottom; y++) for (LONG x = part.left; x < part.right; x++) letters += it.letter[(size_t)y * it.w + x];
        if (!letters) return false;
        auto l = std::make_shared<Look>();
        l->d = it.look->d;
        l->x = it.look->x + part.left; l->y = it.look->y + part.top;
        l->w = part.right - part.left; l->h = part.bottom - part.top;
        ClipLines(l->d, {l->x, l->y, l->x + l->w, l->y + l->h});
        Crop(it, part.left, part.top, part.right, part.bottom);
        it.look = std::move(l); it.letters = letters;
    }
    it.moved = true;
    it.x += dx; it.y += dy;   // the look (and its image) stays: it is relative to its box
    it.sig = Mix(Mix(it.sig, (uint64_t)(uint32_t)it.x << 32 | (uint32_t)it.y), (uint64_t)(uint32_t)it.w << 32 | (uint32_t)it.h);
    return true;
}
// Another part of the picture is moved over a text that stays behind (it was scrolled out at
// the edge). What is there now can look like the text by chance: in the technology tree, the
// next card's name has the same color and is often only a pixel or two beside the old one's.
static void Covered(Item& it, const RECT& d) {
    const int x0 = std::max<int>(0, d.left - it.x), x1 = std::min<int>(it.w, d.right - it.x);
    if (x1 <= x0) return;
    for (int y = std::max<int>(0, d.top - it.y); y < std::min<int>(it.h, d.bottom - it.y); y++) {
        if (it.lost.empty()) it.lost.assign(it.letter.size(), 0);
        const size_t at = (size_t)y * it.w + x0;
        memset(&it.lost[at], 1, x1 - x0);
        it.letters -= Count(&it.letter[at], x1 - x0);
        memset(&it.letter[at], 0, x1 - x0);
    }
}

void TextOverlay::Shift(const DDSurface* s, const RECT& d, int dx, int dy) {
    if (g_items.empty() || (!dx && !dy)) return;
    const RECT from = {d.left - dx, d.top - dy, d.right - dx, d.bottom - dy};
    for (Item& it : g_items) {
        if (it.surf != s) continue;
        if (!Carry(it, s, from, dx, dy)) Covered(it, d);
    }
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [](const Item& it) { return it.letters <= 0; }), g_items.end());
}

void TextOverlay::Wipe(DDSurface* s, const RECT& all, const RECT& part) {
    Guard g;
    // a colour that no text has: black would look like the outlines still being there
    bool used[256] = {};
    for (const Item& it : g_items) used[it.look->d.ink & 255] = true;
    const int blank = (int)(std::find(used, used + 255, false) - used);
    for (const Item& it : g_items) {
        if (it.surf != s) continue;
        const int x0 = std::max<int>(it.x, all.left), x1 = std::min<int>(it.x + it.w, all.right);
        for (int y = std::max<int>(it.y, all.top); y < std::min<int>(it.y + it.h, all.bottom); y++) {
            uint8_t* row = s->bits_ + (size_t)y * s->pitch_;
            const bool beside = y >= part.top && y < part.bottom;
            const int a = beside ? std::min<int>(x1, part.left) : x1, b = beside ? std::max<int>(x0, part.right) : x1;
            if (a > x0) memset(row + x0, blank, a - x0);
            if (x1 > b) memset(row + b, blank, x1 - b);
        }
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
        const POINT mid = {it.x + offX + it.w / 2, it.y + offY + it.h / 2};
        it.dialog = PtInRect(&g_dialog, mid);
        // zoom without HD text: only the texts at the battlefield's edges
        if (!g_hd && (it.dialog || !IsZoomScreen(src) || it.y + offY >= Zoom::InternalH() - Zoom::PanelH() || (IsRectEmpty(&it.look->d.box) && Centred(it.x + offX, it.y + offY, it.w, it.h)))) { it.shown = false; it.seen = now; continue; }
        any = true;
        const uint8_t* cur = src->bits_ + (size_t)it.y * src->pitch_ + it.x;
        const bool was = it.shown;
        it.offX = offX; it.offY = offY;
        static std::vector<uint8_t> keep;
        const Still still = Kept(it, cur, src->pitch_, keep);
        it.shown = still > Still::Unseen;
        it.gone.reset(); it.goneHash = 0;
        if (it.shown) it.seen = now;
        if (still == Still::Part) {        // something is drawn over it (cursor, menu): the rest stays
            uint64_t h = 1;
            for (size_t i = 0; i < keep.size(); i++) if (!keep[i]) h = Mix(h, i);
            for (uint8_t& k : keep) k = !k;
            it.gone = std::make_shared<std::vector<uint8_t>>(keep);
            it.goneHash = h;
        }
        if (was != it.shown && (it.x < s.left || it.y < s.top || it.x + it.w > s.right || it.y + it.h > s.bottom)) changedOutside = true;
    }
    if (!any && !full) return false;
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [&](const Item& it) { return it.surf == src && !it.shown && now - it.seen > 1500; }), g_items.end());
    if (changedOutside && src->w_ == pw && src->h_ == ph && offX == 0 && offY == 0) s = d = {0, 0, pw, ph};
    // publish
    uint64_t h = Mix(Mix(7, (uint64_t)(uint32_t)g_dialog.left << 32 | (uint32_t)g_dialog.top), (uint64_t)(uint32_t)g_dialog.right << 32 | (uint32_t)g_dialog.bottom);
    for (const Item& it : g_items) if (it.shown) h = Mix(Mix(Mix(h, it.sig), it.goneHash), (uint64_t)(uint32_t)it.offX << 32 | (uint32_t)it.offY);
    if (h != g_visibleHash) {
        g_visibleHash = h; g_serial++;
        g_visible.clear();
        for (const Item& it : g_items) {
            if (!it.shown) continue;
            Visible v = {it.look, it.gone, nullptr, it.x + it.offX, it.y + it.offY, it.sig, it.goneHash, it.dialog};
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

void TextOverlay::SetDialog(const RECT& r) { g_dialog = r; }

void TextOverlay::SetPointer(Pointer&& p) {
    if (p.w == g_pointer.w && p.h == g_pointer.h && p.x == g_pointer.x && p.y == g_pointer.y && p.px == g_pointer.px && p.on == g_pointer.on) return;
    g_pointer = std::move(p);
    g_serial++;
}

const uint8_t* TextOverlay::Patch(int dy, const uint8_t* row, int dx0, int w, bool noDialog) {
    if (dy < 0 || dy >= (int)g_rowHead.size() || g_rowHead[dy] < 0) return row;
    if ((int)g_rowBuf.size() < w) g_rowBuf.resize(w);
    memcpy(g_rowBuf.data(), row, w);
    for (int r = g_rowHead[dy]; r >= 0; r = g_rowRefs[r].next) {
        const Item& it = g_items[g_rowRefs[r].item];
        if (noDialog && it.dialog) continue;
        const size_t base = (size_t)(dy - it.offY - it.y) * it.w;
        const int left = it.x + it.offX - dx0;
        const uint8_t* gone = it.gone ? it.gone->data() + base : nullptr;
        const int x0 = std::max(0, -left), x1 = std::min(it.w, w - left);
        if (x1 <= x0) continue;
        if (!gone) { PutWhere(&it.letter[base + x0], &g_rowBuf[left + x0], &it.bg[base + x0], x1 - x0); continue; }
        for (int x = x0; x < x1; x++)
            if (it.letter[base + x] && !gone[x]) g_rowBuf[left + x] = it.bg[base + x];
    }
    return g_rowBuf.data();
}

int TextOverlay::Shown(RECT* out, int max) {
    Guard g;
    if (!out) return (int)g_visible.size();
    int n = 0;
    for (const Visible& v : g_visible) if (n < max) out[n++] = {v.fx, v.fy, v.fx + v.look->w, v.fy + v.look->h};
    return n;
}

// Presenter thread, inside the frame snapshot: the texts that belong to it.
void TextOverlay::Latch() {
    if (g_latchedSerial == g_serial) return;
    g_latchedSerial = g_serial;
    g_latched = g_visible;
    g_latchedPointer = g_pointer;
    g_latchedDialog = g_dialog;
}

bool TextOverlay::Build(std::vector<uint32_t>& px, int cw, int ch, int frameW, int frameH, const uint32_t* palette, int& y0, int& y1, std::vector<std::pair<int, int>>& spans, bool& any) {
    spans.clear();
    if (cw <= 0 || ch <= 0 || frameW <= 0 || frameH <= 0) return false;
    const bool zoomed = Zoom::Splits(frameW, frameH);
    if (!g_hd && !zoomed) {   // the layer is not used (no memory for it either)
        bool had = !px.empty();
        std::vector<uint32_t>().swap(px);
        y0 = y1 = 0; any = false;
        return had;
    }
    const bool crops = Zoom::Crops(frameW, frameH);
    const int dispW = crops ? Zoom::DisplayW() : frameW, dispH = crops ? Zoom::DisplayH() : frameH;
    const float kx = (float)cw / dispW, ky = (float)ch / dispH;
    double since = zoomed ? Seconds() - Zoom::LastChange() : 99;
    const float labelA = zoomed && since < 1.5 ? 1.0f : since < 2.0 ? (float)(1.0 - (since - 1.5) / 0.5) : 0.0f;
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
    // The layer is kept in bands of 32 rows. Each has a number made from what is in
    // it, and only bands whose number changed are drawn and reported. While the view
    // scrolls, the engine draws all its texts again in every frame, at the same places:
    // drawing the whole layer took 8.5 ms per frame at 3840x2160, and the frame came
    // too late for the screen.
    enum { kBand = 32 };
    static std::vector<uint64_t> last, now;    // the bands' numbers, 0 = nothing in it
    static std::vector<uint8_t> draw;          // the bands to draw
    static int lastCh = 0;
    const bool fresh = px.size() != (size_t)cw * ch || ch != lastCh;
    lastCh = ch;
    if (fresh) { px.assign((size_t)cw * ch, 0); last.assign((ch + kBand - 1) / kBand, ~0ull); }
    now.assign(last.size(), 0);
    // sums, so that the order of texts that don't touch each other makes no difference
    auto rows = [&](int a, int b, uint64_t what) { a = std::max(a, 0); b = std::min(b, ch); if (b > a) for (int i = a / kBand; i <= (b - 1) / kBand; i++) now[i] += what | 1; };
    auto pair = [](int a, int b) { return (uint64_t)(uint32_t)a << 32 | (uint32_t)b; };
    auto bits = [](float a, float b) { uint32_t x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); return (uint64_t)x << 32 | y; };
    any = false;
    // the zoomed battlefield's texts stay out of the panel and vice versa
    const int panelTop = zoomed ? (int)lroundf((dispH - Zoom::PanelH()) * ky) : ch;
    // First where everything goes, then what changed, then the drawing.
    // Darkened boxes are drawn first, once each.
    struct Box { RECT r; int dx, dy; };
    struct Spot {
        const Visible* v;
        float ox, oy, tkx, tky;                // its box on the canvas; the text's own scale
        int yLo, yHi, copies = 1;
        float extra[4][2] = {{0, 0}};
        RECT area = {};                        // where its pixels are
        uint64_t number = 0;
    };
    static std::vector<Box> boxes;
    static std::vector<Spot> spots;
    boxes.clear(); spots.clear();
    auto boxOf = [](const Visible& v) { RECT b = v.look->d.box; OffsetRect(&b, v.fx - v.look->x, v.fy - v.look->y); return b; };
    for (const Visible& v : g_latched) {
        if (IsRectEmpty(&v.look->d.box)) continue;
        const RECT b = boxOf(v);
        if (std::any_of(boxes.begin(), boxes.end(), [&](const Box& o) { return EqualRect(&o.r, &b); })) continue;
        int dx = b.left, dy = b.top;
        if (zoomed) Place(b.right - b.left, b.bottom - b.top, b.left, b.top, dx, dy);
        boxes.push_back({b, dx, dy});
        rows((int)lroundf(dy * ky), std::min((int)lroundf((dy + b.bottom - b.top) * ky), panelTop),
             Mix(Mix(Mix(Mix(2, pair(dx, dy)), pair(b.right - b.left, b.bottom - b.top)), bits(kx, ky)), panelTop));
        any = true;
    }
    for (const Visible& v : g_latched) {
        Look& it = *v.look;
        const int fx = v.fx, fy = v.fy;
        const bool boxed = !IsRectEmpty(&it.d.box);
        float z = 1;
        Spot p;
        p.v = &v;
        if (zoomed && v.dialog) {                  // at the window's place, not zoomed
            const RECT to = Zoom::WindowPlace(g_latchedDialog);
            p.ox = (to.left + fx - g_latchedDialog.left) * kx; p.oy = (to.top + fy - g_latchedDialog.top) * ky;
        } else if (zoomed && !boxed && Centred(fx, fy, it.w, it.h)) {
            float gx, gy;
            Zoom::GameToDisplay((float)fx, (float)fy, gx, gy);
            z = zoomNow;
            p.ox = gx * kx; p.oy = gy * ky;
        } else {
            int dx = fx, dy = fy;
            if (zoomed && boxed) {                 // all lines move with their box
                const RECT b = boxOf(v);
                Place(b.right - b.left, b.bottom - b.top, b.left, b.top, dx, dy);
                dx += fx - b.left; dy += fy - b.top;
            } else if (zoomed) Place(it.w, it.h, fx, fy, dx, dy);
            p.ox = dx * kx; p.oy = dy * ky;
        }
        const float tkx = p.tkx = kx * z, tky = p.tky = ky * z;
        const bool inPanel = zoomed && fy >= Zoom::InternalH() - Zoom::PanelH();
        p.yLo = inPanel && !v.dialog ? panelTop : 0; p.yHi = inPanel || v.dialog ? ch : panelTop;
        any = true;
        const uint32_t ink = g_hd && it.d.blend ? it.d.blend & 0xFFFFFF : palette[it.d.ink & 255] & 0xFFFFFF;
        p.number = Mix(Mix(Mix(Mix(Mix(Mix(3, v.sig), v.goneHash), bits(p.ox, p.oy)), bits(tkx, tky)), ink), pair(p.yLo, p.yHi));
        if (g_hd) {
            if (it.sKx != tkx || it.sKy != tky || it.sprite.empty()) RenderSprite(it, tkx, tky);
            // The game outlines a text with four black copies, one pixel off at each
            // corner. Enlarged, small shapes (a colon) show gaps between them:
            // copies half way between two corners close them.
            if (!it.d.ink && !it.d.blend)
                for (const Visible* u = &v - 1; u >= g_latched.data() && &v - u <= 3; u--) {
                    const Look& o = *u->look;
                    if (o.d.ink || o.d.lines.size() != it.d.lines.size() || o.d.lines[0].text != it.d.lines[0].text) continue;
                    const int gx = (u->fx + o.d.lines[0].x - o.x) - (fx + it.d.lines[0].x - it.x), gy = (u->fy + o.d.lines[0].y - o.y) - (fy + it.d.lines[0].y - it.y);
                    if ((abs(gx) == 2 && !gy) || (!gx && abs(gy) == 2)) {
                        p.extra[p.copies][0] = gx * 0.5f * tkx; p.extra[p.copies][1] = gy * 0.5f * tky;
                        p.number = Mix(p.number, bits(p.extra[p.copies][0], p.extra[p.copies][1]));
                        p.copies++;
                    }
                }
            for (int c = 0; c < p.copies; c++) {
                RECT a = it.ink;
                OffsetRect(&a, SpriteAt(it, p.ox + p.extra[c][0], it.inX), SpriteAt(it, p.oy + p.extra[c][1], it.inY));
                UnionRect(&p.area, &p.area, &a);
            }
        } else if (v.letter) {
            for (const uint8_t l : *v.letter) p.number = Mix(p.number, l);
            p.area = {(LONG)floorf(p.ox), (LONG)floorf(p.oy), (LONG)ceilf(p.ox + it.w * tkx) + 1, (LONG)ceilf(p.oy + it.h * tky) + 1};
        } else continue;
        // where texts touch, the later one is on top: their order counts
        RECT both;
        for (const Spot& o : spots) if (IntersectRect(&both, &o.area, &p.area)) p.number = Mix(p.number, o.number);
        rows(p.area.top, p.area.bottom, p.number);
        spots.push_back(p);
    }
    const Pointer& ptr = g_latchedPointer;
    const bool pointer = zoomed && ptr.w > 0;
    if (pointer) {
        uint64_t n = Mix(Mix(5, bits(ptr.x, ptr.y)), bits(kx, ky));
        for (size_t i = 0; i < ptr.px.size(); i++) n = Mix(n, ptr.on[i] ? palette[ptr.px[i]] & 0xFFFFFF : ~0u);
        rows((int)floorf(ptr.y * ky), (int)ceilf((ptr.y + ptr.h) * ky) + 1, n);
        any = true;
    }
    const int edge = std::max(1, (int)lroundf(ky));
    int lx = 0, ly = 0;
    if (labelA > 0) {
        g_label.Make(pct, std::max(8, (int)lroundf(22 * ky)));
        lx = cw - g_label.w - (int)lroundf(12 * kx); ly = (int)lroundf(8 * ky);
        rows(ly - edge, ly + g_label.h + edge, Mix(Mix(Mix(4, pct), bits(labelA, ky)), pair(lx, panelTop)));
        any = true;
    }
    draw.resize(now.size());
    for (int i = 0; i < (int)now.size(); i++) {
        draw[i] = now[i] != last[i];
        if (!draw[i]) continue;
        InterlockedIncrement(&g_bandsDrawn);
        const int a = i * kBand, b = std::min(ch, a + kBand);
        if (last[i]) memset(px.data() + (size_t)a * cw, 0, (size_t)(b - a) * cw * 4);
        if (!spans.empty() && spans.back().second == a) spans.back().second = b;
        else spans.push_back({a, b});
    }
    last.swap(now);
    y0 = spans.empty() ? 0 : spans.front().first;
    y1 = spans.empty() ? 0 : spans.back().second;
    if (y1 <= y0) return false;
    auto wanted = [&](int y) { return y >= 0 && y < ch && draw[y / kBand]; };

    for (const Box& o : boxes) {
        const int x1 = o.dx + o.r.right - o.r.left, y1b = o.dy + o.r.bottom - o.r.top;
        // every other game pixel black, as the game does it
        for (int y = o.dy; y < y1b; y++) {
            const int ty0 = std::max((int)lroundf(y * ky), 0), ty1 = std::min((int)lroundf((y + 1) * ky), panelTop);
            for (int ty = ty0; ty < ty1; ty++) {
                if (!wanted(ty)) continue;
                for (int x = o.dx + (~(o.dx + y) & 1); x < x1; x += 2) {
                    const int tx0 = std::max((int)lroundf(x * kx), 0), tx1 = std::min((int)lroundf((x + 1) * kx), cw);
                    for (int tx = tx0; tx < tx1; tx++) px[(size_t)ty * cw + tx] = 0xFF000000u;
                }
            }
        }
    }
    for (const Spot& p : spots) {
        const Visible& v = *p.v;
        Look& it = *v.look;
        if (g_hd && (it.sKx != p.tkx || it.sKy != p.tky)) RenderSprite(it, p.tkx, p.tky);   // shown twice, at two sizes
        const uint8_t* gone = v.gone ? v.gone->data() : nullptr;
        if (g_hd) {
            const uint32_t ink = it.d.blend ? it.d.blend & 0xFFFFFF : palette[it.d.ink & 255] & 0xFFFFFF;
            for (int copy = 0; copy < p.copies; copy++) {
                const float cx = p.ox + p.extra[copy][0], cy = p.oy + p.extra[copy][1];
                const int bx = SpriteAt(it, cx, it.inX), by = SpriteAt(it, cy, it.inY);
                for (int y = std::max<int>(it.ink.top, p.yLo - by); y < std::min<int>(it.ink.bottom, p.yHi - by); y++) {
                    if (!wanted(by + y)) continue;
                    const uint8_t* a = it.sprite.data() + (size_t)y * it.sw;
                    uint32_t* d = px.data() + (size_t)(by + y) * cw + bx;
                    const int gy = std::max(0, std::min(it.h - 1, (int)floorf((by + y - cy) / p.tky)));
                    for (int x = std::max<int>(it.ink.left, -bx); x < std::min<int>(it.ink.right, cw - bx); x++) {
                        if (!a[x]) continue;
                        // hidden where the game drew something over the text
                        if (gone && gone[(size_t)gy * it.w + std::max(0, std::min(it.w - 1, (int)floorf((bx + x - cx) / p.tkx)))]) continue;
                        BlendText(d[x], ink, a[x]);
                    }
                }
            }
        } else {
            // the game's own pixels, unscaled (zoom)
            const uint32_t c = 0xFF000000u | (palette[it.d.ink & 255] & 0xFFFFFF);
            for (int y = 0; y < it.h; y++) {
                const int ty0 = std::max((int)lroundf(p.oy + y * p.tky), p.yLo), ty1 = std::min({(int)lroundf(p.oy + (y + 1) * p.tky), p.yHi, ch});
                for (int x = 0; x < it.w; x++) {
                    const size_t i = (size_t)y * it.w + x;
                    if (!(*v.letter)[i] || (gone && gone[i])) continue;
                    const int tx0 = std::max((int)lroundf(p.ox + x * p.tkx), 0), tx1 = std::min((int)lroundf(p.ox + (x + 1) * p.tkx), cw);
                    for (int ty = ty0; ty < ty1; ty++) if (wanted(ty)) for (int tx = tx0; tx < tx1; tx++) px[(size_t)ty * cw + tx] = c;
                }
            }
        }
    }
    if (pointer)                                   // over the texts
        for (int y = 0; y < ptr.h; y++)
            for (int x = 0; x < ptr.w; x++) {
                const size_t i = (size_t)y * ptr.w + x;
                if (!ptr.on[i]) continue;
                const int tx0 = std::max((int)lroundf((ptr.x + x) * kx), 0), tx1 = std::min((int)lroundf((ptr.x + x + 1) * kx), cw);
                const int ty0 = std::max((int)lroundf((ptr.y + y) * ky), 0), ty1 = std::min((int)lroundf((ptr.y + y + 1) * ky), ch);
                for (int ty = ty0; ty < ty1; ty++) if (wanted(ty)) for (int tx = tx0; tx < tx1; tx++) px[(size_t)ty * cw + tx] = 0xFF000000u | (palette[ptr.px[i]] & 0xFFFFFF);
            }
    if (labelA > 0) {
        for (int pass = 0; pass < 2; pass++)   // dark outline, then white text
            for (int y = 0; y < g_label.h; y++)
                for (int x = 0; x < g_label.w; x++) {
                    int a = g_label.a[(size_t)y * g_label.w + x];
                    if (!a) continue;
                    if (pass == 0) {
                        for (int oy = -edge; oy <= edge; oy++) for (int ox = -edge; ox <= edge; ox++) {
                            int tx = lx + x + ox, ty = ly + y + oy;
                            if (tx >= 0 && tx < cw && ty < panelTop && wanted(ty)) Blend(px[(size_t)ty * cw + tx], 0x000000, (int)(a * labelA * 0.8f));
                        }
                    } else {
                        int tx = lx + x, ty = ly + y;
                        if (tx >= 0 && tx < cw && ty < panelTop && wanted(ty)) Blend(px[(size_t)ty * cw + tx], 0xFFFFFF, (int)(a * labelA));
                    }
                }
    }
    return true;
}

} // namespace swgbm

// For tools/test/fakegame.cpp: boxes (frame pixels) of the texts shown now.
extern "C" int WINAPI SwgbmTextShown(RECT* out, int max) { return swgbm::TextOverlay::Shown(out, max); }
// How often a band of 32 rows was drawn, and how often the image of a text was made, since the start.
extern "C" void WINAPI SwgbmTextWork(LONG* bands, LONG* images) { *bands = swgbm::g_bandsDrawn; *images = swgbm::g_imagesMade; }
