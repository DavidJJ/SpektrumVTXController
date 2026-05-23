# VTX Protocol Abstraction Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Introduce a `VtxProtocol` abstract base class so `main.cpp` becomes protocol-agnostic, with SmartAudio as the only working driver and header-only stubs for IRC Tramp, OpenVTX, and HDZero.

**Architecture:** A new `lib/VtxProtocol/` library defines `VtxStatus` (protocol-agnostic response struct) and the `VtxProtocol` pure virtual interface. `SmartAudio` is refactored to inherit it; three stub libraries are added. `main.cpp` holds a `VtxProtocol*` selected at boot from `config.protocol`; the loop calls only virtual methods.

**Tech Stack:** C++/Arduino, PlatformIO, ESP32-C3, Unity (tests via `platformio test --environment native`)

---

## Background / Codebase Context

- `lib/SmartAudio/src/SmartAudio.{h,cpp}` — current working VTX driver; static frame-building/parsing methods are tested; hardware I/O methods are behind `#ifndef UNIT_TEST`
- `include/vtx_state.h` — `VtxState` struct shared across `main.cpp`, `WebUI`, `Display`; currently has SA-specific fields `vtxSaVersion` and `vtxOpMode`
- `lib/WebUI/src/WebUI.cpp` — serializes `VtxState` to JSON for SSE; field names are visible in `data/app.js`
- `src/main.cpp` — `loop()` directly instantiates `SmartAudio` and passes `SaSettings` around; this is what the refactor replaces
- Tests live in `test/test_smartaudio/test_smartaudio.cpp`; run with `platformio test --environment native`
- Build the firmware with `platformio run`

---

## File Map

| Action | Path |
|--------|------|
| **Create** | `lib/VtxProtocol/src/VtxProtocol.h` |
| **Modify** | `lib/SmartAudio/src/SmartAudio.h` |
| **Modify** | `lib/SmartAudio/src/SmartAudio.cpp` |
| **Create** | `lib/IrcTramp/src/IrcTramp.h` |
| **Create** | `lib/OpenVtx/src/OpenVtx.h` |
| **Create** | `lib/HdZero/src/HdZero.h` |
| **Modify** | `include/vtx_state.h` |
| **Modify** | `lib/WebUI/src/WebUI.cpp` |
| **Modify** | `data/app.js` |
| **Modify** | `src/main.cpp` |
| **Modify** | `test/test_smartaudio/test_smartaudio.cpp` |

---

### Task 1: Create `VtxProtocol` abstract base

**Files:**
- Create: `lib/VtxProtocol/src/VtxProtocol.h`

- [ ] **Step 1: Create the file**

`lib/VtxProtocol/src/VtxProtocol.h` — complete content:

```cpp
#pragma once
#include <stdint.h>

struct VtxStatus {
    uint16_t freqMhz;
    uint8_t  powerIndex;
    uint8_t  powerDbm;         // 0 if protocol does not report dBm
    uint8_t  protocolVersion;  // e.g. 2 or 21 for SmartAudio; 0 for others
    bool     pitMode;
};

class VtxProtocol {
public:
    virtual ~VtxProtocol() = default;
    virtual void begin() = 0;
    virtual bool getSettings(VtxStatus& out) = 0;
    virtual bool setFrequency(uint16_t freqMhz, VtxStatus& out) = 0;
    virtual bool setPower(uint8_t powerIndex, VtxStatus& out) = 0;
    virtual bool setPitMode(bool enable, VtxStatus& out) = 0;
};
```

- [ ] **Step 2: Verify build**

```bash
cd /Users/davidjust/Projects/SpektrumVTXController && platformio run
```

Expected: compiles successfully. No existing code includes this file yet, so no changes cascade.

- [ ] **Step 3: Commit**

```bash
git add lib/VtxProtocol/src/VtxProtocol.h
git commit -m "feat: add VtxProtocol abstract base class and VtxStatus struct"
```

---

### Task 2: Refactor SmartAudio to inherit VtxProtocol

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.h`
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`

This task changes the public method signatures and adds `toVtxStatus` + `setPitMode`. The frame-building, CRC, and parsing internals are untouched.

- [ ] **Step 1: Replace `SmartAudio.h` with the updated version**

