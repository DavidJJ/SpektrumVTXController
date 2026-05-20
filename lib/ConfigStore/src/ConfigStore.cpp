#include "ConfigStore.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

static const char* CONFIG_PATH = "/config.json";

bool ConfigStore::begin() {
    if (!LittleFS.begin(true)) { // true = format if mount fails
        return false;
    }
    return true;
}

bool ConfigStore::load(VtxConfig& cfg) {
    cfg.loadDefaults();
    if (!LittleFS.exists(CONFIG_PATH)) return true; // use defaults

    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) return false;

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return false;

    return cfg.fromJson(doc);
}

bool ConfigStore::save(const VtxConfig& cfg) {
    JsonDocument doc;
    if (!cfg.toJson(doc)) return false;

    File f = LittleFS.open(CONFIG_PATH, "w");
    if (!f) return false;

    serializeJson(doc, f);
    f.close();
    return true;
}
