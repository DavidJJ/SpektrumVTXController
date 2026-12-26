#pragma once
#include <stdint.h>
#include "Hostname.h"
#include "WifiControl.h"

// The ESP32 radio behind WifiControl: station, hotspot, mDNS. Decisions about
// when and which (and the station timeout) are WifiControl's.
class WiFiMgr : public WifiRadio {
public:
    // Copies the settings, so a restart-pending change saved from the web UI
    // doesn't alter what a manual re-enable brings back
    void configure(const char* staSsid, const char* staPass,
                   const char* apSsid,  const char* apPass, uint8_t apChannel);

    void startStation() override;
    bool stationConnected() override;
    void stationReady() override;
    void startHotspot() override;
    void stop() override;

    const char* localIp() const { return mIp; }
    const char* ssid() const { return mSsid; }
    // Bonjour/DHCP name, from the hotspot name (see hostnameFromSsid)
    const char* hostname() const { return mHostname; }

private:
    char     mStaSsid[64]  = "";
    char     mStaPass[64]  = "";
    char     mApSsid[64]   = "";
    char     mApPass[64]   = "";
    uint8_t  mApChannel    = 9;
    char     mIp[20]       = "0.0.0.0";
    char     mSsid[33]     = "";
    char     mHostname[HOSTNAME_MAX_LEN + 1] = "";
};
