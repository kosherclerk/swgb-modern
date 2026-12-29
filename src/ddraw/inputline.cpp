#include "inputline.h"
#include "hook.h"
#include "presenter.h"
#include "window.h"

// The lines to type in are Windows' own EDIT controls on top of the game's window.
// Under Wine on Wayland the renderer's picture lies over everything that is drawn into the
// window, so what the player types would be saved but never seen. There the mod takes a
// picture of the control and shows it with its own texts. On X11 and Windows the
// control itself is visible, in the same place.
namespace swgbm { namespace InputLine {
namespace {

constexpr UINT_PTR kTimer = 0x5159;
HWND g_game = nullptr;

class Canvas {
public:
    HDC Dc(int w, int h) {
        if (w != w_ || h != h_ || !dc_) {
            Free();
            BITMAPINFO bi = {};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
            dc_ = CreateCompatibleDC(nullptr);
            bmp_ = dc_ ? CreateDIBSection(dc_, &bi, DIB_RGB_COLORS, &bits_, nullptr, 0) : nullptr;
            if (!bmp_) { Free(); return nullptr; }
            old_ = SelectObject(dc_, bmp_);
            w_ = w; h_ = h;
        }
        return dc_;
    }
    const uint32_t* Pixels() { GdiFlush(); return (const uint32_t*)bits_; }
private:
    void Free() {
        if (dc_ && bmp_) SelectObject(dc_, old_);
        if (bmp_) DeleteObject(bmp_);
        if (dc_) DeleteDC(dc_);
        dc_ = nullptr; bmp_ = nullptr; bits_ = nullptr; w_ = h_ = 0;
    }
    HDC dc_ = nullptr;
    HBITMAP bmp_ = nullptr;
    HGDIOBJ old_ = nullptr;
    void* bits_ = nullptr;
    int w_ = 0, h_ = 0;
};

// The caret is not part of the control's picture. It stays on while the player types.
void DrawCaret(HWND edit, HDC dc) {
    static RECT was = {};
    static DWORD since = 0;
    GUITHREADINFO gi = {};
    gi.cbSize = sizeof(gi);
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &gi) || gi.hwndCaret != edit) return;
    RECT r = gi.rcCaret;
    if (r.right <= r.left) r.right = r.left + 1;
    if (!EqualRect(&r, &was)) { was = r; since = GetTickCount(); }
    const UINT blink = GetCaretBlinkTime();
    if (blink && blink != INFINITE && (GetTickCount() - since) / blink % 2) return;
    InvertRect(dc, &r);
}

bool IsEdit(HWND h) {
    char name[16] = {};
    return GetClassNameA(h, name, sizeof(name)) && lstrcmpiA(name, "EDIT") == 0;
}

void Update() {
    static Canvas canvas;
    static bool said = false;
    std::vector<InputBox> boxes;
    for (HWND h = GetWindow(g_game, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) {
        RECT r;
        if (Window::LineHidden(h) || !IsWindowVisible(h) || !IsEdit(h) || !GetClientRect(h, &r) || r.right <= 0 || r.bottom <= 0) continue;
        HDC dc = canvas.Dc(r.right, r.bottom);
        if (!dc) continue;
        SendMessageA(h, WM_ERASEBKGND, (WPARAM)dc, 0);
        SendMessageA(h, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT | PRF_ERASEBKGND);
        DrawCaret(h, dc);
        POINT p = {0, 0};
        MapWindowPoints(h, g_game, &p, 1);
        const uint32_t* px = canvas.Pixels();
        boxes.push_back({p.x, p.y, r.right, r.bottom, {px, px + (size_t)r.right * r.bottom}});
        if (!said) { said = true; LOG("input line: drawn into the picture, %ldx%ld at %ld,%ld", r.right, r.bottom, p.x, p.y); }
    }
    Presenter::Get().SetInput(std::move(boxes));
}

} // namespace

bool OnTimer(UINT_PTR id) {
    if (id != kTimer) return false;
    Update();
    return true;
}

// [Debug] InputLine=1: on Windows too, for tests.
bool Drawn() {
    static const bool drawn = WineVersion() || CfgBool("Debug", "InputLine", false);
    return drawn;
}

void Install(HWND game) {
    if (!Drawn()) return;
    g_game = game;
    SetTimer(game, kTimer, 33, nullptr);
}

} } // namespace swgbm::InputLine
