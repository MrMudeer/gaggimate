#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace Dial {
// Track exactly one route per touch. A pull that starts near the handle
// can never reverse into a steam request or be released as a tap.
struct Swipe {
    static constexpr int travel = 466;
    static constexpr int topBand = 80, tapSlop = 12, threshold = 72;
    static constexpr bool fromTop(int y) { return y >= 0 && y < topBand; }

    bool tracking = false, moved = false, settling = false, commit = false;
    int startX = 0, startY = 0, offset = 0, direction = 0;
    uint32_t releasedAt = 0, duration = 0, lastSample = 0;
    float speed = 0, slope = 0;

    void begin(int x, int y, bool up, uint32_t now = 0) {
        *this = {};
        startX = x;
        startY = y;
        direction = up ? -1 : 1;
        tracking = true;
        lastSample = now;
    }

    // Once a touch moves it can never be reinterpreted as a tap, even if
    // the user drags back to the same location and lifts there.
    void sample(int x, int y, bool down, uint32_t now) {
        if (!tracking)
            return;
        const int dx = std::abs(x - startX);
        const int dy = (y - startY) * direction;
        tracking = down;
        moved |= dx > tapSlop || std::abs(dy) > tapSlop;
        if (!moved)
            return;
        // Avoid a full jump back to zero if a diagonal drag crosses 45°.
        const int advance = std::max(0, dy - tapSlop - std::max(0, dx - dy));
        const int next = std::min(advance, int(travel)) * direction;
        const uint32_t dt = now - lastSample;
        if (dt && (down || next != offset)) {
            speed = dt > 90 ? 0.f : speed * .38f + .62f * (next - offset) / dt;
            lastSample = now;
        }
        offset = next;
        if (down)
            return;
        commit = dy >= threshold && dy * 5 >= dx * 7;
        settling = true;
        releasedAt = now;
        const int delta = (commit ? direction * travel : 0) - offset;
        duration = delta ? 85 + std::abs(delta) * 240 / travel : 0;
        // Match the finger's release velocity, then land at zero velocity.
        // Clamping keeps the curve monotone, even after a very quick flick.
        slope = delta ? std::clamp(speed * duration / delta, 0.f, 2.5f) : 0.f;
    }

    static float ease(float t, float velocity = 0.f) {
        return t * (velocity + t * (3.f - 2.f * velocity + t * (velocity - 2.f)));
    }

    int position(uint32_t now) const {
        if (!settling)
            return offset;
        const uint32_t elapsed = now - releasedAt;
        const int end = commit ? direction * travel : 0;
        if (elapsed >= duration)
            return end;
        const float delta = (end - offset) * ease(float(elapsed) / duration, slope);
        return offset + int(delta + (delta < 0 ? -0.5f : 0.5f));
    }

    bool finished(uint32_t now) const { return settling && now - releasedAt >= duration; }
    bool moving() const { return (tracking && moved) || settling; }
};
} // namespace Dial
