#pragma once

#include "eez/screens.h"

class Controller;
class PluginManager;

// Called only by the LVGL task. The overlay belongs to the current EEZ screen.
namespace BaristaUI {
void observeScales(PluginManager *plugins);
void tick(Controller *controller, ScreensEnum screen, bool blocked, bool tuning);
bool modal();
bool canSwipe(bool up);
void drag(int offset);
bool swipe(bool up);
int generation();
bool input(int steps, bool click);
} // namespace BaristaUI
