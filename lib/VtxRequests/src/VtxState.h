#pragma once
#include <stdint.h>

// Everything the OLED and the web UI show, built by VtxRequests::state().
// The web UI receives it as the SSE "state" event.
struct VtxState {
    uint8_t  srxlBand;           // commanded band/channel/power: the last accepted request
    uint8_t  srxlChannel;        // from the receiver or the web UI, or the saved config at boot
    uint8_t  powerLevel;
    bool     pitMode;            // pit mode as the VTX reports it (also sent in telemetry)
    uint16_t activeFreqMhz;      // frequency-table entry for srxlBand/srxlChannel
    bool     vtxLinked;
    bool     srxlActive;         // receiver link up (SRXL2 handshake done, or satellite frames arriving)
    uint8_t  rxType;             // RxType: 0 detecting, 1 SRXL2, 2 satellite
    bool     vtxSettingsValid;
    char     vtxProtocol[16];    // protocol running since boot ("smartaudio", "tramp", ...)
    uint8_t  vtxProtocolVersion;
    uint16_t vtxFreqMhz;
    uint8_t  vtxBand;            // Spektrum band/channel the VTX reports, 0xFF if unknown
    uint8_t  vtxChannel;
    uint16_t vtxPowerValue;      // raw value reported by the VTX (SA power byte/dBm, Tramp mW)
    uint8_t  vtxPowerLevel;      // Spektrum power level mapped to that value, 0xFF if none
    uint8_t  vtxPowerDbm;
    bool     vtxPitMode;         // pit mode as reported by the VTX
    // Last request (SRXL2 or web) and whether the VTX has confirmed it
    uint8_t  vtxSync;            // VtxController::Sync: 0 none, 1 pending, 2 confirmed, 3 failed
    uint16_t reqSeq;             // seq of the last web request acted on (0 = none)
    uint16_t reqFreqMhz;         // 0 = not requested
    uint8_t  reqBand;            // Spektrum band/channel reqFreqMhz was picked as
    uint8_t  reqChannel;
    uint16_t reqPowerValue;
    bool     reqHasPower;
};
