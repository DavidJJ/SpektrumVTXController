# IrcTramp Implementation Work Log

## Session: 2026-06-21

### Status: COMPLETE ✅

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

**Key design decisions:**
- Power mapping: `VtxConfig.vtxPowerMap[powerIndex].outputValue` as mW
- Config via constructor injection `IrcTramp(const VtxConfig& cfg)`
- Rename `PIN_SMARTAUDIO_TX/RX` → `PIN_VTXOUTPUT_TX/RX` (protocol-agnostic)
- `TrampSettings` intermediate struct (mirrors `SaSettings`) for `parseConfigResponse` → `VtxStatus`
- One-shot send/receive (no retry state machine) — future RTOS migration point

---

### Artifacts
- Spec: `docs/superpowers/specs/2026-06-21-irctramp-design.md`
- Plan: `docs/superpowers/plans/2026-06-21-irctramp-implementation.md`

---

### Implementation Summary

All 7 plan tasks completed via subagent-driven development with spec compliance + code quality reviews.

| Task | Commit | Status |
|---|---|---|
| Task 1: Rename VTX output pins | 75e6f8b | ✅ |
| Task 2: IrcTramp header + compiling stub | 0c8071e + b7f6548 | ✅ |
| Task 3: TDD — checksum | e020bca + 6d9b346 | ✅ |
| Task 4: TDD — buildFrame | 87d4246 | ✅ |
| Task 5: TDD — parseConfigResponse | 8d0a245 + 18c3217 | ✅ |
| Task 6: TDD — toVtxStatus | d25027b | ✅ |
| Task 7: Runtime implementation | 3c181fd + 4dacd7c | ✅ |

**Final test count:** 78/78 native tests passing (20 in test_irctramp, 58 in other suites)
**Firmware build:** SUCCESS

---

### Decisions Log

| # | Decision | Rationale |
|---|----------|-----------|
| 1 | Power mapping via `vtxPowerMap.outputValue` | User choice: configurable from web UI |
| 2 | Checksum = bytes 1–13 (not 0–13) | vtx_tramp.c version used for both TX and RX |
| 3 | Config via constructor injection `IrcTramp(const VtxConfig& cfg)` | Clean, testable, no global state |
| 4 | Rename PIN_SMARTAUDIO_TX/RX → PIN_VTXOUTPUT_TX/RX | Only one VTX protocol active at a time; pins are protocol-agnostic |
| 5 | Unit tests in test/test_irctramp/ matching SmartAudio coverage | Consistency; static frame-builders enable native-build testing |
| 6 | `#ifdef UNIT_TEST / #else / #endif` guard for virtual methods | Native tests instantiate IrcTramp (toVtxStatus tests); stubs needed for vtable completeness |
| 7 | No echo discard in sendFrame | Tramp is full-duplex (separate TX/RX pins); no loopback echo unlike SmartAudio half-duplex |
| 8 | No 0x00 lead-in byte | SmartAudio-specific; Tramp protocol does not require it |
| 9 | Fixed 16-byte receive (no preamble scan) | Tramp frames are always exactly 16 bytes; SmartAudio scan needed for variable-length responses |
| 10 | One-shot send/receive per command | Synchronous model; Betaflight async state machine not needed. Future RTOS migration point. |

---

### Notes
- Commit 75e6f8b (pin rename) inadvertently bundled the SmartAudio Betaflight-compliance changes (parseSettingsBuffer V2.1, sendFrame 0x00 lead-in, parseResponse ack handling) because they were unstaged when the subagent ran `git add`. All changes are correct and tested; commit history is just non-atomic.
- Task 2 had a spec compliance failure (main.cpp using no-arg constructor) fixed in b7f6548.
- Task 3 subagent moved virtual method stubs outside `#ifndef UNIT_TEST` for vtable completeness — this was intentional and justified (Task 6 tests instantiate IrcTramp). Formalized in Task 7 as `#ifdef UNIT_TEST / #else` pattern.
