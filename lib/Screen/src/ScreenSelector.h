#pragma once
#include <stdint.h>

enum class Screen : uint8_t { NONE, WIFI, VTX };

// Decides which OLED screen to draw, and when.
//
// - Boot shows the Wi-Fi screen (address to type in) for BOOT_WIFI_MS, then
//   the VTX screen.
// - A short press flips between the two at once and ends the boot screen and
//   any message.
// - A message (drawn by the caller, e.g. "WiFi OFF") holds the display for
//   MESSAGE_MS; then the current screen comes back at once.
// - Otherwise the current screen is redrawn every INTERVAL_MS so live values
//   stay fresh.
//
// Free of I/O so it can be unit-tested; Display does the drawing.
class ScreenSelector {
public:
    static constexpr uint32_t INTERVAL_MS  = 500;
    static constexpr uint32_t BOOT_WIFI_MS = 10000;
    static constexpr uint32_t MESSAGE_MS   = 2000;

    void begin(uint32_t now);
    void switchScreen();          // short press
    void message(uint32_t now);   // the caller just drew a message: hold it

    // Call every loop: the screen to draw now, or NONE to leave the display alone
    Screen tick(uint32_t now);

    Screen current() const { return _screen; }

private:
    Screen   _screen    = Screen::WIFI;
    uint32_t _bootEnd   = 0;      // 0 = boot screen over
    uint32_t _msgEnd    = 0;      // 0 = no message
    uint32_t _last      = 0;
    bool     _redrawNow = false;
};
