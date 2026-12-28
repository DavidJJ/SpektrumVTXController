#pragma once
#include <stdint.h>
#include "VtxConfig.h"
#include "VtxProtocol.h"
#include "VtxState.h"

// What the OLED status screen shows: the VTX's own report, not the request.
struct VtxShown {
    bool     valid;       // false until the VTX has answered once since boot
    uint8_t  band;        // Spektrum band/channel, VTX_NO_CHANNEL if unknown
    uint8_t  channel;
    uint16_t freqMhz;
    uint8_t  powerLevel;  // Spektrum level for the reported power, 0xFF if none matches
    bool     pitMode;
};

// Names the channel the way the web UI does (vtxFreqText() in data/app.js):
// the VTX's own band/channel; else, for protocols that only report MHz
// (Tramp), the requested channel if its frequency matches; else the first
// table entry with that frequency; else no channel.
VtxShown vtxShown(const VtxState& s, const VtxConfig& cfg);
