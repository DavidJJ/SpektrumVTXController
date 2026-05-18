#pragma once
#include <VtxConfig.h>

class ConfigStore {
public:
    bool begin();           // Mount LittleFS
    bool load(VtxConfig& cfg);
    bool save(const VtxConfig& cfg);
};
