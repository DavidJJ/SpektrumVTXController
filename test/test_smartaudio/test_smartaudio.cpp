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

// Helper: builds a valid V2 reply — layout [cmd][len][ch][pwr][opMode][fhi][flo][crc]
// Per the TBS spec the length byte counts the 5 data bytes plus the CRC (0x06),
// and the CRC covers [cmd][len][data] (no preamble).
static void make_v2_buf(uint8_t* buf) {
    buf[0] = SA_RSP_GET_SETTINGS_V2;  // 0x09
    buf[1] = 0x06;   // LEN = 5 data + CRC
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi  (5800 = 0x16A8)
    buf[6] = 0xA8;   // freq_lo
    buf[7] = SmartAudio::crc8dvb(buf, 7);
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

void test_parse_settings_spec_v2_example() {
    // TBS spec rev 09 V2 example (text says CRC 0xDA; the scope trace shows 0x0A,
    // which is what the CRC actually computes to)
    const uint8_t buf[] = { 0x09, 0x06, 0x01, 0x00, 0x1A, 0x16, 0xE9, 0x0A };
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(1,     out.channel);
    TEST_ASSERT_EQUAL_HEX8(0x1A,   out.opMode);
    TEST_ASSERT_EQUAL_UINT16(5865, out.freqMhz);
}

void test_parse_settings_spec_v21_example() {
    // TBS spec rev 09 V2.1 example: LEN 0x0C, 14 dBm, 4 power levels
    const uint8_t buf[] = { 0x11, 0x0C, 0x00, 0x00, 0x00, 0x16, 0xE9, 0x0E,
                            0x03, 0x00, 0x0E, 0x14, 0x1A, 0x01 };
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(21,    out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(14,    out.powerDbm);
    TEST_ASSERT_EQUAL_UINT16(5865, out.freqMhz);
}

void test_parse_settings_v21_fields() {
    uint8_t buf[9];
    buf[0] = SA_RSP_GET_SETTINGS_V21;  // 0x11
    buf[1] = 0x07;   // LEN = 6 data + CRC
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi
    buf[6] = 0xA8;   // freq_lo
    buf[7] = 0x19;   // powerDbm = 25
    buf[8] = SmartAudio::crc8dvb(buf, 8);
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
    buf[1] = 0x06;   // LEN (V1, same layout as V2)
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
    // LEN=5 leaves only 4 data bytes — too short for any Get Settings reply
    uint8_t buf[7] = { SA_RSP_GET_SETTINGS_V1, 0x05, 0x03, 0x02, 0x00, 0x16, 0x00 };
    buf[6] = SmartAudio::crc8dvb(buf, 6);
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_v21_bad_len_returns_false() {
    // V2.1 needs at least 6 data bytes (dBm); LEN=6 gives only 5
    uint8_t buf[8];
    buf[0] = SA_RSP_GET_SETTINGS_V21;
    buf[1] = 0x06;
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
    // V2.1 with power-level array: 9 data bytes (6 base + count + 2 levels) + CRC
    uint8_t buf[12];
    buf[0]  = SA_RSP_GET_SETTINGS_V21;
    buf[1]  = 0x0A;   // LEN
    buf[2]  = 0x03;   // channel
    buf[3]  = 0x19;   // power (raw)
    buf[4]  = 0x00;   // opMode
    buf[5]  = 0x16;   // freq_hi (5800)
    buf[6]  = 0xA8;   // freq_lo
    buf[7]  = 0x19;   // powerDbm = 25
    buf[8]  = 0x01;   // numPowerLevels — ignored by us
    buf[9]  = 0x0E;   // power level 0  — ignored by us
    buf[10] = 0x19;   // power level 1  — ignored by us
    buf[11] = SmartAudio::crc8dvb(buf, 11);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(21,   out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(3,    out.channel);
    TEST_ASSERT_EQUAL_UINT8(25,   out.powerDbm);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
}

// The reply an Emax (EZ Pilot Pro) VTX sent, reconstructed from a capture that
// was mis-decoded at 8N2: R8 / 5917 MHz, power 1, mode 0x08. Our echoed command
// and the 0x00 lead-in arrive first.
static size_t make_emax_rx(uint8_t* rx) {
    const uint8_t echo[] = { 0x00, 0xAA, 0x55, 0x03, 0x00, 0x9F };
    uint8_t reply[] = { 0xAA, 0x55, 0x09, 0x06, 0x27, 0x01, 0x08, 0x17, 0x1D, 0x00, 0x00 };
    reply[9] = SmartAudio::crc8dvb(&reply[2], 7);
    memcpy(rx, echo, sizeof(echo));
    memcpy(rx + sizeof(echo), reply, sizeof(reply));
    return sizeof(echo) + sizeof(reply);
}

void test_find_reply_skips_echo_get_settings() {
    uint8_t rx[32];
    const size_t n = make_emax_rx(rx);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::findReply(rx, n, SA_CMD_GET_SETTINGS, out));
    TEST_ASSERT_EQUAL_UINT8(2,     out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(39,    out.channel);
    TEST_ASSERT_EQUAL_UINT8(1,     out.powerIndex);
    TEST_ASSERT_EQUAL_UINT16(5917, out.freqMhz);
}

void test_find_reply_incomplete_returns_false() {
    uint8_t rx[32];
    const size_t n = make_emax_rx(rx);
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::findReply(rx, n - 3, SA_CMD_GET_SETTINGS, out));
}

void test_find_reply_echo_only_returns_false() {
    const uint8_t rx[] = { 0x00, 0xAA, 0x55, 0x05, 0x01, 0x00, 0x6B };
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::findReply(rx, sizeof(rx), SA_CMD_SET_POWER, out));
}

void test_find_reply_set_power_ack_spec_example() {
    // TBS spec: host "AA 55 05 01 00 6B" -> VTX "AA 55 02 03 00 01 0F"
    const uint8_t rx[] = { 0x00, 0xAA, 0x55, 0x05, 0x01, 0x00, 0x6B,
                           0xAA, 0x55, 0x02, 0x03, 0x00, 0x01, 0x0F };
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::findReply(rx, sizeof(rx), SA_CMD_SET_POWER, out));
}

void test_find_reply_emax_set_power_ack() {
    // Captured from the Emax: its Set Power ack's len excludes the CRC
    const uint8_t rx[] = { 0x00, 0xAA, 0x55, 0x05, 0x01, 0x0E, 0xC3,
                           0xAA, 0x55, 0x02, 0x03, 0x27, 0x0E, 0x01, 0xD0 };
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::findReply(rx, sizeof(rx), SA_CMD_SET_POWER, out));
}

