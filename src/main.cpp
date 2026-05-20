#include <Arduino.h>
#include "pins.h"
#include "vtx_state.h"
#include "Display.h"
#include "VtxConfig.h"
#include "ConfigStore.h"
#include "WiFiMgr.h"
#include "WebUI.h"
#include "Srxl2.h"
#include "SmartAudio.h"

Display     display;
VtxConfig   config;
ConfigStore store;
WiFiMgr     wifi;
WebUI       web_ui;
Srxl2       srxl2;
SmartAudio  smartaudio;

VtxState state = {};

static uint32_t last_display_update = 0;
static constexpr uint32_t DISPLAY_INTERVAL_MS = 500;
static constexpr uint32_t LINK_TIMEOUT_MS     = 3000;

void setup() {
    Serial.begin(115200);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, HIGH);

    display.begin();
    display.showMessage("Mounting FS...");

    store.begin();
    store.load(config);

    // Initialize runtime state from persisted config
    state.srxlBand      = config.band;
    state.srxlChannel   = config.channel;
    state.powerLevel    = config.powerLevel;
    state.activeFreqMhz = config.freqTable[config.band][config.channel];

    display.showMessage("Starting WiFi...", config.wifiSsid);
    const bool sta = wifi.begin(config.wifiSsid, config.wifiPass);

    char ip_line[32];
    snprintf(ip_line, sizeof(ip_line), "%s", wifi.localIp());
    display.showMessage(sta ? "WiFi OK" : "AP mode", ip_line);
    Serial.printf("IP: %s  mode: %s\n", wifi.localIp(), sta ? "STA" : "AP");
    delay(1500);

    web_ui.begin(&config, &store);

    srxl2.begin();
    smartaudio.begin();

    display.showStatus(state.srxlBand, state.srxlChannel,
                       state.activeFreqMhz, state.powerLevel,
                       state.vtxLinked, state.srxlActive);
}

void loop() {
    if (web_ui.restartPending()) {
        delay(300);
        ESP.restart();
    }

    VtxPacket pkt{};
    if (srxl2.poll(&pkt)) {
        state.srxlBand    = pkt.band;
        state.srxlChannel = pkt.channel;
        state.powerLevel  = pkt.power;
        state.pitMode     = pkt.pit;
        state.srxlActive  = true;
        state.srxlLastRxMs = millis();

        // Validate indices before table lookup
        const uint8_t b = pkt.band    < VTX_NUM_BANDS    ? pkt.band    : 0;
        const uint8_t c = pkt.channel < VTX_NUM_CHANNELS ? pkt.channel : 0;
        if (b != pkt.band || c != pkt.channel) {
            Serial.printf("[SRXL2] OOB packet: band=%u ch=%u — clamped to [%u][%u]\n",
                          pkt.band, pkt.channel, b, c);
        }
        const uint16_t freq = config.freqTable[b][c];
        state.activeFreqMhz = freq;

        const bool linked = smartaudio.setFrequency(freq);
        if (linked) {
            delay(50); // VTX needs time to apply frequency before accepting next command
            smartaudio.setPower(pkt.power);
            state.vtxLinked   = true;
            state.vtxLastRxMs = millis();
        }
    }

    const uint32_t now = millis();

    // Timeout flags
    if (state.srxlActive && now - state.srxlLastRxMs > LINK_TIMEOUT_MS)
        state.srxlActive = false;
    if (state.vtxLinked && (now - state.vtxLastRxMs > LINK_TIMEOUT_MS))
        state.vtxLinked = false;

    // Refresh OLED at a fixed rate
    if (now - last_display_update > DISPLAY_INTERVAL_MS) {
        last_display_update = now;
        display.showStatus(state.srxlBand, state.srxlChannel,
                           state.activeFreqMhz, state.powerLevel,
                           state.vtxLinked, state.srxlActive);
        // Blink LED when SRXL2 is active
        digitalWrite(PIN_LED, state.srxlActive ? LOW : HIGH);
    }
}
