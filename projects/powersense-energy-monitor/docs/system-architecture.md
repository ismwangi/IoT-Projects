# System Architecture

## Functional overview

PowerSense is organised into five functional layers:

1. **Input acquisition:** potentiometers provide simulated voltage and current values; a DS18B20 provides temperature readings.
2. **Processing:** the ESP32 scales the analogue inputs, calculates power and accumulated energy, and evaluates protection conditions.
3. **Local interface:** an SSD1306 OLED presents live measurements and operating/fault status.
4. **Protection outputs:** the controller drives a relay output and piezo buzzer according to the active state.
5. **Connectivity:** Wi-Fi connects the ESP32 to an MQTT broker, where structured JSON telemetry is published.

## Signal and control flow

Simulated voltage/current + temperature → ESP32 acquisition → calculations and fault evaluation → OLED + relay/buzzer

ESP32 → Wi-Fi → MQTT broker → MQTT client/dashboard

## Pin assignment

| Signal | ESP32 pin |
|---|---|
| Voltage potentiometer | GPIO 34 |
| Current potentiometer | GPIO 35 |
| DS18B20 data | GPIO 4 |
| OLED SDA | GPIO 21 |
| OLED SCL | GPIO 22 |
| Relay control | GPIO 26 |
| Buzzer | GPIO 27 |

## Measurement calculations

- Demonstration power: P = V × I
- Accumulated energy: power integrated over elapsed time and reported in watt-hours (Wh).

Voltage and current are simulated input values. They are not direct measurements from calibrated electrical sensors.
