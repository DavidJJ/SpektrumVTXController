#include <unity.h>
#include "VtxController.h"

// Fake VTX: getSettings() reports `state`; set commands are recorded and, when
// `obey` is set, applied to `state` the way a real VTX would.
class FakeVtx : public VtxProtocol {
public:
    VtxStatus state{};
    bool online   = true;
    bool obey     = true;
    int  begins   = 0;
    int  reads    = 0;
    int  freqSets = 0;
    int  powerSets = 0;
    int  pitSets  = 0;
    uint16_t lastFreq  = 0;
    uint16_t lastPower = 0;

    void begin() override { begins++; }
    bool getSettings(VtxStatus& out) override {
        reads++;
        if (!online) return false;
        out = state;
        return true;
    }
    bool setChannel(uint8_t, uint8_t) override { return false; }
    bool setFrequency(uint16_t f, uint8_t b, uint8_t c) override {
        freqSets++; lastFreq = f; lastBand = b; lastChannel = c;
        if (obey) {
            state.freqMhz = f;
            if (reportsChannel) { state.band = b; state.channel = c; }
        }
        return online;
    }
    // Pretend the VTX has a native table that matches the default frequency table
    bool reportsChannel = false;
    bool isNativeChannel(uint8_t b, uint8_t c, uint16_t f) const override {
        return reportsChannel && b < VTX_NUM_BANDS && c < VTX_NUM_CHANNELS && f == nativeFreq(b, c);
    }
    static uint16_t nativeFreq(uint8_t b, uint8_t c) {
        VtxConfig d; d.loadDefaults();
        return d.freqTable[b][c];
    }
    uint8_t lastBand = VTX_NO_CHANNEL;
    uint8_t lastChannel = VTX_NO_CHANNEL;
    bool setPower(uint16_t p) override {
        powerSets++; lastPower = p;
        if (obey) state.powerValue = p;
        return online;
    }
    bool setPitMode(bool e) override {
        pitSets++;
        if (obey) state.pitMode = e;
        return online;
    }
    int busOps() const { return reads + freqSets + powerSets + pitSets; }
};

static VtxConfig cfg;
static FakeVtx*  vtx;
static VtxController* ctl;
static uint32_t  now;

// Advances time in CMD_GAP_MS steps, ticking each time.
static void run(uint32_t ms) {
    const uint32_t end = now + ms;
    while (now < end) {
        now += VtxController::CMD_GAP_MS;
        ctl->tick(now);
    }
}

void setUp() {
    cfg.loadDefaults();
    vtx = new FakeVtx();
    vtx->state.freqMhz    = 5800;
    vtx->state.powerValue = 1;
    vtx->state.band       = VTX_NO_CHANNEL;
    vtx->state.channel    = VTX_NO_CHANNEL;
    ctl = new VtxController(cfg);
    ctl->begin(vtx);
    now = 1000;
}

void tearDown() {
    delete ctl;
    delete vtx;
}

void test_begin_starts_driver() {
    TEST_ASSERT_EQUAL(1, vtx->begins);
}

void test_first_tick_reads_settings() {
    ctl->tick(now);
    TEST_ASSERT_EQUAL(1, vtx->reads);
    TEST_ASSERT_TRUE(ctl->hasStatus());
    TEST_ASSERT_EQUAL_UINT16(5800, ctl->status().freqMhz);
    TEST_ASSERT_TRUE(ctl->linked(now));
}

void test_offline_vtx_does_not_block_and_backs_off() {
    vtx->online = false;
    ctl->tick(now);
    TEST_ASSERT_EQUAL(1, vtx->reads);
    TEST_ASSERT_FALSE(ctl->hasStatus());
    TEST_ASSERT_FALSE(ctl->linked(now));
    ctl->tick(now + VtxController::OFFLINE_RETRY_MS - 1);
    TEST_ASSERT_EQUAL(1, vtx->reads);
    ctl->tick(now + VtxController::OFFLINE_RETRY_MS);
    TEST_ASSERT_EQUAL(2, vtx->reads);
}

