# SmartAudio Bidirectional Support — Design Spec

**Date:** 2026-05-22
**Status:** Approved

## Goal

Parse SmartAudio VTX response frames to obtain the VTX's confirmed channel, frequency, power, and operating mode. Surface this confirmed state on the OLED display and in the web UI via Server-Sent Events.

## Background

SmartAudio is a single-wire half-duplex bidirectional protocol. The current implementation sends SET_FREQ and SET_POWER commands and verifies only that *some* response arrived (`vtxLinked`). The response bytes are discarded unread. This means the display and web UI reflect SRXL2-commanded values, not VTX-confirmed ones.

## Scope

- Parse VTX response frames for GET_SETTINGS, SET_FREQ, and SET_POWER commands
- Support SmartAudio V2 (5-byte payload) and V2.1 (6-byte payload, extra dBm field)
- Probe VTX at startup with up to 3 GET_SETTINGS attempts
- Add VTX-confirmed fields to `VtxState`
- Push live state to the web UI via SSE; update the OLED to use confirmed values

## Protocol Reference

### Request frame
```
[0xAA][0x55][CMD][LEN][PAYLOAD...][CRC]
```
CRC is `crc8dvb` over `[CMD][LEN][PAYLOAD...]`.

### GET_SETTINGS request
```
[0xAA][0x55][0x01][0x00][CRC]   — 4 bytes total (no payload)
```

### Response frame (VTX → ESP32)
```
[0xAA][0x55][RESP_CMD][LEN][PAYLOAD...][CRC]
```

| Field      | V2        | V2.1      |
|------------|-----------|-----------|
| LEN        | 0x05      | 0x06      |
| channel    | byte 0    | byte 0    |
| powerIndex | byte 1    | byte 1    |
| opMode     | byte 2    | byte 2    |
| freq_hi    | byte 3    | byte 3    |
| freq_lo    | byte 4    | byte 4    |
| powerDbm   | —         | byte 5    |

Version is detected from `LEN`: 5 → V2, 6 → V2.1. `RESP_CMD` is accepted without strict validation (values differ across VTX firmware versions). CRC is validated over `[RESP_CMD][LEN][PAYLOAD...]`.

## Data Model

### New: `SaSettings` struct (in `SmartAudio.h`)

```cpp
struct SaSettings {
    uint8_t  saVersion;    // 2 or 21
    uint8_t  channel;      // SA channel byte (0–7)
    uint8_t  powerIndex;   // SA power level index
    uint8_t  opMode;       // operating mode flags (bit 0 = pit mode)
    uint16_t freqMhz;      // VTX-confirmed frequency in MHz
    uint8_t  powerDbm;     // V2.1: actual dBm; 0 for V2
};
```

### Updated: `VtxState` (`vtx_state.h`)

Add to the existing struct:

```cpp
bool     vtxSettingsValid;  // true once any confirmed response has been parsed
uint8_t  vtxSaVersion;      // 2 or 21
uint16_t vtxFreqMhz;        // VTX-confirmed frequency
uint8_t  vtxPowerIndex;     // VTX SA power level index
uint8_t  vtxPowerDbm;       // dBm (V2.1); 0 for V2
uint8_t  vtxOpMode;         // SA operating mode flags
```

The existing `srxlBand`, `srxlChannel`, `powerLevel`, `activeFreqMhz`, and `vtxLinked` fields are retained. `vtxLinked` is re-derived: true when `vtxSettingsValid` is true and `vtxLastRxMs` is within `LINK_TIMEOUT_MS`.

## SmartAudio Class Changes

### New public method

```cpp
bool getSettings(SaSettings& out);
```

Builds and sends the GET_SETTINGS request (4 bytes), discards 4 loopback echo bytes, then calls `parseResponse(out)`.

### Updated signatures

```cpp
bool setFrequency(uint16_t freqMhz, SaSettings& out);
bool setPower(uint8_t powerIndex, SaSettings& out);
```

Both already wait for a response; they now pass it through `parseResponse()` instead of discarding.

### New private method

```cpp
bool parseResponse(SaSettings& out);
```

