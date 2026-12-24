// Engine patches applied in memory to known executables only.
#include "patches.h"
#include "zoom.h"
#include "textoverlay.h"
#include "hook.h"
#include "ddraw_impl.h"
#include "resources.h"
#include "effects.h"
#include "netlog.h"
#include <vector>
#include <algorithm>
#include <math.h>

namespace swgbm {
namespace {

// Tiny x86 code emitter for code caves.
struct Cave {
    std::vector<uint8_t> b;
    void u8(uint8_t v) { b.push_back(v); }
    void u32(uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (i * 8))); }
    void raw(std::initializer_list<uint8_t> l) { b.insert(b.end(), l); }
    // jmp rel32 to absolute target, resolved when placed
    std::vector<std::pair<size_t, uintptr_t>> rel;
    void jmp(uintptr_t target) { u8(0xE9); rel.push_back({b.size(), target}); u32(0); }
    void call(uintptr_t target) { u8(0xE8); rel.push_back({b.size(), target}); u32(0); }
    uintptr_t Place() {
        auto mem = ExecAlloc(b.size());
        if (!mem) return 0;
        memcpy(mem, b.data(), b.size());
        for (auto& r : rel) {
            int32_t d = (int32_t)(r.second - ((uintptr_t)mem + r.first + 4));
            memcpy(mem + r.first, &d, 4);
        }
        FlushInstructionCache(GetCurrentProcess(), mem, b.size());
        return (uintptr_t)mem;
    }
};

// Patch `len` bytes at `at` (verified against `expect`) with a jump to the cave.
bool Detour(uintptr_t at, std::initializer_list<uint8_t> expect, Cave& c, const char* what) {
    std::vector<uint8_t> e(expect);
    if (!PatchCheck(at, e.data(), e.size())) { LOG("patch %s: bytes at %08x differ - skipped", what, (unsigned)at); return false; }
    uintptr_t cave = c.Place();
    if (!cave || !PatchJump(at, (void*)cave, e.size())) { LOG("patch %s: failed", what); return false; }
    LOG("patch %s: ok", what);
    return true;
}

// Replace an imm32 inside the instruction at `at` (searched within 12 bytes).
bool PatchImm(uintptr_t at, uint32_t oldv, uint32_t newv) {
    auto p = (uint8_t*)at;
    for (int i = 1; i <= 8; i++) {
        uint32_t v;
        memcpy(&v, p + i, 4);
        if (v == oldv) return PatchBytes(p + i, &newv, 4);
    }
    LOG("imm patch at %08x: value %x not found", (unsigned)at, oldv);
    return false;
}

struct ImmSite { uintptr_t at; uint32_t oldv; char kind; }; // kind 'W' or 'H'

// Per-executable engine addresses. The base game and Clone Campaigns share
// the engine; sites were located in Battlegrounds.exe by masked byte
// signatures of the Clone Campaigns sites (tools/sigfind.py).
struct ExeLayout {
    const char* name;
    uintptr_t startupMode, startupResume;  // registry "Screen Size"==1280 branch
    uintptr_t enterGameRes;                // "enter game resolution" function
    uintptr_t resGetter, gameFree;         // DRS resource getter, engine CRT free()
    uintptr_t gameMalloc;                  // engine CRT malloc()
    uintptr_t viewInterval, mapInterval;   // game screen redraw throttles
    uintptr_t worldStep;                   // world update: "cmp eax,32h" (minimum ms between updates)
    uintptr_t blitter, blitState;          // masked sprite blitter (THIS_COD) and its state (THIS_DAT)
    uintptr_t scroll[2];                   // camera scroll amount, mouse at the screen edge (two copies): "fildll; fidivl" step
    uintptr_t keyScroll;                   // the same for the arrow keys (different stack layout)
    uintptr_t scrollAlign;                 // map view: scroll shift rounded to 8 px ("test cl,7")
    uintptr_t viewFrac;                    // map view: camera position inside its tile -> pixels (two ftol calls)
    uintptr_t fade;                        // palette fade (blocks for its whole duration)
    uintptr_t panelSystem;                 // "mov ecx, panel system" before asking for the panel on top
    uintptr_t game;                        // -> the game; its +420h is the world being played, null in the menus
    uintptr_t autoSave;                    // game update: "cmp [autosave on],ebx", see ApplyAutoSave
    uintptr_t techTree;                    // technology tree: first "cmp height,768"
    uintptr_t textPanel, textPanelBack;    // text panel: draw(), and the part of it that draws the background
    uintptr_t mapView;                     // table of the virtual functions of a battle's map view
    uint32_t layoutTableId;                // "Resolution Specific Rects" table
    std::vector<ImmSite> sites;            // 1280x1024 mode identification
};

const ExeLayout kCloneCampaigns = {
    "Clone Campaigns", 0x424bb9, 0x424bcb, 0x42c960, 0x4d5060, 0x632cca, 0x632b9d, 0x4f2fd7, 0x4f2f17, 0x61e92a, 0x651bc0, 0x7a4000, {0x616cdc, 0x6170b9}, 0x5fd704, 0x60b729, 0x60bdc5, 0x42dda0, 0x42a90d, 0x6a3684, 0x5efa13, 0x463922, 0x4d2a40, 0x4d2b40, 0x6691a4, 53290,
    {
        {0x45a364, 0x500, 'W'},                          // in-game mode select from config
        {0x45acb9, 0x500, 'W'}, {0x45acbe, 0x400, 'H'},  // options screen apply
        {0x50e4cc, 0x500, 'W'}, {0x50e4d1, 0x400, 'H'},  // options screen apply (game screen)
        {0x50edcb, 0x500, 'W'},                          // options screen current-mode button
        {0x470df9, 0x500, 'W'}, {0x470e01, 0x400, 'H'},  // display mode capability table
        {0x4710d3, 0x500, 'W'},                          // display mode lookup
        {0x46a914, 0x500, 'W'}, {0x4f670b, 0x500, 'W'},  // game screen layout
        {0x5003a7, 0x500, 'W'}, {0x502851, 0x500, 'W'}, {0x42aa3d, 0x500, 'W'},
        {0x5d853e, 0x500, 'W'}, {0x5d8d45, 0x500, 'W'}, {0x5d98e8, 0x500, 'W'},
    }};

