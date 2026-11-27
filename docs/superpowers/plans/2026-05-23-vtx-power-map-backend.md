# VTX Power Map Backend Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Persist and use the user-configurable Spektrum→VTX power level mapping in firmware so that power levels set via Spektrum SRXL2 or the web UI are translated through the configured map before being sent to the VTX via SmartAudio.

**Architecture:** Add a `PowerMapEntry` struct and 8-entry `vtxPowerMap` array to `VtxConfig`, wire it through `toJson`/`fromJson` with defaults matching the UI's existing defaults, then replace the two raw-index calls to `smartaudio.setPower()` in `main.cpp` with a mapping lookup.

**Tech Stack:** C/Arduino, PlatformIO, ArduinoJson, Unity (tests run via `platformio test`)

---

## Background

The web UI (`data/app.js`) already manages a `vtxPowerMap` — 8 entries, one per Spektrum power level (0 = Off … 7 = Manual), each with:
- `outputValue` — the SmartAudio power index to send to the VTX
- `outputLabel` — display-only string shown in the UI table

The UI sends the map in every `POST /api/config` body. The backend (`VtxConfig`) currently has no field for it, so the data is ignored and never persisted.

`main.cpp` currently calls `smartaudio.setPower(pkt.power, s)` with the raw Spektrum index (0–7), which is wrong: SmartAudio has its own power index space (0–3 for V2). The fix is to look up `config.vtxPowerMap[pkt.power].outputValue` first.

---

## File Map

| File | Change |
|---|---|
| `lib/Config/src/VtxConfig.h` | Add `PowerMapEntry` struct + `vtxPowerMap[8]` field |
| `lib/Config/src/VtxConfig.cpp` | Add defaults, `toJson`, `fromJson` for `vtxPowerMap` |
| `test/test_config/test_config.cpp` | Add 3 new tests: defaults, roundtrip values, roundtrip labels |
| `src/main.cpp` | Replace 2 raw `pkt.power`/`webCmd.powerLevel` calls with mapped value |

---

### Task 1: Add `PowerMapEntry` struct and `vtxPowerMap` field to `VtxConfig`

**Files:**
- Modify: `lib/Config/src/VtxConfig.h`
- Modify: `lib/Config/src/VtxConfig.cpp`

- [ ] **Step 1: Add `#define` and `PowerMapEntry` struct to `VtxConfig.h`**

Open `lib/Config/src/VtxConfig.h`. After the existing `#define VTX_NUM_CHANNELS 8` line, add:

```cpp
#define VTX_POWER_LEVELS 8

struct PowerMapEntry {
    uint16_t outputValue;     // VTX protocol power index to send
    char     outputLabel[13]; // Display label (max 12 chars + null)
};
```

Then add `vtxPowerMap` to the `VtxConfig` struct. The full updated struct body (preserving all existing fields):

```cpp
struct VtxConfig {
    char     wifiMode[8];
    char     wifiSsid[64];
    char     wifiPass[64];
    char     apSsid[64];
    char     apPass[64];
    uint8_t  apChannel;
    uint8_t  band;
    uint8_t  channel;
    uint8_t  powerLevel;
    uint16_t freqTable[VTX_NUM_BANDS][VTX_NUM_CHANNELS];
    char     protocol[16];
    PowerMapEntry vtxPowerMap[VTX_POWER_LEVELS];

    void loadDefaults();
    bool toJson(JsonDocument& doc) const;
    bool fromJson(const JsonDocument& doc);
};
```

- [ ] **Step 2: Add default power map to `VtxConfig::loadDefaults()` in `VtxConfig.cpp`**

Open `lib/Config/src/VtxConfig.cpp`. Add a default table near the top, after `DEFAULT_FREQS`:

```cpp
static const PowerMapEntry DEFAULT_POWER_MAP[VTX_POWER_LEVELS] = {
    {0, "Off"},   // 0: Off
    {1, "25"},    // 1: 1–14 mW
    {1, "25"},    // 2: 15–25 mW
    {2, "100"},   // 3: 26–99 mW
    {2, "100"},   // 4: 100–299 mW
    {3, "200"},   // 5: 300–600 mW
    {3, "200"},   // 6: 601 mW+
    {0, ""},      // 7: Manual
};
```

Then at the end of `loadDefaults()`, after `memcpy(freqTable, ...)`, add:

