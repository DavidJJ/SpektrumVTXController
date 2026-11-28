#pragma once
#include <stdint.h>
#include <stddef.h>

struct VtxPacket {
    uint8_t band;      // Spektrum band index (0-4)
    uint8_t channel;   // Channel index (0-7)
    uint8_t pit;       // Pit mode flag (0=race, 1=pit)
    uint8_t power;     // Power level index (0-6)
};

#define SRXL2_SYNC          0xA6
#define SRXL2_TYPE_CHANNEL  0xE0
#define SRXL2_TYPE_CTRL     0xCD
#define SRXL_HANDSHAKE_ID   0x21
#define SRXL_TELEM_ID       0x80
// VTX device type (0x8_), unit 0. In Spektrum's reference library only a
// device whose low nibble is 0 announces itself; 0x81 (the default VTX ID)
// waits to be asked, and so does the receiver (0x21), so neither would speak.
#define SRXL_MY_DEVICE_ID   0x80
#define SRXL_UNPROMPTED_DEST 0x00 // handshake dest when no master is known yet
#define SRXL_BROADCAST_ID   0xFF
#define SRXL_CTRL_CMD_CHANNEL 0x00
#define SRXL_CTRL_CMD_VTX   0x02
#define TELE_DEVICE_VTX     0x0D
#define SRXL2_MAX_FRAME     80

class Srxl2 {
public:
    // Handshake state, after the reference library's SrxlState
    enum State : uint8_t { STARTUP, ANNOUNCE, LISTEN, RUNNING };
    static constexpr uint32_t STARTUP_MS   = 50;  // quiet bus before announcing
    static constexpr uint32_t ANNOUNCE_MS  = 50;  // unprompted handshake period
    static constexpr uint32_t LISTEN_MS    = 150; // wait for the master's handshake
    static constexpr uint32_t RX_TIMEOUT_MS = 50; // silence that drops a running link
    static constexpr int16_t  NO_HANDSHAKE = -1;

    void begin();
    bool poll(VtxPacket* out);
    bool telemPending() const { return _telemPending; }
    void sendTelemetry(uint8_t band, uint8_t channel, uint8_t pit,
                       uint8_t power, uint16_t powerDec);

    // Link state machine, kept free of I/O so it can be unit-tested.
    // onFrame() takes CRC-valid frames; handshakeDue() returns the destDevID
    // of a handshake to send now, or NO_HANDSHAKE.
    void    resetLink(uint32_t now);
    void    onFrame(const uint8_t* frame, size_t len, uint32_t now);
    int16_t handshakeDue(uint32_t now);
    State   state() const    { return _state; }
    bool    linked() const   { return _state == RUNNING; }
    uint8_t masterId() const { return _masterId; }

    static uint16_t crc16(const uint8_t* data, size_t len);
    static uint16_t frameCrc(const uint8_t* frame, size_t len);
    static bool     crcValid(const uint8_t* frame, size_t len);
    static bool     findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out);
    static bool     parseFrame(const uint8_t* frame, size_t len, VtxPacket* out);
    // parseVtx() and replyIdOf() take frames whose length and CRC are already checked
    static bool     parseVtx(const uint8_t* frame, size_t len, VtxPacket* out);
    static uint8_t  replyIdOf(const uint8_t* frame, size_t len); // 0 if not a control frame
    static size_t   buildHandshakeFrame(uint8_t* frame, size_t frameSize, uint32_t uid,
                                        uint8_t destId);
    static size_t   buildTelemetryFrame(uint8_t* frame, size_t frameSize, uint8_t destId,
                                        uint8_t band, uint8_t channel, uint8_t pit,
                                        uint8_t power, uint16_t powerDec);

private:
    uint8_t  _buf[SRXL2_MAX_FRAME];
    uint8_t  _bufLen       = 0;
    bool     _telemPending = false;

    State    _state        = STARTUP;
    uint8_t  _masterId     = 0;      // set by the master's broadcast handshake, kept across resets
    int16_t  _replyTo      = NO_HANDSHAKE;
    uint32_t _lastRxMs     = 0;      // last valid frame, or state entry
    uint32_t _lastTxMs     = 0;      // last unprompted handshake

    bool processBuffer(VtxPacket* out);
    void sendFrame(const uint8_t* frame, size_t len);
    void sendHandshake(uint8_t destId);
};
