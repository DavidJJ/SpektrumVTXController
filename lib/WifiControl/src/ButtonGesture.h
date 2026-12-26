#pragma once
#include <stdint.h>

enum class Gesture : uint8_t { NONE, SHORT_PRESS, LONG_PRESS };

// Turns the raw button level into short and long presses.
//
// A short press is reported on release, so a press that becomes a long one
// never also counts as short. A long press is reported once, as soon as the
// button has been held LONG_MS, so the user knows when to let go. A release
// between SHORT_MAX_MS and LONG_MS does nothing.
//
// The boot button (GPIO9) is a strapping pin: held through reset, the chip
// enters download mode instead. If it is already down on the first update
// (pressed during setup()), nothing counts until it has been released once.
class ButtonGesture {
public:
    static constexpr uint32_t DEBOUNCE_MS  = 50;
    static constexpr uint32_t SHORT_MAX_MS = 1000;
    static constexpr uint32_t LONG_MS      = 2000;

    // pressed: true while the button is down. Call every loop iteration.
    Gesture update(bool pressed, uint32_t now);

private:
    bool     mStarted    = false;
    bool     mArmed      = false; // seen released at least once
    bool     mRaw        = false;
    bool     mStable     = false; // debounced level
    uint32_t mRawSince   = 0;
    uint32_t mPressedAt  = 0;
    bool     mLongFired  = false;
};
