#include "VtxController.h"

void VtxController::begin(VtxProtocol* vtx) {
    _vtx = vtx;
    if (_vtx) _vtx->begin();
}

bool VtxController::requestChannel(uint8_t band, uint8_t channel) {
    if (band >= VTX_NUM_BANDS || channel >= VTX_NUM_CHANNELS) return false;
    const uint16_t freq = _cfg.freqTable[band][channel];
    if (freq == 0) return false;  // slot deleted in the frequency table
    if (!_want.hasFreq || _want.freqMhz != freq ||
        _want.band != band || _want.channel != channel) {
        _retriesLeft = MAX_RETRIES;
    }
    _want.hasFreq = true;
    _want.freqMhz = freq;
    _want.band    = band;
    _want.channel = channel;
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
        _readBack  = true;
        _lastRxMs  = nowMs;
        markBus(nowMs, CMD_GAP_MS);
    } else {
        markBus(nowMs, OFFLINE_RETRY_MS);
    }
}

// First requested field the VTX doesn't report back, in the order they are sent.
VtxController::Field VtxController::mismatch() const {
    // Pit mode can lower power (SmartAudio 2.1 enters pit with "0 dBm"), so
    // power is not compared while pit mode is wanted.
    const bool wantPit = _want.hasPit && _want.pitMode;
    if (_want.hasFreq && _want.freqMhz != _status.freqMhz)                     return Field::Freq;
    // Same frequency on a different channel (VTX on F8, R7 wanted; both 5880).
    // Only when the VTX's own table has the wanted channel at this frequency,
    // otherwise a custom frequency table could never be matched.
    if (_want.hasFreq && _status.band != VTX_NO_CHANNEL &&
        (_status.band != _want.band || _status.channel != _want.channel) &&
        _vtx->isNativeChannel(_want.band, _want.channel, _want.freqMhz))       return Field::Freq;
    if (_want.hasPower && !wantPit && _want.powerValue != _status.powerValue)  return Field::Power;
    if (_want.hasPit && _want.pitMode != _status.pitMode)                      return Field::Pit;
    return Field::None;
}

VtxController::Sync VtxController::sync() const {
    if (!_want.hasFreq && !_want.hasPower && !_want.hasPit) return Sync::NoRequest;
    // Until the VTX has been read back after the last command, nothing is confirmed
    if (!_hasStatus || !_readBack) return Sync::Pending;
    if (mismatch() == Field::None) return Sync::Confirmed;
    return _retriesLeft > 0 ? Sync::Pending : Sync::Failed;
}

bool VtxController::sendNextChange(uint32_t nowMs) {
    if (_retriesLeft == 0) return false;

    switch (mismatch()) {
        case Field::Freq:  _vtx->setFrequency(_want.freqMhz, _want.band, _want.channel); break;
        case Field::Power: _vtx->setPower(_want.powerValue);   break;
        case Field::Pit:   _vtx->setPitMode(_want.pitMode);    break;
        case Field::None:  return false;
    }
    // Whether or not the VTX acked, re-read before deciding anything else.
    _retriesLeft--;
    _fresh    = false;
    _readBack = false;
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
