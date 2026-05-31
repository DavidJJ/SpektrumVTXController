#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "SmartAudio.h"

void test_crc8_dvb_self_consistent() {
    uint8_t data[] = { 0x09, 0x02, 0x15, 0xF2 };
    uint8_t crc = SmartAudio::crc8dvb(data, sizeof(data));
    TEST_ASSERT_EQUAL_HEX8(0xAD, crc);
}

void test_build_set_freq_frame_length() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildSetFreqFrame(frame, sizeof(frame), 5658);
    TEST_ASSERT_EQUAL_UINT(7, len);
}

void test_build_set_freq_header() {
    uint8_t frame[8];
    SmartAudio::buildSetFreqFrame(frame, sizeof(frame), 5658);
    TEST_ASSERT_EQUAL_HEX8(0xAA, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x09, frame[2]);  // SA_CMD_SET_FREQ
    TEST_ASSERT_EQUAL_HEX8(0x02, frame[3]);  // payload len
}

void test_build_set_freq_frequency_encoding() {
    uint8_t frame[8];
    SmartAudio::buildSetFreqFrame(frame, sizeof(frame), 5658);
    uint16_t decoded = ((uint16_t)frame[4] << 8) | frame[5];
    TEST_ASSERT_EQUAL_UINT16(5658, decoded);
}

void test_build_set_power_frame_length() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildSetPowerFrame(frame, sizeof(frame), 3);
    TEST_ASSERT_EQUAL_UINT(6, len);
}

void test_build_set_power_payload() {
    uint8_t frame[8];
    SmartAudio::buildSetPowerFrame(frame, sizeof(frame), 4);
    TEST_ASSERT_EQUAL_HEX8(0x05, frame[2]);  // SA_CMD_SET_POWER
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[3]);  // payload len
    TEST_ASSERT_EQUAL_UINT8(4,   frame[4]);  // powerIndex
}

void test_build_set_freq_crc_byte() {
    uint8_t frame[8];
    SmartAudio::buildSetFreqFrame(frame, sizeof(frame), 5658);
    // CRC8-DVB-S2 over full frame [0xAA, 0x55, cmd, len, hi, lo]
    uint8_t expected = SmartAudio::crc8dvb(&frame[0], 6);
    TEST_ASSERT_EQUAL_HEX8(expected, frame[6]);
}

void test_build_set_power_crc_byte() {
    uint8_t frame[8];
    SmartAudio::buildSetPowerFrame(frame, sizeof(frame), 3);
    // CRC8-DVB-S2 over full frame [0xAA, 0x55, cmd, len, power]
    uint8_t expected = SmartAudio::crc8dvb(&frame[0], 5);
    TEST_ASSERT_EQUAL_HEX8(expected, frame[5]);
}

void test_build_set_power_header() {
    uint8_t frame[8];
    SmartAudio::buildSetPowerFrame(frame, sizeof(frame), 3);
    TEST_ASSERT_EQUAL_HEX8(0xAA, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, frame[1]);
}

void test_build_get_settings_frame_length() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    TEST_ASSERT_EQUAL_UINT(5, len);
}

void test_build_get_settings_frame_header() {
    uint8_t frame[8];
    SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    TEST_ASSERT_EQUAL_HEX8(0xAA, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x03, frame[2]);  // SA_CMD_GET_SETTINGS
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);  // LEN = 0 (no payload)
}

void test_build_get_settings_frame_crc() {
    uint8_t frame[8];
    SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    // CRC8-DVB-S2 over full frame [0xAA, 0x55, 0x03, 0x00] — Betaflight-verified value
    uint8_t expected = SmartAudio::crc8dvb(&frame[0], 4);
    TEST_ASSERT_EQUAL_HEX8(expected, frame[4]);
    TEST_ASSERT_EQUAL_HEX8(0x9F, frame[4]);
}

// Helper: builds a valid V2 buffer (resp_cmd=0x01, ch=3, power=2, opMode=0, freq=5800)
// CRC follows Betaflight spec: covers [0xAA, 0x55, cmd, len, payload]
static void make_v2_buf(uint8_t* buf) {
    buf[0] = 0x01;   // RESP_CMD
    buf[1] = 0x05;   // LEN (V2)
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi  (5800 = 0x16A8)
    buf[6] = 0xA8;   // freq_lo
    static const uint8_t preamble[2] = {0xAA, 0x55};
    buf[7] = SmartAudio::crc8dvb(buf, 7, SmartAudio::crc8dvb(preamble, 2));
}