Complete new content of `lib/SmartAudio/src/SmartAudio.h`:

```cpp
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"

#define SA_CMD_GET_SETTINGS    0x01
#define SA_CMD_SET_POWER       0x05
#define SA_CMD_SET_FREQ        0x09
#define SA_RESPONSE_TIMEOUT_MS 100

// Internal SA response struct — not part of the public protocol interface
struct SaSettings {
    uint8_t  saVersion;
    uint8_t  channel;
    uint8_t  powerIndex;
    uint8_t  opMode;
    uint16_t freqMhz;
    uint8_t  powerDbm;
};

class SmartAudio : public VtxProtocol {
public:
    void begin() override;
    bool getSettings(VtxStatus& out) override;
    bool setFrequency(uint16_t freqMhz, VtxStatus& out) override;
    bool setPower(uint8_t powerIndex, VtxStatus& out) override;
    bool setPitMode(bool enable, VtxStatus& out) override;

    // Public static methods — unchanged signatures, still exercised by unit tests
    static uint8_t   crc8dvb(const uint8_t* data, size_t len);
    static size_t    buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz);
    static size_t    buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex);
    static size_t    buildGetSettingsFrame(uint8_t* frame, size_t frameSize);
    static bool      parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out);
    static VtxStatus toVtxStatus(const SaSettings& sa); // public for unit tests

private:
    uint8_t _lastPowerIndex = 0; // tracks last SA power index; used by setPitMode
    void sendFrame(const uint8_t* frame, size_t len);
    bool parseResponse(SaSettings& out);
};
```

- [ ] **Step 2: Update `SmartAudio.cpp`**

The file has two sections separated by `#ifndef UNIT_TEST`. `toVtxStatus` goes **before** the `#ifndef` guard (so tests can call it). The five public virtual methods go **inside** the guard (they call `sendFrame`).

Complete new content of `lib/SmartAudio/src/SmartAudio.cpp`:

