#pragma once

#include <algorithm>
#include <cstdint>

namespace DisplayRotation {
// Copy the requested panel window out of LVGL's full square RGB565 frame.
// Quarter-turns are transposes. Reading one pixel from each PSRAM row for
// every output row can evict a cache line before its neighbours are used.
// Process 16 output rows together, consuming adjacent source pixels while
// the cache lines are hot. No additional frame or scratch buffer.
template <int turns> inline void copyWindow(uint16_t *to, const uint16_t *frame, int size, int x, int y, int width, int height) {
    static_assert(turns >= 1 && turns <= 3, "Unsupported rotation");
    if (turns == 2) {
        for (int row = 0; row < height; ++row) {
            const uint16_t *src = frame + (size - y - row) * size - 1 - x;
            for (int col = 0; col < width; ++col)
                *to++ = src[-col];
        }
        return;
    }
    constexpr int block = 16;
    for (int row = 0; row < height; row += block) {
        const int rows = std::min(block, height - row);
        const int srcX = turns == 3 ? size - 1 - y - row : y + row;
        for (int col = 0; col < width; ++col) {
            const int srcY = turns == 3 ? x + col : size - 1 - x - col;
            const uint16_t *src = frame + srcY * size + srcX;
            uint16_t *dst = to + row * width + col;
            for (int r = 0; r < rows; ++r)
                dst[r * width] = src[turns == 3 ? -r : r];
        }
    }
}
} // namespace DisplayRotation
