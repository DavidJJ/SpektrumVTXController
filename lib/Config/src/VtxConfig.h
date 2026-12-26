#pragma once
#include <stdint.h>
#include <ArduinoJson.h>

// Spektrum band indices match STRU_TELE_VTX.band values:
// 0=Fatshark, 1=Raceband, 2=E, 3=B, 4=A
#define VTX_NUM_BANDS    5
#define VTX_NUM_CHANNELS 8
#define VTX_POWER_LEVELS 8
// Frequency-table entries: 0 = empty slot, otherwise this range (SmartAudio
// Set Frequency limits, Betaflight VTX_SMARTAUDIO_MIN/MAX_FREQUENCY_MHZ)
#define VTX_FREQ_MIN_MHZ 5000
#define VTX_FREQ_MAX_MHZ 5999

struct PowerMapEntry {
    uint16_t outputValue;
    char     outputLabel[13];
};

struct VtxConfig {
    char     wifiMode[8];  // "ap" or "client"
    char     wifiSsid[64]; // Client mode: network SSID
    char     wifiPass[64]; // Client mode: password
    char     apSsid[64];   // AP mode: broadcast SSID
    char     apPass[64];   // AP mode: password (empty = open)
    uint8_t  apChannel;    // AP mode: WiFi channel (1–13)
    bool     wifiAutoOff;  // Wi-Fi off once the receiver links (2.4 GHz shared with it)
    uint8_t  band;         // Active band (Spektrum index 0-4)
    uint8_t  channel;      // Active channel (0-7)
    uint8_t  powerLevel;   // Active power (Spektrum index 0-7)
    uint16_t freqTable[VTX_NUM_BANDS][VTX_NUM_CHANNELS]; // MHz
    char     protocol[16]; // "smartaudio" | "tramp" | "openvtx" | "hdzero"
    char     receiver[12]; // "auto" | "srxl2" | "satellite" (Spektrum satellite / SRXL v1)
    PowerMapEntry vtxPowerMap[VTX_POWER_LEVELS];

    void loadDefaults();
    bool toJson(JsonDocument& doc) const;
    bool fromJson(const JsonDocument& doc);

    // Bumped when the exported file format changes, so an import can tell
    // an older file apart
    static constexpr uint8_t EXPORT_VERSION = 1;

    // The config as a file for the user to keep: toJson() plus "version".
    // Without includeWifi the Wi-Fi fields are left out, so the file holds no
    // passwords and loading it elsewhere keeps that unit's network setup
    bool toExportJson(JsonDocument& doc, bool includeWifi) const;

    // mW for a power level, read from its label: "25", "100mW", "1W", "0.5W".
    // 0 for "Off", a blank label, or an out-of-range level
    uint16_t powerMw(uint8_t level) const;

    static bool isKnownProtocol(const char* name);
    static bool isKnownReceiver(const char* name);
};
