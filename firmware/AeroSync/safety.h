// Hazard detection, LEDs, buzzer and button.
// Runs in its own FreeRTOS task, so slow or missing networks never delay an alarm.
#pragma once
#include <DHT.h>
#include "config.h"

enum { HZ_FLAME = 0, HZ_CO, HZ_GAS, HZ_TEMP, HZ_ALC, HZ_COUNT };
#define BIT_OF(i) (1u << (i))

struct Snapshot {
  bool dhtOK; float temperature, humidity;
  int coRaw, gasRaw, alcRaw, coBase, gasBase, alcBase;
  bool baselineSet, flame;
  uint8_t activeMask, mutedMask;
  uint32_t seq[HZ_COUNT];          // counts each new occurrence of a hazard
  unsigned long warmupLeft;
};

DHT dht(PIN_DHT, DHT_TYPE);
static Snapshot S = {};            // owned by the safety task
static Snapshot published = {};    // copy read by the network side
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// Requests from the network side
static volatile uint8_t reqMute = 0;
static volatile bool reqToggle = false, reqRecal = false;

Snapshot snapshot() {
  portENTER_CRITICAL(&lock);
  Snapshot c = published;
  portEXIT_CRITICAL(&lock);
  return c;
}
void requestMute(uint8_t mask) { portENTER_CRITICAL(&lock); reqMute |= mask; portEXIT_CRITICAL(&lock); }
void requestMuteToggle()       { reqToggle = true; }
void requestRecalibrate()      { reqRecal = true; }

static unsigned long flameUntil = 0;
static bool warmingUp() { return millis() < WARMUP_MS; }

static int readAverage(int pin) {
  long sum = 0;
  for (int i = 0; i < 16; i++) { sum += analogRead(pin); delay(2); }
  return sum / 16;
}

static int riseOf(int raw, int base) { return S.baselineSet ? max(0, raw - base) : 0; }

static void readFlame() {
  int f = digitalRead(PIN_FLAME);
  S.flame = FLAME_ACTIVE_LOW ? (f == LOW) : (f == HIGH);
  if (S.flame) flameUntil = millis() + FLAME_HOLD_MS;
}

static void readSensors() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) S.dhtOK = false;
  else { S.dhtOK = true; S.temperature = t; S.humidity = h; }
  S.coRaw  = readAverage(PIN_MQ7);
  S.gasRaw = readAverage(PIN_MQ2);
#if MQ3_INSTALLED
  S.alcRaw = readAverage(PIN_MQ3);
#endif
}

static void recalibrate() {
  S.coBase  = S.coRaw  = readAverage(PIN_MQ7);
  S.gasBase = S.gasRaw = readAverage(PIN_MQ2);
#if MQ3_INSTALLED
  S.alcBase = S.alcRaw = readAverage(PIN_MQ3);
#endif
  S.baselineSet = true;
  Serial.println("Recalibrated clean-air reference.");
}

// Turns a hazard bit on or off and counts new occurrences
static void setHazard(int hz, bool on) {
  bool was = S.activeMask & BIT_OF(hz);
  if (on && !was) { S.activeMask |= BIT_OF(hz); S.seq[hz]++; S.mutedMask &= ~BIT_OF(hz); }
  if (!on && was) { S.activeMask &= ~BIT_OF(hz); S.mutedMask &= ~BIT_OF(hz); }
}

// Hysteresis: on above the limit, off a little below it
static void gasHazard(int hz, int rise, int limit) {
  bool on = S.activeMask & BIT_OF(hz);
  if (!on && rise > limit) setHazard(hz, true);
  else if (on && rise < limit * 0.8) setHazard(hz, false);
}

static bool sensorsRead = false;

static void evaluateAlerts() {
  if (!S.baselineSet && !warmingUp() && sensorsRead) {
    S.coBase = S.coRaw; S.gasBase = S.gasRaw; S.alcBase = S.alcRaw;
    S.baselineSet = true;
  }
  setHazard(HZ_FLAME, millis() < flameUntil);
  if (S.dhtOK) {
    bool hot = S.activeMask & BIT_OF(HZ_TEMP);
    if (!hot && S.temperature > TEMP_LIMIT_C) setHazard(HZ_TEMP, true);
    else if (hot && S.temperature < TEMP_LIMIT_C - 2.0) setHazard(HZ_TEMP, false);
  }
  if (S.baselineSet) {
    gasHazard(HZ_CO,  riseOf(S.coRaw,  S.coBase),  GAS_RISE_LIMIT);
    gasHazard(HZ_GAS, riseOf(S.gasRaw, S.gasBase), GAS_RISE_LIMIT);
#if MQ3_INSTALLED
    gasHazard(HZ_ALC, riseOf(S.alcRaw, S.alcBase), MQ3_RISE_LIMIT);
#endif
  }
}

