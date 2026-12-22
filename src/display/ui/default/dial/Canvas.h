#pragma once
#include "Geometry.h"
#include "Icons.h"
#include <algorithm>
#include <lvgl.h>

LV_FONT_DECLARE(dial_caption)
LV_FONT_DECLARE(dial_body)
LV_FONT_DECLARE(dial_title)
LV_FONT_DECLARE(dial_heading)
LV_FONT_DECLARE(dial_metric)
LV_FONT_DECLARE(dial_readout)
LV_FONT_DECLARE(dial_timer)
LV_FONT_DECLARE(dial_number)

namespace Dial {
constexpr uint32_t black = 0, white = 0xf7f8fc, silver = 0xdde3ef, muted = 0xaab1c1, dim = 0x788498;
constexpr uint32_t panel = 0x191c23, edge = 0x303540, line = 0x30343d;
constexpr uint32_t steel = 0x222c41, midnight = 0x202e48, cobalt = 0x476793, blue = 0x84b8ff, focusBlue = 0x659ce4;
constexpr uint32_t amber = 0xffb452, red = 0xff594f, wine = 0x471c22, whiteButton = 0xeff2f8;
constexpr int radius = LV_RADIUS_CIRCLE;

inline lv_area_t bounds(int cx, int cy, int w, int h) {
    return {lv_coord_t(cx - w / 2), lv_coord_t(cy - h / 2), lv_coord_t(cx - w / 2 + w - 1), lv_coord_t(cy - h / 2 + h - 1)};
}

inline uint32_t mix(uint32_t foreground, uint32_t background, int amount) {
    return lv_color_to32(lv_color_mix(lv_color_hex(foreground), lv_color_hex(background), amount)) & 0xffffff;
}

inline int width(const char *s, const lv_font_t &font, int spacing = 0) {
    return lv_txt_get_width(s, strlen(s), &font, spacing, LV_TEXT_FLAG_NONE);
}

// All controls share a single centre-based layout. Keep the drawing and hit
// rectangles in the same coordinate space, including on 466 px round panels.
struct Canvas {
    lv_draw_ctx_t *ctx;
    int cx, cy;

    explicit Canvas(lv_event_t *e) : ctx(lv_event_get_draw_ctx(e)) {
        lv_area_t a;
        lv_obj_get_coords(lv_event_get_target(e), &a);
        cx = a.x1 + lv_area_get_width(&a) / 2;
        cy = a.y1 + lv_area_get_height(&a) / 2;
    }

    bool visible(const lv_area_t &a) const { return _lv_area_is_on(&a, ctx->clip_area); }

    void rect(int x, int y, int w, int h, int r, uint32_t fill, uint32_t border = 0, int stroke = 0) const {
        auto a = bounds(cx + x, cy + y, w, h);
        if (!visible(a))
            return;
        lv_draw_rect_dsc_t style;
        lv_draw_rect_dsc_init(&style);
        style.radius = r;
        style.bg_color = lv_color_hex(fill);
        style.border_color = lv_color_hex(border);
        style.border_width = stroke;
        lv_draw_rect(ctx, &style, &a);
    }

    void clear() const { rect(0, 0, 480, 480, 0, black); }

    void handle(int y) const { rect(0, y, pullWidth, pullHeight, 3, mix(silver, black, 191)); }

    void band(Band shape, uint32_t fill, uint32_t border, int stroke) const;

    void icon(const lv_img_dsc_t &img, int x, int y, uint32_t color) const {
        auto a = bounds(cx + x, cy + y, img.header.w, img.header.h);
        if (!visible(a))
            return;
        lv_draw_img_dsc_t d;
        lv_draw_img_dsc_init(&d);
        d.recolor = lv_color_hex(color);
        d.recolor_opa = LV_OPA_COVER;
        lv_draw_img(ctx, &d, &a, &img);
    }

    void text(const char *s, int x, int y, int w, const lv_font_t &font, uint32_t color = white,
              lv_text_align_t alignment = LV_TEXT_ALIGN_CENTER, int spacing = 0) const {
        if (!s || !*s)
            return;
        const int h = lv_font_get_line_height(&font);
        // Match cap-height centres across fonts, even with accented ascenders.
        int adjust = (&font == &dial_body || &font == &dial_title) ? -1 : 0;
        auto a = bounds(cx + x, cy + y + adjust, w, h);
        if (!visible(a))
            return;
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.font = &font;
        label.color = lv_color_hex(color);
        label.align = alignment;
        label.letter_space = spacing;
        lv_draw_label(ctx, &label, &a, s, nullptr);
    }

    void pair(const lv_img_dsc_t &img, const char *s, int x, int y, const lv_font_t &font, uint32_t tint, uint32_t color = white,
              int gap = 9) const {
        int tw = width(s, font);
        icon(img, x - (tw + gap) / 2, y, tint);
        text(s, x + (img.header.w + gap) / 2, y, tw + 6, font, color);
    }
};
} // namespace Dial
