"""plays the CIC's service and a car on this Mac and checks what codes makes of them: codes_test.py CODES_TEST"""
import concurrent.futures as cf
import os
import resource
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

CLEAR = bytes.fromhex("14FFFFFF")
CHECKS = [bytes.fromhex(q) for q in ("224807", "224AB1", "22586A")]
ALLOWED = {bytes.fromhex(q) for q in ("22F150", "223F07", "19020C")}  # what may be sent when nothing is to be cleared
FITTED = [0x01, 0x10, 0x12, 0x40, 0x60, 0x63]
LIST = """K	A	0	The circuit is open.	Broken wire;Blown bulb	Check the plug
K	B	1	A module did not hear from another one.	The other module is off	Check its fuse
K	C	2	Factory test.		
K	D	3	The car saved power.		
K	E	4	The voltage was too low.	Weak battery	Test the battery
T	12	0F1310
102A3B	A	P0100 P0101	Air mass meter, signal: short circuit to battery positive and more	Dirty air mass meter;A cause that is so long that it does not fit in one single row	Look at the plug	Drive slowly
1F2030	A		Heater
2C5D01	B		Message from the gateway missing
3A0001	C		Test
3A0002	D		Saving power
3A0003	E		Voltage too low
T	01	0F9999
102A3B	A		Airbag: open circuit
T	40	0F1310
2C5D01	B		Message missing
T	60	0F1310
2C5D01	B		Message missing
"""


def frame(body):
    return struct.pack(">H", len(body) + 2) + body


def reply(tester, module, data):
    return frame(b"\x02\xdb\0\0\x06" + bytes([tester]) + b"\0\x50\x0c\0" + bytes([module, tester]) + data)


def registry(testers, full=True):
    head = b"\x02\xdb\0\0\x02\0\x0a\x01\x0c\0" if full else b"\x02\xdb\0\0\x02\0\x0a\0\x0c\0\x03"
    return frame(head + b"\x01\x00\x22\x01" + b"".join(b"\x01\x00\x06" + bytes([t]) for t in testers))


class Car:
    """a car where everything goes well, each case changes something"""
    testers, reaches, network = (0xF2, 0xF7, 0xFA), (0xF7, 0xFA), b"\x03\x04"
    words = ("read",)
    clears = ()  # the modules that must be asked to clear, in this order
    texts = False
    backup = None  # what is in the backup file before
    halfway = 0  # modules that are in the backup, but were not cleared any more
    room = None  # bytes, the most a file can have

    def __init__(self):
        self.asked, self.calls, self.bad, self.cleared, self.folder = [], 0, [], [], ""
        self.s = socket.create_server(("127.0.0.1", 0))
        self.port = self.s.getsockname()[1]
        threading.Thread(target=self.serve, daemon=True).start()

    def faults(self, module):
        return {0x12: "102A3B09" "1F20302C" "2C5D0104" "D00D0150", 0x60: ""}.get(module, "")

    def answer(self, module, q):
        """the answers to one question, None is a pause of a tenth of what the program waits for"""
        if q == bytes.fromhex("22F150"):
            return [bytes.fromhex("62F1500F1310")] if module in FITTED else []
        if q == bytes.fromhex("223F07"):
            return [b"\x62\x3f\x07\0" + bytes([len(FITTED)] + FITTED)] if module == 0x10 else []
        if module == 0x63 or module not in FITTED:
            return []
        return [b"\x59\x02\xff" + bytes.fromhex(self.faults(module))]

    def start(self, c):
        c.sendall(b"\0\x08\x06\xdb\0\x01\0\x02" + frame(self.network) + registry(self.testers))

    def serve(self):
        while True:
            c, _ = self.s.accept()
            self.calls += 1
            try:
                self.talk(c)
            except OSError:
                pass
            c.close()

    def talk(self, c):
        f = c.makefile("rb")
        if f.read(12) != b"\0\x08\x06\xdb\0\x01\0\x02\0\x04\x01\x09":
            self.bad.append("greeting")
        self.start(c)
        signed = None
        while head := f.read(2):
            m = f.read(struct.unpack(">H", head)[0] - 2)
            if m[0] == 1:
                signed = m[4]
                if m != bytes([1, 0, 5, 6, signed, 0]):
                    self.bad.append(m.hex())
                continue
            tester, module, q = m[10], m[11], m[12:]
            if q == CLEAR:
                self.check_clear(module)
            elif q in CHECKS:
                if module != 0x12 or self.words[0] != "clear":
                    self.bad.append("asks the engine: " + m.hex())
            elif q not in ALLOWED:
                self.bad.append(m.hex())
            if m[:10] != b"\x02\xdb\0\0\x06" + bytes([tester]) + b"\0\x50\0\0" or tester != signed:
                self.bad.append(m.hex())
            self.asked.append((tester, module, q.hex()))
            if self.trouble(c, module, q):
                return
            if tester in self.reaches:
                for a in self.answer(module, q):
                    time.sleep(0.1) if a is None else c.sendall(reply(tester, module, a))

    def trouble(self, c, module, q):
        return False

    def check_clear(self, module):
        """all that must be true before a clear is sent"""
        before = [(a[1], bytes.fromhex(a[2])) for a in self.asked]
        saved = open(self.folder + "/backup").read() if os.path.exists(self.folder + "/backup") else ""
        if self.words[0] != "clear" or f"{module:02X}" not in self.words[1:] or module in (0x01, 0x63):
            self.bad.append(f"clears {module:02X}")
        if module in self.cleared:
            self.bad.append(f"clears {module:02X} twice")
        if before[-3:] != [(0x12, q) for q in CHECKS]:
            self.bad.append("clears without a look at the engine")
        if "raw 59 02 FF " + bytes.fromhex(self.faults(module)).hex(" ").upper() + "\n\n" not in saved:
            self.bad.append("clears without a backup")
        self.cleared.append(module)