```cpp
#include "SmartAudio.h"

uint8_t SmartAudio::crc8dvb(const uint8_t* data, size_t len) {
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0xD5;
            else            crc <<= 1;
        }
    }
    return crc;
}

size_t SmartAudio::buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz) {
    if (frameSize < 7) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_FREQ;
    frame[3] = 0x02;
    frame[4] = freqMhz >> 8;
    frame[5] = freqMhz & 0xFF;
    frame[6] = crc8dvb(&frame[2], 4);
    return 7;
}

size_t SmartAudio::buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex) {
    if (frameSize < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_POWER;
    frame[3] = 0x01;
    frame[4] = powerIndex;
    frame[5] = crc8dvb(&frame[2], 3);
    return 6;
}

size_t SmartAudio::buildGetSettingsFrame(uint8_t* frame, size_t frameSize) {
    if (frameSize < 5) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_GET_SETTINGS;
    frame[3] = 0x00;
    frame[4] = crc8dvb(&frame[2], 2);
    return 5;
}

bool SmartAudio::parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out) {
    if (bufLen < 8) return false;
    const uint8_t len = buf[1];
    if (len != 5 && len != 6) return false;
    if (bufLen != (size_t)(len + 3)) return false;

    const uint8_t expected_crc = crc8dvb(buf, len + 2);
    if (buf[len + 2] != expected_crc) return false;

    out.saVersion  = (len == 6) ? 21 : 2;
    out.channel    = buf[2];
    out.powerIndex = buf[3];
    out.opMode     = buf[4];
    out.freqMhz    = ((uint16_t)buf[5] << 8) | buf[6];
    out.powerDbm   = (len == 6) ? buf[7] : 0;
    return true;
}

VtxStatus SmartAudio::toVtxStatus(const SaSettings& sa) {
    VtxStatus v{};
    v.freqMhz         = sa.freqMhz;
    v.powerIndex      = sa.powerIndex;
    v.powerDbm        = sa.powerDbm;
    v.protocolVersion = sa.saVersion;
    v.pitMode         = (sa.opMode & 0x01) != 0;
    return v;
}

#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"
static HardwareSerial saSerial(1);

void SmartAudio::begin() {
    saSerial.begin(4800, SERIAL_8N1, PIN_SMARTAUDIO, PIN_SMARTAUDIO);
}

void SmartAudio::sendFrame(const uint8_t* frame, size_t len) {
    while (saSerial.available()) saSerial.read();
    saSerial.write(frame, len);
    saSerial.flush();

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

    bool found_aa = false;
    bool preamble_found = false;
    while (millis() < deadline) {
        if (!saSerial.available()) continue;
        const uint8_t b = saSerial.read();
        if (!found_aa) {
            found_aa = (b == 0xAA);
        } else if (b == 0x55) {
            preamble_found = true;
            break;
        } else {
            found_aa = (b == 0xAA);
        }
    }
    if (!preamble_found) return false;

    uint8_t buf[9];
    for (int i = 0; i < 2; i++) {
        while (!saSerial.available()) {
            if (millis() >= deadline) return false;
        }
        buf[i] = saSerial.read();
    }

    const uint8_t payload_len = buf[1];
    if (payload_len != 5 && payload_len != 6) return false;

    const uint8_t total = payload_len + 3;
    for (uint8_t i = 2; i < total; i++) {
        while (!saSerial.available()) {
            if (millis() >= deadline) return false;
        }
        buf[i] = saSerial.read();
    }

    return SmartAudio::parseSettingsBuffer(buf, total, out);
}

bool SmartAudio::getSettings(VtxStatus& out) {
    uint8_t frame[8];
    const size_t len = buildGetSettingsFrame(frame, sizeof(frame));
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setFrequency(uint16_t freqMhz, VtxStatus& out) {
    uint8_t frame[8];
    const size_t len = buildSetFreqFrame(frame, sizeof(frame), freqMhz);
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setPower(uint8_t powerIndex, VtxStatus& out) {
    uint8_t frame[8];
    const size_t len = buildSetPowerFrame(frame, sizeof(frame), powerIndex);
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    _lastPowerIndex = powerIndex;
    out = toVtxStatus(sa);
    return true;
}

bool SmartAudio::setPitMode(bool enable, VtxStatus& out) {
    // Enter pit mode by sending power=0; exit by restoring last power index
    const uint8_t powerToSend = enable ? 0 : _lastPowerIndex;
    uint8_t frame[8];
    const size_t len = buildSetPowerFrame(frame, sizeof(frame), powerToSend);
    if (len == 0) return false;
    sendFrame(frame, len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}
#endif
```

- [ ] **Step 3: Run existing tests — expect all pass**

```bash
cd /Users/davidjust/Projects/SpektrumVTXController && platformio test --environment native
```

Expected: all 49 existing tests pass. The static methods used by `test_smartaudio` are unchanged.

- [ ] **Step 4: Build firmware — expect success**

```bash
platformio run
```

Expected: compiles. `main.cpp` still uses the old `SaSettings` API so this will produce compile errors — note them, they will be fixed in Task 6. If the only errors are in `main.cpp`, proceed.

Actually: `main.cpp` includes `SmartAudio.h` which now has changed signatures. The build **will** fail on `main.cpp`. That is expected and will be fixed in Task 6. Verify the error is only in `main.cpp`, not in the SmartAudio library itself.

- [ ] **Step 5: Commit**

```bash
git add lib/SmartAudio/src/SmartAudio.h lib/SmartAudio/src/SmartAudio.cpp
git commit -m "feat: refactor SmartAudio to inherit VtxProtocol; add toVtxStatus and setPitMode"
```

---

### Task 3: Add `toVtxStatus` unit tests

**Files:**
- Modify: `test/test_smartaudio/test_smartaudio.cpp`

- [ ] **Step 1: Add two test functions before `int main(...)`**

In `test/test_smartaudio/test_smartaudio.cpp`, insert these two functions immediately before the `int main(int argc, char **argv)` line:

