#include "display/drivers/common/RotateWindow.h"
#include "display/ui/default/dial/Geometry.h"
#include "display/ui/default/dial/MenuSheet.h"
#include "display/ui/default/dial/ScaleWeight.h"
#include "display/ui/default/dial/Slide.h"
#include "display/ui/default/dial/Swipe.h"
#include <unity.h>
#include <vector>

using Dial::Swipe;

void setUp() {}
void tearDown() {}

static void expect_mass(float grams, const char *expected) {
    const Dial::ScaleWeight value{Dial::ScaleWeight::fromGrams(grams)};
    TEST_ASSERT_TRUE(value.present());
    char text[12];
    value.format(text);
    TEST_ASSERT_EQUAL_STRING(expected, text);
}

static void test_live_weight_distinguishes_unavailable_from_zero() {
    char text[12] = "18.0";
    const Dial::ScaleWeight empty;
    TEST_ASSERT_FALSE(empty.present());
    empty.format(text);
    TEST_ASSERT_EQUAL_STRING("", text);
    for (float invalid : {NAN, INFINITY, -INFINITY, -1000.1f, 10000.1f})
        TEST_ASSERT_EQUAL_INT32(Dial::ScaleWeight::missing, Dial::ScaleWeight::fromGrams(invalid));
    expect_mass(0.0f, "0.0");
    expect_mass(-0.0f, "0.0");
}

static void test_live_weight_keeps_signed_tenths_after_tare() {
    expect_mass(-0.09f, "0.0");
    expect_mass(-0.1f, "-0.1");
    expect_mass(-132.6f, "-132.6");
    expect_mass(0.1f, "0.1");
    expect_mass(17.96f, "18.0");
    expect_mass(18.04f, "18.0");
    expect_mass(18.06f, "18.1");
    expect_mass(132.6f, "132.6");
    expect_mass(-1000.0f, "-1000.0");
    expect_mass(10000.0f, "10000.0");
}

static void test_tare_requires_a_live_reading_from_the_same_scale() {
    using Dial::ScaleWeight;
    using Source = ScaleWeight::Source;
    const ScaleWeight cup{1326, Source::Bluetooth, 3};
    const ScaleWeight sensor{180, Source::Hardware};
    const ScaleWeight empty;
    TEST_ASSERT_TRUE(cup.sameScale({1327, Source::Bluetooth, 3}));
    TEST_ASSERT_TRUE(cup.sameScale({0, Source::Bluetooth, 3}));
    TEST_ASSERT_TRUE(sensor.sameScale({-27, Source::Hardware}));
    TEST_ASSERT_FALSE(cup.sameScale({1326, Source::Bluetooth, 4}));
    TEST_ASSERT_FALSE(cup.sameScale({ScaleWeight::missing, Source::Bluetooth, 3}));
    TEST_ASSERT_FALSE(sensor.sameScale({ScaleWeight::missing, Source::Hardware}));
    TEST_ASSERT_FALSE(cup.sameScale(sensor));
    TEST_ASSERT_FALSE(sensor.sameScale(cup));
    TEST_ASSERT_FALSE(empty.sameScale(sensor));
    TEST_ASSERT_FALSE(empty.sameScale(empty));
    const ScaleWeight estimate{180};
    TEST_ASSERT_FALSE(estimate.sameScale(estimate));
}

