#include <unity.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

static const char* bandName(uint8_t srxlBand) {
    switch (srxlBand) {
        case 0: return "FS";
        case 1: return "R ";
        case 2: return "E ";
        case 3: return "B ";
        case 4: return "A ";
        default: return "? ";
    }
}

// formatStatusLine is a simplified single-line helper for testing band/channel/freq
// formatting logic. It does not match the multi-line layout of Display::showStatus().
static void formatStatusLine(char* buf, size_t len,
                              const char* band, uint8_t ch,
                              uint16_t freqMhz, uint8_t pwr) {
    snprintf(buf, len, "%s%d %4uMHz P%d", band, ch + 1, freqMhz, pwr);
}

void test_band_name_fatshark() {
    TEST_ASSERT_EQUAL_STRING("FS", bandName(0));
}

void test_band_name_raceband() {
    TEST_ASSERT_EQUAL_STRING("R ", bandName(1));
}

void test_band_name_unknown() {
    TEST_ASSERT_EQUAL_STRING("? ", bandName(9));
}

void test_format_status_line() {
    char buf[32];
    formatStatusLine(buf, sizeof(buf), "R ", 0, 5658, 3);
    TEST_ASSERT_EQUAL_STRING("R 1 5658MHz P3", buf);
}

void test_format_status_channel_display() {
    char buf[32];
    formatStatusLine(buf, sizeof(buf), "A ", 7, 5725, 2);
    TEST_ASSERT_EQUAL_STRING("A 8 5725MHz P2", buf);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_band_name_fatshark);
    RUN_TEST(test_band_name_raceband);
    RUN_TEST(test_band_name_unknown);
    RUN_TEST(test_format_status_line);
    RUN_TEST(test_format_status_channel_display);
    return UNITY_END();
}
