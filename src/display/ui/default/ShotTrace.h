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

    void draw(lv_draw_ctx_t *ctx, int cx, int cy, bool scale) const {
        lv_draw_line_dsc_t pen;
        lv_draw_line_dsc_init(&pen);
        auto line = [&](int x1, int y1, int x2, int y2) {
            lv_point_t a{lv_coord_t(cx + x1), lv_coord_t(cy + y1)};
            lv_point_t b{lv_coord_t(cx + x2), lv_coord_t(cy + y2)};
            lv_draw_line(ctx, &pen, &a, &b);
        };
        pen.color = lv_color_hex(0x303238);
        constexpr int halfWidth = 216, halfHeight = 50;
        for (int x = -halfWidth / 2; x <= halfWidth / 2; x += halfWidth / 2)
            line(x, -halfHeight - 4, x, halfHeight + 4);
        for (int y = -halfHeight; y <= halfHeight; y += halfHeight)
            line(-halfWidth, y, halfWidth, y);
        if (count < 2)
            return;
        pen.width = 3;
        pen.round_start = pen.round_end = true;
        for (int series = 0; series < (scale ? 2 : 1); ++series) {
            pen.color = lv_color_hex(series ? 0xf1f3f9 : 0x548fe5);
            auto reading = [&](int i) { return series ? points[i].grams : points[i].bar; };
            float peak = series ? 1.0f : 9.0f;
            for (int i = 0; i < count; ++i)
                peak = std::max(peak, reading(i));
            auto x = [&](int i) { return -halfWidth + 2 * halfWidth * i / (count - 1); };
            auto y = [&](int i) { return halfHeight - int(2 * halfHeight * std::max(0.f, reading(i)) / peak); };
            for (int i = 1; i < count; ++i)
                line(x(i - 1), y(i - 1), x(i), y(i));
        }
    }
};
} // namespace BaristaUI
