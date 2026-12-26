#include <unity.h>
#include <ArduinoJson.h>
#include "VtxConfig.h"

void test_default_config_band_in_range() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_LESS_THAN(VTX_NUM_BANDS, cfg.band);
}

void test_default_config_channel_in_range() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_LESS_THAN(VTX_NUM_CHANNELS, cfg.channel);
}

void test_default_freq_table_raceband_ch1() {
    VtxConfig cfg;
    cfg.loadDefaults();
    // Raceband (index 1) channel 0 = 5658 MHz
    TEST_ASSERT_EQUAL_UINT16(5658, cfg.freqTable[1][0]);
}

void test_json_roundtrip_band_channel() {
    VtxConfig original;
    original.loadDefaults();
    original.band = 2;
    original.channel = 5;

    JsonDocument doc;
    TEST_ASSERT_TRUE(original.toJson(doc));

    VtxConfig restored;
    restored.loadDefaults();
    TEST_ASSERT_TRUE(restored.fromJson(doc));

    TEST_ASSERT_EQUAL_UINT8(2, restored.band);
    TEST_ASSERT_EQUAL_UINT8(5, restored.channel);
}

void test_json_roundtrip_freq_table() {
    VtxConfig original;
    original.loadDefaults();
    original.freqTable[3][2] = 5771;

    JsonDocument doc;
    original.toJson(doc);

    VtxConfig restored;
    restored.loadDefaults();
    restored.fromJson(doc);

    TEST_ASSERT_EQUAL_UINT16(5771, restored.freqTable[3][2]);
}

void test_json_roundtrip_wifi_credentials() {
    VtxConfig original;
    original.loadDefaults();
    strncpy(original.wifiSsid, "MyNetwork", sizeof(original.wifiSsid));
    strncpy(original.wifiPass, "secret123", sizeof(original.wifiPass));

    JsonDocument doc;
    original.toJson(doc);

    VtxConfig restored;
    restored.loadDefaults();
    restored.fromJson(doc);

    TEST_ASSERT_EQUAL_STRING("MyNetwork", restored.wifiSsid);
    TEST_ASSERT_EQUAL_STRING("secret123", restored.wifiPass);
}

void test_default_ap_ssid_set() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_EQUAL_STRING("ap", cfg.wifiMode);
    TEST_ASSERT_GREATER_THAN(0, (int)strlen(cfg.apSsid));
    TEST_ASSERT_EQUAL_UINT8(9, cfg.apChannel);
}

void test_json_roundtrip_ap_settings() {
    VtxConfig original;
    original.loadDefaults();
    strncpy(original.apSsid, "MyVTX",     sizeof(original.apSsid));
    strncpy(original.apPass, "flying123", sizeof(original.apPass));
    original.apChannel = 6;
    strncpy(original.wifiMode, "client",  sizeof(original.wifiMode));

    JsonDocument doc;
    original.toJson(doc);

    VtxConfig restored;
    restored.loadDefaults();
    restored.fromJson(doc);

    TEST_ASSERT_EQUAL_STRING("MyVTX",     restored.apSsid);
    TEST_ASSERT_EQUAL_STRING("flying123", restored.apPass);
    TEST_ASSERT_EQUAL_UINT8(6,            restored.apChannel);
    TEST_ASSERT_EQUAL_STRING("client",    restored.wifiMode);
}

void test_wifi_auto_off_defaults_on() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_TRUE(cfg.wifiAutoOff);
}

void test_wifi_auto_off_roundtrip() {
    VtxConfig original;
    original.loadDefaults();
    original.wifiAutoOff = false;
    JsonDocument doc;
    original.toJson(doc);

    VtxConfig restored;
    restored.loadDefaults();
    restored.fromJson(doc);
    TEST_ASSERT_FALSE(restored.wifiAutoOff);
}

void test_wifi_auto_off_missing_or_invalid_keeps_value() {
    // A config saved before the setting existed keeps the default (on)
    VtxConfig cfg;
    cfg.loadDefaults();
    JsonDocument doc;
    doc["band"] = 2;
    cfg.fromJson(doc);
    TEST_ASSERT_TRUE(cfg.wifiAutoOff);

    doc["wifiAutoOff"] = "no";
    cfg.fromJson(doc);
    TEST_ASSERT_TRUE(cfg.wifiAutoOff);
}

