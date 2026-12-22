#include "Faces.h"

namespace Dial {
void Face::hit(Key key, int x, int y, int w, int h) const {
    if (controls)
        controls->area[key] = {int16_t(x), int16_t(y), int16_t(w), int16_t(h)};
}

void Face::button(Key key, int x, int y, int w, int h, Tone tone, int r) const {
    button(key, Rect::rounded(x, y, w, h, r), tone, r);
}

void Face::button(Key key, const Rect &area, Tone tone, int r) const {
    if (controls)
        controls->area[key] = area;
    uint32_t top = panel, stroke = edge;
    int thickness = 1;
    switch (tone) {
    case Tone::Primary:
        top = midnight;
        stroke = cobalt;
        thickness = 2;
        break;
    case Tone::Danger:
        top = wine;
        stroke = 0xc73c46;
        thickness = 2;
        break;
    case Tone::Light:
        top = whiteButton;
        stroke = white;
        break;
    case Tone::Plain:
        break;
    }
    if (down(key)) {
        top = mix(tone == Tone::Light ? black : white, top, 55);
    }
    if (focus(key)) {
        thickness = 2;
        stroke = focusBlue;
        if (tone == Tone::Plain)
            top = steel;
    }
    if (area.contour.radius)
        band(area.contour, top, stroke, thickness);
    else
        rect(area.x, area.y, area.w, area.h, r, top, stroke, thickness);
}

void Face::curved(Key key, Band shape, int x, int y, const char *s, Tone tone, const lv_img_dsc_t &glyph,
                  const lv_font_t &font) const {
    button(key, Rect::around(shape), tone);
    const auto color = tone == Tone::Light ? black : white;
    const auto tint = tone == Tone::Danger ? red : tone == Tone::Primary ? blue : color;
    pair(glyph, s, x, y, font, tint, color, 10);
}

void Face::action(Key key, int x, int y, int w, const char *s, Tone tone, const lv_img_dsc_t *glyph, int h) const {
    button(key, x, y, w, h, tone);
    const auto color = tone == Tone::Light ? black : white;
    const auto tint = tone == Tone::Danger ? red : tone == Tone::Primary ? blue : color;
    const auto &font = h >= 68 ? dial_title : dial_body;
    if (glyph)
        pair(*glyph, s, x, y, font, tint, color, 10);
    else
        text(s, x, y, w - 16, font, color);
}

void Face::round(Key key, int x, int y, int size, const lv_img_dsc_t &glyph, uint32_t tint) const {
    button(key, x, y, size, size);
    icon(glyph, x, y, tint);
}

void Face::row(Key key, int y, const lv_img_dsc_t &glyph, const String &s) const {
    const Band shape{menuRadius, int16_t(y - 32), int16_t(y + 32), 24};
    button(key, Rect::around(shape), Tone::Plain);
    icon(glyph, -177, y, blue);
    text(s.c_str(), 4, y, 302, dial_body, white, LV_TEXT_ALIGN_LEFT);
    icon(dial_icon_next, 181, y, muted);
}

void Face::tile(Key key, Band shape, int x, int y, const lv_img_dsc_t &glyph, const char *s, uint32_t tint) const {
    button(key, Rect::around(shape), focus(key) ? Tone::Primary : Tone::Plain);
    icon(glyph, x, y - 19, tint);
    text(s, x, y + 32, 162, dial_title);
}

void Face::header(bool home) const {
    // A passive pull handle. Neither it nor the scale status is a button.
    if (home && showHandle)
        handle(pullTop);
    if (m.battery == -2)
        return;
    const int y = home ? -174 : -192;
    const bool known = m.battery >= 0;
    const int left = known ? -24 : 0;
    icon(dial_icon_scale, left, y, silver);
    if (!known)
        return;
    int cx = left + 45;
    const auto color = m.battery < 20 ? red : silver;
    rect(cx, y, 30, 16, 5, black, color, 2);
    rect(cx + 17, y, 3, 6, 2, color);
    const int width = std::min(22, std::max(1, (m.battery * 22 + 50) / 100));
    rect(cx - 11 + width / 2, y, width, 8, 2, color);
}

void Face::number(const String &value, const char *unit, int y, int shift) const {
    // Centre the number and its suffix as a group, including three-digit temperatures.
    const lv_font_t &font = width(value.c_str(), dial_number, -2) > 300 ? dial_timer : dial_number;
    int w = width(value.c_str(), font, -2), u = width(unit, dial_heading);
    const int x = shift - (u + 6) / 2;
    text(value.c_str(), x, y, w + 10, font, white, LV_TEXT_ALIGN_CENTER, -2);
    text(unit, x + w / 2 + 7 + u / 2, y + (*unit == 's' ? 29 : -27), u + 8, dial_heading, muted);
}

void Face::cue(bool upwards) const {
    if (m.dual || !cueOpacity)
        return;
    const auto tint = mix(muted, black, cueOpacity);
    icon(upwards ? dial_icon_up : dial_icon_down, 0, upwards ? 190 : 214, tint);
    text(upwards ? "Steam" : m.linked ? "Shot" : "Brew", 0, upwards ? 212 : 193, 126, dial_caption, tint);
}

void Face::brewReadings() const {
    if (!m.hasScale()) {
        text(m.status.c_str(), 0, -151, 280, dial_body, m.statusColor);
        number(m.temp, "°C", -81, m.nextMilk && m.temp.length() > 2 ? -38 : 0);
        return;
    }
    // Use the full title row for a warning. Leave the pending milk control
    // accessible, with neither the temperature nor the mass hidden by it.
    if (m.warning) {
        const int reserve = m.nextMilk ? 96 : 0;
        const auto &font = width(m.status.c_str(), dial_body) > 284 - reserve ? dial_caption : dial_body;
        text(m.status.c_str(), -reserve / 2, readoutTitleY, 286 - reserve, font, m.statusColor);
    } else {
        text(m.status.c_str(), -readoutX, readoutTitleY, 142, dial_body, m.statusColor);
        if (!m.nextMilk)
            text("Scale", readoutX, readoutTitleY, 142, dial_body, silver);
    }
    rect(0, readoutY, 2, 56, 1, line);

    auto metric = [&](const char *s, const char *unit, int x, bool superscript) {
        const int room = 164 - width(unit, dial_body) - 4;
        const auto &font = width(s, dial_readout, -1) <= room ? dial_readout
                         : width(s, dial_metric, -1) <= room  ? dial_metric
                                                             : dial_heading;
        const int w = width(s, font, -1), u = width(unit, dial_body);
        const int lift = &font == &dial_readout ? 15 : &font == &dial_metric ? 8 : 3;
        const bool touched = !superscript && down(TareWeight);
        text(s, x - (u + 4) / 2, readoutY, w + 4, font, touched ? blue : white, LV_TEXT_ALIGN_CENTER, -1);
        text(unit, x + (w + 4) / 2, readoutY + (superscript ? -lift : lift), u + 6, dial_body, touched ? blue : muted);
    };
    metric(m.temp.c_str(), "°C", -readoutX, true);
    if (m.live.present()) {
        if (controls)
            controls->area[TareWeight] = tareKey;
        char mass[12];
        m.live.format(mass);
        metric(mass, "g", readoutX, false);
    } else {
        text("—", readoutX, readoutY, 112, dial_metric, dim);
    }
}

void Face::brew() const {
    header(true);
    brewReadings();
    hit(Profiles, 0, -2, 268, 56);
    text(m.profile.c_str(), 0, -2, 264, dial_title, down(Profiles) ? blue : white);
    round(Adjust, 169, -2, 58, dial_icon_settings);
    if (m.volume) {
        button(Target, -169, -2, 58, 58);
        icon(m.byWeight ? dial_icon_scale : dial_icon_clock, -169, -2, silver);
    }
    if (m.nextMilk) {
        const int x = m.hasScale() ? 92 : 140;
        const int y = m.hasScale() ? readoutTitleY : -81;
        button(Undo, x, y, 72, m.hasScale() ? 44 : 48);
        icon(dial_icon_smallSteam, x - 14, y, amber);
        icon(dial_icon_close, x + 14, y, muted);
    }
    button(Setup, Rect::around(brewRecipe), Tone::Plain);
    icon(dial_icon_bean, -157, 60, m.once ? amber : silver);
    text(m.recipe.c_str(), 3, 60, 264, dial_body, silver);
    icon(dial_icon_next, 159, 60, muted);
    if (m.canBrew)
        curved(Play, brewKey, 0, 134, "Brew", Tone::Primary, dial_icon_start, dial_heading);
    cue(true);
}

void Face::stepper(const String &target, int y, const char *name, Key value) const {
    const bool tuning = value != NoKey;
    const int limit = tuning ? menuRadius : instrumentRadius;
    const Band shape{int16_t(limit), int16_t(y - 46), int16_t(y + 46), 32};
    band(shape, 0x10151e, edge, 1);
    const int dx = tuning ? 161 : 120;
    round(value == YieldValue ? LessYield : Down, -dx, y, 72, dial_icon_minus, white);
    round(value == YieldValue ? MoreYield : Up, dx, y, 72, dial_icon_plus, white);
    const bool selected = value != NoKey && (focus(value) || down(value));
    if (tuning)
        hit(value, 0, y, 226, 88);
    text(name, 0, y - 25, 160, dial_caption, selected ? blue : muted);
    const auto &font = width(target.c_str(), dial_metric) > (tuning ? 215 : 158) ? dial_heading : dial_metric;
    text(target.c_str(), 0, y + 11, tuning ? 224 : 162, font);
}

void Face::tuning() const {
    text("Brew settings", 0, -190, 242, dial_title);
    text(m.profile.c_str(), 0, -151, 290, dial_body, muted);
    stepper(m.temp, -81, "Temperature", HeatValue);
    stepper(m.target, 21, m.byWeight ? "Weight" : "Time", YieldValue);
    if (m.byWeight) {
        hit(ClearWeight, 0, 96, 240, 50);
        text("Remove weight", 0, 96, 216, dial_body, down(ClearWeight) ? white : blue);
    }
    if (m.save || m.copy) {
        if (m.save)
            action(Store, -109, 155, 98, "Save", Tone::Plain, nullptr, 64);
        if (m.copy)
            action(Copy, -4, 155, 96, "Copy", Tone::Plain, nullptr, 64);
        action(Apply, 105, 155, 106, "Done", Tone::Primary, nullptr, 64);
    } else
        curved(Apply, {menuRadius, 129, menuRadius, 24}, 0, 169, "Done", Tone::Primary, dial_icon_check);
}

void Face::steam() const {
    pair(dial_icon_milk, "Steam", 0, -186, dial_heading, amber);
    stepper(m.steam, -107);
    text(m.status.c_str(), 0, -38, 330, dial_body, m.statusColor);
    hit(Clock, 0, 41, 352, 116);
    const auto &clockFont = width(m.timer.c_str(), dial_timer, -1) <= 338 ? dial_timer : dial_metric;
    text(m.timer.c_str(), 0, 22, 344, clockFont, down(Clock) ? blue : white, LV_TEXT_ALIGN_CENTER, -1);
    if (m.timing || m.ready) {
        pair(m.timing ? dial_icon_pause : dial_icon_play,
             m.timing             ? "Pause timer"
             : m.timer == "00:00" ? "Start timer"
                                  : "Resume timer",
             0, 79, dial_body, m.timing ? amber : blue, silver);
    } else {
        text("Milk timer", 0, 79, 244, dial_body, muted);
    }
    curved(Reset, {instrumentRadius, 103, 174, 20, -gap}, -73, 135, "Reset", Tone::Plain, dial_icon_reset, dial_body);
    curved(Done, {instrumentRadius, 103, 174, 20, gap}, 73, 135, "Done", Tone::Primary, dial_icon_check, dial_body);
    cue(false);
}

void Face::flush() const {
    icon(dial_icon_water, 0, -173, blue);
    text(m.flowing ? "Flushing" : "Draining", 0, -108, 294, dial_heading);
    number(m.seconds, "s", -19);
    text(m.flowing ? "Release to stop" : "Finishing flush", 0, 61, 326, dial_title, muted);
    curved(Stop, stopKey, 0, 144, "Stop", Tone::Danger, dial_icon_stop, dial_heading);
}

void Face::running() const {
    header(false);
    text("Extracting", 0, -143, 245, dial_title, blue);
    number(m.seconds, "s", -74);
    text(m.weight.c_str(), 0, 6, 358, dial_metric);
    rect(0, 45, 362, 1, 0, line);
    rect(0, 74, 1, 28, 0, line);
    pair(dial_icon_temp, m.temp.c_str(), -94, 74, dial_body, red);
    pair(dial_icon_pressure, m.pressure.c_str(), 94, 74, dial_body, blue);
    curved(Stop, stopKey, 0, 144, "Stop", Tone::Danger, dial_icon_stop, dial_heading);
}

void Face::result(bool recorded) const {
    header(false);
    if (recorded)
        pair(dial_icon_check, "Finished", 0, -149, dial_title, blue);
    else
        pair(dial_icon_stop, "Stopped", 0, -149, dial_title, red);
    rect(0, -96, 1, 38, 0, line);
    const auto &font = std::max(width(m.weight.c_str(), dial_metric), width(m.seconds.c_str(), dial_metric)) > 176
                           ? dial_heading
                           : dial_metric;
    text(m.weight.c_str(), -98, -96, 182, font);
    text(m.seconds.c_str(), 98, -96, 182, font);
    if (m.trace)
        m.trace->draw(ctx, cx, cy, m.weighed);
    if (!recorded) {
        text("Shot not saved", 0, 80, 360, dial_body, muted);
        curved(Dismiss, {menuRadius, 117, menuRadius, 25}, 0, 160, "Done", Tone::Primary, dial_icon_check);
        return;
    }
    text(m.profile.c_str(), 0, 77, 360, dial_body, muted);
    curved(Rate, {menuRadius, 104, 175, 21, -gap}, -89, 137, "Rate", Tone::Light, dial_icon_star);
    curved(Dismiss, {menuRadius, 104, 175, 21, gap}, 89, 137, "Done", Tone::Primary, dial_icon_check);
    cue(true);
}

void Face::water() const {
    pair(dial_icon_hotWater, "Hot water", 0, -186, dial_title, blue);
    stepper(m.target, -107);
    number(m.temp, "°C", -1);
    text(m.status.c_str(), 0, 67, 284, dial_body, m.statusColor);
    if (m.flowing) {
        curved(WaterFlow, stopKey, 0, 144, "Stop", Tone::Danger, dial_icon_stop, dial_heading);
    } else {
        curved(WaterFlow, brewKey, 0, 134, "Start", Tone::Primary, dial_icon_start, dial_heading);
        hit(Menu, 0, 201, 144, 48);
        pair(dial_icon_left, "Menu", 0, 201, dial_caption, muted, muted);
    }
}

void Face::menu() const {
    tile(GoBrew, menuBrew, -98, -113, dial_icon_cup, "Brew", blue);
    tile(GoSteam, menuSteam, 98, -113, dial_icon_steam, "Steam", amber);
    tile(GoWater, menuWater, -98, 51, dial_icon_water, "Water", 0x82c7e9);
    tile(GoInfo, menuMachine, 98, 51, dial_icon_info, "Machine", silver);
    curved(Sleep, standbyKey, 0, 174, "Standby", Tone::Plain, dial_icon_sleep);
    if (showHandle)
        handle(pullBottom);
}

void Face::edit(bool before) const {
    text(m.heading.c_str(), 0, -189, 237, dial_title);
    if (!before) {
        for (int i = 0; i < 5; ++i) {
            auto key = static_cast<Key>(One + i);
            const int x = (i - 2) * 72;
            hit(key, x, -133, 70, 60);
            icon(i < m.rating ? dial_icon_full : dial_icon_hollow, x, -133,
                 down(key)      ? white
                 : i < m.rating ? amber
                                : dim);
        }
        if (focus(Stars) && m.rating)
            rect((m.rating - 3) * 72, -104, 18, 3, 2, blue);
    }
    text(m.message.c_str(), 0, before ? -139 : -85, 320, before ? dial_body : dial_caption, m.failed ? red : muted);
    row(Bean, before ? -65 : -32, dial_icon_bean, m.bean);
    row(Basket, before ? 9 : 41, dial_icon_basket, m.basket);
    const int y = before ? 87 : 106;
    hit(Keep, 0, y, 324, 54);
    if (focus(Keep) || down(Keep))
        rect(0, y, 312, 54, 27, steel, focusBlue, 2);
    text("Use as default", -45, y, 188, dial_body, silver);
    rect(103, y, 64, 38, 19, m.useDefault ? 0x306fc0 : 0x414655);
    rect(103 + (m.useDefault ? 13 : -13), y, 32, 32, radius, white);
    curved(Back, {menuRadius, 140, menuRadius, 22, -gap}, -73, 175, "Back", Tone::Plain, dial_icon_close, dial_body);
    curved(Save, {menuRadius, 140, menuRadius, 22, gap}, 73, 175, "Save", Tone::Light, dial_icon_check, dial_body);
}

void Face::picker() const {
    icon(m.choosingBean ? dial_icon_bean : dial_icon_basket, 0, -194, blue);
    text(m.choosingBean ? "Beans" : "Basket", 0, -144, 246, dial_heading);
    text(m.message.c_str(), 0, -92, 354, dial_body, muted);
    if (m.count) {
        round(Prev, -193, 0, 70, dial_icon_left);
        round(Next, 193, 0, 70, dial_icon_right);
    }
    if (m.third.isEmpty()) {
        const auto &font = m.compactName ? dial_body : dial_title;
        text(m.first.c_str(), 0, m.second.isEmpty() ? 0 : -18, 302, font);
        text(m.second.c_str(), 0, 18, 302, font);
    } else {
        text(m.first.c_str(), 0, -33, 302, dial_body);
        text(m.second.c_str(), 0, 0, 302, dial_body);
        text(m.third.c_str(), 0, 33, 302, dial_body);
    }
    if (m.count)
        curved(Choose, {menuRadius, 65, 143, 24}, 0, 103, "Choose", Tone::Light, dial_icon_check);
    curved(Back, {menuRadius, 153, menuRadius, 21}, 0, 184, "Back", Tone::Plain, dial_icon_left, dial_body);
}

void Face::milk() const {
    icon(dial_icon_steam, 0, -174, amber);
    text(m.heading.c_str(), 0, -107, 358, dial_heading);
    if (m.failed)
        text("Save failed. Try again.", 0, -42, 352, dial_body, red);
    else if (m.timer == "00:00")
        text("No timer recorded", 0, -43, 352, dial_title, muted);
    else
        text(m.timer.c_str(), 0, -42, 372, dial_metric, silver);
    button(Pair, Rect::around({menuRadius, 18, 107, 27}), m.linked ? Tone::Primary : Tone::Plain);
    text(m.linked ? "Log milk" : "Pair next shot", 0, 62, 340, dial_title);
    button(Skip, Rect::around({menuRadius, 117, menuRadius, 25}), m.linked ? Tone::Plain : Tone::Primary);
    text(m.linked ? "Skip" : "Finish only", 0, 160, 244, dial_title);
}

void Face::recap() const {
    text(m.shotName.c_str(), 0, -176, 258, dial_title);
    const auto &font = width(m.summary.c_str(), dial_metric) <= 384 ? dial_metric : dial_heading;
    text(m.summary.c_str(), 0, -94, 392, font);
    text(m.message.c_str(), 0, -33, 356, dial_body, muted);
    curved(Rate, {menuRadius, 18, 107, 27}, 0, 62, "Rate", Tone::Light, dial_icon_star);
    curved(Dismiss, {menuRadius, 117, menuRadius, 25}, 0, 160, "Done", Tone::Primary, dial_icon_check);
}

void Face::info() const {
    text("Machine", 0, -187, 206, dial_heading);
    text(m.network.c_str(), 0, -125, 344, dial_title);
    text(m.ip.c_str(), 0, -87, 344, dial_body, muted);
    curved(Wifi, {menuRadius, -50, 34, 29}, 0, -8, m.wifi ? "Open Wi-Fi" : "Wi-Fi setup", Tone::Primary, dial_icon_wifi);
    text(m.displayVersion.c_str(), 0, 74, 408, dial_caption, muted);
    text(m.controllerVersion.c_str(), 0, 109, 384, dial_caption, muted);
    curved(Menu, menuStandby, 0, 181, "Menu", Tone::Plain, dial_icon_left);
}

void Face::paint(View page) const {
    switch (page) {
    case View::Brew:
        brew();
        break;
    case View::Tuning:
        tuning();
        break;
    case View::Steam:
        steam();
        break;
    case View::Flush:
        flush();
        break;
    case View::Running:
        running();
        break;
    case View::Stopped:
    case View::Finished:
        result(page == View::Finished);
        break;
    case View::Water:
        water();
        break;
    case View::Menu:
        menu();
        break;
    case View::Info:
        info();
        break;
    case View::Setup:
        edit(true);
        break;
    case View::Review:
        edit(false);
        break;
    case View::Picker:
        picker();
        break;
    case View::Milk:
        milk();
        break;
    case View::Recap:
        recap();
        break;
    default:
        break;
    }
}
} // namespace Dial
