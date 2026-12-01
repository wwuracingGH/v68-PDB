#!/usr/bin/env python3
"""
PDB bench test console for the HW_TEST firmware (make hwtest). See HW_TEST.md.

Windows: double-click pdb_hwtest.bat.   Linux: python3 tools/pdb_hwtest.py
It finds the PDB, prints the self-test, then takes commands at the pdb> prompt ("help"
lists them) and prints channel / shutdown tap changes as they happen.
One-shot commands work too:  pdb_hwtest.py ch 5 on

Adapter: Windows uses the first Kvaser it finds and finds the bitrate itself (500 kbit/s = CAN1,
then 250 kbit/s = CAN2). Linux defaults to SocketCAN can0, bring it up first:
    sudo ip link set can0 up type can bitrate 500000
Others: -i pcan -c PCAN_USBBUS1, -i slcan -c COM3, ...   -b forces a bitrate.
Needs python-can (pdb_hwtest.bat installs it):  pip install python-can
"""
import argparse
import csv
import queue
import shlex
import struct
import sys
import threading
import time
from pathlib import Path

try:
    import can
except ImportError:
    sys.exit("python-can missing: pip install python-can   (pdb_hwtest.bat does this for you)")

CMD_ID, REPLY_ID = 0x3F0, 0x3F1
PARAM_REVEAL, PARAM_CHANGE, PARAM_REQUEST = 0x310, 0x311, 0x312
PDB_IDS = {REPLY_ID, 0x300, 0x301, 0x302, 0x308, PARAM_REVEAL}

OP = dict(ping=0x00, selftest=0x01, ch=0x10, alloff=0x11, startup=0x12, dac=0x20, dacreg=0x21,
          dacapply=0x22, led=0x30, adc=0x40, sd=0x50, canstat=0x60, defaults=0x70,
          heartbeat=0x7E, reset=0x7F)
OP_NAME = {v: k for k, v in OP.items()}
ERR = {1: "bad args", 2: "I2C failed", 3: "read-back mismatch", 4: "unknown op"}
CAN_RESULT = ["OK (ACKed)", "NO_ACK (transceiver loop OK, nobody else on the bus)",
              "NO_XCVR (bit errors: TX not seen on RX)", "BUS_ERR (stuff/form/CRC: baud/termination)",
              "BUS_OFF", "NO_EVENT"]
LEC = ["none", "stuff", "form", "ack", "bit1", "bit0", "crc", "no change"]
TAPS = ["CP_ESTOP", "BSPD", "BOTS", "R_ESTOP", "LVBB", "L_ESTOP", "I_SWITCH"]
CH_NAMES = [f"CH{n}" for n in range(1, 9)]

# Scaling, mirrors Core/Inc/sys_params.h
MV_PER_COUNT = 3300 / 4095
EFUSE_K = 0.3794 / 4300                                   # V/A per ohm of R_IMON
SCALE = {  # name: (mA or mV per count, zero counts, unit)
    "CH1": (MV_PER_COUNT / (EFUSE_K * 10000), 0, "mA"),
    **{f"CH{n}": (MV_PER_COUNT / (EFUSE_K * 4300), 0, "mA") for n in range(2, 7)},
    "CH7": (MV_PER_COUNT / 0.05, 0, "mA"), "CH8": (MV_PER_COUNT / 0.05, 0, "mA"),
    "BUS_CUR": (MV_PER_COUNT / 0.05, 4095 / 2, "mA"),
    "BUS_VOLT": (MV_PER_COUNT * 7.5, 0, "mV"),
    "CHARGE": (MV_PER_COUNT * 5, 0, "mV"),
}
ADC_ORDER = ["CH1", "CH2", "CH3", "CH4", "CH5", "CH6", "CH7", "CH8", "BUS_CUR", "BUS_VOLT", "CHARGE", None]

HELP = """
  selftest                  rerun the self-test
  ch <1-9> on|off           channel enable (9 = LV charge path)
  alloff                    every channel off
  startup                   run the real startup sequence (uses the delay params)
  dac <A-H> <0-1023>        raw code on one DAC pin, bypasses the channel mapping
  dacreg <reg>              raw DAC register (0x01 config, 0x02 status, 0x08-0x0F data)
  dacapply                  put the real limits back on the DAC
  param get <name>          e.g. param get CH5_LIMIT  (names from definitions/nodes/pdb.csv)
  param set <name> <value>  add --save to keep it in flash
  led <r> <g> <b>           WS2812 colour, 0-255 each
  adc                       every analog input: counts, pin mV, scaled
  sd                        shutdown tap pin levels
  canstat                   CAN error counters, both buses
  status                    latest logged currents and voltage (CAN2 only)
  watch                     print everything the PDB sends, Enter to stop
  defaults [--save]         settings back to flash_defaults.h
  ping | reset | quit
"""