static bool buzzerWanted() { return (S.activeMask & ~S.mutedMask) != 0; }

// Short press (or local page button): silence, or sound again if already silenced
static void toggleMute() {
  if (!S.activeMask) return;
  S.mutedMask = buzzerWanted() ? S.activeMask : 0;
}

static void updateLeds() {
  bool blink = ((millis() / 400) % 2) == 0;
  if (S.activeMask) {
    digitalWrite(PIN_LED_RED, blink ? HIGH : LOW);
    digitalWrite(PIN_LED_GREEN, LOW);
  } else if (warmingUp()) {
    digitalWrite(PIN_LED_RED, LOW);
    digitalWrite(PIN_LED_GREEN, blink ? HIGH : LOW);
  } else {
    digitalWrite(PIN_LED_RED, LOW);
    digitalWrite(PIN_LED_GREEN, HIGH);
  }
}

static void updateBuzzer() {
  static unsigned long t = 0;
  static bool on = false;
  if (!buzzerWanted()) { digitalWrite(PIN_BUZZER, LOW); on = false; return; }
  if (millis() - t >= (on ? 200UL : 300UL)) {
    on = !on; t = millis();
    digitalWrite(PIN_BUZZER, on ? HIGH : LOW);
  }
}

static void handleButton() {
  static bool last = HIGH, longHandled = false;
  static unsigned long pressStart = 0;
  bool s = digitalRead(PIN_BUTTON);
  unsigned long now = millis();
  if (last == HIGH && s == LOW) { pressStart = now; longHandled = false; }
  if (s == LOW && !longHandled && now - pressStart > RECAL_HOLD_MS) { recalibrate(); longHandled = true; }
  if (last == LOW && s == HIGH && !longHandled && now - pressStart > 40) toggleMute();
  last = s;
}

static void printSerial() {
  Serial.printf("T=%.1f H=%.1f DHT=%s CO=%d GAS=%d FLAME=%s ALERT_MASK=%u\n",
                S.temperature, S.humidity, S.dhtOK ? "ok" : "ERR",
                S.coRaw, S.gasRaw, S.flame ? "YES" : "no", (unsigned)S.activeMask);
}

// One pass of the safety logic
void safetyStep() {
  static unsigned long lastFlame = 0, lastSensor = 0;
  unsigned long now = millis();
  handleButton();

  portENTER_CRITICAL(&lock);
  uint8_t mute = reqMute; reqMute = 0;
  portEXIT_CRITICAL(&lock);
  S.mutedMask |= (mute & S.activeMask);          // only hazards the user has seen
  if (reqToggle) { reqToggle = false; toggleMute(); }
  if (reqRecal)  { reqRecal = false; recalibrate(); }

  if (now - lastFlame >= 100) { lastFlame = now; readFlame(); evaluateAlerts(); }
  if (now - lastSensor >= 2000) {
    lastSensor = now; readSensors(); sensorsRead = true; evaluateAlerts(); printSerial();
  }
  updateLeds();
  updateBuzzer();
  S.warmupLeft = warmingUp() ? (WARMUP_MS - millis()) / 1000 : 0;

  portENTER_CRITICAL(&lock);
  published = S;
  portEXIT_CRITICAL(&lock);
}

static void safetyTask(void*) {
  for (;;) { safetyStep(); vTaskDelay(pdMS_TO_TICKS(10)); }
}

void safetyBegin() {
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_FLAME, INPUT);
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_RED, LOW);
  digitalWrite(PIN_BUZZER, LOW);
  analogSetAttenuation(ADC_11db);
  dht.begin();
  xTaskCreatePinnedToCore(safetyTask, "safety", 4096, nullptr, 3, nullptr, 1);
}
