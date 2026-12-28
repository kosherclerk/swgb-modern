// What happened in a network game, for the log: who left, how long the game
// waited for the others, and where the players' worlds drifted apart.
//
// In a network game nobody sends the state of the world, only orders: every PC
// computes the whole game itself, in turns. Every 40 turns each PC sends sums
// over its world (0x4496A0 in Clone Campaigns); the engine compares them with its
// own and ends the game when they differ, without saying what was different.
// The offsets are the same in all three programs. Nothing here writes to them.
//   game +1B4h  network part   +420h world (+10h game time, +28h paused)
//   net  +10C8h turn           +10E0h own player number, 0 until the first network game
//        +1600h sums           +1FBCh kind of the 8 players: 2 a person, 4 computer
//   sums +0 net   +30h turn of the difference (anything before there is one)   +38h the last 55 entries of
//        player, time, turn, world, players 1-3, settings, extra
//
// Those sums cut every position to whole tiles, so a difference can be much older than
// the turn in which they show it. When it comes, the log also gets what this PC did last:
// the orders with the game time at which they were carried out, a sum over the exact
// positions after each step, and all units. The logs of two players side by side then show
// the first step that was different, and the order before it.
//   net +15ECh orders: +8 how many entries   +114h the entries, 24h each: +0 player * 1000 + a
//        number   +4 turn   +0Ch data   +14h its size   +1Ch 1 when it was carried out
//        (0x446C00 takes them, at the beginning of each step)
//        The size of an order from another PC is that of the whole message (0x43588C), 12 more
//        than the order: its last 12 bytes are not part of it. Not so in Expanding Fronts.
//   world  +48h number of players (16 bits)   +4Ch players: +78h objects (+4 list, +8 count)
// Every PC must also draw the same random numbers. The generator (rand() of the engine's own C
// library, one 32-bit value for the whole program) is shared by the simulation and everything
// else, so who drew in each step is kept too: a hook notes the caller and the value before it.
//   object +10h number   +14h type (+18h its number, 16 bits)   +48h x, y, z
#include "netlog.h"
#include "hook.h"
#include "../common/common.h"
#include <algorithm>
#include <deque>
#include <utility>
#include <vector>

