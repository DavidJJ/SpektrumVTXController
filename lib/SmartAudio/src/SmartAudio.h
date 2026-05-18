#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define SA_CMD_SET_POWER 0x05
#define SA_CMD_SET_FREQ  0x09
#define SA_RESPONSE_TIMEOUT_MS 100

class SmartAudio {
public:
    void begin();
    bool setFrequency(uint16_t freqMhz);
    bool setPower(uint8_t powerIndex);

    static uint8_t crc8dvb(const uint8_t* data, size_t len);
    static size_t  buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz);
    static size_t  buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex);

private:
    bool sendAndWaitResponse(const uint8_t* frame, size_t len);
};
