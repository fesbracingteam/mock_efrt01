# BMS Master Node Specification v2.1
# Board: STM32 Nucleo-F446RE

---

## Overview

Mock BMS Master node running on a Nucleo-F446RE — the same STM32 used on the real vehicle BMS. The node simulates an accumulator pack, manages pack safety via Accumulator Isolation Relays (AIRs), enforces power limits, and broadcasts pack state over CAN. The node has no display: its state is shown by LD2, and its values are visible on the Dashboard and on the CAN bus. It communicates with the VCU over a shared CAN bus using the protocol defined in `spec-can-protocol.md`.

---

## Hardware

| Component | Purpose |
|-----------|---------|
| Nucleo-F446RE | Main MCU |
| MCP2515 CAN module (SPI, with TJA1050 transceiver) | CAN bus interface |
| INA219 I2C current sensor module | Simulated pack current measurement |
| 2-channel relay module | AIR+ and AIR− simulation |
| 1× NTC thermistor (10 kΩ, B = 3950, MF52) + 10 kΩ pull-up | Simulated pack temperature |
| 2× 10 kΩ potentiometer | Pack voltage simulation, INA219 current control |
| 1× 100 Ω resistor | Series resistor in the INA219 current circuit |
| 1× push button | State machine input |
| 1× 120 Ω resistor | CAN bus termination (if BMS is at one end and the module has none) |
| Breadboard, wires, USB power | — |

---

## Pin Assignment

| Pin | Peripheral | Function |
|-----|-----------|---------|
| PB13 | SPI2_SCK (AF5) | MCP2515 SCK |
| PB14 | SPI2_MISO (AF5) | MCP2515 SO |
| PB15 | SPI2_MOSI (AF5) | MCP2515 SI |
| PB12 | GPIO output | MCP2515 CS (software chip select, idle high) |
| PB1 | GPIO input (pull-up) | MCP2515 INT (active low) |
| PB6 | I2C1_SCL (AF4) | INA219 |
| PB7 | I2C1_SDA (AF4) | INA219 |
| PA0 | ADC1_IN0 | Pack voltage potentiometer |
| PA4 | ADC1_IN4 | NTC thermistor voltage divider |
| PC0 | GPIO output | Relay channel 1 — AIR+ |
| PC1 | GPIO output | Relay channel 2 — AIR− |
| PC13 | GPIO input (pull-up) | Onboard B1 USER button |
| PA5 | GPIO output | Onboard LD2 LED (state indicator) |

**I2C address:**
- INA219: `0x40` (A0=GND, A1=GND)

---

## Wiring Notes

**CAN controller (MCP2515 module):**
- VCC → 5 V (the TJA1050 transceiver needs 5 V), GND → GND
- SCK → PB13, SI (MOSI) → PB15, SO (MISO) → PB14, CS → PB12, INT → PB1
- CANH / CANL → bus wires
- Most MCP2515 modules drive SO with 5 V logic. Use a module with 3.3 V logic, or level-shift / divide the SO line before it reaches PB14
- Check the crystal fitted to the module (8 MHz or 16 MHz, printed on the can). The CAN bit timing depends on it
- Most MCP2515 modules have a 120 Ω termination jumper. Keep it only on the two nodes at the physical ends of the bus; on a middle node, remove it. Only add an external 120 Ω if your module has none
- All nodes on the bus must share a common GND

**INA219 current simulation:**
- Wire a series circuit from the 3.3 V pin: `3.3 V → 100 Ω fixed resistor → potentiometer (0–10 kΩ, used as a variable resistor) → INA219 VIN+ → (onboard shunt) → INA219 VIN− → GND`
- Turning the potentiometer varies the current through the onboard shunt (≈0.3–32 mA range)
- In software, apply a scale factor to map this to a simulated 0–50 A pack current
- VIN+ / VIN− are the measurement terminals. The INA219 module's own power and data pins (VCC → 3.3 V, GND, SCL → PB6, SDA → PB7) are separate connections

**NTC thermistor:**
- Wire as a voltage divider: `3.3 V → 10 kΩ pull-up → PA4 → NTC → GND`
- Use a lookup table or simplified Steinhart-Hart equation to convert ADC reading to °C
- For the B-parameter equation use R₀ = 10 kΩ at T₀ = 25 °C (298.15 K) and B = 3950: `1/T = 1/T₀ + ln(R/R₀)/B`

**Pack voltage potentiometer:**
- Wire as a voltage divider: potentiometer outer pins to 3.3 V and GND, wiper → PA0
- Map ADC range (0–4095) to 0–60 V in software

**Relay module:**
- Most 2-channel relay modules have active-HIGH or active-LOW IN pins with onboard transistor drivers — check your module datasheet
- AIR+ relay: PC0 → IN1 of relay module
- AIR− relay: PC1 → IN2 of relay module
- Both relays share the module's VCC/GND
- The relays must be open (inactive) at power-up and during reset

