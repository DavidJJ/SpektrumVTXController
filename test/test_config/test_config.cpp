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

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_default_config_band_in_range);
    RUN_TEST(test_default_config_channel_in_range);
    RUN_TEST(test_default_freq_table_raceband_ch1);
    RUN_TEST(test_json_roundtrip_band_channel);
    RUN_TEST(test_json_roundtrip_freq_table);
    RUN_TEST(test_json_roundtrip_wifi_credentials);
    return UNITY_END();
}
