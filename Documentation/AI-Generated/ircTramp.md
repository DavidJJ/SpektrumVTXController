# IRC Tramp VTX Protocol

The IRC Tramp protocol is a serial protocol for controlling FPV video transmitters (VTXes). It was popularized by the ImmersionRC Tramp HV and is supported by many VTX manufacturers as an alternative VTX control protocol.

---

## UART Configuration

| Parameter | Value                                     |
|-----------|-------------------------------------------|
| Baud rate | 9600                                      |
| Data bits | 8                                         |
| Parity    | None                                      |
| Stop bits | 1                                         |
| Direction | Half-duplex, single wire (`SERIAL_BIDIR`) |

Tramp uses a single shared wire for both transmit and receive. When the host sends a command frame, those 16 bytes echo back on the receive line before the VTX response arrives. The host must detect and discard the echo. See the Responses section for how Betaflight handles this.

---

## Frame Format

All Tramp frames — both commands (host → VTX) and responses (VTX → host) — are exactly **16 bytes**:

```
Byte  0:    0x0F              sync start
Byte  1:    [command]         command or response identifier
Bytes 2–3:  [param, LE]       uint16 little-endian parameter (or first response field)
Bytes 4–13: payload / padding remaining payload bytes (zero in command frames)
Byte 14:    [checksum]        integrity check
Byte 15:    0x00              sync stop
```

The total frame is always exactly 16 bytes regardless of how much payload is actually used.

---

## Checksum

The checksum is the sum of bytes **1 through 13** (13 bytes), truncated to uint8. Byte 0 (sync start, always 0x0F) is excluded. Bytes 14 and 15 are also excluded.

```
checksum = (frame[1] + frame[2] + ... + frame[13]) & 0xFF
```

This is the checksum defined in `vtx_tramp.c:trampChecksum()`, the original Betaflight VTX Tramp state machine. It is used for both building outgoing frames (`trampSendU16`) and validating incoming responses.

> **Note:** A newer Betaflight file, `tramp_protocol.c`, contains a separate function `trampCrc()` that covers bytes **0 through 13** (14 bytes, including the sync start). The two functions produce **different checksum values** for the same frame. Real VTX hardware follows the original `vtx_tramp.c` convention (bytes 1–13).

---

## Commands (Host → VTX)

### Get Config — `'v'` (0x76)

Requests the current VTX configuration. No parameter; bytes 2–13 are all zero.

```
0F 76 00 00 00 00 00 00 00 00 00 00 00 00 76 00
                                           ↑
                                    checksum = 0x76
```

---

### Get Device Limits — `'r'` (0x72)

Requests the VTX's hardware capabilities (minimum frequency, maximum frequency, maximum power). No parameter; bytes 2–13 are all zero. Betaflight sends this query on startup (`TRAMP_STATUS_OFFLINE`) to discover device limits before proceeding.

```
0F 72 00 00 00 00 00 00 00 00 00 00 00 00 72 00
                                           ↑
                                    checksum = 0x72
```

---

### Get Temperature — `'s'` (0x73)

Requests the VTX's current temperature. No parameter; bytes 2–13 are all zero. Betaflight sends this query periodically during online monitoring.

```
0F 73 00 00 00 00 00 00 00 00 00 00 00 00 73 00
                                           ↑
                                    checksum = 0x73
```

---

### Set Frequency — `'F'` (0x46)

Sets the output frequency in MHz. The value is a little-endian uint16 at bytes 2–3.

```
Frame for 5800 MHz (0x16A8):
0F 46 A8 16 00 00 00 00 00 00 00 00 00 00 04 00
         ↑  ↑                              ↑
         lo hi (little-endian)      0x46+0xA8+0x16 = 0x104 → 0x04
```

---

### Set Power — `'P'` (0x50)

Sets the transmit power in **milliwatts**. The mW value is a little-endian uint16 at bytes 2–3. The host converts a power-level index to a mW value before sending.

```
Frame for 200 mW (0x00C8):
0F 50 C8 00 00 00 00 00 00 00 00 00 00 00 18 00
         ↑  ↑                              ↑
         lo hi                      0x50+0xC8 = 0x118 → 0x18
```

---

### Set Active State — `'I'` (0x49)

Controls pit mode. The parameter is the **active state**, which is the logical inverse of pit mode:

| Byte 2 | Meaning |
|--------|---------|
| 0x00   | Inactive — RF off (pit mode on) |
| 0x01   | Active — RF on (pit mode off) |

