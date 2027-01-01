// Window mode handling and input translation.
//
// Coordinate model: the game sees a virtual display of GameW x GameH whose
// origin is screen (0,0) and its window covering exactly that. Every user32
// call the game makes that exposes real coordinates is translated through the
// viewport the presenter actually draws the image into.
#include "window.h"
#include "inputline.h"
#include "presenter.h"
#include "hook.h"
#include "capture.h"
#include "dialoglayer.h"
#include "zoom.h"
#include "patches.h"
#include <windowsx.h>
#include <algorithm>
#include <vector>

namespace swgbm {
namespace {

HWND g_hwnd = nullptr;
WNDPROC g_gameProc = nullptr;
int g_gw = 800, g_gh = 600;
// Zoom: the game runs larger than what is shown; window sizing, fonts and
// mouse mapping work with the shown (display) size.
bool Zoomed() { return Zoom::Crops(g_gw, g_gh); }
int ShownW() { return Zoomed() ? Zoom::DisplayW() : g_gw; }
int ShownH() { return Zoomed() ? Zoom::DisplayH() : g_gh; }
bool g_windowed = false;
bool g_lockCursor = true;
bool g_active = true;
bool g_idleFix = true;
volatile LONG g_flipCounter = 0;

decltype(&GetCursorPos) pGetCursorPos = GetCursorPos;
decltype(&SetCursorPos) pSetCursorPos = SetCursorPos;
decltype(&ClipCursor) pClipCursor = ClipCursor;
decltype(&GetClientRect) pGetClientRect = GetClientRect;
decltype(&GetWindowRect) pGetWindowRect = GetWindowRect;
decltype(&ClientToScreen) pClientToScreen = ClientToScreen;
decltype(&ScreenToClient) pScreenToClient = ScreenToClient;
decltype(&SetWindowPos) pSetWindowPos = SetWindowPos;
decltype(&MoveWindow) pMoveWindow = MoveWindow;
decltype(&GetSystemMetrics) pGetSystemMetrics = GetSystemMetrics;
decltype(&PeekMessageA) pPeekMessageA = PeekMessageA;
decltype(&WindowFromPoint) pWindowFromPoint = WindowFromPoint;
decltype(&CreateWindowExA) pCreateWindowExA = CreateWindowExA;
decltype(&SendMessageA) pSendMessageA = SendMessageA;
decltype(&GetKeyboardState) pGetKeyboardState = GetKeyboardState;
decltype(&SetTimer) pSetTimer = SetTimer;
decltype(&InvalidateRect) pInvalidateRect = InvalidateRect;

// Only two bits of a key's state mean something: 0x80 (held) and 0x01 (toggled).
// The engine takes every value above 1 for a held key, in all three places where
// it asks: arrow-key scrolling (CC 0x5fd4a7), 0x464a8b and 0x616ee5. If Windows or
// Wine leaves another bit set, the map scrolls with no key held.
BOOL WINAPI H_GetKeyboardState(PBYTE keys) {
    BOOL ok = pGetKeyboardState(keys);
    if (ok && keys) for (int i = 0; i < 256; i++) keys[i] &= 0x81;
    return ok;
}

// The engine redraws the game world from a 50 ms WM_TIMER (timer id 1), i.e.
// 20 frames per second. The simulation itself advances by elapsed time, so a
// shorter interval only adds frames (smoother scrolling/animation) without
// changing game speed.
UINT_PTR WINAPI H_SetTimer(HWND h, UINT_PTR id, UINT ms, TIMERPROC fn) {
    LOG("SetTimer(hwnd=%p, id=%u, %u ms, proc=%p) from %p", h, (unsigned)id, ms, fn, __builtin_return_address(0));
    if (h && id == 1 && ms == 50 && !fn && DetectExe() != GameExe::ExpandingFronts) {
        int fps = CfgInt("Fixes", "GameFPS", 60);
        if (fps >= 20 && fps <= 240) {
            UINT n = (UINT)(1000 / fps);
            LOG("game redraw timer: %u ms -> %u ms (%d fps)", ms, n, fps);
            ms = n;
        }
    }
    return pSetTimer(h, id, ms, fn);
}

// Fonts given to child controls are scaled with the viewport so native EDIT
// text matches the size of the upscaled image. Remembered by what the font is,
// not by its handle: Windows gives a deleted font's handle to the next one.
HFONT ScaledFont(HFONT f) {
    struct Entry { LOGFONTA src; HFONT dst; };
    static std::vector<Entry> cache;
    Viewport v = Presenter::Get().CurrentViewport();
    if (!f || g_gh <= 0 || v.h <= 0) return f;
    int s1000 = (int)((int64_t)v.h * 1000 / ShownH());
    if (s1000 == 1000 && !InputLine::Drawn()) return f;     // under Wine the size may be right, but not the quality (below)
    LOGFONTA lf = {};
    if (!GetObjectA(f, sizeof(lf), &lf)) return f;
    lf.lfFaceName[LF_FACESIZE - 1] = 0;
    for (char* c = lf.lfFaceName + strlen(lf.lfFaceName); c < lf.lfFaceName + LF_FACESIZE; c++) *c = 0;   // compared as bytes
    lf.lfHeight = (LONG)((int64_t)lf.lfHeight * s1000 / 1000);
    lf.lfWidth = (LONG)((int64_t)lf.lfWidth * s1000 / 1000);
    // Wine on X11 gives ClearType strong coloured edges, unlike all other text of the game
    // (also a font without a wish, like the game's own: Wine then takes the desktop's Xft.rgba)
    lf.lfQuality = InputLine::Drawn() ? ANTIALIASED_QUALITY : CLEARTYPE_QUALITY;
    for (const Entry& e : cache) if (!memcmp(&e.src, &lf, sizeof(lf))) return e.dst;
    HFONT d = CreateFontIndirectA(&lf);
    if (!d) return f;
    cache.push_back({lf, d});
    return d;
}

bool IsGameChild(HWND h) { return g_hwnd && h && h != g_hwnd && GetParent(h) == g_hwnd && (GetWindowLongW(h, GWL_STYLE) & WS_CHILD); }

// Child controls (EDIT boxes for chat/names) are created in game coordinates;
// place them over the scaled image so clicks and caret land where drawn.
void MapChildRect(int& x, int& y, int& w, int& h) {
    int x2 = x + w, y2 = y + h;
    Window::GameToClient(x, y);
    Window::GameToClient(x2, y2);
    w = x2 - x; h = y2 - y;
}

// What the game asked for. The engine makes the line of a new screen while the old one is
// still shown, which can have another scale (zoom), and the player can resize the window.
struct Line { HWND h; int x, y, w, h_; HFONT font; bool hidden; };
std::vector<Line> g_lines;

constexpr UINT_PTR kLineTimer = 0x515A;   // see Window::PlaceLines

// Without a region nothing of the control is seen, but the player can type into it.
void HideLine(Line& l) {
    if (l.hidden) return;
    l.hidden = true;
    SetWindowRgn(l.h, CreateRectRgn(0, 0, 0, 0), TRUE);
    pSetTimer(g_hwnd, kLineTimer, 15, nullptr);
}

Line* FindLine(HWND h) {
    for (Line& l : g_lines) if (l.h == h) return &l;
    return nullptr;
}

RECT ViewportScreenRect() {
    Viewport v = Presenter::Get().CurrentViewport();
    POINT p = {v.x, v.y};
    pClientToScreen(g_hwnd, &p);
    return {p.x, p.y, p.x + v.w, p.y + v.h};
}

// Mouse lock ([Display] LockCursor): the pointer stays on the picture, in a battle
// as well as in all menus and windows, so it stops at the edge that scrolls the map
// instead of moving to the next monitor. Only another program in front (Alt+Tab, the
// Windows key) lets it go. Checked at every event that can change
// it and ten times a second: Windows drops the lock on its own (focus changes,
// security prompts, display changes) and says nothing. By a window timer: a
// paused game sleeps until a message comes.
constexpr UINT_PTR kLockTimer = 0x5158;
bool g_locked = false;    // the current lock is ours
bool g_sizing = false;    // the player drags or resizes the window
bool g_stale = false;     // the display or the settings changed while the window was minimized
RECT g_lockRect = {};

void ApplyCursorClip() {
    if (!g_hwnd) return;
    const bool want = g_lockCursor && g_active && !g_sizing && GetForegroundWindow() == g_hwnd;
    RECT now = {}, r = want ? ViewportScreenRect() : RECT{};
    GetClipCursor(&now);
    if (want && r.right > r.left && r.bottom > r.top) {
        if (g_locked && EqualRect(&now, &g_lockRect) && EqualRect(&r, &g_lockRect)) return;
        if (!pClipCursor(&r)) return;
        if (!g_locked) LOG("mouse: locked to %ld,%ld %ldx%ld", r.left, r.top, r.right - r.left, r.bottom - r.top);
        g_locked = true;
        g_lockRect = r;
    } else if (g_locked) {
        g_locked = false;
        if (EqualRect(&now, &g_lockRect)) pClipCursor(nullptr);   // another program may have its own by now
        LOG("mouse: free");
    }
}

// [Display] Monitor: device name of the monitor to run on (e.g. \.\DISPLAY2,
// as listed by the launcher); empty or not connected = the primary monitor.
struct MonitorSearch { wchar_t name[64]; HMONITOR found; };
BOOL CALLBACK MonitorByName(HMONITOR m, HDC, LPRECT, LPARAM p) {
    auto* c = (MonitorSearch*)p;
    MONITORINFOEXW mi;
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(m, (MONITORINFO*)&mi) && _wcsicmp(mi.szDevice, c->name) == 0) { c->found = m; return FALSE; }
    return TRUE;
}

HMONITOR ChosenMonitor() {
    std::string want = CfgStr("Display", "Monitor", "");
    if (!want.empty()) {
        MonitorSearch ctx = {};
        MultiByteToWideChar(CP_UTF8, 0, want.c_str(), -1, ctx.name, 63);     // the last one stays 0
        EnumDisplayMonitors(nullptr, nullptr, MonitorByName, (LPARAM)&ctx);
        if (ctx.found) return ctx.found;
        static bool warned = false;
        if (!warned) { warned = true; LOG("monitor %s not connected - using the primary monitor", want.c_str()); }
    }
    return MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

// Where the player put the window and, if they resized it, its size: kept when
// the game changes its resolution (menu to battle), which used to centre it again.
struct { bool placed = false, sized = false; POINT at = {}; int w = 0, h = 0; } g_own;
SIZE g_given = {};   // the size the window got from us
std::string g_placeSetting;   // changed in the settings: that wins over the player's own
std::string PlaceSetting() { return CfgStr("Display", "WindowWidth", "0") + "x" + CfgStr("Display", "WindowHeight", "0") + " " + CfgStr("Display", "Monitor", ""); }

void RememberPlace() {
    RECT r;
    if (!g_windowed || IsIconic(g_hwnd) || !pGetWindowRect(g_hwnd, &r)) return;
    g_own.placed = true;
    g_own.at = {r.left, r.top};
    if (r.right - r.left != g_given.cx || r.bottom - r.top != g_given.cy) { g_own.sized = true; g_own.w = r.right - r.left; g_own.h = r.bottom - r.top; }
}

void ApplyWindowMode() {
    if (!g_hwnd) return;
    HMONITOR mon = ChosenMonitor();
    if (g_windowed && g_own.placed) {   // unless that monitor is gone
        const RECT bar = {g_own.at.x, g_own.at.y, g_own.at.x + 200, g_own.at.y + 30};
        if (HMONITOR there = MonitorFromRect(&bar, MONITOR_DEFAULTTONULL)) mon = there;
        else g_own = {};
    }
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    { static RECT last = {}; if (memcmp(&last, &mi.rcMonitor, sizeof(RECT))) { last = mi.rcMonitor; LOG("window: on monitor %ld,%ld %ldx%ld (%s)", mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, g_windowed ? "windowed" : "borderless"); } }
    if (!g_windowed) {
        SetWindowLongW(g_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
        SetWindowLongW(g_hwnd, GWL_EXSTYLE, WS_EX_APPWINDOW);
        RECT r = mi.rcMonitor;
        // a screen change while the player is in another program must not cover it
        pSetWindowPos(g_hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW | (g_active ? 0 : SWP_NOACTIVATE | SWP_NOZORDER));
    } else {
        int ww = CfgInt("Display", "WindowWidth", 0), wh = CfgInt("Display", "WindowHeight", 0);
        RECT work = mi.rcWork;
        int mw = work.right - work.left, mh = work.bottom - work.top;
        if (ww <= 0 || wh <= 0) {
            // largest integer multiple of the game size that fits, else ~80% of work area
            int gw = ShownW(), gh = ShownH();
            int s = std::max(1, std::min((mw - 40) / gw, (mh - 80) / gh));
            ww = gw * s; wh = gh * s;
            // with its frame: without a taskbar, a window as large as the screen would stand out of it
            RECT f1 = {0, 0, ww, wh};
            AdjustWindowRectEx(&f1, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
            if (f1.right - f1.left > mw || f1.bottom - f1.top > mh || (s == 1 && gw * 1.3 < mw * 0.6)) { double f = std::min(mw * 0.8 / gw, mh * 0.8 / gh); ww = (int)(gw * f); wh = (int)(gh * f); }
        }
        DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN;
        SetWindowLongW(g_hwnd, GWL_STYLE, style);
        SetWindowLongW(g_hwnd, GWL_EXSTYLE, WS_EX_APPWINDOW);
        RECT r = {0, 0, ww, wh};
        AdjustWindowRectEx(&r, style, FALSE, WS_EX_APPWINDOW);
        int fw = r.right - r.left, fh = r.bottom - r.top;
        if (g_own.sized) { fw = g_own.w; fh = g_own.h; }
        else g_given = {fw, fh};
        int x = work.left + (mw - fw) / 2, y = work.top + (mh - fh) / 2;
        if (g_own.placed) {             // its title bar stays in reach
            x = std::max<int>(work.left - fw + 200, std::min<int>(g_own.at.x, work.right - 200));
            y = std::max<int>(work.top, std::min<int>(g_own.at.y, work.bottom - 40));
        }
        pSetWindowPos(g_hwnd, HWND_NOTOPMOST, x, y, fw, fh, SWP_FRAMECHANGED | SWP_SHOWWINDOW | (g_active ? 0 : SWP_NOACTIVATE | SWP_NOZORDER));
    }
    ApplyCursorClip();
}

// A minimized window keeps the place it had, so it gets the new one when it is restored.
void PlaceOrLater() { if (IsIconic(g_hwnd)) g_stale = true; else ApplyWindowMode(); }

// Wine on X11: the window manager may shrink the new window to the desktop without
// its panel (KDE: 1920x1036 of 1920x1080), and it stayed that way until the game
// changed its resolution. Once the window is there, the same request is granted.
// Also while another program is in front: ApplyWindowMode leaves that one there.
bool g_wine = false;
void KeepMonitorSize() {
    static int off = 0, tries = 0;
    RECT r;
    if (!g_wine || g_windowed || IsIconic(g_hwnd) || !pGetWindowRect(g_hwnd, &r)) { off = 0; return; }
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(ChosenMonitor(), &mi);
    if (EqualRect(&r, &mi.rcMonitor)) { off = tries = 0; return; }
    if (++off < 3 || tries >= 10) return;      // time for the window manager to answer; it may insist
    off = 0;
    LOG("window: %ldx%ld at %ld,%ld instead of the whole monitor, asking again (%d)", r.right - r.left, r.bottom - r.top, r.left, r.top, ++tries);
    ApplyWindowMode();
}

// The launcher on Linux can't see the windows of a Wayland desktop. It names a
// file (SWGBM_READY) that is made once the window is there.
void TellLauncher() {
    wchar_t file[1024];
    const DWORD n = GetEnvironmentVariableW(L"SWGBM_READY", file, 1024);
    if (!n || n >= 1024) return;
    HANDLE f = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
}

// Focus at start. Windows gives a new window the focus only if nothing else
// took it in the meantime, and the launcher closing or minimising hands it to
// the window behind. Asked for until we have it, for the first seconds only.
constexpr UINT_PTR kFocusTimer = 0x5157;
int g_focusTries = 0;
void TakeFocus() {
    const HWND front = GetForegroundWindow();
    if (front == g_hwnd || ++g_focusTries > 12) {
        LOG("focus at start: %s (attempt %d)", front == g_hwnd ? "ok" : "not given", g_focusTries);
        KillTimer(g_hwnd, kFocusTimer);
        return;
    }
    if (!SetForegroundWindow(g_hwnd) || GetForegroundWindow() != g_hwnd) {
        // Refused. Windows allows it to the program with the last input: an empty one, which moves nothing.
        INPUT none = {};
        none.type = INPUT_MOUSE;
        SendInput(1, &none, sizeof(none));
        SetForegroundWindow(g_hwnd);
    }
    if (GetForegroundWindow() != g_hwnd) {
        // Or while sharing the input queue of the window in front (never with a program that does
        // not respond: we would hang too). Only if nothing else helps: Alt+Tab leaves out a window
        // that got the focus like this, and the player doesn't come back to the game with it.
        const DWORD other = front ? GetWindowThreadProcessId(front, nullptr) : 0, self = GetCurrentThreadId();
        if (other && other != self && !IsHungAppWindow(front) && AttachThreadInput(self, other, TRUE)) {
            BringWindowToTop(g_hwnd);
            SetForegroundWindow(g_hwnd);
            AttachThreadInput(self, other, FALSE);
            LOG("focus at start: shared the input of the window in front: %s", GetForegroundWindow() == g_hwnd ? "ok" : "no");
        }
    }
    pSetTimer(g_hwnd, kFocusTimer, 250, nullptr);
}

// Wayland: Wine (11.23) does not tell a program that the player went to another one, no
// WM_ACTIVATEAPP comes and GetForegroundWindow stays the game's (wayland_keyboard.c,
// keyboard_handle_leave: "FIXME: update foreground window as well"). Two traces are left:
// - leaving: Wine clears the text an input method was writing. Its window for input methods
//   gets WM_IME_NOTIFY 10h (IMN_WINE_SET_COMP_STRING). That comes while composing a text too,
//   so it only counts on the bare battlefield, where there is no line to type in.
// - coming back: WM_INPUTLANGCHANGEREQUEST to the game's window.
// A quick Alt+Tab is leave, return and leave within 30 ms, so the last word counts. With Alt held,
// the first leave comes with Tab, and return and leave when Alt is let go: the game menu is open by
// then, so shortly after a return a leave counts there too.
constexpr UINT_PTR kLeaveTimer = 0x515B;
constexpr WPARAM kImeText = 0x10;
WNDPROC g_imeProc = nullptr;
bool g_away = false;
ULONGLONG g_backAt = 0;           // when the player came back last

LRESULT CALLBACK ImeWindowProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_IME_NOTIFY && wp == kImeText && !g_away && (Patches::OnBattlefield() || GetTickCount64() - g_backAt < 500)) pSetTimer(g_hwnd, kLeaveTimer, 100, nullptr);
    return CallWindowProcW(g_imeProc, h, msg, wp, lp);
}

void WatchWayland() {
    if (!OnWayland()) return;
    typedef HWND(WINAPI* DefaultWindow)(HWND);
    const HMODULE imm = LoadLibraryW(L"imm32.dll");
    const auto window = imm ? (DefaultWindow)(void*)GetProcAddress(imm, "ImmGetDefaultIMEWnd") : nullptr;
    const HWND ime = window ? window(g_hwnd) : nullptr;
    if (ime) g_imeProc = (WNDPROC)SetWindowLongPtrW(ime, GWLP_WNDPROC, (LONG_PTR)ImeWindowProc);
    LOG("Wayland: %s", g_imeProc ? "looks itself if the player went to another program" : "can't tell if the player goes to another program");
}

void WaylandSwitch(bool away) {
    KillTimer(g_hwnd, kLeaveTimer);
    if (g_away == away) return;
    LOG("Wayland: %s", away ? "the player went to another program" : "back in the game");
    g_away = away;
    if (!away) g_backAt = GetTickCount64();
    pSendMessageA(g_hwnd, WM_ACTIVATEAPP, !away, 0);
}

// When the focus at start was refused and TakeFocus had to share an input queue,
// Windows activates the window only by half: when the player switches away for the
// first time, no message comes, and the pause menu would stay closed. So this looks
// which window is in front, and makes up for the message.
void NoticeSwitch() {
    static bool seen = false;       // not while the game is still coming to the front
    static int off = 0;
    if (g_away) { off = 0; return; }   // Wayland: Wine still calls the game's window the one in front
    const HWND front = GetForegroundWindow();
    DWORD pid = 0;
    if (front) GetWindowThreadProcessId(front, &pid);
    const bool ours = front == g_hwnd;
    seen = seen || ours;
    if (!seen || !front || ours == g_active || (!ours && pid == GetCurrentProcessId())) { off = 0; return; }
    if (++off < 3) return;          // the message may be on its way
    off = 0;
    LOG("the game is %s, but Windows did not say so", ours ? "in front" : "no longer in front");
    pSendMessageA(g_hwnd, WM_ACTIVATEAPP, ours, 0);
}

// --------------------------------------------------------------- hooks
struct { int gx, gy; float dx, dy; } g_pointer = {};      // see Window::PointerAt
float g_lastX = 0, g_lastY = 0;                           // ClientToGame: on the display
BOOL WINAPI H_GetCursorPos(LPPOINT p) {
    if (!pGetCursorPos(p)) return FALSE;
    if (g_hwnd) {
        pScreenToClient(g_hwnd, p);
        RECT client = {};
        pGetClientRect(g_hwnd, &client);
        const bool outside = !PtInRect(&client, *p);
        int x = p->x, y = p->y;
        Window::ClientToGame(x, y);
        g_pointer = {x, y, g_lastX, g_lastY};
        if (!g_active || (outside && g_lockCursor && !g_locked)) {
            // the player is in another program, or the pointer was let go and left the
            // window: not on the edge, the map would scroll away
            x = std::max(8, std::min(g_gw - 9, x));
            y = std::max(8, std::min(g_gh - 9, y));
        }
        p->x = x; p->y = y;
    }
    return TRUE;
}
BOOL WINAPI H_SetCursorPos(int x, int y) {
    if (g_hwnd) {
        Window::GameToClient(x, y);
        POINT p = {x, y};
        // When a screen opens, the engine puts the pointer in the middle of its picture. With
        // zoom that is larger than the scenario editor's page, and the middle can lie outside of
        // it: the mouse lock would hold the pointer at the edge there, and the map would scroll.
        RECT client = {};
        if (pGetClientRect(g_hwnd, &client) && !PtInRect(&client, p)) p = {client.right / 2, client.bottom / 2};
        pClientToScreen(g_hwnd, &p);
        x = p.x; y = p.y;
    }
    return pSetCursorPos(x, y);
}
BOOL WINAPI H_ClipCursor(const RECT* r) {
    // The game clips to its "screen". We manage clipping ourselves.
    (void)r;
    ApplyCursorClip();
    return TRUE;
}
BOOL WINAPI H_GetClientRect(HWND h, LPRECT r) {
    if (h && h == g_hwnd && r) { *r = {0, 0, g_gw, g_gh}; return TRUE; }
    return pGetClientRect(h, r);
}
BOOL WINAPI H_GetWindowRect(HWND h, LPRECT r) {
    if (h && h == g_hwnd && r) { *r = {0, 0, g_gw, g_gh}; return TRUE; }
    if (r && IsGameChild(h)) {
        if (!pGetWindowRect(h, r)) return FALSE;
        POINT a = {r->left, r->top}, b = {r->right, r->bottom};
        pScreenToClient(g_hwnd, &a); pScreenToClient(g_hwnd, &b);
        int ax = a.x, ay = a.y, bx = b.x, by = b.y;
        Window::ClientToGame(ax, ay); Window::ClientToGame(bx, by);
        *r = {ax, ay, bx, by};
        return TRUE;
    }
    return pGetWindowRect(h, r);
}
BOOL WINAPI H_ClientToScreen(HWND h, LPPOINT p) {
    if (h && h == g_hwnd) return TRUE;
    return pClientToScreen(h, p);
}
BOOL WINAPI H_ScreenToClient(HWND h, LPPOINT p) {
    if (h && h == g_hwnd) return TRUE;
    return pScreenToClient(h, p);
}
BOOL WINAPI H_SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT f) {
    if (h && h == g_hwnd) return TRUE; // we own the main window geometry
    if (IsGameChild(h)) {
        if ((f & (SWP_NOMOVE | SWP_NOSIZE)) != (SWP_NOMOVE | SWP_NOSIZE)) {
            RECT r; pGetWindowRect(h, &r);
            POINT p = {r.left, r.top}; pScreenToClient(g_hwnd, &p);
            int gx = x, gy = y, gw = cx, gh = cy;
            if (Line* l = FindLine(h)) {
                if (f & SWP_NOMOVE) { gx = l->x; gy = l->y; } else { l->x = x; l->y = y; }
                if (f & SWP_NOSIZE) { gw = l->w; gh = l->h_; } else { l->w = cx; l->h_ = cy; }
                MapChildRect(gx, gy, gw, gh);
                return pSetWindowPos(h, after, gx, gy, gw, gh, f & ~(SWP_NOMOVE | SWP_NOSIZE));
            }
            MapChildRect(gx, gy, gw, gh);
            if (f & SWP_NOMOVE) { gx = p.x; gy = p.y; }
            if (f & SWP_NOSIZE) { gw = r.right - r.left; gh = r.bottom - r.top; }
            return pSetWindowPos(h, after, gx, gy, gw, gh, f & ~(SWP_NOMOVE | SWP_NOSIZE));
        }
    }
    return pSetWindowPos(h, after, x, y, cx, cy, f);
}
// The engine asks for WM_PAINT itself all the time, to run its own drawing. Those
// do not mean that the window lost anything (redrawing all of it for each
// doubled the CPU use); one that Windows asks for does.
bool g_ownPaint = false;
BOOL WINAPI H_InvalidateRect(HWND h, const RECT* r, BOOL erase) {
    if (!h || h == g_hwnd) {
        if (!g_ownPaint && g_hwnd && GetUpdateRect(g_hwnd, nullptr, FALSE)) Presenter::Get().Repaint();   // Windows asked first
        g_ownPaint = true;
    }
    return pInvalidateRect(h, r, erase);
}
BOOL WINAPI H_MoveWindow(HWND h, int x, int y, int cx, int cy, BOOL rp) {
    if (h && h == g_hwnd) return TRUE;
    if (IsGameChild(h)) {
        if (Line* l = FindLine(h)) { l->x = x; l->y = y; l->w = cx; l->h_ = cy; }
        MapChildRect(x, y, cx, cy);
    }
    return pMoveWindow(h, x, y, cx, cy, rp);
}
HWND WINAPI H_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h, HWND parent,
                              HMENU menu, HINSTANCE inst, LPVOID param) {
    if (g_hwnd && parent == g_hwnd && (style & WS_CHILD) && x != (int)CW_USEDEFAULT) {
        Line line = {nullptr, x, y, w, h, nullptr, false};
        MapChildRect(x, y, w, h);
        line.h = pCreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
        std::erase_if(g_lines, [&](const Line& l) { return l.h == line.h || !IsWindow(l.h); });
        if (line.h && Zoomed()) HideLine(line);
        if (line.h) g_lines.push_back(line);
        return line.h;
    }
    if (!parent && !(style & WS_CHILD)) {
        // A window's DPI awareness is fixed by the creating thread's context.
        // Mods such as Expanding Fronts switch the thread to DPI-unaware, which
        // makes Windows bitmap-scale (and crop) our full-resolution output on
        // scaled displays. Create top-level windows per-monitor aware.
        typedef HANDLE(WINAPI * SetCtx)(HANDLE);
        static auto setCtx = (SetCtx)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
        HANDLE prev = setCtx ? setCtx((HANDLE)-4) : nullptr;
        HWND r = pCreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
        if (setCtx && prev) setCtx(prev);
        LOG("top-level window %p created per-monitor DPI aware (previous thread context %p)", r, prev);
        return r;
    }
    return pCreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
}