void test_export_keeps_wifi_auto_off_without_wifi() {
    // Not a network setting, so it goes in every export
    VtxConfig cfg;
    cfg.loadDefaults();
    cfg.wifiAutoOff = false;
    JsonDocument doc;
    cfg.toExportJson(doc, false);
    TEST_ASSERT_TRUE(doc["wifiAutoOff"].is<bool>());
    TEST_ASSERT_FALSE(doc["wifiAutoOff"].as<bool>());
}

void test_default_power_map_entry_count() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_EQUAL_UINT16(0, cfg.vtxPowerMap[0].outputValue);
    TEST_ASSERT_EQUAL_UINT16(1, cfg.vtxPowerMap[1].outputValue);
    TEST_ASSERT_EQUAL_UINT16(2, cfg.vtxPowerMap[3].outputValue);
    TEST_ASSERT_EQUAL_UINT16(3, cfg.vtxPowerMap[5].outputValue);
    TEST_ASSERT_EQUAL_UINT16(1, cfg.vtxPowerMap[2].outputValue);
    TEST_ASSERT_EQUAL_UINT16(2, cfg.vtxPowerMap[4].outputValue);
    TEST_ASSERT_EQUAL_UINT16(3, cfg.vtxPowerMap[6].outputValue);
    TEST_ASSERT_EQUAL_UINT16(0, cfg.vtxPowerMap[7].outputValue);
}

void test_default_power_map_labels() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_EQUAL_STRING("Off", cfg.vtxPowerMap[0].outputLabel);
    TEST_ASSERT_EQUAL_STRING("25",  cfg.vtxPowerMap[1].outputLabel);
    TEST_ASSERT_EQUAL_STRING("100", cfg.vtxPowerMap[3].outputLabel);
}

void test_json_roundtrip_power_map() {
    VtxConfig original;
    original.loadDefaults();
    original.vtxPowerMap[4].outputValue = 7;
    strncpy(original.vtxPowerMap[4].outputLabel, "500mW",
            sizeof(original.vtxPowerMap[4].outputLabel));

    JsonDocument doc;
    TEST_ASSERT_TRUE(original.toJson(doc));

    VtxConfig restored;
    restored.loadDefaults();
    TEST_ASSERT_TRUE(restored.fromJson(doc));

    TEST_ASSERT_EQUAL_UINT16(7, restored.vtxPowerMap[4].outputValue);
    TEST_ASSERT_EQUAL_STRING("500mW", restored.vtxPowerMap[4].outputLabel);
    TEST_ASSERT_EQUAL_UINT16(0, restored.vtxPowerMap[0].outputValue);
    TEST_ASSERT_EQUAL_STRING("Off", restored.vtxPowerMap[0].outputLabel);
    TEST_ASSERT_EQUAL_UINT16(2,     restored.vtxPowerMap[3].outputValue);
    TEST_ASSERT_EQUAL_STRING("100", restored.vtxPowerMap[3].outputLabel);
    TEST_ASSERT_EQUAL_UINT16(0,     restored.vtxPowerMap[7].outputValue);
    TEST_ASSERT_EQUAL_STRING("",    restored.vtxPowerMap[7].outputLabel);
}

void test_fromJson_truncated_power_map_zeroes_missing_entries() {
    // Simulate a config JSON with only 3 vtxPowerMap entries
    // (e.g. from a firmware downgrade or partial write)
    JsonDocument doc;
    VtxConfig cfg;
    cfg.loadDefaults();
    cfg.toJson(doc);

    // Trim the vtxPowerMap array in the doc to 3 entries
    JsonArray pmap = doc["vtxPowerMap"].as<JsonArray>();
    while (pmap.size() > 3) {
        pmap.remove(pmap.size() - 1);
    }

    VtxConfig restored;
    restored.loadDefaults();
    TEST_ASSERT_TRUE(restored.fromJson(doc));

    // First 3 entries come from the truncated JSON
    TEST_ASSERT_EQUAL_UINT16(0, restored.vtxPowerMap[0].outputValue);
    TEST_ASSERT_EQUAL_STRING("Off", restored.vtxPowerMap[0].outputLabel);
    // Entries 3–7 must be zeroed (not stale defaults) because memset clears
    // the whole array before the partial deserialization
    TEST_ASSERT_EQUAL_UINT16(0, restored.vtxPowerMap[3].outputValue);
    TEST_ASSERT_EQUAL_STRING("", restored.vtxPowerMap[3].outputLabel);
    TEST_ASSERT_EQUAL_UINT16(0, restored.vtxPowerMap[7].outputValue);
    TEST_ASSERT_EQUAL_STRING("", restored.vtxPowerMap[7].outputLabel);
}

