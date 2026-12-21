#pragma once
#include <algorithm>
#include <lvgl.h>

namespace BaristaUI {
// Small, bounded history for the result screen. Halve the sample rate on
// long shots so that the chart always includes the pre-infusion.
class ShotTrace {
    struct Sample {
        float bar, grams;
    };
    Sample points[160];
    int count = 0;
    uint32_t start = 0, interval = 200, last = 0;

  public:
    uint32_t duration = 0;

    void sample(uint32_t id, uint32_t ms, float pressure, float weight, bool active) {
        if (start != id || !count) {
            start = id;
            interval = 200;
            count = 0;
            duration = ms;
        }
        if (active)
            duration = ms;
        if (count && (!active || ms - last < interval))
            return;
        if (count == 160) {
            for (int i = 1; i < 80; ++i)
                points[i] = points[i * 2];
            interval *= 2;
            count = 80;
        }
        last = ms;
        points[count++] = {pressure, weight};
    }

    void draw(lv_event_t *event, bool scale) const {
        auto *ctx = lv_event_get_draw_ctx(event);
        lv_area_t area;
        lv_obj_get_coords(lv_event_get_target(event), &area);
        lv_draw_line_dsc_t pen;
        lv_draw_line_dsc_init(&pen);
        auto line = [&](int x1, int y1, int x2, int y2) {
            lv_point_t a{lv_coord_t(area.x1 + x1), lv_coord_t(area.y1 + y1)};
            lv_point_t b{lv_coord_t(area.x1 + x2), lv_coord_t(area.y1 + y2)};
            lv_draw_line(ctx, &pen, &a, &b);
        };
        pen.color = lv_color_hex(0x303238);
        for (int x = 162; x <= 318; x += 78)
            line(x, 209, x, 295);
        for (int y = 215; y <= 287; y += 36)
            line(84, y, 396, y);
        if (count < 2)
            return;
        pen.width = 3;
        pen.round_start = pen.round_end = true;
        for (int series = 0; series < (scale ? 2 : 1); ++series) {
            pen.color = lv_color_hex(series ? 0xf1f3f9 : 0x208aff);
            auto reading = [&](int i) { return series ? points[i].grams : points[i].bar; };
            float peak = series ? 1.0f : 9.0f;
            for (int i = 0; i < count; ++i)
                peak = std::max(peak, reading(i));
            auto y = [&](int i) { return 287 - int(70 * std::max(0.f, reading(i)) / peak); };
            for (int i = 1; i < count; ++i)
                line(84 + 312 * (i - 1) / (count - 1), y(i - 1), 84 + 312 * i / (count - 1), y(i));
        }
    }
};
} // namespace BaristaUI
