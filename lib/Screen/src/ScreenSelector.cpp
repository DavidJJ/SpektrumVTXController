#include "ScreenSelector.h"

// Wrap-safe "now is at or past t"
static bool reached(uint32_t now, uint32_t t) {
    return static_cast<int32_t>(now - t) >= 0;
}

void ScreenSelector::begin(uint32_t now) {
    _screen    = Screen::WIFI;
    _bootEnd   = (now + BOOT_WIFI_MS) | 1;  // 0 means "over"
    _msgEnd    = 0;
    _last      = now;
    _redrawNow = false;
}

void ScreenSelector::switchScreen() {
    _screen    = (_screen == Screen::VTX) ? Screen::WIFI : Screen::VTX;
    _bootEnd   = 0;
    _msgEnd    = 0;
    _redrawNow = true;
}

void ScreenSelector::message(uint32_t now) {
    _msgEnd = (now + MESSAGE_MS) | 1;  // 0 means "no message"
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
    if (!_redrawNow && now - _last <= INTERVAL_MS) return Screen::NONE;
    _last      = now;
    _redrawNow = false;
    return _msgEnd ? Screen::NONE : _screen;
}