NOT_HEARD = """  Nothing heard from the PDB. Check:
    - board powered, HW_TEST firmware flashed (LED did the red/green/blue/white walk)
    - adapter on the bus with the transceiver, CANH/CANL not swapped, 120 ohm termination
  Commands still work if it shows up later."""


def bits(mask, names):
    on = [n for i, n in enumerate(names) if mask >> i & 1]
    return ",".join(on) if on else "-"


def u16(d, i):
    return d[i] | d[i + 1] << 8


# Copy of definitions/nodes/pdb.csv for a checkout without the definitions submodule
# (a plain `git clone` leaves it empty). The CSV wins when it's there.
PARAMS_BUILTIN = {
    "CH1_LIMIT": 0x00, "CH2_LIMIT": 0x01, "CH3_LIMIT": 0x02, "CH4_LIMIT": 0x03, "CH5_LIMIT": 0x04,
    "CH6_LIMIT": 0x05, "CH1_DELAY": 0x10, "CH2_DELAY": 0x11, "CH3_DELAY": 0x12, "CH4_DELAY": 0x13,
    "CH5_DELAY": 0x14, "CH6_DELAY": 0x15, "CH7_DELAY": 0x16, "CH8_DELAY": 0x17, "CH1_CTRL": 0x20,
    "CH2_CTRL": 0x21, "CH3_CTRL": 0x22, "CH4_CTRL": 0x23, "CH5_CTRL": 0x24, "CH6_CTRL": 0x25,
    "CH7_CTRL": 0x26, "CH8_CTRL": 0x27, "CHARGE_CTRL": 0x28, "CH1_LOGGED": 0x30,
    "CH2_LOGGED": 0x31, "CH3_LOGGED": 0x32, "CH4_LOGGED": 0x33, "CH5_LOGGED": 0x34,
    "CH6_LOGGED": 0x35, "CH7_LOGGED": 0x36, "CH8_LOGGED": 0x37, "CHARGE_LOGGED": 0x38,
    "CH1_LAMP_CHECK": 0x40, "CH2_LAMP_CHECK": 0x41, "CH3_LAMP_CHECK": 0x42, "CH4_LAMP_CHECK": 0x43,
    "CH5_LAMP_CHECK": 0x44, "CH6_LAMP_CHECK": 0x45, "CH7_LAMP_CHECK": 0x46, "CH8_LAMP_CHECK": 0x47,
    "LV_THRESH_HIGH": 0x50, "LV_THRESH_LOW": 0x51, "FAN_PWM": 0x60, "PUMP_PWM": 0x61,
    "FAN_FREQ_PWM": 0x62, "ADC_SAMPLE_US": 0x70, "ADC_OVERSAMPLE": 0x71, "ADC_PRESCALER": 0x72,
    "12V_LIMIT": 0x80, "5V_LIMIT": 0x81,
}


def load_params():
    path = Path(__file__).resolve().parent.parent / "definitions" / "nodes" / "pdb.csv"
    try:
        with open(path, newline="", encoding="utf-8") as f:
            return {row["Channel"].upper(): int(row["ID"], 16) for row in csv.DictReader(f)}
    except (OSError, KeyError, ValueError):
        return dict(PARAMS_BUILTIN)


def param_id(text, params):
    try:
        return int(text, 0)
    except ValueError:
        if text.upper() not in params:
            raise ValueError(f"unknown param {text}, known: {', '.join(params)}")
        return params[text.upper()]


