# SmartAudio Bidirectional Support — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Parse SmartAudio VTX response frames (SA V2 and V2.1) and surface confirmed channel, frequency, power, and link state on the OLED and web UI via Server-Sent Events.

**Architecture:** `SmartAudio` gains a `parseSettingsBuffer()` pure static (unit-testable) that parses the raw response byte buffer, plus a `parseResponse()` hardware method that reads from UART and delegates to it. `getSettings()` probes the VTX at startup. All confirmed VTX state lives in new `VtxState` fields populated by an `applySettings()` helper in `main.cpp`. A new `/api/events` SSE endpoint in `WebUI` pushes state diffs to the browser.

**Tech Stack:** C/Arduino, PlatformIO, Unity (tests), ESPAsyncWebServer `AsyncEventSource`, ArduinoJson

---

## File Map

| File | Change |
|------|--------|
| `lib/SmartAudio/src/SmartAudio.h` | Add `SaSettings` struct, `SA_CMD_GET_SETTINGS`; add `buildGetSettingsFrame()`, `parseSettingsBuffer()` static decls; add `getSettings()`, update `setFrequency`/`setPower` signatures; add private `sendFrame()`, `parseResponse()`; remove `sendAndWaitResponse()` |
| `lib/SmartAudio/src/SmartAudio.cpp` | Add `buildGetSettingsFrame()`, `parseSettingsBuffer()` outside `UNIT_TEST` guard; replace `sendAndWaitResponse()` with `sendFrame()` + `parseResponse()` + `getSettings()` inside guard; update `setFrequency`/`setPower` |
| `test/test_smartaudio/test_smartaudio.cpp` | Add tests for `buildGetSettingsFrame()` and `parseSettingsBuffer()` |
| `include/vtx_state.h` | Add 6 VTX-confirmed fields |
| `src/main.cpp` | Add `applySettings()` helper; startup GET_SETTINGS polling; update SRXL2 handler; fix `vtxLinked` derivation; add state-diff push; update `web_ui.begin()` call |
| `lib/WebUI/src/WebUI.h` | Add `vtx_state.h` include; update `begin()` signature; add `pushState()` |
| `lib/WebUI/src/WebUI.cpp` | Add `AsyncEventSource`, `serializeState()`, `pushState()`; wire SSE on connect; update `begin()` |
| `data/index.html` | Add read-only VTX Status section |
| `data/app.js` | Add `EventSource`, update status fields on events |

---

## Task 1 — `SaSettings` struct, `SA_CMD_GET_SETTINGS`, and `buildGetSettingsFrame()`

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.h`
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`
- Test: `test/test_smartaudio/test_smartaudio.cpp`

- [ ] **Step 1: Write the failing tests**

Add to `test/test_smartaudio/test_smartaudio.cpp` (before `main()`):

```cpp
void test_build_get_settings_frame_length() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    TEST_ASSERT_EQUAL_UINT(5, len);
}

void test_build_get_settings_frame_header() {
    uint8_t frame[8];
    SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    TEST_ASSERT_EQUAL_HEX8(0xAA, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[2]);  // SA_CMD_GET_SETTINGS
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);  // LEN = 0 (no payload)
}

void test_build_get_settings_frame_crc() {
    uint8_t frame[8];
    SmartAudio::buildGetSettingsFrame(frame, sizeof(frame));
    uint8_t expected = SmartAudio::crc8dvb(&frame[2], 2);  // over cmd + len
    TEST_ASSERT_EQUAL_HEX8(expected, frame[4]);
}
```

Register all three in `main()`:
```cpp
RUN_TEST(test_build_get_settings_frame_length);
RUN_TEST(test_build_get_settings_frame_header);
RUN_TEST(test_build_get_settings_frame_crc);
```

- [ ] **Step 2: Run tests — verify they fail**

```bash
platformio test --environment native
```

Expected: link error — `buildGetSettingsFrame` not defined.

- [ ] **Step 3: Add `SaSettings`, `SA_CMD_GET_SETTINGS`, and declaration to header**

Replace the top of `lib/SmartAudio/src/SmartAudio.h` with:

```cpp
#pragma once
#include <stdint.h>
#include <stddef.h>

#define SA_CMD_GET_SETTINGS 0x01
#define SA_CMD_SET_POWER    0x05
#define SA_CMD_SET_FREQ     0x09
#define SA_RESPONSE_TIMEOUT_MS 100

struct SaSettings {
    uint8_t  saVersion;   // 2 or 21
    uint8_t  channel;     // SA channel byte (0–7)
    uint8_t  powerIndex;  // SA power level index
    uint8_t  opMode;      // operating mode flags (bit 0 = pit mode)
    uint16_t freqMhz;     // VTX-confirmed frequency in MHz
    uint8_t  powerDbm;    // V2.1: actual dBm; 0 for V2
};

class SmartAudio {
public:
    void begin();
    bool getSettings(SaSettings& out);
    bool setFrequency(uint16_t freqMhz, SaSettings& out);
    bool setPower(uint8_t powerIndex, SaSettings& out);

    static uint8_t crc8dvb(const uint8_t* data, size_t len);
    static size_t  buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz);
    static size_t  buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex);
    static size_t  buildGetSettingsFrame(uint8_t* frame, size_t frameSize);
    static bool    parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out);

private:
    void sendFrame(const uint8_t* frame, size_t len);
    bool parseResponse(SaSettings& out);
};
```

- [ ] **Step 4: Implement `buildGetSettingsFrame()` in `SmartAudio.cpp`**

Add after `buildSetPowerFrame()` (outside the `#ifndef UNIT_TEST` guard):

```cpp
size_t SmartAudio::buildGetSettingsFrame(uint8_t* frame, size_t frameSize) {
    if (frameSize < 5) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_GET_SETTINGS;
    frame[3] = 0x00;
    frame[4] = crc8dvb(&frame[2], 2);
    return 5;
}
```

- [ ] **Step 5: Run tests — verify they pass**

```bash
platformio test --environment native
```

Expected: all tests PASS.

- [ ] **Step 6: Commit**

```bash
git add lib/SmartAudio/src/SmartAudio.h lib/SmartAudio/src/SmartAudio.cpp test/test_smartaudio/test_smartaudio.cpp
git commit -m "feat: add SaSettings struct and buildGetSettingsFrame"
```

---

## Task 2 — `parseSettingsBuffer()` unit-tested parser

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`
- Test: `test/test_smartaudio/test_smartaudio.cpp`

`parseSettingsBuffer` receives bytes starting at `RESP_CMD` through the final `CRC` byte:
```
buf[0]         = RESP_CMD  (any value, not validated)
buf[1]         = LEN       (must be 5 for V2 or 6 for V2.1)
buf[2..1+LEN]  = payload
buf[2+LEN]     = CRC       (crc8dvb over buf[0..1+LEN])
bufLen         = LEN + 3   (8 for V2, 9 for V2.1)
```

- [ ] **Step 1: Write the failing tests**

Add to `test/test_smartaudio/test_smartaudio.cpp`:

```cpp
// Helper: builds a valid V2 buffer (resp_cmd=0x01, ch=3, power=2, opMode=0, freq=5800)
static void make_v2_buf(uint8_t* buf) {
    buf[0] = 0x01;   // RESP_CMD
    buf[1] = 0x05;   // LEN (V2)
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi  (5800 = 0x16A8)
    buf[6] = 0xA8;   // freq_lo
    buf[7] = SmartAudio::crc8dvb(buf, 7);  // CRC over bytes 0–6
}