const ExeLayout kBaseGame = {
    "Galactic Battlegrounds", 0x424329, 0x42433b, 0x42c0c0, 0x4d4b30, 0x62ef5a, 0x62ee2d, 0x4f1c57, 0x4f1b97, 0x61acaa, 0x64ebc0, 0x7a2000, {0x61304c, 0x613429}, 0x5f9a24, 0x607a99, 0x608135, 0x42d4f0, 0x42a05d, 0x6a0fd4, 0x5ebcb3, 0x462ef2, 0x4d2540, 0x4d2640, 0x6660c8, 50006,
    {
        {0x459a04, 0x500, 'W'},
        {0x45a359, 0x500, 'W'}, {0x45a35e, 0x400, 'H'},
        {0x50cfac, 0x500, 'W'}, {0x50cfb1, 0x400, 'H'},
        {0x50d8ab, 0x500, 'W'},
        {0x470359, 0x500, 'W'}, {0x470361, 0x400, 'H'},
        {0x470633, 0x500, 'W'},
        {0x469e94, 0x500, 'W'}, {0x4f531b, 0x500, 'W'},
        {0x4fef27, 0x500, 'W'}, {0x5013c1, 0x500, 'W'}, {0x42a18d, 0x500, 'W'},
        {0x5d499e, 0x500, 'W'}, {0x5d51a5, 0x500, 'W'}, {0x5d5d48, 0x500, 'W'},
    }};

// Smooth motion. Three limits keep the original game at 20 fps:
//  - the world update (unit positions, animation frames) runs at most every
//    50 ms: "cmp eax,32h / jae update" in the world update function. Units
//    move by elapsed time, so a shorter step only gives more, smaller steps;
//    game speed is unchanged. (Expanding Fronts ships the same change, 16 ms.)
//  - the game screen redraws its main view at most every 100 ms and the
//    minimap every 333 ms;
//  - the 50 ms WM_TIMER that drives redraws (shortened in window.cpp).
// Only the main view goes above 60 per second (see SetDisplayRate): more world
// updates would cost time and show nothing new, as units move slowly.
uint32_t* g_viewInterval = nullptr;    // the engine's own number, in its code
void ApplyFrameRate(const ExeLayout& L) {
    int fps = CfgInt("Fixes", "GameFPS", 60);
    if (fps <= 20 || fps > 240) return;
    uint32_t view = (uint32_t)(1000 / fps);
    const uint32_t world = std::max<uint32_t>(16, view);
    uint32_t map = (uint32_t)std::max(50, std::min(333, CfgInt("Fixes", "MinimapRefreshMs", 100)));
    for (int i = 1; i <= 8 && !g_viewInterval; i++) { uint32_t v; memcpy(&v, (void*)(L.viewInterval + i), 4); if (v == 0x64) g_viewInterval = (uint32_t*)(L.viewInterval + i); }
    bool a = PatchImm(L.viewInterval, 0x64, view), b = PatchImm(L.mapInterval, 0x14d, map);
    bool c = false;
    const uint8_t cmp50[] = {0x83, 0xF8, 0x32, 0x73};
    if (PatchCheck(L.worldStep, cmp50, sizeof(cmp50))) {
        uint8_t step = (uint8_t)world;
        c = PatchBytes((void*)(L.worldStep + 2), &step, 1);
    }
    LOG("frame rate: world update 50 -> %u ms (%s), main view redraw 100 -> %u ms (%s), minimap 333 -> %u ms (%s)",
        world, c ? "ok" : "skipped", view, a ? "ok" : "skipped", map, b ? "ok" : "skipped");
}

// Smooth camera. The scroll routines (mouse at the screen edge, arrow keys)
// compute a distance in tiles from the elapsed milliseconds, rounded down to
// half tiles: 48 px about every 50 ms whatever the frame rate. Replaced by a
// distance that is the same whole number of pixels for every displayed frame:
// anything tied to the millisecond clock (16 or 17 ms per frame) or to
// fractions of a pixel shows as jitter.
//  - One axis of the map moves 96 px per tile of distance, on screen, for both
//    routines and both directions.
//  - The map view shifts its already drawn image in steps of 8 px and keeps
//    the rest for later, so the screen-anchored fog checkerboard stays
//    aligned. The pattern repeats every 2 px, so steps of 2 px do; smooth fog
//    has no pattern (1 px).
float g_scrollStart = 0.1f, g_scrollScale = 0.80f;
volatile float g_framePeriod = 1000.0f / 60;   // ms between displayed game frames
int g_viewStep = 1;                   // px

extern "C" float __cdecl SwgbmScrollDistance(float ratio, int intervalMs) {
    const double elapsed = (double)ratio * intervalMs;
    if (intervalMs <= 0 || elapsed < g_framePeriod * 0.6) return 0;   // once per frame: not moved, the time keeps counting
    const double frames = std::max(1.0, std::min(floor(70.0 / g_framePeriod), floor(elapsed / g_framePeriod + 0.5)));
    const double px = 96.0 * g_scrollScale * g_framePeriod / intervalMs;
    const double step = std::max(1.0, floor(px / g_viewStep + 0.5)) * g_viewStep;
    g_scrollStart = (float)(step / 96.0);   // the first frame of a scroll moves the same
    return (float)(frames * step / 96.0);
}

// ftol replacement that rounds DOWN (the CRT's rounds toward zero). The map
// view turns the camera's position inside its tile into a pixel offset along
// both screen axes; one of them is negative in half of every tile, where
// rounding toward zero is off by one pixel compared with the other half. While
// scrolling, the picture then jumped a pixel sideways each time the camera
// crossed such a line: a wobble across the scroll direction, "stairs" when
// scrolling diagonally. Same calling convention as the CRT's _ftol (value in
// st0, popped; result in edx:eax).
extern "C" {
void SwgbmFloorFtol();
uint8_t* SwgbmMapView = nullptr;       // the map view whose offsets were computed last
float SwgbmViewBias = 0.125f;          // keeps positions that are whole pixels away from the rounding edge
}
__asm__(
    ".text\n"
    ".globl _SwgbmFloorFtol\n"
    "_SwgbmFloorFtol:\n"
    "    movl %esi, _SwgbmMapView\n"
    "    fadds _SwgbmViewBias\n"
    "    subl $12, %esp\n"
    "    fnstcw (%esp)\n"
    "    movw (%esp), %ax\n"
    "    andw $0xF3FF, %ax\n"
    "    orw $0x0400, %ax\n"
    "    movw %ax, 2(%esp)\n"
    "    fldcw 2(%esp)\n"
    "    fistpll 4(%esp)\n"
    "    fldcw (%esp)\n"
    "    movl 4(%esp), %eax\n"
    "    movl 8(%esp), %edx\n"
    "    addl $12, %esp\n"
    "    ret\n");   // rounding mode 01 = down

