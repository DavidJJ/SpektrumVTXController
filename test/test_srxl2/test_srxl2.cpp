#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "Srxl2.h"

void test_crc16_known_value() {
    uint8_t data[] = { 0xE0, 0x10 };
    uint16_t crc = Srxl2::crc16(data, sizeof(data));
    TEST_ASSERT_EQUAL_HEX16(0x1F8C, crc);
}

void test_find_vtx_not_present() {
    uint8_t payload[] = { 0x01, 0x00, 0x00, 0x00 };
    VtxPacket pkt;
    bool found = Srxl2::findVtxInPayload(payload, sizeof(payload), &pkt);
    TEST_ASSERT_FALSE(found);
}

void test_find_vtx_present() {
    uint8_t payload[] = {
        0x00, 0x00, 0x00, 0x00,
        0x0D, 0x00, 0x01, 0x02, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    VtxPacket pkt;
    bool found = Srxl2::findVtxInPayload(payload, sizeof(payload), &pkt);
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL_UINT8(1, pkt.band);
    TEST_ASSERT_EQUAL_UINT8(2, pkt.channel);
    TEST_ASSERT_EQUAL_UINT8(0, pkt.pit);
    TEST_ASSERT_EQUAL_UINT8(3, pkt.power);
}

void test_valid_frame_parsed() {
    uint8_t frame[32];
    memset(frame, 0, sizeof(frame));
    frame[0] = 0xA6;
    frame[1] = 0xE0;
    frame[2] = 21; // total length: 3 header + 16 payload + 2 CRC
    // Payload: 5 zero bytes, then VTX device block starting at offset 8
    frame[8]  = 0x0D; // TELE_DEVICE_VTX
    frame[9]  = 0x00; // sID
    frame[10] = 0x01; // band = Raceband
    frame[11] = 0x03; // channel
    frame[12] = 0x00; // pit
    frame[13] = 0x04; // power

    uint16_t crc = Srxl2::crc16(&frame[1], frame[2] - 3);
    frame[frame[2] - 2] = crc >> 8;
    frame[frame[2] - 1] = crc & 0xFF;

    VtxPacket pkt;
    bool ok = Srxl2::parseFrame(frame, frame[2], &pkt);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(1, pkt.band);
    TEST_ASSERT_EQUAL_UINT8(3, pkt.channel);
    TEST_ASSERT_EQUAL_UINT8(0, pkt.pit);
    TEST_ASSERT_EQUAL_UINT8(4, pkt.power);
}

void test_bad_crc_rejected() {
    uint8_t frame[] = { 0xA6, 0xE0, 0x07, 0x00, 0x00, 0xFF, 0xFF };
    VtxPacket pkt;
    bool ok = Srxl2::parseFrame(frame, sizeof(frame), &pkt);
    TEST_ASSERT_FALSE(ok);
}

void test_wrong_sync_rejected() {
    uint8_t frame[] = { 0x00, 0xE0, 0x07, 0x00, 0x00, 0x00, 0x00 };
    VtxPacket pkt;
    bool ok = Srxl2::parseFrame(frame, sizeof(frame), &pkt);
    TEST_ASSERT_FALSE(ok);
}

void test_wrong_type_rejected() {
    uint8_t frame[] = { 0xA6, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00 };
    VtxPacket pkt;
    bool ok = Srxl2::parseFrame(frame, sizeof(frame), &pkt);
    TEST_ASSERT_FALSE(ok);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_crc16_known_value);
    RUN_TEST(test_find_vtx_not_present);
    RUN_TEST(test_find_vtx_present);
    RUN_TEST(test_valid_frame_parsed);
    RUN_TEST(test_bad_crc_rejected);
    RUN_TEST(test_wrong_sync_rejected);
    RUN_TEST(test_wrong_type_rejected);
    return UNITY_END();
}
