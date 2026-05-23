# VTX Protocol Abstraction Design

**Goal:** Decouple `main.cpp` from SmartAudio-specific types and introduce a clean protocol interface that makes adding IRC Tramp, OpenVTX, and HDZero a matter of implementing one class.

---

## Background

The current codebase hard-codes SmartAudio throughout `main.cpp`: it instantiates `SmartAudio` directly, calls SA-specific methods, and passes `SaSettings` structs into `applySettings()`. Adding a second protocol today would require branching logic throughout the loop.

The fix is a `VtxProtocol` abstract base class with a protocol-agnostic `VtxStatus` response struct. `main.cpp` holds a `VtxProtocol*` selected at boot; the loop never names a protocol again.

---

## Architecture

### New library: `lib/VtxProtocol/`

Contains the abstract base class and shared response struct. Header-only — no `.cpp`.

### Class hierarchy

```
VtxProtocol  (abstract)      lib/VtxProtocol/src/VtxProtocol.h
├── SmartAudio  (working)    lib/SmartAudio/   (refactored)
├── IrcTramp    (stub)       lib/IrcTramp/     (new)
├── OpenVtx     (stub)       lib/OpenVtx/      (new)
└── HdZero      (stub)       lib/HdZero/       (new)
```

### Boot-time selection in `main.cpp`

```cpp
static SmartAudio saDriver;
static IrcTramp   trampDriver;
static OpenVtx    openVtxDriver;
static HdZero     hdZeroDriver;

VtxProtocol* vtx = &saDriver; // default

if      (strcmp(config.protocol, "tramp")   == 0) vtx = &trampDriver;
else if (strcmp(config.protocol, "openvtx") == 0) vtx = &openVtxDriver;
else if (strcmp(config.protocol, "hdzero")  == 0) vtx = &hdZeroDriver;

vtx->begin();
```

Protocol selection is boot-time only. Changing `config.protocol` takes effect after a reboot.

---

## `VtxStatus` and `VtxProtocol` interface

`lib/VtxProtocol/src/VtxProtocol.h`:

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

`VtxProtocol` has no knowledge of any concrete protocol. All protocol-specific types stay inside their own library.

---

## SmartAudio refactor

### What stays the same

- `SaSettings` struct — internal to `lib/SmartAudio/`, used by the existing parsing pipeline
- All static methods (`crc8dvb`, `buildSetFreqFrame`, `buildSetPowerFrame`, `buildGetSettingsFrame`, `parseSettingsBuffer`) — public, unchanged, existing tests continue to pass
- `sendFrame()` and `parseResponse(SaSettings&)` — private, unchanged

### What changes

- `SmartAudio` inherits `VtxProtocol`
- The four public instance methods change signatures to fill `VtxStatus&` instead of `SaSettings&`
- A private `static VtxStatus toVtxStatus(const SaSettings&)` helper converts internally after `parseResponse` — the conversion lives in SmartAudio, not in the base class
- `setPitMode` is added; SmartAudio encodes pit mode via the SA power command flag internally

Updated header:

```cpp
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "VtxProtocol.h"

#define SA_CMD_GET_SETTINGS 0x01
#define SA_CMD_SET_POWER    0x05
#define SA_CMD_SET_FREQ     0x09
#define SA_RESPONSE_TIMEOUT_MS 100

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

    // Public for unit tests — signatures unchanged
    static uint8_t crc8dvb(const uint8_t* data, size_t len);
    static size_t  buildSetFreqFrame(uint8_t* frame, size_t frameSize, uint16_t freqMhz);
    static size_t  buildSetPowerFrame(uint8_t* frame, size_t frameSize, uint8_t powerIndex);
    static size_t  buildGetSettingsFrame(uint8_t* frame, size_t frameSize);
    static bool      parseSettingsBuffer(const uint8_t* buf, size_t bufLen, SaSettings& out);
    static VtxStatus toVtxStatus(const SaSettings& sa); // public for unit tests

private:
    void sendFrame(const uint8_t* frame, size_t len);
    bool parseResponse(SaSettings& out);
};
```

---

## Stub implementations

Each stub is header-only. All operations return `false`; `begin()` does nothing. If a user selects an unimplemented protocol, the VTX link never establishes and the OLED shows "No VTX" — everything else runs normally.

Example (`lib/IrcTramp/src/IrcTramp.h`):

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

`OpenVtx` and `HdZero` are identical in structure.

---

## `VtxState` cleanup

`include/vtx_state.h` changes:

- `vtxSaVersion` → `vtxProtocolVersion` (same type `uint8_t`, same semantics — SA populates 2 or 21, others leave 0)
- `vtxOpMode` removed — the only meaningful bit was pit mode, which is already tracked by the existing `pitMode` bool

`WebUI.cpp` serialization: `"vtxSaVersion"` key → `"vtxProtocolVersion"`.

`data/app.js`: reference to `s.vtxSaVersion` → `s.vtxProtocolVersion`.

---

## `main.cpp` changes

`applySettings()` updated to take `VtxStatus`:

```cpp
static void applySettings(VtxState& s, const VtxStatus& v) {
    s.vtxSettingsValid   = true;
    s.vtxProtocolVersion = v.protocolVersion;
    s.vtxFreqMhz         = v.freqMhz;
    s.vtxPowerIndex      = v.powerIndex;
    s.vtxPowerDbm        = v.powerDbm;
    s.pitMode            = v.pitMode;
}
```

Loop calls `vtx->setFrequency(...)`, `vtx->setPower(...)`, `vtx->setPitMode(...)`. No SmartAudio-specific code remains in the loop.

---

## Testing

Existing `test_smartaudio` suite passes without modification — the static methods it exercises are unchanged.

Two new tests added to `test_smartaudio`:

- `test_toVtxStatus_sa_v2` — build a known V2 `SaSettings`, call `SmartAudio::toVtxStatus()`, verify `VtxStatus` has correct `freqMhz`, `powerIndex`, `protocolVersion=2`, `powerDbm=0`, `pitMode` correct
- `test_toVtxStatus_sa_v21` — same for a V2.1 `SaSettings`, verify `protocolVersion=21` and non-zero `powerDbm`

`toVtxStatus` is a public static method (consistent with `parseSettingsBuffer`, `crc8dvb`, etc.) so tests call it directly — no hardware serial required.

---

## File map

| Action | Path |
|--------|------|
| Create | `lib/VtxProtocol/src/VtxProtocol.h` |
| Modify | `lib/SmartAudio/src/SmartAudio.h` |
| Modify | `lib/SmartAudio/src/SmartAudio.cpp` |
| Create | `lib/IrcTramp/src/IrcTramp.h` |
| Create | `lib/OpenVtx/src/OpenVtx.h` |
| Create | `lib/HdZero/src/HdZero.h` |
| Modify | `include/vtx_state.h` |
| Modify | `lib/WebUI/src/WebUI.cpp` |
| Modify | `data/app.js` |
| Modify | `src/main.cpp` |
| Modify | `test/test_smartaudio/test_smartaudio.cpp` |
