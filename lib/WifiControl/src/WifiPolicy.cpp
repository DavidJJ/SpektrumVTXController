#include "WifiPolicy.h"

WifiPolicy::Action WifiPolicy::tick(uint32_t now, bool linked, bool autoOff) {
    if (linked && !mLinked) mLinkedSince = now;
    mLinked = linked;

    if (mOn && autoOff && !mManualOn && linked && now - mLinkedSince >= LINK_GRACE_MS) {
        mOn = false;
        return Action::TURN_OFF;
    }
    return Action::NONE;
}

WifiPolicy::Action WifiPolicy::toggle() {
    if (mOn) {
        mOn       = false;
        mManualOn = false;
        return Action::TURN_OFF;
    }
    mOn       = true;
    mManualOn = true;
    return Action::TURN_ON;
}
