#pragma once

#include "dial/Canvas.h"
#include "eez/screens.h"

// Reuse the generated controls, their checked/disabled states and hit areas.
// Only the remaining native dialogs and stock fallback screens use this theme.
namespace StockStyle {
constexpr uint32_t ink = Dial::black, panel = Dial::panel, silver = Dial::silver, blue = Dial::blue, amber = Dial::amber;
constexpr uint32_t midnight = Dial::midnight, red = Dial::red, burgundy = Dial::wine;

// Keep EEZ's own meter values, animations, visibility and setpoint needles on secondary screens.
inline void gauges(lv_obj_t *parent) {
    const uint32_t count = lv_obj_get_child_cnt(parent);
    for (uint32_t i = 0; i < count; i++) {
        auto *child = lv_obj_get_child(parent, i);
        if (!lv_obj_check_type(child, &lv_meter_class)) {
            gauges(child);
            continue;
        }
        auto *meter = reinterpret_cast<lv_meter_t *>(child);
        for (auto *line = static_cast<lv_meter_indicator_t *>(_lv_ll_get_head(&meter->indicator_ll)); line;
             line = static_cast<lv_meter_indicator_t *>(_lv_ll_get_next(&meter->indicator_ll, line))) {
            if (line->type == LV_METER_INDICATOR_TYPE_SCALE_LINES) {
                auto *scale = line->scale;
                const bool heat = scale->max > scale->min;
                scale->tick_color = lv_color_hex(0x30343d);
                scale->tick_width = 4;
                auto &gradient = line->type_data.scale_lines;
                gradient.color_start = lv_color_hex(heat ? 0x821622 : 0x162e5c);
                gradient.color_end = lv_color_hex(heat ? 0xff6047 : 0x6caaff);
                gradient.local_grad = true;
                break;
            }
        }
    }
}

inline void preview(lv_obj_t *obj) {
    if (lv_obj_check_type(obj, &lv_label_class))
        lv_obj_set_style_text_color(obj, lv_color_hex(silver), 0);
    if (lv_obj_check_type(obj, &lv_img_class))
        lv_obj_set_style_img_recolor(obj, lv_color_hex(blue), 0);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(obj); ++i)
        preview(lv_obj_get_child(obj, i));
}

inline void key(lv_obj_t *obj, int pad, uint32_t bg = panel, uint32_t fg = silver, lv_style_selector_t selector = 0) {
    if (!obj)
        return;
    const auto fill = lv_color_hex(bg);
    lv_obj_set_style_bg_color(obj, fill, selector);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, selector);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, selector);
    lv_obj_set_style_img_recolor(obj, lv_color_hex(fg), selector);
    lv_obj_set_style_img_recolor_opa(obj, LV_OPA_COVER, selector);
    if (pad > 0) {
        lv_obj_set_style_outline_width(obj, pad, selector);
        lv_obj_set_style_outline_color(obj, fill, selector);
        lv_obj_set_style_outline_pad(obj, 0, selector);
    }
}

