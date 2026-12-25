# SpektrumVTXController

Translates the VTX settings from a Spektrum radio's VTX menu into SmartAudio or IRC Tramp commands, so you can set
an analog FPV video transmitter's band, channel, power and pit mode from the radio, with no flight controller in
between.

Channel, band, power level, and link status are shown on the onboard OLED. A Wi-Fi web UI lets you configure the
frequency table, Wi-Fi credentials, and active channel/power.

## Supported Hardware

### Spektrum receivers

| Receiver                                   | Status         | Notes                                                    |
|--------------------------------------------|----------------|----------------------------------------------------------|
| SRXL2 receivers                            | Supported      | VTX telemetry goes back to the radio                     |
| DSMX satellites (remote receivers)         | Supported      | Listen only                                              |
| DSM2 satellites                            | Supported      | Listen only                                              |
| SRXL (v1, bi-directional), e.g. SPM4649T   | In theory      | Sends the same frames as a satellite, and Spektrum's SPMVT1000 tapped it the same way, so it should work like one. Not yet tested with this controller. No telemetry back to the radio. |

Satellites were bench-tested with a DSMX and a DSM2 satellite. The decoder was also checked against captures at
11 ms and 22 ms, in 1024 and 2048 mode, from internal and external satellites. All of them use the same pins. **Config → Receiver** set to **Auto** works out which one is connected. See
[Spektrum satellite instead of SRXL2](#spektrum-satellite-instead-of-srxl2).

### Video transmitters

| VTX protocol                 | Status      |
|------------------------------|-------------|
| SmartAudio (v1, v2 and v2.1) | Supported   |
| IRC Tramp                    | Supported   |
| OpenVTX, HDZero              | Planned     |

Pick the protocol under **Config → VTX Protocol**.

## Hardware

**MCU board:** ESP32-C3 supermini with 0.42" SSD1306
OLED — [AliExpress listing](https://www.aliexpress.us/item/3256807743067544.html)

### Pin Assignments

| GPIO | Function                                           |
|------|----------------------------------------------------|
| 0    | Receiver RX (UART0, 115200 baud): SRXL2 or satellite |
| 1    | Receiver TX (UART0): SRXL2 telemetry; idle for a satellite |
| 3    | VTX TX (UART1; SmartAudio 4800 / Tramp 9600 baud)  |
| 4    | VTX RX (UART1)                                     |
| 5    | OLED SDA                                      |
| 6    | OLED SCL                                      |
| 8    | Blue LED (active low, built-in)               |
| 9    | Boot button (active low, built-in)            |

### Wiring

```
GPIO1 (TX) ──┬──── SRXL2 receiver signal, or satellite data wire
GPIO0 (RX) ──┘

GPIO3 (TX) ──┬──── VTX SmartAudio / Tramp pad
GPIO4 (RX) ──┘
```

Both buses are single-wire half-duplex. Each UART's TX and RX pins are tied together and
to the signal wire, so the firmware hears its own transmissions; that echo is discarded in
firmware.

Connect ESP32 GND, receiver GND, and VTX GND together. The VTX can be powered separately.

### Spektrum satellite instead of SRXL2

A satellite's data goes to the same GPIO0/GPIO1 pins. There are two ways to connect it.

**Y-tap an existing satellite (recommended).** Leave the satellite plugged into its main
receiver or flight controller and splice a wire from its **grey data wire** to GPIO0/GPIO1.
The controller only listens, so the receiver or FC keeps working as before. This is how
Spektrum's own SPMVT1000 VTX controller was wired: it tapped the data wire between a DSMX
satellite and an AR8000-class receiver, or between a 4648/4649T serial receiver and the
flight controller.

```
Satellite ──grey data──┬──── main receiver / flight controller
                       └──── GPIO0 + GPIO1 (bridged)
GND ───────────────────────── ESP32 GND
```

If the video side and the receiver side run from **separate batteries**, also connect a
ground wire between them, or the data signal has no reference (the SPMVT1000 manual says the
same). With a single battery the grounds are already common.

**Standalone satellite.** Plug a bound satellite into the controller alone: grey to
GPIO0/GPIO1, black to GND, orange to the board's **3.3 V** pin (never 5 V; it draws 20 mA at
most). The controller can't bind it, so bind it with a receiver or flight controller first.

The radio puts VTX settings into the satellite stream only when you change them, so the
controller just listens. Under **Config → Receiver**:

- **Auto** (default): stays silent for 500 ms after power-up, then announces SRXL2 if
  nothing was heard, and switches to satellite (and stops transmitting) as soon as satellite
  frames appear.
- **SRXL2**: SRXL2 only, as before.
- **Spektrum satellite**: never transmits. Use this for a Y-tap. In Auto, if the radio is off
  at power-up, the satellite is silent and the controller starts announcing SRXL2, which
  would put stray bytes on the main receiver's or FC's input until the radio comes on.

## Build & Flash

### Prerequisites

- [PlatformIO CLI](https://docs.platformio.org/en/latest/core/installation/index.html) — `pip install platformio`
- USB cable connected to the board

The ESP32 platform comes from [pioarduino](https://github.com/pioarduino/platform-espressif32)
(Arduino core 3.x). PlatformIO downloads it automatically on the first build. It ships a
native Apple Silicon compiler, so no Rosetta 2 is needed on M-series Macs.

### Build

```bash
platformio run
```

### Flash firmware

```bash
platformio run --target upload
```

If the upload fails, hold the **boot button (GPIO9)** while plugging in USB to force bootloader mode, then release once
the upload starts.

### Flash the web UI files

The config web page is stored in LittleFS and must be uploaded separately:

```bash
platformio run --target uploadfs
```

Do this once after first flash, and again any time files in `data/` change.

### Monitor serial output

```bash
platformio device monitor
```

The board prints its IP address on boot. The OLED also shows it for ~1.5 seconds.

### Run unit tests (host, no hardware needed)

```bash
platformio test --environment native
```

## First-Time Setup

1. On first boot with no saved Wi-Fi credentials, the board starts a hotspot named **VTXController-Setup**.
2. Connect to that network from a phone or laptop.
3. Open `http://192.168.4.1` in a browser.
4. Enter your Wi-Fi SSID and password, set your frequency table if needed, and click **Save & Restart**.
5. The board reboots and connects to your network. The IP address is shown on the OLED and serial monitor.

## Web UI

Open `http://<device-ip>/` in a browser.

- **Active Channel** — set band (0–4), channel (0–7), and power level (0–6) manually
- **Wi-Fi Credentials** — update SSID and password
- **Frequency Table** — edit the full 5×8 MHz table; rows are bands (Fatshark / Race / E / B / A), columns are channels
  1–8
- **Backup** (CONFIG tab) — **Export Config** downloads the saved config as `spektrum-vtx-config.json`. Wi-Fi
  settings (including passwords, in plain text) are left out unless you tick **Include Wi-Fi settings**. The same
  file is available from `GET /api/export` (add `?wifi=1` for the Wi-Fi fields)

Clicking **Save & Restart** writes the config to flash and reboots the device.

## Band & Power Indices

Bands follow Spektrum's VTX convention (the same for SRXL2 and satellites):

| Index | Band     |
|-------|----------|
| 0     | Fatshark |
| 1     | Raceband |
| 2     | E        |
| 3     | B        |
| 4     | A        |

Power levels follow the Spektrum power index:

| Index | Range      |
|-------|------------|
| 0     | Off        |
| 1     | 1–14 mW    |
| 2     | 15–25 mW   |
| 3     | 26–99 mW   |
| 4     | 100–299 mW |
| 5     | 300–600 mW |
| 6     | 601 mW+    |

## License

Copyright © 2026 David Just.

This project is free software: you can redistribute it and/or modify it under the terms of the [GNU General Public License](https://www.gnu.org/licenses/gpl-3.0.html) as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version (GPL-3.0-or-later). The full text is in [LICENSE](LICENSE).

In short, you may use, copy, modify and share this project, including built firmware and for commercial purposes, as long as anyone you give firmware or a device running it to:

- **gets the source:** the complete corresponding source code, including your changes
- **gets the same rights:** modified versions are released under GPL-3.0-or-later too
- **keeps the notices:** copyright and license notices stay intact

This project is distributed WITHOUT ANY WARRANTY; see the license for details.

This license covers this project's own code and documentation only. Third-party material keeps its own license:

- the datasheets and specifications in `Documentation/RawDocs/` (Spektrum, TBS, Espressif and others)
- the libraries PlatformIO downloads at build time: U8g2 (BSD-2-Clause), ArduinoJson (MIT), ESPAsyncWebServer and AsyncTCP (LGPL-3.0), the Arduino-ESP32 core (LGPL-2.1-or-later), and ESP-IDF (Apache-2.0)