class Clears(Car):
    """a car that clears: active codes come back, the rest is gone"""
    words, clears = ("clear", "12"), (0x12,)
    revs, speed, volts = 0, 0, 12.3

    def faults(self, module):
        codes = {0x12: "102A3B09" "1F203008", 0x01: "93090408", 0x40: "8041F508" "8041F60C", 0x60: "E12C0008"}.get(module, "")
        return "".join(codes[i:i + 8] for i in range(0, len(codes), 8) if int(codes[i + 7], 16) & 1) if module in self.cleared[:-1] or module in self.done else codes

    def __init__(self):
        super().__init__()
        self.done = set()

    def clear(self, module):
        self.done.add(module)
        return [b"\x54"]

    def engine(self, q):
        n = {CHECKS[0]: self.revs * 4, CHECKS[1]: self.speed * 128, CHECKS[2]: (self.volts - 6) * 4000}[q]
        return [b"\x62" + q[1:] + struct.pack(">H", int(n))]

    def answer(self, module, q):
        if q == CLEAR:
            return self.clear(module)
        if q in CHECKS:
            return self.engine(q) if module == 0x12 else []
        return super().answer(module, q)


class ClearsAll(Clears):
    words, clears = ("clear", "12", "01", "40", "10", "60"), (0x40, 0x60, 0x12)
    texts = True


class ClearsOne(Clears):
    words, clears = ("clear", "40"), (0x40,)


class ClearsAirbag(Clears):
    words, clears = ("clear", "01"), ()


class NothingToClear(Clears):
    words, clears = ("clear", "10"), ()


class NotInCar(Clears):
    words, clears = ("clear", "5A", "63"), ()


class ClearsWithoutList(Clears):
    clears = ()

    def answer(self, module, q):
        return [b"\x7f\x22\x31"] if q[1] == 0x3F else super().answer(module, q)


class EngineRuns(Clears):
    revs, clears = 720, ()


class EngineCranks(Clears):
    revs, clears = 0.25, ()


class Moves(Clears):
    speed, clears = 1, ()


class Weak(Clears):
    volts, clears = 11.4, ()


class NotSure(Clears):
    clears = ()
    which, says = 0, []

    def engine(self, q):
        return self.says if q == CHECKS[self.which] else super().engine(q)


class NoSpeed(NotSure):
    which, says = 1, [b"\x7f\x22\x31"]


class OddRevs(NotSure):
    says = [bytes.fromhex("624807FFFF")]


class ShortRevs(NotSure):
    says = [bytes.fromhex("62480700")]


class OddVolts(NotSure):
    which, says = 2, [bytes.fromhex("62586A0000")]


