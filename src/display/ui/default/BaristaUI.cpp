#include "BaristaUI.h"
#include "B2Gauges.h"
#include "DefaultUI.h"
#include "WiFiRecovery.h"
#include "dial/Faces.h"
#include "dial/MenuSheet.h"
#include "dial/Motion.h"
#include "dial/Swipe.h"
#include "eez/actions.h"
#include "eez/screens.h"
#include <WiFi.h>
#include <atomic>
#include <display/core/Controller.h>
#include <display/core/process/BrewProcess.h>
#include <display/main.h>
#include <display/plugins/BLEScalePlugin.h>
#include <display/plugins/Barista.h>
#include <display/plugins/SmartDosePlugin.h>

namespace BaristaUI {
using namespace Dial;
namespace {
Controller *machine;
View view = View::None;
View painted = View::None;
int epoch = 0;
Key focus = NoKey;
lv_obj_t *layer = nullptr;
Controls controls;
// The inactive model is scratch space for either a redraw comparison or
// the incoming face during a drag. The trace belongs to the shot, not a frame.
ShotTrace trace;
Model frames[2];
unsigned front = 0;
Model &otherFrame() { return frames[1 - front]; }
uint32_t lastRefresh = 0, lastWeigh = 0;
// Written by measurement callbacks, consumed only from the LVGL task.
std::atomic<int32_t> bluetoothWeight{ScaleWeight::missing}, hardwareWeight{ScaleWeight::missing};
std::atomic<uint32_t> bluetoothSession{0};
ScaleWeight pressedWeight;
bool dirty = true, error = false, held = false;
bool setup = false, remember = false, choosingBean = false;
BaristaChoice draft;
std::vector<BaristaItem> choices;
int indexInList = 0;
uint32_t steamShot = 0, pinnedShot = 0;
bool linkedSteam = false, timing = false;
uint32_t elapsed = 0, since = 0;
String measured;
bool returnToResult = false, recap = false;

// Preview pages never own hit targets or dispatch commands. The gauges
// remain stationary between the two instrument faces, Brew and Steam.
int scroll = 0;
View destination = View::None;

void act(Key k);
int wrap(int v, int count) { return (v % count + count) % count; }

void selectView(View next, Key key = NoKey) {
    if (next != view) {
        ++epoch;
        view = next;
        error = false;
        controls.pressed = NoKey;
        if (scroll)
            Motion::endDrag();
        scroll = 0;
        destination = View::None;
    }
    focus = key;
    dirty = true;
}

void invalidate(int x, int y, int w, int h) {
    if (!layer)
        return;
    lv_area_t area;
    lv_obj_get_coords(layer, &area);
    auto a = bounds(area.x1 + 240 + x, area.y1 + 240 + y, w, h);
    lv_obj_invalidate_area(layer, &a);
}

void setPressed(Key key) {
    if (controls.pressed == key)
        return;
    for (auto k : {controls.pressed, key}) {
        if (k == NoKey)
            continue;
        const auto &a = controls.area[k];
        if (a.w)
            invalidate(a.x, a.y, a.w + 2, a.h + 2);
    }
    controls.pressed = key;
}

// Avoid splitting UTF-8 or wrapping a long catalogue entry onto another control.
String fitted(String s, int pixels, const lv_font_t &font) {
    if (width(s.c_str(), font) <= pixels)
        return s;
    const int available = pixels - width("…", font);
    size_t end = s.length();
    while (end && lv_txt_get_width(s.c_str(), end, &font, 0, LV_TEXT_FLAG_NONE) > available) {
        do {
            --end;
        } while (end && (s[end] & 0xc0) == 0x80);
    }
    return s.substring(0, end) + "…";
}

// Prefer complete words. For long unbroken names, advance to the last
// complete UTF-8 character that fits between the two navigation buttons.
String takeLine(String &remaining, const lv_font_t &font) {
    size_t end = 0, space = 0;
    const size_t length = remaining.length();
    for (size_t i = 1; i <= length; ++i) {
        if (i < length && (remaining[i] & 0xc0) == 0x80)
            continue;
        if (lv_txt_get_width(remaining.c_str(), i, &font, 0, LV_TEXT_FLAG_NONE) > 296)
            break;
        end = i;
        if (i < length && remaining[i] == ' ')
            space = i;
    }
    if (end < length && space)
        end = space;
    String line = remaining.substring(0, end);
    remaining = remaining.substring(end);
    remaining.trim();
    return line;
}

void pickerLabel(Model &m, const String &name) {
    String rest = name;
    m.compactName = false;
    m.first = takeLine(rest, dial_title);
    m.second = rest;
    m.third = "";
    if (width(rest.c_str(), dial_title) <= 296)
        return;
    rest = name;
    m.first = takeLine(rest, dial_body);
    m.second = takeLine(rest, dial_body);
    m.third = fitted(rest, 296, dial_body);
    // Two shorter lines can fit at body size without a third line.
    m.compactName = true;
}

bool canStart() {
    return machine->getMode() == MODE_BREW && !machine->isActive() && !machine->isErrorState() && objects.start_button &&
           !lv_obj_has_flag(objects.start_button, LV_OBJ_FLAG_HIDDEN) &&
           !lv_obj_has_state(objects.start_button, LV_STATE_DISABLED);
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
    snprintf(out, sizeof(out), "%02lu:%02lu", static_cast<unsigned long>(ms / 60000), static_cast<unsigned long>(ms / 1000 % 60));
    return String(out);
}

bool finishedShot() {
    std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
    auto *p = machine->getLastProcess();
    return !machine->getProcess() && p && p->getType() == MODE_BREW && !static_cast<BrewProcess *>(p)->isUtility();
}

bool readyForTimer() {
    return machine->getMode() == MODE_STEAM && machine->isActive() && machine->getCurrentTemp() + 5.0f > machine->getTargetTemp();
}

bool shotInProgress() {
    std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
    auto *p = machine->getProcess();
    return p && p->getType() == MODE_BREW && !static_cast<BrewProcess *>(p)->isUtility();
}

// Only a held flush uses holdPhase. Other maintenance programs keep
// their standard process screens, steps and cancellation controls.
bool heldFlush(Model *m = nullptr) {
    std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
    auto *p = machine->getProcess();
    if (!p || p->getType() != MODE_BREW)
        return false;
    auto *bp = static_cast<BrewProcess *>(p);
    if (!bp->isUtility() || !bp->holdPhase)
        return false;
    if (m) {
        m->flowing = bp->phaseIndex == 0 && !bp->releaseRequested;
        m->seconds = String((millis() - bp->processStarted) / 1000.0f, 1);
    }
    return true;
}

void readiness(Model &m) {
    m.warning = false;
    const auto &wm = machine->getWarnings();
    const bool blocked = wm.hasError();
    for (int n = 0; n < WARNING_TYPE_COUNT; ++n) {
        const auto type = static_cast<WarningType>(n);
        if ((blocked ? wm.isError(type) : wm.isWarn(type)) && type != WARNING_TEMPERATURE) {
            m.warning = true;
            m.status = fitted(WarningManager::label(type), 274, dial_body);
            m.statusColor = blocked ? red : amber;
            return;
        }
    }
    const auto delta = machine->getProfileManager()->getSelectedProfile().temperature - machine->getCurrentTemp();
    const bool stable = wm.isTemperatureStable() && abs(delta) <= 2;
    m.statusColor = blocked ? red : stable ? blue : amber;
    m.status = stable ? "Ready" : delta > 2 ? "Heating" : delta < -2 ? "Cooling" : "Stabilizing";
}

void updateShot(Model &m) {
    const bool running = view == View::Running;
    float grams;
    uint32_t ms;
    String title;
    {
        std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
        auto *p = running ? machine->getProcess() : machine->getLastProcess();
        if (!p || p->getType() != MODE_BREW)
            return;
        auto *bp = static_cast<BrewProcess *>(p);
        grams = bp->currentVolume;
        title = bp->profile.label;
        m.weighed = machine->isVolumetricAvailable() || bp->target == ProcessTarget::VOLUMETRIC || grams > 0;
        ms = (bp->finished ? bp->finished : millis()) - bp->processStarted;
        m.trace = &trace;
        trace.sample(bp->processStarted, ms, machine->getCurrentPressure(), grams, running);
        if (!running && !bp->finished)
            ms = trace.duration;
    }
    m.profile = fitted(title, 352, dial_body);
    m.seconds = String(ms / 1000.0f, 1) + (running ? "" : " s");
    m.weight = m.weighed ? String(grams, 1) + " g"
               : running ? String(machine->getCurrentPumpFlow(), 1) + " ml/s"
                         : String("-- g");
    m.temp = String(machine->getCurrentTemp(), 0) + "°C";
    m.pressure = String(machine->getCurrentPressure(), 1) + " bar";
}

void catalogue(Model &m) {
    const auto a = Barista.setupChoice();
    String basket = itemName(false, a.basket);
    basket.replace(" · ", " ");
    const String bean = a.bean ? itemName(true, a.bean) : String("Beans");
    const String join = " · ";
    const int remaining = 260 - width(join.c_str(), dial_body);
    const int left = std::max(remaining / 2, remaining - width(basket.c_str(), dial_body));
    const String coffee = fitted(bean, left, dial_body);
    m.recipe = coffee + join + fitted(basket, remaining - width(coffee.c_str(), dial_body), dial_body);
    m.nextMilk = a.milk;
    m.once = Barista.hasNext();
}

bool available(lv_obj_t *button) {
    return button && !lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN) && !lv_obj_has_state(button, LV_STATE_DISABLED);
}

ScaleWeight scaleReading(int battery) {
    // Ask for the idle source even on timed profiles. The unified stream
    // includes the pump estimate and can still be locked to a previous shot.
    if (battery == -2 && !machine->isHardwareScaleHealthy())
        return {};
    switch (machine->getActiveScaleSource()) {
    case VolumetricMeasurementSource::BLUETOOTH: {
        const auto session = bluetoothSession.load();
        return {battery == -2 ? ScaleWeight::missing : bluetoothWeight.load(), ScaleWeight::Source::Bluetooth, session};
    }
    case VolumetricMeasurementSource::HARDWARE:
        if (machine->isHardwareScaleCell1Valid() && machine->isHardwareScaleCell2Valid())
            return {hardwareWeight.load(), ScaleWeight::Source::Hardware};
        return {};
    default:
        return {};
    }
}

void populate(Model &m, View page, bool ghost = false) {
    m.battery = BLEScales.displayBattery();
    m.wifi = page == View::Info && WiFi.status() == WL_CONNECTED;
    m.dual = machine->getSystemInfo().capabilities.dualBoiler;
    m.linked = page == View::Steam ? (ghost ? view == View::Finished : linkedSteam) : returnToResult;
    m.failed = error;
    switch (page) {
    case View::Brew:
        readiness(m);
        m.live = scaleReading(m.battery);
        m.temp = String(machine->getCurrentTemp(), 0);
        m.profile = fitted(machine->getProfileManager()->getSelectedProfile().label, 258, dial_title);
        m.volume = machine->isVolumetricAvailable();
        m.byWeight = machine->getSettings().isVolumetricTarget();
        m.canBrew = ghost || canStart();
        catalogue(m);
        break;
    case View::Tuning:
        // The native profile editor remains the source of truth for active
        // target type, formatted units and whether a save is available.
        m.profile = fitted(machine->getProfileManager()->getSelectedProfile().label, 284, dial_body);
        m.temp = lv_label_get_text(objects.target_temp);
        m.temp.replace(" °", "°");
        m.byWeight = available(objects.brew_target_weight_container);
        m.target = lv_label_get_text(m.byWeight ? objects.target_weight_1 : objects.target_duration);
        m.save = available(objects.save_button);
        m.copy = available(objects.save_as_new_button);
        break;
    case View::Flush:
        heldFlush(&m);
        break;
    case View::Running:
    case View::Stopped:
    case View::Finished:
        updateShot(m);
        break;
    case View::Steam: {
        m.steam = String(machine->getSettings().getTargetSteamTemp()) + "°C";
        m.ready = !ghost && readyForTimer();
        m.timing = !ghost && timing;
        m.timer = ghost ? "00:00" : formatted(duration());
        const auto target = machine->getSettings().getTargetSteamTemp();
        m.status = String(machine->getCurrentTemp(), 0) + "°C  ·  " +
                   (m.ready                                  ? "Ready"
                    : machine->getCurrentTemp() > target + 2 ? "Cooling"
                                                             : "Heating");
        m.statusColor = m.ready ? silver : amber;
        break;
    }
    case View::Water:
        m.temp = String(machine->getCurrentTemp(), 0);
        m.target = String(machine->getSettings().getTargetWaterTemp()) + "°C";
        m.flowing = machine->isActive();
        m.status = m.flowing                                                  ? "Dispensing"
                   : machine->getCurrentTemp() + 2 < machine->getTargetTemp() ? "Heating"
                   : machine->getCurrentTemp() - 2 > machine->getTargetTemp() ? "Cooling"
                                                                              : "Ready";
        m.statusColor = m.flowing ? blue : muted;
        break;
    case View::Setup:
    case View::Review:
        m.rating = draft.rating;
        m.useDefault = remember;
        m.heading = setup ? String("Brew setup") : String("Shot #") + pinnedShot;
        m.message = error          ? String("Save failed. Try again.")
                    : setup        ? String(remember ? "For future shots" : "Next shot only")
                    : draft.rating ? String(draft.rating) + " of 5"
                                   : String("Turn to rate");
        m.bean = fitted(itemName(true, draft.bean), 298, dial_body);
        m.basket = fitted(draft.basket ? itemName(false, draft.basket) : String("Choose basket"), 298, dial_body);
        break;
    case View::Picker: {
        m.count = choices.size();
        m.choosingBean = choosingBean;
        m.message = choices.empty() ? String("Add items in Barista Memory") : String(indexInList + 1) + " of " + String(m.count);
        pickerLabel(m, choices.empty() ? String("No items yet") : choices[indexInList].name);
        break;
    }
    case View::Milk:
        m.timer = formatted(elapsed);
        m.heading = returnToResult ? String("Milk for #") + steamShot + "?" : String("For next shot?");
        break;
    case View::Recap: {
        const auto choice = Barista.shotChoice();
        m.shotName = String("Shot #") + pinnedShot;
        m.summary = measured;
        m.message = choice.milk ? String("With milk") +
                                      (choice.seconds > 0 ? String("   ") + formatted(choice.seconds * 1000u) : String(""))
                                : String("Espresso");
        break;
    }
    case View::Info:
        m.network = m.wifi ? fitted(machine->getSettings().getWifiSsid(), 338, dial_title) : String("Wi-Fi offline");
        m.ip = m.wifi ? WiFi.localIP().toString() : String("Connect your machine");
        m.displayVersion = fitted(String("Display   ") + BUILD_GIT_VERSION, 404, dial_caption);
        m.controllerVersion = fitted(String("Controller   ") + machine->getSystemInfo().version, 378, dial_caption);
        break;
    default:
        break;
    }
}

void invalidateReadings(const Model &m, bool hadScale, ScaleWeight previous, bool milkChanged = false) {
    if (hadScale != m.hasScale() || milkChanged)
        invalidate(0, -102, 370, 144);
    else if (m.live.tenths != previous.tenths)
        invalidate(readoutX, readoutY, 166, 62);
}

void refresh() {
    if (scroll)
        return; // Freeze both pages while they move.
    const uint32_t now = millis();
    const bool dynamic = view == View::Flush || view == View::Tuning || view == View::Running || view == View::Water ||
                         view == View::Brew || view == View::Finished || view == View::Steam || view == View::Info;
    const uint32_t interval = (view == View::Running || view == View::Flush) ? 90u : 240u;
    if (!dirty && (!dynamic || now - lastRefresh < interval)) {
        // Track the Dot between normal refreshes without rebuilding profile
        // and catalogue strings for each reading.
        if (view == View::Brew && now - lastWeigh >= 80u) {
            lastWeigh = now;
            auto &m = frames[front];
            const bool hadScale = m.hasScale();
            const ScaleWeight previous = m.live;
            const int level = BLEScales.displayBattery();
            if (m.battery != level) {
                m.battery = level;
                invalidate(0, -174, 104, 38);
            }
            m.live = scaleReading(level);
            invalidateReadings(m, hadScale, previous);
        }
        return;
    }
    lastRefresh = lastWeigh = now;
    controls.focus = focus;
    const auto &old = frames[front];
    auto &m = otherFrame();
    populate(m, view);
    front = 1 - front;
    m.heat = B2Gauges::level(machine->getCurrentTemp(), 160.0f);
    m.pressureLevel = B2Gauges::level(machine->getCurrentPressure(), 16.0f);
    if (!dirty &&
        (view == View::Brew || view == View::Steam || view == View::Running || view == View::Water || view == View::Flush)) {
        if (m.heat != old.heat)
            invalidate(-165, 0, 136, 408);
        if (m.pressureLevel != old.pressureLevel)
            invalidate(165, 0, 136, 408);
    }
    if (dirty) {
        dirty = false;
        lv_obj_invalidate(layer);
        return;
    }
    // Invalidate only what changed. On the mounted dial every dirty pixel
    // also has to be rotated in software and sent over the panel bus.
    if (old.battery != m.battery)
        invalidate(0, -183, 104, 60);
    switch (view) {
    case View::Info:
        if (old.wifi != m.wifi || old.network != m.network || old.ip != m.ip || old.controllerVersion != m.controllerVersion)
            lv_obj_invalidate(layer);
        break;
    case View::Tuning:
        if (old.save != m.save || old.copy != m.copy || old.byWeight != m.byWeight || old.target != m.target ||
            old.temp != m.temp || old.profile != m.profile)
            lv_obj_invalidate(layer);
        break;
    case View::Brew:
        invalidateReadings(m, old.hasScale(), old.live, old.nextMilk != m.nextMilk);
        if (old.status != m.status || old.statusColor != m.statusColor || old.warning != m.warning)
            invalidate(0, -137, 290, 68);
        if (old.temp != m.temp)
            invalidate(0, -78, 364, 100);
        if (old.profile != m.profile || old.volume != m.volume || old.byWeight != m.byWeight)
            invalidate(0, -2, 402, 60);
        if (old.recipe != m.recipe || old.once != m.once)
            invalidate(0, 60, 400, 60);
        if (old.canBrew != m.canBrew)
            invalidate(0, 135, 336, 82);
        break;
    case View::Steam:
        if (old.steam != m.steam)
            invalidate(0, -107, 166, 86);
        if (old.status != m.status)
            invalidate(0, -38, 330, 32);
        if (old.timer != m.timer)
            invalidate(0, 22, 348, 78);
        if (old.ready != m.ready || old.timing != m.timing)
            invalidate(0, 79, 266, 32);
        break;
    case View::Water:
        if (old.target != m.target)
            invalidate(0, -107, 166, 86);
        if (old.temp != m.temp)
            invalidate(0, -1, 332, 90);
        if (old.status != m.status || m.flowing != old.flowing)
            invalidate(0, 135, 348, 178);
        break;
    case View::Flush:
        if (old.flowing != m.flowing)
            invalidate(0, -26, 366, 218);
        if (old.seconds != m.seconds)
            invalidate(0, -19, 364, 90);
        break;
    case View::Running:
        if (old.seconds != m.seconds)
            invalidate(0, -74, 364, 90);
        if (old.weight != m.weight)
            invalidate(0, 6, 362, 56);
        if (old.temp != m.temp || old.pressure != m.pressure)
            invalidate(0, 74, 354, 36);
        break;
    case View::Finished:
        if (old.weight != m.weight || old.seconds != m.seconds)
            invalidate(0, -96, 388, 56);
        break;
    default:
        break;
    }
}

bool interactive() {
    return machine && layer && painted == view && !lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN) &&
           !machine->getUI()->dialOwnsTouch() && !machine->getUI()->isBrewConfirmVisible() && !WiFiRecovery::showing() &&
           machine->isReady() && machine->getClientController()->isConnected() && !machine->getSystemInfo().protocolMismatch &&
           !machine->isErrorState();
}

