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
//
// Players who all have this mod need less for it. The engine confirms each message with a packet
// of its own (0x438C10), as many as there are messages. But each player sends a message in every
// turn anyway, 'D', and the engine leaves 7 of its 24 bytes as they were in memory:
//   +0 'D'   +1 flag   +2 free   +4 turn   +8 number   +0Ch 'D'   +0Dh free, 3   +10h turn
//   +14h, +15h ms   +16h free, 2
// So these say which message was the last one that arrived (all before it did too) and how long
// ago, with a checksum: the free bytes can hold anything, also an old message of this mod. The
// engine's own confirmations are left out for a player whose messages have this. If no turn
// message goes out for a while, one confirmation is sent, which counts for all before it too.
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
typedef int(WINAPI* RecvFromFn)(uintptr_t socket, char* data, int size, int flags, void* from, int* length);
SendToFn g_sendTo; RecvFromFn g_recvFrom;
struct Packet { double sent, due; bool second; uintptr_t socket; int flags, size, length, copies; char to[32], data[512]; };
std::vector<Packet> g_sent;                                        // and not confirmed
Packet g_line[10];                                                 // a confirmation for each player: how to reach them
CRITICAL_SECTION g_lock;                                           // DirectPlay may send from a thread of its own
volatile bool g_on = false;

struct Player {
    std::vector<float> took;                                       // ms until messages were confirmed
    double wait = 250;                                             // more than that is late
    double lost = 0;                                               // when a confirmation was late for the last time
    uint32_t newest = 0;                                           // the highest number sent there
    double asked = 0; uint32_t missing = 0;                        // when we asked for a message, and for which
    int marks = 0;                                                 // messages with a confirmation in them
    uint32_t got = 0; double gotAt = 0;                            // the last message from there, and when it came
    double owed = 0;                                               // since when a confirmation is due
    uint16_t confirmed = 0; double held = 0;                       // the last one from there; ms it waited for a turn message
} g_player[10];
const double kHold = 60;                                           // ms that a confirmation waits at most
const int kSure = 8;                                               // so many marks: that player has this mod
bool Shares(const Player& p) { return p.marks >= kSure; }

struct Confirmed { uint32_t from; uint16_t number; uint8_t held; };
std::vector<Confirmed> g_confirmed;                                // arrived, not looked at yet
const uint8_t* volatile g_net = nullptr;
bool g_marks = false;                                              // we can read them, so we send them
struct { double begun, next; uint32_t messages, again, asked; } g_count;

int PlayerOf(const uint8_t* net, const Packet& p) {
    const uint32_t id = At<uint32_t>(p.data, kTo);
    for (int i = 1; i <= 8; i++) {
        if (id && At<uint32_t>(net, 0x1E48 + 4 * i) == id) return i;
        if (!id && g_line[i].size && g_line[i].length == p.length && !memcmp(g_line[i].to, p.to, p.length)) return i;
    }
    return 0;
}

// The checksum of a packet with a confirmation in it: over who sent it and all that is not free.
const int kTurn = kHead + 24, kSmall = kHead + kShort;
uint16_t Check(const char* data, int size) {
    uint32_t h = 0x53574742;
    for (int i = 0; i < size; i++) if ((i < 4 || i >= kHead) && i != kHead + 2 && i != kHead + 3) h = (h ^ (uint8_t)data[i]) * 16777619;
    return (uint16_t)(h ^ h >> 16);
}
bool Marked(const char* data, int size) {
    return (size == kTurn && data[kHead] == 'D') || (size == kSmall && data[kHead] == 'A' && data[kHead + 1] == '+') ? At<uint16_t>(data, kHead + 2) == Check(data, size) : false;
}

// A turn message to player i, and what arrived from there.
void Mark(char* data, int i) {
    Player& player = g_player[i];
    const uint32_t last = At<uint32_t>(g_net, 0x1DE4 + 4 * i);
    const double held = Milliseconds() - player.gotAt;
    memcpy(data + kHead + 13, &last, 2);
    data[kHead + 15] = (char)(player.got == last && held < 255 ? (uint8_t)held : 255);
    memcpy(data + kHead + 22, "+", 2);
    const uint16_t check = Check(data, kTurn);
    memcpy(data + kHead + 2, &check, 2);
    player.owed = 0;
}

// The engine confirms message `number` of a player whose turn messages come with a confirmation: needless?
bool Needless(Player& player, uint32_t last, uint32_t number) {
    if (number > last + 1) return false;                           // one before it is missing: say so at once
    const double now = Milliseconds();
    if (number > player.got) { player.got = number; player.gotAt = now; }
    // again and again: something is wrong with the short way
    else if (number + 3 < last || (number == player.got && now > player.gotAt + 150)) return false;
    if (!player.owed) player.owed = now;
    return true;
}

