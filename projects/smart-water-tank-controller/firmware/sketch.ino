/*
  Smart Water Tank Controller - Stage 1 (local control, no network yet)
  Board : ESP32 DevKit V1 (Wokwi)

  Sensor is mounted at the TOP of the tank, looking down at the water.
  Smaller distance = fuller tank.

  Control strategy
  - Hysteresis: pump starts at/below LEVEL_ON_PCT, stops at/above LEVEL_OFF_PCT
  - Anti short-cycle: minimum pump OFF time before restart
  - Float switch: independent hard overfill cutoff (does not trust the ultrasonic)
  - Source (sump) float: no source water -> pump never runs (dry-run protection)
  - No-flow detection: pump running but level not rising -> latched fault
  - Sensor fault: repeated invalid echoes -> pump off, latched fault
  - Faults clear only via the RESET button
*/

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- Pins ----------------
constexpr uint8_t PIN_TRIG       = 5;
constexpr uint8_t PIN_ECHO       = 18;
constexpr uint8_t PIN_RELAY      = 26;  // active HIGH
constexpr uint8_t PIN_LED_PUMP   = 27;
constexpr uint8_t PIN_LED_FAULT  = 25;
constexpr uint8_t PIN_BTN_RESET  = 13;  // to GND, INPUT_PULLUP
constexpr uint8_t PIN_FLOAT_HIGH = 33;  // LOW = tank float is up (tank full)
constexpr uint8_t PIN_SOURCE_OK  = 32;  // LOW = water present in sump/source

// ---------------- Tank geometry ----------------
// Distance from sensor face to the water surface
constexpr float DIST_FULL_CM  = 20.0f;   // water here = 100 %
constexpr float DIST_EMPTY_CM = 120.0f;  // water here = 0 %

// ---------------- Control parameters ----------------
// (Times are short so the simulation is quick. Scale up for a real pump.)
constexpr float    LEVEL_ON_PCT       = 25.0f;
constexpr float    LEVEL_OFF_PCT      = 90.0f;
constexpr uint32_t TICK_MS            = 1000;   // control loop period
constexpr uint32_t MIN_OFF_MS         = 5000;   // anti short-cycle (real: 3-5 min)
constexpr uint32_t FLOW_GRACE_MS      = 5000;   // pump priming allowance
constexpr uint32_t FLOW_WINDOW_MS     = 20000;  // level must rise within each window
constexpr float    MIN_RISE_PCT       = 1.0f;   // required rise per window
constexpr uint8_t  SENSOR_FAIL_TICKS  = 3;      // consecutive bad reads = fault
constexpr uint32_t SOURCE_RETURN_MS   = 5000;   // source must be stable this long

// ---------------- State machine ----------------
enum State : uint8_t {
  S_IDLE,
  S_FILLING,
  S_SOURCE_LOW,
  S_FAULT_NOFLOW,
  S_FAULT_SENSOR
};
const char* const STATE_NAMES[] = {
  "IDLE", "FILLING", "SOURCE LOW", "FAULT: NO FLOW", "FAULT: SENSOR"
};

// ---------------- Globals ----------------
Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool displayOk = false;

State    state        = S_IDLE;
uint32_t stateSince   = 0;
uint32_t lastPumpStop = 0;   // treated as "just stopped" at boot (power-cycle protection)
uint32_t lastTick     = 0;

float   distCm    = DIST_EMPTY_CM;
float   levelPct  = 0.0f;
uint8_t sensorBad = 0;
bool    floatFull = false;
bool    sourceOk  = true;
bool    prevSourceOk = true;
uint32_t sourceOkSince = 0;
bool    pumpOn    = false;

// No-flow tracking
uint32_t flowRefTime   = 0;
float    flowRefLevel  = 0.0f;
uint32_t flowWindowMs  = 0;

// ---------------- Helpers ----------------
bool isFault(State s) { return s == S_FAULT_NOFLOW || s == S_FAULT_SENSOR; }

void applyOutputs() {
  pumpOn = (state == S_FILLING);
  digitalWrite(PIN_RELAY, pumpOn ? HIGH : LOW);
  digitalWrite(PIN_LED_PUMP, pumpOn ? HIGH : LOW);
  digitalWrite(PIN_LED_FAULT, isFault(state) ? HIGH : LOW);
}

void enterState(State s, uint32_t now) {
  if (state == S_FILLING && s != S_FILLING) lastPumpStop = now;
  state = s;
  stateSince = now;
  if (s == S_FILLING) {
    flowRefTime  = now;
    flowRefLevel = levelPct;
    flowWindowMs = FLOW_GRACE_MS + FLOW_WINDOW_MS;  // first window includes priming time
  }
  applyOutputs();  // act on the new state immediately, don't wait for next tick
  Serial.printf("[%lus] -> %s\n", (unsigned long)(now / 1000), STATE_NAMES[s]);
}

float distToPct(float d) {
  float p = (DIST_EMPTY_CM - d) / (DIST_EMPTY_CM - DIST_FULL_CM) * 100.0f;
  return constrain(p, 0.0f, 100.0f);
}

// ---------------- Ultrasonic ----------------
float pingOnce() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, 30000UL);  // 30 ms timeout
  if (us == 0) return -1.0f;
  return us * 0.0343f / 2.0f;  // speed of sound ~343 m/s, round trip
}

