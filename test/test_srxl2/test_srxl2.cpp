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

static uint8_t makeCtrlFrame(uint8_t* frame, size_t frameSize,
                              uint8_t replyID, uint8_t band, uint8_t channel,
                              uint8_t pit, uint8_t power) {
    const uint8_t len = 12;
    if (frameSize < len) return 0;
    memset(frame, 0, len);
    frame[0] = 0xA6;
    frame[1] = 0xCD;
    frame[2] = len;
    frame[3] = 0x02;      // SRXL_CTRL_CMD_VTX
    frame[4] = replyID;
    frame[5] = band;
    frame[6] = channel;
    frame[7] = pit;
    frame[8] = power;
    uint16_t crc = Srxl2::crc16(&frame[1], len - 3);
    frame[10] = crc >> 8;
    frame[11] = crc & 0xFF;
    return len;
}

void test_parse_ctrl_frame_vtx() {
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x31, 2, 5, 0, 4);
    VtxPacket pkt;
    bool ok = Srxl2::parseFrame(frame, 12, &pkt);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(2, pkt.band);
    TEST_ASSERT_EQUAL_UINT8(5, pkt.channel);
    TEST_ASSERT_EQUAL_UINT8(0, pkt.pit);
    TEST_ASSERT_EQUAL_UINT8(4, pkt.power);
}

void test_parse_ctrl_frame_non_vtx_cmd_rejected() {
    uint8_t frame[12];
    memset(frame, 0, sizeof(frame));
    frame[0] = 0xA6;
    frame[1] = 0xCD;
    frame[2] = 12;
    frame[3] = 0x01;  // not SRXL_CTRL_CMD_VTX
    uint16_t crc = Srxl2::crc16(&frame[1], 9);
    frame[10] = crc >> 8;
    frame[11] = crc & 0xFF;
    VtxPacket pkt;
    TEST_ASSERT_FALSE(Srxl2::parseFrame(frame, 12, &pkt));
}

void test_extract_reply_id_ctrl_our_device() {
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x81, 0, 0, 0, 0);
    TEST_ASSERT_EQUAL_HEX8(0x81, Srxl2::extractReplyID(frame, 12));
}

void test_extract_reply_id_ctrl_other_device() {
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x21, 0, 0, 0, 0);
    TEST_ASSERT_EQUAL_HEX8(0x21, Srxl2::extractReplyID(frame, 12));
}

void test_extract_reply_id_non_ctrl_returns_zero() {
    uint8_t frame[21];
    memset(frame, 0, sizeof(frame));
    frame[0] = 0xA6;
    frame[1] = 0xE0;
    frame[2] = 21;
    frame[4] = 0x81;  // would look like our ID if type check were skipped
    TEST_ASSERT_EQUAL_HEX8(0x00, Srxl2::extractReplyID(frame, 21));
}

void test_extract_reply_id_bad_crc_returns_zero() {
    uint8_t frame[12];
    memset(frame, 0, sizeof(frame));
    frame[0] = 0xA6;
    frame[1] = 0xCD;
    frame[2] = 12;
    frame[4] = 0x81;
    frame[10] = 0xFF;  // bad CRC
    frame[11] = 0xFF;
    TEST_ASSERT_EQUAL_HEX8(0x00, Srxl2::extractReplyID(frame, 12));
}

void test_build_handshake_frame() {
    uint8_t frame[14];
    size_t len = Srxl2::buildHandshakeFrame(frame, sizeof(frame), 0xDEADBEEF);
    TEST_ASSERT_EQUAL(14, (int)len);
    TEST_ASSERT_EQUAL_HEX8(0xA6, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x21, frame[1]);
    TEST_ASSERT_EQUAL_UINT8(14, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x81, frame[3]);  // srcDevID
    TEST_ASSERT_EQUAL_HEX8(0xFF, frame[4]);  // destDevID broadcast
    TEST_ASSERT_EQUAL_UINT8(10,  frame[5]);  // priority
    TEST_ASSERT_EQUAL_HEX8(0xDE, frame[8]);  // uid MSB
    TEST_ASSERT_EQUAL_HEX8(0xAD, frame[9]);
    TEST_ASSERT_EQUAL_HEX8(0xBE, frame[10]);
    TEST_ASSERT_EQUAL_HEX8(0xEF, frame[11]); // uid LSB
    uint16_t expected_crc = Srxl2::crc16(&frame[1], 11);
    uint16_t actual_crc   = ((uint16_t)frame[12] << 8) | frame[13];
    TEST_ASSERT_EQUAL_HEX16(expected_crc, actual_crc);
}

void test_build_telemetry_frame() {
    uint8_t frame[22];
    size_t len = Srxl2::buildTelemetryFrame(frame, sizeof(frame), 1, 3, 0, 2, 0x1234);
    TEST_ASSERT_EQUAL(22, (int)len);
    TEST_ASSERT_EQUAL_HEX8(0xA6, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, frame[1]);  // SRXL_TELEM_ID
    TEST_ASSERT_EQUAL_UINT8(22, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, frame[3]);  // destDevID
    TEST_ASSERT_EQUAL_HEX8(0x0D, frame[4]);  // TELE_DEVICE_VTX
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[5]);  // secondaryID
    TEST_ASSERT_EQUAL_UINT8(1,    frame[6]);  // band
    TEST_ASSERT_EQUAL_UINT8(3,    frame[7]);  // channel
    TEST_ASSERT_EQUAL_UINT8(0,    frame[8]);  // pit
    TEST_ASSERT_EQUAL_UINT8(2,    frame[9]);  // power
    TEST_ASSERT_EQUAL_HEX8(0x12, frame[10]); // powerDec hi
    TEST_ASSERT_EQUAL_HEX8(0x34, frame[11]); // powerDec lo
    TEST_ASSERT_EQUAL_UINT8(0,    frame[12]); // region
    uint16_t expected_crc = Srxl2::crc16(&frame[1], 19);
    uint16_t actual_crc   = ((uint16_t)frame[20] << 8) | frame[21];
    TEST_ASSERT_EQUAL_HEX16(expected_crc, actual_crc);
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
    RUN_TEST(test_parse_ctrl_frame_vtx);
    RUN_TEST(test_parse_ctrl_frame_non_vtx_cmd_rejected);
    RUN_TEST(test_extract_reply_id_ctrl_our_device);
    RUN_TEST(test_extract_reply_id_ctrl_other_device);
    RUN_TEST(test_extract_reply_id_non_ctrl_returns_zero);
    RUN_TEST(test_extract_reply_id_bad_crc_returns_zero);
    RUN_TEST(test_build_handshake_frame);
    RUN_TEST(test_build_telemetry_frame);
    return UNITY_END();
}
