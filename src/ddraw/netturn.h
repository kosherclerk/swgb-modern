#pragma once
#include <cstdint>
namespace swgbm { namespace NetTurn {
// Network games: go on while the player is in another program, and, if wanted, shorter turns.
// loop: the game's message loop; length: where the host works out the length of a turn.
void Apply(uintptr_t loop, uintptr_t length);
} }
