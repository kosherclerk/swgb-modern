#pragma once
#include "../common/common.h"
namespace swgbm {
// Lines to type in (names, chat) drawn into the picture (inputline.cpp).
namespace InputLine {
void Install(HWND game);
bool OnTimer(UINT_PTR id);    // true: it was this one's
}
}
