#include "IrcTramp.h"
#include <string.h>

IrcTramp::IrcTramp(const VtxConfig& cfg) : _cfg(cfg) {}

uint8_t IrcTramp::checksum(const uint8_t* frame) {
    uint8_t ck = 0;
    for (int i = 1; i < TRAMP_FRAME_LEN - 2; i++) ck += frame[i];
    return ck;
}

void IrcTramp::buildFrame(uint8_t* frame, uint8_t cmd, uint16_t param) {
    memset(frame, 0, TRAMP_FRAME_LEN);
    frame[0]  = TRAMP_SYNC_START;
    frame[1]  = cmd;
    frame[2]  = param & 0xFF;
    frame[3]  = (param >> 8) & 0xFF;
    frame[14] = checksum(frame);
    frame[15] = TRAMP_SYNC_STOP;
}

bool IrcTramp::parseConfigResponse(const uint8_t* frame, TrampSettings& out) {
    if (frame[0]  != TRAMP_SYNC_START)     return false;
    if (frame[1]  != TRAMP_CMD_GET_CONFIG) return false;
    if (frame[15] != TRAMP_SYNC_STOP)      return false;
    if (frame[14] != checksum(frame))      return false;
    out.freqMhz     = static_cast<uint16_t>(frame[2]) | (static_cast<uint16_t>(frame[3]) << 8);
    out.confPowerMw = static_cast<uint16_t>(frame[4]) | (static_cast<uint16_t>(frame[5]) << 8);
    out.pitMode     = frame[7] != 0;
    return true;
}

VtxStatus IrcTramp::toVtxStatus(const TrampSettings& ts) const {
    VtxStatus v{};
    v.freqMhz         = ts.freqMhz;
    v.pitMode         = ts.pitMode;
    v.powerDbm        = 0;
    v.protocolVersion = 0;
    v.powerIndex      = 0;
    for (uint8_t i = 0; i < VTX_POWER_LEVELS; i++) {
        if (_cfg.vtxPowerMap[i].outputValue == ts.confPowerMw) {
            v.powerIndex = i;
            break;
        }
    }
    return v;
}

#ifdef UNIT_TEST
void IrcTramp::begin() {}
void IrcTramp::sendFrame(const uint8_t* frame) { (void)frame; }
bool IrcTramp::parseResponse(TrampSettings& ts) { (void)ts; return false; }
bool IrcTramp::getSettings(VtxStatus& out)                       { (void)out; return false; }
bool IrcTramp::setFrequency(uint16_t f, VtxStatus& out)          { (void)f; (void)out; return false; }
bool IrcTramp::setPower(uint8_t i, VtxStatus& out)               { (void)i; (void)out; return false; }
bool IrcTramp::setPitMode(bool e, VtxStatus& out)                { (void)e; (void)out; return false; }
bool IrcTramp::setChannel(uint8_t b, uint8_t c, VtxStatus& out) { (void)b; (void)c; (void)out; return false; }
#else
#include <Arduino.h>
#include "pins.h"

static HardwareSerial trampSerial(1);  // UART1, shared with SmartAudio (only one active at a time)

void IrcTramp::begin() {
    trampSerial.begin(9600, SERIAL_8N1, PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX);
}

void IrcTramp::sendFrame(const uint8_t* frame) {
    // Flush stale RX bytes before sending; our TX echoes on RX (single-wire half-duplex).
    while (trampSerial.available()) trampSerial.read();
    trampSerial.write(frame, TRAMP_FRAME_LEN);
    trampSerial.flush();
    log_i("[Tramp] sent cmd=0x%02X", frame[1]);
}

bool IrcTramp::parseResponse(TrampSettings& ts) {
    const uint32_t deadline = millis() + TRAMP_RESPONSE_TIMEOUT_MS;

    // Single-wire half-duplex: our TX echoes on RX before the VTX replies.
    // Read up to two frames; the first is typically the echo of our own command.
    // Set-command echoes fail parseConfigResponse (byte[1] != 'v').
    // Get-config echoes pass structural validation but have freqMhz == 0.
    for (int attempt = 0; attempt < 2; attempt++) {
        uint8_t buf[TRAMP_FRAME_LEN] = {};
        size_t n = 0;
        while (n < TRAMP_FRAME_LEN && millis() < deadline) {
            if (trampSerial.available()) buf[n++] = trampSerial.read();
        }
        if (n < TRAMP_FRAME_LEN) {
            log_i("[Tramp] parseResponse: timeout (attempt %d, %u bytes)", attempt, (unsigned)n);
            return false;
        }
        TrampSettings tmp{};
        if (parseConfigResponse(buf, tmp) && tmp.freqMhz != 0) {
            ts = tmp;
            log_i("[Tramp] parseResponse ok freq=%u pit=%d", ts.freqMhz, ts.pitMode);
            return true;
        }
    }
    log_i("[Tramp] parseResponse: no valid VTX response");
    return false;
}

bool IrcTramp::getSettings(VtxStatus& out) {
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setFrequency(uint16_t freqMhz, VtxStatus& out) {
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_SET_FREQ, freqMhz);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setPower(uint8_t powerIndex, VtxStatus& out) {
    if (powerIndex >= VTX_POWER_LEVELS) return false;
    const uint16_t mw = _cfg.vtxPowerMap[powerIndex].outputValue;
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_SET_POWER, mw);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setPitMode(bool enable, VtxStatus& out) {
    // 'I' command: active=1 means RF on (pit off), active=0 means RF off (pit on)
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_SET_ACTIVE, enable ? 0 : 1);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setChannel(uint8_t band, uint8_t channel, VtxStatus& out) {
    if (band >= VTX_NUM_BANDS || channel >= VTX_NUM_CHANNELS) return false;
    return setFrequency(_cfg.freqTable[band][channel], out);
}
#endif
