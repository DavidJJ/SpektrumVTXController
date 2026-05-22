#include "WiFiMgr.h"
#include <WiFi.h>

bool WiFiMgr::begin(const char* ssid, const char* pass, uint32_t timeoutMs) {
    if (ssid && ssid[0] != '\0') {
        WiFiClass::mode(WIFI_STA);
        // Reduce TX power — required for stable connections on this board
        WiFi.setTxPower(WIFI_POWER_13dBm);
        WiFi.begin(ssid, pass);

        const uint32_t start = millis();
        while (WiFiClass::status() != WL_CONNECTED) {
            if (millis() - start > timeoutMs) break;
            delay(250);
        }
    }

    if (WiFiClass::status() == WL_CONNECTED) {
        mIsStation = true;
        strncpy(mIp,   WiFi.localIP().toString().c_str(), sizeof(mIp)   - 1);
        strncpy(mSsid, ssid,                              sizeof(mSsid) - 1);
        return true;
    }

    // Fallback: AP mode for first-time setup
    WiFiClass::mode(WIFI_AP);
    WiFi.softAP("VTXController-Setup");
    WiFi.setTxPower(WIFI_POWER_13dBm);
    strncpy(mIp,   WiFi.softAPIP().toString().c_str(), sizeof(mIp)   - 1);
    strncpy(mSsid, "VTXController-Setup",              sizeof(mSsid) - 1);
    mIsStation = false;
    return false;
}
