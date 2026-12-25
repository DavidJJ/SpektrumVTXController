#include <unity.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "SpektrumSat.h"
#include "RxDetect.h"

// Frames from satellite captures (SpektrumSerialListener) made while changing
// VTX settings from the radio
static void hexToFrame(const char* hex, uint8_t* out) {
    for (size_t i = 0; i < SpektrumSat::FRAME_LEN; i++) {
        unsigned v;
        sscanf(&hex[i * 2], "%2x", &v);
        out[i] = static_cast<uint8_t>(v);
    }
}

static VtxPacket decode(const char* hex, bool* ok) {
    uint8_t f[SpektrumSat::FRAME_LEN];
    hexToFrame(hex, f);
    VtxPacket pkt{};
    *ok = SpektrumSat::parseVtx(f, &pkt);
    return pkt;
}

// DSMX satellite alone, internal remote, header 00 B2
void test_vtx_dsmx_fatshark_ch1_25mw() {
    bool ok;
    const VtxPacket p = decode("00b20b842eaa147621563156e000e002", &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(0, p.band);
    TEST_ASSERT_EQUAL_UINT8(0, p.channel);
    TEST_ASSERT_EQUAL_UINT8(0, p.pit);
    TEST_ASSERT_EQUAL_UINT8(2, p.power);
}

void test_vtx_pit_on() {
    bool ok;
    const VtxPacket p = decode("00b20b822eaa147521563156e000e012", &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(1, p.pit);
    TEST_ASSERT_EQUAL_UINT8(2, p.power);
}

// NX10 bound to a DSM2-only AR6200: 1024-mode data, system byte wrongly B2
void test_vtx_dsm2_22ms_1024_mode() {
    bool ok;
    const VtxPacket p = decode("03b20604175513550a0218abe000e002", &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(0, p.band);
    TEST_ASSERT_EQUAL_UINT8(2, p.power);
}

// AR8000 external remote: bytes 0-1 are a fade count, no system byte
void test_vtx_external_remote_race_ch2() {
    bool ok;
    const VtxPacket p = decode("0000095c2c0013fe24003400e021e003", &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(1, p.band);
    TEST_ASSERT_EQUAL_UINT8(1, p.channel);
    TEST_ASSERT_EQUAL_UINT8(3, p.power);
}

void test_vtx_band_a_ch8_max_power() {
    bool ok;
    // e087 e006: band 4 (A), channel 7, 601+ mW
    const VtxPacket p = decode("00b20b842eaa147621563156e087e006", &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(4, p.band);
    TEST_ASSERT_EQUAL_UINT8(7, p.channel);
    TEST_ASSERT_EQUAL_UINT8(6, p.power);
}

void test_no_vtx_in_normal_frame() {
    bool ok;
    decode("00b20b842eaa147621563156ffff6100", &ok);
    TEST_ASSERT_FALSE(ok);
}

// Phase-1 frame (byte 2 bit 7 set); the radio never puts the word there
void test_no_vtx_in_phase1_frame() {
    bool ok;
    decode("00b281563b8d1bf644054bfee000e002", &ok);
    TEST_ASSERT_FALSE(ok);
}

// Only one of the two words has the 0xE marker
void test_no_vtx_half_marker() {
    bool ok;
    decode("00b20b842eaa147621563156e0006100", &ok);
    TEST_ASSERT_FALSE(ok);
}

void test_vtx_word_big_endian() {
    uint8_t f[SpektrumSat::FRAME_LEN];
    hexToFrame("00b20b842eaa147621563156e021e003", f);
    TEST_ASSERT_EQUAL_HEX32(0xE021E003, SpektrumSat::vtxWord(f));
}

// ── SatFramer ───────────────────────────────────────────────────────

static void feedBytes(SatFramer& fr, const uint8_t* data, size_t n, uint32_t us) {
    for (size_t i = 0; i < n; i++) fr.feed(data[i], us);
}

void test_framer_frame_after_gap() {
    SatFramer fr;
    uint8_t in[16], out[16];
    hexToFrame("00b20b842eaa147621563156e000e002", in);
    feedBytes(fr, in, 16, 1000);
    TEST_ASSERT_FALSE(fr.poll(1000 + SatFramer::GAP_US - 1, out)); // gap not over yet
    TEST_ASSERT_TRUE(fr.poll(1000 + SatFramer::GAP_US, out));
    TEST_ASSERT_EQUAL_MEMORY(in, out, 16);
    TEST_ASSERT_FALSE(fr.poll(50000, out));                         // only once
}

// A frame split across two reads (timestamps < GAP_US apart) stays whole
void test_framer_split_read() {
    SatFramer fr;
    uint8_t in[16], out[16];
    hexToFrame("00b20b842eaa147621563156e000e002", in);
    feedBytes(fr, in, 7, 1000);
    feedBytes(fr, in + 7, 9, 1800);
    TEST_ASSERT_TRUE(fr.poll(1800 + SatFramer::GAP_US, out));
    TEST_ASSERT_EQUAL_MEMORY(in, out, 16);
}

void test_framer_drops_long_and_short_bursts() {
    SatFramer fr;
    uint8_t junk[40] = {0}, out[16];
    feedBytes(fr, junk, 22, 1000);                   // an SRXL2-sized frame
    TEST_ASSERT_FALSE(fr.poll(20000, out));
    feedBytes(fr, junk, 15, 30000);
    TEST_ASSERT_FALSE(fr.poll(50000, out));
}

// The task was held off and the next frame starts before poll() ran
void test_framer_next_burst_closes_previous() {
    SatFramer fr;
    uint8_t a[16], b[16], out[16];
    hexToFrame("00b20b842eaa147621563156e000e002", a);
    hexToFrame("00b281563b8d1bf644054bfeffff6100", b);
    feedBytes(fr, a, 16, 1000);
    feedBytes(fr, b, 3, 12000);
    TEST_ASSERT_TRUE(fr.poll(12000, out));
    TEST_ASSERT_EQUAL_MEMORY(a, out, 16);
}

// ── SatVtxFilter ────────────────────────────────────────────────────

void test_filter_drops_burst_repeats() {
    SatVtxFilter f;
    TEST_ASSERT_TRUE(f.isNew(0xE000E002, 1000));
    TEST_ASSERT_FALSE(f.isNew(0xE000E002, 1260));
    TEST_ASSERT_FALSE(f.isNew(0xE000E002, 1520));
    TEST_ASSERT_FALSE(f.isNew(0xE000E002, 1780));
}

void test_filter_new_word_is_new() {
    SatVtxFilter f;
    TEST_ASSERT_TRUE(f.isNew(0xE000E002, 1000));
    TEST_ASSERT_TRUE(f.isNew(0xE000E012, 1100));
}

// Pressing SEND again later with the same settings counts again
void test_filter_same_word_after_quiet_is_new() {
    SatVtxFilter f;
    TEST_ASSERT_TRUE(f.isNew(0xE000E002, 1000));
    TEST_ASSERT_FALSE(f.isNew(0xE000E002, 1780));
    TEST_ASSERT_TRUE(f.isNew(0xE000E002, 1780 + SatVtxFilter::REPEAT_MS));
}

// ── RxDetect ────────────────────────────────────────────────────────

void test_detect_auto_silent_while_listening() {
    RxDetect d;
    d.begin(RxMode::AUTO, 100);
    TEST_ASSERT_EQUAL(RxType::UNKNOWN, d.type());
    TEST_ASSERT_FALSE(d.mayTransmit(100));
    TEST_ASSERT_FALSE(d.mayTransmit(100 + RxDetect::LISTEN_MS - 1));
    TEST_ASSERT_TRUE(d.wantsSat());
    TEST_ASSERT_TRUE(d.wantsSrxl2());
}

void test_detect_auto_falls_back_to_srxl2_announce() {
    RxDetect d;
    d.begin(RxMode::AUTO, 100);
    TEST_ASSERT_TRUE(d.mayTransmit(100 + RxDetect::LISTEN_MS));
    TEST_ASSERT_EQUAL(RxType::UNKNOWN, d.type()); // still listening for a satellite
}

void test_detect_auto_srxl2_frame_locks_srxl2() {
    RxDetect d;
    d.begin(RxMode::AUTO, 0);
    d.onSrxl2Frame();
    TEST_ASSERT_EQUAL(RxType::SRXL2, d.type());
    TEST_ASSERT_TRUE(d.mayTransmit(10));          // no need to wait any more
    TEST_ASSERT_FALSE(d.wantsSat());
    for (uint32_t t = 20; t < 100; t += 11) d.onSatFrame(t);
    TEST_ASSERT_EQUAL(RxType::SRXL2, d.type());
}

void test_detect_auto_satellite_locks_after_frames_in_a_row() {
    RxDetect d;
    d.begin(RxMode::AUTO, 0);
    d.onSatFrame(20);
    d.onSatFrame(31);
    TEST_ASSERT_EQUAL(RxType::UNKNOWN, d.type());
    d.onSatFrame(42);
    TEST_ASSERT_EQUAL(RxType::SATELLITE, d.type());
    TEST_ASSERT_FALSE(d.mayTransmit(10000));
    TEST_ASSERT_FALSE(d.wantsSrxl2());
}

void test_detect_auto_scattered_bursts_do_not_lock() {
    RxDetect d;
    d.begin(RxMode::AUTO, 0);
    const uint32_t gap = RxDetect::SAT_MAX_GAP_MS + 1;
    d.onSatFrame(10);
    d.onSatFrame(10 + gap);
    d.onSatFrame(10 + 2 * gap);
    TEST_ASSERT_EQUAL(RxType::UNKNOWN, d.type());
}

// Radio switched on after we already started announcing SRXL2
void test_detect_auto_late_satellite_stops_transmitting() {
    RxDetect d;
    d.begin(RxMode::AUTO, 0);
    TEST_ASSERT_TRUE(d.mayTransmit(2000));
    d.onSatFrame(5000);
    d.onSatFrame(5022);
    d.onSatFrame(5044);
    TEST_ASSERT_EQUAL(RxType::SATELLITE, d.type());
    TEST_ASSERT_FALSE(d.mayTransmit(5050));
}

void test_detect_satellite_mode_never_transmits() {
    RxDetect d;
    d.begin(RxMode::SATELLITE, 0);
    TEST_ASSERT_EQUAL(RxType::SATELLITE, d.type());
    TEST_ASSERT_FALSE(d.mayTransmit(0));
    TEST_ASSERT_FALSE(d.mayTransmit(100000));
    d.onSrxl2Frame();
    TEST_ASSERT_EQUAL(RxType::SATELLITE, d.type());
}

void test_detect_srxl2_mode_transmits_at_once() {
    RxDetect d;
    d.begin(RxMode::SRXL2, 0);
    TEST_ASSERT_EQUAL(RxType::SRXL2, d.type());
    TEST_ASSERT_TRUE(d.mayTransmit(0));
    TEST_ASSERT_FALSE(d.wantsSat());
}

void test_detect_sat_link_times_out() {
    RxDetect d;
    d.begin(RxMode::SATELLITE, 0);
    TEST_ASSERT_FALSE(d.satLinked(5));            // nothing heard yet
    d.onSatFrame(100);
    TEST_ASSERT_TRUE(d.satLinked(150));
    TEST_ASSERT_FALSE(d.satLinked(100 + RxDetect::SAT_LINK_TIMEOUT_MS));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_vtx_dsmx_fatshark_ch1_25mw);
    RUN_TEST(test_vtx_pit_on);
    RUN_TEST(test_vtx_dsm2_22ms_1024_mode);
    RUN_TEST(test_vtx_external_remote_race_ch2);
    RUN_TEST(test_vtx_band_a_ch8_max_power);
    RUN_TEST(test_no_vtx_in_normal_frame);
    RUN_TEST(test_no_vtx_in_phase1_frame);
    RUN_TEST(test_no_vtx_half_marker);
    RUN_TEST(test_vtx_word_big_endian);
    RUN_TEST(test_framer_frame_after_gap);
    RUN_TEST(test_framer_split_read);
    RUN_TEST(test_framer_drops_long_and_short_bursts);
    RUN_TEST(test_framer_next_burst_closes_previous);
    RUN_TEST(test_filter_drops_burst_repeats);
    RUN_TEST(test_filter_new_word_is_new);
    RUN_TEST(test_filter_same_word_after_quiet_is_new);
    RUN_TEST(test_detect_auto_silent_while_listening);
    RUN_TEST(test_detect_auto_falls_back_to_srxl2_announce);
    RUN_TEST(test_detect_auto_srxl2_frame_locks_srxl2);
    RUN_TEST(test_detect_auto_satellite_locks_after_frames_in_a_row);
    RUN_TEST(test_detect_auto_scattered_bursts_do_not_lock);
    RUN_TEST(test_detect_auto_late_satellite_stops_transmitting);
    RUN_TEST(test_detect_satellite_mode_never_transmits);
    RUN_TEST(test_detect_srxl2_mode_transmits_at_once);
    RUN_TEST(test_detect_sat_link_times_out);
    return UNITY_END();
}
