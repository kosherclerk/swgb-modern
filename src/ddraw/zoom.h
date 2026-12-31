#pragma once
#include "renderer.h"

namespace swgbm {

// Mouse-wheel zoom ([Zoom] Enabled, MaxOut, MaxIn).
//
// The engine draws its battlefield at a fixed scale, so zooming out needs a
// larger battlefield: with zoom on, the game runs at an internal size whose
// battlefield is the display's battlefield divided by the maximum zoom-out,
// while the command panel is laid out at the display width in the bottom-left
// corner. The renderer shows two parts of that frame: the battlefield, cropped
// around its centre (where the engine keeps the camera) and scaled to the
// current zoom, and the panel 1:1 below it. Mouse positions are mapped the same
// way (window.cpp), with the screen edges mapped to the internal edges so
// edge-scrolling keeps working. The wheel moves the zoom between MaxOut and
// MaxIn in StepPct steps, animated; with SnapAt100 it rests at 100% and at Start
// on the way through. Start is the zoom in the first battle: with the picture
// scaled up (1920x1080 on a 4K screen) and Start=50, the interface is large and
// the battlefield as detailed as at 3840x2160. The zoomed battlefield is drawn with a pixel-art filter (crisp
// texels, 1-pixel anti-aliased edges) at every zoom, so sharpness does not
// change while zooming.
namespace Zoom {
void Init();
// Expanding Fronts with its own resolution patch: its picture can't be made larger,
// but the wheel can zoom in. Wait() at start; Adopt() once a battle shows the size
// of the picture and of its battlefield.
void Wait();
// Also with the zoom turned off, for the limit below: then nothing changes until there is one.
bool Waiting();
bool Adopted();
void Adopt(int w, int h, int battlefieldH);
// How much of the map is seen, see camera.cpp: no more than `area` game pixels of the
// battlefield are shown, and the player may zoom out exactly that far. 0: no limit. The view
// starts there. In a menu it goes to 100%: with hideRest (network games), the rest of the
// battlefield is black then, so that nobody gets to see more by opening a menu.
void SetLimit(int area, bool hideRest);
bool HidesRest();
bool On();
int DisplayW();
int DisplayH();
int InternalW();     // the size the game runs at (== display size when off)
int InternalH();
// What the game's picture is: a battle; a full-screen panel (technology tree, loading
// screens), shown whole; or a page of the display's size in the top left corner (Save
// Game, see PanelSetupHook in patches.cpp), of which only that corner is shown.
enum class Picture { Battle, Whole, Corner };
void SetPicture(Picture p);
bool Splits(int w, int h);   // is a w x h frame shown in two parts, battlefield and panel?
bool Crops(int w, int h);    // is a part of it left out (a battle or a corner)?
int PanelH();        // bottom panel rows (same in both)
// current zoom (1 = original scale, < 1 zoomed out); animated towards the target
float Current();
// A menu or dialog is over the battlefield: the wheel does nothing and the view
// goes to 100%, or its buttons could end up behind the panel. Closing it brings
// the player's zoom back. keepView: only the wheel is off (the chat line).
void SetMenu(bool open, bool keepView);
// Between a menu and the window it opens, the game shows the bare battlefield for a
// picture or two. The view would start to go back and turn around, so it waits a
// quarter of a second after a menu. Called often; true when the view starts to go
// back. now: without the wait, the player zooms.
bool AfterMenu(bool now = false);
// wheel: +1 per notch towards zooming in, -1 out; returns true if consumed
bool OnWheel(int notches);
// The same from the keyboard ([Zoom] KeyIn, KeyOut, KeyReset), only on the open battlefield;
// true if the key was one of them.
bool OnKey(UINT vk);
// advance the animation; true while it is still moving
bool Animate();
bool Animating();
double LastChange();   // QPC seconds of the last zoom change (indicator)
// game frame <-> display coordinates (display = the DisplayW x DisplayH image)
void GameToDisplay(float gx, float gy, float& dx, float& dy);
void DisplayToGame(float dx, float dy, int& gx, int& gy);
// The part of the internal battlefield the game has to draw: all of it while the
// zoom moves, only what is shown once it has come to rest. Drawn(): the picture
// on the screen has this part, the zoom may go that far.
RECT Needed();
void Drawn(const RECT& part);
void Latch();                      // the presenter took that picture
// source rectangle of the battlefield for the current zoom (game pixels)
void BattlefieldSource(float& x, float& y, float& w, float& h);
// the two regions (battlefield, panel) for a viewport showing the display image
void Regions(const Viewport& vp, int frameW, int frameH, Filter filter, std::vector<Region>& out);
} // namespace Zoom

} // namespace swgbm
