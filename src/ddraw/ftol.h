#pragma once
#include <cstdint>

namespace swgbm {
// The engine's _ftol (its C runtime's, the same in all three programs): st(0) cut to a
// whole number in edx:eax. It sets the processor's rounding mode for one instruction and
// puts it back, and each change makes the processor wait. In a large battle that is 5 to
// 7% of the engine's time. fisttp (SSE3) cuts by itself, with the same result for every
// value, also for those too large (tools/test/ftol.cpp compares the two).
inline const uint8_t kFtol[39] = {
    0x55, 0x8B, 0xEC, 0x83, 0xC4, 0xF4,         // push ebp; mov ebp,esp; add esp,-12
    0x9B, 0xD9, 0x7D, 0xFE,                     // fstcw [ebp-2]
    0x9B, 0x66, 0x8B, 0x45, 0xFE, 0x80, 0xCC, 0x0C, 0x66, 0x89, 0x45, 0xFC,   // or ah,0Ch: cut
    0xD9, 0x6D, 0xFC, 0xDF, 0x7D, 0xF4, 0xD9, 0x6D, 0xFE,                     // fldcw; fistp qword; fldcw
    0x8B, 0x45, 0xF4, 0x8B, 0x55, 0xF8, 0xC9, 0xC3};
inline const uint8_t kFastFtol[] = {
    0x83, 0xEC, 0x08,                           // sub esp,8
    0xDD, 0x0C, 0x24,                           // fisttp qword [esp]
    0x58, 0x5A, 0xC3};                          // pop eax; pop edx; ret
}
