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

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_checksum_get_config_frame);
    RUN_TEST(test_checksum_set_freq_frame);
    RUN_TEST(test_checksum_excludes_byte0);
    return UNITY_END();
}
