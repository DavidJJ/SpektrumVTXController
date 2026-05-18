#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <ArduinoJson.h>

// Spektrum band indices match STRU_TELE_VTX.band values:
// 0=Fatshark, 1=Raceband, 2=E, 3=B, 4=A
#define VTX_NUM_BANDS    5
#define VTX_NUM_CHANNELS 8

struct VtxConfig {
    char     wifiSsid[64];
    char     wifiPass[64];
    uint8_t  band;        // Active band (Spektrum index 0-4)
    uint8_t  channel;     // Active channel (0-7)
    uint8_t  powerLevel;  // Active power (Spektrum index 0-6)
    uint16_t freqTable[VTX_NUM_BANDS][VTX_NUM_CHANNELS]; // MHz
    char     protocol[16]; // "smartaudio" (future: "tramp", "msp")

    void loadDefaults();
    bool toJson(JsonDocument& doc) const;
    bool fromJson(const JsonDocument& doc);
};
