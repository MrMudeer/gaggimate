#pragma once

#include "Faces.h"

namespace Dial::Motion {
// LVGL task only. A drag previews two frozen models. A tap or dial
// selection uses the rendered frame on either side of the EEZ change.
void drag(lv_event_t *event, View from, View to, const Model &current, const Model &next, Controls &controls, int offset);
void endDrag(View landed = View::None);
void visit(View page);
bool playing();
} // namespace Dial::Motion
