# IrcTramp Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement the IRC Tramp VTX protocol as a fully-tested `IrcTramp` class that satisfies the `VtxProtocol` interface, faithfully matching Betaflight's `vtx_tramp.c` wire protocol.

**Architecture:** Static frame-building and response-parsing methods are unit-testable in the native build (no hardware). Runtime UART I/O is guarded by `#ifndef UNIT_TEST`, identical to SmartAudio. A `TrampSettings` intermediate struct (analogous to `SaSettings`) bridges raw wire values to `VtxStatus`, with `toVtxStatus()` doing the power-index reverse-lookup via `VtxConfig`.

**Tech Stack:** C++17, Arduino/ESP-IDF on ESP32-C3, PlatformIO, Unity test framework.

---

## File Map

| File | Action | Responsibility |
|---|---|---|
| `include/pins.h` | Modify | Rename `PIN_SMARTAUDIO_TX/RX` → `PIN_VTXOUTPUT_TX/RX` |
| `lib/SmartAudio/src/SmartAudio.cpp` | Modify | Update 2 references to renamed pin constants |
| `lib/IrcTramp/src/IrcTramp.h` | Rewrite stub | `TrampSettings` struct + full class declaration |
| `lib/IrcTramp/src/IrcTramp.cpp` | Create | All implementation; runtime code under `#ifndef UNIT_TEST` |
| `test/test_irctramp/test_irctramp.cpp` | Create | Unit tests for static methods + `toVtxStatus` |

---

## Protocol Reference (do not look this up elsewhere)

All Tramp frames are exactly **16 bytes**:
```
[0x0F][cmd][param_lo][param_hi][0x00×10][checksum][0x00]
```
- **checksum** = sum of bytes **1–13** (excludes byte 0), truncated to uint8
- `param` is little-endian uint16 at bytes 2–3; bytes 4–13 are zero

| Method | cmd | param |
|---|---|---|
| `getSettings()` | `'v'` 0x76 | 0 |
| `setFrequency(MHz)` | `'F'` 0x46 | MHz LE |
| `setPower(idx)` | `'P'` 0x50 | `vtxPowerMap[idx].outputValue` mW LE |
| `setPitMode(true)` | `'I'` 0x49 | 0 (active=off → pit on) |
| `setPitMode(false)` | `'I'` 0x49 | 1 (active=on → pit off) |

**`'v'` response layout:**
```
byte 0:   0x0F
byte 1:   'v'
bytes 2–3: freq MHz, LE
bytes 4–5: confPower mW, LE
byte 6:   controlMode (ignored)
byte 7:   pitMode (0x00=normal, 0x01=pit)
bytes 8–9: actualPower mW (ignored)
bytes 10–13: reserved
byte 14:  checksum
byte 15:  0x00
```

**Validation:** byte 0 == 0x0F, byte 1 == `'v'`, byte 15 == 0x00, checksum matches.

**UART:** 9600 baud, 8N1, `HardwareSerial(1)` (UART1), `PIN_VTXOUTPUT_TX` (GPIO3), `PIN_VTXOUTPUT_RX` (GPIO4). Response timeout: 200 ms.

---

## Task 1: Rename VTX output pins

**Files:**
- Modify: `include/pins.h`
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`

- [ ] **Step 1: Update pins.h**

Replace the two SmartAudio pin definitions with protocol-agnostic names. The GPIO numbers stay the same.

```cpp
// include/pins.h  (full file after change)
#pragma once

