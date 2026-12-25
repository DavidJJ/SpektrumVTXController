#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxPacket.h"

// Spektrum remote receiver ("satellite") serial, also what an SPM4649T sends
// in SRXL v1 mode: 16-byte frames at 115200 8N1 every 11 or 22 ms, with no
// sync byte and no CRC, and nothing at all while there is no RF link.
//
//   byte 0     fades (internal remote) or RSSI; external remotes: fades high byte
//   byte 1     system (0x01, 0x12, 0xA2, 0xB2); external remotes: fades low byte
//   bytes 2-15 seven big-endian servo words
//
// The system byte is not used: external remotes have none, and a DSMX
// satellite on a DSM2 link reports 0xB2 while sending DSM2/22 1024 data.
//
// VTX control (not in Spektrum's specs; Betaflight's spektrum_vtx_control.h,
// confirmed by satellite captures): when the radio changes a VTX setting it
// replaces servo words 6-7 of a phase-0 frame with
//
//   0xE000E000 | band << 21 | channel << 16 | pit << 4 | region << 3 | power
//
// about 4 times, ~260 ms apart, and sends nothing between changes. The
// layout is the same in 1024 and 2048 mode.
namespace SpektrumSat {
constexpr size_t   FRAME_LEN       = 16;
constexpr uint32_t VTX_MARKER_MASK = 0xF000F000;
constexpr uint32_t VTX_MARKER      = 0xE000E000;

uint32_t vtxWord(const uint8_t* frame);              // bytes 12-15, big-endian
bool     parseVtx(const uint8_t* frame, VtxPacket* out);
}

// Splits the byte stream into frames at idle gaps. A satellite frame takes
// 1.4 ms on the wire and the next one starts 9.6 ms or more later, so a
// gap of GAP_US always means a frame boundary.
class SatFramer {
public:
    static constexpr uint32_t GAP_US = 3000;

    // Bytes read together may share one timestamp
    void feed(uint8_t b, uint32_t nowUs);
    // True when a burst of exactly FRAME_LEN bytes has ended (GAP_US of
    // silence, or the next burst started); copies it to out. Longer or
    // shorter bursts are dropped.
    bool poll(uint32_t nowUs, uint8_t* out);

private:
    void closeBurst();

    uint8_t  _buf[SpektrumSat::FRAME_LEN];
    uint8_t  _ready[SpektrumSat::FRAME_LEN];
    uint8_t  _len      = 0;
    bool     _overrun  = false;  // burst grew past FRAME_LEN
    bool     _hasReady = false;
    uint32_t _lastUs   = 0;
};

// The radio sends each VTX change about 4 times, ~260 ms apart. Repeats are
// dropped so that a VTX setting changed from the web UI in between isn't
// undone, while pressing SEND again on the radio still counts.
class SatVtxFilter {
public:
    static constexpr uint32_t REPEAT_MS = 1000;  // > the ~260 ms repeat spacing

    // True for a new command; false for a copy of the previous word arriving
    // within REPEAT_MS of the last copy
    bool isNew(uint32_t word, uint32_t nowMs);

private:
    uint32_t _word   = 0;
    uint32_t _lastMs = 0;
    bool     _have   = false;
};
