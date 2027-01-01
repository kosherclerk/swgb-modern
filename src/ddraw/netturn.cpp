// How long an order takes in a network game, and how fast the game of a player goes on who
// has switched to another program.
//
// Turns. A network game runs in turns, and an order is carried out two turns later
// (net +1E74h). The host works out how long a turn is (0x447FC0 in Clone Campaigns) and
// sends that to the others: Buf x Gran ms. The world makes Buf + 1 steps of Gran ms in it.
//   net   +1Ch host   +10C8h turn   +10E0h own number   +1FB8h + 4i what player i is (2, 5: a
//   person)   +2040h + 4i the last turn that player i has reached   +15FCh -> speed
//   speed +108h -> net   +11Ch Buf   +124h steps left   +12Ch Gran   +140h a change is on its way
//   (the turn at whose end it begins, 0: none)   +104h timer of the ms per picture   +23Ch it runs
// The original is never under 9 x 30 ms, however good the line is: 270 to 540 ms for each
// order. And a game starts with 10 x 90 ms, first looks at it in turn 18, and then goes down
// by only 250 ms at a time: about 16 s in which everything moves in jerks.
//
// [Fixes] FastTurns=1 (the default) replaces that calculation. Only the host does it, and the others take
// what it sends, so they need no mod.
//  - Length. The host sees when the messages of the others for a turn arrive (+2040h), and
//    makes the turns a little longer than that takes: Calc(), End().
//  - Pace. A turn has one step more than its length says, and ends one step early. That is
//    11% more than real time in a turn of 9, and 60% in one of 4: the whole game would run
//    faster. So the host ends no turn before its time, with the 11% of the original: Hold().
//    The others wait for the host at the end of each turn, so it sets the pace for all.
//  - Even steps. On a PC with this mod they are spread over the turn: Step().
//  - The original takes no Gran under 30 (0x447A12), so 1 x 30 is the shortest turn with it:
//    54 ms. With this mod on every PC it is 27 ms, or two pictures if that is more. A step
//    that is not the same on all PCs would make their worlds different, so the host must be
//    sure: each PC with the mod sends its ms per picture (0x447FB0) in a way no other does,
//    one of two values in each turn, 2 apart, and never over 30, which the original treats
//    like 30. See Frame() and Received().
//  - One change at a time. A PC on which a change is on its way drops the next one (0x4479A0), and
//    goes on with other turns than the rest: the game is out of sync. With 10 long turns between two
//    changes that never happens, but here they can follow each other closely, and a player whose
//    messages were lost gets both at once. So the host waits until all have begun the last one: Calc().
//
// Switching away. The message loop waits for the next message (GetMessage) while the game
// is not active (+30h). Only its 50 ms timer goes on (0x428E80), with one step each time. That
// can be too slow for a turn, and then all others wait: 420 ms per turn instead of 120,
// measured with a game without the menu open. Here the loop goes on like that of an active game.
// Expanding Fronts changes this loop too (0x425EA6, 0x425EC1: it never waits while a battle runs), but
// not the question before it, so its game waits in the background as well: turns of 740 ms instead of
// 40, and the world of all players at a third of its speed. It gets the same change.
//   game +30h active   net +1E3Ch 5 while a game is played
#include "netturn.h"
#include "hook.h"
#include "netlog.h"
#include "netlost.h"
#include "../common/common.h"
#include <algorithm>
#include <vector>

