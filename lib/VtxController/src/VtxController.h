#pragma once
#include <stdint.h>
#include "VtxProtocol.h"
#include "VtxConfig.h"

// Keeps the VTX in line with what was last requested (from SRXL2 or the web UI).
//
// Requests only record the wanted state. tick() then does at most one VTX bus
// exchange per call, spaced CMD_GAP_MS apart: read the VTX settings if they
// are stale, otherwise send one set command for the first field that differs.
// Every set command is followed by a fresh read, so the reported status is
// always what the VTX said, never what we assumed. Repeated identical requests
// (SRXL2 resends the same VTX frame) cost nothing once the VTX matches.
class VtxController {
public:
    static constexpr uint32_t CMD_GAP_MS       = 200;   // Betaflight TRAMP_MIN_REQUEST_PERIOD_US
    static constexpr uint32_t HEARTBEAT_MS     = 1000;  // re-read settings while idle
    static constexpr uint32_t OFFLINE_RETRY_MS = 2000;  // after a failed read
    static constexpr uint32_t LINK_TIMEOUT_MS  = 3000;
    static constexpr uint8_t  MAX_RETRIES      = 5;     // set commands per request
    static constexpr uint8_t  NO_POWER_LEVEL   = 0xFF;

    // What was last requested; only the has* fields that are set were asked for.
    struct Request {
        bool     hasFreq  = false;
        bool     hasPower = false;
        bool     hasPit   = false;
        uint16_t freqMhz    = 0;
        uint8_t  band       = VTX_NO_CHANNEL;  // Spektrum band/channel freqMhz came from
        uint8_t  channel    = VTX_NO_CHANNEL;
        uint16_t powerValue = 0;
        bool     pitMode    = false;
    };

    // Whether the VTX has confirmed the request, judged only from what it reported.
    enum class Sync : uint8_t {
        NoRequest = 0,  // nothing requested since boot
        Pending   = 1,  // still sending, or waiting to read the VTX back
        Confirmed = 2,  // the VTX reports every requested value
        Failed    = 3,  // retries used up and the VTX still disagrees
    };

    explicit VtxController(const VtxConfig& cfg) : _cfg(cfg) {}

    void begin(VtxProtocol* vtx);

    // Return false (and change nothing) for out-of-range input or an empty
    // (deleted) frequency-table slot.
    bool requestChannel(uint8_t band, uint8_t channel);
    bool requestPowerLevel(uint8_t level);
    void requestPitMode(bool enable);

    void tick(uint32_t nowMs);

    bool             hasStatus() const { return _hasStatus; }
    const VtxStatus& status() const    { return _status; }
    uint32_t         lastRxMs() const  { return _lastRxMs; }
    bool             linked(uint32_t nowMs) const;
    const Request&   request() const   { return _want; }
    Sync             sync() const;
    // Spektrum power level whose mapped value matches, or NO_POWER_LEVEL.
    uint8_t          powerLevelFor(uint16_t powerValue) const;

private:
    enum class Field : uint8_t { None, Freq, Power, Pit };

    const VtxConfig& _cfg;
    VtxProtocol*     _vtx = nullptr;
    Request          _want;
    VtxStatus        _status{};
    bool             _hasStatus   = false;
    bool             _fresh       = false;  // _status is current (cleared by sets and heartbeats)
    bool             _readBack    = false;  // VTX read since the last set command
    uint8_t          _retriesLeft = 0;
    bool             _busUsed     = false;
    uint32_t         _lastBusMs   = 0;
    uint32_t         _waitMs      = 0;
    uint32_t         _lastRxMs    = 0;

    Field mismatch() const;
    void readSettings(uint32_t nowMs);
    bool sendNextChange(uint32_t nowMs);
    void markBus(uint32_t nowMs, uint32_t waitMs);
};
