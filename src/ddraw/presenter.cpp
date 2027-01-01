#include "presenter.h"
#include "patches.h"
#include "ddraw_impl.h"
#include "hook.h"
#include "window.h"
#include "capture.h"
#include "zoom.h"
#include "textoverlay.h"
#include <algorithm>
#include <math.h>

namespace swgbm {
void LogThreadReport();

Presenter& Presenter::Get() {
    static Presenter* p = [] {
        auto* x = new Presenter();
        InitializeCriticalSection(&x->ovLock_);
        return x;
    }();
    return *p;
}

static Filter ParseFilter(const std::string& s) {
    if (s == "sharp" || s == "sharpbilinear") return Filter::Sharp;
    if (s == "bilinear" || s == "linear") return Filter::Bilinear;
    if (s == "bicubic") return Filter::Bicubic;
    if (s == "lanczos") return Filter::Lanczos;
    if (s == "smooth" || s == "smooth4x") return Filter::Bilinear;
    return Filter::Nearest;
}

static ScaleMode ParseScale(const std::string& s) {
    if (s == "integer") return ScaleMode::Integer;
    if (s == "stretch") return ScaleMode::Stretch;
    return ScaleMode::Aspect;
}

void Presenter::Start(HWND hwnd) {
    State();
    if (InterlockedCompareExchange(&running_, 1, 0) != 0) return;
    hwnd_ = hwnd;
    frameEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    consumedEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    thread_ = CreateThread(nullptr, 0, ThreadMain, this, 0, nullptr);
}

void Presenter::Stop() {
    if (!InterlockedExchange(&running_, 0)) return;
    SetEvent(frameEvent_);
    // keep answering messages the render thread's API may send to the window
    const DWORD until = GetTickCount() + 2000;
    while (GetTickCount() < until) {
        DWORD w = MsgWaitForMultipleObjects(1, &thread_, FALSE, 50, QS_SENDMESSAGE);
        if (w == WAIT_OBJECT_0) break;
        MSG m;
        PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
    CloseHandle(thread_);
    thread_ = nullptr;
}

void Presenter::FrameReady(bool flip) {
    if (!running_) return;
    if (flip) {
        Window::NotifyFlip();
        ResetEvent(consumedEvent_);
        SetEvent(frameEvent_);
        // Back-pressure: wait until the presenter has copied this frame so the
        // game never runs more than one frame ahead of the display.
        if (!hurry_) WaitForSingleObject(consumedEvent_, 100);
    } else {
        SetEvent(frameEvent_);
    }
}

Viewport Presenter::CurrentViewport() {
    // Computed on demand from the live window size and game mode so input
    // mapping is correct even before the first frame of a new mode is shown.
    HWND h = State().hwnd;
    if (!h) return {0, 0, 800, 600};
    RECT rc;
    GetClientRect(h, &rc);
    int gw = State().modeW, gh = State().modeH;
    if (Zoom::Crops(gw, gh)) { gw = Zoom::DisplayW(); gh = Zoom::DisplayH(); }
    return ComputeViewport(rc.right, rc.bottom, gw, gh);
}

void Presenter::GameSize(int& w, int& h) {
    w = State().modeW;
    h = State().modeH;
}

const char* Presenter::BackendName() { return backendName_; }

void Presenter::SetOverlay(const uint32_t* px, int w, int h, float x, float y, float rw, float rh, bool hideFrame, int y0, int y1) {
    {
        Locked hold(ovLock_);
        Overlay& o = ovShared_;
        bool resized = o.width != w || o.height != h;
        if (resized) o.pixels.assign((size_t)w * h, 0);
        if (y0 < 0 || resized) { y0 = 0; y1 = h; }
        if (y1 > y0) memcpy(o.pixels.data() + (size_t)y0 * w, px + (size_t)y0 * w, (size_t)(y1 - y0) * w * 4);
        if (resized || !ovChanged_) { o.dirtyY0 = y0; o.dirtyY1 = y1; }
        else { o.dirtyY0 = std::min(o.dirtyY0, y0); o.dirtyY1 = std::max(o.dirtyY1, y1); }
        o.visible = true; o.width = w; o.height = h; o.x = x; o.y = y; o.w = rw; o.h = rh; o.hideFrame = hideFrame;
        ovChanged_ = true;
    }
    if (frameEvent_) SetEvent(frameEvent_);
}

void Presenter::ClearOverlay() {
    {
            Locked hold(ovLock_);
            if (ovShared_.visible) { ovShared_.visible = false; ovChanged_ = true; }
    }
    if (frameEvent_) SetEvent(frameEvent_);
}

void Presenter::SetInput(std::vector<InputBox> boxes) {
    {
        Locked hold(ovLock_);
        const auto same = [](const InputBox& a, const InputBox& b) { return a.SamePlace(b) && a.pixels == b.pixels; };
        if (std::equal(boxes.begin(), boxes.end(), input_.begin(), input_.end(), same)) return;
        input_ = std::move(boxes);
        inputChanged_ = true;
    }
    if (frameEvent_) SetEvent(frameEvent_);
}

Viewport Presenter::ComputeViewport(int cw, int ch, int gw, int gh) {
    ScaleMode mode = (ScaleMode)scaleMode_;
    if (cw <= 0 || ch <= 0 || gw <= 0 || gh <= 0) return {0, 0, std::max(cw, 1), std::max(ch, 1)};
    if (mode == ScaleMode::Stretch) return {0, 0, cw, ch};
    double s = std::min((double)cw / gw, (double)ch / gh);
    if (mode == ScaleMode::Integer && s >= 1.0) s = floor(s);
    int w = (int)lround(gw * s), h = (int)lround(gh * s);
    return {(cw - w) / 2, (ch - h) / 2, w, h};
}

static std::string RendererSetting() { return CfgWord("Display", "Renderer", {"auto", "d3d11", "d3d12", "d3d10", "vulkan", "opengl", "software", "gdi"}); }

std::unique_ptr<Renderer> Presenter::CreateBackend(RendererGuard& guard) {
    std::string want = RendererSetting();
    std::vector<std::string> order;
    if (want != "auto") order.push_back(want);
    for (const char* b : {"d3d11", "opengl", "d3d12", "vulkan", "d3d10", "software"})
        if (want != b) order.push_back(b);
    for (auto& name : order) {
        if (guard.LeftOut(name)) { LOG("Renderer: %s is left out, it failed repeatedly", name.c_str()); continue; }
        std::unique_ptr<Renderer> r;
        if (name == "d3d11") r = CreateD3D11Renderer();
        else if (name == "d3d10") r = CreateD3D10Renderer();
        else if (name == "d3d12") r = CreateD3D12Renderer();
        else if (name == "opengl") r = CreateOpenGLRenderer();
        else if (name == "vulkan") r = CreateVulkanRenderer();
        else if (name == "software" || name == "gdi") r = CreateSoftwareRenderer();
        if (!r) continue;
        guard.Starting(name);
        if (r->Init(hwnd_)) {
            backendKey_ = name;
            LOG("Renderer: using %s%s", r->Name(), name == order.front() ? "" : " (fallback)");
            return r;
        }
        guard.NotStarted();
        LOG("Renderer: %s failed to initialise", r->Name());
    }
    return nullptr;
}

static void DumpFrameBMP(const Frame& f) {
    std::wstring path = LogDir() + L"\\SWGBModern_frame.bmp";
    FILE* fp = _wfopen(path.c_str(), L"wb");
    if (!fp) return;
    // 8-bit indexed: the exact palette indices the engine drew, plus its palette
    int w = f.width, h = f.Rows(), stride = (w + 3) & ~3;
    BITMAPFILEHEADER fh = {};
    BITMAPINFOHEADER ih = {};
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih) + 256 * 4;
    fh.bfSize = fh.bfOffBits + stride * h;
    ih.biSize = sizeof(ih); ih.biWidth = w; ih.biHeight = h; ih.biPlanes = 1; ih.biBitCount = 8; ih.biClrUsed = 256;
    fwrite(&fh, sizeof(fh), 1, fp);
    fwrite(&ih, sizeof(ih), 1, fp);
    for (int i = 0; i < 256; i++) { uint32_t c = f.palette[i] & 0xFFFFFF; fwrite(&c, 4, 1, fp); }
    std::vector<uint8_t> row(stride, 0);
    for (int y = h - 1; y >= 0; y--) {
        memcpy(row.data(), f.pixels.data() + (size_t)y * w, w);
        f.DialogRow(y, row.data());
        fwrite(row.data(), 1, stride, fp);
    }
    fclose(fp);
}

// Wine takes X11 as long as there is a DISPLAY. The launcher removes that for a game on Wayland.
// Wine 11.23 keeps WAYLAND_DISPLAY from Windows programs, so the launcher says it with a
// variable of its own. For a game started without it: Wine passes the kind of session on,
// under this name (seen in 11.23 only) or its own.
static bool OnXWayland() {
    char s[64];
    auto is = [&](const char* name, const char* value) { const DWORD n = GetEnvironmentVariableA(name, s, sizeof(s)); return n && n < sizeof(s) && (!value || !_stricmp(s, value)); };
    return WineVersion() && is("DISPLAY", nullptr) &&
           (is("SWGBM_XWAYLAND", "1") || is("WINE_HOST_XDG_SESSION_TYPE", "wayland") || is("XDG_SESSION_TYPE", "wayland"));
}

// Refresh rates of all monitors in use, each once
static std::vector<int> MonitorRates() {
    std::vector<int> all;
    DISPLAY_DEVICEW d = {};
    d.cb = sizeof(d);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &d, 0); i++) {
        DEVMODEW dm = {};
        dm.dmSize = sizeof(dm);
        if (!(d.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) || !EnumDisplaySettingsW(d.DeviceName, ENUM_CURRENT_SETTINGS, &dm)) continue;
        const int hz = (int)dm.dmDisplayFrequency;
        if (hz > 1 && std::find(all.begin(), all.end(), hz) == all.end()) all.push_back(hz);
    }
    return all;
}