LRESULT WINAPI H_SendMessageA(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SETFONT && IsGameChild(h)) {
        if (Line* l = FindLine(h)) l->font = (HFONT)wp;
        wp = (WPARAM)ScaledFont((HFONT)wp);
    }
    return pSendMessageA(h, msg, wp, lp);
}

int WINAPI H_GetSystemMetrics(int i) {
    if (g_hwnd) {
        if (i == SM_CXSCREEN || i == SM_CXFULLSCREEN || i == SM_CXVIRTUALSCREEN) return g_gw;
        if (i == SM_CYSCREEN || i == SM_CYFULLSCREEN || i == SM_CYVIRTUALSCREEN) return g_gh;
    }
    return pGetSystemMetrics(i);
}
HWND WINAPI H_WindowFromPoint(POINT p) {
    if (g_hwnd) {
        int x = p.x, y = p.y;
        Window::GameToClient(x, y);
        POINT q = {x, y};
        pClientToScreen(g_hwnd, &q);
        return pWindowFromPoint(q);
    }
    return pWindowFromPoint(p);
}

// Idle fix: the engine spins PeekMessage forever. If the game peeks with an
// empty queue and has not presented a frame since the previous empty peek, it
// has nothing to do: yield until input arrives or 1 ms passes. Gameplay frames
// are paced by Flip() and never hit this path, so the simulation is unaffected.
LONG g_lastFlipSeen = -1;
DWORD g_idleWaitMs = 2;
BOOL WINAPI H_PeekMessageA(LPMSG m, HWND h, UINT a, UINT b, UINT rm) {
    static DWORD last = 0;   // for the log: the game is slow when it does not come back for its messages
    static LONG flips = 0;   // ... and stands still if it shows nothing new meanwhile (its battle menu has a loop of its own)
    if (const DWORD busy = GetTickCount() - last; last && busy >= 100)
        LOG("the game was busy for %lu ms and showed %ld pictures", busy, g_flipCounter - flips);
    BOOL r = pPeekMessageA(m, h, a, b, rm);
    if (!r && g_idleFix) {
        LONG fc = g_flipCounter;
        if (fc == g_lastFlipSeen) MsgWaitForMultipleObjects(0, nullptr, FALSE, g_idleWaitMs, QS_ALLINPUT);
        g_lastFlipSeen = fc;
    }
    last = GetTickCount();   // without the wait above
    flips = g_flipCounter;
    return r;
}

