#pragma once
#include <cstdint>
namespace swgbm { namespace NetFix {
// [Fixes] FastNetworkCheck=1: no 2-3 s freeze on the way back to the main menu.
void Install();
// Notes DirectPlay's errors in the log. report: the engine's function that all of them go to, with a name.
void NoteErrors(uintptr_t report);
} }
