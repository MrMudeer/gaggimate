#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace Dial {
// The dial always shows a signed reading in tenths of a gram. Missing data
// must stay distinct from the zero reported by a tared scale.
struct ScaleWeight {
    static constexpr int32_t missing = INT32_MIN;
    enum class Source : uint8_t { None, Bluetooth, Hardware };
    int32_t tenths = missing;
    Source source = Source::None;
    uint32_t session = 0;

    // The displayed grams may change during a tap. A different scale or
    // a reconnected Dot must not inherit the previous scale's touch.
    bool sameScale(const ScaleWeight &other) const {
        return present() && other.present() && source != Source::None && source == other.source && session == other.session;
    }

    static int32_t fromGrams(float grams) {
        // Same range as BLEScalePlugin. Suppress negative noise near zero
        // just as normalizeWeightForDisplay in Controller.cpp does.
        if (!std::isfinite(grams) || grams < -1000.0f || grams > 10000.0f)
            return missing;
        return grams < 0 && grams > -0.1f ? 0 : static_cast<int32_t>(lroundf(grams * 10));
    }

    bool present() const { return tenths != missing; }
    void format(char (&out)[12]) const {
        if (!present()) {
            out[0] = '\0';
            return;
        }
        const int n = tenths < 0 ? -tenths : tenths;
        snprintf(out, sizeof(out), "%s%d.%d", tenths < 0 ? "-" : "", n / 10, n % 10);
    }
};
} // namespace Dial
