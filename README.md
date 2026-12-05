# AeroSync — ESP32-only dashboard build

This folder is the standalone build made from the supplied AeroSync v2 project. The dashboard's original HTML, CSS, icons, fonts and browser-side interactions are retained. The ESP32 serves them directly; no Python server or PC is required.

## What is retained
- Original dashboard layout and styling
- Live DHT22, MQ2, MQ3 (optional), MQ7 and flame readings
- Browser pop-up, browser sound/vibration, STOP ALERT, and physical buzzer
- Sensor health check
- Recent graphs (volatile RAM history)
- WiFi and recalibration forms, protected by a six-digit dashboard PIN
- Print / Save PDF using the browser

## Standalone limitations
- Recent graph data is held in ESP32 RAM (about 12 minutes at the default 2-second sample interval) and is lost on reset/power loss.
- No SQLite database or durable event log.
- Long-range 24-hour / 7-day history is not available.
- CSV export is not implemented in this standalone build.
- PDF is produced by the browser: choose **Print / Save PDF**, then select **Save as PDF**.
- The event list shows currently active hazards; past events are not persisted.

## Hardware / software
- ESP32 Dev Module
- Existing AeroSync sensor wiring from `firmware/AeroSync/config.h`
- Arduino IDE
- Libraries: Adafruit DHT sensor library, Adafruit Unified Sensor, ArduinoJson (6.x or later)
- ESP32 LittleFS filesystem upload tool for Arduino IDE

## First-time setup
1. Open `firmware/AeroSync/config.h`.
2. Set `DEFAULT_WIFI_SSID` and `DEFAULT_WIFI_PASS` to your 2.4 GHz WiFi details.
3. Set `DASHBOARD_PIN` to your own six-digit PIN. Do not leave the example PIN `123456`.
4. Set `MQ3_INSTALLED` to `1` only if MQ3 is connected as described in the original project; otherwise set it to `0`.
5. In Arduino IDE, select **ESP32 Dev Module** and install the libraries listed above.
6. Select the ESP32 LittleFS data upload tool and upload this project's `data/` folder to the ESP32 filesystem.
7. Open `firmware/AeroSync/AeroSync.ino` and upload the sketch.
8. Open Serial Monitor at 115200 baud. When connected, the ESP32 prints its IP address and `http://aerosync.local`.
9. Connect your phone/PC to the same WiFi and open the printed IP address. The full dashboard is served at `/`.

If the configured WiFi cannot be reached, the ESP32 starts the setup access point:
- SSID: `AeroSyncSetup`
- Password: `aerosync123`
- Dashboard: `http://192.168.4.1`

The same dashboard PIN is required for WiFi changes and recalibration. Changing WiFi credentials stores them in ESP32 Preferences and reconnects.

## Important safety note
AeroSync is a learning and observation prototype, not a certified fire, CO, alcohol, or gas safety alarm. Do not rely on it for life safety. MQ sensors need suitable warm-up, calibration, power and analog voltage scaling. Never expose an MQ module's 5 V analog output directly to an ESP32 ADC pin; use a correctly designed divider and verify the ESP32 input voltage limit.


## Publishing to GitHub safely

Before pushing this repository:
- Set your own WiFi credentials locally in `firmware/AeroSync/config.h`.
- Do **not** commit real WiFi credentials. Keep the placeholders in the public copy.
- Change the example dashboard PIN before using the device.
- The setup hotspot credentials shown in the example firmware are defaults; change them if you distribute the device publicly.

## Arduino libraries

Install through Arduino IDE Library Manager:
- DHT sensor library by Adafruit
- Adafruit Unified Sensor
- ArduinoJson (firmware uses ArduinoJson 6-style document APIs)

Install the ESP32 board package by Espressif Systems using Boards Manager. `WiFi`, `WebServer`, `DNSServer`, `ESPmDNS`, `Preferences`, and `LittleFS` are provided by the ESP32 core.

## Filesystem upload

The LittleFS uploader expects the `data` directory beside `AeroSync.ino`, inside `firmware/AeroSync/`. Run **Upload LittleFS** before uploading the sketch.
