#include "ButtonGesture.h"

Gesture ButtonGesture::update(bool pressed, uint32_t now) {
    if (!mStarted) {
        mStarted  = true;
        mRaw      = mStable = pressed;
        mRawSince = now;
        mArmed    = !pressed;
        return Gesture::NONE;
    }

    if (pressed != mRaw) {
        mRaw      = pressed;
        mRawSince = now;
    }

    if (mRaw != mStable && now - mRawSince >= DEBOUNCE_MS) {
        mStable = mRaw;
        if (mStable) {
            // Timed from the first edge, not from when debouncing settled
            mPressedAt = mRawSince;
            mLongFired = false;
        } else if (!mArmed) {
            mArmed = true;
        } else if (!mLongFired && mRawSince - mPressedAt < SHORT_MAX_MS) {
            return Gesture::SHORT_PRESS;
        }
    }

    if (mStable && mArmed && !mLongFired && now - mPressedAt >= LONG_MS) {
        mLongFired = true;
        return Gesture::LONG_PRESS;
    }
    return Gesture::NONE;
}