static void test_tare_target_stays_on_the_numeric_scale_field() {
    using namespace Dial;
    TEST_ASSERT_TRUE(tareKey.contains(readoutX, readoutY));
    TEST_ASSERT_TRUE(tareKey.contains(16, readoutY));
    TEST_ASSERT_TRUE(tareKey.contains(156, readoutY));
    TEST_ASSERT_FALSE(tareKey.contains(0, readoutY));
    TEST_ASSERT_FALSE(tareKey.contains(-readoutX, readoutY));
    TEST_ASSERT_FALSE(tareKey.contains(readoutX, readoutTitleY));
    const auto milk = Rect::rounded(92, readoutTitleY, 72, 44, 22);
    const auto adjust = Rect::rounded(169, -2, 58, 58, 29);
    const Rect profile{0, -2, 268, 56};
    int pixels = 0;
    for (int y = -panelRadius; y < panelRadius; ++y) {
        for (int x = -panelRadius; x < panelRadius; ++x) {
            if (!tareKey.contains(x, y))
                continue;
            ++pixels;
            if (x <= 1 || x * x + y * y > instrumentRadius * instrumentRadius || Swipe::fromTop(y + panelRadius) ||
                milk.contains(x, y) || adjust.contains(x, y) || profile.contains(x, y))
                TEST_FAIL_MESSAGE("Numeric tare overlaps another Brew control");
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL_INT(160 * 54, pixels);
}

static void test_small_movements_preserve_taps() {
    Swipe drag;
    drag.begin(110, 251, true);
    drag.sample(122, 239, true, 10);
    drag.sample(102, 248, false, 25);
    TEST_ASSERT_FALSE(drag.moved);
    TEST_ASSERT_FALSE(drag.moving());
    TEST_ASSERT_FALSE(drag.commit);
}

static void test_drag_cancels_tap_even_when_finger_returns() {
    Swipe drag;
    drag.begin(240, 346, true);
    drag.sample(240, 200, true, 30);
    TEST_ASSERT_EQUAL_INT(-134, drag.position(30));
    TEST_ASSERT_FALSE(drag.commit);
    drag.sample(240, 341, true, 40);
    TEST_ASSERT_EQUAL_INT(0, drag.position(40));
    drag.sample(240, 346, false, 50);
    TEST_ASSERT_TRUE(drag.moved);
    TEST_ASSERT_FALSE(drag.commit);
    TEST_ASSERT_TRUE(drag.finished(50));
    TEST_ASSERT_EQUAL_INT(0, drag.position(50));
}

static void test_wrong_direction_short_and_diagonal_drags_never_switch() {
    for (int dy : {-71, -1, 0, 20, 132}) {
        Swipe drag;
        drag.begin(200, 320, true);
        drag.sample(200, 320 + dy, false, 20);
        TEST_ASSERT_FALSE(drag.commit);
    }
    Swipe drag;
    drag.begin(150, 300, true);
    drag.sample(260, 150, false, 20);
    TEST_ASSERT_TRUE(drag.moved);
    TEST_ASSERT_FALSE(drag.commit);
    TEST_ASSERT_TRUE(drag.settling);
    TEST_ASSERT_LESS_THAN_INT(0, drag.position(20));
    TEST_ASSERT_EQUAL_INT(0, drag.position(300));
}

static void test_snap_is_monotonic_in_both_directions_across_wrap() {
    for (int sign : {-1, 1}) {
        const uint32_t now = UINT32_MAX - 75;
        Swipe drag;
        drag.begin(150, 240, sign == -1);
        drag.sample(150, 240 + sign * 72, true, now - 50);
        TEST_ASSERT_FALSE(drag.commit);
        TEST_ASSERT_EQUAL_INT(60 * sign, drag.position(now - 30));
        drag.sample(150, 240 + sign * 72, false, now);
        TEST_ASSERT_TRUE(drag.commit);
        TEST_ASSERT_FALSE(drag.tracking);
        TEST_ASSERT_FALSE(drag.finished(now));
        int distance = 0;
        for (uint32_t dt = 0; dt <= 330; dt += 5) {
            const int current = sign * drag.position(now + dt);
            TEST_ASSERT_GREATER_OR_EQUAL_INT(distance, current);
            TEST_ASSERT_LESS_OR_EQUAL_INT(Swipe::travel, current);
            distance = current;
        }
        TEST_ASSERT_TRUE(drag.finished(now + 330));
        TEST_ASSERT_EQUAL_INT(Swipe::travel, distance);
    }
}

static void test_full_extent_clamps_and_finishes() {
    Swipe drag;
    drag.begin(240, 0, false);
    drag.sample(240, 479, false, 89);
    TEST_ASSERT_EQUAL_INT(Swipe::travel, drag.position(89));
    TEST_ASSERT_TRUE(drag.finished(89));
    TEST_ASSERT_TRUE(drag.commit);
}

static void test_menu_requires_a_pull_from_the_top() {
    TEST_ASSERT_TRUE(Swipe::fromTop(0));
    TEST_ASSERT_TRUE(Swipe::fromTop(Dial::panelRadius + Dial::pullTop));
    TEST_ASSERT_TRUE(Swipe::fromTop(79));
    TEST_ASSERT_FALSE(Swipe::fromTop(-1));
    TEST_ASSERT_FALSE(Swipe::fromTop(80));
    TEST_ASSERT_FALSE(Swipe::fromTop(Dial::panelRadius + Dial::readoutTitleY));
    for (int y : {2, 23, 77, 85, 118, 290}) {
        Swipe down;
        down.begin(233, y, !Swipe::fromTop(y));
        down.sample(230, y + 62, true, 18);
        down.sample(229, y + 122, false, 36);
        TEST_ASSERT_EQUAL(y < 80, down.commit);
        TEST_ASSERT_EQUAL_INT(y < 80 ? Swipe::travel : 0, down.position(400));
    }
}

static void test_drag_reversal_cannot_switch_to_opposite_action() {
    Swipe pull;
    pull.begin(233, 68, false, 110);
    pull.sample(236, 277, true, 127);
    pull.sample(237, 65, true, 155);
    pull.sample(236, 4, false, 166);
    TEST_ASSERT_FALSE(pull.commit);
    TEST_ASSERT_TRUE(pull.moved);
    TEST_ASSERT_EQUAL_INT(0, pull.position(420));
    Swipe cancelled;
    cancelled.begin(233, 19, false, 100);
    cancelled.sample(246, 78, true, 120);
    cancelled.sample(245, 74, false, 133);
    TEST_ASSERT_FALSE(cancelled.commit);
    int last = 80;
    for (int i = 0; i <= 350; ++i) {
        const int y = cancelled.position(133 + i);
        TEST_ASSERT_LESS_OR_EQUAL_INT(last, y);
        TEST_ASSERT_GREATER_OR_EQUAL_INT(0, y);
        last = y;
    }
    TEST_ASSERT_EQUAL_INT(0, last);
}

static void test_faster_flick_preserves_velocity_without_overshoot() {
    for (const int sign : {-1, 1}) {
        Swipe slow, fast;
        slow.begin(200, 220, sign < 0, 80);
        fast.begin(200, 220, sign < 0, 80);
        slow.sample(200, 220 + 100 * sign, true, 180);
        fast.sample(200, 220 + 100 * sign, true, 99);
        slow.sample(200, 220 + 100 * sign, false, 185);
        fast.sample(200, 220 + 100 * sign, false, 104);
        TEST_ASSERT_GREATER_THAN_INT(sign * slow.position(205), sign * fast.position(124));
        int last = 0;
        for (int i = 0; i <= 330; i++) {
            const int y = sign * fast.position(104 + i);
            TEST_ASSERT_GREATER_OR_EQUAL_INT(last, y);
            TEST_ASSERT_LESS_OR_EQUAL_INT(Swipe::travel, y);
            last = y;
        }
        TEST_ASSERT_EQUAL_INT(Swipe::travel, last);
    }
}

static void test_pull_opens_only_after_vertical_release() {
    // A touch that crosses the threshold and retreats is a cancelled drag.
    for (int dy : {70, 71, 72, 73, 140}) {
        for (int dx : {-101, -100, -51, 0, 51, 52, 100, 101}) {
            Swipe pull;
            pull.begin(233, 21, false, 100);
            pull.sample(233, 225, true, 162);
            TEST_ASSERT_FALSE(pull.commit);
            pull.sample(233 + dx, 21 + dy, false, 221);
            const bool vertical = dy >= Swipe::threshold && dy * 5 >= std::abs(dx) * 7;
            TEST_ASSERT_TRUE(pull.moved);
            TEST_ASSERT_EQUAL(vertical, pull.commit);
            TEST_ASSERT_EQUAL_INT(vertical ? Swipe::travel : 0, pull.position(675));
        }
    }
}

static void test_slow_redraws_land_once_without_reversing_or_overshooting() {
    for (int ms : {12, 16, 33, 42, 75}) {
        for (int sign : {-1, 1}) {
            Swipe pull;
            pull.begin(233, 233 - 185 * sign, sign < 0, 50);
            pull.sample(233, 233, true, 50 + ms);
            pull.sample(233, 233 + 57 * sign, false, 50 + 2 * ms);
            int previous = 0;
            for (int t = 0; t < 600; t += ms) {
                const uint32_t now = 50 + 2 * ms + t;
                const int position = sign * pull.position(now);
                TEST_ASSERT_GREATER_OR_EQUAL_INT(previous, position);
                TEST_ASSERT_LESS_OR_EQUAL_INT(Swipe::travel, position);
                if (pull.finished(now))
                    TEST_ASSERT_EQUAL_INT(Swipe::travel, position);
                previous = position;
            }
            TEST_ASSERT_EQUAL_INT(Swipe::travel, previous);
        }
    }
}

static void test_sheet_interpolates_between_the_two_handles() {
    using namespace Dial;
    for (const int size : {466, 480}) {
        const int r = size / 2;
        const MenuSheet closed(size, 0), open(size, size);
        TEST_ASSERT_EQUAL_INT(r + pullTop, closed.handle);
        TEST_ASSERT_EQUAL_INT(0, closed.offset + r + standbyKey.bottom);
        TEST_ASSERT_EQUAL_INT(r + pullBottom, open.handle);
        TEST_ASSERT_EQUAL_INT(0, open.offset);
        TEST_ASSERT_EQUAL_INT(size, open.edge);
        TEST_ASSERT_EQUAL_INT(0, closed.strength);
        TEST_ASSERT_EQUAL_INT(0, open.strength);
        for (int amount = 1; amount <= size; ++amount) {
            const MenuSheet prev(size, amount - 1), pose(size, amount);
            TEST_ASSERT_INT_WITHIN(1, prev.handle, pose.handle);
            TEST_ASSERT_GREATER_OR_EQUAL_INT(prev.offset, pose.offset);
            TEST_ASSERT_GREATER_OR_EQUAL_INT(prev.dirtyHeight(), pose.dirtyHeight());
            TEST_ASSERT_LESS_OR_EQUAL_INT(size, pose.dirtyHeight());
            TEST_ASSERT_TRUE(pose.handle - pullHeight / 2 > pose.offset + r + standbyKey.bottom);
            TEST_ASSERT_TRUE(pose.handle + pullHeight / 2 < pose.edge);
            TEST_ASSERT_EQUAL_INT(0, pose.shade(pose.edge - 1));
            TEST_ASSERT_EQUAL_INT(0, pose.shade(pose.dirtyHeight()));
            for (int y = pose.edge; y < pose.dirtyHeight(); ++y)
                TEST_ASSERT_TRUE(pose.shade(y) >= pose.shade(y + 1) && pose.shade(y) < 32);
        }
    }
}

static void test_sheet_covers_brew_without_moving_its_pixels() {
    using namespace Dial;
    for (const int size : {466, 480}) {
        std::vector<uint16_t> brew(size * size), menu(size * size), row(size + 2);
        for (int i = 0; i < size * size; ++i) {
            brew[i] = uint16_t(1 + i % 32000);
            menu[i] = uint16_t(0x8000 | (i % 32000));
        }
        for (int amount = 0; amount <= size; ++amount) {
            const MenuSheet sheet(size, amount);
            for (int y = 0; y < size; ++y) {
                const int x = (y + amount) % 3 == 0 ? 0 : (y * 37 + amount) % size;
                const int count = !x ? size : std::min(17, size - x);
                row.front() = row[count + 1] = 0xffff;
                sheet.row(row.data() + 1, brew.data(), menu.data(), x, y, count);
                if (row.front() != 0xffff || row[count + 1] != 0xffff)
                    TEST_FAIL_MESSAGE("Sheet wrote beyond the dirty row");
                if (y >= sheet.edge) {
                    if (std::memcmp(&row[1], &brew[y * size + x], count * sizeof(uint16_t)))
                        TEST_FAIL_MESSAGE("An exposed Brew pixel moved");
                } else if (y - sheet.offset < size) {
                    if (std::memcmp(&row[1], &menu[(y - sheet.offset) * size + x], count * sizeof(uint16_t)))
                        TEST_FAIL_MESSAGE("Brew showed through the incoming menu");
                } else if (std::any_of(row.begin() + 1, row.begin() + 1 + count, [](uint16_t v) { return v != 0; }))
                    TEST_FAIL_MESSAGE("The gap below the grip must be opaque");
            }
        }
    }
}

static void test_cached_slides_copy_complete_and_partial_rows_in_every_direction() {
    for (const int size : {466, 480}) {
        std::vector<uint16_t> a(size * size), b(size * size), line(size + 2);
        for (int i = 0; i < size * size; ++i) {
            a[i] = uint16_t(i);
            b[i] = uint16_t(~i);
        }
        for (bool horizontal : {false, true}) {
            for (int offset = -size; offset <= size; ++offset) {
                const Dial::Slide slide{size, offset, horizontal};
                for (int y : {0, size / 2, size - 1}) {
                    for (int x : {0, 17, size / 2, size - 1}) {
                        const int n = x == 0 ? size : std::min(141, size - x);
                        line[0] = line[n + 1] = 0x5aa5;
                        slide.row(line.data() + 1, a.data(), b.data(), x, y, n);
                        if (line[0] != 0x5aa5 || line[n + 1] != 0x5aa5)
                            TEST_FAIL_MESSAGE("Transition wrote outside its invalidated scanline");
                        for (int i = 0; i < n; ++i) {
                            const int px = x + i - (horizontal ? offset : 0);
                            const int py = y - (horizontal ? 0 : offset);
                            const bool outside = px < 0 || py < 0 || px >= size || py >= size;
                            const int index = (py + size) % size * size + (px + size) % size;
                            if (line[i + 1] != (outside ? b : a)[index])
                                TEST_FAIL_MESSAGE("Wrong page or pixel at transition seam");
                        }
                    }
                }
            }
        }
    }
}

template <int rotation>
static void verifyWindow(const std::vector<uint16_t> &frame, int size, int x, int y, int width, int height) {
    std::vector<uint16_t> dest(2 + width * height, 0xf00d);
    DisplayRotation::copyWindow<rotation>(dest.data() + 1, frame.data(), size, x, y, width, height);
    TEST_ASSERT_EQUAL_HEX16(0xf00d, dest.front());
    TEST_ASSERT_EQUAL_HEX16(0xf00d, dest.back());
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            const int px = x + col, py = y + row;
            const int sx = rotation == 3 ? size - 1 - py : rotation == 2 ? size - 1 - px : py;
            const int sy = rotation == 3 ? px : rotation == 2 ? size - 1 - py : size - 1 - px;
            const uint16_t expected = frame[sy * size + sx];
            if (dest[1 + row * width + col] != expected)
                TEST_FAIL_MESSAGE("Rotated dirty rectangle differs from panelToLogical");
        }
    }
}