void paint(lv_event_t *e) {
    controls.clear();
    if (scroll) {
        Motion::drag(e, painted, destination, frames[front], otherFrame(), controls, scroll);
        return;
    }
    Face face(e, frames[front], &controls);
    face.clear();
    face.paint(painted);
    if (painted == View::Brew || painted == View::Steam || painted == View::Running || painted == View::Water ||
        painted == View::Flush)
        B2Gauges::draw(e, frames[front].heat, frames[front].pressureLevel);
}

void layerEvent(lv_event_t *e) {
    if (lv_event_get_target(e) != layer)
        return;
    const auto code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        layer = nullptr;
        controls = {};
        painted = View::None;
        if (scroll)
            Motion::endDrag();
        scroll = 0;
        return;
    }
    if (code == LV_EVENT_COVER_CHECK) {
        // Every path paints the entire clip. Cached slides already contain
        // the black background, so avoid a redundant full-buffer fill.
        static_cast<lv_cover_check_info_t *>(lv_event_get_param(e))->res = LV_COVER_RES_COVER;
        return;
    }
    if (code == LV_EVENT_DRAW_MAIN_END) {
        paint(e);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        setPressed(NoKey);
        return;
    }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_LONG_PRESSED && code != LV_EVENT_CLICKED)
        return;
    if (!interactive() || scroll) {
        setPressed(NoKey);
        return;
    }
    auto *pointer = lv_indev_get_act();
    if (!pointer)
        return;
    lv_point_t pos;
    lv_indev_get_point(pointer, &pos);
    lv_area_t a;
    lv_obj_get_coords(layer, &a);
    const Key hit = controls.at(pos.x - a.x1 - 240, pos.y - a.y1 - 240);
    if (code == LV_EVENT_PRESSED) {
        held = false;
        pressedWeight = hit == TareWeight ? frames[front].live : ScaleWeight{};
        setPressed(hit);
    } else if (code == LV_EVENT_LONG_PRESSED) {
        held = true;
    } else {
        const Key key = controls.pressed;
        setPressed(NoKey);
        if (key == NoKey || hit != key)
            return;
        // Long presses must never start a process, tare the scale, toggle
        // the shot target or change the steam temperature.
        if (held && key != Stop && !(key == WaterFlow && machine->isActive()))
            return;
        act(key);
    }
}

