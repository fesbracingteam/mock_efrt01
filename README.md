# Mock EFRT01: FESB Racing software intro task

A three-node CAN network that imitates, in miniature, the electronics of a Formula Student electric car. Each team builds one node on an STM32 Nucleo board and breadboard parts. Together the nodes form one working system: the BMS guards the battery, the VCU turns pedal input into motor power, and the Dashboard shows everything and selects the power map.

## Nodes

| Node | Board | Spec | Sends | Listens to |
|------|-------|------|-------|------------|
| BMS Master | Nucleo-F446RE | [bms/bms-master-task.md](bms/bms-master-task.md) | 0x100, 0x101 @ 10 Hz | 0x200 |
| VCU | Nucleo-H743ZI2 | [vcu/vcu-task.md](vcu/vcu-task.md) | 0x200, 0x201 @ 20 Hz | 0x100, 0x300 |
| Dashboard | Nucleo-F767ZI | [dash/dash-task.md](dash/dash-task.md) | 0x300 @ 10 Hz | 0x100, 0x101, 0x200, 0x201 |

All three run the same simple state machine: IDLE → READY → ERROR, driven by a button.

## The teams depend on each other

- The VCU can only go READY while the BMS reports READY.
- The VCU has no map button of its own; it takes the map from the Dashboard's 0x300 frame.
- The BMS and the VCU watch each other's messages and go to ERROR if they stop arriving.
- The Dashboard decodes everything, so it is where integration problems show up first.

Agree on the protocol early and test against it, not against another team's half-finished board.

## Files

| File | What it is |
|------|------------|
| [spec-can-protocol.md](spec-can-protocol.md) | The shared contract: bitrate, IDs, byte layout, scaling, fault bits, watchdogs, cross-node rules |
| [mock.dbc](mock.dbc) | The same contract in machine-readable form, for CAN tools and code generation |
| `bms/`, `vcu/`, `dash/` | One spec per node: hardware, pins, wiring, CubeMX hints, features, timing |
| [vcu/vcu_tester.py](vcu/vcu_tester.py) | PC bench tester that plays the BMS and the Dashboard, so the VCU can be tested alone |
| [vcu/VCU_TESTER_GUIDE.md](vcu/VCU_TESTER_GUIDE.md) | How to set up and use the tester |
| [parts-list.md](parts-list.md) | Hardware per team |
| [learning-guide.pdf](learning-guide.pdf) | Background: STM32, CubeMX, GPIO, ADC, timers, I2C, SPI, CAN, DBC files, debugging |


## Bus basics

- 500 kbit/s, classic CAN 2.0A, 11-bit IDs, DLC 8
- Multi-byte values are big-endian (Motorola, `@0+` in the DBC)
- 120 Ω termination at the two physical ends of the bus only, common GND for all nodes

## Working with the DBC

Install cantools:

```sh
pip install cantools
```

Check the file and see every message laid out bit by bit:

```sh
cantools dump mock.dbc
```

Generate C pack/unpack code for your firmware:

```sh
cantools generate_c_source mock.dbc -o generated
```

Copy `generated/mock.h` and `generated/mock.c` into `Core/Inc` and `Core/Src`. Never edit them by hand: change the DBC and generate again.

Decode a frame you captured, to check your packing:

```sh
echo "  can0  100   [8]  01 01 03 20 01 F4 41 00" | cantools decode mock.dbc
```

## Testing the VCU without the other boards

```sh
pip install "python-can[serial]" cantools
python vcu/vcu_tester.py
```

It needs a CANable USB-CAN adapter on the bus. See [vcu/VCU_TESTER_GUIDE.md](vcu/VCU_TESTER_GUIDE.md) for the details.
