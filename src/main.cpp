#include <Arduino.h>
#include <string.h>
#include "pins.h"
#include "vtx_state.h"
#include "Display.h"
#include "VtxConfig.h"
#include "ConfigStore.h"
#include "WiFiMgr.h"
#include "WebUI.h"
#include "Srxl2.h"
#include "VtxProtocol.h"
#include "SmartAudio.h"
#include "IrcTramp.h"
#include "OpenVtx.h"
#include "HdZero.h"

Display     display;
VtxConfig   config;
ConfigStore store;
WiFiMgr     wifi;
WebUI       web_ui;
Srxl2       srxl2;

static SmartAudio saDriver;
static IrcTramp   trampDriver(config);
static OpenVtx    openVtxDriver;
static HdZero     hdZeroDriver;

static VtxProtocol* vtx = &saDriver;

VtxState state = {};

static uint32_t last_display_update = 0;
static constexpr uint32_t DISPLAY_INTERVAL_MS  = 500;
static constexpr uint32_t LINK_TIMEOUT_MS      = 3000;
static constexpr uint32_t BOOT_WIFI_DISPLAY_MS = 10000;
static constexpr uint32_t BUTTON_DEBOUNCE_MS   = 50;

enum DisplayMode { MODE_WIFI, MODE_VTX };
static DisplayMode displayMode   = MODE_WIFI;
static uint32_t    bootWifiEndMs = 0;
static bool        lastBtnState  = true;
static uint32_t    lastBtnChange = 0;

static void applySettings(VtxState& s, const VtxStatus& v) {
    s.vtxSettingsValid   = true;
    s.vtxProtocolVersion = v.protocolVersion;
    s.vtxFreqMhz         = v.freqMhz;
    s.vtxPowerIndex      = v.powerIndex;
    s.vtxPowerDbm        = v.powerDbm;
    s.pitMode            = v.pitMode;
}

void setup() {
    Serial.begin(115200);
    delay(2000); // let USB-CDC re-enumerate before printing
    pinMode(PIN_LED,    OUTPUT);
    pinMode(PIN_BUTTON, INPUT);
    digitalWrite(PIN_LED, HIGH);

    display.begin();
    display.showMessage("Mounting FS...");

    store.begin();
    store.load(config);

    if      (strcmp(config.protocol, "tramp")   == 0) vtx = &trampDriver;
    else if (strcmp(config.protocol, "openvtx") == 0) vtx = &openVtxDriver;
    else if (strcmp(config.protocol, "hdzero")  == 0) vtx = &hdZeroDriver;

    state.srxlBand      = config.band;
    state.srxlChannel   = config.channel;
    state.powerLevel    = config.powerLevel;
    state.activeFreqMhz = config.freqTable[config.band][config.channel];

    log_i("display ok, starting wifi");
    display.showMessage("Starting WiFi...", config.wifiSsid);
    const bool forceAp = (strcmp(config.wifiMode, "client") != 0);
    const bool sta = wifi.begin(config.wifiSsid, config.wifiPass,
                                config.apSsid,   config.apPass, config.apChannel,
                                forceAp);

    log_i("IP: %s  mode: %s", wifi.localIp(), sta ? "STA" : "AP");
    display.showWifiInfo(wifi.ssid(), wifi.localIp());

    log_i("web_ui begin");
    web_ui.begin(&config, &store, &state);

    log_i("srxl2 begin");
    srxl2.begin();
    log_i("srxl2 begin done");
    log_i("vtx begin");
    vtx->begin();
    log_i("vtx begin done");

    while (!state.vtxSettingsValid){
        //loop until vtxSettings are valid.
        VtxStatus vs{};
        if (vtx->getSettings(vs)) {
            applySettings(state, vs);
            state.vtxLastRxMs = millis();
        } else {
            //wait a quarter second between attempts.
            delay(250);
        }
    }

    state.vtxLinked = state.vtxSettingsValid &&
                      (millis() - state.vtxLastRxMs <= LINK_TIMEOUT_MS);
    bootWifiEndMs = millis() + BOOT_WIFI_DISPLAY_MS;
}

