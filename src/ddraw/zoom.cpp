// Mouse-wheel zoom geometry (see zoom.h).
#include "zoom.h"
#include "camera.h"
#include <algorithm>
#include <math.h>

namespace swgbm {
namespace {
volatile bool g_on = false;
int g_dw = 0, g_dh = 0;            // display (what the player sees, in game pixels)
int g_iw = 0, g_ih = 0;            // internal (what the game renders)
int g_bw = 0, g_bh = 0;            // internal battlefield
int g_panel = 250;                 // bottom panel height (1280x250 panel art; Expanding Fronts has its own)
volatile bool g_wait = false;      // see Wait
bool g_ready = false, g_adopted = false;
bool g_enabled = false;            // [Zoom] Enabled
float g_zMin = 1, g_zMax = 1;      // the furthest the game's picture allows, and the closest
float g_zPlayer = 1;               // the furthest the player wants
int g_area = 0;                    // see SetLimit
volatile float g_zLimit = 0;       // the zoom that shows this much; 0: no limit
float g_step = 1.1f;               // zoom factor per wheel notch
bool g_detent = true;              // stop at 100% and at the starting zoom on the way through
float g_start = 1;                 // zoom in the first battle
double g_holdUntil = 0;            // detent: notches before this time are ignored
// The zoom is animated in log space (every notch looks the same size) with
// time-based easing, independent of the frame rate.
volatile float g_z = 1, g_target = 1;
bool g_menu = false, g_keep = true;      // see SetMenu: the wheel is off; the player's zoom is shown
float g_kept = 1;                  // the player's zoom while it is not shown
RECT g_window = {};                // see SetWindow
double g_lastAnim = 0;
volatile float g_zCopied = 0;      // how far out the game's last picture reaches (Zoom::Drawn)
volatile float g_zDrawn = 0;       // the same for the picture being presented
double g_lastChange = -100;
Shortcut g_keyIn, g_keyOut, g_keyReset;

void ReadSettings() {
    g_enabled = CfgBool("Zoom", "Enabled", false);
    g_zMin = g_zPlayer = g_enabled ? std::clamp(CfgInt("Zoom", "MaxOut", 70), 40, 100) / 100.0f : 1;
    g_zMax = g_enabled ? std::clamp(CfgInt("Zoom", "MaxIn", 125), 100, 200) / 100.0f : 1;
    g_step = 1.0f + std::clamp(CfgInt("Zoom", "StepPct", 10), 3, 30) / 100.0f;
    g_detent = CfgBool("Zoom", "SnapAt100", true);
    g_start = std::clamp(CfgInt("Zoom", "Start", 100) / 100.0f, g_zMin, g_zMax);
    g_keyIn = CfgShortcut("Zoom", "KeyIn", "ctrl+plus");
    g_keyOut = CfgShortcut("Zoom", "KeyOut", "ctrl+minus");
    g_keyReset = CfgShortcut("Zoom", "KeyReset", "ctrl+backspace");
}

float ForArea(int area) { return sqrtf((float)g_dw * (g_dh - g_panel) / area); }
float Least() { return g_zLimit > 0 ? (float)g_zLimit : g_zPlayer; }
float Most() { return g_zLimit > 0 ? std::max(g_zMax, g_zLimit * g_zMax) : g_zMax; }
float Home() { return g_zLimit > 0 ? (float)g_zLimit : 1.0f; }

void UseLimit() {
    g_zLimit = g_area ? std::max(ForArea(g_area), g_zMin) : 0;
    g_kept = g_area ? Home() : std::clamp(g_start, Least(), Most());
    g_target = g_keep ? g_kept : 1.0f;
    LOG("zoom: %s, %.0f%%-%.0f%%", g_area ? "limited view" : "no limit", Least() * 100, Most() * 100);
}
} // namespace

void Zoom::SetLimit(int area) {
    if (area == g_area) return;
    g_area = area;
    if (g_on) UseLimit();              // else as soon as Adopt() knows the size
}
bool Zoom::Adopted() { return g_adopted; }

void Zoom::Wait() {
    ReadSettings();
    g_zMin = g_zPlayer = 1;
    g_start = std::max(1.0f, g_start);
    g_ready = true;
    g_wait = g_zMax > 1;
}

bool Zoom::Waiting() { return !g_on && (g_wait || (g_ready && g_area)); }

void Zoom::Adopt(int w, int h, int battlefieldH) {
    if (!(Waiting() || g_adopted) || w < 640 || h < 480 || battlefieldH < h / 2 || battlefieldH >= h) return;
    if (g_adopted && w == g_dw && h == g_dh) return;      // the original's sizes can be changed during a battle
    g_dw = g_iw = g_bw = w;
    g_dh = g_ih = h;
    g_bh = battlefieldH;
    g_panel = h - battlefieldH;
    g_kept = g_start;
    g_target = g_keep ? g_start : 1.0f;
    g_wait = false;
    g_adopted = true;
    if (g_area) UseLimit();
    g_on = true;                       // last: the presenter's thread looks at it first
    LOG("zoom: the game's own size %dx%d with a panel of %d, zoom 100%%-%.0f%%", w, h, g_panel, g_zMax * 100);
}

void Zoom::Init() {
    g_dw = CfgInt("Display", "GameWidth", 0);
    g_dh = CfgInt("Display", "GameHeight", 0);
    g_iw = g_dw; g_ih = g_dh;
    bool widescreen = CfgBool("Fixes", "Widescreen", true) && g_dw >= 800 && g_dh >= 600 && !(g_dw == 1280 && g_dh == 1024);
    ReadSettings();
    // The chosen view can show more than this screen: then the game's picture has to be larger.
    if (widescreen && Camera::Wanted()) g_zMin = std::clamp(ForArea(Camera::Wanted()), 0.4f, g_zMin);
    g_on = widescreen && (g_zMin < 1.0f || g_zMax > 1.0f);
    if (!g_on) { Wait(); return; }
    int bh = g_dh - g_panel;
    g_bw = std::max(g_dw, ((int)(g_dw / g_zMin + 0.5f) + 3) & ~3);
    g_bh = std::max(bh, ((int)(bh / g_zMin + 0.5f) + 1) & ~1);
    g_iw = g_bw;
    g_target = g_kept = g_start;
    g_z = g_start;
    g_ih = g_bh + g_panel;
    if (g_area) UseLimit();
    LOG("zoom: display %dx%d, game renders %dx%d (battlefield %dx%d), zoom %.0f%%-%.0f%%", g_dw, g_dh, g_iw, g_ih, g_bw, g_bh,
        g_zMin * 100, g_zMax * 100);
}

bool Zoom::On() { return g_on; }
static volatile Zoom::Picture g_picture = Zoom::Picture::Battle;
void Zoom::SetPicture(Picture p) { g_picture = p; }
bool Zoom::Splits(int w, int h) { return g_on && g_picture == Picture::Battle && w == g_iw && h == g_ih; }
bool Zoom::Crops(int w, int h) { return g_on && g_picture != Picture::Whole && w == g_iw && h == g_ih; }
int Zoom::DisplayW() { return g_dw; }
int Zoom::DisplayH() { return g_dh; }
int Zoom::InternalW() { return g_iw; }
int Zoom::InternalH() { return g_ih; }
int Zoom::PanelH() { return g_panel; }
float Zoom::Current() { return g_on ? g_z : 1.0f; }

void Zoom::SetMenu(bool open, bool keepView) {
    g_menu = open;
    if (g_on && g_keep) g_kept = g_target;
    g_keep = keepView;
    if (g_on) g_target = keepView ? g_kept : 1.0f;
}

void Zoom::SetWindow(const RECT& r) { g_window = r; }

RECT Zoom::WindowPlace(const RECT& r) {
    const int w = r.right - r.left, h = r.bottom - r.top;
    const int x = std::max(0, std::min((int)r.left - (g_bw - g_dw) / 2, g_dw - w)), y = std::max(0, std::min((int)r.top - (g_bh - (g_dh - g_panel)) / 2, g_dh - h));
    return {x, y, x + w, y + h};
}

bool Zoom::OnWheel(int notches) {
    if (!g_on || !notches || Least() >= Most()) return false;
    if (g_menu) return true;
    double now = Seconds();
    if (now < g_holdUntil) return true;     // resting
    float from = g_target;
    float t = from * powf(g_step, (float)notches);
    for (float rest : {Home(), g_start})     // close to a resting point: land on it
        if (fabsf(t / rest - 1.0f) < (g_step - 1.0f) * 0.4f) t = rest;
    // detent: passing through a resting point stops there; the next notch (after
    // a short rest) continues
    for (float rest : {Home(), g_start}) {
        if (!g_detent || from == rest) continue;
        if ((from - rest) * (t - rest) < 0) t = rest;
        if (t == rest) g_holdUntil = now + 0.25;
    }
    float nt = std::max(Least(), std::min(Most(), t));
    if (nt != g_target || notches) g_lastChange = now;
    g_target = nt;
    return true;
}

bool Zoom::OnKey(UINT vk) {
    if (!g_on || g_menu) return false;
    if (vk == VK_ADD) vk = VK_OEM_PLUS;            // the number pad's
    if (vk == VK_SUBTRACT) vk = VK_OEM_MINUS;
    auto down = [](int k) { return (GetKeyState(k) & 0x8000) != 0; };
    // Shift may be held as well: on some keyboards the plus needs it
    auto is = [&](const Shortcut& s) { return s.vk && s.vk == vk && s.ctrl == down(VK_CONTROL) && s.alt == down(VK_MENU) && (!s.shift || down(VK_SHIFT)); };
    if (is(g_keyReset)) { g_target = Home(); g_lastChange = Seconds(); return true; }
    if (is(g_keyIn)) return OnWheel(1);
    return is(g_keyOut) && OnWheel(-1);
}

bool Zoom::Animate() {
    if (!g_on) return false;
    double now = Seconds();
    double dt = g_lastAnim > 0 ? std::min(0.1, now - g_lastAnim) : 0.016;
    g_lastAnim = now;
    float z = g_z, t = g_target;
    if (z == t) return false;
    // exponential approach in log space, ~95% of the way in 0.2 s
    float lz = logf(z), lt = logf(t);
    lz += (lt - lz) * (float)(1.0 - exp(-dt / 0.065));
    z = expf(lz);
    if (fabsf(z - t) < 0.0015f) z = t;
    z = std::max(z, std::min((float)g_z, (float)g_zDrawn));   // not further than the game has drawn
    g_z = z;
    return true;
}

double Zoom::LastChange() { return g_lastChange; }
bool Zoom::Animating() { return g_on && g_z != g_target; }

RECT Zoom::Needed() {
    const RECT all = {0, 0, g_bw, g_bh};
    if (!g_on || g_z != g_target || Seconds() - g_lastChange < 1.5) return all;
    // Two pixels more on each side for the smoothing filters. Even sizes and
    // offsets keep the middle, where the camera is, on the same pixel.
    const int x = std::max(0, (int)((g_bw - g_dw / g_z) * 0.5f) - 2) & ~7;
    const int y = std::max(0, (int)((g_bh - (g_dh - g_panel) / g_z) * 0.5f) - 2) & ~1;
    return {x, y, g_bw - x, g_bh - y};
}

void Zoom::Drawn(const RECT& part) {
    if (part.left <= 0 && part.top <= 0) { g_zCopied = 0; return; }   // counts from Latch() on
    g_zCopied = std::max((float)g_dw / (part.right - part.left), (float)(g_dh - g_panel) / (part.bottom - part.top));
    g_zDrawn = (float)g_zCopied;
}

void Zoom::Latch() { g_zDrawn = (float)g_zCopied; }

void Zoom::BattlefieldSource(float& x, float& y, float& w, float& h) {
    float z = Current();
    w = g_dw / z;
    h = (g_dh - g_panel) / z;
    x = (g_bw - w) * 0.5f;
    y = (g_bh - h) * 0.5f;
}

void Zoom::Regions(const Viewport& vp, const Frame& f, Filter filter, std::vector<Region>& out) {
    const int frameW = f.width, frameH = f.height, rows = f.Rows();      // below them: a window
    out.clear();
    if (!g_on || vp.w <= 0 || vp.h <= 0 || frameW <= 0 || frameH <= 0) return;
    if (g_picture == Picture::Corner) {
        Region page;
        page.x = vp.x; page.y = vp.y; page.w = vp.w; page.h = vp.h;
        page.u0 = page.v0 = 0;
        page.u1 = (float)g_dw / frameW; page.v1 = (float)g_dh / frameH;
        page.filter = filter;
        out.push_back(page);
        return;
    }
    const float s = (float)vp.h / g_dh;
    const int split = vp.y + (int)((g_dh - g_panel) * s + 0.5f);
    float bx, by, bw, bh;
    BattlefieldSource(bx, by, bw, bh);
    Region field, panel;
    field.x = vp.x; field.y = vp.y; field.w = vp.w; field.h = split - vp.y;
    field.u0 = bx / frameW; field.v0 = by / frameH;
    field.u1 = (bx + bw) / frameW; field.v1 = (by + bh) / frameH;
    // one look at every zoom: nearest and sharp turn into pixel art between
    // integer scales (the same there, crisp in between); the smooth filters
    // work at any scale, but only for enlarging
    const bool smooth = filter == Filter::Bilinear || (filter >= Filter::Bicubic && field.w >= bw);
    field.filter = smooth || Current() == 1.0f ? filter : Filter::PixelArt;
    panel.x = vp.x; panel.y = split; panel.w = vp.w; panel.h = vp.y + vp.h - split;
    panel.u0 = 0; panel.v0 = (float)(rows - g_panel) / frameH;
    panel.u1 = (float)g_dw / frameW; panel.v1 = (float)rows / frameH;
    panel.filter = filter;
    out.push_back(field);
    out.push_back(panel);
    if (IsRectEmpty(&f.dialog)) return;
    const RECT at = WindowPlace(f.dialog);
    auto px = [&](int v) { return (int)(v * s + 0.5f); };
    Region window;
    const RECT& part = f.dialogPart;
    window.x = vp.x + px(at.left + part.left); window.w = vp.x + px(at.left + part.right) - window.x;
    window.y = vp.y + px(at.top + part.top); window.h = vp.y + px(at.top + part.bottom) - window.y;
    window.u0 = (float)(Frame::kPad + part.left) / frameW; window.v0 = (float)(rows + Frame::kPad + part.top) / frameH;
    window.u1 = (float)(Frame::kPad + part.right) / frameW; window.v1 = (float)(rows + Frame::kPad + part.bottom) / frameH;
    window.filter = filter;
    out.push_back(window);
}

void Zoom::GameToDisplay(float gx, float gy, float& dx, float& dy) {
    if (!g_on || g_picture == Picture::Corner) { dx = gx; dy = gy; return; }
    if (!IsRectEmpty(&g_window) && gx >= g_window.left && gx <= g_window.right && gy >= g_window.top && gy <= g_window.bottom) {
        const RECT at = WindowPlace(g_window);
        dx = gx - g_window.left + at.left; dy = gy - g_window.top + at.top;
        return;
    }
    if (gy >= g_bh) { dx = gx; dy = gy - g_bh + (g_dh - g_panel); return; }
    float x, y, w, h;
    BattlefieldSource(x, y, w, h);
    float z = Current();
    dx = (gx - x) * z;
    dy = (gy - y) * z;
}

// On the battlefield or the panel, without a window
static void FieldToGame(float dx, float dy, int& gx, int& gy) {
    int bh = g_dh - g_panel;
    if (dy >= bh) {   // panel: 1:1, the screen's right and bottom edges are the game's edges
        gx = dx >= g_dw - 1 ? g_iw - 1 : (int)dx;
        gy = (int)(dy - bh) + g_bh;
        if (dy >= g_dh - 1) gy = g_ih - 1;
        gx = std::max(0, std::min(g_iw - 1, gx)); gy = std::max(0, std::min(g_ih - 1, gy));
        return;
    }
    float x, y, w, h;
    Zoom::BattlefieldSource(x, y, w, h);
    float z = Zoom::Current();
    gx = (int)floorf(x + dx / z);
    gy = (int)floorf(y + dy / z);
    // the screen's edges are the game's edges (edge scrolling)
    if (dx <= 0) gx = 0;
    if (dx >= g_dw - 1) gx = g_iw - 1;
    if (dy <= 0) gy = 0;
    gx = std::max(0, std::min(g_iw - 1, gx)); gy = std::max(0, std::min(g_ih - 1, gy));
}

POINT Zoom::Behind(int dx, int dy) {
    int x, y;
    FieldToGame(dx + 0.5f, dy + 0.5f, x, y);
    return {x, y};
}

void Zoom::DisplayToGame(float dx, float dy, int& gx, int& gy) {
    if (!g_on) { gx = (int)dx; gy = (int)dy; return; }
    if (g_picture == Picture::Corner) {   // 1:1; the edges for the scenario editor, which scrolls there
        gx = dx >= g_dw - 1 ? g_iw - 1 : (int)dx;
        gy = dy >= g_dh - 1 ? g_ih - 1 : (int)dy;
        return;
    }
    const RECT& r = g_window;
    const RECT at = WindowPlace(r);
    if (!IsRectEmpty(&r) && PtInRect(&at, POINT{(int)dx, (int)dy})) { gx = (int)dx - at.left + r.left; gy = (int)dy - at.top + r.top; return; }
    FieldToGame(dx, dy, gx, gy);
    if (!PtInRect(&r, POINT{gx, gy})) return;
    // Beside the window on the display, but zoomed, this place of the battlefield is one that the
    // window covers in the game's picture. So the nearest one beside it there: a button is hit only where it is seen.
    const int left = gx - r.left + 1, top = gy - r.top + 1, right = r.right - gx, bottom = r.bottom - gy, least = std::min({left, top, right, bottom});
    if (least == left) gx -= left;
    else if (least == right) gx += right;
    else if (least == top) gy -= top;
    else gy += bottom;
}

} // namespace swgbm
