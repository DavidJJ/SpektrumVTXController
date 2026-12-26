#pragma once
#include <VtxConfig.h>
#include <ConfigStore.h>
#include "vtx_state.h"

struct VtxCmd {
    uint8_t band;
    uint8_t channel;
    uint8_t powerLevel;
    uint16_t seq;   // echoed back in VtxState.reqSeq once loop() has acted on it
};

class WebUI {
public:
    void begin(VtxConfig* cfg, ConfigStore* store, const VtxState* state);
    void pushState(const VtxState& state);
    // Ends every SSE stream; call before Wi-Fi goes off so clients don't hang
    void closeClients();
    bool restartPending() const;
    // Returns true (and populates out) when the UI submitted a VTX command.
    // Clears the pending flag — call once per loop iteration.
    bool pollVtxCmd(VtxCmd& out);
};
