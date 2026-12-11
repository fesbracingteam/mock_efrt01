#!/usr/bin/env python3
"""
Interactive bench tester for the VCU node (Nucleo-H743ZI2).

Plays the BMS and the Dashboard:
  TX 0x100 BMS_STATUS        10 Hz   (bms_state, power_limit, ... -> VCU)
  TX 0x101 BMS_MEASUREMENTS  10 Hz   (not used by the VCU, sent for realism)
  TX 0x300 DASH_STATUS       10 Hz   (requested_map -> VCU)
and decodes what the VCU sends back:
  RX 0x200 VCU_STATUS, 0x201 VCU_SENSORS

Changes in VCU state / map / faults are printed as they happen; type 's'
for a full snapshot. Type 'h' for the command list.

Setup (any OS):
  pip install python-can[serial] cantools
  python vcu_tester.py              # auto-detects the adapter, see below
  python vcu_tester.py --list-ports # show serial ports if detection fails

Adapter auto-detection (--interface auto, the default):
  Linux        SocketCAN (CANable candleLight firmware) if a can* interface
               exists, bring it up first:
                 sudo ip link set can0 up type can bitrate 500000 restart-ms 100
               otherwise the CANable slcan serial port (/dev/ttyACM*)
  Windows/mac  CANable slcan firmware serial port (COMx, /dev/cu.usbmodem*)
               found by USB ID; the Nucleo's own ST-LINK port is ignored.

Explicit choice, e.g.:
  python vcu_tester.py --interface slcan --channel COM5
  python vcu_tester.py --interface slcan --channel /dev/cu.usbmodem1101
  python vcu_tester.py --interface socketcan --channel can0
  python vcu_tester.py --interface virtual   # no hardware
"""
import argparse
import os
import platform
import sys
import threading
import time

import can
import cantools

# mock.dbc search order when --dbc is not given
DBC_CANDIDATES = [
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "mock.dbc"),
    os.path.join(os.getcwd(), "mock.dbc"),
    os.path.expanduser(os.path.join("~", "Desktop", "STM onboarding", "mock.dbc")),
    os.path.expanduser(os.path.join("~", "OneDrive", "Desktop", "STM onboarding", "mock.dbc")),
]
DEFAULT_DBC = DBC_CANDIDATES[2]     # kept for backwards compatibility

# USB IDs (VID, PID)
CANABLE_SLCAN_IDS = {(0xAD50, 0x60C4)}          # CANable / CANable 2.0 slcan firmware
STLINK_VID = 0x0483                              # ST-LINK VCP of the Nucleo: never a CAN adapter
STLINK_PIDS = {0x374B, 0x374E, 0x374F, 0x3752, 0x3753, 0x3754}


class AdapterError(Exception):
    pass


def find_dbc(path):
    if path:
        if not os.path.isfile(path):
            raise AdapterError(f"DBC not found: {path}")
        return path
    for c in DBC_CANDIDATES:
        if os.path.isfile(c):
            return c
    raise AdapterError("mock.dbc not found. Put it next to this script or pass --dbc <path>.\n"
                       "Looked in:\n  " + "\n  ".join(DBC_CANDIDATES))


def _serial_ports():
    try:
        from serial.tools import list_ports
    except ImportError:
        raise AdapterError("pyserial is missing: pip install python-can[serial]")
    return list(list_ports.comports())


def _is_stlink(port):
    return port.vid == STLINK_VID and (port.pid in STLINK_PIDS or "ST-Link" in (port.description or ""))


def list_ports_text():
    try:
        ports = _serial_ports()
    except AdapterError as e:
        return str(e)
    usb = [pt for pt in ports if pt.vid is not None]    # built-in UARTs can't be a CANable
    if not usb:
        return "  (no USB serial ports found - is the CANable plugged in?)"
    lines = []
    for pt in usb:
        ids = f"{pt.vid:04X}:{pt.pid:04X}"
        tag = ""
        if (pt.vid, pt.pid) in CANABLE_SLCAN_IDS:
            tag = "  <- CANable (slcan)"
        elif _is_stlink(pt):
            tag = "  <- Nucleo ST-LINK (not a CAN adapter)"
        lines.append(f"  {pt.device:24} {ids}  {pt.description}{tag}")
    return "\n".join(lines)


