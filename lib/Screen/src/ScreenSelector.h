#pragma once
#include <stdint.h>

enum class Screen : uint8_t { NONE, WIFI, VTX, OFF };

// Decides which OLED screen to draw, and when.
//
// - Boot shows the Wi-Fi screen (address to type in) for BOOT_WIFI_MS, then
//   the VTX (status) screen.
// - AUTO_OFF_MS after boot the display turns off, unless the button was
//   pressed before then. After a short press the display stays as the user
//   leaves it (on until the next press).
// - A VTX change (wake()) while the display is off shows the VTX screen for
//   AUTO_OFF_MS, then turns it off again; while the off-timer is running it
//   restarts the timer. It does nothing while the user has the display on.
// - A short press cycles VTX -> WIFI -> OFF -> VTX at once and ends the boot
//   screen and any message.
// - A message (drawn by the caller, e.g. "WiFi OFF") holds the display for
//   MESSAGE_MS; then the current screen (or OFF) comes back at once. While the
//   display is off only messages from the button are shown.
// - Otherwise the current screen is redrawn every INTERVAL_MS so live values
//   stay fresh. OFF is returned once, when the panel should power down.
//
// Free of I/O so it can be unit-tested; Display does the drawing.
class ScreenSelector {
public:
    static constexpr uint32_t INTERVAL_MS  = 500;
    static constexpr uint32_t BOOT_WIFI_MS = 10000;
    static constexpr uint32_t MESSAGE_MS   = 2000;
    static constexpr uint32_t AUTO_OFF_MS  = 60000;

    void begin(uint32_t now);
    void switchScreen();          // short press
    void wake(uint32_t now);      // a VTX change was requested (receiver or web)

    // The caller wants to show a message. Returns true if it should draw it
    // now (and the selector then holds it); false while the display is off
    // and the message did not come from the button.
    bool message(uint32_t now, bool fromButton);

    // Call every loop: the screen to draw now, OFF to power the panel down,
    // or NONE to leave the display alone
    Screen tick(uint32_t now);

    Screen current() const { return _screen; }

private:
    Screen   _screen    = Screen::WIFI;
    uint32_t _bootEnd   = 0;      // 0 = boot screen over
    uint32_t _autoOff   = 0;      // 0 = no auto-off pending
    uint32_t _msgEnd    = 0;      // 0 = no message
    uint32_t _last      = 0;
    bool     _redrawNow = false;
};