1. Read bytes until `0xAA 0x55` preamble is found (with `SA_RESPONSE_TIMEOUT_MS` timeout)
2. Read `RESP_CMD` byte (accepted without value check)
3. Read `LEN` byte; reject if not 5 or 6
4. Read `LEN` payload bytes and 1 CRC byte
5. Validate CRC over `[RESP_CMD][LEN][PAYLOAD...]`; return false on mismatch
6. Populate `out`:
   - `saVersion` = (LEN == 6) ? 21 : 2
   - `channel` = payload[0]
   - `powerIndex` = payload[1]
   - `opMode` = payload[2]
   - `freqMhz` = (payload[3] << 8) | payload[4]
   - `powerDbm` = (LEN == 6) ? payload[5] : 0
7. Return true

### Frame builder for GET_SETTINGS (new static helper)

```cpp
static size_t buildGetSettingsFrame(uint8_t* frame, size_t frameSize);
```

Returns 5; fills `[0xAA][0x55][0x01][0x00][CRC]` (CRC over bytes 2–3).

## Main Loop Changes

### Startup (`setup()`)

After `smartaudio.begin()`, before the display's initial `showStatus()`:

```cpp
for (int i = 0; i < 3 && !state.vtxSettingsValid; i++) {
    SaSettings s{};
    if (smartaudio.getSettings(s)) {
        applySettings(state, s);   // helper: populates vtx* fields, sets vtxSettingsValid
        state.vtxLastRxMs = millis();
    } else if (i < 2) {
        delay(200);
    }
}
```

### SRXL2 handler (`loop()`)

Replace the current `bool linked = smartaudio.setFrequency(freq)` block:

```cpp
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
```

`vtxLinked` is set by the timeout logic that already exists, now guarded by `vtxSettingsValid`.

### State push

After the timeout checks block, compare a `VtxState` snapshot from the previous iteration using `memcmp`. On any change, call `web_ui.pushState(state)`.

## WebUI Changes

### `WebUI::begin()` signature

```cpp
void begin(VtxConfig* cfg, ConfigStore* store, const VtxState* state);
```

The `state` pointer is stored; used to send current state immediately when a new SSE client connects.

### New SSE endpoint (`/api/events`)

Registered as an `AsyncEventSource`. On client connect, pushes the current state snapshot. On `pushState()` calls from the main loop, sends a new event.

### `pushState()` method

```cpp
void WebUI::pushState(const VtxState& state);
```

Serializes to JSON:

```json
{
  "vtxLinked": true,
  "vtxSettingsValid": true,
  "vtxSaVersion": 21,
  "vtxFreqMhz": 5800,
  "vtxPowerIndex": 2,
  "vtxPowerDbm": 25,
  "vtxOpMode": 0,
  "srxlActive": true
}
```

Sends via `source.send(body, "state")` (named event: `"state"`).

## Web UI Changes

### `index.html`

Add a read-only **VTX Status** section above the config form:

```
VTX Status
  Link:      OK / --
  Version:   SA V2 / SA V2.1 / --
  Frequency: 5800 MHz
  Power:     2 (25 dBm)    ← dBm shown only when V2.1
  SRXL2:     OK / --
```

### `app.js`

```js
const es = new EventSource('/api/events');
es.addEventListener('state', e => {
    const s = JSON.parse(e.data);
    // update status fields
});
```

## Files Changed

| File | Change |
|------|--------|
| `include/vtx_state.h` | Add `vtxSettingsValid`, `vtxSaVersion`, `vtxFreqMhz`, `vtxPowerIndex`, `vtxPowerDbm`, `vtxOpMode` |
| `lib/SmartAudio/src/SmartAudio.h` | Add `SaSettings` struct, `getSettings()`, `buildGetSettingsFrame()`; update `setFrequency`/`setPower` signatures |
| `lib/SmartAudio/src/SmartAudio.cpp` | Implement `getSettings()`, `parseResponse()`, `buildGetSettingsFrame()`; update `setFrequency`/`setPower` |
| `lib/WebUI/src/WebUI.h` | Add `pushState()`, `AsyncEventSource` member; update `begin()` signature |
| `lib/WebUI/src/WebUI.cpp` | Add `/api/events` endpoint, `pushState()` implementation |
| `src/main.cpp` | Startup polling, `applySettings()` helper, state snapshot diff + push |
| `data/index.html` | Add VTX Status section |
| `data/app.js` | Add `EventSource`, update status fields on events |

## Out of Scope (this iteration)

- Unsolicited VTX frames (SmartAudio does not send them)
- SA V1 support (obsolete)
- SA V3 / OpenVTX
- Expanded web UI redesign (deferred to a future session)
