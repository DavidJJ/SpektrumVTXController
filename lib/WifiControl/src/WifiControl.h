#pragma once
#include <stdint.h>
#include "WifiPolicy.h"

// What WifiControl needs from the radio. WiFiMgr is the ESP32 adapter; the
// native tests use a fake.
class WifiRadio {
public:
    virtual ~WifiRadio() = default;
    virtual void startStation() = 0;      // begin joining the configured network
    virtual bool stationConnected() = 0;  // polled while joining
    virtual void stationReady() = 0;      // joined: record the address, announce over mDNS
    virtual void startHotspot() = 0;      // run the access point (and mDNS)
    virtual void stop() = 0;              // radio fully off (WIFI_OFF)
};

// Owns the Wi-Fi radio: when it is on (WifiPolicy), and how it comes on.
//
// - Turning on joins the configured network if there is one and client mode
//   is chosen, otherwise runs the hotspot. A join that hasn't finished after
//   joinTimeoutMs falls back to the hotspot, so the controller stays reachable.
// - Turning off calls beforeOff() first (the web UI closes its event streams
//   so browsers don't hang on a dead socket), then stops the radio.
// - Nothing blocks: a join carries on in tick(), so VTX control keeps running.
class WifiControl {
public:
    enum class State : uint8_t { OFF, CONNECTING, STATION, AP };

    struct Settings {
        bool     clientMode     = false;  // VtxConfig::wifiMode == "client"
        bool     haveNetwork    = false;  // a client SSID is set
        uint32_t joinTimeoutMs  = 15000;
    };

    explicit WifiControl(WifiRadio& radio, void (*beforeOff)() = nullptr)
        : _radio(radio), _beforeOff(beforeOff) {}

    // Boot: turn the radio on (Wi-Fi always starts on). The settings are kept
    // for later re-enables.
    void begin(const Settings& settings, uint32_t now);

    // Every loop. linked: receiver link up; autoOff: the user's setting, read
    // live. Returns TURN_OFF when auto-off switched the radio off.
    WifiPolicy::Action tick(uint32_t now, bool linked, bool autoOff);

    // Long press: off if on, on if off. Returns what it did.
    WifiPolicy::Action toggle(uint32_t now);

    State state() const { return _state; }
    bool  isOn() const  { return _state != State::OFF; }

private:
    WifiRadio&  _radio;
    Settings    _settings;
    void      (*_beforeOff)();
    WifiPolicy  _policy;
    State       _state = State::OFF;
    uint32_t    _joinStart = 0;

    void turnOn(uint32_t now);
    void turnOff();
};
