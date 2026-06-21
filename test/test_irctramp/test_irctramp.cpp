#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "IrcTramp.h"

void setUp() {}
void tearDown() {}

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
    return UNITY_END();
}
