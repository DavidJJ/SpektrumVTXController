#include "SmartAudio.h"

#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"
static HardwareSerial saSerial(1);
#endif

uint8_t SmartAudio::crc8dvb(const uint8_t* data, size_t len) {
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0xD5;
            else            crc <<= 1;
        }
    }
    return crc;
}

size_t SmartAudio::buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz) {
    if (frameSize < 7) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_FREQ;
    frame[3] = 0x02;
    frame[4] = freqMhz >> 8;
    frame[5] = freqMhz & 0xFF;
    frame[6] = crc8dvb(&frame[2], 4);
    return 7;
}

size_t SmartAudio::buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex) {
    if (frameSize < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_POWER;
    frame[3] = 0x01;
    frame[4] = powerIndex;
    frame[5] = crc8dvb(&frame[2], 3);
    return 6;
}

size_t SmartAudio::buildGetSettingsFrame(uint8_t* frame, size_t frameSize) {
    if (frameSize < 5) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_GET_SETTINGS;
    frame[3] = 0x00;
    frame[4] = crc8dvb(&frame[2], 2);
    return 5;
}

bool SmartAudio::parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out) {
    if (bufLen < 8) return false;
    const uint8_t len = buf[1];
    if (len != 5 && len != 6) return false;
    if (bufLen != (size_t)(len + 3)) return false;

    const uint8_t expected_crc = crc8dvb(buf, len + 2);  // over RESP_CMD + LEN + payload
    if (buf[len + 2] != expected_crc) return false;

    out.saVersion  = (len == 6) ? 21 : 2;
    out.channel    = buf[2];
    out.powerIndex = buf[3];
    out.opMode     = buf[4];
    out.freqMhz    = ((uint16_t)buf[5] << 8) | buf[6];
    out.powerDbm   = (len == 6) ? buf[7] : 0;
    return true;
}

#ifndef UNIT_TEST
void SmartAudio::begin() {
    saSerial.begin(4800, SERIAL_8N1, PIN_SMARTAUDIO, PIN_SMARTAUDIO);
}

bool SmartAudio::sendAndWaitResponse(const uint8_t* frame, size_t len) {
    while (saSerial.available()) saSerial.read();

    saSerial.write(frame, len);
    saSerial.flush();

    uint32_t start = millis();
    size_t   discarded = 0;
    while (discarded < len) {
        if (saSerial.available()) {
            saSerial.read();
            discarded++;
        }
        // At 4800 baud a 7-byte frame takes ~15ms; 50ms is a generous safety
        // budget for the loopback echo to arrive after flush().
        if (millis() - start > 50) break;
    }

    start = millis();
    while (!saSerial.available()) {
        if (millis() - start > SA_RESPONSE_TIMEOUT_MS) return false;
    }
    // VTX response bytes remain in FIFO; pre-flush at next call start handles them
    return true;
}

bool SmartAudio::setFrequency(uint16_t freqMhz) {
    uint8_t frame[8];
    const size_t len = SmartAudio::buildSetFreqFrame(frame, sizeof(frame), freqMhz);
    if (len == 0) return false;
    return sendAndWaitResponse(frame, len);
}

bool SmartAudio::setPower(uint8_t powerIndex) {
    uint8_t frame[8];
    const size_t len = SmartAudio::buildSetPowerFrame(frame, sizeof(frame), powerIndex);
    if (len == 0) return false;
    return sendAndWaitResponse(frame, len);
}
#endif