// The view's vertical position is taken from the map tile under the camera:
// the tile's place on screen plus its elevation, which gives the same as flat
// ground - except on slopes, whose tiles are placed half a tile higher or
// lower. Scrolling over hills, the whole picture hopped 24 px up and down each
// time the camera crossed a slope. The flat position follows from the tile's
// coordinates alone; its origin is the one most tiles of the map agree on.
extern "C" int __cdecl SwgbmFlatY(const uint8_t* view, int y) {
    auto s16 = [&](int off) { int16_t v; memcpy(&v, view + off, 2); return (int)v; };
    const uint8_t* map; memcpy(&map, view + 0x110, 4);
    const int tx = s16(0x12E), ty = s16(0x130), half = s16(0x11A), rise = s16(0x11C);
    static const uint8_t* lastMap = nullptr; static uint8_t* const* lastRows = nullptr;
    static int origin = 0, age = 0; static bool known = false;
    if (!map) return y;
    uint8_t* const* rows; memcpy(&rows, map + 0xBF18, 4);
    if (map != lastMap || rows != lastRows || !known || ++age > 2000) {
        lastMap = map; lastRows = rows; age = 0; known = false;
        float w, h; memcpy(&w, map + 0xBF24, 4); memcpy(&h, map + 0xBF28, 4);   // map size in tiles
        if (!rows || !(w >= 8 && w <= 1000 && h >= 8 && h <= 1000)) return y;
        int value[256], n = 0;
        for (int i = 0; i < 16; i++)
            for (int j = 0; j < 16; j++) {
                const int x = (int)(w * (i + 0.5f) / 16), yy = (int)(h * (j + 0.5f) / 16);
                const uint8_t* t = rows[yy] + x * 32;
                int16_t py; memcpy(&py, t + 2, 2);
                value[n++] = py + t[6] * rise - (yy - x) * half;
            }
        std::sort(value, value + n);
        int best = 0;
        for (int i = 0, run = 0; i < n; i++) { run = i && value[i] == value[i - 1] ? run + 1 : 1; if (run > best) { best = run; origin = value[i]; } }
        known = best * 3 >= n;   // otherwise not the layout expected: left alone
    }
    const int flat = origin + (ty - tx) * half;
    return known && abs(flat - y) <= 2 * abs(half) ? flat : y;
}
extern "C" void SwgbmFlatYStub();      // edx = rise, ebx = elevation, ecx = tile y, esi = view; result in edx
__asm__(
    ".text\n"
    ".globl _SwgbmFlatYStub\n"
    "_SwgbmFlatYStub:\n"
    "    imull %ebx, %edx\n"
    "    addl %ecx, %edx\n"
    "    pushl %eax\n"
    "    pushl %edx\n"
    "    pushl %esi\n"
    "    call _SwgbmFlatY\n"
    "    addl $8, %esp\n"
    "    movl %eax, %edx\n"
    "    popl %eax\n"
    "    ret\n");

void ApplyViewRounding(const ExeLayout& L) {
    // "faddp; sub ebx,ecx; mov [esi+128h],bx; call ftol" ... "fsubp; call ftol"
    static const uint8_t a[] = {0xDE, 0xC1, 0x2B, 0xD9, 0x66, 0x89, 0x9E, 0x28, 0x01, 0x00, 0x00, 0xE8};
    static const uint8_t b[] = {0xDE, 0xE9, 0xE8};
    const uintptr_t m = L.viewFrac;
    if (!m || !PatchCheck(m, a, sizeof(a)) || !PatchCheck(m + 0x2c, b, sizeof(b))) { LOG("view rounding: not found"); return; }
    int n = 0;
    for (uintptr_t call : {m + 0x0b, m + 0x2e}) {
        int32_t rel = (int32_t)((uintptr_t)&SwgbmFloorFtol - (call + 5));
        n += PatchBytes((void*)(call + 1), &rel, 4) ? 1 : 0;
    }
    static const uint8_t tileY[] = {0x0F, 0xAF, 0xD3, 0x03, 0xD1};   // imul edx,ebx; add edx,ecx
    bool flat = false;
    if (PatchCheck(m + 0x95, tileY, sizeof(tileY))) {
        uint8_t call[5] = {0xE8};
        int32_t rel = (int32_t)((uintptr_t)&SwgbmFlatYStub - (m + 0x95 + 5));
        memcpy(call + 1, &rel, 4);
        flat = PatchBytes((void*)(m + 0x95), call, sizeof(call));
    }
    LOG("view position: offsets rounded down (%d of 2), slopes %s", n, flat ? "ignored" : "not found");
}

void ApplySmoothScroll(const ExeLayout& L) {
    if (!CfgBool("Fixes", "SmoothScroll", true)) return;
    g_scrollScale = std::max(0.25f, std::min(4.0f, CfgInt("Fixes", "ScrollSpeedPct", 80) / 100.0f));
    // Each site: the distance calculation ("fildll elapsed; fidivl interval;
    // fld st0; call ftol" then rounding to half tiles), the "fld [1.0]" of the
    // first step, and the clamp the rounded value flows into. The rounding is
    // replaced by a jump to a stub that calls SwgbmScrollDistance and continues
    // at the clamp (which skips the move for 0).
    struct Site { uintptr_t calc; const uint8_t* bytes; size_t len; int firstStep, clamp, interval; };
    static const uint8_t edge[] = {0xDF, 0x6C, 0x24, 0x10, 0x89, 0x44, 0x24, 0x10, 0x89, 0x4C, 0x24, 0x14, 0xDA, 0x74, 0x24, 0x10, 0xD9, 0xC0, 0xE8};
    static const uint8_t keys[] = {0xDF, 0x6C, 0x24, 0x14, 0x8B, 0x82, 0xD4, 0x08, 0x00, 0x00, 0x89, 0x4C, 0x24, 0x18, 0x89, 0x44, 0x24, 0x14,
                                   0xDA, 0x74, 0x24, 0x14, 0xD9, 0xC0, 0xE8};
    const Site sites[] = {{L.scroll[0], edge, sizeof(edge), -0x16, 0x46, 0x10}, {L.scroll[1], edge, sizeof(edge), -0x16, 0x46, 0x10},
                          {L.keyScroll, keys, sizeof(keys), -0x14, 0x4c, 0x14}};
    int ok = 0;
    for (const Site& st : sites) {
        static const uint8_t fldStart[] = {0xD9, 0x05};
        const uintptr_t m = st.calc, fldSt0 = m + st.len - 3;   // "fld st0; call" ends the pattern
        if (!m || !PatchCheck(m, st.bytes, st.len) || !PatchCheck(m + st.firstStep, fldStart, 2)) continue;
        // push interval; push ratio (st0); call; result in st0; on to the clamp
        auto stub = ExecAlloc(32);
        uint8_t* c = stub;
        auto put = [&](std::initializer_list<uint8_t> bytes) { for (uint8_t v : bytes) *c++ = v; };
        auto rel = [&](uintptr_t target) { int32_t r = (int32_t)(target - ((uintptr_t)c + 4)); memcpy(c, &r, 4); c += 4; };
        put({0xFF, 0x74, 0x24, (uint8_t)st.interval});   // push dword [esp+interval]
        put({0x83, 0xEC, 0x04, 0xD9, 0x1C, 0x24});       // sub esp,4; fstp dword [esp]
        put({0xE8}); rel((uintptr_t)&SwgbmScrollDistance);
        put({0x83, 0xC4, 0x08});                         // add esp,8
        put({0xE9}); rel(m + st.clamp);
        uint8_t jmp[7] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};                            // replaces "fld st0; call ftol"
        int32_t to = (int32_t)((uintptr_t)stub - (fldSt0 + 5)); memcpy(jmp + 1, &to, 4);
        uint32_t startAddr = (uint32_t)(uintptr_t)&g_scrollStart;
        if (PatchBytes((void*)fldSt0, jmp, sizeof(jmp)) && PatchBytes((void*)(m + st.firstStep + 2), &startAddr, 4)) ok++;
    }
    static const uint8_t align[] = {0xF6, 0xC1, 0x07, 0x74, 0x21, 0x33, 0xFF, 0x66, 0x3B, 0xCF, 0x7F, 0x03, 0x8D, 0x70, 0x07, 0x83, 0xE6, 0xF8};
    static const uint8_t alignY[] = {0xF6, 0xC3, 0x07, 0x74, 0x1E, 0x66, 0x3B, 0xDF, 0x8B, 0xC2, 0x7F, 0x03, 0x8D, 0x42, 0x07, 0x24, 0xF8};
    const char* how = "unchanged";
    if (PatchCheck(L.scrollAlign, align, sizeof(align)) && PatchCheck(L.scrollAlign + 40, alignY, sizeof(alignY))) {
        if (CfgBool("Enhancements", "SmoothFog", false)) {
            const uint8_t j = 0xEB;                                // never round the shift
            PatchBytes((void*)(L.scrollAlign + 3), &j, 1);
            PatchBytes((void*)(L.scrollAlign + 43), &j, 1);
            how = "1 px";
        } else {                                                   // round to 2 instead of 8
            const uint8_t one = 1, mask = 0xFE;
            for (int o : {2, 14, 42, 54}) PatchBytes((void*)(L.scrollAlign + o), &one, 1);
            for (int o : {17, 56}) PatchBytes((void*)(L.scrollAlign + o), &mask, 1);
            g_viewStep = 2;
            how = "2 px (the fog checkerboard's period)";
        }
    }
    LOG("smooth scroll: %d of 3 scroll routines patched, view steps %s, speed %d%%", ok, how, (int)(g_scrollScale * 100 + 0.5f));
}