```cpp
void test_toVtxStatus_sa_v2_fields() {
    SaSettings sa{};
    sa.saVersion  = 2;
    sa.channel    = 3;
    sa.powerIndex = 2;
    sa.opMode     = 0x00;  // pit mode off
    sa.freqMhz    = 5800;
    sa.powerDbm   = 0;

    VtxStatus v = SmartAudio::toVtxStatus(sa);

    TEST_ASSERT_EQUAL_UINT16(5800, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(2,    v.powerIndex);
    TEST_ASSERT_EQUAL_UINT8(2,    v.protocolVersion);
    TEST_ASSERT_EQUAL_UINT8(0,    v.powerDbm);
    TEST_ASSERT_FALSE(v.pitMode);
}

void test_toVtxStatus_sa_v21_fields() {
    SaSettings sa{};
    sa.saVersion  = 21;
    sa.channel    = 5;
    sa.powerIndex = 3;
    sa.opMode     = 0x01;  // bit 0 = pit mode on
    sa.freqMhz    = 5658;
    sa.powerDbm   = 25;

    VtxStatus v = SmartAudio::toVtxStatus(sa);

    TEST_ASSERT_EQUAL_UINT16(5658, v.freqMhz);
    TEST_ASSERT_EQUAL_UINT8(3,     v.powerIndex);
    TEST_ASSERT_EQUAL_UINT8(21,    v.protocolVersion);
    TEST_ASSERT_EQUAL_UINT8(25,    v.powerDbm);
    TEST_ASSERT_TRUE(v.pitMode);
}
```

- [ ] **Step 2: Register the tests in `main()`**

In the `main()` function, add before `return UNITY_END();`:

```cpp
RUN_TEST(test_toVtxStatus_sa_v2_fields);
RUN_TEST(test_toVtxStatus_sa_v21_fields);
```

- [ ] **Step 3: Run tests — expect all pass**

```bash
cd /Users/davidjust/Projects/SpektrumVTXController && platformio test --environment native
```

Expected: 51 tests, all pass. The two new tests call `SmartAudio::toVtxStatus` which is compiled outside `#ifndef UNIT_TEST` and is fully testable in the native environment.

- [ ] **Step 4: Commit**

```bash
git add test/test_smartaudio/test_smartaudio.cpp
git commit -m "test: add toVtxStatus conversion tests for SA V2 and V2.1"
```

---

### Task 4: Create stub libraries

**Files:**
- Create: `lib/IrcTramp/src/IrcTramp.h`
- Create: `lib/OpenVtx/src/OpenVtx.h`
- Create: `lib/HdZero/src/HdZero.h`

All stubs are header-only. Every operation returns `false`; `begin()` does nothing. If a user configures an unimplemented protocol, the VTX link never establishes and the OLED shows "No VTX".

- [ ] **Step 1: Create `lib/IrcTramp/src/IrcTramp.h`**

```cpp
#pragma once
#include "VtxProtocol.h"

class IrcTramp : public VtxProtocol {
public:
    void begin() override {}
    bool getSettings(VtxStatus& out) override        { return false; }
    bool setFrequency(uint16_t, VtxStatus&) override { return false; }
    bool setPower(uint8_t, VtxStatus&) override      { return false; }
    bool setPitMode(bool, VtxStatus&) override       { return false; }
};
```

- [ ] **Step 2: Create `lib/OpenVtx/src/OpenVtx.h`**

```cpp
#pragma once
#include "VtxProtocol.h"

class OpenVtx : public VtxProtocol {
public:
    void begin() override {}
    bool getSettings(VtxStatus& out) override        { return false; }
    bool setFrequency(uint16_t, VtxStatus&) override { return false; }
    bool setPower(uint8_t, VtxStatus&) override      { return false; }
    bool setPitMode(bool, VtxStatus&) override       { return false; }
};
```

- [ ] **Step 3: Create `lib/HdZero/src/HdZero.h`**

```cpp
#pragma once
#include "VtxProtocol.h"

class HdZero : public VtxProtocol {
public:
    void begin() override {}
    bool getSettings(VtxStatus& out) override        { return false; }
    bool setFrequency(uint16_t, VtxStatus&) override { return false; }
    bool setPower(uint8_t, VtxStatus&) override      { return false; }
    bool setPitMode(bool, VtxStatus&) override       { return false; }
};
```

