#include "ddraw_impl.h"
#include "window.h"
#include "presenter.h"
#include "patches.h"
#include "audiofix.h"
#include "netfix.h"
#include "savebackup.h"
#include "crash.h"
#include "textlayer.h"
#include "hook.h"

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

// Steam's programs restore their code after the DLLs are loaded. The first thing the
// restored program does is to ask for the version of Windows: the patches go in there.
static DWORD(WINAPI* oGetVersion)() = nullptr;
static bool g_patched = false;
static bool CodeThere(GameExe exe) {
    static const uint8_t start[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68};
    const uintptr_t at = exe == GameExe::BaseGame ? 0x632881 : 0x636601;
    return exe == GameExe::Unknown || exe == GameExe::ExpandingFronts || memcmp((void*)at, start, sizeof(start)) == 0;
}
static DWORD WINAPI H_GetVersion() {
    if (!g_patched && CodeThere(DetectExe())) { g_patched = true; LOG("the program's code is there now"); Patches::Apply(DetectExe()); }
    return oGetVersion();
}

// The game asks the registry (CDPath) where its CD is. GOG's installer writes "C:"
// there. A game folder that was only copied or unpacked for Wine has no such entry:
// the base game then wants a CD before any battle. The entry is added if it is missing.
static void AddCdPath() {
    if (!WineVersion()) return;
    for (const char* game : {"Star Wars Galactic Battlegrounds", "Star Wars Galactic Battlegrounds: Clone Campaigns"}) {
        char key[160];
        snprintf(key, sizeof(key), "Software\\LucasArts Entertainment Company LLC\\%s\\1.0", game);
        if (RegGetValueA(HKEY_LOCAL_MACHINE, key, "CDPath", RRF_RT_ANY, nullptr, nullptr, nullptr) != ERROR_FILE_NOT_FOUND) continue;
        const LSTATUS e = RegSetKeyValueA(HKEY_LOCAL_MACHINE, key, "CDPath", REG_SZ, "C:", 3);
        LOG("%s: CDPath was missing, added: %ld", game, e);
    }
}

static void Init() {
    if (g_init) return;
    g_init = true;
    GameExe exe = DetectExe();
    LOG("SWGB Modern %s, ddraw loaded into %s build%s", Version(), ExeName(exe), PictureOnly() ? ", only for the picture" : "");
    Crash::Install();          // before any code of the game runs: a crash at its start leaves a dump too
    AddCdPath();
    TextLayer::Install();
    Window::InstallHooks();
    AudioFix::Install();
    NetFix::Install();
    SaveBackup::Install();
    if (CodeThere(exe)) { g_patched = true; Patches::Apply(exe); }
    else {
        oGetVersion = (decltype(oGetVersion))HookIAT(nullptr, "KERNEL32.dll", "GetVersion", (void*)H_GetVersion);
        LOG("the program restores its code when it starts: patches wait, %s", oGetVersion ? "ok" : "failed");
    }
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
    if (!checked) { checked = true; CheckEfWindowMode(); Patches::Started(DetectExe()); }
    if (!out) return DDERR_INVALIDPARAMS;
    *out = new DDraw();
    LOG("DirectDrawCreate%s", g_patched ? "" : ": the program's code was never recognized, it runs without the patches");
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
