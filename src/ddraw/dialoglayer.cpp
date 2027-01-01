// The window over the battlefield as a picture of its own (see dialoglayer.h).
//
// Addresses: Clone Campaigns, the base game's are in patches.cpp.
//   panel system   +10h the screen, +1Ch the window on it
//   panel          +0Ch x, y, width, height   +1Ch name   +20h draw area (its +3Ch: the surface)
//                  +2Ch of its table: redraw(how)   +38h how (0: nothing to draw, 2: everything)
//                  +3Ch the child that is in front   +58h its children (+0 the panel, +8 the next)
//   game           +30h in front (0: the player is in another program)   +1B4h net (its +1E3Ch: 5 in a match)
//
// The battle's screen is painted by 0x4F7E60: itself, then its children in order, the window last.
// If the map view is not active (+78h, 0x4B7440), because a window is in front, it paints only the
// window, and the part that lets the world go on (0x4F8290) doesn't ask for a new picture at its end
// (0x4F8DA1). Only the chat line and the help window are exceptions. So the original shows a
// still picture behind a menu, also in a network game, which goes on behind it. Here both places
// get "active" in a network game. Only these two: mouse and keys still go to the window.
//
// In another program. WM_PAINT does nothing while the keyboard belongs to another window (GetFocus,
// 0x428AD5), and nothing while +30h is 0: 0x428402 at its start, 0x4F7E8D in the battle's screen,
// 0x4B6A2A in all other panels. So OnPaint calls it with +30h at 1 in a network game, and only then:
// the rest of the engine must know that the player is away. The pointer has to stay out (+1FCh), its
// surfaces are gone by then (0x49EB00). Its flag for "in the picture" is +1F0h.
//
// How the window is separated. All of it is in one surface, and most pictures change only parts:
//   before the screen is painted   the clean battlefield goes back to where the window is
//   before the window is painted   that place is kept as the clean battlefield, and the window,
//                                  as it was, is put over it again
//   when the picture is shown      the battlefield is copied with the clean part (Take, PutBack)
// A window's panel is larger than what is seen of it: it has round corners and a margin. To know
// where it draws nothing, it is painted twice the first time, over two different colours. The
// presenter shows the zoomed battlefield there.
// The pointer is painted after that, over everything, at its place in the game's picture. The
// window and the battlefield have different scales, so at the window's edge it would be cut in two:
// what differs from the picture before it is the pointer, and the text layer shows it as a whole.
#include "dialoglayer.h"
#include "ddraw_impl.h"
#include "hook.h"
#include "netlog.h"
#include "renderer.h"
#include "textoverlay.h"
#include "window.h"
#include "zoom.h"
#include <algorithm>

