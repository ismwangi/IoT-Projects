# Fault State Machine

## States

- NORMAL
- LOW_BATT
- OVERTEMP
- OVERCURRENT

## Demonstration thresholds

| Fault | Trip | Recovery |
|---|---:|---:|
| LOW_BATT | V ≤ 11.0 V | V > 11.8 V |
| OVERTEMP | T ≥ 60 °C | T < 55 °C |
| OVERCURRENT | I ≥ 4.0 A | I < 3.5 A |

The separated trip and recovery thresholds provide hysteresis, reducing rapid switching when a measurement fluctuates near a boundary.

## Priority

When more than one fault condition is active, the displayed overall state follows this priority:

OVERTEMP > OVERCURRENT > LOW_BATT > NORMAL

## Output behaviour

| Overall state | Relay output | Buzzer |
|---|---|---|
| NORMAL | ON | OFF |
| Any fault | OFF | ON |

The thresholds and output behaviour were exercised in Wokwi simulation. They are demonstration values only and must not be used as real-world protection settings without engineering analysis, component selection, calibration, and hardware testing.
