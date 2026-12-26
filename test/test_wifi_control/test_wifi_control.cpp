#include <unity.h>
#include "ButtonGesture.h"
#include "WifiPolicy.h"
#include "WifiControl.h"
#include <string.h>

// ── ButtonGesture ────────────────────────────────────────────────────

// Feeds `pressed` every 10 ms from `from` to `to` (inclusive); returns the
// first gesture reported, and its time in *at.
static Gesture hold(ButtonGesture& b, bool pressed, uint32_t from, uint32_t to,
                    uint32_t* at = nullptr) {
    Gesture first = Gesture::NONE;
    // Counts steps rather than comparing t to `to`, which breaks across a wrap
    for (uint32_t i = 0, t = from; i <= (to - from) / 10; i++, t += 10) {
        const Gesture g = b.update(pressed, t);
        if (g != Gesture::NONE && first == Gesture::NONE) {
            first = g;
            if (at) *at = t;
        }
    }
    return first;
}

static ButtonGesture idleButton() {
    ButtonGesture b;
    hold(b, false, 0, 100);
    return b;
}

void test_short_press_reported_on_release() {
    ButtonGesture b = idleButton();
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, true, 110, 400));
    TEST_ASSERT_EQUAL(Gesture::SHORT_PRESS, hold(b, false, 410, 600));
}

void test_bounce_is_not_a_press() {
    ButtonGesture b = idleButton();
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, true, 110, 130));  // 30 ms < debounce
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, false, 140, 500));
}

void test_long_press_fires_once_while_held() {
    ButtonGesture b = idleButton();
    uint32_t at = 0;
    TEST_ASSERT_EQUAL(Gesture::LONG_PRESS, hold(b, true, 110, 5000, &at));
    TEST_ASSERT_UINT32_WITHIN(10, 110 + ButtonGesture::LONG_MS, at);
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, true, 5010, 9000));
    // Letting go after a long press is not also a short press
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, false, 9010, 9500));
}

void test_release_between_short_and_long_does_nothing() {
    ButtonGesture b = idleButton();
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, true, 110, 1500));
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, false, 1510, 2000));
}

void test_button_held_at_start_ignored_until_released() {
    ButtonGesture b;
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, true, 0, 5000));
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, false, 5010, 5200));
    // Works normally afterwards
    TEST_ASSERT_EQUAL(Gesture::NONE, hold(b, true, 5210, 5400));
    TEST_ASSERT_EQUAL(Gesture::SHORT_PRESS, hold(b, false, 5410, 5600));
}

void test_gestures_across_millis_wrap() {
    ButtonGesture b;
    const uint32_t base = 0xFFFFFF00u;
    hold(b, false, base, base + 100);
    uint32_t at = 0;
    TEST_ASSERT_EQUAL(Gesture::LONG_PRESS, hold(b, true, base + 110, base + 3000, &at));
}

// ── WifiPolicy ───────────────────────────────────────────────────────

void test_wifi_starts_on() {
    WifiPolicy p;
    TEST_ASSERT_TRUE(p.wantOn());
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(0, false, true));
}

void test_auto_off_after_grace_period() {
    WifiPolicy p;
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(1000, true, true));
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE,
                      p.tick(1000 + WifiPolicy::LINK_GRACE_MS - 1, true, true));
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_OFF,
                      p.tick(1000 + WifiPolicy::LINK_GRACE_MS, true, true));
    TEST_ASSERT_FALSE(p.wantOn());
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(9000, true, true));
}

void test_link_blip_restarts_grace_period() {
    WifiPolicy p;
    p.tick(0, true, true);
    p.tick(2000, false, true);
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(2500, true, true));
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(5000, true, true));
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_OFF, p.tick(5500, true, true));
}

void test_auto_off_disabled_keeps_wifi_on() {
    WifiPolicy p;
    p.tick(0, true, false);
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(60000, true, false));
    TEST_ASSERT_TRUE(p.wantOn());
}

void test_enabling_auto_off_while_linked_applies() {
    WifiPolicy p;
    p.tick(0, true, false);
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_OFF, p.tick(10000, true, true));
}

void test_manual_on_overrides_auto_off() {
    WifiPolicy p;
    p.tick(0, true, true);
    p.tick(WifiPolicy::LINK_GRACE_MS, true, true);  // auto-off
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_ON, p.toggle());
    TEST_ASSERT_TRUE(p.manualOn());
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(60000, true, true));
    TEST_ASSERT_TRUE(p.wantOn());
}

void test_manual_off_and_on_again() {
    WifiPolicy p;
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_OFF, p.toggle());
    TEST_ASSERT_FALSE(p.wantOn());
    TEST_ASSERT_FALSE(p.manualOn());
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_ON, p.toggle());
    TEST_ASSERT_TRUE(p.wantOn());
}

void test_lost_link_does_not_turn_wifi_back_on() {
    WifiPolicy p;
    p.tick(0, true, true);
    p.tick(WifiPolicy::LINK_GRACE_MS, true, true);
    TEST_ASSERT_EQUAL(WifiPolicy::Action::NONE, p.tick(10000, false, true));
    TEST_ASSERT_FALSE(p.wantOn());
}

// ── WifiControl ──────────────────────────────────────────────────────

// Records every radio call, in order, as one string
struct CallLog {
    char text[128] = "";
    CallLog& operator+=(const char* s) { strncat(text, s, sizeof(text) - strlen(text) - 1); return *this; }
    const char* c_str() const { return text; }
};

class FakeRadio : public WifiRadio {
public:
    CallLog log;
    bool connected = false;
    void startStation() override { log += "sta "; }
    bool stationConnected() override { return connected; }
    void stationReady() override { log += "ready "; }
    void startHotspot() override { log += "ap "; }
    void stop() override { log += "stop "; }
};