#define PIN_OLED_SDA   5
#define PIN_OLED_SCL   6
#define PIN_LED        8   // Active low
#define PIN_BUTTON     9   // Active low, pulled high
#define PIN_SRXL2_TX      1   // UART0 TX → receiver SRXL2 wire
#define PIN_SRXL2_RX      0   // UART0 RX ← receiver SRXL2 wire (loopback from TX pin)
#define PIN_VTXOUTPUT_TX  3   // UART1 TX → VTX wire (SmartAudio or Tramp)
#define PIN_VTXOUTPUT_RX  4   // UART1 RX ← VTX wire (loopback / Tramp RX)
```

- [ ] **Step 2: Update SmartAudio.cpp**

In `lib/SmartAudio/src/SmartAudio.cpp`, find the `begin()` function and update the two pin references:

```cpp
// Before:
saSerial.begin(4800, SERIAL_8N2, PIN_SMARTAUDIO_RX, PIN_SMARTAUDIO_TX);
// After:
saSerial.begin(4800, SERIAL_8N2, PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX);
```

- [ ] **Step 3: Verify build**

```bash
platformio run --environment esp32-c3-devkitm-1 2>&1 | tail -5
```

Expected: `SUCCESS` with no errors about undefined identifiers.

- [ ] **Step 4: Run existing tests to confirm no regression**

```bash
platformio test --environment native 2>&1 | tail -10
```

Expected: all existing native tests `PASSED`.

- [ ] **Step 5: Commit**

```bash
git add include/pins.h lib/SmartAudio/src/SmartAudio.cpp
git commit -m "refactor: rename PIN_SMARTAUDIO_TX/RX to PIN_VTXOUTPUT_TX/RX

Only one VTX protocol is active at a time; these pins are
protocol-agnostic. IrcTramp will share the same UART1 pins.

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 2: IrcTramp header + compiling stub

**Files:**
- Rewrite: `lib/IrcTramp/src/IrcTramp.h`
- Create: `lib/IrcTramp/src/IrcTramp.cpp`
- Create: `test/test_irctramp/test_irctramp.cpp`

- [ ] **Step 1: Write IrcTramp.h**

```cpp
// lib/IrcTramp/src/IrcTramp.h
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"
#include "VtxConfig.h"

#define TRAMP_FRAME_LEN          16
#define TRAMP_SYNC_START         0x0F
#define TRAMP_SYNC_STOP          0x00
#define TRAMP_CMD_GET_CONFIG     'v'
#define TRAMP_CMD_SET_FREQ       'F'
#define TRAMP_CMD_SET_POWER      'P'
#define TRAMP_CMD_SET_ACTIVE     'I'
#define TRAMP_RESPONSE_TIMEOUT_MS 200

// Intermediate parsed struct — mirrors Betaflight's in-memory representation
struct TrampSettings {
    uint16_t freqMhz;
    uint16_t confPowerMw;
    bool     pitMode;
};

class IrcTramp : public VtxProtocol {
public:
    explicit IrcTramp(const VtxConfig& cfg);

    void begin() override;
    bool getSettings(VtxStatus& out) override;
    bool setChannel(uint8_t band, uint8_t channel, VtxStatus& out) override;
    bool setFrequency(uint16_t freqMhz, VtxStatus& out) override;
    bool setPower(uint8_t powerIndex, VtxStatus& out) override;
    bool setPitMode(bool enable, VtxStatus& out) override;

    // Static — unit-testable in native build without hardware
    static void    buildFrame(uint8_t* frame, uint8_t cmd, uint16_t param = 0);
    static uint8_t checksum(const uint8_t* frame);
    static bool    parseConfigResponse(const uint8_t* frame, TrampSettings& out);
    VtxStatus      toVtxStatus(const TrampSettings& ts) const;  // public for unit tests

private:
    const VtxConfig& _cfg;
    void sendFrame(const uint8_t* frame);
    bool parseResponse(TrampSettings& ts);
};
```

- [ ] **Step 2: Write IrcTramp.cpp stub (compiles, all methods are no-ops)**

