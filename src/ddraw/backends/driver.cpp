// AMD's 32-bit Direct3D 12 and Vulkan drivers time every frame in a thread of
// their own. It asks for the next frame over and over with Sleep(0) in between,
// which keeps a core fully busy in a game that draws little (seen for 12 seconds
// after the start with Direct3D 12, for more than 25 with Vulkan;
// driver 32.0.32031). Here such a thread really sleeps, 1 ms at a time, once it
// has asked in vain for a while. Only the driver's own threads: the presenter's
// waits inside the driver are short and stay as they are.
#include "../renderer.h"
#include "../hook.h"

namespace swgbm {
namespace {

DWORD g_presenter = 0;

void WINAPI H_Sleep(DWORD ms) {
    if (!ms && GetCurrentThreadId() != g_presenter) {
        thread_local int asked = 0;
        thread_local ULONGLONG last = 0;
        const ULONGLONG now = GetTickCount64();
        if (now - last > 50) asked = 0;           // another wait, not the same one going on
        last = now;
        if (asked < 500) asked++;
        else ms = 1;
    }
    Sleep(ms);
}

} // namespace

void CalmDriver(const wchar_t* driver) {
    g_presenter = GetCurrentThreadId();
    HMODULE m = GetModuleHandleW(driver);
    if (m && HookIAT(m, "kernel32.dll", "Sleep", (void*)H_Sleep)) LOG("%ls: its waiting thread sleeps", driver);
}

} // namespace swgbm