---

## CubeMX Configuration Hints

| Peripheral | Setting |
|-----------|---------|
| RCC | HSE: Bypass Clock Source (8 MHz from ST-LINK); HCLK 180 MHz; APB1 prescaler /4 (APB1 = 45 MHz) |
| SPI2 | Full-duplex master, 8-bit, MSB first, mode 0 (CPOL low, CPHA 1 edge), software NSS, baud rate ≤ 10 Mbit/s (prescaler 8 gives ≈5.6 Mbit/s) |
| I2C1 | Standard mode 100 kHz |
| ADC1 | Scan mode, 2 channels (IN0, IN4); software trigger; 12-bit resolution |
| SYS | Timebase: TIM6 (free up SysTick for HAL) |
| GPIO | PC0, PC1: output push-pull, initial level = relay inactive; PB12: output push-pull, initial level high; PB1: input pull-up; PC13: input pull-up |

---

## Feature 1: Sensor Reading

**Cycle: every 50 ms**

| Sensor | Input | Conversion | Result |
|--------|-------|-----------|--------|
| Pack voltage | PA0 ADC (0–4095) | `voltage_V = adc_raw × (60.0f / 4095.0f)` | float, V |
| Pack current | INA219 I2C | Read raw current register; multiply by `CURRENT_SCALE` constant | float, A |
| Pack temperature | PA4 ADC + NTC | Voltage divider → resistance → lookup table or B-parameter equation → °C | float, °C |

`CURRENT_SCALE` converts the small measured current (mA range) to a simulated pack current (0–50 A range). Set it so that the pot sweeps the full simulation range and the low-resistance end of the travel exceeds 50 A, so that the OVERCURRENT fault can be triggered on the bench.

If the thermistor reading is at either ADC rail (0 or 4095, i.e. sensor shorted or disconnected), the temperature is invalid and must be treated as an OVERTEMPERATURE fault.

---

## Feature 2: Fault Detection

**Evaluated every 50 ms immediately after sensor reading.**

Any breach sets the corresponding bit in `bms_faults` and triggers a transition to ERROR if the node is in READY state.

| Fault bit | Condition |
|-----------|-----------|
| OVERVOLTAGE (bit 0) | `pack_voltage > 55.0 V` |
| UNDERVOLTAGE (bit 1) | `pack_voltage < 10.0 V` |
| OVERTEMPERATURE (bit 2) | `pack_temp > 60.0 °C`, or temperature reading invalid |
| OVERCURRENT (bit 3) | `pack_current > 50.0 A` |
| VCU_TIMEOUT (bit 4) | Watchdog timer expired (see Feature 6) |
| SOC_CRITICAL (bit 5) | `soc < 5.0 %` — also force ERROR |

- In **IDLE**, fault conditions are re-evaluated every 50 ms. While any fault condition is active, IDLE → READY is blocked
- In **READY**, a fault latches its bit and forces ERROR
- In **ERROR**, fault bits stay latched

Fault bits are cleared on button press from ERROR → IDLE, regardless of current sensor values.

---

## Feature 3: Battery Simulation (SoC)

**Simulated pack capacity: defined as `PACK_CAPACITY_WH` (suggested: 5.0 Wh — keeps drain observable in minutes during testing)**

- **Initialisation:** `soc = 80.0 %`
- **READY state drain (every 100 ms tick):**
  ```
  pack_power_W = pack_voltage_V × pack_current_A
  Δsoc = (pack_power_W × 0.1f) / (PACK_CAPACITY_WH × 3600.0f) × 100.0f
  soc -= Δsoc
  ```
- **IDLE state charge (every 100 ms tick):** `soc += 0.05f` (0.5 %/s, simulates slow charging)
- **ERROR state:** `soc` is frozen
- **Clamp:** `soc` never below `0.0` or above `100.0`
- **At `soc < 5.0 %`:** SOC_CRITICAL fault is raised (Feature 2), which forces state → ERROR

---

## Feature 4: Power Limiting

**Recalculated every 100 ms, output in every BMS_STATUS frame.**

```
energy_remaining_J = (soc / 100.0f) × PACK_CAPACITY_WH × 3600.0f
power_limit_W = energy_remaining_J / MIN_DISCHARGE_TIME_S
power_limit_W = MIN(power_limit_W, MAX_POWER_W)
```

Suggested constants:
- `MIN_DISCHARGE_TIME_S` = 30 — keeps limit proportional to remaining energy
- `MAX_POWER_W` = 1000 — absolute ceiling regardless of SoC

When BMS is in ERROR: `power_limit_W = 0`.

---

## Feature 5: State Machine

```
          [button press, no faults]
IDLE ─────────────────────────────► READY
 ▲                                     │
 │  [button press]         [any fault] │
 └──────── ERROR ◄────────────────────-┘
```

