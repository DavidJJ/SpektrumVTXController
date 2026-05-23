#pragma once
#include <stdint.h>

struct VtxState {
    uint8_t  srxlBand;
    uint8_t  srxlChannel;
    uint8_t  powerLevel;
    bool     pitMode;
    uint16_t activeFreqMhz;
    bool     vtxLinked;
    uint32_t vtxLastRxMs;
    bool     srxlActive;
    uint32_t srxlLastRxMs;
    bool     vtxSettingsValid;
    uint8_t  vtxProtocolVersion;
    uint16_t vtxFreqMhz;
    uint8_t  vtxPowerIndex;
    uint8_t  vtxPowerDbm;
};
