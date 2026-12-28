// The game keeps a list of the DirectPlay connection types and which of them
// work. It builds it anew at start and whenever a battle or its settings are
// left (single player too), opening every type only to close it again. Opening
// TCP/IP makes DirectPlay wait for the network: 2.5 s, during which the game
// hangs. While the list is built, TCP/IP counts as working (it is part of
// Windows) and the others are tried once. Real connections are not touched.
#include "netfix.h"
#include "hook.h"
#include <objbase.h>

namespace swgbm { namespace NetFix {

typedef BOOL(CALLBACK* EnumCb)(GUID*, void* name, DWORD, DWORD, void* ctx);
typedef HRESULT(WINAPI* EnumFn)(EnumCb, void* ctx);
typedef HRESULT(WINAPI* CreateFn)(GUID*, IUnknown** out, IUnknown*);
static EnumFn g_enum;
static CreateFn g_create;
static DWORD g_listing;   // thread that is building the list

// stands in for a connection that is only going to be released
struct Nothing : IUnknown {
    STDMETHOD(QueryInterface)(REFIID, void** p) override { if (p) *p = nullptr; return E_NOINTERFACE; }
    STDMETHOD_(ULONG, AddRef)() override { return 1; }
    STDMETHOD_(ULONG, Release)() override { return 0; }
};
static Nothing g_nothing;

static HRESULT WINAPI Create(GUID* type, IUnknown** out, IUnknown* outer) {
    if (g_listing != GetCurrentThreadId() || !type || !out) {
        const DWORD t = GetTickCount();
        const HRESULT hr = g_create(type, out, outer);
        LOG("network: a connection opened in %lu ms: %08lx", GetTickCount() - t, hr);
        return hr;
    }
    static const GUID tcp = {0x36E95EE0, 0x8577, 0x11CF, {0x96, 0x0C, 0x00, 0x80, 0xC7, 0x53, 0x4E, 0x82}};
    static struct { GUID type; HRESULT result; } known[16] = {{tcp, S_OK}};
    static int count = 1;
    for (int i = 0; i < count; i++)
        if (IsEqualGUID(known[i].type, *type)) {
            *out = SUCCEEDED(known[i].result) ? &g_nothing : nullptr;
            return known[i].result;
        }
    const HRESULT hr = g_create(type, out, outer);
    LOG("network: connection type %08lx: %08lx", type->Data1, hr);
    if (count < 16) known[count++] = {*type, hr};
    return hr;
}

static HRESULT WINAPI Enumerate(EnumCb cb, void* ctx) {
    const DWORD t = GetTickCount(), before = g_listing;
    g_listing = GetCurrentThreadId();
    const HRESULT hr = g_enum(cb, ctx);
    g_listing = before;
    LOG("network: connection types listed in %lu ms", GetTickCount() - t);
    return hr;
}

void Install() {
    if (!CfgBool("Fixes", "FastNetworkCheck", true)) return;
    g_create = (CreateFn)HookIAT(nullptr, "DPLAYX.dll", MAKEINTRESOURCEA(1), (void*)&Create);
    if (g_create) g_enum = (EnumFn)HookIAT(nullptr, "DPLAYX.dll", MAKEINTRESOURCEA(2), (void*)&Enumerate);
    LOG("network: connection list %s", Patched("connection list", g_enum) ? "hooked" : "not found");
}

} }
