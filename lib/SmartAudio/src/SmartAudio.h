#pragma once
#include <stdint.h>
#include <stddef.h>

#define SA_CMD_GET_SETTINGS 0x01
#define SA_CMD_SET_POWER    0x05
#define SA_CMD_SET_FREQ     0x09
#define SA_RESPONSE_TIMEOUT_MS 100

struct SaSettings {
    uint8_t  saVersion;   // 2 or 21
    uint8_t  channel;     // SA channel byte (0–7)
    uint8_t  powerIndex;  // SA power level index
    uint8_t  opMode;      // operating mode flags (bit 0 = pit mode)
    uint16_t freqMhz;     // VTX-confirmed frequency in MHz
    uint8_t  powerDbm;    // V2.1: actual dBm; 0 for V2
};

class SmartAudio {
public:
    void begin();
    bool getSettings(SaSettings& out);
    bool setFrequency(uint16_t freqMhz, SaSettings& out);
    bool setPower(uint8_t powerIndex, SaSettings& out);

    static uint8_t crc8dvb(const uint8_t* data, size_t len);
    static size_t  buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz);
    static size_t  buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex);
    static size_t  buildGetSettingsFrame(uint8_t* frame, size_t frameSize);
    static bool    parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out);

private:
    void sendFrame(const uint8_t* frame, size_t len);
    bool parseResponse(SaSettings& out);
};
