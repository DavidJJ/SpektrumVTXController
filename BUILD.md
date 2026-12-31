# Building a SpektrumVTXController

How to wire up the hardware, build and flash the firmware, and work on the code. For how to use a finished controller,
see the [README](README.md).

## Parts

- **MCU board:** ESP32-C3 supermini with 0.42" (72x40) SSD1306
  OLED — [AliExpress listing](https://www.aliexpress.us/item/3256807743067544.html)
- A Spektrum SRXL2 receiver or a Spektrum satellite (see [Supported hardware](README.md#supported-hardware))
- An analog VTX with a SmartAudio or IRC Tramp pad
- Hookup wire, and a USB cable for flashing

## Pin assignments

| GPIO | Function                                                    |
|------|-------------------------------------------------------------|
| 0    | Receiver RX (UART0, 115200 baud): SRXL2 or satellite        |
| 1    | Receiver TX (UART0): SRXL2 telemetry; idle for a satellite  |
| 5    | OLED SDA                                                    |
| 6    | OLED SCL                                                    |
| 8    | Blue LED (active low, built-in)                             |
| 9    | Boot button (active low, built-in)                          |
| 20   | VTX RX (UART1), header pin RX                               |
| 21   | VTX TX (UART1; SmartAudio 4800 / Tramp 9600 baud), header pin TX |

## Wiring

```
GPIO1  (TX) ──┬──── SRXL2 receiver signal, or satellite data wire
GPIO0  (RX) ──┘

GPIO21 (TX) ──┬──── VTX SmartAudio / Tramp pad
GPIO20 (RX) ──┘
```

Both buses are single-wire half-duplex. Each UART's TX and RX pins are tied together and to the signal wire, so the
firmware hears its own transmissions; that echo is discarded in firmware.

### Example build

The board below has three 2-pin right-angle headers on the pin row next to the USB-C connector. The **0/1** pins are
bridged with solder for the receiver wire, **TX/RX** are bridged for the VTX wire, and **5V/G** carry power. **3V3**
and **2** are left empty. The pins are bent flat along the back so the board fits in the printed case (`case/`).

| Back: headers bent flat | Front: bridged pairs | In the case |
|---|---|---|
| <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%205.png" width="240" alt="Back of the ESP32-C3 board with three pairs of right-angle header pins bent flat along the edge"> | <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%206.png" width="240" alt="Front of the board in the case base, with solder bridges across pins 0/1 and TX/RX, and header pins on 5V and G"> | <img src="Documentation/pictures/SRXL-VTX-CTRL%20-%207.png" width="240" alt="Closed white printed case with the OLED visible through a window in the lid"> |

### Grounds and VTX power

Connect ESP32 GND, receiver GND, and VTX GND together. The VTX can be powered separately. Some VTXs, like the AKK Race
Ranger, need battery voltage rather than 5 V before they answer.

### Powering the controller

> **Warning:** the ESP32-C3 board takes **5 V or 3.3 V only**. Anything above 5 V will damage it, so never connect it
> to battery voltage.

- **5 V (preferred):** feed the board's **5V** pin, or plug in USB. The board's own regulator makes the 3.3 V the chip
  needs, so a slightly noisy 5 V supply such as a BEC is fine. All testing was done this way.
- **3.3 V:** feed the board's **3V3** pin. This skips the regulator and goes straight to the ESP32-C3, so use it only
  if you know you have a clean, stable, regulated 3.3 V supply. Sags or spikes on it can brown out or damage the chip.

On a quad, take 5 V from a BEC or the flight controller's 5 V pad, not from the battery leads. The VTX can still run on
battery voltage from its own supply, as long as all grounds are common (see above).

### SRXL2 receiver

Connect GPIO0/GPIO1 to the receiver's **Bind/Prog/SRXL2** port (port 0), which is its SRXL2 bus.

### Spektrum satellite instead of SRXL2

A satellite's data goes to the same GPIO0/GPIO1 pins. There are two ways to connect it.

**Y-tap an existing satellite (recommended).** Leave the satellite plugged into its main receiver or flight controller
and splice a wire from its **grey data wire** to GPIO0/GPIO1. The controller only listens, so the receiver or FC keeps
working as before. This is how Spektrum's own SPMVT1000 VTX controller was wired: it tapped the data wire between a
DSMX satellite and an AR8000-class receiver, or between a 4648/4649T serial receiver and the flight controller.

```
Satellite ──grey data──┬──── main receiver / flight controller
                       └──── GPIO0 + GPIO1 (bridged)
GND ───────────────────────── ESP32 GND
```

If the video side and the receiver side run from **separate batteries**, also connect a ground wire between them, or
the data signal has no reference (the SPMVT1000 manual says the same). With a single battery the grounds are already
common.

For a Y-tap, set **Config → Receiver** to **Spektrum satellite** so the controller never transmits on the shared wire
(see [Receiver setting](README.md#receiver-setting)).

**Standalone satellite.** Plug a bound satellite into the controller alone: grey to GPIO0/GPIO1, black to GND, orange
to the board's **3.3 V** pin (never 5 V; it draws 20 mA at most). The controller can't bind it, so bind it with a
receiver or flight controller first.

## Build & flash

### Flash from your browser

No toolchain needed: open the [browser installer](https://chaoticbrain.me/SpektrumVTXController/) in Chrome, Edge or Opera on a desktop computer,
plug the board in over USB, click **Install** and pick the port (usually *USB JTAG/serial debug unit*). It writes the
latest release: the firmware and the web UI files. Firefox, Safari and phones can't flash from a page (they lack Web
Serial). Close any serial monitor first, because the port can only be open in one program.

Installing **erases the saved settings** (they live in the same flash partition as the web UI files), so set the VTX
protocol and Wi-Fi again afterwards. Export a config first if you want to keep it (see the README).

Each [release](https://github.com/chaoticbrain/SpektrumVTXController/releases) also has a `-full.bin` image for
`esptool.py --chip esp32c3 write_flash 0x0 <file>`.

To build it yourself instead, read on.

### Prerequisites

- [PlatformIO CLI](https://docs.platformio.org/en/latest/core/installation/index.html) — `pip install platformio`
- USB cable connected to the board

The ESP32 platform comes from [pioarduino](https://github.com/pioarduino/platform-espressif32) (Arduino core 3.x).
PlatformIO downloads it automatically on the first build. It ships a native Apple Silicon compiler, so no Rosetta 2 is
needed on M-series Macs.

### Build

```bash
platformio run
```

### Flash the firmware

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

Do this once after the first flash, and again any time files in `data/` change.

Then follow [First-time setup](README.md#first-time-setup) in the README.

## Development

### Monitor serial output

```bash
platformio device monitor
```

The board prints its IP address and `http://<hostname>.local` address on boot.

For receiver bus diagnostics, flash the debug build. Once a second it prints the receiver type and link state, frame
and error counters (bad CRC, overflow), handshakes, polls and telemetry replies:

```bash
platformio run -e debug_srxl2 --target upload && platformio device monitor
```

### Run unit tests (host, no hardware needed)

```bash
platformio test --environment native
```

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

The screenshots in `Documentation/screenshots/` were taken from the mock server.

### Config export over HTTP

The export is also available from `GET /api/export` (add `?wifi=1` for the Wi-Fi fields), as
`spektrum-vtx-config.json`.
