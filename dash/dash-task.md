# Dashboard Node Specification v2.1
# Board: STM32 Nucleo-F767ZI

---

## Overview

Dashboard node running on a Nucleo-F767ZI. It is a pure receiver and display node — it listens to all CAN traffic, visualises the full system state on an OLED display, lights the RTD (Ready-to-Drive) LED on VCU state transitions, and sends map selection commands back to the VCU via CAN. The Dashboard team must understand the entire protocol to build this node; it is the integration point for the system.

**Cross-team dependency:** The VCU has no local map button. `requested_map` in DASH_STATUS (0x300) is the only input the VCU accepts for map changes. The Dashboard must be transmitting correctly before the VCU team can demo map switching.

---

## Hardware

| Component | Purpose |
|-----------|---------|
| Nucleo-F767ZI | Main MCU |
| MCP2515 CAN module (SPI, with TJA1050 transceiver) | CAN bus interface |
| SSD1306 OLED 128×64 (I2C) | Main system display |
| 1× 5 mm LED + 1× 330 Ω resistor | RTD indicator on READY transition |
| KY-040 rotary encoder with push button | Map selection input |
| 1× 120 Ω resistor | CAN bus termination (if Dashboard is at one end and the module has none) |
| Breadboard, wires, USB power | — |

**Onboard resources used:**
- B1 (PC13): spare / reserved for future use
- LD1 green (PB0): BMS READY indicator
- LD2 blue (PB7): VCU READY indicator

---

## Pin Assignment

| Pin | Peripheral | Function |
|-----|-----------|---------|
| PC10 | SPI3_SCK (AF6) | MCP2515 SCK |
| PC11 | SPI3_MISO (AF6) | MCP2515 SO |
| PC12 | SPI3_MOSI (AF6) | MCP2515 SI |
| PD14 | GPIO output | MCP2515 CS (software chip select, idle high) |
| PD15 | GPIO input (pull-up) | MCP2515 INT (active low) |
| PF1 | I2C2_SCL (AF4) | OLED clock (CN9 pin 19, labelled D69) |
| PF0 | I2C2_SDA (AF4) | OLED data (CN9 pin 21, labelled D68) |
| PB10 | GPIO output | RTD LED (active HIGH) |
| PC0 | GPIO input / EXTI0 | Rotary encoder CLK (A) |
| PC3 | GPIO input / EXTI3 | Rotary encoder DT (B) |
| PC2 | GPIO input (pull-up) | Rotary encoder SW (push) |
| PC13 | GPIO input (pull-up) | Onboard B1 (spare) |
| PB0 | GPIO output | LD1 green — BMS READY |
| PB7 | GPIO output | LD2 blue — VCU READY |

**I2C address:**
- SSD1306: `0x3C`

> Verify pin availability in CubeMX before wiring — the .ioc pin view will highlight any conflicts with the board's default peripheral assignments.
>
> I2C1 is not used: PB7 (SDA of the PB6/PB7 pair) drives LD2.

---

## Wiring Notes

**CAN controller (MCP2515 module):**
- VCC → 5 V (the TJA1050 transceiver needs 5 V), GND → GND
- SCK → PC10, SI (MOSI) → PC12, SO (MISO) → PC11, CS → PD14, INT → PD15
- CANH / CANL → bus wires
- Most MCP2515 modules drive SO with 5 V logic. Use a module with 3.3 V logic, or level-shift / divide the SO line before it reaches PC11
- Check the crystal fitted to the module (8 MHz or 16 MHz, printed on the can). The CAN bit timing depends on it
- Most MCP2515 modules have a 120 Ω termination jumper. Keep it only on the two nodes at the physical ends of the bus; on a middle node, remove it. Only add an external 120 Ω if your module has none
- All nodes on the bus must share a common GND

**SSD1306 OLED display:**
- VCC → 3.3 V, GND → GND
- SCL → PF1, SDA → PF0
- The display is write-only over I2C — no extra control pins

**RTD LED:**
- PB10 → 330 Ω resistor → LED anode (long leg); LED cathode (short leg, flat side) → GND
- PB10 HIGH = LED on. The resistor limits the current to a few mA ((3.3 V − ~2 V) / 330 Ω ≈ 4 mA); never connect the LED without it
- If the LED stays dark, it is probably in backwards: turn it round

**Rotary encoder (KY-040):**
- VCC (+) → 3.3 V, GND → GND
- CLK (A) → PC0, DT (B) → PC3, SW → PC2
- CLK and DT have 10 kΩ pull-ups on the module; SW has none (empty footprint), so PC2 must use the internal pull-up (pressed = LOW)
- The module has no debounce filtering. Put a 10 nF capacitor from CLK to GND and from DT to GND, otherwise contact bounce causes double steps and wrong-direction steps

---

## CubeMX Configuration Hints