void resetLayer() {
    for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p))
        if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER && p->proc.state == LV_INDEV_STATE_PRESSED)
            lv_indev_wait_release(p);
    if (layer && (view == View::None || lv_obj_get_parent(layer) != lv_scr_act()))
        lv_obj_del(layer);
    controls = {};
    painted = view;
    if (view == View::None)
        return;
    dirty = true;
    if (layer)
        return;
    layer = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, 480, 480);
    lv_obj_center(layer);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(layer, layerEvent, LV_EVENT_ALL, nullptr);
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
    if ((view != View::Brew && view != View::Finished) || machine->getMode() != MODE_BREW || machine->isActive() ||
        machine->getSystemInfo().capabilities.dualBoiler)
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
            measured += formatted(bp->finished ? bp->finished - bp->processStarted : trace.duration);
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
    case Setup:
        beginEdit(true);
        break;
    case Wifi:
        if (view == View::Info && !machine->isActive())
            WiFiRecovery::open(machine);
        break;
    case Play:
        if (view == View::Brew && canStart())
            action_on_brew_start(nullptr);
        break;
    case Stop:
        if (view == View::Flush && heldFlush())
            action_on_brew_cancel(nullptr);
        else if (view == View::Running && machine->isBrewActive())
            machine->deactivate();
        break;
    case GoBrew:
    case GoSteam:
    case GoWater:
    case GoInfo:
    case Sleep:
        if (view == View::Menu && !machine->isActive() && machine->getMode() == MODE_BREW) {
            if (k == GoBrew)
                machine->getUI()->changeScreen(SCREEN_ID_BREW_SCREEN);
            if (k == GoSteam)
                action_on_steam_screen(nullptr);
            if (k == GoWater)
                action_on_water_screen(nullptr);
            if (k == GoInfo)
                action_on_info_screen(nullptr);
            if (k == Sleep)
                action_on_standby(nullptr);
        }
        break;
    case WaterFlow:
        if (view == View::Water && machine->getMode() == MODE_WATER)
            action_on_simple_process_toggle(nullptr);
        break;
    case Menu:
        if (!machine->isActive() && (view == View::Info || view == View::Water))
            action_on_menu_click(nullptr);
        break;
    case TareWeight: {
        // Only the idle live reading is interactive. Recheck the source at
        // release, since the scale can time out between display refreshes.
        if (view != View::Brew || machine->getMode() != MODE_BREW || machine->isActive() ||
            !pressedWeight.sameScale(frames[front].live) || !pressedWeight.sameScale(scaleReading(BLEScales.displayBattery())))
            break;
        const bool hardware = pressedWeight.source == ScaleWeight::Source::Hardware;
        SmartDose.onTare(hardware);
        if (hardware)
            machine->getClientController()->tareHardwareScale();
        else
            BLEScales.tare();
        // Keep displaying real measurements until the scale reports zero.
        break;
    }
    case Profiles:
    case Adjust:
    case Dial::Target:
        if (view == View::Brew && !machine->isActive()) {
            if (k == Profiles)
                action_on_profile_select(nullptr);
            if (k == Adjust)
                action_on_profile_settings(nullptr);
            if (k == Dial::Target)
                action_on_volumetric_click(nullptr);
        }
        break;
    case HeatValue:
    case YieldValue:
        if (view == View::Tuning)
            focus = k;
        break;
    case LessYield:
    case MoreYield:
    case Store:
    case Copy:
    case ClearWeight:
    case Apply:
        if (view != View::Tuning || machine->getMode() != MODE_BREW || machine->isActive())
            break;
        if (k == MoreYield || k == LessYield) {
            focus = YieldValue;
            k == MoreYield ? action_on_brew_time_raise(nullptr) : action_on_brew_time_lower(nullptr);
        } else if (k == Store && available(objects.save_button))
            action_on_profile_save(nullptr);
        else if (k == Copy && available(objects.save_as_new_button))
            action_on_profile_save_as_new(nullptr);
        else if (k == ClearWeight && available(objects.brew_target_weight_container))
            action_on_volumetric_delete(nullptr);
        else if (k == Apply)
            action_on_profile_accept(nullptr);
        machine->getUI()->markDirty();
        break;
    case Up:
    case Down:
        if (view == View::Tuning && machine->getMode() == MODE_BREW && !machine->isActive()) {
            focus = HeatValue;
            k == Up ? action_on_brew_temp_raise(nullptr) : action_on_brew_temp_lower(nullptr);
            machine->getUI()->markDirty();
        }
        if (view == View::Steam && machine->getMode() == MODE_STEAM)
            k == Up ? action_on_steam_temp_raise(nullptr) : action_on_steam_temp_lower(nullptr);
        if (view == View::Water && machine->getMode() == MODE_WATER)
            k == Up ? machine->raiseTemp() : machine->lowerTemp();
        break;
    case Rate:
        beginEdit(false);
        break;
    case Dismiss:
        if ((view == View::Finished || view == View::Stopped) && finishedShot())
            machine->clear();
        recap = false;
        selectView(View::Brew);
        break;
    case Stars:
        focus = Save;
        break;
    case Bean:
        showPicker(true);
        break;
    case Basket:
        showPicker(false);
        break;
    case Keep:
        remember = !remember;
        focus = Save;
        break;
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
    case Reset:
        timing = false;
        elapsed = 0;
        break;
    case Done:
        finishSteam(true);
        break;
    case Pair:
        if (!Barista.milk(returnToResult ? steamShot : 0, elapsed / 1000)) {
            error = true;
            break;
        }
        [[fallthrough]];
    case Skip:
        selectView(returnToResult ? View::Recap : View::Brew, returnToResult ? Rate : NoKey);
        break;
    case Undo:
        Barista.milk(0, -1);
        break;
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

