#include "StandbyClock.h"
#include <display/core/Controller.h>
#include <time.h>

namespace StandbyClock {
namespace {
lv_obj_t *face = nullptr;
tm local{};
time_t checked = 0;
constexpr uint32_t silver = 0xe0e6f0;
constexpr uint32_t blue = 0x469fff;

// Paint the clock directly into LVGL's render buffer. There is no canvas or
// per-mark widget allocation, and the clock only changes once a minute.
void draw(lv_event_t *event) {
    auto *ctx = lv_event_get_draw_ctx(event);
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(event), &bounds);
    auto point = [&](int x, int y) -> lv_point_t { return {lv_coord_t(bounds.x1 + x), lv_coord_t(bounds.y1 + y)}; };
    auto area = [&](int x, int y, int w, int h) -> lv_area_t {
        const auto start = point(x - w / 2, y - h / 2);
        return {start.x, start.y, lv_coord_t(start.x + w - 1), lv_coord_t(start.y + h - 1)};
    };
    lv_draw_line_dsc_t stroke;
    lv_draw_line_dsc_init(&stroke);
    stroke.round_start = stroke.round_end = true;
    auto line = [&](lv_point_t a, lv_point_t b, int width, uint32_t color) {
        stroke.width = width;
        stroke.color = lv_color_hex(color);
        lv_draw_line(ctx, &stroke, &a, &b);
    };
    auto radial = [&](int degrees, int r) {
        return point(240 + ((r * lv_trigo_sin(degrees) + 16384) >> 15), 240 - ((r * lv_trigo_cos(degrees) + 16384) >> 15));
    };
    for (int i = 0; i < 60; ++i) {
        const bool major = i % 5 == 0;
        line(radial(i * 6, 220), radial(i * 6, major ? 201 : 214), major ? 6 : 3,
             i % 15 == 0 ? blue
             : major     ? 0xdce2eb
                         : 0x495567);
    }

    auto text = [&](int x, int y, const char *value, const lv_font_t *font, int space, uint32_t color) {
        lv_draw_label_dsc_t dsc;
        lv_draw_label_dsc_init(&dsc);
        dsc.color = lv_color_hex(color);
        dsc.font = font;
        dsc.letter_space = space;
        dsc.align = LV_TEXT_ALIGN_CENTER;
        const lv_area_t box = area(x, y, 240, lv_font_get_line_height(font));
        lv_draw_label(ctx, &dsc, &box, value, nullptr);
    };
    text(240, 71, "12", &lv_font_montserrat_34, -1, silver);
    text(68, 240, "9", &lv_font_montserrat_34, 0, silver);
    text(412, 240, "3", &lv_font_montserrat_34, 0, silver);
    text(240, 416, "6", &lv_font_montserrat_34, 0, silver);
    text(240, 137, "GAGGIMATE", &lv_font_montserrat_16, 3, 0xb1bdcd);
    text(240, 363, "STANDBY", &lv_font_montserrat_16, 3, 0x97a2b5);
    text(240, 330, LV_SYMBOL_POWER, &lv_font_montserrat_24, 0, blue);

    lv_draw_rect_dsc_t fill;
    lv_draw_rect_dsc_init(&fill);
    fill.bg_color = lv_color_hex(0x1c1d21);
    fill.border_color = lv_color_hex(0x3d4047);
    fill.border_width = 1;
    fill.radius = 10;
    const auto window = area(340, 240, 75, 38);
    lv_draw_rect(ctx, &fill, &window);
    static const char *const days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    char date[12];
    snprintf(date, sizeof(date), "%s %d", days[local.tm_wday], local.tm_mday);
    text(340, 240, date, &lv_font_montserrat_16, 0, silver);

    // Half-degree hour positions track the minute hand, including at midnight.
    auto hand = [&](int halfDegrees, int length, int width, uint32_t color) {
        const int angle = halfDegrees / 2;
        auto endpoint = [&](int radius) {
            const auto a = radial(angle, radius);
            const auto b = radial((halfDegrees + 1) / 2, radius);
            return lv_point_t{lv_coord_t((a.x + b.x) / 2), lv_coord_t((a.y + b.y) / 2)};
        };
        const auto a = endpoint(-14), b = endpoint(length);
        line(a, b, width + 4, 0);
        line(a, b, width, color);
    };
    hand((local.tm_hour % 12) * 60 + local.tm_min, 108, 13, 0xf2f4fa);
    hand(local.tm_min * 12, 174, 8, blue);
    fill.radius = LV_RADIUS_CIRCLE;
    fill.border_width = 0;
    fill.bg_color = lv_color_hex(0xdce7f5);
    const auto hub = area(240, 240, 24, 24);
    lv_draw_rect(ctx, &fill, &hub);
    fill.bg_color = lv_color_hex(0x172436);
    const auto pin = area(240, 240, 12, 12);
    lv_draw_rect(ctx, &fill, &pin);
}

void create() {
    face = lv_obj_create(objects.standby_screen);
    lv_obj_remove_style_all(face);
    lv_obj_set_size(face, 480, 480);
    lv_obj_center(face);
    lv_obj_set_style_bg_color(face, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(face, LV_OPA_COVER, 0);
    // Preserve the screen's existing wake handler and keep the native status
    // label above our artwork even if the controller state changes mid-frame.
    lv_obj_clear_flag(face, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_move_to_index(face, lv_obj_get_index(objects.status));
    lv_obj_add_event_cb(face, draw, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_event_cb(face, [](lv_event_t *) { face = nullptr; }, LV_EVENT_DELETE, nullptr);
}
} // namespace

void tick(Controller *controller, ScreensEnum screen) {
    if (screen != SCREEN_ID_STANDBY_SCREEN || !objects.standby_screen || lv_scr_act() != objects.standby_screen)
        return;
    // Fall back to EEZ for connection messages, faults, updates and unknown time.
    const bool ready = controller->getMode() == MODE_STANDBY && controller->getSystemState() == SYSTEM_READY &&
                       controller->isReady() && lv_obj_has_flag(objects.status, LV_OBJ_FLAG_HIDDEN);
    const time_t now = time(nullptr);
    if (ready && now == checked && face && !lv_obj_has_flag(face, LV_OBJ_FLAG_HIDDEN))
        return;
    tm next{};
    if (!ready || !localtime_r(&now, &next) || next.tm_year < 120) {
        if (face && !lv_obj_has_flag(face, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(face, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    checked = now;
    const bool changed = local.tm_min != next.tm_min || local.tm_hour != next.tm_hour || local.tm_mday != next.tm_mday ||
                         local.tm_wday != next.tm_wday;
    local = next;
    if (!face)
        create();
    if (lv_obj_has_flag(face, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(face, LV_OBJ_FLAG_HIDDEN);
    if (changed)
        lv_obj_invalidate(face);
}
} // namespace StandbyClock