def find_slcan_port():
    ports = _serial_ports()
    canables = [pt for pt in ports if (pt.vid, pt.pid) in CANABLE_SLCAN_IDS]
    if not canables:
        # unknown firmware build: accept a single USB serial port that is not an ST-LINK
        canables = [pt for pt in ports
                    if pt.vid is not None and not _is_stlink(pt)
                    and ("canable" in (pt.description or "").lower()
                         or "canable" in (pt.product or "").lower())]
    if len(canables) == 1:
        dev = canables[0].device
        if platform.system() == "Darwin" and dev.startswith("/dev/tty."):
            dev = dev.replace("/dev/tty.", "/dev/cu.", 1)    # cu.* does not block on open
        return dev
    if len(canables) > 1:
        raise AdapterError("more than one CANable found, choose one with --channel:\n"
                           + "\n".join(f"  {pt.device}" for pt in canables))
    raise AdapterError("no CANable (slcan) serial port found.\nSerial ports:\n"
                       + list_ports_text()
                       + "\nPass it explicitly, e.g. --interface slcan --channel COM5")


def _linux_can_ifaces():
    base = "/sys/class/net"
    try:
        names = sorted(n for n in os.listdir(base) if n.startswith(("can", "slcan")))
    except OSError:
        return []
    out = []
    for n in names:
        try:
            with open(os.path.join(base, n, "flags")) as f:
                up = bool(int(f.read().strip(), 16) & 0x1)       # IFF_UP
        except (OSError, ValueError):
            up = False
        out.append((n, up))
    return out


def resolve_bus(args):
    """Return (interface, channel, kwargs) for can.Bus(), OS-aware."""
    iface, chan = args.interface, args.channel
    system = platform.system()

    if iface == "auto":
        if system == "Linux":
            ifaces = _linux_can_ifaces()
            if ifaces:
                iface = "socketcan"
                if chan is None:
                    up = [n for n, u in ifaces if u]
                    chan = up[0] if up else ifaces[0][0]
            else:
                iface = "slcan"
        else:
            iface = "slcan"

    if chan is None:
        if iface == "socketcan":
            chan = "can0"
        elif iface == "slcan":
            chan = find_slcan_port()
        elif iface == "virtual":
            chan = "vcu"
        else:
            raise AdapterError(f"--channel is required for --interface {iface}")

    if iface == "socketcan":
        if system != "Linux":
            raise AdapterError("socketcan only exists on Linux. Use the CANable's slcan "
                               "firmware: --interface slcan (port is auto-detected)")
        state = dict(_linux_can_ifaces()).get(chan)
        if state is None:
            raise AdapterError(f"no SocketCAN interface '{chan}'. Is the CANable plugged in "
                               "(candleLight firmware)? Or use --interface slcan.")
        if not state:
            raise AdapterError(f"{chan} is down. Bring it up with:\n"
                               f"  sudo ip link set {chan} up type can bitrate {args.bitrate} restart-ms 100")

    kwargs = dict(interface=iface, channel=chan)
    if iface not in ("socketcan", "virtual"):
        kwargs["bitrate"] = args.bitrate
    return iface, chan, kwargs

STATE = {0: "IDLE", 1: "READY", 2: "ERROR"}
MAP = {0: "ECO", 1: "NORMAL", 2: "SPORT"}
# Simulated pack (kept inside the bms_faults limits in spec-can-protocol.md:
# 10-55 V, 0-50 A, <=60 degC, so the BMS data never looks faulty)
PACK_V_FULL = 50.4          # 12s Li-ion, full
PACK_V_EMPTY = 36.0
PACK_R_OHM = 0.05           # internal resistance -> voltage sag under load
PACK_AH = 5.0               # capacity used for SoC drain
AMBIENT_C = 25.0

# "good" defaults: everything the VCU needs to go READY and drive
GOOD = dict(bms_state=1, power_limit=1000, bms_faults=0, req_map=1)

VCU_FAULT_BITS = {1: "PEDAL_IMPL", 2: "BMS_TIMEOUT", 3: "BMS_ERROR"}

