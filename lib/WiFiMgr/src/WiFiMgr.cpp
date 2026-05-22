#include "WiFiMgr.h"
#include <WiFi.h>

bool WiFiMgr::begin(const char* staSsid, const char* staPass,
                    const char* apSsid,  const char* apPass, uint8_t apChannel,
                    bool forceAp, uint32_t timeoutMs) {
    if (!forceAp && staSsid && staSsid[0] != '\0') {
        WiFiClass::mode(WIFI_STA);
        // Reduce TX power — required for stable connections on this board
        WiFi.setTxPower(WIFI_POWER_13dBm);
        WiFi.begin(staSsid, staPass);

        const uint32_t start = millis();
        while (WiFiClass::status() != WL_CONNECTED) {
            if (millis() - start > timeoutMs) break;
            delay(250);
        }
    }

    if (WiFiClass::status() == WL_CONNECTED) {
        mIsStation = true;
        strncpy(mIp,   WiFi.localIP().toString().c_str(), sizeof(mIp)   - 1);
        strncpy(mSsid, staSsid,                           sizeof(mSsid) - 1);
        return true;
    }

    // Fallback (or forced): AP mode
    const char* finalSsid = (apSsid && apSsid[0]) ? apSsid : "VTXController-Setup";
    const char* finalPass = (apPass && apPass[0])  ? apPass : nullptr;
    const uint8_t ch      = (apChannel >= 1 && apChannel <= 13) ? apChannel : 3;

    WiFiClass::mode(WIFI_AP);
    WiFi.softAP(finalSsid, finalPass, ch);
    WiFi.setTxPower(WIFI_POWER_13dBm);
    strncpy(mIp,   WiFi.softAPIP().toString().c_str(), sizeof(mIp)   - 1);
    strncpy(mSsid, finalSsid,                          sizeof(mSsid) - 1);
    mIsStation = false;
    return false;
}
