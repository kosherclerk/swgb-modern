// Smooth fog of war (see effects.h).
//
// The engine draws fogged sprites and terrain through its masked sprite blitter
// (THIS_COD 0x651bc0 in Clone Campaigns, 0x64ebc0 in the base game) with a
// black checkerboard pattern: pixel = (pixel & mask[row & 3]) | fill[row & 3],
// so half of every fogged pixel pair is simply black. The blitter is wrapped;
// a fogged draw (pattern enabled, black fill) writes the sprite's pixels darkened
// through a palette table (each colour -> the nearest palette colour to it at the
// fog brightness), the way later Genie games shade fog. FogBlit reads the sprite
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
bool g_check = false;                       // Debug.FogCheck: draw both ways and compare
uint32_t g_fast, g_slow, g_wrong;           // for the check's log line

typedef void(__cdecl* BlitFn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
BlitFn g_blit = nullptr;
const uint8_t kMarker = 48;                 // rare index; only used inside a coverage pass

std::vector<uint8_t> g_cover;           // coverage scratch (marker = covered)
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

// The sprite's pixels, darkened. A row is a list of commands: copy, skip, fill,
// end (0x651bc0). false: a command this doesn't know; what is drawn by then is
// drawn again by the long way.
bool FogBlit(const uint8_t* base, int x, int y, int w, int h, uint32_t commands, uint32_t edges, uint32_t flags) {
    if (flags & 2) return false;                                      // mirrored
    int skip = 0;
    if (y < g_clip[0]) {
        if (g_clip[0]) return false;                                  // the engine draws at row 0 then
        skip = -y; y = 0;
    }
    const int rowsEnd = std::min(y + h - skip, g_clip[1] + 1);
    uint8_t** rows = *g_rowTable;
    Span** spans = *g_spanTable;
    const uint32_t* cmd = (const uint32_t*)(base + commands) + skip;
    const uint16_t* edge = (const uint16_t*)(base + edges) + skip * 2;
    for (; y < rowsEnd; y++, cmd++, edge += 2) {
        const Span* n = spans[y];
        if (!n || (edge[0] & 0x8000)) continue;                       // nothing to draw in this row, or an empty one
        int at = x + edge[0];
        const int right = x + w - 1 - edge[1];
        while (n && right >= n->min && at > n->max) n = n->next;
        if (!n || right < n->min) continue;
        uint8_t* row = rows[y];
        const uint8_t* p = base + *cmd;
        for (;;) {
            const uint8_t c = *p++;
            int len;
            const uint8_t* from = nullptr;
            uint8_t fill = 0;
            switch (c & 15) {
            case 0: case 4: case 8: case 12: len = c >> 2; from = p; p += len; break;
            case 2: len = (c & 0xF0) << 4 | *p++; from = p; p += len; break;
            case 1: case 5: case 9: case 13: at += c >> 2; continue;
            case 3: at += (c & 0xF0) << 4 | *p++; continue;
            case 7: len = c >> 4 ? c >> 4 : *p++; fill = g_dark[*p++]; break;
            case 15: goto nextRow;
            default: return false;
            }
            const int last = at + len - 1;
            while (n->max < at) if (!(n = n->next)) goto nextRow;
            for (const Span* s = n; s && s->min <= last; s = s->next) {
                const int a = std::max(at, (int)s->min), b = std::min(last, (int)s->max);
                if (from) Darken(row + a, from + (a - at), b - a + 1);
                else memset(row + a, fill, b - a + 1);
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
    if (g_cover.size() < (size_t)rw * rh + 4) g_cover.resize((size_t)rw * rh + 4);
    memset(g_cover.data(), 0, (size_t)rw * rh);
    if ((int)g_scratchRows.size() <= y1) g_scratchRows.resize((size_t)y1 + 1);
    for (int yy = 0; yy < rh; yy++) g_scratchRows[y0 + yy] = g_cover.data() + (size_t)yy * rw - x0;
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
        const uint8_t* cv = &g_cover[(size_t)yy * rw];
        int xx = 0;
        while (xx < rw) {
            uint32_t four; memcpy(&four, cv + xx, 4);          // 4 coverage bytes at once (buffer has 4 spare)
            if (!four) { xx += 4; continue; }
            int e = std::min(rw, xx + 4);
            for (; xx < e; xx++) if (cv[xx] == kMarker) row[xx] = g_dark[row[xx]];
        }
    }
}

// Both ways on the same picture; they must give the same.
void Check(uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    static std::vector<uint8_t> before, fast;
    static DWORD last = GetTickCount();
    const int x0 = std::max<int>((int)x, g_clip[2]), n = std::min<int>((int)x + (int)w - 1, g_clip[3]) - x0 + 1;
    const int y0 = std::max<int>((int)y, g_clip[0]), y1 = std::min<int>((int)y + (int)h - 1, g_clip[1]);
    uint8_t** rows = *g_rowTable;
    if (n <= 0 || y1 < y0) return;
    before.resize((size_t)n * (y1 - y0 + 1)); fast.resize(before.size());
    for (int r = y0; r <= y1; r++) memcpy(&before[(size_t)(r - y0) * n], rows[r] + x0, n);
    if (FogBlit((const uint8_t*)a1, (int)x, (int)y, (int)w, (int)h, a6, a7, flags)) {
        g_fast++;
        for (int r = y0; r <= y1; r++) {
            memcpy(&fast[(size_t)(r - y0) * n], rows[r] + x0, n);
            memcpy(rows[r] + x0, &before[(size_t)(r - y0) * n], n);
        }
        FogBlitLong(a1, x, y, w, h, a6, a7, flags);
        for (int r = y0; r <= y1; r++) if (memcmp(&fast[(size_t)(r - y0) * n], rows[r] + x0, n)) { g_wrong++; break; }
    } else { g_slow++; FogBlitLong(a1, x, y, w, h, a6, a7, flags); }
    if (GetTickCount() - last > 1000) { last = GetTickCount(); LOG("fog check: %u sprites, %u the long way, %u different", g_fast, g_slow, g_wrong); }
}

void __cdecl BlitHook(uint32_t a1, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a6, uint32_t a7, uint32_t flags) {
    if (!(flags & 1) || !FogPattern()) { g_blit(a1, x, y, w, h, a6, a7, flags); return; }
    UpdateDarkTable();
    const int left = (int)x, right = left + (int)w - 1;
    if (!g_darkValid || !*g_rowTable || right < g_clip[2] || left > g_clip[3]) { g_blit(a1, x, y, w, h, a6, a7, flags); return; }
    if (g_check) { Check(a1, x, y, w, h, a6, a7, flags); return; }
    if (!FogBlit((const uint8_t*)a1, left, (int)y, (int)w, (int)h, a6, a7, flags)) FogBlitLong(a1, x, y, w, h, a6, a7, flags);
}

} // namespace

void Effects::InstallEngineHooks(uintptr_t blitter, uintptr_t blitState) {
    g_enabled = CfgBool("Enhancements", "SmoothFog", false);
    if (!g_enabled) return;
    int pct = std::max(30, std::min(100, CfgInt("Enhancements", "FogBrightness", 73)));
    g_shade = (uint8_t)(pct * 128 / 100);
    g_rowTable = (uint8_t***)blitState;
    g_spanTable = (Span***)(blitState + 4);
    g_regs = (uint32_t*)(blitState + 0x60);
    g_clip = (int32_t*)(blitState + 0x80);
    g_check = CfgBool("Debug", "FogCheck", false);
    static const uint8_t prologue[] = {0x55, 0x8B, 0xEC, 0x53, 0x56};   // push ebp; mov ebp,esp; push ebx; push esi
    g_blit = (BlitFn)HookFunction(blitter, prologue, sizeof(prologue), (void*)&BlitHook);
    bool ok = g_blit != nullptr;
    LOG("smooth fog: %s (brightness %d%%)", ok ? "sprite blitter hooked" : "engine code not recognised - disabled", pct);
    if (!ok) g_enabled = false;
}

bool Effects::Enabled() { return g_enabled; }

} // namespace swgbm
