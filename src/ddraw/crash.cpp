// Local crash dumps: on an unhandled exception write a minidump to
// the folder "crash dumps" beside the log and a line to the log. Nothing is uploaded anywhere.
// Expanding Fronts has a crash reporter of its own for the game's main thread: there, only the line is added.
#include "crash.h"
#include "hook.h"
#include <dbghelp.h>
#include <time.h>
#include <new>
#include <algorithm>
#include <vector>

namespace swgbm {
namespace {

LPTOP_LEVEL_EXCEPTION_FILTER g_prev = nullptr;
volatile LONG g_inCrash = 0;

typedef BOOL(WINAPI* MiniDumpWriteDumpFn)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
                                          PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

// Keeps the newest dumps; each can be some 10 MB.
void DeleteOldDumps(const std::wstring& dir, size_t keep) {
    std::vector<std::wstring> names;   // the name holds the time
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\swgb-*.dmp").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do names.push_back(fd.cFileName); while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(names.begin(), names.end());
    for (size_t i = 0; i + keep < names.size(); i++) DeleteFileW((dir + L"\\" + names[i]).c_str());
}

std::wstring g_dumpDir;

// Without this a failed allocation ends the game silently: no log line, no dump.
void OutOfMemory() {
    LOG("out of memory");
    RaiseException(STATUS_NO_MEMORY, EXCEPTION_NONCONTINUABLE, 0, nullptr);
}

LONG WINAPI Filter(EXCEPTION_POINTERS* ep) {
    if (InterlockedExchange(&g_inCrash, 1) == 0) {
        std::wstring dir = g_dumpDir;
        CreateDirectoryW(dir.c_str(), nullptr);
        wchar_t name[64];
        time_t t = time(nullptr);
        struct tm tmv;
        localtime_s(&tmv, &t);
        wcsftime(name, 64, L"\\swgb-%Y%m%d-%H%M%S.dmp", &tmv);
        std::wstring path = dir + name;
        HMODULE dbg = LoadLibraryW(L"dbghelp.dll");
        auto write = dbg ? (MiniDumpWriteDumpFn)GetProcAddress(dbg, "MiniDumpWriteDump") : nullptr;
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        BOOL ok = FALSE;
        if (write && f != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION mei = {GetCurrentThreadId(), ep, FALSE};
            ok = write(GetCurrentProcess(), GetCurrentProcessId(), f,
                       (MINIDUMP_TYPE)(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithDataSegs), &mei, nullptr, nullptr);
        }
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        LOG("CRASH: SWGB Modern %s, exception %08lx at %p - minidump %s", Version(), ep->ExceptionRecord->ExceptionCode,
            ep->ExceptionRecord->ExceptionAddress, ok ? "written to the folder crash dumps" : "could not be written");
    }
    return g_prev ? g_prev(ep) : EXCEPTION_CONTINUE_SEARCH;
}

void ModuleOf(uintptr_t a, char* out, size_t n);

// Expanding Fronts runs the whole game inside a __try of efpatch.dll. A crash in the game's
// thread goes to SendReport of its crashrpt.dll (the filter at 0x10031890 of efpatch.dll calls
// it) and never comes to Filter above; one in any other thread does. This writes the line for
// the first kind. crashrpt.dll is loaded after the start, so SendReport is hooked at that moment.
int (*oSendReport)(EXCEPTION_POINTERS*) = nullptr;
int H_SendReport(EXCEPTION_POINTERS* ep) {
    if (!InterlockedExchange(&g_inCrash, 1)) {
        char where[160];
        ModuleOf((uintptr_t)ep->ExceptionRecord->ExceptionAddress, where, sizeof(where));
        LOG("CRASH: SWGB Modern %s, exception %08lx at %p (%s) - Expanding Fronts writes the report, to a folder in %%TEMP%%", Version(),
            ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress, where);
    }
    return oSendReport(ep);
}
struct UnicodeName { USHORT bytes, room; const wchar_t* text; };
struct DllLoaded { ULONG flags; const UnicodeName *path, *name; void* base; ULONG size; };
void CALLBACK OnDll(ULONG reason, const DllLoaded* d, void*) {
    if (reason != 1 || oSendReport || d->name->bytes != 24 || _wcsnicmp(d->name->text, L"crashrpt.dll", 12)) return;
    static const uint8_t start[] = {0x55, 0x8B, 0xEC, 0x83, 0x3D};          // push ebp; mov ebp, esp; cmp dword ptr [...], 0
    const auto at = (const uint8_t*)GetProcAddress((HMODULE)d->base, "SendReport");
    if (at && !memcmp(at, start, sizeof(start))) oSendReport = (decltype(oSendReport))HookFunction((uintptr_t)at, at, 10, (void*)H_SendReport);
    LOG("crash reporter of Expanding Fronts: %s", oSendReport ? "ok" : "unknown version, its crashes will not be in this log");
}
void BesideEf() {
    typedef LONG(NTAPI* Register)(ULONG, void(CALLBACK*)(ULONG, const DllLoaded*, void*), void*, void**);
    static void* cookie;
    if (auto reg = (Register)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification")) reg(0, OnDll, nullptr, &cookie);
}

// [Debug] FirstChanceLog: log the first access violations as they happen (with
// module, offset and return addresses found on the stack) and write a dump of
// the first one. For crashes that never reach the unhandled-exception filter.
volatile LONG g_fcCount = 0;
void ModuleOf(uintptr_t a, char* out, size_t n) {
    HMODULE m = nullptr;
    out[0] = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) {
        char path[MAX_PATH];
        GetModuleFileNameA(m, path, MAX_PATH);
        const char* b = strrchr(path, 92);  // backslash
        snprintf(out, n, "%s+%x", b ? b + 1 : path, (unsigned)(a - (uintptr_t)m));
    }
}
LONG CALLBACK FirstChance(EXCEPTION_POINTERS* ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != 0xC0000374) return EXCEPTION_CONTINUE_SEARCH;
    LONG n = InterlockedIncrement(&g_fcCount);
    if (n > 8) return EXCEPTION_CONTINUE_SEARCH;
    char where[160], start[160] = "";
    ModuleOf((uintptr_t)ep->ExceptionRecord->ExceptionAddress, where, sizeof(where));
    typedef LONG(WINAPI* NQIT)(HANDLE, int, PVOID, ULONG, PULONG);
    auto q = (NQIT)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread");
    uintptr_t st = 0;
    if (q) q(GetCurrentThread(), 9, &st, sizeof(st), nullptr);
    if (st) ModuleOf(st, start, sizeof(start));
    LOG("first-chance %08lx at %p (%s) addr %p thread %lu started at %s", code, ep->ExceptionRecord->ExceptionAddress, where,
        ep->ExceptionRecord->NumberParameters > 1 ? (void*)ep->ExceptionRecord->ExceptionInformation[1] : nullptr, GetCurrentThreadId(), start);
    uintptr_t* sp = (uintptr_t*)ep->ContextRecord->Esp;
    int found = 0;
    for (int i = 0; i < 2048 && found < 16; i++) {
        uintptr_t v;
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(sp + i, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) break;
        v = sp[i];
        char m[160];
        ModuleOf(v, m, sizeof(m));
        if (m[0] && !strstr(m, "ntdll") && !strstr(m, "KERNEL")) { LOG("  stack[%d] %08x %s", i, (unsigned)v, m); found++; }
    }
    if (n == 1) Filter(ep);   // minidump of the first one
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void Crash::Install() {
    if (CfgBool("Debug", "FirstChanceLog", false)) AddVectoredExceptionHandler(1, FirstChance);
    if (DetectExe() == GameExe::ExpandingFronts) BesideEf();
    if (!CfgBool("Debug", "CrashDumps", true)) return;
    g_dumpDir = LogDir() + L"\\crash dumps";       // now: in a crash as little as possible
    DeleteOldDumps(g_dumpDir, 10);
    std::set_new_handler(OutOfMemory);
    g_prev = SetUnhandledExceptionFilter(Filter);
}

} // namespace swgbm
