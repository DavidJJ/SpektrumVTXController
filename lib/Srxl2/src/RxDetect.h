#pragma once
#include <stdint.h>

// Receiver setting (VtxConfig::receiver)
enum class RxMode : uint8_t { AUTO, SRXL2, SATELLITE };
// What is on the wire
enum class RxType : uint8_t { UNKNOWN, SRXL2, SATELLITE };

// Decides whether GPIO0/1 carry SRXL2 or a Spektrum satellite (or SRXL v1),
// and whether we may transmit. Free of I/O so it can be unit-tested.
//
// AUTO stays silent for LISTEN_MS after boot. That is past a satellite's
// 200 ms bind window, so our bytes can't be taken as bind pulses. A
// CRC-valid SRXL2 frame means SRXL2. SAT_LOCK_FRAMES satellite frames in a row
// mean satellite. If nothing has been heard by then we start announcing
// SRXL2, because an SRXL2 receiver waits for us to speak first, but we keep
// listening. A satellite with no RF link is silent and only shows up once
// the radio is switched on. When it does, we stop transmitting for good.
//
// SRXL2 skips detection and transmits as before. SATELLITE never transmits:
// for listening on a satellite wire that also feeds a flight controller.
class RxDetect {
public:
    static constexpr uint32_t LISTEN_MS        = 500;
    static constexpr uint8_t  SAT_LOCK_FRAMES  = 3;
    static constexpr uint32_t SAT_MAX_GAP_MS   = 50;   // 22 ms frames, plus a lost one or two
    static constexpr uint32_t SAT_LINK_TIMEOUT_MS = 100;

    void begin(RxMode mode, uint32_t now);
    void onSrxl2Frame();               // a CRC-valid 0xA6 frame
    void onSatFrame(uint32_t now);     // a 16-byte burst that is not an SRXL2 frame

    RxType type() const { return _type; }
    bool   mayTransmit(uint32_t now) const;
    bool   wantsSrxl2() const { return _type != RxType::SATELLITE; }
    bool   wantsSat() const   { return _type != RxType::SRXL2; }
    bool   satLinked(uint32_t now) const;

private:
    RxMode   _mode      = RxMode::AUTO;
    // Written by the receiver task, read by loop(); single bytes and an
    // aligned word on a single core, so a read can't tear
    volatile RxType   _type      = RxType::UNKNOWN;
    volatile uint32_t _lastSatMs = 0;
    uint32_t _startMs   = 0;
    uint8_t  _satStreak = 0;
    bool     _satSeen   = false;
};
