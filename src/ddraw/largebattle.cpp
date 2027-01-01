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
    const auto to = (const uint8_t*)CallTarget((uintptr_t)tail);
    if (to != known) {
        known = to;
        number = !memcmp(to, ef, sizeof(ef)) && to[9] == 0xB8 && At<uint32_t>(to, 10) == (uint32_t)(uintptr_t)(tail + 6) && to[14] == 0xFF && to[15] == 0xE0
                     ? At<const int*>(to, 5) : nullptr;                                      // mov eax,(back); jmp eax
        LOG("large battles: %d kinds of ground", number ? *number : -1);
    }
    return number && *number > 0 ? Ground(speed, kind, *number) : g_oldGround(speed);
}

// Replaces a function whose first bytes are `code`; -1: any. The first `len` bytes are whole
// instructions. Returns the function; old: the engine's own one, to call.
template <class F, size_t N> uint8_t* Replace(const int16_t (&code)[N], size_t len, void* with, F& old) {
    uint8_t* at = FindCode(code);
    if (!at) return nullptr;
    Cave first;
    first.copy((uintptr_t)at, len);
    first.jmp((uintptr_t)at + len);
    old = (F)first.Place();
    return old && PatchJump((uintptr_t)at, with, len) ? at : nullptr;
}
const uint8_t* CallAt(const uint8_t* code, int offset) { return code + offset + 4 + At<int32_t>(code, offset); }

bool ApplyGround() {
    static const int16_t code[] = {0x8B, 0x54, 0x24, 0x04, 0x56, 0x33, 0xF6, 0x33, 0xC9, 0xD9, 0x02, 0xD8, 0x1D, -1, -1, -1, -1, 0xDF, 0xE0, 0xF6, 0xC4, 0x41,
                                   0x75, 0x0A, 0x33, 0xC0, 0x8A, 0x81, -1, -1, -1, -1, 0x0B, 0xF0, 0x41};
    // called through the original's first bytes if Expanding Fronts changes something unknown
    uint8_t* at = FindCode(code);
    if (!at || *At<const float*>(at, 13) != 0) return false;
    return (g_ground = Replace(code, 5, (void*)&GroundHook, g_oldGround)) != nullptr;
}

bool Say(const char* what, bool same) { LOG("large battles: %s: %s", what, same ? "ok" : "left to the game"); return true; }

uint8_t* g_line = nullptr;                             // the engine's function
int(__thiscall* g_oldLine)(const void*, const void*) = nullptr;