// Palette fades. The engine changes the palette in a busy loop for 130 ms per
// fade and does nothing else meanwhile. Leaving a mission runs four of them,
// two on a screen that is already empty: a quarter of a second in which
// nothing visible happens. With one colour on the whole screen the fade goes
// straight to its last step. So do the fades of the loading screen: the battle
// does not load meanwhile.
typedef void(__fastcall* FadeFn)(void* self, int direction, int colour, float seconds, const void* target, int first, int last);
FadeFn g_fade = nullptr;
bool g_loadingScreen = false;   // "Status Screen": from TrackScreen, since the engine has already left it when it fades out
void __fastcall FadeHook(void* self, int direction, int colour, float seconds, const void* target, int first, int last) {
    const bool blank = PrimaryIsBlank();
    const bool loading = g_loadingScreen;
    LOG("fade %s, %d ms%s", (direction & 255) == 1 ? "out" : "in", (int)(seconds * 1000), blank ? ": empty screen, skipped" : loading ? ": loading screen, skipped" : "");
    g_fade(self, direction, colour, blank || loading ? 0.0f : seconds, target, first, last);
}

// Before its window opens, the game chooses its graphics detail level by the speed
// of the processor. With neither of them saved it measures: 5 s of waiting with
// the highest priority. That is every program's first start on a PC, and each
// start if saving fails (the speed goes to HKEY_LOCAL_MACHINE). The function
// returns the last result at once if there is one: here it gets one from Windows.
void KnowProcessorSpeed() {
    // push ebp; mov ebp,esp; sub esp,20h; mov al,[known]; test al,al; je; fld [speed]; fcomp
    static const uint8_t code[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0xA0, 0, 0, 0, 0, 0x84, 0xC0, 0x74, 0x1D, 0xDD, 0x05, 0, 0, 0, 0, 0xDC, 0x1D};
    auto base = (uint8_t*)GetModuleHandleW(nullptr);
    auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    const uint8_t *at = base + s->VirtualAddress, *end = at + s->Misc.VirtualSize - sizeof(code);
    for (; at < end; at++) {
        if (memcmp(at, code, 7) || memcmp(at + 11, code + 11, 6) || memcmp(at + 21, code + 21, 2)) continue;
        uint8_t* known;
        double *speed, mhz = 0;
        memcpy(&known, at + 7, 4);
        memcpy(&speed, at + 17, 4);
        DWORD v = 0, size = sizeof(v);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS) mhz = v;
        if (mhz < 1000) mhz = 1000;       // the highest level begins at 310
        *speed = mhz;
        *known = 1;
        LOG("processor speed: %.0f MHz, not measured", mhz);
        return;
    }
    LOG("processor speed: not recognised");
}

// The engine's panel system: the screen shown (+10h) and the dialog over it
// (+1Ch, null if there is none). Panels have names (+1Ch in the panel).
const uint8_t* g_panels = nullptr;

const char* PanelName(int field) {
    const uint8_t* panel = nullptr;
    const char* name = nullptr;
    if (g_panels) memcpy(&panel, g_panels + field, sizeof(panel));
    if (panel) memcpy(&name, panel + 0x1C, sizeof(name));
    return name;
}
const uint8_t* const* g_game = nullptr;
// the world being played, null in the menus; +28h: paused
const uint8_t* World() {
    const uint8_t* world = nullptr;
    if (g_game && *g_game) memcpy(&world, *g_game + 0x420, sizeof(world));
    return world;
}
const char* ScreenName() { return PanelName(0x10); }
const char* DialogName() { return PanelName(0x1C); }

// Technology tree. Art and row spacing exist for 600, 768 and 1024 lines; any
// other height got the art of one size with the spacing of another (1080: art
// for 1024, spacing for 1200): the rows drifted away from their levels and the
// last one was off the screen. Up to 1023 lines the 768 set is used, above it
// the 1024 set, both brought to the height of the screen (resources.cpp
// does the art). 600 lines, the menu's size, stays as it is.
void ApplyTechTree(const ExeLayout& L, int H) {
    float spacing = H / 600.0f;
    uint32_t f;
    memcpy(&f, &spacing, 4);
    const uintptr_t m = L.techTree;
    int n = 0;
    for (uintptr_t at : {m, m + 0x562}) n += PatchImm(at, 0x300, 0x3FF);
    for (uintptr_t at : {m + 0xD8, m + 0x57C}) n += PatchImm(at, 0x400, 0x7FFFFFFF);
    n += PatchImm(m + 0x56B, 0x3FA3D70A, f);   // spacing with the 768 set
    n += PatchImm(m + 0x585, 0x3FDA740E, f);   // ... and the 1024 set
    LOG("technology tree: %d of 6 places patched, spacing %.3f", n, spacing);
}

