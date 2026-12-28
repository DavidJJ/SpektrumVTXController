#include "Display.h"
#include <U8g2lib.h>
#include <Wire.h>
#include "pins.h"
#include <stdio.h>

// R0 = the panel's native orientation; use U8G2_R2 to turn it 180°
static U8G2_SSD1306_72X40_ER_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE,
                                             PIN_OLED_SCL, PIN_OLED_SDA);

void Display::begin() {
    u8g2.begin();
    u8g2.setContrast(255);
    u8g2.setBusClock(400000);
}

void Display::off() {
    if (_asleep) return;
    u8g2.setPowerSave(1);
    _asleep = true;
}

void Display::wake() {
    if (!_asleep) return;
    u8g2.setPowerSave(0);
    _asleep = false;
}

void Display::showStatus(const VtxShown& vtx, bool vtxLinked, const char* rxName,
                         bool rxActive, bool wifiOn) {
    char line1[24], line2[24], line3[24];
    // Dashes until the VTX has answered: never show the request as if it were real
    if (!vtx.valid) {
        snprintf(line1, sizeof(line1), "--  ----MHz");
    } else if (vtx.band == VTX_NO_CHANNEL) {
        snprintf(line1, sizeof(line1), "--  %4uMHz", vtx.freqMhz);
    } else {
        snprintf(line1, sizeof(line1), "%s%d  %4uMHz",
                 Display::bandName(vtx.band), vtx.channel + 1, vtx.freqMhz);
    }
    char power[4];
    if (!vtx.valid)               snprintf(power, sizeof(power), "-");
    else if (vtx.powerLevel >= VTX_POWER_LEVELS) snprintf(power, sizeof(power), "?");  // value not in the power map
    else                          snprintf(power, sizeof(power), "%u", vtx.powerLevel);
    snprintf(line2, sizeof(line2), "P:%s %s%s", power, vtxLinked ? "VTX:OK" : "VTX:--",
             vtx.valid && vtx.pitMode ? " PIT" : "");
    // Up to 14 characters ("SRXL2:OK W:OFF"): the most 5 px glyphs that fit in 72 px
    snprintf(line3, sizeof(line3), "%s:%s W:%s", rxName, rxActive ? "OK" : "--",
             wifiOn ? "ON" : "OFF");

    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x7_tr);
    u8g2.drawStr(0, 8, line1);
    u8g2.drawStr(0, 20, line2);
    u8g2.drawStr(0, 32, line3);
    u8g2.sendBuffer();
    wake();
}

void Display::showWifiInfo(const char* ssid, const char* ip) {
    char l1[16], l2[16];
    snprintf(l1, sizeof(l1), "%s", ssid);
    snprintf(l2, sizeof(l2), "%s", ip);
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x7_tr);
    u8g2.drawStr(0, 8,  l1);
    u8g2.drawStr(0, 20, l2);
    u8g2.sendBuffer();
    wake();
}

void Display::showMessage(const char* line1, const char* line2) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x7_tr);
    u8g2.drawStr(0, 12, line1);
    if (line2) u8g2.drawStr(0, 26, line2);
    u8g2.sendBuffer();
    wake();
}

const char* Display::bandName(uint8_t srxlBand) {
    switch (srxlBand) {
        case 0: return "FS";
        case 1: return "R ";
        case 2: return "E ";
        case 3: return "B ";
        case 4: return "A ";
        default: return "? ";
    }
}
