#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Dial {
// A band follows the panel's circle. A signed gap splits it into two
// independent controls. Positive means the right half, negative the left.
struct Band {
    int16_t radius = 0, top = 0, bottom = 0, corner = 0, gap = 0;

    Band inset(int px) const {
        return {int16_t(radius - px), int16_t(top + px), int16_t(bottom - px), int16_t(corner - px),
                int16_t(gap < 0 ? gap - px : gap > 0 ? gap + px : 0)};
    }
};

struct Span {
    float left, right;
};

// The small corner arcs meet the large panel arc tangentially. Find
// their centres on the inner concentric circle once per draw. Both the
// renderer and the touch handler sample this same outline at pixel centres.
class Outline {
    Band b;
    float seam, y0, y1, x0, x1, start, end;

    static float chord(float r, float y) { return std::sqrt(std::max(0.f, r * r - y * y)); }

  public:
    explicit Outline(Band shape) : b(shape) {
        const float inner = b.radius - b.corner;
        seam = b.gap ? std::abs(b.gap) + b.corner : 0;
        const float extent = chord(inner, seam);
        y0 = std::max(float(b.top + b.corner), -extent);
        y1 = std::min(float(b.bottom - b.corner), extent);
        x0 = chord(inner, y0);
        x1 = chord(inner, y1);
        start = b.radius * y0 / inner;
        end = b.radius * y1 / inner;
    }

    bool shallow(int y) const {
        return std::abs(y) * 3 >= b.radius * 2 || y - b.top < b.corner / 2 || b.bottom - y <= b.corner / 2;
    }

    Span at(float y) const {
        if (y < y0 - b.corner || y >= y1 + b.corner)
            return {0, 0};
        const float outer = y < start ? x0 + chord(b.corner, y - y0)
                            : y > end ? x1 + chord(b.corner, y - y1)
                                      : chord(b.radius, y);
        if (!b.gap)
            return {-outer, outer};
        const float inside = seam - chord(b.corner, y - std::clamp(y, y0, y1));
        return b.gap > 0 ? Span{inside, outer} : Span{-outer, -inside};
    }
};

struct Rect {
    int16_t x, y, w, h;
    Band contour{};
    int16_t corner = 0;

    static Rect around(Band b) {
        const int left = b.gap > 0 ? b.gap : -b.radius;
        const int right = b.gap < 0 ? b.gap : b.radius;
        return {int16_t(left + (right - left) / 2), int16_t(b.top + (b.bottom - b.top) / 2),
                int16_t(right - left), int16_t(b.bottom - b.top), b};
    }

    static Rect rounded(int cx, int cy, int width, int height, int rounding) {
        return {int16_t(cx), int16_t(cy), int16_t(width), int16_t(height), {},
                int16_t(std::min(rounding, std::min(width, height) / 2))};
    }

    bool contains(int px, int py) const {
        if (px < x - w / 2 || px >= x - w / 2 + w || py < y - h / 2 || py >= y - h / 2 + h)
            return false;
        if (contour.radius) {
            const auto span = Outline(contour).at(py + 0.5f);
            return px + 0.5f >= span.left && px + 0.5f < span.right;
        }
        if (!corner)
            return true;
        // Use doubled pixel centres to keep a round target symmetric.
        const int dx = std::max(0, std::abs(2 * (px - x + w / 2) + 1 - w) - w + 2 * corner);
        const int dy = std::max(0, std::abs(2 * (py - y + h / 2) + 1 - h) - h + 2 * corner);
        return dx * dx + dy * dy <= 4 * corner * corner;
    }
};

// Leave the physical bevel clear. Markings stop inside the edge and moving
// controls stay inside the longest gauge tick, even at maximum pressure.
constexpr int panelRadius = 233;
constexpr int menuRadius = panelRadius - 4;
constexpr int tickRadius = panelRadius - 5;
constexpr int instrumentRadius = tickRadius - 26;
constexpr int gap = 5;
// The live mass and temperature share a baseline. The weight-only redraw
// stays on the right of the divider, below the title and milk control.
constexpr int readoutX = 86, readoutY = -73;
constexpr int readoutTitleY = -124;
// Keep the entire numeric field tappable as the number changes width.
// The milk button ends at y = -103 and the profile row starts at -31.
constexpr Rect tareKey{readoutX, readoutY + 1, 166, 58};
constexpr int pullTop = -212, pullBottom = 214, pullWidth = 60, pullHeight = 6;
constexpr Band brewKey{instrumentRadius, 97, 174, 22};
constexpr Band brewRecipe{instrumentRadius, 32, 88, 21};
constexpr Band stopKey{instrumentRadius, 105, instrumentRadius, 23};
constexpr Band menuBrew{menuRadius, -menuRadius, -39, 26, -gap};
constexpr Band menuSteam{menuRadius, -menuRadius, -39, 26, gap};
constexpr Band menuWater{menuRadius, -29, 135, 26, -gap};
constexpr Band menuMachine{menuRadius, -29, 135, 26, gap};
constexpr Band menuStandby{menuRadius, 145, menuRadius, 24};
// Leave the pull handle separate from Standby so a short swipe cannot turn the display off.
constexpr Band standbyKey{menuRadius, 145, 202, 23};
} // namespace Dial
