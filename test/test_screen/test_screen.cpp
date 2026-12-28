#include <unity.h>
#include "ScreenSelector.h"

static ScreenSelector s;
static const uint32_t T0 = 3000;  // boot time

void setUp() { s = ScreenSelector(); s.begin(T0); }
void tearDown() {}

// Messages end up to 1 ms late: the end time is odd so 0 can mean "none"

// First screen drawn from `from` to `to` in 10 ms steps, NONE if nothing
static Screen firstDraw(uint32_t from, uint32_t to) {
    for (uint32_t t = from; t <= to; t += 10) {
        const Screen d = s.tick(t);
        if (d != Screen::NONE) return d;
    }
    return Screen::NONE;
}

void test_boot_shows_wifi_screen_then_vtx() {
    TEST_ASSERT_EQUAL(Screen::NONE, s.tick(T0));
    TEST_ASSERT_EQUAL(Screen::WIFI, s.tick(T0 + ScreenSelector::INTERVAL_MS + 1));
    s.tick(T0 + ScreenSelector::BOOT_WIFI_MS - 10);
    TEST_ASSERT_EQUAL(Screen::WIFI, s.current());
    s.tick(T0 + ScreenSelector::BOOT_WIFI_MS + 1);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
}

void test_redraws_every_interval() {
    uint32_t t = T0 + ScreenSelector::INTERVAL_MS + 1;
    TEST_ASSERT_EQUAL(Screen::WIFI, s.tick(t));
    TEST_ASSERT_EQUAL(Screen::NONE, s.tick(t + ScreenSelector::INTERVAL_MS));
    TEST_ASSERT_EQUAL(Screen::WIFI, s.tick(t + ScreenSelector::INTERVAL_MS + 1));
}

void test_short_press_cycles_vtx_wifi_off_and_redraws_now() {
    s.tick(T0 + 10);
    s.switchScreen();  // from the boot Wi-Fi screen
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(T0 + 20));
    s.switchScreen();
    TEST_ASSERT_EQUAL(Screen::VTX, s.tick(T0 + 30));
    s.switchScreen();
    TEST_ASSERT_EQUAL(Screen::WIFI, s.tick(T0 + 40));
    s.switchScreen();
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(T0 + 50));
}

void test_short_press_ends_boot_screen_timer() {
    s.switchScreen();  // to off
    s.switchScreen();  // to VTX
    s.switchScreen();  // back to Wi-Fi: should stay there past the boot timeout
    s.tick(T0 + ScreenSelector::BOOT_WIFI_MS + 100);
    TEST_ASSERT_EQUAL(Screen::WIFI, s.current());
}

void test_message_holds_display_then_redraws_at_once() {
    const uint32_t m = T0 + 1000;
    s.message(m, false);
    TEST_ASSERT_EQUAL(Screen::NONE, firstDraw(m, m + ScreenSelector::MESSAGE_MS - 10));
    TEST_ASSERT_EQUAL(Screen::WIFI, s.tick(m + ScreenSelector::MESSAGE_MS + 1));
}

void test_short_press_cancels_message() {
    s.message(T0 + 100, false);
    s.switchScreen();
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(T0 + 110));
}

void test_boot_timeout_during_message_shows_vtx_after_it() {
    const uint32_t m = T0 + ScreenSelector::BOOT_WIFI_MS - 500;
    s.message(m, false);
    TEST_ASSERT_EQUAL(Screen::NONE, firstDraw(m, m + ScreenSelector::MESSAGE_MS - 10));
    TEST_ASSERT_EQUAL(Screen::VTX, s.tick(m + ScreenSelector::MESSAGE_MS + 1));
}

void test_works_across_millis_wrap() {
    const uint32_t boot = 0xFFFFFFFFu - 5000;
    s.begin(boot);
    s.tick(boot + ScreenSelector::BOOT_WIFI_MS);  // wraps past 0
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
    const uint32_t m = boot + 3000;  // message ends after the wrap
    s.message(m, false);
    TEST_ASSERT_EQUAL(Screen::NONE, s.tick(m + 1000));
    TEST_ASSERT_EQUAL(Screen::VTX, s.tick(m + ScreenSelector::MESSAGE_MS + 1));
}

static const uint32_t OFF_AT = T0 + ScreenSelector::AUTO_OFF_MS;

void test_auto_off_after_a_minute_powers_down_once() {
    s.tick(OFF_AT - 10);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(OFF_AT + 1));
    TEST_ASSERT_EQUAL(Screen::NONE, firstDraw(OFF_AT + 10, OFF_AT + 5000));
    TEST_ASSERT_EQUAL(Screen::OFF, s.current());
}

void test_press_wakes_to_vtx_and_stays_on() {
    s.tick(OFF_AT + 1);
    s.switchScreen();
    TEST_ASSERT_EQUAL(Screen::VTX, s.tick(OFF_AT + 10));
    // Never auto-off again, however long it runs
    s.tick(OFF_AT + 10 * ScreenSelector::AUTO_OFF_MS);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
}

