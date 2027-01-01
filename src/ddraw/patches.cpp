// Engine patches applied in memory to known executables only.
#include "patches.h"
#include "zoom.h"
#include "window.h"
#include "textoverlay.h"
#include "hook.h"
#include "ddraw_impl.h"
#include "resources.h"
#include "effects.h"
#include "netlog.h"
#include "mapground.h"
#include "netturn.h"
#include "netfix.h"
#include "camera.h"
#include "presenter.h"
#include "ftol.h"
#include "largebattle.h"
#include <vector>
#include <span>
#include <functional>
#include <algorithm>
#include <bit>
#include <math.h>

namespace swgbm {
namespace {

// Patch `len` bytes at `at` (verified against `expect`) with a jump to the cave.
bool Detour(uintptr_t at, std::initializer_list<uint8_t> expect, Cave& c, const char* what) {
    std::vector<uint8_t> e(expect);
    if (!PatchCheck(at, e.data(), e.size())) { LOG("patch %s: bytes at %08x differ - skipped", what, (unsigned)at); return Patched(what, false); }
    if (!c.From(at, e.size())) { LOG("patch %s: failed", what); return Patched(what, false); }
    LOG("patch %s: ok", what);
    return Patched(what, true);
}

// Replace an imm32 inside the instruction at `at` (searched within 12 bytes).
bool PatchImm(uintptr_t at, uint32_t oldv, uint32_t newv) {
    auto p = (uint8_t*)at;
    for (int i = 1; i <= 8; i++) {
        if (At<uint32_t>(p, i) == oldv) return PatchBytes(p + i, &newv, 4);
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
    uintptr_t groundRule, mapMaker, seen;  // see mapground.cpp
    uintptr_t panelSetup;                  // size and place of a screen or dialog
    uintptr_t loop, turnCalc, turnEnd;     // see netturn.cpp
    uintptr_t panelSet;                    // choice of the bottom panel's picture: "cmp width,1600"
    uintptr_t rand;                        // see netlog.cpp
    uintptr_t chatSend, chatShow;          // see camera.cpp
    uintptr_t ftol;                        // see ftol.h
    uintptr_t playError;                   // see NetFix::NoteErrors
    uintptr_t shuffle;                     // start of a match: first of the two calls of rand() that mix the players
    uint32_t layoutTableId;                // "Resolution Specific Rects" table
    std::vector<ImmSite> sites;            // 1280x1024 mode identification
};

const ExeLayout kCloneCampaigns = {
    .name = "Clone Campaigns",
    .startupMode = 0x424bb9, .startupResume = 0x424bcb,
    .enterGameRes = 0x42c960,
    .resGetter = 0x4d5060, .gameFree = 0x632cca,
    .gameMalloc = 0x632b9d,
    .viewInterval = 0x4f2fd7, .mapInterval = 0x4f2f17,
    .worldStep = 0x61e92a,
    .blitter = 0x651bc0, .blitState = 0x7a4000,
    .scroll = {0x616cdc, 0x6170b9},
    .keyScroll = 0x5fd704,
    .scrollAlign = 0x60b729,
    .viewFrac = 0x60bdc5,
    .fade = 0x42dda0,
    .panelSystem = 0x42a90d,
    .game = 0x6a3684,
    .autoSave = 0x5efa13,
    .techTree = 0x463922,
    .textPanel = 0x4d2a40, .textPanelBack = 0x4d2b40,
    .mapView = 0x6691a4,
    .groundRule = 0x557c10, .mapMaker = 0x5c9df0, .seen = 0x615430,
    .panelSetup = 0x4b7970,
    .loop = 0x425e93, .turnCalc = 0x447fc0, .turnEnd = 0x432e50,
    .panelSet = 0x4fdaf1,
    .rand = 0x632bdd,
    .chatSend = 0x438140, .chatShow = 0x42d5e0,
    .ftol = 0x632bac,
    .playError = 0x4305d0,
    .shuffle = 0x519e91,
    .layoutTableId = 53290,
    .sites = {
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
    .name = "Galactic Battlegrounds",
    .startupMode = 0x424329, .startupResume = 0x42433b,
    .enterGameRes = 0x42c0c0,
    .resGetter = 0x4d4b30, .gameFree = 0x62ef5a,
    .gameMalloc = 0x62ee2d,
    .viewInterval = 0x4f1c57, .mapInterval = 0x4f1b97,
    .worldStep = 0x61acaa,
    .blitter = 0x64ebc0, .blitState = 0x7a2000,
    .scroll = {0x61304c, 0x613429},
    .keyScroll = 0x5f9a24,
    .scrollAlign = 0x607a99,
    .viewFrac = 0x608135,
    .fade = 0x42d4f0,
    .panelSystem = 0x42a05d,
    .game = 0x6a0fd4,
    .autoSave = 0x5ebcb3,
    .techTree = 0x462ef2,
    .textPanel = 0x4d2540, .textPanelBack = 0x4d2640,
    .mapView = 0x6660c8,
    .groundRule = 0x555cf0, .mapMaker = 0x5c63b0, .seen = 0x611790,
    .panelSetup = 0x4b7450,
    .loop = 0x425603, .turnCalc = 0x447690, .turnEnd = 0x4325b0,
    .panelSet = 0x4fc67e,
    .rand = 0x62ee6d,
    .chatSend = 0x4378a0, .chatShow = 0x42cd30,
    .ftol = 0x62ee3c,
    .playError = 0x42fd30,
    .shuffle = 0x518651,
    .layoutTableId = 50006,
    .sites = {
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
// Both follow the monitor, see SetDisplayRate. Only the main view goes above 100 per
// second: more world updates would cost time and show nothing new, as units move slowly.
uint32_t* g_viewInterval = nullptr;    // the engine's own number, in its code
uint8_t* g_worldStep = nullptr;        // the same for the world update
void ApplyFrameRate(const ExeLayout& L) {
    int fps = CfgInt("Fixes", "GameFPS", 60);
    if (fps <= 20 || fps > 240) return;
    uint32_t view = (uint32_t)(1000 / fps);
    const uint32_t world = std::max<uint32_t>(16, view);
    uint32_t map = (uint32_t)std::clamp(CfgInt("Fixes", "MinimapRefreshMs", 100), 50, 333);
    for (int i = 1; i <= 8 && !g_viewInterval; i++)
        if (At<uint32_t>((void*)L.viewInterval, i) == 0x64) g_viewInterval = (uint32_t*)(L.viewInterval + i);
    bool a = PatchImm(L.viewInterval, 0x64, view), b = PatchImm(L.mapInterval, 0x14d, map);
    bool c = false;
    const uint8_t cmp50[] = {0x83, 0xF8, 0x32, 0x73};
    if (PatchCheck(L.worldStep, cmp50, sizeof(cmp50))) {
        uint8_t step = (uint8_t)world;
        c = PatchBytes((void*)(L.worldStep + 2), &step, 1);
        if (c) g_worldStep = (uint8_t*)(L.worldStep + 2);
    }
    LOG("frame rate: world update 50 -> %u ms (%s), main view redraw 100 -> %u ms (%s), minimap 333 -> %u ms (%s)",
        world, c ? "ok" : "skipped", view, a ? "ok" : "skipped", map, b ? "ok" : "skipped");
    Patched("frame rate", a && b && c);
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
int g_screenPictures = 1;             // on the screen, for each of the game (SetDisplayRate)

// In a network game with short turns, the game doesn't wait for the screen: it runs several
// times for each picture, and the clock doesn't tell which of them is shown. A move after
// every 10 ms gave steps of 32, 16, 32, 16 px, and the map scrolled half as fast again. So
// there the pictures that the presenter took are counted. Returns for how many of them the
// map has to move.
int PicturesSinceMove(int routine, double elapsed) {
    static struct { LONG taken; DWORD asked; } state[3];
    auto& s = state[routine];
    const LONG taken = Presenter::Get().Taken();
    const DWORD now = GetTickCount(), before = s.asked;
    s.asked = now;
    if (now - before > 100) {                                    // a new scroll: the engine made its first step just now.
        s.taken = taken;                                         // Or a slow PC: then the last step is long ago
        return elapsed > 100 ? (int)(elapsed / g_framePeriod) : 0;
    }
    const int n = (taken - s.taken) / g_screenPictures;
    s.taken += n * g_screenPictures;
    return n;
}

// Pictures that take longer. The engine scrolls first, then calculates the world, then draws
// (CC 0x5EF5BB, 0x5EFAD7). In a large battle, that calculation often takes longer than the
// screen shows a picture. The camera was then too far back for the moment in which the picture
// came, and the next one made up for it with a double step. So the camera moves right before
// drawing, by as many steps as the screen changes its picture until this one is there.
//
// When does the screen change? A game that is fast enough waits until the picture before is
// shown (Presenter::FrameReady): the end of such a wait is a change, the others follow from it.
struct LateScroll {
    uintptr_t viewAt = 0;                 // offset of the map view in the game screen, 0: not patched
    int(__thiscall* byEdge)(void*) = nullptr;
    int(__thiscall* byKeys)(void*) = nullptr;
    bool now = false;                     // the move right before drawing is being made
    int steps = 0;                        // ... with so many steps
    bool scrolling = false, moved = false;  // since the picture before; this picture shows a move
    double asked = -1000;                 // when the last one was made or not needed
    double slot = 0, at = 0;              // change of the screen with the last picture; with the last one that showed a move
    double draw = 5;                      // from the move to the finished picture (ms, mean)
} g_late;
constexpr double kShow = 2;               // from the finished picture until the graphics card has it (ms, at most)

double Milliseconds() {
    static const double f = [] { LARGE_INTEGER n; QueryPerformanceFrequency(&n); return 1000.0 / n.QuadPart; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * f;
}

extern "C" float __cdecl SwgbmScrollDistance(float ratio, int intervalMs, int routine) {
    const double elapsed = (double)ratio * intervalMs, most = floor(70.0 / g_framePeriod);
    if (intervalMs <= 0) return 0;
    double frames;
    if (Presenter::Get().Hurried()) frames = std::min(most, (double)PicturesSinceMove(routine, elapsed));
    else if (g_late.now) frames = std::min(most, (double)g_late.steps);
    else if (Milliseconds() - g_late.asked < 250) return 0;       // right before drawing
    else frames = elapsed < g_framePeriod * 0.6 ? 0 : std::max(1.0, std::min(most, floor(elapsed / g_framePeriod + 0.5)));
    if (frames <= 0) return 0;                                    // once per frame: not moved, the time keeps counting
    const double px = 96.0 * g_scrollScale * g_framePeriod / intervalMs;
    const double step = std::max(1.0, floor(px / g_viewStep + 0.5)) * g_viewStep;
    g_scrollStart = (float)(step / 96.0);   // the first frame of a scroll moves the same
    return (float)(frames * step / 96.0);
}

extern "C" void __cdecl SwgbmLateScroll(uint8_t* screen) {
    LateScroll& l = g_late;
    uint8_t* view = At<uint8_t*>(screen, l.viewAt);
    if (Presenter::Get().Hurried() || !view || At<void*>(At<uint8_t*>(view), 0x148) != (void*)l.byKeys) { l.scrolling = false; return; }
    l.asked = Milliseconds();
    const double change = l.slot + std::max(1.0, floor((l.asked + l.draw + kShow - l.slot) / g_framePeriod)) * g_framePeriod;
    // A scroll that has just begun: the engine has made the first step already.
    l.steps = l.scrolling ? std::max(1, (int)((change - l.at) / g_framePeriod + 0.5)) : 0;
    l.now = true;
    l.byEdge(view);
    l.byKeys(view);
    l.now = false;
    l.scrolling = l.moved = At<int>(view, 0xD44) || At<int>(view, 0xD60);   // by the mouse, by the keys
}

// The game's picture was copied to the screen and taken by the presenter.
void NoteShown(double finished, double taken) {
    LateScroll& l = g_late;
    if (l.moved) l.draw += (std::min(finished - l.asked, 30.0) - l.draw) / 16;
    const double changes = floor((taken + kShow - l.slot) / g_framePeriod);
    l.slot = taken - finished > kShow || changes > 100 ? taken : l.slot + std::max(0.0, changes) * g_framePeriod;
    if (l.moved) l.at = l.slot;
    l.moved = false;
}

bool ApplyLateScroll(uintptr_t mapView) {
    // the end of the game screen's update: mov eax,[esi+view]; mov ecx,[eax+38h] (draw it again?);
    // test ecx,ecx; je; mov ecx,[game]; call UpdateWindow
    static const int16_t code[] = {0x8B, 0x86, -1, -1, 0, 0, 0x8B, 0x48, 0x38, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x0D, -1, -1, -1, -1, 0xE8, -1, -1, -1, -1, 0x8B, 0x4C, 0x24};
    // the map view, when the game has nothing else to do: push esi; mov esi,ecx; call by mouse;
    // mov eax,[esi]; mov ecx,esi; call [eax+148h] (by keys)
    static const int16_t idleIs[] = {0x56, 0x8B, 0xF1, 0xE8, -1, -1, -1, -1, 0x8B, 0x06, 0x8B, 0xCE, 0xFF, 0x90, 0x48, 0x01, 0, 0};
    uint8_t* at = FindCode(code);
    uint8_t* idle = At<uint8_t*>((void*)mapView, 0x58);
    if (!at || FindCode(idleIs) != idle) return false;
    g_late.viewAt = At<uint32_t>(at, 2);
    g_late.byEdge = (int(__thiscall*)(void*))(idle + 8 + At<int32_t>(idle, 4));
    g_late.byKeys = At<int(__thiscall*)(void*)>((void*)mapView, 0x148);
    Cave c;
    c.raw({0x56});                             // push esi: the game screen
    c.call((uintptr_t)&SwgbmLateScroll);
    c.raw({0x83, 0xC4, 0x04});                 // add esp,4
    c.copy((uintptr_t)at, 6);
    c.jmp((uintptr_t)at + 6);
    return c.From((uintptr_t)at, 6);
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
    auto s16 = [&](int off) { return (int)At<int16_t>(view, off); };
    const auto map = At<const uint8_t*>(view, 0x110);
    const int tx = s16(0x12E), ty = s16(0x130), half = s16(0x11A), rise = s16(0x11C);
    static const uint8_t* lastMap = nullptr; static uint8_t* const* lastRows = nullptr;
    static int origin = 0, age = 0; static bool known = false;
    if (!map) return y;
    const auto rows = At<uint8_t* const*>(map, 0xBF18);
    if (map != lastMap || rows != lastRows || !known || ++age > 2000) {
        lastMap = map; lastRows = rows; age = 0; known = false;
        const float w = At<float>(map, 0xBF24), h = At<float>(map, 0xBF28);   // map size in tiles
        if (!rows || !(w >= 8 && w <= 1000 && h >= 8 && h <= 1000)) return y;
        int value[256], n = 0;
        for (int i = 0; i < 16; i++)
            for (int j = 0; j < 16; j++) {
                const int x = (int)(w * (i + 0.5f) / 16), yy = (int)(h * (j + 0.5f) / 16);
                const uint8_t* t = rows[yy] + x * 32;
                value[n++] = At<int16_t>(t, 2) + t[6] * rise - (yy - x) * half;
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
    if (!m || !PatchCheck(m, a, sizeof(a)) || !PatchCheck(m + 0x2c, b, sizeof(b))) { LOG("view rounding: not found"); Patched("view position", false); return; }
    int n = 0;
    for (uintptr_t call : {m + 0x0b, m + 0x2e}) n += PatchJump(call, (void*)&SwgbmFloorFtol, 5, true);
    static const uint8_t tileY[] = {0x0F, 0xAF, 0xD3, 0x03, 0xD1};   // imul edx,ebx; add edx,ecx
    const bool flat = PatchCheck(m + 0x95, tileY, sizeof(tileY)) && PatchJump(m + 0x95, (void*)&SwgbmFlatYStub, sizeof(tileY), true);
    LOG("view position: offsets rounded down (%d of 2), slopes %s", n, flat ? "ignored" : "not found");
    Patched("view position", n == 2 && flat);
}

// Expanding Fronts rounds the camera to quarters of a tile: 24 or 12 px, where smooth scrolling
// needs steps of 16. efpatch.dll does that in two places, after this DLL was loaded:
//  - 0x4C2050, in the function that sets a player's camera. It starts with a copy of its
//    beginning now, which goes on after EF's jump. This has to be so for all who call it:
//    after the technology tree, the game sets the camera to where it is, and the map moved
//    by a few pixels when only the scroll routines were exact.
//  - 0x60BD51, where the map view reads the camera. If it is not on a line through the middle
//    of a tile, EF puts it there, which would make the map jump back while scrolling. The three
//    instructions that EF replaced are made here, in front of its jump.
bool ExactCamera() {
    const uintptr_t set = 0x4C2010, read = 0x60BD4B;
    static const uint8_t setIs[] = {0xA1, 0xE0, 0x35, 0x6A, 0x00, 0x8B, 0xD1, 0x8B, 0x80, 0x14, 0x16, 0x00, 0x00, 0x8B, 0x48, 0x04, 0x85, 0xC9, 0x7E, 0x2C,
                                    0x8B, 0x88, 0x2C, 0x05, 0x00, 0x00, 0x85, 0xC9, 0x74, 0x22, 0x8B, 0x44, 0x24, 0x0C, 0x85, 0xC0, 0x75, 0x1A,
                                    0x8B, 0x8A, 0x8C, 0x00, 0x00, 0x00, 0x8A, 0x41, 0x29, 0x84, 0xC0, 0x75, 0x0D, 0xA1, 0x98, 0x36, 0x6A, 0x00, 0x85, 0xC0,
                                    0x0F, 0x84, 0x58, 0x01, 0x00, 0x00, 0xD9, 0x44, 0x24, 0x04, 0xD8, 0x1D, 0xA4, 0x45, 0x65, 0x00};
    static const uint8_t readIs[] = {0xD8, 0xAF, 0x7C, 0x01, 0x00, 0x00, 0x89, 0x86, 0x3C, 0x01, 0x00, 0x00, 0x8B, 0x46, 0x14, 0x8B, 0x8F, 0x7C, 0x01, 0x00, 0x00};
    if (!PatchCheck(set, setIs, sizeof(setIs)) || !PatchCheck(read, readIs, sizeof(readIs))) return false;
    Cave exact;
    exact.copy(set, 0x3A);                     // its short jumps end inside this copy
    exact.raw({0x0F, 0x84}); exact.to(0x4C21A8);
    exact.copy(set + 0x40, 10);
    exact.jmp(set + 0x4A);
    Cave view;
    view.copy(read, sizeof(readIs));
    view.jmp(read + sizeof(readIs));
    return exact.From(set, 5) && view.From(read, 6);
}

// Two opposite scroll keys at once. The key routine (CC 0x5fd480) asks for left before right and
// for up before down, and takes the first that is held. Who changed from left to right and
// pressed the new key before the old one was up went on to the left until then, while a change
// from right to left worked at once. Here the key pressed last wins, in all directions: the
// other one is taken out of the state that the routine reads.
//   key = keyOf(table, group 2, command, out: Ctrl, Alt, Shift)   CC 0x486b20
//   commands 0-3: left, right, up, down; 4-7: the same for a second set of keys
//
// A shortcut for scrolling with Ctrl, Alt or Shift crashed the game as soon as the map was shown:
// keyOf adds 40000000h, 20000000h or 10000000h for them, and the routine takes the whole number as
// the place in its list of 256 keys. The one for the mouse wheel (0x4f91cb) uses only the lowest
// byte. Here these eight calls get the key alone, and 0, which is no key, while the others are up.
struct ScrollKeys {
    using KeyOf = int(__thiscall*)(void* table, int group, int command, uint8_t* a, uint8_t* b, uint8_t* c);
    KeyOf keyOf = nullptr;
    bool newest = false;
    bool with[3] = {};                    // Ctrl, Alt and Shift are held
    void** game = nullptr;                // the game object; its key table is at +12ACh
    BOOL(WINAPI** state)(PBYTE) = nullptr;
    BOOL(WINAPI** treeState)(PBYTE) = nullptr;
    struct Axis {
        bool held[2] = {}; int first = -1;
        // key[side]: up to two keys for left or up, and for right or down
        void KeepNewest(PBYTE keys, const int (&key)[2][2]) {
            const bool now[2] = {Down(keys, key[0]), Down(keys, key[1])};
            if (!(now[0] && now[1])) first = -1;
            else if (first < 0 && held[0] != held[1]) first = held[1];
            held[0] = now[0]; held[1] = now[1];
            if (first >= 0) for (int v : key[first]) keys[v] = 0;
        }
        static bool Down(const BYTE* keys, const int (&key)[2]) { return (key[0] && keys[key[0]] > 1) || (key[1] && keys[key[1]] > 1); }
    } axis[2], tree;
    int Key(void* table, int group, int command, uint8_t* a, uint8_t* b, uint8_t* c) const {
        const int v = keyOf(table, group, command, a, b, c) & 0xFFFFFFF;
        return v > 255 || (*a && !with[0]) || (*b && !with[1]) || (*c && !with[2]) ? 0 : v;
    }
} g_scrollKeys;

// __fastcall with an unused edx takes its arguments as the engine's __thiscall does
int __fastcall ScrollKey(void* table, void*, int group, int command, uint8_t* a, uint8_t* b, uint8_t* c) { return g_scrollKeys.Key(table, group, command, a, b, c); }

BOOL WINAPI ScrollKeyState(PBYTE keys) {
    ScrollKeys& k = g_scrollKeys;
    const BOOL ok = (*k.state)(keys);
    keys[0] = 0;
    static constexpr int with[3] = {VK_CONTROL, VK_MENU, VK_SHIFT};
    for (int i = 0; i < 3; i++) k.with[i] = ok && keys[with[i]] > 1;
    void* table = *k.game ? At<void*>((uint8_t*)*k.game, 0x12AC) : nullptr;
    if (!ok || !table || !k.newest) return ok;
    for (int a = 0; a < 2; a++) {
        int key[2][2];
        for (int side = 0; side < 2; side++)
            for (int set = 0; set < 2; set++) {
                uint8_t mod[3] = {};
                key[side][set] = k.Key(table, 2, set * 4 + a * 2 + side, &mod[0], &mod[1], &mod[2]);
            }
        k.axis[a].KeepNewest(keys, key);
    }
    return ok;
}

// The same in the technology tree (CC 0x464A86), which always scrolls with Left and Right.
BOOL WINAPI TreeKeyState(PBYTE keys) {
    const BOOL ok = (*g_scrollKeys.treeState)(keys);
    if (ok) g_scrollKeys.tree.KeepNewest(keys, {{VK_LEFT, 0}, {VK_RIGHT, 0}});
    return ok;
}

bool NewestTreeKey() {
    // lea eax,[keys]; push eax; call GetKeyboardState; mov al,[keys+VK_LEFT]; mov [way],ebx (0); cmp al,1; jbe
    static const int16_t code[] = {0x8D, 0x44, 0x24, 0x18, 0x50, 0xFF, 0x15, -1, -1, -1, -1, 0x8A, 0x44, 0x24, 0x3D, 0x89, 0x5C, 0x24, 0x10, 0x3C, 0x01, 0x76};
    uint8_t* at = FindCode(code);
    if (!at) return false;
    g_scrollKeys.treeState = At<BOOL(WINAPI**)(PBYTE)>(at, 7);
    return PatchJump((uintptr_t)at + 5, (void*)&TreeKeyState, 6, true);
}

void ApplyScrollKeys(uintptr_t keyScroll) {
    const uintptr_t call = keyScroll - 0x25D, ask = keyScroll - 0x219;
    static const uint8_t callIs[] = {0xFF, 0x15}, gameIs[] = {0xA1}, askIs[] = {0x53, 0x6A, 0x02, 0xE8};   // push ebx (0); push 2; call
    if (!keyScroll || !PatchCheck(call, callIs, 2) || !PatchCheck(call + 6, gameIs, 1) || !PatchCheck(ask - 3, askIs, sizeof(askIs))) { LOG("scroll keys: not recognised"); Patched("scroll keys", false); return; }
    g_scrollKeys.state = At<BOOL(WINAPI**)(PBYTE)>((uint8_t*)call, 2);
    g_scrollKeys.game = At<void**>((uint8_t*)call, 7);
    g_scrollKeys.keyOf = (ScrollKeys::KeyOf)(ask + 5 + At<int32_t>((uint8_t*)ask, 1));
    std::vector<uintptr_t> asks;
    for (uintptr_t at = ask; at < keyScroll; at++)
        if (*(uint8_t*)at == 0xE8 && at + 5 + At<int32_t>((uint8_t*)at, 1) == (uintptr_t)g_scrollKeys.keyOf) asks.push_back(at);
    bool ok = asks.size() == 8 && PatchJump(call, (void*)&ScrollKeyState, 6, true);
    for (uintptr_t at : asks) ok = ok && PatchJump(at, (void*)&ScrollKey, 5, true);
    g_scrollKeys.newest = ok && CfgBool("Fixes", "SmoothScroll", true) && NewestTreeKey();
    LOG("scroll keys: %s, the newest key wins: %s", Patched("scroll keys", ok) ? "ok" : "failed", g_scrollKeys.newest ? "ok" : "no");
}

void ApplySmoothScroll(const ExeLayout& L) {
    if (!CfgBool("Fixes", "SmoothScroll", true)) return;
    g_scrollScale = std::clamp(CfgInt("Fixes", "ScrollSpeedPct", 80) / 100.0f, 0.25f, 4.0f);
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
        // push which routine; push interval; push ratio (st0); call; result in st0; on to the clamp
        Cave c;
        c.raw({0x6A, (uint8_t)(&st - sites)});
        c.raw({0xFF, 0x74, 0x24, (uint8_t)(st.interval + 4)});   // push dword [esp+interval]
        c.raw({0x83, 0xEC, 0x04, 0xD9, 0x1C, 0x24});       // sub esp,4; fstp dword [esp]
        c.call((uintptr_t)&SwgbmScrollDistance);
        c.raw({0x83, 0xC4, 0x0C});                         // add esp,12
        c.jmp(m + st.clamp);
        uint32_t startAddr = (uint32_t)(uintptr_t)&g_scrollStart;
        // replaces "fld st0; call ftol"
        if (c.From(fldSt0, 7) && PatchBytes((void*)(m + st.firstStep + 2), &startAddr, 4)) ok++;
    }
    static const uint8_t align[] = {0xF6, 0xC1, 0x07, 0x74, 0x21, 0x33, 0xFF, 0x66, 0x3B, 0xCF, 0x7F, 0x03, 0x8D, 0x70, 0x07, 0x83, 0xE6, 0xF8};
    static const uint8_t alignY[] = {0xF6, 0xC3, 0x07, 0x74, 0x1E, 0x66, 0x3B, 0xDF, 0x8B, 0xC2, 0x7F, 0x03, 0x8D, 0x42, 0x07, 0x24, 0xF8};
    const char *const unchanged = "unchanged", *how = unchanged;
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
    const bool late = ok == 3 && ApplyLateScroll(L.mapView);
    LOG("smooth scroll: %d of 3 scroll routines patched, view steps %s, speed %d%%, late pictures: %s", ok, how, (int)(g_scrollScale * 100 + 0.5f), late ? "ok" : "no");
    Patched("smooth scrolling", ok == 3 && how != unchanged && late);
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

// "Start Game" in the battle settings plays the music of the chosen civilization
// (stream\civ1.mp3 ..., random.mp3), and the battle begins only when it has ended:
// 6 to 9 s in which the screen stands still. With the music turned off the game
// skips both and starts at once: now it always takes that way.
void SkipStartMusic() {
    if (!CfgBool("Fixes", "FastBattleStart", true)) return;
    // cmp [esi+7E8h],edi (already waiting); jne start; cmp eax,-9000 (the music's volume); jle start
    static const int16_t code[] = {0x39, 0xBE, 0xE8, 0x07, 0x00, 0x00, 0x75, 0x46, 0x3D, 0xD8, 0xDC, 0xFF, 0xFF, 0x7E, 0x3F};
    uint8_t* at = FindCode(code);
    const uint8_t jmp = 0xEB;
    LOG("battle start: %s", Patched("battle start", at && PatchBytes(at + 6, &jmp, 1)) ? "does not wait for the music" : "not recognised");
}

// Before its window opens, the game chooses its graphics detail level by the speed
// of the processor. With neither of them saved it measures: 5 s of waiting with
// the highest priority. That is every program's first start on a PC, and each
// start if saving fails (the speed goes to HKEY_LOCAL_MACHINE). The function
// returns the last result at once if there is one: here it gets one from Windows.
void KnowProcessorSpeed() {
    // push ebp; mov ebp,esp; sub esp,20h; mov al,[known]; test al,al; je; fld [speed]; fcomp
    static const int16_t code[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0xA0, -1, -1, -1, -1, 0x84, 0xC0, 0x74, 0x1D, 0xDD, 0x05, -1, -1, -1, -1, 0xDC, 0x1D};
    const uint8_t* at = FindCode(code);
    if (!at) { LOG("processor speed: not recognised"); Patched("processor speed", false); return; }
    DWORD mhz = 0, size = sizeof(mhz);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, nullptr, &mhz, &size) != ERROR_SUCCESS || mhz < 1000)
        mhz = 1000;                       // the highest level begins at 310
    *At<double*>(at, 17) = mhz;
    *At<uint8_t*>(at, 7) = 1;
    LOG("processor speed: %lu MHz, not measured", mhz);
    Patched("processor speed", true);
}

// The engine's panel system: the screen shown (+10h) and the dialog over it
// (+1Ch, null if there is none). Panels have names (+1Ch in the panel).
const uint8_t* g_panels = nullptr;

const char* PanelName(int field) {
    const uint8_t* panel = g_panels ? At<const uint8_t*>(g_panels, field) : nullptr;
    return panel ? At<const char*>(panel, 0x1C) : nullptr;
}
const uint8_t* const* g_game = nullptr;
// the world being played, null in the menus; +28h: paused
const uint8_t* World() {
    return g_game && *g_game ? At<const uint8_t*>(*g_game, 0x420) : nullptr;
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
    const float spacing = H / 600.0f;
    const auto f = std::bit_cast<uint32_t>(spacing);
    const uintptr_t m = L.techTree;
    int n = 0;
    for (uintptr_t at : {m, m + 0x562}) n += PatchImm(at, 0x300, 0x3FF);
    for (uintptr_t at : {m + 0xD8, m + 0x57C}) n += PatchImm(at, 0x400, 0x7FFFFFFF);
    n += PatchImm(m + 0x56B, 0x3FA3D70A, f);   // spacing with the 768 set
    n += PatchImm(m + 0x585, 0x3FDA740E, f);   // ... and the 1024 set
    LOG("technology tree: %d of 6 places patched, spacing %.3f", n, spacing);
    Patched("technology tree", n == 6);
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
    int r[4], size[2];
    memcpy(r, panel + 0x0C, sizeof(r));
    const auto area = At<const uint8_t*>(panel, 0x20);
    const int picture = At<int>(panel, 0x15C);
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
    static const uint8_t draw[] = {0x51, 0x55, 0x56, 0x8B, 0xF1}, back[] = {0x83, 0xEC, 0x18, 0x53, 0x55};
    if (PatchCheck(L.textPanel, draw, sizeof(draw)) && PatchCheck(L.textPanelBack, back, sizeof(back))) {
        g_panelBack = (PanelFn)HookFunction(L.textPanelBack, back, sizeof(back), (void*)&PanelBackHook);
        if (g_panelBack) g_panelDraw = (PanelFn)HookFunction(L.textPanel, draw, sizeof(draw), (void*)&PanelDrawHook);
    }
    LOG("tooltip box: %s", Patched("tooltip", g_panelDraw) ? "ok" : "skipped");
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
        const auto list = At<const uint8_t*>(view, 0x354 + 4 * i);
        if (!list) return;
        blocks[i] = At<uint8_t* const*>(list); sizes[i] = At<const int*>(list, 4); count[i] = At<int>(list, 8);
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
bool g_newDialog = false;              // a menu or window has opened or closed since the last picture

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

// True: the view has another place now.
bool PlaceView(uint8_t* view) {
    RECT all, now, need;
    if (!ViewPlace(view, all, now, need)) return false;
    g_wholeDrawn = EqualRect(&need, &all);   // each time: a new battle starts with a new view
    const bool moved = !EqualRect(&now, &need);
    if (moved) {
        if (!g_wholeDrawn) Zoom::Drawn(need);
        const auto place = At<PlaceFn>(*(uint8_t**)view, 0x0C);
        place(view, nullptr, need.left, need.top, need.right - need.left, need.bottom - need.top);
        const int edges[4] = {0, 0, (int)all.right - 1, (int)all.bottom - 1};
        memcpy(view + 0x24, edges, sizeof(edges));
        now = need;
    }
    const auto area = At<const uint8_t*>(view, 0x20);
    DDSurface* target = area ? At<DDSurface*>(area, 0x3C) : nullptr;
    if (target && !EqualRect(&now, &all)) TextOverlay::Wipe(target, all, now);
    return moved;
}

// Expanding Fronts at its own resolution: how large the picture and the battlefield
// are is known when the first battle is drawn.
void LearnSize(const uint8_t* view) {
    const char* name = ScreenName();
    int r[4], size[2];
    memcpy(r, view + 0x0C, sizeof(r));
    const auto area = At<const uint8_t*>(view, 0x20);
    if (!area || !name || strcmp(name, "Game Screen") != 0) return;
    memcpy(size, area + 0x18, sizeof(size));
    static bool said = false;
    if (!said) { said = true; LOG("map view at %d,%d %dx%d of %dx%d", r[0], r[1], r[2], r[3], size[0], size[1]); }
    if (r[0] == 0 && r[1] == 0 && r[2] == size[0]) Zoom::Adopt(size[0], size[1], r[3]);
}

void __fastcall ViewDrawHook(uint8_t* view, void* edx) {
    g_view = view;
    if (Zoom::Waiting() || Zoom::Adopted()) LearnSize(view);
    const bool moved = Zoom::On() && PlaceView(view);
    ClearObjects(view);
    // After drawing, the view looks for the object under the mouse in the list of the
    // last picture (+358h): +35Ch found, +360h which one, +36Ch its hint. When the view
    // has just moved, the places in that list are wrong. It finds nothing, and the game
    // hides the hint at the bottom left and shows it again only 1/8 s after that. So
    // what was there before stays for this one picture.
    int under[2], hint;
    memcpy(under, view + 0x35C, sizeof(under)); memcpy(&hint, view + 0x36C, sizeof(hint));
    g_viewDraw(view, edx);
    if (moved) { memcpy(view + 0x35C, under, sizeof(under)); memcpy(view + 0x36C, &hint, sizeof(hint)); }
}

void* __fastcall ViewDeleteHook(uint8_t* view, void* edx, int flags) {
    if (view == g_view) g_view = nullptr;
    return g_viewDelete(view, edx, flags);
}

// The background around the view, black instead of the pink the engine fills it with. With a
// common camera (camera.cpp) a menu shows the battlefield at 100%, where more of it would be
// seen than the players have agreed on. Texts there stay.
void Blacken(const RECT& all, const RECT& part) {
    const auto area = At<const uint8_t*>(g_view, 0x20);
    DDSurface* s = area ? At<DDSurface*>(area, 0x3C) : nullptr;
    if (!s || s->w_ < all.right || s->h_ < all.bottom) return;
    if (part.left <= 0 && part.top <= 0) return;
    const uint8_t pink = s->bits_[0];
    int black = 0, least = 766;
    if (const DDPalette* pal = State().primaryPal)
        for (int i = 0; i < 256; i++) { const PALETTEENTRY& e = pal->entries_[i]; if (e.peRed + e.peGreen + e.peBlue < least) { least = e.peRed + e.peGreen + e.peBlue; black = i; } }
    for (int y = 0; y < all.bottom; y++) {
        uint8_t* row = s->bits_ + (size_t)y * s->pitch_;
        const bool beside = y >= part.top && y < part.bottom;
        std::replace(row, row + (beside ? part.left : all.right), pink, (uint8_t)black);
        if (beside) std::replace(row + part.right, row + all.right, pink, (uint8_t)black);
    }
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
    const bool black = g_newDialog && Zoom::HidesRest();
    g_newDialog = false;
    if (!ViewPlace(g_view, all, now, need) || (EqualRect(&now, &need) && !black)) return;
    busy = true;
    for (int field : {0x10, 0x1C}) {
        const auto panel = At<uint8_t*>(g_panels, field);
        At<RedrawFn>(*(uint8_t**)panel, 0x2C)(panel, nullptr, 2);
        At<PanelFn>(*(uint8_t**)panel, 0x60)(panel, nullptr);
        if (field == 0x10 && Zoom::HidesRest()) Blacken(all, need);      // before the window on it
    }
    busy = false;
}

void ApplyMapView(const ExeLayout& L) {
    // draw(): "push esi; mov esi,ecx; call"; compared where the table points to
    static const uint8_t draw[] = {0x56, 0x8B, 0xF1, 0xE8};
    uint32_t at[16];
    if (IsBadReadPtr((void*)L.mapView, sizeof(at))) { LOG("map view: not found"); Patched("map view", false); return; }
    memcpy(at, (void*)L.mapView, sizeof(at));
    if (IsBadReadPtr((void*)(uintptr_t)at[15], sizeof(draw)) || memcmp((void*)(uintptr_t)at[15], draw, sizeof(draw))) { LOG("map view: not recognised"); Patched("map view", false); return; }
    g_viewDelete = (DeleteFn)(uintptr_t)at[0];
    g_viewDraw = (PanelFn)(uintptr_t)at[15];
    const auto del = (uintptr_t)&ViewDeleteHook, hook = (uintptr_t)&ViewDrawHook;
    const bool ok = PatchBytes((void*)L.mapView, &del, 4) && PatchBytes((void*)(L.mapView + 0x3C), &hook, 4);
    LOG("map view: %s", Patched("map view", ok) ? "ok" : "failed");
}

// Only looks at the engine's state, changes nothing.
void WatchScreens(const ExeLayout& L) {
    static const uint8_t mov = 0xB9, after[] = {0x33, 0xFF, 0xE8};   // mov ecx,imm32; xor edi,edi; call
    if (!PatchCheck(L.panelSystem, &mov, 1) || !PatchCheck(L.panelSystem + 5, after, sizeof(after))) {
        LOG("screens: not recognised");
        Patched("screens", false);
        return;
    }
    Patched("screens", true);
    g_panels = At<const uint8_t*>((void*)L.panelSystem, 1);
    g_game = (const uint8_t* const*)L.game;
}

void ApplyScreens(const ExeLayout& L) {
    static const uint8_t prologue[] = {0x81, 0xEC, 0x10, 0x08, 0x00, 0x00};
    g_fade = (FadeFn)HookFunction(L.fade, prologue, sizeof(prologue), (void*)&FadeHook);
    LOG("fades: %s", Patched("fades", g_fade) ? "empty ones skipped" : "not found");
    WatchScreens(L);
}

// [Debug] CameraTrace=1: the map view's pixel position at every screen copy,
// for tools/test (camera.csv: ms, x, y).
bool g_trace = false;

// Save Game during a battle, and the pages of the scenario editor. With zoom the game's
// picture is larger than the display, and these screens fill all of it: their layout, made
// for 800x600, is stretched, but the texts keep their size, so they were tiny on the
// display. Here such a screen gets the display's size instead, in the top left corner, and
// only that corner is shown (Zoom::Picture::Corner). A question over it, which the engine
// puts in the middle of the whole picture, goes to the middle of that corner.
//   setup(area, parent, art file, art number, mode, x, y, w, h, flag); area +18h, +1Ch: its size
//   mode 1: as large as the area; 0: at x, y (-1: in the middle) with w, h
//   panel +14h, +18h: its size
constexpr int kPageArt = 50030;      // the background all of these have, and no other screen of a battle
typedef int(__fastcall* SetupFn)(uint8_t* panel, void* edx, const uint8_t* area, uint8_t* parent, const char* art, int number, int mode, int x, int y, int w, int h, int flag);
SetupFn g_panelSetup = nullptr;

// Is the screen on top such a page?
bool IsPage() {
    const uint8_t* screen = g_panelSetup && g_panels ? At<const uint8_t*>(g_panels, 0x10) : nullptr;
    return screen && At<int>(screen, 0x14) == Zoom::DisplayW() && At<int>(screen, 0x18) == Zoom::DisplayH();
}

int __fastcall PanelSetupHook(uint8_t* panel, void* edx, const uint8_t* area, uint8_t* parent, const char* art, int number, int mode, int x, int y, int w, int h, int flag) {
    const int W = Zoom::InternalW(), H = Zoom::InternalH(), dw = Zoom::DisplayW(), dh = Zoom::DisplayH();
    if (area && At<int>(area, 0x18) == W && At<int>(area, 0x1C) == H) {
        const char* name = At<const char*>(panel, 0x1C);
        if (mode == 1 && !parent && (number == kPageArt || (name && strcmp(name, "Scenario Editor Screen") == 0))) {
            Resources::PageSize(dw, dh);
            const int ok = g_panelSetup(panel, edx, area, parent, art, number, 0, 0, 0, dw, dh, flag);
            Resources::PageSize(0, 0);
            return ok;
        }
        if (mode == 0 && w > 0 && h > 0 && IsPage()) {
            if (x == -1 || abs(x - (W - w) / 2) <= 2) x = (dw - w) / 2;
            if (y == -1 || abs(y - (H - h) / 2) <= 2) y = (dh - h) / 2;
        }
    }
    return g_panelSetup(panel, edx, area, parent, art, number, mode, x, y, w, h, flag);
}

void ApplyPages(const ExeLayout& L) {
    if (!Zoom::On() || (Zoom::InternalW() == Zoom::DisplayW() && Zoom::InternalH() == Zoom::DisplayH())) return;
    static const uint8_t prologue[] = {0x81, 0xEC, 0xD0, 0x0C, 0x00, 0x00};      // sub esp,0CD0h
    g_panelSetup = (SetupFn)HookFunction(L.panelSetup, prologue, sizeof(prologue), (void*)&PanelSetupHook);
    LOG("full-screen pages with zoom: %s", Patched("full-screen pages with zoom", g_panelSetup) ? "at the display's size" : "not found");
}

// The picture of the bottom panel in a battle. The engine has a set for each of its sizes and
// compares both sides of the screen with them:
//   from 1600x1200   51150 + the civilization's set of art: pictures that the original does not
//                    have, and numbers that Expanding Fronts uses for civilizations 11 to 15 of
//                    the next kind
//   from 1280x1024   51140 + the player's civilization, 1280x250
//   below that       the smaller panels of 1024x768 and 800x600
// The resource hook widens the second kind, and the layout is made for it. So it is taken at every
// widescreen size, also below 1024 lines (1366x768, 1600x900), where the engine would take a
// small panel: that one stayed small, with bare background beside it.
void ApplyPanelSet(const ExeLayout& L, int W) {
    static const uint8_t large[] = {0x3D, 0x40, 0x06, 0x00, 0x00, 0x7C, 0x27};                  // cmp eax,640h; jl to the 1280 kind
    static const uint8_t height[] = {0x81, 0x7E, 0x18, 0x00, 0x04, 0x00, 0x00, 0x7C};     // cmp [esi+18h],400h; jl to the smaller ones
    static const uint8_t jmp = 0xEB, nop[] = {0x90, 0x90};
    const uintptr_t tall = L.panelSet + 0x35;
    const bool set = PatchCheck(L.panelSet, large, sizeof(large)) && PatchBytes((void*)(L.panelSet + 5), &jmp, 1);
    const bool lines = !set || W < 1280 || (PatchCheck(tall, height, sizeof(height)) && PatchBytes((void*)(tall + 7), nop, sizeof(nop)));
    if (!Patched("panel pictures", set && lines)) LOG("panel pictures: %s", set ? "height not found" : "not found");
}

// Widescreen, zoom and what depends on the size of the game's picture.
void ApplyScreenSize(const ExeLayout& L) {
    Zoom::Init();
    int W = Zoom::InternalW(), H = Zoom::InternalH();   // == GameWidth x GameHeight unless zooming
    bool widescreen = CfgBool("Fixes", "Widescreen", true) && W >= 800 && H >= 600 && !(W == 1280 && H == 1024);
    static const uint8_t resPrologue[] = {0x83, 0xEC, 0x08, 0x8D, 0x44, 0x24, 0x0C};
    // The resource hook serves the widescreen layout table and panels.
    if (widescreen) Patched("widescreen: interface",
        Resources::Install(L.resGetter, L.gameFree, L.gameMalloc, resPrologue, sizeof(resPrologue), widescreen ? W : 0, widescreen ? H : 0, Zoom::DisplayW(),
                           widescreen ? std::initializer_list<uint32_t>{L.layoutTableId} : std::initializer_list<uint32_t>{}));
    ApplyTooltip(L);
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
    ApplyPanelSet(L, Zoom::DisplayW());
    ApplyTechTree(L, H);
    ApplyPages(L);
    LOG("widescreen: %d/%d immediate sites patched for %dx%d", ok, (int)L.sites.size(), W, H);
    Patched("widescreen: size", ok == (int)L.sites.size());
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
    const auto w = At<const uint8_t*>(game, 0x420), options = At<const uint8_t*>(game, 0x24);
    *g_autoSave.on = 0;
    // the game's multiplayer flag (+B48h) stays 0 in a local network
    if (!w || !options || NetLog::NetworkGame(game)) return;
    // The world's +0Ch is the network part, its +1614h the recorder: first word 1 while it
    // records, second one while a recorded game is watched. Nothing to save then.
    const auto net = At<const uint8_t*>(w, 0x0C);
    const auto recorder = net ? At<const uint8_t*>(net, 0x1614) : nullptr;
    if (recorder && *(const int*)(recorder + 4)) return;
    const uint32_t t = At<uint32_t>(w, 0x10), now = GetTickCount();
    // Time counts while the world's time moves, so not while it is paused or in a menu. It
    // stands still between two of its steps too: at 20 fps only every third update moves it.
    if (w != world || t < time) { played = 0; tick = now; }          // another battle
    else if (t != time) { played += std::min<uint32_t>(now - tick, 1000); tick = now; }
    world = w; time = t;
    if (played < g_autoSave.every) return;
    played = 0;
    *g_autoSave.number = AutoSaveNumber((const char*)options + 0xB3A) - 1;   // "savegame\"; the engine adds 1
    *g_autoSave.interval = 0;
    *g_autoSave.on = 1;
    LOG("autosave %u, game time %u s", (unsigned)*g_autoSave.number + 1, (unsigned)(t / 1000));
}

void ApplyAutoSave(const ExeLayout& L) {
    const double minutes = CfgFloat("Fixes", "AutoSaveMinutes", 0);
    if (!(minutes > 0)) return;
    const uintptr_t at = L.autoSave;
    auto is = [&](int offset, std::initializer_list<uint8_t> bytes) { return PatchCheck(at + offset, bytes.begin(), bytes.size()); };
    auto address = [&](int offset) { return At<uint32_t>((const void*)at, offset); };
    const int32_t getter = At<int32_t>((const void*)at, 0x55);
    static const uint8_t multiplayer[] = {0x8B, 0x81, 0x48, 0x0B, 0, 0, 0xC3};     // mov eax,[ecx+B48h]; ret
    if (!is(0, {0x39, 0x1D}) || !is(0x0C, {0x8B, 0x95, 0x20, 0x04, 0, 0, 0x8B, 0x0D}) || !is(0x18, {0x8B, 0x42, 0x10, 0x8B, 0x15}) ||
        !is(0x2B, {0x8B, 0x3D}) || !is(0x54, {0xE8}) || !is(0x6D, {0x51, 0x68}) || !PatchCheck(at + 0x59 + getter, multiplayer, sizeof(multiplayer))) {
        LOG("autosave: not recognised");
        Patched("autosave", false);
        return;
    }
    auto& a = g_autoSave;
    a.on = (uint32_t*)address(2); a.interval = (uint32_t*)address(0x14); a.number = (uint32_t*)address(0x2D);
    a.every = (uint32_t)(std::min(std::max(minutes, 0.1), 120.0) * 60000);
    a.files = std::min(std::max(CfgInt("Fixes", "AutoSaveFiles", 5), 1), 99);
    // its own name, with the type of the program: ga1, gax or ga2
    const char* own = (const char*)address(0x6F);
    const char* type = strrchr(own, '.');
    if (!type || strlen(type) > 5) { Patched("autosave", false); return; }
    snprintf(a.mask, sizeof(a.mask), "Autosave %%d%s", type);
    const uint32_t mask = (uint32_t)(uintptr_t)a.mask, on = (uint32_t)(uintptr_t)a.on;
    if (!PatchBytes((void*)(at + 0x6F), &mask, 4)) { Patched("autosave", false); return; }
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

void ApplyFtol(const ExeLayout& L) {
    if (!IsProcessorFeaturePresent(PF_SSE3_INSTRUCTIONS_AVAILABLE)) { LOG("faster number conversion: not with this processor"); return; }
    const bool ok = PatchCheck(L.ftol, kFtol, sizeof(kFtol)) && PatchBytes((void*)L.ftol, kFastFtol, sizeof(kFastFtol));
    LOG("faster number conversion: %s", Patched("number conversion", ok) ? "ok" : "skipped");
}

// At the start of a match (0x519BF0) the game mixes the 8 places of its room, to give out
// random teams: ten times it swaps two entries of a list on its stack, both chosen with
// "8 * rand() / 32767". The highest number of rand() is 32767, and gives entry 8, behind the
// list. That is the function's return address: it was swapped with the number of a place,
// and the game jumped to address 0 to 7. One start in about 1600 crashed like that. For
// these two calls the highest number is now one less, which gives entry 7. All other
// numbers stay the same, so the teams are what they would have been.
int(__cdecl* g_shuffleRand)() = nullptr;
int __cdecl ShuffleRand() { return std::min(g_shuffleRand(), 0x7FFE); }

void ApplyShuffle(const ExeLayout& L) {
    const uintptr_t first = L.shuffle, second = first + 0x2A;
    const auto calls = [&](uintptr_t at) {
        static const uint8_t after[] = {0x0F, 0xAF, 0xF0, 0xB8, 0x03, 0x00, 0x01, 0x80};      // imul esi,eax; mov eax,the number for "/ 32767"
        const uint8_t call = 0xE8;
        return PatchCheck(at, &call, 1) && at + 5 + At<int32_t>((void*)at, 1) == L.rand && PatchCheck(at + 5, after, sizeof(after));
    };
    bool ok = calls(first) && calls(second);
    if (ok) {
        g_shuffleRand = (int(__cdecl*)())L.rand;
        ok = PatchJump(first, (void*)&ShuffleRand, 5, true) && PatchJump(second, (void*)&ShuffleRand, 5, true);
    }
    LOG("crash at the start of a match: %s", Patched("start of a match", ok) ? "fixed" : "not recognised");
}

void ApplyEngine(const ExeLayout& L) {
    LOG("engine patches for %s", L.name);
    ApplyFtol(L);
    ApplyFrameRate(L);
    ApplySmoothScroll(L);
    ApplyScrollKeys(L.keyScroll);
    ApplyViewRounding(L);
    ApplyScreens(L);
    ApplyMapView(L);
    ApplyAutoSave(L);
    ApplyShuffle(L);
    NetLog::Apply(L.game, L.rand);
    LargeBattle::Apply();
    MapGround::Apply(L.game, L.groundRule, L.mapMaker, L.seen);
    NetTurn::Apply(L.loop, L.turnCalc, L.turnEnd);
    Camera::Apply(L.chatSend, L.chatShow);
    NetFix::NoteErrors(L.playError);
    g_trace = CfgBool("Debug", "CameraTrace", false);
    Effects::InstallEngineHooks(L.blitter, L.blitState);
    ApplyScreenSize(L);
}

// EF's program asks a list of its own whether a unit may attack another one (0x41C593
// jumps to 0x7B2170). It reads the list from Data\ground-to-air.txt when it is first
// needed, and that overwrites ecx, which still holds the kind of the attacker (used at
// 0x41C5E3). So the first answer after the start of the program depended on what closing
// the file left in ecx, and was often a wrong "no". The program asks outside the
// simulation too, at other moments on each PC. In a network game the wrong answer could so
// reach the simulation of one PC only: an animal attacked there and not here, and the
// players lost sync. ecx is kept here, so the first answer is right too.
void ApplyFirstAttack() {
    const uintptr_t at = 0x7B2170, load = 0x7B21B0;
    static const uint8_t code[] = {0x52, 0xA1, 0x00, 0x18, 0x7B, 0x00, 0x83, 0xF8, 0x01, 0x74, 0x05, 0xE8, 0x30, 0x00, 0x00, 0x00, 0x5A};
    Cave c;
    c.u8(0x51);                                // push ecx
    c.call(load);
    c.u8(0x59);                                // pop ecx
    c.u8(0xC3);                                // ret
    const bool ok = PatchCheck(at, code, sizeof(code)) && c.From(at + 11, 5, true);
    LOG("Expanding Fronts, first attack of a game: %s", Patched("first attack", ok) ? "ok" : "not recognised");
}

// The host of a network game crashed now and then when somebody joined, and the other player
// waited on the loading screen. For a new player, the engine clears a list (0x4373A6 to 0x4373C5). EF
// numbers its messages in another way and skips that: efpatch.dll writes a jump there, EB 1E, to
// 0x4373C6. But its next change goes to the same address, by mistake, and makes that EB 1B: to
// 0x4373C3, into the middle of an instruction. The bytes there, 00 75 EC, mean add [ebp-14h],dh:
// that changes a byte in front of the engine's network object (ebp). Where no memory is in use
// there, it is a crash: in 3 of about 60 test rooms (EF 1.5.5). EF writes it after this DLL is
// loaded, so this waits for the first call of DirectDraw.
void ApplyJoin() {
    const uintptr_t at = 0x4373A6;
    static const uint8_t wrong[] = {0xEB, 0x1B}, right[] = {0xEB, 0x1E}, after[] = {0x00, 0x75, 0xEC, 0x53, 0x8B, 0xCD};
    if (!PatchCheck(at + 29, after, sizeof(after)) || !PatchCheck(at, wrong, sizeof(wrong))) {
        LOG("Expanding Fronts, crash when somebody joins: %s", PatchCheck(at, right, sizeof(right)) ? "not in this version" : "not recognised");
        return;
    }
    LOG("Expanding Fronts, crash when somebody joins: %s", PatchBytes((void*)at, right, sizeof(right)) ? "fixed" : "could not be fixed");
}

// The game's loop makes one step for each picture, and looks for messages once for each. In a
// network game with short turns it must not wait for the screen. EF's turns are from 34 ms,
// with 3 steps in them: with the wait that took 50 ms at 60 Hz, so turns were twice as long as
// they should be, and there was a fifth less game time per second, for all players. With
// FastTurns, messages were noticed up to a picture late on each PC, and turns had to allow for that.
bool g_ownTurns = false;

// Expanding Fronts is the Clone Campaigns program; efpatch.dll changes it in memory
// after this DLL is loaded. EF keeps its frame rate and nearly everything else it changes:
// see ExactCamera for the exception.
// It never touches the sprite blitter, so smooth fog works. Its "Resolution patch"
// writes to the same places as widescreen here: with that on, the screen size is
// EF's. With it off, EF leaves all of them alone (compared in memory, EF 1.5.5).
void ApplyExpandingFronts(const ExeLayout& L) {
    DWORD own = 1, size = sizeof(own);     // not set: EF was never started and will turn it on
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\LucasArts Entertainment Company LLC\\Star Wars Galactic Battlegrounds: Expanding Fronts\\Configurator",
                 L"Resolution Patch Enabled", RRF_RT_REG_DWORD, nullptr, &own, &size);
    g_ownTurns = true;
    LOG("engine patches for Expanding Fronts, screen size: %s", own ? "EF's own" : "this mod's");
    ApplyFirstAttack();
    ApplyFtol(L);
    if (CfgBool("Fixes", "SmoothScroll", true)) {
        ApplySmoothScroll(L);
        ApplyViewRounding(L);
        LOG("Expanding Fronts, exact camera: %s", Patched("exact camera", ExactCamera()) ? "ok" : "not recognised");
    }
    ApplyScrollKeys(L.keyScroll);
    ApplyScreens(L);                       // EF has not touched the fades (compared in memory, EF 1.5.5)
    ApplyMapView(L);
    ApplyAutoSave(L);
    ApplyShuffle(L);
    NetLog::Apply(L.game, L.rand);
    LargeBattle::Apply();
    MapGround::Apply(L.game, L.groundRule, L.mapMaker, L.seen);   // EF has its own netturn.cpp: turns from 34 ms, and it goes on in the background
    Camera::Apply(L.chatSend, L.chatShow, true);
    NetFix::NoteErrors(L.playError);
    g_trace = CfgBool("Debug", "CameraTrace", false);
    Effects::InstallEngineHooks(L.blitter, L.blitState);
    if (!own) { ApplyScreenSize(L); return; }
    Zoom::Wait();
    ApplyTooltip(L);
}

} // namespace

namespace Patches {
void PictureShown(void (*show)()) {
    const double finished = Milliseconds();
    show();
    NoteShown(finished, Milliseconds());
}

// The presenter shows hz pictures per second. The view is redrawn for each of
// them, or for every second, third... one, so that all are shown equally long:
// [Fixes] GameFPS=60 gives 60 at 60, 120 and 240 Hz, 72 at 144 Hz; 165 gives
// the monitor's rate up to 165 Hz and 120 at 240 Hz.
// The world moves for each of these pictures too, or for every second one above 100. With
// a fixed 16 ms, a picture every 13.3 ms (75 Hz) or 13.9 ms (144 Hz) came too early for a
// step each second time: only 38 of 75 pictures showed something new.
void SetDisplayRate(int hz) {
    int fps = CfgInt("Fixes", "GameFPS", 60);
    if (hz < 30) return;
    if (fps <= 20 || fps > 240) fps = 60;                          // the original's rate: only for scrolling
    int every = std::max(1, (int)(hz / (fps * 0.95)));
    while (hz / every > 165) every++;
    const float period = 1000.0f * every / hz;
    const uint32_t ms = (uint32_t)period;
    g_screenPictures = every;
    if (period == g_framePeriod && (!g_viewInterval || ms == *g_viewInterval)) return;
    g_framePeriod = period;
    if (!g_viewInterval) { LOG("scrolling: %.0f steps per second at %d Hz", 1000 / period, hz); return; }   // Expanding Fronts has its own frame rate
    PatchBytes(g_viewInterval, &ms, 4);
    float step = period;
    while (step < 9.5f) step += period;
    const uint8_t least = (uint8_t)(ceilf(step) - 1);              // the engine counts whole ms
    if (g_worldStep) PatchBytes(g_worldStep, &least, 1);
    LOG("frame rate: %.0f per second at %d Hz, a world step for %.0f", 1000 / period, hz, 1000 / step);
}
void Apply(GameExe exe) {
    if (exe != GameExe::Unknown) { KnowProcessorSpeed(); SkipStartMusic(); }
    if (exe == GameExe::CloneCampaigns) ApplyEngine(kCloneCampaigns);
    else if (exe == GameExe::BaseGame) ApplyEngine(kBaseGame);
    else if (exe == GameExe::ExpandingFronts) ApplyExpandingFronts(kCloneCampaigns);
    if (exe != GameExe::Unknown) PatchSummary();
}
void Started(GameExe exe) {
    if (exe == GameExe::ExpandingFronts) ApplyJoin();
}
// Is the battlefield on top, with no menu, dialog or question over it?
bool OnBattlefield() {
    const char* name = ScreenName();
    return name && strcmp(name, "Game Screen") == 0 && !DialogName();
}

static bool InEditor() {
    const char* name = ScreenName();
    return name && strcmp(name, "Scenario Editor Screen") == 0;
}

bool Playing() {
    if (!g_panels) return true;   // unknown program
    const uint8_t* world = World();
    return OnBattlefield() && world && !world[0x28];
}

// The engine pauses a battle by itself while another program is in front, and notes that at
// game +B3Ch (WM_ACTIVATEAPP: 0x429BE0 in Clone Campaigns, 0x429330 in the base game). Coming
// back it goes on, also if the game menu was opened meanwhile: the battle ran behind the menu.
// Without the note it stays paused. +B40h says if the battle was paused before the menu came;
// 0 lets the menu start it again when it closes, as after a plain F10.
void KeepMenuPause() {
    const char* dialog = DialogName();
    if (!g_game || !*g_game || !dialog || strcmp(dialog, "Menu Dialog") != 0) return;
    uint8_t* game = const_cast<uint8_t*>(*g_game);
    if (At<uint32_t>(game, 0xB3C) != 1) return;                    // the player had paused, or a network game
    const uint32_t none = 0;
    memcpy(game + 0xB3C, &none, 4);
    memcpy(game + 0xB40, &none, 4);
    LOG("back in the game: it stays paused, the menu is open");
}

// A player joins a room: the game connects, then waits on its loading screen for the list of
// players from the host (docs/GameEngine.md, "Joining a game"). If that never comes, it waited
// until somebody pressed Esc. The main menu has a note that it waits (+A1Ch, set at 0x51228F in
// Clone Campaigns and 0x510BEF in the base game) and since when (+A20h), but nothing reads the
// time. Joining through another program ends after 30 seconds (0x5EF35E), so this does too.
// WM_USER with 0x17B4 is what the game sends itself when the host turns the player away: its
// handler (0x51280C) leaves the match, goes back to the menu and says "Unable to join game."
void WatchJoin(HWND hwnd) {
    static bool waits = false;
    static DWORD since = 0;
    const char* name = ScreenName();
    const uint8_t* menu = nullptr;
    if (name && strcmp(name, "Status Screen") == 0)
        if (const uint8_t* end = At<const uint8_t*>(g_panels, 0x14))        // the list of all panels: +0 the panel, +8 the next one
            for (const uint8_t* n = At<const uint8_t*>(end, 8); n && n != end && !menu; n = At<const uint8_t*>(n, 8)) {
                const uint8_t* panel = At<const uint8_t*>(n, 0);
                const char* its = panel ? At<const char*>(panel, 0x1C) : nullptr;
                if (its && strcmp(its, "Main Menu") == 0) menu = panel;
            }
    if (!menu || At<uint32_t>(menu, 0xA1C) != 1) { waits = false; return; }
    if (!waits) { waits = true; since = GetTickCount(); }
    if (GetTickCount() - since < 30000) return;
    waits = false;
    LOG("joining: no answer from the host for 30 seconds, back to the menu");
    PostMessageA(hwnd, WM_USER, 0x17B4, 0);
}

void TrackScreen() {
    if (g_game) NetLog::Watch(*g_game, OnBattlefield());
    if (g_game && *g_game) Camera::Look(*g_game, OnBattlefield(), InEditor());
    if (g_game) Presenter::Get().Hurry((g_ownTurns || NetTurn::Short()) && NetLog::NetworkGame(*g_game));
    if (Zoom::AfterMenu()) Presenter::Get().FrameReady(false);
    const char *name = ScreenName(), *dialog = DialogName();
    if (!name) return;
    if (!dialog) dialog = "";
    static char last[40], lastDialog[40];
    if (strncmp(last, name, sizeof(last) - 1) == 0 && strncmp(lastDialog, dialog, sizeof(last) - 1) == 0) return;
    snprintf(last, sizeof(last), "%s", name);
    snprintf(lastDialog, sizeof(lastDialog), "%s", dialog);
    LOG("screen: %s%s%s", last, *dialog ? " / " : "", lastDialog);
    g_loadingScreen = strcmp(name, "Status Screen") == 0;
    g_newDialog = true;
    Zoom::SetMenu(!OnBattlefield(), strcmp(lastDialog, "Send Quick Message Dialog") == 0);
    // The technology tree, loading and others fill the picture: no battlefield to cut out
    const bool battle = strcmp(name, "Game Screen") == 0 || InEditor();
    Zoom::SetPicture(IsPage() ? Zoom::Picture::Corner : battle ? Zoom::Picture::Battle : Zoom::Picture::Whole);
    Window::PlaceLines();
}
} // namespace Patches
bool Patches::ShownPart(RECT& part) {
    RECT all, need;
    return g_view && Zoom::On() && OnBattlefield() && ViewPlace(g_view, all, part, need) && !EqualRect(&part, &all);
}
void Patches::BeforePicture() { PaintUnderDialog(); }

// [Debug] CameraTrace=1, for tools/test: where the map view is in every picture that the game
// copies to the screen (camera.csv), and in every one that the presenter takes from there
// (shown.csv). They differ when the game doesn't wait for the screen, in network games.
static const uint8_t* TracedView() {
    const uint8_t* view = SwgbmMapView ? SwgbmMapView : g_view;    // the second without smooth scrolling
    return g_trace && Patches::OnBattlefield() ? view : nullptr;   // after a battle the view is freed memory
}
static void Trace(FILE* f, int x, int y) {
    static LARGE_INTEGER q = [] { LARGE_INTEGER n; QueryPerformanceFrequency(&n); return n; }();
    if (!f) return;
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    fprintf(f, "%.2f,%d,%d\n", t.QuadPart * 1000.0 / q.QuadPart, x, y);
    fflush(f);
}
static struct { bool any; int x, y; } g_copied;                    // the picture on the primary surface, under its lock
void Patches::TraceCamera() {
    const uint8_t* view = TracedView();
    if (!view) return;
    static FILE* f = _wfopen((GameDir() + L"\\camera.csv").c_str(), L"w");
    Trace(f, At<int>(view, 0xF8), At<int>(view, 0xFC));
}
void Patches::TraceShown() {
    if (!g_copied.any) return;
    static FILE* f = _wfopen((GameDir() + L"\\shown.csv").c_str(), L"w");
    Trace(f, g_copied.x, g_copied.y);
}
void Patches::PictureCopied() {
    if (const uint8_t* view = TracedView()) g_copied = {true, At<int>(view, 0xF8), At<int>(view, 0xFC)};
    if (g_wholeDrawn) Zoom::Drawn({0, 0, 0, 0});
    g_wholeDrawn = false;
}

} // namespace swgbm
