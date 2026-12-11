# VCU Tester: How to Use (Linux, macOS, Windows)

`vcu_tester.py` lets you test the VCU (Nucleo-H743ZI2) on the bench without the real BMS or Dashboard. It **pretends to be the BMS and the Dashboard** on the CAN bus, and **shows what the VCU sends back**.

| Direction | ID | Message | Rate |
|---|---|---|---|
| sent | 0x100 | BMS_STATUS (state, power limit, SoC, temp, faults) | 10 Hz |
| sent | 0x101 | BMS_MEASUREMENTS (voltage, current, power, following the VCU's power request) | 10 Hz |
| sent | 0x300 | DASH_STATUS (requested map) | 10 Hz |
| received | 0x200 | VCU_STATUS (state, map, faults, gas, power) | 20 Hz |
| received | 0x201 | VCU_SENSORS (pedal 1, pedal 2, wheel RPM) | 20 Hz |

---

## 1. What you need

- **CANable 2.0** USB-CAN adapter
- **Python 3.8 or newer**
- **`mock.dbc`** (from the *STM onboarding* folder)
- The VCU board flashed with the VCU firmware (`MOTOR_TEST_MODE 0`)

### Wiring the CANable to the VCU

| CANable | SN65HVD230 module on the VCU |
|---|---|
| CANH | CANH |
| CANL | CANL |
| GND | GND (**required**; without a common ground you get random dropouts) |

**Termination:** a CAN bus needs 120 Ω at each of its two ends. With only the CANable and the VCU on the bus:
- **Enable the CANable's termination** (switch or jumper on the board).
- **Keep the 120 Ω (marked `121`) on the transceiver module.**

Check: with everything powered off, the resistance between CANH and CANL should be **about 60 Ω**.

### Which CANable firmware?

| Firmware | Linux | macOS | Windows |
|---|---|---|---|
| **slcan** | ✅ | ✅ | ✅ |
| candleLight | ✅ (SocketCAN, best on Linux) | ⚠️ manual setup, not auto-detected | ⚠️ manual setup, not auto-detected |

**If you're unsure, use slcan.** It works everywhere and needs no drivers. To change the firmware, use the web updater at **canable.io** (Chrome or Edge). It takes about a minute.

---

## 2. Installation

Put `vcu_tester.py` and `mock.dbc` **in the same folder**. The script finds the DBC there automatically. It also looks in the current folder and in `~/Desktop/STM onboarding/`.

### Linux
```bash
python3 --version            # 3.8+
python3 -m pip install --user "python-can[serial]" cantools
```
If you will use the serial (slcan) port, give your user access to it once (then log out and back in):
```bash
sudo usermod -aG dialout $USER     # Debian/Ubuntu/Fedora; on Arch the group is "uucp"
```

### macOS
```bash
python3 --version            # if missing: install it from python.org or with: brew install python
python3 -m pip install "python-can[serial]" cantools
```
No driver is needed: the CANable appears as `/dev/cu.usbmodemXXXX`.

### Windows
1. Install Python from **python.org**. In the installer, tick **"Add python.exe to PATH"**.
2. Open **PowerShell** or **Command Prompt**:
   ```powershell
   py --version
   py -m pip install "python-can[serial]" cantools
   ```

No driver is needed on Windows 10/11: the CANable with slcan firmware appears as a **COM port**, which you can see in Device Manager → *Ports (COM & LPT)*.

---

## 3. Running it

Plug in the CANable, power the VCU, then:

| OS | Command |
|---|---|
| Linux | `python3 vcu_tester.py` |
| macOS | `python3 vcu_tester.py` |
| Windows | `py vcu_tester.py` |

With no arguments, the script **finds the adapter by itself**:
- **Windows / macOS:** finds the CANable's serial port by its USB ID. The Nucleo's own ST-LINK port is ignored.
- **Linux:** uses SocketCAN if a `can0` interface exists (candleLight firmware), otherwise the CANable's serial port (slcan).

On startup it prints what it connected to:
```
VCU tester on slcan:COM5  (Windows, DBC: C:\...\mock.dbc)
```

### Linux with candleLight firmware (SocketCAN)
Bring the interface up first, once after each plug-in:
```bash
sudo ip link set can0 up type can bitrate 500000 restart-ms 100
python3 vcu_tester.py
```
`restart-ms 100` lets the adapter recover by itself after bus errors.

### Choosing things by hand

| Option | Example | Purpose |
|---|---|---|
| `--list-ports` | `py vcu_tester.py --list-ports` | Show USB serial ports and mark the CANable |
| `--interface` / `--channel` | `--interface slcan --channel COM5` | Choose the adapter manually |
| | `--interface slcan --channel /dev/cu.usbmodem2101` | macOS |
| | `--interface slcan --channel /dev/ttyACM0` | Linux, slcan |
| | `--interface socketcan --channel can0` | Linux, candleLight |
| | `--interface virtual` | No hardware, just try the script |
| `--dbc` | `--dbc "C:\Users\me\Desktop\mock.dbc"` | DBC file elsewhere |
| `--bms-state` | `--bms-state 0` | Start with BMS IDLE (0), READY (1, default) or ERROR (2) |
| `--power-limit` | `--power-limit 500` | Start power limit in W (default 1000) |
| `--map` | `--map 2` | Start map: 0 ECO, 1 NORMAL (default), 2 SPORT |
| `--soc` | `--soc 50` | Start state of charge in % (default 80) |
| `--no-dash` | | Start without sending DASH_STATUS |

---

## 4. Commands while it runs

Type a command and press **Enter**.

| Command | What it does |
|---|---|
| `g` | **Known-good values:** BMS READY, 1000 W, no faults, map NORMAL, everything sending. Use it after testing faults. |
| `r` / `i` / `e` | BMS state → READY / IDLE / ERROR |
| `p 500` | BMS power limit in W (0–65535) |
| `f 0x04` | BMS fault byte |
| `m 0` / `m 1` / `m 2` | Dashboard map → ECO / NORMAL / SPORT |
| `b` | Stop / restart BMS frames (tests the VCU's 300 ms watchdog) |
| `d` | Stop / restart Dashboard frames |
| `w` | Live view on/off (one line every 0.5 s) |
| `s` | Full snapshot of what is sent and received |
| `h` | Help |
| `q` | Quit (Ctrl+C also works) |

### Reading the output

**Live view (`w`):**
```
  READY NORMAL flt=00 gas= 68.9% P=  689W | p1= 71.1% p2= 66.8% rpm=120
```
| Field | Meaning |
|---|---|
| `READY` | VCU state: IDLE / READY / ERROR |
| `NORMAL` | Map the VCU is using |
| `flt=00` | VCU fault byte (see below) |
| `gas` | Gas request after checks (0 unless READY) |
| `P` | Power the VCU sends to the motor (after map and BMS limit) |
| `p1`, `p2` | The two pedal potentiometers |
| `rpm` | Wheel speed from the hall sensor |

**Events** are printed when they happen:
```
> VCU: state=ERROR  map=NORMAL  faults=0x02 [PEDAL_IMPL]
  !! entered ERROR, faults=0x02 [PEDAL_IMPL]
     pedals at trip: p1=60.3% p2=49.5% delta=10.8% (limit 10%)
     tester BMS: state=READY sending=yes
```

**VCU fault bits:**

| `flt` | Name | Cause |
|---|---|---|
| `02` | PEDAL_IMPL | Pedal 1 and pedal 2 differ by > 10 % (ERROR after 500 ms) |
| `04` | BMS_TIMEOUT | No BMS_STATUS for 300 ms |
| `08` | BMS_ERROR | BMS reports ERROR |

Several faults add up, e.g. `06` = PEDAL_IMPL + BMS_TIMEOUT.

---

## 5. Typical test session

1. Start the tester, then type `g` and `w`.
2. Press **B1** on the VCU: IDLE → READY (green LD1 on). If it shows ERROR, press B1 once to go to IDLE, then once more.
3. Turn **both pots together**. `gas` and `P` should rise, and the motor should start at about 20 % duty.
4. **Power limit:** `p 300`. `P` should stop at 300 W.
5. **Maps:** `m 0` (ECO, softer), `m 2` (SPORT, sharper). The yellow LD2 blink pattern changes too.
6. **Pedal implausibility:** turn one pot alone. You should see `flt=02`, then ERROR after 0.5 s.
7. **BMS watchdog:** `b`. The VCU should enter ERROR with `flt=04`. Then `b` again and B1 twice.
8. **BMS error:** `e`. The VCU should enter ERROR with `flt=08`. Then `g` and B1 twice.

---

## 6. Troubleshooting

### All systems

| Problem | Fix |
|---|---|
| `mock.dbc not found` | Put `mock.dbc` next to the script, or pass `--dbc <path>` |
| `pyserial is missing` | Install with the `[serial]` extra: `pip install "python-can[serial]"` |
| `no CANable (slcan) serial port found` | Run `--list-ports`. Check that the CANable is plugged in and has **slcan** firmware (candleLight doesn't appear as a serial port). Otherwise pass `--channel` by hand |
| `more than one CANable found` | Pick one with `--channel` |
| `could not open …` | Another program is using the port (Cangaroo, a serial terminal, a second tester). Close it |
| Starts, but `no VCU frames yet` | VCU not powered or flashed, CANH/CANL swapped, no common GND, or termination missing (should be about 60 Ω between CANH and CANL) |
| `send failed … (no ACK)` | Nobody on the bus acknowledges: same checks as above |
| `no VCU_STATUS for > 500 ms` now and then | Loose breadboard contacts, missing GND, or motor noise. Power the L298N separately and keep CAN wires away from motor wires |
| VCU stays in ERROR | Read the `flt` value (see table above). Leaving ERROR always needs a **B1 press**, even after the cause is gone |

### Linux

| Problem | Fix |
|---|---|
| `can0 is down` | `sudo ip link set can0 up type can bitrate 500000 restart-ms 100` |
| `no SocketCAN interface 'can0'` | The CANable is unplugged, or it has slcan firmware (then it will be found automatically as `/dev/ttyACM*`) |
| `Permission denied: /dev/ttyACM0` | `sudo usermod -aG dialout $USER`, then log out and back in |
| Check bus health | `ip -details -statistics link show can0` (error counters, bus-off count) |
| Raw traffic | `candump -td can0` (package `can-utils`) |

### macOS

| Problem | Fix |
|---|---|
| Port not found | `ls /dev/cu.usbmodem*` before and after plugging in; use the new one with `--channel` |
| Two `usbmodem` ports | One is the Nucleo's ST-LINK. The script ignores it automatically; with `--list-ports` it is marked "Nucleo ST-LINK" |
| `python3: command not found` | Install Python from python.org or `brew install python` |

### Windows

| Problem | Fix |
|---|---|
| `py` / `python` not found | Reinstall Python with **"Add python.exe to PATH"** ticked, or use `py` instead of `python` |
| Which COM port? | Device Manager → *Ports (COM & LPT)*, or `py vcu_tester.py --list-ports`. "STMicroelectronics STLink" is the Nucleo, not the CANable |
| `Access is denied` on COMx | Another program has the port open. Close it, or unplug and replug the CANable |
| Ctrl+C does nothing | Press Enter after Ctrl+C, or type `q` |
| CANable shows as unknown device | It probably has candleLight firmware. Flash **slcan** at canable.io |

---

## 7. Without any hardware

```bash
python3 vcu_tester.py --interface virtual     # Linux / macOS
py vcu_tester.py --interface virtual          # Windows
```
The script runs and accepts all commands, but no VCU answers. This is useful for checking that Python and the libraries are installed correctly.
