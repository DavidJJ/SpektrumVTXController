# SmartAudio::setChannel Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement `SmartAudio::setChannel` using the native SA `0x07` Set Channel command with Spektrum-to-SA band index remapping.

**Architecture:** A new static `buildSetChannelFrame` method builds the 6-byte wire frame (testable without hardware). `setChannel` maps Spektrum band indices to SA band indices using a local lookup table, calls `buildSetChannelFrame`, sends the frame, and parses the VTX's response using the existing `parseResponse`/`toVtxStatus` pipeline.

**Tech Stack:** C++, PlatformIO, Unity test framework (`platformio test`)

---

## File Map

| File | Change |
|------|--------|
| `lib/SmartAudio/src/SmartAudio.h` | Add `SA_CMD_SET_CHANNEL` constant; add `buildSetChannelFrame` declaration |
| `lib/SmartAudio/src/SmartAudio.cpp` | Add `buildSetChannelFrame` implementation; add `setChannel` implementation inside `#ifndef UNIT_TEST` |
| `test/test_smartaudio/test_smartaudio.cpp` | Add 4 unit tests + register them in `main` |

---

### Task 1: Write failing tests

**Files:**
- Modify: `test/test_smartaudio/test_smartaudio.cpp`

- [ ] **Step 1: Add 4 test functions before `int main`**

Insert the following block immediately before the `int main(int argc, char **argv)` line (currently line 215):

```cpp
void test_build_set_channel_frame_length() {
    uint8_t frame[8];
    size_t len = SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    TEST_ASSERT_EQUAL_UINT(6, len);
}

void test_build_set_channel_header() {
    uint8_t frame[8];
    SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    TEST_ASSERT_EQUAL_HEX8(0xAA, frame[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, frame[1]);
    TEST_ASSERT_EQUAL_HEX8(0x07, frame[2]);  // SA_CMD_SET_CHANNEL
    TEST_ASSERT_EQUAL_HEX8(0x01, frame[3]);  // payload len
}

void test_build_set_channel_channel_byte() {
    uint8_t frame[8];
    // saChannelByte=32: Raceband (Spektrum=1 → SA=4), ch=0 → 4*8+0=32
    SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    TEST_ASSERT_EQUAL_UINT8(32, frame[4]);
}

void test_build_set_channel_crc_byte() {
    uint8_t frame[8];
    SmartAudio::buildSetChannelFrame(frame, sizeof(frame), 32);
    uint8_t expected = SmartAudio::crc8dvb(&frame[0], 5);
    TEST_ASSERT_EQUAL_HEX8(expected, frame[5]);
}
```

- [ ] **Step 2: Register the tests in `main`**

Inside `int main`, add the four `RUN_TEST` calls after the existing `RUN_TEST(test_toVtxStatus_sa_v21_fields);` line and before `return UNITY_END();`:

```cpp
    RUN_TEST(test_build_set_channel_frame_length);
    RUN_TEST(test_build_set_channel_header);
    RUN_TEST(test_build_set_channel_channel_byte);
    RUN_TEST(test_build_set_channel_crc_byte);
```

- [ ] **Step 3: Run tests — verify they fail to compile**

```bash
platformio test --environment native
```

Expected: compile error — `'buildSetChannelFrame' is not a member of 'SmartAudio'`

---

### Task 2: Add constant and declaration to header

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.h`

- [ ] **Step 1: Add `SA_CMD_SET_CHANNEL` constant**

After the existing line:
```cpp
#define SA_CMD_SET_POWER       0x05
```

Add:
```cpp
#define SA_CMD_SET_CHANNEL     0x07
```

- [ ] **Step 2: Add `buildSetChannelFrame` declaration**

After the existing line:
```cpp
    static size_t    buildSetPowerFrame(uint8_t* frame, size_t frame_capacity, uint8_t powerIndex);
```

Add:
```cpp
    static size_t    buildSetChannelFrame(uint8_t* frame, size_t frame_capacity, uint8_t saChannelByte);
```

---

### Task 3: Implement `buildSetChannelFrame`

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`

- [ ] **Step 1: Add implementation after `buildSetPowerFrame`**

After the closing `}` of `buildSetPowerFrame` (currently ending around line 36), insert:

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

- [ ] **Step 2: Run tests — verify all 4 new tests pass**

```bash
platformio test --environment native
```

Expected: all previously failing tests now pass; no other tests regress. Output should end with something like:

```
test/test_smartaudio/test_smartaudio.cpp:NNN:test_build_set_channel_frame_length:PASS
test/test_smartaudio/test_smartaudio.cpp:NNN:test_build_set_channel_header:PASS
test/test_smartaudio/test_smartaudio.cpp:NNN:test_build_set_channel_channel_byte:PASS
test/test_smartaudio/test_smartaudio.cpp:NNN:test_build_set_channel_crc_byte:PASS
```

- [ ] **Step 3: Commit**

```bash
git add lib/SmartAudio/src/SmartAudio.h \
        lib/SmartAudio/src/SmartAudio.cpp \
        test/test_smartaudio/test_smartaudio.cpp
git commit -m "feat: add SmartAudio::buildSetChannelFrame with tests"
```

---

### Task 4: Implement `setChannel` (hardware method)

**Files:**
- Modify: `lib/SmartAudio/src/SmartAudio.cpp`

- [ ] **Step 1: Add `setChannel` inside the `#ifndef UNIT_TEST` block**

The `#ifndef UNIT_TEST` block starts around line 85. Add `setChannel` after the closing `}` of `setPitMode` (the last method in that block, currently ending around line 188), before the `#endif`:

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

The `SA_BAND` mapping is: Fatshark(0)→3, Raceband(1)→4, E(2)→2, B(3)→1, A(4)→0.
The `(band < 5) ? SA_BAND[band] : band` guard passes out-of-range indices through unchanged — inputs are already clamped in `main.cpp` but this prevents a buffer overread.

- [ ] **Step 2: Build the full firmware to confirm no compile errors**

```bash
platformio run
```

Expected: `SUCCESS` with no errors or warnings about `setChannel`.

- [ ] **Step 3: Run unit tests one final time**

```bash
platformio test --environment native
```

Expected: all tests pass, no regressions.

- [ ] **Step 4: Commit**

```bash
git add lib/SmartAudio/src/SmartAudio.cpp
git commit -m "feat: implement SmartAudio::setChannel via SA_CMD_SET_CHANNEL (0x07)"
```