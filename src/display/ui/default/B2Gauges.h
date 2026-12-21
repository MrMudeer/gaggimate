#pragma once

#include <lvgl.h>

namespace B2Gauges {

// Return -1 for an unlit scale, leaving the first tick available to indicate
// a positive reading below half a division. This also handles an unknown (NaN) reading.
inline int level(float value, float fullScale, int divisions = 24) {
    if (!(value > 0.0f))
        return -1;
    if (value >= fullScale)
        return divisions;
    return static_cast<int>(value * divisions / fullScale + 0.5f);
}

// The gradient follows the measured level. A white cap makes the endpoint
// identifiable independently of colour or the numeric readout.
inline void style(lv_draw_line_dsc_t &pen, int index, int last, bool heat) {
    if (index > last) {
        pen.color = lv_color_hex(0x2d2f36);
        pen.width = index % 6 == 0 ? 5 : 4;
    } else if (index == last) {
        pen.color = lv_color_hex(0xfbfcff);
        pen.width = 7;
    } else {
        const auto base = lv_color_hex(heat ? 0x870c20 : 0x0c3296);
        const auto vivid = lv_color_hex(heat ? 0xff1e26 : 0x0c6cff);
        const auto tip = lv_color_hex(heat ? 0xff5633 : 0x30b9ff);
        const int pct = last > 1 ? 100 * index / (last - 1) : 0;
        pen.color = pct < 65 ? lv_color_mix(vivid, base, pct * 255 / 65) : lv_color_mix(tip, vivid, (pct - 65) * 255 / 35);
        pen.width = 6;
    }
}

inline lv_coord_t distance(int radius, int trig) {
    return static_cast<lv_coord_t>((radius * trig + (1 << (LV_TRIGO_SHIFT - 1))) >> LV_TRIGO_SHIFT);
}

// Draw directly into the 480 px face. No extra widgets or heap allocations per tick.
inline void draw(lv_event_t *e, float temp, float pressure) {
    auto *ctx = lv_event_get_draw_ctx(e);
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(e), &bounds);
    const int cx = bounds.x1 + 240;
    const int cy = bounds.y1 + 240;
    const int left = level(temp, 160.0f);
    const int right = level(pressure, 16.0f);
    lv_draw_line_dsc_t pen;
    lv_draw_line_dsc_init(&pen);
    pen.round_start = pen.round_end = true;
    for (int i = 0; i <= 24; ++i) {
        const int angle = 60 - 5 * i;
        const int x = lv_trigo_cos(angle);
        const int y = lv_trigo_sin(angle);
        for (int side = -1; side <= 1; side += 2) {
            const int last = side < 0 ? left : right;
            const int length = i == last ? 24 : (i % 6 == 0 ? 18 : 13);
            const auto point = [&](int radius) -> lv_point_t {
                return {static_cast<lv_coord_t>(cx + side * distance(radius, x)),
                        static_cast<lv_coord_t>(cy + distance(radius, y))};
            };
            const auto a = point(226);
            const auto b = point(226 - length);
            style(pen, i, last, side < 0);
            lv_draw_line(ctx, &pen, &a, &b);
        }
    }
}

} // namespace B2Gauges
