# VCU Node Specification v2.0
# Board: STM32 Nucleo-H743ZI2

---

## Overview

Mock VCU node running on a Nucleo-H743ZI2 — the same STM32 used on the real vehicle VCU. The node reads dual simulated pedal inputs, applies a pedal plausibility check, maps the driver request through selectable power maps, enforces the BMS power limit, and drives a DC motor as a physical output. Map mode is commanded by the Dashboard over CAN. All state and sensor data is broadcast over CAN using the protocol defined in `spec-can-protocol.md`.

---

## Hardware

| Component | Purpose |
|-----------|---------|
| Nucleo-H743ZI2 | Main MCU |
| SN65HVD230 CAN transceiver breakout | Native CAN bus interface |
| L298N dual H-bridge motor driver module | Motor PWM drive |
| TT DC gearbox motor (3–6 V, 1:48, ~200 RPM at 6 V) | Physical output — speed reflects power request |
| KY-003 hall effect sensor module (A3144) + 4×2 mm disc magnets | Simulated wheel speed feedback |
| 2× 10 kΩ potentiometer | Dual pedal simulation |
| 1× 120 Ω resistor | CAN bus termination (if VCU is at one end) |
| Breadboard, wires, USB power | — |

**Onboard resources used:**
- B1 (PC13): state machine button
- LD1 green (PB0): READY indicator
- LD2 yellow (PE1): map mode indicator
- LD3 red (PB14): ERROR indicator

---

## Pin Assignment

| Pin | Peripheral | Function |
|-----|-----------|---------|
| PD0 | FDCAN1_RX (AF9) | SN65HVD230 RXD |
| PD1 | FDCAN1_TX (AF9) | SN65HVD230 TXD |
| PA0 | ADC1_INP16 | Pedal 1 potentiometer |
| PA3 | ADC1_INP15 | Pedal 2 potentiometer |
| PA6 | TIM3_CH1 (AF2) | Motor PWM output → L298N ENA |
| PB10 | GPIO output | L298N IN1 (motor direction) |
| PB11 | GPIO output | L298N IN2 (motor direction) |
| PC7 | GPIO input / EXTI7 | Hall effect sensor pulse input (5 V from module — FT pin) |
| PC13 | GPIO input (pull-up) | Onboard B1 — state machine button |
| PB0 | GPIO output | LD1 green — READY state |
| PE1 | GPIO output | LD2 yellow — map mode indicator |
| PB14 | GPIO output | LD3 red — ERROR state |

---

## Wiring Notes

**CAN transceiver (SN65HVD230):**
- VCC → 3.3 V, GND → GND
- TXD → PD1, RXD → PD0
- CANH / CANL → bus wires
- If the module breaks out Rs (pin 8), tie it to GND — otherwise the transceiver runs in slope-control or standby mode and will not work at 500 kbps
- Most SN65HVD230 modules already have a 120 Ω termination resistor on board (marked `121`). Keep it only on the two nodes at the physical ends of the bus; on a middle node, remove it. Only add an external 120 Ω if your module has none

**L298N motor driver (channel A):**
- Remove the jumper on ENA — with it fitted, ENA is tied HIGH and PWM has no effect
- Remove the 5 V regulator jumper (the onboard regulator needs ≥ 7 V on the 12 V terminal to work)
- 12 V terminal (VS) → Nucleo 5 V, 5 V terminal → Nucleo 5 V, GND → GND (common with Nucleo)
- ENA → PA6 (PWM)
- IN1 → PB10, IN2 → PB11 (direction — set IN1=HIGH, IN2=LOW for forward-only; both LOW = coast)
- Motor terminals → OUT1 and OUT2
- 3.3 V logic from the Nucleo is above the L298N input threshold (2.3 V) — no level shifter needed
- The L298N drops ~2 V, so from a 5 V supply the motor sees ~3 V and runs at roughly half speed. That is enough for this task; for full speed, feed VS from a separate 7–9 V supply instead (keep GND common, and then the regulator jumper may stay fitted — but do not also connect its 5 V terminal to the Nucleo)
- USB can supply ~500 mA in total; a stalled TT motor draws ~250 mA, so do not hold the wheel while the Nucleo is USB-powered

**Hall effect sensor (KY-003, A3144):**
- VCC → 5 V (the A3144 needs ≥ 4.5 V), GND → GND
- OUT → PC7 (active LOW pulse per magnet pass)
- The module has its own pull-up to VCC, so OUT idles at 5 V — PC7 is 5 V tolerant (FT) on the H743, check the datasheet pin table before moving it to another pin. No internal pull-up needed
- The A3144 is unipolar: it only switches on the south pole facing its printed side. If you get no pulses, flip the magnet
- Glue 4×2 mm disc magnets on the TT motor's wheel hub or a disc on the output shaft (see Feature 6 for how many)

**Potentiometers (dual pedal):**
- Each pot: one end to 3.3 V, other end to GND, wiper to ADC pin
- PA0 → Pedal 1, PA3 → Pedal 2

---

## CubeMX Configuration Hints