class StartsHalfway(ClearsAll):
    clears, halfway = (0x40,), 1

    def engine(self, q):
        self.revs = 900 if self.cleared else 0
        return super().engine(q)


class RollsHalfway(ClearsAll):
    clears, halfway = (0x40, 0x60), 1

    def engine(self, q):
        self.speed = 5 if len(self.cleared) > 1 else 0
        return super().engine(q)


class NoFolder(Clears):
    clears, words = (), ("clear", "12")
    backup = "folder"


class OldBackup(Clears):
    clears, backup = (), "an older one\n"


class NoRoom(Clears):
    clears, room = (), 3000

    def faults(self, module):
        return "".join(f"{i:06X}08" for i in range(500)) if module == 0x12 else ""


class ClearRefused(Clears):
    def clear(self, module):
        return [b"\x7f\x14\x22"]


class ClearBusy(Clears):
    def clear(self, module):
        return [b"\x7f\x14\x21"]


class ClearSlow(Clears):
    def clear(self, module):
        wait = b"\x7f\x14\x78"
        return [wait, None, None, None, None, wait, None, None, None] + super().clear(module)


class ClearUnheard(Clears):
    def clear(self, module):
        super().clear(module)
        return []


class ClearLost(Clears):
    """the connection drops on the clear, the module got it"""
    def trouble(self, c, module, q):
        if q == CLEAR:
            self.done.add(module)
        return q == CLEAR


class ClearLostBefore(ClearLost):
    """the module did not get it"""
    def trouble(self, c, module, q):
        return q == CLEAR

    def faults(self, module):
        self.cleared, kept = [], self.cleared
        try:
            return super().faults(module)
        finally:
            self.cleared = kept


class LostForGood(Clears):
    def trouble(self, c, module, q):
        return bool(self.cleared)


class LostAtChecks(Clears):
    n = 0

    def trouble(self, c, module, q):
        self.n += q == CHECKS[1]
        return q == CHECKS[1] and self.n == 2


class SilentAfter(ClearsOne):
    def answer(self, module, q):
        return [] if module in self.done and q[0] == 0x19 else super().answer(module, q)


class LateFaults(Clears):
    """an answer from before the clear comes once more"""
    def clear(self, module):
        return [b"\x59\x02\xff\x10\x2a\x3b\x09"] + super().clear(module)


class Finds(Car):
    words = ("find",)


class FindsWithoutList(Finds):
    def answer(self, module, q):
        return [b"\x7f\x22\x31"] if q[1] == 0x3F else super().answer(module, q)


class FindsNothing(Finds):
    reaches = ()


class ReadsSome(Car):
    words = ("read", "60", "12", "5A")


class ReadsOther(Car):
    words = ("read", "5A")


class ReadsSomeWithoutList(ReadsSome):
    def answer(self, module, q):
        return [b"\x7f\x22\x31"] if q[1] == 0x3F else super().answer(module, q)


class Sorted(Car):
    texts = True

    def faults(self, module):
        return {0x12: "2C5D0109" "3A00010F" "3A00020F" "1F203004" "1F203108" "102A3B0F", 0x01: "102A3B08", 0x60: "77777709"}.get(module, "")


class OnlyEnergy(Car):
    texts = True

    def faults(self, module):
        return "3A00010F3A00020F" if module == 0x12 else ""


class OnlyMessage(Car):
    texts = True

    def faults(self, module):
        return "2C5D010F" if module == 0x12 else ""


class LostContact(Car):
    texts = True

    def faults(self, module):
        return "" if module in (0x01, 0x10) else "2C5D010C"


class NoF7(Car):
    testers, reaches = (0x36, 0x62, 0xF4, 0xFA), (0xFA,)


class OddTester(Car):
    testers, reaches = (0xF1, 0xF7, 0xEE), (0xEE,)


class Slow(Car):
    def answer(self, module, q):
        a = super().answer(module, q)
        wait = bytes([0x7F, q[0], 0x78])
        return [wait, None, None, None, wait, None] + a if a and module == 0x12 else a


class Busy(Car):
    n = 0

    def answer(self, module, q):
        if module == 0x12 and self.n < 2:
            self.n += 1
            return [bytes([0x7F, q[0], 0x21])]
        return super().answer(module, q)


