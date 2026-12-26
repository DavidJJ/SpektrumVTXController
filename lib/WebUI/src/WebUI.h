#pragma once
#include <VtxConfig.h>
#include <ConfigStore.h>
#include "VtxRequests.h"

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
