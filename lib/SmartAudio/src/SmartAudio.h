#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"

#define SA_CMD_GET_SETTINGS    0x01
#define SA_CMD_SET_POWER       0x05
#define SA_CMD_SET_FREQ        0x09
#define SA_RESPONSE_TIMEOUT_MS 100

// Internal SA response struct — not part of the public protocol interface
struct SaSettings {
    uint8_t  saVersion;
    uint8_t  channel;
    uint8_t  powerIndex;
    uint8_t  opMode;
    uint16_t freqMhz;
    uint8_t  powerDbm;
};

class SmartAudio : public VtxProtocol {
public:
    void begin() override;
    bool getSettings(VtxStatus& out) override;
    bool setFrequency(uint16_t freqMhz, VtxStatus& out) override;
    bool setPower(uint8_t powerIndex, VtxStatus& out) override;
    bool setPitMode(bool enable, VtxStatus& out) override;

    // Public static methods — unchanged signatures, still exercised by unit tests
    static uint8_t   crc8dvb(const uint8_t* data, size_t len);
    static size_t    buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz);
    static size_t    buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex);
    static size_t    buildGetSettingsFrame(uint8_t* frame, size_t frameSize);
    static bool      parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out);
    static VtxStatus toVtxStatus(const SaSettings& sa); // public for unit tests

private:
    uint8_t _lastPowerIndex = 0; // tracks last SA power index; used by setPitMode
    void sendFrame(const uint8_t* frame, size_t len);
    bool parseResponse(SaSettings& out);
};