class Refuses(Car):
    def answer(self, module, q):
        return [b"\x7f\x19\x11"] if module == 0x01 and q[0] == 0x19 else super().answer(module, q)


class Noise(Car):
    def trouble(self, c, module, q):
        c.sendall(frame(b"\x02\xdb" + b"\xa5" * 60000) + frame(b"\x07\x07") + registry((0xF3,), False)
                  + reply(0xFA, 0x12, b"\x59\x02\xff\xaa\xaa\xaa\x09") + reply(0xF7, 0x77, b"\x59\x02\xff\xbb\xbb\xbb\x09")
                  + frame(b"\x02\xdb\0\0\x06\xf7\0\x50\x0b\0") + reply(0xF7, module, b"\x62\x10\x00\x01"))


class Undelivered(Car):
    def trouble(self, c, module, q):
        if module == 0x01:
            c.sendall(frame(b"\x02\xdb\0\0\x06\xf7\0\x50\x0f\0\x20\x01"))
        return False


class Drops(Car):
    n = 0

    def trouble(self, c, module, q):
        self.n += module == 0x12 and q[0] == 0x19
        return module == 0x12 and q[0] == 0x19 and self.n == 1


class DropsAlways(Car):
    def trouble(self, c, module, q):
        return q[0] == 0x19


class NoList(Car):
    def answer(self, module, q):
        return [b"\x7f\x22\x31"] if q[1] == 0x3F else super().answer(module, q)


class ManyFaults(Car):
    def faults(self, module):
        return "".join(f"{i:06X}{9 if i % 2 else 0x50:02X}" for i in range(1000)) if module == 0x12 else ""


class NoCodes(Car):
    def faults(self, module):
        return ""


class OneCode(Car):
    def answer(self, module, q):
        if q[1] == 0x3F:
            return [b"\x62\x3f\x07\0" + bytes([len(FITTED) + 1] + FITTED + [0x5A])]
        if q[0] == 0x19 and module == 0x5A:
            return [b"\x59\x02\xff\x10\x2a\x3b\x09"]
        return [b"\x59\x02\xff"] if q[0] == 0x19 and module in FITTED[:5] else super().answer(module, q)


class Silent(Car):
    reaches = ()


class NetworkOff(Car):
    network = b"\x03\x05"


class NoTesters(Car):
    testers = ()


class HangsUp(Car):
    def start(self, c):
        raise OSError


