# State machine

The controller runs one control tick per second. Each tick reads the inputs, applies the sensor-failure interlock, runs the state logic below, then drives the outputs.

## Diagram

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> FILLING: level <= 25%, source OK, min-off elapsed
    IDLE --> SOURCE_LOW: level <= 25%, source empty
    FILLING --> IDLE: level >= 90% or float full
    FILLING --> SOURCE_LOW: source lost
    FILLING --> FAULT_NOFLOW: level did not rise in window
    SOURCE_LOW --> FILLING: source stable 5 s, min-off elapsed
    SOURCE_LOW --> IDLE: float full or level >= 90%
    FAULT_NOFLOW --> IDLE: reset button
    FAULT_SENSOR --> IDLE: reset button
    IDLE --> FAULT_SENSOR: 3 bad sensor reads
    FILLING --> FAULT_SENSOR: 3 bad sensor reads
    SOURCE_LOW --> FAULT_SENSOR: 3 bad sensor reads
    FAULT_NOFLOW --> FAULT_SENSOR: 3 bad sensor reads
```

## States

| State | Pump | Fault LED | Description |
|---|---|---|---|
| IDLE | OFF | OFF | Tank adequate, waiting for level to drop |
| FILLING | ON | OFF | Pump running toward the stop threshold |
| SOURCE_LOW | OFF | OFF | Tank needs water but the source is empty; waits for the source to return |
| FAULT_NOFLOW | OFF | ON | Pump ran but the level did not rise (latched) |
| FAULT_SENSOR | OFF | ON | Level sensor returning invalid readings (latched) |

## Design decisions

- **Hysteresis memory.** `SOURCE_LOW` resumes straight into `FILLING` when the source returns, rather than going to `IDLE`. Going to `IDLE` would strand the tank between the two thresholds until it dropped to 25% again.
- **Independent overfill protection.** The float switch is checked directly and does not depend on the ultrasonic reading, so a failed or fooled sensor cannot overfill the tank.
- **Latched faults.** A fault stays until a person presses reset, so an intermittent problem cannot silently clear itself and restart the pump.
- **Outputs applied on every state change.** The relay and LEDs update immediately inside `enterState()`, so a fault stops the pump without waiting for the next tick.
- **First no-flow window includes priming time.** The first check happens after `FLOW_GRACE_MS + FLOW_WINDOW_MS`, and later checks every `FLOW_WINDOW_MS`.

## Remote modes (Stage 2)

A remote mode modifies the transitions above. It does not add states, so the diagram is unchanged.

| Mode | Effect on transitions |
|---|---|
| `auto` | Normal behaviour (default) |
| `hold` | `IDLE` never starts a fill, and `FILLING` or `SOURCE_LOW` go straight to `IDLE`. The pump is forced off. |
| `force` | `IDLE` starts a fill whenever the level is below the stop level, not only at or below the start level. The fill ends at the stop level or when the float trips, then the mode returns to `auto`. |

Every interlock still applies in every mode: float, source, no-flow, sensor fault and the minimum off time. `hold` and `force` expire after `MANUAL_TIMEOUT_MS`, and any fault returns the mode to `auto`. Details are in [`mqtt.md`](mqtt.md).
