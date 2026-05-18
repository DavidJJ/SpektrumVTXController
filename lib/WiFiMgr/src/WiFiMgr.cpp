#include "WiFiMgr.h"
#include <WiFi.h>

static bool _isStation = false;
static char _ip[20] = "0.0.0.0";

bool WiFiMgr::begin(const char* ssid, const char* pass, uint32_t timeoutMs) {
    if (ssid && ssid[0] != '\0') {
        WiFi.mode(WIFI_STA);
        WiFi.begin(ssid, pass);
        // Reduce TX power — required for stable connections on this board
        WiFi.setTxPower(WIFI_POWER_13dBm);

        uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED) {
            if (millis() - start > timeoutMs) break;
            delay(250);
        }
    }

    if (WiFi.status() == WL_CONNECTED) {
        _isStation = true;
        strncpy(_ip, WiFi.localIP().toString().c_str(), sizeof(_ip) - 1);
        return true;
    }

    // Fallback: AP mode for first-time setup
    WiFi.mode(WIFI_AP);
    WiFi.softAP("VTXController-Setup");
    WiFi.setTxPower(WIFI_POWER_13dBm);
    strncpy(_ip, WiFi.softAPIP().toString().c_str(), sizeof(_ip) - 1);
    _isStation = false;
    return false;
}

bool WiFiMgr::isStation() const { return _isStation; }
const char* WiFiMgr::localIp() const { return _ip; }