ALL = "= 3 faults in 1 module"
WORKSHOP = "Do not unplug or measure anything. Have a workshop look at it."
CASES = [  # what, car, exit code, lines it must print in this order, what it must not
    ("a car without codes", NoCodes, 0, ["? 12", "? 01", "? 40", "? 10", "? 60", "> 12\t0\t5", "+ 12\t1", "> 60\t4\t5", "+ 60\t1", "= No faults found"], ["\n- "]),
    ("a module without a name comes last", OneCode, 0, ["? 60", "? 5A", "> 5A\t5\t6", "+ 5A\t1", "- A\t0\t102A3B\t0" + 6 * "\t", "= 1 fault in 1 module"], []),
    ("a normal car, without the list", Car, 0, ["= Connecting to the car", "# tester F7: answered", "# modules: 5 fitted", "+ 12\t1", "- A\t0\t102A3B\t0" + 6 * "\t",
                                               "- S\t0\t1F2030\t0" + 6 * "\t", "- P\t0\t2C5D01\t0" + 6 * "\t", "> 01\t1\t5", ALL], ["D00D01"]),
    ("texts, worst first, messages last", Sorted, 0, ["# 12: software 0F1310", "+ 12\t1",
        "- A\t0\t102A3B\t0\tP0100 P0101\tAir mass meter, signal: short circuit to battery positive and more\tThe circuit is open.\tDirty air mass meter;A cause that is so long that it does not fit in one single row\tLook at the plug\tDrive slowly",
        "- S\t0\t1F2031\t0" + 6 * "\t", "- P\t0\t1F2030\t0\t\tHeater\tThe circuit is open.\tBroken wire;Blown bulb\tCheck the plug\t",
        "- A\t1\t2C5D01\t0\t\tMessage from the gateway missing\tA module did not hear from another one.\tThe other module is off\tCheck its fuse\t",
        "- A\t3\t3A0002\t0\t\tSaving power\tThe car saved power.\t\t\t",
        "+ 01\t1", "- S\t0\t102A3B\t1\t\tAirbag: open circuit\t" + WORKSHOP + "\t\t\t", "+ 60\t1", "- A\t0\t777777\t0" + 6 * "\t", "= 5 faults in 3 modules"], ["3A0001"]),
    ("only an energy saving note", OnlyEnergy, 0, ["- A\t3\t3A0002\t0\t\tSaving power\tThe car saved power.\t\t\t", "= No faults found"], ["Test"]),
    ("only a message", OnlyMessage, 0, ["= Only communication messages"], []),
    ("many modules without contact", LostContact, 0, ["= Many modules lost contact, check the battery"], []),
    ("a CIC without F7", NoF7, 0, ["# testers: 36 62 F4 FA", "# tester FA: answered", ALL], ["tester F4"]),
    ("another tester that works", OddTester, 0, ["# tester F7: no answer", "# tester EE: answered", ALL], ["tester F1"]),
    ("a module that needs time", Slow, 0, [ALL], []),
    ("a busy module", Busy, 0, [ALL], []),
    ("a module that refuses", Refuses, 0, ["# 01: cannot say (11)", "+ 01\t-", ALL], []),
    ("other messages in between", Noise, 0, [ALL], ["AAAAAA", "BBBBBB"]),
    ("a module that is not reached", Undelivered, 0, ["+ 01\t0", ALL], []),
    ("one lost connection", Drops, 0, ["# connection lost at 12", "+ 12\t1", ALL], []),
    ("a connection that keeps dropping", DropsAlways, 1, ["= Connection lost. Try again"], []),
    ("a gateway without a list", NoList, 0, ["# modules: 126 to try", "+ 12\t1", "+ 60\t1", ALL], ["? ", "> 63", "\t0\n+ "]),
    ("a very long list of faults", ManyFaults, 0, ["= 500 faults in 1 module"], []),
    ("no answer from the car", Silent, 1, ["# tester F7: no answer", "= No answer. Turn the ignition on"], []),
    ("the network off", NetworkOff, 1, ["# network off, tester list seen", "= Could not reach the car. Try again"], []),
    ("no tester addresses", NoTesters, 1, ["= No answer. Turn the ignition on"], []),
    ("a service that hangs up", HangsUp, 1, ["# the service hung up", "= Could not reach the car. Try again"], []),
    ("finds the modules", Finds, 0, ["= Looking for modules", "? 12", "? 01", "? 40", "? 10", "? 60", "= 5 modules found"], ["+ ", "\n> ", "\n- "]),
    ("finds them without a list", FindsWithoutList, 0, ["? 12", "? 01", "? 40", "? 10", "? 60", "= 5 modules found"], ["\n> ", "? 63"]),
    ("finds nothing", FindsNothing, 1, ["= No answer. Turn the ignition on"], ["? "]),
    ("reads only some", ReadsSome, 0, ["? 12", "? 60", "> 12\t0\t2", "+ 12\t1", "> 60\t1\t2", "+ 60\t1", ALL], ["40", "5A"]),
    ("reads only some without a list", ReadsSomeWithoutList, 0, ["# modules: 3 to try", "+ 12\t1", "+ 60\t1", ALL], ["? "]),
    ("reads what is not in the car", ReadsOther, 1, ["= This car does not have it"], ["? ", "> "]),
    ("clears one module, the active code stays", Clears, 1, ["? 12", "> 12\t0\t1", "x 12\t1", "+ 12\t1", "- A\t0\t102A3B\t0" + 6 * "\t", "= 1 code cleared, 1 still there"], ["1F2030", "! "]),
    ("clears one that is good then", ClearsOne, 0, ["x 40\t1", "+ 40\t1", "= 2 codes cleared"], ["\n- ", "! "]),
    ("clears them all, the engine last", ClearsAll, 1, ["? 01", "? 40", "? 10", "? 60", "? 12", "> 01\t0\t5", "x 01\tk", "+ 01\t1", "> 40\t1\t5", "x 40\t1", "+ 40\t1", "> 10\t2\t5", "+ 10\t1",
                                                      "> 60\t3\t5", "x 60\t1", "+ 60\t1", "> 12\t4\t5", "x 12\t1", "+ 12\t1", "= 4 codes cleared, 1 still there"], ["x 10", "! "]),
    ("never clears the airbag", ClearsAirbag, 0, ["x 01\tk", "+ 01\t1", "- S\t0\t930904\t0\t\t\t" + WORKSHOP + "\t\t\t", "= No codes to clear"], ["! "]),
    ("clears nothing without codes", NothingToClear, 0, ["+ 10\t1", "= No codes to clear"], ["\nx ", "! "]),
    ("clears only what the car has, not the iDrive", NotInCar, 1, ["! U", "= This car does not have it"], ["\nx ", "\n> "]),
    ("clears nothing without the car's list", ClearsWithoutList, 1, ["! U"], ["\nx ", "\n> "]),
    ("clears nothing while the engine runs", EngineRuns, 1, ["! E", "= Turn the engine off first"], ["\nx "]),
    ("  or turns a little", EngineCranks, 1, ["! E"], ["\nx "]),
    ("  or the car moves", Moves, 1, ["! M", "= The car has to stand still"], ["\nx "]),
    ("  or the battery is weak", Weak, 1, ["! V", "= The battery is too weak for this"], ["\nx "]),
    ("  or the engine does not say", NotSure, 1, ["! U", "= Could not make sure the engine is off"], ["\nx "]),
    ("  or does not tell the speed", NoSpeed, 1, ["! U"], ["\nx "]),
    ("  or says what cannot be", OddRevs, 1, ["! U"], ["\nx "]),
    ("  or half of it", ShortRevs, 1, ["! U"], ["\nx "]),
    ("  or an odd voltage", OddVolts, 1, ["! U"], ["\nx "]),
    ("stops when the engine is started halfway", StartsHalfway, 1, ["x 40\t1", "+ 40\t1", "= Stopped, the engine runs"], ["! ", "x 60", "x 12"]),
    ("stops when the car rolls halfway", RollsHalfway, 1, ["x 40\t1", "x 60\t1", "= Stopped, the car moves"], ["! ", "x 12"]),
    ("clears nothing without a backup", NoFolder, 1, ["! B", "= Could not save the codes first"], ["\nx "]),
    ("  or when an older one is in the way", OldBackup, 1, ["! B"], ["\nx "]),
    ("  or when the disk is full", NoRoom, 1, ["! B"], ["\nx "]),
    ("a module that refuses the clear", ClearRefused, 1, ["x 12\t-", "# 12: refused (22)", "+ 12\t1"], ["= No "]),
    ("a busy one is not asked twice", ClearBusy, 1, ["x 12\t-", "+ 12\t1"], []),
    ("a module that takes its time", ClearSlow, 1, ["x 12\t1", "= 1 code cleared, 1 still there"], []),
    ("a clear without an answer", ClearUnheard, 1, ["x 12\t0", "+ 12\t1", "= 1 code cleared, 1 still there"], []),
    ("a connection lost on the clear", ClearLost, 1, ["x 12\t0", "+ 12\t1", "= 1 code cleared, 1 still there"], []),
    ("  before the module got it", ClearLostBefore, 1, ["x 12\t0", "+ 12\t1", "= Nothing cleared, 2 codes still there"], []),
    ("  for good", LostForGood, 1, ["x 12\t0", "= Connection lost. Try again"], ["! ", "+ 12"]),
    ("a connection lost while it makes sure", LostAtChecks, 1, ["x 12\t1", "= 1 code cleared, 1 still there"], ["! "]),
    ("a module that is quiet afterwards", SilentAfter, 1, ["x 40\t1", "+ 40\t0", "= Not every module could be read again"], []),
    ("an old answer after the clear", LateFaults, 1, ["x 12\t1", "+ 12\t1", "= 1 code cleared, 1 still there"], []),
    ("no service for a clear", None, 1, ["= Could not reach the car. Try again", "! U"], []),
    ("no service", None, 1, ["# the service is not there", "= Could not reach the car. Try again"], []),
]


