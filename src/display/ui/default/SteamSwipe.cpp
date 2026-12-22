#include "SteamSwipe.h"
#include "BaristaUI.h"
#include "DefaultUI.h"
#include "WiFiRecovery.h"
#include "dial/Motion.h"
#include "dial/Swipe.h"
#include <display/main.h>

namespace SteamSwipe {
namespace {
lv_indev_t *touch = nullptr;
decltype(lv_indev_drv_t::read_cb) readTouch = nullptr;
Dial::Swipe gesture;
bool brewPage = false, enableUp = false, enableDown = false;
int generation = 0;

// Capture movement before LVGL can produce a CLICKED on the button under
// the finger. Drawing, mode changes and settings stay outside the driver.
void readPointer(lv_indev_drv_t *driver, lv_indev_data_t *data) {
    readTouch(driver, data);
    const bool down = data->state == LV_INDEV_STATE_PRESSED;
    if (gesture.settling) {
        if (down)
            lv_indev_wait_release(touch);
        return;
    }
    if (!gesture.tracking) {
        if (down && (enableUp || enableDown) && touch->proc.state != LV_INDEV_STATE_PRESSED && !touch->proc.wait_until_release) {
            const bool up = brewPage ? !Dial::Swipe::fromTop(data->point.y) : enableUp;
            if (!(up ? enableUp : enableDown))
                return;
            gesture.begin(data->point.x, data->point.y, up, millis());
            generation = BaristaUI::generation();
        }
        return;
    }
    gesture.sample(data->point.x, data->point.y, down, millis());
    if (gesture.moved)
        lv_indev_wait_release(touch);
}
} // namespace

bool moving() { return gesture.moving() || Dial::Motion::playing(); }

bool tick(ScreensEnum screen, bool stable) {
    if (!touch) {
        for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p)) {
            if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER && p->driver->read_cb) {
                touch = p;
                readTouch = p->driver->read_cb;
                p->driver->read_cb = readPointer;
                if (p->driver->read_timer)
                    lv_timer_set_period(p->driver->read_timer, 12);
                break;
            }
        }
        if (!touch)
            return false;
    }
    stable = stable && !Dial::Motion::playing();
    brewPage = screen == SCREEN_ID_BREW_SCREEN;
    enableUp = stable && (brewPage || screen == SCREEN_ID_STATUS_SCREEN || screen == SCREEN_ID_MENU_SCREEN_NEW) &&
               BaristaUI::canSwipe(true);
    enableDown = stable && (brewPage || screen == SCREEN_ID_STEAM_SCREEN) && BaristaUI::canSwipe(false);
    if (!gesture.tracking && !gesture.settling)
        return false;
    // Physical press, warning, disconnection, new process or another screen:
    // abandon this touch completely instead of applying it to the new state.
    const bool up = gesture.direction < 0;
    if (!(up ? enableUp : enableDown) || generation != BaristaUI::generation()) {
        if (gesture.tracking)
            lv_indev_wait_release(touch);
        gesture = {};
        BaristaUI::drag(0);
        return false;
    }
    if (!gesture.moved)
        return false;
    const uint32_t now = millis();
    BaristaUI::drag(gesture.position(now));
    if (!gesture.finished(now))
        return false;
    const bool commit = gesture.commit;
    gesture = {};
    if (commit && BaristaUI::swipe(up))
        return true;
    BaristaUI::drag(0);
    return false;
}
} // namespace SteamSwipe
