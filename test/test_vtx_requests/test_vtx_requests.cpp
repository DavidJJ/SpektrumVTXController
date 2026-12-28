#include <unity.h>
#include "VtxRequests.h"
#include "VtxShown.h"

// Fake VTX that does what it is told and reports it back
class FakeVtx : public VtxProtocol {
public:
    VtxStatus state{};
    int sets = 0;
    void begin() override {}
    bool getSettings(VtxStatus& out) override { out = state; return true; }
    bool setChannel(uint8_t, uint8_t) override { return false; }
    bool setFrequency(uint16_t f, uint8_t, uint8_t) override { sets++; state.freqMhz = f; return true; }
    bool setPower(uint16_t p) override { sets++; state.powerValue = p; return true; }
    bool setPitMode(bool e) override { sets++; state.pitMode = e; return true; }
};

static VtxConfig    cfg;
static FakeVtx*     vtx;
static VtxRequests* req;
static uint32_t     now;

static void run(uint32_t ms) {
    const uint32_t end = now + ms;
    while (now < end) {
        now += VtxController::CMD_GAP_MS;
        req->tick(now);
    }
}

static VtxPacket packet(uint8_t band, uint8_t channel, uint8_t power, uint8_t pit = 0) {
    VtxPacket p{};
    p.band = band; p.channel = channel; p.power = power; p.pit = pit;
    return p;
}

void setUp() {
    cfg.loadDefaults();
    vtx = new FakeVtx();
    vtx->state.band = vtx->state.channel = VTX_NO_CHANNEL;
    req = new VtxRequests(cfg);
    req->begin(vtx, "smartaudio");
    req->setReceiver(RxType::SRXL2, true);
    now = 1000;
}

void tearDown() {
    delete req;
    delete vtx;
}

void test_commanded_state_starts_from_config() {
    const VtxState& s = req->state();
    TEST_ASSERT_EQUAL_UINT8(cfg.band, s.srxlBand);
    TEST_ASSERT_EQUAL_UINT8(cfg.channel, s.srxlChannel);
    TEST_ASSERT_EQUAL_UINT8(cfg.powerLevel, s.powerLevel);
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[cfg.band][cfg.channel], s.activeFreqMhz);
    TEST_ASSERT_EQUAL_UINT8(VtxController::NO_POWER_LEVEL, s.vtxPowerLevel);
    TEST_ASSERT_EQUAL_STRING("smartaudio", s.vtxProtocol);
    TEST_ASSERT_EQUAL_UINT8(0, s.vtxSync);
}

void test_receiver_command_sets_commanded_state_and_tunes_vtx() {
    TEST_ASSERT_EQUAL(VtxRequests::Outcome::APPLIED, req->onReceiver(packet(2, 3, 4)));
    run(2000);
    const VtxState& s = req->state();
    TEST_ASSERT_EQUAL_UINT8(2, s.srxlBand);
    TEST_ASSERT_EQUAL_UINT8(3, s.srxlChannel);
    TEST_ASSERT_EQUAL_UINT8(4, s.powerLevel);
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[2][3], s.activeFreqMhz);
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[2][3], s.vtxFreqMhz);
    TEST_ASSERT_EQUAL_UINT16(cfg.vtxPowerMap[4].outputValue, s.vtxPowerValue);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(VtxController::Sync::Confirmed), s.vtxSync);
    TEST_ASSERT_TRUE(s.vtxLinked);
}

void test_srxl2_repeat_does_not_undo_web_change() {
    req->onReceiver(packet(1, 0, 3));
    run(2000);
    req->onWeb(VtxCmd{4, 7, 2, 1});
    run(2000);
    TEST_ASSERT_EQUAL(VtxRequests::Outcome::REPEAT, req->onReceiver(packet(1, 0, 3)));
    run(2000);
    TEST_ASSERT_EQUAL_UINT8(4, req->state().srxlBand);
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[4][7], req->state().vtxFreqMhz);
}

