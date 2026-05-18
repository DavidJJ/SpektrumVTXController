#include <Arduino.h>
#include "pins.h"

void setup() {
    Serial.begin(115200);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, HIGH); // LED off (active low)
    Serial.println("SpektrumVTXController booting...");
}

void loop() {
    digitalWrite(PIN_LED, LOW);  // LED on
    delay(100);
    digitalWrite(PIN_LED, HIGH); // LED off
    delay(900);
    Serial.println("tick");
}
