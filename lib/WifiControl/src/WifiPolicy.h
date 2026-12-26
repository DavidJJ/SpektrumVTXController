#pragma once
#include <stdint.h>

// Decides when the Wi-Fi radio should be on. The radio shares 2.4 GHz with
// the receiver sitting next to it, and Wi-Fi is only needed for setup.
//
// - Wi-Fi starts on at boot.
// - Auto-off: once the receiver link has been up for LINK_GRACE_MS without a
//   break (so a blip doesn't toggle the radio), Wi-Fi goes off, if enabled.
// - toggle() (a long press) turns it off or back on at any time. A manual "on"
//   overrides auto-off until the user turns it off again or the device
//   restarts; otherwise auto-off would kill the Wi-Fi the user just asked for.
// - Nothing ever turns it back on automatically, not even a lost link: a link
//   drop in flight is when the receiver most needs a clear band.
class WifiPolicy {
public:
    static constexpr uint32_t LINK_GRACE_MS = 3000;

    enum class Action : uint8_t { NONE, TURN_OFF, TURN_ON };

    // Call every loop iteration. autoOff is the user's setting, read live so a
    // change from the web UI applies without a restart.
    Action tick(uint32_t now, bool linked, bool autoOff);

    // Long press: TURN_OFF if on, TURN_ON if off
    Action toggle();

    bool wantOn() const   { return mOn; }
    bool manualOn() const { return mManualOn; }

private:
    bool     mOn          = true;
    bool     mManualOn    = false;
    bool     mLinked      = false;
    uint32_t mLinkedSince = 0;
};