void loop() {
    if (web_ui.restartPending()) {
        delay(300);
        ESP.restart();
    }

    VtxPacket pkt{};
    const bool gotVtx = srxl2.poll(&pkt);
    if (srxl2.telemPending()) {
        srxl2.sendTelemetry(state.srxlBand, state.srxlChannel,
                            state.pitMode ? 1 : 0, state.powerLevel, 0);
    }
    if (gotVtx) {
        state.srxlBand     = pkt.band;
        state.srxlChannel  = pkt.channel;
        state.powerLevel   = pkt.power;
        state.pitMode      = pkt.pit;
        state.srxlActive   = true;
        state.srxlLastRxMs = millis();

        const uint8_t b = pkt.band    < VTX_NUM_BANDS    ? pkt.band    : 0;
        const uint8_t c = pkt.channel < VTX_NUM_CHANNELS ? pkt.channel : 0;
        if (b != pkt.band || c != pkt.channel) {
            Serial.printf("[SRXL2] OOB packet: band=%u ch=%u — clamped to [%u][%u]\n",
                          pkt.band, pkt.channel, b, c);
        }
        const uint16_t freq = config.freqTable[b][c];
        state.activeFreqMhz = freq;

        VtxStatus vs{};
        if (vtx->setFrequency(freq, vs)) {
            applySettings(state, vs);
            delay(50);
            const uint8_t saIdx = (pkt.power < VTX_POWER_LEVELS)
                                  ? static_cast<uint8_t>(
                                        config.vtxPowerMap[pkt.power].outputValue > 255u
                                        ? 255u
                                        : config.vtxPowerMap[pkt.power].outputValue)
                                  : 0;
            if (vtx->setPower(saIdx, vs)) {
                applySettings(state, vs);
                state.vtxLastRxMs = millis();
            }
            if (vtx->setPitMode(pkt.pit, vs)) {
                applySettings(state, vs);
            }
        }
    }

    VtxCmd webCmd{};
    if (web_ui.pollVtxCmd(webCmd)) {
        const uint8_t b = webCmd.band    < VTX_NUM_BANDS    ? webCmd.band    : 0;
        const uint8_t c = webCmd.channel < VTX_NUM_CHANNELS ? webCmd.channel : 0;
        const uint16_t freq = config.freqTable[b][c];
        state.srxlBand      = b;
        state.srxlChannel   = c;
        state.powerLevel    = webCmd.powerLevel;
        state.activeFreqMhz = freq;
        VtxStatus vs{};
        if (vtx->setChannel(b, c, vs)) {
            applySettings(state, vs);
            delay(50);
            const uint8_t saIdx = (webCmd.powerLevel < VTX_POWER_LEVELS)
                                  ? static_cast<uint8_t>(
                                        config.vtxPowerMap[webCmd.powerLevel].outputValue > 255u
                                        ? 255u
                                        : config.vtxPowerMap[webCmd.powerLevel].outputValue)
                                  : 0;
            if (vtx->setPower(saIdx, vs)) {
                applySettings(state, vs);
                state.vtxLastRxMs = millis();
            }
        }
    }

    const uint32_t now = millis();

    const bool btnState = (digitalRead(PIN_BUTTON) == HIGH);
    if (btnState != lastBtnState && (now - lastBtnChange) > BUTTON_DEBOUNCE_MS) {
        lastBtnChange = now;
        lastBtnState  = btnState;
        if (!btnState) {
            displayMode   = (displayMode == MODE_VTX) ? MODE_WIFI : MODE_VTX;
            bootWifiEndMs = 0;
        }
    }

    if (bootWifiEndMs && now >= bootWifiEndMs) {
        displayMode   = MODE_VTX;
        bootWifiEndMs = 0;
    }

    if (state.srxlActive && now - state.srxlLastRxMs > LINK_TIMEOUT_MS)
        state.srxlActive = false;

    state.vtxLinked = state.vtxSettingsValid &&
                      (now - state.vtxLastRxMs <= LINK_TIMEOUT_MS);

    if (now - last_display_update > DISPLAY_INTERVAL_MS) {
        last_display_update = now;
        if (displayMode == MODE_WIFI) {
            display.showWifiInfo(wifi.ssid(), wifi.localIp());
        } else {
            display.showStatus(state.srxlBand, state.srxlChannel,
                               state.activeFreqMhz, state.powerLevel,
                               state.vtxLinked, state.srxlActive);
        }
        digitalWrite(PIN_LED, state.srxlActive ? LOW : HIGH);
    }

    static VtxState last_pushed = {};
    if (memcmp(&state, &last_pushed, sizeof(VtxState)) != 0) {
        web_ui.pushState(state);
        last_pushed = state;
    }
}