// In a large battle the same question about cliffs comes 100,000 times per second, and four times
// out of five it is one that was asked a moment ago: each unit of a group asks about each target,
// for each player. So the last answers are kept, until the next tick of Windows' clock (16 ms), or
// until a cliff is put on the map or taken away. The answer depends on nothing but the two places.
struct alignas(32) Answer { float line[4]; DWORD tick; int cliffs, higher; };
Answer g_answers[2048];
int g_cliffs = 1;                                      // changes with the map's cliffs
bool g_keepAnswers = false;
Cliffs g_map;                                          // out of date when a cliff has come since; one that is gone doesn't matter
bool IsCliff(const void* thing) {
    const void* type = thing ? Field<const void*>(thing, 0x14) : nullptr;
    return type && Field<int16_t>(type, 0x1E) == 0x16;
}
// 0x496B60, 0x496A60, 0x496970: the only places that change the things on a tile
int(__thiscall* g_oldAdd)(void*, uint8_t*, void*) = nullptr;
int(__thiscall* g_oldRemove)(void*, uint8_t*, void*) = nullptr;
int(__thiscall* g_oldRemoveAt)(void*, uint8_t*, int) = nullptr;
int __fastcall AddHook(void* map, void*, uint8_t* tile, void* thing) { g_cliffs += IsCliff(thing); return g_oldAdd(map, tile, thing); }
int __fastcall RemoveHook(void* map, void*, uint8_t* tile, void* thing) { g_cliffs += IsCliff(thing); return g_oldRemove(map, tile, thing); }
int __fastcall RemoveAtHook(void* map, void*, uint8_t* tile, int which) { g_cliffs += which >= 0 && which < tile[0xD] && IsCliff(Field<void**>(tile, 0x14)[which]); return g_oldRemoveAt(map, tile, which); }
bool ApplyTiles() {
    static const int16_t add[] = {0x83, 0xEC, 0x08, 0x53, 0x8B, 0x5C, 0x24, 0x10, 0x33, 0xC0, 0x55, 0x8A, 0x43, 0x0D, 0x56, 0x57, 0x8B, 0xF8, 0x85, 0xFF};
    static const int16_t remove[] = {0x83, 0xEC, 0x08, 0x8B, 0x44, 0x24, 0x0C, 0x53, 0x33, 0xDB, 0x55, 0x8A, 0x58, 0x0D, 0x8B, 0x68, 0x14};
    static const int16_t removeAt[] = {0x83, 0xEC, 0x08, 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x18, 0x8B, 0x54, 0x24, 0x1C, 0x57, 0x8B, 0x6E, 0x14, 0x8B, 0xF9};
    return Replace(add, 8, (void*)&AddHook, g_oldAdd) && Replace(remove, 7, (void*)&RemoveHook, g_oldRemove) && Replace(removeAt, 6, (void*)&RemoveAtHook, g_oldRemoveAt);
}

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
    if (!same || !g_keepAnswers) return g_oldLine(unit, target);
    if (X(unit, 0x50) > X(target, 0x50)) return 1;
    Answer now;
    memcpy(now.line, (const uint8_t*)unit + 0x48, 8);
    memcpy(now.line + 2, (const uint8_t*)target + 0x48, 8);
    uint32_t place[4], h = 0;
    memcpy(place, now.line, sizeof(place));
    for (const uint32_t v : place) h = (h ^ v) * 0x9E3779B1u, h ^= h >> 15;
    Answer& kept = g_answers[h % std::size(g_answers)];
    now.tick = GetTickCount(); now.cliffs = g_cliffs;
    if (kept.tick == now.tick && kept.cliffs == now.cliffs && !memcmp(kept.line, now.line, sizeof(now.line))) return kept.higher;
    if (!g_map.Fits(MapOf(unit), g_cliffs)) g_map.Find(MapOf(unit), g_cliffs);
    now.higher = Higher(unit, target, (CliffCheck)check, g_map);
    if (now.higher < 0) return g_oldLine(unit, target);
    kept = now;
    return now.higher;
}

bool ApplyLine() {
    static const int16_t code[] = {0x83, 0xEC, 0x44, 0x56, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x4C, 0xD9, 0x46, 0x50, 0xD8, 0x59, 0x50, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x75, 0x0C, 0xB8, 0x01, 0x00, 0x00, 0x00, 0x5E, 0x83, 0xC4, 0x44};
    g_line = Replace(code, 6, (void*)&LineHook, g_oldLine);
    g_keepAnswers = g_line && ApplyTiles();
    return g_keepAnswers;
}

bool ApplyDistances() {
    uint8_t* at = FindCode(kDistances);
    if (!at) return false;
    uint8_t code[208];
    MakeDistances(code, At<uint32_t>(at, kDistanceTable));
    return PatchBytes(at, code, sizeof(code));
}

// 0x591580: see Threats.
uint8_t* g_threats = nullptr;
void(__thiscall* g_oldThreats)(const void*, float, float, float, Ids*) = nullptr;
void __fastcall ThreatsHook(const void* computer, void*, float x, float y, float z, Ids* out) {
    static const uint8_t* const usual = [] {
        static const int16_t code[] = {0x8B, 0x41, 0x14, 0xD9, 0x80, 0x44, 0x01, 0x00, 0x00, 0xC3};
        return FindCode(code);
    }();
    static const uint8_t* const lookup = CallAt(g_threats, 0x65);
    static const bool same = SameThreats(g_threats) && *At<const float*>(g_threats, 0x82) == 1 && SameLookup(lookup, CallAt(lookup, 0x12)) && usual;
    static const bool said = Say("enemies in reach", same);
    (void)said;
    if (!same || !Threats(computer, x, z, out, (Gap)CallAt(g_threats, 0xA0), usual)) g_oldThreats(computer, x, y, z, out);
}
bool ApplyThreats() {
    static const int16_t code[] = {0x83, 0xEC, 0x0C, 0x55, 0x57, 0x8B, 0x7C, 0x24, 0x24, 0x8B, 0xE9, 0x33, 0xC0, 0x89, 0x6C, 0x24, 0x08, 0x89, 0x47, 0x04, 0x8B, 0x8D, 0x48, 0x03, 0x00, 0x00};
    return (g_threats = Replace(code, 5, (void*)&ThreatsHook, g_oldThreats)) != nullptr;
}

