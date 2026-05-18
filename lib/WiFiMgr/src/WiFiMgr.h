#pragma once
#include <stdint.h>
#include <stdbool.h>

class WiFiMgr {
public:
    // Connect to stored credentials; falls back to AP mode if connection fails.
    // AP SSID: "VTXController-Setup", no password.
    // Returns true if connected as station, false if running as AP.
    bool begin(const char* ssid, const char* pass, uint32_t timeoutMs = 15000);
    bool isStation() const;
    const char* localIp() const;
};
