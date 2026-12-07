/*
  Smart Water Tank Controller - Stage 2 (WiFi + MQTT)
  Board : ESP32 DevKit V1 (Wokwi) - same wiring as Stage 1, no new parts

  The Stage 1 control logic is unchanged and never depends on the network.
  WiFi/MQTT only report status and accept commands. If the network or broker
  is down the controller keeps running exactly as in Stage 1.

  Sensor is mounted at the TOP of the tank, looking down at the water.
  Smaller distance = fuller tank.

  Control strategy (Stage 1)
  - Hysteresis: pump starts at/below levelOn, stops at/above levelOff
  - Anti short-cycle: minimum pump OFF time before restart
  - Float switch: independent hard overfill cutoff (does not trust the ultrasonic)
  - Source (sump) float: no source water -> pump never runs (dry-run protection)
  - No-flow detection: pump running but level not rising -> latched fault
  - Sensor fault: repeated invalid echoes -> pump off, latched fault
  - Faults clear only via the local RESET button (see REMOTE_FAULT_RESET)

  Remote control (Stage 2)
  - Modes: auto (default) | hold (pump forced off) | force (start a fill now)
  - hold/force always respect every interlock and auto-revert after
    MANUAL_TIMEOUT_MS; any fault drops the mode back to auto
  - Setpoints (start/stop %) can be changed remotely within safe limits
  - Retained command messages are ignored right after connecting

  MQTT topics  (base = TOPIC_BASE)
    <base>/status        "online" / "offline"   (retained, last-will)
    <base>/telemetry     JSON snapshot          (retained, every 5 s + on change)
    <base>/event         text log of changes and rejected commands
    <base>/cmd/mode      auto | hold | force
    <base>/cmd/setpoints "25,90" (start%,stop%) or "default"
    <base>/cmd/reset     clear a latched fault (only if REMOTE_FAULT_RESET)
*/

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- Network ----------------
constexpr char     WIFI_SSID[]  = "Wokwi-GUEST";   // Wokwi's built-in open WiFi
constexpr char     WIFI_PASS[]  = "";
constexpr char     MQTT_HOST[]  = "broker.hivemq.com";  // public broker, no auth
constexpr uint16_t MQTT_PORT    = 1883;
// Public broker: anyone who knows this topic can read it and send commands.
// Keep it unique to you.
constexpr char     TOPIC_BASE[] = "isaacmwangi/tank01";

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
constexpr float    LEVEL_ON_DEFAULT   = 25.0f;
constexpr float    LEVEL_OFF_DEFAULT  = 90.0f;
constexpr uint32_t TICK_MS            = 1000;   // control loop period
constexpr uint32_t MIN_OFF_MS         = 5000;   // anti short-cycle (real: 3-5 min)
constexpr uint32_t FLOW_GRACE_MS      = 5000;   // pump priming allowance
constexpr uint32_t FLOW_WINDOW_MS     = 20000;  // level must rise within each window
constexpr float    MIN_RISE_PCT       = 1.0f;   // required rise per window
constexpr uint8_t  SENSOR_FAIL_TICKS  = 3;      // consecutive bad reads = fault
constexpr uint32_t SOURCE_RETURN_MS   = 5000;   // source must be stable this long

// ---------------- Remote-control parameters ----------------
constexpr uint32_t MANUAL_TIMEOUT_MS  = 120000; // hold/force expire (real: 15-30 min)
constexpr bool     REMOTE_FAULT_RESET = false;  // latched faults need a person at the device
constexpr float    SETPOINT_MIN_ON    = 5.0f;   // start level may not be set below this
constexpr float    SETPOINT_MAX_OFF   = 98.0f;  // stop level may not be set above this
constexpr float    SETPOINT_MIN_GAP   = 10.0f;  // keep hysteresis band at least this wide
constexpr uint32_t TELEMETRY_MS       = 5000;
constexpr uint32_t MQTT_RETRY_MIN_MS  = 5000;
constexpr uint32_t MQTT_RETRY_MAX_MS  = 60000;
constexpr uint32_t CMD_SETTLE_MS      = 1500;   // ignore commands this long after subscribing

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