namespace swgbm { namespace NetLog {
namespace {

struct Sums { uint32_t player, time, turn, of[6]; };
const char* const kOf[6] = {"world", "players 1", "players 2", "players 3", "settings", "extra"};

const uint8_t* Net(const uint8_t* game) {
    const uint8_t* net = game ? At<const uint8_t*>(game, 0x1B4) : nullptr;
    return net && !IsBadReadPtr(net, 0x1FBC + 32) ? net : nullptr;
}

int People(const uint8_t* net) {
    int n = 0;
    for (int i = 0; i < 8; i++) n += At<uint32_t>(net, 0x1FBC + 4 * i) == 2;
    return n;
}

uint32_t Hash(uint32_t h, const void* data, size_t size) {          // FNV-1a
    for (size_t i = 0; i < size; i++) h = (h ^ ((const uint8_t*)data)[i]) * 16777619u;
    return h;
}

struct Order { uint32_t key, turn, time, size, sum, shorter; };     // shorter: the sum without the last 12 bytes
struct Step { uint32_t time, sum; };
std::deque<Order> g_orders;
std::deque<Step> g_steps;
std::vector<std::pair<uint32_t, uint32_t>> g_noted;                // the order of each entry that is in g_orders already

// Random numbers of a network game: the last ones, in a ring.
struct Draw { uint32_t time, caller, value; };                     // caller: +80000000h when it was another thread than the game's
constexpr uint32_t kDraws = 1 << 16;
std::vector<Draw> g_draws;
uint32_t g_drawn = 0;                                              // how many so far
const uint8_t* g_drawWorld = nullptr;                              // null: no network game, nothing is noted
DWORD g_thread = 0;
int(__cdecl* g_rand)() = nullptr;
const uint32_t* g_value = nullptr;
const uint8_t* const* g_game = nullptr;

int __cdecl RandHook() {
    const uint8_t* game = g_drawWorld ? *g_game : nullptr;
    const uint8_t* world = game ? At<const uint8_t*>(game, 0x420) : nullptr;
    if (world && world == g_drawWorld)                             // not one that is being freed or made
        g_draws[InterlockedIncrement((LONG*)&g_drawn) - 1 & (kDraws - 1)] =
            {At<uint32_t>(world, 0x10), (uint32_t)(uintptr_t)__builtin_return_address(0) | (GetCurrentThreadId() == g_thread ? 0 : 0x80000000u), *g_value};
    return g_rand();
}

void NoteDraws(const uint8_t* world) {
    if (world && !g_rand) return;
    if (world && g_draws.empty()) g_draws.resize(kDraws);
    if (world && !g_drawWorld) { g_drawn = 0; g_thread = GetCurrentThreadId(); }
    g_drawWorld = world;
}

template <class F> void EachUnit(const uint8_t* world, F f) {      // of the players; 0 is nature
    const auto players = At<const uint8_t* const*>(world, 0x4C);
    for (int p = 1; players && p < At<int16_t>(world, 0x48); p++) {
        const uint8_t* list = players[p] ? At<const uint8_t*>(players[p], 0x78) : nullptr;
        const auto units = list ? At<const uint8_t* const*>(list, 4) : nullptr;
        for (int i = 0; units && i < At<int>(list, 8); i++) if (units[i]) f(p, units[i]);
    }
}

// After each step of a battle: what was carried out, and where is everything now?
// The last look at a step counts. A step sets the time first and moves the units then
// (0x61E98E), and now and then something is drawn in between.
void Remember(const uint8_t* net, const uint8_t* world) {
    const uint32_t time = At<uint32_t>(world, 0x10);
    if (!g_steps.empty() && time < g_steps.back().time) { g_steps.clear(); g_orders.clear(); g_noted.clear(); }    // another battle
    const uint8_t* orders = At<const uint8_t*>(net, 0x15EC);
    const uint32_t count = orders ? At<uint32_t>(orders, 8) : 0;
    const uint8_t* entry = count && count < 10000 ? At<const uint8_t*>(orders, 0x114) : nullptr;
    if (entry) g_noted.resize(count);
    for (uint32_t i = 0; entry && i < count; i++, entry += 0x24) {
        const std::pair<uint32_t, uint32_t> id{At<uint32_t>(entry, 0), At<uint32_t>(entry, 4)};
        const uint32_t size = At<uint32_t>(entry, 0x14);
        if (At<uint32_t>(entry, 0x1C) != 1 || !size || g_noted[i] == id) continue;
        g_noted[i] = id;
        const void* data = At<const void*>(entry, 0x0C);
        g_orders.push_back({id.first, id.second, time, size, data ? Hash(2166136261u, data, size) : 0, data && size > 12 ? Hash(2166136261u, data, size - 12) : 0});
        if (g_orders.size() > 60) g_orders.pop_front();
    }
    uint32_t sum = 2166136261u;
    EachUnit(world, [&](int, const uint8_t* u) { sum = Hash(Hash(sum, u + 0x10, 4), u + 0x48, 12); });
    if (!g_steps.empty() && g_steps.back().time == time) { g_steps.back().sum = sum; return; }
    g_steps.push_back({time, sum});
    if (g_steps.size() > 800) g_steps.pop_front();
}

// An address of the game as it is, one in a DLL (Expanding Fronts) as "name+offset": it is loaded somewhere else on each PC.
std::string Caller(uint32_t at) {
    char s[MAX_PATH + 32], path[MAX_PATH];
    const char* other = at & 0x80000000u ? "!" : "";              // not the game's own thread
    at &= 0x7FFFFFFF;
    HMODULE m = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)at, &m);
    if (!m || m == GetModuleHandleA(nullptr) || !GetModuleFileNameA(m, path, MAX_PATH)) { snprintf(s, sizeof(s), "%s%x", other, at); return s; }
    const char* name = strrchr(path, '\\');
    snprintf(s, sizeof(s), "%s%s+%x", other, name ? name + 1 : path, at - (uint32_t)(uintptr_t)m);
    return s;
}

void LogMemory(const uint8_t* world) {
    std::string line;
    auto add = [&](const char* what, const std::string& s) {
        if (!s.empty()) { line += " " + s; if (line.size() < 150) return; }
        if (!line.empty()) LOG("  %s:%s", what, line.c_str());
        line.clear();
    };
    char s[96];
    for (const Order& o : g_orders) {
        snprintf(s, sizeof(s), "%u/%u@%u:%u,%08x,%08x", o.key, o.turn, o.time, o.size, o.sum, o.shorter);
        add("orders, number/turn@time:size,sum,shorter", s);
    }
    add("orders, number/turn@time:size,sum,shorter", "");
    for (const Step& t : g_steps) { snprintf(s, sizeof(s), "%u:%08x", t.time, t.sum); add("exact positions, time:sum", s); }
    add("exact positions, time:sum", "");
    // time:value before the first draw, then the callers in their order, "*3" for three in a row
    std::string step;
    const uint32_t end = g_drawn;
    for (uint32_t i = end - std::min(end, kDraws), same = 0; i < end; i++) {
        const Draw& d = g_draws[i & (kDraws - 1)];
        const Draw* before = step.empty() ? nullptr : &g_draws[(i - 1) & (kDraws - 1)];
        const Draw* next = i + 1 < end ? &g_draws[(i + 1) & (kDraws - 1)] : nullptr;
        if (!before || before->time != d.time) { snprintf(s, sizeof(s), "%u:%08x", d.time, d.value); step = s; same = 0; }
        same++;
        const bool last = !next || next->time != d.time;
        if (last || next->caller != d.caller) {
            step += "," + Caller(d.caller) + (same > 1 ? "*" + std::to_string(same) : "");
            same = 0;
        }
        if (last) add("random numbers, time:value,callers", step);
    }
    add("random numbers, time:value,callers", "");
    int left = 600;
    EachUnit(world, [&](int p, const uint8_t* u) {
        if (left-- <= 0) return;
        const uint8_t* type = At<const uint8_t*>(u, 0x14);
        snprintf(s, sizeof(s), "%d/%u/%d:%08x,%08x", p, At<uint32_t>(u, 0x10), type ? At<int16_t>(type, 0x18) : -1, At<uint32_t>(u, 0x48), At<uint32_t>(u, 0x4C));
        add("units, player/number/type:x,y", s);
    });
    add("units, player/number/type:x,y", "");
}

void OutOfSync(const uint8_t* sums, uint32_t turn) {
    const Sums* first = nullptr;
    LOG("network game: OUT OF SYNC at turn %u. The PCs computed different things from here on", turn);
    for (int i = 0; i < 55; i++) {
        const Sums* s = (const Sums*)(sums + 0x38) + i;
        if (!s->player || s->turn != turn) continue;
        LOG("  player %u, time %u ms: %08x %08x %08x %08x %08x %08x", s->player, s->time, s->of[0], s->of[1], s->of[2], s->of[3], s->of[4], s->of[5]);
        if (!first) { first = s; continue; }
        if (s->time != first->time) LOG("  different: game time");
        for (int k = 0; k < 6; k++) if (s->of[k] != first->of[k]) LOG("  different: %s", kOf[k]);
    }
}

} // namespace

