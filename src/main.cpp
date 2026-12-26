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
#include "ButtonGesture.h"
#include "WifiPolicy.h"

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
static constexpr uint32_t MESSAGE_MS           = 2000;

enum DisplayMode { MODE_WIFI, MODE_VTX };
static DisplayMode   displayMode   = MODE_WIFI;
static uint32_t      bootWifiEndMs = 0;
static uint32_t      messageEndMs  = 0;  // a short message holds the OLED until then
static ButtonGesture button;
static WifiPolicy    wifiPolicy;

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

// Receiver name for logs, or the short form for the 72x40 display
static const char* rxName(RxType t, bool shortName = false) {
    switch (t) {
    case RxType::SRXL2:     return "SRXL2";
    case RxType::SATELLITE: return shortName ? "SAT" : "satellite";
    default:                return shortName ? "RX" : "detecting";
    }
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

// Carries out what WifiPolicy decided, and says so on the OLED for a moment
static void applyWifiAction(WifiPolicy::Action action, uint32_t now, const char* why) {
    if (action == WifiPolicy::Action::TURN_OFF) {
        log_i("[wifi] off (%s)", why);
        web_ui.closeClients();
        wifi.stop();
        display.showMessage("WiFi OFF", why);
    } else if (action == WifiPolicy::Action::TURN_ON) {
        log_i("[wifi] on (%s)", why);
        // Non-blocking: a STA connect finishes in wifi.tick(), so VTX control
        // carries on meanwhile
        wifi.start();
        display.showMessage("WiFi ON", wifi.ssid());
    } else {
        return;
    }
    messageEndMs = (now + MESSAGE_MS) | 1;  // 0 means "no message"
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

    log_i("IP: %s  mode: %s  http://%s.local", wifi.localIp(), sta ? "STA" : "AP", wifi.hostname());
    display.showWifiInfo(wifi.ssid(), wifi.localIp());

    log_i("web_ui begin");
    web_ui.begin(&config, &store, &state);

    const RxMode rxMode = strcmp(config.receiver, "srxl2")     == 0 ? RxMode::SRXL2
                        : strcmp(config.receiver, "satellite") == 0 ? RxMode::SATELLITE
                                                                    : RxMode::AUTO;
    log_i("receiver begin (%s)", config.receiver);
    srxl2.begin(rxMode);
    log_i("receiver begin done");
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

    // The receiver task answers the receiver on its own; loop() only picks up
    // VTX commands and publishes the values it reports in telemetry
    const RxType rxType = srxl2.rxType();
    if (static_cast<uint8_t>(rxType) != state.rxType) {
        state.rxType = static_cast<uint8_t>(rxType);
        log_i("[rx] receiver: %s", rxName(rxType));
    }
    VtxPacket pkt{};
    const bool gotVtx = srxl2.takeVtxCommand(pkt);
    // An SRXL2 receiver repeats the same VTX frame continuously. Only a
    // *change* from the transmitter is a new request; acting on every repeat
    // would undo a web-UI change within milliseconds. (The satellite task
    // already drops the repeats in each burst.)
    static VtxPacket lastSrxl{};
    static bool      haveSrxl = false;
    const bool srxlChanged = gotVtx &&
        (!haveSrxl || pkt.band != lastSrxl.band || pkt.channel != lastSrxl.channel ||
         pkt.power != lastSrxl.power || pkt.pit != lastSrxl.pit);
    // The receiver only sends VTX frames for a while after a change, so
    // "receiver active" is the link itself
    state.srxlActive = srxl2.rxLinked(millis());
    if (srxlChanged) {
        lastSrxl = pkt;
        haveSrxl = true;
        log_i("[%s] band=%u ch=%u power=%u pit=%u", rxName(rxType),
              pkt.band, pkt.channel, pkt.power, pkt.pit);
        if (vtxCtl.requestChannel(pkt.band, pkt.channel)) {
            state.srxlBand      = pkt.band;
            state.srxlChannel   = pkt.channel;
            state.activeFreqMhz = config.freqTable[pkt.band][pkt.channel];
        } else {
            Serial.printf("[%s] band=%u ch=%u ignored (out of range or empty table slot)\n",
                          rxName(rxType), pkt.band, pkt.channel);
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
        // A satellite sends nothing between changes, so the radio's next
        // command may repeat its last one; let it override the web change
        if (rxType == RxType::SATELLITE) haveSrxl = false;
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

    wifi.tick(now);
    // Short press: switch screens. Long press (2 s, acted on while still
    // held): Wi-Fi on/off. The button is active low.
    switch (button.update(digitalRead(PIN_BUTTON) == LOW, now)) {
    case Gesture::SHORT_PRESS:
        displayMode   = (displayMode == MODE_VTX) ? MODE_WIFI : MODE_VTX;
        bootWifiEndMs = 0;
        messageEndMs  = 0;
        last_display_update = now - DISPLAY_INTERVAL_MS - 1;  // redraw now
        break;
    case Gesture::LONG_PRESS:
        applyWifiAction(wifiPolicy.toggle(), now, "button");
        break;
    default:
        break;
    }
    applyWifiAction(wifiPolicy.tick(now, state.srxlActive, config.wifiAutoOff), now, "RX linked");
    if (messageEndMs && static_cast<int32_t>(now - messageEndMs) >= 0) {
        messageEndMs = 0;
        last_display_update = now - DISPLAY_INTERVAL_MS - 1;
    }

    if (bootWifiEndMs && now >= bootWifiEndMs) {
        displayMode   = MODE_VTX;
        bootWifiEndMs = 0;
    }

    if (now - last_display_update > DISPLAY_INTERVAL_MS) {
        last_display_update = now;
        if (messageEndMs) {
            // leave the Wi-Fi message up
        } else if (displayMode == MODE_WIFI) {
            switch (wifi.state()) {
            case WiFiMgr::State::OFF:        display.showMessage("WiFi OFF", "Hold btn 2s"); break;
            case WiFiMgr::State::CONNECTING: display.showMessage("WiFi...", wifi.ssid());    break;
            default:                         display.showWifiInfo(wifi.ssid(), wifi.localIp());
            }
        } else {
            display.showStatus(state.srxlBand, state.srxlChannel,
                               state.activeFreqMhz, state.powerLevel,
                               state.vtxLinked, rxName(rxType, true), state.srxlActive,
                               wifi.isOn());
        }
        digitalWrite(PIN_LED, state.srxlActive ? LOW : HIGH);
    }

    static VtxState last_pushed = {};
    if (memcmp(&state, &last_pushed, sizeof(VtxState)) != 0) {
        web_ui.pushState(state);
        last_pushed = state;
    }
}
