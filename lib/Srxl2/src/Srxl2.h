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
#define SRXL_MY_DEVICE_ID   0x81
#define SRXL_CTRL_CMD_VTX   0x02
#define TELE_DEVICE_VTX     0x0D
#define SRXL2_MAX_FRAME     80

class Srxl2 {
public:
    void begin();
    bool poll(VtxPacket* out);
    bool telemPending() const { return _telemPending; }
    void sendTelemetry(uint8_t band, uint8_t channel, uint8_t pit,
                       uint8_t power, uint16_t powerDec);

    static uint16_t crc16(const uint8_t* data, size_t len);
    static bool     findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out);
    static bool     parseFrame(const uint8_t* frame, size_t len, VtxPacket* out);
    static uint8_t  extractReplyID(const uint8_t* frame, size_t len);
    static size_t   buildHandshakeFrame(uint8_t* frame, size_t frameSize, uint32_t uid);
    static size_t   buildTelemetryFrame(uint8_t* frame, size_t frameSize,
                                        uint8_t band, uint8_t channel, uint8_t pit,
                                        uint8_t power, uint16_t powerDec);

private:
    uint8_t  _buf[SRXL2_MAX_FRAME];
    uint8_t  _bufLen       = 0;
    bool     _telemPending = false;

    bool processBuffer(VtxPacket* out);
    void sendFrame(const uint8_t* frame, size_t len);
    void sendHandshake();
};
