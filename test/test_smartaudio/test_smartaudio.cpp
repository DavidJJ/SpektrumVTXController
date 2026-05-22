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
    TEST_ASSERT_EQUAL_HEX8(0x09, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x02, frame[3]);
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
    TEST_ASSERT_EQUAL_HEX8(0x05, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[3]);
    TEST_ASSERT_EQUAL_UINT8(4,   frame[4]);
}

void test_build_set_freq_crc_byte() {
    uint8_t frame[8];
    SmartAudio::buildSetFreqFrame(frame, sizeof(frame), 5658);
    // CRC8-DVB-S2 over {0x09, 0x02, hi, lo} where 5658 = 0x161A
    uint8_t expected = SmartAudio::crc8dvb(&frame[2], 4);
    TEST_ASSERT_EQUAL_HEX8(expected, frame[6]);
}

void test_build_set_power_crc_byte() {
    uint8_t frame[8];
    SmartAudio::buildSetPowerFrame(frame, sizeof(frame), 3);
    uint8_t expected = SmartAudio::crc8dvb(&frame[2], 3);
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
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[2]);  // SA_CMD_GET_SETTINGS
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);  // LEN = 0 (no payload)
}

void test_build_get_settings_frame_crc() {
    uint8_t frame[8];
    SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    uint8_t expected = SmartAudio::crc8dvb(&frame[2], 2);  // over cmd + len
    TEST_ASSERT_EQUAL_HEX8(expected, frame[4]);
    TEST_ASSERT_EQUAL_HEX8(0x0B, frame[4]);  // known CRC8-DVB-S2 of {0x01, 0x00}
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
    return UNITY_END();
}
