#pragma once
#include <stdint.h>
#include <stdbool.h>

struct VtxState {
    uint8_t  srxlBand;      // Spektrum band index (0=Fatshark,1=Race,2=E,3=B,4=A)
    uint8_t  srxlChannel;   // Spektrum channel index 0-7
    uint8_t  powerLevel;    // Spektrum power index (0=Off,1=1-14mW,2=15-25mW,3=26-99mW,4=100-299mW,5=300-600mW,6=601mW+)
    bool     pitMode;
    uint16_t activeFreqMhz; // Resolved frequency in MHz
    bool     vtxLinked;     // True if SmartAudio has responded recently
    uint32_t vtxLastRxMs;   // millis() of last SmartAudio response
    bool     srxlActive;    // True if SRXL2 data received recently
    uint32_t srxlLastRxMs;  // millis() of last SRXL2 VTX packet
};
