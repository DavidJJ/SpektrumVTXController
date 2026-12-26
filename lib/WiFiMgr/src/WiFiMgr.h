#pragma once
#include <stdint.h>
#include "Hostname.h"

class WiFiMgr {
public:
    enum class State : uint8_t { OFF, CONNECTING, STATION, AP };

    // Boot: attempt STA connection (skipped when forceAp=true or staSsid is
    // empty), falling back to AP mode using apSsid/apPass/apChannel. Blocks
    // until connected or timeoutMs. Remembers the settings for start().
    // Returns true if connected as station, false if running as AP.
    bool begin(const char* staSsid, const char* staPass,
               const char* apSsid,  const char* apPass, uint8_t apChannel,
               bool forceAp = false, uint32_t timeoutMs = 15000);

    // Turns Wi-Fi back on with the settings begin() used, without blocking:
    // a STA connect continues in tick(), which falls back to AP on timeout.
    void start();
    // Call every loop iteration while Wi-Fi may be connecting
    void tick(uint32_t now);
    // Radio fully off (WIFI_OFF), not just idle
    void stop();

    State state() const { return mState; }
    bool isOn() const { return mState != State::OFF; }
    bool isStation() const { return mState == State::STATION; }
    const char* localIp() const { return mIp; }
    const char* ssid() const { return mSsid; }
    // Bonjour/DHCP name, from the hotspot name (see hostnameFromSsid)
    const char* hostname() const { return mHostname; }

private:
    void startAp();
    void finishSta();

    State    mState        = State::OFF;
    uint32_t mConnectStart = 0;
    uint32_t mTimeoutMs    = 15000;
    bool     mForceAp      = false;
    char     mStaSsid[64]  = "";
    char     mStaPass[64]  = "";
    char     mApSsid[64]   = "";
    char     mApPass[64]   = "";
    uint8_t  mApChannel    = 9;
    char     mIp[20]       = "0.0.0.0";
    char     mSsid[33]     = "";
    char     mHostname[HOSTNAME_MAX_LEN + 1] = "";
};