// Median of 5 pings rejects single-sample spikes (splashes, noise).
// Returns -1 if fewer than 3 valid samples.
float readDistanceCm() {
  float s[5];
  uint8_t n = 0;
  for (uint8_t i = 0; i < 5; i++) {
    float d = pingOnce();
    if (d >= 2.0f && d <= 400.0f) s[n++] = d;
    delay(30);
  }
  if (n < 3) return -1.0f;
  for (uint8_t i = 1; i < n; i++) {  // insertion sort
    float k = s[i];
    int j = i - 1;
    while (j >= 0 && s[j] > k) { s[j + 1] = s[j]; j--; }
    s[j + 1] = k;
  }
  return s[n / 2];
}

// ---------------- Control tick ----------------
void controlTick(uint32_t now) {
  // 1. Read inputs
  float d = readDistanceCm();
  if (d > 0) {
    distCm = d;
    levelPct = distToPct(d);
    sensorBad = 0;
  } else if (sensorBad < 255) {
    sensorBad++;
  }
  floatFull = (digitalRead(PIN_FLOAT_HIGH) == LOW);
  sourceOk  = (digitalRead(PIN_SOURCE_OK) == LOW);
  if (sourceOk && !prevSourceOk) sourceOkSince = now;
  prevSourceOk = sourceOk;

  // 2. Interlock: sensor failure overrides everything
  if (sensorBad >= SENSOR_FAIL_TICKS && state != S_FAULT_SENSOR) {
    enterState(S_FAULT_SENSOR, now);
  } else {
    // 3. State logic
    switch (state) {
      case S_IDLE:
        if (levelPct <= LEVEL_ON_PCT && !floatFull) {
          if (!sourceOk)                              enterState(S_SOURCE_LOW, now);
          else if (now - lastPumpStop >= MIN_OFF_MS)  enterState(S_FILLING, now);
        }
        break;

      case S_FILLING:
        if (floatFull || levelPct >= LEVEL_OFF_PCT) {
          enterState(S_IDLE, now);
        } else if (!sourceOk) {
          enterState(S_SOURCE_LOW, now);
        } else if (now - flowRefTime >= flowWindowMs) {
          if (levelPct - flowRefLevel < MIN_RISE_PCT) {
            enterState(S_FAULT_NOFLOW, now);
          } else {
            flowRefTime  = now;
            flowRefLevel = levelPct;
            flowWindowMs = FLOW_WINDOW_MS;
          }
        }
        break;

      case S_SOURCE_LOW:
        if (floatFull || levelPct >= LEVEL_OFF_PCT) {
          enterState(S_IDLE, now);
        } else if (sourceOk && now - sourceOkSince >= SOURCE_RETURN_MS &&
                   now - lastPumpStop >= MIN_OFF_MS) {
          enterState(S_FILLING, now);  // resume the fill cycle
        }
        break;

      case S_FAULT_NOFLOW:
      case S_FAULT_SENSOR:
        break;  // latched: only the RESET button leaves a fault
    }
  }

  applyOutputs();

  // 4. Log
  Serial.printf("t=%lus dist=%.1fcm level=%.1f%% float=%d src=%d pump=%d state=%s\n",
                (unsigned long)(now / 1000), distCm, levelPct, floatFull, sourceOk,
                pumpOn, STATE_NAMES[state]);
}

// ---------------- Reset button (debounced, falling edge) ----------------
void pollReset(uint32_t now) {
  static bool last = HIGH;
  static uint32_t tChange = 0;
  bool cur = digitalRead(PIN_BTN_RESET);
  if (cur != last && now - tChange > 50) {
    tChange = now;
    last = cur;
    if (cur == LOW && isFault(state)) {
      Serial.println("RESET pressed: clearing fault");
      enterState(S_IDLE, now);
    }
  }
}

// ---------------- OLED ----------------
void render() {
  if (!displayOk) return;
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0, 0);
  display.printf("TANK %3d%%", (int)levelPct);
  display.setCursor(78, 0);
  display.print(pumpOn ? "PUMP ON" : "PUMP OFF");

  // Level bar with ON/OFF threshold ticks
  display.drawRect(0, 12, 128, 14, SSD1306_WHITE);
  display.fillRect(2, 14, (int)(124.0f * levelPct / 100.0f), 10, SSD1306_WHITE);
  display.drawFastVLine(2 + (int)(124 * LEVEL_ON_PCT / 100.0f), 26, 4, SSD1306_WHITE);
  display.drawFastVLine(2 + (int)(124 * LEVEL_OFF_PCT / 100.0f), 26, 4, SSD1306_WHITE);

  display.setCursor(0, 34);
  display.print(STATE_NAMES[state]);

  display.setCursor(0, 46);
  display.printf("Dist %.0fcm", distCm);
  display.setCursor(0, 56);
  display.printf("Src:%s Flt:%s", sourceOk ? "OK" : "LOW", floatFull ? "FULL" : "-");
  display.display();
}

// ---------------- Arduino ----------------
void setup() {
  // Fail-safe first: pump OFF before anything else
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, LOW);

  Serial.begin(115200);
  pinMode(PIN_LED_PUMP, OUTPUT);
  pinMode(PIN_LED_FAULT, OUTPUT);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_BTN_RESET, INPUT_PULLUP);
  pinMode(PIN_FLOAT_HIGH, INPUT_PULLUP);
  pinMode(PIN_SOURCE_OK, INPUT_PULLUP);

  Wire.begin(21, 22);
  displayOk = display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (!displayOk) Serial.println("OLED init failed - continuing without display");

  Serial.println("Smart Water Tank Controller - Stage 1");
  applyOutputs();
}

void loop() {
  uint32_t now = millis();
  pollReset(now);
  if (now - lastTick >= TICK_MS) {
    lastTick = now;
    controlTick(now);
    render();
  }
}
