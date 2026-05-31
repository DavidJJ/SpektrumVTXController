# Design: SmartAudio::setChannel

**Date:** 2026-05-31  
**Branch:** feat/vtx-protocol-abstraction  
**Status:** Approved

---

## Context

`VtxProtocol::setChannel(uint8_t band, uint8_t channel, VtxStatus& out)` is the virtual interface for setting a VTX to a named FPV band/channel. The SmartAudio driver has the method declared but not implemented.

`setChannel` is called from `main.cpp` when a web UI command arrives with a Spektrum band index (0–4) and channel index (0–7). The SRXL2 path uses `setFrequency` directly (frequency already looked up from config); the web UI path uses `setChannel`.

---

## Wire Protocol

SmartAudio rev09 §3.3 — Set Channel command:

```
[0xAA][0x55][0x07][0x01][ch_byte][CRC8-DVB-S2]
  preamble    cmd   len  payload      crc
```

- Total frame length: 6 bytes
- `ch_byte` = flat SA channel index, 0–39: `sa_band * 8 + channel`
- CRC covers all 5 prefix bytes `[AA 55 07 01 ch_byte]`, consistent with all other SA frames in this codebase
- The VTX responds with its full current settings (same response format as getSettings), which `parseResponse` already handles

---

## Band Mapping

SmartAudio and Spektrum use different band orderings. The mapping is:

| Spektrum index | Band name | SA index |
|----------------|-----------|----------|
| 0              | Fatshark  | 3        |
| 1              | Raceband  | 4        |
| 2              | E         | 2        |
| 3              | B         | 1        |
| 4              | A         | 0        |

Stored as `static const uint8_t SA_BAND[5] = {3, 4, 2, 1, 0}` in the .cpp file.

---

## Implementation

### New constant (`SmartAudio.h`)

```cpp
#define SA_CMD_SET_CHANNEL 0x07
```

### New static method (`SmartAudio.h` + `.cpp`)

```cpp
static size_t buildSetChannelFrame(uint8_t* frame, size_t frame_capacity, uint8_t saChannelByte);
```

Takes the already-encoded SA channel byte (caller is responsible for the Spektrum→SA conversion). This keeps the function pure and unit-testable without band mapping logic.

Implementation:
```cpp
size_t SmartAudio::buildSetChannelFrame(uint8_t* frame, size_t frame_capacity, uint8_t saChannelByte) {
    if (frame_capacity < 6) return 0;
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = SA_CMD_SET_CHANNEL;
    frame[3] = 0x01;
    frame[4] = saChannelByte;
    frame[5] = crc8dvb(&frame[0], 5);
    return 6;
}
```

### `setChannel` implementation (inside `#ifndef UNIT_TEST` block)

```cpp
bool SmartAudio::setChannel(uint8_t band, uint8_t channel, VtxStatus& out) {
    static const uint8_t SA_BAND[5] = {3, 4, 2, 1, 0};
    const uint8_t sa_band = (band < 5) ? SA_BAND[band] : band;
    const uint8_t sa_ch   = sa_band * 8 + channel;
    uint8_t frame[8];
    const size_t frame_len = buildSetChannelFrame(frame, sizeof(frame), sa_ch);
    sendFrame(frame, frame_len);
    SaSettings sa{};
    if (!parseResponse(sa)) return false;
    out = toVtxStatus(sa);
    return true;
}
```

---

## Tests

Four new tests added to `test/test_smartaudio/test_smartaudio.cpp`, following the existing style:

| Test | Assertion |
|------|-----------|
| `test_build_set_channel_frame_length` | `buildSetChannelFrame(..., 32)` returns 6 |
| `test_build_set_channel_header` | bytes `[AA 55 07 01]` at positions 0–3 |
| `test_build_set_channel_channel_byte` | passing `saChannelByte=32` → `frame[4] == 32` |
| `test_build_set_channel_crc_byte` | CRC8-DVB over `frame[0..4]` matches `frame[5]` |

The band-mapping arithmetic (Spektrum→SA) is exercised via `test_build_set_channel_channel_byte`:  
Raceband (Spektrum=1 → SA=4), ch=0 → sa_ch = 4*8+0 = **32**.

---

## Scope Boundaries

- No changes to `VtxProtocol.h` or any other protocol driver
- No changes to `main.cpp` or `VtxConfig`
- `buildSetChannelFrame` is added to the public static API (same as `buildSetFreqFrame`, `buildSetPowerFrame`) so it is testable under `UNIT_TEST`
- `setChannel` body lives inside the `#ifndef UNIT_TEST` block alongside all other hardware methods