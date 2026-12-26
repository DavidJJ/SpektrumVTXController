#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxPacket.h"

// SRXL2 frames as bytes: CRC, parsing and building. Pure functions, no
// state, no I/O; Srxl2 (the receiver task and link state machine) uses them.
//
// Frame layout: sync 0xA6, packet type, length (whole frame), payload,
// CRC-16/XMODEM big-endian over everything before it.

#define SRXL2_SYNC          0xA6
#define SRXL2_TYPE_CHANNEL  0xE0
#define SRXL2_TYPE_CTRL     0xCD
#define SRXL_HANDSHAKE_ID   0x21
#define SRXL_TELEM_ID       0x80
// VTX device type (0x8_), unit 0. In Spektrum's reference library only a
// device whose low nibble is 0 announces itself; 0x81 (the default VTX ID)
// waits to be asked, and so does the receiver (0x21), so neither would speak.
#define SRXL_MY_DEVICE_ID   0x80
#define SRXL_UNPROMPTED_DEST 0x00 // handshake dest when no master is known yet
#define SRXL_BROADCAST_ID   0xFF
#define SRXL_CTRL_CMD_CHANNEL 0x00
#define SRXL_CTRL_CMD_VTX   0x02
#define TELE_DEVICE_VTX     0x0D
#define SRXL2_MAX_FRAME     80

namespace Srxl2Frame {

// CRC-16/XMODEM (poly 0x1021, seed 0), as in Spektrum's reference srxlCrc16()
uint16_t crc16(const uint8_t* data, size_t len);
// The CRC a frame should carry: over the whole frame up to the CRC itself
uint16_t frameCrc(const uint8_t* frame, size_t len);
// Length byte matches len and the CRC is right
bool     crcValid(const uint8_t* frame, size_t len);

// VTX command in a channel-data payload (searched for device 0x0D)
bool     findVtxInPayload(const uint8_t* payload, size_t len, VtxPacket* out);
// Sync, CRC and VTX command in one go
bool     parseFrame(const uint8_t* frame, size_t len, VtxPacket* out);
// parseVtx() and replyIdOf() take frames whose length and CRC are already checked
bool     parseVtx(const uint8_t* frame, size_t len, VtxPacket* out);
uint8_t  replyIdOf(const uint8_t* frame, size_t len); // 0 if not a control frame

// Builders return the frame length, or 0 if frameSize is too small
size_t   buildHandshakeFrame(uint8_t* frame, size_t frameSize, uint32_t uid, uint8_t destId);
size_t   buildTelemetryFrame(uint8_t* frame, size_t frameSize, uint8_t destId,
                             uint8_t band, uint8_t channel, uint8_t pit,
                             uint8_t power, uint16_t powerDec);
// Telemetry to the master, or to 0xFF (which asks for a new handshake) if none is known
size_t   buildTelemetryReply(uint8_t* frame, size_t frameSize, uint8_t masterId,
                             const VtxTelemetry& t);

}  // namespace Srxl2Frame
