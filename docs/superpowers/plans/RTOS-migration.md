# SRXL2 FreeRTOS Task Migration — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Move SRXL2 bus handling out of `loop()` into its own FreeRTOS task, so the receiver link is answered in time no matter how long the VTX drivers block. This is code-review finding #8 from the SRXL2 bring-up.

**Architecture:** A new `srxl2` task owns UART0 end to end. It reads frames, runs the existing `Srxl2` link state machine, and sends telemetry and handshake replies **immediately, from inside the task**. `loop()` no longer touches the SRXL2 UART. The two sides exchange data through three small thread-safe channels:

1. VTX commands, task → loop: a one-slot FreeRTOS queue (mailbox). The newest command overwrites an unread one.
2. Telemetry values, loop → task: a snapshot struct behind a spinlock. The task reads it when a poll arrives.
3. Link status and debug counters, task → loop: read through accessors.

The VTX drivers stay in `loop()`, but their reply waits yield the CPU instead of spinning.

**Tech Stack:** C++/Arduino on ESP-IDF FreeRTOS (pioarduino), PlatformIO, Unity (native tests)

---

## Why

`loop()` currently runs everything in turn. `SmartAudio::transact()` spins for up to `SA_RESPONSE_TIMEOUT_MS` (120 ms), and `IrcTramp::parseResponse()` for up to `TRAMP_RESPONSE_TIMEOUT_MS` (200 ms). Meanwhile:

- **Lost bytes:** receiver frames (~2900 B/s, ~90 frames/s) pile up in the 256-byte UART buffer, which holds about 88 ms. Longer stalls lose bytes. These show up as "unsynced" counts in the `debug_srxl2` build.
- **Skipped polls:** telemetry polls addressed to us (`replyID == 0x80`, ~10/s) that arrive during a stall are skipped. Review fix #4 made this deliberate, because a late reply collides with the master's next frame. So each blocking VTX exchange costs telemetry updates.
- **Fragile timeout:** the 50 ms link timeout (`RX_TIMEOUT_MS`) only survives a stall because `poll()` drains the buffer before checking timeouts (review fix in `447a4c6`). That's a workaround, not a fix.

A dedicated, higher-priority task removes all three, because the VTX drivers can no longer delay the SRXL2 side.

## Platform facts this plan relies on

Checked against the installed framework (`framework-arduinoespressif32-libs/esp32c3/sdkconfig` and the core sources):

| Fact | Value | Consequence |
|---|---|---|
| Cores | `CONFIG_FREERTOS_UNICORE=y` (single RISC-V core) | Priority decides who runs. A high-priority task that never blocks starves everything below it, so the SRXL2 task must always block. |
| Tick rate | `CONFIG_FREERTOS_HZ=1000` | `vTaskDelay(1)` = 1 ms. At 115200 baud that is ~11.5 bytes, well under the UART buffer. |
| `loopTask` priority | 1 (`main.cpp: xTaskCreateUniversal(loopTask, ..., 1, ...)`) | The SRXL2 task goes above it. |
| AsyncTCP task priority | 10 (`CONFIG_ASYNC_TCP_PRIORITY`) | Web requests can pre-empt anything at priority 10 or below. |
| lwIP / Wi-Fi | 18 / ~23 | They pre-empt SRXL2 briefly; that's acceptable. |
| Task watchdog | 5 s, idle task not checked | Busy-wait loops don't trip it today, but they do starve lower-priority tasks. |
| `HWCDC::write` | Waits up to `tx_timeout_ms` (100 ms) per chunk, up to ~20 chunks when the host is plugged in but not reading | **A log line can block for up to ~2 s.** Nothing time-critical may log from the SRXL2 task (see Task 6). |

**Priority choice:** SRXL2 at **12**, above AsyncTCP (10) so web traffic can't delay a telemetry reply, and below lwIP (18). The task blocks every iteration, so it can't starve AsyncTCP or `loopTask`.

---

## File Map

