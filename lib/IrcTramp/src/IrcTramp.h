#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"
#include "VtxConfig.h"

#define TRAMP_FRAME_LEN          16
#define TRAMP_SYNC_START         0x0F
#define TRAMP_SYNC_STOP          0x00
#define TRAMP_CMD_GET_CONFIG     'v'
#define TRAMP_CMD_SET_FREQ       'F'
#define TRAMP_CMD_SET_POWER      'P'
#define TRAMP_CMD_SET_ACTIVE     'I'
#define TRAMP_RESPONSE_TIMEOUT_MS 200

// Intermediate parsed struct — mirrors Betaflight's in-memory representation
struct TrampSettings {
    uint16_t freqMhz;
    uint16_t confPowerMw;
    bool     pitMode;
};

class IrcTramp : public VtxProtocol {
public:
    explicit IrcTramp(const VtxConfig& cfg);

    void begin() override;
    bool getSettings(VtxStatus& out) override;
    bool setChannel(uint8_t band, uint8_t channel, VtxStatus& out) override;
    bool setFrequency(uint16_t freqMhz, VtxStatus& out) override;
    bool setPower(uint8_t powerIndex, VtxStatus& out) override;
    bool setPitMode(bool enable, VtxStatus& out) override;

    // Static — unit-testable in native build without hardware
    static void    buildFrame(uint8_t* frame, uint8_t cmd, uint16_t param = 0);
    static uint8_t checksum(const uint8_t* frame);
    static bool    parseConfigResponse(const uint8_t* frame, TrampSettings& out);
    VtxStatus      toVtxStatus(const TrampSettings& ts) const;  // public for unit tests

private:
    const VtxConfig& _cfg;
    void sendFrame(const uint8_t* frame);
    bool parseResponse(TrampSettings& ts);
};
