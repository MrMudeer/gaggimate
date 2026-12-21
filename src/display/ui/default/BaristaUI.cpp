#include "BaristaUI.h"
#include "DefaultUI.h"
#include "WiFiRecovery.h"
#include "eez/actions.h"
#include <display/core/Controller.h>
#include <display/core/process/BrewProcess.h>
#include <display/plugins/BLEScalePlugin.h>
#include <display/plugins/Barista.h>

namespace BaristaUI {
namespace {
enum class View { None, Brew, Running, Finished, Steam, Setup, Review, Picker, Milk, Recap };
enum Key {
    NoKey, Setup, Wifi, Steam, Rate, Dismiss, Stars, Bean, Basket, Keep, Save, Back,
    Prev, Next, Choose, Clock, Reset, Done, Pair, Skip, Undo, One, Two, Three, Four, Five, KeyCount
};
constexpr uint32_t ink = 0x101616, slate = 0x26302e, pale = 0xd2ded8, mint = 0xa8eac8, amber = 0xffcc8b;
struct Widget {
    lv_obj_t *box = nullptr;
    lv_obj_t *label = nullptr;
};

// Every object is a child of the EEZ screen. LVGL destroys the whole tree
// on navigation, so invalidate the handles on LV_EVENT_DELETE.
Controller *machine;
View view = View::None;
View painted = View::None;
int epoch = 0;
Key focus = NoKey;
bool chartMode = false;
lv_obj_t *layer = nullptr;
Widget keys[KeyCount];
lv_obj_t *badge = nullptr, *hint = nullptr, *clockLabel = nullptr;
uint32_t lastRefresh = 0;
bool dirty = true;
bool error = false;
bool setup = false, remember = false, choosingBean = false;
BaristaChoice draft;
std::vector<BaristaItem> choices;
int indexInList = 0;
uint32_t steamShot = 0, pinnedShot = 0;
bool linkedSteam = false;
bool timing = false;
uint32_t elapsed = 0, since = 0;
String measured;
bool returnToResult = false;
bool recap = false;
int lastBattery = -3;

void act(Key k);
int wrap(int v, int count) { return (v % count + count) % count; }

void selectView(View next, Key key = NoKey) {
    if (next != view) {
        ++epoch;
        view = next;
        error = false;
    }
    focus = key;
    dirty = true;
}

void text(lv_obj_t *obj, const String &value) {
    if (obj && strcmp(lv_label_get_text(obj), value.c_str()) != 0)
        lv_label_set_text(obj, value.c_str());
}

lv_obj_t *label(lv_obj_t *parent, const char *value, int x, int y, int width, const lv_font_t *font, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, width);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_height(l, lv_font_get_line_height(font) + 3);
    lv_label_set_text(l, value);
    lv_obj_align(l, LV_ALIGN_CENTER, x, y);
    return l;
}

void onClick(lv_event_t *e) {
    if (painted != view || machine->getUI()->dialOwnsTouch() || machine->getUI()->isBrewConfirmVisible() ||
        WiFiRecovery::showing() || !machine->isReady() || !machine->getClientController()->isConnected())
        return;
    act(static_cast<Key>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))));
}