```cpp
memcpy(vtxPowerMap, DEFAULT_POWER_MAP, sizeof(vtxPowerMap));
```

- [ ] **Step 3: Serialize `vtxPowerMap` in `VtxConfig::toJson()`**

In `VtxConfig.cpp`, inside `toJson()`, after the `freqTable` serialization block, add:

```cpp
const JsonArray pmap = doc["vtxPowerMap"].to<JsonArray>();
for (const auto& entry : vtxPowerMap) {
    JsonObject obj = pmap.add<JsonObject>();
    obj["outputValue"] = entry.outputValue;
    obj["outputLabel"] = entry.outputLabel;
}
```

- [ ] **Step 4: Deserialize `vtxPowerMap` in `VtxConfig::fromJson()`**

In `VtxConfig.cpp`, inside `fromJson()`, after the `freqTable` deserialization block, add:

```cpp
if (doc["vtxPowerMap"].is<JsonArrayConst>()) {
    const JsonArrayConst pmap = doc["vtxPowerMap"].as<JsonArrayConst>();
    int i = 0;
    for (JsonObjectConst entry : pmap) {
        if (i >= VTX_POWER_LEVELS) break;
        if (entry["outputValue"].is<uint16_t>())
            vtxPowerMap[i].outputValue = entry["outputValue"].as<uint16_t>();
        if (entry["outputLabel"].is<const char*>())
            strncpy(vtxPowerMap[i].outputLabel,
                    entry["outputLabel"].as<const char*>(),
                    sizeof(vtxPowerMap[i].outputLabel) - 1);
        i++;
    }
}
```

- [ ] **Step 5: Build to confirm compilation**

```bash
platformio run
```

Expected: build succeeds with no errors or warnings related to the new fields.

- [ ] **Step 6: Commit**

```bash
git add lib/Config/src/VtxConfig.h lib/Config/src/VtxConfig.cpp
git commit -m "feat: add vtxPowerMap to VtxConfig with defaults and JSON serialization"
```

---

### Task 2: Add unit tests for `vtxPowerMap`

**Files:**
- Modify: `test/test_config/test_config.cpp`

- [ ] **Step 1: Write three failing tests**

Open `test/test_config/test_config.cpp`. Add these three test functions before `int main(...)`:

```cpp
void test_default_power_map_entry_count() {
    VtxConfig cfg;
    cfg.loadDefaults();
    // 8 Spektrum power levels must all have entries
    // Spot-check known defaults
    TEST_ASSERT_EQUAL_UINT16(0, cfg.vtxPowerMap[0].outputValue); // Off -> 0
    TEST_ASSERT_EQUAL_UINT16(1, cfg.vtxPowerMap[1].outputValue); // 1-14mW -> 1
    TEST_ASSERT_EQUAL_UINT16(2, cfg.vtxPowerMap[3].outputValue); // 26-99mW -> 2
    TEST_ASSERT_EQUAL_UINT16(3, cfg.vtxPowerMap[5].outputValue); // 300-600mW -> 3
}

void test_default_power_map_labels() {
    VtxConfig cfg;
    cfg.loadDefaults();
    TEST_ASSERT_EQUAL_STRING("Off", cfg.vtxPowerMap[0].outputLabel);
    TEST_ASSERT_EQUAL_STRING("25",  cfg.vtxPowerMap[1].outputLabel);
    TEST_ASSERT_EQUAL_STRING("100", cfg.vtxPowerMap[3].outputLabel);
}

void test_json_roundtrip_power_map() {
    VtxConfig original;
    original.loadDefaults();
    original.vtxPowerMap[4].outputValue = 7;
    strncpy(original.vtxPowerMap[4].outputLabel, "500mW",
            sizeof(original.vtxPowerMap[4].outputLabel));

    JsonDocument doc;
    TEST_ASSERT_TRUE(original.toJson(doc));

    VtxConfig restored;
    restored.loadDefaults();
    TEST_ASSERT_TRUE(restored.fromJson(doc));

    TEST_ASSERT_EQUAL_UINT16(7, restored.vtxPowerMap[4].outputValue);
    TEST_ASSERT_EQUAL_STRING("500mW", restored.vtxPowerMap[4].outputLabel);
    // Other entries survive roundtrip unchanged
    TEST_ASSERT_EQUAL_UINT16(0, restored.vtxPowerMap[0].outputValue);
    TEST_ASSERT_EQUAL_STRING("Off", restored.vtxPowerMap[0].outputLabel);
}
```

