#include "ScreenSelector.h"

// Wrap-safe "now is at or past t"
static bool reached(uint32_t now, uint32_t t) {
    return static_cast<int32_t>(now - t) >= 0;
}

void ScreenSelector::begin(uint32_t now) {
    _screen    = Screen::WIFI;
    _bootEnd   = (now + BOOT_WIFI_MS) | 1;  // 0 means "over"
    _autoOff   = (now + AUTO_OFF_MS) | 1;   // 0 means "none pending"
    _msgEnd    = 0;
    _last      = now;
    _redrawNow = false;
}

void ScreenSelector::switchScreen() {
    switch (_screen) {
    case Screen::VTX:  _screen = Screen::WIFI; break;
    case Screen::WIFI: _screen = Screen::OFF;  break;
    default:           _screen = Screen::VTX;  break;
    }
    _bootEnd   = 0;
    _autoOff   = 0;  // the user has taken over: no auto-off until a VTX change wakes it
    _msgEnd    = 0;
    _redrawNow = true;
}

void ScreenSelector::wake(uint32_t now) {
    if (_screen == Screen::OFF) {
        _screen    = Screen::VTX;
        _redrawNow = true;
    } else if (!_autoOff) {
        return;  // the user turned it on: leave it on
    }
    _autoOff = (now + AUTO_OFF_MS) | 1;
}

bool ScreenSelector::message(uint32_t now, bool fromButton) {
    if (_screen == Screen::OFF && !fromButton) return false;
    _msgEnd = (now + MESSAGE_MS) | 1;  // 0 means "no message"
    return true;
}

Screen ScreenSelector::tick(uint32_t now) {
    if (_msgEnd && reached(now, _msgEnd)) {
        _msgEnd    = 0;
        _redrawNow = true;
    }
    if (_bootEnd && reached(now, _bootEnd)) {
        _screen  = Screen::VTX;
        _bootEnd = 0;
    }
    if (_autoOff && reached(now, _autoOff)) {
        _screen    = Screen::OFF;
        _autoOff   = 0;
        _redrawNow = true;
    }
    // Off: power down once, then leave the panel alone
    const bool due = _redrawNow || (_screen != Screen::OFF && now - _last > INTERVAL_MS);
    if (!due) return Screen::NONE;
    _last      = now;
    _redrawNow = false;
    return _msgEnd ? Screen::NONE : _screen;
}
