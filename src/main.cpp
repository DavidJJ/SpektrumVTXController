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
WebUI       webUI;
Srxl2       srxl2;
SmartAudio  smartaudio;

VtxState state = {};

static uint32_t lastDisplayUpdate = 0;
static const uint32_t DISPLAY_INTERVAL_MS = 500;
static const uint32_t LINK_TIMEOUT_MS     = 3000;

void setup() {
    Serial.begin(115200);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, HIGH);

    display.begin();
    display.showMessage("Mounting FS...");

    store.begin();
    store.load(config);

    // Initialise runtime state from persisted config
    state.srxlBand      = config.band;
    state.srxlChannel   = config.channel;
    state.powerLevel    = config.powerLevel;
    state.activeFreqMhz = config.freqTable[config.band][config.channel];

    display.showMessage("Starting WiFi...", config.wifiSsid);
    bool sta = wifi.begin(config.wifiSsid, config.wifiPass);

    char ipLine[32];
    snprintf(ipLine, sizeof(ipLine), "%s", wifi.localIp());
    display.showMessage(sta ? "WiFi OK" : "AP mode", ipLine);
    Serial.printf("IP: %s  mode: %s\n", wifi.localIp(), sta ? "STA" : "AP");
    delay(1500);

    webUI.begin(&config, &store);

    srxl2.begin();
    smartaudio.begin();

    display.showStatus(state.srxlBand, state.srxlChannel,
                       state.activeFreqMhz, state.powerLevel,
                       state.vtxLinked, state.srxlActive);
}

void loop() {
    if (webUI.restartPending()) {
        delay(300);
        ESP.restart();
    }

    VtxPacket pkt;
    if (srxl2.poll(&pkt)) {
        state.srxlBand    = pkt.band;
        state.srxlChannel = pkt.channel;
        state.powerLevel  = pkt.power;
        state.pitMode     = pkt.pit;
        state.srxlActive  = true;
        state.srxlLastRxMs = millis();

        // Validate indices before table lookup
        uint8_t b = pkt.band    < VTX_NUM_BANDS    ? pkt.band    : 0;
        uint8_t c = pkt.channel < VTX_NUM_CHANNELS ? pkt.channel : 0;
        if (b != pkt.band || c != pkt.channel) {
            Serial.printf("[SRXL2] OOB packet: band=%u ch=%u — clamped to [%u][%u]\n",
                          pkt.band, pkt.channel, b, c);
        }
        uint16_t freq = config.freqTable[b][c];
        state.activeFreqMhz = freq;

        bool linked = smartaudio.setFrequency(freq);
        if (linked) {
            delay(50); // VTX needs time to apply frequency before accepting next command
            smartaudio.setPower(pkt.power);
            state.vtxLinked   = true;
            state.vtxLastRxMs = millis();
        }
    }

    uint32_t now = millis();

    // Timeout flags
    if (state.srxlActive && (now - state.srxlLastRxMs > LINK_TIMEOUT_MS))
        state.srxlActive = false;
    if (state.vtxLinked && (now - state.vtxLastRxMs > LINK_TIMEOUT_MS))
        state.vtxLinked = false;

    // Refresh OLED at a fixed rate
    if (now - lastDisplayUpdate > DISPLAY_INTERVAL_MS) {
        lastDisplayUpdate = now;
        display.showStatus(state.srxlBand, state.srxlChannel,
                           state.activeFreqMhz, state.powerLevel,
                           state.vtxLinked, state.srxlActive);
        // Blink LED when SRXL2 is active
        digitalWrite(PIN_LED, state.srxlActive ? LOW : HIGH);
    }
}
