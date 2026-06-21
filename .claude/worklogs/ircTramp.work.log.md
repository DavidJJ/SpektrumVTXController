# IrcTramp Implementation Work Log

## Session: 2026-06-21

### Status: Brainstorming / Design

---

### Context gathered

**Existing stub:** `lib/IrcTramp/src/IrcTramp.h` — empty class, all methods return false.

**VtxProtocol interface** (`lib/VtxProtocol/src/VtxProtocol.h`):
- `begin()`, `getSettings()`, `setChannel()`, `setFrequency()`, `setPower()`, `setPitMode()`
- `setPower` takes a `powerIndex` (0–7), not a raw mW value

**Tramp protocol facts (from Betaflight source):**
- 9600 baud, 8N1, bi-directional (not half-duplex like SmartAudio)
- All frames are exactly **16 bytes**: `[0x0F][cmd][12 payload bytes][checksum][0x00]`
- Checksum = sum of bytes 1–13 (excludes sync start byte 0 — confirmed from `vtx_tramp.c:trampChecksum`)
- Commands: `'v'` get config, `'F'` set freq (LE uint16 MHz), `'P'` set power (LE uint16 mW), `'I'` set active state
- Power sent as raw **mW** value (not index)
- Frequency sent as raw **MHz** value (not channel index)
- Response is also 16 bytes; type identified by byte 1 (`'v'`, `'r'`, `'s'`)
- `'v'` response: bytes 2-3 = freq, 4-5 = confPower, 6 = controlMode, 7 = pitMode, 8-9 = actualPower

**SmartAudio precedent (same UART1, GPIO3/4):**
- Uses `HardwareSerial(1)` with `PIN_SMARTAUDIO_TX = GPIO3`, `PIN_SMARTAUDIO_RX = GPIO4`
- Only one VTX protocol active at a time → Tramp can share the same pins

**Key design decision made:**
- Power mapping: `vtxPowerMap` driven (user answered: use `VtxConfig.vtxPowerMap[powerIndex].outputValue` as mW)
- This means IrcTramp needs access to `VtxConfig`

**Key design decision pending:**
- How does IrcTramp receive the VtxConfig reference? (Constructor injection vs. pointer)
- Can `setChannel()` use `VtxConfig.freqTable` for band+ch → MHz? (Same config dependency)
- Pins: new PIN_TRAMP_TX/RX in pins.h, or reuse SmartAudio pins?

---

### Decisions Log

| # | Decision | Rationale |
|---|----------|-----------|
| 1 | Power mapping via `vtxPowerMap.outputValue` | User choice: configurable from web UI |
| 2 | Checksum = bytes 1–13 (not 0–13) | vtx_tramp.c version used for both TX and RX |
| 3 | Config via constructor injection `IrcTramp(const VtxConfig& cfg)` | Clean, testable, no global state |
| 4 | Rename PIN_SMARTAUDIO_TX/RX → PIN_VTXOUTPUT_TX/RX | Only one VTX protocol active at a time; pins are protocol-agnostic |
| 5 | Unit tests in test/test_irctramp/ matching SmartAudio coverage | Consistency; static frame-builders enable native-build testing |