```cpp
// lib/IrcTramp/src/IrcTramp.cpp
#include "IrcTramp.h"
#include <string.h>

IrcTramp::IrcTramp(const VtxConfig& cfg) : _cfg(cfg) {}

uint8_t IrcTramp::checksum(const uint8_t* frame) {
    return 0;  // TODO
}

void IrcTramp::buildFrame(uint8_t* frame, uint8_t cmd, uint16_t param) {
    (void)frame; (void)cmd; (void)param;  // TODO
}

bool IrcTramp::parseConfigResponse(const uint8_t* frame, TrampSettings& out) {
    (void)frame; (void)out;
    return false;  // TODO
}

VtxStatus IrcTramp::toVtxStatus(const TrampSettings& ts) const {
    (void)ts;
    return VtxStatus{};  // TODO
}

#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"

static HardwareSerial trampSerial(1);

void IrcTramp::begin() {}
void IrcTramp::sendFrame(const uint8_t* frame) { (void)frame; }
bool IrcTramp::parseResponse(TrampSettings& ts) { (void)ts; return false; }
bool IrcTramp::getSettings(VtxStatus& out)                          { (void)out; return false; }
bool IrcTramp::setFrequency(uint16_t f, VtxStatus& out)             { (void)f; (void)out; return false; }
bool IrcTramp::setPower(uint8_t i, VtxStatus& out)                  { (void)i; (void)out; return false; }
bool IrcTramp::setPitMode(bool e, VtxStatus& out)                   { (void)e; (void)out; return false; }
bool IrcTramp::setChannel(uint8_t b, uint8_t c, VtxStatus& out)    { (void)b; (void)c; (void)out; return false; }
#endif
```

- [ ] **Step 3: Create test scaffold**

```cpp
// test/test_irctramp/test_irctramp.cpp
#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "IrcTramp.h"

void setUp() {}
void tearDown() {}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    return UNITY_END();
}
```

- [ ] **Step 4: Verify native build compiles and test suite runs (0 tests, no failures)**

```bash
platformio test --environment native 2>&1 | tail -15
```

Expected: `native:test_irctramp PASSED` (0 tests, no errors).

- [ ] **Step 5: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.h lib/IrcTramp/src/IrcTramp.cpp test/test_irctramp/test_irctramp.cpp
git commit -m "feat: add IrcTramp header, stub implementation, and test scaffold

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 3: TDD — checksum

**Files:**
- Modify: `test/test_irctramp/test_irctramp.cpp`
- Modify: `lib/IrcTramp/src/IrcTramp.cpp`

- [ ] **Step 1: Write failing tests**

Add these tests to `test_irctramp.cpp` (above `main()`):

```cpp
void test_checksum_get_config_frame() {
    // 'v' frame: byte1='v'=0x76, bytes 2-13=0x00
    // checksum = sum(bytes 1-13) = 0x76
    uint8_t frame[TRAMP_FRAME_LEN] = {};
    frame[0] = TRAMP_SYNC_START;
    frame[1] = TRAMP_CMD_GET_CONFIG;
    TEST_ASSERT_EQUAL_HEX8(0x76, IrcTramp::checksum(frame));
}

void test_checksum_set_freq_frame() {
    // 'F' frame with 5800 MHz: byte1=0x46, byte2=0xA8, byte3=0x16
    // checksum = 0x46 + 0xA8 + 0x16 = 0x104 → truncated = 0x04
    uint8_t frame[TRAMP_FRAME_LEN] = {};
    frame[0] = TRAMP_SYNC_START;
    frame[1] = TRAMP_CMD_SET_FREQ;  // 'F' = 0x46
    frame[2] = 0xA8;  // 5800 & 0xFF
    frame[3] = 0x16;  // 5800 >> 8
    TEST_ASSERT_EQUAL_HEX8(0x04, IrcTramp::checksum(frame));
}

void test_checksum_excludes_byte0() {
    // Two frames identical except byte 0 — checksum must be the same
    uint8_t frameA[TRAMP_FRAME_LEN] = {};
    uint8_t frameB[TRAMP_FRAME_LEN] = {};
    frameA[0] = 0x0F;  frameA[1] = 'v';
    frameB[0] = 0xFF;  frameB[1] = 'v';  // different sync byte, same payload
    TEST_ASSERT_EQUAL_HEX8(IrcTramp::checksum(frameA), IrcTramp::checksum(frameB));
}
```

Register in `main()`:
```cpp
RUN_TEST(test_checksum_get_config_frame);
RUN_TEST(test_checksum_set_freq_frame);
RUN_TEST(test_checksum_excludes_byte0);
```

- [ ] **Step 2: Run to verify they fail**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 3 FAILs (checksum returns 0).

- [ ] **Step 3: Implement checksum**

In `lib/IrcTramp/src/IrcTramp.cpp`, replace the stub:

