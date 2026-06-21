#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "IrcTramp.h"

void setUp() {}
void tearDown() {}

// Builds a valid 'v' response frame for testing parseConfigResponse
static void make_v_response(uint8_t* buf, uint16_t freqMhz, uint16_t powerMw, bool pitMode) {
    memset(buf, 0, TRAMP_FRAME_LEN);
    buf[0]  = 0x0F;
    buf[1]  = 'v';
    buf[2]  = freqMhz  & 0xFF;
    buf[3]  = (freqMhz  >> 8) & 0xFF;
    buf[4]  = powerMw  & 0xFF;
    buf[5]  = (powerMw  >> 8) & 0xFF;
    buf[6]  = 0x00;  // controlMode
    buf[7]  = pitMode ? 0x01 : 0x00;
    buf[14] = IrcTramp::checksum(buf);
    buf[15] = 0x00;
}

void test_checksum_get_config_frame() {
    // 'v' frame: byte1='v'=0x76, bytes 2-13=0x00
    // checksum = sum(bytes 1-13) = 0x76
    uint8_t frame[TRAMP_FRAME_LEN] = {};
    frame[0] = TRAMP_SYNC_START;
    frame[1] = TRAMP_CMD_GET_CONFIG;
    TEST_ASSERT_EQUAL_HEX8(0x76, IrcTramp::checksum(frame));
}

void test_checksum_set_freq_frame() {
    // 'F' frame with 5800 MHz: byte1=0x46, byte2=0xA8, byte3=0x16
    // checksum = 0x46 + 0xA8 + 0x16 = 0x104 → truncated = 0x04
    uint8_t frame[TRAMP_FRAME_LEN] = {};
    frame[0] = TRAMP_SYNC_START;
    frame[1] = TRAMP_CMD_SET_FREQ;  // 'F' = 0x46
    frame[2] = 0xA8;  // 5800 & 0xFF
    frame[3] = 0x16;  // 5800 >> 8
    TEST_ASSERT_EQUAL_HEX8(0x04, IrcTramp::checksum(frame));
}

void test_checksum_excludes_byte0() {
    // Two frames identical except byte 0 — checksum must be the same
    uint8_t frameA[TRAMP_FRAME_LEN] = {};
    uint8_t frameB[TRAMP_FRAME_LEN] = {};
    frameA[0] = 0x0F;  frameA[1] = 'v';
    frameB[0] = 0xFF;  frameB[1] = 'v';  // different sync byte, same payload
    TEST_ASSERT_EQUAL_HEX8(IrcTramp::checksum(frameA), IrcTramp::checksum(frameB));
}

void test_build_frame_sync_bytes() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    TEST_ASSERT_EQUAL_HEX8(0x0F, frame[0]);   // sync start
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[15]);  // sync stop
}

void test_build_frame_get_config_cmd() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    TEST_ASSERT_EQUAL_HEX8('v', frame[1]);
}

void test_build_frame_get_config_payload_zeros() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    for (int i = 2; i <= 13; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x00, frame[i]);
    }
}

void test_build_frame_set_freq_encoding() {
    // 5800 MHz = 0x16A8 little-endian: byte2=0xA8, byte3=0x16
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_FREQ, 5800);
    TEST_ASSERT_EQUAL_HEX8('F',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA8, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x16, frame[3]);
    for (int i = 4; i <= 13; i++) TEST_ASSERT_EQUAL_HEX8(0x00, frame[i]);
}

void test_build_frame_set_power_encoding() {
    // 200 mW = 0x00C8 little-endian: byte2=0xC8, byte3=0x00
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_POWER, 200);
    TEST_ASSERT_EQUAL_HEX8('P',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0xC8, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);
}

void test_build_frame_set_pit_on() {
    // pit mode on → active=0
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_ACTIVE, 0);
    TEST_ASSERT_EQUAL_HEX8('I',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);
}

void test_build_frame_set_pit_off() {
    // pit mode off → active=1
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_ACTIVE, 1);
    TEST_ASSERT_EQUAL_HEX8('I',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);
}

void test_build_frame_checksum_correct() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_FREQ, 5800);
    // checksum = 'F' + 0xA8 + 0x16 = 0x46+0xA8+0x16 = 0x104 → 0x04
    TEST_ASSERT_EQUAL_HEX8(0x04, frame[14]);
}

