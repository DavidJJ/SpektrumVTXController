# Requirements

## Purpose

Translate Spektrum SRXL2 VTX control signals into industry-standard VTX control protocols (SmartAudio, IRC Tramp, MSP),
enabling Spektrum RC system users to control analog and digital video transmitters without proprietary hardware.

## Users

Personal use by the author; released as open-source (AGPL-3.0) so the broader FPV community can build their own units.
The builder and flasher is assumed to be technically capable (can wire a board, flash firmware, connect to a web UI).

## Must Do (MVP)

- Receive SRXL2 VTX control frames from a Spektrum receiver via UART (GPIO0 RX / GPIO1 TX, half-duplex)
- Receive VTX control from a Spektrum DSM2/DSMX satellite (or SRXL v1 receiver) data wire on the same pins, listen only
- Translate and output SmartAudio commands to a connected VTX via a second UART (GPIO3 TX / GPIO4 RX, half-duplex)
- Display current channel, band, power level, and VTX link status on the 72×40 OLED
- Serve a Wi-Fi web interface for:
    - Configuring the full VTX channel frequency table
    - Setting Wi-Fi credentials
    - Setting the current channel, band, and power level
- Persist all configuration across power cycles

## Planned (Post-MVP)

- IRC Tramp output protocol support
- MSP output protocol for HDZero and other digital VTX systems
- OpenVTX output protocol support

## Out of Scope

- DJI O3 / Avatar digital VTX systems
- OTA firmware updates
- Flight controller telemetry pass-through beyond what MSP VTX control requires
- Multi-VTX support

## Constraints

- **Hardware:** ESP32-C3 "supermini" board with 0.42" SSD1306 OLED (AliExpress)
    - OLED: 72×40, I2C, SDA=GPIO5, SCL=GPIO6, address 0x3C; framebuffer origin offset (28, 24)
    - LED: GPIO8, active low
    - Boot button: GPIO9, active low, pulled high externally
    - Wi-Fi TX power must be reduced from default (~21 dBm) to ~13 dBm for stable connections
    - GPIOs 11–17 reserved for internal SPI flash; not available for application use
    - Strapping pins GPIO0 and GPIO2: usable but avoid signals that could be pulled low at boot
- **Pin assignments:**
    - SRXL2: GPIO1 TX + GPIO0 RX (UART0, 115200 baud), both tied to the single SRXL2 wire
    - VTX output: GPIO3 TX + GPIO4 RX (UART1, baud varies by protocol), both tied to the single wire to the VTX
      SmartAudio/Tramp pad
- **License:** GPL-3.0-or-later
- **Language/toolchain:** C/Arduino via PlatformIO

## Success Criteria

- Changing the VTX channel from a Spektrum transmitter updates the VTX via SmartAudio with no manual intervention
- OLED accurately reflects the current channel/band/power and flags VTX communication loss
- Web UI correctly persists channel table and Wi-Fi credentials across power cycles
- Project is buildable and flashable by a technically capable third party following the README

## Tech Stack

### Hardware

- MCU: ESP32-C3 (RISC-V, 160 MHz, built-in Wi-Fi + BLE)
- Display: SSD1306 72×40 OLED over I2C (SDA=GPIO5, SCL=GPIO6)
- Compatible PlatformIO board ID: `esp32-c3-devkitm-1`

### Software

- Language: C/Arduino
- Build system: PlatformIO
- Key libraries: U8g2 (OLED), ESPAsyncWebServer + LittleFS (web UI + config persistence), Arduino-ESP32 UART/Wi-Fi

### Environment & Toolchain

- Target: bare-metal / FreeRTOS via ESP-IDF (Arduino framework wraps this)
- Build and flash via PlatformIO CLI: `platformio run --target upload`
- USB Serial/JTAG used for flashing; boot button (GPIO9) used to enter bootloader if needed

### Protocols

| Protocol            | Direction | Physical layer                       | Baud         |
|---------------------|-----------|--------------------------------------|--------------|
| SRXL2               | In        | Half-duplex single-wire UART (GPIO0/1) | 115200       |
| Spektrum satellite  | In        | Same wire, receive only                | 115200       |
| SmartAudio          | Out       | Half-duplex single-wire UART (GPIO3/4) | 4800         |
| IRC Tramp           | Out       | Half-duplex single-wire UART (GPIO3/4) | 9600         |
| MSP (planned)       | Out       | Half-duplex single-wire UART (GPIO3/4) | configurable |

- SRXL2 spec: https://github.com/spektrumrc/srxl2
- Satellite: `Documentation/RawDocs/Spektrum/Remote Receiver Interfacing.pdf`; VTX words per Betaflight `spektrum_vtx_control.h` (see issue #14)
- SmartAudio, IRC Tramp, MSP: community-documented protocols

## Open Questions

- Whether a LICENSE file and README should be created before any code is written
