#include "SmartAudio.h"

uint8_t SmartAudio::crc8dvb(const uint8_t* data, size_t data_len, uint8_t crc_seed) {
    uint8_t crc = crc_seed;
    for (size_t byte_idx = 0; byte_idx < data_len; byte_idx++) {
        crc ^= data[byte_idx];
        for (int bit_num = 0; bit_num < 8; bit_num++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0xD5;
            else            crc <<= 1;
        }
    }
    return crc;
}

size_t SmartAudio::buildSetFreqFrame(uint8_t* frame, size_t frame_capacity, uint16_t freqMhz) {
    if (frame_capacity < 7) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_FREQ;
    frame[3] = 0x02;
    frame[4] = freqMhz >> 8;
    frame[5] = freqMhz & 0xFF;
    frame[6] = crc8dvb(&frame[0], 6);  // CRC over full frame per Betaflight spec
    return 7;
}

size_t SmartAudio::buildSetPowerFrame(uint8_t* frame, size_t frame_capacity, uint8_t powerIndex) {
    if (frame_capacity < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_POWER;
    frame[3] = 0x01;
    frame[4] = powerIndex;
    frame[5] = crc8dvb(&frame[0], 5);  // CRC over full frame per Betaflight spec
    return 6;
}

size_t SmartAudio::buildSetChannelFrame(uint8_t* frame, size_t frame_capacity, uint8_t saChannelByte) {
    if (frame_capacity < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_CHANNEL;
    frame[3] = 0x01;
    frame[4] = saChannelByte;
    frame[5] = crc8dvb(&frame[0], 5);  // CRC over full frame per Betaflight spec
    return 6;
}

size_t SmartAudio::buildGetSettingsFrame(uint8_t* frame, size_t frame_capacity) {
    if (frame_capacity < 5) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_GET_SETTINGS;
    frame[3] = 0x00;
    frame[4] = crc8dvb(&frame[0], 4);  // CRC over full frame per Betaflight spec
    return 5;
}

bool SmartAudio::parseSettingsBuffer(const uint8_t* response_buf, size_t response_len, SaSettings& out) {
    // Buffer layout (Betaflight sa_rbuf): [cmd][len][channel][power][opMode][freq_hi][freq_lo][crc]
    if (response_len < 8) return false;

    const uint8_t cmd         = response_buf[0];
    const uint8_t payload_len = response_buf[1];

    if (cmd != SA_RSP_GET_SETTINGS_V1 &&
        cmd != SA_RSP_GET_SETTINGS_V2 &&
        cmd != SA_RSP_GET_SETTINGS_V21) return false;

    // V1/V2 have exactly 5 payload bytes.
    // V2.1 has 6 base bytes plus an optional power-level array, so payload_len >= 6.
    if (cmd == SA_RSP_GET_SETTINGS_V21) {
        if (payload_len < 6) return false;
    } else {
        if (payload_len != 5) return false;
    }
    if (response_len < static_cast<size_t>(payload_len + 3)) return false;

    // CRC covers [cmd][len][payload] only — preamble not included (matches Betaflight CRC8 check)
    const uint8_t expected_crc = crc8dvb(response_buf, payload_len + 2);
    if (response_buf[payload_len + 2] != expected_crc) return false;

    out.saVersion  = (cmd == SA_RSP_GET_SETTINGS_V21) ? 21 :
                     (cmd == SA_RSP_GET_SETTINGS_V2)  ?  2 : 1;
    out.channel    = response_buf[2];
    out.powerIndex = response_buf[3];
    out.opMode     = response_buf[4];
    out.freqMhz    = (static_cast<uint16_t>(response_buf[5]) << 8) | response_buf[6];
    // powerDbm lives at byte 7 for V2.1; extra power-level bytes beyond that are ignored
    out.powerDbm   = (payload_len >= 6) ? response_buf[7] : 0;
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

// SA is a single-wire half-duplex bus. TX and RX share GPIO3 via the GPIO matrix.
static HardwareSerial saSerial(1);  // UART1

static void logHexPacket(const char* label, const uint8_t* buf, size_t len) {
    char hex_str[64] = {};
    for (size_t i = 0; i < len && i * 3 + 3 <= sizeof(hex_str); i++)
        snprintf(hex_str + i * 3, sizeof(hex_str) - i * 3, "%02X ", buf[i]);
    log_i("%s (%u bytes): %s", label, static_cast<unsigned>(len), hex_str);
}

void SmartAudio::begin() {
    saSerial.begin(4800, SERIAL_8N2, PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX);
}

void SmartAudio::sendFrame(const uint8_t* frame, size_t frame_len) {
    // SmartAudio spec requires a 0x00 lead-in byte before every command frame.
    saSerial.write(static_cast<uint8_t>(0x00));
    saSerial.write(frame, frame_len);
    saSerial.flush();
    // Discard the loopback echo: TX wire is physically tied to RX wire, so our own bytes appear on RX.
    const size_t   total_sent    = 1 + frame_len;
    const uint32_t echo_deadline = millis() + 10;
    uint8_t echo_buf[17]         = {};
    size_t  echo_bytes_discarded = 0;
    while (echo_bytes_discarded < total_sent && millis() < echo_deadline) {
        if (saSerial.available()) echo_buf[echo_bytes_discarded++] = saSerial.read();
    }
    log_i("[SA] sent %u bytes (incl 0x00 lead-in), echo-discarded %u/%u",
          static_cast<unsigned>(total_sent), echo_bytes_discarded, static_cast<unsigned>(total_sent));
    logHexPacket("[SA] echo", echo_buf, echo_bytes_discarded);
}

bool SmartAudio::parseResponse(SaSettings& out) {
    // V2.1 extended responses (with power-level array) can reach ~24 bytes on the wire.
    constexpr size_t buffer_size = 32;
    uint8_t  rx_buf[buffer_size] = {};
    size_t   bytes_received      = 0;
    const uint32_t read_deadline = millis() + SA_RESPONSE_TIMEOUT_MS;
    while (bytes_received < sizeof(rx_buf) && millis() < read_deadline) {
        if (saSerial.available()) rx_buf[bytes_received++] = saSerial.read();
    }
    logHexPacket("[SA] parseResponse: read", rx_buf, bytes_received);

    // Scan for 0xAA 0x55 preamble; Betaflight's saReceiveFrame does the same.
    for (int scan_pos = 0; scan_pos + 1 < static_cast<int>(bytes_received); scan_pos++) {
        if (rx_buf[scan_pos] != 0xAA || rx_buf[scan_pos + 1] != 0x55) continue;

        const uint8_t* frame_start          = &rx_buf[scan_pos + 2];
        const int      bytes_after_preamble = static_cast<int>(bytes_received) - scan_pos - 2;
        if (bytes_after_preamble < 3) break;

        // Try Get Settings response (V1/V2/V2.1) — needs at least 8 bytes post-preamble.
        if (bytes_after_preamble >= 8) {
            SaSettings candidate{};
            if (SmartAudio::parseSettingsBuffer(frame_start, bytes_after_preamble, candidate)) {
                out = candidate;
                _saVersion = out.saVersion;
                log_i("[SA] parseResponse: v%u freq=%u powerIdx=%u",
                      out.saVersion, out.freqMhz, out.powerIndex);
                return true;
            }
        }

        // Try set-command ack — V2+ VTXes echo back (request_cmd >> 1) after every Set command.
        // Betaflight vtx_smartaudio.c saProcessResponse() accepts these same codes.
        if (bytes_after_preamble >= 5) {
            const uint8_t resp_cmd = frame_start[0];
            const uint8_t resp_len = frame_start[1];  // payload_len byte from VTX
            const bool    is_set_ack = (resp_cmd == SA_RSP_SET_POWER  ||
                                        resp_cmd == SA_RSP_SET_CHANNEL ||
                                        resp_cmd == SA_RSP_SET_FREQ    ||
                                        resp_cmd == SA_RSP_SET_MODE);
            if (is_set_ack && bytes_after_preamble >= static_cast<int>(resp_len + 3)) {
                const uint8_t expected_crc = SmartAudio::crc8dvb(frame_start, resp_len + 2);
                if (frame_start[resp_len + 2] == expected_crc) {
                    // Extract the one field each ack carries.
                    if (resp_cmd == SA_RSP_SET_FREQ && resp_len >= 3) {
                        out.freqMhz = (static_cast<uint16_t>(frame_start[2]) << 8) | frame_start[3];
                    }
                    out.saVersion = _saVersion;
                    log_i("[SA] parseResponse: set-cmd ack 0x%02X", resp_cmd);
                    return true;
                }
            }
        }

        log_i("[SA] parseResponse: bad frame after preamble");
        break;
    }
    log_i("[SA] parseResponse: no valid frame in %d bytes", bytes_received);
    return false;
}

bool SmartAudio::getSettings(VtxStatus& out) {
    uint8_t frame[8];
    const size_t frame_len = buildGetSettingsFrame(frame, sizeof(frame));
    sendFrame(frame, frame_len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setFrequency(uint16_t freqMhz, VtxStatus& out) {
    uint8_t frame[8];
    const size_t frame_len = buildSetFreqFrame(frame, sizeof(frame), freqMhz);
    sendFrame(frame, frame_len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setPower(uint8_t powerIndex, VtxStatus& out) {
    uint8_t frame[8];
    const size_t frame_len = buildSetPowerFrame(frame, sizeof(frame), powerIndex);
    sendFrame(frame, frame_len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    _lastPowerIndex = powerIndex;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setPitMode(bool enable, VtxStatus& out) {
    const uint8_t power_to_send = enable ? 0 : _lastPowerIndex;
    uint8_t frame[8];
    const size_t frame_len = buildSetPowerFrame(frame, sizeof(frame), power_to_send);
    sendFrame(frame, frame_len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setChannel(uint8_t band, uint8_t channel, VtxStatus& out) {
    if (band >= 5) return false;
    static const uint8_t SA_BAND[5] = {3, 4, 2, 1, 0};
    const uint8_t sa_ch = SA_BAND[band] * 8 + channel;
    uint8_t frame[8];
    const size_t frame_len = buildSetChannelFrame(frame, sizeof(frame), sa_ch);
    sendFrame(frame, frame_len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}
#endif