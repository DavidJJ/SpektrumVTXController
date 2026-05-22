Example (non functioning) code for spektrum SRXL2 can be found at:
https://github.com/SpektrumRC/SRXL2

Spektrum VTX control values:

band: VTX Band (0 = Fatshark, 1 = Raceband, 2 = E, 3 = B, 4 = A, 5-7 = Reserved)

channel: VTX Channel (0-7)

pit: Pit/Race mode (0 = Race, 1 = Pit). Race = (normal operating) mode. Pit = (reduced power) mode.
When PIT is set, it overrides all other power settings.

power: VTX Power (0 = Off, 1 = 1mw to 14mW, 2 = 15mW to 25mW, 3 = 26mW to 99mW, 4 =
100mW to 299mW, 5 = 300mW to 600mW, 6 = 601mW+, 7 = manual control)
    * Note: This power value has priority over powerDec if both are set. power must be 0xFF for powerDec
            to be used. If both power and powerDec are 0xFF/0xFFFF, then no power change should occur
powerDec: VTX Power as a decimal 1mw/unit. If set to 0xFFFF, it should be ignored and power
    should be used instead. If powerDec is used to set a power level not supported by the VTX, the VTX
    should set its power to the next power level below that specified powerDec.
region: Region of operation (0 = USA, 1 = EU)
    When given invalid data for the fields described, the behavior of the VTX system is determined by the
    Flight Controller or VTX.