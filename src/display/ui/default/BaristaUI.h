#pragma once

#include "eez/screens.h"

class Controller;

// Called only by the LVGL task. The overlay belongs to the current EEZ screen.
namespace BaristaUI {
void tick(Controller *controller, ScreensEnum screen, bool chart, bool blocked);
bool modal();
bool swipe(bool up);
int generation();
bool input(int steps, bool click);
} // namespace BaristaUI
