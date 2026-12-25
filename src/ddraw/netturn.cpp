// How long an order takes in a network game, and how fast the game of a player goes on who
// has switched to another program.
//
// Turns. A network game runs in turns, and an order is carried out two turns later
// (net +1E74h). The host works out how long a turn is (0x447FC0 in Clone Campaigns) and
// sends that to the others: Buf x Gran ms.
//   net   +15FCh -> speed    speed +11Ch Buf   +12Ch Gran   +1C0h ms per picture of each
//   player   +1E8h how long each one waits for the others
//   Gran = the slowest player's ms per picture, 30 to 150
//   Buf  = the largest of  4,  250 / Gran + 1  and  (the longest wait + 100) / Gran
// So never less than 270 ms, however good the line is: 270 to 540 ms for each order.
// And a game starts with 10 x 90 ms, first looks at it in turn 18, and then goes down by
// only 250 ms at a time: about 16 s in which everything moves in jerks.
//
// [Fixes] FastTurns=1 changes the numbers in that calculation. Only the host does it, and
// the others take what it sends, so they need no mod. Buf and Gran stay in the range
// that the original can send too; the least is 4 x 30 = 120 ms. With a slow line
// the waits get longer, and the turns with them, as before.
//
// The wait that a PC reports is the longest of its last 20 turns, and each change of the
// length makes a wait of its own. Followed at once, the turns went from 120 to 240 ms and
// back every 5 s. So Wanted() lets 22 turns pass after a change, unless the wait is very
// long, and keeps longer turns for a while once they were needed.
//
// Switching away. The message loop waits for the next message (GetMessage) while the game
// is not active (+30h). Only its 50 ms timer goes on (0x428E80), with one step each time. That
// can be too slow for a turn, and then all others wait: 420 ms per turn instead of 120,
// measured with a game without the menu open. Here the loop goes on like that of an active game.
//   game +30h active   net +1E3Ch 5 while a game is played
#include "netturn.h"
#include "hook.h"
#include "netlog.h"
#include "../common/common.h"
#include <algorithm>