void test_parse_settings_v2_returns_true() {
    uint8_t buf[8];
    make_v2_buf(buf);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_v2_fields() {
    uint8_t buf[8];
    make_v2_buf(buf);
    SaSettings out{};
    SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out);
    TEST_ASSERT_EQUAL_UINT8(2,    out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(3,    out.channel);
    TEST_ASSERT_EQUAL_UINT8(2,    out.powerIndex);
    TEST_ASSERT_EQUAL_UINT8(0,    out.opMode);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(0,    out.powerDbm);
}

void test_parse_settings_v21_fields() {
    uint8_t buf[9];
    buf[0] = 0x01;   // RESP_CMD
    buf[1] = 0x06;   // LEN (V2.1)
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi
    buf[6] = 0xA8;   // freq_lo
    buf[7] = 0x19;   // powerDbm = 25
    static const uint8_t preamble[2] = {0xAA, 0x55};
    buf[8] = SmartAudio::crc8dvb(buf, 8, SmartAudio::crc8dvb(preamble, 2));
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(21,   out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(25,   out.powerDbm);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
}

void test_parse_settings_bad_crc_returns_false() {
    uint8_t buf[8];
    make_v2_buf(buf);
    buf[7] ^= 0xFF;  // corrupt CRC
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_bad_len_returns_false() {
    uint8_t buf[8] = { 0x01, 0x04, 0x03, 0x02, 0x00, 0x16, 0xA8, 0x00 };
    // LEN=4 is invalid (must be 5 or 6)
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_toVtxStatus_sa_v2_fields() {
    SaSettings sa{};
    sa.saVersion  = 2;
    sa.channel    = 3;
    sa.powerIndex = 2;
    sa.opMode     = 0x00;  // pit mode off
    sa.freqMhz    = 5800;
    sa.powerDbm   = 0;

    VtxStatus v = SmartAudio::toVtxStatus(sa);

    TEST_ASSERT_EQUAL_UINT16(5800, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(2,    v.powerIndex);
    TEST_ASSERT_EQUAL_UINT8(2,    v.protocolVersion);
    TEST_ASSERT_EQUAL_UINT8(0,    v.powerDbm);
    TEST_ASSERT_FALSE(v.pitMode);
}

void test_toVtxStatus_sa_v21_fields() {
    SaSettings sa{};
    sa.saVersion  = 21;
    sa.channel    = 5;
    sa.powerIndex = 3;
    sa.opMode     = 0x01;  // bit 0 = pit mode on
    sa.freqMhz    = 5658;
    sa.powerDbm   = 25;

    VtxStatus v = SmartAudio::toVtxStatus(sa);

    TEST_ASSERT_EQUAL_UINT16(5658, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(3,     v.powerIndex);
    TEST_ASSERT_EQUAL_UINT8(21,    v.protocolVersion);
    TEST_ASSERT_EQUAL_UINT8(25,    v.powerDbm);
    TEST_ASSERT_TRUE(v.pitMode);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_crc8_dvb_self_consistent);
    RUN_TEST(test_build_set_freq_frame_length);
    RUN_TEST(test_build_set_freq_header);
    RUN_TEST(test_build_set_freq_frequency_encoding);
    RUN_TEST(test_build_set_power_frame_length);
    RUN_TEST(test_build_set_power_payload);
    RUN_TEST(test_build_set_freq_crc_byte);
    RUN_TEST(test_build_set_power_crc_byte);
    RUN_TEST(test_build_set_power_header);
    RUN_TEST(test_build_get_settings_frame_length);
    RUN_TEST(test_build_get_settings_frame_header);
    RUN_TEST(test_build_get_settings_frame_crc);
    RUN_TEST(test_parse_settings_v2_returns_true);
    RUN_TEST(test_parse_settings_v2_fields);
    RUN_TEST(test_parse_settings_v21_fields);
    RUN_TEST(test_parse_settings_bad_crc_returns_false);
    RUN_TEST(test_parse_settings_bad_len_returns_false);
    RUN_TEST(test_toVtxStatus_sa_v2_fields);
    RUN_TEST(test_toVtxStatus_sa_v21_fields);
    return UNITY_END();
}
