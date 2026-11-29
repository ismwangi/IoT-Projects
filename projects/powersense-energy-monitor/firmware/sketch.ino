
/*
  POWERSENSE
  Smart IoT Energy Monitoring & Protection System

  Controller: ESP32
  Environment: Wokwi
  Firmware: C++

  Features:
  - Analog voltage and current acquisition
  - DS18B20 temperature monitoring
  - OLED local display
  - MQTT telemetry
  - Four-state fault machine
  - Relay-based load protection
  - Hysteresis and automatic recovery
  - Non-blocking buzzer alarms
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// 1. PIN CONFIGURATION

#define VOLTAGE_PIN 34
#define CURRENT_PIN 35
#define TEMP_PIN 4

#define OLED_SDA 21
#define OLED_SCL 22

#define RELAY_PIN 26
#define BUZZER_PIN 27

// Change this if your relay behaves in reverse.
#define RELAY_ACTIVE_LOW false

// 2. OLED CONFIGURATION

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_ADDRESS 0x3C

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  OLED_RESET
);

// 3. TEMPERATURE SENSOR


OneWire oneWire(TEMP_PIN);
DallasTemperature temperatureSensor(&oneWire);


// 4. WIFI CONFIGURATION


const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";


// 5. MQTT CONFIGURATION


const char* MQTT_BROKER = "broker.hivemq.com";
const int MQTT_PORT = 1883;

const char* MQTT_TOPIC =
  "powersense/demo/device01/telemetry";

WiFiClient espClient;
PubSubClient mqttClient(espClient);


// 6. MEASUREMENT CONFIGURATION

// Simulated measurement ranges

const float MAX_VOLTAGE = 15.0;
const float MAX_CURRENT = 5.0;

// Protection thresholds

const float LOW_BATT_TRIP = 11.0;
const float LOW_BATT_RECOVERY = 11.8;

const float OVERTEMP_TRIP = 60.0;
const float OVERTEMP_RECOVERY = 55.0;

const float OVERCURRENT_TRIP = 4.0;
const float OVERCURRENT_RECOVERY = 3.5;

// 7. SYSTEM VARIABLES

float voltage = 0.0;
float current = 0.0;
float power = 0.0;
float energyWh = 0.0;
float temperature = 25.0;

bool sensorReady = false;
bool relayState = false;

// 8. FAULT STATE MACHINE

enum FaultState {
  NORMAL,
  LOW_BATT,
  OVERTEMP,
  OVERCURRENT
};

FaultState systemState = NORMAL;

// Individual fault indicators

bool lowBatteryFault = false;
bool overTempFault = false;
bool overCurrentFault = false;

// 9. TIMERS

unsigned long previousSample = 0;
unsigned long previousPublish = 0;
unsigned long previousDisplay = 0;
unsigned long previousAlarm = 0;

const unsigned long SAMPLE_INTERVAL = 250;
const unsigned long PUBLISH_INTERVAL = 2000;
const unsigned long DISPLAY_INTERVAL = 500;
const unsigned long ALARM_INTERVAL = 1000;

// 10. RELAY CONTROL

void setRelay(bool loadEnabled) {

  relayState = loadEnabled;

  if (RELAY_ACTIVE_LOW) {
    digitalWrite(
      RELAY_PIN,
      loadEnabled ? LOW : HIGH
    );
  } else {
    digitalWrite(
      RELAY_PIN,
      loadEnabled ? HIGH : LOW
    );
  }
}

// 11. SENSOR ACQUISITION

void readSensors() {

  int voltageRaw = analogRead(VOLTAGE_PIN);
  int currentRaw = analogRead(CURRENT_PIN);

  voltage =
    (voltageRaw / 4095.0) * MAX_VOLTAGE;

  current =
    (currentRaw / 4095.0) * MAX_CURRENT;

  power = voltage * current;

  // Read temperature from DS18B20
  temperatureSensor.requestTemperatures();

  float measuredTemp =
    temperatureSensor.getTempCByIndex(0);
    temperatureSensor.requestTemperatures();

  if (measuredTemp != DEVICE_DISCONNECTED_C &&
      measuredTemp >= -55 &&
      measuredTemp <= 125) {

    temperature = measuredTemp;
    sensorReady = true;

  } else {

    sensorReady = false;
  }

  // Accumulate energy
  unsigned long now = millis();

  float elapsedHours =
    (now - previousSample) / 3600000.0;

  energyWh += power * elapsedHours;

  previousSample = now;
}

// 12. FAULT DETECTION

void updateFaults() {

  // Individual fault flags
  lowBatteryFault =
    voltage <= LOW_BATT_TRIP;

  overTempFault =
    !sensorReady || temperature >= OVERTEMP_TRIP;

  overCurrentFault =
    current >= OVERCURRENT_TRIP;

  // Fault priority:
  // OVERTEMP > OVERCURRENT > LOW_BATT

  if (overTempFault) {

    systemState = OVERTEMP;

  } else if (overCurrentFault) {

    systemState = OVERCURRENT;

  } else if (lowBatteryFault) {

    systemState = LOW_BATT;

  } else {

    // Hysteresis-based recovery

    switch (systemState) {

      case OVERTEMP:

        if (sensorReady &&
            temperature < OVERTEMP_RECOVERY &&
            current < OVERCURRENT_TRIP &&
            voltage > LOW_BATT_TRIP) {

          systemState = NORMAL;
        }

        break;

      case OVERCURRENT:

        if (current < OVERCURRENT_RECOVERY &&
            voltage > LOW_BATT_TRIP) {

          systemState = NORMAL;
        }

        break;

      case LOW_BATT:

        if (voltage > LOW_BATT_RECOVERY) {

          systemState = NORMAL;
        }

        break;

      case NORMAL:
        break;
    }
  }

  // Apply protection action
  setRelay(systemState == NORMAL);
}

// 13. BUZZER ALARM

void updateBuzzer() {

  unsigned long now = millis();

  if (systemState == NORMAL) {

    noTone(BUZZER_PIN);
    return;
  }

  if (now - previousAlarm >= ALARM_INTERVAL) {

    previousAlarm = now;

    tone(BUZZER_PIN, 2000, 250);
  }
}

// 14. FAULT NAME
const char* getFaultName() {

  switch (systemState) {

    case NORMAL:
      return "NORMAL";

    case LOW_BATT:
      return "LOW_BATT";

    case OVERTEMP:
      return "OVERTEMP";

    case OVERCURRENT:
      return "OVERCURRENT";
  }

  return "UNKNOWN";
}

// 15. OLED DISPLAY
void updateDisplay() {

  display.clearDisplay();

  display.setTextColor(SSD1306_WHITE);

  // Header
  display.setTextSize(1);
  display.setCursor(0, 0);

  display.println("POWERSENSE  |  IoT");

  display.drawLine(
    0, 11, 127, 11, SSD1306_WHITE
  );

  // Measurements
  display.setCursor(0, 15);

  display.print("Voltage: ");
  display.print(voltage, 2);
  display.println(" V");

  display.print("Current: ");
  display.print(current, 2);
  display.println(" A");

  display.print("Power:   ");
  display.print(power, 2);
  display.println(" W");

  display.print("Temp:    ");

  if (sensorReady) {
    display.print(temperature, 1);
    display.println(" C");
  } else {
    display.println("SENSOR ERR");
  }

  display.print("Energy:  ");
  display.print(energyWh, 3);
  display.println(" Wh");

  display.drawLine(
    0, 54, 127, 54, SSD1306_WHITE
  );

  // System status
  display.setCursor(0, 56);

  display.print(getFaultName());

  display.print(" | ");

  display.print(
    relayState ? "LOAD ON" : "LOAD OFF"
  );

  display.display();
}

// 16. MQTT CONNECTION

void reconnectMQTT() {

  while (!mqttClient.connected()) {

    Serial.print("Connecting to MQTT...");

    String clientId = "PowerSense-";

    clientId += String(
      (uint32_t)ESP.getEfuseMac(), HEX
    );

    if (mqttClient.connect(clientId.c_str())) {

      Serial.println("Connected!");

    } else {

      Serial.print("Failed: ");
      Serial.println(mqttClient.state());

      delay(3000);
    }
  }
}

// 17. MQTT TELEMETRY

void publishTelemetry() {

  char payload[350];

  snprintf(
    payload,
    sizeof(payload),

    "{"
    "\"voltage\":%.2f,"
    "\"current\":%.3f,"
    "\"power\":%.2f,"
    "\"energy_wh\":%.5f,"
    "\"temperature\":%.2f,"
    "\"fault\":\"%s\","
    "\"relay\":\"%s\","
    "\"low_batt\":%s,"
    "\"overtemp\":%s,"
    "\"overcurrent\":%s,"
    "\"sensor_ok\":%s"
    "}",

    voltage,
    current,
    power,
    energyWh,
    temperature,
    getFaultName(),

    relayState ? "ON" : "OFF",

    lowBatteryFault ? "true" : "false",
    overTempFault ? "true" : "false",
    overCurrentFault ? "true" : "false",
    sensorReady ? "true" : "false"
  );

  if (mqttClient.publish(
      MQTT_TOPIC,
      payload
  )) {

    Serial.print("MQTT: ");
    Serial.println(payload);

  } else {

    Serial.println("MQTT publish failed.");
  }
}

// 18. SERIAL MONITOR

void printMeasurements() {

  Serial.println();
  Serial.println("===== POWERSENSE STATUS =====");

  Serial.printf(
    "Voltage: %.2f V\n", voltage
  );

  Serial.printf(
    "Current: %.2f A\n", current
  );

  Serial.printf(
    "Power: %.2f W\n", power
  );

  Serial.printf(
    "Temperature: %.2f C\n", temperature
  );

  Serial.printf(
    "Energy: %.4f Wh\n", energyWh
  );

  Serial.print("Fault: ");
  Serial.println(getFaultName());

  Serial.print("Relay: ");
  Serial.println(relayState ? "ON" : "OFF");

  Serial.println("=============================");
}

// 19. SETUP

void setup() {

  Serial.begin(115200);
  

  // Configure outputs
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  // Start with load disconnected
  setRelay(false);
  noTone(BUZZER_PIN);

  // Configure ADC
  analogReadResolution(12);

  // Start I2C
  Wire.begin(OLED_SDA, OLED_SCL);

  // Initialize OLED
  if (!display.begin(
      SSD1306_SWITCHCAPVCC,
      OLED_ADDRESS
  )) {

    Serial.println("OLED initialization failed!");

  } else {

    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 20);
    display.println("POWERSENSE");
    display.println("Initializing...");
    display.display();
  }

  // Initialize temperature sensor
  temperatureSensor.begin();
  temperatureSensor.setResolution(9);

  // Non-blocking DS18B20 conversion
  temperatureSensor.setWaitForConversion(false);

  // Start temperature conversion
  temperatureSensor.requestTemperatures();

  // Connect Wi-Fi
  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD,
    6
  );

  Serial.println();
  Serial.println("POWERSENSE INITIALIZING");

  unsigned long startTime = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startTime < 15000) {

    delay(250);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {

    Serial.print("Wi-Fi connected: ");
    Serial.println(WiFi.localIP());

  } else {

    Serial.println("Wi-Fi connection pending.");
  }

  // Configure MQTT
  mqttClient.setServer(
    MQTT_BROKER,
    MQTT_PORT
  );

  previousSample = millis();

  // Start the first temperature conversion cycle
  temperatureSensor.requestTemperatures();

  Serial.println("Initialization complete.");
}


// 20. MAIN LOOP


void loop() {

  unsigned long now = millis();

  // Maintain Wi-Fi
  if (WiFi.status() != WL_CONNECTED) {

    WiFi.begin(
      WIFI_SSID,
      WIFI_PASSWORD,
      6
    );
  }

  // Maintain MQTT connection
  if (WiFi.status() == WL_CONNECTED) {

    if (!mqttClient.connected()) {
      reconnectMQTT();
    }

    mqttClient.loop();
  }

  // Sensor acquisition
  if (now - previousSample >= SAMPLE_INTERVAL) {

    readSensors();

    // Start the next non-blocking conversion
    //temperatureSensor.requestTemperatures();

    // Fault detection and protection
    updateFaults();
  }

  // OLED refresh
  if (now - previousDisplay >= DISPLAY_INTERVAL) {

    previousDisplay = now;

    updateDisplay();
    printMeasurements();
  }

  // Buzzer
  updateBuzzer();

  // MQTT telemetry
  if (now - previousPublish >= PUBLISH_INTERVAL) {

    previousPublish = now;

    if (mqttClient.connected()) {
      publishTelemetry();
    }
  }
}
