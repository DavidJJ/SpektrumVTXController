# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Requirements

See [REQUIREMENTS.md](REQUIREMENTS.md) for full project definition and scope.

## Project Overview

SpektrumVTXController is an ESP32-C3 project that translates Spektrum SRXL2 VTX control signals into SmartAudio, IRC Tramp, and MSP protocols for controlling FPV drone video transmitters. Target hardware is an ESP32-C3 "supermini" development board with a 72x40 SSD1306 OLED display.

## Build & Flash Commands

```bash
platformio run                   # Build
platformio run --target upload   # Build and flash to device
platformio run --target clean    # Clean build artifacts
platformio test -e native        # Run unit tests on the Mac (plain `run` skips this env)
node --watch tools/mock-server.js  # Serve data/ web UI with a fake API on :8080 (/mock switches scenarios)
# Release: every merge into stable touching src/lib/include/data/platformio.ini is tagged YYYY.MM.DD-N (UTC) and released by .github/workflows/release.yml
```

## Hardware

- **MCU:** ESP32-C3 (RISC-V, 160MHz, built-in Wi-Fi + BLE)
- **Display:** 72x40 SSD1306 OLED over I2C — SDA=GPIO5, SCL=GPIO6
- **LED:** GPIO8 (blue)
- **Boot button:** GPIO9

## Project Structure

```
src/main.cpp          # Arduino setup()/loop() entry point
include/              # Project-wide headers
lib/                  # Local component libraries (PlatformIO auto-discovers)
test/                 # PlatformIO unit tests
SpketrumVTXControllerVault/RawDocs/  # Hardware datasheets and notes
```

PlatformIO convention: reusable drivers/components go in `lib/<ComponentName>/src/`.

## Key Notes

- Framework is Arduino (via PlatformIO on ESP-IDF), so FreeRTOS primitives are available
- Wi-Fi TX power can be tuned — see notes in `SpketrumVTXControllerVault/RawDocs/ESP32-C3-OLED_notes.md`
- UART pins live in `include/pins.h`: SRXL2 on GPIO1 (TX) / GPIO0 (RX), VTX on GPIO21 (TX) / GPIO20 (RX); each TX/RX pair is tied to one half-duplex wire
- The Tramp driver sets GPIO21 (VTX TX) open-drain with a pull-up after `begin()`. Push-pull TX holds the shared wire high and small Tramp VTXs (Eachine Nano V2) cannot pull it low to reply: we saw our echo, then silence. Use `gpio_ll_od_enable()`, not `gpio_set_direction()`, which also detaches the pad from the UART
- VTX drivers implement `VtxProtocol` (SmartAudio and IRC Tramp work; OpenVTX and HDZero are placeholders). `VtxController` owns all command/retry/link logic and is unit-tested in the `native` env with a fake VTX. `VtxRequests` (`lib/VtxRequests`) sits on top: it decides which request wins (receiver repeats, satellite-after-web, rejected channels), holds the commanded state, builds telemetry and the `VtxState` snapshot; `loop()` only passes data in and logs
- SRXL2 runs in its own FreeRTOS task `srxl2` (priority 12, above AsyncTCP's 10; 4 KB stack), which owns UART0 and replies to polls/handshakes immediately. `loop()` talks to it only through `takeVtxCommand()`, `setTelemetry()`, `rxType()`, `rxLinked()` and `printDebug()`. **Never log from the task**: a USB CDC write can block for ~2 s when a host is attached but not reading. The chip is single-core, so the task must block (`vTaskDelay`) every iteration or it starves everything below it
- The same `srxl2` task also reads a Spektrum satellite / SRXL v1 on GPIO0/1 (`lib/Srxl2/src/SpektrumSat.*`, receive only). `RxDetect` decides SRXL2 vs satellite and gates every transmit: Auto stays silent 500 ms (a satellite takes falling edges in its first 200 ms as bind pulses), then announces SRXL2 but switches to satellite for good when 16-byte frames appear. Satellite VTX words are `0xE000E000`-marked servo words 6-7 of phase-0 frames, sent ~4× on change only; never trust the system byte (external remotes have none, DSMX sats on DSM2 links report `B2`)
- Wi-Fi goes fully off (`WIFI_OFF`) 3 s after the receiver links (`wifiAutoOff`, live, no restart); a 2 s boot-button hold toggles it, and a manual "on" overrides auto-off until restart. `WifiControl` (`lib/WifiControl`, unit-tested natively with a fake radio) owns it: `WifiPolicy` decides when, it picks station vs hotspot, falls back to the hotspot after the join timeout without blocking `loop()`, and closes the SSE clients before stopping the radio. `WiFiMgr` is only the ESP32 `WifiRadio` adapter (station, hotspot, mDNS); `ButtonGesture` turns the button into presses. Short press acts on release so a hold never also switches screens
- SRXL2 bring-up facts: the receiver's port 0 (Bind/Prog/SRXL2) is the bus; GPIO0 and GPIO1 are bridged to its single wire; we use device ID `0x80` because only a low-nibble-0 device announces itself; the telemetry `powerDec` field is little-endian
- **Whenever a backend endpoint changes, update `tools/mock-server.js` in the same change.** Route rules (validation, status codes, restart decisions) live in `lib/WebApi` and are pinned by `test/test_web_api`; `WebUI.cpp` only parses, saves and sends. The mock fakes every route in `lib/WebUI/src/WebUI.cpp` (and the SSE `state` fields from `WebApi::stateJson()`, and the config fields from `VtxConfig`) so the web UI can run without a board. A route added, removed or renamed, a field added to or dropped from its JSON, a changed status code or a new validation rule must be mirrored there, or the mock drifts from the firmware. Field names are pinned in `test/fixtures/api-contract.json`: `test/test_web_api` fails when the firmware's JSON stops matching it and the mock refuses to start when its objects do, so a renamed or added field means updating the fixture, the firmware and the mock together
- A global gitignore with a bare `lib` pattern (common in Python templates) hides this repo's `lib/`. Use `git add -f` for any path under `lib/`, tracked files included: a plain `git add lib/<dir>` fails with "paths are ignored", and in a `git add ... && git commit` chain the commit silently never happens
