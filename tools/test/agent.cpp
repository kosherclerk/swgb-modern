// Test only, never part of the mod: lets several copies of the game run at once,
// without the mouse and the screen. Loaded into a test's own copy by agent_start.
// The copy gets a pointer, keys and focus of its own (from memory shared with
// gamelib.py), and its window stands beside the visible screen without ever
// being activated.
#include <winsock2.h>
#include <windows.h>
#include <tlhelp32.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <cstdint>
#include <cstring>
#include <cwchar>

struct Shared {
    volatile LONG x, y;              // pointer, in the picture of the (never visible) monitor
    volatile LONG front;             // 1: the game believes it has the focus
    volatile LONG clip[4], clipped;  // what the game asked ClipCursor for
    volatile uint32_t window;
    volatile uint8_t keys[256];
    // a picture: gamelib writes the rectangle and sets the event "ask"
    volatile LONG rect[4];           // x, y, width, height
    volatile LONG width, height;     // of the last picture shown; 0: none to be had this way
    volatile LONG taken;             // 1: the picture is in the second mapping
    volatile uint32_t focus;         // the control that gets the keys (name and chat lines), 0: the game
    volatile LONG packets, bytes, streamed, streamedBytes;     // sent to other players: with sendto, and with send
    volatile LONG stall;             // see Line()
};
static Shared* g;
static HWND g_main;
// SWGBM_AGENT=lock: a copy on the screen beside others, with the real mouse
// Where the window stands. Every copy has a place of its own (SWGBM_AWAY): Windows
// stops updating the picture of a window that others cover completely.
static int kAway = -8000;

// the first bytes of a function replaced by a jump; the original stays callable
template <class F> static F Reroute(const char* name, F hook, const char* lib);
template <class F> static F Detour(const char* name, F hook, const char* lib = "user32.dll") {
    uint8_t* p = (uint8_t*)GetProcAddress(LoadLibraryA(lib), name);
    if (!p) return nullptr;
    // user32's exports start either with "jmp [import]" (6 bytes) or with
    // "mov edi,edi; push ebp; mov ebp,esp" (5) or a system call "mov eax,n" (5)
    const int n = p[0] == 0xFF && p[1] == 0x25 ? 6 : (p[0] == 0x8B && p[1] == 0xFF && p[2] == 0x55) || p[0] == 0xB8 ? 5 : 0;
    if (!n) return Reroute(name, hook, lib);
    uint8_t* t = (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(t, p, n);
    t[n] = 0xE9; *(int32_t*)(t + n + 1) = (int32_t)(p + n - (t + n + 5));
    DWORD old;
    VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9; *(int32_t*)(p + 1) = (int32_t)((uint8_t*)hook - (p + 5));
    VirtualProtect(p, n, old, &old);
    return (F)t;
}

// Wine's functions can start with anything. Then every module that uses the function gets
// the hook in its import table, and those loaded later through the library's export table.
// The mod has its own copies of some addresses by now: they are in its data.
template <class F> static F Reroute(const char* name, F hook, const char* lib) {
    uint8_t* b = (uint8_t*)LoadLibraryA(lib);
    F was = (F)(void*)GetProcAddress((HMODULE)b, name);
    if (!was) return nullptr;
    auto headers = [](uint8_t* m) { return (IMAGE_NT_HEADERS*)(m + ((IMAGE_DOS_HEADER*)m)->e_lfanew); };
    auto put = [](void* at, DWORD v) { DWORD old; if (VirtualProtect(at, 4, PAGE_READWRITE, &old)) { *(DWORD*)at = v; VirtualProtect(at, 4, old, &old); } };
    auto e = (IMAGE_EXPORT_DIRECTORY*)(b + headers(b)->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    for (DWORD i = 0; i < e->NumberOfNames; i++)
        if (!strcmp((char*)b + ((DWORD*)(b + e->AddressOfNames))[i], name))
            put((DWORD*)(b + e->AddressOfFunctions) + ((WORD*)(b + e->AddressOfNameOrdinals))[i], (DWORD)(uintptr_t)hook - (DWORD)(uintptr_t)b);
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    MODULEENTRY32W m = {sizeof(m)};
    for (BOOL ok = Module32FirstW(s, &m); ok; ok = Module32NextW(s, &m)) {
        HMODULE self;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void*)hook, &self);
        const DWORD at = headers(m.modBaseAddr)->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        if (!at || m.hModule == self) continue;
        for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(m.modBaseAddr + at); d->Name; d++)
            for (auto t = (DWORD*)(m.modBaseAddr + d->FirstThunk); *t; t++)
                if (*t == (DWORD)(uintptr_t)was) put(t, (DWORD)(uintptr_t)hook);
        if (_wcsicmp(m.szModule, L"ddraw.dll")) continue;
        auto sec = IMAGE_FIRST_SECTION(headers(m.modBaseAddr));
        for (int i = headers(m.modBaseAddr)->FileHeader.NumberOfSections; i--; sec++)
            if (sec->Characteristics & IMAGE_SCN_MEM_WRITE)
                for (DWORD o = 0; o + 4 <= sec->Misc.VirtualSize; o += 4) {
                    auto t = (DWORD*)(m.modBaseAddr + sec->VirtualAddress + o);
                    if (*t == (DWORD)(uintptr_t)was) put(t, (DWORD)(uintptr_t)hook);
                }
    }
    CloseHandle(s);
    return was;
}