int WINAPI RecvFrom(uintptr_t socket, char* data, int size, int flags, void* from, int* length) {
    const int n = g_recvFrom(socket, data, size, flags, from, length);
    if (g_on && !flags && n > 0 && Marked(data, n)) {
        Locked hold(g_lock);
        if (g_confirmed.size() < 256) g_confirmed.push_back({At<uint32_t>(data, 0), At<uint16_t>(data, kHead + (n == kTurn ? 13 : 4)), (uint8_t)(n == kTurn ? data[kHead + 15] : 255)});
    }
    return n;
}

int Send(const Packet& p, int i) {                                 // i: 0, or the player it goes to
    char data[kTurn];
    if (!g_marks || !i || p.size != kTurn || p.data[kHead] != 'D' || !At<uint32_t>(g_net, 0x1DE4 + 4 * i)) return g_sendTo(p.socket, p.data, p.size, p.flags, p.to, p.length);
    memcpy(data, p.data, kTurn);
    Mark(data, i);
    return g_sendTo(p.socket, data, p.size, p.flags, p.to, p.length);
}

int WINAPI SendTo(uintptr_t socket, const char* data, int size, int flags, const void* to, int length) {
    if (!g_on || size < kSmall || size > (int)sizeof(Packet::data) || !to || length < 0 || length > (int)sizeof(Packet::to)) return g_sendTo(socket, data, size, flags, to, length);
    Locked hold(g_lock);
    if (!g_on || g_sent.size() >= 256) return g_sendTo(socket, data, size, flags, to, length);      // nobody looks: the game is busy
    Packet& p = g_sent.emplace_back();
    p.sent = Milliseconds(); p.due = 0; p.copies = 0; p.second = false;
    p.socket = socket; p.flags = flags; p.size = size; p.length = length;
    memcpy(p.to, to, length); memcpy(p.data, data, size);
    const int i = PlayerOf(g_net, p);
    if (i && size == kSmall && data[kHead] == 'A' && Shares(g_player[i]) && Needless(g_player[i], At<uint32_t>(g_net, 0x1DE4 + 4 * i), At<uint32_t>(data, kHead + 4))) return size;
    const int sent = Send(p, i);
    if (sent != size) g_sent.pop_back();
    return sent;
}

