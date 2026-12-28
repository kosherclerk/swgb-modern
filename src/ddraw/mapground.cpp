// Network games with Gungans that were out of sync from the start: a fault of the
// original game, found in all three programs.
//
// A finished building puts its own ground under it (0x557CF0 in Clone Campaigns, which
// also swaps it by civilization, player +A5h: shallow water, terrain 4, for Gungans).
// The rule before that (0x557C10) does it at once for the buildings of the player at
// this PC, and for others only where that player can see them. That is fine for the
// picture, but it also happens while a random map is still being made. The map maker
// reads the same ground, so every PC had another one under its own command center: when
// it tried a fish there, the PC of the Gungan player took the place, the others did
// not, and all fish after it were different too.
//
// So in a network game the player's own buildings wait with their ground until the map
// is ready, unless the others see them too. This PC then makes the map that all others
// make already, also those without this mod.
//   building +14h its type   +18h its player   +48h x, y
//   player   +78h objects (+4 list, +8 count)   +88h what they see   +8Ch world
//   world    +34h map   +48h number of players (16 bits)   +4Ch players   +94h the one at this PC (16 bits)
//   map      +BF59h all of it is visible   +BF5Ah fog
#include "mapground.h"
#include "hook.h"
#include "netlog.h"
#include "../common/common.h"
#include <vector>

namespace swgbm { namespace MapGround {
namespace {

typedef void(__fastcall* RuleFn)(uint8_t* building, void* edx, int terrain);
typedef uint32_t(__fastcall* MakeFn)(uint8_t* map, void* edx, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e);
typedef uint8_t(__fastcall* SeenFn)(const uint8_t* sight, void* edx, int x, int y);   // 0Fh now, 80h once, 0 never
RuleFn g_rule = nullptr;
MakeFn g_make = nullptr;
SeenFn g_seen = nullptr;
const uint8_t* const* g_game = nullptr;
bool g_making = false;
struct Waiting { uint8_t* building; int terrain; };
const uint8_t* g_own = nullptr;        // the player at this PC; the game has no pointer to the new world yet
std::vector<Waiting> g_waiting;

// The engine's rule, for another player: would their PC change this ground too?
bool OthersChange(const uint8_t* building, const uint8_t* world, const uint8_t* own) {
    const auto map = At<const uint8_t*>(world, 0x34);
    const bool open = At<uint8_t>(map, 0xBF59), fog = At<uint8_t>(map, 0xBF5A);
    const auto players = At<const uint8_t* const*>(world, 0x4C);
    for (int i = 1; i < At<int16_t>(world, 0x48); i++) {           // 0: nature
        const uint8_t* other = players[i];
        if (!other || other == own) continue;
        const uint8_t seen = g_seen(At<const uint8_t*>(other, 0x88), nullptr, (int)At<float>(building, 0x48), (int)At<float>(building, 0x4C));
        return seen == 0x0F || (!fog && (open || seen == 0x80));
    }
    return true;
}

void __fastcall RuleHook(uint8_t* building, void* edx, int terrain) {
    if (g_making) {
        const auto own = At<const uint8_t*>(building, 0x18);
        const auto world = At<const uint8_t*>(own, 0x8C);
        const int t = terrain & 255;                               // these three are put down everywhere
        if (At<const uint8_t* const*>(world, 0x4C)[At<int16_t>(world, 0x94)] == own && t != 1 && t != 0x0E && t != 0x1C && !OthersChange(building, world, own)) {
            g_own = own;
            g_waiting.push_back({building, terrain});
            return;
        }
    }
    g_rule(building, edx, terrain);
}

bool Exists(const uint8_t* player, const uint8_t* building) {
    const auto list = At<const uint8_t*>(player, 0x78);
    const auto objects = At<const uint8_t* const*>(list, 4);
    for (int i = 0; i < At<int>(list, 8); i++) if (objects[i] == building) return true;
    return false;
}

uint32_t __fastcall MakeHook(uint8_t* map, void* edx, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) {
    g_waiting.clear();
    g_making = NetLog::NetworkGame(*g_game);
    const bool network = g_making;
    const uint32_t result = g_make(map, edx, a, b, c, d, e);
    g_making = false;
    if (!network) return result;
    int done = 0;
    for (const Waiting& w : g_waiting)
        if (Exists(g_own, w.building)) { g_rule(w.building, nullptr, w.terrain); done++; }
    LOG("network game: map made, then the ground under %d of %d own buildings", done, (int)g_waiting.size());
    g_waiting.clear();
    return result;
}

} // namespace

void Apply(uintptr_t game, uintptr_t rule, uintptr_t make, uintptr_t seen) {
    const uint32_t g = (uint32_t)game;
    uint8_t first[8] = {0xA1, 0, 0, 0, 0, 0x53, 0x56, 0x57}, second[7];      // mov eax,[game]; push ebx, esi, edi
    memcpy(first + 1, &g, 4);
    static const uint8_t see[] = {0x8B, 0x44, 0x24, 0x08, 0x8B, 0x49, 0x08};
    if (!PatchCheck(rule, first, sizeof(first)) || IsBadReadPtr((void*)make, 32) || !PatchCheck(seen, see, sizeof(see))) { LOG("ground of network maps: not recognised"); Patched("ground of network maps", false); return; }
    memcpy(second, (void*)make, sizeof(second));                              // push -1; push handler
    static const uint8_t rest[] = {0x64, 0xA1, 0, 0, 0, 0, 0x50, 0x64, 0x89, 0x25, 0, 0, 0, 0, 0x81, 0xEC, 0x0C, 0x01};
    if (second[0] != 0x6A || second[1] != 0xFF || second[2] != 0x68 || !PatchCheck(make + 7, rest, sizeof(rest))) { LOG("ground of network maps: not recognised"); Patched("ground of network maps", false); return; }
    g_game = (const uint8_t* const*)game;
    g_seen = (SeenFn)seen;
    g_rule = (RuleFn)HookFunction(rule, first, sizeof(first), (void*)&RuleHook);
    if (g_rule) g_make = (MakeFn)HookFunction(make, second, sizeof(second), (void*)&MakeHook);
    LOG("ground of network maps: %s", Patched("ground of network maps", g_make) ? "ok" : "failed");
}

} } // namespace