// The tooltip in the lower left corner is a text panel with a picture behind its
// text: a black checkerboard, tiled over the panel. While zooming is possible, the
// text is shown at the corner of the visible battlefield, but the game draws the
// box at the corner of its own, larger one. So the box is left out there and goes
// with the text. Of all text panels in the game only the tooltip has such a picture.
// Panel: +0Ch x, y, width, height; +20h draw area (+18h width, height); +15Ch picture.
typedef void(__fastcall* PanelFn)(uint8_t* panel, void* edx);
PanelFn g_panelDraw = nullptr, g_panelBack = nullptr;
bool g_inPanelDraw = false;

void __fastcall PanelDrawHook(uint8_t* panel, void* edx) {
    g_inPanelDraw = true;
    g_panelDraw(panel, edx);
    g_inPanelDraw = false;
    TextOverlay::SetBox({});
}

void __fastcall PanelBackHook(uint8_t* panel, void* edx) {
    int r[4], size[2], picture;
    const uint8_t* area;
    memcpy(r, panel + 0x0C, sizeof(r)); memcpy(&area, panel + 0x20, sizeof(area)); memcpy(&picture, panel + 0x15C, sizeof(picture));
    if (g_inPanelDraw && picture && area) {
        memcpy(size, area + 0x18, sizeof(size));
        if (Zoom::Splits(size[0], size[1]) && r[1] + r[3] <= Zoom::InternalH() - Zoom::PanelH() && r[2] > 0 && r[3] > 0) {
            TextOverlay::SetBox({r[0], r[1], r[0] + r[2], r[1] + r[3]});
            return;
        }
    }
    g_panelBack(panel, edx);
}

void ApplyTooltip(const ExeLayout& L) {
    if (!Zoom::On() && !Zoom::Waiting()) return;
    static const uint8_t draw[] = {0x51, 0x55, 0x56, 0x8B, 0xF1}, back[] = {0x83, 0xEC, 0x18, 0x53, 0x55};
    if (PatchCheck(L.textPanel, draw, sizeof(draw)) && PatchCheck(L.textPanelBack, back, sizeof(back))) {
        g_panelBack = (PanelFn)HookFunction(L.textPanelBack, back, sizeof(back), (void*)&PanelBackHook);
        if (g_panelBack) g_panelDraw = (PanelFn)HookFunction(L.textPanel, draw, sizeof(draw), (void*)&PanelDrawHook);
    }
    LOG("tooltip box: %s", g_panelDraw ? "ok" : "skipped");
}

// The map view draws again only what differs from the last picture. For that it
// keeps the objects of this and of the last picture in two lists (+354h, +358h) and
// compares them, 66 bytes from +0Ch on. Not all of that is set: pictures leave out
// +40h (a colour table, used with +44h), the areas of texts everything from +40h on,
// and it stays as malloc left it. With anything but zeros there no two objects are
// equal, and all are drawn again in every picture. Large blocks come zeroed from
// Windows, small or reused ones do not: a small view, or a second mission. So the
// last 23h bytes of all objects are cleared when everything is drawn again anyway
// (+146h is 0) and the lists are not compared; a list that has grown asks for that.
// List: +0 blocks, +4 their sizes in objects of 50h bytes, +8 number of blocks.
void ClearObjects(uint8_t* view) {
    static int known = 0;
    uint8_t* const* blocks[2];
    const int* sizes[2];
    int count[2];
    for (int i : {0, 1}) {
        const uint8_t* list;
        memcpy(&list, view + 0x354 + 4 * i, 4);
        if (!list) return;
        memcpy(&blocks[i], list, 4); memcpy(&sizes[i], list + 4, 4); memcpy(&count[i], list + 8, 4);
    }
    if (count[0] + count[1] != known) view[0x146] = 0;
    if (view[0x146]) return;
    known = count[0] + count[1];
    for (int i : {0, 1})
        for (int k = 0; k < count[i]; k++)
            for (int j = 0; j < sizes[i][k]; j++) memset(blocks[i][k] + j * 0x50 + 0x2D, 0, 0x23);
}

// While zooming is possible, the battlefield is larger than what is shown at
// 100%. Once the zoom has come to rest, the game draws only the part that is
// shown: the map view is made smaller around its middle, where the camera is, so
// the picture stays the same. This is the engine's own way to place a panel, called
// right before the view is drawn; the view then draws itself anew.
// Panel: +0Ch x, y, width, height; +20h draw area (+3Ch its surface); +24h left,
// top, right, bottom of the part to update: other panels that reach into it are
// drawn again after the view. It keeps the full size, for the texts at the edges of
// the battlefield. +146h: 0 when everything has to be drawn again. Virtual
// functions: +0 delete, +0Ch place(x, y, width, height), +2Ch redraw(2: all of it,
// also sets +146h), +3Ch draw().
typedef void(__fastcall* PlaceFn)(uint8_t* panel, void* edx, int x, int y, int w, int h);
typedef void*(__fastcall* DeleteFn)(uint8_t* panel, void* edx, int flags);
typedef void(__fastcall* RedrawFn)(uint8_t* panel, void* edx, int how);
PanelFn g_viewDraw = nullptr;
DeleteFn g_viewDelete = nullptr;
uint8_t* g_view = nullptr;             // the view drawn last, while it exists
bool g_wholeDrawn = false;             // the next picture has the whole battlefield again

// Where the view is and where it should be. False: not in the middle of the
// battlefield, so neither as it was made nor as it was left here.
bool ViewPlace(const uint8_t* view, RECT& all, RECT& now, RECT& need) {
    static const bool drawAll = CfgBool("Debug", "DrawAll", false);   // for tests: as if the zoom never rested
    all = {0, 0, Zoom::InternalW(), Zoom::InternalH() - Zoom::PanelH()};
    need = drawAll ? all : Zoom::Needed();
    int r[4];
    memcpy(r, view + 0x0C, sizeof(r));
    now = {r[0], r[1], r[0] + r[2], r[1] + r[3]};
    return now.left >= 0 && now.top >= 0 && now.left + now.right == all.right && now.top + now.bottom == all.bottom;
}

