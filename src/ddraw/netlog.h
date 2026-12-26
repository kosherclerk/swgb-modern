#pragma once
#include <cstdint>
namespace swgbm { namespace NetLog {
// Is a battle with other people running? game: the engine's game object.
bool NetworkGame(const uint8_t* game);
// Notes who draws random numbers in a network game. game: the engine's pointer
// to the game; rand: its random function.
void Apply(uintptr_t game, uintptr_t rand);
// Notes in the log how a network game goes. Called on every screen update; only reads.
// battlefield: is it on the screen? While players gather for a second game, the world
// of the first one still exists and stands still.
void Watch(const uint8_t* game, bool battlefield);
} }
