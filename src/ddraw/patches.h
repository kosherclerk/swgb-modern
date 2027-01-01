#pragma once
#include "../common/common.h"
namespace swgbm { namespace Patches {
void Apply(GameExe exe);
void Started(GameExe exe);          // the first call of DirectDraw: Expanding Fronts has made its changes by now
void SetDisplayRate(int hz);   // pictures shown per second (monitor or limiter)
void KeepMenuPause();  // called when the game is in front again: the open menu keeps the battle paused
void WatchJoin(HWND hwnd);   // now and then: a player does not wait for a room for ever
bool OnBattlefield();  // the battlefield is on top, no menu or dialog over it
bool Playing();        // ... and the game is not paused (true as well if we cannot tell)
void TrackScreen();    // at every screen copy: which kind of screen is shown (for zoom)
bool ShownPart(RECT& part);   // the game draws only this part of the battlefield (zoom); false: all of it
void BeforePicture(); // a whole picture is about to be copied to the screen
void PictureCopied(); // ... and was, with the surfaces still locked
void PictureShown(void (*show)());   // show() hands the finished picture to the presenter and waits until it was taken
void TraceCamera();   // at every screen copy ([Debug] CameraTrace)
void TraceShown();    // at every picture taken for the screen, with the surfaces locked
} }
