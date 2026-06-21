# IrcTramp Implementation Design

**Date:** 2026-06-21
**Branch:** feat/vtx-protocol-abstraction

---

## Goal

Implement the IRC Tramp VTX protocol as `IrcTramp`, a concrete subclass of `VtxProtocol`, matching the protocol specification derived from Betaflight's `vtx_tramp.c` / `tramp_protocol.c`.

---

## Files Changed

| File | Change |
|---|---|
| `include/pins.h` | Rename `PIN_SMARTAUDIO_TX/RX` → `PIN_VTXOUTPUT_TX/RX` |
| `lib/SmartAudio/src/SmartAudio.cpp` | Update 2 references to renamed pin constants |
| `lib/IrcTramp/src/IrcTramp.h` | Replace stub with full class declaration |
| `lib/IrcTramp/src/IrcTramp.cpp` | New: protocol implementation |
| `test/test_irctramp/test_irctramp.cpp` | New: unit tests (native build) |

---

## Pin Rename

`PIN_SMARTAUDIO_TX` and `PIN_SMARTAUDIO_RX` become `PIN_VTXOUTPUT_TX` (GPIO3) and `PIN_VTXOUTPUT_RX` (GPIO4). Only one VTX protocol is active at a time; the pins are protocol-agnostic. SmartAudio and IrcTramp both reference these new names.

---

## Class Interface

```cpp
class IrcTramp : public VtxProtocol {
public:
    explicit IrcTramp(const VtxConfig& cfg);

    void begin() override;
    bool getSettings(VtxStatus& out) override;
    bool setChannel(uint8_t band, uint8_t channel, VtxStatus& out) override;
    bool setFrequency(uint16_t freqMhz, VtxStatus& out) override;
    bool setPower(uint8_t powerIndex, VtxStatus& out) override;
    bool setPitMode(bool enable, VtxStatus& out) override;

    // Static helpers — unit-testable in native build
    static void    buildFrame(uint8_t* frame, uint8_t cmd, uint16_t param = 0);
    static uint8_t checksum(const uint8_t* frame);
    static bool    parseConfigResponse(const uint8_t* frame, VtxStatus& out);

private:
    const VtxConfig& _cfg;
    void sendFrame(const uint8_t* frame);
    bool parseResponse(VtxStatus& out);
};
```

`IrcTramp` is constructed with a `const VtxConfig&` reference used for:
- `setPower()`: reads `_cfg.vtxPowerMap[powerIndex].outputValue` as the mW value to send
- `setChannel()`: reads `_cfg.freqTable[band][channel]` to get MHz, then delegates to `setFrequency()`

---

## Protocol Specification

### UART

- **Baud:** 9600
- **Format:** 8N1, not inverted, full-duplex
- **UART:** UART1 (`HardwareSerial(1)`), same instance used by SmartAudio
- **Pins:** `PIN_VTXOUTPUT_TX` (GPIO3), `PIN_VTXOUTPUT_RX` (GPIO4)

### Frame Format (16 bytes, always)

```
Byte  0:    0x0F           — sync start
Byte  1:    [cmd]          — command byte
Bytes 2–3:  [param LE]     — uint16 little-endian (freq MHz, power mW, or active-state flag)
Bytes 4–13: 0x00           — padding
Byte 14:    [checksum]     — sum of bytes 1–13, truncated to uint8
Byte 15:    0x00           — sync stop
```

### Checksum

Sum of bytes **1–13** (excludes byte 0). Truncated to uint8 (wraps on overflow). This matches `trampChecksum()` in `vtx_tramp.c`, which is used for both transmit and receive validation.

### Commands

| Method | cmd | param (bytes 2–3) |
|---|---|---|
| `getSettings()` | `'v'` 0x76 | 0 |
| `setFrequency(MHz)` | `'F'` 0x46 | MHz, LE |
| `setPower(idx)` | `'P'` 0x50 | `vtxPowerMap[idx].outputValue` mW, LE |
| `setPitMode(true)` | `'I'` 0x49 | 0 (active=off → pit on) |
| `setPitMode(false)` | `'I'` 0x49 | 1 (active=on → pit off) |

### Response (`'v'` frame)

All set commands and `getSettings()` receive a 16-byte `'v'` response:

```
Byte  0:    0x0F
Byte  1:    'v' (0x76)
Bytes 2–3:  current frequency (MHz, LE)
Bytes 4–5:  configured power (mW, LE)
Byte  6:    control mode (bit 0 = race lock — ignored)
Byte  7:    pit mode (0x00 = normal RF, 0x01 = pit)
Bytes 8–9:  actual power (mW, LE — ignored)
Bytes 10–13: reserved
Byte 14:    checksum
Byte 15:    0x00
```

**Validation:** byte 0 == 0x0F, byte 1 == `'v'`, byte 15 == 0x00, checksum matches.

**`VtxStatus` fields populated from response:**
- `freqMhz` ← bytes 2–3 LE
- `pitMode` ← byte 7 != 0
- `powerIndex` ← reverse-scan `vtxPowerMap` for entry whose `outputValue` is closest to bytes 4–5 mW; 0 if no match
- `powerDbm` = 0 (Tramp does not report dBm)
- `protocolVersion` = 0 (Tramp has no version negotiation)

### Timeout

200 ms response window, matching Betaflight's `TRAMP_MIN_REQUEST_PERIOD_US`.

---

## Runtime Guard

All Arduino/hardware code (`begin()`, `sendFrame()`, `parseResponse()`) is wrapped in `#ifndef UNIT_TEST`, identical to SmartAudio's pattern. Static frame-building and parsing methods have no hardware dependency and are always compiled.

---

## Unit Tests

File: `test/test_irctramp/test_irctramp.cpp`, native environment.

| Test | Verifies |
|---|---|
| `test_checksum_known_value` | Checksum of hand-crafted frame matches precomputed value |
| `test_build_frame_length` | `buildFrame()` always produces exactly 16 bytes (verified via sync bytes) |
| `test_build_frame_sync_start` | Byte 0 is always 0x0F |
| `test_build_frame_sync_stop` | Byte 15 is always 0x00 |
| `test_build_frame_get_config` | `'v'` cmd, all payload bytes zero |
| `test_build_frame_set_freq` | `'F'` cmd, MHz encoded LE at bytes 2–3 |
| `test_build_frame_set_power` | `'P'` cmd, mW encoded LE at bytes 2–3 |
| `test_build_frame_set_pit_on` | `'I'` cmd, param=0 |
| `test_build_frame_set_pit_off` | `'I'` cmd, param=1 |
| `test_parse_config_response_fields` | Freq, pitMode, powerIndex extracted correctly |
| `test_parse_config_bad_checksum` | Returns false |
| `test_parse_config_wrong_sync_start` | Returns false if byte 0 ≠ 0x0F |
| `test_parse_config_wrong_cmd` | Returns false if byte 1 ≠ `'v'` |
| `test_parse_config_wrong_sync_stop` | Returns false if byte 15 ≠ 0x00 |

---

## Out of Scope

- Tramp `'r'` (device limits) and `'s'` (temperature) responses — not needed for VtxProtocol interface
- Retry logic / state machine — this project sends one command and reads one response, same as SmartAudio. Betaflight's async state machine exists because it never blocks; our synchronous model doesn't need it. Future RTOS migration will be the natural point to introduce async retry.
- Race lock handling
