#pragma once
#include <VtxConfig.h>
#include <ConfigStore.h>
#include "vtx_state.h"

class WebUI {
public:
    void begin(VtxConfig* cfg, ConfigStore* store, const VtxState* state);
    void pushState(const VtxState& state);
    bool restartPending() const;
};
