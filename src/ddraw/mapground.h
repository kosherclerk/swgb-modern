#pragma once
#include <cstdint>
namespace swgbm { namespace MapGround {
// Every PC makes the same random map for a network game. game: where the pointer to the game is;
// rule: puts the ground under a building; make: the map maker; seen: what a player sees of a tile.
void Apply(uintptr_t game, uintptr_t rule, uintptr_t make, uintptr_t seen);
} }