// On Wayland no program learns where its window is: Wine says 0,0, whichever monitor it is on.
// With monitors of different rates the limiter then took the wrong one (75 pictures per second
// on a 60 Hz monitor). SWGBM_HZ is for the test: it stands for such a wrong rate.
static int WrongHz() {
    char s[8];
    return GetEnvironmentVariableA("SWGBM_HZ", s, sizeof(s)) - 1 < sizeof(s) - 1 ? atoi(s) : 0;
}
static bool PlaceUnknown() {
    return WrongHz() || (OnWayland() && MonitorRates().size() > 1);
}

void Presenter::LoadOptions(PresentOptions& opt, int& maxFps) {
    const std::string filter = CfgWord("Display", "Filter", {"auto", "nearest", "sharp", "bilinear", "bicubic", "lanczos", "sharpbilinear", "linear", "smooth", "smooth4x"});
    opt.filter = ParseFilter(filter);
    autoFilter_ = filter == "auto";
    opt.vsync = CfgBool("Display", "VSync", true);
    opt.whole = false;
    scaleMode_ = (LONG)ParseScale(CfgWord("Display", "ScaleMode", {"aspect", "integer", "stretch"}));
    rendererName_ = RendererSetting();
    maxFps = CfgInt("Display", "MaxFPS", 0);
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &mi);
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    int hz = 60;
    if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) hz = (int)dm.dmDisplayFrequency;
    if (WrongHz()) hz = WrongHz();
    if (measuredHz_) hz = measuredHz_;
    measure_ = opt.vsync && maxFps <= 0 && !measuredHz_ && PlaceUnknown();
    // Drivers can force VSync off ("Wait for vertical refresh: off"); cap at the
    // refresh rate of the monitor the window is on regardless.
    if (maxFps <= 0 && opt.vsync) maxFps = hz;
    Patches::SetDisplayRate(maxFps > 0 && (!opt.vsync || maxFps < hz) ? maxFps : hz);
    // An X11 window on a Wayland desktop (XWayland) that waits for the screen gets about 58 pictures
    // per second on a 75 Hz monitor, and 74 without the wait (measured with KDE, the other monitor
    // at 60 Hz). The limiter keeps the pace there.
    if (opt.vsync && hz > 62 && OnXWayland()) {
        opt.vsync = false; opt.whole = true;
        maxFps = std::min(maxFps, hz);
        LOG("X11 on Wayland at %d Hz: the limiter keeps the pace, not the screen", hz);
    }
}