void PlaceView(uint8_t* view) {
    RECT all, now, need;
    if (!ViewPlace(view, all, now, need)) return;
    g_wholeDrawn = EqualRect(&need, &all);   // each time: a new battle starts with a new view
    if (!EqualRect(&now, &need)) {
        if (!g_wholeDrawn) Zoom::Drawn(need);
        PlaceFn place;
        memcpy(&place, *(uint8_t**)view + 0x0C, sizeof(place));
        place(view, nullptr, need.left, need.top, need.right - need.left, need.bottom - need.top);
        const int edges[4] = {0, 0, (int)all.right - 1, (int)all.bottom - 1};
        memcpy(view + 0x24, edges, sizeof(edges));
        now = need;
    }
    DDSurface* target = nullptr;
    const uint8_t* area;
    memcpy(&area, view + 0x20, sizeof(area));
    if (area) memcpy(&target, area + 0x3C, sizeof(target));
    if (!target || EqualRect(&now, &all)) return;
    TextOverlay::Wipe(target, all, now);
}

// Expanding Fronts at its own resolution: how large the picture and the battlefield
// are is known when the first battle is drawn.
void LearnSize(const uint8_t* view) {
    const char* name = ScreenName();
    int r[4], size[2];
    const uint8_t* area;
    memcpy(r, view + 0x0C, sizeof(r)); memcpy(&area, view + 0x20, sizeof(area));
    if (!area || !name || strcmp(name, "Game Screen") != 0) return;
    memcpy(size, area + 0x18, sizeof(size));
    static bool said = false;
    if (!said) { said = true; LOG("map view at %d,%d %dx%d of %dx%d", r[0], r[1], r[2], r[3], size[0], size[1]); }
    if (r[0] == 0 && r[1] == 0 && r[2] == size[0]) Zoom::Adopt(size[0], size[1], r[3]);
}

void __fastcall ViewDrawHook(uint8_t* view, void* edx) {
    g_view = view;
    if (Zoom::Waiting()) LearnSize(view);
    if (Zoom::On()) PlaceView(view);
    ClearObjects(view);
    g_viewDraw(view, edx);
}

void* __fastcall ViewDeleteHook(uint8_t* view, void* edx, int flags) {
    if (view == g_view) g_view = nullptr;
    return g_viewDelete(view, edx, flags);
}

// Under some windows (objectives) the engine draws nothing of the battle, so the zoom
// could not go to 100%. The screen and the window on it are then painted once more,
// the way the engine does it: +2Ch redraw(2), then +60h, which draws a panel and all
// panels on it if redraw was set. Called before the engine's picture is copied.
void PaintUnderDialog() {
    static bool busy = false;
    const char *name = ScreenName(), *dialog = DialogName();
    RECT all, now, need;
    if (busy || !g_view || !Zoom::On() || !name || !dialog || strcmp(name, "Game Screen") != 0) return;
    if (!ViewPlace(g_view, all, now, need) || EqualRect(&now, &need)) return;
    busy = true;
    for (int field : {0x10, 0x1C}) {
        uint8_t* panel;
        memcpy(&panel, g_panels + field, sizeof(panel));
        RedrawFn redraw;
        PanelFn paint;
        memcpy(&redraw, *(uint8_t**)panel + 0x2C, sizeof(redraw));
        memcpy(&paint, *(uint8_t**)panel + 0x60, sizeof(paint));
        redraw(panel, nullptr, 2);
        paint(panel, nullptr);
    }
    busy = false;
}

void ApplyMapView(const ExeLayout& L) {
    // draw(): "push esi; mov esi,ecx; call"; compared where the table points to
    static const uint8_t draw[] = {0x56, 0x8B, 0xF1, 0xE8};
    uint32_t at[16];
    if (IsBadReadPtr((void*)L.mapView, sizeof(at))) { LOG("map view: not found"); return; }
    memcpy(at, (void*)L.mapView, sizeof(at));
    if (IsBadReadPtr((void*)(uintptr_t)at[15], sizeof(draw)) || memcmp((void*)(uintptr_t)at[15], draw, sizeof(draw))) { LOG("map view: not recognised"); return; }
    g_viewDelete = (DeleteFn)(uintptr_t)at[0];
    g_viewDraw = (PanelFn)(uintptr_t)at[15];
    const auto del = (uintptr_t)&ViewDeleteHook, hook = (uintptr_t)&ViewDrawHook;
    const bool ok = PatchBytes((void*)L.mapView, &del, 4) && PatchBytes((void*)(L.mapView + 0x3C), &hook, 4);
    LOG("map view: %s", ok ? "ok" : "failed");
}

// Only looks at the engine's state, changes nothing.
void WatchScreens(const ExeLayout& L) {
    static const uint8_t mov = 0xB9, after[] = {0x33, 0xFF, 0xE8};   // mov ecx,imm32; xor edi,edi; call
    if (!PatchCheck(L.panelSystem, &mov, 1) || !PatchCheck(L.panelSystem + 5, after, sizeof(after))) {
        LOG("screens: not recognised");
        return;
    }
    uint32_t sys;
    memcpy(&sys, (void*)(L.panelSystem + 1), 4);
    g_panels = (const uint8_t*)(uintptr_t)sys;
    g_game = (const uint8_t* const*)L.game;
}

void ApplyScreens(const ExeLayout& L) {
    static const uint8_t prologue[] = {0x81, 0xEC, 0x10, 0x08, 0x00, 0x00};
    g_fade = (FadeFn)HookFunction(L.fade, prologue, sizeof(prologue), (void*)&FadeHook);
    LOG("fades: %s", g_fade ? "empty ones skipped" : "not found");
    WatchScreens(L);
}

// [Debug] CameraTrace=1: the map view's pixel position at every screen copy,
// for tools/test (camera.csv: ms, x, y).
bool g_trace = false;