```cpp
uint8_t IrcTramp::checksum(const uint8_t* frame) {
    uint8_t ck = 0;
    for (int i = 1; i < 14; i++) ck += frame[i];
    return ck;
}
```

- [ ] **Step 4: Run to verify they pass**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 3 PASSes.

- [ ] **Step 5: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.cpp test/test_irctramp/test_irctramp.cpp
git commit -m "feat: implement IrcTramp::checksum (sum bytes 1-13, matches vtx_tramp.c)

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 4: TDD — buildFrame

**Files:**
- Modify: `test/test_irctramp/test_irctramp.cpp`
- Modify: `lib/IrcTramp/src/IrcTramp.cpp`

- [ ] **Step 1: Write failing tests**

Add to `test_irctramp.cpp`:

```cpp
void test_build_frame_sync_bytes() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    TEST_ASSERT_EQUAL_HEX8(0x0F, frame[0]);   // sync start
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[15]);  // sync stop
}

void test_build_frame_get_config_cmd() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    TEST_ASSERT_EQUAL_HEX8('v', frame[1]);
}

void test_build_frame_get_config_payload_zeros() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    for (int i = 2; i <= 13; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x00, frame[i]);
    }
}

void test_build_frame_set_freq_encoding() {
    // 5800 MHz = 0x16A8 little-endian: byte2=0xA8, byte3=0x16
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_FREQ, 5800);
    TEST_ASSERT_EQUAL_HEX8('F',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA8, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x16, frame[3]);
    for (int i = 4; i <= 13; i++) TEST_ASSERT_EQUAL_HEX8(0x00, frame[i]);
}

void test_build_frame_set_power_encoding() {
    // 200 mW = 0x00C8 little-endian: byte2=0xC8, byte3=0x00
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_POWER, 200);
    TEST_ASSERT_EQUAL_HEX8('P',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0xC8, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);
}

void test_build_frame_set_pit_on() {
    // pit mode on → active=0
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_ACTIVE, 0);
    TEST_ASSERT_EQUAL_HEX8('I',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);
}

void test_build_frame_set_pit_off() {
    // pit mode off → active=1
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_ACTIVE, 1);
    TEST_ASSERT_EQUAL_HEX8('I',  frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, frame[3]);
}

void test_build_frame_checksum_correct() {
    uint8_t frame[TRAMP_FRAME_LEN];
    IrcTramp::buildFrame(frame, TRAMP_CMD_SET_FREQ, 5800);
    // checksum = 'F' + 0xA8 + 0x16 = 0x46+0xA8+0x16 = 0x104 → 0x04
    TEST_ASSERT_EQUAL_HEX8(0x04, frame[14]);
}
```

Register in `main()`:
```cpp
RUN_TEST(test_build_frame_sync_bytes);
RUN_TEST(test_build_frame_get_config_cmd);
RUN_TEST(test_build_frame_get_config_payload_zeros);
RUN_TEST(test_build_frame_set_freq_encoding);
RUN_TEST(test_build_frame_set_power_encoding);
RUN_TEST(test_build_frame_set_pit_on);
RUN_TEST(test_build_frame_set_pit_off);
RUN_TEST(test_build_frame_checksum_correct);
```

- [ ] **Step 2: Run to verify they fail**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 8 FAILs.

- [ ] **Step 3: Implement buildFrame**

In `lib/IrcTramp/src/IrcTramp.cpp`, replace the stub:

```cpp
void IrcTramp::buildFrame(uint8_t* frame, uint8_t cmd, uint16_t param) {
    memset(frame, 0, TRAMP_FRAME_LEN);
    frame[0]  = TRAMP_SYNC_START;
    frame[1]  = cmd;
    frame[2]  = param & 0xFF;
    frame[3]  = (param >> 8) & 0xFF;
    frame[14] = checksum(frame);
    frame[15] = TRAMP_SYNC_STOP;
}
```

- [ ] **Step 4: Run to verify they pass**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 11 PASSes (8 new + 3 from Task 3).

- [ ] **Step 5: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.cpp test/test_irctramp/test_irctramp.cpp
git commit -m "feat: implement IrcTramp::buildFrame (16-byte fixed Tramp frame)

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 5: TDD — parseConfigResponse