LPARAM MapMouseLParam(LPARAM lp) {
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    Window::ClientToGame(x, y);
    return MAKELPARAM((short)x, (short)y);
}

LRESULT CALLBACK SubclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (Capture::IsHotkeyMessage(msg, wp)) return 0;   // the recorder polls the key itself
    if (msg == WM_TIMER && wp == 1 && LogEnabled()) {
        static DWORD n = 0, t0 = GetTickCount();
        n++;
        if (GetTickCount() - t0 >= 5000) { LOG("WM_TIMER(1): %.1f/s", n * 1000.0 / (GetTickCount() - t0)); n = 0; t0 = GetTickCount(); }
    }
    if (msg == WM_TIMER && InputLine::OnTimer(wp)) return 0;
    if (msg == WM_TIMER && wp == kLeaveTimer) { WaylandSwitch(true); return 0; }
    // F10 is the one we send ourselves (WM_ACTIVATEAPP)
    if (g_imeProc && (msg == WM_INPUTLANGCHANGEREQUEST || (g_away && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp != VK_F10))) WaylandSwitch(false);
    if (msg == WM_TIMER && wp == kFocusTimer) { TakeFocus(); return 0; }
    if (msg == WM_TIMER && wp == kLockTimer) { Patches::WatchJoin(g_hwnd); KeepMonitorSize(); NoticeSwitch(); ApplyCursorClip(); Window::PlaceLines(); return 0; }
    if (msg == WM_TIMER && wp == kLineTimer) { Window::PlaceLines(); return 0; }
    if (msg == WM_APP + 0x5157) { // settings changed on disk
        g_windowed = CfgWord("Display", "Mode", {"borderless", "windowed"}) == "windowed";
        g_lockCursor = CfgBool("Display", "LockCursor", true);
        if (const std::string now = PlaceSetting(); now != g_placeSetting) { g_own = {}; g_placeSetting = now; }
        PlaceOrLater();
        return 0;
    }
    if (msg == WM_APP + 0x5158) { ApplyWindowMode(); return 0; }   // restored, see g_stale
    switch (msg) {
    case WM_DESTROY:
        // The game is quitting. The render thread must be done with the window
        // before it is gone: drawing to a dead window made every renderer fail
        // and the last fallback crash inside the graphics driver.
        Presenter::Get().Stop();
        g_active = false;
        ApplyCursorClip();
        break;
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
    case WM_XBUTTONDOWN: case WM_XBUTTONUP:
        lp = MapMouseLParam(lp);
        break;
    case WM_MOUSEWHEEL: {
        // zoom: the wheel is ours on the battlefield (the game has no use for it)
        if (Zoomed()) {
            static int acc = 0;
            acc += GET_WHEEL_DELTA_WPARAM(wp);
            int notches = acc / WHEEL_DELTA;
            acc -= notches * WHEEL_DELTA;
            Zoom::OnWheel(notches);
            Presenter::Get().FrameReady(false);
            return 0;
        }
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        pScreenToClient(h, &p);
        int x = p.x, y = p.y;
        Window::ClientToGame(x, y);
        lp = MAKELPARAM((short)x, (short)y);
        break;
    }
    case WM_SIZE: case WM_MOVE: case WM_WINDOWPOSCHANGING: case WM_WINDOWPOSCHANGED:
    case WM_GETMINMAXINFO: case WM_NCCALCSIZE: case WM_SIZING:
        // Geometry is ours; don't let the engine react to real window sizes.
        if (msg == WM_SIZE && g_stale && !IsIconic(h)) { g_stale = false; PostMessageA(h, WM_APP + 0x5158, 0, 0); }
        if (msg == WM_WINDOWPOSCHANGED || msg == WM_SIZE) { Presenter::Get().Repaint(); ApplyCursorClip(); }
        return DefWindowProcA(h, msg, wp, lp);
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        // Something had covered the window. The game's picture is the same, so
        // nothing else would have it drawn again.
        if (!g_ownPaint) Presenter::Get().Repaint();
        const LRESULT r = CallWindowProcA(g_gameProc, h, msg, wp, lp);
        if (!GetUpdateRect(h, nullptr, FALSE)) g_ownPaint = false;
        return r;
    }
    case WM_ENTERSIZEMOVE: case WM_EXITSIZEMOVE:
        g_sizing = msg == WM_ENTERSIZEMOVE;
        if (!g_sizing) { RememberPlace(); Presenter::Get().DisplayChanged(); }   // may be on another monitor now
        ApplyCursorClip();
        break;
    case WM_DISPLAYCHANGE:
        // Resolution, refresh rate or monitors changed: a borderless window kept
        // its old size, and the frame limiter the old refresh rate.
        LOG("display changed: %dx%d", LOWORD(lp), HIWORD(lp));
        PlaceOrLater();
        Presenter::Get().DisplayChanged();
        break;
    case WM_ACTIVATEAPP:
        g_active = wp != 0;
        if (wp) Patches::KeepMenuPause();            // before the game itself hears of it
        ApplyCursorClip();
        // Switching to another program: open the game's menu, which pauses a
        // single-player game. Only over the bare battlefield (F10 would close
        // an open menu).
        if (!wp && CfgBool("Fixes", "PauseOnFocusLoss", true) && Patches::OnBattlefield()) {
            LOG("focus lost: opening the game menu");
            PostMessageA(h, WM_SYSKEYDOWN, VK_F10, 0x00440001);
            PostMessageA(h, WM_SYSKEYUP, VK_F10, (LPARAM)0xC0440001);
        }
        break;
    case WM_ACTIVATE:
        ApplyCursorClip();
        break;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN && (lp & (1 << 29))) { // Alt+Enter toggles windowed/borderless
            g_windowed = !g_windowed;
            ApplyWindowMode();
            return 0;
        }
        [[fallthrough]];               // zoom keys with Alt
    case WM_KEYDOWN:
        if (Zoomed() && Zoom::OnKey((UINT)wp)) { Presenter::Get().FrameReady(false); return 0; }
        break;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_MAXIMIZE && g_windowed) { g_windowed = false; ApplyWindowMode(); return 0; }
        break;
    }
    return CallWindowProcA(g_gameProc, h, msg, wp, lp);
}

} // namespace

