# Hardware Parts List
# FS Team Intro Task v2.0

Nucleo boards (F446RE, H743ZI2, F767ZI) not included — already owned.

---

## BMS Master Team (Nucleo-F446RE)

| Part | Qty | Purpose |
|------|-----|---------|
| MCP2515 CAN module (SPI, TJA1050 transceiver) | 1 | CAN bus interface over SPI |
| INA219 I2C current sensor module | 1 | Simulated pack current measurement |
| 2-channel relay module | 1 | AIR+ and AIR− simulation |
| NTC thermistor 10 kΩ (MF52, B=3950) | 1 | Simulated pack temperature (replaces pot) |
| 10 kΩ linear potentiometer (WH148) | 2 | Pack voltage simulation, INA219 current control |
| 6x6 tactile push button | 1 | State machine input |

---

## VCU Team (Nucleo-H743ZI2)

| Part | Qty | Purpose |
|------|-----|---------|
| SN65HVD230 CAN transceiver breakout | 1 | Native CAN bus interface |
| L298N dual H-bridge motor driver module | 1 | DC motor PWM drive |
| TT DC gearbox motor 3–6 V, 200 RPM, 1:48 | 1 | Physical output — speed reflects power request |
| KY-003 hall effect sensor module | 1 | Simulated wheel speed feedback |
| 4×2 mm disc magnet | 4 | 4 spaced 90° on the motor output, south pole facing the hall sensor |
| 10 kΩ linear potentiometer (WH148) | 2 | Dual pedal simulation |

---

## Dashboard Team (Nucleo-F767ZI)

| Part | Qty | Purpose |
|------|-----|---------|
| MCP2515 CAN module (SPI, TJA1050 transceiver) | 1 | CAN bus interface over SPI |
| SSD1306 OLED 128×64 I2C | 1 | Main system display |
| 5 mm LED | 1 | RTD indicator on READY transition |
| 330 Ω resistor | 1 | LED current limit — from resistor kit |
| KY-040 rotary encoder with push button | 1 | Map selection input |

---

## Shared / Infrastructure

| Part | Qty | Purpose |
|------|-----|---------|
| USB logic analyzer, 8-channel | 1 | CAN and I2C debugging — shared across all teams |
| CANable 2.0 USB-CAN adapter (SLCAN) | 1 | App team CAN bus connection |
| Large breadboard (830 tie points) | 3 | One per embedded team |
| Jumper wire set M-M (65 pcs) | 1 | Breadboard internal connections |
| Jumper wire set M-F (40 pcs) | 3 | One per embedded team, Nucleo header wiring |
| Resistor kit (through-hole, 400 pcs) | 1 | Pull-ups, voltage dividers, termination |
| 120 Ω resistor | 4 | CAN bus termination (2 active + 2 spare) — from resistor kit |

**SN65HVD230 note:** pin 8 (Rs) selects slope control / standby. Tie it to GND for high-speed mode, otherwise the transceiver will not drive the bus at 500 kbit/s.

**L298N note:** the driver drops ~2 V, so power the motor side from a supply above 5 V if the TT motor should reach full speed.

Multi-packs (5× CAN transceiver, 5× hall sensor, 10× NTC, 4× motor, 50× magnet) leave spares beyond the quantities above.

---

## Summary

| Category | Items |
|----------|-------|
| CAN interfaces | 1× SN65HVD230 (VCU), 2× MCP2515 module (BMS, Dashboard) |
| Displays | 1× SSD1306 OLED (Dashboard) |
| Sensors | 1× INA219, 1× NTC thermistor, 1× hall effect (+ magnets) |
| Actuators | 1× relay module, 1× L298N, 1× TT gearbox motor, 1× RTD LED |
| Inputs | 4× potentiometer, 1× push button, 1× rotary encoder |
| Tools / shared | 1× logic analyzer, 1× CANable 2.0, 3× breadboard, wires, resistors |