| File | Change |
|------|--------|
| `lib/Srxl2/src/Srxl2.h` | `onFrame()` returns an `Action`; add `VtxTelemetry` snapshot type; replace `poll()`, `telemPending()` and `sendTelemetry()` with `begin()` (starts the task), `takeVtxCommand()`, `setTelemetry()`, `linked()` and `stats()` |
| `lib/Srxl2/src/Srxl2.cpp` | The pure state machine stays outside `UNIT_TEST`. Add the task loop, mailbox, spinlock snapshot, and immediate replies. Move debug *printing* out of the task. |
| `test/test_srxl2/test_srxl2.cpp` | Replace pending-flag assertions with `Action` assertions; add snapshot and telemetry-building tests |
| `src/main.cpp` | Drop `srxl2.poll()`, `telemPending()` and `sendTelemetry()`. Take commands from the mailbox, publish the telemetry snapshot, set `srxlActive` from `linked()`, print debug stats. |
| `lib/SmartAudio/src/SmartAudio.cpp` | Reply wait yields (`delay(1)` when no byte is waiting) instead of spinning |
| `lib/IrcTramp/src/IrcTramp.cpp` | Same yielding change in `parseResponse()` |
| `CLAUDE.md` | Document the task, its priority, and the "no logging in the SRXL2 task" rule |

---

## Task 0 — Baseline measurements (do this first, on hardware)

These numbers are the "before" column for the final verification.

**Files:** `lib/Srxl2/src/Srxl2.cpp` (debug-only counters)

- [ ] Add to `DbgCounters` (debug build only):
  - `pollsForUs`: CRC-valid control frames with `replyID == SRXL_MY_DEVICE_ID`
  - `replyLatencyMaxUs`: worst time from the end of a poll frame being parsed to `srxlSerial.write()` of the telemetry, in `micros()`
- [ ] Print both in the 1 s summary line.
- [ ] Flash `debug_srxl2` and record 30 s in each of these scenarios:
  1. VTX connected and answering (SmartAudio heartbeat once a second)
  2. VTX signal wire unplugged (SmartAudio times out every 2 s, `OFFLINE_RETRY_MS`)
  3. Several web UI changes in a row (each set command is followed by a read)
- [ ] Record per scenario: `telemTx / pollsForUs` (reply ratio), `unsynced`/s, `replyLatencyMaxUs`, and whether `state` ever left `running`.
- [ ] Commit the counters on the feature branch: `chore(srxl2): baseline counters for RTOS migration`.

---

## Task 1 — Make the state machine return actions instead of pending flags

Today `onFrame()` sets `_telemPending` / `_replyTo` and the main loop acts on them later. In the task, the reply goes out right after the frame. So `onFrame()` should say what to do.

**Files:** `lib/Srxl2/src/Srxl2.h`, `lib/Srxl2/src/Srxl2.cpp`, `test/test_srxl2/test_srxl2.cpp`

- [ ] Add to `Srxl2.h`:

```cpp
struct Action {
    enum Kind : uint8_t { NONE, TELEMETRY, HANDSHAKE } kind = NONE;
    uint8_t dest = 0;   // HANDSHAKE: destDevID to send to
};
```

- [ ] Change `void onFrame(...)` to `Action onFrame(const uint8_t* frame, size_t len, uint32_t now)`:
  - A handshake to us while not `ANNOUNCE` → `{HANDSHAKE, src}`. While `ANNOUNCE` → `NONE` (reference behaviour, unchanged).
  - A control frame with `replyIdOf() == SRXL_MY_DEVICE_ID` → `{TELEMETRY}`.
  - Everything else → `NONE`.
