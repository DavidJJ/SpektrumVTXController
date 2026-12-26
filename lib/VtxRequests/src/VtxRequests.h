#pragma once
#include <stdint.h>
#include "VtxConfig.h"
#include "VtxController.h"
#include "VtxPacket.h"
#include "RxDetect.h"
#include "VtxState.h"

// A VTX change submitted from the web UI (already range-checked by the route)
struct VtxCmd {
    uint8_t  band;
    uint8_t  channel;
    uint8_t  powerLevel;
    uint16_t seq;   // echoed back in VtxState.reqSeq once it has been acted on
};

// Decides which VTX request wins and keeps the VTX in line with it.
//
// Requests come from the receiver (SRXL2 or satellite) and from the web UI.
// The last accepted one is the commanded band/channel/power: what the OLED
// shows and what telemetry reports back to the receiver. VtxController then
// drives the VTX towards it and reads back what the VTX really did.
//
// Rules:
// - An SRXL2 receiver repeats the same VTX frame continuously. Only a change
//   is a new request, so a web change is not undone by the next repeat.
// - A satellite sends nothing between changes, so after a web change the
//   radio's next command wins even if it repeats the radio's last one.
// - A receiver channel outside the table (or an empty slot) is ignored; its
//   power and pit mode still apply.
// - Telemetry reports the commanded band/channel/power, but pit mode as the
//   VTX reports it (the web UI cannot request pit mode).
// - Web requests are saved to the config by the route; receiver requests are
//   not, so a power cycle comes back to the last web/saved setting.
class VtxRequests {
public:
    // What onReceiver() did, for logging
    enum class Outcome : uint8_t {
        REPEAT,            // same as the last receiver command: nothing to do
        APPLIED,           // band/channel, power and pit requested
        CHANNEL_REJECTED,  // band/channel out of range or empty slot; power and pit requested
    };

    explicit VtxRequests(const VtxConfig& cfg) : _cfg(cfg), _ctl(cfg) {}

    // Starts the VTX driver. The commanded state starts from the saved config.
    void begin(VtxProtocol* vtx, const char* protocolName);

    // Receiver type and link, read from the receiver task every loop
    void setReceiver(RxType type, bool linked);
    Outcome onReceiver(const VtxPacket& pkt);
    void onWeb(const VtxCmd& cmd);

    // At most one VTX bus exchange per call (see VtxController)
    void tick(uint32_t now);

    const VtxState& state() const { return _state; }
    VtxTelemetry telemetry() const;

private:
    const VtxConfig& _cfg;
    VtxController    _ctl;
    VtxState         _state{};
    VtxPacket        _lastRx{};
    bool             _haveLastRx = false;

    void command(uint8_t band, uint8_t channel);
    void refresh(uint32_t now);
};
