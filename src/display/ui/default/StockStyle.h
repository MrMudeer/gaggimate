#pragma once

#include "eez/screens.h"

// Reuse the generated controls, their checked/disabled states and hit areas.
// The new glyphs and names are decorative children of the original buttons.
namespace StockStyle {
constexpr uint32_t ink = 0x000000, panel = 0x1c1d21, silver = 0xeceef2, blue = 0x46a4ff, amber = 0xffac32;
constexpr uint32_t midnight = 0x061831, red = 0xff4137, burgundy = 0x30090c;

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
                scale->tick_color = lv_color_hex(0x2d2f36);
                scale->tick_width = 6;
                auto &gradient = line->type_data.scale_lines;
                gradient.color_start = lv_color_hex(heat ? 0x9c1120 : 0x0c3296);
                gradient.color_end = lv_color_hex(heat ? 0xff4933 : 0x30b9ff);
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

inline void menu(lv_obj_t *key, const char *title, uint32_t color) {
    if (!key)
        return;
    auto *src = lv_obj_get_style_bg_img_src(key, LV_PART_MAIN);
    lv_obj_set_style_bg_img_opa(key, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(key, lv_color_hex(color == blue ? midnight : panel), 0);
    lv_obj_set_style_bg_opa(key, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(key, 42, 0);
    lv_obj_set_style_pad_all(key, 0, 0);
    lv_obj_set_style_border_width(key, 2, 0);
    lv_obj_set_style_border_color(key, lv_color_hex(color == blue ? blue : 0x3d4047), 0);
    auto *image = lv_img_create(key);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    lv_img_set_src(image, src);

    lv_obj_set_style_img_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_align(image, LV_ALIGN_CENTER, 0, -12);
    auto *name = lv_label_create(key);
    lv_obj_clear_flag(name, LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_text_static(name, title);
    lv_obj_set_style_text_color(name, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(name, &lv_font_montserrat_18, 0);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, 41);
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
        key(objects.confirm_back_button, 8);
        key(objects.confirm_ignore_button, 8, burgundy, red);
        break;
    case SCREEN_ID_MENU_SCREEN_NEW:
        if (root != objects.menu_screen_new)
            return;
        menu(objects.btn_brew_1, "Brew", blue);
        menu(objects.btn_steam_1, "Steam", amber);
        menu(objects.btn_water_1, "Water", 0x87caff);
        menu(objects.btn_grind_1, "Grind", silver);
        key(objects.info_btn, 9);
        key(objects.standby_btn, 5, midnight, blue);
        break;
    case SCREEN_ID_WELCOME_SCREEN:
        if (root != objects.welcome_screen)
            return;
        key(objects.welcome_icon, 6, blue, ink);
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
        lv_obj_set_style_bg_color(objects.simple_preview, lv_color_hex(panel), 0);
        lv_obj_set_style_bg_color(objects.chart_preview, lv_color_hex(panel), 0);
        preview(objects.simple_preview);
        preview(objects.chart_preview);
        key(objects.select_profile_1, 10, midnight, blue);
        key(objects.previous_profile_1, 8);
        key(objects.next_profile_1, 8);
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