// a function whose original isn't needed any more, whatever it starts with
static bool Replace(const char* name, void* hook) {
    uint8_t* p = (uint8_t*)GetProcAddress(GetModuleHandleA("user32.dll"), name);
    DWORD old;
    if (!p || !VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    p[0] = 0xE9; *(int32_t*)(p + 1) = (int32_t)((uint8_t*)hook - (p + 5));
    VirtualProtect(p, 5, old, &old);
    return true;
}

// Pictures (Direct3D 11): a copy of every frame just before it is shown. Read through
// Windows, a hidden window's picture could be old, or of two frames, with several
// copies running.
static ID3D11Texture2D* g_last;
static ID3D11Device* g_dev;
static CRITICAL_SECTION g_lock;
static HRESULT (STDMETHODCALLTYPE* oPresent)(IDXGISwapChain*, UINT, UINT);
static HRESULT (STDMETHODCALLTYPE* oPresent1)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);

static void Keep(IDXGISwapChain* sc) {
    ID3D11Device* dev = nullptr;
    ID3D11Texture2D* back = nullptr;
    if (FAILED(sc->GetDevice(__uuidof(ID3D11Device), (void**)&dev))) return;
    if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back))) {
        D3D11_TEXTURE2D_DESC d, had = {};
        back->GetDesc(&d);
        ID3D11DeviceContext* ctx;
        dev->GetImmediateContext(&ctx);
        EnterCriticalSection(&g_lock);
        if (g_last) g_last->GetDesc(&had);
        if (dev != g_dev || had.Width != d.Width || had.Height != d.Height) {
            if (g_last) g_last->Release();
            g_last = nullptr;
            ID3D11Multithread* mt;
            if (SUCCEEDED(ctx->QueryInterface(__uuidof(ID3D11Multithread), (void**)&mt))) { mt->SetMultithreadProtected(TRUE); mt->Release(); }
            d.BindFlags = 0; d.MiscFlags = 0; d.Usage = D3D11_USAGE_DEFAULT;
            dev->CreateTexture2D(&d, nullptr, &g_last);
            g_dev = dev;
        }
        if (g_last) { ctx->CopyResource(g_last, back); g->width = d.Width; g->height = d.Height; }
        LeaveCriticalSection(&g_lock);
        ctx->Release();
        back->Release();
    }
    dev->Release();
}
static HRESULT STDMETHODCALLTYPE hPresent(IDXGISwapChain* s, UINT i, UINT f) { if (!(f & DXGI_PRESENT_TEST)) Keep(s); return oPresent(s, i, f); }
static HRESULT STDMETHODCALLTYPE hPresent1(IDXGISwapChain1* s, UINT i, UINT f, const DXGI_PRESENT_PARAMETERS* p) { if (!(f & DXGI_PRESENT_TEST)) Keep(s); return oPresent1(s, i, f, p); }

static DWORD WINAPI Pictures(LPVOID) {
    wchar_t name[64];
    const DWORD id = GetCurrentProcessId();
    wsprintfW(name, L"Local\\swgbm-agent-%u-ask", id);
    HANDLE ask = CreateEventW(nullptr, FALSE, FALSE, name);
    wsprintfW(name, L"Local\\swgbm-agent-%u-done", id);
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, name);
    wsprintfW(name, L"Local\\swgbm-agent-%u-picture", id);
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 8192 * 4320 * 4, name);
    uint8_t* out = m ? (uint8_t*)MapViewOfFile(m, FILE_MAP_WRITE, 0, 0, 0) : nullptr;
    ID3D11Texture2D* staging = nullptr;
    ID3D11Device* of = nullptr;
    while (out && WaitForSingleObject(ask, INFINITE) == WAIT_OBJECT_0) {
        g->taken = 0;
        EnterCriticalSection(&g_lock);
        const UINT x = g->rect[0], y = g->rect[1], w = g->rect[2], h = g->rect[3];
        if (g_last && x + w <= (UINT)g->width && y + h <= (UINT)g->height) {
            D3D11_TEXTURE2D_DESC d, had = {};
            g_last->GetDesc(&d);
            const bool bgra = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            if (staging) staging->GetDesc(&had);
            if (of != g_dev || had.Width != w || had.Height != h) {
                if (staging) staging->Release();
                staging = nullptr; of = g_dev;
                d.Width = w; d.Height = h; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                g_dev->CreateTexture2D(&d, nullptr, &staging);
            }
            ID3D11DeviceContext* ctx;
            g_dev->GetImmediateContext(&ctx);
            const D3D11_BOX box = {x, y, 0, x + w, y + h, 1};
            D3D11_MAPPED_SUBRESOURCE p;
            if (staging) {
                ctx->CopySubresourceRegion(staging, 0, 0, 0, 0, g_last, 0, &box);
                if (SUCCEEDED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &p))) {
                    for (UINT r = 0; r < h; r++) {
                        const uint32_t* s = (const uint32_t*)((uint8_t*)p.pData + (size_t)r * p.RowPitch);
                        uint32_t* t = (uint32_t*)out + (size_t)r * w;
                        if (bgra) memcpy(t, s, w * 4);
                        else for (UINT i = 0; i < w; i++) t[i] = (s[i] & 0xFF00FF00) | (s[i] >> 16 & 0xFF) | (s[i] & 0xFF) << 16;
                    }
                    ctx->Unmap(staging, 0);
                    g->taken = 1;
                }
            }
            ctx->Release();
        }
        LeaveCriticalSection(&g_lock);
        SetEvent(done);
    }
    return 0;
}

