#include "WifiControl.h"

void WifiControl::begin(const Settings& settings, uint32_t now) {
    _settings = settings;
    turnOn(now);
}

WifiPolicy::Action WifiControl::tick(uint32_t now, bool linked, bool autoOff) {
    if (_state == State::CONNECTING) {
        if (_radio.stationConnected()) {
            _radio.stationReady();
            _state = State::STATION;
        } else if (now - _joinStart > _settings.joinTimeoutMs) {
            _radio.startHotspot();
            _state = State::AP;
        }
    }
    const WifiPolicy::Action a = _policy.tick(now, linked, autoOff);
    if (a == WifiPolicy::Action::TURN_OFF) turnOff();
    return a;
}

WifiPolicy::Action WifiControl::toggle(uint32_t now) {
    const WifiPolicy::Action a = _policy.toggle();
    if (a == WifiPolicy::Action::TURN_OFF) turnOff();
    else if (a == WifiPolicy::Action::TURN_ON) turnOn(now);
    return a;
}

void WifiControl::turnOn(uint32_t now) {
    if (_state != State::OFF) return;
    if (_settings.clientMode && _settings.haveNetwork) {
        _radio.startStation();
        _joinStart = now;
        _state     = State::CONNECTING;
    } else {
        _radio.startHotspot();
        _state = State::AP;
    }
}

void WifiControl::turnOff() {
    if (_state == State::OFF) return;
    if (_beforeOff) _beforeOff();
    _radio.stop();
    _state = State::OFF;
}
