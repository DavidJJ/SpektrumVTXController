#pragma once
#include <stdint.h>

class Display {
public:
    void begin();
    void showStatus(uint8_t srxlBand, uint8_t srxlChannel,
                    uint16_t freqMhz, uint8_t powerLevel,
                    bool vtxLinked, const char* rxName, bool rxActive,
                    bool wifiOn);
    void showWifiInfo(const char* ssid, const char* ip);
    void showMessage(const char* line1, const char* line2 = nullptr);
    void off();  // panel power save; any show*() turns it back on

private:
    void wake();
    bool _asleep = false;

    static const char* bandName(uint8_t srxlBand);
};