void Window::InstallHooks() {
    // Sharp output on scaled (125%/150%) desktops: opt into per-monitor DPI.
    if (auto fn = (BOOL(WINAPI*)(HANDLE))GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"))
        fn((HANDLE)-4 /*PER_MONITOR_AWARE_V2*/);
    g_windowed = CfgWord("Display", "Mode", {"borderless", "windowed"}) == "windowed";
    g_lockCursor = CfgBool("Display", "LockCursor", true);
    g_placeSetting = PlaceSetting();
    g_idleFix = CfgBool("Fixes", "IdleCPU", true);
    g_idleWaitMs = (DWORD)std::max(1, std::min(16, CfgInt("Fixes", "IdleWaitMs", 2)));
    struct H { const char* name; void* fn; void** orig; } hooks[] = {
        {"GetCursorPos", (void*)H_GetCursorPos, (void**)&pGetCursorPos},
        {"SetCursorPos", (void*)H_SetCursorPos, (void**)&pSetCursorPos},
        {"ClipCursor", (void*)H_ClipCursor, (void**)&pClipCursor},
        {"GetClientRect", (void*)H_GetClientRect, (void**)&pGetClientRect},
        {"GetWindowRect", (void*)H_GetWindowRect, (void**)&pGetWindowRect},
        {"ClientToScreen", (void*)H_ClientToScreen, (void**)&pClientToScreen},
        {"ScreenToClient", (void*)H_ScreenToClient, (void**)&pScreenToClient},
        {"SetWindowPos", (void*)H_SetWindowPos, (void**)&pSetWindowPos},
        {"MoveWindow", (void*)H_MoveWindow, (void**)&pMoveWindow},
        {"GetSystemMetrics", (void*)H_GetSystemMetrics, (void**)&pGetSystemMetrics},
        {"PeekMessageA", (void*)H_PeekMessageA, (void**)&pPeekMessageA},
        {"WindowFromPoint", (void*)H_WindowFromPoint, (void**)&pWindowFromPoint},
        {"CreateWindowExA", (void*)H_CreateWindowExA, (void**)&pCreateWindowExA},
        {"SendMessageA", (void*)H_SendMessageA, (void**)&pSendMessageA},
        {"GetKeyboardState", (void*)H_GetKeyboardState, (void**)&pGetKeyboardState},
        {"SetTimer", (void*)H_SetTimer, (void**)&pSetTimer},
        {"InvalidateRect", (void*)H_InvalidateRect, (void**)&pInvalidateRect},
    };
    for (auto& hk : hooks) {
        void* o = HookIAT(nullptr, "USER32.dll", hk.name, hk.fn);
        if (o) *hk.orig = o;
        LOG("hook %s: %s", hk.name, o ? "ok" : "not imported");
    }
}

void Window::Attach(HWND hwnd) {
    if (g_hwnd == hwnd) return;
    g_hwnd = hwnd;
    g_gameProc = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)SubclassProc);
    if (const char* wine = WineVersion()) { g_wine = true; LOG("Wine %s", wine); }
    ApplyWindowMode();
    TellLauncher();
    pSetTimer(hwnd, kLockTimer, 100, nullptr);
    InputLine::Install(hwnd);
    WatchWayland();
    TakeFocus();
}