void test_satellite_command_after_web_change_wins_even_if_repeated() {
    req->setReceiver(RxType::SATELLITE, true);
    req->onReceiver(packet(1, 0, 3));
    req->onWeb(VtxCmd{4, 7, 2, 1});
    TEST_ASSERT_EQUAL(VtxRequests::Outcome::APPLIED, req->onReceiver(packet(1, 0, 3)));
    TEST_ASSERT_EQUAL_UINT8(1, req->state().srxlBand);
}

void test_receiver_change_after_web_change_wins() {
    req->onReceiver(packet(1, 0, 3));
    req->onWeb(VtxCmd{4, 7, 2, 1});
    TEST_ASSERT_EQUAL(VtxRequests::Outcome::APPLIED, req->onReceiver(packet(1, 1, 3)));
    TEST_ASSERT_EQUAL_UINT8(1, req->state().srxlBand);
    TEST_ASSERT_EQUAL_UINT8(1, req->state().srxlChannel);
}

void test_empty_slot_ignores_channel_but_applies_power() {
    cfg.freqTable[3][5] = 0;
    TEST_ASSERT_EQUAL(VtxRequests::Outcome::CHANNEL_REJECTED, req->onReceiver(packet(3, 5, 5)));
    TEST_ASSERT_EQUAL_UINT8(cfg.band, req->state().srxlBand);
    TEST_ASSERT_EQUAL_UINT8(cfg.channel, req->state().srxlChannel);
    TEST_ASSERT_EQUAL_UINT8(5, req->state().powerLevel);
}

void test_out_of_range_power_keeps_commanded_power() {
    req->onReceiver(packet(1, 0, 9));
    TEST_ASSERT_EQUAL_UINT8(cfg.powerLevel, req->state().powerLevel);
}

void test_web_command_echoes_seq() {
    req->onWeb(VtxCmd{0, 1, 2, 42});
    TEST_ASSERT_EQUAL_UINT16(42, req->state().reqSeq);
    TEST_ASSERT_EQUAL_UINT8(0, req->state().srxlBand);
    TEST_ASSERT_EQUAL_UINT8(1, req->state().srxlChannel);
    TEST_ASSERT_EQUAL_UINT8(2, req->state().powerLevel);
}

void test_telemetry_reports_commanded_channel_and_vtx_pit_mode() {
    req->onReceiver(packet(2, 6, 4, 1));
    // Before the VTX has answered: commanded values, pit mode not yet reported
    VtxTelemetry t = req->telemetry();
    TEST_ASSERT_EQUAL_UINT8(2, t.band);
    TEST_ASSERT_EQUAL_UINT8(6, t.channel);
    TEST_ASSERT_EQUAL_UINT8(4, t.power);
    TEST_ASSERT_EQUAL_UINT8(0, t.pit);
    TEST_ASSERT_EQUAL_UINT16(cfg.powerMw(4), t.powerMw);
    run(2000);
    TEST_ASSERT_EQUAL_UINT8(1, req->telemetry().pit);
}

void test_receiver_link_and_type_reach_state() {
    req->setReceiver(RxType::SATELLITE, false);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RxType::SATELLITE), req->state().rxType);
    TEST_ASSERT_FALSE(req->state().srxlActive);
}

void test_request_fields_follow_controller() {
    req->onReceiver(packet(1, 2, 3));
    req->tick(now);
    const VtxState& s = req->state();
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[1][2], s.reqFreqMhz);
    TEST_ASSERT_EQUAL_UINT8(1, s.reqBand);
    TEST_ASSERT_EQUAL_UINT8(2, s.reqChannel);
    TEST_ASSERT_TRUE(s.reqHasPower);
    TEST_ASSERT_EQUAL_UINT16(cfg.vtxPowerMap[3].outputValue, s.reqPowerValue);
}

// ── What the OLED shows: the VTX's report, not the request ──

