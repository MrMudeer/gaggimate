#pragma once

#include "eez/screens.h"

// Routes pointer input for Menu ↔ Brew ↔ Steam and post-shot steaming.
namespace SteamSwipe {
bool moving();
// True only on the frame that changes screen, after the dial has handled input.
bool tick(ScreensEnum screen, bool stable);
} // namespace SteamSwipe
