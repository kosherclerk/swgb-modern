#pragma once
#include "../common/common.h"
#include <initializer_list>
#include <span>
#include <vector>

namespace swgbm {
// Wine's version, or nullptr on Windows.
const char* WineVersion();
bool OnWayland();                 // Wine, and its windows are Wayland's own (not X11)

// Replace an import of `module` (the main exe if null) from DLL `dll` named
// `func` (or MAKEINTRESOURCEA(ordinal), if it is imported by ordinal).
// Returns the original function pointer, or null if not imported.
void* HookIAT(HMODULE module, const char* dll, const char* func, void* replacement);
// Write bytes into code/data of the main module (handles page protection).
bool PatchBytes(void* addr, const void* data, size_t len);
bool PatchCheck(uintptr_t addr, const void* expect, size_t len);
// Where the 5-byte call or jump at addr goes.
inline uintptr_t CallTarget(uintptr_t addr) { return addr + 5 + At<int32_t>((const void*)addr, 1); }
// Write a 5-byte relative JMP/CALL at addr to target (pads with NOPs up to len).
bool PatchJump(uintptr_t addr, void* target, size_t len, bool call = false);
// A few instructions of our own, for places in the engine that need more than a changed
// byte. Put together first; a jump or call is worked out when the code gets its place.
class Cave {
public:
    void u8(uint8_t v) { code_.push_back(v); }
    void u32(uint32_t v) { for (int i = 0; i < 4; i++) u8((uint8_t)(v >> (i * 8))); }
    void raw(std::initializer_list<uint8_t> bytes) { code_.insert(code_.end(), bytes); }
    void copy(uintptr_t from, size_t len) { code_.insert(code_.end(), (const uint8_t*)from, (const uint8_t*)from + len); }
    void to(uintptr_t target) { targets_.push_back({code_.size(), target}); u32(0); }   // the end of a jump or call: how far it goes
    void jmp(uintptr_t target) { u8(0xE9); to(target); }
    void call(uintptr_t target) { u8(0xE8); to(target); }
    uint8_t* Place();                                        // null: no memory
    bool From(uintptr_t at, size_t len, bool call = false);  // placed, and `len` bytes at `at` go there
private:
    std::vector<uint8_t> code_;
    std::vector<std::pair<size_t, uintptr_t>> targets_;
};
// Detour a function whose first `len` bytes equal `prologue` (whole
// instructions, >= 5) to `hook`. Returns a callable trampoline to the
// original (prologue + jump back), or null if the bytes do not match.
void* HookFunction(uintptr_t addr, const uint8_t* prologue, size_t len, void* hook);
// The first place in the program's code that looks like this; -1 matches any byte.
uint8_t* FindCode(std::span<const int16_t> code);
// Counts what was changed in the engine: its name, and whether that worked. Returns ok.
// PatchSummary writes it to the log in one line, so that nobody has to look for what is missing.
bool Patched(const char* name, bool ok);
void PatchSummary();
}
