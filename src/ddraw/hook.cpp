#include "hook.h"
#include <algorithm>
#include <string.h>

namespace swgbm {

const char* WineVersion() {
    auto version = (const char*(CDECL*)())GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version");
    return version ? version() : nullptr;
}

bool OnWayland() {
    // SWGBM_WAYLAND is for the tests: to try on Windows what is done there
    static const bool yes = GetEnvironmentVariableA("SWGBM_WAYLAND", nullptr, 0) || (WineVersion() && GetModuleHandleW(L"winewayland.drv"));
    return yes;
}

void* HookIAT(HMODULE module, const char* dll, const char* func, void* replacement) {
    auto base = (uint8_t*)(module ? module : GetModuleHandleW(nullptr));
    auto dos = (IMAGE_DOS_HEADER*)base;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    void* orig = nullptr;
    for (auto imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp((char*)(base + imp->Name), dll) != 0) continue;
        if (!imp->OriginalFirstThunk) continue;
        auto names = (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk);
        auto addrs = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            const bool byOrdinal = IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal);
            if (byOrdinal != IS_INTRESOURCE(func)) continue;
            if (byOrdinal ? IMAGE_ORDINAL(names->u1.Ordinal) != (uintptr_t)func
                          : strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, func) != 0) continue;
            DWORD old;
            if (!VirtualProtect(&addrs->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return orig;
            orig = (void*)addrs->u1.Function;
            addrs->u1.Function = (uintptr_t)replacement;
            VirtualProtect(&addrs->u1.Function, sizeof(void*), old, &old);
        }
    }
    return orig;
}

bool PatchBytes(void* addr, const void* data, size_t len) {
    DWORD old;
    if (!VirtualProtect(addr, len, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(addr, data, len);
    VirtualProtect(addr, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), addr, len);
    return true;
}

bool PatchCheck(uintptr_t addr, const void* expect, size_t len) {
    return memcmp((void*)addr, expect, len) == 0;
}

bool PatchJump(uintptr_t addr, void* target, size_t len, bool call) {
    uint8_t buf[32];
    if (len < 5 || len > sizeof(buf)) return false;
    memset(buf, 0x90, sizeof(buf));
    buf[0] = call ? 0xE8 : 0xE9;
    int32_t rel = (int32_t)((uintptr_t)target - (addr + 5));
    memcpy(buf + 1, &rel, 4);
    return PatchBytes((void*)addr, buf, len);
}

// Small executable allocations, packed into shared pages.
static uint8_t* ExecAlloc(size_t len) {
    static uint8_t* page = nullptr;
    static size_t used = 0;
    static const size_t kPage = 64 * 1024;
    len = (len + 15) & ~(size_t)15;
    if (len > kPage) return (uint8_t*)VirtualAlloc(nullptr, len, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!page || used + len > kPage) {
        page = (uint8_t*)VirtualAlloc(nullptr, kPage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        used = 0;
        if (!page) return nullptr;
    }
    uint8_t* p = page + used;
    used += len;
    return p;
}

uint8_t* Cave::Place() {
    uint8_t* at = ExecAlloc(code_.size());
    if (!at) return nullptr;
    memcpy(at, code_.data(), code_.size());
    for (const auto& [place, target] : targets_) {
        const int32_t rel = (int32_t)(target - ((uintptr_t)at + place + 4));
        memcpy(at + place, &rel, 4);
    }
    FlushInstructionCache(GetCurrentProcess(), at, code_.size());
    return at;
}

bool Cave::From(uintptr_t at, size_t len, bool call) {
    uint8_t* code = Place();
    return code && PatchJump(at, code, len, call);
}

void* HookFunction(uintptr_t addr, const uint8_t* prologue, size_t len, void* hook) {
    if (len < 5 || !PatchCheck(addr, prologue, len)) return nullptr;
    Cave original;
    original.copy(addr, len);
    original.jmp(addr + len);
    uint8_t* tramp = original.Place();
    return tramp && PatchJump(addr, hook, len) ? tramp : nullptr;
}

uint8_t* FindCode(std::span<const int16_t> code) {
    auto base = (uint8_t*)GetModuleHandleW(nullptr);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION((IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew));
    const std::span<uint8_t> text(base + s->VirtualAddress, s->Misc.VirtualSize);
    const auto at = std::ranges::search(text, code, [](uint8_t is, int16_t wanted) { return wanted < 0 || is == wanted; });
    return at.empty() ? nullptr : at.data();
}

static int g_inPlace = 0;
static std::string g_leftOut;
bool Patched(const char* name, bool ok) {
    if (ok) g_inPlace++; else g_leftOut += (g_leftOut.empty() ? "" : ", ") + std::string(name);
    return ok;
}
void PatchSummary() {
    if (g_leftOut.empty()) LOG("engine: %d changes in place, none left out", g_inPlace);
    else LOG("engine: %d changes in place, LEFT OUT because this program is different: %s", g_inPlace, g_leftOut.c_str());
}

} // namespace swgbm
