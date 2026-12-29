#pragma once
#include <stdint.h>
#include "VtxShown.h"

class Display {
public:
    void begin();
    // Band/channel, frequency, power and pit mode as the VTX reports them
    void showStatus(const VtxShown& vtx, bool vtxLinked, const char* rxName,
                    bool rxActive, bool wifiOn);
    void showWifiInfo(const char* ssid, const char* ip);
    void showMessage(const char* line1, const char* line2 = nullptr);
    void off();  // panel power save; any show*() turns it back on

private:
    void wake();
    bool _asleep = false;

    static const char* bandName(uint8_t srxlBand);
};