void button(Key key, const char *value, int x, int y, int w, int h = 50, uint32_t bg = slate, uint32_t fg = pale) {
    auto *obj = lv_btn_create(layer);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_size(obj, w, h);
    lv_obj_align(obj, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_radius(obj, h / 2, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_set_style_outline_color(obj, lv_color_hex(amber), 0);
    lv_obj_set_style_outline_pad(obj, 3, 0);
    lv_obj_add_event_cb(obj, onClick, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(key)));
    keys[key] = {obj, label(obj, value, 0, 0, w - 12, h < 46 ? &lv_font_montserrat_16 : &lv_font_montserrat_20, fg)};
}

void makeBadge(int x, int y) {
    badge = label(layer, "", x, y, 92, &lv_font_montserrat_16, mint);
    lv_obj_set_style_bg_color(badge, lv_color_hex(ink), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 10, 0);
    lastBattery = -3;
}

String itemName(bool beans, int id) {
    auto name = Barista.name(beans, id);
    if (!name.length())
        return beans ? "Choose beans" : "Basket";
    return name;
}

uint32_t duration() { return elapsed + (timing ? static_cast<uint32_t>(millis() - since) : 0); }

String formatted(uint32_t ms) {
    char out[20];
    snprintf(out, sizeof(out), "%02lu:%02lu", static_cast<unsigned long>(ms / 60000),
             static_cast<unsigned long>(ms / 1000 % 60));
    return String(out);
}

bool finishedShot() {
    std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
    auto *p = machine->getLastProcess();
    return !machine->getProcess() && p && p->getType() == MODE_BREW && !static_cast<BrewProcess *>(p)->isUtility();
}

bool readyForTimer() {
    return machine->getMode() == MODE_STEAM && machine->isActive() &&
           machine->getCurrentTemp() + 5.0f > machine->getTargetTemp();
}

void createView() {
    // If an input caused a transition, its release belongs to the old screen.
    // In particular it cannot activate Brew underneath a dismissed modal.
    for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p))
        if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER && p->proc.state == LV_INDEV_STATE_PRESSED)
            lv_indev_wait_release(p);
    if (layer)
        lv_obj_del(layer);
    painted = view;
    if (view == View::None)
        return;
    layer = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, 480, 480);
    lv_obj_center(layer);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(layer, [](lv_event_t *e) {
        if (layer != lv_event_get_target(e))
            return;
        layer = nullptr;
        for (auto &w : keys)
            w = {};
        hint = badge = clockLabel = nullptr;
        painted = View::None;
    }, LV_EVENT_DELETE, nullptr);
    if (modal()) {
        lv_obj_set_style_bg_color(layer, lv_color_hex(ink), 0);
        lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
    } else {
        lv_obj_clear_flag(layer, LV_OBJ_FLAG_CLICKABLE);
    }
    dirty = true;
    switch (view) {
    case View::Brew:
        makeBadge(0, -172);
        button(Setup, "Setup", 0, 81, 258, 38);
        button(Wifi, LV_SYMBOL_WIFI, -91, 132, 64, 46);
        button(Steam, "Steam", 91, 132, 88, 44, 0x493222, amber);
        button(Undo, "Milk " LV_SYMBOL_CLOSE, 119, -119, 90, 38, 0x493222, amber);
        break;
    case View::Running:
    case View::Finished: {
        makeBadge(0, chartMode ? 111 : -165);
        if (view == View::Finished) {
            const int y = chartMode ? 164 : 130;
            button(Rate, "Rate", -88, y, 76, 42, mint, ink);
            button(Steam, "Steam", 88, y, 78, 42, 0x493222, amber);
            button(Dismiss, LV_SYMBOL_OK, 0, chartMode ? 190 : y, 52, 48);
        }
        break;
    }
    case View::Review:
    case View::Setup: {
        const String title = setup ? String("Brew setup") : String("Shot #") + pinnedShot;
        label(layer, title.c_str(), 0, -175, 250, &lv_font_montserrat_24, mint);
        if (setup) {
            hint = label(layer, "", 0, -114, 330, &lv_font_montserrat_20, pale);
        } else {
            for (int j = 0; j < 5; ++j)
                button(static_cast<Key>(One + j), String(j + 1).c_str(), (j - 2) * 61, -114, 49);
            hint = label(layer, "", 0, -72, 300, &lv_font_montserrat_16, amber);
        }
        button(Bean, "", 0, -24, 322);
        button(Basket, "", 0, 36, 322);
        button(Keep, "", 0, 94, 272, 44);
        button(Back, LV_SYMBOL_CLOSE, -82, 158, 62);
        button(Save, LV_SYMBOL_OK "  Save", 42, 158, 144, 50, mint, ink);
        break;
    }
    case View::Picker:
        label(layer, choosingBean ? "Beans" : "Basket", 0, -148, 270, &lv_font_montserrat_24, mint);
        hint = label(layer, "", 0, -90, 340, &lv_font_montserrat_18, pale);
        if (!choices.empty()) {
            button(Prev, LV_SYMBOL_LEFT, -178, 0, 52, 60);
            button(Next, LV_SYMBOL_RIGHT, 178, 0, 52, 60);
        }
        clockLabel = label(layer, "", 0, 0, 282, &lv_font_montserrat_24, 0xffffff);
        lv_obj_set_height(clockLabel, LV_SIZE_CONTENT);
        lv_label_set_long_mode(clockLabel, LV_LABEL_LONG_WRAP);
        if (!choices.empty())
            button(Choose, "Choose", 0, 96, 184, 54, mint, ink);
        button(Back, "Back", 0, 162, 110, 44);
        break;
    case View::Steam:
        hint = label(layer, "", 0, -109, 265, &lv_font_montserrat_16, 0xe99944);
        button(Clock, "Heating", 0, 73, 224, 52, amber, ink);
        button(Reset, LV_SYMBOL_REFRESH, 144, 73, 48, 46);
        button(Back, "Cancel", -61, 139, 104, 46);
        button(Done, "Done", 61, 139, 104, 46, mint, ink);
        break;
    case View::Milk: {
        const String title = returnToResult ? String("Milk for #") + steamShot + "?" : String("For next shot?");
        label(layer, "Milk drink", 0, -158, 280, &lv_font_montserrat_20, amber);
        label(layer, title.c_str(), 0, -100, 340, &lv_font_montserrat_34, 0xffffff);
        label(layer, elapsed ? formatted(elapsed).c_str() : "No timer recorded", 0, -36, 320, &lv_font_montserrat_24, pale);
        button(Pair, returnToResult ? "Log milk" : "Pair next shot", 0, 42, 242, 56, amber, ink);
        button(Skip, returnToResult ? "Skip" : "Finish only", 0, 112, 184);
        hint = label(layer, "", 0, 171, 260, &lv_font_montserrat_16, pale);
        break;
    }
    case View::Recap:
        label(layer, (String("Shot #") + pinnedShot).c_str(), 0, -156, 250, &lv_font_montserrat_24, mint);
        label(layer, measured.c_str(), 0, -73, 390, &lv_font_montserrat_34, 0xffffff);
        hint = label(layer, "", 0, -8, 340, &lv_font_montserrat_20, amber);
        button(Rate, "Rate shot", 0, 65, 212, 56, mint, ink);
        button(Dismiss, "Done", 0, 139, 128, 48);
        break;
    default: break;
    }
}

