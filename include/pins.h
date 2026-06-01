#pragma once

#define PIN_OLED_SDA   5
#define PIN_OLED_SCL   6
#define PIN_LED        8   // Active low
#define PIN_BUTTON     9   // Active low, pulled high
#define PIN_SRXL2_TX      1   // UART0 TX → receiver SRXL2 wire
#define PIN_SRXL2_RX      0   // UART0 RX ← receiver SRXL2 wire (loopback from TX pin)
#define PIN_SMARTAUDIO_TX 3   // UART1 TX → VTX SmartAudio wire
#define PIN_SMARTAUDIO_RX 4   // UART1 RX ← VTX SmartAudio wire (loopback from TX pin)