namespace swgbm { namespace DialogLayer {
namespace {
typedef int(__fastcall* PaintFn)(uint8_t* panel, void* edx);
typedef int(__fastcall* ActiveFn)(uint8_t* view, void* edx);
typedef void(__fastcall* RedrawFn)(uint8_t* panel, void* edx, int how);
PaintFn g_screenPaint = nullptr, g_panelPaint = nullptr;
ActiveFn g_viewActive = nullptr;
const uint8_t* g_panels = nullptr;
uint8_t* const* g_game = nullptr;

// A part of a surface, kept
struct Piece {
    RECT r = {};
    std::vector<uint8_t> px;
    int W() const { return r.right - r.left; }
    void From(const DDSurface* s, const RECT& at) {
        r = at;
        px.resize((size_t)W() * (r.bottom - r.top));
        for (int y = r.top; y < r.bottom; y++) memcpy(&px[(size_t)(y - r.top) * W()], s->bits_ + (size_t)y * s->pitch_ + r.left, W());
    }
    void To(DDSurface* s) const {
        for (int y = r.top; y < r.bottom; y++) memcpy(s->bits_ + (size_t)y * s->pitch_ + r.left, &px[(size_t)(y - r.top) * W()], W());
    }
};
Piece g_clean;                     // the battlefield where the window is
Piece g_window;                    // the window
std::vector<uint8_t> g_hole;       // of it: 1 where it draws nothing
Piece g_pointer;                   // while the picture is copied: what was where the pointer is
const uint8_t* g_dialog = nullptr; // the window that g_clean belongs to; null: there is none
DDSurface* g_surface = nullptr;    // where all this is
std::vector<uint8_t> g_before;     // the whole picture, before the pointer is painted
bool g_painting = false, g_pending = false;      // inside paint() of the screen; g_window waits to be put back

void Flush() { EnterCriticalSection(&State().lock); DDSurface::FlushShift(); LeaveCriticalSection(&State().lock); }

DDSurface* SurfaceOf(const uint8_t* panel) {
    const auto area = At<const uint8_t*>(panel, 0x20);
    return area ? At<DDSurface*>(area, 0x3C) : nullptr;
}

// The window in front that gets a layer, and where it is in the game's picture.
const uint8_t* Window_(RECT& r) {
    const uint8_t* screen = g_panels ? At<const uint8_t*>(g_panels, 0x10) : nullptr;
    const uint8_t* dialog = screen ? At<const uint8_t*>(g_panels, 0x1C) : nullptr;
    if (!dialog || !Zoom::On()) return nullptr;
    const char *name = At<const char*>(screen, 0x1C), *its = At<const char*>(dialog, 0x1C);
    // the chat line lies at the edge of the battlefield, like the texts there
    if (!name || strcmp(name, "Game Screen") || (its && !strcmp(its, "Send Quick Message Dialog"))) return nullptr;
    int at[4];
    memcpy(at, dialog + 0x0C, sizeof(at));
    r = {at[0], at[1], at[0] + at[2], at[1] + at[3]};
    if (at[2] <= 0 || at[3] <= 0 || r.left < 0 || r.top < 0 || r.right > Zoom::InternalW() || r.bottom > Zoom::InternalH() || at[2] > Zoom::InternalW() - 2 * Frame::kPad) return nullptr;
    return dialog;
}

bool NetworkBattle() {
    const uint8_t* game = g_game ? *g_game : nullptr;
    return game && At<const uint8_t*>(game, 0x420) && NetLog::NetworkGame(game) && At<uint32_t>(At<const uint8_t*>(game, 0x1B4), 0x1E3C) == 5;
}

int __fastcall ViewActive(uint8_t* view, void* edx) { return g_viewActive(view, edx) || NetworkBattle(); }

bool Away(const uint8_t* game) { return game && !At<uint32_t>(game, 0x30) && NetworkBattle(); }

HWND WINAPI Focus() {
    const HWND h = GetFocus();
    return !h && g_game && Away(*g_game) ? At<HWND>(*g_game, 0x28) : h;
}

int __fastcall OnPaint(uint8_t* game, void* edx, HWND h, UINT msg, WPARAM w, LPARAM l) {
    typedef int(__fastcall* Fn)(uint8_t*, void*, HWND, UINT, WPARAM, LPARAM);
    const Fn paint = At<Fn>(*(uint8_t**)game, 0x120);
    if (!Away(game)) return paint(game, edx, h, msg, w, l);
    const uint32_t yes = 1, no = 0, pointer = At<uint32_t>(game, 0x1FC);
    memcpy(game + 0x1F0, &no, 4); memcpy(game + 0x1FC, &yes, 4); memcpy(game + 0x30, &yes, 4);
    const int result = paint(game, edx, h, msg, w, l);
    memcpy(game + 0x30, &no, 4); memcpy(game + 0x1FC, &pointer, 4);
    return result;
}

void Before(uint8_t* screen, DDSurface* s) {
    RECT r;
    const uint8_t* dialog = Window_(r);
    g_pending = false;
    if (g_dialog && s == g_surface) {
        Flush();
        g_window.From(s, g_clean.r);
        g_clean.To(s);
        g_pending = true;
    } else if (dialog && s && !At<int>(dialog, 0x38))      // it is in the picture already, and nothing is known of what is under it
        At<RedrawFn>(*(uint8_t**)screen, 0x2C)(screen, nullptr, 2);
    if (!g_pending) g_dialog = nullptr;
    g_surface = s;
}

int __fastcall ScreenPaint(uint8_t* screen, void* edx) {
    DDSurface* s = SurfaceOf(screen);
    Before(screen, s);
    g_painting = true;
    const int result = g_screenPaint(screen, edx);
    g_painting = false;
    if (g_pending) g_dialog = nullptr;             // it has closed
    g_pending = false;
    if (g_dialog) { Flush(); g_before.assign(s->bits_, s->bits_ + (size_t)s->pitch_ * s->h_); }
    return result;
}

int __fastcall PanelPaint(uint8_t* panel, void* edx) {
    RECT r;
    if (g_painting && g_surface && panel == At<const uint8_t*>(g_panels, 0x1C) && Window_(r) && r.right <= g_surface->w_ && r.bottom <= g_surface->h_) {
        Flush();
        const bool same = g_pending && panel == g_dialog && EqualRect(&r, &g_clean.r);
        g_clean.From(g_surface, r);
        if (same) {
            for (size_t i = 0; i < g_hole.size(); i++) if (g_hole[i]) g_window.px[i] = g_clean.px[i];
            g_window.To(g_surface);
        } else {
            const int all = 2;
            Piece first;
            first.r = r; first.px.assign(g_clean.px.size(), 0);
            first.To(g_surface);
            memcpy(panel + 0x38, &all, 4);
            g_panelPaint(panel, edx);
            first.From(g_surface, r);
            g_window.r = r; g_window.px.assign(g_clean.px.size(), 255);
            g_window.To(g_surface);
            memcpy(panel + 0x38, &all, 4);
            g_panelPaint(panel, edx);
            g_window.From(g_surface, r);
            g_hole.resize(g_clean.px.size());
            for (size_t i = 0; i < g_hole.size(); i++) if ((g_hole[i] = !first.px[i] && g_window.px[i] == 255)) g_window.px[i] = g_clean.px[i];
            g_window.To(g_surface);
        }
        g_pending = false;
        g_dialog = panel;
    }
    return g_panelPaint(panel, edx);
}
} // namespace

void Look() {
    RECT r = {};
    Window_(r) ? Zoom::SetWindow(r) : Zoom::SetWindow({});
}

void Forget() { g_dialog = nullptr; }

bool Ready(DDSurface* s) {
    RECT r;
    const bool yes = g_dialog && s == g_surface && Window_(r) == g_dialog && EqualRect(&r, &g_clean.r) && g_before.size() == (size_t)s->pitch_ * s->h_;
    TextOverlay::SetDialog(yes ? r : RECT{});
    if (!yes) { State().dialog.shown = false; TextOverlay::SetPointer({}); }
    return yes;
}

void Take(DDSurface* s, bool patched) {
    // the pointer
    RECT p = {s->w_, s->h_, 0, 0};
    for (int y = 0; y < s->h_; y++) {
        const uint8_t *now = s->bits_ + (size_t)y * s->pitch_, *was = &g_before[(size_t)y * s->pitch_];
        if (!memcmp(now, was, s->w_)) continue;
        int a = 0, b = s->w_;
        while (now[a] == was[a]) a++;
        while (now[b - 1] == was[b - 1]) b--;
        p = {std::min<LONG>(p.left, a), std::min<LONG>(p.top, y), std::max<LONG>(p.right, b), y + 1};
    }
    TextOverlay::Pointer pointer;
    g_pointer.r = {};
    if (p.right > p.left && p.right - p.left <= 160 && p.bottom - p.top <= 160) {       // else it is something else
        g_pointer.From(s, p);
        pointer.w = p.right - p.left; pointer.h = p.bottom - p.top;
        pointer.px = g_pointer.px;
        pointer.on.resize(pointer.px.size());
        for (int y = 0; y < pointer.h; y++) {
            uint8_t* now = s->bits_ + (size_t)(p.top + y) * s->pitch_ + p.left;
            const uint8_t* was = &g_before[(size_t)(p.top + y) * s->pitch_ + p.left];
            for (int x = 0; x < pointer.w; x++) pointer.on[(size_t)y * pointer.w + x] = now[x] != was[x];
            memcpy(now, was, pointer.w);
        }
        int gx, gy;
        Window::PointerAt(gx, gy, pointer.x, pointer.y);
        pointer.x += p.left - gx; pointer.y += p.top - gy;
    }
    TextOverlay::SetPointer(std::move(pointer));
    // the window, as it is shown: its texts are in the text layer
    const RECT& r = g_clean.r;
    g_window.From(s, r);
    auto& out = State().dialog;
    out.at = r; out.shown = true;
    out.px.resize(g_window.px.size());
    const int w = g_window.W();
    for (int y = r.top; y < r.bottom; y++) {
        const uint8_t* row = &g_window.px[(size_t)(y - r.top) * w];
        memcpy(&out.px[(size_t)(y - r.top) * w], patched ? TextOverlay::Patch(y, row, r.left, w) : row, w);
    }
    // a list that has opened can reach into the margin: then there is something after all
    out.hole.resize(g_hole.size());
    out.part = {w, r.bottom - r.top, 0, 0};
    for (size_t i = 0; i < g_hole.size(); i++) {
        if ((out.hole[i] = g_hole[i] && g_window.px[i] == g_clean.px[i])) continue;
        const int x = (int)i % w, y = (int)i / w;
        out.part = {std::min<LONG>(out.part.left, x), std::min<LONG>(out.part.top, y), std::max<LONG>(out.part.right, x + 1), y + 1};
    }
    if (out.part.right <= out.part.left) out.part = {0, 0, 1, 1};
    g_clean.To(s);
}

void PutBack(DDSurface* s) {
    g_window.To(s);
    if (!IsRectEmpty(&g_pointer.r)) g_pointer.To(s);
}

void Apply(const Places& at, uintptr_t panels, uintptr_t game) {
    // sub esp,8; push esi; mov esi,ecx | push esi; mov esi,ecx; mov eax,[esi+20h] | mov eax,[ecx+78h]; ret
    static const uint8_t screen[] = {0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1}, panel[] = {0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x20}, active[] = {0x8B, 0x41, 0x78, 0xC3}, call = 0xE8;
    // call [GetFocus]; cmp eax,ebp | call [eax+120h]
    static const uint8_t focus[] = {0xFF, 0x15}, mine[] = {0x3B, 0xC5}, paint[] = {0xFF, 0x90, 0x20, 0x01, 0x00, 0x00};
    bool ok = PatchCheck(at.screenPaint, screen, sizeof(screen)) && PatchCheck(at.panelPaint, panel, sizeof(panel));
    for (uintptr_t a : at.viewActive) ok = ok && PatchCheck(a, &call, 1) && PatchCheck(CallTarget(a), active, sizeof(active));
    ok = ok && PatchCheck(at.focus, focus, sizeof(focus)) && PatchCheck(at.focus + 6, mine, sizeof(mine)) && PatchCheck(at.onPaint, paint, sizeof(paint));
    if (ok) {
        g_panels = (const uint8_t*)panels;
        g_game = (uint8_t* const*)game;
        g_viewActive = (ActiveFn)CallTarget(at.viewActive[0]);
        g_panelPaint = (PaintFn)HookFunction(at.panelPaint, panel, sizeof(panel), (void*)&PanelPaint);
        g_screenPaint = g_panelPaint ? (PaintFn)HookFunction(at.screenPaint, screen, sizeof(screen), (void*)&ScreenPaint) : nullptr;
        ok = g_screenPaint != nullptr;
        for (uintptr_t a : at.viewActive) ok = ok && PatchJump(a, (void*)&ViewActive, 5, true);
        ok = ok && PatchJump(at.focus, (void*)&Focus, 6, true) && PatchJump(at.onPaint, (void*)&OnPaint, 6, true);
    }
    LOG("windows over the battlefield: %s", Patched("windows over the battlefield", ok) ? "ok" : "not recognised");
}
}} // namespace swgbm::DialogLayer