**Files:**
- Modify: `test/test_irctramp/test_irctramp.cpp`
- Modify: `lib/IrcTramp/src/IrcTramp.cpp`

- [ ] **Step 1: Write failing tests**

Add a helper above the test functions in `test_irctramp.cpp`:

```cpp
// Builds a valid 'v' response frame. Call IrcTramp::buildFrame for checksum logic.
static void make_v_response(uint8_t* buf, uint16_t freqMhz, uint16_t powerMw, bool pitMode) {
    memset(buf, 0, TRAMP_FRAME_LEN);
    buf[0]  = 0x0F;
    buf[1]  = 'v';
    buf[2]  = freqMhz  & 0xFF;
    buf[3]  = (freqMhz  >> 8) & 0xFF;
    buf[4]  = powerMw  & 0xFF;
    buf[5]  = (powerMw  >> 8) & 0xFF;
    buf[6]  = 0x00;  // controlMode
    buf[7]  = pitMode ? 0x01 : 0x00;
    buf[14] = IrcTramp::checksum(buf);
    buf[15] = 0x00;
}
```

Add tests:

```cpp
void test_parse_config_response_valid_fields() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    TrampSettings ts{};
    TEST_ASSERT_TRUE(IrcTramp::parseConfigResponse(buf, ts));
    TEST_ASSERT_EQUAL_UINT16(5800, ts.freqMhz);
    TEST_ASSERT_EQUAL_UINT16(200,  ts.confPowerMw);
    TEST_ASSERT_FALSE(ts.pitMode);
}

void test_parse_config_response_pit_mode_on() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5658, 100, true);
    TrampSettings ts{};
    TEST_ASSERT_TRUE(IrcTramp::parseConfigResponse(buf, ts));
    TEST_ASSERT_EQUAL_UINT16(5658, ts.freqMhz);
    TEST_ASSERT_TRUE(ts.pitMode);
}

void test_parse_config_response_bad_checksum() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[14] ^= 0xFF;  // corrupt checksum
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_parse_config_response_wrong_sync_start() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[0] = 0xAA;  // wrong sync start
    buf[14] = IrcTramp::checksum(buf);  // recompute so only sync is wrong
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_parse_config_response_wrong_cmd_byte() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[1] = 'r';  // wrong response type
    buf[14] = IrcTramp::checksum(buf);
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}

void test_parse_config_response_wrong_sync_stop() {
    uint8_t buf[TRAMP_FRAME_LEN];
    make_v_response(buf, 5800, 200, false);
    buf[15] = 0xFF;  // wrong sync stop
    TrampSettings ts{};
    TEST_ASSERT_FALSE(IrcTramp::parseConfigResponse(buf, ts));
}
```

Register in `main()`:
```cpp
RUN_TEST(test_parse_config_response_valid_fields);
RUN_TEST(test_parse_config_response_pit_mode_on);
RUN_TEST(test_parse_config_response_bad_checksum);
RUN_TEST(test_parse_config_response_wrong_sync_start);
RUN_TEST(test_parse_config_response_wrong_cmd_byte);
RUN_TEST(test_parse_config_response_wrong_sync_stop);
```

- [ ] **Step 2: Run to verify they fail**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 6 FAILs.

- [ ] **Step 3: Implement parseConfigResponse**

In `lib/IrcTramp/src/IrcTramp.cpp`, replace the stub:

```cpp
bool IrcTramp::parseConfigResponse(const uint8_t* frame, TrampSettings& out) {
    if (frame[0]  != TRAMP_SYNC_START)     return false;
    if (frame[1]  != TRAMP_CMD_GET_CONFIG) return false;
    if (frame[15] != TRAMP_SYNC_STOP)      return false;
    if (frame[14] != checksum(frame))      return false;
    out.freqMhz     = static_cast<uint16_t>(frame[2]) | (static_cast<uint16_t>(frame[3]) << 8);
    out.confPowerMw = static_cast<uint16_t>(frame[4]) | (static_cast<uint16_t>(frame[5]) << 8);
    out.pitMode     = frame[7] != 0;
    return true;
}
```

