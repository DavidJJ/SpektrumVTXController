#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <sys/reent.h>
#include "esp_log.h"
#include "pins.h"
#include "Display.h"
#include "ScreenSelector.h"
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
#include "VtxRequests.h"
#include "ButtonGesture.h"
#include "WifiControl.h"

Display     display;
VtxConfig   config;
ConfigStore store;
WiFiMgr     wifi;
WebUI       web_ui;
Srxl2       srxl2;

// Ends the SSE streams before the radio goes, so browsers don't hang
static void closeWebClients() { web_ui.closeClients(); }
static WifiControl wifiCtl(wifi, closeWebClients);

static SmartAudio saDriver;
static IrcTramp   trampDriver(config);
static OpenVtx    openVtxDriver;
static HdZero     hdZeroDriver;

static VtxProtocol* vtx = &saDriver;
static VtxRequests requests(config);

static ScreenSelector screens;
static ButtonGesture button;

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

// Logs when the VTX confirms (or gives up on) a request
static void logSync(const VtxState& before, const VtxState& now) {
    if (now.vtxSync == before.vtxSync) return;
    static const char* const SYNC_NAMES[] = {"none", "pending", "confirmed", "failed"};
    log_i("[vtx] sync %s -> %s (req %u MHz / power %u, vtx %u MHz / power %u)",
          SYNC_NAMES[before.vtxSync & 3], SYNC_NAMES[now.vtxSync & 3],
          now.reqFreqMhz, now.reqPowerValue, now.vtxFreqMhz, now.vtxPowerValue);
}

// Says on the OLED for a moment what WifiControl just did. While the OLED is
// off only the button's own action is shown.
static void showWifiAction(WifiPolicy::Action action, uint32_t now, const char* why,
                           bool fromButton) {
    if (action == WifiPolicy::Action::TURN_OFF) {
        log_i("[wifi] off (%s)", why);
        if (screens.message(now, fromButton)) display.showMessage("WiFi OFF", why);
    } else if (action == WifiPolicy::Action::TURN_ON) {
        log_i("[wifi] on (%s)", why);
        if (screens.message(now, fromButton)) display.showMessage("WiFi ON", wifi.ssid());
    }
}

static void logWifiState(WifiControl::State before) {
    const WifiControl::State now = wifiCtl.state();
    if (now == before) return;
    if (before == WifiControl::State::CONNECTING && now == WifiControl::State::AP) {
        log_w("[wifi] no connection to %s; starting the hotspot", config.wifiSsid);
    }
    if (now == WifiControl::State::STATION || now == WifiControl::State::AP) {
        log_i("[wifi] IP: %s  mode: %s  http://%s.local", wifi.localIp(),
              now == WifiControl::State::STATION ? "STA" : "AP", wifi.hostname());
    }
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

    log_i("display ok, starting wifi");
    display.showMessage("Starting WiFi...", config.wifiSsid);
    wifi.configure(config.wifiSsid, config.wifiPass,
                   config.apSsid,   config.apPass, config.apChannel);
    WifiControl::Settings wifiSettings;
    wifiSettings.clientMode  = strcmp(config.wifiMode, "client") == 0;
    wifiSettings.haveNetwork = config.wifiSsid[0] != '\0';
    wifiCtl.begin(wifiSettings, millis());
    const WifiControl::State wifiStarted = wifiCtl.state();
    // Boot waits for the join (or the hotspot fallback) so the OLED can show
    // the address; later re-enables don't block
    while (wifiCtl.state() == WifiControl::State::CONNECTING) {
        delay(250);
        wifiCtl.tick(millis(), false, false);
    }
    logWifiState(wifiStarted == WifiControl::State::CONNECTING ? wifiStarted
                                                               : WifiControl::State::OFF);
    display.showWifiInfo(wifi.ssid(), wifi.localIp());

    log_i("web_ui begin");
    web_ui.begin(&config, &store, &requests.state());

    const RxMode rxMode = strcmp(config.receiver, "srxl2")     == 0 ? RxMode::SRXL2
                        : strcmp(config.receiver, "satellite") == 0 ? RxMode::SATELLITE
                                                                    : RxMode::AUTO;
    log_i("receiver begin (%s)", config.receiver);
    srxl2.begin(rxMode);
    log_i("receiver begin done");
    // The controller finds the VTX from loop(); a missing or silent VTX no
    // longer stops SRXL2, the display, or web UI restarts from running.
    log_i("vtx begin (%s)", config.protocol);
    requests.begin(vtx, config.protocol);

    screens.begin(millis());
}

