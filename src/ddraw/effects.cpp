// Smooth fog of war (see effects.h).
//
// The engine draws fogged sprites and terrain through its masked sprite blitter
// (THIS_COD 0x651bc0 in Clone Campaigns, 0x64ebc0 in the base game) with a
// black checkerboard pattern: pixel = (pixel & mask[row & 3]) | fill[row & 3],
// so half of every fogged pixel pair is simply black. The blitter is wrapped;
// a fogged draw (pattern enabled, black fill) writes the sprite's pixels darkened
// through a palette table (each colour -> the nearest palette colour to it at the
// fog brightness), the way later Genie games shade fog. Draw reads the sprite
// and does that in one pass. Sprites with player colours, shadows or outlines,
// and mirrored ones, take the long way through the engine's own blitter:
//   * a coverage pass draws the sprite with an all-marker pattern into a
//     scratch buffer (through the blitter's row table) to learn exactly
//     which pixels it covers;
//   * the real draw uses a keep-everything pattern, so the sprite or terrain
//     tile comes out with all its pixels;
//   * those pixels are darkened.
// Everything happens inside the 8-bit frame the engine draws, so partial
// redraws, scrolling and every copy to the screen keep working unchanged.
#include "effects.h"
#include "hook.h"
#include "ddraw_impl.h"
#include <algorithm>
#include <emmintrin.h>