// 0x4B22B0: see Candidates. The program has the same function a second time, at 0x415DD0.
template <int N> struct Square {
    static inline uint8_t* at = nullptr;
    static inline bool(__thiscall* old)(const void*, int, int, int*, const void**, int, const int32_t*, int) = nullptr;
    static bool __fastcall Hook(const void* space, void*, int square, int unused, int* count, const void** found, int most, const int32_t* only, int onlyCount) {
        static const Bounds* const way = At<const Bounds*>(at, 0x136);
        static const bool same = SameCandidates(at) && At<const float*>(at, 0x11F) == &way->left && At<const float*>(at, 0x164) == &way->bottom && At<const float*>(at, 0x14D) == &way->top;
        static const bool said = Say("things in the way", same);
        (void)said;
        return same ? Candidates(space, square, *way, found, count, most, only, onlyCount) : old(space, square, unused, count, found, most, only, onlyCount);
    }
    static bool Apply() {
        static const int16_t code[] = {0x8B, 0x44, 0x24, 0x14, 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x14, 0x8B, 0xD9, 0x56, 0x8B, 0x4D, 0x00, 0x57, 0x3B, 0xC8, 0x7C, 0x09};
        return (at = Replace(code, 5, (void*)&Hook, old)) != nullptr;     // the first one that isn't replaced yet
    }
};

// 0x4A76E0: see Extend.
uint8_t* g_outline = nullptr;
void(__thiscall* g_oldOutline)(Outline*, const Point*, int) = nullptr;
void __fastcall OutlineHook(Outline* o, void*, const Point* given, int count) {
    static const bool same = SameOutline(g_outline);
    static const bool said = Say("outlines", same);
    (void)said;
    Point scratch[kMostPoints];
    if (!same || !Extend(o, given, count, scratch)) g_oldOutline(o, given, count);
}
bool ApplyOutline() {
    static const int16_t code[] = {0x83, 0xEC, 0x28, 0x53, 0x8B, 0xD9, 0x8B, 0x0D, -1, -1, -1, -1, 0x55, 0x8B, 0x03, 0x8B, 0x6C, 0x24, 0x38, 0x03, 0xC5, 0x56, 0x3B, 0xC8, 0x57};
    return (g_outline = Replace(code, 6, (void*)&OutlineHook, g_oldOutline)) != nullptr;
}

