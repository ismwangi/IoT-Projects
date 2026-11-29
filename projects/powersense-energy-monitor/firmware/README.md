# Firmware

Place the exact, tested Arduino sketch exported from the working Wokwi project in this directory as sketch.ino.

Do not substitute an independently reconstructed sketch: the committed firmware should be the same version used for the successful eight-test validation.

## Build environment

- Board: ESP32 DevKit
- Framework: Arduino
- Required libraries are listed in ../simulation/libraries.txt.

## Before sharing

- Remove Wi-Fi credentials or personal tokens if any were added.
- Confirm the MQTT topic is intended for public demonstration.
- Record the tested Wokwi project URL in the project README.
- Verify that the committed sketch matches the tested simulation.