void test_parse_config_response_valid_fields() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    TrampSettings ts{};
    TEST_ASSERT_TRUE(IrcTramp::parseConfigResponse(buf, ts));
    TEST_ASSERT_EQUAL_UINT16(5800, ts.freqMhz);
    TEST_ASSERT_EQUAL_UINT16(200,  ts.confPowerMw);
    TEST_ASSERT_FALSE(ts.pitMode);
}

void test_parse_config_response_pit_mode_on() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5658, 100, true);
    TrampSettings ts{};
    TEST_ASSERT_TRUE(IrcTramp::parseConfigResponse(buf, ts));
    TEST_ASSERT_EQUAL_UINT16(5658, ts.freqMhz);
    TEST_ASSERT_TRUE(ts.pitMode);
}

void test_parse_config_response_bad_checksum() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[14] ^= 0xFF;  // corrupt checksum
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_parse_config_response_wrong_sync_start() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[0] = 0xAA;  // wrong sync start (byte 0 is not in checksum range, so checksum stays valid)
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_parse_config_response_wrong_cmd_byte() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[1] = 'r';  // wrong response type
    buf[14] = IrcTramp::checksum(buf);
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_parse_config_response_wrong_sync_stop() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[15] = 0xFF;  // wrong sync stop
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_to_vtx_status_freq_and_pit() {
    VtxConfig cfg;
    cfg.loadDefaults();
    IrcTramp tramp(cfg);
    TrampSettings ts{ .freqMhz = 5800, .confPowerMw = 0, .pitMode = true };
    VtxStatus v = tramp.toVtxStatus(ts);
    TEST_ASSERT_EQUAL_UINT16(5800, v.freqMhz);
    TEST_ASSERT_TRUE(v.pitMode);
    TEST_ASSERT_EQUAL_UINT8(0,  v.powerDbm);
    TEST_ASSERT_EQUAL_UINT8(0,  v.protocolVersion);
}

void test_to_vtx_status_power_index_lookup() {
    VtxConfig cfg;
    cfg.loadDefaults();
    // Override index 2 to a unique value (100 mW) for a clean test
    cfg.vtxPowerMap[2].outputValue = 100;
    IrcTramp tramp(cfg);
    TrampSettings ts{ .freqMhz = 5800, .confPowerMw = 100, .pitMode = false };
    VtxStatus v = tramp.toVtxStatus(ts);
    TEST_ASSERT_EQUAL_UINT8(2, v.powerIndex);
}

void test_to_vtx_status_power_index_no_match_returns_zero() {
    VtxConfig cfg;
    cfg.loadDefaults();
    IrcTramp tramp(cfg);
    // 999 mW is not in any default map entry
    TrampSettings ts{ .freqMhz = 5800, .confPowerMw = 999, .pitMode = false };
    VtxStatus v = tramp.toVtxStatus(ts);
    TEST_ASSERT_EQUAL_UINT8(0, v.powerIndex);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_checksum_get_config_frame);
    RUN_TEST(test_checksum_set_freq_frame);
    RUN_TEST(test_checksum_excludes_byte0);
    RUN_TEST(test_build_frame_sync_bytes);
    RUN_TEST(test_build_frame_get_config_cmd);
    RUN_TEST(test_build_frame_get_config_payload_zeros);
    RUN_TEST(test_build_frame_set_freq_encoding);
    RUN_TEST(test_build_frame_set_power_encoding);
    RUN_TEST(test_build_frame_set_pit_on);
    RUN_TEST(test_build_frame_set_pit_off);
    RUN_TEST(test_build_frame_checksum_correct);
    RUN_TEST(test_parse_config_response_valid_fields);
    RUN_TEST(test_parse_config_response_pit_mode_on);
    RUN_TEST(test_parse_config_response_bad_checksum);
    RUN_TEST(test_parse_config_response_wrong_sync_start);
    RUN_TEST(test_parse_config_response_wrong_cmd_byte);
    RUN_TEST(test_parse_config_response_wrong_sync_stop);
    RUN_TEST(test_to_vtx_status_freq_and_pit);
    RUN_TEST(test_to_vtx_status_power_index_lookup);
    RUN_TEST(test_to_vtx_status_power_index_no_match_returns_zero);
    return UNITY_END();
}