# ------------------------------------------------------------------ decoding
def describe_reply(d):
    """One 0x3F1 frame -> text"""
    op, idx, p = d[0] & 0x7F, d[1], d[2:8]
    name = OP_NAME.get(op, hex(op))
    if d[0] & 0x80:
        return f"{name}: ERROR {ERR.get(idx, idx)} payload={p.hex(' ')}"
    if op == OP["ping"]:
        return f"ping: uptime {struct.unpack_from('<I', p)[0]} ms"
    if op == OP["heartbeat"]:
        return (f"heartbeat: on={bits(p[0], CH_NAMES)} pins_high={bits(p[1], TAPS)} "
                f"tracked={bits(p[2], TAPS)} charging={p[3]} up={u16(p, 4)} s")
    if op in (OP["ch"], OP["alloff"], OP["startup"]):
        return f"{name}: on={bits(p[0], CH_NAMES)} charge_path={p[1]}"
    if op == OP["dac"]:
        return f"dac: VOUT{'ABCDEFGH'[p[0] & 7]} readback={u16(p, 1)} config=0x{u16(p, 3):04X}"
    if op == OP["dacreg"]:
        return f"dacreg 0x{p[0]:02X} = 0x{u16(p, 1):04X}" + (
            f" (code {u16(p, 1) >> 2 & 0x3FF})" if 0x08 <= p[0] <= 0x0F else "")
    if op == OP["dacapply"]:
        return f"dacapply: fail mask=0x{p[0]:02X} config=0x{u16(p, 1):04X}"
    if op == OP["adc"]:
        out = []
        for i in range(3):
            n = ADC_ORDER[idx * 3 + i] if idx * 3 + i < len(ADC_ORDER) else None
            if n is None:
                continue
            c = u16(p, 2 * i)
            k, z, unit = SCALE[n]
            out.append(f"{n}={c} ({c * MV_PER_COUNT:.0f} mV pin, {(c - z) * k:.0f} {unit})")
        return "adc: " + "  ".join(out)
    if op == OP["sd"]:
        return f"sd: pins_high={bits(p[0], TAPS)} tracked={bits(u16(p, 1), TAPS)} dropped={u16(p, 3)}"
    if op == OP["canstat"]:
        return (f"canstat CAN{idx + 1}: LEC={LEC[p[0] & 7]} EP={p[0] >> 5 & 1} BO={p[0] >> 7 & 1} "
                f"TEC={p[1]} REC={p[2]} INIT={p[3]} rx_dropped={u16(p, 4)}")
    if op == OP["led"]:
        return "led: set"
    if op == OP["reset"]:
        return "reset: rebooting, the self-test prints by itself in about 2 s"
    if op == OP["defaults"]:
        return f"defaults: DAC fail mask=0x{p[0]:02X} save rc={struct.unpack('b', p[1:2])[0]}"
    if op == OP["selftest"]:
        if idx == 0:
            return (f"selftest DAC: ack={p[0]} id_ok={p[1]} pattern_fail=0x{p[2]:02X} "
                    f"apply_fail=0x{p[3]:02X} status=0x{u16(p, 4):04X}")
        if idx == 1:
            return (f"selftest CAN1: {CAN_RESULT[p[0]] if p[0] < 6 else p[0]} LEC={LEC[p[1] & 7]} TEC={p[2]}\n"
                    f"         CAN2: {CAN_RESULT[p[3]] if p[3] < 6 else p[3]} LEC={LEC[p[4] & 7]} TEC={p[5]}")
        return (f"selftest: PASS={p[0]} pins_high={bits(p[1], TAPS)} on={bits(p[2], CH_NAMES)} "
                f"sysclk={p[3]} MHz other_i2c=0x{p[4]:02X} dac_config_lo=0x{p[5]:02X}")
    return f"{name}[{idx}]: {p.hex(' ')}"


def describe_reveal(d):
    val, pid = struct.unpack_from("<IH", d)
    return f"param 0x{pid & 0x7FFF:02X}: {'ERROR code' if pid & 0x8000 else 'value'}={val}"


def describe(msg):
    d, i = bytes(msg.data), msg.arbitration_id
    if i == REPLY_ID and len(d) >= 8:
        return describe_reply(d)
    if i == 0x300 and len(d) >= 7:
        v, a, sd, chg, ch = struct.unpack_from("<hhBBB", d)
        return f"PD_Status: {v / 10:.1f} V {a / 10:.1f} A shutdown={bits(sd, TAPS)} charging={chg} on={bits(ch, CH_NAMES)}"
    if i in (0x301, 0x302) and len(d) >= 8:
        base = 1 if i == 0x301 else 5
        return "PD_Channels: " + "  ".join(f"CH{base + n}={a / 1000:.3f} A"
                                           for n, a in enumerate(struct.unpack_from("<hhhh", d)))
    if i == 0x308 and len(d) >= 8:
        tick, sig, act, state = struct.unpack_from("<IBBH", d)
        return f"ShutdownTap: t={tick} ms {TAPS[sig] if sig < 7 else sig} {'ACTIVE' if act else 'cleared'} state={bits(state, TAPS)}"
    if i == PARAM_REVEAL and len(d) >= 6:
        return describe_reveal(d)
    return None


