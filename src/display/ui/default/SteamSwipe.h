#pragma once

#include "eez/screens.h"

namespace SteamSwipe {
// Called on the LVGL task, after the physical dial handles its input.
void tick(ScreensEnum screen, bool stable);
} // namespace SteamSwipe
