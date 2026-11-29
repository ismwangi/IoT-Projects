# PowerSense – Smart IoT Energy Monitoring & Protection System

PowerSense is an ESP32-based IoT prototype demonstrating energy-parameter monitoring, temperature supervision, fault detection, protective output control, and remote telemetry over MQTT.

**Project status:** Core functionality validated in Wokwi simulation.  
**Platform:** ESP32 DevKit · Arduino C++ · Wokwi  
**Communication:** Wi-Fi · MQTT  
**Display:** SSD1306 128×64 OLED

## Live simulation

[Open the public PowerSense project in Wokwi](https://wokwi.com/projects/482052593701966849)

The public Wokwi project is the reference implementation for the firmware and circuit. The repository source files should remain synchronised with this simulation.

## Overview

The prototype reads simulated voltage and current inputs, measures temperature using a DS18B20 sensor, calculates electrical power and accumulated energy, and presents operating information on an OLED display. It evaluates configurable protection thresholds and responds to detected faults by de-energising a simulated relay output and activating a buzzer alarm.

Telemetry is published as JSON over MQTT to a public demonstration broker, allowing values and fault states to be observed remotely.

## Main features

- Simulated voltage and current acquisition using potentiometers
- Power calculation (V × I) and accumulated energy in Wh
- DS18B20 temperature monitoring
- Local OLED status and measurement display
- Four operating states: NORMAL, LOW_BATT, OVERTEMP, and OVERCURRENT
- Hysteresis-based fault recovery thresholds
- Relay and buzzer output control in simulation
- Wi-Fi connectivity and MQTT JSON telemetry
- Individual fault flags and sensor status in the telemetry payload

## Hardware and software

| Component | Assignment / purpose |
|---|---|
| ESP32 DevKit | Main controller |
| Potentiometer 1 | Simulated voltage input, GPIO 34 |
| Potentiometer 2 | Simulated current input, GPIO 35 |
| DS18B20 | Temperature sensor, GPIO 4 |
| SSD1306 OLED | I²C display; SDA GPIO 21, SCL GPIO 22 |
| Relay module | Simulated protective output, GPIO 26 |
| Piezo buzzer | Alarm output, GPIO 27 |

The DS18B20 data line uses a 4.7 kΩ pull-up resistor to 3.3 V. The project uses the Wokwi Wokwi-GUEST Wi-Fi network.

### Libraries

- PubSubClient
- OneWire
- DallasTemperature
- Adafruit SSD1306
- Adafruit GFX Library

See firmware/README.md and simulation/libraries.txt.

## Protection logic

| Fault state | Trip condition | Recovery condition |
|---|---:|---:|
| LOW_BATT | Voltage ≤ 11.0 V | Voltage > 11.8 V |
| OVERTEMP | Temperature ≥ 60 °C | Temperature < 55 °C |
| OVERCURRENT | Current ≥ 4.0 A | Current < 3.5 A |

Fault priority is OVERTEMP > OVERCURRENT > LOW_BATT > NORMAL. Any active fault commands the simulated relay OFF and buzzer ON. In the normal state, the relay is ON and the buzzer is silent.

These are demonstration thresholds for the simulation, not validated protection settings for a real battery or electrical installation.

See docs/fault-state-machine.md.

## MQTT telemetry

- Broker: broker.hivemq.com
- Port: 1883
- Topic: powersense/demo/device01/telemetry

The JSON telemetry includes voltage, current, power, accumulated energy, temperature, overall fault state, relay state, individual fault flags, and sensor status.

The public broker is used for demonstration only. Do not publish private data or rely on this unauthenticated, non-TLS configuration in production.

## Validation

Eight functional checks were completed successfully in Wokwi:

1. Normal operation
2. Low-battery trip
3. Low-battery recovery
4. Overcurrent trip
5. Overcurrent recovery
6. Overtemperature trip
7. Overtemperature recovery
8. MQTT telemetry reception

See docs/test-results.md for the test summary.

## Simulation scope and limitations

This project was developed and validated in Wokwi. Voltage and current are represented by potentiometer-based simulated inputs. Relay and buzzer actions are simulated outputs. No physical battery, calibrated voltage/current measurement hardware, physical load switching, PCB, or field deployment has been tested.

The prototype demonstrates an embedded IoT architecture and control concept; it is not a certified battery-management system or a production-ready electrical protection device.

## Repository contents

- firmware/ – firmware placement and build notes
- simulation/ – Wokwi simulation asset instructions and library list
- docs/ – architecture, control logic, and validation notes
- evidence/ – screenshots and demonstration evidence

The exact tested sketch and diagram should be committed from the public Wokwi project export. Until those source assets are added, the repository is documentation-complete but not yet a fully reproducible source release.
