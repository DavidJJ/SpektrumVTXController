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

VtxStatus IrcTramp::toVtxStatus(const TrampSettings& ts) {
    VtxStatus v{};
    v.freqMhz         = ts.freqMhz;
    v.powerValue      = ts.confPowerMw;  // same units setPower() takes
    v.pitMode         = ts.pitMode;
    v.powerDbm        = 0;
    v.protocolVersion = 0;
    v.band            = VTX_NO_CHANNEL;  // Tramp only knows MHz
    v.channel         = VTX_NO_CHANNEL;
    return v;
}

#ifdef UNIT_TEST
void IrcTramp::begin() {}
void IrcTramp::sendFrame(const uint8_t* frame) { (void)frame; }
bool IrcTramp::sendCommand(uint8_t c, uint16_t p) { (void)c; (void)p; return false; }
bool IrcTramp::parseResponse(TrampSettings& ts) { (void)ts; return false; }
bool IrcTramp::getSettings(VtxStatus& out)         { (void)out; return false; }
bool IrcTramp::setFrequency(uint16_t f, uint8_t b, uint8_t c) { (void)f; (void)b; (void)c; return false; }
bool IrcTramp::setPower(uint16_t mw)               { (void)mw; return false; }
bool IrcTramp::setPitMode(bool e)                  { (void)e; return false; }
bool IrcTramp::setChannel(uint8_t b, uint8_t c)    { (void)b; (void)c; return false; }
#else
#include <Arduino.h>
#include <driver/gpio.h>
#include <hal/gpio_ll.h>
#include <soc/gpio_struct.h>
#include "pins.h"

static HardwareSerial trampSerial(1);  // UART1, shared with SmartAudio (only one active at a time)

void IrcTramp::begin() {
    trampSerial.begin(9600, SERIAL_8N1, PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX);
    // TX and RX share one wire with the VTX. Push-pull TX holds the wire high
    // while idle, so the VTX has to fight our output driver to reply. Make TX
    // open-drain with a pull-up (what Betaflight's SERIAL_BIDIR does) so the
    // VTX can pull the line low. gpio_set_direction() would also reroute the
    // pad from UART TX to plain GPIO, so set the OD bit through the HAL instead.
    gpio_ll_od_enable(&GPIO, PIN_VTXOUTPUT_TX);
    gpio_pullup_en(static_cast<gpio_num_t>(PIN_VTXOUTPUT_TX));
}

static void hexString(char* out, size_t outLen, const uint8_t* buf, size_t len) {
    out[0] = '\0';
    for (size_t i = 0; i < len && i * 3 + 3 < outLen; i++)
        snprintf(out + i * 3, outLen - i * 3, "%02X ", buf[i]);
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
    // Read up to two frames; the first is the echo of our own 'v' query, which
    // passes structural validation but has freqMhz == 0.
    for (int attempt = 0; attempt < 2; attempt++) {
        uint8_t buf[TRAMP_FRAME_LEN] = {};
        size_t n = 0;
        while (n < TRAMP_FRAME_LEN && millis() < deadline) {
            if (trampSerial.available()) buf[n++] = trampSerial.read();
            else delay(1); // yield; the UART driver buffers bytes meanwhile
        }
        if (n < TRAMP_FRAME_LEN) {
            char hex[TRAMP_FRAME_LEN * 3 + 1];
            hexString(hex, sizeof(hex), buf, n);
            log_i("[Tramp] parseResponse: timeout (attempt %d, %u bytes): %s", attempt, (unsigned)n, hex);
            return false;
        }
        char hex[TRAMP_FRAME_LEN * 3 + 1];
        hexString(hex, sizeof(hex), buf, n);
        log_d("[Tramp] read (attempt %d): %s", attempt, hex);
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

// Tramp VTXs do not answer 'F', 'P' or 'I'. Betaflight (vtx_tramp.c) sends the
// set command, waits TRAMP_MIN_REQUEST_PERIOD_US, then queries 'v' to see
// whether it took. VtxController does the same: it re-reads settings on its
// next tick, so a set command here is fire-and-forget.
bool IrcTramp::sendCommand(uint8_t cmd, uint16_t param) {
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, cmd, param);
    sendFrame(frame);
    return true;
}

bool IrcTramp::setFrequency(uint16_t freqMhz, uint8_t, uint8_t) {
    return sendCommand(TRAMP_CMD_SET_FREQ, freqMhz);
}

bool IrcTramp::setPower(uint16_t powerMw) {
    return sendCommand(TRAMP_CMD_SET_POWER, powerMw);
}

bool IrcTramp::setPitMode(bool enable) {
    // 'I' command: active=1 means RF on (pit off), active=0 means RF off (pit on)
    return sendCommand(TRAMP_CMD_SET_ACTIVE, enable ? 0 : 1);
}

bool IrcTramp::setChannel(uint8_t band, uint8_t channel) {
    if (band >= VTX_NUM_BANDS || channel >= VTX_NUM_CHANNELS) return false;
    return setFrequency(_cfg.freqTable[band][channel], band, channel);
}
#endif
