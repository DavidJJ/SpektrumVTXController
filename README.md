# SpektrumVTXController

Translates the VTX settings from a Spektrum radio's VTX menu into SmartAudio or IRC Tramp commands, so you can set
an analog FPV video transmitter's band, channel, power and pit mode from the radio, with no flight controller in
between.

With an SRXL2 receiver the controller also sends the VTX settings back to the radio as telemetry.

Band, channel, frequency, power level, and VTX and receiver link status are shown on the onboard OLED. A Wi-Fi web UI
shows what the VTX reports and lets you set up the VTX's frequency table and power levels, import them from a
Betaflight VTX table, and back up or copy the configuration to another controller.

This README is the user manual. To build one, see **[BUILD.md](BUILD.md)** for parts, wiring, and flashing the
firmware.

**Contents**

- [Supported hardware](#supported-hardware)
- [Example installation](#example-installation)
- [First-time setup](#first-time-setup)
- [Opening the web UI](#opening-the-web-ui)
- [Setting up a VTX](#setting-up-a-vtx)
  - [Load a known VTX profile](#option-1-load-a-known-vtx-profile)
  - [Import a Betaflight VTX table](#option-2-import-a-betaflight-vtx-table)
  - [Set it up by hand](#option-3-set-it-up-by-hand)
- [Flying with it](#flying-with-it)
- [Exporting and importing a config](#exporting-and-importing-a-config)
- [Wi-Fi settings](#wi-fi-settings)
- [Receiver setting](#receiver-setting)
- [OLED and LED](#oled-and-led)
- [Troubleshooting](#troubleshooting)
- [Reference: band and power indices](#reference-band-and-power-indices)

## Supported hardware

### Spektrum receivers

| Receiver                                   | Status         | Notes                                                    |
|--------------------------------------------|----------------|----------------------------------------------------------|
| SRXL2 receivers                            | Supported      | VTX telemetry goes back to the radio                     |
| DSMX satellites (remote receivers)         | Supported      | Listen only                                              |
| DSM2 satellites                            | Supported      | Listen only                                              |
| SRXL (v1, bi-directional), e.g. SPM4649T   | In theory      | Sends the same frames as a satellite, and Spektrum's SPMVT1000 tapped it the same way, so it should work like one. Not yet tested with this controller. No telemetry back to the radio. |

Satellites were bench-tested with a DSMX and a DSM2 satellite. The decoder was also checked against captures at
11 ms and 22 ms, in 1024 and 2048 mode, from internal and external satellites. All of them use the same pins, and the
**Receiver** setting on **Auto** works out which one is connected (see [Receiver setting](#receiver-setting)).

### Video transmitters

| VTX protocol                 | Status      |
|------------------------------|-------------|
| SmartAudio (v1, v2 and v2.1) | Supported   |
| IRC Tramp                    | Supported   |
| OpenVTX, HDZero              | Planned     |

## Example installation

Here the controller is installed in a foam RC airplane with a JR R921 (DSM2) receiver and an analog VTX. It sits in
the 3D-printed case from [`case/`](case/), which has openings for 2.54 mm Dupont (servo) connectors, so the receiver
and VTX leads plug straight in.

The case is labelled next to each opening: **R** receiver, **V** video transmitter, **-** ground, **+** 5 V.

| | |
|---|---|
| <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%201.png" width="360" alt="JR R921 receiver with the satellite data line spliced to the controller lead through a Dupont joint"> | <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%202.png" width="360" alt="Fuselage hatch with the cased controller behind the camera mount and the VTX antenna"> |
| **Receiver end.** The controller listens on the satellite's data line, joined with a Dupont connector. | **In the fuselage.** The grey case sits behind the camera mount, next to the VTX and its antenna. |
| <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%203.png" width="360" alt="OLED status screen showing R 2 5695MHz, P:0 VTX:OK, SAT:OK W:OFF"> | <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%204.png" width="360" alt="OLED Wi-Fi screen showing WiFi OFF, Hold btn 2s"> |
| **Status screen.** Race band channel 2 (5695 MHz), power 0, VTX answering, satellite receiver linked, Wi-Fi off. | **Wi-Fi screen.** Wi-Fi turned itself off after the receiver linked; hold the button 2 s to turn it back on. |

## First-time setup

1. Wire the controller to the receiver and the VTX (see [BUILD.md](BUILD.md)) and flash it. The easiest way is the
   [browser installer](https://chaoticbrain.me/SpektrumVTXController/): plug the board in over USB and click **Install** (Chrome, Edge or Opera on a
   desktop computer).
2. Power it up from **5 V** (preferred) or a stable 3.3 V, never battery voltage (see
   [Powering the controller](BUILD.md#powering-the-controller)). Out of the box it runs its own open hotspot,
   **SRXL-VTX-CTRL** (Wi-Fi channel 9).
3. Connect to that network from a phone or laptop and open `http://srxl-vtx-ctrl.local` (or `http://192.168.1.1`).
4. Set up your VTX: see [Setting up a VTX](#setting-up-a-vtx).
5. Optional: give the hotspot a password, or join your own network instead (see [Wi-Fi settings](#wi-fi-settings)).

The hotspot is all you need at the field. Joining your own network is handy on the bench.

## Opening the web UI

Open `http://srxl-vtx-ctrl.local`, in hotspot or client mode. The controller announces that name over Bonjour (mDNS),
which macOS, iOS, Windows 10+ and Linux with Avahi resolve. Some Android browsers don't, so use the IP there:
`http://192.168.1.1` on the hotspot, or the IP shown on the OLED in client mode.

The name follows the hotspot name: lowercased, with spaces and other characters turned into hyphens, so a hotspot
called `My Quad #2` is at `http://my-quad-2.local`. The **WIFI** tab shows the current one. Give each controller its
own hotspot name if several share a network.

The page has three tabs, **VTX**, **WIFI** and **CONFIG**. It updates live; the dot in the top-right corner is green
while the VTX is answering.

## Setting up a VTX

The controller needs three things for your VTX, all on the **CONFIG** tab:

- the **VTX protocol** it speaks (SmartAudio or IRC Tramp)
- a **frequency table**: which frequency each of Spektrum's 5 bands × 8 channels tunes to
- a **power map**: which value to send the VTX for each of Spektrum's power levels

There are three ways to fill these in. Whichever you use, check the result on the CONFIG tab afterwards.

<p align="center">
  <img src="Documentation/screenshots/config-frequencies.png" alt="CONFIG tab with the receiver, VTX protocol, frequency table and Import-Export cards" width="320">
</p>

### Option 1: load a known VTX profile

`known-vtxs/` holds ready-made configs (protocol, frequency table and power map) for VTXs that have been tested with
the controller:

| VTX                              | File                                          |
|----------------------------------|-----------------------------------------------|
| AKK Race Ranger                  | `known-vtxs/akk-race-ranger.json`             |
| Eachine Nano V2                  | `known-vtxs/eachine-nano-v2.json`             |
| Emax (older EZ Pilot Pro VTX)    | `known-vtxs/emax-ezpilot-pro-old-vtx.json`    |
| IRC Tramp Panda                  | `known-vtxs/IRC-Tramp-Panda-spektrum-vtx-config.json` |
| Matek VTX-HV                     | `known-vtxs/MATEK_VTX_HV-spektrum-vtx-config.json`    |
| Pandarc Mini X                   | `known-vtxs/pandarc-mini-x.json`              |

1. Download the file for your VTX to your phone or laptop.
2. On the **CONFIG** tab, under **Import-Export**, press **Import VTXCTLR Config** and pick the file.
3. A message lists what was restored. If the protocol changed, the controller restarts to apply it.

These files don't contain Wi-Fi settings, so your network setup stays as it is.

### Option 2: import a Betaflight VTX table

If your VTX isn't in the list, its maker often publishes a Betaflight VTX table: a JSON file with a `vtx_table`
section. You can also save one from the **Video Transmitter** tab of Betaflight Configurator with **Save to file**.
A few are collected in `Documentation/betaflight-vtx-tables/`.

1. On the **CONFIG** tab, pick the **VTX Protocol** your VTX uses and press **Save Config** (the controller restarts
   if it changed). A Betaflight table doesn't say which protocol it is for.
2. Under **Import-Export**, press **Import Betaflight VTX Table** and pick the file.
3. Read the message that appears. It lists the bands it imported and the power mapping it chose.
4. Open the **Power Levels** tab and check the mapping (see below).

What the import does:

- **Frequencies:** each band in the file whose letter is F, R, E, B or A replaces that row of the frequency table.
  Other bands (custom letters, or bands without exactly 8 channels) are skipped, and rows the file doesn't have are
  left alone.
- **Power levels:** the file's power levels are fitted to Spektrum's levels 1–6 as a best guess. Each Spektrum level
  gets the strongest VTX level that stays inside its range (for example 26–99 mW), or the weakest one if every level
  is above it. **Off** (0) and **Manual** (7) are left as they were.

The import only touches the frequency table and the power map; the protocol, receiver and Wi-Fi settings stay as
they are. Changes are saved straight away.

### Option 3: set it up by hand

#### Protocol

Under **VTX Protocol**, pick **Smart Audio** or **IRC Tramp** and press **Save Config**. The controller restarts to
apply it.

#### Frequencies

Open the **Frequencies** tab. Each band (Fatshark, Raceband, E, B, A) shows how many of its 8 channels have a
frequency; tap a band to open it.

- **Edit a channel:** tap the pencil next to it, enter the frequency in MHz and press **Save**.
- **Add a channel:** tap the **+** on a band, pick the channel, enter the frequency and press **Add Entry**.
- **Delete a channel:** tap the bin to clear the slot. When the radio picks an empty slot, the controller ignores it
  and the VTX stays where it is, so this is how you keep the radio off frequencies your VTX can't do.

Frequencies can be 5000–5999 MHz. The standard FPV bands span 5645–5945 MHz.

<p align="center">
  <img src="Documentation/screenshots/vtx-entry-edit.png" alt="Edit Entry dialog for band F channel 4" width="240">
  <img src="Documentation/screenshots/vtx-entry-add.png" alt="Add Entry dialog" width="240">
  <img src="Documentation/screenshots/vtx-entry-delete.png" alt="Delete confirmation dialog" width="240">
</p>

#### Power levels

Open the **Power Levels** tab. The radio only sends a Spektrum power level (0–7), so each level needs the value your
VTX expects:

| Protocol             | Value to enter                                             |
|----------------------|------------------------------------------------------------|
| SmartAudio v1 / v2.0 | Power index from the VTX's power table (0, 1, 2, 3…)       |
| SmartAudio v2.1      | Power in dBm (for example 14 = 25 mW, 20 = 100 mW)         |
| IRC Tramp            | Power in mW (25, 100, 200…)                                |

The VTX tab shows the protocol version the VTX reports (for example `SA V2.1`), which tells you which row applies.

The **Label** is shown on the VTX tab. It is also read as mW for the telemetry sent back to the radio, so write it as
`25`, `100mW`, `1W` or `Off`.

Several Spektrum levels can share one value if your VTX has fewer power levels than the radio.

<p align="center">
  <img src="Documentation/screenshots/config-power-levels.png" alt="Power Levels tab mapping Spektrum levels 0-7 to VTX values and labels" width="320">
</p>

Edits to the frequency table and power map are saved as you make them. Only the **Receiver** and **VTX Protocol**
need **Save Config**.

## Flying with it

Change the band, channel, power or pit mode in your radio's VTX menu. The controller sends the change to the VTX,
reads the VTX's settings back to confirm, and retries if they don't match. It also re-reads the VTX every second, so a
VTX that is unplugged or powered later is picked up on its own.

- A channel whose slot in the frequency table is empty is ignored; the VTX stays where it is.
- The power level is sent as the value in the power map.
- Pit mode depends on the VTX: SmartAudio v1 has none, SmartAudio v2.0 can leave pit mode but not enter it, and
  SmartAudio v2.1 and IRC Tramp can do both.

### The VTX tab

<p align="center">
  <img src="Documentation/screenshots/vtx-screen.png" alt="VTX tab showing a connected SmartAudio VTX on R1 5658 MHz" width="320">
</p>

- **Reported by VTX:** the band, channel, frequency, power and pit mode the VTX itself reports, the protocol version
  (for example `SA V2`), and the receiver status (for example `SRXL2 OK`).
- **Sync line:** under the reported values, whether the VTX confirmed the last change (✓), is still being sent it
  (⏳), or rejected it (✗). It also says why a change wasn't sent at all, such as a channel with no frequency set or a
  lost connection.
- **Configured Settings:** pick a band, channel and power level and press **Apply Settings** to change the VTX from
  the web UI. This takes effect at once (no restart) and is saved; follow its progress in the sync line.

A change from the web UI holds until the radio sends a new one. With an SRXL2 receiver, the radio's current setting is
only applied again when you change it in the radio.

## Exporting and importing a config

Export a config to keep a backup before reflashing, or to copy one controller's setup to another.

### Export

1. On the **CONFIG** tab, under **Import-Export**, tick **Include Wi-Fi settings** if you want them in the file.
2. Press **Export Config**.
3. Enter a file name (it defaults to the hotspot name, for example `SRXL-VTX-CTRL`) and press **Export**. The browser
   downloads it as a `.json` file.

The file holds the protocol, receiver, frequency table, power map and the current band, channel and power. Wi-Fi
settings, including passwords **in plain text**, are left out unless you tick the box. The export is of the saved
config, so press **Save Config** first if you changed the receiver or protocol.

<p align="center">
  <img src="Documentation/screenshots/config-export.png" alt="Export Config dialog asking for a file name" width="320">
</p>

### Import

Press **Import VTXCTLR Config** and pick a file made by **Export Config** (or one from `known-vtxs/`). Every setting
in the file is restored; settings the file doesn't have, such as Wi-Fi in an export without it, stay as they are. A
message lists what was restored and anything skipped as invalid. The controller restarts if the protocol, receiver or
Wi-Fi settings changed.

Each import button recognises the other's files: a Betaflight table given to **Import VTXCTLR Config**, or the other
way round, is refused with a pointer to the right button.

## Wi-Fi settings

The **WIFI** tab has two tabs, **Access Point** and **WiFi Client**, which pick how the controller runs its Wi-Fi.

<p align="center">
  <img src="Documentation/screenshots/wifi-ap-mode.png" alt="WIFI tab in Access Point mode" width="300">
  <img src="Documentation/screenshots/wifi-client-mode.png" alt="WIFI tab in WiFi Client mode with a list of networks" width="300">
</p>

- **Access Point:** the hotspot's name, password (8–63 characters, or blank for an open network) and Wi-Fi channel
  (default 9), plus the hotspot's address and `.local` hostname. **Save Settings** restarts the controller; a new name
  also changes the hostname.
- **WiFi Client:** **Scan** lists nearby networks; tap one, enter its password and press **Save & Connect**. The
  controller restarts and joins that network. The IP address it gets is shown on the OLED and on the connection card,
  along with the `.local` hostname, which keeps the hotspot's name. If it can't connect within 15 seconds, it falls
  back to its hotspot (with the Access Point settings), so you can always get back in.

### Wi-Fi turns off in flight

Wi-Fi shares the 2.4 GHz band with your Spektrum receiver, which sits right next to the controller, so the controller
turns Wi-Fi off completely once the receiver link has been up for 3 seconds. Wi-Fi starts as usual at power-up, so the
web UI is reachable on the bench until a receiver links. A lost link never turns Wi-Fi back on.

- **Turn it back on:** hold the boot button for 2 seconds. The OLED shows `WiFi ON` as soon as you can let go; the
  controller brings back the same hotspot or network it started with. Wi-Fi then stays on, even with the receiver
  linked, until you turn it off or restart.
- **Turn it off:** hold the boot button for 2 seconds again (`WiFi OFF`).
- **Keep it on for bench work:** untick **Turn Wi-Fi off when the receiver links** at the bottom of the **WIFI** tab.
  It takes effect at once, without a restart.

> **Don't hold the boot button while powering up or plugging in USB.** GPIO9 is a strapping pin: held down at power-up,
> the ESP32-C3 starts its USB download mode instead of the firmware. Power-cycle without the button to recover.

## Receiver setting

**CONFIG → Receiver** picks what is on the receiver wire. A change takes effect after **Save Config**, which restarts
the controller.

- **Auto (SRXL2 or satellite)** (default): stays silent for 500 ms after power-up, then announces itself as an SRXL2
  device if nothing was heard, and switches to satellite (and stops transmitting) as soon as satellite frames appear.
- **SRXL2**: SRXL2 only.
- **Spektrum satellite**: never transmits. Use this when you tap a satellite wire that also feeds a flight controller
  or receiver. In Auto, if the radio is off at power-up, the satellite is silent and the controller starts announcing
  SRXL2, which would put stray bytes on the main receiver's or FC's input until the radio comes on.

With a satellite, the radio puts VTX settings into the stream only when you change them, so the controller just
listens. Only SRXL2 sends telemetry back to the radio.

## OLED and LED

For the first 10 seconds after boot the OLED shows the Wi-Fi network name and IP address. After that it shows the
status screen:

```
R1  5658MHz      band + channel and frequency the VTX reports it is on
P:3 VTX:OK PIT   Spektrum power level for the power the VTX reports; whether it answers (VTX:-- = no reply); PIT in pit mode
SRXL2:OK W:ON    receiver type (SRXL2, SAT, or RX while detecting) and whether it is sending; Wi-Fi on or off
```

The first two lines are what the VTX itself reports (read about once a second), not what was requested, so they show
where the VTX really is after power-up and whether a change took. Until the VTX first answers they show dashes
(`--  ----MHz`, `P:-`). Tramp VTXs report only the frequency, so the band and channel come from the frequency table
(or from the request, when the frequency matches it). `--` in place of the channel means the frequency is not in the
table; `P:?` means the power value is not in the power map.

The boot button has two gestures:

| Gesture | Action |
|---|---|
| Short press (under 1 second) | Cycle status screen → Wi-Fi screen → OLED off → status screen |
| Hold for 2 seconds | Turn Wi-Fi on or off (see [Wi-Fi turns off in flight](#wi-fi-turns-off-in-flight)) |

While Wi-Fi is off the Wi-Fi screen shows `WiFi OFF`, and while it is joining a network, `WiFi...`.

The OLED turns itself off 1 minute after boot. A short press wakes it on the status screen, and from then on it stays
on until you press it to off (any short press in the first minute also keeps it on). While it is off, a VTX change from
the radio or the web UI wakes it on the status screen for 1 minute, then it goes dark again; a change while that minute
runs starts it over. While the OLED is off, a 2-second
hold still flashes `WiFi ON` or `WiFi OFF`, then the OLED goes dark again.

The blue LED is on while the receiver link is up, and off when nothing is heard from the receiver.

## Troubleshooting

- **OLED shows `VTX:--`:** check the protocol under CONFIG, the wiring to the VTX's SmartAudio/Tramp pad, the common
  ground, and that the VTX is powered (some, like the AKK Race Ranger, need battery voltage rather than 5 V).
- **Garbled or missing VTX replies after reflashing the controller:** power-cycle the VTX. Some (Emax) get stuck until
  they are.
- **The VTX doesn't change when you pick a channel on the radio:** that slot in the frequency table may be empty; the
  sync line on the VTX tab says so.
- **Wrong output power:** check the power map against your VTX's protocol version (see
  [Power levels](#power-levels)), especially after a Betaflight import.
- **OLED shows `RX:--` or `SRXL2:--`:** check that the receiver is bound and the radio is on, the receiver wire goes to
  its Bind/Prog/SRXL2 port (SRXL2) or a satellite's grey data wire, and the [Receiver setting](#receiver-setting).
- **Can't find the web UI:** press the boot button to show the Wi-Fi screen (twice if the OLED is dark). If it says `WiFi OFF`, the receiver linked
  and Wi-Fi turned itself off: hold the boot button for 2 seconds. If client mode failed, the controller is back on its
  hotspot.
- **`.local` address doesn't open:** use the IP instead (`http://192.168.1.1` on the hotspot). Some Android browsers
  and VPN clients don't resolve `.local` names, and a renamed hotspot changes the name (see
  [Opening the web UI](#opening-the-web-ui)).
- **Hotspot keeps dropping out:** try another Wi-Fi channel on the WIFI tab. The default is 9, but a controller that
  saved its settings before that change keeps its old channel (3) until you pick a new one.

## Reference: band and power indices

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
