#pragma once
#include "../common/common.h"

namespace swgbm {
class DDSurface;

// A menu or window over the zoomed battlefield (objectives, diplomacy, game menu).
//
// The game draws it into the same picture as the battlefield, so it would be zoomed along, and
// a large one would not fit on the screen. So it is taken out of that picture: the battlefield
// keeps the player's view, and the presenter shows the window at its normal size on top
// (Frame::dialog). See dialoglayer.cpp for how.
//
// It also keeps a network game's battlefield moving behind a window and while the player is in
// another program. The original goes on with the game there, but draws nothing of it.
namespace DialogLayer {
struct Places {
    uintptr_t screenPaint, panelPaint;     // paint() of the battle's screen, and that of all other panels
    uintptr_t viewActive[2];               // the two calls that ask if the map view may be drawn
    uintptr_t focus, onPaint;              // in the window procedure, WM_PAINT: the calls of GetFocus and of the paint routine
};
void Apply(const Places& at, uintptr_t panels, uintptr_t game);
void Look();                               // game's thread: tells Zoom where the window is now
void Forget();                             // another screen than the battle is shown
// For a whole picture that is copied to the screen, all under State().lock. Ready: does it have
// a window? Take: puts that (and the pointer) aside, so that `s` has only the battlefield.
// PutBack: as it was. None: there is no window in the picture.
bool Ready(DDSurface* s);
void Take(DDSurface* s, bool patched);     // patched: TextOverlay::Prepare has found texts
void PutBack(DDSurface* s);
}
} // namespace swgbm