DWORD WINAPI Presenter::ThreadMain(void* p) { ((Presenter*)p)->Run(); return 0; }

namespace {

int64_t Ticks() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
int64_t TicksPerSecond() { static const int64_t f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x.QuadPart; }(); return f; }

// Frame limiter on a high-resolution timer.
class Pacer {
public:
    Pacer() {
        timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
        if (!timer_) timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
    ~Pacer() { if (timer_) CloseHandle(timer_); }
    void Wait(int maxFps) {
        if (maxFps <= 0 || !timer_) return;
        const int64_t now = Ticks(), target = last_ + TicksPerSecond() / maxFps;
        if (target <= now) { last_ = now; return; }
        LARGE_INTEGER due;
        due.QuadPart = -((target - now) * 10000000 / TicksPerSecond());
        SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE);
        WaitForSingleObject(timer_, 1000);
        last_ = target;
    }
private:
    HANDLE timer_ = nullptr;
    int64_t last_ = Ticks();
};

// Times pictures that follow each other without a pause. With VSync each waits for the screen,
// so their rate is the one of the monitor the window is on.
class RateProbe {
public:
    // After each picture shown. True when the measurement is over; hz is 0 if no monitor fits.
    bool Shown(int& hz) {
        const int64_t now = Ticks();
        if (++shown_ <= kFirst) { from_ = now; return false; }       // the first ones only fill the queue
        const double seconds = (double)(now - from_) / TicksPerSecond();
        if (shown_ < kFirst + kTimed && seconds < 2) return false;
        const double rate = (shown_ - kFirst) / seconds;
        shown_ = 0;
        hz = 0;
        for (int m : MonitorRates()) if (fabs(rate - m) < m * 0.03 && (!hz || fabs(rate - m) < fabs(rate - hz))) hz = m;
        tries_++;
        LOG("refresh rate: %.1f pictures per second measured%s", rate, hz ? "" : ", which fits no monitor");
        since_ = GetTickCount();
        return hz || tries_ >= 3;
    }
    bool Due() const { return GetTickCount() - since_ > 2000; }      // the window may still be moved at the start
    void Again() { *this = RateProbe(); }
private:
    static constexpr int kFirst = 10, kTimed = 60;
    int shown_ = 0, tries_ = 0;
    int64_t from_ = 0;
    DWORD since_ = GetTickCount();
};

