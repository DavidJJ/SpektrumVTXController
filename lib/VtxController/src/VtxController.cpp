#include "VtxController.h"

void VtxController::begin(VtxProtocol* vtx) {
    _vtx = vtx;
    if (_vtx) _vtx->begin();
}

bool VtxController::requestChannel(uint8_t band, uint8_t channel) {
    if (band >= VTX_NUM_BANDS || channel >= VTX_NUM_CHANNELS) return false;
    const uint16_t freq = _cfg.freqTable[band][channel];
    if (!_want.hasFreq || _want.freqMhz != freq) _retriesLeft = MAX_RETRIES;
    _want.hasFreq = true;
    _want.freqMhz = freq;
    return true;
}

bool VtxController::requestPowerLevel(uint8_t level) {
    if (level >= VTX_POWER_LEVELS) return false;
    const uint16_t value = _cfg.vtxPowerMap[level].outputValue;
    if (!_want.hasPower || _want.powerValue != value) _retriesLeft = MAX_RETRIES;
    _want.hasPower   = true;
    _want.powerValue = value;
    return true;
}

void VtxController::requestPitMode(bool enable) {
    if (!_want.hasPit || _want.pitMode != enable) _retriesLeft = MAX_RETRIES;
    _want.hasPit  = true;
    _want.pitMode = enable;
}

void VtxController::tick(uint32_t nowMs) {
    if (!_vtx) return;
    if (_busUsed && nowMs - _lastBusMs < _waitMs) return;

    if (!_fresh) {
        readSettings(nowMs);
        return;
    }
    if (sendNextChange(nowMs)) return;
    if (nowMs - _lastRxMs >= HEARTBEAT_MS) _fresh = false;  // read on a later tick
}

void VtxController::readSettings(uint32_t nowMs) {
    VtxStatus s{};
    if (_vtx->getSettings(s)) {
        _status    = s;
        _hasStatus = true;
        _fresh     = true;
        _lastRxMs  = nowMs;
        markBus(nowMs, CMD_GAP_MS);
    } else {
        markBus(nowMs, OFFLINE_RETRY_MS);
    }
}

bool VtxController::sendNextChange(uint32_t nowMs) {
    if (_retriesLeft == 0) return false;

    // Pit mode can lower power (SmartAudio 2.1 enters pit with "0 dBm"), so
    // don't fight it over power while pit mode is wanted.
    const bool wantPit = _want.hasPit && _want.pitMode;
    if (_want.hasFreq && _want.freqMhz != _status.freqMhz) {
        _vtx->setFrequency(_want.freqMhz);
    } else if (_want.hasPower && !wantPit && _want.powerValue != _status.powerValue) {
        _vtx->setPower(_want.powerValue);
    } else if (_want.hasPit && _want.pitMode != _status.pitMode) {
        _vtx->setPitMode(_want.pitMode);
    } else {
        return false;
    }
    // Whether or not the VTX acked, re-read before deciding anything else.
    _retriesLeft--;
    _fresh = false;
    markBus(nowMs, CMD_GAP_MS);
    return true;
}

void VtxController::markBus(uint32_t nowMs, uint32_t waitMs) {
    _busUsed   = true;
    _lastBusMs = nowMs;
    _waitMs    = waitMs;
}

bool VtxController::linked(uint32_t nowMs) const {
    return _hasStatus && (nowMs - _lastRxMs <= LINK_TIMEOUT_MS);
}

uint8_t VtxController::powerLevelFor(uint16_t powerValue) const {
    for (uint8_t i = 0; i < VTX_POWER_LEVELS; i++) {
        if (_cfg.vtxPowerMap[i].outputValue == powerValue) return i;
    }
    return NO_POWER_LEVEL;
}