- [ ] **Step 4: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.h lib/OpenVtx/src/OpenVtx.h lib/HdZero/src/HdZero.h
git commit -m "feat: add IrcTramp, OpenVtx, HdZero stub protocol drivers"
```

---

### Task 5: Update `VtxState`, `WebUI.cpp`, and `app.js`

**Files:**
- Modify: `include/vtx_state.h`
- Modify: `lib/WebUI/src/WebUI.cpp`
- Modify: `data/app.js`

These three changes are a single rename (`vtxSaVersion` → `vtxProtocolVersion`) and removal of `vtxOpMode` that must stay consistent across all three files.

- [ ] **Step 1: Update `include/vtx_state.h`**

Replace the complete file with:

```cpp
#pragma once
#include <stdint.h>

struct VtxState {
    uint8_t  srxlBand;          // Spektrum band index (0=Fatshark,1=Race,2=E,3=B,4=A)
    uint8_t  srxlChannel;       // Spektrum channel index 0–7
    uint8_t  powerLevel;        // Spektrum power index (0=Off … 7=Manual)
    bool     pitMode;
    uint16_t activeFreqMhz;     // Resolved frequency from config table
    bool     vtxLinked;         // True when vtxSettingsValid and within LINK_TIMEOUT_MS
    uint32_t vtxLastRxMs;       // millis() of last protocol response
    bool     srxlActive;        // True if SRXL2 data received recently
    uint32_t srxlLastRxMs;      // millis() of last SRXL2 VTX packet

    // VTX-confirmed state (populated from protocol response frames)
    bool     vtxSettingsValid;
    uint8_t  vtxProtocolVersion; // e.g. 2 or 21 for SmartAudio; 0 for others
    uint16_t vtxFreqMhz;
    uint8_t  vtxPowerIndex;
    uint8_t  vtxPowerDbm;        // dBm (SmartAudio V2.1 only); 0 otherwise
};
```

- [ ] **Step 2: Update `serializeState()` in `lib/WebUI/src/WebUI.cpp`**

Find the `serializeState` function (lines 15–28 in the current file). Replace it with:

```cpp
static String serializeState(const VtxState& s) {
    JsonDocument doc;
    doc["vtxLinked"]           = s.vtxLinked;
    doc["vtxSettingsValid"]    = s.vtxSettingsValid;
    doc["vtxProtocolVersion"]  = s.vtxProtocolVersion;
    doc["vtxFreqMhz"]          = s.vtxFreqMhz;
    doc["vtxPowerIndex"]       = s.vtxPowerIndex;
    doc["vtxPowerDbm"]         = s.vtxPowerDbm;
    doc["srxlActive"]          = s.srxlActive;
    String body;
    serializeJson(doc, body);
    return body;
}
```

Note: `vtxSaVersion` is renamed to `vtxProtocolVersion`; `vtxOpMode` is removed.

- [ ] **Step 3: Update `data/app.js`**

Find the SSE state handler. There are two references to `s.vtxSaVersion`. Replace both:

Change:
```javascript
var ver = s.vtxSaVersion === 21 ? 'SA V2.1' : 'SA V2';
```
To:
```javascript
var ver = s.vtxProtocolVersion === 21 ? 'SA V2.1' : 'SA V2';
```

Change:
```javascript
    document.getElementById('st-power').textContent =
      s.vtxSaVersion === 21
        ? s.vtxPowerIndex + ' (' + s.vtxPowerDbm + ' dBm)'
        : String(s.vtxPowerIndex);
```
To:
```javascript
    document.getElementById('st-power').textContent =
      s.vtxProtocolVersion === 21
        ? s.vtxPowerIndex + ' (' + s.vtxPowerDbm + ' dBm)'
        : String(s.vtxPowerIndex);
