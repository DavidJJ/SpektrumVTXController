# Spektrum SRXL2 Notes

Example (non-functioning) reference code: https://github.com/SpektrumRC/SRXL2

## VTX Control Fields

**band** — VTX Band
- 0 = Fatshark
- 1 = Raceband
- 2 = E
- 3 = B
- 4 = A
- 5–7 = Reserved

**channel** — VTX Channel (0–7)

**pit** — Pit/Race mode
- 0 = Race (normal operating mode)
- 1 = Pit (reduced power mode)

When PIT is set, it overrides all other power settings.

**power** — VTX Power
- 0 = Off
- 1 = 1–14 mW
- 2 = 15–25 mW
- 3 = 26–99 mW
- 4 = 100–299 mW
- 5 = 300–600 mW
- 6 = 601 mW+
- 7 = Manual control

This value takes priority over `powerDec`. Set `power` to `0xFF` for `powerDec` to be used. If both are `0xFF`/`0xFFFF`, no power change occurs.

**powerDec** — VTX Power in decimal mW (1 mW/unit)

If `0xFFFF`, ignored and `power` is used instead. If the specified power level is not supported by the VTX, it is set to the next level below.

**region** — Region of operation
- 0 = USA
- 1 = EU

When given invalid field data, behavior is determined by the Flight Controller or VTX.
