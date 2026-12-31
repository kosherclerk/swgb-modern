#pragma once
#include <cstdint>
namespace swgbm { namespace Camera {
// How much of the map is seen ([Zoom] Camera), and the same view for all players of a network game (CameraForAll).
// How many game pixels of battlefield a screen size shows; 0: not a size for this.
int Area(int w, int h);
int Wanted();                       // Area() of the player's own setting; 0: no limit
// send: the engine's function that sends a chat line; show: the one that puts a line on the screen.
// ef: this is Expanding Fronts, whose panel has another height.
void Apply(uintptr_t send, uintptr_t show, bool ef = false);
// Called on every screen update. battlefield: is it on the screen? editor: or the scenario editor?
void Look(const uint8_t* game, bool battlefield, bool editor);
} }
