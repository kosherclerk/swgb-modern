// Large battles. With hundreds of units per player, the engine needs most of a processor
// core, and it can't use a second one. A few of its calculations take far longer than they
// have to. They are replaced by ones with exactly the same result, so network games stay
// in sync with players without this mod. (Measured: see docs/HowItWorks.md)
#include "largebattle.h"
#include "hook.h"
namespace swgbm { namespace LargeBattle {
namespace {
uint8_t* g_ground = nullptr;                           // the engine's function
uint32_t(__stdcall* g_oldGround)(const float*) = nullptr;

// 0x4B0CA0: asked for every place a unit could go to. The engine compares one number after
// the other, and waits for the processor's answer each time. It has 32 kinds of ground.
// Expanding Fronts has many more: it changes the address of the list, and jumps to code of
// its own that knows how many there are. That happens after this DLL is loaded, so both are
// looked up here.
uint32_t __stdcall GroundHook(const float* speed) {
    const uint8_t* tail = g_ground + 0x23;
    const auto kind = At<const uint8_t*>(g_ground, 0x1C);
    static const uint8_t own[] = {0x83, 0xC2, 0x04, 0x83, 0xF9};                            // add edx,4; cmp ecx,(number)
    static const uint8_t ef[] = {0x83, 0xC2, 0x04, 0x3B, 0x0D};                             // add edx,4; cmp ecx,[number]
    static const int* number = nullptr;
    static const uint8_t* known = nullptr;
    if (!memcmp(tail, own, sizeof(own))) return Ground(speed, kind, tail[5]);
    if (tail[0] != 0xE9) return g_oldGround(speed);
    const uint8_t* to = tail + 5 + At<int32_t>(tail, 1);
    if (to != known) {
        known = to;
        number = !memcmp(to, ef, sizeof(ef)) && to[9] == 0xB8 && At<uint32_t>(to, 10) == (uint32_t)(uintptr_t)(tail + 6) && to[14] == 0xFF && to[15] == 0xE0
                     ? At<const int*>(to, 5) : nullptr;                                      // mov eax,(back); jmp eax
        LOG("large battles: %d kinds of ground", number ? *number : -1);
    }
    return number && *number > 0 ? Ground(speed, kind, *number) : g_oldGround(speed);
}

bool ApplyGround() {
    static const int16_t code[] = {0x8B, 0x54, 0x24, 0x04, 0x56, 0x33, 0xF6, 0x33, 0xC9, 0xD9, 0x02, 0xD8, 0x1D, -1, -1, -1, -1, 0xDF, 0xE0, 0xF6, 0xC4, 0x41,
                                   0x75, 0x0A, 0x33, 0xC0, 0x8A, 0x81, -1, -1, -1, -1, 0x0B, 0xF0, 0x41};
    uint8_t* at = FindCode(code);
    if (!at || *At<const float*>(at, 13) != 0) return false;
    g_ground = at;
    static const uint8_t start[] = {0x8B, 0x54, 0x24, 0x04, 0x56};
    // called through the original's first bytes if Expanding Fronts changes something unknown
    Cave old;
    old.copy((uintptr_t)at, sizeof(start));
    old.jmp((uintptr_t)at + sizeof(start));
    g_oldGround = (uint32_t(__stdcall*)(const float*))old.Place();
    return g_oldGround && PatchJump((uintptr_t)at, (void*)&GroundHook, sizeof(start));
}

uint8_t* g_line = nullptr;                             // the engine's function
int(__thiscall* g_oldLine)(const void*, const void*) = nullptr;

// 0x55DA10: see Higher. Expanding Fronts could change both functions after this DLL is loaded.
// They are compared when they are needed for the first time.
int __fastcall LineHook(const void* unit, void*, const void* target) {
    const auto check = Field<const uint8_t*>(Field<const void*>(unit, 0), 0x3E8);
    static const uint8_t* known = nullptr;
    static bool same = false;
    if (check != known) {
        known = check;
        same = SameLine(g_line) && SameCheck(check);
        LOG("large battles: cliffs between units: %s", same ? "ok" : "left to the game");
    }
    const int higher = same ? Higher(unit, target, (CliffCheck)check) : -1;
    return higher >= 0 ? higher : g_oldLine(unit, target);
}

bool ApplyLine() {
    static const int16_t code[] = {0x83, 0xEC, 0x44, 0x56, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x4C, 0xD9, 0x46, 0x50, 0xD8, 0x59, 0x50, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x75, 0x0C, 0xB8, 0x01, 0x00, 0x00, 0x00, 0x5E, 0x83, 0xC4, 0x44};
    uint8_t* at = FindCode(code);
    if (!at) return false;
    g_line = at;
    Cave old;
    old.copy((uintptr_t)at, 6);
    old.jmp((uintptr_t)at + 6);
    g_oldLine = (int(__thiscall*)(const void*, const void*))old.Place();
    return g_oldLine && PatchJump((uintptr_t)at, (void*)&LineHook, 6);
}

bool ApplyDistances() {
    uint8_t* at = FindCode(kDistances);
    if (!at) return false;
    uint8_t code[208];
    MakeDistances(code, At<uint32_t>(at, kDistanceTable));
    return PatchBytes(at, code, sizeof(code));
}

// The engine writes one byte and reads four at the same place right after it. The processor
// has to wait until the byte has arrived in memory, about 12 steps each time.
bool ApplyWaits() {
    int n = 0;
    // What each unit sees, for every tile: mov [ebp-x],cl; je; mov ecx,[ebp-x]; mov al,1;
    // and ecx,0FFh. The byte is still in cl: movzx ecx,cl. Not in the base game.
    static const int16_t seen[] = {0x88, 0x4D, -1, 0x74, 0x10, 0x8B, 0x4D, -1, 0xB0, 0x01, 0x81, 0xE1, 0xFF, 0x00, 0x00, 0x00, 0x49, 0xD2, 0xE0, 0x08, 0x06};
    static const uint8_t kept[] = {0x0F, 0xB6, 0xC9};
    for (int i = 0; i < 2; i++) if (uint8_t* at = FindCode(seen)) n += at[2] == at[7] && PatchBytes(at + 5, kept, sizeof(kept));
    // Finding a way, for each neighbour: mov byte [ebp-68h],(al or -1); mov edx,[ebp-68h];
    // mov eax,[ebp-18h]; mov ecx,[ebp-6Ch]; and edx,0FFh. Only the byte is read now.
    static const int16_t way[] = {0x88, 0x45, 0x98, 0xEB, 0x04, 0xC6, 0x45, 0x98, 0xFF, 0x8B, 0x55, 0x98, 0x8B, 0x45, 0xE8, 0x8B, 0x4D, 0x94, 0x81, 0xE2, 0xFF, 0x00, 0x00, 0x00};
    static const uint8_t byte[] = {0x0F, 0xB6, 0x55, 0x98, 0x8B, 0x45, 0xE8, 0x8B, 0x4D, 0x94, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    if (uint8_t* at = FindCode(way)) n += PatchBytes(at + 9, byte, sizeof(byte));
    LOG("large battles: %d waits removed", n);
    return n > 0;
}

} // namespace

void Apply() {
    if (!CfgBool("Fixes", "LargeBattles", true)) return;
    const bool ground = Patched("kinds of ground", ApplyGround()), way = Patched("distances", ApplyDistances()), waits = Patched("waits", ApplyWaits()), line = Patched("cliffs between units", ApplyLine());
    LOG("large battles: kinds of ground %s, distances %s, waits %s, cliffs %s", ground ? "ok" : "skipped", way ? "ok" : "skipped", waits ? "ok" : "skipped", line ? "ok" : "skipped");
}
} }
