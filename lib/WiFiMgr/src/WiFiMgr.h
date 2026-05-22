#pragma once
#include <stdint.h>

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

private:
    bool mIsStation  = false;
    char mIp[20]     = "0.0.0.0";
    char mSsid[33]   = "";
};