def missing(wanted, lines):
    """what does not come after the ones before it"""
    at = 0
    for w in wanted:
        if w not in lines[at:]:
            return [f"missing: {w}"]
        at += lines[at:].index(w) + 1
    return []


def run(case):
    what, car, code, wanted, unwanted = case
    words = car.words if car else ("clear", "12") if "clear" in what else ("read",)
    car = car() if car else None
    with tempfile.TemporaryDirectory() as folder:
        out, texts, backup = (folder + "/" + n for n in ("out", "texts", "backup"))
        if car:
            car.folder = folder
            if car.texts:
                open(texts, "w").write(LIST)
            if car.backup == "folder":
                backup = folder + "/none/backup"
            elif car.backup:
                open(backup, "w").write(car.backup)
        words = [words[0], backup, *words[1:]] if words[0] == "clear" else [*words]

        def limit():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (car.room, car.room))
        try:
            r = subprocess.run([sys.argv[1], str(car.port if car else 1), out, texts, *words], timeout=50, capture_output=True, preexec_fn=limit if car and car.room else None)
        except subprocess.TimeoutExpired:
            return what, ["never ends"], ""
        text = open(out).read()
        saved = open(backup).read() if os.path.exists(backup) else ""
    lines = text.splitlines()
    wrong = [f"exit {r.returncode}"] * (r.returncode != code) + missing(wanted, lines)
    wrong += [f"has: {u}" for u in unwanted if u in text] + r.stderr.decode().splitlines()[:3]
    wrong += ["no end mark"] * (lines[-1:] != ["."]) + [f"unknown line: {x}" for x in lines if x[:2] not in ("= ", "* ", "? ", "> ", "+ ", "- ", "# ", "x ", "! ") and x != "."]
    wrong += [f"wrong parts: {x}" for x in lines if x[0] == "-" and x.count("\t") != 9]
    wrong += [f"too long: {x}" for x in lines if x[0] in "=*" and len(x) > 47]
    if car:
        wrong += [f"sent: {b}" for b in car.bad]
        wrong += [f"cleared: {car.cleared}"] * (car.cleared != list(car.clears))
        wrong += [f"backup: {saved[:80]}"] * (saved.count("raw ") != len(car.clears) + car.halfway or bool(car.backup) and car.backup != "folder" and saved != car.backup)
        if car.texts and car.clears and not car.halfway:
            wrong += missing(["Front electronics (40)", "8041F5 stored", "Engine (12)", "102A3B active, Air mass meter, signal: short circuit to battery positive and more", "raw 59 02 FF 10 2A 3B 09 1F 20 30 08"], saved.splitlines())
    return what, wrong, text