namespace swgbm { namespace NetTurn {
namespace {

int __cdecl GoesOn(const uint8_t* game) {
    static bool told = false;
    const bool on = NetLog::NetworkGame(game) && At<uint32_t>(At<const uint8_t*>(game, 0x1B4), 0x1E3C) == 5;
    if (on && !told) LOG("network game: goes on while the player is in another program");
    told = on;
    if (on) NetLog::Watch(game, false);                            // else called with each picture, and there is none now
    return on;
}

void ApplyLoop(uintptr_t at) {
    // cmp byte [..],bl; jne peek; cmp [esi+30h],ebx; je wait; mov eax,[esi+1DCh]
    static const uint8_t code[] = {0x75, 0x4A, 0x39, 0x5E, 0x30, 0x74, 0x23, 0x8B, 0x86, 0xDC, 0x01};
    uint8_t* s = PatchCheck(at + 6, code, sizeof(code)) ? ExecAlloc(40) : nullptr;
    if (!s) { LOG("network games in the background: not recognised"); return; }
    int n = 0;
    auto raw = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) s[n++] = x; };
    auto to = [&](uintptr_t target) { const int32_t rel = (int32_t)(target - (uintptr_t)(s + n + 4)); memcpy(s + n, &rel, 4); n += 4; };
    raw({0x39, 0x5E, 0x30, 0x0F, 0x85}); to(at + 0x0D);            // cmp [esi+30h],ebx; jne: active
    raw({0x60, 0x56, 0xE8}); to((uintptr_t)&GoesOn);               // pushad; push esi; call
    raw({0x83, 0xC4, 0x04, 0x85, 0xC0, 0x61, 0x0F, 0x85}); to(at + 0x52);      // add esp,4; test eax,eax; popad; jne peek
    raw({0xE9}); to(at + 0x30);                                    // jmp wait
    FlushInstructionCache(GetCurrentProcess(), s, n);
    LOG("network games in the background: %s", PatchJump(at + 8, s, 5) ? "ok" : "failed");
}

// The time that the turns should cover. wait: the longest one, in ms
uint32_t __cdecl Wanted(uint32_t wait, uint32_t gran, const uint8_t* speed) {
    static uint32_t length = 0, changed = 0, last = 0;
    static DWORD since = 0, hold = 0;                              // longer turns were needed; how long they stay
    const uint8_t* net = At<const uint8_t*>(speed, 0x108);
    const uint32_t turn = At<uint32_t>(net, 0x10C8), now = At<uint32_t>(speed, 0x11C) * At<uint32_t>(speed, 0x12C), want = wait + 40;
    if (turn < last) { length = 0; hold = 0; }                     // another game
    last = turn;
    if (now != length) { length = now; changed = turn; }
    const uint32_t least = std::max(4 * gran, 100 / gran * gran + gran);
    if (now > 500 && !hold) return want;                           // the start
    if (turn < changed + 22 && wait < 400) return now;
    if (want >= now + gran) {
        hold = hold ? std::min<DWORD>(hold * 2, 240000) : 15000;
        since = GetTickCount();
        return want;
    }
    if (now > least && hold && GetTickCount() - since < hold) return now;
    return want;
}

bool ApplyWanted(uintptr_t at) {                                   // lea eax,[ebp+64h]; xor edx,edx; div esi
    uint8_t* s = ExecAlloc(40);
    if (!s) return false;
    int n = 0;
    auto raw = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) s[n++] = x; };
    auto to = [&](uintptr_t target) { const int32_t rel = (int32_t)(target - (uintptr_t)(s + n + 4)); memcpy(s + n, &rel, 4); n += 4; };
    raw({0x51, 0xFF, 0x74, 0x24, 0x14, 0x56, 0x55, 0xE8}); to((uintptr_t)&Wanted);   // push ecx, [esp+14h] (speed), esi, ebp; call
    raw({0x83, 0xC4, 0x0C, 0x59, 0x33, 0xD2, 0xF7, 0xF6, 0xE9}); to(at + 7);         // add esp,12; pop ecx; xor edx,edx; div esi
    FlushInstructionCache(GetCurrentProcess(), s, n);
    return PatchJump(at, s, 7);
}

void ApplyLength(uintptr_t at) {
    struct { int offset; uint8_t is[11]; int size, change; uint8_t to; } const sites[] = {
        {0x000, {0x03, 0xC2, 0x83, 0xF8, 0x14}, 5, 4, 8},                                  // first look: turn 18 -> 6
        {0x0BA, {0x8D, 0x45, 0x64, 0x33, 0xD2, 0xF7, 0xF6}, 7, 0, 0},                      // the longest wait + 100 -> Wanted()
        {0x0CC, {0x33, 0xD2, 0x8B, 0xC8, 0xB8, 0xFA, 0, 0, 0, 0xF7, 0xF6}, 11, 5, 100},    // 250 / Gran -> 100 / Gran
        {0x113, {0x3B, 0xCD, 0x89, 0x44, 0x24, 0x14, 0x76, 0x2E, 0x3D, 0xFA}, 10, 6, 0xEB},      // down at once: jbe -> jmp
    };
    for (auto& x : sites) if (!PatchCheck(at + x.offset, x.is, x.size)) { LOG("shorter turns: not recognised"); return; }
    bool ok = true;
    for (auto& x : sites) ok = (x.change ? PatchBytes((void*)(at + x.offset + x.change), &x.to, 1) : ApplyWanted(at + x.offset)) && ok;
    LOG("shorter turns: %s", ok ? "on" : "failed");
}

} // namespace

void Apply(uintptr_t loop, uintptr_t length) {
    ApplyLoop(loop);
    if (CfgBool("Fixes", "FastTurns", false)) ApplyLength(length);
}

} } // namespace
