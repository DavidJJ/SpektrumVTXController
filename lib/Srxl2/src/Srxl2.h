#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxPacket.h"
#include "SpektrumSat.h"
#include "RxDetect.h"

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

// The receiver link runs in its own FreeRTOS task, which owns UART0 and
// answers polls and handshakes the moment they arrive. loop() only talks to it
// through takeVtxCommand(), setTelemetry(), rxType(), rxLinked() and
// printDebug(). The task must never log: a USB write can block for seconds
// when no host is reading.
//
// The same task also reads a Spektrum satellite (or SRXL v1) on the same
// wire. RxDetect decides which one is there and whether we may transmit.
class Srxl2 {
public:
    // What to send in reply to a frame, decided by onFrame()
    struct Action {
        enum Kind : uint8_t { NONE, TELEMETRY, HANDSHAKE } kind = NONE;
        uint8_t dest = 0;   // HANDSHAKE: destDevID to send to
    };

    // Handshake state, after the reference library's SrxlState
    enum State : uint8_t { STARTUP, ANNOUNCE, LISTEN, RUNNING };
    static constexpr uint32_t STARTUP_MS   = 50;  // quiet bus before announcing
    static constexpr uint32_t ANNOUNCE_MS  = 50;  // unprompted handshake period
    static constexpr uint32_t LISTEN_MS    = 150; // wait for the master's handshake
    static constexpr uint32_t RX_TIMEOUT_MS = 50; // silence that drops a running link
    static constexpr int16_t  NO_HANDSHAKE = -1;
    // Above AsyncTCP (10) so web traffic can't delay a reply, below lwIP (18).
    // Single core: the task blocks every iteration so lower priorities still run.
    static constexpr unsigned TASK_PRIORITY = 12;
    static constexpr unsigned TASK_STACK    = 4096;

    void begin(RxMode mode);                 // opens UART0 and starts the task
    bool takeVtxCommand(VtxPacket& out);     // newest VTX command since the last call
    RxType rxType() const { return _detect.type(); }
    // SRXL2 handshake done and frames arriving, or satellite frames arriving
    bool rxLinked(uint32_t now) const {
        return _detect.type() == RxType::SATELLITE ? _detect.satLinked(now) : linked();
    }
    void setTelemetry(const VtxTelemetry& t);
    VtxTelemetry telemetry() const;
    void printDebug();                       // SRXL2_DEBUG: call from loop(), no-op otherwise

    // Link state machine, kept free of I/O so it can be unit-tested.
    // onFrame() takes CRC-valid frames and says what to send back right away;
    // handshakeDue() returns the destDevID of an unprompted handshake to send
    // now, or NO_HANDSHAKE.
    void    resetLink(uint32_t now);
    Action  onFrame(const uint8_t* frame, size_t len, uint32_t now);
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
    // Telemetry to the master, or to 0xFF (which asks for a new handshake) if none is known
    static size_t   buildTelemetryReply(uint8_t* frame, size_t frameSize, uint8_t masterId,
                                        const VtxTelemetry& t);

private:
    uint8_t  _buf[SRXL2_MAX_FRAME];
    uint8_t  _bufLen       = 0;

    // Written by the task, read by loop() via linked(). One byte on a single
    // core, so a load or store can't tear; volatile keeps loop() re-reading it.
    volatile State _state  = STARTUP;
    uint8_t  _masterId     = 0;      // set by the master's broadcast handshake, kept across resets
    uint32_t _lastRxMs     = 0;      // last valid frame, or state entry
    uint32_t _lastTxMs     = 0;      // last unprompted handshake
    VtxTelemetry _telem;             // guarded by a spinlock in Srxl2.cpp
    RxDetect     _detect;
    SatFramer    _satFramer;
    SatVtxFilter _satVtx;

    static void taskEntry(void* self);
    void run();
    void processByte(uint8_t b);
    void processBuffer();
    void processSatFrame(const uint8_t* frame);
    void sendFrame(const uint8_t* frame, size_t len);
    void sendHandshake(uint8_t destId);
    void sendTelemetry();
};
