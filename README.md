# SpektrumVTXController

Translates the VTX settings from a Spektrum radio's VTX menu into SmartAudio or IRC Tramp commands, so you can set
an analog FPV video transmitter's band, channel, power and pit mode from the radio, with no flight controller in
between.

With an SRXL2 receiver the controller also sends the VTX settings back to the radio as telemetry.

Band, channel, frequency, power level, and VTX and receiver link status are shown on the onboard OLED. A Wi-Fi web UI
at `http://srxl-vtx-ctrl.local` shows what the VTX reports and lets you set the band, channel and power, edit the
frequency table and power mapping, pick the VTX protocol and receiver type, set up Wi-Fi, and import, export or back up
the configuration.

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

### Preview the web UI without a board

`tools/mock-server.js` serves `data/` with a fake controller API (Node 22+, no install step):

```bash
node --watch tools/mock-server.js                      # http://localhost:8080/
node --watch tools/mock-server.js --scenario rejected --port 9000
```

Files are read from `data/` on every request, so edits show up on refresh. `--watch` restarts the server itself when
`tools/mock-server.js` changes, which resets its in-memory config to the defaults. Applying VTX settings, Wi-Fi
scans, saving and restarts all behave like the firmware. To show other states, e.g. for screenshots, open `/mock` and
pick a scenario: `connected`, `no-vtx`, `rejected`, `slow`, `tramp-pit`, `no-rx` or `unreachable`.

### Monitor serial output

```bash
platformio device monitor
```

