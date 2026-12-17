#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <sys/reent.h>
#include "esp_log.h"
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
#include "VtxController.h"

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

static VtxProtocol*  vtx = &saDriver;
static VtxController vtxCtl(config);

VtxState state = {};

static uint32_t last_display_update = 0;
static constexpr uint32_t DISPLAY_INTERVAL_MS  = 500;
static constexpr uint32_t BOOT_WIFI_DISPLAY_MS = 10000;
static constexpr uint32_t BUTTON_DEBOUNCE_MS   = 50;

enum DisplayMode { MODE_WIFI, MODE_VTX };
static DisplayMode displayMode   = MODE_WIFI;
static uint32_t    bootWifiEndMs = 0;
static bool        lastBtnState  = true;
static uint32_t    lastBtnChange = 0;

// printf and ESP-IDF's own component logs default to the UART0 console, and
// UART0 is the SRXL2 wire once Srxl2 claims it. Send both to USB, like Serial
// and log_x. The global default covers tasks created after this (Wi-Fi);
// esp_log_set_vprintf covers IDF logs from tasks that already exist.
static int usbWrite(void*, const char* buf, int len) {
    return static_cast<int>(Serial.write(reinterpret_cast<const uint8_t*>(buf), len));
}

static int usbVprintf(const char* fmt, va_list args) {
    char buf[256];
    const int n = vsnprintf(buf, sizeof(buf), fmt, args);
    if (n > 0) usbWrite(nullptr, buf, n < static_cast<int>(sizeof(buf)) ? n : sizeof(buf) - 1);
    return n;
}

static void routeConsoleToUsb() {
    FILE* usb = funopen(nullptr, nullptr, usbWrite, nullptr, nullptr);
    if (!usb) return;
    setvbuf(usb, nullptr, _IOLBF, 128);
    _GLOBAL_REENT->_stdout = usb;
    stdout = usb;
    esp_log_set_vprintf(usbVprintf);
}

// Copies what the VTX last reported into the shared state shown on the OLED/web UI.
static void updateVtxState(uint32_t now) {
    state.vtxLinked = vtxCtl.linked(now);
    const VtxController::Request& req = vtxCtl.request();
    const uint8_t sync = static_cast<uint8_t>(vtxCtl.sync());
    if (sync != state.vtxSync) {
        static const char* const SYNC_NAMES[] = {"none", "pending", "confirmed", "failed"};
        log_i("[vtx] sync %s -> %s (req %u MHz / power %u, vtx %u MHz / power %u)",
              SYNC_NAMES[state.vtxSync & 3], SYNC_NAMES[sync & 3],
              req.freqMhz, req.powerValue, vtxCtl.status().freqMhz, vtxCtl.status().powerValue);
    }
    state.vtxSync       = sync;
    state.reqFreqMhz    = req.hasFreq ? req.freqMhz : 0;
    state.reqBand       = req.band;
    state.reqChannel    = req.channel;
    state.reqPowerValue = req.powerValue;
    state.reqHasPower   = req.hasPower;
    if (!vtxCtl.hasStatus()) return;
    const VtxStatus& v = vtxCtl.status();
    state.vtxSettingsValid   = true;
    state.vtxProtocolVersion = v.protocolVersion;
    state.vtxFreqMhz         = v.freqMhz;
    state.vtxBand            = v.band;
    state.vtxChannel         = v.channel;
    state.vtxPowerValue      = v.powerValue;
    state.vtxPowerLevel      = vtxCtl.powerLevelFor(v.powerValue);
    state.vtxPowerDbm        = v.powerDbm;
    state.vtxPitMode         = v.pitMode;
    state.pitMode            = v.pitMode;
}

void setup() {
    Serial.begin(115200);
    Serial.setDebugOutput(true); // log_x to USB only, never UART0 (the SRXL2 wire)
    routeConsoleToUsb();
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
    state.vtxPowerLevel = VtxController::NO_POWER_LEVEL;
    strncpy(state.vtxProtocol, config.protocol, sizeof(state.vtxProtocol) - 1);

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
    // The controller finds the VTX from loop(); a missing or silent VTX no
    // longer stops SRXL2, the display, or web UI restarts from running.
    log_i("vtx begin (%s)", config.protocol);
    vtxCtl.begin(vtx);

    bootWifiEndMs = millis() + BOOT_WIFI_DISPLAY_MS;
}

void loop() {
    if (web_ui.restartPending()) {
        delay(300);
        ESP.restart();
    }

    // The SRXL2 task answers the receiver on its own; loop() only picks up
    // VTX commands and publishes the values it reports in telemetry
    VtxPacket pkt{};
    const bool gotVtx = srxl2.takeVtxCommand(pkt);
    // The receiver repeats the same VTX frame continuously. Only a *change*
    // from the transmitter is a new request; acting on every repeat would
    // undo a web-UI change within milliseconds.
    static VtxPacket lastSrxl{};
    static bool      haveSrxl = false;
    const bool srxlChanged = gotVtx &&
        (!haveSrxl || pkt.band != lastSrxl.band || pkt.channel != lastSrxl.channel ||
         pkt.power != lastSrxl.power || pkt.pit != lastSrxl.pit);
    // The receiver only sends VTX frames for a few seconds after a change, so
    // "SRXL active" is the link itself (frames within the last 50ms)
    state.srxlActive = srxl2.linked();
    if (srxlChanged) {
        lastSrxl = pkt;
        haveSrxl = true;
        log_i("[SRXL2] band=%u ch=%u power=%u pit=%u", pkt.band, pkt.channel, pkt.power, pkt.pit);
        if (vtxCtl.requestChannel(pkt.band, pkt.channel)) {
            state.srxlBand      = pkt.band;
            state.srxlChannel   = pkt.channel;
            state.activeFreqMhz = config.freqTable[pkt.band][pkt.channel];
        } else {
            Serial.printf("[SRXL2] band=%u ch=%u ignored (out of range or empty table slot)\n",
                          pkt.band, pkt.channel);
        }
        if (vtxCtl.requestPowerLevel(pkt.power)) state.powerLevel = pkt.power;
        vtxCtl.requestPitMode(pkt.pit);
    }

    VtxCmd webCmd{};
    if (web_ui.pollVtxCmd(webCmd)) {
        // WebUI already range-checked band/channel/power
        log_i("[web] band=%u ch=%u (%u MHz) power=%u -> value %u", webCmd.band, webCmd.channel,
              config.freqTable[webCmd.band][webCmd.channel], webCmd.powerLevel,
              config.vtxPowerMap[webCmd.powerLevel].outputValue);
        vtxCtl.requestChannel(webCmd.band, webCmd.channel);
        vtxCtl.requestPowerLevel(webCmd.powerLevel);
        state.reqSeq        = webCmd.seq;
        state.srxlBand      = webCmd.band;
        state.srxlChannel   = webCmd.channel;
        state.powerLevel    = webCmd.powerLevel;
        state.activeFreqMhz = config.freqTable[webCmd.band][webCmd.channel];
    }

    const uint32_t now = millis();
    vtxCtl.tick(now);
    updateVtxState(now);
    VtxTelemetry telem;
    telem.band    = state.srxlBand;
    telem.channel = state.srxlChannel;
    telem.pit     = state.pitMode ? 1 : 0;
    telem.power   = state.powerLevel;
    telem.powerMw = config.powerMw(state.powerLevel);
    srxl2.setTelemetry(telem);
    srxl2.printDebug();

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