void observeScales(PluginManager *plugins) {
    plugins->on("controller:volumetric-measurement:bluetooth:change",
                [](const Event &e) { bluetoothWeight.store(ScaleWeight::fromGrams(e.getFloat("value"))); });
    plugins->on("controller:volumetric-measurement:hardware:change",
                [](const Event &e) { hardwareWeight.store(ScaleWeight::fromGrams(e.getFloat("value"))); });
    // The Dot driver emits a synthetic zero during connect(). Discard it
    // before the BLE plugin makes the connection visible to the display.
    plugins->on("scale:connect:success", [](const Event &) {
        bluetoothWeight.store(ScaleWeight::missing);
        ++bluetoothSession;
    });
}

bool modal() {
    return view == View::Tuning || view == View::Review || view == View::Setup || view == View::Picker || view == View::Milk ||
           view == View::Recap || view == View::Info || view == View::Menu;
}

int generation() { return epoch; }

bool canSwipe(bool up) {
    if (!interactive())
        return false;
    const bool idle = machine->getMode() == MODE_BREW && !machine->isActive();
    if (view == View::Menu)
        return up && idle;
    if (view == View::Brew && !up)
        return idle; // Opening the menu never requires changing boiler mode.
    if (machine->getSystemInfo().capabilities.dualBoiler)
        return false;
    if (up)
        return idle && (view == View::Brew || (view == View::Finished && pinnedShot && pinnedShot == Barista.shotId()));
    return view == View::Steam && machine->getMode() == MODE_STEAM;
}

