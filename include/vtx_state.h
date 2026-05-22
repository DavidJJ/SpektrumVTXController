#pragma once
#include <stdint.h>

struct VtxState {
    uint8_t  srxlBand;          // Spektrum band index (0=Fatshark,1=Race,2=E,3=B,4=A)
    uint8_t  srxlChannel;       // Spektrum channel index 0–7
    uint8_t  powerLevel;        // Spektrum power index (0=Off … 6=601mW+)
    bool     pitMode;
    uint16_t activeFreqMhz;     // Resolved frequency from config table
    bool     vtxLinked;         // True when vtxSettingsValid and within LINK_TIMEOUT_MS
    uint32_t vtxLastRxMs;       // millis() of last SmartAudio response
    bool     srxlActive;        // True if SRXL2 data received recently
    uint32_t srxlLastRxMs;      // millis() of last SRXL2 VTX packet

    // VTX-confirmed state (populated from SmartAudio response frames)
    bool     vtxSettingsValid;  // True once any confirmed response has been parsed
    uint8_t  vtxSaVersion;      // 2 or 21
    uint16_t vtxFreqMhz;        // VTX-confirmed frequency in MHz
    uint8_t  vtxPowerIndex;     // VTX SA power level index
    uint8_t  vtxPowerDbm;       // dBm (V2.1 only); 0 for V2
    uint8_t  vtxOpMode;         // SA operating mode flags
};
