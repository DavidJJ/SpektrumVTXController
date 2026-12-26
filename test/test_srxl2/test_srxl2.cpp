#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "Srxl2.h"

// CRC-16/XMODEM catalogue check value; Spektrum's srxlCrc16() is this CRC
void test_crc16_known_value() {
    const uint8_t data[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
    TEST_ASSERT_EQUAL_HEX16(0x31C3, Srxl2Frame::crc16(data, sizeof(data)));
}

// The frame CRC starts at the 0xA6 sync byte
void test_frame_crc_covers_sync_byte() {
    const uint8_t frame[] = { 0xA6, 0x21, 0x07, 0x00, 0x00, 0x00, 0x00 };
    TEST_ASSERT_EQUAL_HEX16(Srxl2Frame::crc16(frame, 5), Srxl2Frame::frameCrc(frame, sizeof(frame)));
    TEST_ASSERT_NOT_EQUAL(Srxl2Frame::crc16(&frame[1], 4), Srxl2Frame::frameCrc(frame, sizeof(frame)));
}

void test_find_vtx_not_present() {
    uint8_t payload[] = { 0x01, 0x00, 0x00, 0x00 };
    VtxPacket pkt;
    bool found = Srxl2Frame::findVtxInPayload(payload, sizeof(payload), &pkt);
    TEST_ASSERT_FALSE(found);
}

void test_find_vtx_present() {
    uint8_t payload[] = {
        0x00, 0x00, 0x00, 0x00,
        0x0D, 0x00, 0x01, 0x02, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    VtxPacket pkt;
    bool found = Srxl2Frame::findVtxInPayload(payload, sizeof(payload), &pkt);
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

    uint16_t crc = Srxl2Frame::frameCrc(frame, frame[2]);
    frame[frame[2] - 2] = crc >> 8;
    frame[frame[2] - 1] = crc & 0xFF;

    VtxPacket pkt;
    bool ok = Srxl2Frame::parseFrame(frame, frame[2], &pkt);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(1, pkt.band);
    TEST_ASSERT_EQUAL_UINT8(3, pkt.channel);
    TEST_ASSERT_EQUAL_UINT8(0, pkt.pit);
    TEST_ASSERT_EQUAL_UINT8(4, pkt.power);
}

void test_bad_crc_rejected() {
    uint8_t frame[] = { 0xA6, 0xE0, 0x07, 0x00, 0x00, 0xFF, 0xFF };
    VtxPacket pkt;
    bool ok = Srxl2Frame::parseFrame(frame, sizeof(frame), &pkt);
    TEST_ASSERT_FALSE(ok);
}

void test_wrong_sync_rejected() {
    uint8_t frame[] = { 0x00, 0xE0, 0x07, 0x00, 0x00, 0x00, 0x00 };
    VtxPacket pkt;
    bool ok = Srxl2Frame::parseFrame(frame, sizeof(frame), &pkt);
    TEST_ASSERT_FALSE(ok);
}

void test_wrong_type_rejected() {
    uint8_t frame[] = { 0xA6, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00 };
    VtxPacket pkt;
    bool ok = Srxl2Frame::parseFrame(frame, sizeof(frame), &pkt);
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
    uint16_t crc = Srxl2Frame::frameCrc(frame, len);
    frame[10] = crc >> 8;
    frame[11] = crc & 0xFF;
    return len;
}

void test_parse_ctrl_frame_vtx() {
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x31, 2, 5, 0, 4);
    VtxPacket pkt;
    bool ok = Srxl2Frame::parseFrame(frame, 12, &pkt);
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
    uint16_t crc = Srxl2Frame::frameCrc(frame, 12);
    frame[10] = crc >> 8;
    frame[11] = crc & 0xFF;
    VtxPacket pkt;
    TEST_ASSERT_FALSE(Srxl2Frame::parseFrame(frame, 12, &pkt));
}

void test_reply_id_ctrl_our_device() {
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x80, 0, 0, 0, 0);
    TEST_ASSERT_EQUAL_HEX8(0x80, Srxl2Frame::replyIdOf(frame, 12));
}

