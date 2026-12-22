#include "DefaultUI.h"

#include "BaristaUI.h"
#include "EncoderControls.h"
#include "PressFeedback.h"
#include "SteamSwipe.h"
#include "WiFiRecovery.h"
#include "eez/actions.h"
#include <algorithm>
#include <display/core/Controller.h>
#include <display/drivers/common/Encoder.h>

// The control a click on this page would activate, as the EEZ object slot rather than
// a raw pointer: EEZ nulls the slot when it destroys a screen, so releasing after that
// cannot touch a freed object.
static lv_obj_t **encoderClickTarget(EncoderPage page, Controller *controller) {
    switch (page) {
    case EncoderPage::Standby:
        return &objects.touch_icon;
    case EncoderPage::BrewStatus:
        if (controller->getMode() != MODE_BREW) {
            return nullptr;
        }
        if (!controller->isActive())
            return nullptr;
        return objects.chart_view && !lv_obj_has_flag(objects.chart_view, LV_OBJ_FLAG_HIDDEN) ? &objects.pause_button_1
                                                                                              : &objects.pause_button;
    case EncoderPage::Water:
        return controller->getMode() == MODE_WATER ? &objects.water_start_button : nullptr;
    case EncoderPage::Grind:
        return controller->getMode() == MODE_GRIND ? &objects.grind_start_button : nullptr;
    default:
        return nullptr;
    }
}

bool DefaultUI::dialOwnsTouch() const { return dialGuardsTouch || encoderPinPressed(); }

