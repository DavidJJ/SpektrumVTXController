#pragma once
#include <stdint.h>

// A VTX command from the receiver, in Spektrum's units (SRXL2 or satellite)
struct VtxPacket {
    uint8_t band;      // Spektrum band index (0-4)
    uint8_t channel;   // Channel index (0-7)
    uint8_t pit;       // Pit mode flag (0=race, 1=pit)
    uint8_t power;     // Power level index (0-7)
};

// What loop() publishes for the task to report when the master polls us
struct VtxTelemetry {
    uint8_t  band = 0, channel = 0, pit = 0, power = 0;
    uint16_t powerMw = 0;
};