void test_find_reply_emax_set_channel_ack() {
    // Captured from the Emax: its Set Channel ack follows the spec
    const uint8_t rx[] = { 0x00, 0xAA, 0x55, 0x07, 0x01, 0x27, 0x48,
                           0xAA, 0x55, 0x03, 0x03, 0x27, 0x01, 0xCE };
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::findReply(rx, sizeof(rx), SA_CMD_SET_CHANNEL, out));
}

void test_find_reply_set_freq_ack_spec_example() {
    // TBS spec: VTX "AA 55 04 04 16 E9 01 F8"
    const uint8_t rx[] = { 0xAA, 0x55, 0x04, 0x04, 0x16, 0xE9, 0x01, 0xF8 };
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::findReply(rx, sizeof(rx), SA_CMD_SET_FREQ, out));
}

void test_find_reply_wrong_ack_code_returns_false() {
    // A set-freq ack must not satisfy a set-power request
    const uint8_t rx[] = { 0xAA, 0x55, 0x04, 0x04, 0x16, 0xE9, 0x01, 0xF8 };
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::findReply(rx, sizeof(rx), SA_CMD_SET_POWER, out));
}

void test_toVtxStatus_sa_v2_fields() {
    SaSettings sa{};
    sa.saVersion  = 2;
    sa.channel    = 3;
    sa.powerIndex = 2;
    sa.opMode     = SA_MODE_GET_FREQ_BY_FREQ;
    sa.freqMhz    = 5800;
    sa.powerDbm   = 0;

    VtxStatus v = SmartAudio::toVtxStatus(sa);

    TEST_ASSERT_EQUAL_UINT16(5800, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT16(2,    v.powerValue);
    TEST_ASSERT_EQUAL_UINT8(2,    v.protocolVersion);
    TEST_ASSERT_EQUAL_UINT8(0,    v.powerDbm);
    TEST_ASSERT_FALSE(v.pitMode);
}

void test_toVtxStatus_sa_v21_fields() {
    SaSettings sa{};
    sa.saVersion  = 21;
    sa.channel    = 5;
    sa.powerIndex = 3;
    sa.opMode     = SA_MODE_GET_FREQ_BY_FREQ | SA_MODE_GET_PITMODE;
    sa.freqMhz    = 5658;
    sa.powerDbm   = 25;

    VtxStatus v = SmartAudio::toVtxStatus(sa);

    TEST_ASSERT_EQUAL_UINT16(5658, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT16(25,   v.powerValue);  // V2.1 power is compared in dBm
    TEST_ASSERT_EQUAL_UINT8(21,    v.protocolVersion);
    TEST_ASSERT_EQUAL_UINT8(25,    v.powerDbm);
    TEST_ASSERT_TRUE(v.pitMode);
}

void test_toVtxStatus_freq_mode_bit_is_not_pit_mode() {
    // Bit 0 means "VTX was set by frequency"; pit mode is bit 1 (TBS spec rev 09)
    SaSettings sa{};
    sa.saVersion = 2;
    sa.opMode    = SA_MODE_GET_FREQ_BY_FREQ;
    sa.freqMhz   = 5800;
    TEST_ASSERT_FALSE(SmartAudio::toVtxStatus(sa).pitMode);
}

void test_toVtxStatus_channel_mode_uses_channel_table() {
    // Spec V2 example: channel mode, channel 1 (A2), stale freq field 5865
    SaSettings sa{};
    sa.saVersion = 2;
    sa.channel   = 1;
    sa.opMode    = 0x1A;
    sa.freqMhz   = 5865;
    TEST_ASSERT_EQUAL_UINT16(5845, SmartAudio::toVtxStatus(sa).freqMhz);
}

void test_channel_for_freq() {
    TEST_ASSERT_EQUAL_INT(0,  SmartAudio::channelForFreq(5865));  // A1
    TEST_ASSERT_EQUAL_INT(39, SmartAudio::channelForFreq(5917));  // R8
    TEST_ASSERT_EQUAL_INT(36, SmartAudio::channelForFreq(5806));  // R5
    TEST_ASSERT_EQUAL_INT(-1, SmartAudio::channelForFreq(5555));  // custom
}

void test_channel_for_freq_prefers_requested_channel() {
    // 5880 MHz is both F8 (SA 31) and R7 (SA 38); Spektrum F=0, R=1
    TEST_ASSERT_EQUAL_INT(38, SmartAudio::channelForFreq(5880, 1, 6));  // R7
    TEST_ASSERT_EQUAL_INT(31, SmartAudio::channelForFreq(5880, 0, 7));  // F8
    TEST_ASSERT_EQUAL_INT(31, SmartAudio::channelForFreq(5880));        // no hint: first
    // Hint that doesn't match the frequency is ignored
    TEST_ASSERT_EQUAL_INT(39, SmartAudio::channelForFreq(5917, 0, 0));
}

void test_sa_channel_index_band_mapping() {
    TEST_ASSERT_EQUAL_INT(24, SmartAudio::saChannelIndex(0, 0));  // F1
    TEST_ASSERT_EQUAL_INT(32, SmartAudio::saChannelIndex(1, 0));  // R1
    TEST_ASSERT_EQUAL_INT(16, SmartAudio::saChannelIndex(2, 0));  // E1
    TEST_ASSERT_EQUAL_INT(8,  SmartAudio::saChannelIndex(3, 0));  // B1
    TEST_ASSERT_EQUAL_INT(0,  SmartAudio::saChannelIndex(4, 0));  // A1
    TEST_ASSERT_EQUAL_INT(-1, SmartAudio::saChannelIndex(5, 0));
    TEST_ASSERT_EQUAL_INT(-1, SmartAudio::saChannelIndex(0, 8));
}

void test_toVtxStatus_reports_spektrum_band_channel() {
    SaSettings sa{};
    sa.saVersion = 2;
    sa.channel   = 38;   // R7
    sa.opMode    = 0x00; // channel mode
    VtxStatus v = SmartAudio::toVtxStatus(sa);
    TEST_ASSERT_EQUAL_UINT8(1, v.band);     // Spektrum R
    TEST_ASSERT_EQUAL_UINT8(6, v.channel);
    TEST_ASSERT_EQUAL_UINT16(5880, v.freqMhz);

    sa.opMode = SA_MODE_GET_FREQ_BY_FREQ;   // frequency mode: no channel
    v = SmartAudio::toVtxStatus(sa);
    TEST_ASSERT_EQUAL_UINT8(VTX_NO_CHANNEL, v.band);
}

void test_build_set_mode_frame() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildSetModeFrame(frame, sizeof(frame), SA_MODE_CLR_PITMODE | SA_MODE_SET_UNLOCK);
    TEST_ASSERT_EQUAL_UINT(6, len);
    TEST_ASSERT_EQUAL_HEX8(0x0B, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[3]);
    TEST_ASSERT_EQUAL_HEX8(0x0C, frame[4]);
    TEST_ASSERT_EQUAL_HEX8(SmartAudio::crc8dvb(frame, 5), frame[5]);
}

void test_build_set_mode_spec_example_crc() {
    // TBS spec: "AA 55 0B 01 0A 7B"
    uint8_t frame[8];
    SmartAudio::buildSetModeFrame(frame, sizeof(frame), 0x0A);
    TEST_ASSERT_EQUAL_HEX8(0x7B, frame[5]);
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
    RUN_TEST(test_parse_settings_spec_v2_example);
    RUN_TEST(test_parse_settings_spec_v21_example);
    RUN_TEST(test_parse_settings_v21_fields);
    RUN_TEST(test_parse_settings_bad_crc_returns_false);
    RUN_TEST(test_parse_settings_bad_len_returns_false);
    RUN_TEST(test_parse_settings_v21_bad_len_returns_false);
    RUN_TEST(test_parse_settings_v21_extended_power_levels);
    RUN_TEST(test_toVtxStatus_sa_v2_fields);
    RUN_TEST(test_toVtxStatus_sa_v21_fields);
    RUN_TEST(test_toVtxStatus_freq_mode_bit_is_not_pit_mode);
    RUN_TEST(test_toVtxStatus_channel_mode_uses_channel_table);
    RUN_TEST(test_find_reply_skips_echo_get_settings);
    RUN_TEST(test_find_reply_incomplete_returns_false);
    RUN_TEST(test_find_reply_echo_only_returns_false);
    RUN_TEST(test_find_reply_set_power_ack_spec_example);
    RUN_TEST(test_find_reply_emax_set_power_ack);
    RUN_TEST(test_find_reply_emax_set_channel_ack);
    RUN_TEST(test_find_reply_set_freq_ack_spec_example);
    RUN_TEST(test_find_reply_wrong_ack_code_returns_false);
    RUN_TEST(test_channel_for_freq);
    RUN_TEST(test_channel_for_freq_prefers_requested_channel);
    RUN_TEST(test_sa_channel_index_band_mapping);
    RUN_TEST(test_toVtxStatus_reports_spektrum_band_channel);
    RUN_TEST(test_build_set_mode_frame);
    RUN_TEST(test_build_set_mode_spec_example_crc);
    RUN_TEST(test_build_set_channel_frame_length);
    RUN_TEST(test_build_set_channel_header);
    RUN_TEST(test_build_set_channel_channel_byte);
    RUN_TEST(test_build_set_channel_crc_byte);
    return UNITY_END();
}
