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

// Helper: builds a valid V2 buffer — layout [cmd][len][ch][pwr][opMode][fhi][flo][crc]
// CRC follows Betaflight: covers [cmd][len][payload] only, seed=0 (no preamble)
static void make_v2_buf(uint8_t* buf) {
    buf[0] = SA_RSP_GET_SETTINGS_V2;  // 0x09
    buf[1] = 0x05;   // LEN (V2)
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi  (5800 = 0x16A8)
    buf[6] = 0xA8;   // freq_lo
    buf[7] = SmartAudio::crc8dvb(buf, 7);  // seed=0, no preamble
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
    buf[0] = SA_RSP_GET_SETTINGS_V21;  // 0x11
    buf[1] = 0x06;   // LEN (V2.1)
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi
    buf[6] = 0xA8;   // freq_lo
    buf[7] = 0x19;   // powerDbm = 25
    buf[8] = SmartAudio::crc8dvb(buf, 8);  // seed=0, no preamble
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

void test_parse_settings_v1_fields() {
    uint8_t buf[8];
    buf[0] = SA_RSP_GET_SETTINGS_V1;  // 0x01
    buf[1] = 0x05;   // LEN (V1, same payload layout as V2)
    buf[2] = 0x05;   // channel
    buf[3] = 0x10;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi (5800)
    buf[6] = 0xA8;   // freq_lo
    buf[7] = SmartAudio::crc8dvb(buf, 7);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(1,    out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(5,    out.channel);
    TEST_ASSERT_EQUAL_UINT8(0x10, out.powerIndex);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
}

void test_parse_settings_bad_len_returns_false() {
    uint8_t buf[8] = { SA_RSP_GET_SETTINGS_V1, 0x04, 0x03, 0x02, 0x00, 0x16, 0xA8, 0x00 };
    // LEN=4 is invalid for V1/V2 (must be exactly 5)
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_v21_bad_len_returns_false() {
    // V2.1 requires payload_len >= 6; payload_len=5 must be rejected
    uint8_t buf[8];
    buf[0] = SA_RSP_GET_SETTINGS_V21;
    buf[1] = 0x05;   // too short for V2.1
    buf[2] = 0x03;
    buf[3] = 0x02;
    buf[4] = 0x00;
    buf[5] = 0x16;
    buf[6] = 0xA8;
    buf[7] = SmartAudio::crc8dvb(buf, 7);
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_v21_extended_power_levels() {
    // V2.1 with power-level array: payload_len=8 (6 base + numLevels byte + 1 power level)
    // Extra bytes beyond index 7 (powerDbm) must be ignored but not rejected.
    uint8_t buf[11];
    buf[0]  = SA_RSP_GET_SETTINGS_V21;
    buf[1]  = 0x08;   // payload_len = 8
    buf[2]  = 0x03;   // channel
    buf[3]  = 0x19;   // power (25, raw)
    buf[4]  = 0x00;   // opMode
    buf[5]  = 0x16;   // freq_hi (5800)
    buf[6]  = 0xA8;   // freq_lo
    buf[7]  = 0x19;   // powerDbm = 25
    buf[8]  = 0x01;   // numPowerLevels — ignored by us
    buf[9]  = 0x19;   // power level 0  — ignored by us
    buf[10] = SmartAudio::crc8dvb(buf, 10);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(21,   out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(3,    out.channel);
    TEST_ASSERT_EQUAL_UINT8(25,   out.powerDbm);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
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

void test_build_set_channel_frame_length() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    TEST_ASSERT_EQUAL_UINT(6, len);
}

void test_build_set_channel_header() {
    uint8_t frame[8];
    SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    TEST_ASSERT_EQUAL_HEX8(0xAA, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x07, frame[2]);  // SA_CMD_SET_CHANNEL
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[3]);  // payload len
}

void test_build_set_channel_channel_byte() {
    uint8_t frame[8];
    // saChannelByte=32: Raceband (Spektrum=1 → SA=4), ch=0 → 4*8+0=32
    SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    TEST_ASSERT_EQUAL_UINT8(32, frame[4]);
}

void test_build_set_channel_crc_byte() {
    uint8_t frame[8];
    SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    uint8_t expected = SmartAudio::crc8dvb(&frame[0], 5);
    TEST_ASSERT_EQUAL_HEX8(expected, frame[5]);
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
    RUN_TEST(test_parse_settings_v1_fields);
    RUN_TEST(test_parse_settings_v2_returns_true);
    RUN_TEST(test_parse_settings_v2_fields);
    RUN_TEST(test_parse_settings_v21_fields);
    RUN_TEST(test_parse_settings_bad_crc_returns_false);
    RUN_TEST(test_parse_settings_bad_len_returns_false);
    RUN_TEST(test_parse_settings_v21_bad_len_returns_false);
    RUN_TEST(test_parse_settings_v21_extended_power_levels);
    RUN_TEST(test_toVtxStatus_sa_v2_fields);
    RUN_TEST(test_toVtxStatus_sa_v21_fields);
    RUN_TEST(test_build_set_channel_frame_length);
    RUN_TEST(test_build_set_channel_header);
    RUN_TEST(test_build_set_channel_channel_byte);
    RUN_TEST(test_build_set_channel_crc_byte);
    return UNITY_END();
}
