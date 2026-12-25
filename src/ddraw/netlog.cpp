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
#include "netlog.h"
#include "../common/common.h"
#include <algorithm>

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

void Watch(const uint8_t* game, bool battlefield) {
    static DWORD checked = 0, since = 0, report = 0, longest = 0;
    static bool on = false, told = false, same = true;
    static const uint8_t* played = nullptr;
    static uint32_t turn = 0, turnLength = 0, bad = 0, kind[8] = {}, time = 0;
    const DWORD now = GetTickCount();
    if (now - checked < 100) return;
    checked = now;
    const uint8_t* world = game ? At<const uint8_t*>(game, 0x420) : nullptr;
    const uint8_t* net = world && (on || (battlefield && NetworkGame(game))) ? Net(game) : nullptr;    // on: also when the others have left
    const uint8_t* sums = net ? At<const uint8_t*>(net, 0x1600) : nullptr;
    if (!sums || IsBadReadPtr(sums, 0x38 + 55 * sizeof(Sums)) || At<const uint8_t*>(sums, 0) != net ||
        (on && (world != played || At<uint32_t>(net, 0x1FB8 + 4 * std::min(At<uint32_t>(net, 0x10E0), 8u)) == 0))) {
        if (on) LOG("network game: over at turn %u, game time %u s", turn, time / 1000);
        on = false;
        return;
    }
    const uint32_t t = At<uint32_t>(net, 0x10C8), b = At<uint32_t>(sums, 0x30);
    uint32_t k[8];
    memcpy(k, net + 0x1FBC, sizeof(k));
    if (!on || t < turn) {
        LOG("network game: started, this is player %u; %d people, %d computer players", At<uint32_t>(net, 0x10E0), People(net), (int)std::count(k, k + 8, 4u));
        on = same = true; told = false; turnLength = 0; played = world; longest = 0; bad = b; turn = t; since = report = now;
        memcpy(kind, k, sizeof(k));
    }
    time = At<uint32_t>(world, 0x10);
    const uint8_t* speed = At<const uint8_t*>(net, 0x15FC);       // see netturn.cpp
    const uint32_t length = speed && !IsBadReadPtr(speed, 0x130) ? At<uint32_t>(speed, 0x11C) * At<uint32_t>(speed, 0x12C) : 0;
    if (length != turnLength) { turnLength = length; LOG("network game: turns of %u ms from turn %u", length, t); }
    for (int i = 0; i < 8; i++)
        if (k[i] != kind[i]) { LOG("network game: player %d changed from %u to %u at turn %u%s", i + 1, kind[i], k[i], t, kind[i] == 2 ? " (left)" : ""); kind[i] = k[i]; }
    if (b != bad) { bad = b; same = false; OutOfSync(sums, b); }
    // a turn takes up to a second; the game stands still until everybody's orders are there
    const DWORD waited = now - since;
    if (t != turn) {
        if (told) LOG("network game: went on after %u ms", waited);
        longest = std::max(longest, waited);
        turn = t; since = now; told = false;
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
