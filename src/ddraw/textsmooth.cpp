#include "textsmooth.h"
#include "ddraw_impl.h"
#include <algorithm>
#include <climits>
#include <stddef.h>

namespace swgbm {
namespace {

// ---------------------------------------------------------------- colours
// The nearest of the 256 colours, looked up by 5 bits of red, green and blue.
struct Colours {
    RGBQUAD pal[256] = {};
    int key = -1;                    // never chosen: transparent in a copy
    std::vector<int16_t> near_;      // -1: not looked up yet
    void Use(const DDSurface* s, int corner) {
        const DDPalette* p = s->pal_ ? s->pal_ : State().primaryPal;
        // The scores are drawn into small pictures before the game says which of
        // their colours is transparent: until the first copy, the one they are filled with.
        const DDSurface* screen = State().primary;
        const bool small = screen && (s->w_ < screen->w_ || s->h_ < screen->h_);
        const int k = s->copiedKey_ >= -1 ? s->copiedKey_ : s->hasSrcKey_ ? (int)s->srcKeyLo_ : small ? corner : -1;
        if (!near_.empty() && k == key && (!p || !memcmp(pal, p->rgbq_, sizeof(pal)))) return;
        if (p) memcpy(pal, p->rgbq_, sizeof(pal));
        key = k;
        near_.assign(1 << 15, -1);
    }
    static int Apart(int r, int g, int b, const RGBQUAD& c) {
        r -= c.rgbRed; g -= c.rgbGreen; b -= c.rgbBlue;
        return 3 * r * r + 4 * g * g + 2 * b * b;
    }
    uint8_t Mix(uint8_t under, uint8_t ink, int a, bool letter) {
        const RGBQUAD &u = pal[under], &i = pal[ink];
        // Nothing between them (a palette still black, before a screen fades in).
        if (Apart(u.rgbRed, u.rgbGreen, u.rgbBlue, i) < 900) return letter ? ink : under;
        const int r = (u.rgbRed * (255 - a) + i.rgbRed * a) / 255, g = (u.rgbGreen * (255 - a) + i.rgbGreen * a) / 255,
                  b = (u.rgbBlue * (255 - a) + i.rgbBlue * a) / 255;
        int16_t& n = near_[(size_t)(r >> 3) << 10 | (g >> 3) << 5 | b >> 3];
        if (n < 0) {
            int best = INT_MAX;
            for (int c = 0; c < 256; c++) {
                if (c == key) continue;
                const int e = Apart(r, g, b, pal[c]);
                if (e < best) { best = e; n = (int16_t)c; }
            }
        }
        return (uint8_t)n;
    }
} g_colours;

// ---------------------------------------------------------------- letters
struct Canvas {
    HDC dc = nullptr; HBITMAP bmp = nullptr; uint32_t* bits = nullptr; int w = 0, h = 0;
    bool Ensure(int nw, int nh) {
        if (bits && nw <= w && nh <= h) return true;
        if (!dc && !(dc = CreateCompatibleDC(nullptr))) return false;
        w = std::max(nw, w); h = std::max(nh, h);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!b) { bits = nullptr; return false; }
        SelectObject(dc, b);
        if (bmp) DeleteObject(bmp);
        bmp = b;
        return true;
    }
} g_canvas;

HFONT Font(const LOGFONTW& like) {      // the few fonts the game uses, kept
    static std::vector<std::pair<LOGFONTW, HFONT>> fonts;
    for (auto& f : fonts) if (!memcmp(&f.first, &like, sizeof(like))) return f.second;
    if (fonts.size() >= 32) { for (auto& f : fonts) DeleteObject(f.second); fonts.clear(); }
    LOGFONTW lf = like;
    // Plain smoothing leaves small sizes of Arial as they are (the font asks for
    // that); ClearType does not. Its three colours are averaged to grey below.
    lf.lfQuality = CLEARTYPE_QUALITY;
    HFONT f = CreateFontIndirectW(&lf);
    if (f) fonts.push_back({like, f});
    return f;
}

bool Letters(const TextOverlay::Draw& d, int x, int y, int w, int h, std::vector<uint8_t>& cover) {
    HFONT font = Font(d.font);
    if (!font || !g_canvas.Ensure(w, h)) return false;
    HDC dc = g_canvas.dc;
    HGDIOBJ old = SelectObject(dc, font);
    for (int r = 0; r < h; r++) memset(g_canvas.bits + (size_t)r * g_canvas.w, 0, (size_t)w * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetTextAlign(dc, d.align & ~TA_UPDATECP);
    for (const TextOverlay::Line& l : d.lines) {
        RECT clip = l.clip;
        OffsetRect(&clip, -x, -y);
        // every letter where the game's own draw had it
        ExtTextOutW(dc, l.x - x, l.y - y, l.opts, l.opts & ETO_CLIPPED ? &clip : nullptr, l.text.data(), (UINT)l.text.size(), l.adv.data());
    }
    GdiFlush();
    SelectObject(dc, old);
    int most = 0;
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++) {
            const uint32_t v = g_canvas.bits[(size_t)r * g_canvas.w + c];
            const int a = ((v & 255) + (v >> 8 & 255) + (v >> 16 & 255)) / 3;
            cover[(size_t)r * w + c] = (uint8_t)std::min(255, a * 5 / 4);   // thin strokes are pale otherwise
            most = std::max(most, a);
        }
    return most > 0;
}

// ---------------------------------------------------------------- the last draws
// Many texts are drawn again in every frame over themselves. Mixed into what is
// there, their soft edges would get harder each time, so the picture under them
// is kept. A pixel that is no longer as it was drawn is simply taken as it is.
// live: pixels no text that was drawn again since has taken over. With them, a
// text's shadow and the text can be drawn again in turn, each knowing which of its
// pixels the other is on top of.
struct Drawn { const DDSurface* s; int x, y, w, h; uint64_t sig; std::vector<uint8_t> under, after, cover, live; };
std::vector<Drawn> g_drawn;            // oldest first

uint64_t Signature(const TextOverlay::Draw& d, int x, int y, int w, int h) {
    uint64_t v = 14695981039346656037ull;
    auto add = [&](const void* p, size_t n) { for (size_t i = 0; i < n; i++) v = (v ^ ((const uint8_t*)p)[i]) * 1099511628211ull; };
    const int head[] = {x, y, w, h, (int)d.align, d.charExtra};   // not the colour: a button lights up
    add(head, sizeof(head));
    add(&d.font, offsetof(LOGFONTW, lfFaceName));
    add(d.font.lfFaceName, wcsnlen(d.font.lfFaceName, LF_FACESIZE) * sizeof(wchar_t));
    for (const auto& l : d.lines) {
        const int at[] = {l.x, l.y, (int)l.opts, (int)l.text.size()};
        add(at, sizeof(at));
        if (l.opts & ETO_CLIPPED) add(&l.clip, sizeof(l.clip));
        add(l.text.data(), l.text.size() * sizeof(wchar_t));
    }
    return v;
}
} // namespace

