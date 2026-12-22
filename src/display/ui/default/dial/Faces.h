#pragma once

#include "../ShotTrace.h"
#include "Canvas.h"
#include "ScaleWeight.h"
#include <Arduino.h>

namespace Dial {
enum class View {
    None, Brew, Running, Finished, Stopped, Steam, Setup, Review, Picker, Milk, Recap, Menu, Water, Info, Tuning, Flush,
    // Stock EEZ and system pages also participate in navigation transitions.
    Profiles, Wireless, Standby
};
enum Key {
    NoKey,
    Setup,
    Wifi,
    Menu,
    Play,
    Stop,
    Profiles,
    Adjust,
    Target,
    Down,
    Up,
    Rate,
    Dismiss,
    Stars,
    Bean,
    Basket,
    Keep,
    Save,
    Back,
    Prev,
    Next,
    Choose,
    Clock,
    Reset,
    Done,
    Pair,
    Skip,
    Undo,
    One,
    Two,
    Three,
    Four,
    Five,
    GoBrew,
    GoSteam,
    GoWater,
    GoInfo,
    Sleep,
    WaterFlow,
    HeatValue,
    YieldValue,
    LessYield,
    MoreYield,
    ClearWeight,
    Store,
    Copy,
    Apply,
    TareWeight,
    KeyCount
};

// Cached by the UI task. Drawing a preview never calls the controller, fetches
// a catalogue or changes a setting. Button geometry comes from the same pass.
struct Model {
    int battery = -2, heat = -1, pressureLevel = -1;
    bool wifi = false, canBrew = false, volume = false, byWeight = false, nextMilk = false, once = false;
    bool ready = false, timing = false, linked = false, flowing = false, weighed = false;
    bool save = false, copy = false, compactName = false;
    bool useDefault = false, choosingBean = false, failed = false, dual = false;
    int rating = 0, count = 0;
    uint32_t statusColor = muted;
    ScaleWeight live;
    bool warning = false;
    bool hasScale() const { return battery != -2 || live.present(); }
    String status, temp, pressure, target, steam, profile, recipe, bean, basket, timer, seconds, weight;
    String heading, message, first, second, third, shotName, summary;
    String network, ip, displayVersion, controllerVersion;
    const BaristaUI::ShotTrace *trace = nullptr;
};

struct Controls {
    Rect area[KeyCount]{};
    Key focus = NoKey, pressed = NoKey;
    void clear() {
        for (auto &r : area)
            r = {};
    }
    Key at(int x, int y) const {
        for (int k = 1; k < KeyCount; ++k)
            if (area[k].contains(x, y))
                return static_cast<Key>(k);
        return NoKey;
    }
};

enum class Tone { Plain, Primary, Danger, Light };
struct Face : Canvas {
    const Model &m;
    Controls *controls;
    uint8_t cueOpacity = LV_OPA_COVER;
    bool showHandle = true;
    Face(lv_event_t *e, const Model &model, Controls *input) : Canvas(e), m(model), controls(input) {}

    bool focus(Key key) const { return controls && controls->focus == key; }
    bool down(Key key) const { return controls && controls->pressed == key; }
    void hit(Key key, int x, int y, int w, int h) const;
    void button(Key key, int x, int y, int w, int h, Tone tone = Tone::Plain, int r = radius) const;
    void button(Key key, const Rect &area, Tone tone, int r = radius) const;
    void curved(Key key, Band shape, int x, int y, const char *s, Tone tone, const lv_img_dsc_t &glyph,
                const lv_font_t &font = dial_title) const;
    void action(Key key, int x, int y, int w, const char *s, Tone tone = Tone::Plain, const lv_img_dsc_t *glyph = nullptr,
                int h = 60) const;
    void round(Key key, int x, int y, int size, const lv_img_dsc_t &glyph, uint32_t tint = silver) const;
    void row(Key key, int y, const lv_img_dsc_t &glyph, const String &s) const;
    void tile(Key key, Band shape, int x, int y, const lv_img_dsc_t &glyph, const char *s, uint32_t tint) const;
    void header(bool home) const;
    void number(const String &value, const char *unit, int y, int shift = 0) const;
    void stepper(const String &target, int y, const char *name = "Target", Key value = NoKey) const;
    void tuning() const;
    void cue(bool upwards) const;
    void brewReadings() const;
    void brew() const;
    void steam() const;
    void water() const;
    void running() const;
    void flush() const;
    void result(bool recorded) const;
    void menu() const;
    void edit(bool before) const;
    void picker() const;
    void milk() const;
    void recap() const;
    void info() const;
    void paint(View page) const;
};
} // namespace Dial
