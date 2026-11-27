#pragma once
#include "VtxProtocol.h"

class OpenVtx : public VtxProtocol {
public:
    void begin() override {}
    bool getSettings(VtxStatus&) override          { return false; }
    bool setChannel(uint8_t, uint8_t) override     { return false; }
    bool setFrequency(uint16_t, uint8_t, uint8_t) override { return false; }
    bool setPower(uint16_t) override               { return false; }
    bool setPitMode(bool) override                 { return false; }
};