void test_reply_id_ctrl_other_device() {
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x21, 0, 0, 0, 0);
    TEST_ASSERT_EQUAL_HEX8(0x21, Srxl2Frame::replyIdOf(frame, 12));
}

void test_reply_id_non_ctrl_returns_zero() {
    uint8_t frame[21];
    memset(frame, 0, sizeof(frame));
    frame[0] = 0xA6;
    frame[1] = 0xE0;
    frame[2] = 21;
    frame[4] = 0x80;  // would look like our ID if type check were skipped
    TEST_ASSERT_EQUAL_HEX8(0x00, Srxl2Frame::replyIdOf(frame, 21));
}

void test_build_handshake_frame() {
    uint8_t frame[14];
    size_t len = Srxl2Frame::buildHandshakeFrame(frame, sizeof(frame), 0xDEADBEEF, 0x00);
    TEST_ASSERT_EQUAL(14, (int)len);
    TEST_ASSERT_EQUAL_HEX8(0xA6, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x21, frame[1]);
    TEST_ASSERT_EQUAL_UINT8(14, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x80, frame[3]);  // srcDevID
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[4]);  // destDevID: unprompted
    TEST_ASSERT_EQUAL_UINT8(10,  frame[5]);  // priority
    TEST_ASSERT_EQUAL_HEX8(0xEF, frame[8]);  // uid, little-endian
    TEST_ASSERT_EQUAL_HEX8(0xBE, frame[9]);
    TEST_ASSERT_EQUAL_HEX8(0xAD, frame[10]);
    TEST_ASSERT_EQUAL_HEX8(0xDE, frame[11]);
    uint16_t expected_crc = Srxl2Frame::crc16(frame, 12);
    uint16_t actual_crc   = ((uint16_t)frame[12] << 8) | frame[13];
    TEST_ASSERT_EQUAL_HEX16(expected_crc, actual_crc);
}

void test_build_telemetry_frame() {
    uint8_t frame[22];
    size_t len = Srxl2Frame::buildTelemetryFrame(frame, sizeof(frame), 0x21, 1, 3, 0, 2, 0x1234);
    TEST_ASSERT_EQUAL(22, (int)len);
    TEST_ASSERT_EQUAL_HEX8(0xA6, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, frame[1]);  // SRXL_TELEM_ID
    TEST_ASSERT_EQUAL_UINT8(22, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x21, frame[3]);  // destDevID
    TEST_ASSERT_EQUAL_HEX8(0x0D, frame[4]);  // TELE_DEVICE_VTX
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[5]);  // secondaryID
    TEST_ASSERT_EQUAL_UINT8(1,    frame[6]);  // band
    TEST_ASSERT_EQUAL_UINT8(3,    frame[7]);  // channel
    TEST_ASSERT_EQUAL_UINT8(0,    frame[8]);  // pit
    TEST_ASSERT_EQUAL_UINT8(2,    frame[9]);  // power
    TEST_ASSERT_EQUAL_HEX8(0x34, frame[10]); // powerDec lo (little-endian)
    TEST_ASSERT_EQUAL_HEX8(0x12, frame[11]); // powerDec hi
    TEST_ASSERT_EQUAL_UINT8(0,    frame[12]); // region
    for (int i = 13; i < 20; i++) TEST_ASSERT_EQUAL_HEX8(0xFF, frame[i]); // unused
    uint16_t expected_crc = Srxl2Frame::crc16(frame, 20);
    uint16_t actual_crc   = ((uint16_t)frame[20] << 8) | frame[21];
    TEST_ASSERT_EQUAL_HEX16(expected_crc, actual_crc);
}

// --- link state machine ---

static size_t makeHandshake(uint8_t* frame, uint8_t src, uint8_t dest) {
    memset(frame, 0, 14);
    frame[0] = 0xA6;
    frame[1] = 0x21;
    frame[2] = 14;
    frame[3] = src;
    frame[4] = dest;
    const uint16_t crc = Srxl2Frame::frameCrc(frame, 14);
    frame[12] = crc >> 8;
    frame[13] = crc & 0xFF;
    return 14;
}

