# SmartAudio — implementation notes

Things the TBS spec (rev 09, `Documentation/RawDocs/SmartAudio/`) doesn't spell out, learned while getting an Emax VTX
(EZ Pilot Pro) to answer.

## UART: send 8N2, receive 8N1

The spec says 4800 baud, 2 stop bits. VTXs *send* their replies with **one** stop bit and no gap between bytes.

The ESP32 UART receiver enforces the configured stop-bit count, so receiving at 8N2 loses framing after the first two
bytes. The Emax's valid reply `AA 55 09 06 27 01 08 17 1D <crc> 00` was received as `AA 55 C8 27 40 E8 D4 F9`. A bit-level
simulation of the timing reproduces that capture exactly, for any VTX baud from ~4580 to ~4860.

Betaflight never hits this because STM32 UARTs only check the first stop bit. `SmartAudio::transact()` switches the UART to 2
stop bits while sending and back to 1 for the reply (`uart_set_stop_bits()`).

## Reply framing

```
AA 55 <rsp> <len> <data ...> <crc> [00]
```

- `<rsp>` is the request command shifted right one bit (`0x05` set power → `0x02`). Get Settings replies are `0x01` (V1),
  `0x09` (V2), `0x11` (V2.1).
- `<len>` counts the data bytes **plus the CRC**. A V2 Get Settings reply is `09 06` with 5 data bytes.
  VTXs don't all agree: the Emax uses that form for Get Settings and Set Channel acks, but its Set Power ack
  (`02 03 27 0E 01 D0`) leaves the CRC out of `<len>`. The parser accepts both.
- `<crc>` is CRC8 poly 0xD5 over `<rsp> <len> <data>`, without the preamble. Host frames include the preamble in their CRC.
- VTXs append a `0x00` after the CRC. Betaflight treats `<len>` as data-only and checks the CRC against that trailing byte.
  This works because CRC8(msg ‖ crc) = 0.
- The spec's V2 example text says CRC `0xDA`; the scope trace (and the actual CRC) is `0x0A`.

Our own command echoes back on RX first (TX and RX pins share the wire), so the parser scans for the first frame that is a
valid reply to the command just sent.

## Operation mode byte (Get Settings)

| Bit | Meaning                                              |
|-----|------------------------------------------------------|
| 0   | 1 = VTX set by frequency, 0 = set by channel         |
| 1   | Pit mode running                                     |
| 2   | In-range pit flag                                    |
| 3   | Out-range pit flag                                   |
| 4   | Unlocked                                             |

In channel mode the reply's frequency field is stale; the real frequency comes from the 40-entry channel table
(A, B, E, F, R).

## Power and pit mode (as Betaflight does it)

- **V1/V2:** power is the VTX's own power byte, whatever its Betaflight vtxtable lists. The EZ Pilot Pro Emax reports
  V2 but uses **dBm** values: `14/20/23/26` for 25/100/200/400 mW (as in `BTFL_vtxtable_EZ_PILOT PRO_NEW_VTX.json`).
  Set the power map's values to those numbers.
- **Band/channel:** send Set Channel, as Betaflight does. On the Emax, Set Channel changes channel; Set Frequency was
  used before that fix and web changes didn't take effect.
- **V2.1:** power is set in dBm with the MSB set (`0x80 | dBm`).
- **Pit on:** only V2.1, via "set power 0 dBm". V2.0 cannot enter pit mode from software.
- **Pit off:** Set Mode `0x04` (clear pit).
- **Every Set Mode must include `0x08` (unlock)**. Leaving it clear locks the VTX.