namespace swgbm { namespace NetTurn {
namespace {

int __cdecl GoesOn(const uint8_t* game) {
    static bool told = false;
    const bool on = NetLog::NetworkGame(game) && At<uint32_t>(At<const uint8_t*>(game, 0x1B4), 0x1E3C) == 5;
    if (on && !told) LOG("network game: goes on while the player is in another program");
    told = on;
    if (on) NetLog::Watch(game, false);                            // else called with each picture, and a minimized game has none
    return on;
}

} // namespace

void GoOn(uintptr_t at) {
    // cmp byte [..],bl; jne peek; cmp [esi+30h],ebx; je wait; mov eax,[esi+1DCh]
    static const uint8_t code[] = {0x75, 0x4A, 0x39, 0x5E, 0x30, 0x74, 0x23, 0x8B, 0x86, 0xDC, 0x01};
    if (!PatchCheck(at + 6, code, sizeof(code))) { LOG("network games in the background: not recognised"); Patched("network games in the background", false); return; }
    Cave c;
    c.raw({0x39, 0x5E, 0x30, 0x0F, 0x85}); c.to(at + 0x0D);        // cmp [esi+30h],ebx; jne: active
    c.raw({0x60, 0x56}); c.call((uintptr_t)&GoesOn);               // pushad; push esi; call
    c.raw({0x83, 0xC4, 0x04, 0x85, 0xC0, 0x61, 0x0F, 0x85}); c.to(at + 0x52);      // add esp,4; test eax,eax; popad; jne peek
    c.jmp(at + 0x30);                                              // jmp wait
    LOG("network games in the background: %s", Patched("network games in the background", c.From(at + 8, 5)) ? "ok" : "failed");
}

namespace {

typedef int(__fastcall* CalcFn)(uint8_t* speed, void* edx, uint32_t* gran, uint32_t* buf, int send);
typedef int(__fastcall* StepFn)(uint8_t* speed, void* edx, uint32_t turn);
typedef uint32_t(__fastcall* FrameFn)(uint8_t* speed, void* edx);
typedef void(__fastcall* ReceivedFn)(uint8_t* speed, void* edx, uint32_t player, uint32_t frame, uint32_t wait);
typedef void(__fastcall* TimerFn)(uint8_t* timer, void* edx);
typedef void(__fastcall* SendFn)(uint8_t* net, void* edx, uint32_t buf, uint32_t gran, uint32_t zero);
CalcFn g_calc; StepFn g_step; FrameFn g_frame; ReceivedFn g_received;
TimerFn g_lap, g_reset;
SendFn g_send;
bool g_fast = false, g_short = false;

const double kPace = 0.9;                                          // real time of the world's, as at 9 x 30

struct Match {
    uint32_t turn = 0, buf = 0, gran = 0;                          // the turn that runs now
    uint32_t change = 0;                                           // the turn at whose end the last new length began
    double start = 0, length = 0, begun = 0;                       // when it had to start, its time, and when it did
    double seen = 0, early = 0;                                    // when all messages for it, and for the next one, were there
    bool all = false;                                              // everybody has this mod
    bool controlled = false, guessed = false, sure = false;                      // we have set the length; only once, from the slow start
    std::vector<float> late;                                       // when they came, ms after it began; less than 0: before
    std::vector<float> took;                                       // ms from the beginning of one turn to the next, since this length began
    double since = 0, hold = 0;                                    // longer turns were needed, and stay for a while
    uint32_t last[10] = {}, low[10] = {}, flips[10] = {};      // the values that each player sent
    std::vector<uint32_t> pictures[10];                            // their ms per picture in the last turns
    bool mod[10] = {};                                             // plays with this mod
} g_match;

// The engine's ms per picture is an average of 50, so if a PC hangs for a second, it looks slow
// for about 25 short turns. It is slow only when it was so all the time.
const size_t kPictures = 40;
void Picture(std::vector<uint32_t>& v, uint32_t ms) {
    v.push_back(ms);
    if (v.size() > kPictures) v.erase(v.begin());
}
uint32_t Usual(const std::vector<uint32_t>& v) { return v.empty() ? 0 : *std::min_element(v.begin(), v.end()); }

uint32_t Kind(const uint8_t* net, int i) { return At<uint32_t>(net, 0x1FB8 + 4 * i); }
bool Person(const uint8_t* net, int i) { return Kind(net, i) == 2 || Kind(net, i) == 5; }
bool Playing(const uint8_t* net) { return At<uint32_t>(net, 0x10E4) && At<uint32_t>(net, 0x1E3C) == 5 && At<uint32_t>(net, 0x10C8) > 6; }
// Are the turns timed here? The original never sends less than 30 ms, or 9 x 30.
bool Paced(const uint8_t* net, const uint8_t* speed) {
    return Playing(net) && ((At<uint32_t>(net, 0x1C) && g_match.controlled) || At<uint32_t>(speed, 0x12C) < 30 || At<uint32_t>(speed, 0x11C) * At<uint32_t>(speed, 0x12C) <= 250);
}

bool Missing(const uint8_t* net, int i, uint32_t turn) {            // has this player not reached it?
    return i != (int)At<uint32_t>(net, 0x10E0) && Person(net, i) && At<uint32_t>(net, 0x2040 + 4 * i) < turn;
}
bool Reached(const uint8_t* net, uint32_t turn) {                  // have all others?
    for (int i = 1; i <= 8; i++) if (Missing(net, i, turn)) return false;
    return true;
}

// When the turn is over. The host's clock is the pace of the game. The others go ahead of it
// until the messages for a turn come just before its end: a player who is behind, say after
// a lost message, would stay behind, and the host would take that for a slow connection.
double End(const uint8_t* net) {
    const Match& m = g_match;
    const double end = m.start + m.length;
    if (At<uint32_t>(net, 0x1C) || !m.seen) return end;
    const double spare = end - m.seen, picture = m.gran * kPace;
    return spare > 0 ? end - spare * 0.3 : spare < -picture ? end + std::min(-(spare + picture) * 0.5, 20.0) : end;
}

void Forget() {                                                    // the last game
    g_match = {};
    g_short = false;
    NetLost::Forget();
}

// Called often: begins a turn, and notes when the others have reached it.
void Look(const uint8_t* net, const uint8_t* speed) {
    Match& m = g_match;
    const uint32_t turn = At<uint32_t>(net, 0x10C8);
    const double now = Milliseconds();
    if (turn < m.turn) Forget();                                   // another game
    NetLost::Look(net);
    if (const uint32_t change = At<uint32_t>(speed, 0x140)) m.change = change;     // also one of another host, who left
    if (turn != m.turn) {
        const double usual = End(net);
        // The loop comes here once per picture, so a turn begins up to a picture late. The next
        // ones catch up, but never by more than one turn.
        m.start = m.length ? std::min(now, std::max(usual, now - m.length)) : now;
        m.turn = turn; m.seen = m.early; m.early = 0;
        m.buf = At<uint32_t>(speed, 0x11C); m.gran = At<uint32_t>(speed, 0x12C);
        const double length = (m.buf + 1) * m.gran * kPace;
        if (length != m.length) { m.took.clear(); if (m.all) m.late.clear(); } else m.took.push_back((float)(now - m.begun));
        if (m.took.size() > 40) m.took.erase(m.took.begin());
        m.length = length;
        m.begun = now;
        g_short = Paced(net, speed);
        if (m.seen) m.late.push_back((float)(m.seen - now));
    }
    if (!m.seen && Reached(net, turn)) { m.seen = now; m.late.push_back((float)(now - m.begun)); }
    // From when it did begin: start can be up to a turn early. Who has this mod may have sent it again already;
    // 2.1.0 and older do that only sometimes.
    if (!m.seen && now > m.begun + m.length + 10) {
        const double usual = std::min(NetLost::Trip(50) / 2, 30.0);
        for (int i = 1; i <= 8; i++) if (Missing(net, i, turn) && (!NetLost::Shares(i) || now > m.begun + m.length + 10 + usual)) NetLost::Ask(net, i);
    }
    if (m.seen && !m.early && Reached(net, turn + 1)) m.early = now;
    if (m.late.size() > 40) m.late.erase(m.late.begin());
}

// The time from a step to the next call is the time for its picture. The game itself ends it
// only in the next turn (0x447AF0 is not called at the end of one), so that the time in
// which we wait would count too: longer turns, slower pictures, longer turns.
void TimePicture(uint8_t* speed) {
    uint32_t& runs = *(uint32_t*)(speed + 0x23C);
    (runs ? g_lap : g_reset)(At<uint8_t*>(speed, 0x104), nullptr);
    runs = 0;
}

int __fastcall Step(uint8_t* speed, void* edx, uint32_t turn) {
    const uint8_t* net = At<const uint8_t*>(speed, 0x108);
    if (Playing(net)) Look(net, speed);
    if (!Paced(net, speed)) return g_step(speed, edx, turn);
    uint32_t& left = *(uint32_t*)(speed + 0x124);
    TimePicture(speed);
    const double at = Milliseconds() - g_match.start;
    if (!left || left > g_match.buf) return 0;
    if (at < (g_match.buf - left + 1) * g_match.gran * kPace) return 0;
    left--;
    *(uint32_t*)(speed + 0x23C) = 1;                               // a picture follows
    return g_match.gran;
}

// All steps of the turn are done. May it end?
int __cdecl Hold(uint8_t* net) {
    uint8_t* speed = At<uint8_t*>(net, 0x15FC);
    if (!Playing(net)) { Forget(); return 1; }                     // before each battle, so nothing is left of the last one
    Look(net, speed);
    if (!Paced(net, speed)) return 1;
    TimePicture(speed);
    return Milliseconds() >= End(net);
}

// The ms per picture that this PC sends. The pair says which mod this is, and roughly the value.
const struct { uint32_t to, send; } kFrames[] = {{10, 28}, {14, 26}, {17, 24}, {23, 22}, {30, 20}};
uint32_t __fastcall Frame(uint8_t* speed, void* edx) {
    const uint32_t ms = g_frame(speed, edx);
    for (auto& f : kFrames) if (ms <= f.to) return f.send + (At<uint32_t>(At<const uint8_t*>(speed, 0x108), 0x10C8) & 1) * 2;
    return ms;
}

void __fastcall Received(uint8_t* speed, void* edx, uint32_t player, uint32_t frame, uint32_t wait) {
    g_received(speed, edx, player, frame, wait);
    frame &= 255;
    if (player < 1 || player > 8) return;
    Match& m = g_match;
    const uint32_t was = m.last[player], low = std::min(was, frame);
    m.last[player] = frame;
    // up and down by 2 in each of 16 turns: nobody else's average does that
    const bool flip = std::max(was, frame) - low == 2 && !(low & 1) && low >= 20 && low <= 28 && (!m.flips[player] || low == m.low[player]);
    m.flips[player] = flip ? m.flips[player] + 1 : 0;
    m.low[player] = low;
    if (m.flips[player] == 16 && !m.mod[player]) { m.mod[player] = true; LOG("network game: player %u has this mod", player); }
    if (m.mod[player]) for (auto& f : kFrames) if (low == f.send) frame = f.to;
    Picture(m.pictures[player], frame);
}

// The host, at the end of each turn: a new length?
int __fastcall Calc(uint8_t* speed, void* edx, uint32_t* gran, uint32_t* buf, int send) {
    uint8_t* net = At<uint8_t*>(speed, 0x108);
    if (!g_fast || !At<uint32_t>(net, 0x10E4)) return g_calc(speed, edx, gran, buf, send);
    Match& m = g_match;
    if (!Playing(net) || !send) return 0;
    const uint32_t me = std::min(At<uint32_t>(net, 0x10E0), 9u);
    Picture(m.pictures[me], g_frame(speed, nullptr));
    if (At<uint32_t>(speed, 0x140) || (m.change && !Reached(net, m.change + 1))) return 0;
    // Turns to look at before the next change. The first guess is often too long, and 20 long
    // turns would be eight seconds or more. So these may get shorter sooner, but not longer:
    // that takes more than one bad moment.
    // If all have this mod, one confirmed message is enough for the first guess, and fewer turns to correct it.
    // Without it, the times change too much for that: measured with 3 of 100 packets lost, it took longer.
    bool all = true;
    for (int i = 1; i <= 8; i++) if (i != (int)me && Person(net, i) && !m.mod[i] && !NetLost::Marked(i)) all = false;
    m.all = all;
    const double way = NetLost::Trip(25, all ? 1 : 2) / 2;         // the slow ones were lost, or that player was still loading
    // Guessed before it was clear that they have it? Then once more.
    const bool again = m.guessed && !m.sure && all && way && way < 250, first = !m.controlled || again;
    const uint32_t enough = first ? (way && (!all || way < 250) ? 1 : 2) : m.guessed ? (all || m.length > 450 ? (uint32_t)std::clamp(2000 / m.length, 3.0, 8.0) : 8) : m.length > 250 ? 10 : 20;
    if (m.late.size() < enough) return 0;
    // How long do messages take? The others begin a turn when the host's message for the last
    // one arrives (End; without this mod they do that anyway), and theirs takes as long again:
    // both ways, less one turn, is what the host sees. One in four may come too late: these
    // are often lost ones, sent again, and turns that wait for those would only get longer and longer.
    const double now = Milliseconds();
    std::vector<float> v = m.late, took = m.took;
    std::sort(took.begin(), took.end());
    const double real = took.empty() ? 0 : took[took.size() / 2];   // the usual one: a PC that hung once does not count
    std::sort(v.rbegin(), v.rend());
    // The first time, the turns are still so long that this would be far too much. Then it is the way
    // to the farthest player, and a little on each side until the message is noticed. The shortest time that
    // the host has seen is there and back.
    double came = !first ? (v[v.size() / 4] + real) / 2 : way ? std::min<double>(v.back(), (all ? 1.2 * way : way) + 15) : all ? 0.6 * v.back() + 15 : v.back();
    // It never takes longer than there and back. A player without this mod hardly catches up after
    // a lost message, so that theirs come at the end of each turn, however long it is.
    if (way) came = std::min(came, NetLost::Trip(50, all ? 1 : 2) + 20);
    // The loop makes one step for each picture. Steps shorter than a picture would make the
    // game slower than it should be.
    uint32_t picture = Usual(m.pictures[me]), shortest = 15, most = 60;
    for (int i = 1; i <= 8; i++) {
        if (i == (int)me || !Person(net, i)) continue;
        if (!m.mod[i]) shortest = 30, most = 9;                    // these make their steps Gran ms apart, 11% too slow in long turns
        // The original counts waiting as a part of the picture, so theirs is never less than a step.
        // Longer steps because of that would make it longer again. It is slow only if the turns are.
        const uint32_t theirs = Usual(m.pictures[i]);
        if (m.mod[i] || (theirs > At<uint32_t>(speed, 0x12C) && real > m.length * 1.15)) picture = std::max(picture, theirs);
    }
    shortest = std::min(std::max(shortest, (picture * 23 + 19) / 20), 150u);
    const double length = std::min(std::max(came + 5, 2 * shortest * kPace), 1800.0);
    const uint32_t oldBuf = At<uint32_t>(speed, 0x11C), oldGran = At<uint32_t>(speed, 0x12C);
    const double old = (oldBuf + 1) * oldGran * kPace;
    // A long first guess comes from a lost message more often than from a slow line, and to get rid of it
    // takes several of these turns: up to 30 seconds until a match ran well. So more turns have to say the same.
    if (!m.controlled && m.late.size() < (length > old ? 20u : length > 450 ? 4u : 0u)) return 0;
    if (m.controlled) {
        if (length > old && m.late.size() < 20) return 0;
        if (length > old * 1.05) {
            m.hold = m.hold ? std::min(m.hold * 2, 240000.0) : 15000;
            m.since = now;
        } else if (length > old * 0.85 || (m.hold && now - m.since < m.hold)) return 0;
    }
    const double world = length / kPace;
    const uint32_t b = std::min((uint32_t)std::max((int)(world / shortest + 0.01) - 1, 1), most), g = std::max((uint32_t)(world / (b + 1) + 0.99), shortest);
    if (b == oldBuf && g == oldGran) return 0;
    LOG("network game: turns of %.0f ms (%u x %u); messages take %.0f ms, a picture %u ms, a turn took %.0f ms", (b + 1) * g * kPace, b, g, came, picture, real);
    m.guessed = first;
    m.sure = all;
    m.controlled = true;
    m.late.clear();
    *gran = g; *buf = b;
    if (At<uint32_t>(speed, 0x118)) {
        *(uint32_t*)(speed + 0x120) = b;
        *(uint32_t*)(speed + 0x130) = g;
        *(uint32_t*)(speed + 0x140) = m.change = At<uint32_t>(net, 0x10C8) + At<uint8_t>(net, 0x1E74);
        g_send(net, nullptr, b, g, 0);
    }
    return 1;
}

void ApplyTurns(uintptr_t calc, uintptr_t end) {
    const uintptr_t step = calc - 0x4D0, frame = calc - 0x10, received = calc - 0x6E0, least = calc - 0x5AE, send = calc + 0x254;
    static const uint8_t calcIs[] = {0x83, 0xEC, 0x10, 0x53, 0x55, 0x56}, stepIs[] = {0x56, 0x8B, 0xF1, 0x8B, 0x86, 0x3C, 0x02, 0, 0},
        frameIs[] = {0x8B, 0x89, 0x04, 0x01, 0, 0}, receivedIs[] = {0x8B, 0x54, 0x24, 0x04, 0x83, 0xFA, 0x01}, leastIs[] = {0xB8, 0x1E, 0, 0, 0, 0x3B, 0xC8},
        endIs[] = {0x8B, 0x85, 0xC0, 0x47, 0, 0, 0x85, 0xC0}, call[] = {0xE8};
    if (!PatchCheck(calc, calcIs, sizeof(calcIs)) || !PatchCheck(step, stepIs, sizeof(stepIs)) || !PatchCheck(frame, frameIs, sizeof(frameIs)) ||
        !PatchCheck(received, receivedIs, sizeof(receivedIs)) || !PatchCheck(least, leastIs, sizeof(leastIs)) || !PatchCheck(end, endIs, sizeof(endIs)) ||
        !PatchCheck(step + 0x13, call, 1) || !PatchCheck(step + 0x1A, call, 1) || !PatchCheck(send, call, 1)) { LOG("shorter turns: not recognised"); Patched("shorter turns", false); return; }
    g_lap = (TimerFn)CallTarget(step + 0x13); g_reset = (TimerFn)CallTarget(step + 0x1A); g_send = (SendFn)CallTarget(send);
    Cave c;
    c.raw({0x60, 0x55}); c.call((uintptr_t)&Hold);                 // pushad; push ebp (net); call
    c.raw({0x83, 0xC4, 0x04, 0x85, 0xC0, 0x61, 0x75, 0x07});       // add esp,4; test eax,eax; popad; jne on
    c.raw({0x33, 0xC0}); c.jmp(end + 0x8A8);                       // xor eax,eax; jmp: no step now
    c.raw({0x8B, 0x85, 0xC0, 0x47, 0, 0}); c.jmp(end + 6);         // on: as before
    const uint8_t ten = 10;
    bool ok = c.From(end, 6) && PatchBytes((void*)(least + 1), &ten, 1);
    ok = ok && (g_calc = (CalcFn)HookFunction(calc, calcIs, sizeof(calcIs), (void*)&Calc));
    ok = ok && (g_step = (StepFn)HookFunction(step, stepIs, sizeof(stepIs), (void*)&Step));
    ok = ok && (g_frame = (FrameFn)HookFunction(frame, frameIs, sizeof(frameIs), (void*)&Frame));
    ok = ok && (g_received = (ReceivedFn)HookFunction(received, receivedIs, sizeof(receivedIs), (void*)&Received));
    g_fast = ok && CfgBool("Fixes", "FastTurns", true);
    LOG("shorter turns: %s", !Patched("shorter turns", ok) ? "failed" : g_fast ? "on" : "only if the host has them on");
}

} // namespace

bool Short() { return g_short; }

void Apply(uintptr_t loop, uintptr_t calc, uintptr_t end) {
    GoOn(loop);
    ApplyTurns(calc, end);
}

} } // namespace
