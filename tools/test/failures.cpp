// What the mod does when something fails, without the game.
//   failures.exe early           the game crashes before its first call to DirectDraw
//   failures.exe refuse <n>      Direct3D 11 refuses to make its n-th kind of object
// failures.sh starts it and reads the log.
#include <windows.h>
#include <ddraw.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int refused = 0;
static HRESULT WINAPI Refuse3(void*, const void*, void**) { refused++; return E_OUTOFMEMORY; }                    // states
static HRESULT WINAPI Refuse4(void*, const void*, const void*, void**) { refused++; return E_OUTOFMEMORY; }       // buffers, views
// places in the table of functions that all devices of a process share
static const struct { int slot; void* with; const char* what; } kinds[] = {
    {3, (void*)Refuse4, "buffer"}, {7, (void*)Refuse4, "view of a texture"}, {9, (void*)Refuse4, "render target"},
    {20, (void*)Refuse3, "blend state"}, {23, (void*)Refuse3, "sampler"}};

int main(int argc, char** argv) {
    SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
    HMODULE dll = LoadLibraryA("ddraw.dll");
    auto create = (HRESULT(WINAPI*)(GUID*, LPDIRECTDRAW*, IUnknown*))GetProcAddress(dll, "DirectDrawCreate");
    if (!create) return 2;
    if (argc < 3) { *(volatile int*)8 = 1; return 3; }
    const auto& kind = kinds[atoi(argv[2]) % 5];
    ID3D11Device* dev = nullptr;
    auto make = (PFN_D3D11_CREATE_DEVICE)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
    if (!make || FAILED(make(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, nullptr))) { printf("skipped: no Direct3D 11\n"); return 4; }
    void** table = *(void***)dev;
    DWORD old;
    VirtualProtect(&table[kind.slot], sizeof(void*), PAGE_READWRITE, &old);
    table[kind.slot] = kind.with;
    WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "failures"; wc.hInstance = GetModuleHandleA(nullptr);
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowExA(0, "failures", "failures", WS_POPUP, 0, 0, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
    LPDIRECTDRAW dd; create(nullptr, &dd, nullptr);
    dd->SetCooperativeLevel(hwnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    dd->SetDisplayMode(640, 480, 8);
    DDSURFACEDESC d = {}; d.dwSize = sizeof(d); d.dwFlags = DDSD_CAPS; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    LPDIRECTDRAWSURFACE prim; dd->CreateSurface(&d, &prim, nullptr);
    for (int i = 0; i < 40; i++) {
        DDBLTFX fx = {}; fx.dwSize = sizeof(fx); fx.dwFillColor = i;
        prim->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        MSG m; while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(30);
    }
    printf("%s was refused %d times\n", kind.what, refused);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), refused ? 0 : 5);
}