static void test_rotated_frame_and_partial_edges_match_panel_geometry() {
    for (int size : {466, 480}) {
        std::vector<uint16_t> frame(size * size);
        uint32_t seed = 0xedad39u;
        auto next = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return seed >> 8;
        };
        for (auto &v : frame)
            v = uint16_t(next());
        for (int n = 0; n < 128; ++n) {
            int x = n == 0 ? 0 : n == 1 ? size - 1 : next() % size;
            int y = n == 0 ? 0 : n == 1 ? size - 1 : next() % size;
            int w = n < 2 ? size - x : 1 + next() % (size - x);
            int h = n < 2 ? size - y : 1 + next() % (size - y);
            verifyWindow<1>(frame, size, x, y, w, h);
            verifyWindow<2>(frame, size, x, y, w, h);
            verifyWindow<3>(frame, size, x, y, w, h);
        }
    }
}

static void test_menu_fills_the_screen_without_crossing_the_rim_or_seams() {
    using namespace Dial;
    const auto brew = Rect::around(menuBrew);
    const auto steam = Rect::around(menuSteam);
    const auto water = Rect::around(menuWater);
    const auto machine = Rect::around(menuMachine);
    const auto standby = Rect::around(standbyKey);
    int live = 0;
    for (int y = -panelRadius; y < panelRadius; ++y) {
        for (int x = -panelRadius; x < panelRadius; ++x) {
            const int count = brew.contains(x, y) + steam.contains(x, y) + water.contains(x, y) +
                              machine.contains(x, y) + standby.contains(x, y);
            if (!count)
                continue;
            ++live;
            if (count != 1 || (2 * x + 1) * (2 * x + 1) + (2 * y + 1) * (2 * y + 1) > 4 * menuRadius * menuRadius)
                TEST_FAIL_MESSAGE("Menu hit outside of the visible shape or shared by multiple actions");
            if (y < menuStandby.top && x >= -gap && x < gap)
                TEST_FAIL_MESSAGE("The split between left and right must be inert");
            if (brew.contains(x, y) != steam.contains(-1 - x, y) || water.contains(x, y) != machine.contains(-1 - x, y))
                TEST_FAIL_MESSAGE("Asymmetric tile hit areas");
        }
    }
    TEST_ASSERT_GREATER_THAN_INT(145000, live);
    TEST_ASSERT_TRUE(water.contains(-228, 0));
    TEST_ASSERT_TRUE(machine.contains(227, 0));
    TEST_ASSERT_TRUE(brew.contains(-39, -223));
    TEST_ASSERT_TRUE(steam.contains(38, -223));
    TEST_ASSERT_TRUE(standby.contains(0, 174));
    TEST_ASSERT_FALSE(standby.contains(0, 226));
    for (int x = -pullWidth / 2; x <= pullWidth / 2; ++x)
        for (int y = pullBottom - 10; y <= pullBottom + 10; ++y)
            TEST_ASSERT_FALSE(standby.contains(x, y));
    TEST_ASSERT_FALSE(standby.contains(150, 205));
}

