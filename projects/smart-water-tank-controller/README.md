# Smart Water Tank Controller (ESP32)

A simulated ESP32 water tank controller built in [Wokwi](https://wokwi.com). It measures tank level with an ultrasonic sensor and runs a pump through a relay. The control logic is written the way a PLC engineer would write it: hysteresis, interlocks, latched faults, and a clear state machine.

> **Status:** Stage 1 (local control) is complete and verified in the Wokwi simulator. Stage 2 (WiFi + MQTT) and Stage 3 (dashboard) are planned. See the [Roadmap](#roadmap).

**Wokwi project:** _add your project link here after saving it on wokwi.com_

## Features

- **Hysteresis control:** pump starts at 25% or below and stops at 90% or above, so the relay never chatters around a single threshold.
- **Anti short-cycle timer:** a minimum pump-off time protects the motor from repeated starts.
- **Median-filtered level reading:** 5 ultrasonic pings per reading, median taken, to reject splashes and noise.
- **Dry-run protection:** the pump never runs without water at the source (sump float input).
- **No-flow detection:** if the pump runs but the level does not rise within a time window, a latched fault stops it.
- **Overfill interlock:** an independent float switch cuts the pump regardless of what the ultrasonic sensor says.
- **Sensor fault handling:** repeated invalid readings stop the pump and latch a fault.
- **Fail-safe boot:** the relay is driven OFF before anything else initialises.
- **Live OLED display:** level bar with threshold markers, pump state, controller state and input status.
- **Serial telemetry:** one status line per second.

## Hardware (simulated)

| Component | Wokwi part | Purpose |
|---|---|---|
| ESP32 DevKit V1 | `wokwi-esp32-devkit-v1` | Controller |
| HC-SR04 | `wokwi-hc-sr04` | Water level (sensor at tank top, looking down) |
| Relay module | `wokwi-relay-module` | Pump contactor command |
| Green LED + 220 Ω | `wokwi-led` | Pump running indicator |
| Red LED + 220 Ω | `wokwi-led` | Fault indicator |
| Pushbutton | `wokwi-pushbutton` | Fault reset |
| Slide switch | `wokwi-slide-switch` | Tank-full float |
| Slide switch | `wokwi-slide-switch` | Source (sump) water present |
| SSD1306 OLED | `board-ssd1306` | Status display |

### Pin map

| ESP32 pin | Connected to | Direction |
|---|---|---|
| D5 | HC-SR04 TRIG | Output |
| D18 | HC-SR04 ECHO | Input |
| D26 | Relay IN (active HIGH) | Output |
| D27 | Pump LED (via 220 Ω) | Output |
| D25 | Fault LED (via 220 Ω) | Output |
| D13 | Reset button to GND | Input (pull-up) |
| D33 | Float switch (LOW = tank full) | Input (pull-up) |
| D32 | Source switch (LOW = water present) | Input (pull-up) |
| D21 / D22 | OLED SDA / SCL | I2C |

Full step-by-step wiring is in [`docs/wiring.md`](docs/wiring.md).

## Run it

1. Create a new **ESP32** project on [wokwi.com](https://wokwi.com).
2. Paste [`firmware/sketch.ino`](firmware/sketch.ino) into the `sketch.ino` tab, and [`simulation/diagram.json`](simulation/diagram.json) and [`simulation/libraries.txt`](simulation/libraries.txt) into the tabs of the same names.
3. Press **Start**.

## Simulating water

Click the **HC-SR04** while the simulation runs and drag its **Distance** slider. The sensor looks down at the water, so a smaller distance means a fuller tank.

| Distance (cm) | Tank level | Notes |
|---|---|---|
| 120 | 0% | Empty |
| 95 | 25% | Pump start threshold |
| 70 | 50% | Half full |
| 30 | 90% | Pump stop threshold |
| 20 | 100% | Full |

Test procedures with expected results are in [`docs/testing.md`](docs/testing.md).

## How it works

The controller runs a once-per-second control tick: read inputs, apply safety interlocks, run the state machine, drive outputs, log. Faults are latched and only the reset button clears them. See [`docs/state-machine.md`](docs/state-machine.md) for the full state diagram and transition table.

### Tunable parameters (top of `sketch.ino`)

| Constant | Value | Meaning |
|---|---|---|
| `DIST_FULL_CM` / `DIST_EMPTY_CM` | 20 / 120 | Sensor-to-water distance at 100% / 0% |
| `LEVEL_ON_PCT` / `LEVEL_OFF_PCT` | 25 / 90 | Hysteresis thresholds |
| `MIN_OFF_MS` | 5000 | Minimum pump-off time (real pumps: 3 to 5 minutes) |
| `FLOW_GRACE_MS` | 5000 | Priming allowance before no-flow checking |
| `FLOW_WINDOW_MS` | 20000 | Window in which the level must rise |
| `MIN_RISE_PCT` | 1.0 | Required rise per window |
| `SENSOR_FAIL_TICKS` | 3 | Consecutive bad reads before a sensor fault |
| `SOURCE_RETURN_MS` | 5000 | Source must be stable this long before resuming |

Timings are shortened for simulation. Scale them up for a real installation.

## Roadmap

- [x] **Stage 1:** local control, interlocks, OLED, serial telemetry
- [ ] **Stage 2:** WiFi + MQTT publishing (level, pump state, faults) and remote commands (manual override, setpoints)
- [ ] **Stage 3:** Node-RED dashboard with live level, history and alerts
- [ ] **Stage 4:** persistent settings, runtime counters and daily usage estimate

## Notes for a real build

- The HC-SR04 ECHO pin is 5 V. Use a voltage divider or a 3.3 V-tolerant sensor on a real ESP32.
- Many relay modules are active LOW. Invert the relay logic if yours is.
- Switching a mains pump needs a properly rated contactor, enclosure and protection, not the module's small relay alone.
- The float input should be debounced in a real installation, since water surface motion can chatter a float.

## License

MIT. See the repository's root [`LICENSE`](../../LICENSE).
