# MQTT interface (Stage 2)

The controller connects to a public MQTT broker over WiFi, publishes its state, and accepts a small set of commands. The control logic from Stage 1 is unchanged and does not depend on the network: if WiFi or the broker is down, the tank is still controlled exactly as before.

## Connection settings

Set at the top of `sketch.ino`.

| Setting | Default | Notes |
|---|---|---|
| `WIFI_SSID` / `WIFI_PASS` | `Wokwi-GUEST` / empty | Wokwi's built-in open network |
| `MQTT_HOST` / `MQTT_PORT` | `broker.hivemq.com` / 1883 | Public broker, no username or password |
| `TOPIC_BASE` | `isaacmwangi/tank01` | Change it if you run several tanks |

Wokwi needs no extra hardware or wiring for this stage. `diagram.json` is unchanged.

## Topics

`<base>` is `TOPIC_BASE`.

| Topic | Direction | Retained | Payload |
|---|---|---|---|
| `<base>/status` | out | yes | `online`, or `offline` (broker publishes this if the controller drops, via last-will) |
| `<base>/telemetry` | out | yes | JSON snapshot every 5 s and on every state, mode or setpoint change |
| `<base>/event` | out | no | Text log: state changes, mode changes, rejected commands |
| `<base>/cmd/mode` | in | no | `auto`, `hold` or `force` |
| `<base>/cmd/setpoints` | in | no | `25,90` (start %, stop %) or `default` |
| `<base>/cmd/reset` | in | no | Any payload (disabled by default, see below) |

### Telemetry JSON

```json
{"uptime_s":128,"level_pct":47.0,"dist_cm":73.0,"pump":1,"state":"FILLING","mode":"auto","float_full":0,"source_ok":1,"on_pct":25,"off_pct":90,"rssi":-42}
```

## Commands

Command payloads are case-insensitive and whitespace is ignored. Every rejected command is explained on `<base>/event`.

| Command | Effect |
|---|---|
| `mode` = `auto` | Normal automatic control (default) |
| `mode` = `hold` | Pump forced off, no automatic starts. Use it to stop pumping on demand. |
| `mode` = `force` | Start a fill now, even above the start level. Stops at the stop level, then returns to `auto`. |
| `setpoints` = `30,80` | Start the pump at or below 30%, stop at or above 80% |
| `setpoints` = `default` | Back to 25 / 90 |

## Safety design

- **The network is never in the control path.** WiFi and MQTT are serviced without waiting, and a broker that can't be reached is retried with a growing delay (5 s up to 60 s).
- **Remote commands cannot override interlocks.** `force` is rejected if a fault is active, the float says full, the source is empty, or the tank is already at the stop level. While forced, the float, source, no-flow and sensor protections all still apply, and so does the minimum off time.
- **Overrides expire.** `hold` and `force` revert to `auto` after `MANUAL_TIMEOUT_MS` (2 minutes in the simulation, 15 to 30 minutes for a real pump). A lost connection can't leave the pump held off or forced on forever.
- **Any fault cancels an override.** A fault drops the mode back to `auto`.
- **Faults are reset at the device.** `REMOTE_FAULT_RESET` is `false` by default. A no-flow fault means the pump may be air-locked or dead, and resetting it remotely would let the pump run again unseen. Set the constant to `true` if you want remote reset in the simulation.
- **Setpoints are bounded.** The start level can't go below 5%, the stop level can't go above 98%, and the two must be at least 10% apart, so the hysteresis band can't be collapsed into chatter.
- **Stale commands are ignored.** If someone publishes a command with the retain flag, the broker replays it every time the controller connects. Commands received within 1.5 s of subscribing are ignored and logged.
- **Setpoints are not saved.** They return to defaults after a reboot. Persistent settings are planned for Stage 4.

### Security note

A public broker has no authentication. Anyone who knows or guesses your topic base can read your telemetry and send commands, within the limits above. That is acceptable for a simulation. A real installation needs a private broker, TLS and credentials.

## Testing

Use any MQTT client. HiveMQ's browser WebSocket client works without installing anything, or use MQTT Explorer on a PC. Connect to `broker.hivemq.com` and subscribe to `isaacmwangi/tank01/#`.

| # | Test | Steps | Expected result |
|---|---|---|---|
| 1 | Connect | Start the simulation and wait a few seconds | Serial shows `WiFi connected`, then `mqtt connected`. `status` = `online`, telemetry arrives every 5 s. OLED shows `MQTT` bottom right. |
| 2 | Telemetry follows the sim | Drag the HC-SR04 distance slider | `level_pct` and `dist_cm` follow within 5 s. State changes arrive immediately. |
| 3 | Setpoints | Publish `30,80` to `cmd/setpoints` | Event logged, telemetry shows `on_pct` 30 and `off_pct` 80, OLED markers move. |
| 4 | Bad setpoints | Publish `50,55`, then `2,90`, then `abc` | Three rejections on `event`, setpoints unchanged. |
| 5 | Hold | With the tank low and the pump starting, publish `hold` to `cmd/mode` | Pump stops within 1 s and stays off. Mode returns to `auto` after 2 minutes. |
| 6 | Force | Set the distance to about 70 cm (50%), publish `force` | Pump starts after the minimum off time, stops at the stop level, mode returns to `auto`. |
| 7 | Force rejected | Slide the float switch to full, publish `force` | Rejected: tank full (float). Repeat with the source switch away and with a fault active. |
| 8 | Fault cancels override | While forced, freeze the slider until no-flow fault | Mode drops to `auto` as the fault latches. |
| 9 | Remote reset | During a fault publish anything to `cmd/reset` | Rejected: faults must be reset at the device. Button still works. |
| 10 | Last-will | Stop the simulation | `status` becomes `offline` (it can take about 45 s, which is 1.5 times the keepalive). |
| 11 | Stale command | Publish `force` to `cmd/mode` with the retain flag, then restart the simulation | Event: stale command ignored. The pump does not start from it. |
| 12 | Network failure | Change `MQTT_HOST` to a nonsense name and run | Serial shows retries with growing delay. Pump control works exactly as in Stage 1. |
