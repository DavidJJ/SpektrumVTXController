#include "RxDetect.h"

void RxDetect::begin(RxMode mode, uint32_t now) {
    _mode      = mode;
    _startMs   = now;
    _satStreak = 0;
    _satSeen   = false;
    _type      = mode == RxMode::SRXL2     ? RxType::SRXL2
               : mode == RxMode::SATELLITE ? RxType::SATELLITE
                                           : RxType::UNKNOWN;
}

void RxDetect::onSrxl2Frame() {
    // Only a real receiver sends CRC-valid SRXL2 frames, so this settles it
    if (_type == RxType::UNKNOWN) _type = RxType::SRXL2;
}

void RxDetect::onSatFrame(uint32_t now) {
    if (_type == RxType::SRXL2) return;
    if (_type == RxType::UNKNOWN) {
        const bool inRow = _satSeen && now - _lastSatMs <= SAT_MAX_GAP_MS;
        _satStreak = inRow ? _satStreak + 1 : 1;
        if (_satStreak >= SAT_LOCK_FRAMES) _type = RxType::SATELLITE;
    }
    _satSeen   = true;
    _lastSatMs = now;
}

bool RxDetect::mayTransmit(uint32_t now) const {
    switch (_type) {
    case RxType::SRXL2:     return true;
    case RxType::SATELLITE: return false;
    default:                return now - _startMs >= LISTEN_MS;
    }
}

bool RxDetect::satLinked(uint32_t now) const {
    return _type == RxType::SATELLITE && _satSeen && now - _lastSatMs < SAT_LINK_TIMEOUT_MS;
}