// Widescreen, zoom and what depends on the size of the game's picture.
void ApplyScreenSize(const ExeLayout& L) {
    Zoom::Init();
    int W = Zoom::InternalW(), H = Zoom::InternalH();   // == GameWidth x GameHeight unless zooming
    bool widescreen = CfgBool("Fixes", "Widescreen", true) && W >= 800 && H >= 600 && !(W == 1280 && H == 1024);
    static const uint8_t resPrologue[] = {0x83, 0xEC, 0x08, 0x8D, 0x44, 0x24, 0x0C};
    // The resource hook serves the widescreen layout table and panels.
    if (widescreen)
        Resources::Install(L.resGetter, L.gameFree, L.gameMalloc, resPrologue, sizeof(resPrologue), widescreen ? W : 0, widescreen ? H : 0, Zoom::DisplayW(),
                           widescreen ? std::initializer_list<uint32_t>{L.layoutTableId} : std::initializer_list<uint32_t>{});
    if (!widescreen) return;
    // Registry "Screen Size" == 1280 -> custom W x H.
    // mov edx,[ebp+24]; mov [edx+8f4],eax; mov eax,[ebp+24]; mov [eax+8fc],ecx
    Cave c;
    c.raw({0x8B, 0x55, 0x24});                       // mov edx,[ebp+24]
    c.raw({0xC7, 0x82, 0xF4, 0x08, 0, 0}); c.u32(W); // mov [edx+8f4],W
    c.raw({0xC7, 0x82, 0xFC, 0x08, 0, 0}); c.u32(H); // mov [edx+8fc],H
    c.jmp(L.startupResume);
    Detour(L.startupMode, {0x8B, 0x55, 0x24, 0x89, 0x82, 0xF4, 0x08, 0, 0, 0x8B, 0x45, 0x24, 0x89, 0x88, 0xFC, 0x08, 0, 0}, c,
           "widescreen: startup mode");
    // "enter game resolution": always use the configured size (the player
    // profile otherwise decides between 800/1024/1280).
    Cave e;
    e.raw({0x8B, 0x41, 0x24});                         // mov eax,[ecx+24]
    e.raw({0xC7, 0x80, 0xF4, 0x08, 0, 0}); e.u32(W);   // mov [eax+8f4],W
    e.raw({0xC7, 0x80, 0xFC, 0x08, 0, 0}); e.u32(H);   // mov [eax+8fc],H
    e.raw({0x8B, 0x11});                               // mov edx,[ecx]
    e.raw({0xC7, 0x41, 0x5C, 1, 0, 0, 0});             // mov dword [ecx+5c],1
    e.u8(0x68); e.u32(H);                              // push H
    e.u8(0x68); e.u32(W);                              // push W
    e.raw({0xFF, 0x52, 0x68});                         // call [edx+68]
    e.u8(0xC3);                                        // ret
    Detour(L.enterGameRes, {0x8B, 0x41, 0x24, 0x8B, 0x11}, e, "widescreen: enter game resolution");
    int ok = 0;
    for (auto& site : L.sites) ok += PatchImm(site.at, site.oldv, site.kind == 'W' ? W : H);
    ApplyTechTree(L, H);
    ApplyTooltip(L);
    LOG("widescreen: %d/%d immediate sites patched for %dx%d", ok, (int)L.sites.size(), W, H);
}

// Autosave. The engine has one that nothing turns on except the command line
// (AUTOSAVE=seconds). Its update of the game (ebp: the game) does this:
//   +00  cmp [on],ebx; je end                         ebx is 0
//   +0C  mov edx,[ebp+420h]; mov ecx,[interval]       the world
//   +18  mov eax,[edx+10h]; mov edx,[last]            its time in ms
//   +23  if time - last < interval: end
//   +2B  mov edi,[number]; number++; "Saving" message
//   +54  the game's multiplayer flag (+B48h) is 0 while it saves
//   +6E  push "auto%03d.ga1"; save under that name; last = time
// That would make a new file each time, count game time, start with a save
// after loading one, and run in network games too, where the pause disturbs the
// others. So AutoSaveTick decides instead, and "on" is only set when it is time.
struct AutoSave { uint32_t *on, *interval, *number; uint32_t every; int files; char mask[24]; } g_autoSave;

// The number of the file to write: one that does not exist, or the oldest.
int AutoSaveNumber(const char* folder) {
    int best = 1;
    ULONGLONG oldest = ~0ull;
    for (int i = 1; i <= g_autoSave.files; i++) {
        char name[32], path[MAX_PATH];
        snprintf(name, sizeof(name), g_autoSave.mask, i);
        snprintf(path, sizeof(path), "%s%s", folder, name);
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return i;
        ULONGLONG t = (ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime;
        if (t < oldest) { oldest = t; best = i; }
    }
    return best;
}

void __cdecl AutoSaveTick(const uint8_t* game) {
    static const uint8_t* world = nullptr;
    static uint32_t time = 0, tick = 0, played = 0;
    const uint8_t *w, *options;
    memcpy(&w, game + 0x420, 4); memcpy(&options, game + 0x24, 4);
    *g_autoSave.on = 0;
    // the game's multiplayer flag (+B48h) stays 0 in a local network
    if (!w || !options || NetLog::NetworkGame(game)) return;
    // The world's +0Ch is the network part, its +1614h the recorder: first word 1 while it
    // records, second one while a recorded game is watched. Nothing to save then.
    const uint8_t *net, *recorder = nullptr;
    memcpy(&net, w + 0x0C, 4);
    if (net) memcpy(&recorder, net + 0x1614, 4);
    if (recorder && *(const int*)(recorder + 4)) return;
    uint32_t t, now = GetTickCount();
    memcpy(&t, w + 0x10, 4);
    if (w != world || t < time) played = 0;                          // another battle
    else if (t != time) played += std::min<uint32_t>(now - tick, 1000);  // not while it is paused or in a menu
    world = w; time = t; tick = now;
    if (played < g_autoSave.every) return;
    played = 0;
    *g_autoSave.number = AutoSaveNumber((const char*)options + 0xB3A) - 1;   // "savegame\"; the engine adds 1
    *g_autoSave.interval = 0;
    *g_autoSave.on = 1;
    LOG("autosave %u, game time %u s", (unsigned)*g_autoSave.number + 1, (unsigned)(t / 1000));
}

void ApplyAutoSave(const ExeLayout& L) {
    double minutes = atof(CfgStr("Fixes", "AutoSaveMinutes", "0").c_str());
    if (!(minutes > 0)) return;
    const uintptr_t at = L.autoSave;
    auto is = [&](int offset, std::initializer_list<uint8_t> bytes) { return PatchCheck(at + offset, bytes.begin(), bytes.size()); };
    auto address = [&](int offset) { uint32_t v; memcpy(&v, (const void*)(at + offset), 4); return v; };
    int32_t getter;
    memcpy(&getter, (const void*)(at + 0x55), 4);
    static const uint8_t multiplayer[] = {0x8B, 0x81, 0x48, 0x0B, 0, 0, 0xC3};     // mov eax,[ecx+B48h]; ret
    if (!is(0, {0x39, 0x1D}) || !is(0x0C, {0x8B, 0x95, 0x20, 0x04, 0, 0, 0x8B, 0x0D}) || !is(0x18, {0x8B, 0x42, 0x10, 0x8B, 0x15}) ||
        !is(0x2B, {0x8B, 0x3D}) || !is(0x54, {0xE8}) || !is(0x6D, {0x51, 0x68}) || !PatchCheck(at + 0x59 + getter, multiplayer, sizeof(multiplayer))) {
        LOG("autosave: not recognised");
        return;
    }
    auto& a = g_autoSave;
    a.on = (uint32_t*)address(2); a.interval = (uint32_t*)address(0x14); a.number = (uint32_t*)address(0x2D);
    a.every = (uint32_t)(std::min(std::max(minutes, 0.1), 120.0) * 60000);
    a.files = std::min(std::max(CfgInt("Fixes", "AutoSaveFiles", 5), 1), 99);
    // its own name, with the type of the program: ga1, gax or ga2
    const char* own = (const char*)address(0x6F);
    const char* type = strrchr(own, '.');
    if (!type || strlen(type) > 5) return;
    snprintf(a.mask, sizeof(a.mask), "Autosave %%d%s", type);
    const uint32_t mask = (uint32_t)(uintptr_t)a.mask, on = (uint32_t)(uintptr_t)a.on;
    if (!PatchBytes((void*)(at + 0x6F), &mask, 4)) return;
    Cave c;
    c.u8(0x60);                                // pushad
    c.u8(0x55);                                // push ebp
    c.call((uintptr_t)&AutoSaveTick);
    c.raw({0x83, 0xC4, 0x04});                 // add esp,4
    c.u8(0x61);                                // popad
    c.raw({0x39, 0x1D}); c.u32(on);            // cmp [on],ebx
    c.jmp(at + 6);
    const uint8_t* b = (const uint8_t*)at;
    Detour(at, {b[0], b[1], b[2], b[3], b[4], b[5]}, c, "autosave");
}

void ApplyEngine(const ExeLayout& L) {
    LOG("engine patches for %s", L.name);
    ApplyFrameRate(L);
    ApplySmoothScroll(L);
    ApplyViewRounding(L);
    ApplyScreens(L);
    ApplyMapView(L);
    ApplyAutoSave(L);
    g_trace = CfgBool("Debug", "CameraTrace", false);
    Effects::InstallEngineHooks(L.blitter, L.blitState);
    ApplyScreenSize(L);
}

// Expanding Fronts is the Clone Campaigns program; efpatch.dll changes it in memory
// after this DLL is loaded. EF keeps its frame rate and everything else it changes.
// It never touches the sprite blitter, so smooth fog works. Its "Resolution patch"
// writes to the same places as widescreen here: with that on, the screen size is
// EF's. With it off, EF leaves all of them alone (compared in memory, EF 1.5.5).
void ApplyExpandingFronts(const ExeLayout& L) {
    DWORD own = 1, size = sizeof(own);     // not set: EF was never started and will turn it on
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\LucasArts Entertainment Company LLC\\Star Wars Galactic Battlegrounds: Expanding Fronts\\Configurator",
                 L"Resolution Patch Enabled", RRF_RT_REG_DWORD, nullptr, &own, &size);
    LOG("engine patches for Expanding Fronts, screen size: %s", own ? "EF's own" : "this mod's");
    WatchScreens(L);
    ApplyMapView(L);
    ApplyAutoSave(L);
    Effects::InstallEngineHooks(L.blitter, L.blitState);
    if (!own) { ApplyScreenSize(L); return; }
    Zoom::Wait();
    ApplyTooltip(L);
}

} // namespace

