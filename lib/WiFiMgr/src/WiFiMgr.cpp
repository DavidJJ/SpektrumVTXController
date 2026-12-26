#include "WiFiMgr.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <string.h>
#include "Hostname.h"

// Hotspot address, instead of the ESP32 default 192.168.4.1. Phones on the
// hotspot get leases from the same /24.
static const IPAddress AP_IP(192, 168, 1, 1);
static const IPAddress AP_SUBNET(255, 255, 255, 0);

static void startMdns(const char* hostname) {
    if (!MDNS.begin(hostname)) {
        log_e("mDNS failed to start; use the IP address");
        return;
    }
    // Lets Bonjour browsers (Safari's Bonjour list, dns-sd -B _http._tcp) find it
    MDNS.addService("http", "tcp", 80);
}

static void copyStr(char* dst, size_t size, const char* src) {
    strncpy(dst, src ? src : "", size - 1);
    dst[size - 1] = '\0';
}

bool WiFiMgr::begin(const char* staSsid, const char* staPass,
                    const char* apSsid,  const char* apPass, uint8_t apChannel,
                    bool forceAp, uint32_t timeoutMs) {
    // Copies, so a restart-pending change saved from the web UI doesn't alter
    // what a manual re-enable brings back
    copyStr(mStaSsid, sizeof(mStaSsid), staSsid);
    copyStr(mStaPass, sizeof(mStaPass), staPass);
    copyStr(mApSsid,  sizeof(mApSsid),  apSsid);
    copyStr(mApPass,  sizeof(mApPass),  apPass);
    mApChannel = apChannel;
    mForceAp   = forceAp;
    mTimeoutMs = timeoutMs;

    start();
    while (mState == State::CONNECTING) {
        delay(250);
        tick(millis());
    }
    return mState == State::STATION;
}

void WiFiMgr::start() {
    if (mState != State::OFF) return;
    // Named after the hotspot in both modes, so http://<hotspot-name>.local
    // works whether the controller runs its hotspot or joined another network.
    // Also the DHCP hostname the router sees.
    hostnameFromSsid(mApSsid, mHostname);

    if (!mForceAp && mStaSsid[0] != '\0') {
        WiFi.setHostname(mHostname);  // must precede WiFi.mode() to reach DHCP
        WiFi.mode(WIFI_STA);
        // Reduce TX power — required for stable connections on this board
        WiFi.setTxPower(WIFI_POWER_13dBm);
        WiFi.begin(mStaSsid, mStaPass);
        copyStr(mIp,   sizeof(mIp),   "0.0.0.0");
        copyStr(mSsid, sizeof(mSsid), mStaSsid);
        mConnectStart = millis();
        mState        = State::CONNECTING;
        return;
    }
    startAp();
}

void WiFiMgr::tick(uint32_t now) {
    if (mState != State::CONNECTING) return;
    if (WiFi.status() == WL_CONNECTED) {
        finishSta();
    } else if (now - mConnectStart > mTimeoutMs) {
        log_w("no connection to %s within %u ms; starting the hotspot", mStaSsid,
              static_cast<unsigned>(mTimeoutMs));
        startAp();
    }
}

void WiFiMgr::stop() {
    if (mState == State::OFF) return;
    MDNS.end();
    WiFi.mode(WIFI_OFF);
    mState = State::OFF;
}

void WiFiMgr::finishSta() {
    mState = State::STATION;
    copyStr(mIp,   sizeof(mIp),   WiFi.localIP().toString().c_str());
    copyStr(mSsid, sizeof(mSsid), mStaSsid);
    startMdns(mHostname);
}

// Fallback (or forced): AP mode
void WiFiMgr::startAp() {
    const char* finalSsid = mApSsid[0] ? mApSsid : "SRXL-VTX-CTRL";
    const char* finalPass = mApPass[0] ? mApPass : nullptr;
    const uint8_t ch      = (mApChannel >= 1 && mApChannel <= 13) ? mApChannel : 9;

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
        log_e("softAP(%s) failed; falling back to open SRXL-VTX-CTRL", finalSsid);
        finalSsid = "SRXL-VTX-CTRL";
        WiFi.softAP(finalSsid, nullptr, ch);
    }
    if (!WiFi.softAPConfig(AP_IP, AP_IP, AP_SUBNET)) {
        log_e("softAPConfig failed; hotspot stays on %s", WiFi.softAPIP().toString().c_str());
    }
    WiFi.setTxPower(WIFI_POWER_13dBm);
    copyStr(mIp,   sizeof(mIp),   WiFi.softAPIP().toString().c_str());
    copyStr(mSsid, sizeof(mSsid), finalSsid);
    mState = State::AP;
    startMdns(mHostname);
}