- [ ] **Step 4: Run to verify they pass**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 17 PASSes (6 new + 11 from Tasks 3–4).

- [ ] **Step 5: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.cpp test/test_irctramp/test_irctramp.cpp
git commit -m "feat: implement IrcTramp::parseConfigResponse ('v' frame validation and parsing)

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 6: TDD — toVtxStatus

**Files:**
- Modify: `test/test_irctramp/test_irctramp.cpp`
- Modify: `lib/IrcTramp/src/IrcTramp.cpp`

- [ ] **Step 1: Write failing tests**

Add to `test_irctramp.cpp`:

```cpp
void test_to_vtx_status_freq_and_pit() {
    VtxConfig cfg;
    cfg.loadDefaults();
    IrcTramp tramp(cfg);
    TrampSettings ts{ .freqMhz = 5800, .confPowerMw = 0, .pitMode = true };
    VtxStatus v = tramp.toVtxStatus(ts);
    TEST_ASSERT_EQUAL_UINT16(5800, v.freqMhz);
    TEST_ASSERT_TRUE(v.pitMode);
    TEST_ASSERT_EQUAL_UINT8(0,  v.powerDbm);
    TEST_ASSERT_EQUAL_UINT8(0,  v.protocolVersion);
}

void test_to_vtx_status_power_index_lookup() {
    VtxConfig cfg;
    cfg.loadDefaults();
    // Default power map: index 5 has outputValue=3 (=200 per defaults in VtxConfig.cpp)
    // We override index 2 to 100 mW for a clean test
    cfg.vtxPowerMap[2].outputValue = 100;
    IrcTramp tramp(cfg);
    TrampSettings ts{ .freqMhz = 5800, .confPowerMw = 100, .pitMode = false };
    VtxStatus v = tramp.toVtxStatus(ts);
    TEST_ASSERT_EQUAL_UINT8(2, v.powerIndex);
}

void test_to_vtx_status_power_index_no_match_returns_zero() {
    VtxConfig cfg;
    cfg.loadDefaults();
    IrcTramp tramp(cfg);
    // 999 mW is not in any default map entry
    TrampSettings ts{ .freqMhz = 5800, .confPowerMw = 999, .pitMode = false };
    VtxStatus v = tramp.toVtxStatus(ts);
    TEST_ASSERT_EQUAL_UINT8(0, v.powerIndex);
}
```

Register in `main()`:
```cpp
RUN_TEST(test_to_vtx_status_freq_and_pit);
RUN_TEST(test_to_vtx_status_power_index_lookup);
RUN_TEST(test_to_vtx_status_power_index_no_match_returns_zero);
```

- [ ] **Step 2: Run to verify they fail**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 3 FAILs.

- [ ] **Step 3: Implement toVtxStatus**

In `lib/IrcTramp/src/IrcTramp.cpp`, replace the stub:

```cpp
VtxStatus IrcTramp::toVtxStatus(const TrampSettings& ts) const {
    VtxStatus v{};
    v.freqMhz        = ts.freqMhz;
    v.pitMode        = ts.pitMode;
    v.powerDbm       = 0;
    v.protocolVersion = 0;
    v.powerIndex     = 0;
    for (uint8_t i = 0; i < VTX_POWER_LEVELS; i++) {
        if (_cfg.vtxPowerMap[i].outputValue == ts.confPowerMw) {
            v.powerIndex = i;
            break;
        }
    }
    return v;
}
```

- [ ] **Step 4: Run to verify they pass**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -15
```

Expected: 20 PASSes.

- [ ] **Step 5: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.cpp test/test_irctramp/test_irctramp.cpp
git commit -m "feat: implement IrcTramp::toVtxStatus with vtxPowerMap reverse-lookup

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 7: Runtime implementation

**Files:**
- Modify: `lib/IrcTramp/src/IrcTramp.cpp`

All code in this task goes inside the existing `#ifndef UNIT_TEST` block in `IrcTramp.cpp`.

- [ ] **Step 1: Replace the stub runtime block with the full implementation**