// The swap chain's methods are the same for every swap chain in the process.
static void HookPresent() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    HWND w = CreateWindowExW(0, L"Static", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    DXGI_SWAP_CHAIN_DESC d = {};
    d.BufferDesc.Width = d.BufferDesc.Height = 8;
    d.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2;
    d.OutputWindow = w; d.Windowed = TRUE; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain* sc = nullptr;
    ID3D11Device* dev = nullptr;
    auto make = (decltype(&D3D11CreateDeviceAndSwapChain))GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDeviceAndSwapChain");
    if (make && SUCCEEDED(make(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, &sc, &dev, nullptr, nullptr))) {
        void** v = *(void***)sc;
        DWORD old;
        VirtualProtect(v, 23 * sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
        oPresent = (decltype(oPresent))v[8]; v[8] = (void*)hPresent;
        oPresent1 = (decltype(oPresent1))v[22]; v[22] = (void*)hPresent1;
        VirtualProtect(v, 23 * sizeof(void*), old, &old);
        sc->Release(); dev->Release();
    }
    DestroyWindow(w);
}

static bool Top(HWND h) { return h && !(GetWindowLongW(h, GWL_STYLE) & WS_CHILD); }

static decltype(&SetWindowPos) oSetWindowPos;
static decltype(&ShowWindow) oShowWindow;

static BOOL WINAPI hGetCursorPos(LPPOINT p) { p->x = g->x + kAway; p->y = g->y; return TRUE; }
static BOOL WINAPI hSetCursorPos(int x, int y) { g->x = x - kAway; g->y = y; return TRUE; }
static BOOL WINAPI hClipCursor(const RECT* r) {
    g->clipped = r != nullptr;
    if (r) { g->clip[0] = r->left - kAway; g->clip[1] = r->top; g->clip[2] = r->right - kAway; g->clip[3] = r->bottom; }
    return TRUE;
}
static BOOL WINAPI hGetClipCursor(LPRECT r) {
    if (g->clipped) *r = {g->clip[0] + kAway, g->clip[1], g->clip[2] + kAway, g->clip[3]};
    else *r = {-32000, -32000, 32000, 32000};
    return TRUE;
}
// Nothing may really activate the window: that would take the focus from the test on
// the screen, and from this copy when the next one starts. The game gets the messages
// of an activation instead. Refused, Windows calls the window deactivated: the engine
// lets go of its pointer object then (0x428DDD), and the
// mod opens the pause menu. So those messages don't reach them.
static HWND g_focus;
static bool g_tagged;                // the window stands on the screen (Wine): the real pointer sends messages too
static bool g_ours;                  // a WM_KILLFOCUS from Focus()
template <int N> struct Shield {     // 0: around the engine's window procedure, 1: around the mod's
    static WNDPROC next;
    static HWND of;
    static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_ACTIVATEAPP && !w && l == 0x5157) return CallWindowProcA(next, h, m, w, l);       // the test switches away itself
        if ((m == WM_ACTIVATEAPP && !w) || (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE) || (m == WM_KILLFOCUS && !g_ours)) return 0;
        if (m == WM_NCACTIVATE && !w) return TRUE;
        // the test's own mouse messages carry this bit, the others are left out
        if (N == 1 && g_tagged && m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) {
            if (!(w & 0x8000)) return 0;
            w &= ~(WPARAM)0x8000;
        }
        return CallWindowProcA(next, h, m, w, l);
    }
    static void Set(HWND h) {
        if (of == h) return;
        of = h;
        next = (WNDPROC)SetWindowLongA(h, GWL_WNDPROC, (LONG)Proc);
    }
};
template <int N> WNDPROC Shield<N>::next;
template <int N> HWND Shield<N>::of;
static LRESULT CALLBACK Watch(int code, WPARAM w, LPARAM l) {
    if (code == HCBT_ACTIVATE || code == HCBT_SETFOCUS) return 1;      // refused
    return CallNextHookEx(nullptr, code, w, l);
}
// Set with a thread's first window: there is no message queue to watch before.
static void NoActivation() {
    static thread_local bool done = false;
    if (!done) { done = true; SetWindowsHookExW(WH_CBT, Watch, nullptr, GetCurrentThreadId()); }
}
// Windows offers the front to a new window, and to the next one when a game on the screen
// closes. Refused by one of these, nothing is in front, and the test on the screen gets no
// input any more. So they are never offered it.
static DWORD Aside(DWORD ex, DWORD& style, bool& show) {
    show = false;
    if (style & WS_CHILD) return ex;
    show = style & WS_VISIBLE;
    style &= ~WS_VISIBLE;
    return ex | WS_EX_NOACTIVATE;
}
static decltype(&SetWindowLongW) oSetWindowLongW;      // the mod sets the style anew
static LONG WINAPI hSetWindowLongW(HWND h, int i, LONG v) { return oSetWindowLongW(h, i, i == GWL_EXSTYLE && Top(h) ? v | WS_EX_NOACTIVATE : v); }
static decltype(&CreateWindowExA) oCreateWindowExA;
static decltype(&CreateWindowExW) oCreateWindowExW;
static HWND WINAPI hCreateWindowExA(DWORD ex, LPCSTR c, LPCSTR n, DWORD s, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l) {
    NoActivation();
    bool show;
    ex = Aside(ex, s, show);
    HWND made = oCreateWindowExA(ex, c, n, s, x, y, w, h, p, m, i, l);
    if (made && !(s & WS_CHILD) && h > 300) Shield<0>::Set(made);
    if (made && show) ShowWindow(made, SW_SHOWNOACTIVATE);
    return made;
}
static HWND WINAPI hCreateWindowExW(DWORD ex, LPCWSTR c, LPCWSTR n, DWORD s, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l) {
    NoActivation();
    bool show;
    ex = Aside(ex, s, show);
    HWND made = oCreateWindowExW(ex, c, n, s, x, y, w, h, p, m, i, l);
    if (made && show) ShowWindow(made, SW_SHOWNOACTIVATE);
    return made;
}
static HWND Focus(HWND h) {
    HWND had = g_focus;
    if (h != had) {
        g_focus = h; g->focus = (uint32_t)(uintptr_t)h;
        g_ours = true;
        if (had && IsWindow(had)) SendMessageW(had, WM_KILLFOCUS, (WPARAM)h, 0);
        g_ours = false;
        if (h) SendMessageW(h, WM_SETFOCUS, (WPARAM)had, 0);
    }
    return had;
}
static void Activated(HWND h) {
    static HWND last;
    if (h == last || !Top(h)) return;
    last = h;
    SendMessageW(h, WM_ACTIVATEAPP, TRUE, 0);
    SendMessageW(h, WM_NCACTIVATE, TRUE, 0);
    SendMessageW(h, WM_ACTIVATE, WA_ACTIVE, 0);
    Focus(h);
}
static HWND WINAPI hSetFocus(HWND h) { return Focus(h); }
// the engine paints, and takes its pointer back after a screen change, only while
// GetFocus names its window (0x428AD5); else it crashes at 0x49FB77. No window of the game
// has it while the player is in another program
static HWND WINAPI hGetFocus() {
    if (!g->front) return nullptr;
    if (g_focus && !IsWindow(g_focus)) { g_focus = nullptr; Focus(g_main); }      // the chat line closed
    return g_focus;
}
static HWND WINAPI hSetActiveWindow(HWND h) { Activated(h); return h; }
static HWND WINAPI hGetActiveWindow() { return g_main; }
static HWND WINAPI hGetForegroundWindow() { return g->front && g_main ? g_main : GetDesktopWindow(); }
static BOOL WINAPI hSetForegroundWindow(HWND) { return TRUE; }
static BOOL WINAPI hBringWindowToTop(HWND) { return TRUE; }
static SHORT WINAPI hGetKeyState(int k) { const uint8_t v = g->keys[k & 255]; return (SHORT)((v & 0x80 ? 0x8000 : 0) | (v & 1)); }
static SHORT WINAPI hGetAsyncKeyState(int k) { return g->keys[k & 255] & 0x80 ? (SHORT)0x8000 : 0; }
static BOOL WINAPI hGetKeyboardState(PBYTE k) { for (int i = 0; i < 256; i++) k[i] = g->keys[i]; return TRUE; }
static BOOL WINAPI hSetWindowPos(HWND h, HWND after, int x, int y, int w, int hh, UINT f) {
    if (Top(h)) {
        f |= SWP_NOACTIVATE | SWP_NOZORDER;
        if (!(f & SWP_NOMOVE)) x += kAway;
        if (hh > 300) { Shield<1>::Set(h); HookPresent(); g_main = h; g->window = (uint32_t)(uintptr_t)h; }
    }
    return oSetWindowPos(h, after, x, y, w, hh, f);
}
static BOOL WINAPI hShowWindow(HWND h, int c) {
    const bool show = Top(h) && c != SW_HIDE && c != SW_MINIMIZE;
    const BOOL was = oShowWindow(h, show ? SW_SHOWNOACTIVATE : c);
    if (show) Activated(h);
    return was;
}