void test_parse_settings_v2_returns_true() {
    uint8_t buf[8];
    make_v2_buf(buf);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_v2_fields() {
    uint8_t buf[8];
    make_v2_buf(buf);
    SaSettings out{};
    SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out);
    TEST_ASSERT_EQUAL_UINT8(2,    out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(3,    out.channel);
    TEST_ASSERT_EQUAL_UINT8(2,    out.powerIndex);
    TEST_ASSERT_EQUAL_UINT8(0,    out.opMode);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(0,    out.powerDbm);
}

void test_parse_settings_v21_fields() {
    uint8_t buf[9];
    buf[0] = 0x01;   // RESP_CMD
    buf[1] = 0x06;   // LEN (V2.1)
    buf[2] = 0x03;   // channel
    buf[3] = 0x02;   // powerIndex
    buf[4] = 0x00;   // opMode
    buf[5] = 0x16;   // freq_hi
    buf[6] = 0xA8;   // freq_lo
    buf[7] = 0x19;   // powerDbm = 25
    buf[8] = SmartAudio::crc8dvb(buf, 8);
    SaSettings out{};
    TEST_ASSERT_TRUE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
    TEST_ASSERT_EQUAL_UINT8(21,   out.saVersion);
    TEST_ASSERT_EQUAL_UINT8(25,   out.powerDbm);
    TEST_ASSERT_EQUAL_UINT16(5800, out.freqMhz);
}

void test_parse_settings_bad_crc_returns_false() {
    uint8_t buf[8];
    make_v2_buf(buf);
    buf[7] ^= 0xFF;  // corrupt CRC
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}

void test_parse_settings_bad_len_returns_false() {
    uint8_t buf[8] = { 0x01, 0x04, 0x03, 0x02, 0x00, 0x16, 0xA8, 0x00 };
    // LEN=4 is invalid (must be 5 or 6)
    SaSettings out{};
    TEST_ASSERT_FALSE(SmartAudio::parseSettingsBuffer(buf, sizeof(buf), out));
}
```

Register in `main()`:
```cpp
RUN_TEST(test_parse_settings_v2_returns_true);
RUN_TEST(test_parse_settings_v2_fields);
RUN_TEST(test_parse_settings_v21_fields);
RUN_TEST(test_parse_settings_bad_crc_returns_false);
RUN_TEST(test_parse_settings_bad_len_returns_false);
```

- [ ] **Step 2: Run tests — verify they fail**

```bash
platformio test --environment native
```

Expected: link error — `parseSettingsBuffer` not defined.

- [ ] **Step 3: Implement `parseSettingsBuffer()` in `SmartAudio.cpp`**

Add after `buildGetSettingsFrame()` (still outside the `#ifndef UNIT_TEST` guard):

```cpp
bool SmartAudio::parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out) {
    if (bufLen < 8) return false;
    const uint8_t len = buf[1];
    if (len != 5 && len != 6) return false;
    if (bufLen != (size_t)(len + 3)) return false;

    const uint8_t expected_crc = crc8dvb(buf, len + 2);  // over RESP_CMD + LEN + payload
    if (buf[len + 2] != expected_crc) return false;

    out.saVersion  = (len == 6) ? 21 : 2;
    out.channel    = buf[2];
    out.powerIndex = buf[3];
    out.opMode     = buf[4];
    out.freqMhz    = ((uint16_t)buf[5] << 8) | buf[6];
    out.powerDbm   = (len == 6) ? buf[7] : 0;
    return true;
}
```

- [ ] **Step 4: Run tests — verify they pass**

```bash
platformio test --environment native
```

Expected: all tests PASS.

- [ ] **Step 5: Commit**

```bash
git add lib/SmartAudio/src/SmartAudio.cpp test/test_smartaudio/test_smartaudio.cpp
git commit -m "feat: add parseSettingsBuffer for SA V2/V2.1 response parsing"
```

---

## Task 3 — `VtxState` confirmed fields

**Files:**
- Modify: `include/vtx_state.h`

- [ ] **Step 1: Add VTX-confirmed fields**

Replace `include/vtx_state.h` content with:

```cpp
#pragma once
#include <stdint.h>

struct VtxState {
    uint8_t  srxlBand;          // Spektrum band index (0=Fatshark,1=Race,2=E,3=B,4=A)
    uint8_t  srxlChannel;       // Spektrum channel index 0–7
    uint8_t  powerLevel;        // Spektrum power index (0=Off … 6=601mW+)
    bool     pitMode;
    uint16_t activeFreqMhz;     // Resolved frequency from config table
    bool     vtxLinked;         // True when vtxSettingsValid and within LINK_TIMEOUT_MS
    uint32_t vtxLastRxMs;       // millis() of last SmartAudio response
    bool     srxlActive;        // True if SRXL2 data received recently
    uint32_t srxlLastRxMs;      // millis() of last SRXL2 VTX packet

    // VTX-confirmed state (populated from SmartAudio response frames)
    bool     vtxSettingsValid;  // True once any confirmed response has been parsed
    uint8_t  vtxSaVersion;      // 2 or 21
    uint16_t vtxFreqMhz;        // VTX-confirmed frequency in MHz
    uint8_t  vtxPowerIndex;     // VTX SA power level index
    uint8_t  vtxPowerDbm;       // dBm (V2.1 only); 0 for V2
    uint8_t  vtxOpMode;         // SA operating mode flags
};
```

- [ ] **Step 2: Build to verify no compilation errors**

```bash
platformio run
```

Expected: BUILD SUCCESS (the new fields are zero-initialized by `VtxState state = {}` in `main.cpp`).

- [ ] **Step 3: Commit**

```bash
git add include/vtx_state.h
git commit -m "feat: add VTX-confirmed fields to VtxState"
```

---

## Task 4 — Refactor SmartAudio hardware methods

Replace `sendAndWaitResponse()` with `sendFrame()` + `parseResponse()`; update `setFrequency`/`setPower`; add `getSettings()`. All hardware methods remain inside the `#ifndef UNIT_TEST` guard.

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`

- [ ] **Step 1: Replace the `#ifndef UNIT_TEST` block in `SmartAudio.cpp`**

Remove everything from `#ifndef UNIT_TEST` to its matching `#endif` and replace with:

```cpp
#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"
static HardwareSerial saSerial(1);

void SmartAudio::begin() {
    saSerial.begin(4800, SERIAL_8N1, PIN_SMARTAUDIO, PIN_SMARTAUDIO);
}

void SmartAudio::sendFrame(const uint8_t* frame, size_t len) {
    while (saSerial.available()) saSerial.read();  // discard any stale bytes
    saSerial.write(frame, len);
    saSerial.flush();

    // Discard loopback echo — at 4800 baud a 7-byte frame takes ~15 ms; 50 ms is generous
    uint32_t start = millis();
    size_t discarded = 0;
    while (discarded < len) {
        if (saSerial.available()) {
            saSerial.read();
            discarded++;
        }
        if (millis() - start > 50) break;
    }
}

bool SmartAudio::parseResponse(SaSettings& out) {
    const uint32_t deadline = millis() + SA_RESPONSE_TIMEOUT_MS;

    // Find 0xAA 0x55 preamble
    bool found_aa = false;
    while (millis() < deadline) {
        if (!saSerial.available()) continue;
        const uint8_t b = saSerial.read();
        if (!found_aa) {
            found_aa = (b == 0xAA);
        } else if (b == 0x55) {
            break;
        } else {
            found_aa = (b == 0xAA);
        }
    }
    if (!found_aa) return false;

    // Read RESP_CMD + LEN
    uint8_t buf[9];
    for (int i = 0; i < 2; i++) {
        while (!saSerial.available()) {
            if (millis() >= deadline) return false;
        }
        buf[i] = saSerial.read();
    }

    const uint8_t payload_len = buf[1];
    if (payload_len != 5 && payload_len != 6) return false;

    // Read payload + CRC
    const uint8_t total = payload_len + 3;  // RESP_CMD + LEN + payload + CRC
    for (uint8_t i = 2; i < total; i++) {
        while (!saSerial.available()) {
            if (millis() >= deadline) return false;
        }
        buf[i] = saSerial.read();
    }

    return SmartAudio::parseSettingsBuffer(buf, total, out);
}

bool SmartAudio::getSettings(SaSettings& out) {
    uint8_t frame[8];
    const size_t len = buildGetSettingsFrame(frame, sizeof(frame));
    if (len == 0) return false;
    sendFrame(frame, len);
    return parseResponse(out);
}

bool SmartAudio::setFrequency(uint16_t freqMhz, SaSettings& out) {
    uint8_t frame[8];
    const size_t len = buildSetFreqFrame(frame, sizeof(frame), freqMhz);
    if (len == 0) return false;
    sendFrame(frame, len);
    return parseResponse(out);
}

bool SmartAudio::setPower(uint8_t powerIndex, SaSettings& out) {
    uint8_t frame[8];
    const size_t len = buildSetPowerFrame(frame, sizeof(frame), powerIndex);
    if (len == 0) return false;
    sendFrame(frame, len);
    return parseResponse(out);
}
#endif
```

- [ ] **Step 2: Run unit tests — verify they still pass**

```bash
platformio test --environment native
```

Expected: all tests PASS (the hardware block change doesn't affect unit tests).

- [ ] **Step 3: Build for device — verify it compiles**

```bash
platformio run
```

Expected: BUILD SUCCESS.

- [ ] **Step 4: Commit**

```bash
git add lib/SmartAudio/src/SmartAudio.cpp
git commit -m "refactor: replace sendAndWaitResponse with sendFrame + parseResponse + getSettings"
```

---

## Task 5 — Main loop: startup polling, `applySettings()`, state diff and push

**Files:**
- Modify: `src/main.cpp`

- [ ] **Step 1: Add `applySettings()` helper and startup polling**

In `src/main.cpp`, add the helper before `setup()` and update `setup()` and `loop()`.

Replace the entire file with:

```cpp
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

static void applySettings(VtxState& s, const SaSettings& sa) {
    s.vtxSettingsValid = true;
    s.vtxSaVersion     = sa.saVersion;
    s.vtxFreqMhz       = sa.freqMhz;
    s.vtxPowerIndex    = sa.powerIndex;
    s.vtxPowerDbm      = sa.powerDbm;
    s.vtxOpMode        = sa.opMode;
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, HIGH);

    display.begin();
    display.showMessage("Mounting FS...");

    store.begin();
    store.load(config);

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

    web_ui.begin(&config, &store, &state);

    srxl2.begin();
    smartaudio.begin();

    // Probe VTX for initial state — up to 3 attempts
    for (int i = 0; i < 3 && !state.vtxSettingsValid; i++) {
        SaSettings s{};
        if (smartaudio.getSettings(s)) {
            applySettings(state, s);
            state.vtxLastRxMs = millis();
        } else if (i < 2) {
            delay(200);
        }
    }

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

        SaSettings s{};
        if (smartaudio.setFrequency(freq, s)) {
            applySettings(state, s);
            state.vtxLastRxMs = millis();
            delay(50);
            if (smartaudio.setPower(pkt.power, s)) {
                applySettings(state, s);
                state.vtxLastRxMs = millis();
            }
        }
    }

    const uint32_t now = millis();

    if (state.srxlActive && now - state.srxlLastRxMs > LINK_TIMEOUT_MS)
        state.srxlActive = false;

    // vtxLinked is derived — true only when we have valid settings within timeout
    state.vtxLinked = state.vtxSettingsValid &&
                      (now - state.vtxLastRxMs <= LINK_TIMEOUT_MS);

    if (now - last_display_update > DISPLAY_INTERVAL_MS) {
        last_display_update = now;
        display.showStatus(state.srxlBand, state.srxlChannel,
                           state.activeFreqMhz, state.powerLevel,
                           state.vtxLinked, state.srxlActive);
        digitalWrite(PIN_LED, state.srxlActive ? LOW : HIGH);
    }

    // Push state to SSE clients whenever anything changes
    static VtxState last_pushed = {};
    if (memcmp(&state, &last_pushed, sizeof(VtxState)) != 0) {
        web_ui.pushState(state);
        last_pushed = state;
    }
}
```

- [ ] **Step 2: Build — verify it compiles**

```bash
platformio run
```

Expected: BUILD SUCCESS. (It will fail to link `web_ui.begin` with 3 args and `web_ui.pushState` until Task 6 is done — that's expected.)

Actually, do Task 6 before building. Skip this step for now and build after Task 6.

- [ ] **Step 3: Commit**

```bash
git add src/main.cpp
git commit -m "feat: startup VTX polling, applySettings helper, state-diff push"
```

---

## Task 6 — WebUI SSE endpoint and `pushState()`

**Files:**
- Modify: `lib/WebUI/src/WebUI.h`
- Modify: `lib/WebUI/src/WebUI.cpp`

- [ ] **Step 1: Update `WebUI.h`**

Replace `lib/WebUI/src/WebUI.h` with:

```cpp
#pragma once
#include <VtxConfig.h>
#include <ConfigStore.h>
#include "vtx_state.h"

class WebUI {
public:
    void begin(VtxConfig* cfg, ConfigStore* store, const VtxState* state);
    void pushState(const VtxState& state);
    bool restartPending() const;
};
```

- [ ] **Step 2: Update `WebUI.cpp`**

Replace `lib/WebUI/src/WebUI.cpp` with:

```cpp
#include "WebUI.h"
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

static AsyncWebServer    server(80);
static AsyncEventSource  sEvents("/api/events");
static bool              sRestartPending = false;
static const VtxState*  sVtxState = nullptr;

static String serializeState(const VtxState& s) {
    JsonDocument doc;
    doc["vtxLinked"]        = s.vtxLinked;
    doc["vtxSettingsValid"] = s.vtxSettingsValid;
    doc["vtxSaVersion"]     = s.vtxSaVersion;
    doc["vtxFreqMhz"]       = s.vtxFreqMhz;
    doc["vtxPowerIndex"]    = s.vtxPowerIndex;
    doc["vtxPowerDbm"]      = s.vtxPowerDbm;
    doc["vtxOpMode"]        = s.vtxOpMode;
    doc["srxlActive"]       = s.srxlActive;
    String body;
    serializeJson(doc, body);
    return body;
}

void WebUI::begin(VtxConfig* cfg, ConfigStore* store, const VtxState* state) {
    static bool started = false;
    if (started) return;
    started = true;

    sVtxState = state;

    server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

    server.on("/api/config", HTTP_GET, [cfg](AsyncWebServerRequest* req) {
        JsonDocument doc;
        cfg->toJson(doc);
        String body;
        serializeJson(doc, body);
        req->send(200, "application/json", body);
    });

    server.on("/api/config", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [cfg, store](AsyncWebServerRequest* req, uint8_t* data,
                     size_t len, size_t index, size_t total) {
            if (index + len < total) {
                req->send(400, "application/json", "{\"error\":\"chunked body unsupported\"}");
                return;
            }
            JsonDocument doc;
            const DeserializationError err = deserializeJson(doc, data, len);
            if (err) {
                req->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
                return;
            }
            cfg->fromJson(doc);
            store->save(*cfg);
            sRestartPending = true;
            req->send(200, "application/json", "{\"ok\":true}");
        }
    );

    sEvents.onConnect([](AsyncEventSourceClient* client) {
        if (sVtxState) {
            client->send(serializeState(*sVtxState).c_str(), "state", millis());
        }
    });
    server.addHandler(&sEvents);

    server.onNotFound([](AsyncWebServerRequest* req) {
        req->send(404, "text/plain", "Not found");
    });

    server.begin();
}

void WebUI::pushState(const VtxState& state) {
    sEvents.send(serializeState(state).c_str(), "state", millis());
}

bool WebUI::restartPending() const { return sRestartPending; }
```

- [ ] **Step 3: Build — verify everything compiles**

```bash
platformio run
```

Expected: BUILD SUCCESS.

- [ ] **Step 4: Run unit tests — verify they still pass**

```bash
platformio test --environment native
```

Expected: all tests PASS.

- [ ] **Step 5: Commit**

```bash
git add lib/WebUI/src/WebUI.h lib/WebUI/src/WebUI.cpp
git commit -m "feat: add SSE /api/events endpoint and WebUI::pushState"
```

---

## Task 7 — Web UI: VTX Status section and EventSource

**Files:**
- Modify: `data/index.html`
- Modify: `data/app.js`

- [ ] **Step 1: Add VTX Status section to `index.html`**

Replace `data/index.html` with:

```html
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>VTX Controller</title>
  <link rel="stylesheet" href="style.css">
</head>
<body>
  <h1>Spektrum VTX Controller</h1>

  <h2>VTX Status</h2>
  <dl id="vtx-status">
    <dt>Link</dt>      <dd id="st-link">--</dd>
    <dt>Version</dt>   <dd id="st-ver">--</dd>
    <dt>Frequency</dt> <dd id="st-freq">--</dd>
    <dt>Power</dt>     <dd id="st-power">--</dd>
    <dt>SRXL2</dt>     <dd id="st-srxl">--</dd>
  </dl>

  <h2>Active Channel</h2>
  <label>Band (0=Fatshark 1=Race 2=E 3=B 4=A)
    <input type="number" id="band" min="0" max="4">
  </label>
  <label>Channel (0–7)
    <input type="number" id="channel" min="0" max="7">
  </label>
  <label>Power Level (0=Off 1=1-14mW 2=15-25mW 3=26-99mW 4=100-299mW 5=300-600mW 6=601mW+)
    <input type="number" id="powerLevel" min="0" max="6">
  </label>

  <h2>Wi-Fi Credentials</h2>
  <label>SSID <input type="text" id="wifiSsid"></label>
  <label>Password <input type="password" id="wifiPass"></label>

  <h2>Frequency Table (MHz)</h2>
  <p style="font-size:0.8rem;color:#888">Rows = bands (0–4), Columns = channels (1–8)</p>
  <table>
    <thead>
      <tr>
        <th>Band</th><th>Ch1</th><th>Ch2</th><th>Ch3</th><th>Ch4</th>
        <th>Ch5</th><th>Ch6</th><th>Ch7</th><th>Ch8</th>
      </tr>
    </thead>
    <tbody id="freqTable"></tbody>
  </table>

  <button onclick="saveConfig()">Save &amp; Restart</button>
  <div id="status"></div>

  <script src="app.js"></script>
</body>
</html>
```

- [ ] **Step 2: Add EventSource to `app.js`**

Replace `data/app.js` with:

```js
const BAND_NAMES = ['Fatshark', 'Race', 'E', 'B', 'A'];

// SSE — update VTX Status section on each push from device
const es = new EventSource('/api/events');
es.addEventListener('state', e => {
  const s = JSON.parse(e.data);

  document.getElementById('st-link').textContent =
    s.vtxLinked ? 'OK' : '--';

  document.getElementById('st-ver').textContent =
    s.vtxSettingsValid
      ? (s.vtxSaVersion === 21 ? 'SA V2.1' : 'SA V2')
      : '--';

  document.getElementById('st-freq').textContent =
    s.vtxSettingsValid ? `${s.vtxFreqMhz} MHz` : '--';

  document.getElementById('st-power').textContent =
    s.vtxSettingsValid
      ? (s.vtxSaVersion === 21
          ? `${s.vtxPowerIndex} (${s.vtxPowerDbm} dBm)`
          : String(s.vtxPowerIndex))
      : '--';

  document.getElementById('st-srxl').textContent =
    s.srxlActive ? 'OK' : '--';
});

async function loadConfig() {
  const res = await fetch('/api/config');
  const cfg = await res.json();

  document.getElementById('band').value       = cfg.band ?? 1;
  document.getElementById('channel').value    = cfg.channel ?? 0;
  document.getElementById('powerLevel').value = cfg.powerLevel ?? 3;
  document.getElementById('wifiSsid').value   = cfg.wifiSsid ?? '';
  document.getElementById('wifiPass').value   = cfg.wifiPass ?? '';

  const tbody = document.getElementById('freqTable');
  tbody.innerHTML = '';
  (cfg.freqTable || []).forEach((row, b) => {
    const tr = document.createElement('tr');
    const th = document.createElement('td');
    th.textContent = `${b} ${BAND_NAMES[b] || ''}`;
    tr.appendChild(th);
    row.forEach((freq, c) => {
      const td = document.createElement('td');
      const input = document.createElement('input');
      input.type = 'number';
      input.id = `f_${b}_${c}`;
      input.value = freq;
      td.appendChild(input);
      tr.appendChild(td);
    });
    tbody.appendChild(tr);
  });
}

async function saveConfig() {
  const freqTable = [];
  for (let b = 0; b < 5; b++) {
    const row = [];
    for (let c = 0; c < 8; c++) {
      const el = document.getElementById(`f_${b}_${c}`);
      row.push(el ? parseInt(el.value, 10) : 0);
    }
    freqTable.push(row);
  }

  const cfg = {
    band:       parseInt(document.getElementById('band').value, 10),
    channel:    parseInt(document.getElementById('channel').value, 10),
    powerLevel: parseInt(document.getElementById('powerLevel').value, 10),
    wifiSsid:   document.getElementById('wifiSsid').value,
    wifiPass:   document.getElementById('wifiPass').value,
    freqTable,
    protocol:   'smartaudio',
  };

  const status = document.getElementById('status');
  try {
    const res = await fetch('/api/config', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(cfg),
    });
    if (res.ok) {
      status.className = 'ok';
      status.textContent = 'Saved. Device will restart.';
    } else {
      status.className = 'err';
      status.textContent = `Error: ${res.status}`;
    }
  } catch (e) {
    status.className = 'err';
    status.textContent = `Network error: ${e.message}`;
  }
}

loadConfig();
```

- [ ] **Step 3: Build and upload filesystem**

```bash
platformio run
platformio run --target uploadfs
platformio run --target upload
```

Expected: BUILD SUCCESS and successful upload.

- [ ] **Step 4: Smoke test**

1. Connect to the device's IP in a browser
2. VTX Status section shows `--` for all fields if no VTX is connected, or populated fields if a VTX responds to GET_SETTINGS at startup
3. With a VTX connected: link shows OK, frequency, power, and SA version appear within 3 startup attempts
4. Change channel from Spektrum TX — status fields update in the browser within ~1 second with no page refresh

- [ ] **Step 5: Commit**

```bash
git add data/index.html data/app.js
git commit -m "feat: add VTX Status section with SSE live updates"
```