enum Mode : uint8_t { M_AUTO, M_HOLD, M_FORCE };
const char* const MODE_NAMES[] = { "auto", "hold", "force" };
const char* const MODE_OLED[]  = { "AUTO", "HOLD", "FORCE" };

// ---------------- Globals ----------------
Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool displayOk = false;

WiFiClient   netClient;
PubSubClient mqtt(netClient);
char clientId[24];
char T_STATUS[64], T_TELE[64], T_EVENT[64];
char T_CMD_ALL[64], T_CMD_MODE[64], T_CMD_SETPOINTS[64], T_CMD_RESET[64];
uint32_t nextMqttTry   = 0;
uint32_t mqttBackoffMs = MQTT_RETRY_MIN_MS;
uint32_t cmdIgnoreUntil = 0;
uint32_t lastTelemetry = 0;
bool     telemetryDue  = false;
bool     wifiWasUp     = false;

State    state        = S_IDLE;
Mode     mode         = M_AUTO;
uint32_t modeSince    = 0;
uint32_t stateSince   = 0;
uint32_t lastPumpStop = 0;   // treated as "just stopped" at boot (power-cycle protection)
uint32_t lastTick     = 0;

float   levelOn   = LEVEL_ON_DEFAULT;
float   levelOff  = LEVEL_OFF_DEFAULT;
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

// Text log: always to Serial, to MQTT when connected.
void publishEvent(const char* msg) {
  Serial.printf("EVENT: %s\n", msg);
  if (!mqtt.connected()) return;
  char buf[112];
  snprintf(buf, sizeof buf, "t=%lus %s", (unsigned long)(millis() / 1000), msg);
  mqtt.publish(T_EVENT, buf);
}

void rejectCmd(const char* why) {
  char buf[80];
  snprintf(buf, sizeof buf, "command rejected: %s", why);
  publishEvent(buf);
}