void showBadge() {
    if (!badge)
        return;
    const int value = BLEScales.displayBattery();
    if (value == lastBattery)
        return;
    lastBattery = value;
    if (value == -2) {
        lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_HIDDEN);
    const char *icon = value > 80 ? LV_SYMBOL_BATTERY_FULL : value > 55 ? LV_SYMBOL_BATTERY_3 :
                       value > 30 ? LV_SYMBOL_BATTERY_2 : value > 10 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
    lv_obj_set_style_text_color(badge, lv_color_hex(value < 0 ? pale : value < 20 ? amber : mint), 0);
    text(badge, value < 0 ? String("Scale  --") : String(icon) + "  " + value + "%");
}

void refresh() {
    showBadge();
    const auto now = millis();
    if (!dirty && ((view != View::Steam && view != View::Brew) ||
                   now - lastRefresh < (view == View::Steam ? 180u : 950u)))
        return;
    dirty = false;
    lastRefresh = now;
    switch (view) {
    case View::Brew: {
        const auto a = Barista.setupChoice();
        text(keys[Setup].label, String(Barista.hasNext() ? "Next: " : "") + itemName(true,a.bean) + " / " +
             itemName(false,a.basket));
        if (a.milk == lv_obj_has_flag(keys[Undo].box, LV_OBJ_FLAG_HIDDEN)) {
            if (a.milk)
                lv_obj_clear_flag(keys[Undo].box, LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(keys[Undo].box, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    case View::Review:
    case View::Setup:
        if (!setup) {
            for (int j = 0; j < 5; ++j) {
                const auto &button = keys[One + j];
                lv_obj_set_style_bg_color(button.box, lv_color_hex(j < draft.rating ? amber : slate), 0);
                lv_obj_set_style_text_color(button.label, lv_color_hex(j < draft.rating ? ink : pale), 0);
            }
        }
        text(hint, error ? "Save failed. Try again." :
             setup ? (remember ? "For future shots" : "Next shot only") :
             focus == Stars ? (draft.rating ? "Turn to rate, press to finish" : "Unrated - turn to rate") : "Rating out of 5");
        text(keys[Bean].label, draft.bean ? String("Beans   ") + itemName(true, draft.bean) : String("Choose beans"));
        text(keys[Basket].label, draft.basket ? String("Basket   ") + itemName(false, draft.basket) : String("Choose basket"));
        text(keys[Keep].label, String(remember ? LV_SYMBOL_OK "  " : "Off   ") +
             (setup ? "Use as default" : "Make default"));
        break;
    case View::Picker:
        if (choices.empty()) {
            text(hint, "Add items in Barista Memory");
            text(clockLabel, "No items yet");
        } else {
            text(hint, String(indexInList+1) + " / " + static_cast<unsigned>(choices.size()));
            text(clockLabel, choices[indexInList].name);
        }
        break;
    case View::Steam: {
        const String context = linkedSteam ? String("Shot #") + steamShot : String("Standalone");
        const bool ready = readyForTimer();
        text(hint, context + (ready ? "  /  Ready" : "  /  Heating"));
        const String state = timing ? LV_SYMBOL_PAUSE : ready ? LV_SYMBOL_PLAY : "Timer";
        text(keys[Clock].label, state + "   " + formatted(duration()));
        break;
    }
    case View::Milk:
        text(hint, error ? "Save failed. Try again." : "Turn to choose");
        break;
    case View::Recap: {
        const auto choice = Barista.shotChoice();
        text(hint, choice.milk ? String("With milk") + (choice.seconds > 0 ? String("   ") + formatted(choice.seconds*1000u) : String("")) : String("Espresso"));
        break;
    }
    default: break;
    }
    for (int i = 1; i < KeyCount; ++i) {
        if (!keys[i].box)
            continue;
        const bool selected = i == focus || (focus == Stars && i == One + (draft.rating ? draft.rating - 1 : 0));
        if (lv_obj_get_style_outline_width(keys[i].box, LV_PART_MAIN) != (selected ? 3 : 0))
            lv_obj_set_style_outline_width(keys[i].box, selected ? 3 : 0, 0);
    }
}

void beginEdit(bool before) {
    if (machine->getMode() != MODE_BREW || machine->isBrewActive())
        return;
    setup = before;
    remember = before && !Barista.hasNext();
    if (!before && (!pinnedShot || pinnedShot != Barista.shotId()))
        return;
    draft = before ? Barista.setupChoice() : Barista.shotChoice();
    selectView(before ? View::Setup : View::Review, before ? Bean : Stars);
}

void showPicker(bool beans) {
    choosingBean = beans;
    choices = Barista.items(beans);
    indexInList = 0;
    for (size_t i = 0; i < choices.size(); ++i)
        if (choices[i].id == (beans ? draft.bean : draft.basket))
            indexInList = static_cast<int>(i);
    selectView(View::Picker, choices.empty() ? Back : Choose);
}

void beginSteam() {
    if ((view != View::Brew && view != View::Finished) || machine->getMode() != MODE_BREW ||
        machine->isActive() || machine->getSystemInfo().capabilities.dualBoiler)
        return;
    linkedSteam = view == View::Finished;
    if (linkedSteam) {
        if (!finishedShot() || !pinnedShot || pinnedShot != Barista.shotId())
            return;
        steamShot = pinnedShot;
        // A mode change clears the process and tares the scale. Keep a copy
        // of the result, never a pointer into Controller's process objects.
        {
            std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
            if (!finishedShot())
                return;
            auto *bp = static_cast<BrewProcess *>(machine->getLastProcess());
            measured = bp->target == ProcessTarget::VOLUMETRIC ? String(bp->currentVolume, 1) + " g   " : String("");
            measured += formatted(bp->finished - bp->processStarted);
        }
        machine->clear();
    } else {
        steamShot = 0;
    }
    action_on_steam_screen(nullptr);
}

void finishSteam(bool log) {
    if (machine->getMode() != MODE_STEAM)
        return;
    elapsed = duration();
    timing = false;
    returnToResult = linkedSteam;
    recap = linkedSteam;
    // Reuse the standard mode transition (deactivate then setMode) including
    // the controller's boiler refill routine. No pump commands from this UI.
    action_on_brew_screen(nullptr);
    if (log)
        selectView(View::Milk, linkedSteam ? Pair : Skip);
    else
        selectView(recap ? View::Recap : View::Brew, recap ? Rate : NoKey);
}

void act(Key k) {
    dirty = true;
    error = false;
    machine->updateLastAction();
    switch (k) {
    case Setup: beginEdit(true); break;
    case Wifi:
        if (!machine->isActive())
            WiFiRecovery::open(machine);
        break;
    case Steam: beginSteam(); break;
    case Rate: beginEdit(false); break;
    case Dismiss:
        if (view == View::Finished && finishedShot())
            machine->clear();
        recap = false;
        selectView(View::Brew);
        break;
    case Stars: focus = Save; break;
    case Bean: showPicker(true); break;
    case Basket: showPicker(false); break;
    case Keep: remember = !remember; focus = Save; break;
    case Save:
        if (setup ? Barista.saveSetup(draft, remember) : Barista.review(pinnedShot, draft, remember)) {
            if (!setup && !recap && finishedShot())
                machine->clear();
            recap = false;
            selectView(View::Brew);
        } else {
            error = true;
        }
        break;
    case Back:
        if (view == View::Steam)
            finishSteam(false);
        else if (view == View::Picker)
            selectView(setup ? View::Setup : View::Review, choosingBean ? Bean : Basket);
        else if (setup)
            selectView(View::Brew);
        else
            selectView(recap ? View::Recap : View::Finished, Rate);
        break;
    case Prev:
    case Next:
        if (!choices.empty())
            indexInList = wrap(indexInList + (k == Prev ? -1 : 1), choices.size());
        break;
    case Choose:
        if (!choices.empty()) {
            (choosingBean ? draft.bean : draft.basket) = choices[indexInList].id;
            selectView(setup ? View::Setup : View::Review, Save);
        }
        break;
    case Clock:
        if (timing) {
            elapsed = duration();
            timing = false;
        } else if (readyForTimer()) {
            since = millis();
            timing = true;
        }
        break;
    case Reset: timing = false; elapsed = 0; break;
    case Done: finishSteam(true); break;
    case Pair:
        if (!Barista.milk(returnToResult ? steamShot : 0, elapsed / 1000)) {
            error = true;
            break;
        }
        [[fallthrough]];
    case Skip:
        selectView(returnToResult ? View::Recap : View::Brew, returnToResult ? Rate : NoKey);
        break;
    case Undo: Barista.milk(0, -1); break;
    default:
        if (k >= One && k <= Five) {
            const int n = k - One + 1;
            draft.rating = draft.rating == n ? 0 : n;
            focus = Save;
        }
        break;
    }
}

template <size_t N> void moveFocus(const Key (&keysInOrder)[N], int steps) {
    int pos = 0;
    for (size_t i = 0; i < N; ++i)
        if (keysInOrder[i] == focus)
            pos = static_cast<int>(i);
    focus = keysInOrder[wrap(pos + steps, N)];
}
} // namespace

bool modal() {
    return view == View::Review || view == View::Setup || view == View::Picker || view == View::Milk ||
           view == View::Recap;
}

int generation() { return epoch; }

bool input(int steps, bool click) {
    if (view == View::Steam) {
        if (click)
            act(Clock);
        return click; // Keep the installed steam temperature adjustment.
    }
    if (view != View::Finished && !modal())
        return false;
    machine->updateLastAction();
    if (click) {
        act(focus);
        return true;
    }
    if (!steps)
        return true;
    dirty = true;
    if (view == View::Picker) {
        if (!choices.empty())
            indexInList = wrap(indexInList + steps, choices.size());
    } else if (view == View::Finished) {
        moveFocus({Rate, Steam, Dismiss}, steps);
    } else if (view == View::Milk) {
        moveFocus({Pair, Skip}, steps);
    } else if (view == View::Recap) {
        moveFocus({Rate, Dismiss}, steps);
    } else if (focus == Stars) {
        draft.rating = wrap(draft.rating + steps, 6);
    } else if (view == View::Setup) {
        moveFocus({Save, Bean, Basket, Keep, Back}, steps);
    } else {
        moveFocus({Save, Bean, Basket, Keep, Back, Stars}, steps);
    }
    return true;
}

void tick(Controller *controller, ScreensEnum screen, bool chart, bool blocked) {
    machine = controller;
    const int mode = controller->getMode();
    const bool valid = controller->isReady() && controller->getClientController()->isConnected() &&
                       !controller->getSystemInfo().protocolMismatch;
    if (blocked || WiFiRecovery::showing()) {
        if (layer && !lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (!valid || (mode != MODE_BREW && mode != MODE_STEAM) || screen == SCREEN_ID_STANDBY_SCREEN) {
        linkedSteam = recap = returnToResult = false;
        selectView(View::None);
    } else if (screen == SCREEN_ID_STATUS_SCREEN && mode == MODE_BREW) {
        recap = false;
        if (!finishedShot() || !Barista.shotId()) {
            if (view != View::Running)
                selectView(View::Running);
        } else if ((view != View::Review && view != View::Picker && view != View::Finished) ||
                   pinnedShot != Barista.shotId()) {
            pinnedShot = Barista.shotId();
            selectView(View::Finished, Rate);
        }
    } else if (screen == SCREEN_ID_STEAM_SCREEN && mode == MODE_STEAM) {
        if (view != View::Steam) {
            elapsed = 0;
            timing = false;
            selectView(View::Steam);
        }
    } else if (screen == SCREEN_ID_BREW_SCREEN && mode == MODE_BREW) {
        linkedSteam = false;
        if (controller->isBrewActive()) {
            recap = false;
            selectView(View::None);
        } else if ((!modal() && view != View::Brew) || (recap && pinnedShot != Barista.shotId())) {
            recap = false;
            selectView(View::Brew);
        }
    } else {
        linkedSteam = recap = returnToResult = false;
        selectView(View::None);
    }

    if (view != painted || (chart != chartMode && (view == View::Running || view == View::Finished))) {
        chartMode = chart;
        createView();
    }
    if (!layer)
        return;
    if (lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(layer, LV_OBJ_FLAG_HIDDEN);
    refresh();
}
} // namespace BaristaUI