// Tells when the settings file was saved.
class SettingsWatch {
public:
    bool Changed() {
        if (GetTickCount() - checked_ <= 500) return false;
        checked_ = GetTickCount();
        const FILETIME t = Stamp();
        // True once more at the next check: the file may have been half written
        // or just being replaced, and missing keys read as defaults.
        const bool changed = CompareFileTime(&t, &time_) != 0, again = again_;
        again_ = changed;
        time_ = t;
        return changed || again;
    }
private:
    static FILETIME Stamp() {
        WIN32_FILE_ATTRIBUTE_DATA a;
        return GetFileAttributesExW(ConfigPath().c_str(), GetFileExInfoStandard, &a) ? a.ftLastWriteTime : FILETIME{};
    }
    FILETIME time_ = Stamp();
    DWORD checked_ = GetTickCount();
    bool again_ = false;
};

// What the log says every 5 s.
struct Stats {
    DWORD shown = 0, fresh = 0, skipped = 0, since = GetTickCount();
    int64_t snapshot = 0, present = 0;
    void Report(const Frame& f, const Viewport& vp, const char* backend) {
        const DWORD ms = GetTickCount() - since;
        if (ms < 5000) return;
        LOG("present: %.1f fps (%.1f with new content, %.1f/s identical skipped), game %dx%d -> viewport %dx%d @%d,%d (%s)",
            shown * 1000.0 / ms, fresh * 1000.0 / ms, skipped * 1000.0 / ms, f.width, f.Rows(), vp.w, vp.h, vp.x, vp.y, backend);
        if (CfgBool("Debug", "ThreadReport", false)) {
            LOG("present: time per 5s: snapshot %.0f ms, present %.0f ms", snapshot * 1000.0 / TicksPerSecond(), present * 1000.0 / TicksPerSecond());
            LogThreadReport();
        }
        *this = Stats();
    }
};

} // namespace

Viewport Presenter::ViewportFor(const Frame& f, int cw, int ch) {
    return Zoom::Crops(f.width, f.Rows()) ? ComputeViewport(cw, ch, Zoom::DisplayW(), Zoom::DisplayH())
                                           : ComputeViewport(cw, ch, f.width, f.Rows());
}