namespace swgbm {
namespace {

bool g_enabled = false;
uint8_t g_shade = 94;                       // fog brightness (x/128)

// engine blitter state (THIS_DAT); offsets from its base (0x7a4000 CC, 0x7a2000 base game)
uint8_t*** g_rowTable = nullptr;            // +0x00: pointer to the destination's row pointers
uint32_t* g_regs = nullptr;                 // +0x60: masks [0..3], fills [4..7]
int32_t* g_clip = nullptr;                  // +0x80: ymin, ymax, xmin, xmax
struct Span { Span* next; uint32_t unused; int32_t min, max; };     // columns to draw in a row, left to right
Span*** g_spanTable = nullptr;              // +0x04: pointer to every row's first span
uint32_t* g_state = nullptr;                // all of it, for the numbers with no name here
bool g_fast = false;                        // Fixes.FastSprites: Draw for all sprites. Only 5-8 % faster than the
                                            // engine's blitter, which mostly waits for memory, so it is off.
bool g_check = false;                       // Debug.SpriteCheck: draw both ways and compare

typedef void(__cdecl* BlitFn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
BlitFn g_blit = nullptr;
const uint8_t kMarker = 48;                 // rare index; only used inside a coverage pass

std::vector<uint8_t> g_cover;           // coverage scratch (marker = covered)
constexpr size_t kBeside = 16;          // spare bytes before and after it
std::vector<uint8_t*> g_scratchRows;    // row table pointing into it

bool FogPattern() {
    bool fillBlack = !g_regs[4] && !g_regs[5] && !g_regs[6] && !g_regs[7];
    bool masked = (g_regs[0] & g_regs[1] & g_regs[2] & g_regs[3]) != 0xFFFFFFFFu;
    return fillBlack && masked && (g_regs[0] | g_regs[1] | g_regs[2] | g_regs[3]);
}

// darkening table for the current palette: index -> nearest palette colour to
// that colour times the fog brightness
uint8_t g_dark[256];
PALETTEENTRY g_darkPal[256];
bool g_darkValid = false;

void UpdateDarkTable() {
    DDPalette* pal = State().primaryPal;
    if (!pal) return;
    if (g_darkValid && memcmp(g_darkPal, pal->entries_, sizeof(g_darkPal)) == 0) return;
    memcpy(g_darkPal, pal->entries_, sizeof(g_darkPal));
    g_darkValid = true;
    for (int i = 0; i < 256; i++) {
        int r = g_darkPal[i].peRed * g_shade / 128, g = g_darkPal[i].peGreen * g_shade / 128, b = g_darkPal[i].peBlue * g_shade / 128;
        int best = i, bestD = INT_MAX;
        for (int j = 0; j < 256; j++) {
            int dr = g_darkPal[j].peRed - r, dg = g_darkPal[j].peGreen - g, db = g_darkPal[j].peBlue - b;
            int d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
            if (d < bestD) { bestD = d; best = j; }
        }
        g_dark[i] = (uint8_t)best;
    }
}

inline void Darken(uint8_t* d, const uint8_t* s, int n) {
    for (; n >= 4; n -= 4, d += 4, s += 4) {
        const uint32_t v = g_dark[s[0]] | g_dark[s[1]] << 8 | g_dark[s[2]] << 16 | (uint32_t)g_dark[s[3]] << 24;
        memcpy(d, &v, 4);
    }
    for (int i = 0; i < n; i++) d[i] = g_dark[s[i]];
}

// n > 0; the two never overlap.
inline void Copy(uint8_t* d, const uint8_t* s, int n) {
    if (n >= 16) {
        for (int i = 0; i + 16 <= n; i += 16) _mm_storeu_si128((__m128i*)(d + i), _mm_loadu_si128((const __m128i*)(s + i)));
        _mm_storeu_si128((__m128i*)(d + n - 16), _mm_loadu_si128((const __m128i*)(s + n - 16)));
    } else if (n >= 8) {
        const __m128i a = _mm_loadl_epi64((const __m128i*)s), b = _mm_loadl_epi64((const __m128i*)(s + n - 8));
        _mm_storel_epi64((__m128i*)d, a); _mm_storel_epi64((__m128i*)(d + n - 8), b);
    } else if (n >= 4) {
        uint32_t a, b;
        memcpy(&a, s, 4); memcpy(&b, s + n - 4, 4);
        memcpy(d, &a, 4); memcpy(d + n - 4, &b, 4);
    } else for (int i = 0; i < n; i++) d[i] = s[i];
}

// Reads a sprite and draws it, as the engine's blitter does (0x651bc0). Each row
// is a list of commands: the low four bits say what, the rest (or the next byte)
// how many pixels.
//   Plain:   as it is
//   Dark:    fogged, darkened
//   Pattern: fogged, with the engine's checkerboard
// false: something it does not draw. What it has drawn by then does no harm: the
// caller draws the whole sprite the engine's way. Shadows (they change the
// picture under them) would, so Plain never gives up after one.
enum class How { Plain, Dark, Pattern };
template <How how>
bool Draw(const uint8_t* base, int x, int y, int w, int h, uint32_t commands, uint32_t edges, uint32_t flags) {
    if (flags & 2) return false;                                      // mirrored
    int skip = 0;
    if (y < g_clip[0]) {
        if (g_clip[0]) return false;                                  // the engine draws at row 0 then
        skip = -y; y = 0;
    }
    enum { kAhead = 6 };
    const uint32_t player = g_state[0x58 / 4], before = g_state[0x40 / 4];
    const uint32_t line1 = g_state[0x94 / 4], line2 = g_state[0x98 / 4], lines = g_state[0x9C / 4];
    const uint8_t* shadow = (const uint8_t*)(uintptr_t)g_state[0x1C / 4];
    auto even = [](uint32_t v) { return v == (v & 255) * 0x01010101u; };
    if (how == How::Plain) {
        if (!even(player) || !even(before) || !even(line1) || !even(line2)) return false;
        // numbers the engine leaves behind for the next draw
        g_state[0x30 / 4] = 0; g_state[0x2C / 4] = 0xFFFFFFFFu; g_state[0x34 / 4] = before; g_state[0x48 / 4] = 0;
    }
    const int rowsEnd = std::min(y + h - skip, g_clip[1] + 1);
    uint8_t** rows = *g_rowTable;
    Span** spans = *g_spanTable;
    const uint32_t* cmd = (const uint32_t*)(base + commands) + skip;
    const uint16_t* edge = (const uint16_t*)(base + edges) + skip * 2;
    for (; y < rowsEnd; y++, cmd++, edge += 2) {
        if (y + kAhead < rowsEnd) {                                   // most of the time is waiting for memory
            _mm_prefetch((const char*)spans[y + kAhead], _MM_HINT_T0);
            _mm_prefetch((const char*)base + cmd[kAhead], _MM_HINT_T0);
            _mm_prefetch((const char*)rows[y + kAhead] + x + w / 2, _MM_HINT_T0);
        }
        const Span* n = spans[y];
        if (!n) continue;                                             // nothing to draw in this row
        g_state[0x40 / 4] = player;                                   // the fill with player colour uses the one of the draw before
        if (edge[0] & 0x8000) continue;                               // an empty row
        int at = x + edge[0];
        const int right = x + w - 1 - edge[1];
        while (n && right >= n->min && at > n->max) n = n->next;
        if (!n || right < n->min) continue;
        uint8_t* row = rows[y];
        const uint8_t *mask = (const uint8_t*)&g_regs[y & 3], *black = (const uint8_t*)&g_regs[4 + (y & 3)];
        const uint8_t* p = base + *cmd;
        // Ground tiles: one run of pixels from edge to edge.
        if (how != How::Pattern) {
            const bool wide = (*p & 15) == 2;
            const int len = wide ? (*p & 0xF0) << 4 | p[1] : *p >> 2;
            if ((wide || !(*p & 3)) && at + len - 1 == right) {
                const uint8_t* q = p + 1 + wide - at;
                do {
                    const int a = std::max(at, (int)n->min), count = std::min(right, (int)n->max) - a + 1;
                    if (how == How::Dark) Darken(row + a, q + a, count); else Copy(row + a, q + a, count);
                    n = n->next;
                } while (n && n->min <= right);
                continue;
            }
        }
        for (;;) {
            const uint8_t c = *p++;
            enum { Pixels, Fill, Player, Shadow } what = Fill;
            int len;
            const uint8_t* from = nullptr;
            uint8_t colour = 0;
            switch (c & 15) {
            case 0: case 4: case 8: case 12: len = c >> 2; what = Pixels; from = p; p += len; break;
            case 2: len = (c & 0xF0) << 4 | *p++; what = Pixels; from = p; p += len; break;
            case 1: case 5: case 9: case 13: at += c >> 2; continue;
            case 3: at += (c & 0xF0) << 4 | *p++; continue;
            case 7: len = c >> 4 ? c >> 4 : *p++; colour = *p++; break;
            case 15: goto nextRow;
            default:
                if (how != How::Plain) return false;
                switch (c & 15) {
                case 6: len = c >> 4 ? c >> 4 : *p++; what = Player; from = p; p += len; break;
                case 10: len = c >> 4 ? c >> 4 : *p++; colour = *p++ | (uint8_t)before; break;
                case 11: len = c >> 4 ? c >> 4 : *p++; what = Shadow; break;
                default: {   // 14: outlines (of selected units and buildings)
                    const int kind = c >> 4;
                    if (kind < 4 || kind > 7) { if (!kind) continue; return false; }
                    len = kind & 1 ? *p++ : 1;
                    if (!(lines & (kind < 6 ? 1 : 2))) { at += len; continue; }
                    colour = (uint8_t)(kind < 6 ? line1 : line2);
                } }
            }
            const int last = at + len - 1;
            while (n->max < at) if (!(n = n->next)) goto nextRow;
            for (const Span* s = n; s && s->min <= last; s = s->next) {
                const int a = std::max(at, (int)s->min), count = std::min(last, (int)s->max) - a + 1;
                uint8_t* d = row + a;
                const uint8_t* q = from + (a - at);
                if (how == How::Pattern) {
                    for (int i = 0; i < count; i++) { const size_t k = (size_t)(d + i) & 3; d[i] = ((what == Pixels ? q[i] : colour) & mask[k]) | black[k]; }
                } else if (what == Pixels) { if (how == How::Dark) Darken(d, q, count); else Copy(d, q, count); }
                else if (what == Fill) { if (count > 0) memset(d, how == How::Dark ? g_dark[colour] : colour, count); }
                else if (what == Player) for (int i = 0; i < count; i++) d[i] = q[i] | (uint8_t)player;
                else for (int i = 0; i < count; i++) d[i] = shadow[d[i]];
            }
            at = last + 1;
        }
    nextRow:;
    }
    return true;
}

void FogBlitLong(uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    // Rows are clipped to [ymin,ymax]. Columns are not: the blitter clips them
    // with a list of spans per row and only skips sprites outside [xmin,xmax].
    // When the camera moves two ways at once, a tile in the corner has spans of
    // both new strips, but xmin..xmax of the second one only. Clipped here too,
    // the rest of the tile stayed bright and other pixels were darkened twice.
    int x0 = (int)x, x1 = (int)x + (int)w - 1;
    int y0 = std::max<int>((int)y, g_clip[0]), y1 = std::min<int>((int)y + (int)h - 1, g_clip[1]);
    uint8_t** rows = *g_rowTable;
    if (x1 < x0 || x1 < g_clip[2] || x0 > g_clip[3] || y1 < y0 || !rows || !g_darkValid) { g_blit(a1, x, y, w, h, a6, a7, flags); return; }
    // Coverage pass into a scratch buffer: the blitter finds each destination
    // row through the row table (*g_rowTable), so pointing that table at
    // scratch rows makes it draw there. Scratch starts as 0 and the sprite is
    // drawn with an all-marker pattern: marker = a pixel the sprite covers.
    // The real surface is never touched by this pass.
    int rw = x1 - x0 + 1, rh = y1 - y0 + 1;
    // The blitter takes four bytes at once, so it also reads up to three beside a row and
    // writes them back: room for that on both sides.
    if (g_cover.size() < (size_t)rw * rh + 2 * kBeside) g_cover.resize((size_t)rw * rh + 2 * kBeside);
    uint8_t* const cover = g_cover.data() + kBeside;
    memset(cover, 0, (size_t)rw * rh);
    if ((int)g_scratchRows.size() <= y1) g_scratchRows.resize((size_t)y1 + 1);
    for (int yy = 0; yy < rh; yy++) g_scratchRows[y0 + yy] = cover + (size_t)yy * rw - x0;
    uint32_t saved[8];
    memcpy(saved, g_regs, sizeof(saved));
    for (int i = 0; i < 4; i++) { g_regs[i] = 0; g_regs[4 + i] = kMarker * 0x01010101u; }
    *g_rowTable = g_scratchRows.data();
    g_blit(a1, x, y, w, h, a6, a7, flags);
    *g_rowTable = rows;
    // the real draw with all the sprite's pixels, then those pixels darkened
    for (int i = 0; i < 4; i++) { g_regs[i] = 0xFFFFFFFFu; g_regs[4 + i] = 0; }
    g_blit(a1, x, y, w, h, a6, a7, flags);
    memcpy(g_regs, saved, sizeof(saved));
    for (int yy = 0; yy < rh; yy++) {
        uint8_t* row = rows[y0 + yy] + x0;
        const uint8_t* cv = cover + (size_t)yy * rw;
        int xx = 0;
        while (xx < rw) {
            uint32_t four; memcpy(&four, cv + xx, 4);          // 4 coverage bytes at once (kBeside)
            if (!four) { xx += 4; continue; }
            int e = std::min(rw, xx + 4);
            for (; xx < e; xx++) if (cv[xx] == kMarker) row[xx] = g_dark[row[xx]];
        }
    }
}

// The engine's way: smooth fog through the long one, else its blitter as it is.
void Original(How how, uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    if (how == How::Dark) FogBlitLong(a1, x, y, w, h, a6, a7, flags); else g_blit(a1, x, y, w, h, a6, a7, flags);
}

bool Fast(How how, uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    auto draw = how == How::Plain ? &Draw<How::Plain> : how == How::Dark ? &Draw<How::Dark> : &Draw<How::Pattern>;
    return draw((const uint8_t*)(uintptr_t)a1, (int)x, (int)y, (int)w, (int)h, a6, a7, flags);
}

// Both ways on the same picture; they must give the same, and leave the same
// numbers behind.
void Check(How how, uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    static std::vector<uint8_t> before, fast;
    static DWORD last = GetTickCount();
    static uint32_t drawn[3], slow[3], wrong[3];
    uint8_t** rows = *g_rowTable;
    const int k = (int)how, pitch = abs((int)(rows[1] - rows[0]));
    const int x0 = std::max<int>((int)x, 0), n = std::min<int>((int)x + (int)w, pitch) - x0;
    const int y0 = std::max<int>((int)y, g_clip[0]), y1 = std::min<int>((int)y + (int)h - 1, g_clip[1]);
    if (n <= 0 || y1 < y0) { Original(how, a1, x, y, w, h, a6, a7, flags); return; }
    before.resize((size_t)n * (y1 - y0 + 1)); fast.resize(before.size());
    uint32_t state[64], after[64];
    memcpy(state, g_state, sizeof(state));
    for (int r = y0; r <= y1; r++) memcpy(&before[(size_t)(r - y0) * n], rows[r] + x0, n);
    const bool ok = Fast(how, a1, x, y, w, h, a6, a7, flags);
    memcpy(after, g_state, sizeof(after));
    for (int r = y0; r <= y1; r++) {
        memcpy(&fast[(size_t)(r - y0) * n], rows[r] + x0, n);
        memcpy(rows[r] + x0, &before[(size_t)(r - y0) * n], n);
    }
    memcpy(g_state, state, sizeof(state));
    Original(how, a1, x, y, w, h, a6, a7, flags);
    drawn[k]++; slow[k] += !ok;
    if (ok) {
        bool same = after[0x40 / 4] == g_state[0x40 / 4];
        if (how == How::Plain) for (int i : {0x2C, 0x30, 0x34, 0x48}) same = same && after[i / 4] == g_state[i / 4];
        for (int r = y0; r <= y1 && same; r++) same = !memcmp(&fast[(size_t)(r - y0) * n], rows[r] + x0, n);
        wrong[k] += !same;
    }
    if (GetTickCount() - last > 1000) {
        last = GetTickCount();
        LOG("sprite check: plain %u (%u by the engine), dark %u (%u), pattern %u (%u), %u different", drawn[0], slow[0], drawn[1], slow[1], drawn[2], slow[2], wrong[0] + wrong[1] + wrong[2]);
    }
}

// A shadow that starts behind one span, covers the next one and goes on after it,
// drawn by the engine: every pixel must be darkened once (see FixShadows). Both ways,
// as the mirrored one has its own code.
void CheckShadows() {
    uint32_t saved[64];
    memcpy(saved, g_state, sizeof(saved));
    Span spans[3] = {{&spans[1], 0, 0, 9}, {&spans[2], (uint32_t)(uintptr_t)&spans[0], 20, 29}, {nullptr, (uint32_t)(uintptr_t)&spans[1], 40, 49}};
    Span *first = &spans[0], *last = &spans[2];
    uint8_t shadow[256], pixels[64], *row = pixels;
    for (int i = 0; i < 256; i++) shadow[i] = (uint8_t)(i + 1);
    g_state[0] = (uint32_t)(uintptr_t)&row; g_state[0x04 / 4] = (uint32_t)(uintptr_t)&first; g_state[0x08 / 4] = (uint32_t)(uintptr_t)&last;
    g_state[0x1C / 4] = (uint32_t)(uintptr_t)shadow;
    g_clip[0] = g_clip[1] = g_clip[2] = 0; g_clip[3] = 63;
    int wrong = 0;
    for (int mirrored : {0, 1}) {
        // the place of the commands, empty edges, then: skip to x 15 (mirrored: 35), a shadow 30 long, end
        struct { uint32_t commands; uint16_t edges[2]; uint8_t row[8]; } sprite = {8, {0, 0}, {(uint8_t)((mirrored ? 28 : 15) << 2 | 1), 0x0B, 30, 0x0F}};
        memset(pixels, 1, sizeof(pixels));
        g_blit((uint32_t)(uintptr_t)&sprite, 0, 0, 64, 1, 0, 4, mirrored * 2);
        for (int x = 0; x < 64; x++) {
            const bool in = mirrored ? x >= 6 && x <= 35 : x >= 15 && x <= 44, shown = x <= 9 || (x >= 20 && x <= 29) || (x >= 40 && x <= 49);
            wrong += pixels[x] != (in && shown ? 2 : 1);
        }
    }
    memcpy(g_state, saved, sizeof(saved));
    LOG("shadow check: %d wrong", wrong);
}

void __cdecl BlitHook(uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    const int right = (int)x + (int)w - 1;
    if (!*g_rowTable || !*g_spanTable || right < g_clip[2] || (int)x > g_clip[3]) { g_blit(a1, x, y, w, h, a6, a7, flags); return; }   // draws nothing
    How how = flags & 1 ? How::Pattern : How::Plain;
    if (g_enabled && (flags & 1) && FogPattern()) {
        UpdateDarkTable();
        if (g_darkValid) how = How::Dark;
    }
    if (g_check) { static bool once = (CheckShadows(), true); (void)once; Check(how, a1, x, y, w, h, a6, a7, flags); return; }
    if (!(g_fast || how == How::Dark) || !Fast(how, a1, x, y, w, h, a6, a7, flags)) Original(how, a1, x, y, w, h, a6, a7, flags);
}

} // namespace

// When only parts of the picture are drawn again, a shadow could get dark spots. In a
// row with several spans, a run of pixels that starts behind the current span (+3Ch
// in the state) looks for its span further on, but does not store it. If the run is
// longer than that one, the engine starts over with the span after the stored one,
// which is the same again. That does not matter for pixels, but a shadow is drawn
// twice there. Both copies of the code (the second is for mirrored sprites) now store
// the span, right before "mov [state+44h], start over".
static void FixShadows(uintptr_t blitter, uintptr_t blitState) {
    int n = 0;
    for (uintptr_t at : {blitter + 0x5D6, blitter + 0x1336}) {
        const uint32_t next = (uint32_t)blitState + 0x44, span = (uint32_t)blitState + 0x3C;
        uint8_t was[6] = {0xC7, 0x05};
        memcpy(was + 2, &next, 4);
        if (!PatchCheck(at, was, sizeof(was))) continue;
        Cave c;
        c.raw({0x89, 0x1D}); c.u32(span);                                // mov [state+3Ch],ebx
        c.copy(at, 10);
        c.jmp(at + 10);
        n += c.From(at, 10);
    }
    LOG("shadows: %d of 2 places patched", n);
    Patched("shadows", n == 2);
}

void Effects::InstallEngineHooks(uintptr_t blitter, uintptr_t blitState) {
    FixShadows(blitter, blitState);
    g_enabled = CfgBool("Enhancements", "SmoothFog", false);
    g_fast = CfgBool("Fixes", "FastSprites", false);
    g_check = CfgBool("Debug", "SpriteCheck", false);
    if (!g_enabled && !g_fast && !g_check) return;
    int pct = std::clamp(CfgInt("Enhancements", "FogBrightness", 73), 30, 100);
    g_shade = (uint8_t)(pct * 128 / 100);
    g_state = (uint32_t*)blitState;
    g_rowTable = (uint8_t***)blitState;
    g_spanTable = (Span***)(blitState + 4);
    g_regs = (uint32_t*)(blitState + 0x60);
    g_clip = (int32_t*)(blitState + 0x80);
    static const uint8_t prologue[] = {0x55, 0x8B, 0xEC, 0x53, 0x56};   // push ebp; mov ebp,esp; push ebx; push esi
    g_blit = (BlitFn)HookFunction(blitter, prologue, sizeof(prologue), (void*)&BlitHook);
    const bool ok = Patched("sprites", g_blit);
    LOG("sprites: %s, smooth fog %s (brightness %d%%)", ok ? "blitter hooked" : "engine code not recognised - left alone", ok && g_enabled ? "on" : "off", pct);
    if (!ok) g_enabled = false;
}

bool Effects::Enabled() { return g_enabled; }

} // namespace swgbm