void DefaultUI::updateEncoderControls() {
    static EncoderPress press;
    static EncoderFlush flush;
    static lv_obj_t **heldTarget = nullptr;
    static bool wasPressed = false;
    static bool clickAllowed = false;
    static int pressedView = 0;
    static uint32_t lastBlocked = 0;
    const auto input = readEncoder();
    const auto screen = static_cast<ScreensEnum>(eez_flow_get_current_screen());
    const bool wifi = WiFiRecovery::showing();
    // A switch press already in progress when a drag is cancelled must
    // not become a new click or hold-to-flush after debounce.
    static bool pressedDuringDrag = false;
    if (!input.raw && !input.pressed)
        pressedDuringDrag = false;
    else if (SteamSwipe::moving())
        pressedDuringDrag = true;
    const bool stable = !pressedDuringDrag && !SteamSwipe::moving() && targetScreen == screen && currentScreen == screen &&
                        !brewConfirmVisible && !wifi;
    const bool linkReady = controller->isReady() && controller->getClientController()->isConnected() &&
                           !controller->getSystemInfo().protocolMismatch && !controller->isErrorState();
    const bool ready = stable && linkReady;
    const bool idleBrew = ready && screen == SCREEN_ID_BREW_SCREEN && brewScreenState == BrewScreenState::Brew &&
                          controller->getMode() == MODE_BREW && !controller->isActive() && !BaristaUI::modal();

    // Pushing the touch surface and pressing the switch are one gesture. The
    // raw switch owns touch even during debounce. Consume the eventual touch
    // release as well, including if the switch is released first.
    const uint32_t now = millis();
    if (input.raw || input.pressed) {
        dialGuardsTouch = true;
        dialTouchTime = now;
    }
    if (dialGuardsTouch) {
        bool touching = false;
        for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p)) {
            if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER) {
                touching |= p->proc.state == LV_INDEV_STATE_PRESSED;
                lv_indev_wait_release(p);
            }
        }
        if (!touching && uint32_t(now - dialTouchTime) > 80)
            dialGuardsTouch = false;
    }
    if (!input.pressed && heldTarget) {
        setPressFeedback(*heldTarget, false);
        heldTarget = nullptr;
    }
    const bool edge = input.pressed && !wasPressed;
    wasPressed = input.pressed;
    if (edge) {
        clickAllowed = stable;
        pressedView = BaristaUI::generation();
    }
    if (!stable || pressedView != BaristaUI::generation())
        clickAllowed = false;

    // A flush pending warning is resolved by flushing. Never bypass an error
    // for water, the steam switch or another configured interlock.
    if (!idleBrew)
        lastBlocked = now;
    // Do not promote the last 30 ms of a press that began in a dialog or
    // before the transition to idle Brew into a fresh physical press.
    bool permit =
        idleBrew && edge && uint32_t(now - input.at) <= 150 && uint32_t(now - lastBlocked) > uint32_t(now - input.at) + 30;
    if (permit) {
        for (int t = 0; t < WARNING_TYPE_COUNT; ++t)
            if (t != WARNING_FLUSH && controller->getWarnings().isError(static_cast<WarningType>(t)))
                permit = false;
    }
    const bool keepRunning = linkReady && !brewConfirmVisible && !wifi && controller->getMode() == MODE_BREW &&
                             (targetScreen == SCREEN_ID_STATUS_SCREEN || targetScreen == SCREEN_ID_BREW_SCREEN) &&
                             controller->isBrewActive();
    const auto action = flush.update(input.pressed, input.live && !input.cancelled, permit, keepRunning);
    if (action == EncoderFlush::Action::End)
        controller->onFlushRelease();
    if (input.cancelled) {
        clickAllowed = false;
        press.reset();
        return;
    }
    const auto event = press.update(input.pressed, input.at, screen);
    if (action == EncoderFlush::Action::Begin) {
        clickAllowed = false;
        if (encoderPinPressed()) {
            controller->onFlush(true);
            // onFlush dispatches events synchronously and may take time.
            if (!encoderPinPressed())
                controller->onFlushRelease();
        }
        return;
    }
    if (flush.holding() || !stable)
        return;
    if (event == EncoderPress::Event::LongPress && clickAllowed && press.startScreen() != SCREEN_ID_BREW_SCREEN &&
        press.stayedOnScreen()) {
        controller->activateStandby();
        changeScreen(SCREEN_ID_STANDBY_SCREEN);
        return;
    }

    EncoderPage page = EncoderPage::Other;
    switch (screen) {
    case SCREEN_ID_STANDBY_SCREEN:
        page = EncoderPage::Standby;
        break;
    case SCREEN_ID_BREW_SCREEN:
        page = EncoderPage::Brew;
        break;
    case SCREEN_ID_STATUS_SCREEN:
        page = EncoderPage::BrewStatus;
        break;
    case SCREEN_ID_STEAM_SCREEN:
        page = EncoderPage::Steam;
        break;
    case SCREEN_ID_WATER_SCREEN:
        page = EncoderPage::Water;
        break;
    case SCREEN_ID_GRIND_SCREEN:
        page = EncoderPage::Grind;
        break;
    default:
        break;
    }
    const bool click = clickAllowed && event == EncoderPress::Event::Click;
    if (linkReady && screen == SCREEN_ID_NEW_PROFILE_SCREEN && (click || input.steps)) {
        controller->updateLastAction();
        if (click) {
            if (objects.select_profile_1 && !lv_obj_has_state(objects.select_profile_1, LV_STATE_DISABLED) &&
                !lv_obj_has_flag(objects.select_profile_1, LV_OBJ_FLAG_HIDDEN))
                onProfileSelect();
        } else {
            for (int i = 0; i < abs(input.steps); ++i)
                input.steps > 0 ? onNextProfile() : onPreviousProfile();
        }
        return;
    }
    if ((click || input.steps) && linkReady && BaristaUI::input(input.steps, click))
        return;
    if (BaristaUI::modal())
        return;
    if (input.pressed && !heldTarget && (page == EncoderPage::Standby || linkReady)) {
        heldTarget = encoderClickTarget(page, controller);
        if (heldTarget) {
            setPressFeedback(*heldTarget, true);
        }
    }
    if (click && page == EncoderPage::Standby) {
        action_on_wakeup(nullptr);
        return;
    }
    if (!linkReady) {
        return;
    }

    if (click) {
        switch (encoderClickAction(page)) {
        case EncoderAction::BrewDismiss:
            // Match both status-screen buttons: stop while running, or
            // acknowledge completion without accidentally starting another brew.
            if (controller->getMode() == MODE_BREW) {
                action_on_brew_cancel(nullptr);
            }
            break;
        case EncoderAction::WaterToggle:
            if (controller->getMode() == MODE_WATER) {
                action_on_simple_process_toggle(nullptr);
            }
            break;
        case EncoderAction::GrindToggle:
            if (controller->getMode() == MODE_GRIND) {
                action_on_grind_toggle(nullptr);
            }
            break;
        default:
            break;
        }
    }
    if (!input.steps) {
        return;
    }
    switch (encoderDialAction(page)) {
    case EncoderAction::Profile: {
        if (!idleBrew || !profileLoaded) {
            break;
        }
        String id;
        {
            // Unlike the preview list, this order does not move the selected item to the front.
            auto ids = profileManager->getFavoritedProfiles();
            const auto selected = controller->getSettings().getSelectedProfile();
            if (std::find(ids.begin(), ids.end(), selected) == ids.end()) {
                ids.insert(ids.begin(), selected);
            }
            int count = static_cast<int>(ids.size());
            if (!count) {
                break;
            }
            int index = 0;
            for (int i = 0; i < count; ++i)
                if (ids[i] == selected) {
                    index = i;
                }
            index = ((index + input.steps) % count + count) % count;
            id = ids[index];
        }
        profileManager->selectProfile(id);
        profileDirty = false;
        controller->updateLastAction();
        rerender = true;
        break;
    }
    case EncoderAction::Temperature:
        if ((page == EncoderPage::Steam && controller->getMode() != MODE_STEAM) ||
            (page == EncoderPage::Water && controller->getMode() != MODE_WATER)) {
            break;
        }
        for (int i = 0; i < abs(input.steps); ++i) {
            input.steps > 0 ? controller->raiseTemp() : controller->lowerTemp();
        }
        break;
    case EncoderAction::Weight:
        if (controller->getMode() != MODE_GRIND) {
            break;
        }
        controller->setTargetGrindVolume(constrain(controller->getSettings().getTargetGrindVolume() + input.steps * 0.5,
                                                   BREW_MIN_VOLUMETRIC, BREW_MAX_VOLUMETRIC));
        break;
    default:
        break;
    }
}
