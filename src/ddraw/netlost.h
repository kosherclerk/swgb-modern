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
    // ms until the farthest player confirms a message; 0: not known yet. at: of 100 messages the one at this place, the fastest first
    double Trip(int at);
    void Forget();                                                 // the game is over
}

} // namespace
