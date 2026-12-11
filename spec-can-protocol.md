# CAN Protocol Specification v2.0
# Mock network: BMS Master, VCU, Dashboard

---

## Overview

This document is the shared contract for everything on the wire. For any byte layout, scaling, ID or fault bit, this file and `mock.dbc` win over the node specs. The node specs (`bms/`, `vcu/`, `dash/`) define behaviour: when a value changes and what a node does with what it receives.

`mock.dbc` is the machine-readable form of this document. The two must always match; if you change one, change the other in the same commit.

---

## Bus Parameters

| Parameter | Value |
|-----------|-------|
| Standard | CAN 2.0A (classic CAN, not CAN FD) |
| Bitrate | 500 kbit/s |
| Identifiers | 11-bit standard only |
| DLC | always 8, every message |
| Byte order | big-endian (most significant byte first) for every multi-byte value |
| Signedness | all signals unsigned; negative physical values use an offset |
| Reserved bytes | transmitted as `0x00`, ignored on receive |
| Termination | 120 Ω at each of the two physical ends of the bus, nowhere else |
| Ground | all nodes share a common GND |

In the DBC, big-endian is Motorola byte order (`@0+`). The start bit of a Motorola signal is its most significant bit, so a 16-bit value in bytes 2–3 has start bit 23.

---

## Node ID Blocks

| Node | Board | ID block | Uses |
|------|-------|----------|------|
| BMS_Master | Nucleo-F446RE | 0x100–0x10F | 0x100, 0x101 |
| VCU | Nucleo-H743ZI2 | 0x200–0x20F | 0x200, 0x201 |
| Dashboard | Nucleo-F767ZI | 0x300–0x30F | 0x300 |

A node transmits only IDs from its own block. Unused IDs are reserved for later.

---

## Message Summary

| ID | Name | Sender | Period | Receivers |
|----|------|--------|--------|-----------|
| 0x100 | BMS_STATUS | BMS_Master | 100 ms (10 Hz) | VCU, Dashboard |
| 0x101 | BMS_MEASUREMENTS | BMS_Master | 100 ms (10 Hz) | Dashboard |
| 0x200 | VCU_STATUS | VCU | 50 ms (20 Hz) | BMS_Master, Dashboard |
| 0x201 | VCU_SENSORS | VCU | 50 ms (20 Hz) | Dashboard |
| 0x300 | DASH_STATUS | Dashboard | 100 ms (10 Hz) | VCU |

Every message is cyclic: it is sent at its period whether or not a value changed.

---

## Encoding Rule

```
raw      = (physical - offset) / scale
physical = raw × scale + offset
```

Clamp the physical value to the signal's range before casting to an integer, so a negative or too-large value can never wrap around.

---

## 0x100 BMS_STATUS

| Byte | Signal | Bits | Scale | Offset | Unit | Range | Notes |
|------|--------|------|-------|--------|------|-------|-------|
| 0 | bms_state | 8 | 1 | 0 | — | 0–2 | 0 IDLE, 1 READY, 2 ERROR |
| 1 | air_state | 8 | 1 | 0 | — | 0–1 | 0 OPEN, 1 CLOSED |
| 2–3 | soc | 16 | 0.1 | 0 | % | 0–100 | |
| 4–5 | power_limit | 16 | 1 | 0 | W | 0–65535 | 0 when bms_state = ERROR |
| 6 | pack_temp | 8 | 1 | −40 | °C | −40–215 | |
| 7 | bms_faults | 8 | 1 | 0 | — | bitmask | see Fault Bitmasks |

## 0x101 BMS_MEASUREMENTS

| Byte | Signal | Bits | Scale | Offset | Unit | Range | Notes |
|------|--------|------|-------|--------|------|-------|-------|
| 0–1 | pack_voltage | 16 | 0.1 | 0 | V | 0–6553.5 | |
| 2–3 | pack_current | 16 | 0.1 | 0 | A | 0–6553.5 | discharge only, never negative |
| 4–5 | pack_power | 16 | 1 | 0 | W | 0–65535 | pack_voltage × pack_current |
| 6–7 | — | | | | | | reserved |

## 0x200 VCU_STATUS

| Byte | Signal | Bits | Scale | Offset | Unit | Range | Notes |
|------|--------|------|-------|--------|------|-------|-------|
| 0 | vcu_state | 8 | 1 | 0 | — | 0–2 | 0 IDLE, 1 READY, 2 ERROR |
| 1 | map_mode | 8 | 1 | 0 | — | 0–2 | 0 ECO, 1 NORMAL, 2 SPORT |
| 2 | vcu_faults | 8 | 1 | 0 | — | bitmask | see Fault Bitmasks |
| 3 | — | | | | | | reserved |
| 4–5 | gas_request | 16 | 0.1 | 0 | % | 0–100 | after the pedal plausibility check |
| 6–7 | power_request | 16 | 1 | 0 | W | 0–65535 | after the BMS power limit is applied |