void test_link_waits_before_announcing() {
    Srxl2 link;
    link.resetLink(1000);
    TEST_ASSERT_EQUAL_INT16(Srxl2::NO_HANDSHAKE, link.handshakeDue(1000 + Srxl2::STARTUP_MS - 1));
    TEST_ASSERT_EQUAL_INT16(0x00, link.handshakeDue(1000 + Srxl2::STARTUP_MS));
    TEST_ASSERT_EQUAL(Srxl2::ANNOUNCE, link.state());
}

void test_link_repeats_announcement() {
    Srxl2 link;
    link.resetLink(0);
    TEST_ASSERT_EQUAL_INT16(0x00, link.handshakeDue(50));
    TEST_ASSERT_EQUAL_INT16(Srxl2::NO_HANDSHAKE, link.handshakeDue(99));
    TEST_ASSERT_EQUAL_INT16(0x00, link.handshakeDue(100));
}

void test_link_master_handshake_answers_announcement() {
    Srxl2 link;
    link.resetLink(0);
    link.handshakeDue(50);                       // announced
    uint8_t hs[14];
    const Srxl2::Action a = link.onFrame(hs, makeHandshake(hs, 0x21, SRXL_MY_DEVICE_ID), 55);
    TEST_ASSERT_EQUAL(Srxl2::Action::NONE, a.kind);  // no echo reply
    TEST_ASSERT_EQUAL(Srxl2::LISTEN, link.state());
    TEST_ASSERT_EQUAL_INT16(Srxl2::NO_HANDSHAKE, link.handshakeDue(56));
}

void test_link_replies_to_unsolicited_master_handshake() {
    Srxl2 link;
    link.resetLink(0);
    uint8_t hs[14];
    // still in startup
    const Srxl2::Action a = link.onFrame(hs, makeHandshake(hs, 0x21, SRXL_MY_DEVICE_ID), 10);
    TEST_ASSERT_EQUAL(Srxl2::Action::HANDSHAKE, a.kind);
    TEST_ASSERT_EQUAL_HEX8(0x21, a.dest);
    TEST_ASSERT_EQUAL_INT16(Srxl2::NO_HANDSHAKE, link.handshakeDue(11)); // answered once, not again
}

void test_link_broadcast_handshake_starts_running() {
    Srxl2 link;
    link.resetLink(0);
    uint8_t hs[14];
    link.onFrame(hs, makeHandshake(hs, 0x21, 0xFF), 60);
    TEST_ASSERT_EQUAL(Srxl2::RUNNING, link.state());
    TEST_ASSERT_EQUAL_HEX8(0x21, link.masterId());
}

void test_link_silence_drops_back_to_startup() {
    Srxl2 link;
    link.resetLink(0);
    uint8_t hs[14];
    link.onFrame(hs, makeHandshake(hs, 0x21, 0xFF), 60);
    link.handshakeDue(60 + Srxl2::RX_TIMEOUT_MS);
    TEST_ASSERT_EQUAL(Srxl2::STARTUP, link.state());
    TEST_ASSERT_EQUAL_HEX8(0x21, link.masterId()); // kept, so telemetry isn't sent to 0xFF
}

void test_link_ctrl_poll_for_us_returns_telemetry() {
    Srxl2 link;
    link.resetLink(0);
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), SRXL_MY_DEVICE_ID, 0, 0, 0, 0);
    TEST_ASSERT_EQUAL(Srxl2::Action::TELEMETRY, link.onFrame(frame, 12, 5).kind);
    TEST_ASSERT_EQUAL(Srxl2::RUNNING, link.state());
}

void test_link_poll_for_other_device_returns_none() {
    Srxl2 link;
    link.resetLink(0);
    uint8_t frame[12];
    makeCtrlFrame(frame, sizeof(frame), 0x21, 0, 0, 0, 0);
    TEST_ASSERT_EQUAL(Srxl2::Action::NONE, link.onFrame(frame, 12, 5).kind);
}

