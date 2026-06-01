#pragma once
#include <stdint.h>

struct VtxStatus {
    uint16_t freqMhz;
    uint8_t  powerIndex;
    uint8_t  powerDbm;         // 0 if protocol does not report dBm
    uint8_t  protocolVersion;  // e.g. 2 or 21 for SmartAudio; 0 for others
    bool     pitMode;
};

class VtxProtocol {
public:
    virtual ~VtxProtocol() = default;
    virtual void begin() = 0;
    virtual bool getSettings(VtxStatus& out) = 0;
    virtual bool setChannel(uint8_t band, uint8_t channel, VtxStatus& out) = 0;
    virtual bool setFrequency(uint16_t freqMhz, VtxStatus& out) = 0;
    virtual bool setPower(uint8_t powerIndex, VtxStatus& out) = 0;
    virtual bool setPitMode(bool enable, VtxStatus& out) = 0;
};