void Begin() {
    static const bool made = (InitializeCriticalSection(&g_lock), true); (void)made;
    HMODULE m = GetModuleHandleA("dpwsockx.dll");                  // DirectPlay's part for TCP/IP, loaded when it is needed
    void* was = nullptr;
    if (!g_sendTo) g_sendTo = (SendToFn)GetProcAddress(GetModuleHandleA("ws2_32.dll"), "sendto");    // for a call right after the hook
    for (const char* dll : {"WS2_32.dll", "WSOCK32.dll"})
        for (const char* name : {(const char*)MAKEINTRESOURCEA(20), "sendto"})
            if (m && !was) was = HookIAT(m, dll, name, (void*)&SendTo);
    if (was && was != (void*)&SendTo) g_sendTo = (SendToFn)was;
    void* read = nullptr;
    if (!g_recvFrom) g_recvFrom = (RecvFromFn)GetProcAddress(GetModuleHandleA("ws2_32.dll"), "recvfrom");
    for (const char* dll : {"WS2_32.dll", "WSOCK32.dll"})
        for (const char* name : {(const char*)MAKEINTRESOURCEA(17), "recvfrom"})
            if (m && !read) read = HookIAT(m, dll, name, (void*)&RecvFrom);
    if (read && read != (void*)&RecvFrom) g_recvFrom = (RecvFromFn)read;
    g_marks = read && g_recvFrom;
    Locked hold(g_lock);
    g_sent.clear(); g_confirmed.clear(); for (Packet& p : g_line) p.size = 0;          // of the last game
    for (Player& p : g_player) p = {};
    g_count = {}; g_count.begun = Milliseconds(); g_count.next = 20000;
    uint32_t before = 0;                                           // the engine may send one of these a second time
    const uint8_t* slot = At<const uint8_t*>(g_net, 0x1DDC);
    for (int i = 0; slot && i < kSlots; i++, slot += kSlot) before = std::max(before, At<uint32_t>(slot, 4));
    for (Player& p : g_player) p.newest = before;
    g_on = was && g_sendTo;
    LOG("network game: lost messages are %s", g_on ? "sent again quickly" : "left to the game");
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
// wait for it. On a real line several packets in a row get lost, so there is some time between them.
double Next(const Player& player, int copies, double now) {
    if (Shares(player)) {
        // The confirmation may wait for a turn message, and this player asks for what is missing at the end
        // of a turn. So one early copy is enough, and on a short way that loses nothing there is none. A long
        // way has long turns, so few messages, and asking takes long: two, if it loses some.
        const bool lost = player.lost && now < player.lost + 60000, distant = player.wait > 120;
        const int most = distant && lost ? 2 : distant || lost || player.wait > 85;
        if (copies < most) return copies ? 85 : 35;
        return player.wait + kHold + (copies - most) * std::max(player.wait / 4, 30.0);
    }
    // Others: one, or three on a line that has lost something in the last 20 seconds.
    static const double kEarly[] = {20, 45, 75};
    const bool loses = player.lost && now < player.lost + 20000;
    const int early = player.wait <= 50 ? 0 : loses ? 3 : 1;
    if (copies < early) return loses ? kEarly[copies] : 30;
    const double step = std::max(player.wait / 4, 30.0);
    return std::max(player.wait, early ? 75 + step : 0) + (copies - early) * step;
}

// Player i has all our messages up to this one: as the engine notes it for one message (0x434ABB). It frees
// them itself, the next time it looks for those to send again (0x438CE0).
void Confirm(const uint8_t* net, int i, const Confirmed& c) {
    Player& player = g_player[i];
    if (++player.marks == kSure) LOG("network game: player %d confirms messages with the next turn", i);
    if (!Shares(player)) return;                                   // until then the others are sent too
    player.confirmed = c.number; player.held = c.held;
    uint8_t* slot = At<uint8_t*>(net, 0x1DDC);
    for (int n = 0; slot && n < kSlots; n++, slot += kSlot) {
        const uint32_t number = At<uint32_t>(slot, 4);
        if (number && (int16_t)(c.number - (uint16_t)number) >= 0) *(uint32_t*)(slot + 0x10 + 4 * i) = 0;
    }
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
    g_net = net;
    if (!g_count.begun) Begin();
    if (!g_on) return;
    const double now = Milliseconds();
    if (now - g_count.begun > g_count.next) { Tell(); g_count.next *= 3; }
    Locked hold(g_lock);
    for (const Confirmed& c : g_confirmed)
        for (int i = 1; i <= 8; i++) if (At<uint32_t>(net, 0x1E48 + 4 * i) == c.from) Confirm(net, i, c);
    g_confirmed.clear();
    auto done = [&](Packet& p) {
        const int i = PlayerOf(net, p);
        if (!i) return true;
        if (p.data[kHead] == 'A' && p.size == kHead + kShort) { g_line[i] = p; return true; }
        const uint8_t* slot = Slot(net, p);
        Player& player = g_player[i];
        if (!slot || !At<uint32_t>(slot, 0x10 + 4 * i)) {          // confirmed, or never numbered
            const bool last = !Shares(player) || (At<uint16_t>(p.data, kHead + 8) == player.confirmed && player.held < 255);
            const double took = now - p.sent - (Shares(player) ? player.held : 0);
            if (p.due && last && !p.second) {                      // not one that was confirmed with a later one
                if (took > player.wait) player.lost = now;
                Took(player, took);
            }
            return true;
        }
        if (!p.due) {
            // Sent before, by the engine itself: the confirmation can be for the first one, and would seem to take no time.
            const uint32_t number = At<uint32_t>(p.data, kHead + 8);
            p.second = number <= player.newest; player.newest = std::max(player.newest, number);
            g_count.messages++; p.due = p.sent + Next(player, 0, now);
        }
        if (now < p.due) return false;
        if (p.copies == kMost) return true;
        Send(p, i); g_count.again++; p.copies++;
        p.due = std::max(p.sent + Next(player, p.copies, now), now + 20);
        return false;
    };
    g_sent.erase(std::remove_if(g_sent.begin(), g_sent.end(), done), g_sent.end());
    for (int i = 1; i <= 8; i++) if (g_player[i].owed && now > g_player[i].owed + kHold) {
        Packet p = g_line[i];
        g_player[i].owed = 0;
        if (!p.size) continue;
        const uint32_t last = At<uint32_t>(net, 0x1DE4 + 4 * i);
        p.data[kHead + 1] = '+';
        memcpy(p.data + kHead + 4, &last, 4);
        const uint16_t check = Check(p.data, kSmall);
        memcpy(p.data + kHead + 2, &check, 2);
        Send(p, 0);
    }
}

bool Shares(int i) { return g_on && i >= 1 && i <= 8 && Shares(g_player[i]); }
bool Marked(int i) { return g_on && i >= 1 && i <= 8 && g_player[i].marks > 0; }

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
        if (number != missing && g_player[i].missing != missing) continue;             // the first time it is not needed
        memcpy(p.data + kHead + 4, &number, 4);
        Send(p, 0);
    }
    g_player[i].missing = missing;
}

double Trip(int at, size_t least) {
    double most = 0;
    for (int i = 1; i <= 8; i++) {
        std::vector<float> v = g_player[i].took;
        if (v.empty() && g_line[i].size && least == 1) return 0;
        if (v.size() < least) continue;
        std::sort(v.begin(), v.end());
        most = std::max<double>(most, v[v.size() * at / 100]);
    }
    return most;
}

void Forget() {
    if (g_count.messages) Tell();
    g_count = {};
    if (!g_on) return;
    Locked hold(g_lock);
    g_on = false;
}

} } // namespace