// See Groups. Finds a group: 0x624610. Makes one: 0x624640. Removes one, by number: 0x6246F0,
// or this one: 0x624760. Reads one from a saved game, and with it its number: 0x4BCA50.
Groups g_groups;
Group*(__thiscall* g_oldFindGroup)(const uint8_t*, int32_t) = nullptr;
Group*(__thiscall* g_oldAddGroup)(const uint8_t*) = nullptr;
int(__thiscall* g_oldRemoveNumber)(const uint8_t*, int32_t) = nullptr;
int(__thiscall* g_oldRemoveGroup)(const uint8_t*, Group*) = nullptr;
int(__thiscall* g_oldReadGroup)(void*, void*) = nullptr;
Group* __fastcall FindGroupHook(const uint8_t* map, void*, int32_t id) { Group* g; return g_groups.Find(map, id, g) ? g : g_oldFindGroup(map, id); }
Group* __fastcall AddGroupHook(const uint8_t* map, void*) { return g_groups.Add(map, [&] { return g_oldAddGroup(map); }); }
int __fastcall RemoveNumberHook(const uint8_t* map, void*, int32_t id) {
    Group* g = nullptr;
    if (id > 0 && !g_groups.Find(map, id, g)) g_groups.Forget();
    return g_groups.Remove(map, g, [&] { return g_oldRemoveNumber(map, id); });
}
int __fastcall RemoveGroupHook(const uint8_t* map, void*, Group* g) { return g_groups.Remove(map, g, [&] { return g_oldRemoveGroup(map, g); }); }
int __fastcall ReadGroupHook(void* group, void*, void* file) { g_groups.Forget(); return g_oldReadGroup(group, file); }
bool ApplyGroups() {
    static const int16_t find[] = {0x8B, 0x54, 0x24, 0x04, 0x83, 0xFA, 0xFF, 0x74, 0x1B, 0x8B, 0x81, 0xB4, 0x01, 0x00, 0x00, 0x81, 0xC1, 0xB4, 0x01, 0x00, 0x00, 0x3B, 0xC1, 0x74, 0x0B, 0x39, 0x50, 0x08, 0x74, 0x08, 0x8B, 0x00, 0x3B, 0xC1, 0x75, 0xF5, 0x33, 0xC0, 0xC2, 0x04, 0x00};
    static const int16_t add[] = {0x6A, 0xFF, 0x68, -1, -1, -1, -1, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00, 0x00, 0x51, 0x56, 0x8B, 0xF1, 0x6A, 0x34, 0xE8, -1, -1, -1, -1,
                                  0x83, 0xC4, 0x04, 0x89, 0x44, 0x24, 0x04, 0x85, 0xC0, 0xC7, 0x44, 0x24, 0x10, 0x00, 0x00, 0x00, 0x00, 0x74, 0x12, 0x8B, 0x8E, 0xEC, 0x01, 0x00, 0x00};
    static const int16_t number[] = {0x8B, 0x54, 0x24, 0x04, 0x56, 0x85, 0xD2, 0x7E, 0x1B, 0x8B, 0xB1, 0xB4, 0x01, 0x00, 0x00, 0x8D, 0x81, 0xB4, 0x01, 0x00, 0x00, 0x3B, 0xF0, 0x74, 0x0B, 0x39, 0x56, 0x08, 0x74, 0x0C, 0x8B, 0x36, 0x3B, 0xF0, 0x75, 0xF5, 0x33, 0xC0, 0x5E, 0xC2, 0x04, 0x00, 0x8B, 0x91, 0xE8, 0x01, 0x00, 0x00, 0x4A};
    static const int16_t group[] = {0x56, 0x8B, 0x74, 0x24, 0x08, 0x85, 0xF6, 0x75, 0x06, 0x33, 0xC0, 0x5E, 0xC2, 0x04, 0x00, 0x8B, 0x91, 0xE8, 0x01, 0x00, 0x00, 0x4A, 0x89, 0x91, 0xE8, 0x01, 0x00, 0x00, 0x8B, 0x06, 0x8B, 0x4E, 0x04, 0x89, 0x48, 0x04, 0x8B, 0x56, 0x04, 0x8B, 0x06, 0x8B, 0xCE, 0x89, 0x02, 0xE8};
    static const int16_t read[] = {0x83, 0xEC, 0x14, 0x53, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x24, 0x8B, 0xF1, 0x6A, 0x04, 0x8B, 0xCF, 0x8D, 0x56, 0x08, 0xE8, -1, -1, -1, -1, 0x6A, 0x04, 0x8D, 0x54, 0x24, 0x10, 0x8B, 0xCF, 0xE8};
    // The search comes last: without the others, the table would miss changes.
    return Replace(read, 6, (void*)&ReadGroupHook, g_oldReadGroup) && Replace(add, 7, (void*)&AddGroupHook, g_oldAddGroup) &&
           Replace(number, 5, (void*)&RemoveNumberHook, g_oldRemoveNumber) && Replace(group, 5, (void*)&RemoveGroupHook, g_oldRemoveGroup) &&
           Replace(find, 7, (void*)&FindGroupHook, g_oldFindGroup);
}

// See kShades.
bool ApplyShades() {
    uint8_t* at = FindCode(kShades);
    const uint32_t once = 1;
    return at && PatchBytes(at + kShadesTimes, &once, 4);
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
    const bool threats = Patched("enemies in reach", ApplyThreats()), square = Patched("things in the way", Square<0>::Apply() && Square<1>::Apply()), outline = Patched("outlines", ApplyOutline()), groups = Patched("groups by number", ApplyGroups()), shades = Patched("shades", ApplyShades());
    LOG("large battles: enemies in reach %s, things in the way %s, outlines %s, groups by number %s, shades %s", threats ? "ok" : "skipped", square ? "ok" : "skipped", outline ? "ok" : "skipped", groups ? "ok" : "skipped", shades ? "ok" : "skipped");
}
} }
