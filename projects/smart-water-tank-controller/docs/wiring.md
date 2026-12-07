# Wiring guide

Build this from a blank Wokwi canvas. Click a pin end and drag to the target pin. Hover a pin to see its name. Wire colours are cosmetic.

**Use the ESP32 DevKit V1 part.** Other ESP32 boards label their pins differently (for example `5V` instead of `VIN`).

## Power rails

| ESP32 pin | Voltage | Used by |
|---|---|---|
| VIN | 5 V | HC-SR04, relay coil |
| 3V3 | 3.3 V | OLED |
| GND | 0 V | Every component (common return) |

## HC-SR04 (4 wires)

| Sensor pin | ESP32 pin | Role |
|---|---|---|
| VCC | VIN | 5 V supply |
| GND | GND | Ground |
| TRIG | D5 | 10 µs trigger pulse from the ESP32 |
| ECHO | D18 | HIGH for the echo round-trip time |

Distance = echo time × 0.0343 cm/µs ÷ 2. The ÷2 is because the sound travels out and back.

## Relay module (3 wires)

| Relay pin | ESP32 pin |
|---|---|
| VCC | VIN |
| GND | GND |
| IN | D26 |

NC, COM and NO are left unconnected in the simulation. On a real pump, COM and NO go in series with the pump supply.

## Pump LED (green)

`D27` → resistor 1 (pin 1) → resistor 1 (pin 2) → LED **anode (A)** → LED **cathode (C)** → `GND`

## Fault LED (red)

`D25` → resistor 2 (pin 1) → resistor 2 (pin 2) → LED **anode (A)** → LED **cathode (C)** → `GND`

Both resistors are 220 Ω. Current is about (3.3 − 2.1) ÷ 220 ≈ 5.5 mA for a green LED.

## Reset pushbutton (2 wires)

| Button pin | ESP32 pin |
|---|---|
| 1.l | D13 |
| 2.l | GND |

The two legs on the same side are shorted internally, so one leg per side is enough. The internal pull-up holds D13 HIGH, and pressing the button pulls it LOW.

## Float switch (slide switch, 2 wires)

| Switch pin | ESP32 pin |
|---|---|
| 2 (centre) | D33 |
| 3 | GND |
| 1 | unconnected |

Lever on the pin 3 side reads LOW, which the code treats as **tank full**.

## Source switch (slide switch, 2 wires)

| Switch pin | ESP32 pin |
|---|---|
| 2 (centre) | D32 |
| 1 | GND |
| 3 | unconnected |

Lever on the pin 1 side reads LOW, which the code treats as **source water present**. This is wired opposite to the float so the default start position is "source OK".

If a lever behaves backwards, flip it.

## OLED (4 wires)

| OLED pin | ESP32 pin |
|---|---|
| GND | GND |
| VCC | 3V3 |
| SCL | D22 |
| SDA | D21 |

I2C address is `0x3C`.

## Wire count check

4 (sensor) + 3 (relay) + 3 (pump LED chain) + 3 (fault LED chain) + 2 (button) + 2 + 2 (switches) + 4 (OLED) = **23 wires**.