void TextSmooth::Compose(DDSurface* s, int x, int y, int w, int h, std::vector<uint8_t>& now, const std::vector<uint8_t>& letters,
                         const TextOverlay::Draw& d, std::vector<uint8_t>& after, std::vector<uint8_t>& cover) {
    const size_t n = (size_t)w * h;
    const uint64_t sig = Signature(d, x, y, w, h);
    const uint8_t ink = (uint8_t)d.ink;
    static std::vector<uint8_t> under, mineLive;
    mineLive.clear();
    under = now;
    size_t mine = 0;
    while (mine < g_drawn.size() && (g_drawn[mine].s != s || g_drawn[mine].sig != sig)) mine++;
    if (mine < g_drawn.size()) {
        const std::vector<uint8_t>& live = mineLive = g_drawn[mine].live;
        // newest first: what was drawn over this text since comes off too
        auto takeOff = [&](const Drawn& o) {
            for (int yy = std::max(y, o.y); yy < std::min(y + h, o.y + o.h); yy++)
                for (int xx = std::max(x, o.x); xx < std::min(x + w, o.x + o.w); xx++) {
                    const size_t i = (size_t)(yy - y) * w + (xx - x), j = (size_t)(yy - o.y) * o.w + (xx - o.x);
                    if (live[i] && o.live[j] && under[i] == o.after[j]) under[i] = o.under[j];
                }
        };
        for (size_t k = g_drawn.size(); --k > mine;) if (g_drawn[k].s == s) takeOff(g_drawn[k]);
        const Drawn& o = g_drawn[mine];
        size_t all = 0, there = 0;
        for (size_t i = 0; i < n; i++) if (live[i] && o.after[i] != o.under[i]) { all++; there += under[i] == o.after[i]; }
        if (there * 2 < all) under = now;                        // erased since: a new picture
        else takeOff(o);
        cover = std::move(g_drawn[mine].cover);
        g_drawn.erase(g_drawn.begin() + mine);
    } else {
        cover.assign(n, 0);
        if (!Letters(d, x, y, w, h, cover)) for (size_t i = 0; i < n; i++) cover[i] = letters[i] ? 255 : 0;
    }
    Drawn o = {s, x, y, w, h, sig, {}, {}, cover, {}};
    after = now;
    EnterCriticalSection(&State().lock);          // the palette
    g_colours.Use(s, s->bits_[0]);
    for (size_t i = 0; i < n; i++) {
        int a = cover[i];
        // Over the transparent colour of a picture that is copied later there is
        // nothing to mix with: the game's own letter.
        if (under[i] == g_colours.key) a = letters[i] ? 255 : 0;
        else if (a >= 250) a = 255;
        cover[i] = (uint8_t)a;
        if (!a) continue;
        now[i] = under[i];
        after[i] = a == 255 ? ink : g_colours.Mix(under[i], ink, a, letters[i] != 0);
    }
    LeaveCriticalSection(&State().lock);
    o.under = now; o.after = after; o.live = cover;
    for (size_t k = mine; k < g_drawn.size(); k++) {              // what came off above is gone there
        Drawn& p = g_drawn[k];
        if (p.s != s) continue;
        for (int yy = std::max(y, p.y); yy < std::min(y + h, p.y + p.h); yy++)
            for (int xx = std::max(x, p.x); xx < std::min(x + w, p.x + p.w); xx++)
                if (cover[(size_t)(yy - y) * w + (xx - x)] && mineLive[(size_t)(yy - y) * w + (xx - x)]) p.live[(size_t)(yy - p.y) * p.w + (xx - p.x)] = 0;
    }
    if (g_drawn.size() >= 400) g_drawn.erase(g_drawn.begin(), g_drawn.begin() + 100);
    g_drawn.push_back(std::move(o));
}

void TextSmooth::Forget(const DDSurface* s) {
    g_drawn.erase(std::remove_if(g_drawn.begin(), g_drawn.end(), [&](const Drawn& o) { return o.s == s; }), g_drawn.end());
}

} // namespace swgbm