// The engine leaves when its lock is taken by another copy: 0x428296 in Clone
// Campaigns and Expanding Fronts, found by its bytes for the base game.
static void Several() {
    uint8_t* b = (uint8_t*)GetModuleHandleW(nullptr);
    static const uint8_t find[] = {0x3D, 0xB7, 0, 0, 0, 0x0F, 0x85};      // cmp eax, ERROR_ALREADY_EXISTS; jne
    for (uint8_t* p = b + 0x1000; p < b + 0x250000; p++)
        if (!memcmp(p, find, sizeof(find))) {
            DWORD old;
            VirtualProtect(p + 5, 2, PAGE_EXECUTE_READWRITE, &old);
            p[5] = 0x90; p[6] = 0xE9;                                    // jmp
            VirtualProtect(p + 5, 2, old, &old);
        }
}

// SWGBM_FIRST_START: the game finds no saved processor speed or detail level and cannot save them,
// as on a PC where it is started for the first time or never may write it.
static decltype(&RegQueryValueExA) oRegQueryValueExA;
static decltype(&RegSetValueExA) oRegSetValueExA;
static bool IsSpeed(LPCSTR n) { return n && (!lstrcmpA(n, "Processor Speed") || !lstrcmpA(n, "Graphics Detail Level")); }
static LSTATUS WINAPI hRegQueryValueExA(HKEY k, LPCSTR n, LPDWORD r, LPDWORD t, LPBYTE d, LPDWORD s) { return IsSpeed(n) ? ERROR_FILE_NOT_FOUND : oRegQueryValueExA(k, n, r, t, d, s); }
static LSTATUS WINAPI hRegSetValueExA(HKEY k, LPCSTR n, DWORD r, DWORD t, const BYTE* d, DWORD s) { return IsSpeed(n) ? ERROR_ACCESS_DENIED : oRegSetValueExA(k, n, r, t, d, s); }
static void FirstStart() {
    HMODULE lib = LoadLibraryW(L"advapi32.dll");
    oRegQueryValueExA = (decltype(oRegQueryValueExA))(void*)GetProcAddress(lib, "RegQueryValueExA");
    oRegSetValueExA = (decltype(oRegSetValueExA))(void*)GetProcAddress(lib, "RegSetValueExA");
    uint8_t* b = (uint8_t*)GetModuleHandleW(nullptr);
    auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    auto d = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->Name; d++) {
        if (lstrcmpiA((char*)b + d->Name, "advapi32.dll")) continue;
        auto names = (IMAGE_THUNK_DATA*)(b + d->OriginalFirstThunk), at = (IMAGE_THUNK_DATA*)(b + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, at++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const char* n = (char*)((IMAGE_IMPORT_BY_NAME*)(b + names->u1.AddressOfData))->Name;
            void* to = !lstrcmpA(n, "RegQueryValueExA") ? (void*)hRegQueryValueExA : !lstrcmpA(n, "RegSetValueExA") ? (void*)hRegSetValueExA : nullptr;
            DWORD old;
            if (to && VirtualProtect(at, 4, PAGE_READWRITE, &old)) { at->u1.Function = (DWORD)(uintptr_t)to; VirtualProtect(at, 4, old, &old); }
        }
    }
}

