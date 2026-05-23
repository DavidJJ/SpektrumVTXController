#include "SmartAudio.h"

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

    const uint8_t expected_crc = crc8dvb(buf, len + 2);
    if (buf[len + 2] != expected_crc) return false;

    out.saVersion  = (len == 6) ? 21 : 2;
    out.channel    = buf[2];
    out.powerIndex = buf[3];
    out.opMode     = buf[4];
    out.freqMhz    = ((uint16_t)buf[5] << 8) | buf[6];
    out.powerDbm   = (len == 6) ? buf[7] : 0;
    return true;
}

VtxStatus SmartAudio::toVtxStatus(const SaSettings& sa) {
    VtxStatus v{};
    v.freqMhz         = sa.freqMhz;
    v.powerIndex      = sa.powerIndex;
    v.powerDbm        = sa.powerDbm;
    v.protocolVersion = sa.saVersion;
    v.pitMode         = (sa.opMode & 0x01) != 0;
    return v;
}

#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"
static HardwareSerial saSerial(1);

void SmartAudio::begin() {
    saSerial.begin(4800, SERIAL_8N1, PIN_SMARTAUDIO, PIN_SMARTAUDIO);
}

void SmartAudio::sendFrame(const uint8_t* frame, size_t len) {
    while (saSerial.available()) saSerial.read();
    saSerial.write(frame, len);
    saSerial.flush();

    uint32_t start = millis();
    size_t discarded = 0;
    while (discarded < len) {
        if (saSerial.available()) {
            saSerial.read();
            discarded++;
        }
        if (millis() - start > 50) break;
    }
}

bool SmartAudio::parseResponse(SaSettings& out) {
    const uint32_t deadline = millis() + SA_RESPONSE_TIMEOUT_MS;

    bool found_aa = false;
    bool preamble_found = false;
    while (millis() < deadline) {
        if (!saSerial.available()) continue;
        const uint8_t b = saSerial.read();
        if (!found_aa) {
            found_aa = (b == 0xAA);
        } else if (b == 0x55) {
            preamble_found = true;
            break;
        } else {
            found_aa = (b == 0xAA);
        }
    }
    if (!preamble_found) return false;

    uint8_t buf[9];
    for (int i = 0; i < 2; i++) {
        while (!saSerial.available()) {
            if (millis() >= deadline) return false;
        }
        buf[i] = saSerial.read();
    }

    const uint8_t payload_len = buf[1];
    if (payload_len != 5 && payload_len != 6) return false;

    const uint8_t total = payload_len + 3;
    for (uint8_t i = 2; i < total; i++) {
        while (!saSerial.available()) {
            if (millis() >= deadline) return false;
        }
        buf[i] = saSerial.read();
    }

    return SmartAudio::parseSettingsBuffer(buf, total, out);
}

bool SmartAudio::getSettings(VtxStatus& out) {
    uint8_t frame[8];
    const size_t len = buildGetSettingsFrame(frame, sizeof(frame));
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setFrequency(uint16_t freqMhz, VtxStatus& out) {
    uint8_t frame[8];
    const size_t len = buildSetFreqFrame(frame, sizeof(frame), freqMhz);
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setPower(uint8_t powerIndex, VtxStatus& out) {
    uint8_t frame[8];
    const size_t len = buildSetPowerFrame(frame, sizeof(frame), powerIndex);
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    _lastPowerIndex = powerIndex;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setPitMode(bool enable, VtxStatus& out) {
    // Enter pit mode by sending power=0; exit by restoring last power index
    const uint8_t powerToSend = enable ? 0 : _lastPowerIndex;
    uint8_t frame[8];
    const size_t len = buildSetPowerFrame(frame, sizeof(frame), powerToSend);
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}
#endif
