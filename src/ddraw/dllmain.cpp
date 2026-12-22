#include "ddraw_impl.h"
#include "window.h"
#include "presenter.h"
#include "patches.h"
#include "audiofix.h"
#include "netfix.h"
#include "crash.h"
#include "textlayer.h"

using namespace swgbm;
namespace swgbm { void StartProfiler(); }

// EF's "Window Mode" loads wndmode.dll, which hooks DirectDraw for itself: the
// game then ends during the start without a word. The launcher checks for it;
// this is for a game started without the launcher.
static void CheckEfWindowMode() {
    if (DetectExe() != GameExe::ExpandingFronts || !GetModuleHandleW(L"wndmode.dll")) return;
    LOG("Expanding Fronts' Window Mode is on: it cannot work together with this ddraw.dll");
    const int r = MessageBoxW(nullptr,
        L"Expanding Fronts' \"Window Mode\" doesn't work with SWGB Modern and would make the game close on startup.\n\n"
        L"Do you want to turn it off? You will need to start the game again afterwards. To play in a window, use the Display tab in the SWGB Modern launcher instead.",
        L"SWGB Modern", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
    if (r != IDYES) return;
    const DWORD off = 0;
    const LSTATUS e = RegSetKeyValueW(HKEY_CURRENT_USER,
        L"Software\\LucasArts Entertainment Company LLC\\Star Wars Galactic Battlegrounds: Expanding Fronts\\Configurator",
        L"Window Mode", REG_DWORD, &off, sizeof(off));
    LOG("Window Mode turned off: %ld", e);
    TerminateProcess(GetCurrentProcess(), 0);   // ExitProcess hangs here: wndmode.dll and EF have threads and hooks of their own
}

static bool g_init = false;

static void Init() {
    if (g_init) return;
    g_init = true;
    GameExe exe = DetectExe();
    LOG("SWGB Modern ddraw loaded into %s build", ExeName(exe));
    TextLayer::Install();
    Window::InstallHooks();
    AudioFix::Install();
    NetFix::Install();
    Patches::Apply(exe);
    StartProfiler();
}

extern "C" {

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        // ddraw.dll is imported by the exe, so this runs before any game code:
        // safe to patch the image here. IAT hooks & patches only touch memory.
        Init();
    } else if (reason == DLL_PROCESS_DETACH) {
        // Process is exiting; don't wait on threads here.
    }
    return TRUE;
}

HRESULT WINAPI DirectDrawCreate(GUID*, LPDIRECTDRAW* out, IUnknown*) {
    Init();
    static bool checked = false;
    if (!checked) { checked = true; CheckEfWindowMode(); }
    static bool crashInstalled = false;
    if (!crashInstalled) { crashInstalled = true; Crash::Install(); }
    if (!out) return DDERR_INVALIDPARAMS;
    *out = new DDraw();
    LOG("DirectDrawCreate");
    return DD_OK;
}

HRESULT WINAPI DirectDrawCreateEx(GUID*, LPVOID* out, REFIID, IUnknown*) {
    LOG("DirectDrawCreateEx requested - only DirectDraw 1 is emulated");
    if (out) *out = nullptr;
    return DDERR_UNSUPPORTED;
}

HRESULT WINAPI DirectDrawCreateClipper(DWORD, LPDIRECTDRAWCLIPPER* out, IUnknown*) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = new DDClipper();
    return DD_OK;
}

typedef BOOL(WINAPI* EnumCbA)(GUID*, LPSTR, LPSTR, LPVOID);
typedef BOOL(WINAPI* EnumCbW)(GUID*, LPWSTR, LPWSTR, LPVOID);
typedef BOOL(WINAPI* EnumCbExA)(GUID*, LPSTR, LPSTR, LPVOID, HMONITOR);

HRESULT WINAPI DirectDrawEnumerateA(EnumCbA cb, LPVOID ctx) {
    if (cb) cb(nullptr, (LPSTR) "Primary Display Driver", (LPSTR) "display", ctx);
    return DD_OK;
}
HRESULT WINAPI DirectDrawEnumerateW(EnumCbW cb, LPVOID ctx) {
    if (cb) cb(nullptr, (LPWSTR)L"Primary Display Driver", (LPWSTR)L"display", ctx);
    return DD_OK;
}
HRESULT WINAPI DirectDrawEnumerateExA(EnumCbExA cb, LPVOID ctx, DWORD) {
    if (cb) cb(nullptr, (LPSTR) "Primary Display Driver", (LPSTR) "display", ctx, nullptr);
    return DD_OK;
}
HRESULT WINAPI DllCanUnloadNow() { return S_FALSE; }
HRESULT WINAPI DllGetClassObject(REFCLSID, REFIID, LPVOID* p) { if (p) *p = nullptr; return CLASS_E_CLASSNOTAVAILABLE; }

} // extern "C"