```

- [ ] **Step 4: Run tests — expect all pass**

```bash
cd /Users/davidjust/Projects/SpektrumVTXController && platformio test --environment native
```

Expected: 51 tests pass. `VtxState` is not directly used by any unit tests, but a compile failure here would indicate a missed reference.

- [ ] **Step 5: Commit**

```bash
git add include/vtx_state.h lib/WebUI/src/WebUI.cpp data/app.js
git commit -m "refactor: rename vtxSaVersion→vtxProtocolVersion, remove vtxOpMode from VtxState"
```

---

### Task 6: Update `main.cpp` — protocol selection and protocol-agnostic loop

**Files:**
- Modify: `src/main.cpp`

This is the integration task. Replace the complete file content with the version below. Key changes from the current file:
- `SmartAudio smartaudio` → four static driver instances + `VtxProtocol* vtx`
- Protocol selection block added after `store.load(config)` in `setup()`
- `applySettings()` takes `VtxStatus` instead of `SaSettings`
- All `smartaudio.getSettings/setFrequency/setPower` calls → `vtx->` virtual calls
- `setPitMode` is now actually called when `pkt.pit` changes
- `SaSettings s{}` locals → `VtxStatus vs{}`

- [ ] **Step 1: Replace `src/main.cpp` with the updated version**

```cpp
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
static IrcTramp   trampDriver;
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
    pinMode(PIN_LED,    OUTPUT);
    pinMode(PIN_BUTTON, INPUT);
    digitalWrite(PIN_LED, HIGH);

    display.begin();
    display.showMessage("Mounting FS...");

    store.begin();
    store.load(config);

    // Select output protocol based on config
    if      (strcmp(config.protocol, "tramp")   == 0) vtx = &trampDriver;
    else if (strcmp(config.protocol, "openvtx") == 0) vtx = &openVtxDriver;
    else if (strcmp(config.protocol, "hdzero")  == 0) vtx = &hdZeroDriver;
    // default: saDriver (set at declaration)

    state.srxlBand      = config.band;
    state.srxlChannel   = config.channel;
    state.powerLevel    = config.powerLevel;
    state.activeFreqMhz = config.freqTable[config.band][config.channel];

    display.showMessage("Starting WiFi...", config.wifiSsid);
    const bool forceAp = (strcmp(config.wifiMode, "client") != 0);
    const bool sta = wifi.begin(config.wifiSsid, config.wifiPass,
                                config.apSsid,   config.apPass, config.apChannel,
                                forceAp);

    Serial.printf("IP: %s  mode: %s\n", wifi.localIp(), sta ? "STA" : "AP");
    display.showWifiInfo(wifi.ssid(), wifi.localIp());

    web_ui.begin(&config, &store, &state);

    srxl2.begin();
    vtx->begin();

    // Probe VTX for initial state — up to 3 attempts
    for (int i = 0; i < 3 && !state.vtxSettingsValid; i++) {
        VtxStatus vs{};
        if (vtx->getSettings(vs)) {
            applySettings(state, vs);
            state.vtxLastRxMs = millis();
        } else if (i < 2) {
            delay(200);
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

    // Apply VTX settings submitted from the web UI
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
        if (vtx->setFrequency(freq, vs)) {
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
```

- [ ] **Step 2: Build firmware**

```bash
cd /Users/davidjust/Projects/SpektrumVTXController && platformio run
```

Expected: compiles and links successfully with no errors.

- [ ] **Step 3: Run full test suite**

```bash
platformio test --environment native
```

Expected: 51 tests pass.

- [ ] **Step 4: Commit**

```bash
git add src/main.cpp
git commit -m "feat: wire VtxProtocol* into main.cpp; protocol selected at boot from config"
```

---

## Self-Review

**Spec coverage:**
- ✅ `lib/VtxProtocol/` with `VtxStatus` + `VtxProtocol` abstract class — Task 1
- ✅ `SmartAudio` inherits `VtxProtocol`, `toVtxStatus` public static, `setPitMode` — Task 2
- ✅ Conversion from `SaSettings` → `VtxStatus` lives inside SmartAudio — Task 2
- ✅ `toVtxStatus` tests — Task 3
- ✅ IrcTramp, OpenVtx, HdZero stubs — Task 4
- ✅ `vtxSaVersion` → `vtxProtocolVersion`, `vtxOpMode` removed — Task 5
- ✅ `main.cpp` uses `VtxProtocol*`, boot-time selection, `applySettings(VtxStatus)` — Task 6
- ✅ `setPitMode` actually called in loop — Task 6

**Placeholder scan:** No TBDs. All code blocks are complete.

**Type consistency:**
- `VtxStatus` defined in Task 1, used in Tasks 2, 3, 5, 6 — consistent
- `VtxProtocol*` set in Task 4's stubs, consumed in Task 6's main — consistent
- `vtxProtocolVersion` renamed in Task 5 (vtx_state.h, WebUI.cpp, app.js), populated in Task 6's `applySettings` — consistent