void setMode(Mode m, const char* why, uint32_t now) {
  if (m == mode) return;
  mode = m;
  modeSince = now;
  char buf[64];
  snprintf(buf, sizeof buf, "mode -> %s (%s)", MODE_NAMES[m], why);
  publishEvent(buf);
  telemetryDue = true;
}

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

  if (isFault(s)) setMode(M_AUTO, "fault", now);  // a fault always cancels hold/force
  char buf[64];
  snprintf(buf, sizeof buf, "state -> %s", STATE_NAMES[s]);
  publishEvent(buf);
  telemetryDue = true;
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

  // Remote overrides never last forever
  if (mode != M_AUTO && now - modeSince >= MANUAL_TIMEOUT_MS) {
    setMode(M_AUTO, "timeout", now);
  }

  // 2. Interlock: sensor failure overrides everything
  if (sensorBad >= SENSOR_FAIL_TICKS && state != S_FAULT_SENSOR) {
    enterState(S_FAULT_SENSOR, now);
  } else {
    // 3. State logic
    switch (state) {
      case S_IDLE: {
        bool wantStart = (levelPct <= levelOn) ||
                         (mode == M_FORCE && levelPct < levelOff);
        if (mode == M_HOLD) wantStart = false;
        if (wantStart && !floatFull) {
          if (!sourceOk)                              enterState(S_SOURCE_LOW, now);
          else if (now - lastPumpStop >= MIN_OFF_MS)  enterState(S_FILLING, now);
        }
        break;
      }

      case S_FILLING:
        if (mode == M_HOLD) {
          enterState(S_IDLE, now);
        } else if (floatFull || levelPct >= levelOff) {
          if (mode == M_FORCE) setMode(M_AUTO, "fill complete", now);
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
        if (mode == M_HOLD) {
          enterState(S_IDLE, now);
        } else if (floatFull || levelPct >= levelOff) {
          if (mode == M_FORCE) setMode(M_AUTO, "fill complete", now);
          enterState(S_IDLE, now);
        } else if (sourceOk && now - sourceOkSince >= SOURCE_RETURN_MS &&
                   now - lastPumpStop >= MIN_OFF_MS) {
          enterState(S_FILLING, now);  // resume the fill cycle
        }
        break;

      case S_FAULT_NOFLOW:
      case S_FAULT_SENSOR:
        break;  // latched: only a reset leaves a fault
    }
  }

  applyOutputs();

  // 4. Log
  Serial.printf("t=%lus dist=%.1fcm level=%.1f%% float=%d src=%d pump=%d mode=%s mqtt=%d state=%s\n",
                (unsigned long)(now / 1000), distCm, levelPct, floatFull, sourceOk,
                pumpOn, MODE_NAMES[mode], mqtt.connected(), STATE_NAMES[state]);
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

// ---------------- MQTT: commands ----------------
void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  uint32_t now = millis();

  // Copy, trim and lower-case the payload
  char msg[32];
  size_t n = (len < sizeof(msg) - 1) ? len : sizeof(msg) - 1;
  memcpy(msg, payload, n);
  msg[n] = 0;
  char* s = msg;
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  char* e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
  for (char* p = s; *p; p++) *p = (char)tolower((unsigned char)*p);

  // Retained commands are replayed right after subscribing: never act on them.
  if (now < cmdIgnoreUntil) {
    publishEvent("stale command ignored (received during connect)");
    return;
  }

  if (!strcmp(topic, T_CMD_MODE)) {
    if (!strcmp(s, "auto")) {
      setMode(M_AUTO, "remote", now);
    } else if (!strcmp(s, "hold")) {
      setMode(M_HOLD, "remote", now);
    } else if (!strcmp(s, "force")) {
      if (isFault(state))              rejectCmd("fault active");
      else if (floatFull)              rejectCmd("tank full (float)");
      else if (!sourceOk)              rejectCmd("source empty");
      else if (levelPct >= levelOff)   rejectCmd("tank already at stop level");
      else                             setMode(M_FORCE, "remote", now);
    } else {
      rejectCmd("mode must be auto, hold or force");
    }

  } else if (!strcmp(topic, T_CMD_SETPOINTS)) {
    float a, b;
    if (!strcmp(s, "default")) {
      levelOn = LEVEL_ON_DEFAULT;
      levelOff = LEVEL_OFF_DEFAULT;
    } else if (sscanf(s, "%f,%f", &a, &b) == 2) {
      if (a < SETPOINT_MIN_ON)               { rejectCmd("start level too low"); return; }
      if (b > SETPOINT_MAX_OFF)              { rejectCmd("stop level too high"); return; }
      if (b - a < SETPOINT_MIN_GAP)          { rejectCmd("band too narrow"); return; }
      levelOn = a;
      levelOff = b;
    } else {
      rejectCmd("setpoints format is start,stop (e.g. 25,90)");
      return;
    }
    char buf[64];
    snprintf(buf, sizeof buf, "setpoints -> start %.0f%% stop %.0f%%", levelOn, levelOff);
    publishEvent(buf);
    telemetryDue = true;

  } else if (!strcmp(topic, T_CMD_RESET)) {
    if (!REMOTE_FAULT_RESET)       rejectCmd("faults must be reset at the device");
    else if (!isFault(state))      rejectCmd("no fault to reset");
    else {
      publishEvent("fault reset by remote");
      enterState(S_IDLE, now);
    }
  }
}

// ---------------- MQTT: telemetry ----------------
void publishTelemetry() {
  telemetryDue = false;
  lastTelemetry = millis();
  if (!mqtt.connected()) return;
  char buf[320];
  snprintf(buf, sizeof buf,
           "{\"uptime_s\":%lu,\"level_pct\":%.1f,\"dist_cm\":%.1f,\"pump\":%d,"
           "\"state\":\"%s\",\"mode\":\"%s\",\"float_full\":%d,\"source_ok\":%d,"
           "\"on_pct\":%.0f,\"off_pct\":%.0f,\"rssi\":%d}",
           (unsigned long)(millis() / 1000), levelPct, distCm, pumpOn,
           STATE_NAMES[state], MODE_NAMES[mode], floatFull, sourceOk,
           levelOn, levelOff, WiFi.RSSI());
  mqtt.publish(T_TELE, buf, true);
}