| Peripheral | Setting |
|-----------|---------|
| RCC | HSE: Bypass Clock Source (8 MHz from ST-LINK); HCLK 216 MHz; APB1 prescaler /4 (APB1 = 54 MHz) |
| SPI3 | Full-duplex master, 8-bit, MSB first, mode 0 (CPOL low, CPHA 1 edge), software NSS, baud rate ≤ 10 Mbit/s (prescaler 8 gives ≈6.75 Mbit/s); pins PC10 (SCK) / PC11 (MISO) / PC12 (MOSI) |
| I2C2 | Standard mode 100 kHz; pins PF0 (SDA) / PF1 (SCL) |
| EXTI0 (PC0) | Rising + falling edge; enable interrupt |
| EXTI3 (PC3) | Rising + falling edge; enable interrupt |
| GPIO | PD14: output push-pull, initial level high; PD15: input pull-up (optionally EXTI, falling edge) |
| SYS | Timebase: TIM6 |

**CAN note:** The MCP2515 is a standalone CAN controller driven over SPI. No CAN peripheral of the STM32 is used.

---

## Feature 1: CAN Receive and Data Model

The Dashboard maintains a local data model updated on every received CAN frame. Store a `last_rx_tick` timestamp alongside each message for watchdog tracking.

```
// Data model (global struct or variables)
uint8_t  bms_state, air_state, bms_faults
float    soc_pct, power_limit_w, pack_temp_c
float    pack_voltage_v, pack_current_a, pack_power_w

uint8_t  vcu_state, map_mode, vcu_faults
float    gas_request_pct, power_request_w
float    pedal1_pct, pedal2_pct
uint16_t wheel_speed_rpm

uint32_t last_bms_rx_tick    // HAL_GetTick() at last 0x100 receipt
uint32_t last_vcu_rx_tick    // HAL_GetTick() at last 0x200 receipt
bool     bms_data_valid      // set true after first 0x100 received
bool     vcu_data_valid      // set true after first 0x200 received
```

Parse each incoming frame as soon as it is read from the MCP2515 and update the relevant fields. All display and logic reads from this model, never directly from the CAN controller.

**CAN controller setup:** MCP2515 on SPI3, 500 kbit/s, standard 11-bit IDs. Derive the bit timing registers from the module's crystal frequency (aim for a sample point of about 75 %). The MCP2515 is configured over SPI: reset, set the bit timing in configuration mode, set the receive masks/filters, then switch to normal mode.

**CAN filter setup:** configure the MCP2515 masks and filters to pass IDs 0x100, 0x101, 0x200, 0x201; reject 0x300 (own transmissions) and all others. Set every filter, not just the first four, so unused filters do not accept ID 0.

---

## Feature 2: Loss-of-Signal Detection

**Checked every 100 ms.**

| Condition | Threshold | Display action |
|-----------|-----------|---------------|
| No 0x100 for > 500 ms | 500 ms | show "BMS TIMEOUT" banner (inverted text) on display; LD1 off |
| No 0x200 for > 500 ms | 500 ms | show "VCU TIMEOUT" banner (inverted text) on display; LD2 off |
| Not yet received any 0x100 | since boot | show "WAITING FOR BMS..." |
| Not yet received any 0x200 | since boot | show "WAITING FOR VCU..." |

No state transitions — Dashboard is observe-only. The banners replace the normal values in the affected section of the display.

---

## Feature 3: Rotary Encoder (Map Selection)

Use EXTI interrupts on PC0 (CLK) and PC3 (DT) to decode direction.

**Direction detection on rising edge of CLK:**
```
if rising edge on PC0:
    if PC3 == HIGH:
        direction = CLOCKWISE      // increment map
    else:
        direction = COUNTER_CW     // decrement map
```

**Map index:**
```
CLOCKWISE:     map_index = MIN(map_index + 1, 2)
COUNTER_CW:    map_index = MAX(map_index - 1, 0)
```

Map index → map name: 0=ECO, 1=NORMAL, 2=SPORT

**Encoder push button (PC2):** pressing the encoder resets map to NORMAL (index=1). Debounce for 20 ms.

The updated `map_index` is included in every DASH_STATUS (0x300) transmission. The VCU picks it up on the next received frame.

---

## Feature 4: RTD LED

The RTD (Ready-to-Drive) signal is the LED on PB10 lit continuously for 2 seconds when the VCU transitions into READY state.

```
// In the 50 ms task, after updating vcu_state from CAN:
if (vcu_state == READY && prev_vcu_state != READY):
    rtd_start_tick = HAL_GetTick()
    rtd_duration_ms = 2000
    HAL_GPIO_WritePin(RTD_LED_PORT, RTD_LED_PIN, GPIO_PIN_SET)
prev_vcu_state = vcu_state

// LED off check (same task):
if (HAL_GetTick() - rtd_start_tick >= rtd_duration_ms):
    HAL_GPIO_WritePin(RTD_LED_PORT, RTD_LED_PIN, GPIO_PIN_RESET)
```

