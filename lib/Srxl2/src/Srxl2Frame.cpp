#include "Srxl2Frame.h"
#include <string.h>

namespace Srxl2Frame {

// CRC-16/XMODEM (poly 0x1021, seed 0), as in Spektrum's reference srxlCrc16()
uint16_t crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000) crc = (crc << 1) ^ 0x1021;
            else              crc <<= 1;
        }
    }
    return crc;
}

// The CRC covers the whole frame, sync byte included, up to the CRC itself
uint16_t frameCrc(const uint8_t* frame, size_t len) {
    return crc16(frame, len - 2);
}

bool crcValid(const uint8_t* frame, size_t len) {
    if (len < 5 || frame[2] != len) return false;
    const uint16_t actual = (static_cast<uint16_t>(frame[len - 2]) << 8) | frame[len - 1];
    return frameCrc(frame, len) == actual;
}

bool findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out) {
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

bool parseFrame(const uint8_t* frame, size_t len, VtxPacket* out) {
    if (frame[0] != SRXL2_SYNC || !crcValid(frame, len)) return false;
    return parseVtx(frame, len, out);
}

bool parseVtx(const uint8_t* frame, size_t len, VtxPacket* out) {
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

uint8_t replyIdOf(const uint8_t* frame, size_t len) {
    if (len < 5 || frame[1] != SRXL2_TYPE_CTRL) return 0;
    return frame[4];
}

size_t buildHandshakeFrame(uint8_t* frame, size_t frameSize, uint32_t uid,
                           uint8_t destId) {
    if (frameSize < 14) return 0;
    frame[0]  = SRXL2_SYNC;
    frame[1]  = SRXL_HANDSHAKE_ID;
    frame[2]  = 14;
    frame[3]  = SRXL_MY_DEVICE_ID;  // srcDevID
    frame[4]  = destId;              // master's ID, or 0x00 when unprompted
    frame[5]  = 10;                  // priority
    frame[6]  = 0;                   // baudSupported: 115200 only
    frame[7]  = 0;                   // info: SRXL_DEVINFO_NO_RF
    // uid is little-endian, as the reference library's packed struct puts it
    frame[8]  =  uid        & 0xFF;
    frame[9]  = (uid >>  8) & 0xFF;
    frame[10] = (uid >> 16) & 0xFF;
    frame[11] = (uid >> 24) & 0xFF;
    const uint16_t crc = frameCrc(frame, 14);
    frame[12] = crc >> 8;
    frame[13] = crc & 0xFF;
    return 14;
}

size_t buildTelemetryFrame(uint8_t* frame, size_t frameSize, uint8_t destId,
                           uint8_t band, uint8_t channel, uint8_t pit,
                           uint8_t power, uint16_t powerDec) {
    if (frameSize < 22) return 0;
    memset(frame, 0, 22);
    frame[0]  = SRXL2_SYNC;
    frame[1]  = SRXL_TELEM_ID;
    frame[2]  = 22;
    frame[3]  = destId;
    frame[4]  = TELE_DEVICE_VTX; // sensorID = 0x0D
    frame[5]  = 0x00;             // secondaryID
    frame[6]  = band;
    frame[7]  = channel;
    frame[8]  = pit;
    frame[9]  = power;
    // powerDec is little-endian, as Betaflight's srxlFrameVTX() writes it;
    // big-endian 25 mW reads back as 6400 and the transmitter shows "---"
    frame[10] = powerDec & 0xFF;
    frame[11] = powerDec >> 8;
    frame[12] = 0;                // region: USA
    memset(&frame[13], 0xFF, 7);  // unused, filled like Betaflight
    const uint16_t crc = frameCrc(frame, 22);
    frame[20] = crc >> 8;
    frame[21] = crc & 0xFF;
    return 22;
}

size_t buildTelemetryReply(uint8_t* frame, size_t frameSize, uint8_t masterId,
                           const VtxTelemetry& t) {
    const uint8_t dest = masterId ? masterId : SRXL_BROADCAST_ID;
    return buildTelemetryFrame(frame, frameSize, dest, t.band, t.channel, t.pit, t.power, t.powerMw);
}

}  // namespace Srxl2Frame