// ---------------- Network service (never blocks for long) ----------------
void mqttConnect(uint32_t now) {
  Serial.printf("MQTT: connecting to %s ...\n", MQTT_HOST);
  if (mqtt.connect(clientId, nullptr, nullptr, T_STATUS, 1, true, "offline")) {
    mqttBackoffMs = MQTT_RETRY_MIN_MS;
    mqtt.publish(T_STATUS, "online", true);
    mqtt.subscribe(T_CMD_ALL);
    cmdIgnoreUntil = now + CMD_SETTLE_MS;
    publishEvent("mqtt connected");
    telemetryDue = true;
  } else {
    Serial.printf("MQTT: failed (rc=%d), retry in %lus\n", mqtt.state(),
                  (unsigned long)(mqttBackoffMs / 1000));
    nextMqttTry = now + mqttBackoffMs;
    mqttBackoffMs = min<uint32_t>(mqttBackoffMs * 2, MQTT_RETRY_MAX_MS);
  }
}

void netService(uint32_t now) {
  bool up = (WiFi.status() == WL_CONNECTED);
  if (up && !wifiWasUp) Serial.printf("WiFi connected, IP %s\n", WiFi.localIP().toString().c_str());
  if (!up && wifiWasUp) Serial.println("WiFi lost (auto-reconnect active)");
  wifiWasUp = up;
  if (!up) return;                         // the ESP32 core reconnects by itself

  if (mqtt.connected()) {
    mqtt.loop();
  } else if (now >= nextMqttTry) {
    mqttConnect(now);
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

  // Level bar with start/stop threshold ticks
  display.drawRect(0, 12, 128, 14, SSD1306_WHITE);
  display.fillRect(2, 14, (int)(124.0f * levelPct / 100.0f), 10, SSD1306_WHITE);
  display.drawFastVLine(2 + (int)(124 * levelOn / 100.0f), 26, 4, SSD1306_WHITE);
  display.drawFastVLine(2 + (int)(124 * levelOff / 100.0f), 26, 4, SSD1306_WHITE);

  display.setCursor(0, 34);
  display.print(STATE_NAMES[state]);

  display.setCursor(0, 46);
  display.printf("Dist %.0fcm", distCm);
  display.setCursor(66, 46);
  display.printf("%-5s%s", MODE_OLED[mode], mqtt.connected() ? "MQTT" : "----");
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

  // Topics and a random client id (two clients with the same id kick each other off)
  snprintf(T_STATUS,       sizeof T_STATUS,       "%s/status",       TOPIC_BASE);
  snprintf(T_TELE,         sizeof T_TELE,         "%s/telemetry",    TOPIC_BASE);
  snprintf(T_EVENT,        sizeof T_EVENT,        "%s/event",        TOPIC_BASE);
  snprintf(T_CMD_ALL,      sizeof T_CMD_ALL,      "%s/cmd/#",        TOPIC_BASE);
  snprintf(T_CMD_MODE,     sizeof T_CMD_MODE,     "%s/cmd/mode",     TOPIC_BASE);
  snprintf(T_CMD_SETPOINTS,sizeof T_CMD_SETPOINTS,"%s/cmd/setpoints",TOPIC_BASE);
  snprintf(T_CMD_RESET,    sizeof T_CMD_RESET,    "%s/cmd/reset",    TOPIC_BASE);
  snprintf(clientId, sizeof clientId, "tank01-%04x", (unsigned)(esp_random() & 0xFFFF));

  // Non-blocking network start: control begins immediately
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(30);

  Serial.println("Smart Water Tank Controller - Stage 2 (WiFi + MQTT)");
  Serial.printf("MQTT base topic: %s  client id: %s\n", TOPIC_BASE, clientId);
  applyOutputs();
}

void loop() {
  uint32_t now = millis();
  pollReset(now);
  netService(now);
  if (now - lastTick >= TICK_MS) {
    lastTick = now;
    controlTick(now);
    render();
  }
  if (telemetryDue || now - lastTelemetry >= TELEMETRY_MS) publishTelemetry();
}