- [ ] Delete `_telemPending`, `_replyTo` and `telemPending()`. `handshakeDue()` keeps only the timer-driven unprompted handshake.
- [ ] The "only the newest frame can be answered" rule from review fix #4 becomes structural: an action is executed as soon as it's returned, so no reply is ever late.
- [ ] Update tests:
  - `test_link_ctrl_poll_for_us_sets_telem_pending` → asserts `onFrame(...).kind == TELEMETRY`
  - `test_link_replies_to_unsolicited_master_handshake` → asserts `{HANDSHAKE, 0x21}`
  - `test_link_master_handshake_answers_announcement` → asserts `NONE`
  - Delete `test_link_stale_poll_is_not_answered` and `test_link_stale_handshake_is_not_answered` (there's no stored state to go stale), and add `test_link_poll_for_other_device_returns_none`
- [ ] `platformio test -e native -f test_srxl2`: all pass.
- [ ] Commit: `refactor(srxl2): onFrame returns the reply to send`.

---

## Task 2 — Telemetry snapshot (loop → task)

The task must build a telemetry frame the instant a poll arrives, from values `loop()` owns: band, channel, pit, power level and mW.

**Files:** `lib/Srxl2/src/Srxl2.h`, `lib/Srxl2/src/Srxl2.cpp`, tests

- [ ] Add:

```cpp
struct VtxTelemetry {
    uint8_t  band = 0, channel = 0, pit = 0, power = 0;
    uint16_t powerMw = 0;
};
```

- [ ] `void setTelemetry(const VtxTelemetry& t)` copies under a `portMUX_TYPE` spinlock (`portENTER_CRITICAL` / `portEXIT_CRITICAL`). The struct is 6 bytes, so the critical section is a few instructions. On the native build (`UNIT_TEST`) the lock macros are no-ops.
- [ ] Add a pure `static size_t buildTelemetryReply(uint8_t* frame, size_t size, uint8_t masterId, const VtxTelemetry& t)`. It wraps `buildTelemetryFrame()` and picks dest = `masterId` or `0xFF`. Unit-test it: dest selection, little-endian `powerMw`, `0xFF` padding.
- [ ] Commit: `feat(srxl2): telemetry snapshot for cross-task publishing`.

---

## Task 3 — VTX command mailbox (task → loop)

**Files:** `lib/Srxl2/src/Srxl2.h`, `lib/Srxl2/src/Srxl2.cpp`

- [ ] Create a one-slot queue in `begin()`: `xQueueCreate(1, sizeof(VtxPacket))`.
- [ ] When the task decodes a VTX command, call `xQueueOverwrite(_vtxQueue, &pkt)`. The newest command wins, matching today's "keep the newest VTX command" behaviour.
- [ ] `bool takeVtxCommand(VtxPacket& out)` does `xQueueReceive(_vtxQueue, &out, 0)`, never blocking.
- [ ] Keep change detection (`lastSrxl` compare) in `main.cpp`. The receiver repeats VTX frames for seconds after a change, and only a *change* is a request.
- [ ] Commit: `feat(srxl2): VTX command mailbox`.

---

## Task 4 — The SRXL2 task

**Files:** `lib/Srxl2/src/Srxl2.cpp`, `lib/Srxl2/src/Srxl2.h`

- [ ] `begin()`: open UART0 as today (open-drain TX, pull-up RX), `resetLink()`, create the queue, then
  `xTaskCreate(taskEntry, "srxl2", 4096, this, SRXL2_TASK_PRIORITY /* 12 */, &_task)`.
  Single core, so no pinning is needed.
- [ ] Task body (sketch):

```cpp
void Srxl2::run() {
    for (;;) {
        while (srxlSerial.available()) {
            // existing byte -> frame assembly from poll()
            // on a complete, CRC-valid frame:
            const Action a = onFrame(_buf, _bufLen, millis());
            if (parseVtx(_buf, _bufLen, &pkt)) xQueueOverwrite(_vtxQueue, &pkt);
            if (a.kind == Action::TELEMETRY) sendTelemetryNow();
            else if (a.kind == Action::HANDSHAKE) sendHandshake(a.dest);
        }
        const int16_t hs = handshakeDue(millis());
        if (hs != NO_HANDSHAKE) sendHandshake(static_cast<uint8_t>(hs));
        vTaskDelay(1);   // always block: single core, priority 12
    }
}
```

- [ ] `sendFrame()`'s echo discard currently spins for up to 10 ms. Change it to `srxlSerial.readBytes()` with `setTimeout(10)`, which blocks through the driver and yields.
  - [ ] While doing this, look at the occasional leftover echo tail seen on the bench (`01 01 00 02 19 00 00 FF … 6C 9C` in unsynced samples). The echo discard sometimes stops before the whole echo is in. Consider discarding until `len` echo bytes are read *or* the line has been idle for 2 byte times.
- [ ] `linked()` reads `_state`, which the task writes. Make `_state` a `std::atomic<State>` (single byte, lock-free on RV32), or expose a separate `std::atomic<bool> _linked`.
- [ ] `_masterId` is read only inside the task after this change, so it needs no protection.
- [ ] Remove `poll()`, `sendTelemetry()` and `telemPending()` from the public API.
- [ ] Optional, later: replace `vTaskDelay(1)` polling with `srxlSerial.onReceive()` + `xTaskNotifyGive()`, and `ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5))` for the timer path. Only do this if Task 8 shows that 1 ms polling isn't enough. It isn't needed for correctness.
- [ ] Commit: `feat(srxl2): run the receiver link in its own FreeRTOS task`.

---

## Task 5 — Rewire `main.cpp`

**Files:** `src/main.cpp`

- [ ] Delete the `srxl2.poll(&pkt)` / `telemPending()` / `sendTelemetry()` block.
- [ ] Replace it with:

```cpp
VtxPacket pkt{};
const bool gotVtx = srxl2.takeVtxCommand(pkt);
state.srxlActive = srxl2.linked();
// existing srxlChanged / requestChannel / requestPowerLevel / requestPitMode logic, unchanged
```

- [ ] Publish telemetry whenever its inputs change (cheap, so it can also run every loop):

```cpp
srxl2.setTelemetry({state.srxlBand, state.srxlChannel, uint8_t(state.pitMode ? 1 : 0),
                    state.powerLevel, config.powerMw(state.powerLevel)});
```

- [ ] `srxl2.begin()` must still run after `routeConsoleToUsb()`, and can stay where it is in `setup()`. The ESP32 boots after the receiver anyway, and the reset test showed the receiver keeps polling `0x80` across ESP32 restarts.
- [ ] Commit: `refactor: main loop talks to SRXL2 through the task's channels`.

---

## Task 6 — Keep logging out of the SRXL2 task

`HWCDC::write` can block for up to ~2 s when a USB host is plugged in but not reading (see Platform facts). A log call in the task would stall the receiver link exactly as the VTX drivers do now.

**Files:** `lib/Srxl2/src/Srxl2.cpp`, `src/main.cpp`

- [ ] **Release build:** the task must not call `log_x`, `printf` or `Serial`. Audit for this: `grep -n "log_\|printf\|Serial" lib/Srxl2/src/Srxl2.cpp` outside `#ifdef SRXL2_DEBUG` must show nothing in task code paths.
- [ ] **Debug build:** counters stay in the task. The 1 s summary moves to `loop()`, which copies the counters with `Srxl2::stats()` (under the same spinlock, then reset) and prints them.
- [ ] Hex dumps (handshakes, VTX frames, bad CRCs, 1/s samples) are the exception. Copy the frame into a small `xQueueSend(..., 0)` ring of dump records (drop when full), and let `loop()` print them. The task never waits on USB.
- [ ] Consider `Serial.setTxTimeoutMs(0)` in `setup()`, so a stuck host makes logs drop instead of stalling `loop()` too. **Verify on hardware first** that boot logs still appear when the monitor is opened late.
- [ ] Commit: `fix(srxl2): no USB logging from the SRXL2 task`.

---

## Task 7 — VTX drivers yield while waiting

With SRXL2 in its own task these waits no longer hurt the link. Spinning still keeps the only core busy for up to 200 ms, which starves every task at priority 1 or below (the idle task and anything else at loop priority). Higher-priority tasks such as SRXL2 and AsyncTCP still pre-empt it.

**Files:** `lib/SmartAudio/src/SmartAudio.cpp`, `lib/IrcTramp/src/IrcTramp.cpp`

- [ ] `SmartAudio::transact()`: change the `if (!saSerial.available()) continue;` spin to `if (!saSerial.available()) { delay(1); continue; }`.
  - [ ] Check that the 120 ms deadline and `findReply()` byte-by-byte parsing still see the whole reply. 4800 baud is ~2 ms per byte, so a 1 ms yield can't lose bytes; the UART driver buffers them.
- [ ] `IrcTramp::parseResponse()`: same change.
- [ ] Existing native tests must still pass (the hardware paths are not compiled there).
- [ ] Commit: `perf(vtx): yield while waiting for VTX replies`.

---

## Task 8 — Verification (hardware)

Re-run the three Task 0 scenarios with `debug_srxl2` and compare:

| Metric | Expected after |
|---|---|
| Reply ratio `telemTx / pollsForUs` | **1.0 in all three scenarios**, including the unplugged VTX |
| `replyLatencyMaxUs` | Under ~2 ms (one 1 ms tick plus frame time), not tens of ms |
| `unsynced`/s | ~0 (any remainder should be the echo-tail issue from Task 4, not stalls) |
| `state` | `running` throughout; `hsTx=0` |
| SmartAudio | Same reply rate as the baseline; a transmitter change still reaches `sync confirmed` |

Also check:

- [ ] Telemetry on the transmitter (band, channel, pit, mW) still updates within about a second of a change.
- [ ] A web UI change still works, and the web UI shows correct live state.
- [ ] Unplug the receiver: `linked()` drops within ~50 ms and the LED goes off. Plug it back in: it recovers.
- [ ] ESP32-only reset with the receiver powered: telemetry resumes (repeat of the review #1 test).
- [ ] Leave the USB monitor closed for a few minutes with the cable attached, then open it. The link must never have dropped (check by grepping the summary lines once you reconnect, or watch the LED).
- [ ] `platformio test -e native` passes, and both `esp32-c3-devkitm-1` and `debug_srxl2` build with no warnings.

---

## Task 9 — Docs

- [ ] `CLAUDE.md` Key Notes: SRXL2 runs in task `srxl2` (priority 12, 4 KB stack). `loop()` talks to it only through `takeVtxCommand()`, `setTelemetry()`, `linked()` and `stats()`. No logging from the task.
- [ ] While there, add the bring-up facts that are still missing: receiver port 0 (Bind/Prog/SRXL2), GPIO0+GPIO1 bridged, device ID `0x80` announces itself, telemetry `powerDec` is little-endian.

---

## Out of scope (follow-ups)

These are existing cross-task races between the AsyncTCP task (priority 10) and `loop()`. They aren't caused by this migration, but they're the same class of bug and worth a separate plan:

- **Torn command reads:** `WebUI::pollVtxCmd()` hands over a `VtxCmd` struct guarded only by `volatile bool sVtxCmdPending`. The AsyncTCP task can overwrite `sVtxCmd` while `loop()` copies it. This should be a one-slot queue like Task 3.
- **Torn state reads:** the SSE connect handler serializes `*sVtxState` from the AsyncTCP task while `loop()` writes `state`, so a new client can see a half-updated snapshot. A good fix is to copy under a lock, or send only from `loop()`.
- **Config writes:** web config saves (`/api/config`) modify `VtxConfig` from the AsyncTCP task while `loop()` and `VtxController` read it. Today a restart follows most saves, which hides this.

## Risks

- **Starvation:** a bug that makes the SRXL2 task spin starves the whole system on this single-core chip. Guard against it in code review, and keep `vTaskDelay(1)` (or a blocking wait) unconditional at the end of every iteration.
- **Stack size:** 4 KB is a guess. Check `uxTaskGetStackHighWaterMark()` in the debug build during Task 8 and leave at least 1 KB headroom.
- **Wi-Fi bursts:** lwIP and Wi-Fi (priority 18 and up) can still pre-empt the task. If Task 8 shows reply latency spikes that line up with web traffic, measure before raising the priority any further.