static FakeRadio* gRadio;
static void beforeOff() { gRadio->log += "close "; }

static WifiControl::Settings client(bool haveNetwork = true) {
    WifiControl::Settings s;
    s.clientMode = true;
    s.haveNetwork = haveNetwork;
    s.joinTimeoutMs = 1000;
    return s;
}

void test_hotspot_mode_starts_hotspot() {
    FakeRadio r; WifiControl w(r);
    w.begin(WifiControl::Settings{}, 0);
    TEST_ASSERT_EQUAL_STRING("ap ", r.log.c_str());
    TEST_ASSERT_EQUAL(WifiControl::State::AP, w.state());
}

void test_client_mode_without_network_starts_hotspot() {
    FakeRadio r; WifiControl w(r);
    w.begin(client(false), 0);
    TEST_ASSERT_EQUAL_STRING("ap ", r.log.c_str());
}

void test_client_mode_joins_network() {
    FakeRadio r; WifiControl w(r);
    w.begin(client(), 0);
    TEST_ASSERT_EQUAL(WifiControl::State::CONNECTING, w.state());
    w.tick(100, false, true);
    TEST_ASSERT_EQUAL(WifiControl::State::CONNECTING, w.state());
    r.connected = true;
    w.tick(200, false, true);
    TEST_ASSERT_EQUAL(WifiControl::State::STATION, w.state());
    TEST_ASSERT_EQUAL_STRING("sta ready ", r.log.c_str());
}

void test_join_timeout_falls_back_to_hotspot() {
    FakeRadio r; WifiControl w(r);
    w.begin(client(), 0);
    w.tick(1000, false, true);
    TEST_ASSERT_EQUAL(WifiControl::State::CONNECTING, w.state());
    w.tick(1001, false, true);
    TEST_ASSERT_EQUAL(WifiControl::State::AP, w.state());
    TEST_ASSERT_EQUAL_STRING("sta ap ", r.log.c_str());
}

void test_off_closes_clients_before_stopping_radio() {
    FakeRadio r; gRadio = &r;
    WifiControl w(r, beforeOff);
    w.begin(WifiControl::Settings{}, 0);
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_OFF, w.toggle(10));
    TEST_ASSERT_EQUAL_STRING("ap close stop ", r.log.c_str());
    TEST_ASSERT_FALSE(w.isOn());
}

void test_auto_off_turns_radio_off() {
    FakeRadio r; gRadio = &r;
    WifiControl w(r, beforeOff);
    w.begin(WifiControl::Settings{}, 0);
    w.tick(0, true, true);
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_OFF, w.tick(WifiPolicy::LINK_GRACE_MS, true, true));
    TEST_ASSERT_EQUAL_STRING("ap close stop ", r.log.c_str());
    TEST_ASSERT_EQUAL(WifiControl::State::OFF, w.state());
}

void test_toggle_back_on_rejoins_without_blocking() {
    FakeRadio r; WifiControl w(r);
    w.begin(client(), 0);
    r.connected = true;
    w.tick(10, false, false);
    w.toggle(20);
    r.connected = false;
    TEST_ASSERT_EQUAL(WifiPolicy::Action::TURN_ON, w.toggle(5000));
    TEST_ASSERT_EQUAL(WifiControl::State::CONNECTING, w.state());
    w.tick(6001, false, false);  // join timeout counts from the re-enable
    TEST_ASSERT_EQUAL(WifiControl::State::AP, w.state());
    TEST_ASSERT_EQUAL_STRING("sta ready stop sta ap ", r.log.c_str());
}

void test_auto_off_while_joining_stops_radio() {
    FakeRadio r; WifiControl w(r);
    w.begin(client(), 0);
    w.tick(0, true, true);
    w.tick(WifiPolicy::LINK_GRACE_MS - 1, true, true);  // falls back to AP at 1001
    w.tick(WifiPolicy::LINK_GRACE_MS, true, true);
    TEST_ASSERT_EQUAL(WifiControl::State::OFF, w.state());
    TEST_ASSERT_EQUAL_STRING("sta ap stop ", r.log.c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_short_press_reported_on_release);
    RUN_TEST(test_bounce_is_not_a_press);
    RUN_TEST(test_long_press_fires_once_while_held);
    RUN_TEST(test_release_between_short_and_long_does_nothing);
    RUN_TEST(test_button_held_at_start_ignored_until_released);
    RUN_TEST(test_gestures_across_millis_wrap);
    RUN_TEST(test_wifi_starts_on);
    RUN_TEST(test_auto_off_after_grace_period);
    RUN_TEST(test_link_blip_restarts_grace_period);
    RUN_TEST(test_auto_off_disabled_keeps_wifi_on);
    RUN_TEST(test_enabling_auto_off_while_linked_applies);
    RUN_TEST(test_manual_on_overrides_auto_off);
    RUN_TEST(test_manual_off_and_on_again);
    RUN_TEST(test_lost_link_does_not_turn_wifi_back_on);
    RUN_TEST(test_hotspot_mode_starts_hotspot);
    RUN_TEST(test_client_mode_without_network_starts_hotspot);
    RUN_TEST(test_client_mode_joins_network);
    RUN_TEST(test_join_timeout_falls_back_to_hotspot);
    RUN_TEST(test_off_closes_clients_before_stopping_radio);
    RUN_TEST(test_auto_off_turns_radio_off);
    RUN_TEST(test_toggle_back_on_rejoins_without_blocking);
    RUN_TEST(test_auto_off_while_joining_stops_radio);
    return UNITY_END();
}