void test_vtx_found_later_links() {
    vtx->online = false;
    ctl->tick(now);
    vtx->online = true;
    now += VtxController::OFFLINE_RETRY_MS;
    ctl->tick(now);
    TEST_ASSERT_TRUE(ctl->linked(now));
}

void test_heartbeat_keeps_link_alive_while_idle() {
    run(10000);
    TEST_ASSERT_TRUE(ctl->linked(now));
    TEST_ASSERT_GREATER_OR_EQUAL(9, vtx->reads);
    TEST_ASSERT_LESS_OR_EQUAL(11, vtx->reads);
}

void test_link_drops_when_vtx_stops_answering() {
    run(1000);
    vtx->online = false;
    run(VtxController::LINK_TIMEOUT_MS + 1000);
    TEST_ASSERT_FALSE(ctl->linked(now));
    TEST_ASSERT_TRUE(ctl->hasStatus());  // last known settings are kept
}

void test_request_channel_sets_table_frequency_and_rereads() {
    run(400);
    TEST_ASSERT_TRUE(ctl->requestChannel(1, 7));  // Raceband 8
    run(1000);
    TEST_ASSERT_EQUAL(1, vtx->freqSets);
    TEST_ASSERT_EQUAL_UINT16(5917, vtx->lastFreq);
    TEST_ASSERT_EQUAL_UINT16(5917, ctl->status().freqMhz);
}

void test_request_uses_user_frequency_table() {
    cfg.freqTable[0][0] = 5555;
    run(400);
    ctl->requestChannel(0, 0);
    run(1000);
    TEST_ASSERT_EQUAL_UINT16(5555, vtx->lastFreq);
}

void test_repeated_requests_send_nothing_once_matched() {
    run(400);
    for (int i = 0; i < 50; i++) {
        ctl->requestChannel(1, 7);
        ctl->requestPowerLevel(3);
        run(VtxController::CMD_GAP_MS);
    }
    TEST_ASSERT_EQUAL(1, vtx->freqSets);
    TEST_ASSERT_EQUAL(1, vtx->powerSets);
}

void test_no_command_when_vtx_already_matches() {
    run(400);
    ctl->requestChannel(0, 3);  // Fatshark 4 = 5800, already there
    run(2000);
    TEST_ASSERT_EQUAL(0, vtx->freqSets);
}

void test_power_level_goes_through_power_map() {
    cfg.vtxPowerMap[4].outputValue = 26;
    run(400);
    TEST_ASSERT_TRUE(ctl->requestPowerLevel(4));
    run(1000);
    TEST_ASSERT_EQUAL_UINT16(26, vtx->lastPower);
}

void test_out_of_range_requests_are_rejected() {
    TEST_ASSERT_FALSE(ctl->requestChannel(VTX_NUM_BANDS, 0));
    TEST_ASSERT_FALSE(ctl->requestChannel(0, VTX_NUM_CHANNELS));
    TEST_ASSERT_FALSE(ctl->requestPowerLevel(VTX_POWER_LEVELS));
    run(2000);
    TEST_ASSERT_EQUAL(0, vtx->freqSets + vtx->powerSets);
}

void test_retries_are_capped_when_vtx_ignores_command() {
    vtx->obey = false;
    run(400);
    ctl->requestChannel(1, 7);
    run(20000);
    TEST_ASSERT_EQUAL(VtxController::MAX_RETRIES, vtx->freqSets);
}

void test_new_request_resets_retry_budget() {
    vtx->obey = false;
    run(400);
    ctl->requestChannel(1, 7);
    run(20000);
    ctl->requestChannel(1, 6);
    run(20000);
    TEST_ASSERT_EQUAL(2 * VtxController::MAX_RETRIES, vtx->freqSets);
}

void test_pit_mode_request() {
    run(400);
    ctl->requestPitMode(true);
    run(1000);
    TEST_ASSERT_EQUAL(1, vtx->pitSets);
    TEST_ASSERT_TRUE(ctl->status().pitMode);
}