```
Enable pit mode (active = 0):
0F 49 00 00 00 00 00 00 00 00 00 00 00 00 49 00

Disable pit mode (active = 1):
0F 49 01 00 00 00 00 00 00 00 00 00 00 00 4A 00
```

---

## Responses (VTX → Host)

The VTX only responds to the query commands (`'v'`, `'r'`, `'s'`), with one of three response frame types. Set commands (`'F'`, `'P'`, `'I'`) get no reply: Betaflight sends the set, waits `TRAMP_MIN_REQUEST_PERIOD_US`, then queries `'v'` to confirm it took (`vtx_tramp.c`, `TRAMP_STATUS_ONLINE_CONFIG`). The response type is identified by byte 1. All responses are 16 bytes with the same sync start (0x0F), checksum at byte 14, and sync stop (0x00) at byte 15.

A response is valid when all of the following are true:
1. `frame[0] == 0x0F`
2. `frame[1]` is a recognized response code (`'v'`, `'r'`, or `'s'`)
3. `frame[15] == 0x00`
4. `frame[14] == checksum(frame)`

Because Tramp is half-duplex, the host reads its own transmitted frame back on the receive line before the VTX responds. The host must discard this echo.

Betaflight (`vtx_tramp.c:trampReceive`) handles this in two ways depending on the command:

- **Set commands (`'F'`, `'P'`, `'I'`):** Byte 1 of the echo is the command character, which is not a recognized response code (`'v'`, `'r'`, `'s'`). The receive state machine rejects it at the command-byte check and continues reading.
- **Query commands (`'v'`, `'r'`, `'s'`):** Byte 1 of the echo is a recognized response code and the checksum is valid, so structural validation passes. The echo is caught by checking a key payload field that is always zero in the query frame (no parameter): frequency at bytes 2–3 for `'v'` and `'r'` echoes; temperature at bytes 6–7 for `'s'` echoes. Betaflight's `trampHandleResponse` requires those fields to be non-zero before accepting a frame as a genuine VTX response.

---

### Config Response — `'v'` (0x76)

Sent in response to a Get Config query (`'v'`). Set commands get no response; query `'v'` afterwards to read the result.

```
Byte  0:    0x0F
Byte  1:    'v' (0x76)
Bytes 2–3:  current frequency, MHz, LE uint16
Bytes 4–5:  configured power, mW, LE uint16
Byte  6:    control mode (bit 0 = race lock active)
Byte  7:    pit mode (0x00 = normal RF, non-zero = pit mode active)
Bytes 8–9:  actual output power, mW, LE uint16
Bytes 10–13: reserved (zero)
Byte 14:    checksum
Byte 15:    0x00
```

The echo check: if bytes 2–3 (frequency) are zero, the frame is an echo of the host's own command and should be discarded.

---

### Device Limits Response — `'r'` (0x72)

Sent in response to a Get Device Limits query (`'r'`). Reports the VTX's hardware capabilities.

```
Byte  0:    0x0F
Byte  1:    'r' (0x72)
Bytes 2–3:  minimum frequency, MHz, LE uint16
Bytes 4–5:  maximum frequency, MHz, LE uint16
Bytes 6–7:  maximum power, mW, LE uint16
Bytes 8–13: reserved
Byte 14:    checksum
Byte 15:    0x00
```

The echo check: if bytes 2–3 (min frequency) are zero, the frame is an echo and should be discarded.

---

### Temperature Response — `'s'` (0x73)

Sent periodically during online monitoring.

```
Byte  0:    0x0F
Byte  1:    's' (0x73)
Bytes 2–5:  reserved
Bytes 6–7:  temperature, °C, LE int16
Bytes 8–13: reserved
Byte 14:    checksum
Byte 15:    0x00
```

The echo check: if bytes 6–7 (temperature) are zero, the frame is an echo and should be discarded.

---

## Channel/Band to Frequency

Tramp has no native channel or band concept — it operates purely on MHz. A flight controller converts a band/channel pair to a frequency using a lookup table before sending a Set Frequency command.

---

## Timing

The host sends one query frame and waits up to **200 ms** for a response, and leaves at least 200 ms between commands. This matches Betaflight's `TRAMP_MIN_REQUEST_PERIOD_US`. Betaflight uses a state machine with up to 20 retries (`TRAMP_MAX_RETRIES`) to handle VTXes that miss occasional requests.
