#pragma once

#include <Arduino.h>

class Controller;

namespace WiFiRecovery {
void open(Controller *controller);
bool showing();
void tick(Controller *controller);
String qrContent(Controller *controller, bool hotspot);
} // namespace WiFiRecovery
