#pragma once
#include <VtxConfig.h>
#include <ConfigStore.h>

class WebUI {
public:
    void begin(VtxConfig* cfg, ConfigStore* store);
    bool restartPending() const;
};
