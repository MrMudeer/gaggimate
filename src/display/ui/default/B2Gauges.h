#pragma once

#include "dial/Geometry.h"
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
        pen.color = lv_color_hex(0x30343d);
        pen.width = index % 6 == 0 ? 4 : 3;
    } else if (index == last) {
        pen.color = lv_color_hex(0xfbfcff);
        pen.width = 6;
    } else {
        const auto base = lv_color_hex(heat ? 0x821622 : 0x162e5c);
        const auto vivid = lv_color_hex(heat ? 0xf6362a : 0x295eae);
        const auto tip = lv_color_hex(heat ? 0xff6047 : 0x6caaff);
        const int pct = last > 1 ? 100 * index / (last - 1) : 0;
        pen.color = pct < 65 ? lv_color_mix(vivid, base, pct * 255 / 65) : lv_color_mix(tip, vivid, (pct - 65) * 255 / 35);
        pen.width = 5;
    }
}

inline lv_coord_t distance(int radius, int trig) {
    return static_cast<lv_coord_t>((radius * trig + (1 << (LV_TRIGO_SHIFT - 1))) >> LV_TRIGO_SHIFT);
}

// Draw directly into the 480 px face. No extra widgets or heap allocations per tick.
inline void draw(lv_event_t *e, int left, int right, int offsetY = 0) {
    auto *ctx = lv_event_get_draw_ctx(e);
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(e), &bounds);
    const int cx = bounds.x1 + 240;
    const int cy = bounds.y1 + 240 + offsetY;
    if (ctx->clip_area->x1 > cx - 96 && ctx->clip_area->x2 < cx + 96)
        return;
    lv_draw_line_dsc_t pen;
    lv_draw_line_dsc_init(&pen);
    pen.round_start = pen.round_end = true;
    for (int i = 0; i <= 24; ++i) {
        // A 114° sweep leaves room for the header at the top and
        // extends under the actions at the bottom in equal 4.75° steps.
        const int quarters = 4 * (360 + 60) - i * 19;
        const auto sine = [&](int offset) {
            const int angle = quarters / 4 + offset;
            const int part = quarters % 4;
            return (lv_trigo_sin(angle) * (4 - part) + lv_trigo_sin(angle + 1) * part) / 4;
        };
        const int x = sine(90);
        const int y = sine(0);
        for (int side = -1; side <= 1; side += 2) {
            if ((side < 0 && ctx->clip_area->x1 > cx - 96) || (side > 0 && ctx->clip_area->x2 < cx + 96))
                continue;
            const int last = side < 0 ? left : right;
            const int length = i == last ? 19 : (i % 6 == 0 ? 15 : 10);
            const auto point = [&](int radius) -> lv_point_t {
                return {static_cast<lv_coord_t>(cx + side * distance(radius, x)),
                        static_cast<lv_coord_t>(cy + distance(radius, y))};
            };
            const auto a = point(Dial::tickRadius);
            const auto b = point(Dial::tickRadius - length);
            style(pen, i, last, side < 0);
            lv_draw_line(ctx, &pen, &a, &b);
        }
    }
}

} // namespace B2Gauges