void test_power_not_forced_while_pit_wanted() {
    run(400);
    ctl->requestPowerLevel(3);
    ctl->requestPitMode(true);
    run(1000);
    vtx->state.powerValue = 0;  // e.g. SmartAudio 2.1 pit = 0 dBm
    const int before = vtx->powerSets;
    run(3000);
    TEST_ASSERT_EQUAL(before, vtx->powerSets);
}

void test_one_bus_op_per_gap() {
    run(400);
    ctl->requestChannel(1, 7);
    ctl->requestPowerLevel(5);
    ctl->requestPitMode(true);
    const int before = vtx->busOps();
    ctl->tick(now + VtxController::CMD_GAP_MS);
    ctl->tick(now + VtxController::CMD_GAP_MS);
    ctl->tick(now + VtxController::CMD_GAP_MS + 1);
    TEST_ASSERT_EQUAL(before + 1, vtx->busOps());
}

void test_every_set_is_followed_by_a_read() {
    run(400);
    ctl->requestChannel(1, 7);
    const int readsBefore = vtx->reads;
    now += VtxController::CMD_GAP_MS; ctl->tick(now);  // set freq
    TEST_ASSERT_EQUAL(1, vtx->freqSets);
    now += VtxController::CMD_GAP_MS; ctl->tick(now);  // read back
    TEST_ASSERT_EQUAL(readsBefore + 1, vtx->reads);
}

void test_power_level_for_reverse_lookup() {
    cfg.vtxPowerMap[6].outputValue = 777;
    TEST_ASSERT_EQUAL_UINT8(6, ctl->powerLevelFor(777));
    TEST_ASSERT_EQUAL_UINT8(VtxController::NO_POWER_LEVEL, ctl->powerLevelFor(9999));
}

void test_no_driver_is_harmless() {
    VtxController idle(cfg);
    idle.begin(nullptr);
    idle.tick(1000);
    TEST_ASSERT_FALSE(idle.hasStatus());
}

void test_sync_no_request_before_any_request() {
    run(1000);
    TEST_ASSERT_EQUAL(VtxController::Sync::NoRequest, ctl->sync());
}

void test_sync_pending_then_confirmed() {
    run(400);
    ctl->requestChannel(1, 7);
    TEST_ASSERT_EQUAL(VtxController::Sync::Pending, ctl->sync());
    now += VtxController::CMD_GAP_MS; ctl->tick(now);  // set sent, not yet read back
    TEST_ASSERT_EQUAL(VtxController::Sync::Pending, ctl->sync());
    now += VtxController::CMD_GAP_MS; ctl->tick(now);  // read back
    TEST_ASSERT_EQUAL(VtxController::Sync::Confirmed, ctl->sync());
}

void test_sync_stays_confirmed_across_heartbeats() {
    run(400);
    ctl->requestChannel(1, 7);
    run(1000);
    for (int i = 0; i < 30; i++) {
        run(VtxController::CMD_GAP_MS);
        TEST_ASSERT_EQUAL(VtxController::Sync::Confirmed, ctl->sync());
    }
}

void test_sync_failed_when_vtx_ignores_command() {
    vtx->obey = false;
    run(400);
    ctl->requestChannel(1, 7);
    run(20000);
    TEST_ASSERT_EQUAL(VtxController::Sync::Failed, ctl->sync());
}

void test_request_reports_wanted_values() {
    cfg.vtxPowerMap[3].outputValue = 23;
    ctl->requestChannel(1, 0);
    ctl->requestPowerLevel(3);
    TEST_ASSERT_TRUE(ctl->request().hasFreq);
    TEST_ASSERT_EQUAL_UINT16(5658, ctl->request().freqMhz);
    TEST_ASSERT_TRUE(ctl->request().hasPower);
    TEST_ASSERT_EQUAL_UINT16(23, ctl->request().powerValue);
    TEST_ASSERT_FALSE(ctl->request().hasPit);
}