// The game's network connections stay on this computer: nothing of a test reaches the
// network, and Windows' firewall has nothing to ask about.
static decltype(&bind) oBind;
static int WSAAPI hBind(SOCKET s, const sockaddr* a, int n) {
    if (!a || a->sa_family != AF_INET || n < (int)sizeof(sockaddr_in)) return oBind(s, a, n);
    sockaddr_in here = *(const sockaddr_in*)a;
    here.sin_addr.s_addr = 0x0100007F;                                   // 127.0.0.1
    return oBind(s, (sockaddr*)&here, sizeof(here));
}
// Every packet, the search for games in the local network included. SWGBM_LINE=<ms>,<percent>[,<ms>]:
// a bad line, on which packets take that long, up to half as long again, and some get lost. With a
// third number, everything that is sent so long after a lost one is lost too, as on real lines.
// While stall is set, nothing gets through. All of it arrives afterwards.
static decltype(&sendto) oSendTo;
static int g_delay, g_loss, g_burst;
static CRITICAL_SECTION g_line;
struct Packet { Packet* next; SOCKET s; sockaddr_in to; DWORD due; int size, flags; char data[1]; };
static Packet* g_packets;
static DWORD WINAPI Line(void*) {
    for (;;) {
        Sleep(2);
        if (g && g->stall) continue;
        EnterCriticalSection(&g_line);
        for (Packet** p = &g_packets; *p;) {
            Packet* q = *p;
            if ((int)(GetTickCount() - q->due) < 0) { p = &q->next; continue; }
            oSendTo(q->s, q->data, q->size, q->flags, (sockaddr*)&q->to, sizeof(q->to));
            *p = q->next;
            HeapFree(GetProcessHeap(), 0, q);
        }
        LeaveCriticalSection(&g_line);
    }
}
// SWGBM_PACKETS=<folder>: what is sent goes to a file there, <process>.bin, for netpackets.py
static HANDLE g_record;
static void Record(const char* b, int len, const sockaddr* a, bool lost, uint32_t how = 0) {
    static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1000.0 / q.QuadPart; }();
    struct { double at; uint32_t port, size; char data[112]; } r = {};
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    r.at = q.QuadPart * f; r.size = len;
    if (a && a->sa_family == AF_INET) r.port = __builtin_bswap16(((const sockaddr_in*)a)->sin_port);
    r.port |= how;                                                       // 0x20000: in a stream, 0x40000: with WSASendTo
    if (lost) r.port |= 0x10000;
    memcpy(r.data, b, len < 112 ? len : 112);
    DWORD n; WriteFile(g_record, &r, sizeof(r), &n, nullptr);
}
static void RecordStream(const char* b, int len, uint32_t how = 0x20000) { Record(b, len, nullptr, false, how); }
static decltype(&send) oSend;
static int WSAAPI hSend(SOCKET s, const char* b, int len, int f) {
    if (g_record) RecordStream(b, len);
    if (g) { InterlockedIncrement(&g->streamed); InterlockedExchangeAdd(&g->streamedBytes, len); }
    return oSend(s, b, len, f);
}
static int WSAAPI hSendTo(SOCKET s, const char* b, int len, int f, const sockaddr* a, int n) {
    if (g) { InterlockedIncrement(&g->packets); InterlockedExchangeAdd(&g->bytes, len); }
    if (!a || a->sa_family != AF_INET || n < (int)sizeof(sockaddr_in)) return oSendTo(s, b, len, f, a, n);
    sockaddr_in here = *(const sockaddr_in*)a;
    here.sin_addr.s_addr = 0x0100007F;
    if (g_record && !g_delay) Record(b, len, a, false);
    // the search for games uses sockets that are closed right afterwards: too short for a delay
    if (!g_delay || here.sin_port == __builtin_bswap16(47624)) return oSendTo(s, b, len, f, (sockaddr*)&here, sizeof(here));
    static unsigned random = 12345;
    EnterCriticalSection(&g_line);
    random = random * 1103515245 + 12345;
    static DWORD deaf = GetTickCount();
    bool lost = (int)(GetTickCount() - deaf) < 0;
    if (!lost && (int)((random >> 16) % 100) < g_loss) { deaf = GetTickCount() + g_burst; lost = true; }
    if (!lost) {
        auto p = (Packet*)HeapAlloc(GetProcessHeap(), 0, sizeof(Packet) + len);
        p->s = s; p->to = here; p->due = GetTickCount() + g_delay + (random >> 8) % (g_delay / 2 + 1); p->size = len; p->flags = f;
        memcpy(p->data, b, len);
        Packet** end = &g_packets;
        while (*end) end = &(*end)->next;
        p->next = nullptr; *end = p;
    }
    if (g_record) Record(b, len, a, lost);
    LeaveCriticalSection(&g_line);
    return len;
}