void drag(int y) {
    setPressed(NoKey);
    if (y == scroll)
        return;
    if (y != 0 && !canSwipe(y < 0))
        y = 0;
    if (y && !scroll) {
        destination = view == View::Menu ? View::Brew
                    : y < 0             ? View::Steam
                    : view == View::Brew ? View::Menu
                    : linkedSteam        ? View::Recap
                                         : View::Brew;
        populate(otherFrame(), destination, true);
    }
    const bool fixed = (view == View::Brew && destination == View::Steam) ||
                       (view == View::Steam && destination == View::Brew);
    const int previous = scroll;
    scroll = y;
    if (y && (view == View::Menu || destination == View::Menu)) {
        // Only send the area swept by the menu and its shadow to the OLED.
        // The lower, uncovered part of Brew has not moved.
        const int size = lv_disp_get_ver_res(nullptr);
        const int shift = std::max(previous, y) * size / Swipe::travel;
        const MenuSheet sheet(size, view == View::Menu ? size + shift : shift);
        invalidate(0, sheet.dirtyHeight() / 2 - size / 2, size, sheet.dirtyHeight());
        return;
    }
    if (!y) {
        Motion::endDrag();
        destination = View::None;
    }
    invalidate(0, 0, fixed ? 2 * (instrumentRadius + 2) : 480, 480);
}

