#include "Srxl2.h"
#include <string.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"
// UART0 is free on ESP32-C3: Serial uses the USB CDC peripheral (not UART0)
static HardwareSerial srxlSerial(0);
#endif

uint16_t Srxl2::crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000) crc = (crc << 1) ^ 0x1021;
            else              crc <<= 1;
        }
    }
    return crc;
}

bool Srxl2::findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out) {
    for (size_t i = 0; i + 5 < len; i++) {
        if (payload[i] == TELE_DEVICE_VTX) {
            out->band    = payload[i + 2];
            out->channel = payload[i + 3];
            out->pit     = payload[i + 4];
            out->power   = payload[i + 5];
            return true;
        }
    }
    return false;
}

bool Srxl2::parseFrame(const uint8_t* frame, size_t len, VtxPacket* out) {
    if (len < 5) return false;
    if (len > 255) return false;
    if (frame[0] != SRXL2_SYNC) return false;
    if (frame[2] != len) return false;

    const uint16_t expected = crc16(&frame[1], len - 3);
    const uint16_t actual   = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
    if (expected != actual) return false;

    if (frame[1] == SRXL2_TYPE_CHANNEL) {
        return findVtxInPayload(&frame[3], len - 5, out);
    }
    if (frame[1] == SRXL2_TYPE_CTRL) {
        if (len < 12) return false;
        if (frame[3] != SRXL_CTRL_CMD_VTX) return false;
        out->band    = frame[5];
        out->channel = frame[6];
        out->pit     = frame[7];
        out->power   = frame[8];
        return true;
    }
    return false;
}

uint8_t Srxl2::extractReplyID(const uint8_t* frame, size_t len) {
    if (len < 5) return 0;
    if (frame[0] != SRXL2_SYNC) return 0;
    if (frame[1] != SRXL2_TYPE_CTRL) return 0;
    if (frame[2] != len) return 0;
    const uint16_t expected = crc16(&frame[1], len - 3);
    const uint16_t actual   = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
    if (expected != actual) return 0;
    return frame[4];
}

size_t Srxl2::buildHandshakeFrame(uint8_t* frame, size_t frameSize, uint32_t uid) {
    if (frameSize < 14) return 0;
    frame[0]  = SRXL2_SYNC;
    frame[1]  = SRXL_HANDSHAKE_ID;
    frame[2]  = 14;
    frame[3]  = SRXL_MY_DEVICE_ID;  // srcDevID
    frame[4]  = 0xFF;                // destDevID (broadcast)
    frame[5]  = 10;                  // priority
    frame[6]  = 0;                   // baud rate info
    frame[7]  = 0;                   // info
    frame[8]  = (uid >> 24) & 0xFF;
    frame[9]  = (uid >> 16) & 0xFF;
    frame[10] = (uid >>  8) & 0xFF;
    frame[11] =  uid        & 0xFF;
    const uint16_t crc = crc16(&frame[1], 11);
    frame[12] = crc >> 8;
    frame[13] = crc & 0xFF;
    return 14;
}

size_t Srxl2::buildTelemetryFrame(uint8_t* frame, size_t frameSize,
                                   uint8_t band, uint8_t channel, uint8_t pit,
                                   uint8_t power, uint16_t powerDec) {
    if (frameSize < 22) return 0;
    memset(frame, 0, 22);
    frame[0]  = SRXL2_SYNC;
    frame[1]  = SRXL_TELEM_ID;
    frame[2]  = 22;
    frame[3]  = 0xFF;             // destDevID
    frame[4]  = TELE_DEVICE_VTX; // sensorID = 0x0D
    frame[5]  = 0x00;             // secondaryID
    frame[6]  = band;
    frame[7]  = channel;
    frame[8]  = pit;
    frame[9]  = power;
    frame[10] = powerDec >> 8;
    frame[11] = powerDec & 0xFF;
    frame[12] = 0;                // region
    // frame[13..19] already zeroed
    const uint16_t crc = crc16(&frame[1], 19);
    frame[20] = crc >> 8;
    frame[21] = crc & 0xFF;
    return 22;
}

#ifndef UNIT_TEST
void Srxl2::sendFrame(const uint8_t* frame, size_t len) {
    srxlSerial.write(frame, len);
    srxlSerial.flush();
    // Discard loopback echo — TX and RX share the same pin in half-duplex mode
    const uint32_t deadline = millis() + 10;
    size_t consumed = 0;
    while (consumed < len && millis() < deadline) {
        if (srxlSerial.available()) {
            srxlSerial.read();
            consumed++;
        }
    }
}

void Srxl2::sendHandshake() {
    uint8_t frame[14];
    const uint32_t uid = static_cast<uint32_t>(ESP.getEfuseMac());
    const size_t len = buildHandshakeFrame(frame, sizeof(frame), uid);
    sendFrame(frame, len);
}

void Srxl2::begin() {
    // Same pin for TX and RX: half-duplex single-wire UART
    srxlSerial.begin(115200, SERIAL_8N1, PIN_SRXL2, PIN_SRXL2);
    delay(50);
    sendHandshake();
}

bool Srxl2::poll(VtxPacket* out) {
    while (srxlSerial.available()) {
        const uint8_t b = srxlSerial.read();
        if (_bufLen == 0 && b != SRXL2_SYNC) continue;
        if (_bufLen < SRXL2_MAX_FRAME) {
            _buf[_bufLen++] = b;
        } else {
            _bufLen = 0; // overflow: discard and resync
        }
        if (_bufLen == 3 && _buf[2] < 5) {
            _bufLen = 0; // invalid length: resync
        } else if (_bufLen >= 3 && _bufLen == _buf[2]) {
            const bool ok = processBuffer(out);
            _bufLen = 0;
            if (ok) return true;
        }
    }
    return false;
}

bool Srxl2::processBuffer(VtxPacket* out) {
    if (Srxl2::extractReplyID(_buf, _bufLen) == SRXL_MY_DEVICE_ID)
        _telemPending = true;
    return Srxl2::parseFrame(_buf, _bufLen, out);
}

void Srxl2::sendTelemetry(uint8_t band, uint8_t channel, uint8_t pit,
                           uint8_t power, uint16_t powerDec) {
    uint8_t frame[22];
    const size_t len = buildTelemetryFrame(frame, sizeof(frame),
                                            band, channel, pit, power, powerDec);
    sendFrame(frame, len);
    _telemPending = false;
}
#endif
