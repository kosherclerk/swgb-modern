#pragma once
#include "../common/common.h"
#include <vector>
#include <string>

namespace swgbm {
class DDSurface;

// Interface text in its own layer: HD text ([Enhancements] HDText) and text
// over the zoomed battlefield (mouse-wheel zoom).
//
// The game draws all interface text with GDI into its back buffer, which it
// then copies 1:1 to the screen. Each text draw is captured as it happens (the
// pixels it wrote, the pixels underneath, and the lines GDI drew: string,
// position, character advances, font, colour). On the way to the screen those
// pixels are put back to the background, and the presenter draws the texts in
// an overlay at the output resolution instead:
//   - HD text: redrawn with the same font scaled to the output resolution,
//     anti-aliased, at the same place (sharp text at any screen size);
//   - zoom without HD text: the game's own pixels, unscaled, anchored to the
//     nearest corner or edge of the visible battlefield, so zooming does not
//     crop or scale them.
// A text lives while the game's buffer still holds the pixels drawn for it;
// when the game erases or overdraws it, it disappears (pixels drawn over it -
// a cursor, a menu - hide that part of it). The overlay also shows the zoom
// level for a moment after it changes.
namespace TextOverlay {

struct Line {                 // one ExtTextOut call (surface coordinates)
    int x = 0, y = 0;
    UINT opts = 0;
    RECT clip = {};           // valid with ETO_CLIPPED
    std::wstring text;        // characters, or glyph indices with ETO_GLYPH_INDEX
    std::vector<int> adv;     // advance of every character (game pixels)
};
struct Draw {                 // one TextOut / DrawText call
    LOGFONTW font = {};
    UINT align = 0;           // GetTextAlign of the DC
    int charExtra = 0;
    int ink = 0;              // palette index of the text's pixels
    uint32_t blend = 0;       // 0xFF000000 | RGB: shown in this colour instead (a text fading in)
    RECT box = {};            // the darkened box it stands in, if that is drawn here (see SetBox)
    std::vector<Line> lines;
};

void Configure(bool hd);
// A window over the zoomed battlefield, which is shown at its normal size (dialoglayer.h): where
// it is in the game's picture, before Prepare. Its texts go with it.
void SetDialog(const RECT& r);
// With such a window, the pointer is drawn here, because it can be over both.
struct Pointer {
    int w = 0, h = 0;
    std::vector<uint8_t> px, on;     // palette numbers, and 1 where it is
    float x = 0, y = 0;              // on the display
};
void SetPointer(Pointer&& p);
bool Wanted(const DDSurface* s);   // record text drawn into this surface?
// text drawn into surface s; before/after = the box's pixels around the call,
// mask = 1 for its letters
void Record(DDSurface* s, int x, int y, int w, int h, const uint8_t* before, const uint8_t* after, const uint8_t* mask, Draw&& d);
// The texts drawn from now on stand in this darkened box (empty: in none). The
// game's own was left out: it is drawn with them, wherever they are shown.
void SetBox(const RECT& box);
void Forget(const DDSurface* s);   // the surface is being destroyed
// The game is about to draw the battlefield `all`, but only inside `part` (zoom).
// Around it, the texts of the last picture are taken off here, as the game does
// inside: it draws those that are still wanted again in every picture.
void Wipe(DDSurface* s, const RECT& all, const RECT& part);
// 1:1 copy src(s) -> dst(d) between surfaces: texts move along. Begin before
// the copy, End after it.
bool TransferBegin(const DDSurface* src, DDSurface* dst, const RECT& d, const RECT& s, bool keyed, int keyLo, int keyHi);
void TransferEnd(DDSurface* dst);
// the picture inside d is about to be replaced by the one at d - (dx, dy) of
// the same surface (scrolling in place): texts move along. Before the copy.
void Shift(const DDSurface* s, const RECT& d, int dx, int dy);
// Screen blit src(s) -> primary(d), 1:1. Prepare decides which texts are
// visible; Patch returns the source row to copy for display row y (texts
// replaced by their background), or the row itself. The rectangles may be
// enlarged to the whole screen when texts outside them changed.
bool Prepare(const DDSurface* src, RECT& d, RECT& s, int primaryW, int primaryH);
const uint8_t* Patch(int dy, const uint8_t* row, int dx0, int w, bool noDialog = false);   // noDialog: leaves the window's texts out
// presenter, with the frame snapshot (same lock): the texts of that frame
void Latch();
// presenter: (re)draw the overlay (cw x ch, premultiplied BGRA) covering the
// whole frame; returns false when nothing changed; y0..y1 = changed rows
bool Build(std::vector<uint32_t>& px, int cw, int ch, int frameW, int frameH, const uint32_t* palette, int& y0, int& y1, std::vector<std::pair<int, int>>& spans, bool& any);
int Shown(RECT* out, int max);   // boxes of the visible texts (tests); without out, their number
} // namespace TextOverlay

} // namespace swgbm
