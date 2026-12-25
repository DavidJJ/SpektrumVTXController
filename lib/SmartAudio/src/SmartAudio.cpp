#include "SmartAudio.h"

// Unify Pro channel table (TBS spec "Set Channel"): A1..A8, B, E, F, R8 = entry 39.
// In channel mode the Get Settings frequency field is stale, so the real
// frequency comes from here (same as Betaflight vtxSAGetFreq).
static const uint16_t SA_CHANNEL_FREQ[SA_NUM_CHANNELS] = {
    5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725, // A
    5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866, // B
    5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945, // E
    5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880, // F
    5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917, // R
};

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

size_t SmartAudio::buildSetPowerFrame(uint8_t* frame, size_t frame_capacity, uint8_t powerByte) {
    if (frame_capacity < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_POWER;
    frame[3] = 0x01;
    frame[4] = powerByte;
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

size_t SmartAudio::buildSetModeFrame(uint8_t* frame, size_t frame_capacity, uint8_t mode) {
    if (frame_capacity < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_MODE;
    frame[3] = 0x01;
    frame[4] = mode;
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

// VTX replies use [cmd][len][data...][crc]; the CRC covers [cmd][len][data]
// (no preamble). Per the TBS spec len counts the data bytes plus the CRC (V2
// Get Settings is "0x09 0x06" with 5 data bytes), but VTXs don't agree: the
// Emax answers Set Channel that way and Set Power with len = data bytes only
// ("02 03 27 0E 01 D0"). Betaflight always reads len as data-only, which also
// accepts spec frames because they end in a 0x00 and CRC8(msg || crc) == 0.
// Accept both. Returns the number of data bytes, or -1 if incomplete or bad.
static int replyDataLen(const uint8_t* buf, size_t buf_len) {
    if (buf_len < 2) return -1;
    const uint8_t len = buf[1];
    if (len >= 1 && buf_len >= static_cast<size_t>(len) + 2 &&
        SmartAudio::crc8dvb(buf, len + 1) == buf[len + 1]) {
        return len - 1;  // spec: len includes the CRC
    }
    if (buf_len >= static_cast<size_t>(len) + 3 &&
        SmartAudio::crc8dvb(buf, len + 2) == buf[len + 2]) {
        return len;      // len excludes the CRC
    }
    return -1;
}

bool SmartAudio::parseSettingsBuffer(const uint8_t* response_buf, size_t response_len, SaSettings& out) {
    // Buffer layout: [cmd][len][channel][power][opMode][freq_hi][freq_lo]([dBm][count][levels...])[crc]
    if (response_len < 2) return false;
    const uint8_t cmd = response_buf[0];
    if (cmd != SA_RSP_GET_SETTINGS_V1 &&
        cmd != SA_RSP_GET_SETTINGS_V2 &&
        cmd != SA_RSP_GET_SETTINGS_V21) return false;

    const int data_len = replyDataLen(response_buf, response_len);
    // V1/V2 carry exactly 5 data bytes; V2.1 adds dBm plus an optional power-level list
    if (data_len < 5) return false;
    if (cmd == SA_RSP_GET_SETTINGS_V21 && data_len < 6) return false;

    out.saVersion  = (cmd == SA_RSP_GET_SETTINGS_V21) ? 21 :
                     (cmd == SA_RSP_GET_SETTINGS_V2)  ?  2 : 1;
    out.channel    = response_buf[2];
    out.powerIndex = response_buf[3];
    out.opMode     = response_buf[4];
    out.freqMhz    = (static_cast<uint16_t>(response_buf[5]) << 8) | response_buf[6];
    out.powerDbm   = (cmd == SA_RSP_GET_SETTINGS_V21) ? response_buf[7] : 0;
    return true;
}

bool SmartAudio::findReply(const uint8_t* rx, size_t rx_len, uint8_t requestCmd, SaSettings& out) {
    // Responses carry the request command shifted right by one (0x05 -> 0x02)
    const uint8_t expected_rsp = requestCmd >> 1;
    for (size_t pos = 0; pos + 1 < rx_len; pos++) {
        if (rx[pos] != 0xAA || rx[pos + 1] != 0x55) continue;
        const uint8_t* frame     = &rx[pos + 2];
        const size_t   frame_len = rx_len - pos - 2;

        // Our own echoed command also starts with AA 55; it fails these checks
        // (odd command byte, CRC in host format), so keep scanning past it.
        if (requestCmd == SA_CMD_GET_SETTINGS) {
            if (parseSettingsBuffer(frame, frame_len, out)) return true;
        } else if (frame_len >= 1 && frame[0] == expected_rsp &&
                   replyDataLen(frame, frame_len) >= 1) {
            return true;
        }
    }
    return false;
}

// Spektrum band order F, R, E, B, A <-> SA table order A=0, B, E, F, R=4
static const uint8_t SPEKTRUM_TO_SA_BAND[5] = {3, 4, 2, 1, 0};
static const uint8_t SA_TO_SPEKTRUM_BAND[5] = {4, 3, 2, 0, 1};

int SmartAudio::saChannelIndex(uint8_t band, uint8_t channel) {
    if (band >= 5 || channel >= 8) return -1;
    return SPEKTRUM_TO_SA_BAND[band] * 8 + channel;
}

int SmartAudio::channelForFreq(uint16_t freqMhz, uint8_t band, uint8_t channel) {
    const int preferred = saChannelIndex(band, channel);
    if (preferred >= 0 && SA_CHANNEL_FREQ[preferred] == freqMhz) return preferred;
    for (int i = 0; i < SA_NUM_CHANNELS; i++) {
        if (SA_CHANNEL_FREQ[i] == freqMhz) return i;
    }
    return -1;
}

VtxStatus SmartAudio::toVtxStatus(const SaSettings& sa) {
    VtxStatus v{};
    const bool by_freq = (sa.opMode & SA_MODE_GET_FREQ_BY_FREQ) != 0;
    v.freqMhz         = (!by_freq && sa.channel < SA_NUM_CHANNELS) ? SA_CHANNEL_FREQ[sa.channel]
                                                                   : sa.freqMhz;
    // V2.1 power is set in dBm, so report dBm as the comparable power value
    v.powerValue      = (sa.saVersion == 21) ? sa.powerDbm : sa.powerIndex;
    v.powerDbm        = sa.powerDbm;
    v.protocolVersion = sa.saVersion;
    v.pitMode         = (sa.opMode & SA_MODE_GET_PITMODE) != 0;
    if (!by_freq && sa.channel < SA_NUM_CHANNELS) {
        v.band    = SA_TO_SPEKTRUM_BAND[sa.channel / 8];
        v.channel = sa.channel % 8;
    } else {
        v.band    = VTX_NO_CHANNEL;
        v.channel = VTX_NO_CHANNEL;
    }
    return v;
}

bool SmartAudio::isNativeChannel(uint8_t band, uint8_t channel, uint16_t freqMhz) const {
    const int idx = saChannelIndex(band, channel);
    return idx >= 0 && SA_CHANNEL_FREQ[idx] == freqMhz;
}

#ifndef UNIT_TEST
#include <Arduino.h>
#include <driver/uart.h>
#include <driver/gpio.h>
#include "hal/gpio_ll.h"
#include "pins.h"

// SA is a single-wire half-duplex bus; TX and RX pins are both tied to the VTX wire.
static HardwareSerial saSerial(1);  // UART1
static constexpr uart_port_t SA_UART = UART_NUM_1;

static void logHexPacket(const char* label, const uint8_t* buf, size_t len) {
    char hex_str[97] = {};
    for (size_t i = 0; i < len && i * 3 + 3 < sizeof(hex_str); i++)
        snprintf(hex_str + i * 3, sizeof(hex_str) - i * 3, "%02X ", buf[i]);
    log_i("%s (%u bytes): %s", label, static_cast<unsigned>(len), hex_str);
}

void SmartAudio::begin() {
    saSerial.begin(4800, SERIAL_8N2, PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX);
    // TX is bridged to RX and the VTX wire. A push-pull TX idling high holds
    // the wire at 3.3 V and an AKK Race Ranger can't reply over it at all, so
    // TX is open-drain (released) except while we transmit; see transact().
    gpio_ll_od_enable(&GPIO, PIN_VTXOUTPUT_TX);
    // No pull resistors on the wire. Measured on the AKK: with no pull 5/5
    // replies decoded, with the internal pull-up or pull-down 0/6 each (the
    // same bytes corrupted every time). uart_set_pin() enables the RX pull-up
    // by default, so clear it explicitly.
    for (int pin : {PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX}) {
        gpio_pullup_dis(static_cast<gpio_num_t>(pin));
        gpio_pulldown_dis(static_cast<gpio_num_t>(pin));
    }
}

bool SmartAudio::transact(const uint8_t* frame, size_t frame_len, SaSettings& out) {
    while (saSerial.available()) saSerial.read();  // drop stale bytes

    // The spec asks for 2 stop bits on the way out, but VTXs reply with 1 and
    // send bytes back-to-back. The ESP32 receiver enforces the configured stop
    // bit count, so receiving at 8N2 desyncs after the first two bytes: an Emax
    // reply of "AA 55 09 06 27 01 08 17 1D .." arrived as "AA 55 C8 27 40 E8 D4 F9".
    // STM32 (Betaflight) only checks the first stop bit, which is why it works there.
    uart_set_stop_bits(SA_UART, UART_STOP_BITS_2);
    gpio_ll_od_disable(&GPIO, PIN_VTXOUTPUT_TX);  // drive the wire while sending
    // The line must be low before a frame; a 0x00 lead-in byte does that (TBS spec).
    saSerial.write(static_cast<uint8_t>(0x00));
    saSerial.write(frame, frame_len);
    saSerial.flush();
    gpio_ll_od_enable(&GPIO, PIN_VTXOUTPUT_TX);   // release it for the reply
    uart_set_stop_bits(SA_UART, UART_STOP_BITS_1);

    // Our TX bytes echo back on RX ahead of the reply; findReply skips them.
    uint8_t  rx_buf[48]     = {};
    size_t   bytes_received = 0;
    const uint32_t deadline = millis() + SA_RESPONSE_TIMEOUT_MS;
    while (bytes_received < sizeof(rx_buf) && millis() < deadline) {
        // Yield rather than spin: at 4800 baud a byte takes ~2 ms, and the UART
        // driver buffers anything that arrives during the 1 ms sleep
        if (!saSerial.available()) { delay(1); continue; }
        rx_buf[bytes_received++] = saSerial.read();
        if (findReply(rx_buf, bytes_received, frame[2], out)) {
            logHexPacket("[SA] reply", rx_buf, bytes_received);
            return true;
        }
    }
    logHexPacket("[SA] no valid reply, read", rx_buf, bytes_received);
    return false;
}

bool SmartAudio::getSettings(VtxStatus& out) {
    uint8_t frame[8];
    const size_t frame_len = buildGetSettingsFrame(frame, sizeof(frame));
    SaSettings sa{};
    if (!transact(frame, frame_len, sa)) return false;
    _saVersion = sa.saVersion;
    out = toVtxStatus(sa);
    log_i("[SA] v%u freq=%u power=%u mode=0x%02X", sa.saVersion, out.freqMhz, out.powerValue, sa.opMode);
    return true;
}

bool SmartAudio::setFrequency(uint16_t freqMhz, uint8_t band, uint8_t channel) {
    // Betaflight drives SmartAudio with Set Channel for every band/channel
    // pick (vtxSASetBandAndChannel) and only uses Set Frequency when the user
    // enters a frequency directly. Set Channel is the path SA VTXs are known
    // to honour, so use it whenever the frequency is a standard channel.
    uint8_t frame[8];
    size_t  frame_len;
    const int sa_ch = channelForFreq(freqMhz, band, channel);
    if (sa_ch >= 0) {
        frame_len = buildSetChannelFrame(frame, sizeof(frame), static_cast<uint8_t>(sa_ch));
        log_i("[SA] set %u MHz via Set Channel %d", freqMhz, sa_ch);
    } else {
        frame_len = buildSetFreqFrame(frame, sizeof(frame), freqMhz);
        log_i("[SA] set %u MHz via Set Frequency", freqMhz);
    }
    SaSettings ack{};
    return transact(frame, frame_len, ack);
}

bool SmartAudio::setPower(uint16_t powerValue) {
    // V2.1 takes dBm with the MSB set; older versions take the power byte as-is
    // (Betaflight vtxSASetPowerByIndex).
    const bool by_dbm = (_saVersion == 21);
    if (powerValue > (by_dbm ? 0x7F : 0xFF)) return false;
    const uint8_t power_byte = by_dbm ? (SA_POWER_DBM_FLAG | powerValue) : powerValue;
    uint8_t frame[8];
    const size_t frame_len = buildSetPowerFrame(frame, sizeof(frame), power_byte);
    log_i("[SA] set power byte 0x%02X", power_byte);
    SaSettings ack{};
    return transact(frame, frame_len, ack);
}

bool SmartAudio::setPitMode(bool enable) {
    // Mirrors Betaflight vtxSASetPitMode:
    //  - V1 has no pit mode.
    //  - V2.0 cannot enter pit mode from software, only leave it.
    //  - V2.1 enters pit mode with "set power 0 dBm", which (unlike Set Mode)
    //    does not make the VTX boot into pit mode next time.
    // Every Set Mode carries the unlock bit; without it the VTX locks itself.
    uint8_t frame[8];
    size_t  frame_len;
    if (_saVersion < 2) return false;
    if (enable) {
        if (_saVersion != 21) return false;
        frame_len = buildSetPowerFrame(frame, sizeof(frame), SA_POWER_DBM_FLAG | 0);
    } else {
        frame_len = buildSetModeFrame(frame, sizeof(frame), SA_MODE_CLR_PITMODE | SA_MODE_SET_UNLOCK);
    }
    SaSettings ack{};
    return transact(frame, frame_len, ack);
}

bool SmartAudio::setChannel(uint8_t band, uint8_t channel) {
    const int sa_ch = saChannelIndex(band, channel);
    if (sa_ch < 0) return false;
    uint8_t frame[8];
    const size_t frame_len = buildSetChannelFrame(frame, sizeof(frame), static_cast<uint8_t>(sa_ch));
    SaSettings ack{};
    return transact(frame, frame_len, ack);
}
#endif
