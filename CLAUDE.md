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
platformio test                  # Run unit tests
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
- UART pins live in `include/pins.h`: SRXL2 on GPIO1 (TX) / GPIO0 (RX), VTX on GPIO3 (TX) / GPIO4 (RX); each TX/RX pair is tied to one half-duplex wire
- VTX drivers implement `VtxProtocol` (SmartAudio and IRC Tramp work; OpenVTX and HDZero are placeholders). `VtxController` owns all command/retry/link logic and is unit-tested in the `native` env with a fake VTX
- A global gitignore with a bare `lib` pattern (common in Python templates) hides this repo's `lib/`; use `git add -f` for new files there
