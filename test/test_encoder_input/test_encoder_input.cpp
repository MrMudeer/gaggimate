#include <unity.h>
#include "display/drivers/common/EncoderInput.h"
#include "display/ui/default/EncoderControls.h"
#include "display/core/ButtonHandler.cpp"

void setUp() {}
void tearDown() {}

void test_full_detents_and_reverse() {
    EncoderRotation decoder;
    decoder.reset(3);
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(0, decoder.update(0));
    TEST_ASSERT_EQUAL(0, decoder.update(1));
    TEST_ASSERT_EQUAL(1, decoder.update(3));
    TEST_ASSERT_EQUAL(0, decoder.update(1));
    TEST_ASSERT_EQUAL(0, decoder.update(0));
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(-1, decoder.update(3));
}

void test_bounce_and_direction_reversal_cancel() {
    EncoderRotation decoder;
    decoder.reset(3);
    for (int i = 0; i < 10; ++i) {
        TEST_ASSERT_EQUAL(0, decoder.update(2));
        TEST_ASSERT_EQUAL(0, decoder.update(3));
    }
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(0, decoder.update(0));
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(0, decoder.update(3));
}

void test_invalid_transition_discards_partial_detent() {
    EncoderRotation decoder;
    decoder.reset(3);
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(0, decoder.update(1)); // Both bits change.
    TEST_ASSERT_EQUAL(0, decoder.update(3));
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(0, decoder.update(0));
    TEST_ASSERT_EQUAL(1, decoder.update(1));
}

void test_half_detents() {
    EncoderRotation decoder(2);
    decoder.reset(3);
    TEST_ASSERT_EQUAL(0, decoder.update(2));
    TEST_ASSERT_EQUAL(1, decoder.update(0));
    TEST_ASSERT_EQUAL(0, decoder.update(1));
    TEST_ASSERT_EQUAL(1, decoder.update(3));
}

void test_button_boot_hold_bounce_and_release() {
    EncoderButton button;
    TEST_ASSERT_FALSE(button.update(true, 1000));
    TEST_ASSERT_FALSE(button.update(true, 2000));
    TEST_ASSERT_FALSE(button.update(false, 2010));
    TEST_ASSERT_FALSE(button.update(false, 2040));
    TEST_ASSERT_FALSE(button.update(true, 2050));
    TEST_ASSERT_FALSE(button.update(false, 2055));
    TEST_ASSERT_FALSE(button.update(true, 2060));
    TEST_ASSERT_FALSE(button.update(true, 2089));
    TEST_ASSERT_TRUE(button.update(true, 2090));
    TEST_ASSERT_TRUE(button.update(false, 2100));
    TEST_ASSERT_TRUE(button.update(true, 2110));
    TEST_ASSERT_TRUE(button.update(false, 2120));
    TEST_ASSERT_FALSE(button.update(false, 2150));
}

void test_button_timer_wrap() {
    EncoderButton button;
    button.update(false, 0);
    button.update(false, 30);
    TEST_ASSERT_FALSE(button.update(true, UINT32_MAX - 10));
    TEST_ASSERT_FALSE(button.update(true, 10));
    TEST_ASSERT_TRUE(button.update(true, 20));
}

using Action = EncoderFlush::Action;
void test_physical_brew_is_hold_only() {
    EncoderFlush gate;
    TEST_ASSERT_TRUE(encoderClickAction(EncoderPage::Brew) == EncoderAction::None);
    TEST_ASSERT_TRUE(encoderClickAction(EncoderPage::BrewStatus) == EncoderAction::BrewDismiss);
    TEST_ASSERT_TRUE(gate.update(true, true, true, false) == Action::Begin);
    TEST_ASSERT_TRUE(gate.update(true, true, false, true) == Action::None); // transitioned to status
    TEST_ASSERT_TRUE(gate.update(false, false, false, true) == Action::End);
    TEST_ASSERT_TRUE(gate.update(false, false, true, false) == Action::None);
    // Input loss or timeout can only stop. A fresh press is required.
    TEST_ASSERT_TRUE(gate.update(true, true, true, false) == Action::Begin);
    TEST_ASSERT_TRUE(gate.update(true, true, false, false) == Action::End);
    TEST_ASSERT_TRUE(gate.update(true, true, true, true) == Action::None);
    TEST_ASSERT_TRUE(gate.update(false, false, false, false) == Action::None);
    TEST_ASSERT_TRUE(gate.update(true, true, true, false) == Action::Begin);
    TEST_ASSERT_TRUE(gate.update(true, false, true, true) == Action::End);
    TEST_ASSERT_TRUE(gate.update(true, true, true, true) == Action::None);
}
void test_queue_cannot_replay_released_flush() {
    EncoderButtonQueue q;
    q.sample(false, 0);
    q.sample(false, 30);
    q.sample(true, 100);
    q.sample(true, 130);
    q.sample(false, 180);
    q.sample(false, 210);
    q.sample(true, 240);
    q.sample(true, 270);
    auto first = q.read(280);
    TEST_ASSERT_TRUE(first.pressed);
    TEST_ASSERT_FALSE(q.livePress());
    EncoderFlush gate;
    TEST_ASSERT_TRUE(gate.update(first.pressed, q.livePress(), true, false) == Action::None);
    auto release = q.read(281);
    TEST_ASSERT_FALSE(release.pressed);
    TEST_ASSERT_TRUE(gate.update(release.pressed, q.livePress(), true, false) == Action::None);
    auto second = q.read(282);
    TEST_ASSERT_TRUE(second.pressed);
    TEST_ASSERT_TRUE(q.livePress());
    TEST_ASSERT_TRUE(gate.update(second.pressed, q.livePress(), true, false) == Action::Begin);
}
void test_flush_inhibited_during_overlay_or_transition() {
    EncoderFlush gate;
    TEST_ASSERT_TRUE(gate.update(true, true, false, false) == Action::None);
    TEST_ASSERT_TRUE(gate.update(true, true, true, true) == Action::None);
    TEST_ASSERT_TRUE(gate.update(false, false, true, true) == Action::None);
    EncoderPress press;
    TEST_ASSERT_TRUE(press.update(true, 1, 2) == EncoderPress::Event::None);
    TEST_ASSERT_TRUE(press.update(false, 120, 3) == EncoderPress::Event::None);
}
void test_flush_queue_overflow_cancels() {
    EncoderButtonQueue q;
    q.sample(false, 0);
    q.sample(false, 30);
    for (int n = 0; n < 18; ++n) {
        q.sample(n % 2 == 0, 100 + n * 60);
        q.sample(n % 2 == 0, 140 + n * 60);
    }
    TEST_ASSERT_TRUE(q.read(1300).cancelled);
    TEST_ASSERT_FALSE(q.livePress());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_full_detents_and_reverse);
    RUN_TEST(test_bounce_and_direction_reversal_cancel);
    RUN_TEST(test_invalid_transition_discards_partial_detent);
    RUN_TEST(test_half_detents);
    RUN_TEST(test_button_boot_hold_bounce_and_release);
    RUN_TEST(test_button_timer_wrap);
    RUN_TEST(test_physical_brew_is_hold_only);
    RUN_TEST(test_queue_cannot_replay_released_flush);
    RUN_TEST(test_flush_inhibited_during_overlay_or_transition);
    RUN_TEST(test_flush_queue_overflow_cancels);
    return UNITY_END();
}
