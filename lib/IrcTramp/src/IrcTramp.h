#pragma once
#include "VtxProtocol.h"

class IrcTramp : public VtxProtocol {
public:
    void begin() override {}
    bool getSettings(VtxStatus& out) override        { return false; }
    bool setFrequency(uint16_t, VtxStatus&) override { return false; }
    bool setPower(uint8_t, VtxStatus&) override      { return false; }
    bool setPitMode(bool, VtxStatus&) override       { return false; }
    bool setChannel(uint8_t, uint8_t, VtxStatus&) override { return false; }
};
