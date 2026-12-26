# Requirements

## Purpose

Translate Spektrum VTX control signals (SRXL2, or a Spektrum satellite / SRXL v1 data wire) into industry-standard VTX
control protocols (SmartAudio, IRC Tramp, and later MSP), so Spektrum RC system users can control analog and digital
video transmitters without proprietary hardware.

## Users

Personal use by the author; released as open source (GPL-3.0-or-later) so the broader FPV community can build their own
units. The builder and flasher is assumed to be technically capable (can wire a board, flash firmware, connect to a web
UI).

## Must Do (MVP)

- Receive SRXL2 VTX control frames from a Spektrum receiver via UART (GPIO0 RX / GPIO1 TX, half-duplex)
- Receive VTX control from a Spektrum DSM2/DSMX satellite (or SRXL v1 receiver) data wire on the same pins, listen only
- Select the receiver type (Auto, SRXL2, Satellite) in the web UI; Auto detects it from the traffic on the wire
- Translate and send commands to a connected VTX via a second UART (GPIO21 TX / GPIO20 RX, half-duplex), using the
  protocol selected in the web UI: SmartAudio or IRC Tramp
- Set band, channel, power level and pit mode (where the VTX supports it), read the VTX's settings back to confirm
  each change, and retry until they match
- Report the VTX settings back to the radio as SRXL2 telemetry
- Display current band, channel, frequency, power level, VTX link status and receiver link status on the 72×40 OLED
- Serve a Wi-Fi web interface (access point, or client on an existing network) for:
    - Configuring the full VTX channel frequency table
    - Mapping Spektrum power levels to VTX power values
    - Selecting the VTX protocol and the receiver type
    - Setting Wi-Fi credentials
    - Setting the current band, channel, and power level
    - Exporting the configuration to a file and importing it, or importing a Betaflight VTX table
- Persist all configuration across power cycles
- Turn Wi-Fi off once the receiver link is up (it shares 2.4 GHz with the receiver), unless disabled in the web UI;
  a 2-second boot-button hold turns it back on or off

## Planned (Post-MVP)

- MSP output protocol for HDZero and other digital VTX systems (placeholder driver exists)
- OpenVTX output protocol support (placeholder driver exists)

## Out of Scope

- DJI O3 / Avatar digital VTX systems
- OTA firmware updates
- Flight controller telemetry pass-through beyond what MSP VTX control requires
- Multi-VTX support

## Constraints

- **Hardware:** ESP32-C3 "supermini" board with 0.42" SSD1306 OLED (AliExpress)
    - OLED: 72×40, I2C, SDA=GPIO5, SCL=GPIO6, address 0x3C; the panel sits at offset (28, 24) in the controller's
      framebuffer (the U8g2 `72X40_ER` driver handles this)
    - LED: GPIO8, active low
    - Boot button: GPIO9, active low, pulled high externally
    - Wi-Fi TX power must be reduced from the default (~21 dBm) to ~13 dBm for stable connections
    - GPIOs 11–17 reserved for internal SPI flash; not available for application use
    - Strapping pins GPIO2, GPIO8 and GPIO9: usable, but must not be held at the wrong level at reset (GPIO8 must be
      high for the bootloader to start from the boot button)
- **Pin assignments:**
    - SRXL2 / satellite: GPIO1 TX + GPIO0 RX (UART0, 115200 baud), both tied to the single receiver wire
    - VTX output: GPIO21 TX + GPIO20 RX (UART1, baud varies by protocol), both tied to the single wire to the VTX
      SmartAudio/Tramp pad
    - USB Serial/JTAG (USB CDC on boot) carries the serial log, leaving UART0 free for the receiver
- **License:** GPL-3.0-or-later
- **Language/toolchain:** C++ (Arduino framework) via PlatformIO

## Success Criteria

- Changing the VTX channel or power from a Spektrum transmitter updates the VTX via SmartAudio or IRC Tramp with no
  manual intervention, from either an SRXL2 receiver or a satellite
- OLED accurately reflects the current band/channel/power and flags VTX and receiver communication loss
- Web UI settings (channel table, power map, protocol, receiver type, Wi-Fi credentials) persist across power cycles
- Project is buildable and flashable by a technically capable third party following the README

## Tech Stack

### Hardware

- MCU: ESP32-C3 (RISC-V, 160 MHz, built-in Wi-Fi + BLE)
- Display: SSD1306 72×40 OLED over I2C (SDA=GPIO5, SCL=GPIO6)
- Compatible PlatformIO board ID: `esp32-c3-devkitm-1`

### Software

- Language: C++ (Arduino framework)
- Build system: PlatformIO
- Key libraries: U8g2 (OLED), ESPAsyncWebServer + AsyncTCP (web UI), ArduinoJson (config format), LittleFS (web UI
  files and the config file), Arduino-ESP32 UART/Wi-Fi
- Unit tests: Unity in PlatformIO's `native` environment (host, no hardware)

### Environment & Toolchain

- Target: FreeRTOS via ESP-IDF (the Arduino framework wraps this)
- Build and flash via PlatformIO CLI: `platformio run --target upload`; web UI files via `--target uploadfs`
- USB Serial/JTAG used for flashing; boot button (GPIO9) used to enter the bootloader if needed

### Protocols

| Protocol           | Direction | Physical layer                         | Baud / format |
|--------------------|-----------|----------------------------------------|---------------|
| SRXL2              | In        | Half-duplex single-wire UART (GPIO0/1) | 115200 8N1    |
| Spektrum satellite | In        | Same wire, receive only                | 115200 8N1    |
| SmartAudio         | Out       | Half-duplex single-wire UART (GPIO20/21)| 4800 8N2      |
| IRC Tramp          | Out       | Half-duplex single-wire UART (GPIO20/21)| 9600 8N1      |
| MSP (planned)      | Out       | Half-duplex single-wire UART (GPIO20/21)| configurable  |

- SRXL2 spec: https://github.com/spektrumrc/srxl2
- Satellite: `Documentation/RawDocs/Spektrum/Remote Receiver Interfacing.pdf`; VTX words per Betaflight
  `spektrum_vtx_control.h` (see issue #14)
- SmartAudio, IRC Tramp, MSP: community-documented protocols

## Open Questions

- None at present