bool swipe(bool up) {
    if (!canSwipe(up))
        return false;
    if (scroll) {
        // The gesture has already animated this change. EEZ can now replace
        // the real screen without a second transition.
        Motion::endDrag(destination);
        scroll = 0;
        destination = View::None;
    }
    if (view == View::Menu || (view == View::Brew && !up)) {
        machine->updateLastAction();
        machine->getUI()->changeScreen(up ? SCREEN_ID_BREW_SCREEN : SCREEN_ID_MENU_SCREEN_NEW);
        return true;
    }
    if (up && (view == View::Brew || view == View::Finished)) {
        machine->updateLastAction();
        beginSteam();
        return machine->getMode() == MODE_STEAM;
    }
    if (!up && view == View::Steam) {
        machine->updateLastAction();
        finishSteam(false);
        return true;
    }
    return false;
}

bool input(int steps, bool click) {
    if (scroll)
        return true;
    if (view == View::Info || view == View::Menu) {
        machine->updateLastAction();
        if (click)
            act(focus);
        else if (steps) {
            if (view == View::Menu)
                moveFocus({GoBrew, GoSteam, GoWater, GoInfo, Sleep}, steps);
            else
                moveFocus({Wifi, Menu}, steps);
            dirty = true;
        }
        return true;
    }
    if (view == View::Tuning) {
        machine->updateLastAction();
        if (click) {
            if (focus == Apply)
                act(Apply);
            else
                focus = focus == HeatValue ? YieldValue : Apply;
            dirty = true;
        } else if (steps && focus != Apply) {
            const auto key = focus == HeatValue ? (steps > 0 ? Up : Down) : (steps > 0 ? MoreYield : LessYield);
            for (int i = 0; i < abs(steps); ++i)
                act(key);
        }
        return true;
    }
    if (view == View::Water && click) {
        act(WaterFlow);
        return true;
    }
    if (view == View::Stopped) {
        if (click)
            act(Dismiss);
        return true;
    }
    if (view == View::Running && click && shotInProgress()) {
        act(Stop);
        return true;
    }
    if (view == View::Steam || view == View::Water) {
        if (click)
            act(Clock);
        if (steps) {
            for (int i = 0; i < abs(steps); ++i)
                act(steps > 0 ? Up : Down);
        }
        return true;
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
        moveFocus({Rate, Dismiss}, steps);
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

void tick(Controller *controller, ScreensEnum screen, bool blocked, bool tuning) {
    machine = controller;
    const int mode = controller->getMode();
    const bool valid = controller->isReady() && controller->getClientController()->isConnected() &&
                       !controller->getSystemInfo().protocolMismatch && !controller->isErrorState();
    if (blocked || WiFiRecovery::showing()) {
        controls.pressed = NoKey;
        if (scroll)
            Motion::endDrag();
        scroll = 0;
        destination = View::None;
        if (layer && !lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
        Motion::visit(valid && !blocked && WiFiRecovery::showing() ? View::Wireless : View::None);
        return;
    }
    if (!valid || screen == SCREEN_ID_STANDBY_SCREEN) {
        linkedSteam = recap = returnToResult = false;
        selectView(View::None);
    } else if (screen == SCREEN_ID_MENU_SCREEN_NEW && mode == MODE_BREW && !controller->isActive()) {
        if (view != View::Menu)
            selectView(View::Menu, GoBrew);
    } else if (screen == SCREEN_ID_INFO_SCREEN && mode == MODE_BREW && !controller->isActive()) {
        if (view != View::Info)
            selectView(View::Info, Wifi);
    } else if (screen == SCREEN_ID_WATER_SCREEN && mode == MODE_WATER && !controller->getSystemInfo().capabilities.dualBoiler) {
        if (view != View::Water)
            selectView(View::Water);
    } else if (screen == SCREEN_ID_STATUS_SCREEN && mode == MODE_BREW) {
        recap = false;
        if (shotInProgress()) {
            if (view != View::Running)
                selectView(View::Running);
        } else if (heldFlush()) {
            if (view != View::Flush)
                selectView(View::Flush);
        } else if (!finishedShot()) {
            if (view != View::None)
                selectView(View::None);
        } else {
            // History can drop an aborted shot after the scale settles.
            // Leave its measurements visible without offering a stale rating.
            const auto id = Barista.shotId();
            if (!id) {
                pinnedShot = 0;
                if (view != View::Stopped)
                    selectView(View::Stopped, Dismiss);
            } else if ((view != View::Review && view != View::Picker && view != View::Finished) || pinnedShot != id) {
                pinnedShot = id;
                selectView(View::Finished, Rate);
            }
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
            const auto active = heldFlush() ? View::Flush : View::None;
            if (view != active)
                selectView(active);
        } else if (tuning) {
            if (view != View::Tuning)
                selectView(View::Tuning, HeatValue);
        } else if (view == View::Tuning || view == View::Menu || view == View::Info || (!modal() && view != View::Brew) ||
                   (recap && pinnedShot != Barista.shotId())) {
            recap = false;
            selectView(View::Brew);
        }
    } else {
        linkedSteam = recap = returnToResult = false;
        selectView(View::None);
    }

    if (view != painted || (layer && lv_obj_get_parent(layer) != lv_scr_act()))
        resetLayer();
    if (layer) {
        if (lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
            lv_obj_clear_flag(layer, LV_OBJ_FLAG_HIDDEN);
        refresh();
    }
    View page = view;
    if (valid && screen == SCREEN_ID_NEW_PROFILE_SCREEN)
        page = View::Profiles;
    if (valid && screen == SCREEN_ID_STANDBY_SCREEN && controller->getSystemState() == SYSTEM_READY && objects.status &&
        lv_obj_has_flag(objects.status, LV_OBJ_FLAG_HIDDEN))
        page = View::Standby;
    if (!valid || (screen == SCREEN_ID_WATER_SCREEN && controller->isActive()))
        page = View::None;
    Motion::visit(page);
}
} // namespace BaristaUI
