// Messages that get lost in a network game.
//
// The engine numbers its messages, and each receiver confirms them. It keeps a message until
// all have done so, and sends it again after the usual time and half a second more (0x438DD0
// in Clone Campaigns), or when a receiver asks for it. A receiver asks only when a newer
// message arrives (0x439450). In a turn there is none: everybody waits for the lost one.
// So one lost message stops the game of all players for more than half a second.
//   net   +1DD0h messages are numbered   +1DDCh those not confirmed by all, 502 x 38h:
//           +0 when sent   +4 number   +8 the message   +0Ch size   +10h + 4i 0: player i has it
//   +1DE4h + 4i the last number of player i that has arrived   +1E48h + 4i player i in DirectPlay
//   message   +0 kind: 'A' (I have it), 'X' (send it again), others   +4 the number for those two
//             +8 the number for others
//
// Here a message is sent again as soon as its confirmation is late, compared with those before.
// On a line with a long way it is sent again even before that: it is small, and waiting is
// worse. And a player without this mod, who does not do that, is asked for a late message.
// The original accepts all this. It confirms a message that it has already and drops it
// (0x435359), and keeps one that comes too early (0x438A00).
#include "netlost.h"
#include "hook.h"
#include <algorithm>
#include <vector>

namespace swgbm { namespace NetLost {
namespace {

// What DirectPlay sends: from whom, to whom (0: all, one packet for each), and the message.
const int kTo = 4, kHead = 8, kNumbered = 0x0C, kShort = 8;
const int kSlots = 502, kSlot = 0x38;
const int kMost = 10;                                              // copies; then the engine goes on, as always

typedef int(WINAPI* SendToFn)(uintptr_t socket, const char* data, int size, int flags, const void* to, int length);
SendToFn g_sendTo;
struct Packet { double sent, due; uintptr_t socket; int flags, size, length, copies; char to[32], data[512]; };
std::vector<Packet> g_sent;                                        // and not confirmed
Packet g_line[10];                                                 // a confirmation for each player: how to reach them
CRITICAL_SECTION g_lock;                                           // DirectPlay may send from a thread of its own
volatile bool g_on = false;

struct Player {
    std::vector<float> took;                                       // ms until messages were confirmed
    double wait = 250;                                             // more than that is late
    double lost = 0;                                               // when a confirmation was late for the last time
    double asked = 0;                                              // when we asked for a message
} g_player[10];
struct { double begun, next; uint32_t messages, again, asked; } g_count;

int WINAPI SendTo(uintptr_t socket, const char* data, int size, int flags, const void* to, int length) {
    const int sent = g_sendTo(socket, data, size, flags, to, length);
    if (!g_on || sent != size || size < kHead + kShort || size > (int)sizeof(Packet::data) || !to || length < 0 || length > (int)sizeof(Packet::to)) return sent;
    Locked hold(g_lock);
    if (g_sent.size() >= 256) return sent;                          // nobody looks: the game is busy
    Packet& p = g_sent.emplace_back();
    p.sent = Milliseconds(); p.due = 0; p.copies = 0;
    p.socket = socket; p.flags = flags; p.size = size; p.length = length;
    memcpy(p.to, to, length); memcpy(p.data, data, size);
    return sent;
}

void Again(const Packet& p) { g_sendTo(p.socket, p.data, p.size, p.flags, p.to, p.length); }

void Begin() {
    static const bool made = (InitializeCriticalSection(&g_lock), true); (void)made;
    HMODULE m = GetModuleHandleA("dpwsockx.dll");                  // DirectPlay's part for TCP/IP, loaded when it is needed
    void* was = nullptr;
    if (!g_sendTo) g_sendTo = (SendToFn)GetProcAddress(GetModuleHandleA("ws2_32.dll"), "sendto");    // for a call right after the hook
    for (const char* dll : {"WS2_32.dll", "WSOCK32.dll"})
        for (const char* name : {(const char*)MAKEINTRESOURCEA(20), "sendto"})
            if (m && !was) was = HookIAT(m, dll, name, (void*)&SendTo);
    if (was && was != (void*)&SendTo) g_sendTo = (SendToFn)was;
    { Locked hold(g_lock); g_sent.clear(); for (Packet& p : g_line) p.size = 0; }      // of the last game
    for (Player& p : g_player) p = {};
    g_count = {}; g_count.begun = Milliseconds(); g_count.next = 20000;
    g_on = was && g_sendTo;
    LOG("network game: lost messages are %s", g_on ? "sent again quickly" : "left to the game");
}

int PlayerOf(const uint8_t* net, const Packet& p) {
    const uint32_t id = At<uint32_t>(p.data, kTo);
    for (int i = 1; i <= 8; i++) {
        if (id && At<uint32_t>(net, 0x1E48 + 4 * i) == id) return i;
        if (!id && g_line[i].size && g_line[i].length == p.length && !memcmp(g_line[i].to, p.to, p.length)) return i;
    }
    return 0;
}

// The engine's copy of this message, while somebody has not confirmed it.
const uint8_t* Slot(const uint8_t* net, const Packet& p) {
    const uint8_t* slot = At<const uint8_t*>(net, 0x1DDC);
    const int size = p.size - kHead;
    if (!slot || size < kNumbered) return nullptr;
    const uint32_t number = At<uint32_t>(p.data, kHead + 8);
    for (int i = 0; number && i < kSlots; i++, slot += kSlot)
        if (At<uint32_t>(slot, 4) == number && At<int>(slot, 0x0C) == size && At<const void*>(slot, 8) && !memcmp(At<const void*>(slot, 8), p.data + kHead, size)) return slot;
    return nullptr;
}

void Took(Player& player, double ms) {
    std::vector<float>& t = player.took;
    t.push_back((float)ms);
    if (t.size() > 32) t.erase(t.begin());
    if (t.size() < 4) return;
    std::vector<float> v = t;
    std::nth_element(v.begin(), v.begin() + v.size() * 3 / 4, v.end());
    player.wait = std::min(std::max(v[v.size() * 3 / 4] + 25.0, 45.0), 1000.0);
}

// ms from the first time to the next copy. If a confirmation takes long, the first copies do not
// wait for it: one, or three on a line that has lost something in the last 20 seconds. On a real
// line several packets in a row get lost, so there is some time between them.
double Next(const Player& player, int copies, double now) {
    static const double kEarly[] = {20, 45, 75};
    const bool loses = player.lost && now < player.lost + 20000;
    const int early = player.wait <= 50 ? 0 : loses ? 3 : 1;
    if (copies < early) return loses ? kEarly[copies] : 30;
    const double step = std::max(player.wait / 4, 30.0);
    return std::max(player.wait, early ? 75 + step : 0) + (copies - early) * step;
}

void Tell() {
    const double now = Milliseconds() - g_count.begun;
    double wait = 0;
    for (const Player& p : g_player) if (p.took.size() >= 4) wait = std::max(wait, p.wait);
    LOG("network game: after %.0f s: %u messages, %u sent again, %u asked for; late is over %.0f ms", now / 1000, g_count.messages, g_count.again, g_count.asked, wait);
}

} // namespace

void Look(const uint8_t* net) {
    if (!At<uint8_t>(net, 0x1DD0)) return;
    if (!g_count.begun) Begin();
    if (!g_on) return;
    const double now = Milliseconds();
    if (now - g_count.begun > g_count.next) { Tell(); g_count.next *= 3; }
    Locked hold(g_lock);
    auto done = [&](Packet& p) {
        const int i = PlayerOf(net, p);
        if (!i) return true;
        if (p.data[kHead] == 'A' && p.size == kHead + kShort) { g_line[i] = p; return true; }
        const uint8_t* slot = Slot(net, p);
        Player& player = g_player[i];
        if (!slot || !At<uint32_t>(slot, 0x10 + 4 * i)) {          // confirmed, or never numbered
            if (p.due) {
                if (now - p.sent > player.wait) player.lost = now;
                Took(player, now - p.sent);
            }
            return true;
        }
        if (!p.due) { g_count.messages++; p.due = p.sent + Next(player, 0, now); }
        if (now < p.due) return false;
        if (p.copies == kMost) return true;
        Again(p); g_count.again++; p.copies++;
        p.due = std::max(p.sent + Next(player, p.copies, now), now + 20);
        return false;
    };
    g_sent.erase(std::remove_if(g_sent.begin(), g_sent.end(), done), g_sent.end());
}

// The original answers only once in half a second for the same number, even if that message was
// not sent yet or the answer got lost. But it remembers no more than the last number (+1438h + 4i,
// 0x43925B), so it is asked for the one after that first.
void Ask(const uint8_t* net, int i) {
    if (!g_on || i < 1 || i > 8 || !At<uint8_t>(net, 0x1DD0)) return;
    const double now = Milliseconds();
    if (now < g_player[i].asked + 60) return;
    Locked hold(g_lock);
    Packet p = g_line[i];
    if (!p.size || At<uint32_t>(p.data, kTo) != At<uint32_t>(net, 0x1E48 + 4 * i)) return;
    g_player[i].asked = now; g_count.asked++;
    p.data[kHead] = 'X';
    const uint32_t missing = At<uint32_t>(net, 0x1DE4 + 4 * i) + 1;
    for (const uint32_t number : {missing + 1, missing}) {
        memcpy(p.data + kHead + 4, &number, 4);
        Again(p);
    }
}

double Trip(int at) {
    double most = 0;
    for (const Player& p : g_player) {
        std::vector<float> v = p.took;
        if (v.size() < 2) continue;
        std::sort(v.begin(), v.end());
        most = std::max<double>(most, v[v.size() * at / 100]);
    }
    return most;
}

void Forget() {
    if (g_count.messages) Tell();
    g_count = {};
    g_on = false;
}

} } // namespace
