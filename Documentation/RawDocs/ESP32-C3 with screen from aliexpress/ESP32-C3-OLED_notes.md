
Fun! For esphome use: I2c: Sda: gpio05 Scl: gpio06 Scan: true Font: # Gfonts://family[@weight] - file: "gfonts://roboto" Id: roboto_20 Size: 20 Display: - platform: ssd1306_i2c Model: "ssd1306 72x40" Address: 0x3c Lambda: | - It.print(0, 0, id(roboto_20), "hello world! ");


I ordered two of these and have had fun fooling around with them. I was able to download micropython and program them using thonny. You’ll need the ssd1306 library to control the screen. It is very tiny, but works well. I still can’t get over how much functionality you get for a few bucks these days – especially on aliexpress. No docs were provided but i pieced together enough info by googling. You’ll need the official micropython ssd1306 driver module, ssd1306.py, available from github. The screen resolution is 72x40. The physical screen origin is at coordinates (28,24) in the framebuffer, so you need to offset all your coordinates by that amount. The blue led is on gpio8 and the boot button (which micropython can use as a normal button) is on gpio9. Pins 8 and 9 are pulled high externally, so led.off() turns the led on, and the button is active low. Wifi works fine, but with only an on-chip antenna range is poor. You pretty much need to be in the same room as the access point.

eally nice product. I've built a small guassmeter using a ss495b, a divider bridge and a regulater power supply converting 9v to 5v. Quickly integrated in a 3d printed little box + salvaged pen. Works fine for testing guitar pickups magnets... Using u8g2lib and arduino env, it's easy to drive the oled using constructor: u8g2_ssd1306_72x40_er_f_hw_i2c u8g2(u8g2_r2, u8x8_pin_none, 6, 5); . The oled is at i2c adress 0x3c

Unfortunately, there is no documentation in the sales text on how to operate the OLED display.Therefore only a 4* rating.Here is a test program that works.The rest is standard ESP32C3 programming. #include <u8g2lib.h> #include <wire.h> // Initiate ESP32-C3 OLED with I2C at Pin 5 (SDA) and 6 (SCL) U8G2_SSD1306_72X40_ER_F_HW_I2C u8g2(U8G2_R2, U8X8_PINNONE, 6, 5); int width = 72; int height = 40; void setup(void) { delay(1000); // Short pause for stability u8g2.begin(); u8g2.setContrast(255); // maximum brightness u8g2.setBusClock(400000); // 400kHz I2C speed u8g2.setFont(u8g2_font_ncenB10_tr); // choose a readable font } void loop(void) { u8g2.clearBuffer(); u8g2.drawFrame(0, 0, width, height); // rectangle u8g2.setCursor(5, 25); u8g2.print("Hi You"); // some text u8g2.sendBuffer(); delay(1000); } </wire.h></u8g2lib.h>
Additional review:
I have now tested the Wi-Fi functionality. The problem of no connection that many buyers have had also occurred with all 4 boards I tried. Solution: Gradually reduce the power from 21dBm until it connects. Here is the code line and its surrounding code that worked for me: WiFi.begin(ssid, pass); WiFi.setTxPower(WIFI_POWER_13dBm); Approximately the following are available. 20 levels from 19.5 dBm down to -1 dBm. Simply search for the cash online.

The boards were very well protected in individual plastic containers! But there was no information on how these are to be programmed (the images are too blurry). For anyone else, they're compatible with esp32-c3-devkitm-1 and have a ssd1306 driver chip connected to pin 5 (sda) and pin 6 (scl). The second button is hooked to pin 9. You also need to enable usb mode when programming them to use serial output.

It was too difficult for me to configure the board. but for those who need it: it works as an ESP32C3 dev, the screen is 72x40 and the image origin must be adjusted so that it is displayed in the correct position on the screen. as mentioned in a comment at coordinates 28.24. I hope it's helpful to you. The other thing is, to load software you have to enter bootloader mode and the boot+reset combination doesn't work. What I did was bridge pin 9 with ground before connecting the USB cable and kept it bridged until the charging was complete. It's the only way I managed to load software using Arduino IDE.

Use this for platformIO for the base of the project. 
https://docs.platformio.org/en/latest/boards/espressif32/esp32-c3-devkitm-1.html
## Pinout

| Header label | GPIO | Silkscreen / alternate names | Notes |
|---|---|---|---|
| 0 | GPIO0 | A0 | |
| 1 | GPIO1 | A1 | |
| 2 | GPIO2 | A2 | Strapping pin |
| 3 | GPIO3 | A3 | |
| 4 | GPIO4 | A4 | |
| 5 | GPIO5 | A5, MISO | OLED SDA (wired on the board) |
| 6 | GPIO6 | MOSI | OLED SCL (wired on the board) |
| 7 | GPIO7 | SS | |
| 8 | GPIO8 | SDA, Blue LED | Strapping pin; LED is active low, pulled high externally |
| 9 | GPIO9 | SCL, Boot button | Strapping pin; button is active low, pulled high externally |
| 10 | GPIO10 | | |
| TX | GPIO21 | | UART0 TX by default |
| RX | GPIO20 | | UART0 RX by default |

The SDA/SCL labels on 8 and 9 come from the generic supermini silkscreen. The on-board OLED is actually on GPIO5 (SDA) and GPIO6 (SCL).