```cpp
#ifndef UNIT_TEST
#include <Arduino.h>
#include "pins.h"

static HardwareSerial trampSerial(1);  // UART1, shared with SmartAudio (only one active at a time)

void IrcTramp::begin() {
    trampSerial.begin(9600, SERIAL_8N1, PIN_VTXOUTPUT_RX, PIN_VTXOUTPUT_TX);
}

void IrcTramp::sendFrame(const uint8_t* frame) {
    trampSerial.write(frame, TRAMP_FRAME_LEN);
    trampSerial.flush();
}

bool IrcTramp::parseResponse(TrampSettings& ts) {
    uint8_t buf[TRAMP_FRAME_LEN] = {};
    size_t  n                    = 0;
    const uint32_t deadline      = millis() + TRAMP_RESPONSE_TIMEOUT_MS;
    while (n < TRAMP_FRAME_LEN && millis() < deadline) {
        if (trampSerial.available()) buf[n++] = trampSerial.read();
    }
    return parseConfigResponse(buf, ts);
}

bool IrcTramp::getSettings(VtxStatus& out) {
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_GET_CONFIG);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setFrequency(uint16_t freqMhz, VtxStatus& out) {
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_SET_FREQ, freqMhz);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setPower(uint8_t powerIndex, VtxStatus& out) {
    if (powerIndex >= VTX_POWER_LEVELS) return false;
    const uint16_t mw = _cfg.vtxPowerMap[powerIndex].outputValue;
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_SET_POWER, mw);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setPitMode(bool enable, VtxStatus& out) {
    // Tramp 'I' command: active=1 means RF on, active=0 means pit mode
    uint8_t frame[TRAMP_FRAME_LEN];
    buildFrame(frame, TRAMP_CMD_SET_ACTIVE, enable ? 0 : 1);
    sendFrame(frame);
    TrampSettings ts{};
    if (!parseResponse(ts)) return false;
    out = toVtxStatus(ts);
    return true;
}

bool IrcTramp::setChannel(uint8_t band, uint8_t channel, VtxStatus& out) {
    if (band >= VTX_NUM_BANDS || channel >= VTX_NUM_CHANNELS) return false;
    return setFrequency(_cfg.freqTable[band][channel], out);
}
#endif
```

- [ ] **Step 2: Verify native tests still pass**

```bash
platformio test --environment native --filter test_irctramp 2>&1 | tail -10
```

Expected: 20 PASSes, no regressions.

- [ ] **Step 3: Verify firmware build compiles**

```bash
platformio run --environment esp32-c3-devkitm-1 2>&1 | tail -5
```

Expected: `SUCCESS`.

- [ ] **Step 4: Run full native test suite to check for regressions**

```bash
platformio test --environment native 2>&1 | tail -15
```

Expected: all suites `PASSED`.

- [ ] **Step 5: Commit**

```bash
git add lib/IrcTramp/src/IrcTramp.cpp
git commit -m "feat: implement IrcTramp runtime (begin, sendFrame, parseResponse, all VtxProtocol methods)

9600 baud 8N1 on UART1. One-shot send/receive per command,
200ms response timeout matching Betaflight's TRAMP_MIN_REQUEST_PERIOD_US.

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Self-Review Checklist

- [x] **Spec coverage:** Pin rename ✓, TrampSettings struct ✓, all 6 VtxProtocol methods ✓, checksum ✓, buildFrame (all 5 commands) ✓, parseConfigResponse (valid + 4 error cases) ✓, toVtxStatus with vtxPowerMap lookup ✓, runtime UART ✓, unit test suite ✓
- [x] **Placeholders:** None — every step has exact code or commands
- [x] **Type consistency:** `TrampSettings` used consistently in Tasks 2–7; `TRAMP_FRAME_LEN` / `TRAMP_CMD_*` constants defined in header and used in all tasks; `VTX_POWER_LEVELS` / `VTX_NUM_BANDS` / `VTX_NUM_CHANNELS` from VtxConfig.h
- [x] **Checksum values pre-verified:** 'v' frame → 0x76; 'F'/5800 frame → 0x04 (0x46+0xA8+0x16=0x104 truncated)