// The same line for connections: DirectPlay's guaranteed messages, which Expanding Fronts uses for its
// turns. What the game connects to is a door of ours, and two threads carry the data on, late. Nothing
// is lost for good there: Windows sends it again after about two round trips, and what follows waits for it.
struct Pump { SOCKET from, to; };
static DWORD WINAPI Carry(void* p) {
    const Pump w = *(Pump*)p; delete (Pump*)p;
    struct Chunk { Chunk* next; DWORD due; int size; char data[1]; } *first = nullptr, **end = &first;
    unsigned random = 54321 + (unsigned)w.from; DWORD last = GetTickCount(), deaf = last; bool open = true;
    char* b = new char[65536];
    while (open || first) {
        fd_set set; FD_ZERO(&set); FD_SET(w.from, &set); timeval t = {0, 2000};
        if (!open) Sleep(2);
        else if (select(0, &set, nullptr, nullptr, &t) > 0) {
            const int n = recv(w.from, b, 65536, 0);
            if (n <= 0) open = false;
            else {
                auto c = (Chunk*)HeapAlloc(GetProcessHeap(), 0, sizeof(Chunk) + n);
                const DWORD now = GetTickCount();
                random = random * 1103515245 + 12345;
                DWORD due = now + g_delay + (random >> 8) % (g_delay / 2 + 1);
                bool lost = (int)(now - deaf) < 0;
                if (!lost && (int)((random >> 16) % 100) < g_loss) { deaf = now + g_burst; lost = true; }
                if (lost) due += 5 * g_delay;
                if ((int)(due - last) < 0) due = last;
                last = c->due = due; c->size = n; c->next = nullptr; memcpy(c->data, b, n);
                *end = c; end = &c->next;
            }
        }
        while (first && (int)(GetTickCount() - first->due) >= 0) {
            Chunk* c = first; first = c->next; if (!first) end = &first;
            for (int at = 0, n; at < c->size && (n = oSend(w.to, c->data + at, c->size - at, 0)) > 0;) at += n;
            HeapFree(GetProcessHeap(), 0, c);
        }
    }
    shutdown(w.to, SD_SEND);
    delete[] b;
    return 0;
}
struct Door { SOCKET door; sockaddr_in to; };
static decltype(&connect) oConnect;
static DWORD WINAPI Through(void* p) {
    const Door d = *(Door*)p; delete (Door*)p;
    SOCKET a = accept(d.door, nullptr, nullptr), b = socket(AF_INET, SOCK_STREAM, 0);
    closesocket(d.door);
    BOOL on = TRUE;
    setsockopt(a, IPPROTO_TCP, TCP_NODELAY, (char*)&on, sizeof(on)); setsockopt(b, IPPROTO_TCP, TCP_NODELAY, (char*)&on, sizeof(on));
    if (a == INVALID_SOCKET || oConnect(b, (sockaddr*)&d.to, sizeof(d.to))) { closesocket(a); closesocket(b); return 0; }
    HANDLE t[] = {CreateThread(nullptr, 0, Carry, new Pump{a, b}, 0, nullptr), CreateThread(nullptr, 0, Carry, new Pump{b, a}, 0, nullptr)};
    WaitForMultipleObjects(2, t, TRUE, INFINITE);
    closesocket(a); closesocket(b);
    return 0;
}
static int WSAAPI hConnect(SOCKET s, const sockaddr* a, int n) {
    int type = 0, size = sizeof(type);
    getsockopt(s, SOL_SOCKET, SO_TYPE, (char*)&type, &size);
    if (!g_delay || type != SOCK_STREAM || !a || a->sa_family != AF_INET || n < (int)sizeof(sockaddr_in)) return oConnect(s, a, n);
    auto d = new Door{socket(AF_INET, SOCK_STREAM, 0), *(const sockaddr_in*)a};
    sockaddr_in here = {}; int length = sizeof(here);
    here.sin_family = AF_INET; here.sin_addr.s_addr = 0x0100007F;
    oBind(d->door, (sockaddr*)&here, sizeof(here)); listen(d->door, 1);
    getsockname(d->door, (sockaddr*)&here, &length);
    CreateThread(nullptr, 0, Through, d, 0, nullptr);
    return oConnect(s, (sockaddr*)&here, sizeof(here));
}

