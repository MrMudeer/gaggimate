#pragma once

#include "Geometry.h"
#include <cstring>

namespace Dial {
// The menu is an opaque layer above a stationary Brew screen. All coordinates
// are measured from the top of the display. Opening and closing share a pose.
struct MenuSheet {
    static constexpr int shadow = 16;
    int size, visible, handle, edge, offset, strength;

    MenuSheet(int size, int reveal) : size(size), visible(std::clamp(reveal, 0, size)) {
        const int r = size / 2;
        const auto mix = [&](int distance) { return (distance * visible + size / 2) / size; };
        handle = r + pullTop + mix(pullBottom - pullTop);
        edge = handle + (r - pullBottom);
        // Start with the whole Standby key offscreen. The grip alone is
        // visible in the empty top margin before the menu enters.
        const int travel = r + standbyKey.bottom;
        offset = mix(travel) - travel;
        strength = std::min({24, visible, size - visible});
    }

    int dirtyHeight() const { return std::min(size, edge + shadow); }

    int shade(int y) const {
        if (y < edge || y >= dirtyHeight())
            return 0;
        const int remaining = edge + shadow - y;
        return strength * remaining * remaining / (shadow * shadow);
    }

    template <typename Pixel>
    void row(Pixel *dst, const Pixel *brew, const Pixel *menu, int x, int y, int count) const {
        if (y >= edge)
            std::memcpy(dst, brew + y * size + x, count * sizeof(Pixel));
        else if (y < size + offset)
            std::memcpy(dst, menu + (y - offset) * size + x, count * sizeof(Pixel));
        else
            std::memset(dst, 0, count * sizeof(Pixel));
    }
};
} // namespace Dial