// No primary surface yet (intro videos during startup): the overlay is shown
// on a black frame of the current mode's size.
bool Presenter::BlankFrame(Frame& f) {
    {
            Locked hold(ovLock_);
            if (!ovShared_.visible && !ovRender_.visible) return false;
    }
    const int w = std::max(1, State().modeW), h = std::max(1, State().modeH);
    if (f.width != w || f.height != h) { f.width = w; f.height = h; f.pixels.assign((size_t)w * h, 0); f.extra = 0; f.dialog = {}; }
    memset(f.palette, 0, sizeof(f.palette));
    f.MarkAll();
    return true;
}

// Text layer (HD text, zoom), drawn at the viewport's resolution. Returns
// whether the picture changes with it.
bool Presenter::UpdateText(const Frame& f, int cw, int ch) {
    const Viewport vp = ViewportFor(f, cw, ch);
    int y0 = 0, y1 = 0;
    bool any = false;
    if (!TextOverlay::Build(textOv_.pixels, vp.w, vp.h, f.width, f.Rows(), f.palette, y0, y1, textOv_.spans, any)) {
        textOv_.dirtyY0 = textOv_.dirtyY1 = 0;
        return false;
    }
    const bool was = textOv_.visible;
    textOv_.visible = any;
    textOv_.width = vp.w; textOv_.height = vp.h;
    textOv_.x = 0; textOv_.y = 0; textOv_.w = (float)f.width; textOv_.h = (float)f.height;
    textOv_.hideFrame = false;
    textOv_.dirtyY0 = was ? y0 : 0;
    textOv_.dirtyY1 = was ? y1 : vp.h;
    if (!was) textOv_.spans.clear();
    return was || any;
}

// Picks up what SetOverlay/ClearOverlay left (copied, so producers never wait
// for the GPU). Returns whether there was anything.
bool Presenter::TakeOverlay() {
    Locked hold(ovLock_);
    const bool changed = ovChanged_;
    if (changed) {
        Overlay &s = ovShared_, &d = ovRender_;
        const bool resized = s.width != d.width || s.height != d.height;
        if (resized) d.pixels = s.pixels;
        else if (s.dirtyY1 > s.dirtyY0)
            memcpy(d.pixels.data() + (size_t)s.dirtyY0 * s.width, s.pixels.data() + (size_t)s.dirtyY0 * s.width,
                   (size_t)(s.dirtyY1 - s.dirtyY0) * s.width * 4);
        d.visible = s.visible; d.width = s.width; d.height = s.height;
        d.x = s.x; d.y = s.y; d.w = s.w; d.h = s.h; d.hideFrame = s.hideFrame;
        d.dirtyY0 = resized ? 0 : s.dirtyY0;
        d.dirtyY1 = resized ? s.height : s.dirtyY1;
        s.dirtyY0 = s.dirtyY1 = 0;
        ovChanged_ = false;
    } else {
        ovRender_.dirtyY0 = ovRender_.dirtyY1 = 0;
    }
    return changed;
}

// The text layer (or nothing) with the lines to type in on it, while there are any.
Overlay* Presenter::AddInput(Overlay* texts, bool textsChanged, const Viewport& vp, const Frame& f, bool& changed) {
    Overlay& o = inputOv_;
    bool moved = o.width != vp.w || o.height != vp.h || lastOverlay_ != &o || textsChanged;
    bool fresh;
    {
        Locked hold(ovLock_);
        fresh = inputChanged_;
        inputChanged_ = false;
        if (fresh) {
            moved |= !std::equal(input_.begin(), input_.end(), inputShown_.begin(), inputShown_.end(), [](auto& a, auto& b) { return a.SamePlace(b); });
            inputShown_ = input_;
        }
    }
    if (inputShown_.empty() || vp.w <= 0 || vp.h <= 0) return texts;
    o.dirtyY0 = o.dirtyY1 = 0;
    if (!moved && !fresh) return &o;
    changed = true;
    if (moved) {
        o.width = vp.w; o.height = vp.h;
        if (texts && texts->width == vp.w && texts->height == vp.h) o.pixels = texts->pixels;
        else o.pixels.assign((size_t)vp.w * vp.h, 0);
        o.visible = true;
        o.x = o.y = 0; o.w = (float)f.width; o.h = (float)f.height;
    }
    int top = vp.h, bottom = 0;
    for (const InputBox& b : inputShown_) {
        const int x0 = std::max(0, (int)b.x - vp.x), x1 = std::min(vp.w, (int)(b.x + b.w) - vp.x);
        const int y0 = std::max(0, (int)b.y - vp.y), y1 = std::min(vp.h, (int)(b.y + b.h) - vp.y);
        if (x1 <= x0 || y1 <= y0) continue;
        for (int y = y0; y < y1; y++) {
            const uint32_t* from = b.pixels.data() + (size_t)(y + vp.y - b.y) * b.w + (x0 + vp.x - b.x);
            uint32_t* to = o.pixels.data() + (size_t)y * vp.w + x0;
            for (int x = x0; x < x1; x++) *to++ = *from++ | 0xFF000000;
        }
        top = std::min(top, y0); bottom = std::max(bottom, y1);
    }
    o.MarkAll();
    if (!moved && bottom > top) { o.dirtyY0 = top; o.dirtyY1 = bottom; }
    return &o;
}