Initialise PB10 LOW in CubeMX so the LED is off at boot.

Also flash the LED once for 200 ms when the VCU enters ERROR (same logic, `rtd_duration_ms = 200`).
Do not light it on BMS state changes — only VCU transitions trigger the RTD LED.

---

## Feature 5: OLED Display

**Library:** SSD1306 HAL I2C driver (available as a community STM32 HAL port — search `SSD1306 STM32 HAL GitHub`). Pick one with text and filled rectangle primitives.
**Update rate:** 5 Hz (every 200 ms).
**Resolution:** 128 × 64 px, monochrome. With a 6 × 8 px font that is 8 lines of 21 characters.

### Display Layout (128 × 64, 8 text lines)

```
┌─────────────────────┐
│BMS:READY  VCU:READY │  line 0  states
│SoC: 78.4%   T: 32C  │  line 1
│54.2V 12.4A  672W    │  line 2  pack measurements
│PWR:482W  LIM:500W   │  line 3  power request / BMS limit
│MAP: ECO NORMAL SPORT│  line 4  active map inverted
│SPD: 1240 RPM        │  line 5
│P1: 52%     P2: 51%  │  line 6  pedals
│FLT BMS:00  VCU:00   │  line 7  fault bytes in hex
└─────────────────────┘
```

A loss-of-signal banner (Feature 2) replaces the lines of the affected node: BMS → lines 1–2, VCU → lines 5–6. On line 3, show `---` in place of the missing node's value (`PWR` comes from the VCU, `LIM` from the BMS). The state on line 0 then shows `TMO`.

### Highlighting

The display has one colour, so highlight by drawing inverted text (lit background, dark characters).

| Element | Condition | Style |
|---------|-----------|-------|
| BMS / VCU state | IDLE, READY | normal |
| BMS / VCU state | ERROR / TIMEOUT | inverted |
| Active map | — | inverted |
| Inactive maps | — | normal |
| Fault bytes | == 0x00 | normal |
| Fault bytes | any bit set | inverted, show hex value |

### Update strategy

Most SSD1306 drivers draw into a 1 KB frame buffer in RAM and send the whole buffer to the display in one update call. At 100 kHz that transfer takes roughly 90 ms (1024 bytes × 9 clock cycles per byte), and with a blocking `HAL_I2C_Master_Transmit` the main loop stalls for that long. Only call the update when a displayed value has changed.

The MCP2515 has only two receive buffers, so a frame is lost if more than two arrive before they are read, and the bus carries well over a dozen frames in 90 ms. Do not leave the CAN controller unserviced while the screen updates: either read the frames inside the INT-pin interrupt, or make the display transfer non-blocking (DMA or interrupt-driven I2C) and keep servicing the MCP2515 while it runs. Keep the encoder in interrupts as well.

---

## Feature 6: CAN Transmit

**TX — DASH_STATUS (0x300) at 10 Hz:**

| Byte | Value |
|------|-------|
| 0 | `map_index` (0=ECO, 1=NORMAL, 2=SPORT) |
| 1 | `dash_state` (0=INIT until both `bms_data_valid` and `vcu_data_valid`; 1=ACTIVE) |
| 2–7 | `0x00` |

Transmit at 10 Hz regardless of whether `map_index` has changed — the VCU relies on this as a continuous signal, not a change event.

The frame is loaded into a free MCP2515 transmit buffer and sent with a request-to-send command. If all three buffers are busy, drop the frame; transmit must never block.

---

## Timing Summary

| Task | Period | Notes |
|------|--------|-------|
| CAN RX processing | event-driven (INT pin low) | read frames out of the MCP2515 promptly (two receive buffers only), then update data model |
| Loss-of-signal check | 100 ms | check both timestamps |
| Encoder read | event-driven (EXTI ISR) | update map_index |
| RTD LED state machine | 50 ms | check rtd_start_tick |
| LED update (LD1, LD2) | 100 ms | reflect bms_state / vcu_state |
| CAN TX (DASH_STATUS) | 100 ms | 10 Hz |
| Display update | 200 ms | 5 Hz, only when a value changed |
| Button poll (encoder SW) | 20 ms | debounced |

---

## CAN Messages Consumed

| ID | Name | Source | Data used |
|----|------|--------|-----------|
| 0x100 | BMS_STATUS | BMS | bms_state, air_state, soc, power_limit, pack_temp, bms_faults |
| 0x101 | BMS_MEASUREMENTS | BMS | pack_voltage, pack_current, pack_power |
| 0x200 | VCU_STATUS | VCU | vcu_state, map_mode, vcu_faults, gas_request, power_request |
| 0x201 | VCU_SENSORS | VCU | pedal1_pct, pedal2_pct, wheel_speed |

## CAN Messages Produced

| ID | Name | Hz | Ref |
|----|------|----|-----|
| 0x300 | DASH_STATUS | 10 | spec-can-protocol.md |