void test_link_broadcast_handshake_returns_none() {
    Srxl2 link;
    link.resetLink(0);
    uint8_t hs[14];
    TEST_ASSERT_EQUAL(Srxl2::Action::NONE, link.onFrame(hs, makeHandshake(hs, 0x21, 0xFF), 60).kind);
}

// --- telemetry snapshot ---

void test_telemetry_snapshot_round_trip() {
    Srxl2 link;
    VtxTelemetry t;
    t.band = 2; t.channel = 5; t.pit = 1; t.power = 3; t.powerMw = 600;
    link.setTelemetry(t);
    const VtxTelemetry got = link.telemetry();
    TEST_ASSERT_EQUAL_UINT8(2, got.band);
    TEST_ASSERT_EQUAL_UINT8(5, got.channel);
    TEST_ASSERT_EQUAL_UINT8(1, got.pit);
    TEST_ASSERT_EQUAL_UINT8(3, got.power);
    TEST_ASSERT_EQUAL_UINT16(600, got.powerMw);
}

void test_telemetry_reply_goes_to_master() {
    VtxTelemetry t;
    t.band = 1; t.channel = 3; t.power = 2; t.powerMw = 0x0190; // 400 mW
    uint8_t frame[22];
    TEST_ASSERT_EQUAL(22, (int)Srxl2Frame::buildTelemetryReply(frame, sizeof(frame), 0x21, t));
    TEST_ASSERT_EQUAL_HEX8(0x21, frame[3]);
    TEST_ASSERT_EQUAL_UINT8(1, frame[6]);
    TEST_ASSERT_EQUAL_UINT8(3, frame[7]);
    TEST_ASSERT_EQUAL_UINT8(0, frame[8]);
    TEST_ASSERT_EQUAL_UINT8(2, frame[9]);
    TEST_ASSERT_EQUAL_HEX8(0x90, frame[10]); // powerMw little-endian
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[11]);
    for (int i = 13; i < 20; i++) TEST_ASSERT_EQUAL_HEX8(0xFF, frame[i]);
    TEST_ASSERT_TRUE(Srxl2Frame::crcValid(frame, 22));
}

void test_telemetry_reply_without_master_is_broadcast() {
    VtxTelemetry t;
    uint8_t frame[22];
    Srxl2Frame::buildTelemetryReply(frame, sizeof(frame), 0x00, t);
    TEST_ASSERT_EQUAL_HEX8(SRXL_BROADCAST_ID, frame[3]);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_crc16_known_value);
    RUN_TEST(test_frame_crc_covers_sync_byte);
    RUN_TEST(test_link_waits_before_announcing);
    RUN_TEST(test_link_repeats_announcement);
    RUN_TEST(test_link_master_handshake_answers_announcement);
    RUN_TEST(test_link_replies_to_unsolicited_master_handshake);
    RUN_TEST(test_link_broadcast_handshake_starts_running);
    RUN_TEST(test_link_silence_drops_back_to_startup);
    RUN_TEST(test_link_ctrl_poll_for_us_returns_telemetry);
    RUN_TEST(test_link_poll_for_other_device_returns_none);
    RUN_TEST(test_link_broadcast_handshake_returns_none);
    RUN_TEST(test_telemetry_snapshot_round_trip);
    RUN_TEST(test_telemetry_reply_goes_to_master);
    RUN_TEST(test_telemetry_reply_without_master_is_broadcast);
    RUN_TEST(test_find_vtx_not_present);
    RUN_TEST(test_find_vtx_present);
    RUN_TEST(test_valid_frame_parsed);
    RUN_TEST(test_bad_crc_rejected);
    RUN_TEST(test_wrong_sync_rejected);
    RUN_TEST(test_wrong_type_rejected);
    RUN_TEST(test_parse_ctrl_frame_vtx);
    RUN_TEST(test_parse_ctrl_frame_non_vtx_cmd_rejected);
    RUN_TEST(test_reply_id_ctrl_our_device);
    RUN_TEST(test_reply_id_ctrl_other_device);
    RUN_TEST(test_reply_id_non_ctrl_returns_zero);
    RUN_TEST(test_build_handshake_frame);
    RUN_TEST(test_build_telemetry_frame);
    return UNITY_END();
}
