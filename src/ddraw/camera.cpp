// The same view of the map for everybody.
//
// The game shows as much of the map as its picture has pixels: with 3840x2160 almost ten times
// as much as with 1366x768. Neither the original nor Expanding Fronts has a rule for that ("Auto"
// in EF is just the size of the monitor). [Zoom] Camera=1366x768 is one: this player sees as much
// of the map as a player with that screen, on any monitor and at any size of the interface, in
// every kind of game (the scenario editor always shows all it can). The same number of pixels,
// not the same rectangle, because screens have different shapes. Zoom::SetLimit does the rest.
//
// In a network game, the player who creates it can give the same view to all who have this mod
// ([Zoom] CameraForAll). That goes through the game's chat, because it works in every version of
// the game, with or without the mod, and everybody can read what was agreed on:
//   the host, to all          "Same camera for all players: 1366x768 (SWGB Modern)"
//   each mod, to the host     "Same camera is set (SWGB Modern)", which the host's mod doesn't show
//   the host, to all          who has not answered
// A chat line is not a part of the simulation: the worlds stay the same.
//
//   net   +18h the chat   +1Ch host   +10E0h own number   +12CCh names, 80h bytes each   +12DCh the highest number
//         +200Ch number of the host (it comes with the list of players, 0x434802; 0x4379D9 when the host has left)
//   send(net; number of the sender, for each number 'Y' or 'N', text)      0x438140 in Clone Campaigns
//   show(chat; name, text, number, 0, 0)                                   0x42D5E0
#include "camera.h"
#include "hook.h"
#include "netlog.h"
#include "zoom.h"
#include "../common/common.h"
#include <algorithm>