# ------------------------------------------------------------------ bus
def heard_pdb(bus, secs=1.2):
    """The heartbeat is 2 Hz (and normal firmware logs at 10 Hz on CAN2), so 1.2 s is plenty"""
    end = time.time() + secs
    while time.time() < end:
        m = bus.recv(timeout=0.2)
        if m is not None and not m.is_error_frame and m.arbitration_id in PDB_IDS:
            return True
    return False


class SetupError(Exception):
    """Adapter / driver problem, printed as plain text instead of a traceback"""


def pick_kvaser_channel():
    """First real Kvaser channel. CANlib also lists virtual channels, which open fine
    but never see the PDB, so channel 0 isn't safe to assume."""
    try:
        configs = can.detect_available_configs(interfaces=["kvaser"])
    except Exception:
        configs = []
    if not configs:
        raise SetupError("No Kvaser found. Plug it in (Kvaser Device Guide should list it). If it is "
                         "plugged in, install \"Kvaser Drivers for Windows\" from kvaser.com.")
    real = [c for c in configs if "virtual" not in str(c.get("device_name", "")).lower()]
    if not real:
        raise SetupError("No Kvaser plugged in (only Kvaser virtual channels found). Plug it in and "
                         "check that Kvaser Device Guide lists it.")
    c = real[0]
    print(f"Using {c.get('device_name', 'Kvaser')}, serial {c.get('serial', '?')} (-c {c['channel']})")
    return c["channel"]


def make_bus(interface, channel, bitrate=None):
    kwargs = {"bitrate": bitrate} if bitrate else {}
    try:
        return can.Bus(interface=interface, channel=channel, **kwargs)
    except Exception as e:
        hint = ""
        if interface == "kvaser" and "not found" in str(e).lower():
            hint = "\n  Is the Kvaser plugged in, and is that the right channel number?"
        elif interface == "kvaser":
            hint = ("\n  Is another program (Kvaser CanKing, another copy of this console) using it "
                    "at a different bitrate? Close it and try again.")
        elif interface == "socketcan":
            hint = f"\n  Bring it up first: sudo ip link set {channel} up type can bitrate 1000000"
        raise SetupError(f"Couldn't open {interface} channel {channel}: {e}{hint}") from None


def open_bus(a):
    """Returns (bus, heard). Tries 1 Mbit/s then 250 kbit/s unless -b is given; SocketCAN
    takes its bitrate from `ip link` instead."""
    if a.channel is not None:
        chan = int(a.channel) if a.channel.isdigit() else a.channel
    elif a.interface == "kvaser":
        chan = pick_kvaser_channel()
    else:
        chan = "can0"

    if a.interface == "socketcan":
        bus = make_bus(a.interface, chan)
        heard = heard_pdb(bus)
        print(f"{'Found the PDB' if heard else 'Listening'} on {chan}")
        return bus, heard

    # can.h: CAN1 500k, CAN2 250k. 1M is CAN2 on firmware from before 38b00a3
    rates = [a.bitrate] if a.bitrate else [500000, 250000, 1000000]
    names = {500000: "CAN1", 250000: "CAN2", 1000000: "CAN2, old firmware"}
    for rate in rates:
        bus = make_bus(a.interface, chan, rate)
        if heard_pdb(bus):
            print(f"Found the PDB at {rate // 1000} kbit/s ({names.get(rate, 'custom')})")
            return bus, True
        bus.shutdown()
    bus = make_bus(a.interface, chan, rates[0])
    print(f"Listening at {rates[0] // 1000} kbit/s")
    return bus, False


