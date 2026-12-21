#pragma once
#include "../common/common.h"
namespace swgbm { namespace Patches {
void Apply(GameExe exe);
bool OnBattlefield();  // the battlefield is on top, no menu or dialog over it
void TrackScreen();    // at every screen copy: which kind of screen is shown (for zoom)
void TraceCamera();   // at every screen copy ([Debug] CameraTrace)
} }