void Window::SetGameSize(int w, int h) {
    g_gw = w; g_gh = h;
    ApplyWindowMode();
}

void Window::Relayout() { ApplyWindowMode(); }
HWND Window::Hwnd() { return g_hwnd; }
bool Window::IsActive() { return g_active; }

// While the zoom moves to a new window, a line would jump after it and lie over other
// texts: it is a window of its own, and can't move in the same picture as the rest. So
// it is hidden on the way, for about 0.3 seconds, and shown in its place at the end.
void Window::PlaceLines() {
    DialogLayer::Look();
    const bool moving = Zoomed() && Zoom::Animating();
    if (!moving) KillTimer(g_hwnd, kLineTimer);
    for (Line& l : g_lines) {
        RECT r;
        if (!IsGameChild(l.h) || !pGetWindowRect(l.h, &r)) continue;
        if (moving) { HideLine(l); continue; }
        POINT p = {r.left, r.top};
        pScreenToClient(g_hwnd, &p);
        int x = l.x, y = l.y, w = l.w, h = l.h_;
        MapChildRect(x, y, w, h);
        if (x != p.x || y != p.y || w != r.right - r.left || h != r.bottom - r.top) {
            pSetWindowPos(l.h, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            if (l.font) pSendMessageA(l.h, WM_SETFONT, (WPARAM)ScaledFont(l.font), TRUE);
        }
        if (l.hidden) { l.hidden = false; SetWindowRgn(l.h, nullptr, TRUE); }
    }
}

bool Window::LineHidden(HWND h) {
    const Line* l = FindLine(h);
    return l && l->hidden;
}

void Window::ClientToGame(int& x, int& y) {
    Viewport v = Presenter::Get().CurrentViewport();
    if (v.w <= 0 || v.h <= 0) return;
    if (Zoomed()) {   // window -> shown image -> battlefield crop or panel
        float dx = (float)(x - v.x) * Zoom::DisplayW() / v.w, dy = (float)(y - v.y) * Zoom::DisplayH() / v.h;
        dx = std::max(0.0f, std::min((float)Zoom::DisplayW() - 1, dx));
        dy = std::max(0.0f, std::min((float)Zoom::DisplayH() - 1, dy));
        g_lastX = dx; g_lastY = dy;
        if (GetCurrentThreadId() == GetWindowThreadProcessId(g_hwnd, nullptr)) DialogLayer::Look();
        Zoom::DisplayToGame(dx, dy, x, y);
        return;
    }
    x = (int)((int64_t)(x - v.x) * g_gw / v.w);
    y = (int)((int64_t)(y - v.y) * g_gh / v.h);
    x = std::max(0, std::min(g_gw - 1, x));
    y = std::max(0, std::min(g_gh - 1, y));
}

void Window::GameToClient(int& x, int& y) {
    Viewport v = Presenter::Get().CurrentViewport();
    if (g_gw <= 0 || g_gh <= 0) return;
    if (Zoomed()) {
        float dx, dy;
        Zoom::GameToDisplay((float)x, (float)y, dx, dy);
        x = v.x + (int)(dx * v.w / Zoom::DisplayW() + 0.5f);
        y = v.y + (int)(dy * v.h / Zoom::DisplayH() + 0.5f);
        return;
    }
    x = v.x + (int)(((int64_t)x * v.w + v.w / 2) / g_gw);
    y = v.y + (int)(((int64_t)y * v.h + v.h / 2) / g_gh);
}

void Window::PointerAt(int& gx, int& gy, float& dx, float& dy) { gx = g_pointer.gx; gy = g_pointer.gy; dx = g_pointer.dx; dy = g_pointer.dy; }

void Window::NotifyFlip() { InterlockedIncrement(&g_flipCounter); }

} // namespace swgbm