static decltype(&WSASend) oWSASend;
static int WSAAPI hWSASend(SOCKET s, WSABUF* b, DWORD n, DWORD* sent, DWORD f, WSAOVERLAPPED* o, LPWSAOVERLAPPED_COMPLETION_ROUTINE done) {
    int len = 0; char all[112];
    for (DWORD i = 0; i < n; i++) { if (len < 112) memcpy(all + len, b[i].buf, b[i].len < (ULONG)(112 - len) ? b[i].len : 112 - len); len += b[i].len; }
    if (g) { InterlockedIncrement(&g->streamed); InterlockedExchangeAdd(&g->streamedBytes, len); }
    if (g_record) RecordStream(all, len);
    return oWSASend(s, b, n, sent, f, o, done);
}
static decltype(&WSASendTo) oWSASendTo;
static int WSAAPI hWSASendTo(SOCKET s, WSABUF* b, DWORD n, DWORD* sent, DWORD f, const sockaddr* a, int size, WSAOVERLAPPED* o, LPWSAOVERLAPPED_COMPLETION_ROUTINE done) {
    int len = 0; char all[112];
    for (DWORD i = 0; i < n; i++) { if (len < 112) memcpy(all + len, b[i].buf, b[i].len < (ULONG)(112 - len) ? b[i].len : 112 - len); len += b[i].len; }
    if (g) { InterlockedIncrement(&g->packets); InterlockedExchangeAdd(&g->bytes, len); }
    if (g_record) RecordStream(all, len, 0x40000);
    return oWSASendTo(s, b, n, sent, f, a, size, o, done);
}

