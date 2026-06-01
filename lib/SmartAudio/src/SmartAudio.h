#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"

#define SA_CMD_GET_SETTINGS    0x03
#define SA_CMD_SET_POWER       0x05
#define SA_CMD_SET_CHANNEL     0x07
#define SA_CMD_SET_FREQ        0x09
#define SA_RESPONSE_TIMEOUT_MS 50

// Response cmd bytes (Betaflight: SA_CMD_GET_SETTINGS = cmd>>1, V2 adds |0x08)
#define SA_RSP_GET_SETTINGS_V1  0x01
#define SA_RSP_GET_SETTINGS_V2  0x09
#define SA_RSP_GET_SETTINGS_V21 0x11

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
    bool setChannel(uint8_t band, uint8_t channel, VtxStatus& out) override;
    bool setFrequency(uint16_t freqMhz, VtxStatus& out) override;
    bool setPower(uint8_t powerIndex, VtxStatus& out) override;
    bool setPitMode(bool enable, VtxStatus& out) override;

    static uint8_t   crc8dvb(const uint8_t* data, size_t data_len, uint8_t crc_seed = 0);
    static size_t    buildSetFreqFrame(uint8_t* frame, size_t frame_capacity, uint16_t freqMhz);
    static size_t    buildSetPowerFrame(uint8_t* frame, size_t frame_capacity, uint8_t powerIndex);
    static size_t    buildSetChannelFrame(uint8_t* frame, size_t frame_capacity, uint8_t saChannelByte);
    static size_t    buildGetSettingsFrame(uint8_t* frame, size_t frame_capacity);
    static bool      parseSettingsBuffer(const uint8_t* response_buf, size_t response_len, SaSettings& out);
    static VtxStatus toVtxStatus(const SaSettings& sa); // public for unit tests

private:
    uint8_t _lastPowerIndex = 0; // tracks last SA power index; used by setPitMode
    void sendFrame(const uint8_t* frame, size_t len);
    bool parseResponse(SaSettings& out);
};
