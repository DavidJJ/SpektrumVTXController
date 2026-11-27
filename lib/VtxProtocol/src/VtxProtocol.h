#pragma once
#include <stdint.h>

struct VtxStatus {
    uint16_t freqMhz;
    uint16_t powerValue;       // raw protocol value, same units setPower() takes
                               // (SA V1/V2: power byte, SA V2.1: dBm, Tramp: mW)
    uint8_t  powerDbm;         // 0 if protocol does not report dBm
    uint8_t  protocolVersion;  // e.g. 2 or 21 for SmartAudio; 0 for others
    bool     pitMode;
};

// Set commands only report whether the VTX accepted the command (or, for
// protocols without set acks, whether it was sent). Callers re-read the real
// VTX state with getSettings() afterwards.
class VtxProtocol {
public:
    virtual ~VtxProtocol() = default;
    virtual void begin() = 0;
    virtual bool getSettings(VtxStatus& out) = 0;
    virtual bool setChannel(uint8_t band, uint8_t channel) = 0;
    virtual bool setFrequency(uint16_t freqMhz) = 0;
    virtual bool setPower(uint16_t powerValue) = 0;
    virtual bool setPitMode(bool enable) = 0;
};