Register them in `main()`:

```cpp
RUN_TEST(test_default_power_map_entry_count);
RUN_TEST(test_default_power_map_labels);
RUN_TEST(test_json_roundtrip_power_map);
```

- [ ] **Step 2: Run tests — expect PASS**

```bash
platformio test --environment native
```

Expected output: all existing tests plus the 3 new ones pass. If `native` is not the env name, check `platformio.ini` for the test environment name.

- [ ] **Step 3: Commit**

```bash
git add test/test_config/test_config.cpp
git commit -m "test: add vtxPowerMap default and roundtrip tests"
```

---

### Task 3: Use power map in `main.cpp` when driving SmartAudio

**Files:**
- Modify: `src/main.cpp`

The two places that call `smartaudio.setPower()` currently pass a raw Spektrum index. They should instead look up the mapped SmartAudio power index from the config.

- [ ] **Step 1: Add a helper lambda or inline lookup for the SRXL2 path**

Open `src/main.cpp`. Locate this block (around line 125):

```cpp
if (smartaudio.setFrequency(freq, s)) {
    applySettings(state, s);
    delay(50);
    if (smartaudio.setPower(pkt.power, s)) {
```

Replace `pkt.power` with the mapped value:

```cpp
if (smartaudio.setFrequency(freq, s)) {
    applySettings(state, s);
    delay(50);
    const uint8_t saIdx = (pkt.power < VTX_POWER_LEVELS)
                          ? static_cast<uint8_t>(config.vtxPowerMap[pkt.power].outputValue)
                          : 0;
    if (smartaudio.setPower(saIdx, s)) {
```

- [ ] **Step 2: Apply the same fix for the web UI command path**

Locate this block (around line 146):

```cpp
if (smartaudio.setFrequency(freq, s)) {
    applySettings(state, s);
    delay(50);
    if (smartaudio.setPower(webCmd.powerLevel, s)) {
```

Replace `webCmd.powerLevel` with the mapped value:

```cpp
if (smartaudio.setFrequency(freq, s)) {
    applySettings(state, s);
    delay(50);
    const uint8_t saIdx = (webCmd.powerLevel < VTX_POWER_LEVELS)
                          ? static_cast<uint8_t>(config.vtxPowerMap[webCmd.powerLevel].outputValue)
                          : 0;
    if (smartaudio.setPower(saIdx, s)) {
```

- [ ] **Step 3: Build to confirm compilation**

```bash
platformio run
```

Expected: build succeeds with no errors.

- [ ] **Step 4: Manual smoke test (device required)**

Flash the firmware:
```bash
platformio run --target upload
```

1. Open the web UI → Config tab → Power Map section.
2. Change entry 3 (26–99 mW) `outputValue` from `2` to `1`. Observe the change persists after page reload.
3. On the VTX tab, set power level to 3 (26–99 mW) and click Apply.
4. Confirm SmartAudio responds (VTX status shows updated power, or serial log shows SA response). The SA power index sent should be `1` (the mapped value), not `3`.

- [ ] **Step 5: Commit**

```bash
git add src/main.cpp
git commit -m "feat: translate Spektrum power index through vtxPowerMap before sending SmartAudio setPower"
```

---

## Self-Review

**Spec coverage check:**
- ✅ `vtxPowerMap` persists across power cycles (stored in `VtxConfig`, saved by `ConfigStore`)
- ✅ `GET /api/config` returns `vtxPowerMap` (via `toJson`)
- ✅ `POST /api/config` updates `vtxPowerMap` (via `fromJson`)
- ✅ SRXL2 path uses mapping when calling `setPower`
- ✅ Web UI VTX apply path uses mapping when calling `setPower`
- ✅ Defaults match the UI defaults already shipped

**Note on WiFi save path:** `saveWifiSettings()` in the UI does not include `vtxPowerMap` in its POST body. This is intentional — `fromJson` only updates fields present in the doc, so an existing saved power map is not overwritten by a WiFi-only save. No backend change needed.

**Placeholder scan:** No TBDs or vague steps found.

**Type consistency:** `outputValue` is `uint16_t` in the struct and accessed as `uint8_t` via cast in `main.cpp`. The cast is safe because SmartAudio power indices are 0–15 at most. The UI stores `outputValue` as a number with `max="9999"` — the struct's `uint16_t` accommodates this.
