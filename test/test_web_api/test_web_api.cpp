#include <unity.h>
#include <stdio.h>
#include <string.h>
#include <ArduinoJson.h>
#include "WebApi.h"

// tools/mock-server.js mirrors these rules; keep it in step when one changes.

static VtxConfig cfg;
static WebApi*   api;

static JsonDocument json(const char* text) {
    JsonDocument doc;
    deserializeJson(doc, text);
    return doc;
}

void setUp() {
    cfg.loadDefaults();
    api = new WebApi(cfg);
}

void tearDown() { delete api; }

// ── POST /api/vtx ────────────────────────────────────────────────────

void test_vtx_post_accepts_and_numbers_the_command() {
    WebApi::Result r = api->postVtx(json("{\"band\":2,\"channel\":5,\"powerLevel\":4}"));
    TEST_ASSERT_EQUAL(200, r.status);
    TEST_ASSERT_EQUAL_STRING("{\"ok\":true,\"seq\":1}", r.body);
    TEST_ASSERT_TRUE(r.save);
    TEST_ASSERT_FALSE(r.restart);
    TEST_ASSERT_TRUE(r.hasVtxCmd);
    TEST_ASSERT_EQUAL_UINT8(2, r.vtxCmd.band);
    TEST_ASSERT_EQUAL_UINT8(5, r.vtxCmd.channel);
    TEST_ASSERT_EQUAL_UINT8(4, r.vtxCmd.powerLevel);
    TEST_ASSERT_EQUAL_UINT16(1, r.vtxCmd.seq);
    TEST_ASSERT_EQUAL_UINT8(2, cfg.band);
    TEST_ASSERT_EQUAL_UINT8(5, cfg.channel);
    TEST_ASSERT_EQUAL_UINT8(4, cfg.powerLevel);
}

void test_vtx_post_seq_counts_up() {
    api->postVtx(json("{}"));
    WebApi::Result r = api->postVtx(json("{}"));
    TEST_ASSERT_EQUAL_UINT16(2, r.vtxCmd.seq);
}

void test_vtx_post_seq_skips_zero_on_wrap() {
    for (uint32_t i = 0; i < 0xFFFF; i++) api->postVtx(json("{}"));
    WebApi::Result r = api->postVtx(json("{}"));
    TEST_ASSERT_EQUAL_UINT16(1, r.vtxCmd.seq);
}

void test_vtx_post_missing_fields_keep_saved_values() {
    cfg.band = 3; cfg.channel = 6; cfg.powerLevel = 2;
    WebApi::Result r = api->postVtx(json("{\"channel\":1}"));
    TEST_ASSERT_EQUAL(200, r.status);
    TEST_ASSERT_EQUAL_UINT8(3, r.vtxCmd.band);
    TEST_ASSERT_EQUAL_UINT8(1, r.vtxCmd.channel);
    TEST_ASSERT_EQUAL_UINT8(2, r.vtxCmd.powerLevel);
}

static void assertRejected(const char* body, const char* error) {
    const uint8_t band = cfg.band;
    WebApi::Result r = api->postVtx(json(body));
    TEST_ASSERT_EQUAL(400, r.status);
    TEST_ASSERT_EQUAL_STRING(error, r.body);
    TEST_ASSERT_FALSE(r.save);
    TEST_ASSERT_FALSE(r.hasVtxCmd);
    TEST_ASSERT_EQUAL_UINT8(band, cfg.band);
}

void test_vtx_post_rejects_out_of_range() {
    assertRejected("{\"band\":5}", "{\"error\":\"out of range\"}");
    assertRejected("{\"channel\":8}", "{\"error\":\"out of range\"}");
}

void test_vtx_post_power_limit_is_web_max() {
    char body[32];
    snprintf(body, sizeof(body), "{\"powerLevel\":%u}", WEB_MAX_POWER_LEVEL + 1);
    assertRejected(body, "{\"error\":\"out of range\"}");
    snprintf(body, sizeof(body), "{\"powerLevel\":%u}", WEB_MAX_POWER_LEVEL);
    TEST_ASSERT_EQUAL(200, api->postVtx(json(body)).status);
}

void test_vtx_post_rejects_empty_table_slot() {
    cfg.freqTable[4][2] = 0;
    assertRejected("{\"band\":4,\"channel\":2}", "{\"error\":\"no frequency set for this channel\"}");
}

// ── POST /api/config ─────────────────────────────────────────────────

void test_config_post_saves_without_restart() {
    WebApi::Result r = api->postConfig(json("{\"apChannel\":6}"));
    TEST_ASSERT_EQUAL(200, r.status);
    TEST_ASSERT_EQUAL_STRING("{\"ok\":true}", r.body);
    TEST_ASSERT_TRUE(r.save);
    TEST_ASSERT_FALSE(r.restart);
    TEST_ASSERT_FALSE(r.hasVtxCmd);
    TEST_ASSERT_EQUAL_UINT8(6, cfg.apChannel);
}

void test_config_post_restarts_when_asked() {
    WebApi::Result r = api->postConfig(json("{\"restart\":true}"));
    TEST_ASSERT_TRUE(r.restart);
    TEST_ASSERT_EQUAL_STRING("{\"ok\":true,\"restart\":true}", r.body);
}

void test_config_post_restarts_on_protocol_change() {
    TEST_ASSERT_TRUE(api->postConfig(json("{\"protocol\":\"tramp\"}")).restart);
}

void test_config_post_restarts_on_receiver_change() {
    TEST_ASSERT_TRUE(api->postConfig(json("{\"receiver\":\"satellite\"}")).restart);
}

void test_config_post_same_protocol_does_not_restart() {
    char body[48];
    snprintf(body, sizeof(body), "{\"protocol\":\"%s\"}", cfg.protocol);
    TEST_ASSERT_FALSE(api->postConfig(json(body)).restart);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_vtx_post_accepts_and_numbers_the_command);
    RUN_TEST(test_vtx_post_seq_counts_up);
    RUN_TEST(test_vtx_post_seq_skips_zero_on_wrap);
    RUN_TEST(test_vtx_post_missing_fields_keep_saved_values);
    RUN_TEST(test_vtx_post_rejects_out_of_range);
    RUN_TEST(test_vtx_post_power_limit_is_web_max);
    RUN_TEST(test_vtx_post_rejects_empty_table_slot);
    RUN_TEST(test_config_post_saves_without_restart);
    RUN_TEST(test_config_post_restarts_when_asked);
    RUN_TEST(test_config_post_restarts_on_protocol_change);
    RUN_TEST(test_config_post_restarts_on_receiver_change);
    RUN_TEST(test_config_post_same_protocol_does_not_restart);
    return UNITY_END();
}
