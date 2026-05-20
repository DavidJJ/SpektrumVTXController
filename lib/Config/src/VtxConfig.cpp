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

void VtxConfig::loadDefaults() {
    memset(this, 0, sizeof(VtxConfig));
    strncpy(protocol, "smartaudio", sizeof(protocol));
    band       = 1; // Raceband
    channel    = 0; // Channel 1
    powerLevel = 3; // 26-99 mW
    memcpy(freqTable, DEFAULT_FREQS, sizeof(freqTable));
}

bool VtxConfig::toJson(JsonDocument& doc) const {
    doc["wifiSsid"]   = wifiSsid;
    doc["wifiPass"]   = wifiPass;
    doc["band"]       = band;
    doc["channel"]    = channel;
    doc["powerLevel"] = powerLevel;
    doc["protocol"]   = protocol;

    const JsonArray bands = doc["freqTable"].to<JsonArray>();
    for (const auto& band_row : freqTable) {
        JsonArray chs = bands.add<JsonArray>();
        for (const uint16_t freq : band_row) {
            static_cast<void>(chs.add(freq));
        }
    }
    return true;
}

bool VtxConfig::fromJson(const JsonDocument& doc) {
    if (doc["wifiSsid"].is<const char*>())
        strncpy(wifiSsid, doc["wifiSsid"], sizeof(wifiSsid) - 1);
    if (doc["wifiPass"].is<const char*>())
        strncpy(wifiPass, doc["wifiPass"], sizeof(wifiPass) - 1);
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
        if (v <= 6) powerLevel = v;
    }
    if (doc["protocol"].is<const char*>())
        strncpy(protocol, doc["protocol"], sizeof(protocol) - 1);

    if (doc["freqTable"].is<JsonArrayConst>()) {
        const JsonArrayConst bands = doc["freqTable"].as<JsonArrayConst>();
        int b = 0;
        for (JsonArrayConst chs : bands) {
            if (b >= VTX_NUM_BANDS) break;
            int c = 0;
            for (const uint16_t freq : chs) {
                if (c >= VTX_NUM_CHANNELS) break;
                freqTable[b][c] = freq;
                c++;
            }
            b++;
        }
    }
    return true;
}