namespace Patches {
// The presenter shows hz pictures per second. The view is redrawn for each of
// them, or for every second, third... one, so that all are shown equally long:
// [Fixes] GameFPS=60 gives 60 at 60, 120 and 240 Hz, 72 at 144 Hz; 165 gives
// the monitor's rate up to 165 Hz and 120 at 240 Hz.
void SetDisplayRate(int hz) {
    const int fps = CfgInt("Fixes", "GameFPS", 60);
    if (!g_viewInterval || hz < 30 || fps <= 20 || fps > 240) return;
    int every = std::max(1, (int)(hz / (fps * 0.95)));
    while (hz / every > 165) every++;
    const float period = 1000.0f * every / hz;
    const uint32_t ms = (uint32_t)period;
    if (period == g_framePeriod && ms == *g_viewInterval) return;
    g_framePeriod = period;
    PatchBytes(g_viewInterval, &ms, 4);
    LOG("frame rate: %.0f per second at %d Hz", 1000 / period, hz);
}
void Apply(GameExe exe) {
    if (exe != GameExe::Unknown) KnowProcessorSpeed();
    if (exe == GameExe::CloneCampaigns) ApplyEngine(kCloneCampaigns);
    else if (exe == GameExe::BaseGame) ApplyEngine(kBaseGame);
    else if (exe == GameExe::ExpandingFronts) ApplyExpandingFronts(kCloneCampaigns);
}
// Is the battlefield on top, with no menu, dialog or question over it?
bool OnBattlefield() {
    const char* name = ScreenName();
    return name && strcmp(name, "Game Screen") == 0 && !DialogName();
}

bool Playing() {
    if (!g_panels) return true;   // unknown program
    const uint8_t* world = World();
    return OnBattlefield() && world && !world[0x28];
}

void TrackScreen() {
    if (g_game) NetLog::Watch(*g_game, OnBattlefield());
    const char *name = ScreenName(), *dialog = DialogName();
    if (!name) return;
    if (!dialog) dialog = "";
    static char last[40], lastDialog[40];
    if (strncmp(last, name, sizeof(last) - 1) == 0 && strncmp(lastDialog, dialog, sizeof(last) - 1) == 0) return;
    snprintf(last, sizeof(last), "%s", name);
    snprintf(lastDialog, sizeof(lastDialog), "%s", dialog);
    LOG("screen: %s%s%s", last, *dialog ? " / " : "", lastDialog);
    g_loadingScreen = strcmp(name, "Status Screen") == 0;
    Zoom::SetMenu(!OnBattlefield(), strcmp(lastDialog, "Send Quick Message Dialog") == 0);
    if (strcmp(name, "Game Screen") == 0) Zoom::SetWhole(false);
    else if (strcmp(name, "One Button Tech Tree Screen") == 0 || strcmp(name, "Status Screen") == 0) Zoom::SetWhole(true);
}
} // namespace Patches
bool Patches::ShownPart(RECT& part) {
    RECT all, need;
    return g_view && Zoom::On() && OnBattlefield() && ViewPlace(g_view, all, part, need) && !EqualRect(&part, &all);
}
void Patches::BeforePicture() { PaintUnderDialog(); }
void Patches::PictureCopied() {
    if (g_wholeDrawn) Zoom::Drawn({0, 0, 0, 0});
    g_wholeDrawn = false;
}

void Patches::TraceCamera() {
    if (!g_trace || !SwgbmMapView) return;
    static FILE* f = _wfopen((GameDir() + L"\\camera.csv").c_str(), L"w");
    static LARGE_INTEGER q = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    if (!f) return;
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    int x, y;
    memcpy(&x, SwgbmMapView + 0xF8, 4); memcpy(&y, SwgbmMapView + 0xFC, 4);
    fprintf(f, "%.2f,%d,%d\n", t.QuadPart * 1000.0 / q.QuadPart, x, y);
    fflush(f);
}

} // namespace swgbm
