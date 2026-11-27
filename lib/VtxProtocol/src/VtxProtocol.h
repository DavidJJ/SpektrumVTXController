#pragma once
#include <stdint.h>

#define VTX_NO_CHANNEL 0xFF   // band/channel unknown or not applicable

struct VtxStatus {
    uint16_t freqMhz;
    uint16_t powerValue;       // raw protocol value, same units setPower() takes
                               // (SA V1/V2: power byte, SA V2.1: dBm, Tramp: mW)
    uint8_t  powerDbm;         // 0 if protocol does not report dBm
    uint8_t  protocolVersion;  // e.g. 2 or 21 for SmartAudio; 0 for others
    bool     pitMode;
    uint8_t  band;             // Spektrum band/channel the VTX reports itself on,
    uint8_t  channel;          // or VTX_NO_CHANNEL (frequency mode, or protocol has no channels)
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
    // band/channel say which Spektrum channel the frequency was picked as
    // (VTX_NO_CHANNEL if none), so channel-based protocols can pick the exact
    // channel when two share a frequency (F8 and R7 are both 5880 MHz).
    virtual bool setFrequency(uint16_t freqMhz, uint8_t band, uint8_t channel) = 0;
    virtual bool setPower(uint16_t powerValue) = 0;
    virtual bool setPitMode(bool enable) = 0;
    // True if the VTX's own channel table has (band, channel) at freqMhz, i.e.
    // the reported band/channel can be expected to match a request for it.
    virtual bool isNativeChannel(uint8_t band, uint8_t channel, uint16_t freqMhz) const {
        (void)band; (void)channel; (void)freqMhz;
        return false;
    }
};
