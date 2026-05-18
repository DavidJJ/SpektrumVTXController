#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

struct VtxPacket {
    uint8_t band;      // Spektrum band index (0-4)
    uint8_t channel;   // Channel index (0-7)
    uint8_t pit;       // Pit mode flag (0=race, 1=pit)
    uint8_t power;     // Power level index (0-6)
};

#define SRXL2_SYNC          0xA6
#define SRXL2_TYPE_CHANNEL  0xE0
#define TELE_DEVICE_VTX     0x0D
#define SRXL2_MAX_FRAME     80

class Srxl2 {
public:
    void begin();
    bool poll(VtxPacket* out);

    static uint16_t crc16(const uint8_t* data, size_t len);
    static bool findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out);
    static bool parseFrame(const uint8_t* frame, size_t len, VtxPacket* out);

private:
    uint8_t  _buf[SRXL2_MAX_FRAME];
    uint8_t  _bufLen = 0;
    bool     processBuffer(VtxPacket* out);
};