void test_set_frequency_passes_band_and_channel() {
    run(400);
    ctl->requestChannel(1, 6);  // R7
    run(1000);
    TEST_ASSERT_EQUAL_UINT8(1, vtx->lastBand);
    TEST_ASSERT_EQUAL_UINT8(6, vtx->lastChannel);
}

void test_same_frequency_other_channel_is_corrected() {
    // VTX sits on F8 (5880); R7 is also 5880 and must still be sent
    vtx->reportsChannel = true;
    vtx->state.freqMhz  = 5880;
    vtx->state.band     = 0;  // F
    vtx->state.channel  = 7;  // 8
    run(400);
    ctl->requestChannel(1, 6);  // R7
    run(1000);
    TEST_ASSERT_EQUAL(1, vtx->freqSets);
    TEST_ASSERT_EQUAL_UINT8(1, ctl->status().band);
    TEST_ASSERT_EQUAL_UINT8(6, ctl->status().channel);
    TEST_ASSERT_EQUAL(VtxController::Sync::Confirmed, ctl->sync());
}

void test_custom_frequency_does_not_chase_channel() {
    // A custom table entry the VTX's own table can't produce: matching MHz is enough
    cfg.freqTable[1][6] = 5555;
    vtx->reportsChannel = true;
    vtx->state.freqMhz  = 5555;
    vtx->state.band     = 0;
    vtx->state.channel  = 0;
    run(400);
    ctl->requestChannel(1, 6);
    run(3000);
    TEST_ASSERT_EQUAL(0, vtx->freqSets);
    TEST_ASSERT_EQUAL(VtxController::Sync::Confirmed, ctl->sync());
}

void test_empty_table_slot_is_rejected() {
    cfg.freqTable[2][3] = 0;  // deleted in the web UI
    run(400);
    TEST_ASSERT_FALSE(ctl->requestChannel(2, 3));
    run(2000);
    TEST_ASSERT_EQUAL(0, vtx->freqSets);
    TEST_ASSERT_EQUAL(VtxController::Sync::NoRequest, ctl->sync());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_begin_starts_driver);
    RUN_TEST(test_first_tick_reads_settings);
    RUN_TEST(test_offline_vtx_does_not_block_and_backs_off);
    RUN_TEST(test_vtx_found_later_links);
    RUN_TEST(test_heartbeat_keeps_link_alive_while_idle);
    RUN_TEST(test_link_drops_when_vtx_stops_answering);
    RUN_TEST(test_request_channel_sets_table_frequency_and_rereads);
    RUN_TEST(test_request_uses_user_frequency_table);
    RUN_TEST(test_repeated_requests_send_nothing_once_matched);
    RUN_TEST(test_no_command_when_vtx_already_matches);
    RUN_TEST(test_power_level_goes_through_power_map);
    RUN_TEST(test_out_of_range_requests_are_rejected);
    RUN_TEST(test_retries_are_capped_when_vtx_ignores_command);
    RUN_TEST(test_new_request_resets_retry_budget);
    RUN_TEST(test_pit_mode_request);
    RUN_TEST(test_power_not_forced_while_pit_wanted);
    RUN_TEST(test_one_bus_op_per_gap);
    RUN_TEST(test_every_set_is_followed_by_a_read);
    RUN_TEST(test_power_level_for_reverse_lookup);
    RUN_TEST(test_no_driver_is_harmless);
    RUN_TEST(test_sync_no_request_before_any_request);
    RUN_TEST(test_sync_pending_then_confirmed);
    RUN_TEST(test_sync_stays_confirmed_across_heartbeats);
    RUN_TEST(test_sync_failed_when_vtx_ignores_command);
    RUN_TEST(test_request_reports_wanted_values);
    RUN_TEST(test_set_frequency_passes_band_and_channel);
    RUN_TEST(test_same_frequency_other_channel_is_corrected);
    RUN_TEST(test_custom_frequency_does_not_chase_channel);
    RUN_TEST(test_empty_table_slot_is_rejected);
    return UNITY_END();
}