void test_shown_invalid_until_vtx_answers() {
    TEST_ASSERT_FALSE(vtxShown(req->state(), cfg).valid);
}

void test_shown_is_where_the_vtx_really_is_not_the_saved_config() {
    // VTX powered up on its own channel; nothing has been requested yet
    const uint16_t f = cfg.freqTable[4][2];
    vtx->state.freqMhz    = f;
    vtx->state.powerValue = cfg.vtxPowerMap[4].outputValue;
    vtx->state.pitMode    = true;
    run(VtxController::CMD_GAP_MS);
    const VtxShown v = vtxShown(req->state(), cfg);
    TEST_ASSERT_TRUE(v.valid);
    TEST_ASSERT_EQUAL_UINT16(f, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT16(f, cfg.freqTable[v.band][v.channel]);  // named from the table
    TEST_ASSERT_NOT_EQUAL(0xFF, v.powerLevel);  // defaults share values: first level wins
    TEST_ASSERT_EQUAL_UINT16(cfg.vtxPowerMap[4].outputValue, cfg.vtxPowerMap[v.powerLevel].outputValue);
    TEST_ASSERT_TRUE(v.pitMode);
}

void test_shown_uses_the_vtx_reported_channel() {
    vtx->state.freqMhz = cfg.freqTable[2][5];
    vtx->state.band    = 2;
    vtx->state.channel = 5;
    run(VtxController::CMD_GAP_MS);
    const VtxShown v = vtxShown(req->state(), cfg);
    TEST_ASSERT_EQUAL_UINT8(2, v.band);
    TEST_ASSERT_EQUAL_UINT8(5, v.channel);
}

void test_shown_mhz_only_vtx_keeps_the_requested_twin_channel() {
    // R7 and F8 are both 5880 MHz; a Tramp VTX only reports the MHz
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[0][7], cfg.freqTable[1][6]);
    req->onReceiver(packet(1, 6, 1));
    run(2000);
    const VtxShown v = vtxShown(req->state(), cfg);
    TEST_ASSERT_EQUAL_UINT16(cfg.freqTable[1][6], v.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(1, v.band);
    TEST_ASSERT_EQUAL_UINT8(6, v.channel);
}

void test_shown_frequency_outside_table_has_no_channel() {
    vtx->state.freqMhz    = 5001;
    vtx->state.powerValue = 9999;
    run(VtxController::CMD_GAP_MS);
    const VtxShown v = vtxShown(req->state(), cfg);
    TEST_ASSERT_EQUAL_UINT16(5001, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(VTX_NO_CHANNEL, v.band);
    TEST_ASSERT_EQUAL_UINT8(0xFF, v.powerLevel);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_commanded_state_starts_from_config);
    RUN_TEST(test_receiver_command_sets_commanded_state_and_tunes_vtx);
    RUN_TEST(test_srxl2_repeat_does_not_undo_web_change);
    RUN_TEST(test_satellite_command_after_web_change_wins_even_if_repeated);
    RUN_TEST(test_receiver_change_after_web_change_wins);
    RUN_TEST(test_empty_slot_ignores_channel_but_applies_power);
    RUN_TEST(test_out_of_range_power_keeps_commanded_power);
    RUN_TEST(test_web_command_echoes_seq);
    RUN_TEST(test_telemetry_reports_commanded_channel_and_vtx_pit_mode);
    RUN_TEST(test_receiver_link_and_type_reach_state);
    RUN_TEST(test_request_fields_follow_controller);
    RUN_TEST(test_shown_invalid_until_vtx_answers);
    RUN_TEST(test_shown_is_where_the_vtx_really_is_not_the_saved_config);
    RUN_TEST(test_shown_uses_the_vtx_reported_channel);
    RUN_TEST(test_shown_mhz_only_vtx_keeps_the_requested_twin_channel);
    RUN_TEST(test_shown_frequency_outside_table_has_no_channel);
    return UNITY_END();
}