| Peripheral | Setting |
|-----------|---------|
| FDCAN1 | Frame format: Classic CAN (not CAN FD); configure for 500 kbps with the H743 PLL clock; enable Tx FIFO and Rx FIFO0; enable FDCAN1_IT0 interrupt |
| ADC1 | Scan mode; channels INP16 (PA0) and INP15 (PA3); software trigger; 16-bit resolution |
| TIM3 CH1 | PWM Generation CH1; set period for ~2 kHz; auto-reload preload enabled. The L298N is a slow bipolar driver — at 20 kHz it loses most of the drive voltage in switching. 1–5 kHz works well; the motor will whine audibly, which is expected |
| TIM4 | Optional: input capture on CH1 for hall pulse timing (alternative to EXTI counter) |
| EXTI7 (PC7) | Falling edge trigger; enable interrupt |
| SYS | Timebase: TIM6 |

**H743 FDCAN note:** The H743 uses the FDCAN peripheral, not bxCAN. The HAL API is `HAL_FDCAN_*` instead of `HAL_CAN_*`. Configure it in Classic CAN mode — the bus is 100 % compatible with the F446RE's bxCAN at 500 kbps, but the code is different. Do not copy bxCAN examples directly.

---

## Feature 1: Sensor Reading

**Cycle: every 50 ms**

| Sensor | Input | Conversion | Result |
|--------|-------|-----------|--------|
| Pedal 1 | PA0 ADC (0–65535, 16-bit) | `pedal1_pct = adc_raw × (100.0f / 65535.0f)` | float, % |
| Pedal 2 | PA3 ADC | same as pedal 1 | float, % |
| Wheel speed | pulse counter | see Feature 6 | uint16, RPM |

---

## Feature 2: Pedal Plausibility Check

**Evaluated every 50 ms, after sensor read.**

```
delta_pct = |pedal1_pct - pedal2_pct|

if (delta_pct > 10.0f):
    set vcu_faults bit 1 (PEDAL_IMPLAUSIBILITY)
    gas_request = 0
else:
    clear vcu_faults bit 1
    gas_request = (pedal1_pct + pedal2_pct) / 2.0f
```

If implausibility persists for more than **500 ms** (continuous), force state → ERROR.
Implausibility alone (< 500 ms) zeroes the gas request but does not immediately enter ERROR.

---

## Feature 3: Power Maps

**Map mode is set by `requested_map` from DASH_STATUS (0x300). VCU does not have a local map button.**

All maps operate on `gas_frac = gas_request / 100.0f` (0.0–1.0) and produce `mapped_frac` (0.0–1.0):

| Mode | Formula | Shape |
|------|---------|-------|
| ECO (0) | `mapped_frac = gas_frac²` | Quadratic — requires high pedal for full power, energy-conservative |
| NORMAL (1) | `mapped_frac = gas_frac` | Linear — 1:1 pedal to power |
| SPORT (2) | `mapped_frac = √gas_frac` | Square root — aggressive low-end response |

Example at 50 % pedal:
- ECO: 25 % power
- NORMAL: 50 % power
- SPORT: 70.7 % power

`desired_power_W = mapped_frac × MAX_POWER_W` where `MAX_POWER_W = 1000` (constant).

---

## Feature 4: Power Limiter

```
final_power_W = MIN(desired_power_W, bms_power_limit_W)
```

`bms_power_limit_W` is extracted from the last received BMS_STATUS (0x100) frame.
If no BMS_STATUS has been received yet, treat `bms_power_limit_W = 0` (safe default).

`final_power_W` is what gets sent as `power_request` in VCU_STATUS and drives the motor.

---

## Feature 5: Motor Output

**PWM duty cycle proportional to final power, updated every 50 ms.**

```
duty_pct = (final_power_W / (float)MAX_POWER_W) × 100.0f
TIM3->CCR1 = (uint32_t)(duty_pct / 100.0f × TIM3->ARR)
```

| VCU state | IN1 / IN2 | Duty cycle |
|-----------|-----------|------------|
| IDLE | LOW / LOW (coast) | 0 |
| READY | HIGH / LOW (forward) | proportional to final_power_W |
| ERROR | LOW / LOW (coast) | 0 |

Direction is fixed forward whenever the motor is driven: IN1=HIGH, IN2=LOW.
On entering IDLE or ERROR, set IN1 and IN2 LOW and the duty cycle to 0 immediately — do not wait for the next 50 ms tick.

---

## Feature 6: Wheel Speed Measurement

- Enable EXTI interrupt on PC7, falling edge (each magnet pass triggers one pulse)
- In the ISR: increment `hall_pulse_count`
- Every 500 ms (in the main task scheduler):
  ```
  rpm = hall_pulse_count × 120   // assuming 1 magnet: count/0.5s × 60s/min
  hall_pulse_count = 0
  ```
- `wheel_speed_rpm` is sent in VCU_SENSORS (0x201)
- Adjust the multiplier if using more than one magnet on the shaft
- With one magnet the TT motor (~100 RPM at 3 V) gives fewer than 1 pulse per 500 ms window, so the reading jumps between 0 and 120 RPM. Use 4 magnets spaced 90° apart, all with the south pole facing the sensor, and a multiplier of 30 (`rpm = hall_pulse_count × 30`)