void test_fromJson_rejects_unknown_protocol() {
    VtxConfig cfg;
    cfg.loadDefaults();
    JsonDocument doc;
    doc["protocol"] = "msp";
    cfg.fromJson(doc);
    TEST_ASSERT_EQUAL_STRING("smartaudio", cfg.protocol);
    doc["protocol"] = "tramp";
    cfg.fromJson(doc);
    TEST_ASSERT_EQUAL_STRING("tramp", cfg.protocol);
}

void test_default_receiver_is_auto() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_EQUAL_STRING("auto", cfg.receiver);
}

void test_fromJson_receiver_known_and_unknown() {
    VtxConfig cfg;
    cfg.loadDefaults();
    JsonDocument doc;
    doc["receiver"] = "satellite";
    cfg.fromJson(doc);
    TEST_ASSERT_EQUAL_STRING("satellite", cfg.receiver);
    doc["receiver"] = "srxl1";  // unknown: keep the old one
    cfg.fromJson(doc);
    TEST_ASSERT_EQUAL_STRING("satellite", cfg.receiver);
}

void test_json_roundtrip_receiver() {
    VtxConfig cfg;
    cfg.loadDefaults();
    strcpy(cfg.receiver, "srxl2");
    JsonDocument doc;
    cfg.toJson(doc);
    VtxConfig restored;
    restored.loadDefaults();
    restored.fromJson(doc);
    TEST_ASSERT_EQUAL_STRING("srxl2", restored.receiver);
}

void test_fromJson_freq_table_range() {
    VtxConfig cfg;
    cfg.loadDefaults();
    JsonDocument doc;
    JsonArray bands = doc["freqTable"].to<JsonArray>();
    JsonArray f = bands.add<JsonArray>();
    f.add(0);       // empty slot: allowed
    f.add(4000);    // out of range: keep old value
    f.add(5999);    // max: allowed
    cfg.fromJson(doc);
    TEST_ASSERT_EQUAL_UINT16(0,    cfg.freqTable[0][0]);
    TEST_ASSERT_EQUAL_UINT16(5760, cfg.freqTable[0][1]);
    TEST_ASSERT_EQUAL_UINT16(5999, cfg.freqTable[0][2]);
}

void test_power_mw_from_label() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_EQUAL_UINT16(0,   cfg.powerMw(0));   // "Off"
    TEST_ASSERT_EQUAL_UINT16(25,  cfg.powerMw(1));
    TEST_ASSERT_EQUAL_UINT16(200, cfg.powerMw(5));
    TEST_ASSERT_EQUAL_UINT16(0,   cfg.powerMw(7));   // blank label
    TEST_ASSERT_EQUAL_UINT16(0,   cfg.powerMw(VTX_POWER_LEVELS));
    strcpy(cfg.vtxPowerMap[2].outputLabel, "350mW");
    TEST_ASSERT_EQUAL_UINT16(350, cfg.powerMw(2));
    strcpy(cfg.vtxPowerMap[2].outputLabel, "99999999");
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, cfg.powerMw(2));
}

void test_power_mw_units() {
    VtxConfig cfg;
    cfg.loadDefaults();
    const struct { const char* label; uint16_t mw; } cases[] = {
        {"1W", 1000}, {"1.2W", 1200}, {"0.5W", 500}, {"2.25 w", 2250},
        {"25 mW", 25}, {"600mw", 600}, {"12.5mW", 13}, {"99W", UINT16_MAX},
    };
    for (const auto& tc : cases) {
        strcpy(cfg.vtxPowerMap[1].outputLabel, tc.label);
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(tc.mw, cfg.powerMw(1), tc.label);
    }
}

static const char* const WIFI_KEYS[] = {
    "wifiMode", "wifiSsid", "wifiPass", "apSsid", "apPass", "apChannel",
};

