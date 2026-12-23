#pragma once
#include "../common/common.h"
namespace swgbm { namespace Patches {
void Apply(GameExe exe);
void SetDisplayRate(int hz);   // pictures shown per second (monitor or limiter)
bool OnBattlefield();  // the battlefield is on top, no menu or dialog over it
bool Playing();        // ... and the game is not paused (true as well if we cannot tell)
void TrackScreen();    // at every screen copy: which kind of screen is shown (for zoom)
void BeforePicture(); // a whole picture is about to be copied to the screen
void PictureCopied(); // ... and was, with the surfaces still locked
void TraceCamera();   // at every screen copy ([Debug] CameraTrace)
} }
