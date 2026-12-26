#include "VtxConfig.h"
#include <string.h>

// Default FPV frequency table indexed by Spektrum band (0-4), channel (0-7)
// Band 0: Fatshark, 1: Raceband, 2: E-band, 3: B-band, 4: A-band
static const uint16_t DEFAULT_FREQS[VTX_NUM_BANDS][VTX_NUM_CHANNELS] = {
    { 5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880 }, // Fatshark
    { 5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917 }, // Raceband
    { 5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945 }, // E-band
    { 5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866 }, // B-band
    { 5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725 }, // A-band
};

static const PowerMapEntry DEFAULT_POWER_MAP[VTX_POWER_LEVELS] = {
    {0, "Off"},
    {1, "25"},
    {1, "25"},
    {2, "100"},
    {2, "100"},
    {3, "200"},
    {3, "200"},
    {0, ""},
};

void VtxConfig::loadDefaults() {
    memset(this, 0, sizeof(VtxConfig));
    strncpy(wifiMode,  "ap",                  sizeof(wifiMode)  - 1);
    strncpy(apSsid,    "SRXL-VTX-CTRL",       sizeof(apSsid)    - 1);
    apChannel  = 9;
    wifiAutoOff = true;
    strncpy(protocol, "smartaudio", sizeof(protocol) - 1);
    strncpy(receiver, "auto",       sizeof(receiver) - 1);
    band       = 1; // Raceband
    channel    = 0; // Channel 1
    powerLevel = 3; // 26-99 mW
    memcpy(freqTable, DEFAULT_FREQS, sizeof(freqTable));
    memcpy(vtxPowerMap, DEFAULT_POWER_MAP, sizeof(vtxPowerMap));
}

bool VtxConfig::toJson(JsonDocument& doc) const {
    doc["wifiMode"]   = wifiMode;
    doc["wifiSsid"]   = wifiSsid;
    doc["wifiPass"]   = wifiPass;
    doc["apSsid"]     = apSsid;
    doc["apPass"]     = apPass;
    doc["apChannel"]  = apChannel;
    doc["wifiAutoOff"] = wifiAutoOff;
    doc["band"]       = band;
    doc["channel"]    = channel;
    doc["powerLevel"] = powerLevel;
    doc["protocol"]   = protocol;
    doc["receiver"]   = receiver;

    const JsonArray bands = doc["freqTable"].to<JsonArray>();
    for (const auto& band_row : freqTable) {
        JsonArray chs = bands.add<JsonArray>();
        for (const uint16_t freq : band_row) {
            static_cast<void>(chs.add(freq));
        }
    }

    const JsonArray pmap = doc["vtxPowerMap"].to<JsonArray>();
    for (const auto& entry : vtxPowerMap) {
        JsonObject obj = pmap.add<JsonObject>();
        obj["outputValue"] = entry.outputValue;
        obj["outputLabel"] = entry.outputLabel;
    }
    return true;
}

