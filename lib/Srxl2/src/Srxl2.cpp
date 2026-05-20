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
    if (frame[0] != SRXL2_SYNC)         return false;
    if (frame[1] != SRXL2_TYPE_CHANNEL) return false;
    if (frame[2] != len)                 return false;

    const uint16_t expected = crc16(&frame[1], len - 3);
    const uint16_t actual   = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
    if (expected != actual) return false;

    const uint8_t* payload = &frame[3];
    const size_t         payloadLen = len - 5;
    return findVtxInPayload(payload, payloadLen, out);
}

#ifndef UNIT_TEST
void Srxl2::begin() {
    srxlSerial.begin(115200, SERIAL_8N1, PIN_SRXL2, -1);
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
    return Srxl2::parseFrame(_buf, _bufLen, out);
}
#endif