class Link:
    """The open bus plus a reader thread. Frames a command is waiting for go to that command.
    Everything else feeds the live view: channel / tap changes and shutdown events print as
    they happen, logged values are kept for `status`, `watch` prints every frame."""

    def __init__(self, bus):
        self.bus = bus
        self.replies = queue.Queue()
        self.waiting = None         # (REPLY_ID, op) or (PARAM_REVEAL, param id) in flight
        self.latest = {}            # frame id (or "heartbeat") -> latest decoded text
        self.watch = False
        self.last_state = None
        self.running = True
        threading.Thread(target=self._reader, daemon=True).start()

    @staticmethod
    def _key(i, d):
        if i == REPLY_ID and len(d) >= 8:
            return (REPLY_ID, d[0] & 0x7F)
        if i == PARAM_REVEAL and len(d) >= 6:
            return (PARAM_REVEAL, u16(d, 4) & 0x7FFF)
        return None

    def _reader(self):
        while self.running:
            try:
                m = self.bus.recv(timeout=0.2)
            except Exception:           # bus closed under us at exit
                return
            if m is None or m.is_error_frame:
                continue
            i, d = m.arbitration_id, bytes(m.data)
            if self.waiting is not None and self._key(i, d) == self.waiting:
                self.replies.put(d)
                continue
            text = describe(m)
            if text is None:
                continue
            heartbeat = i == REPLY_ID and d[0] == OP["heartbeat"]
            self.latest["heartbeat" if heartbeat else i] = text
            if heartbeat:
                changed, self.last_state = d[2:6] != self.last_state, d[2:6]
                if self.watch or changed:
                    print(f"  * {text}")
            elif self.watch:
                print(f"  {text}")
            elif i in (0x308, PARAM_REVEAL) or (i == REPLY_ID and d[0] & 0x7F != OP["ping"]):
                print(f"  * {text}")    # shutdown events, replies nobody asked for (boot self-test)

    def _expect(self, key):
        while not self.replies.empty():
            self.replies.get_nowait()
        self.waiting = key

    def _collect(self, n, timeout, fmt):
        got, end = 0, time.time() + timeout
        try:
            while got < n:
                d = self.replies.get(timeout=max(0.01, end - time.time()))
                print(fmt(d))
                got += 1
                if fmt is describe_reply and d[0] & 0x80:
                    return n                # an error reply ends the command
        except queue.Empty:
            pass
        finally:
            self.waiting = None
        return got

    def request(self, data, n=1, timeout=1.0):
        """One 0x3F0 command, prints the matching 0x3F1 replies"""
        self._expect((REPLY_ID, data[0]))
        self.bus.send(can.Message(arbitration_id=CMD_ID, data=bytes(data).ljust(8, b"\0"), is_extended_id=False))
        got = self._collect(n, timeout, describe_reply)
        if got < n:
            print(f"  no reply ({got}/{n}): PDB powered and running the HW_TEST firmware?")

    def param(self, pid, value=None, save=False):
        self._expect((PARAM_REVEAL, pid))
        if value is None:
            data = struct.pack("<H", pid)
            self.bus.send(can.Message(arbitration_id=PARAM_REQUEST, data=data, is_extended_id=False))
        else:
            data = struct.pack("<IH", value & 0xFFFFFFFF, pid | (0x8000 if save else 0))
            self.bus.send(can.Message(arbitration_id=PARAM_CHANGE, data=data, is_extended_id=False))
        if not self._collect(1, 1.0, describe_reveal):
            print("  no reply (a request for an unknown ID gets none)")

    def close(self):
        self.running = False
        time.sleep(0.3)
        self.bus.shutdown()


# ------------------------------------------------------------------ commands
class Parser(argparse.ArgumentParser):
    def error(self, message):           # the console keeps going on a typo
        raise ValueError(message)


