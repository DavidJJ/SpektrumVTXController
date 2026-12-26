#include <unity.h>
#include <string.h>
#include "Hostname.h"

static char out[HOSTNAME_MAX_LEN + 1];

static const char* host(const char* ssid) {
    memset(out, 'x', sizeof(out));  // catch a missing terminator
    hostnameFromSsid(ssid, out);
    return out;
}

void setUp() {}
void tearDown() {}

void test_default_ssid() {
    TEST_ASSERT_EQUAL_STRING("srxl-vtx-ctrl", host("SRXL-VTX-CTRL"));
}

void test_lowercases_and_hyphenates_separators() {
    TEST_ASSERT_EQUAL_STRING("my-quad-2", host("My Quad #2"));
}

void test_collapses_runs_of_separators() {
    TEST_ASSERT_EQUAL_STRING("a-b", host("a -_. b"));
}

void test_drops_leading_and_trailing_separators() {
    TEST_ASSERT_EQUAL_STRING("quad", host("  --Quad!! "));
}

void test_non_ascii_bytes_are_separators() {
    TEST_ASSERT_EQUAL_STRING("caf-5in", host("Caf\xC3\xA9 5in"));
}

void test_nothing_usable_falls_back_to_default() {
    TEST_ASSERT_EQUAL_STRING(HOSTNAME_DEFAULT, host(""));
    TEST_ASSERT_EQUAL_STRING(HOSTNAME_DEFAULT, host("!!! ---"));
    TEST_ASSERT_EQUAL_STRING(HOSTNAME_DEFAULT, host(nullptr));
}

void test_cut_to_63_characters() {
    char ssid[101];
    memset(ssid, 'a', 100);
    ssid[100] = '\0';
    TEST_ASSERT_EQUAL_size_t(63, strlen(host(ssid)));
}

void test_cut_never_ends_in_hyphen() {
    // 62 letters then a separator: the hyphen would be character 63
    char ssid[70];
    memset(ssid, 'a', 62);
    strcpy(ssid + 62, " b");
    const char* h = host(ssid);
    TEST_ASSERT_EQUAL_size_t(62, strlen(h));
    TEST_ASSERT_NOT_EQUAL('-', h[strlen(h) - 1]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_default_ssid);
    RUN_TEST(test_lowercases_and_hyphenates_separators);
    RUN_TEST(test_collapses_runs_of_separators);
    RUN_TEST(test_drops_leading_and_trailing_separators);
    RUN_TEST(test_non_ascii_bytes_are_separators);
    RUN_TEST(test_nothing_usable_falls_back_to_default);
    RUN_TEST(test_cut_to_63_characters);
    RUN_TEST(test_cut_never_ends_in_hyphen);
    return UNITY_END();
}