def refuses(*words):
    """words that must not even start it"""
    car = ClearsAll()
    with tempfile.TemporaryDirectory() as folder:
        r = subprocess.run([sys.argv[1], str(car.port), folder + "/out", "", *words], timeout=20, capture_output=True)
        return "does nothing with: " + " ".join(words), ["it did"] * (r.returncode != 2 or car.calls or os.listdir(folder) != []), ""


def killed():
    """killed right after the clear went out: the backup is whole"""
    class Waits(Clears):
        def clear(self, module):
            return [b"\x7f\x14\x78"]
    car = Waits()
    with tempfile.TemporaryDirectory() as folder:
        car.folder = folder
        p = subprocess.Popen([sys.argv[1], str(car.port), folder + "/out", "", "clear", folder + "/backup", "12"])
        for _ in range(200):
            if car.cleared:
                break
            time.sleep(0.05)
        p.kill()
        p.wait()
        saved = open(folder + "/backup").read()
    return "killed in the middle of a clear", car.bad + ["no backup"] * (not saved.endswith("raw 59 02 FF 10 2A 3B 09 1F 20 30 08\n\n")) + ["sent again"] * (car.cleared != [0x12]), ""


fails = 0
with cf.ThreadPoolExecutor(16) as pool:
    others = [pool.submit(refuses, *w) for w in ([], ["clear"], ["clear", "backup"], ["clear", "12"], ["clear", "backup", "all"], ["clear", "backup", "1"], ["clear", "backup", "12", "4g"], ["read", "012"], ["wipe", "12"])]
    others.append(pool.submit(killed))
    results = [*pool.map(run, CASES), *(o.result() for o in others)]
for what, wrong, text in results:
    print("FAIL" if wrong else "ok  ", "codes:", what)
    if wrong:
        fails += 1
        print("     " + "\n     ".join(wrong + text.splitlines()[:16]))
sys.exit(fails != 0)