void test_press_before_timeout_cancels_auto_off() {
    s.switchScreen();  // off
    s.switchScreen();  // VTX
    s.tick(OFF_AT + 100);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
}

void test_automatic_message_not_shown_while_off() {
    s.tick(OFF_AT + 1);
    TEST_ASSERT_FALSE(s.message(OFF_AT + 100, false));
    TEST_ASSERT_EQUAL(Screen::NONE, firstDraw(OFF_AT + 110, OFF_AT + 5000));
}

void test_button_message_shows_while_off_then_powers_down_again() {
    s.tick(OFF_AT + 1);
    const uint32_t m = OFF_AT + 100;
    TEST_ASSERT_TRUE(s.message(m, true));
    TEST_ASSERT_EQUAL(Screen::NONE, firstDraw(m, m + ScreenSelector::MESSAGE_MS - 10));
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(m + ScreenSelector::MESSAGE_MS + 1));
    TEST_ASSERT_EQUAL(Screen::OFF, s.current());
}

void test_auto_off_during_message_waits_for_it() {
    const uint32_t m = OFF_AT - 500;
    TEST_ASSERT_TRUE(s.message(m, false));
    TEST_ASSERT_EQUAL(Screen::NONE, firstDraw(m, m + ScreenSelector::MESSAGE_MS - 10));
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(m + ScreenSelector::MESSAGE_MS + 1));
}

void test_vtx_change_wakes_off_display_for_a_minute() {
    s.tick(OFF_AT + 1);
    const uint32_t w = OFF_AT + 5000;
    s.wake(w);
    TEST_ASSERT_EQUAL(Screen::VTX, s.tick(w + 10));
    s.tick(w + ScreenSelector::AUTO_OFF_MS - 10);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(w + ScreenSelector::AUTO_OFF_MS + 1));
}

void test_vtx_change_restarts_the_minute() {
    const uint32_t w = OFF_AT - 1000;  // still in the first minute
    s.wake(w);
    s.tick(OFF_AT + 100);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
    s.tick(w + ScreenSelector::AUTO_OFF_MS + 1);
    TEST_ASSERT_EQUAL(Screen::OFF, s.current());
}

void test_vtx_change_keeps_boot_wifi_screen() {
    s.wake(T0 + 500);
    TEST_ASSERT_EQUAL(Screen::WIFI, s.current());
}

void test_vtx_change_leaves_user_wake_on() {
    s.tick(OFF_AT + 1);
    s.switchScreen();  // user wakes: VTX, stays on
    s.wake(OFF_AT + 100);
    s.tick(OFF_AT + 100 + 2 * ScreenSelector::AUTO_OFF_MS);
    TEST_ASSERT_EQUAL(Screen::VTX, s.current());
}

void test_vtx_change_wakes_after_user_turned_it_off() {
    s.switchScreen();  // off, by the user
    const uint32_t w = T0 + 1000;
    s.wake(w);
    TEST_ASSERT_EQUAL(Screen::VTX, s.tick(w + 10));
    TEST_ASSERT_EQUAL(Screen::OFF, s.tick(w + ScreenSelector::AUTO_OFF_MS + 1));
}

void test_press_during_vtx_wake_keeps_it_on() {
    s.tick(OFF_AT + 1);
    s.wake(OFF_AT + 100);
    s.switchScreen();  // VTX -> Wi-Fi, now the user's choice
    s.tick(OFF_AT + 100 + 2 * ScreenSelector::AUTO_OFF_MS);
    TEST_ASSERT_EQUAL(Screen::WIFI, s.current());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_boot_shows_wifi_screen_then_vtx);
    RUN_TEST(test_redraws_every_interval);
    RUN_TEST(test_short_press_cycles_vtx_wifi_off_and_redraws_now);
    RUN_TEST(test_short_press_ends_boot_screen_timer);
    RUN_TEST(test_message_holds_display_then_redraws_at_once);
    RUN_TEST(test_short_press_cancels_message);
    RUN_TEST(test_boot_timeout_during_message_shows_vtx_after_it);
    RUN_TEST(test_works_across_millis_wrap);
    RUN_TEST(test_auto_off_after_a_minute_powers_down_once);
    RUN_TEST(test_press_wakes_to_vtx_and_stays_on);
    RUN_TEST(test_press_before_timeout_cancels_auto_off);
    RUN_TEST(test_automatic_message_not_shown_while_off);
    RUN_TEST(test_button_message_shows_while_off_then_powers_down_again);
    RUN_TEST(test_auto_off_during_message_waits_for_it);
    RUN_TEST(test_vtx_change_wakes_off_display_for_a_minute);
    RUN_TEST(test_vtx_change_restarts_the_minute);
    RUN_TEST(test_vtx_change_keeps_boot_wifi_screen);
    RUN_TEST(test_vtx_change_leaves_user_wake_on);
    RUN_TEST(test_vtx_change_wakes_after_user_turned_it_off);
    RUN_TEST(test_press_during_vtx_wake_keeps_it_on);
    return UNITY_END();
}
