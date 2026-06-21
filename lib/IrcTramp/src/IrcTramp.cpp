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

void IrcTramp::begin() {}
void IrcTramp::sendFrame(const uint8_t* frame) { (void)frame; }
bool IrcTramp::parseResponse(TrampSettings& ts) { (void)ts; return false; }
bool IrcTramp::getSettings(VtxStatus& out)                          { (void)out; return false; }
bool IrcTramp::setFrequency(uint16_t f, VtxStatus& out)             { (void)f; (void)out; return false; }
bool IrcTramp::setPower(uint8_t i, VtxStatus& out)                  { (void)i; (void)out; return false; }
bool IrcTramp::setPitMode(bool e, VtxStatus& out)                   { (void)e; (void)out; return false; }
bool IrcTramp::setChannel(uint8_t b, uint8_t c, VtxStatus& out)    { (void)b; (void)c; (void)out; return false; }

#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"

static HardwareSerial trampSerial(1);

// Non-test implementations could be added here if needed
#endif
