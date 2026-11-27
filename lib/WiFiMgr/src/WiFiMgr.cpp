#include "WiFiMgr.h"
#include <WiFi.h>

bool WiFiMgr::begin(const char* staSsid, const char* staPass,
                    const char* apSsid,  const char* apPass, uint8_t apChannel,
                    bool forceAp, uint32_t timeoutMs) {
    if (!forceAp && staSsid && staSsid[0] != '\0') {
        WiFi.mode(WIFI_STA);
        // Reduce TX power — required for stable connections on this board
        WiFi.setTxPower(WIFI_POWER_13dBm);
        WiFi.begin(staSsid, staPass);

        const uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED) {
            if (millis() - start > timeoutMs) break;
            delay(250);
        }
    }

    if (WiFi.status() == WL_CONNECTED) {
        mIsStation = true;
        strncpy(mIp,   WiFi.localIP().toString().c_str(), sizeof(mIp)   - 1);
        strncpy(mSsid, staSsid,                           sizeof(mSsid) - 1);
        return true;
    }

    // Fallback (or forced): AP mode
    const char* finalSsid = (apSsid && apSsid[0]) ? apSsid : "VTXController-Setup";
    const char* finalPass = (apPass && apPass[0])  ? apPass : nullptr;
    const uint8_t ch      = (apChannel >= 1 && apChannel <= 13) ? apChannel : 3;

    // WPA2 needs 8-63 characters; softAP() refuses anything else and the board
    // would end up with no WiFi at all. An open hotspot keeps it reachable.
    if (finalPass) {
        const size_t passLen = strlen(finalPass);
        if (passLen < 8 || passLen > 63) {
            log_w("AP password must be 8-63 characters (got %u); starting an open hotspot",
                  static_cast<unsigned>(passLen));
            finalPass = nullptr;
        }
    }

    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(finalSsid, finalPass, ch)) {
        log_e("softAP(%s) failed; falling back to open VTXController-Setup", finalSsid);
        finalSsid = "VTXController-Setup";
        WiFi.softAP(finalSsid, nullptr, ch);
    }
    WiFi.setTxPower(WIFI_POWER_13dBm);
    strncpy(mIp,   WiFi.softAPIP().toString().c_str(), sizeof(mIp)   - 1);
    strncpy(mSsid, finalSsid,                          sizeof(mSsid) - 1);
    mIsStation = false;
    return false;
}