void loop() {
    if (web_ui.restartPending()) {
        delay(300);
        ESP.restart();
    }

    // The receiver task answers the receiver on its own; loop() only passes
    // VTX commands to VtxRequests and publishes what it reports in telemetry
    const RxType rxType = srxl2.rxType();
    if (static_cast<uint8_t>(rxType) != requests.state().rxType) {
        log_i("[rx] receiver: %s", rxName(rxType));
    }
    requests.setReceiver(rxType, srxl2.rxLinked(millis()));

    VtxPacket pkt{};
    if (srxl2.takeVtxCommand(pkt)) {
        const VtxRequests::Outcome outcome = requests.onReceiver(pkt);
        if (outcome != VtxRequests::Outcome::REPEAT) screens.wake(millis());
        switch (outcome) {
        case VtxRequests::Outcome::REPEAT:
            break;
        case VtxRequests::Outcome::APPLIED:
            log_i("[%s] band=%u ch=%u power=%u pit=%u", rxName(rxType),
                  pkt.band, pkt.channel, pkt.power, pkt.pit);
            break;
        case VtxRequests::Outcome::CHANNEL_REJECTED:
            log_i("[%s] band=%u ch=%u power=%u pit=%u; band/channel ignored "
                  "(out of range or empty table slot)", rxName(rxType),
                  pkt.band, pkt.channel, pkt.power, pkt.pit);
            break;
        }
    }

    VtxCmd webCmd{};
    if (web_ui.pollVtxCmd(webCmd)) {
        // WebUI already range-checked band/channel/power
        log_i("[web] band=%u ch=%u (%u MHz) power=%u -> value %u", webCmd.band, webCmd.channel,
              config.freqTable[webCmd.band][webCmd.channel], webCmd.powerLevel,
              config.vtxPowerMap[webCmd.powerLevel].outputValue);
        requests.onWeb(webCmd);
        screens.wake(millis());
    }

    const uint32_t now = millis();
    const VtxState before = requests.state();
    requests.tick(now);
    const VtxState& state = requests.state();
    logSync(before, state);
    srxl2.setTelemetry(requests.telemetry());
    srxl2.printDebug();

    const WifiControl::State wifiBefore = wifiCtl.state();
    // Short press: cycle status -> Wi-Fi -> OLED off. Long press (2 s, acted on while still
    // held): Wi-Fi on/off. The button is active low.
    switch (button.update(digitalRead(PIN_BUTTON) == LOW, now)) {
    case Gesture::SHORT_PRESS:
        screens.switchScreen();
        break;
    case Gesture::LONG_PRESS:
        showWifiAction(wifiCtl.toggle(now), now, "button", true);
        break;
    default:
        break;
    }
    showWifiAction(wifiCtl.tick(now, state.srxlActive, config.wifiAutoOff), now, "RX linked",
                   false);
    logWifiState(wifiBefore);

    switch (screens.tick(now)) {
    case Screen::WIFI:
        switch (wifiCtl.state()) {
        case WifiControl::State::OFF:        display.showMessage("WiFi OFF", "Hold btn 2s"); break;
        case WifiControl::State::CONNECTING: display.showMessage("WiFi...", wifi.ssid());    break;
        default:                             display.showWifiInfo(wifi.ssid(), wifi.localIp());
        }
        break;
    case Screen::VTX:
        display.showStatus(state.srxlBand, state.srxlChannel,
                           state.activeFreqMhz, state.powerLevel,
                           state.vtxLinked, rxName(rxType, true), state.srxlActive,
                           wifiCtl.isOn());
        break;
    case Screen::OFF:
        display.off();
        break;
    case Screen::NONE:
        break;
    }
    digitalWrite(PIN_LED, state.srxlActive ? LOW : HIGH);

    static VtxState last_pushed = {};
    if (memcmp(&state, &last_pushed, sizeof(VtxState)) != 0) {
        web_ui.pushState(state);
        last_pushed = state;
    }
}