static void test_brew_and_setup_follow_their_curved_edges() {
    using namespace Dial;
    const auto brew = Rect::around(brewKey);
    const auto setup = Rect::around(brewRecipe);
    const auto stop = Rect::around(stopKey);
    TEST_ASSERT_TRUE(brew.contains(150, 122));
    TEST_ASSERT_TRUE(brew.contains(-151, 122));
    TEST_ASSERT_FALSE(brew.contains(150, 158));
    TEST_ASSERT_FALSE(brew.contains(0, 93));
    TEST_ASSERT_FALSE(setup.contains(0, 93));
    TEST_ASSERT_TRUE(setup.contains(-185, 55));
    TEST_ASSERT_TRUE(stop.contains(0, 200));
    for (const auto &key : {brew, setup, stop}) {
        for (int y = 0; y < panelRadius; ++y) {
            for (int x = -panelRadius; x < panelRadius; ++x) {
                if (!key.contains(x, y))
                    continue;
                if ((2 * x + 1) * (2 * x + 1) + (2 * y + 1) * (2 * y + 1) > 4 * instrumentRadius * instrumentRadius)
                    TEST_FAIL_MESSAGE("Touch region reaches the gauges");
            }
        }
    }
}

static void test_round_targets_reject_empty_corners() {
    using namespace Dial;
    const auto settings = Rect::rounded(169, -2, 58, 58, 1000);
    TEST_ASSERT_TRUE(settings.contains(169, -2));
    TEST_ASSERT_TRUE(settings.contains(197, -2));
    TEST_ASSERT_FALSE(settings.contains(197, 25));
    TEST_ASSERT_FALSE(settings.contains(140, -31));
    TEST_ASSERT_FALSE(settings.contains(198, -2));
    TEST_ASSERT_FALSE(Rect{}.contains(0, 0));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_live_weight_distinguishes_unavailable_from_zero);
    RUN_TEST(test_live_weight_keeps_signed_tenths_after_tare);
    RUN_TEST(test_menu_fills_the_screen_without_crossing_the_rim_or_seams);
    RUN_TEST(test_brew_and_setup_follow_their_curved_edges);
    RUN_TEST(test_round_targets_reject_empty_corners);
    RUN_TEST(test_tare_requires_a_live_reading_from_the_same_scale);
    RUN_TEST(test_tare_target_stays_on_the_numeric_scale_field);
    RUN_TEST(test_small_movements_preserve_taps);
    RUN_TEST(test_drag_cancels_tap_even_when_finger_returns);
    RUN_TEST(test_wrong_direction_short_and_diagonal_drags_never_switch);
    RUN_TEST(test_snap_is_monotonic_in_both_directions_across_wrap);
    RUN_TEST(test_full_extent_clamps_and_finishes);
    RUN_TEST(test_menu_requires_a_pull_from_the_top);
    RUN_TEST(test_drag_reversal_cannot_switch_to_opposite_action);
    RUN_TEST(test_faster_flick_preserves_velocity_without_overshoot);
    RUN_TEST(test_pull_opens_only_after_vertical_release);
    RUN_TEST(test_slow_redraws_land_once_without_reversing_or_overshooting);
    RUN_TEST(test_sheet_interpolates_between_the_two_handles);
    RUN_TEST(test_sheet_covers_brew_without_moving_its_pixels);
    RUN_TEST(test_cached_slides_copy_complete_and_partial_rows_in_every_direction);
    RUN_TEST(test_rotated_frame_and_partial_edges_match_panel_geometry);
    return UNITY_END();
}