def build_parser():
    windows = sys.platform == "win32"   # Windows: Kvaser CANlib, Linux: SocketCAN
    ap = Parser(prog="pdb_hwtest", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-i", "--interface", default="kvaser" if windows else "socketcan")
    ap.add_argument("-c", "--channel", default=None,
                    help="default: first real Kvaser channel, or can0 for SocketCAN")
    ap.add_argument("-b", "--bitrate", type=int, default=None, help="default: find it (1M, then 250k)")
    sub = ap.add_subparsers(dest="cmd")
    sub.add_parser("monitor", help="print everything until Ctrl-C")
    for simple in ("ping", "selftest", "alloff", "startup", "dacapply", "adc", "sd", "canstat", "reset"):
        sub.add_parser(simple)
    p = sub.add_parser("ch");  p.add_argument("n", type=int, choices=range(1, 10));  p.add_argument("state", choices=["on", "off"])
    p = sub.add_parser("dac");  p.add_argument("pin", type=str.upper, choices=list("ABCDEFGH"));  p.add_argument("code", type=int)
    p = sub.add_parser("dacreg");  p.add_argument("reg", type=lambda s: int(s, 0))
    p = sub.add_parser("led");  p.add_argument("r", type=int);  p.add_argument("g", type=int);  p.add_argument("b", type=int)
    p.add_argument("--idx", type=int, default=0xFF, help="LED index, default all")
    p = sub.add_parser("defaults");  p.add_argument("--save", action="store_true")
    p = sub.add_parser("param");  p.add_argument("action", choices=["get", "set"]);  p.add_argument("id")
    p.add_argument("value", nargs="?", type=lambda s: int(s, 0));  p.add_argument("--save", action="store_true")
    return ap


def run(link, a, params):
    c = a.cmd
    if c == "monitor":
        link.watch = True
        print("printing everything, Ctrl-C to stop")
        while True:
            time.sleep(1)
    elif c == "selftest":
        link.request([OP[c]], n=3, timeout=3.0)
    elif c == "adc":
        link.request([OP[c]], n=4)
    elif c == "canstat":
        link.request([OP[c]], n=2)
    elif c == "startup":
        link.request([OP[c]], timeout=70.0)     # waits out the longest startup delay
    elif c == "ch":
        link.request([OP[c], a.n, 1 if a.state == "on" else 0])
    elif c == "dac":
        if not 0 <= a.code <= 1023:
            raise ValueError("DAC code is 0-1023")
        link.request([OP[c], "ABCDEFGH".index(a.pin.upper()), a.code & 0xFF, a.code >> 8])
    elif c == "dacreg":
        link.request([OP[c], a.reg & 0xFF])
    elif c == "led":
        link.request([OP[c], a.idx & 0xFF, a.r & 0xFF, a.g & 0xFF, a.b & 0xFF])
    elif c == "defaults":
        link.request([OP[c], 1 if a.save else 0], timeout=2.0)
    elif c == "param":
        pid = param_id(a.id, params)
        if a.action == "set" and a.value is None:
            raise ValueError("param set needs a value")
        link.param(pid, a.value if a.action == "set" else None, a.save)
    else:
        link.request([OP[c]])


def show_status(link):
    for key, what in ((0x300, "PD_Status"), (0x301, "CH1-4"), (0x302, "CH5-8"), ("heartbeat", "heartbeat")):
        print("  " + link.latest.get(key, f"{what}: nothing yet" + (" (only sent on CAN2)" if key != "heartbeat" else "")))


def console(link, ap, params, heard):
    if heard:
        link.request([OP["selftest"]], n=3, timeout=3.0)
    else:
        print(NOT_HEARD)
    print('\nType a command, "help" for the list, "quit" to exit.')
    while True:
        try:
            line = input("pdb> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            return
        if not line:
            continue
        word = line.split()[0].lower()
        if word in ("quit", "exit", "q"):
            return
        if word in ("help", "?"):
            print(HELP)
            continue
        if word == "status":
            show_status(link)
            continue
        if word == "watch":
            link.watch = True
            try:
                input("  printing everything, Enter to stop\n")
            except (EOFError, KeyboardInterrupt):
                pass
            link.watch = False
            continue
        try:
            a = ap.parse_args(shlex.split(line))
            if a.cmd is None:
                raise ValueError("no command")
            run(link, a, params)
        except ValueError as e:
            print(f"  {e}  (\"help\" for the list)")
        except SystemExit:              # argparse after -h
            pass


def main():
    ap = build_parser()
    try:
        a = ap.parse_args()
    except ValueError as e:
        ap.print_usage()
        sys.exit(f"error: {e}")
    params = load_params()
    try:
        bus, heard = open_bus(a)
    except SetupError as e:
        sys.exit(f"\n{e}\n")
    link = Link(bus)
    try:
        if a.cmd is None:
            console(link, ap, params, heard)
        else:
            if not heard:
                print(NOT_HEARD)
            run(link, a, params)
    except ValueError as e:
        print(f"error: {e}")
    except KeyboardInterrupt:
        pass
    finally:
        link.close()


if __name__ == "__main__":
    main()