// Keep the generated controls and their existing event handlers. Suppress
// the old tiled image, then centre a single label or glyph in the button.
inline void caption(lv_obj_t *obj, int w, int h, uint32_t bg, uint32_t border, const char *label,
                    const lv_img_dsc_t *icon = nullptr) {
    key(obj, 0, bg);
    lv_obj_set_style_img_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_img_opa(obj, LV_OPA_TRANSP, LV_STATE_DISABLED);
    lv_obj_set_style_opa(obj, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_style_border_color(obj, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(obj, bg == panel ? 1 : 2, 0);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_ext_click_area(obj, 0);
    lv_obj_t *child;
    if (icon) {
        child = lv_img_create(obj);
        lv_img_set_src(child, icon);
        lv_obj_set_style_img_recolor(child, lv_color_hex(silver), 0);
        lv_obj_set_style_img_recolor_opa(child, LV_OPA_COVER, 0);
        lv_obj_set_style_img_opa(child, LV_OPA_COVER, 0);
    } else {
        child = lv_label_create(obj);
        lv_label_set_text_static(child, label);
        lv_obj_set_style_text_color(child, lv_color_hex(Dial::white), 0);
        lv_obj_set_style_text_font(child, &dial_body, 0);
    }
    lv_obj_clear_flag(child, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(child);
}

inline void welcome() {
    // Reserve the top and bottom arcs for connectivity and Continue.
    lv_obj_set_size(objects.standby_icons_2, 166, 32);
    lv_obj_set_scrollbar_mode(objects.standby_icons_2, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(objects.standby_icons_2, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_column(objects.standby_icons_2, 22, 0);
    for (auto *icon : {objects.wifi_icon_2, objects.bluetooth_icon_2, objects.update_icon_2}) {
        lv_obj_set_style_border_width(icon, 0, 0);
        lv_obj_set_style_img_recolor(icon, lv_color_hex(silver), 0);
    }
    lv_img_set_src(objects.wifi_icon_2, &dial_icon_wifi);
    lv_obj_set_y(objects.standby_icons_2, -192);
    lv_obj_set_style_bg_opa(objects.standby_icons_2, LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_font(objects.obj66, &dial_caption, 0);
    lv_obj_set_style_text_color(objects.obj66, lv_color_hex(Dial::muted), 0);
    lv_obj_set_y(objects.obj66, -154);
    lv_obj_set_style_img_opa(objects.obj67, LV_OPA_TRANSP, 0);
    auto *name = lv_label_create(objects.obj67);
    lv_label_set_text_static(name, "GaggiMate");
    lv_obj_set_style_text_font(name, &dial_heading, 0);
    lv_obj_set_style_text_color(name, lv_color_hex(Dial::white), 0);
    lv_obj_center(name);
    lv_obj_set_y(objects.obj67, -116);
    lv_obj_set_y(objects.obj68, -65);
    lv_obj_set_width(objects.obj68, 356);
    lv_obj_set_style_text_font(objects.obj68, &dial_body, 0);
    lv_label_set_text_static(objects.obj68, "Scan to set up your machine");
    lv_obj_set_size(objects.qrcode_welcome, 128, 128);
    lv_obj_set_y(objects.qrcode_welcome, 42);
    lv_obj_set_style_outline_color(objects.qrcode_welcome, lv_color_white(), 0);
    lv_obj_set_style_outline_width(objects.qrcode_welcome, 18, 0);
    lv_obj_set_y(objects.status_1, 31);
    lv_obj_set_width(objects.status_1, 314);
    lv_obj_set_style_text_font(objects.status_1, &dial_body, 0);
    lv_img_set_zoom(objects.welcome_icon, 256);
    caption(objects.welcome_icon, 232, 64, midnight, Dial::cobalt, "Continue");
    lv_obj_set_y(objects.welcome_icon, 175);
}

inline void confirmation() {
    lv_obj_set_size(objects.confirm_dialog, 480, 480);
    lv_obj_set_style_radius(objects.confirm_dialog, 0, 0);
    lv_obj_set_style_bg_color(objects.confirm_dialog, lv_color_black(), 0);
    lv_obj_set_style_text_color(objects.obj10, lv_color_hex(amber), 0);
    lv_obj_set_style_text_font(objects.obj10, &dial_heading, 0);
    lv_label_set_text_static(objects.obj10, "Confirm brew");
    lv_obj_set_y(objects.obj10, -180);
    lv_obj_set_style_text_font(objects.obj11, &dial_body, 0);
    lv_obj_set_style_text_color(objects.obj11, lv_color_hex(Dial::white), 0);
    lv_obj_set_y(objects.obj11, -8);
    lv_obj_set_size(objects.obj11, 368, LV_SIZE_CONTENT);
    caption(objects.confirm_back_button, 152, 76, panel, Dial::edge, "Back");
    caption(objects.confirm_ignore_button, 152, 76, burgundy, 0xc73c46, "Brew");
    lv_obj_set_pos(objects.confirm_back_button, -83, 147);
    lv_obj_set_pos(objects.confirm_ignore_button, 83, 147);
}

inline void profileSummary(lv_event_t *event) {
    // The simple preview has no chart or artwork. Render the same four
    // live values as a compact card. Leave the Pro chart and image intact.
    Dial::Canvas face(event);
    const bool weight = !lv_obj_has_flag(objects.obj28, LV_OBJ_FLAG_HIDDEN);
    auto metric = [&](int y, const lv_img_dsc_t &icon, const char *name, lv_obj_t *value) {
        face.icon(icon, -114, y, blue);
        face.text(name, -46, y, 96, dial_body, silver, LV_TEXT_ALIGN_LEFT);
        face.text(lv_label_get_text(value), 67, y, 123, dial_title, Dial::white, LV_TEXT_ALIGN_RIGHT);
    };
    metric(-98, dial_icon_temp, "Temp", objects.obj26);
    metric(-32, weight ? dial_icon_scale : dial_icon_clock, weight ? "Weight" : "Time", objects.obj29);
    face.rect(0, -65, 248, 1, 0, Dial::edge);
    face.rect(0, 6, 248, 1, 0, Dial::edge);
    face.rect(0, 75, 1, 72, 0, Dial::edge);
    auto count = [&](int x, const char *name, lv_obj_t *label) {
        char value[12];
        snprintf(value, sizeof(value), "%d", atoi(lv_label_get_text(label)));
        face.text(value, x, 61, 116, dial_metric);
        face.text(name, x, 101, 122, dial_caption, Dial::muted);
    };
    count(-70, "Phases", objects.obj30);
    count(70, "Steps", objects.obj31);
}

inline void profileControls() {
    // The generated 480 px view is top-left aligned on a 466 px panel.
    lv_obj_center(objects.single_view);
    lv_obj_set_size(objects.simple_preview, 310, 300);
    lv_obj_set_style_radius(objects.simple_preview, 40, 0);
    lv_obj_set_y(objects.obj24, -185);
    lv_obj_set_style_text_font(objects.obj24, &dial_title, 0);
    lv_obj_set_style_text_color(objects.obj24, lv_color_hex(Dial::white), 0);
    lv_obj_set_style_text_color(objects.obj24, lv_color_hex(blue), LV_STATE_CHECKED);
    lv_obj_set_size(objects.obj24, 238, lv_font_get_line_height(&dial_title));
    lv_obj_set_style_bg_color(objects.simple_preview, lv_color_hex(panel), 0);
    lv_obj_set_style_bg_color(objects.chart_preview, lv_color_hex(panel), 0);
    lv_obj_set_style_border_width(objects.simple_preview, 1, 0);
    lv_obj_set_style_border_color(objects.simple_preview, lv_color_hex(Dial::edge), 0);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(objects.simple_preview); ++i)
        lv_obj_add_flag(lv_obj_get_child(objects.simple_preview, i), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(objects.simple_preview, profileSummary, LV_EVENT_DRAW_MAIN_END, nullptr);
    preview(objects.chart_preview);
    for (auto *label : {objects.obj26, objects.obj29, objects.obj30, objects.obj31})
        lv_obj_set_style_text_font(label, &dial_body, 0);
    caption(objects.select_profile_1, 188, 62, midnight, Dial::cobalt, "Select");
    lv_obj_set_y(objects.select_profile_1, 186);
    caption(objects.previous_profile_1, 62, 62, panel, Dial::edge, nullptr, &dial_icon_left);
    caption(objects.next_profile_1, 62, 62, panel, Dial::edge, nullptr, &dial_icon_right);
    lv_obj_set_x(objects.previous_profile_1, 8);
    lv_obj_set_x(objects.next_profile_1, -8);
}

inline void start(lv_obj_t *obj) {
    key(obj, 12, midnight, blue);
    key(obj, 12, burgundy, red, LV_STATE_CHECKED);
}

inline void marker(lv_event_t *) {}

inline void apply(ScreensEnum screen) {
    lv_obj_t *root = lv_scr_act();
    if (!root || lv_obj_get_event_user_data(root, marker))
        return;
    const bool dark = lv_color_brightness(lv_obj_get_style_bg_color(root, LV_PART_MAIN)) < 128;
    switch (screen) {
    case SCREEN_ID_BREW_SCREEN:
        // The full Brew face has its own renderer. These are the EEZ profile editor and warning dialog.
        if (root != objects.brew_screen)
            return;
        if (dark)
            lv_obj_set_style_bg_color(objects.obj4, lv_color_hex(ink), 0);
        key(objects.down_temp_button, 2);
        key(objects.up_temp_button, 2);
        key(objects.down_duration_button, 2);
        key(objects.up_duration_button, 2);
        key(objects.down_weight_button, 2);
        key(objects.up_weight_button, 2);
        key(objects.remove_volumetric_button, 2, midnight, blue);
        key(objects.save_button, 8);
        key(objects.save_as_new_button, 8);
        key(objects.accept_button, 8, midnight, blue);
        confirmation();
        break;
    case SCREEN_ID_MENU_SCREEN_NEW:
        if (root != objects.menu_screen_new)
            return;
        lv_obj_add_flag(objects.btn_grind_1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(objects.btn_grind_1, LV_OBJ_FLAG_CLICKABLE);
        break;
    case SCREEN_ID_WELCOME_SCREEN:
        if (root != objects.welcome_screen)
            return;
        welcome();
        break;
    case SCREEN_ID_INFO_SCREEN:
        if (root != objects.info_screen)
            return;
        key(objects.info_menu_icon, 5);
        lv_obj_set_style_text_color(objects.obj20, lv_color_hex(blue), 0);
        lv_obj_set_style_text_font(objects.obj20, &lv_font_montserrat_18, 0);
        lv_obj_set_style_bg_color(objects.obj20, lv_color_hex(panel), 0);
        lv_obj_set_style_bg_opa(objects.obj20, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(objects.obj20, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_hor(objects.obj20, 12, 0);
        lv_obj_set_style_pad_ver(objects.obj20, 6, 0);
        break;
    case SCREEN_ID_NEW_PROFILE_SCREEN:
        if (root != objects.new_profile_screen)
            return;
        profileControls();
        break;
    case SCREEN_ID_WATER_SCREEN:
        if (root != objects.water_screen)
            return;
        key(objects.water_down_temp_button, 2);
        key(objects.water_up_temp_button, 2);
        start(objects.water_start_button);
        key(objects.water_dials__menu_icon, 5);
        break;
    case SCREEN_ID_GRIND_SCREEN:
        if (root != objects.grind_screen)
            return;
        key(objects.grind_down_weight_button, 2);
        key(objects.grind_up_weight_button, 2);
        key(objects.grind_down_duration_button, 2);
        key(objects.grind_up_duration_button, 2);
        start(objects.grind_start_button);
        key(objects.grind_dials__menu_icon, 5);
        break;
    default:
        return;
    }
    if (dark)
        lv_obj_set_style_bg_color(root, lv_color_hex(ink), 0);
    gauges(root);
    // EEZ recreates screens. The marker goes away with its screen.
    lv_obj_add_event_cb(root, marker, LV_EVENT_DELETE, root);
}
} // namespace StockStyle