| State | AIRs | SoC | LED | Behaviour |
|-------|------|-----|-----|-----------|
| IDLE | open | charging | slow blink (1 Hz) | accepts button → READY if no faults |
| READY | closed | draining | solid ON | enters ERROR immediately on any fault |
| ERROR | open | frozen | fast blink (5 Hz) | accepts button → IDLE, clears fault flags |

**Relay output:**
- AIRs close on entering READY (both relays driven to their active level)
- AIRs open on entering IDLE or ERROR (both relays driven to their inactive level)
- Active level depends on your relay module (active-HIGH or active-LOW)

**Button debounce:** require stable low for at least 20 ms before registering a press. One press produces one event, and the button must be released before the next press counts.

---

## Feature 6: CAN Watchdog

- **Active only in READY state**
- **Monitored frame:** `0x200 VCU_STATUS`
- **Timeout:** 150 ms (3× VCU transmit period)
- **Mechanism:** store `last_vcu_rx_tick = HAL_GetTick()` on every received 0x200 frame; each 50 ms task checks `HAL_GetTick() - last_vcu_rx_tick > 150`
- **On timeout:** set `bms_faults` bit 4 (VCU_TIMEOUT), force → ERROR, open AIRs
- **Recovery:** button press from ERROR resets `last_vcu_rx_tick`; watchdog rearms when READY is re-entered

---

## Feature 7: CAN Communication

**Controller:** MCP2515 on SPI2, 500 kbit/s, standard 11-bit IDs. Derive the bit timing registers from the module's crystal frequency (aim for a sample point of about 75 %). The MCP2515 is configured over SPI: reset, set the bit timing in configuration mode, set the receive masks/filters, then switch to normal mode.

**TX — BMS_STATUS (0x100) at 10 Hz:**

| Byte | Value |
|------|-------|
| 0 | `bms_state` (0/1/2 = IDLE/READY/ERROR) |
| 1 | `air_state` (0=open, 1=closed) |
| 2 | `(uint16)soc_raw >> 8` |
| 3 | `(uint16)soc_raw & 0xFF` |
| 4 | `power_limit_W >> 8` |
| 5 | `power_limit_W & 0xFF` |
| 6 | `(uint8)(pack_temp + 40.0f)` |
| 7 | `bms_faults` |

`soc_raw = (uint16)(soc × 10.0f)` — encodes to 0.1 % units as per protocol.

**TX — BMS_MEASUREMENTS (0x101) at 10 Hz:**

| Byte | Value |
|------|-------|
| 0 | `(uint16)(pack_voltage × 10.0f) >> 8` |
| 1 | `(uint16)(pack_voltage × 10.0f) & 0xFF` |
| 2 | `(uint16)(pack_current × 10.0f) >> 8` |
| 3 | `(uint16)(pack_current × 10.0f) & 0xFF` |
| 4 | `(uint16)pack_power_W >> 8` |
| 5 | `(uint16)pack_power_W & 0xFF` |
| 6–7 | `0x00` |

Clamp every value to the range of its field before casting, so a negative or out-of-range value can never wrap.

**RX — VCU_STATUS (0x200):**
- Reset watchdog timer on receipt
- Extract `power_request_W` from bytes 6–7: `(data[6] << 8) | data[7]`
- Store it; it is not used in the battery drain calculation (Feature 3 uses the measured power)

**CAN filter setup:** configure the MCP2515 masks and filters to pass ID 0x200 only; reject all others. Set every filter, not just the first, so unused filters do not accept ID 0.

---

## Timing Summary

| Task | Period | Notes |
|------|--------|-------|
| Sensor read (ADC + INA219) | 50 ms | feeds fault detection |
| Fault detection | 50 ms | immediately after sensor read |
| Battery simulation | 100 ms | drain / charge tick |
| Power limit recalculation | 100 ms | — |
| CAN TX (both frames) | 100 ms | aligned to same tick |
| Watchdog check | 50 ms | checked in sensor task |
| Button poll | 20 ms | for debounce |
| LED blink | 500 ms toggle (IDLE) / 100 ms toggle (ERROR) | own timestamp |
| CAN RX poll | every main-loop pass | service the MCP2515 when INT is low |

Use `HAL_GetTick()` and timestamp comparisons for all task scheduling — no blocking delays.

---

## CAN Messages Produced

| ID | Name | Hz | Ref |
|----|------|----|-----|
| 0x100 | BMS_STATUS | 10 | spec-can-protocol.md |
| 0x101 | BMS_MEASUREMENTS | 10 | spec-can-protocol.md |

## CAN Messages Consumed

| ID | Name | Source | Action |
|----|------|--------|--------|
| 0x200 | VCU_STATUS | VCU | reset watchdog; extract power_request |