The board prints its IP address and `http://<hostname>.local` address on boot. The OLED also shows the IP for 10
seconds (see [OLED](#oled)).

For receiver bus diagnostics, flash the debug build. Once a second it prints the receiver type and link state, frame
and error counters (bad CRC, overflow), handshakes, polls and telemetry replies:

```bash
platformio run -e debug_srxl2 --target upload && platformio device monitor
```

### Run unit tests (host, no hardware needed)

```bash
platformio test --environment native
```

## First-Time Setup

1. Out of the box the board runs its own open hotspot, **SRXL-VTX-CTRL** (Wi-Fi channel 9).
2. Connect to that network from a phone or laptop and open `http://srxl-vtx-ctrl.local` (or `http://192.168.1.1`).
3. Under **CONFIG**, pick the **VTX Protocol** and **Receiver** and press **Save Config** (the controller restarts if
   either changed). Then set the frequency table and power mapping for your VTX, or import them (see
   [Known VTX profiles](#known-vtx-profiles)).
4. Optional: under **WIFI**, give the hotspot a password, or switch to **WiFi Client** to join your own network (see
   [Web UI](#web-ui)).

The hotspot is all you need at the field. Client mode is handy on the bench.

## Using the Controller

Once it is set up, change the band, channel, power or pit mode in your radio's VTX menu. The controller sends the
change to the VTX, reads the VTX's settings back to confirm, and retries if they don't match. It also re-reads the VTX
every second, so a VTX that is unplugged or powered later is picked up on its own.

- A channel whose slot in the frequency table is empty is ignored; the VTX stays where it is.
- The power level is sent as the value in the power map (see [Power mapping](#power-mapping)).
- Pit mode depends on the VTX: SmartAudio v1 has none, SmartAudio v2.0 can leave pit mode but not enter it, and
  SmartAudio v2.1 and IRC Tramp can do both.
- A change from the web UI holds until the radio sends a new one. With an SRXL2 receiver, the radio's current setting
  is only applied again when you change it in the radio.

### OLED

For the first 10 seconds after boot the OLED shows the Wi-Fi network name and IP address. After that it shows the
status screen:

```
R1  5658MHz      band + channel, and its frequency from the table
P:3 VTX:OK       Spektrum power level, and whether the VTX answers (VTX:-- = no reply)
SRXL2:OK         receiver type (SRXL2, SAT, or RX while detecting) and whether it is sending
```

Press the **boot button** to switch between the status screen and the Wi-Fi screen.

### LED

The blue LED is on while the receiver link is up, and off when nothing is heard from the receiver.

## Web UI

Open `http://srxl-vtx-ctrl.local`, in hotspot or client mode. The controller announces that name over Bonjour (mDNS),
which macOS, iOS, Windows 10+ and Linux with Avahi resolve; some Android browsers don't, so use the IP there:
`http://192.168.1.1` on the hotspot, or the IP shown on the OLED in client mode.

The name follows the hotspot name: lowercased, with spaces and other characters turned into hyphens, so a hotspot
called `My Quad #2` is at `http://my-quad-2.local`. The WIFI tab shows the current one. Give each controller its own
hotspot name if several share a network.

The page updates live; the dot in the top-right corner is green while the VTX is answering.

### VTX tab

- **Reported by VTX:** the frequency, power and pit mode the VTX itself reports, the protocol version (for example
  `SA V2.1`), and the receiver status.
- **Sync line:** whether the VTX confirmed the last change (✓), is still being sent it (⏳), or rejected it (✗). It
  also shows why a change wasn't sent at all, such as a channel with no frequency set or a lost connection.
- **Configured Settings:** pick a band, channel and power level and press **Apply Settings**. This takes effect at
  once (no restart) and is saved; follow its progress in the sync line.

### WIFI tab

Two tabs, **Access Point** and **WiFi Client**, pick how the controller runs its Wi-Fi.

- **Access Point:** the hotspot's name, password (8–63 characters, or blank for an open network) and Wi-Fi channel
  (default 9), plus the hotspot's address and `.local` hostname. **Save Settings** restarts the controller; a new name
  also changes the hostname.
- **WiFi Client:** **Scan** lists nearby networks; tap one, enter its password and press **Save & Connect**. The
  controller restarts and joins that network. The IP address it gets is shown on the OLED, the serial monitor and the
  connection card, along with the `.local` hostname, which keeps the hotspot's name. If it can't connect within 15
  seconds, it falls back to its hotspot (with the Access Point settings), so you can always get back in.

### CONFIG tab

- **Receiver:** Auto, SRXL2 or Spektrum satellite (see
  [Spektrum satellite instead of SRXL2](#spektrum-satellite-instead-of-srxl2)).
- **VTX Protocol:** SmartAudio or IRC Tramp. A receiver or protocol change only takes effect after **Save Config**,
  which restarts the controller.
- **Frequencies | Power Levels:** two tabs on one card switch between the frequency table and the power mapping.
- **Frequencies:** 5 Spektrum bands (F, R, E, B, A) × 8 channels. Tap a slot to edit its frequency
  (5000–5999 MHz), add one, or delete it to leave it empty (an empty slot is ignored).
- **Power Levels:** Spektrum → VTX power mapping, see [Power mapping](#power-mapping).
- **Import-Export:** **Export Config** asks for a file name, defaulting to the hotspot name (`SRXL-VTX-CTRL.json`),
  and downloads the saved config. Wi-Fi settings (including passwords, in plain text) are left out unless you tick
  **Include Wi-Fi settings**. **Import VTXCTLR Config** restores such a file; Wi-Fi settings are only changed if the
  file includes them. The export is also available from `GET /api/export` (add `?wifi=1` for the Wi-Fi fields), as
  `spektrum-vtx-config.json`. **Import Betaflight VTX Table** loads a
  Betaflight `vtx_table` JSON file: bands with letters F, R, E, B or A replace those rows of the frequency table, and
  its power levels fill in the power map as a best guess. Check the power map afterwards.

Edits to the frequency table and power map are saved as you make them.

### Power mapping

The radio only sends a Spektrum power level (0–7), so each level needs the value your VTX expects:

| Protocol             | Value to enter                                             |
|----------------------|------------------------------------------------------------|
| SmartAudio v1 / v2.0 | Power index from the VTX's power table (0, 1, 2, 3…)       |
| SmartAudio v2.1      | Power in dBm (for example 14 = 25 mW, 20 = 100 mW)         |
| IRC Tramp            | Power in mW (25, 100, 200…)                                |

The **Label** is only for display (on the VTX tab and the power chip). It is also read as mW for the telemetry sent
back to the radio, so write it as `25`, `100mW`, `1W` or `Off`.

### Known VTX profiles

`known-vtxs/` holds ready-made configs (frequency table, power map and protocol) for VTXs that have been tested with
the controller: AKK Race Ranger, Eachine Nano V2, Emax (older EZ Pilot Pro VTX), IRC Tramp Panda, Matek VTX-HV and
Pandarc Mini X. Load one with **CONFIG → Import-Export → Import VTXCTLR Config**. They don't contain Wi-Fi settings,
so your network setup stays as it is.

## Troubleshooting

- **OLED shows `VTX:--`:** check the protocol under CONFIG, the wiring to the VTX's SmartAudio/Tramp pad, the common
  ground, and that the VTX is powered (some, like the AKK Race Ranger, need battery voltage rather than 5 V).
- **Garbled or missing VTX replies after reflashing the controller:** power-cycle the VTX. Some (Emax) get stuck until
  they are.
- **OLED shows `RX:--` or `SRXL2:--`:** check that the receiver is bound and the radio is on, the receiver wire goes to
  its Bind/Prog/SRXL2 port (SRXL2) or a satellite's grey data wire, and the **Receiver** setting.
- **Can't find the web UI:** press the boot button to show the Wi-Fi screen. If client mode failed, the controller is
  back on its hotspot.
- **`.local` address doesn't open:** use the IP instead (`http://192.168.1.1` on the hotspot). Some Android browsers
  and VPN clients don't resolve `.local` names, and a renamed hotspot changes the name (see [Web UI](#web-ui)).
- **Hotspot keeps dropping out:** try another Wi-Fi channel on the WIFI tab. The default is 9, but a controller that
  saved its settings before that change keeps its old channel (3) until you pick a new one.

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
| 7     | Manual     |

The web UI's **Apply Settings** offers levels 0–6. Level 7 comes only from the radio and uses whatever value the power
map gives it.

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
