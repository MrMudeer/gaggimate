#pragma once

#include "eez/screens.h"

class Controller;

namespace StandbyClock {
// Run on the display task after EEZ has applied the current standby status.
void tick(Controller *controller, ScreensEnum screen);
} // namespace StandbyClock