HELP = """\
Commands (press Enter after each):
  r | i | e        BMS state -> READY / IDLE / ERROR
  p <W>            BMS power_limit in W (0..65535), e.g. 'p 500'
  f <mask>         BMS bms_faults byte, e.g. 'f 0x04'
  m <0|1|2>        Dash requested_map: 0 ECO, 1 NORMAL, 2 SPORT
  g                send GOOD values again: BMS READY, 1000 W, no faults,
                   map NORMAL, BMS + DASH sending on
  b                toggle sending BMS frames   (VCU watchdog test, 300 ms)
  d                toggle sending DASH_STATUS
  s                print a snapshot of everything
  w                toggle continuous live view (1 line / 0.5 s)
  h                this help
  q                quit"""


def fmt_faults(mask):
    names = [n for b, n in VCU_FAULT_BITS.items() if mask & (1 << b)]
    return f"0x{mask:02X}" + (f" [{', '.join(names)}]" if names else "")


class Tester:
    def __init__(self, args, db, bus):
        self.db = db
        self.bus = bus
        self.lock = threading.Lock()
        self.stop = threading.Event()

        # what we send
        self.bms_state = args.bms_state
        self.power_limit = args.power_limit
        self.bms_faults = args.bms_faults
        self.req_map = args.map
        self.send_bms = True
        self.send_dash = not args.no_dash

        # simulated pack
        self.soc = args.soc
        self.pack_temp = AMBIENT_C

        # what we receive
        self.vcu_status = None
        self.vcu_sensors = None
        self.last_status_t = None
        self.last_sensors_t = None
        self.rx_count = {0x200: 0, 0x201: 0}
        self.live = False

        self.tx_errors = 0
        self.err_frames = 0
        self.last_err_print = 0.0
        self.m_bms = db.get_message_by_name("BMS_STATUS")
        self.m_meas = db.get_message_by_name("BMS_MEASUREMENTS")
        self.m_dash = db.get_message_by_name("DASH_STATUS")
        self.m_vst = db.get_message_by_name("VCU_STATUS")
        self.m_vse = db.get_message_by_name("VCU_SENSORS")

    # ---------------- TX ----------------
    def _send(self, msg, sigs):
        data = msg.encode(sigs, strict=True)
        try:
            self.bus.send(can.Message(arbitration_id=msg.frame_id, data=data,
                                      is_extended_id=False), timeout=0.05)
        except can.CanError as e:
            self.tx_errors += 1
            if self.tx_errors == 1 or self.tx_errors % 100 == 0:
                print(f"\n! send {msg.name} failed: {e} ({self.tx_errors} errors). "
                      "Is the bus up at 500k, terminated, and the VCU powered (ACK)?")

    def pack_model(self, dt):
        """BMS measurements that follow what the VCU actually draws."""
        with self.lock:
            st = self.vcu_status
            fresh = self.last_status_t is not None and time.monotonic() - self.last_status_t < 0.5
        p_req = float(st["power_request"]) if (st is not None and fresh) else 0.0
        if self.bms_state != 1:
            p_req = 0.0                                   # AIRs open, no current

        ocv = PACK_V_EMPTY + (PACK_V_FULL - PACK_V_EMPTY) * self.soc / 100.0
        # solve P = (ocv - I R) I for I (smaller root)
        disc = max(ocv * ocv - 4.0 * PACK_R_OHM * p_req, 0.0)
        current = (ocv - disc ** 0.5) / (2.0 * PACK_R_OHM) if p_req > 0 else 0.0
        current = min(current, 49.0)
        voltage = ocv - current * PACK_R_OHM

        self.soc = max(self.soc - current * dt / (PACK_AH * 3600.0) * 100.0, 0.0)
        target_t = AMBIENT_C + 0.3 * current              # ~40 degC at full load
        self.pack_temp += (target_t - self.pack_temp) * min(dt / 30.0, 1.0)
        return voltage, current

    def tx_loop(self):
        period = 0.1                                  # all three are 10 Hz
        nxt = time.monotonic()
        last = nxt
        while not self.stop.is_set():
            now = time.monotonic()
            voltage, current = self.pack_model(now - last)
            last = now
            with self.lock:
                bms = self.send_bms
                dash = self.send_dash
                st = {
                    "bms_state": self.bms_state,
                    "air_state": 1 if self.bms_state == 1 else 0,
                    "soc": round(self.soc, 1),
                    "power_limit": 0 if self.bms_state == 2 else self.power_limit,
                    "pack_temp": int(round(self.pack_temp)),
                    "bms_faults": self.bms_faults,
                }
                req_map = self.req_map
            meas = {
                "pack_voltage": round(voltage, 1),
                "pack_current": round(current, 1),
                "pack_power": int(round(voltage * current)),
            }
            self.last_meas = meas
            if bms:
                self._send(self.m_bms, st)
                self._send(self.m_meas, meas)
            if dash:
                self._send(self.m_dash, {"requested_map": req_map, "dash_state": 1})
            nxt += period
            delay = nxt - time.monotonic()
            if delay < 0:
                nxt = time.monotonic()
                delay = 0
            self.stop.wait(delay)

    # ---------------- RX ----------------
    def rx_loop(self):
        while not self.stop.is_set():
            msg = self.bus.recv(timeout=0.1)
            if msg is None:
                continue
            now = time.monotonic()
            if msg.is_error_frame:
                # SocketCAN error frame: data[1] controller state, data[2] protocol error
                self.err_frames += 1
                if now - self.last_err_print > 1.0:
                    self.last_err_print = now
                    flags = []
                    cid = msg.arbitration_id
                    if cid & 0x040: flags.append("BUS-OFF")
                    if cid & 0x004: flags.append("controller")
                    if cid & 0x008: flags.append("protocol")
                    if cid & 0x020: flags.append("no-ACK")
                    if cid & 0x080: flags.append("bus-error")
                    if cid & 0x100: flags.append("restarted")
                    print(f"\n! CAN error frame ({', '.join(flags) or hex(cid)}) "
                          f"data={bytes(msg.data).hex(' ')}  [{self.err_frames} total]")
                continue
            if msg.is_extended_id or msg.is_remote_frame:
                continue
            try:
                if msg.arbitration_id == self.m_vst.frame_id:
                    d = self.m_vst.decode(bytes(msg.data), decode_choices=False)
                    self._on_status(d, now)
                elif msg.arbitration_id == self.m_vse.frame_id:
                    d = self.m_vse.decode(bytes(msg.data), decode_choices=False)
                    with self.lock:
                        self.vcu_sensors = d
                        self.last_sensors_t = now
                        self.rx_count[0x201] += 1
            except Exception as e:                     # malformed frame
                print(f"\n! bad frame 0x{msg.arbitration_id:03X}: {e}")

    def _on_status(self, d, now):
        with self.lock:
            prev = self.vcu_status
            self.vcu_status = d
            self.last_status_t = now
            self.rx_count[0x200] += 1
        key = ("vcu_state", "map_mode", "vcu_faults")
        if prev is None:
            print("\n> VCU is talking.")
        if prev is None or any(int(prev[k]) != int(d[k]) for k in key):
            print(f"> VCU: state={STATE.get(int(d['vcu_state']), d['vcu_state'])}  "
                  f"map={MAP.get(int(d['map_mode']), d['map_mode'])}  "
                  f"faults={fmt_faults(int(d['vcu_faults']))}")
            if int(d["vcu_state"]) == 2 and (prev is None or int(prev["vcu_state"]) != 2):
                with self.lock:
                    se = self.vcu_sensors
                    bms = (STATE[self.bms_state], self.send_bms)
                why = fmt_faults(int(d["vcu_faults"]))
                print(f"  !! entered ERROR, faults={why}")
                if se is not None:
                    print(f"     pedals at trip: p1={se['pedal1_pct']:.1f}% "
                          f"p2={se['pedal2_pct']:.1f}% "
                          f"delta={abs(se['pedal1_pct'] - se['pedal2_pct']):.1f}% (limit 10%)")
                print(f"     tester BMS: state={bms[0]} sending={'yes' if bms[1] else 'NO'}")

    def watch_loop(self):
        """Warn when the VCU goes silent; drive the live view."""
        silent_warned = False
        while not self.stop.wait(0.5):
            with self.lock:
                t = self.last_status_t
                live = self.live
            if t is not None:
                silent = (time.monotonic() - t) > 0.5
                if silent and not silent_warned:
                    print(f"\n! no VCU_STATUS for > 500 ms  (tester tx errors: {self.tx_errors}, "
                          f"CAN error frames: {self.err_frames})")
                elif not silent and silent_warned:
                    print("> VCU_STATUS back")
                silent_warned = silent
            if live:
                print(self.live_line())

    # ---------------- display ----------------
    def live_line(self):
        with self.lock:
            st, se = self.vcu_status, self.vcu_sensors
        if st is None:
            return "  (no VCU frames yet)"
        line = (f"  {STATE.get(int(st['vcu_state']), '?'):5} "
                f"{MAP.get(int(st['map_mode']), '?'):6} "
                f"flt={int(st['vcu_faults']):02X} "
                f"gas={st['gas_request']:5.1f}% P={int(st['power_request']):5d}W")
        if se is not None:
            line += (f" | p1={se['pedal1_pct']:5.1f}% p2={se['pedal2_pct']:5.1f}% "
                     f"rpm={int(se['wheel_speed'])}")
        return line

    def snapshot(self):
        with self.lock:
            print("--- sending ---------------------------------------------")
            print(f"  BMS_STATUS  {'ON ' if self.send_bms else 'OFF'}  "
                  f"state={STATE[self.bms_state]}  power_limit={self.power_limit} W"
                  f"{' (sent as 0, ERROR)' if self.bms_state == 2 else ''}  "
                  f"faults=0x{self.bms_faults:02X}")
            m = getattr(self, "last_meas", None)
            if m:
                print(f"  BMS_MEAS    soc={self.soc:.1f} %  temp={self.pack_temp:.0f} C  "
                      f"{m['pack_voltage']:.1f} V  {m['pack_current']:.1f} A  {m['pack_power']} W")
            print(f"  DASH_STATUS {'ON ' if self.send_dash else 'OFF'}  "
                  f"requested_map={MAP[self.req_map]}")
            print(f"  tx errors: {self.tx_errors}   CAN error frames seen: {self.err_frames}")
            print("--- received --------------------------------------------")
            print(f"  frames: 0x200={self.rx_count[0x200]}  0x201={self.rx_count[0x201]}")
            st, se = self.vcu_status, self.vcu_sensors
        if st is None:
            print("  no VCU_STATUS received yet")
        else:
            print(f"  VCU_STATUS : state={STATE.get(int(st['vcu_state']), st['vcu_state'])}  "
                  f"map={MAP.get(int(st['map_mode']), st['map_mode'])}  "
                  f"faults={fmt_faults(int(st['vcu_faults']))}")
            print(f"               gas_request={st['gas_request']:.1f} %  "
                  f"power_request={int(st['power_request'])} W")
        if se is not None:
            print(f"  VCU_SENSORS: pedal1={se['pedal1_pct']:.1f} %  "
                  f"pedal2={se['pedal2_pct']:.1f} %  "
                  f"delta={abs(se['pedal1_pct'] - se['pedal2_pct']):.1f} %  "
                  f"wheel={int(se['wheel_speed'])} RPM")
        print("---------------------------------------------------------")

    # ---------------- commands ----------------
    def command(self, line):
        parts = line.strip().split()
        if not parts:
            return True
        c, arg = parts[0].lower(), (parts[1] if len(parts) > 1 else None)
        try:
            with self.lock:
                if c in ("r", "i", "e"):
                    self.bms_state = {"i": 0, "r": 1, "e": 2}[c]
                    print(f"BMS state -> {STATE[self.bms_state]}")
                elif c == "p":
                    v = int(arg, 0)
                    if not 0 <= v <= 65535:
                        raise ValueError("0..65535")
                    self.power_limit = v
                    print(f"BMS power_limit -> {v} W")
                elif c == "f":
                    v = int(arg, 0)
                    if not 0 <= v <= 255:
                        raise ValueError("0..255")
                    self.bms_faults = v
                    print(f"BMS faults -> 0x{v:02X}")
                elif c == "m":
                    v = int(arg)
                    if v not in MAP:
                        raise ValueError("0, 1 or 2")
                    self.req_map = v
                    print(f"Dash requested_map -> {MAP[v]}")
                elif c == "g":
                    self.bms_state = GOOD["bms_state"]
                    self.power_limit = GOOD["power_limit"]
                    self.bms_faults = GOOD["bms_faults"]
                    self.req_map = GOOD["req_map"]
                    self.send_bms = True
                    self.send_dash = True
                    print("GOOD values: BMS READY, power_limit 1000 W, faults 0x00, "
                          "map NORMAL, sending BMS + DASH. Press B1 on the VCU "
                          "(twice if it is in ERROR).")
                elif c == "b":
                    self.send_bms = not self.send_bms
                    print(f"BMS frames {'ON' if self.send_bms else 'OFF (VCU should hit BMS_TIMEOUT)'}")
                elif c == "d":
                    self.send_dash = not self.send_dash
                    print(f"DASH_STATUS {'ON' if self.send_dash else 'OFF'}")
                elif c == "w":
                    self.live = not self.live
                    print(f"live view {'ON' if self.live else 'OFF'}")
                elif c == "q":
                    return False
                elif c not in ("s", "h", "?"):
                    print(f"unknown command '{c}', 'h' for help")
        except (TypeError, ValueError) as e:
            print(f"bad argument for '{c}': {e}")
            return True
        if c == "s":
            self.snapshot()
        elif c in ("h", "?"):
            print(HELP)
        return True


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--dbc", default=None,
                   help="path to mock.dbc (default: next to this script, current dir, "
                        "or ~/Desktop/STM onboarding)")
    p.add_argument("--interface", default="auto",
                   help="auto (default), socketcan, slcan, virtual, ...")
    p.add_argument("--channel", default=None,
                   help="can0 / COM5 / /dev/ttyACM0 / /dev/cu.usbmodemXXXX (default: auto)")
    p.add_argument("--list-ports", action="store_true",
                   help="list serial ports (to find the CANable) and exit")
    p.add_argument("--bitrate", type=int, default=500000,
                   help="used by interfaces that set it themselves (slcan, gs_usb)")
    p.add_argument("--bms-state", type=int, default=1, choices=[0, 1, 2],
                   help="initial BMS state (default 1 = READY)")
    p.add_argument("--power-limit", type=int, default=1000,
                   help="initial BMS power_limit in W (default 1000 = VCU MAX_POWER_W)")
    p.add_argument("--bms-faults", type=lambda x: int(x, 0), default=0)
    p.add_argument("--map", type=int, default=1, choices=[0, 1, 2],
                   help="initial requested_map (default 1 = NORMAL)")
    p.add_argument("--no-dash", action="store_true", help="start without DASH_STATUS")
    p.add_argument("--soc", type=float, default=80.0, help="initial pack SoC %% (default 80)")
    args = p.parse_args()
    if args.list_ports:
        print("Serial ports:")
        print(list_ports_text())
        return
    if not 0 <= args.power_limit <= 65535:
        p.error("--power-limit must be 0..65535")
    if not 0 <= args.soc <= 100:
        p.error("--soc must be 0..100")
    if not 0 <= args.bms_faults <= 255:
        p.error("--bms-faults must be 0..255")

    try:
        dbc_path = find_dbc(args.dbc)
        iface, chan, kwargs = resolve_bus(args)
    except AdapterError as e:
        print(f"error: {e}", file=sys.stderr)
        sys.exit(2)
    db = cantools.database.load_file(dbc_path)
    try:
        bus = can.Bus(**kwargs)
    except (can.CanError, OSError, ValueError, ImportError) as e:
        print(f"error: could not open {iface}:{chan}: {e}", file=sys.stderr)
        if iface == "slcan":
            print("Is the port in use by another program (e.g. Cangaroo, a serial "
                  "terminal)? Is the CANable running slcan firmware?", file=sys.stderr)
        sys.exit(2)
    args.interface, args.channel = iface, chan

    t = Tester(args, db, bus)
    threads = [threading.Thread(target=f, daemon=True)
               for f in (t.tx_loop, t.rx_loop, t.watch_loop)]
    for th in threads:
        th.start()

    print(f"VCU tester on {iface}:{chan}  ({platform.system()}, DBC: {dbc_path})")
    print(HELP)
    t.snapshot()
    try:
        for line in sys.stdin:
            if not t.command(line):
                break
    except KeyboardInterrupt:
        pass
    finally:
        t.stop.set()
        for th in threads:
            th.join(timeout=1.0)
        bus.shutdown()
        print("bye")


if __name__ == "__main__":
    main()
