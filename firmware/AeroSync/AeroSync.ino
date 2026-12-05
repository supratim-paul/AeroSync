/*
  AeroSync v2
  ESP32 + DHT22 + MQ-7 + MQ-2 + flame sensor (+ optional MQ-3)
  + green LED + red LED + buzzer + push button

  Libraries: DHT sensor library (Adafruit), Adafruit Unified Sensor
  Board: "ESP32 Dev Module"     Serial Monitor: 115200 baud
  Settings: config.h

  Button short press: silence / sound the buzzer. Hold 3 s: recalibrate in fresh air.

  NOTE: learning and observation prototype. Not a certified CO, gas or fire alarm.
*/
#include "config.h"
#include "safety.h"
#include "net_standalone.h"

void setup() {
  Serial.begin(115200);
  safetyBegin();   // alarm protection starts first, before any networking
  netBegin();
}

void loop() {
  netLoop();
  delay(2);
}