namespace swgbm { namespace Camera {
namespace {
const char kRule[] = "Same camera for all players: %dx%d (SWGB Modern)", kAnswer[] = "Same camera is set (SWGB Modern)";

typedef int(__fastcall* SendFn)(uint8_t* net, void* edx, uint32_t from, const char* to, const char* text);
typedef int(__fastcall* ShowFn)(uint8_t* chat, void* edx, const char* name, const char* text, uint32_t from, int, int);
SendFn g_send = nullptr;
bool g_ef = false;
ShowFn g_show = nullptr;

struct { int w = 0, h = 0; } g_own;
struct Match {
    const uint8_t* world = nullptr;
    DWORD begun = 0;
    bool told = false, asked = false;            // the rule was sent; who has not answered was said
    uint32_t host = 0;                           // the number of the host. Anybody can type the line
    bool ruled = false;                          // the host's rule counts here
    uint32_t answer = 0;                         // the player to send ours to
    bool has[9] = {};                            // answered
} g_match;

void Say(uint8_t* net, const char* text, uint32_t only = 0) {
    char to[10];
    memset(to, 'N', sizeof(to));
    for (uint32_t i = 1; i <= 8; i++) if (!only || i == only) to[i] = 'Y';
    g_send(net, nullptr, At<uint32_t>(net, 0x10E0), to, text);
}

// in a network game
void Limit(int w, int h, const char* whose) {
    LOG("camera: like a screen of %dx%d, %s", w, h, whose);
    Zoom::SetLimit(Area(w, h), true);
}

// Without the key: up to 2.1.6, Camera was a rule for all.
bool ForAll() {
    static const bool all = Wanted() && CfgBool("Zoom", "CameraForAll", true);
    return all;
}

int __fastcall ShowHook(uint8_t* chat, void* edx, const char* name, const char* text, uint32_t from, int a, int b) {
    int w = 0, h = 0, end = 0;
    // Only while a match is running: what somebody types in the room beforehand sets nothing.
    if (g_match.world && text && from >= 1 && from <= 8) {
        if (!strcmp(text, kAnswer)) {
            g_match.has[from] = true;
            LOG("camera: player %u has it too", from);
            if (g_match.told) return 1;          // the host says it in one line for all
        }
        // from the others only right after the start, before anybody can be surprised by it
        else if (!g_match.told && from == g_match.host && GetTickCount() - g_match.begun < 60000 && sscanf(text, "Same camera for all players: %dx%d (SWGB Modern)%n", &w, &h, &end) == 2 && end == (int)strlen(text) && Area(w, h)) {
            Limit(w, h, "as the player who created the game wants it");
            g_match.ruled = true;
            g_match.answer = from;
        }
    }
    return g_show(chat, edx, name, text, from, a, b);
}
} // namespace

int Area(int w, int h) {
    if (w < 1024 || h < 720 || w > 7680 || h > 4320) return 0;
    // the panel has 250 lines, but only 200 at 1024x768, and in Expanding Fronts with its own
    // resolution patch at every size below 1024 lines
    return w * (h - (h < 1024 && (w < 1280 || g_ef) ? 200 : 250));
}

int Wanted() {
    static const int area = [] {
        const std::string s = CfgStr("Zoom", "Camera", "");
        if (sscanf(s.c_str(), "%dx%d", &g_own.w, &g_own.h) != 2) return 0;
        const int a = Area(g_own.w, g_own.h);
        if (!a) LOG("camera: %s is not a size for this", s.c_str());
        return a;
    }();
    return area;
}

void Apply(uintptr_t send, uintptr_t show, bool ef) {
    g_ef = ef;
    // sub esp,118h; xor eax,eax; push ebx, and mov eax,1404h (the stack it needs)
    static const uint8_t sendIs[] = {0x81, 0xEC, 0x18, 0x01, 0, 0, 0x33, 0xC0, 0x53}, showIs[] = {0xB8, 0x04, 0x14, 0, 0};
    Wanted();
    if (!PatchCheck(send, sendIs, sizeof(sendIs))) { LOG("camera: chat not recognised"); Patched("same camera for all", false); return; }
    g_show = (ShowFn)HookFunction(show, showIs, sizeof(showIs), (void*)&ShowHook);
    if (Patched("same camera for all", g_show)) g_send = (SendFn)send;
    LOG("camera: %s%s", !Wanted() ? "as large as the screen" : ForAll() ? "limited, in network games for all" : "limited", g_show ? "" : ", chat not recognised");
}

void Look(const uint8_t* game, bool battlefield, bool editor) {
    Match& m = g_match;
    const uint8_t* world = At<const uint8_t*>(game, 0x420);
    if (m.world && world != m.world) m = {};
    if (!world || !NetLog::NetworkGame(game)) {
        // The limit of a network game stays when the others have left. "Only the picture" leaves
        // the game as it is, except where the players have to be equal.
        if (!m.world) Zoom::SetLimit(editor || PictureOnly() ? 0 : Wanted(), false);
        return;
    }
    uint8_t* net = At<uint8_t*>(game, 0x1B4);
    const bool host = At<uint32_t>(net, 0x1C) != 0;
    m.host = At<uint32_t>(net, 0x200C);
    const DWORD now = GetTickCount();
    if (!m.world) {
        if (!battlefield) return;
        m.world = world; m.begun = now;
        if (Wanted()) Limit(g_own.w, g_own.h, "the player's own setting");
    }
    if (!g_send) return;
    if (m.answer) { const uint32_t to = m.answer; m.answer = 0; Say(net, kAnswer, to); }
    // The others need a moment until their battle is there too: a chat line before that is lost.
    if (host && ForAll() && !m.told && !m.ruled && now - m.begun > 4000) {
        m.told = true;
        char s[96];
        snprintf(s, sizeof(s), kRule, g_own.w, g_own.h);
        Say(net, s);
    }
    if (m.told && !m.asked && now - m.begun > 14000) {
        m.asked = true;
        std::string who, numbers;                    // no names in the log
        for (uint32_t i = 1; i <= 8; i++) {
            if (i == At<uint32_t>(net, 0x10E0) || At<uint32_t>(net, 0x1FB8 + 4 * i) != 2 || m.has[i]) continue;
            char name[0x81] = {};
            memcpy(name, At<const uint8_t*>(net, 0x12CC) + i * 0x80, 0x80);
            who += (who.empty() ? "" : ", ") + std::string(name).substr(0, 24);
            numbers += " " + std::to_string(i);
        }
        const std::string s = who.empty() ? "All players have the same camera (SWGB Modern)" : "Camera not checked, no SWGB Modern: " + who;
        LOG("camera: %s%s", who.empty() ? "all players have it" : "not checked, no answer from player", numbers.c_str());
        Say(net, s.substr(0, 240).c_str());
    }
}
} } // namespace
