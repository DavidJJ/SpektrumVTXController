#pragma once
#include <stdint.h>
#include "Hostname.h"

class WiFiMgr {
public:
    // Attempt STA connection (skipped when forceAp=true or staSsid is empty).
    // Falls back to AP mode using the supplied apSsid/apPass/apChannel.
    // Returns true if connected as station, false if running as AP.
    bool begin(const char* staSsid, const char* staPass,
               const char* apSsid,  const char* apPass, uint8_t apChannel,
               bool forceAp = false, uint32_t timeoutMs = 15000);
    bool isStation() const { return mIsStation; }
    const char* localIp() const { return mIp; }
    const char* ssid() const { return mSsid; }
    // Bonjour/DHCP name, from the hotspot name (see hostnameFromSsid)
    const char* hostname() const { return mHostname; }

private:
    bool mIsStation  = false;
    char mIp[20]     = "0.0.0.0";
    char mSsid[33]   = "";
    char mHostname[HOSTNAME_MAX_LEN + 1] = "";
};
