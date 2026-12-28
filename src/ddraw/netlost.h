#pragma once
#include "../common/common.h"

namespace swgbm {

inline double Milliseconds() {
    static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1000.0 / q.QuadPart; }();
    LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart * f;
}

namespace NetLost {
    void Look(const uint8_t* net);                                 // called often while a network game runs
    void Ask(const uint8_t* net, int player);                      // for the next message of a player who is late
    bool Shares(int player);                                       // has this mod, and confirms messages with the next turn
    bool Marked(int player);                                       // the same after the first message: not sure yet, but very likely
    // ms until the farthest player confirms a message; 0: not known yet. at: of 100 messages the one at this place, the fastest first
    // least: as many messages have to be confirmed. With 1, by every player: one who hasn't may be the farthest.
    double Trip(int at, size_t least = 2);
    void Forget();                                                 // the game is over
}

} // namespace
