#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Dial {
// A scanline of two adjacent pages. Split only if the seam actually
// crosses the invalidated rectangle. All coordinates are display pixels.
struct Slide {
    int size, offset;
    bool horizontal;

    template <typename Pixel>
    void row(Pixel *dst, const Pixel *start, const Pixel *end, int x, int y, int count) const {
        if (!horizontal) {
            const int sy = y - offset;
            const Pixel *src = sy < 0 ? end + (sy + size) * size : sy >= size ? end + (sy - size) * size : start + sy * size;
            std::memcpy(dst, src + x, count * sizeof(Pixel));
            return;
        }
        const int sx = x - offset;
        const int lead = std::clamp(-sx, 0, count);
        const int tail = std::clamp(sx + count - size, 0, count);
        const int middle = count - lead - tail;
        if (lead)
            std::memcpy(dst, end + y * size + (size + sx), lead * sizeof(Pixel));
        if (middle)
            std::memcpy(dst + lead, start + y * size + (sx + lead), middle * sizeof(Pixel));
        if (tail)
            std::memcpy(dst + count - tail, end + y * size + (sx + count - tail - size), tail * sizeof(Pixel));
    }
};
} // namespace Dial
