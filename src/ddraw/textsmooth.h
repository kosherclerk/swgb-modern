#pragma once
#include "textoverlay.h"

namespace swgbm {
// Alternative text rendering ([Enhancements] AltText): smoothed letters mixed
// straight into the game's own picture, at the game's resolution and with the
// game's letter positions. From then on they are ordinary pixels of it: what
// the game scrolls, darkens, covers or erases needs no tracking.
namespace TextSmooth {
// The text of d, to be drawn in ink d.ink into the box x, y, w, h of surface s.
//   now     the box before the draw; changed to the picture under the text where
//           this same text was still there from the last time
//   letters the pixels of the game's own letters
//   after   the box with the text; cover = how much of each pixel is letter
void Compose(DDSurface* s, int x, int y, int w, int h, std::vector<uint8_t>& now, const std::vector<uint8_t>& letters,
             const TextOverlay::Draw& d, std::vector<uint8_t>& after, std::vector<uint8_t>& cover);
void Forget(const DDSurface* s);   // the surface is being destroyed
}
} // namespace swgbm
