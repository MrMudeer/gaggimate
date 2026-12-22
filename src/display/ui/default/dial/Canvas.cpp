#include "Canvas.h"

namespace Dial {
namespace {
// A procedural LVGL map mask costs one outline, independent of the number
// of visible pixels. Its spans are clipped to the current dirty rectangle.
struct BandMask {
    _lv_draw_mask_common_dsc_t dsc;
    Outline outline;
    int cx, cy;

    static lv_draw_mask_res_t apply(lv_opa_t *pixels, lv_coord_t x, lv_coord_t y, lv_coord_t n, void *data) {
        const auto &self = *static_cast<BandMask *>(data);
        // Integrate horizontally, sampling extra scanlines only where an
        // almost-horizontal curve would otherwise show a staircase.
        const int row = y - self.cy;
        const int origin = x - self.cx;
        const int samples = self.outline.shallow(row) ? 4 : 1;
        Span rows[4];
        float first = n, last = 0, solidStart = 0, solidEnd = n;
        for (int i = 0; i < samples; ++i) {
            auto &s = rows[i];
            s = self.outline.at(row + (i + 0.5f) / samples);
            s.left = std::max(0.f, s.left - origin);
            s.right = std::min(float(n), s.right - origin);
            if (s.left >= s.right) {
                solidEnd = 0;
                continue;
            }
            first = std::min(first, s.left);
            last = std::max(last, s.right);
            solidStart = std::max(solidStart, s.left);
            solidEnd = std::min(solidEnd, s.right);
        }
        if (first >= last)
            return LV_DRAW_MASK_RES_TRANSP;
        if (solidStart == 0 && solidEnd == n)
            return LV_DRAW_MASK_RES_FULL_COVER;
        const int a = int(first), b = int(std::ceil(last));
        if (a)
            lv_memset_00(pixels, a);
        if (b < n)
            lv_memset_00(pixels + b, n - b);
        for (int k = a; k < b;) {
            if (k >= solidStart && k + 1 <= solidEnd) {
                k = int(solidEnd);
                continue;
            }
            float amount = 0;
            for (int i = 0; i < samples; ++i) {
                const auto &s = rows[i];
                const float intersection = std::min(float(k + 1), s.right) - std::max(float(k), s.left);
                amount += std::max(0.f, intersection);
            }
            pixels[k] = lv_opa_t(pixels[k] * amount / samples + 0.5f);
            ++k;
        }
        return LV_DRAW_MASK_RES_CHANGED;
    }
};
} // namespace

void Canvas::band(Band shape, uint32_t fill, uint32_t border, int stroke) const {
    const auto paint = [&](Band b, uint32_t color) {
        const auto r = Rect::around(b);
        if (!visible(bounds(cx + r.x, cy + r.y, r.w, r.h)))
            return;
        BandMask mask{{BandMask::apply, LV_DRAW_MASK_TYPE_MAP}, Outline(b), cx, cy};
        const int id = lv_draw_mask_add(&mask, nullptr);
        if (id == LV_MASK_ID_INV)
            return;
        rect(r.x, r.y, r.w, r.h, 0, color);
        lv_draw_mask_remove_id(id);
    };
    if (stroke)
        paint(shape, border);
    paint(shape.inset(stroke), fill);
}
} // namespace Dial