bool NetworkGame(const uint8_t* game) {
    // The number of the last network game stays when the player goes on alone.
    const uint8_t* net = Net(game);
    return net && At<uint32_t>(net, 0x10E0) != 0 && People(net) > 1;
}

void Apply(uintptr_t game, uintptr_t rand) {
    g_game = (const uint8_t* const*)game;
    uint8_t code[] = {0xA1, 0, 0, 0, 0, 0x69, 0xC0, 0xFD, 0x43, 0x03, 0x00};      // mov eax,[value]; imul eax,eax,343FDh
    if (IsBadReadPtr((void*)rand, sizeof(code))) { Patched("random numbers of network games", false); return; }
    memcpy(code + 1, (void*)(rand + 1), 4);
    if (!PatchCheck(rand, code, sizeof(code))) { LOG("random numbers of network games: not recognised"); Patched("random numbers of network games", false); return; }
    g_value = At<const uint32_t*>((void*)rand, 1);
    g_rand = (int(__cdecl*)())HookFunction(rand, code, 5, (void*)&RandHook);
    Patched("random numbers of network games", g_rand);
}

void Watch(const uint8_t* game, bool battlefield) {
    static DWORD checked = 0, since = 0, report = 0, longest = 0;
    static bool on = false, told = false, same = true;
    static const uint8_t* played = nullptr;
    static uint32_t turn = 0, turnLength = 0, bad = 0, kind[8] = {}, time = 0;
    const DWORD now = GetTickCount();
    const uint8_t* world = game ? At<const uint8_t*>(game, 0x420) : nullptr;
    if (on && world && world == played) if (const uint8_t* n = Net(game)) Remember(n, world);
    if (now - checked < 100) return;
    checked = now;
    const uint8_t* net = world && (on || (battlefield && NetworkGame(game))) ? Net(game) : nullptr;    // on: also when the others have left
    const uint8_t* sums = net ? At<const uint8_t*>(net, 0x1600) : nullptr;
    if (!sums || IsBadReadPtr(sums, 0x38 + 55 * sizeof(Sums)) || At<const uint8_t*>(sums, 0) != net ||
        (on && (world != played || At<uint32_t>(net, 0x1FB8 + 4 * std::min(At<uint32_t>(net, 0x10E0), 8u)) == 0))) {
        if (on) LOG("network game: over at turn %u, game time %u s", turn, time / 1000);
        on = false;
        NoteDraws(nullptr);
        return;
    }
    const uint32_t t = At<uint32_t>(net, 0x10C8), b = At<uint32_t>(sums, 0x30);
    uint32_t k[8];
    memcpy(k, net + 0x1FBC, sizeof(k));
    if (!on || t < turn) {
        LOG("network game: started, this is player %u; %d people, %d computer players", At<uint32_t>(net, 0x10E0), People(net), (int)std::count(k, k + 8, 4u));
        on = same = true; told = false; turnLength = 0; played = world; longest = 0; bad = b; turn = t; since = report = now;
        memcpy(kind, k, sizeof(k));
        NoteDraws(nullptr); NoteDraws(world);
    }
    time = At<uint32_t>(world, 0x10);
    const uint8_t* speed = At<const uint8_t*>(net, 0x15FC);       // see netturn.cpp
    const uint32_t length = speed && !IsBadReadPtr(speed, 0x130) ? At<uint32_t>(speed, 0x11C) * At<uint32_t>(speed, 0x12C) : 0;
    if (length != turnLength) { turnLength = length; LOG("network game: turns of %u ms from turn %u", length, t); }
    for (int i = 0; i < 8; i++)
        if (k[i] != kind[i]) { LOG("network game: player %d changed from %u to %u at turn %u%s", i + 1, kind[i], k[i], t, kind[i] == 2 ? " (left)" : ""); kind[i] = k[i]; }
    if (b != bad) { bad = b; OutOfSync(sums, b); if (same) LogMemory(world); same = false; }
    // a turn takes up to a second; the game stands still until everybody's orders are there
    const DWORD waited = now - since;
    if (t != turn) {
        if (told) LOG("network game: went on after %u ms", waited);
        longest = std::max(longest, waited);
        turn = t; since = now; told = false;
    } else if (world[0x29] == 1 && !told) {                         // won or lost: no more turns (0x61E884 returns this), and the player looks around or leaves
        LOG("network game: the battle is over at turn %u", t);
        told = true;
    } else if (waited > 3000 && !told && !world[0x28] && People(net) > 1) {
        LOG("network game: waiting for the other players at turn %u", t);
        told = true;
    }
    if (now - report >= 60000) {
        LOG("network game: turn %u, game time %u s, longest turn %u ms, %s", t, time / 1000, longest, same ? "in sync" : "out of sync");
        report = now; longest = 0;
    }
}

} }
