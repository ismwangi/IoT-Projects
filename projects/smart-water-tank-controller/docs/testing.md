# Test procedures

Run these in the Wokwi simulator. Click the HC-SR04 to get its **Distance** slider (smaller distance = fuller tank). The two slide switches are the float and the source sump. Watch the OLED and the serial monitor.

Initial state: distance 100 cm (about 20%), both switches in their default positions.

| # | Test | Steps | Expected result |
|---|---|---|---|
| 1 | Normal fill | Start at 100 cm. Wait for the pump. Slide distance down gradually (1 to 2 cm per second) toward 30 cm. | Pump starts after the minimum off time. At 90% (about 30 cm) it stops and the state returns to IDLE. |
| 2 | Hysteresis | After test 1, slide distance up slowly. | Pump stays OFF until level reaches 25% or below (about 95 cm), then restarts after the minimum off time. |
| 3 | No-flow fault | While the pump is ON, freeze the slider. | After about 15 s (5 s priming allowance plus a 10 s window): state FAULT: NO FLOW, pump off, red LED on. Press reset to clear. |
| 4 | Source lost | While filling, move the source switch away from the "present" position. | Pump drops out to SOURCE LOW. Flip back and after 5 s it resumes filling. |
| 5 | Overfill interlock | While filling, move the float switch to "full". | Pump stops immediately regardless of the level reading. |
| 6 | Sensor fault | Move distance beyond 400 cm (or disconnect the sensor). | After 3 bad reads: state FAULT: SENSOR, pump off, red LED on. |
| 7 | Fault latching | After test 3 or 6, fix the cause but do not press reset. | State stays in the fault. It only clears when reset is pressed. |

## Reading the serial log

```
t=42s dist=88.0cm level=32.0% float=0 src=1 pump=1 state=FILLING
```

| Field | Meaning |
|---|---|
| `t` | Seconds since boot |
| `dist` | Median distance from sensor to water |
| `level` | Calculated tank level |
| `float` | 1 = float says tank full |
| `src` | 1 = source water present |
| `pump` | 1 = relay energised |
| `state` | Current state machine state |

## MQTT tests

The Stage 2 remote-control tests (connection, telemetry, setpoints, hold, force, rejected commands, last-will, stale commands, network failure) are in [`mqtt.md`](mqtt.md#testing).

## Timing note

Every time in these documents is simulated time, as counted by the sketch's `millis()` and shown by Wokwi's timer. If the simulation runs slower than real time, the same interval takes longer on the wall clock, so a 15 s no-flow check can take noticeably longer to watch. Wokwi's FAQ lists the main speed-ups: use Chrome, and add a short `delay(10)` at the start of `loop()` so the simulator has less work to do while the controller idles.