// SWGBM_ENDS=<folder>: how a game ends goes to a file there, <process>.txt: each call that can end it, with the
// addresses on the stack that point into a program or DLL. A game that ends without a crash leaves no other trace.
static wchar_t g_ends[MAX_PATH];
static void Ends(const char* what, int value) {
    wchar_t file[MAX_PATH + 20];
    wsprintfW(file, L"%s\\%u.txt", g_ends, GetCurrentProcessId());
    HANDLE f = CreateFileW(file, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char b[300]; DWORD n;
    auto line = [&] { WriteFile(f, b, lstrlenA(b), &n, nullptr); };
    wsprintfA(b, "[%8u] %s(%d) in thread %u\r\n", GetTickCount(), what, value, GetCurrentThreadId()); line();
    auto at = (uintptr_t*)__builtin_frame_address(0);
    MEMORY_BASIC_INFORMATION m;
    VirtualQuery(at, &m, sizeof(m));
    int left = 60;
    for (auto end = (uintptr_t*)((char*)m.BaseAddress + m.RegionSize); at < end && left; at++) {
        if (*at < 0x10000 || !VirtualQuery((void*)*at, &m, sizeof(m)) || m.Type != MEM_IMAGE || !(m.Protect & 0xF0)) continue;
        auto c = (const uint8_t*)*at;                                    // after a call?
        if ((uintptr_t)c - (uintptr_t)m.BaseAddress < 7 || !(c[-5] == 0xE8 || c[-2] == 0xFF || c[-3] == 0xFF || c[-6] == 0xFF || c[-7] == 0xFF)) continue;
        char name[MAX_PATH] = "?";
        GetModuleFileNameA((HMODULE)m.AllocationBase, name, MAX_PATH);
        const char* s = name; for (const char* c = name; *c; c++) if (*c == '\\') s = c + 1;
        wsprintfA(b, "    %s+%x\r\n", s, *at - (uintptr_t)m.AllocationBase); line(); left--;
    }
    CloseHandle(f);
}
static void(WINAPI* oExitProcess)(UINT); static void WINAPI hExitProcess(UINT code) { Ends("ExitProcess", code); oExitProcess(code); }
static decltype(&TerminateProcess) oTerminateProcess;
static BOOL WINAPI hTerminateProcess(HANDLE p, UINT code) { if (GetProcessId(p) == GetCurrentProcessId()) Ends("TerminateProcess", code); return oTerminateProcess(p, code); }
static decltype(&PostQuitMessage) oPostQuitMessage; static void WINAPI hPostQuitMessage(int code) { Ends("PostQuitMessage", code); oPostQuitMessage(code); }
static decltype(&DestroyWindow) oDestroyWindow; static BOOL WINAPI hDestroyWindow(HWND w) { if (w == g_main) Ends("DestroyWindow", 0); return oDestroyWindow(w); }

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    Several();
    wchar_t line[32];
    if (GetEnvironmentVariableW(L"SWGBM_LINE", line, 32)) {
        g_delay = _wtoi(line);
        if (const wchar_t* c = wcschr(line, L',')) { g_loss = _wtoi(c + 1); if ((c = wcschr(c + 1, L','))) g_burst = _wtoi(c + 1); }
        InitializeCriticalSection(&g_line);
        CreateThread(nullptr, 0, Line, nullptr, 0, nullptr);
    }
    wchar_t folder[MAX_PATH], file[MAX_PATH + 20];
    if (GetEnvironmentVariableW(L"SWGBM_PACKETS", folder, MAX_PATH)) {
        wsprintfW(file, L"%s\\%u.bin", folder, GetCurrentProcessId());
        g_record = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (g_record == INVALID_HANDLE_VALUE) g_record = nullptr;
    }
    if (g_delay && !(oConnect = Detour("connect", &hConnect, "ws2_32.dll"))) return FALSE;
    // DirectPlay's guaranteed messages; not every system has them in the same place
    oWSASend = Detour("WSASend", &hWSASend, "ws2_32.dll"); oWSASendTo = Detour("WSASendTo", &hWSASendTo, "ws2_32.dll");
    if (!(oBind = Detour("bind", &hBind, "ws2_32.dll")) || !(oSendTo = Detour("sendto", &hSendTo, "ws2_32.dll")) || !(oSend = Detour("send", &hSend, "ws2_32.dll"))) return FALSE;
    if (GetEnvironmentVariableW(L"SWGBM_FIRST_START", nullptr, 0)) FirstStart();
    if (GetEnvironmentVariableW(L"SWGBM_ENDS", g_ends, MAX_PATH)) {
        oExitProcess = Detour("ExitProcess", &hExitProcess, "kernel32.dll"); oTerminateProcess = Detour("TerminateProcess", &hTerminateProcess, "kernel32.dll");
        oPostQuitMessage = Detour("PostQuitMessage", &hPostQuitMessage); oDestroyWindow = Detour("DestroyWindow", &hDestroyWindow);
    }
    if (GetEnvironmentVariableW(L"SWGBM_AGENT", nullptr, 0)) return TRUE;
    wchar_t name[64];
    wsprintfW(name, L"Local\\swgbm-agent-%u", GetCurrentProcessId());
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, name);
    g = m ? (Shared*)MapViewOfFile(m, FILE_MAP_WRITE, 0, 0, 0) : nullptr;
    if (!g) return FALSE;
    g->front = 1;
    InitializeCriticalSection(&g_lock);
    CreateThread(nullptr, 0, Pictures, nullptr, 0, nullptr);
    wchar_t away[16];
    if (GetEnvironmentVariableW(L"SWGBM_AWAY", away, 16)) kAway = _wtoi(away);
    g_tagged = kAway == 0;
#define HOOK(f) (o##f = Detour(#f, &h##f)) == nullptr
#define REPLACE(f) !Replace(#f, (void*)&h##f)
    if (HOOK(SetWindowPos) || HOOK(ShowWindow) || HOOK(SetWindowLongW) || HOOK(CreateWindowExA) || HOOK(CreateWindowExW)) return FALSE;
    if (REPLACE(GetCursorPos) || REPLACE(SetCursorPos) || REPLACE(ClipCursor) || REPLACE(GetClipCursor) ||
        REPLACE(GetForegroundWindow) || REPLACE(SetForegroundWindow) || REPLACE(BringWindowToTop) ||
        REPLACE(GetFocus) || REPLACE(SetFocus) || REPLACE(GetActiveWindow) || REPLACE(SetActiveWindow) ||
        REPLACE(GetKeyState) || REPLACE(GetAsyncKeyState) || REPLACE(GetKeyboardState)) return FALSE;
    return TRUE;
}
