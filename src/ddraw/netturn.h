#pragma once
#include <cstdint>
namespace swgbm { namespace NetTurn {
// Network games: go on while the player is in another program, and, if wanted, shorter turns.
// loop: the game's message loop; calc: where the host works out the length of a turn; end: where a turn ends.
void Apply(uintptr_t loop, uintptr_t calc, uintptr_t end);
} }