## 0x201 VCU_SENSORS

| Byte | Signal | Bits | Scale | Offset | Unit | Range | Notes |
|------|--------|------|-------|--------|------|-------|-------|
| 0–1 | pedal1_pct | 16 | 0.1 | 0 | % | 0–100 | pedal 1 before plausibility check |
| 2–3 | pedal2_pct | 16 | 0.1 | 0 | % | 0–100 | pedal 2 before plausibility check |
| 4–5 | wheel_speed | 16 | 1 | 0 | RPM | 0–65535 | |
| 6–7 | — | | | | | | reserved |

## 0x300 DASH_STATUS

| Byte | Signal | Bits | Scale | Offset | Unit | Range | Notes |
|------|--------|------|-------|--------|------|-------|-------|
| 0 | requested_map | 8 | 1 | 0 | — | 0–2 | 0 ECO, 1 NORMAL, 2 SPORT |
| 1 | dash_state | 8 | 1 | 0 | — | 0–1 | 0 INIT, 1 ACTIVE |
| 2–7 | — | | | | | | reserved |

---

## Fault Bitmasks

**bms_faults (0x100, byte 7):**

| Bit | Name | Condition (see BMS spec, Feature 2) |
|-----|------|-------------------------------------|
| 0 | OVERVOLTAGE | pack_voltage > 55.0 V |
| 1 | UNDERVOLTAGE | pack_voltage < 10.0 V |
| 2 | OVERTEMPERATURE | pack_temp > 60.0 °C, or thermistor reading invalid |
| 3 | OVERCURRENT | pack_current > 50.0 A |
| 4 | VCU_TIMEOUT | no 0x200 for > 150 ms while READY |
| 5 | SOC_CRITICAL | soc < 5.0 % |
| 6–7 | reserved | always 0 |

**vcu_faults (0x200, byte 2):**

| Bit | Name | Condition (see VCU spec) |
|-----|------|--------------------------|
| 0 | reserved | always 0 |
| 1 | PEDAL_IMPLAUSIBILITY | pedals differ by > 10 % (Feature 2) |
| 2 | BMS_TIMEOUT | no 0x100 for > 300 ms (Feature 8) |
| 3 | BMS_ERROR | bms_state = ERROR received on 0x100 (Feature 7) |
| 4–7 | reserved | always 0 |

---

## Watchdogs

A watchdog trips when the monitored message has not arrived for longer than the timeout. Each node stores `HAL_GetTick()` on every receipt of the monitored ID and compares against it on a fixed task tick.

| Watcher | Monitors | Timeout | Active | On timeout |
|---------|----------|---------|--------|------------|
| BMS_Master | 0x200 VCU_STATUS | 150 ms (3 × 50 ms) | READY only | set bms_faults bit 4, → ERROR, open AIRs |
| VCU | 0x100 BMS_STATUS | 300 ms (3 × 100 ms) | all states | set vcu_faults bit 2, → ERROR, motor stopped |
| Dashboard | 0x100 and 0x200 | 500 ms | always | display a TIMEOUT banner only, no state change |

---

## Cross-Node Rules

1. **Start-up order.** The VCU may go IDLE → READY only while the last received `bms_state` is READY.
2. **BMS error propagates.** When the VCU receives `bms_state = ERROR` while READY, it sets vcu_faults bit 3 and goes to ERROR.
3. **Power limit.** `power_request` in 0x200 never exceeds the last received `power_limit` from 0x100. Before the first 0x100 arrives, the VCU treats `power_limit` as 0.
4. **BMS in ERROR.** The BMS sends `power_limit = 0` and `air_state = OPEN`.
5. **Map selection.** `requested_map` in 0x300 is the only map input to the VCU. The VCU copies it to `map_mode` on receipt and echoes it in 0x200.
6. **Dashboard state.** `dash_state` stays INIT until the Dashboard has received at least one 0x100 and one 0x200, then becomes ACTIVE.
7. **Recovery.** The BMS and the VCU each leave ERROR only through their own button press, to IDLE. No CAN message can clear another node's ERROR.

---

## Receive Filters

| Node | Accept | Reject |
|------|--------|--------|
| BMS_Master | 0x200 | everything else |
| VCU | 0x100, 0x300 | everything else |
| Dashboard | 0x100, 0x101, 0x200, 0x201 | 0x300 (own) and everything else |

Configure every filter slot, not only the ones you use, so an unused slot does not accept ID 0.
