// ================= YOUR SETTINGS =================
#pragma once

// First boot WiFi (2.4 GHz). Later changes are saved on the ESP32 and override these.
#define DEFAULT_WIFI_SSID  "YOUR_2_4_GHZ_WIFI_NAME"
#define DEFAULT_WIFI_PASS  "YOUR_WIFI_PASSWORD"
#define MDNS_HOST          "aerosync"          // http://aerosync.local

// Standalone dashboard PIN (6 digits), used for WiFi changes and recalibration.
#define DASHBOARD_PIN      "123456"

// Recovery hotspot, opened when WiFi cannot be reached (password: 8+ characters)
#define SETUP_AP_SSID      "AeroSyncSetup"
#define SETUP_AP_PASS      "aerosync123"

// MQ3 is wired to PIN_MQ3 through a 10k/22k divider (set 0 if removed)
#define MQ3_INSTALLED      1

// Limits (unchanged from prototype v1)
const float TEMP_LIMIT_C   = 40.0;
const int   GAS_RISE_LIMIT = 500;     // CO / gas rise above clean air (0 to 4095)
const int   MQ3_RISE_LIMIT = 500;     // starting value, tune after wiring MQ3
const unsigned long WARMUP_MS     = 60000;
const unsigned long FLAME_HOLD_MS = 3000;
const unsigned long RECAL_HOLD_MS = 3000;
const unsigned long UPLOAD_MS     = 2000;

// ================= PIN MAP (unchanged) =================
#define PIN_DHT       4
#define PIN_MQ7       34
#define PIN_MQ2       35
#define PIN_MQ3       32    // MQ3 analog out, through 10k/22k divider
#define PIN_FLAME     27
#define PIN_BUTTON    13
#define PIN_LED_GREEN 25
#define PIN_LED_RED   26
#define PIN_BUZZER    33

#define DHT_TYPE DHT22
#define FLAME_ACTIVE_LOW true