bool VtxConfig::fromJson(const JsonDocument& doc) {
    if (doc["wifiMode"].is<const char*>())
        strncpy(wifiMode, doc["wifiMode"], sizeof(wifiMode) - 1);
    if (doc["wifiSsid"].is<const char*>())
        strncpy(wifiSsid, doc["wifiSsid"], sizeof(wifiSsid) - 1);
    if (doc["wifiPass"].is<const char*>())
        strncpy(wifiPass, doc["wifiPass"], sizeof(wifiPass) - 1);
    if (doc["apSsid"].is<const char*>())
        strncpy(apSsid, doc["apSsid"], sizeof(apSsid) - 1);
    if (doc["apPass"].is<const char*>())
        strncpy(apPass, doc["apPass"], sizeof(apPass) - 1);
    if (doc["apChannel"].is<uint8_t>()) {
        const uint8_t v = doc["apChannel"];
        if (v >= 1 && v <= 13) apChannel = v;
    }
    if (doc["wifiAutoOff"].is<bool>())
        wifiAutoOff = doc["wifiAutoOff"];
    if (doc["band"].is<uint8_t>()) {
        const uint8_t v = doc["band"];
        if (v < VTX_NUM_BANDS) band = v;
    }
    if (doc["channel"].is<uint8_t>()) {
        const uint8_t v = doc["channel"];
        if (v < VTX_NUM_CHANNELS) channel = v;
    }
    if (doc["powerLevel"].is<uint8_t>()) {
        const uint8_t v = doc["powerLevel"];
        if (v < VTX_POWER_LEVELS) powerLevel = v;
    }
    // An unknown name would silently boot SmartAudio, so keep the old one
    if (doc["protocol"].is<const char*>() && isKnownProtocol(doc["protocol"]))
        strncpy(protocol, doc["protocol"], sizeof(protocol) - 1);
    if (doc["receiver"].is<const char*>() && isKnownReceiver(doc["receiver"]))
        strncpy(receiver, doc["receiver"], sizeof(receiver) - 1);

    if (doc["freqTable"].is<JsonArrayConst>()) {
        const JsonArrayConst bands = doc["freqTable"].as<JsonArrayConst>();
        int b = 0;
        for (JsonArrayConst chs : bands) {
            if (b >= VTX_NUM_BANDS) break;
            int c = 0;
            for (const uint16_t freq : chs) {
                if (c >= VTX_NUM_CHANNELS) break;
                if (freq == 0 || (freq >= VTX_FREQ_MIN_MHZ && freq <= VTX_FREQ_MAX_MHZ))
                    freqTable[b][c] = freq;
                c++;
            }
            b++;
        }
    }

    if (doc["vtxPowerMap"].is<JsonArrayConst>()) {
        memset(vtxPowerMap, 0, sizeof(vtxPowerMap));
        const JsonArrayConst pmap = doc["vtxPowerMap"].as<JsonArrayConst>();
        int i = 0;
        for (JsonObjectConst entry : pmap) {
            if (i >= VTX_POWER_LEVELS) break;
            if (entry["outputValue"].is<uint16_t>())
                vtxPowerMap[i].outputValue = entry["outputValue"].as<uint16_t>();
            if (entry["outputLabel"].is<const char*>())
                strncpy(vtxPowerMap[i].outputLabel,
                        entry["outputLabel"].as<const char*>(),
                        sizeof(vtxPowerMap[i].outputLabel) - 1);
            i++;
        }
    }
    return true;
}

bool VtxConfig::toExportJson(JsonDocument& doc, bool includeWifi) const {
    doc["version"] = EXPORT_VERSION;
    if (!toJson(doc)) return false;
    if (!includeWifi) {
        static const char* const WIFI_KEYS[] = {
            "wifiMode", "wifiSsid", "wifiPass", "apSsid", "apPass", "apChannel",
        };
        for (const char* key : WIFI_KEYS) doc.remove(key);
    }
    return true;
}

uint16_t VtxConfig::powerMw(uint8_t level) const {
    if (level >= VTX_POWER_LEVELS) return 0;
    const char* c = vtxPowerMap[level].outputLabel;
    uint32_t whole = 0;
    for (; *c >= '0' && *c <= '9'; c++) {
        whole = whole * 10 + static_cast<uint32_t>(*c - '0');
        if (whole > UINT16_MAX) return UINT16_MAX;
    }
    uint32_t thousandths = 0; // fraction, kept to 3 digits
    if (*c == '.') {
        uint32_t scale = 100;
        for (c++; *c >= '0' && *c <= '9'; c++, scale /= 10)
            thousandths += static_cast<uint32_t>(*c - '0') * scale;
    }
    while (*c == ' ') c++;
    // "W" means watts; a bare number or "mW" is milliwatts
    const uint32_t mw = (*c == 'W' || *c == 'w') ? whole * 1000 + thousandths
                                                 : whole + (thousandths >= 500 ? 1 : 0);
    return mw > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(mw);
}

bool VtxConfig::isKnownProtocol(const char* name) {
    static const char* const KNOWN[] = {"smartaudio", "tramp", "openvtx", "hdzero"};
    for (const char* known : KNOWN) {
        if (strcmp(name, known) == 0) return true;
    }
    return false;
}

bool VtxConfig::isKnownReceiver(const char* name) {
    static const char* const KNOWN[] = {"auto", "srxl2", "satellite"};
    for (const char* known : KNOWN) {
        if (strcmp(name, known) == 0) return true;
    }
    return false;
}
