#include "SteamSwipe.h"
#include "BaristaUI.h"
#include "DefaultUI.h"
#include "WiFiRecovery.h"
#include <cstdlib>
#include <display/main.h>

namespace SteamSwipe {
namespace {
// Distances are logical pixels on the 480 px dial. Both the display driver
// and simulator report points in this coordinate system.
constexpr int tapSlop = 12;
constexpr int swipeDistance = 72;

lv_indev_t *touch = nullptr;
decltype(lv_indev_drv_t::read_cb) readTouch = nullptr;
bool enabled = false;
bool tracking = false;
bool moved = false;
bool pending = false;
bool up = false;
int generation = 0;
lv_point_t start = {};

// Filter the single pointer before LVGL dispatches events. LV_EVENT_GESTURE
// alone misses slow drags and does not suppress SHORT_CLICKED or CLICKED,
// especially when a swipe begins inside a button with gesture bubbling off.
void readPointer(lv_indev_drv_t *driver, lv_indev_data_t *data) {
    readTouch(driver, data);
    const bool down = data->state == LV_INDEV_STATE_PRESSED;
    if (!tracking) {
        if (down && enabled && touch->proc.state != LV_INDEV_STATE_PRESSED && !touch->proc.wait_until_release) {
            tracking = true;
            moved = false;
            generation = BaristaUI::generation();
            start = data->point;
        }
        return;
    }
    const int dx = data->point.x - start.x;
    const int dy = data->point.y - start.y;
    if (!moved && (abs(dx) > tapSlop || abs(dy) > tapSlop)) {
        moved = true;
        lv_indev_wait_release(touch);
    }
    if (!down) {
        tracking = false;
        if (moved && (dy >= swipeDistance || dy <= -swipeDistance) && abs(dy) * 5 >= abs(dx) * 7) {
            pending = true;
            up = dy < 0;
        }
    }
}
} // namespace

void tick(ScreensEnum screen, bool stable) {
    if (!touch) {
        for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p)) {
            if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER && p->driver->read_cb) {
                touch = p;
                readTouch = p->driver->read_cb;
                p->driver->read_cb = readPointer;
                break;
            }
        }
        if (!touch)
            return;
    }
    enabled = stable &&
              (screen == SCREEN_ID_BREW_SCREEN || screen == SCREEN_ID_STATUS_SCREEN || screen == SCREEN_ID_STEAM_SCREEN) &&
              !controller.getUI()->dialOwnsTouch() && !WiFiRecovery::showing();
    // Never reinterpret an old touch as a gesture on a new screen or after
    // the physical dial has claimed the same press.
    if (tracking && (!enabled || BaristaUI::generation() != generation)) {
        tracking = false;
        lv_indev_wait_release(touch);
    }
    // Change modes only outside the driver's read callback, after release.
    if (pending) {
        pending = false;
        if (enabled && BaristaUI::generation() == generation)
            BaristaUI::swipe(up);
    }
}
} // namespace SteamSwipe