void Presenter::Run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    RendererGuard guard(GameDir() + L"\\SWGBModern.start", RendererSetting());
    std::unique_ptr<Renderer> r = CreateBackend(guard);
    backendName_ = r ? r->Name() : "none";
    PresentOptions opt;
    int maxFps = 0;
    LoadOptions(opt, maxFps);
    LOG("frame limiter: %d fps%s", maxFps, maxFps ? "" : " (off)");
    Capture::Init();
    const int dumpEvery = CfgInt("Debug", "DumpFrameSeconds", 0);
    DWORD lastDump = GetTickCount();
    int totalShown = 0, totalNew = 0;          // for captures
    double presentMs = 0;

    SettingsWatch settings;
    Pacer pacer;
    RateProbe probe;
    Stats stats;
    Frame frame;
    bool redraw = true;                        // everything, not only what changed
    int lastCw = -1, lastCh = -1;
    DWORD lastTry = GetTickCount();            // to make a renderer
    while (running_) {
        WaitForSingleObject(frameEvent_, 200); // periodic wake keeps resizes smooth
        if (!running_) break;
        if (InterlockedExchange(&repaint_, 0)) redraw = true;
        if (InterlockedExchange(&displayChanged_, 0)) {   // another monitor, resolution or refresh rate
            measuredHz_ = 0;
            probe.Again();
            LoadOptions(opt, maxFps);
            LOG("display changed: frame limiter %d fps", maxFps);
            redraw = true;
        }
        if (!r && GetTickCount() - lastTry > 1000) {      // the graphics card may be back (driver update, reset)
            r = CreateBackend(guard);
            backendName_ = r ? r->Name() : "none";
            lastTry = GetTickCount();
            redraw = true;
        }
        if (settings.Changed()) {              // the launcher's Save applies while the game runs
            const std::string before = rendererName_;
            LoadOptions(opt, maxFps);
            LOG("settings reloaded: renderer %s, filter %d, vsync %d, max fps %d", rendererName_.c_str(), (int)opt.filter, opt.vsync, maxFps);
            // A window keeps traces of the API that drew it (GL pixel format,
            // DXGI flip-model association), so switching APIs live is not
            // reliable: the renderer applies on the next game start.
            if (rendererName_ != before) LOG("renderer change to '%s' applies on next start", rendererName_.c_str());
            PostMessageW(hwnd_, WM_APP + 0x5157, 0, 0); // window mode / cursor lock, applied on the game thread
            redraw = true;
        }
        const bool timing = measure_ && probe.Due();
        if (timing) redraw = true;
        if (r) r->WaitForNextFrame();
        const int64_t t0 = Ticks();
        bool have = SnapshotPrimary(frame);
        stats.snapshot += Ticks() - t0;
        InterlockedIncrement(&taken_);
        SetEvent(consumedEvent_);
        if (!r || (!have && !BlankFrame(frame))) continue;

        RECT rc = {};
        if (!GetClientRect(hwnd_, &rc)) break;            // the window is gone
        const int cw = rc.right, ch = rc.bottom;
        // The zoom moves first: the text layer and the picture below must use the
        // same step, or the texts trail behind while it moves.
        const bool zoomed = Zoom::Splits(frame.width, frame.Rows());
        const bool zoomMoving = zoomed && Zoom::Animate();
        if (zoomMoving) SetEvent(frameEvent_);   // keep presenting until the zoom settles
        const bool textDirty = UpdateText(frame, cw, ch);
        if (Capture::Enabled()) {
            Capture::OnFrame(frame);
            Capture::Tick(hwnd_, totalShown, totalNew, presentMs);
            presentMs = 0;
        }
        if (cw <= 0 || ch <= 0) continue;                 // minimized: nothing to draw on
        if (redraw) frame.MarkAll();
        if (dumpEvery > 0 && GetTickCount() - lastDump > (DWORD)dumpEvery * 1000) {
            DumpFrameBMP(frame);
            lastDump = GetTickCount();
        }

        // videos (and other producers) first, then the text layer
        bool ovDirty = TakeOverlay();
        Overlay* use = ovRender_.visible ? &ovRender_ : textOv_.visible ? &textOv_ : nullptr;
        if (use != &ovRender_) use = AddInput(use, textDirty, ViewportFor(frame, cw, ch), frame, ovDirty);
        ovDirty = ovDirty || use != lastOverlay_ || (use == &textOv_ && textDirty);
        if (use && (redraw || use != lastOverlay_)) use->MarkAll();
        lastOverlay_ = use;
        r->SetOverlay(use);

        // Nothing new and nothing moved: keep the last presented image.
        // (The engine re-blits identical frames ~3x per real change.)
        if (!frame.Dirty() && !redraw && cw == lastCw && ch == lastCh && !ovDirty && !zoomMoving) {
            stats.skipped++;
        } else {
            lastCw = cw; lastCh = ch;
            const Viewport vp = ViewportFor(frame, cw, ch);
            opt.regions.clear();
            if (autoFilter_) {        // exact at whole-number sizes; at others nearest would make some pixels wider than their neighbours
                const bool crops = Zoom::Crops(frame.width, frame.Rows());
                const int gw = crops ? Zoom::DisplayW() : frame.width, gh = crops ? Zoom::DisplayH() : frame.Rows();
                opt.filter = vp.w % gw == 0 && vp.h % gh == 0 ? Filter::Nearest : Filter::Sharp;
            }
            // zoom: the game frame is larger than what is shown; the battlefield
            // and the panel are drawn as two regions, a page as one (see zoom.h)
            if (Zoom::Crops(frame.width, frame.Rows())) Zoom::Regions(vp, frame, opt.filter, opt.regions);
            else if (frame.extra) {            // only the game's picture
                opt.regions.push_back({vp.x, vp.y, vp.w, vp.h});
                opt.regions[0].v1 = (float)frame.Rows() / frame.height;
                opt.regions[0].filter = opt.filter;
            }
            if (frame.Dirty()) { stats.fresh++; totalNew++; }
            const int64_t t1 = Ticks();
            const bool ok = r->Present(frame, vp, cw, ch, opt);
            const int64_t took = Ticks() - t1;
            stats.present += took;
            presentMs += took * 1000.0 / TicksPerSecond();
            totalShown++;
            redraw = !ok || r->TakeRetry();
            if (!ok) {
                LOG("Renderer %s: present failed, recreating", r->Name());
                r.reset();
                if (!running_ || !IsWindow(hwnd_)) break;
                guard.Failed(backendKey_, GetTickCount64());
                r = CreateBackend(guard);
                backendName_ = r ? r->Name() : "none";
                lastTry = GetTickCount();
                continue;
            }
            stats.shown++;
            stats.Report(frame, vp, backendName_);
            if (timing) {
                SetEvent(frameEvent_);
                if (int hz = 0; probe.Shown(hz)) {
                    measuredHz_ = hz;
                    LoadOptions(opt, maxFps);
                    measure_ = false;
                    LOG("refresh rate: %s, frame limiter %d fps", hz ? "found" : "not found", maxFps);
                } else if (probe.Due()) continue;                    // no pause in between
            }
        }
        guard.Shown(GetTickCount64());
        // Pacing applies to skipped frames too: the game loop waits on this
        // thread (Flip/Blt back-pressure), so it keeps running at display rate.
        pacer.Wait(maxFps);
    }
}

} // namespace swgbm