static VtxConfig configWithWifi() {
    VtxConfig cfg;
    cfg.loadDefaults();
    strcpy(cfg.wifiMode, "client");
    strcpy(cfg.wifiSsid, "HomeNet");
    strcpy(cfg.wifiPass, "secret123");
    strcpy(cfg.apPass,   "appass99");
    return cfg;
}

void test_export_without_wifi_omits_wifi_keys() {
    const VtxConfig cfg = configWithWifi();
    JsonDocument doc;
    TEST_ASSERT_TRUE(cfg.toExportJson(doc, false));
    for (const char* key : WIFI_KEYS) {
        TEST_ASSERT_TRUE_MESSAGE(doc[key].isNull(), key);
    }
    TEST_ASSERT_TRUE(doc["freqTable"].is<JsonArray>());
    TEST_ASSERT_TRUE(doc["vtxPowerMap"].is<JsonArray>());
    TEST_ASSERT_EQUAL_STRING("smartaudio", doc["protocol"]);
}

void test_export_with_wifi_includes_wifi_keys() {
    const VtxConfig cfg = configWithWifi();
    JsonDocument doc;
    TEST_ASSERT_TRUE(cfg.toExportJson(doc, true));
    for (const char* key : WIFI_KEYS) {
        TEST_ASSERT_FALSE_MESSAGE(doc[key].isNull(), key);
    }
    TEST_ASSERT_EQUAL_STRING("secret123", doc["wifiPass"]);
}

void test_export_has_version() {
    const VtxConfig cfg = configWithWifi();
    JsonDocument doc;
    cfg.toExportJson(doc, false);
    TEST_ASSERT_EQUAL_UINT8(VtxConfig::EXPORT_VERSION, doc["version"].as<uint8_t>());
}

void test_export_without_wifi_keeps_target_wifi_on_load() {
    // A file exported without Wi-Fi must not touch the network setup of the
    // controller it is loaded onto
    const VtxConfig source = configWithWifi();
    JsonDocument doc;
    source.toExportJson(doc, false);

    VtxConfig target;
    target.loadDefaults();
    strcpy(target.wifiSsid, "OtherNet");
    strcpy(target.wifiPass, "otherpass");
    target.fromJson(doc);
    TEST_ASSERT_EQUAL_STRING("OtherNet",  target.wifiSsid);
    TEST_ASSERT_EQUAL_STRING("otherpass", target.wifiPass);
    TEST_ASSERT_EQUAL_STRING("ap",        target.wifiMode);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_default_config_band_in_range);
    RUN_TEST(test_default_config_channel_in_range);
    RUN_TEST(test_default_freq_table_raceband_ch1);
    RUN_TEST(test_json_roundtrip_band_channel);
    RUN_TEST(test_json_roundtrip_freq_table);
    RUN_TEST(test_json_roundtrip_wifi_credentials);
    RUN_TEST(test_default_ap_ssid_set);
    RUN_TEST(test_json_roundtrip_ap_settings);
    RUN_TEST(test_default_power_map_entry_count);
    RUN_TEST(test_default_power_map_labels);
    RUN_TEST(test_json_roundtrip_power_map);
    RUN_TEST(test_fromJson_truncated_power_map_zeroes_missing_entries);
    RUN_TEST(test_fromJson_rejects_unknown_protocol);
    RUN_TEST(test_default_receiver_is_auto);
    RUN_TEST(test_fromJson_receiver_known_and_unknown);
    RUN_TEST(test_json_roundtrip_receiver);
    RUN_TEST(test_fromJson_freq_table_range);
    RUN_TEST(test_power_mw_from_label);
    RUN_TEST(test_power_mw_units);
    RUN_TEST(test_export_without_wifi_omits_wifi_keys);
    RUN_TEST(test_export_with_wifi_includes_wifi_keys);
    RUN_TEST(test_export_has_version);
    RUN_TEST(test_export_without_wifi_keeps_target_wifi_on_load);
    RUN_TEST(test_wifi_auto_off_defaults_on);
    RUN_TEST(test_wifi_auto_off_roundtrip);
    RUN_TEST(test_wifi_auto_off_missing_or_invalid_keeps_value);
    RUN_TEST(test_export_keeps_wifi_auto_off_without_wifi);
    return UNITY_END();
}
