#pragma once
#include <cstdint>
namespace swgbm { namespace NetTurn {
// Are the turns of the network game that runs now short ones? Then the game must not wait for the screen.
bool Short();
// Network games: go on while the player is in another program, and, if wanted, shorter turns.
// loop: the game's message loop; calc: where the host works out the length of a turn; end: where a turn ends.
void GoOn(uintptr_t loop);             // only the first, for Expanding Fronts: it has short turns of its own
void Apply(uintptr_t loop, uintptr_t calc, uintptr_t end);
} }
