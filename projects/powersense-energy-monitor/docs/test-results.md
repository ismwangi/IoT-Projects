# PowerSense Validation Results

**Test environment:** Wokwi simulation  
**Result:** 8 of 8 validation checks passed, as recorded during project testing.

| # | Test | Expected behaviour | Result |
|---:|---|---|---|
| 1 | Normal operation | Normal state; relay ON; buzzer OFF | PASS |
| 2 | Low-battery trip | LOW_BATT detected; protective output activated | PASS |
| 3 | Low-battery recovery | State returns to normal after recovery threshold | PASS |
| 4 | Overcurrent trip | OVERCURRENT detected; protective output activated | PASS |
| 5 | Overcurrent recovery | State returns to normal after recovery threshold | PASS |
| 6 | Overtemperature trip | OVERTEMP detected; protective output activated | PASS |
| 7 | Overtemperature recovery | State returns to normal after recovery threshold | PASS |
| 8 | MQTT verification | Telemetry received by external MQTT client | PASS |

## Scope of results

These results confirm the described behaviours in the Wokwi simulation. They do not establish accuracy of physical measurements, relay switching under load, electrical safety, long-duration reliability, or field readiness.

Add screenshots or a short demonstration recording to the evidence/ directory when available.