---

## Feature 7: State Machine

```
                [button + bms_state==READY]
IDLE ──────────────────────────────────────► READY
 ▲                                              │
 │  [button press]         [any fault / BMS ERR]│
 └─────────── ERROR ◄───────────────────────────┘
```

| State | Motor | gas_request | power_request | LEDs |
|-------|-------|-------------|--------------|------|
| IDLE | stopped | 0 | 0 | none lit |
| READY | driven by final_power_W | from pedals | final_power_W | LD1 green ON |
| ERROR | stopped | 0 | 0 | LD3 red blinking (5 Hz) |

**Transition rules:**
- IDLE → READY: button press, **and** `bms_state == READY` (from last received 0x100 frame). If BMS is not READY, button press is ignored.
- READY → ERROR: any of the following:
  - `vcu_faults` bit set that persists > 500 ms (for PEDAL_IMPLAUSIBILITY)
  - `bms_state == ERROR` received on 0x100 → set `vcu_faults` bit 3 (BMS_ERROR)
  - BMS watchdog expired (bit 2 of vcu_faults set)
- ERROR → IDLE: button press; clear all `vcu_faults` bits

**Map mode indicator (LD2 yellow):**
- ECO: 1 slow blink per second
- NORMAL: solid ON
- SPORT: rapid double-blink (two short pulses per second)

**Button debounce:** 20 ms stable LOW before registering a press (same as BMS).

---

## Feature 8: BMS Watchdog

- **Monitored frame:** `0x100 BMS_STATUS`
- **Timeout:** 300 ms (3× BMS transmit period)
- **Active in all states** (VCU must always know if BMS is alive)
- **Mechanism:** `last_bms_rx_tick` updated on every received 0x100; checked every 50 ms
- **On timeout:** set `vcu_faults` bit 2 (BMS_TIMEOUT), force → ERROR, motor stopped
- **Recovery:** button press from ERROR clears the fault; watchdog rearms immediately

---

## Feature 9: CAN Communication

**TX — VCU_STATUS (0x200) at 20 Hz:**

| Byte | Value |
|------|-------|
| 0 | `vcu_state` (0/1/2) |
| 1 | `map_mode` (0/1/2) |
| 2 | `vcu_faults` |
| 3 | `0x00` |
| 4 | `(uint16)(gas_request × 10.0f) >> 8` |
| 5 | `(uint16)(gas_request × 10.0f) & 0xFF` |
| 6 | `final_power_W >> 8` |
| 7 | `final_power_W & 0xFF` |

**`vcu_faults` bits:**

| Bit | Name | Set by |
|-----|------|--------|
| 0 | reserved, always 0 | — |
| 1 | PEDAL_IMPLAUSIBILITY | Feature 2 |
| 2 | BMS_TIMEOUT | Feature 8 |
| 3 | BMS_ERROR | Feature 7 |
| 4–7 | reserved, always 0 | — |

**TX — VCU_SENSORS (0x201) at 20 Hz:**

| Byte | Value |
|------|-------|
| 0 | `(uint16)(pedal1_pct × 10.0f) >> 8` |
| 1 | `(uint16)(pedal1_pct × 10.0f) & 0xFF` |
| 2 | `(uint16)(pedal2_pct × 10.0f) >> 8` |
| 3 | `(uint16)(pedal2_pct × 10.0f) & 0xFF` |
| 4 | `wheel_speed_rpm >> 8` |
| 5 | `wheel_speed_rpm & 0xFF` |
| 6–7 | `0x00` |

**RX — BMS_STATUS (0x100):**
- Reset BMS watchdog timer
- Extract `bms_state` from byte 0
- Extract `power_limit_W` from bytes 4–5: `(data[4] << 8) | data[5]`

**RX — DASH_STATUS (0x300):**
- Extract `requested_map` from byte 0
- Update `map_mode` immediately on receipt

**FDCAN filter setup:** configure to pass IDs 0x100 and 0x300; reject all others.

---

## Timing Summary

| Task | Period | Notes |
|------|--------|-------|
| ADC read (dual pedal) | 50 ms | triggers DMA or polling both channels |
| Plausibility check | 50 ms | immediately after sensor read |
| Power map + limiter | 50 ms | after plausibility check |
| Motor PWM update | 50 ms | after limiter |
| Watchdog check | 50 ms | — |
| CAN TX (both frames) | 50 ms | aligned to same tick |
| Wheel speed calculation | 500 ms | flush pulse counter |
| Button poll + debounce | 20 ms | — |

---

## CAN Messages Produced

| ID | Name | Hz | Ref |
|----|------|----|-----|
| 0x200 | VCU_STATUS | 20 | spec-can-protocol.md |
| 0x201 | VCU_SENSORS | 20 | spec-can-protocol.md |

## CAN Messages Consumed

| ID | Name | Source | Action |
|----|------|--------|--------|
| 0x100 | BMS_STATUS | BMS | reset watchdog; extract bms_state, power_limit |
| 0x300 | DASH_STATUS | Dashboard | extract requested_map → update map_mode |
