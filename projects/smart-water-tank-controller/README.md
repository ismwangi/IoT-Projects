# Smart Water Tank Controller (ESP32)

A simulated ESP32 water tank controller built in [Wokwi](https://wokwi.com). It measures tank level with an ultrasonic sensor and runs a pump through a relay. The control logic is written the way a PLC engineer would write it: hysteresis, interlocks, latched faults, and a clear state machine.

> **Status:** Stages 1 to 3 are complete and verified: local control, WiFi + MQTT monitoring and remote control (both in the Wokwi simulator), and a Node-RED dashboard running against the simulation. See the [Roadmap](#roadmap).

**Wokwi project:** https://wokwi.com/projects/482219648153724929

## Screenshots

Evidence from the running system. The Wokwi simulation, the public MQTT broker and the Node-RED dashboard are all live at the same time.

**Wokwi simulation.** The HC-SR04 distance slider is set to 88 cm (about 31% level), the pump is running (green LED), and the serial monitor shows `mode=auto mqtt=1 state=FILLING` every second.

![Wokwi simulation running the controller](evidence/01-wokwi-simulation.png)

**MQTT telemetry.** HiveMQ's browser client subscribed to `isaacmwangi/tank01/#`, receiving the controller's JSON telemetry through the public broker.

![HiveMQ MQTT client showing telemetry](evidence/02-hivemq-mqtt-client.png)

**Node-RED dashboard.** Tank-shaped level gauge and the controller status panel: online, state, mode, pump, float switch, source, sensor distance, setpoints and last event.

![Node-RED dashboard overview](evidence/03-node-red-dashboard-overview.png)

**Dashboard history and controls.** Level history with the start and stop thresholds, plus the remote-control buttons and setpoints box. The threshold lines briefly move where new setpoints were sent remotely, then return to the defaults.

![Node-RED dashboard level history and remote controls](evidence/04-node-red-dashboard-history-and-controls.png)

**Interlock rejection.** A `force` command sent while the tank is at 96%, above the stop level, is rejected. The dashboard raises an orange notification and logs it as the last event ("command rejected: tank already at stop level"), and the controller stays IDLE with the pump OFF.

![Dashboard showing a rejected command](evidence/05-dashboard-command-rejected.png)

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
- **MQTT telemetry:** level, pump state, mode and setpoints published as JSON, with online/offline status and an event log.
- **Safe remote control:** `auto`, `hold` and `force` modes and adjustable start/stop levels. Remote commands cannot override any interlock, overrides expire on their own, and faults can only be reset at the device.
- **Network-independent control:** WiFi and MQTT never block or gate the control logic. If the broker is down, the tank is still controlled.
- **Live dashboard:** a Node-RED Dashboard 2.0 page with a tank-shaped level gauge, status panel, level history chart, remote-control buttons and fault alerts.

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
3. Press **Start**. The sketch joins Wokwi's built-in WiFi and connects to a public MQTT broker, so Stage 2 needs no extra wiring.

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

## Remote monitoring and control (MQTT)

The controller publishes to and listens on topics under `isaacmwangi/tank01/` on the public HiveMQ broker.

| Topic | Direction | Purpose |
|---|---|---|
| `status` | out | `online` / `offline` (retained, last-will) |
| `telemetry` | out | JSON snapshot every 5 s and on change (retained) |
| `event` | out | State changes, mode changes, rejected commands |
| `cmd/mode` | in | `auto`, `hold` or `force` |
| `cmd/setpoints` | in | `25,90` (start %, stop %) or `default` |

Use any MQTT client (for example HiveMQ's browser client) connected to `broker.hivemq.com`. Full topic reference, safety design and the 12-step test list are in [`docs/mqtt.md`](docs/mqtt.md).

## Dashboard (Node-RED)

A web dashboard that subscribes to the same MQTT topics and sends the same commands. It shows the tank level, pump, mode and state, a one-hour level chart with the start and stop thresholds, and pop-up alerts for faults and rejected commands. Buttons switch between `auto`, `hold` and `force`, and a text box changes the setpoints.

Import [`dashboard/tank-dashboard-flow.json`](dashboard/tank-dashboard-flow.json) into Node-RED with the `@flowfuse/node-red-dashboard` package installed. Setup, import steps and the test list are in [`docs/dashboard.md`](docs/dashboard.md).

## How it works

The controller runs a once-per-second control tick: read inputs, apply safety interlocks, run the state machine, drive outputs, log. Faults are latched and only the reset button clears them. See [`docs/state-machine.md`](docs/state-machine.md) for the full state diagram and transition table.

### Tunable parameters (top of `sketch.ino`)

| Constant | Value | Meaning |
|---|---|---|
| `DIST_FULL_CM` / `DIST_EMPTY_CM` | 20 / 120 | Sensor-to-water distance at 100% / 0% |
| `LEVEL_ON_DEFAULT` / `LEVEL_OFF_DEFAULT` | 25 / 90 | Hysteresis thresholds (adjustable over MQTT) |
| `MIN_OFF_MS` | 2000 | Minimum pump-off time (real pumps: 3 to 5 minutes) |
| `FLOW_GRACE_MS` | 5000 | Priming allowance before no-flow checking |
| `FLOW_WINDOW_MS` | 10000 | Window in which the level must rise. The first check comes after `FLOW_GRACE_MS` plus this, so 15 s after the pump starts. |
| `MIN_RISE_PCT` | 1.0 | Required rise per window |
| `SENSOR_FAIL_TICKS` | 3 | Consecutive bad reads before a sensor fault |
| `SOURCE_RETURN_MS` | 5000 | Source must be stable this long before resuming |
| `MANUAL_TIMEOUT_MS` | 120000 | `hold` / `force` expire after this (real pumps: 15 to 30 minutes) |
| `REMOTE_FAULT_RESET` | false | Whether faults may be reset over MQTT |
| `TOPIC_BASE` | `isaacmwangi/tank01` | MQTT topic prefix |

Timings are shortened for simulation. Scale them up for a real installation.

## Roadmap

- [x] **Stage 1:** local control, interlocks, OLED, serial telemetry
- [x] **Stage 2:** WiFi + MQTT telemetry and remote commands (hold/force modes, setpoints) with interlocks preserved
- [x] **Stage 3:** Node-RED dashboard with live level, history, alerts and remote-control buttons
- [ ] **Stage 4:** persistent settings, runtime counters and daily usage estimate

## Notes for a real build

- The HC-SR04 ECHO pin is 5 V. Use a voltage divider or a 3.3 V-tolerant sensor on a real ESP32.
- Many relay modules are active LOW. Invert the relay logic if yours is.
- Switching a mains pump needs a properly rated contactor, enclosure and protection, not the module's small relay alone.
- The float input should be debounced in a real installation, since water surface motion can chatter a float.
- The public broker has no authentication, so anyone who knows the topic could read telemetry or send commands. A real installation needs a private broker, TLS and credentials.
- Setpoints changed over MQTT are not saved and return to defaults after a reboot.

## License

MIT. See the repository's root [`LICENSE`](../../LICENSE).
