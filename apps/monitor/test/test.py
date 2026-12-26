"""plays the CIC's service, the engine and the page and checks what monitor shows: test.py MONITOR_TEST MONITOR_TEST_SLOW"""
import concurrent.futures as cf
import json
import os
import random
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

FAST, SLOW = sys.argv[1:3]  # the slow one waits as long as in the car
HERE = Path(__file__).resolve().parent
SCALES = json.loads((HERE / "scales.json").read_text())  # BMW's own scales, not rounded for the CIC
FROM_0 = ("boost", "oil_press", "oil_ptgt")  # never shown below 0
OLD = "boost,boost_tgt,rpm,coolant,oil,oil_press,intake,charge,gearbox,rail,afr,timing1,battery"

# id: (raw value, bytes)
IDLE = {0x58DD: (13040, 2), 0x4201: (25900, 2), 0x4AB0: (28000, 2), 0x4807: (2800, 2), 0x4300: (187, 1), 0x4402: (196, 2),
        0x586F: (2950, 2), 0x580F: (110, 1), 0x59D4: (12800, 2), 0x4650: (170, 1), 0x58EF: (20000, 2), 0x5889: (4096, 2),
        0x4A49: (-35, 2), 0x586A: (32000, 2)}
OFF = {**IDLE, 0x58DD: (12955, 2), 0x4807: (0, 2), 0x586F: (964, 2), 0x5889: (65535, 2), 0x586A: (25200, 2)}
# the same as the page gets it, in steps of the last decimal
IDLE_NOW = dict(boost=1, boost_tgt=12, rpm=700, coolant=92, oil=99, oil_press=28, intake=35, charge=27, gearbox=80, rail=1450, afr=147,
                timing1=-35, battery=140)


def exact(k, x, y):
    """a value by BMW's scale, in steps of its last decimal, not rounded"""
    n = x * y * k["x"] if k["product"] else x * k["x"] + y * k["y"] + k["add"]
    return n * 10 ** k["decimals"]


def every_id():
    """an engine that has everything, each value somewhere in its range"""
    v, dice = dict(IDLE), random.Random(1)
    for k in sorted(SCALES.values(), key=lambda k: k["id2"] is not None):
        i = int(k["id"], 16)
        if i in v:
            continue
        y = v[int(k["id2"], 16)][0] if k["id2"] else 0
        want = k["least"] + (k["most"] - k["least"]) * dice.uniform(0.2, 0.8)
        x = want / (k["x"] * y) if k["product"] else (want - y * k["y"] - k["add"]) / k["x"]
        half = 256 ** k["bytes"] // 2
        v[i] = (max(-half, min(half - 1, round(x))) if k["signed"] else max(0, min(2 * half - 1, round(x))), k["bytes"])
    return v


ALL = every_id()


def frame(body):
    return struct.pack(">H", len(body) + 2) + body


class Car:
    values, network, silent = IDLE, b"\x03\x04", False
    drop_after = 0
    delay = 0  # s, for each answer
    groups, largest = "answered", 8

    def __init__(self, **more):
        self.__dict__.update(more)
        self.bad, self.asked, self.questions, self.calls = [], [], [], 0
        self.s = socket.create_server(("127.0.0.1", 0))
        self.port = self.s.getsockname()[1]
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            c, _ = self.s.accept()
            self.calls += 1
            try:
                self.talk(c)
            except OSError:
                pass
            c.close()

    def engine(self, v):
        if v not in self.values:
            return b"\x7f\x22\x31"
        raw, n = self.values[v]
        return b"\x62" + v.to_bytes(2, "big") + (raw & (256 ** n - 1)).to_bytes(n, "big")

    def together(self, ids):
        """the answer to a question for more than one, None is silence"""
        if self.groups == "silent":
            return None
        if self.groups == "dropped":
            raise OSError
        if self.groups == "refused" or len(ids) > self.largest:
            return b"\x7f\x22\x13"
        a = [self.engine(v) for v in ids]
        if self.groups == "left out":  # what it does not have is just missing
            a = [x for x in a if x[0] == 0x62]
        if [x for x in a if x[0] != 0x62]:
            return b"\x7f\x22\x31"
        whole = b"\x62" + b"".join(x[1:] for x in a)
        return {"half": whole[:1 + len(a[0]) - 1], "cut": whole[:-1], "too long": whole + b"\0", "swapped": b"\x62" + b"".join(x[1:] for x in a[::-1])}.get(self.groups, whole)

    def talk(self, c):
        f = c.makefile("rb")
        f.read(12)
        c.sendall(b"\0\x08\x06\xdb\0\x01\0\x02" + frame(self.network) + frame(b"\x02\xdb\0\0\x02\0\x0a\x01\x0c\0\x01\x00\x22\x01\x01\x00\x06\xf7"))
        n = 0
        while head := f.read(2):
            m = f.read(struct.unpack(">H", head)[0] - 2)
            if m[0] == 1:
                continue
            tester, module, q = m[10], m[11], m[12:]
            ids = [q[i] << 8 | q[i + 1] for i in range(1, len(q) - 1, 2)]
            if tester != 0xF7 or q[0] != 0x22 or len(q) != 1 + 2 * len(ids) or not 0 < len(ids) <= 8 or len(set(ids)) < len(ids) \
                    or (module, q) != (0x10, b"\x22\xf1\x50") and module != 0x12:
                self.bad.append(m.hex())
            if module == 0x12:
                self.asked += ids
                self.questions.append(ids)
                n += 1
                if self.silent:
                    continue
                if self.drop_after and self.calls == 2 and n == self.drop_after:
                    return
            time.sleep(self.delay)
            a = b"\x62\xf1\x50\x0f\x13\x10" if module == 0x10 else self.engine(ids[0]) if len(ids) == 1 else self.together(ids)
            if a:
                c.sendall(frame(b"\x02\xdb\0\0\x06\xf7\0\x50\x0c\0" + bytes([module, tester]) + a))

    def most(self, last=None):
        return max(len(q) for q in (self.questions[-last:] if last else self.questions))


class Pull(Car):
    """boost goes up and down again"""
    n = 0

    def engine(self, v):
        if v == 0x58DD:
            self.n += 1
            return b"\x62\x58\xdd" + (26000 if 3 <= self.n <= 5 else 13040).to_bytes(2, "big")
        return super().engine(v)


class GoesQuiet(Car):
    def engine(self, v):
        self.silent = len(self.asked) > 40
        return super().engine(v)


def without(*ids):
    return {k: v for k, v in IDLE.items() if k not in ids}


class Page:
    def __init__(self, car, shown=OLD, logged="", env=None, program=FAST, wait_for_lists=False):
        d = Path(tempfile.mkdtemp())
        self.out, self.want, self.list, self.log = d / "out", d / "want", d / "list", d / "log"
        self.id, self.alive, self.rec, self.top, self.new = "c", True, "-", 0, 0
        self.beat, self.lock = 0, threading.Lock()
        if not wait_for_lists:
            self.lists(shown, logged)
        self.tell()
        self.p = subprocess.Popen([program, self.out, self.want, self.list, self.log, "c", str(car.port if car else 1)], env={**os.environ, **(env or {})})
        threading.Thread(target=self.keep_telling, daemon=True).start()

    def lists(self, shown, logged="", end=".\n"):
        self.list.write_text(f"{shown}\n{logged}\n{end}")
        self.new = (self.new + 1) % 10

    def tell(self):
        with self.lock:
            self.beat = (self.beat + 1) % 10
            with open(self.want, "r+b" if self.want.exists() else "wb") as f:
                f.write(f"{self.id}{self.beat}{self.rec}{self.top}{self.new}".encode().ljust(32, b"\0"))

    def keep_telling(self):
        while self.p.poll() is None:
            if self.alive:
                self.tell()
            time.sleep(0.3)

    def rows(self):
        """how it ends (+ or .), the words, {key: [now, lowest, highest]}"""
        b = self.out.read_bytes() if self.out.exists() else b""
        if len(b) != 4096 or b[1] != b[-1] or b[:1] != b"c":
            return None, "", {}
        t = b[4:-1].split(b"\0")[0].decode().split("\n")
        assert t[-1] == "" and all(len(x.split()) == 4 for x in t[1:-1]), t
        assert all((x.split()[1] in "-x") or "-" not in x.split()[1:] for x in t[1:-1]), t
        number = lambda x: x if x in "-x" else int(x)
        return chr(b[2]), t[0], {x.split()[0]: [number(n) for n in x.split()[1:]] for x in t[1:-1]}

    def wait(self, good, s=12):
        end = time.time() + s
        while time.time() < end:
            if good(*self.rows()):
                return True
            time.sleep(0.01)
        return False

    def ends(self, s=3):
        self.id = "-" if self.alive and self.id == "c" else self.id
        try:
            return self.p.wait(s) == 0
        except subprocess.TimeoutExpired:
            self.p.kill()
            return False


def says(words, **now):
    """these words, and these values just now"""
    return lambda over, w, v: w == words and all(k in v and v[k][0] == n for k, n in now.items())


def table(path):
    return [x.split(",") for x in path.read_text().splitlines()]


def logs_in(d, **more):
    return {"TABLE": f"{d}/log-", "ROOM": "9", **more}


def formulas():
    dice, asked = random.Random(2), []
    for key, k in SCALES.items():
        half = 256 ** k["bytes"] // 2
        low, high = (-half, half - 1) if k["signed"] else (0, 2 * half - 1)
        o = next((o for o in SCALES.values() if o["id"] == k["id2"]), None)
        olow, ohigh = (0, 0) if not o else (-32768, 32767) if o["signed"] else (0, 256 ** o["bytes"] - 1)
        assert bool(o) == bool(k["id2"]), key
        usual = {i: ALL[int(i, 16)][0] for i in (k["id"], k["id2"]) if i}
        some = [(x, y) for x in (low, 0, high) for y in (olow, ohigh)] + [(x, usual.get(k["id2"], 0)) for x in (low, -1 if low else 1, 0, high)]
        some += [(dice.randint(low, high), dice.randint(olow, ohigh)) for _ in range(150)]
        some += [(max(low, min(high, usual[k["id"]] + n)), usual.get(k["id2"], 0)) for n in range(-60, 61)]
        some += [(dice.randint(low, high), usual.get(k["id2"], 0)) for _ in range(150)]
        asked += [(key, x, y) for x, y in some]
    p = subprocess.run([FAST, "formulas"], input="".join(f"{k} {x} {y}\n" for k, x, y in asked), capture_output=True, text=True)
    got, wrong, seen = p.stdout.split(), {}, {}
    yield "every formula stays inside its numbers", p.returncode == 0 and len(got) == len(asked)
    for (key, x, y), n in zip(asked, got):
        k = SCALES[key]
        e, step = exact(k, x, y), 10 ** k["decimals"]
        if n == "-":
            good = not k["least"] * step + 1 < e < k["most"] * step - 1
        else:
            good = k["least"] * step - 1 <= e <= k["most"] * step + 1 and abs(int(n) - (max(e, 0) if key in FROM_0 else e)) < 0.56
            seen[key] = seen.get(key, 0) + 1
        if not good:
            wrong.setdefault(key, (x, y, n, e))
    yield "every value is what BMW's scale says", not wrong or print(wrong)
    yield f"  all {len(SCALES)} of them were seen", len(seen) == len(SCALES) == 106 or print(set(SCALES) - set(seen))


def normal():
    car = Car(); p = Page(car, program=SLOW)
    yield "every value of an idling engine", p.wait(says("Live", **IDLE_NOW))
    o, w, v = p.rows()
    yield "only the shown ones, in their order", ",".join(v) == OLD and o == "+"
    yield "the lowest and the highest", v["boost"] == [1, 1, 1]
    p.wait(lambda *a: car.most() == 8)
    yield "asks for up to eight at once", car.most() == 8 and [len(q) for q in car.questions if len(q) > 1][0] == 2
    time.sleep(0.5); n = len(car.questions); time.sleep(1)
    new = car.questions[n:]
    yield "  then in two questions a round", len(new) > 6 and {len(q) for q in new} <= {8, 5, 6}
    yield "stops when the page is left", p.ends(1.5) and "the page was left" in p.log.read_text()
    t = p.log.read_text()
    yield "only asks for values", not car.bad
    yield "the report has every first answer once", all(t.count(f"# {i:04X}={r}\n") == 1 for i, (r, _) in IDLE.items())


def few():
    car = Car(); p = Page(car, "battery,boost")
    yield "only boost and battery shown", p.wait(says("Live", boost=1, battery=140)) and list(p.rows()[2]) == ["battery", "boost"]
    time.sleep(1)
    yield "the others are not read", set(car.asked) == {0x58DD, 0x4201, 0x4807, 0x586A}
    yield "what only helps is read now and then", car.asked.count(0x4201) < 4 < car.asked.count(0x58DD)
    p.ends()
    car = Car(); p = Page(car, "")
    yield "nothing shown still knows whether the engine runs", p.wait(says("Live")) and set(car.asked) == {0x4807}
    yield "  and stops", p.ends(2)
    p = Page(Car(), "boost,nonsense,,boost,oil temperature,oil", "nonsense")
    yield "leaves out what it does not know", p.wait(says("Live", boost=1, oil=99)) and list(p.rows()[2]) == ["boost", "oil"]
    p.ends()


def changes():
    d = Path(tempfile.mkdtemp())
    car = Pull(values=ALL); p = Page(car, "boost,oil", "boost,oil", logs_in(d))
    p.wait(lambda o, w, v: v.get("boost", [0, 0, 0])[2] == 148 and v["boost"][0] == 1)
    p.lists("coolant,boost", "coolant", end="")
    time.sleep(0.6)
    yield "a list that is not complete changes nothing", list(p.rows()[2]) == ["boost", "oil"]
    p.lists("coolant,boost", "coolant")
    yield "a new list shows at once", p.wait(says("Live", coolant=92, boost=1), 2) and list(p.rows()[2]) == ["coolant", "boost"]
    yield "  what stays keeps its highest", p.rows()[2]["boost"] == [1, 1, 148]
    yield "  on the same connection", car.calls == 2
    p.top = 1
    yield "lowest and highest start again", p.wait(lambda o, w, v: v["boost"] == [1, 1, 1], 2)
    p.rec = "R"; p.wait(says("Live, recording")); time.sleep(1)
    p.lists("rpm", "rpm,oil"); time.sleep(3)
    p.rec = "-"; p.wait(says("Live"))
    t = table(d / "log-0001.csv")
    yield "a running log keeps its columns", t[0] == ["Time (s)", "Coolant (C)"] and all(r[1] == "92" for r in t[1:]) and float(t[-1][0]) > 3
    p.rec = "R"; p.wait(says("Live, recording")); time.sleep(4); p.rec = "-"; p.wait(says("Live"))
    t = table(d / "log-0002.csv")
    yield "  the next one has the new ones, in a file of its own", t[0] == ["Time (s)", "Engine speed (rpm)", "Oil temperature (C)"] and t[-1][1:] == ["700", "99"]
    p.ends()
    p = Page(Car(), wait_for_lists=True)
    yield "waits for the first list", p.wait(says("Live")) and p.rows()[2] == {}
    p.lists("oil")
    yield "  and takes it", p.wait(says("Live", oil=99), 2)
    p.ends()


def everything():
    d = Path(tempfile.mkdtemp())
    car = Car(values=ALL); keys = list(SCALES); some = ",".join(keys[-32:])
    p = Page(car, some, "all", logs_in(d), SLOW)
    p.wait(lambda *a: len(set(car.asked)) == len(ALL), 20)
    yield "learns which ones the car has", len(set(car.asked)) == len(ALL)
    time.sleep(1); n = len(car.asked); time.sleep(1.5)
    shown = {SCALES[k][i] for k in keys[-32:] for i in ("id", "id2")} | {"4807", "4201"}
    yield "  then leaves alone what is only logged", {f"{v:04X}" for v in car.asked[n:]} <= shown
    yield "32 shown", p.wait(lambda o, w, v: len(v) == 32 and all(isinstance(x[0], int) for x in v.values()))
    p.rec = "R"; p.wait(says("Live, recording")); time.sleep(12)
    yield "records everything", p.ends(2)
    t = table(d / "log-0001.csv")
    yield "  a column for each", len(t[0]) == 107 and all(len(r) == 107 for r in t) and len(",".join(t[0])) < 4000
    wrong = {}
    for key, cell in zip(keys, t[-1][1:]):
        k = SCALES[key]
        e = exact(k, ALL[int(k["id"], 16)][0], ALL[int(k["id2"], 16)][0] if k["id2"] else 0) / 10 ** k["decimals"]
        if not cell or abs(float(cell) - e) * 10 ** k["decimals"] > 0.56:
            wrong[key] = (cell, e)
    yield "  each with its value", not wrong or print(wrong)
    yield "  most rows are full after a few seconds", sum("" in r for r in t[len(t) // 2:]) <= len(t) // 10
    yield "  not more rows than needed", 1 < (len(t) - 1) / float(t[-1][0]) < 2.1
    yield "  only asks for values", not car.bad


def grouping(how, **more):
    def run():
        car = Car(groups=how, **more); p = Page(car, program=SLOW)
        what = "more in one question " + how + (f", at most {car.largest}" if car.largest < 8 else "")
        yield what, p.wait(says("Live", **IDLE_NOW))
        p.wait(lambda *a: len(car.questions) > 60 and (how != "dropped" or car.calls == 3))
        p.wait(says("Live", **IDLE_NOW))
        time.sleep(1.5)
        settled = car.largest if car.largest < 8 else 1
        yield f"  goes on with {settled}", car.most(20) == settled and p.wait(says("Live", **IDLE_NOW), 2)
        tried = [len(q) for q in car.questions if len(q) > settled]
        yield "  tried just once", len(tried) == 1
        yield "  on the same connection", car.calls == (3 if how == "dropped" else 2)
        yield "  stops", p.ends(2) and not car.bad
    return run


def culprit():
    class Loses(Car):
        """after a while the coolant is refused"""
        def engine(self, v):
            return b"\x7f\x22\x31" if v == 0x4300 and len(self.asked) > 150 else super().engine(v)

    for how in "answered", "left out":
        car = Loses(groups=how); p = Page(car, program=SLOW)
        rest = {k: v for k, v in IDLE_NOW.items() if k != "coolant"}
        yield f"one goes missing, {how}", p.wait(says("Live", **IDLE_NOW)) and p.wait(says("Live", coolant="x"))
        time.sleep(1)
        yield "  the others stay, still eight at once", p.wait(says("Live", **rest), 2) and car.most(10) == 8
        p.ends()
    car = Car(values={**IDLE, 0x4300: (187, 2)}); p = Page(car, program=SLOW)
    yield "one with a wrong size is not shown", p.wait(says("Live", coolant="x", oil=99, battery=140))
    p.wait(lambda *a: car.most() == 8)
    yield "  and never asked with others", car.most() == 8 and not [q for q in car.questions if 0x4300 in q and len(q) > 1]
    p.ends()


def recording():
    d = Path(tempfile.mkdtemp()); t = d / "log-0001.csv"
    p = Page(Pull(), "boost", "rpm,boost,afr", logs_in(d))
    p.wait(says("Live"))
    yield "no log until it is asked for", not t.exists()
    p.rec = "R"
    yield "says it records", p.wait(says("Live, recording"))
    time.sleep(4)
    yield "the disk is left alone while it records", not list(d.iterdir())
    p.rec = "-"
    yield "stops recording, the log is finished", p.wait(says("Live")) and sorted(x.name for x in d.iterdir()) == ["log-0001.csv", "log-0001.sum"]
    rows = table(t)
    yield "a table of the logged values in their order", rows[0] == ["Time (s)", "Engine speed (rpm)", "Boost (psi)", "Air fuel ratio"] and rows[-1][1:] == ["700", "0.1", "14.7"]
    times = [float(r[0]) for r in rows[1:]]
    yield "  with the time of each row", len(times) > 4 and times == sorted(times) and 3 < times[-1] < 9 and all(len(r) == 4 for r in rows)
    p.rec = "R"; p.wait(says("Live, recording")); time.sleep(4)
    yield "leaving the page saves the rest", p.ends(2) and len(table(d / "log-0002.csv")) > 4 and table(t) == rows

    d = Path(tempfile.mkdtemp())
    p = Page(Car(), logged="boost", env=logs_in(d, SMALL="1", ROOM="1")); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(4); p.rec = "-"; p.wait(says("Live")); p.rec = "R"
    yield "no place for one more log, the page goes on", p.wait(says("Live, log full", boost=1))
    p.ends()
    (d / "log-0002.csv").write_text("x"); (d / "log-0003.part").write_text("x")
    p = Page(Car(), logged="boost", env=logs_in(d, NUMBER="2")); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(4); p.ends()
    yield "never writes to another log", (d / "log-0002.csv").read_text() == (d / "log-0003.part").read_text() == "x" and (d / "log-0004.csv").exists()
    for what, env in (("no place left", {}), ("no folder", logs_in("/nowhere"))):
        p = Page(Car(), logged="boost", env=env); p.rec = "R"
        p.wait(says("Live, recording" if env else "Live, log full")); time.sleep(3.5); p.rec = "-"; time.sleep(1); p.rec = "R"
        yield what + ", the page goes on", p.wait(lambda o, w, v: v.get("boost", [0])[0] == 1) and p.p.poll() is None
        yield "  and stops", p.ends(2)


def summary():
    d = Path(tempfile.mkdtemp())
    (d / "clock").write_text("2026-12-24 20:15")
    keys = "boost,boost_tgt,rpm,oil_press,rail,afr,timing1"

    class Drive(Pull):
        """boost climbs to 14.8 psi and falls, everything else moves with it"""
        def engine(self, v):
            self.n = getattr(self, "n", 0) + (v == 0x58DD)
            x = max(0, 1 - abs(self.n - 25) / 15)
            now = {0x58DD: 6000 + int(20000 * x), 0x4AB0: 58000 if x > 0.3 else 28000, 0x4807: 2800 + int(20000 * x), 0x58EF: 40000 - int(10000 * x),
                   0x5889: 4096 - int(800 * x), 0x4A49: 120 - int(100 * x), 0x586F: 2950 + int(2000 * x)}
            return b"\x62" + v.to_bytes(2, "big") + now[v].to_bytes(2, "big") if v in now else Car.engine(self, v)

    p = Page(Drive(), keys, keys, logs_in(d, CLOCK=str(d / "clock"))); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(8)
    yield "ends with a summary", p.ends(3) and (d / "log-0001.sum").exists()
    t = (d / "log-0001.sum").read_text().split("\n")
    yield "  when it began, for the file name", t[0] == "2026-12-24_2015"
    yield "  a title", t[1].startswith("24 Dec 20:15, ") and t[1].endswith(" s, 14.8 psi")
    rows = dict(x.split(": ") for x in t[2:-1] if ": " in x)
    log = table(d / "log-0001.csv")[1:]
    boost = [float(r[1]) for r in log if r[1]]
    yield "  the highest boost and its speed", rows["Highest boost"] in {f"{max(boost)} psi at {r[3]} rpm" for r in log if r[1] == str(max(boost))}
    under = [r for r in log if r[1] and float(r[1]) >= 5]
    yield "  the lowest fuel rail under boost", rows["Lowest fuel rail under boost"] == f"{min(int(r[5]) for r in under)} psi"
    yield "  the leanest under boost", rows["Leanest air fuel ratio under boost"] == str(max(float(r[6]) for r in under))
    yield "  the lowest oil pressure at speed", rows["Lowest oil pressure over 3000 rpm"].endswith(" psi")
    yield "  every line fits the page", all(len(x) < 48 for x in t)
    yield "  nothing but values", len(rows) == len(t) - 3 and "|" not in "".join(t)

    p = Page(Car(), "boost", "coolant", logs_in(d, NUMBER="5")); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(4); p.ends(3)
    t = (d / "log-0005.sum").read_text().split("\n")
    yield "without the car's clock or boost", t[0] == "-" and t[1].endswith(" s") and t[2:] == ["Highest coolant: 92 C", ""]
    p = Page(Car(), "boost", "coolant", logs_in(d, NUMBER="8")); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(0.5); p.ends(3)
    yield "a slip of a second leaves no log", not list(d.glob("log-0008*"))


def below():
    d = Path(tempfile.mkdtemp())

    class Leak(Pull):
        """boost gets to its target, then falls 4 psi short"""
        def engine(self, v):
            self.n = getattr(self, "n", 0) + (v == 0x58DD)
            now = {0x4AB0: 52000, 0x58DD: 15000 if self.n < 8 else 26000 if self.n < 14 else 22500}
            return b"\x62" + v.to_bytes(2, "big") + now[v].to_bytes(2, "big") if v in now else Car.engine(self, v)

    p = Page(Leak(), "boost_tgt,boost", "boost_tgt,boost", logs_in(d)); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(5); p.ends(3)
    t = (d / "log-0001.sum").read_text()
    yield "most below target leaves out the turbo getting going", "Most below boost target: 4.0 psi" in t or print(t)


def too_long():
    p = Page(Car(), env={"SHORT": "1"})
    yield "ends by itself after a long time", p.wait(lambda o, w, v: o == "." and w.startswith("Paused after")) and p.ends(1)


def page_gone():
    p = Page(Car())
    p.wait(says("Live"))
    p.alive = False
    yield "stops by itself when the page is gone", p.ends(9) and "the page is gone" in p.log.read_text()


def new_reader():
    p = Page(Car())
    p.wait(says("Live"))
    p.id = "d"
    yield "makes room for a newer reader", p.ends(1.5)


def engine_off():
    p = Page(Car(values=OFF))
    yield "engine off", p.wait(says("Live, engine off", boost=0, oil_press=0, afr="-", battery=123))
    p.ends(2)
    p = Page(Car(values=OFF), "battery", env={"OFF_LIMIT": "1"})
    yield "  leaves a parked car alone after a while", p.wait(lambda o, w, v: o == "." and w.startswith("Paused")) and p.ends(1)
    car = Car()
    p = Page(car, "coolant", env={"OFF_LIMIT": "1"})
    p.wait(says("Live"))
    car.silent = True
    yield "  also when the engine says nothing any more", p.wait(lambda o, w, v: o == "." and w.startswith("Paused"), 15) and p.ends(1)
    d = Path(tempfile.mkdtemp())
    car = Car()
    p = Page(car, "boost", "boost,rpm", logs_in(d)); p.rec = "R"
    p.wait(says("Live, recording")); time.sleep(4)
    yield "keeps the log in memory", not list(d.glob("log-0001.*"))
    car.values = OFF
    yield "  until the engine goes off", p.wait(says("Live, engine off, recording")) and (time.sleep(0.5) or (d / "log-0001.part").exists())
    p.ends(3)


def too_heavy():
    def pages(p, s=3):
        """how many times it writes the page"""
        n, last, end = 0, None, time.time() + s
        while time.time() < end:
            now = p.out.read_bytes()[1:2]
            n, last = n + (now != last), now
            time.sleep(0.01)
        return n
    p = Page(Car(), env={"LOAD": "60"})
    p.wait(says("Live"))
    before = pages(p)
    time.sleep(10)
    after = pages(p)
    yield "slows down by itself when it takes too much of the processor", 0 < after < before / 2 or print(before, after)
    p.ends()


def missing():
    p = Page(Car(values=without(0x59D4, 0x4650)))
    yield "values this engine does not have", p.wait(says("Live", charge="x", gearbox="x", coolant=92))
    car = Car(values=without(0x4201)); p2 = Page(car)
    yield "no outside pressure, no made up boost", p2.wait(says("Live", boost="x", oil_press="x", coolant=92))
    time.sleep(1)
    yield "  and a refused value is asked once", car.asked.count(0x4201) == 1
    yield "  both stop", p.ends(2) and p2.ends(2)


def silent():
    nothing = says("No answer. Turn the ignition on", boost="-", coolant="-", battery="-")
    for what, car in (("ignition off", Car(silent=True)), ("network off", Car(network=b"\x03\x05")), ("no service", None)):
        p = Page(car)
        yield what, p.wait(nothing)
        yield "  stops", p.ends(2)


def trouble():
    car = Car(drop_after=30); p = Page(car)
    yield "a lost connection comes back", p.wait(lambda o, w, v: car.calls >= 3 and says("Live", **IDLE_NOW)(o, w, v))
    p.ends(2)
    p = Page(GoesQuiet())
    p.wait(says("Live"))
    yield "no old numbers once the engine goes quiet", p.wait(says("No answer. Turn the ignition on", boost="-", coolant="-"))
    p.ends(2)


def script():
    d = Path(tempfile.mkdtemp()); (d / "tmp").mkdir()
    here = HERE.parent
    (d / "read.sh").write_bytes((here / "read.sh").read_bytes())
    (d / "monitor").write_text('#!/bin/sh\necho "$* $LD_LIBRARY_PATH" > "$1"\n[ "$8" -gt 0 ] && for i in $LOGS; do echo data > "$6$(printf %04d $(($7 + i)))".part; done\nexit 0\n')
    (d / "monitor").chmod(0o755)
    t, l = f"{d}/tmp/cictools-monitor", d / "logs"
    logs = lambda: sorted(x.name for x in l.iterdir())
    told = lambda: Path(t + ".txt").read_text().split()
    again = lambda n="0": subprocess.run(["ksh", d / "read.sh", "b"], env={**os.environ, "CICTOOLS_ROOT": str(d), "LOGS": n})
    again()
    yield "the script starts it with its files, its id, the next log and BMW's libraries", told()[:-1] == [f"{t}.{x}" for x in ("txt", "want", "list", "log")] + ["b", f"{l}/log-", "1", "10", f"{t}.clock"] and told()[-1].startswith("/usr/lib:")
    yield "a finished log is a csv", logs() == ["log-0001.csv"]
    again("")
    yield "nothing recorded, no log", logs() == ["log-0001.csv"]
    again("0 1")
    yield "two in one go", logs() == ["log-0001.csv", "log-0002.csv", "log-0003.csv"]
    (l / "log-0002.csv").unlink(); (l / "log-0003.csv").unlink()
    (l / "log-09.part").write_text("cut off, an older name"); again()
    yield "a new log gets the next number", logs() == ["log-0001.csv", "log-0010.csv", "log-09.part"]
    boot = lambda: subprocess.run(["ksh", here / "run.sh"], env={**os.environ, "CICTOOLS_ROOT": str(d), "APP": str(d)}).returncode == 0
    (d / "tmp/cictools-monitor.want").write_text("x")
    yield "boot leaves a log in use alone", boot() and "log-09.part" in logs()
    (d / "tmp/cictools-monitor.want").unlink()
    yield "boot finishes a log that was cut off", boot() and logs() == ["log-0001.csv", "log-0010.csv", "log-09.csv"]
    for i in range(11, 28):
        (l / f"log-{i:04}.csv").write_text("")
    again()
    yield "at most 20 logs, none is lost that is not on a stick yet", len(logs()) == 20 and told()[7] == "0"
    for i in 10, 11, 12, 13: (l / f"log-{i:04}.copied").write_text("")
    (l / "log-0010.sum").write_text("")
    again()
    yield "then the oldest ones on a stick make room for three", told()[7] == "3" and "log-0028.csv" in logs() and "log-0013.csv" in logs() and not [x for x in logs() if x[4:8] in ("0010", "0011", "0012")]
    for i in range(14, 28): (l / f"log-{i:04}.csv").unlink()
    with open(l / "log-0028.csv", "wb") as f: f.truncate(70_000_000)
    again("")
    yield "large logs leave less room", told()[7] == "1" and "log-0028.csv" in logs() and "log-0013.csv" not in logs()
    (l / "log-0028.csv").unlink(); (l / "log-9999.csv").write_text(""); again()
    yield "numbers go on after 9999", "log-10000.csv" in logs()
    (d / "nologs").mkdir()
    yield "nothing to start at boot", subprocess.run(["ksh", here / "run.sh"], env={**os.environ, "CICTOOLS_ROOT": str(d), "APP": str(d / "nologs")}).returncode == 0


def lists():
    here = Path(__file__).resolve().parent.parent
    for sh in "/bin/ksh", "/bin/dash":
        d = Path(tempfile.mkdtemp()); (d / "tmp").mkdir()
        app = d / "mnt/hbdebug/cic-tools/apps/monitor"; l = app / "logs"; l.mkdir(parents=True)
        for f in "logs.sh", "sync.sh":
            (app / f).write_bytes((here / f).read_bytes())
        env = {**os.environ, "CICTOOLS_ROOT": str(d)}

        def run(name, out):
            subprocess.run([sh, app / name], env=env)
            return (d / "tmp" / out).read_text()
        listed = lambda: run("logs.sh", "cictools-logs.txt")
        copied = lambda: run("sync.sh", "cictools-sync.txt").strip()
        yield f"{sh}: no logs", listed() == "- No USB stick plugged in\n.\n" and copied() == ".Plug in a USB stick first"
        stick = d / "fs/usb0"; stick.mkdir(parents=True)
        yield "  nothing to copy", copied() == ".No logs yet" and listed() == "0 USB stick plugged in, no logs on it\n.\n"
        (l / "log-0002.csv").write_text("two"); (l / "log-0002.sum").write_text("2026-12-24_2015\n24 Dec 20:15, 3 min\nmore: 1\n")
        (l / "log-0010.csv").write_text("ten"); (l / "log-0010.sum").write_text("-\n48 s, 3.0 psi\n")
        (l / "log-0011.csv").write_text("eleven")
        ours = "log-0011 Log 11\nlog-0010 Log 10: 48 s, 3.0 psi\nlog-0002 24 Dec 20:15, 3 min\n"
        yield "  lists them, the newest first", listed() == "3 USB stick plugged in, no logs on it\n" + ours + ".\n"
        on = lambda: {x.name: x.read_text() for x in (stick / "MONITOR-LOGS").iterdir() if x.suffix != ".sum"}
        yield "  copies them with their date", copied() == ".3 logs saved to USB" and on() == {"log-0002-2026-12-24_2015.csv": "two", "log-0010.csv": "ten", "log-0011.csv": "eleven"}
        yield "  nothing is left behind in memory", not [x for x in (d / "tmp").iterdir() if x.name not in ("cictools-sync.txt", "cictools-logs.txt")]
        yield "  they stay on the CIC", len(list(l.glob("*.csv"))) == 3 and len(list(l.glob("*.copied"))) == 3
        sums = lambda: sorted(x.name for x in (stick / "MONITOR-LOGS").glob("*.sum"))
        yield "  and their summaries", sums() == ["log-0002-2026-12-24_2015.sum", "log-0010.sum"]
        yield "  a log on both is listed once, nothing is left to copy", listed() == "0 USB stick plugged in, 3 logs on it\n" + ours + ".\n"
        m = stick / "MONITOR-LOGS"
        (m / "log-0012-2026-12-25_0333.csv").write_text("car"); (m / "log-0012-2026-12-25_0333.sum").write_text("2026-12-25_0333\n25 Dec 03:33, 7 min\nHighest boost: 13.7 psi\n")
        (m / "log-0002.csv").write_text("two of another CIC"); (m / "my own.csv").write_text("x"); (m / "log-3 (2).csv").write_text("x")
        yield "  the stick's other logs come after them", listed() == "0 USB stick plugged in, 5 logs on it\n" + ours + "usb-4 USB: 25 Dec 03:33, 7 min\nusb-5 USB: Log 2\n.\n"
        yield "  with their summary in memory", (d / "tmp/cictools-usb-4.sum").read_text().endswith("13.7 psi\n") and not (d / "tmp/cictools-usb-5.sum").exists()

        # with an id it goes on until the page is left
        watch, out = d / "tmp/cictools-logs.watch", d / "tmp/cictools-logs.txt"
        watch.write_text("b\n")
        p = subprocess.Popen([sh, app / "logs.sh", "b"], env={**env, "LOOK_EVERY": "0.1"})

        def until(text):
            t0 = time.time()
            while time.time() - t0 < 5 and not out.read_text().startswith(text): time.sleep(0.05)
            return out.read_text().startswith(text)
        good = until("0 USB stick plugged in, 5"); (d / "fs").rename(d / "pulled")
        good = good and until("- No USB stick") and out.read_text() == "- No USB stick plugged in\n" + ours + ".\n"
        yield "  sees the stick go", good and not list((d / "tmp").glob("*usb-*"))
        (d / "pulled").rename(d / "fs")
        yield "  and come back", until("0 USB stick plugged in, 5") and p.poll() is None
        watch.write_text("-\n")
        try: p.wait(5)
        except subprocess.TimeoutExpired: p.kill()
        yield "  ends with the page", p.returncode == 0
        out.write_text("kept"); subprocess.run([sh, app / "logs.sh", "b"], env=env)
        yield "  one that comes too late does nothing", out.read_text() == "kept"
        for x in "log-0012-2026-12-25_0333.csv", "log-0012-2026-12-25_0333.sum", "log-0002.csv", "my own.csv", "log-3 (2).csv": (m / x).unlink()
        yield "  the second time copies nothing", copied() == ".Nothing new, the stick has them all" and len(on()) == 3
        (l / "log-0012.csv").write_text("twelve"); (stick / "MONITOR-LOGS/copying").write_text("cut off")
        yield "  counts what is not on it yet", listed().startswith("1 USB stick plugged in, 3 logs")
        yield "  only what is new", copied() == ".1 log saved to USB" and len(on()) == 4
        (l / "log-0010.csv").write_text("another CIC")
        yield "  another CIC's log with the same name is kept", copied() == ".1 log saved to USB" and on()["log-0010-a.csv"] == "another CIC" and on()["log-0010.csv"] == "ten"
        yield "  that one also only once", copied() == ".Nothing new, the stick has them all" and len(on()) == 5
        for x in "bcdefg": (stick / f"MONITOR-LOGS/log-0010-{x}.csv").write_text(x)
        (l / "log-0010.csv").write_text("number nine of them"); (l / "log-0010.copied").unlink()
        yield "  too many with one name are not marked as copied", copied().startswith(".Too many logs called log-0010") and not (l / "log-0010.copied").exists()
        for x in "bcdefg": (stick / f"MONITOR-LOGS/log-0010-{x}.csv").unlink()
        (l / "log-0010.csv").write_text("another CIC"); (l / "log-0010.copied").write_text("")
        (l / "log-0013.csv").write_text("thirteen"); (stick / "MONITOR-LOGS").chmod(0o555)
        yield "  a stick that can not be written to", copied() == ".Stick full or not working" and not (l / "log-0013.copied").exists()
        (stick / "MONITOR-LOGS").chmod(0o755)
        (d / "tmp/cictools-sync.txt").write_text("busy"); (d / "tmp/cictools-sync-lock").write_text("")
        yield "  one at a time", copied() == "busy" and len(on()) == 5
        (l / "log-0014.part").write_text("x")
        t0 = time.time()
        threading.Timer(1, lambda: (l / "log-0014.part").rename(l / "log-0014.csv")).start()
        yield "  waits for a log that was just stopped", "\nlog-0014 " in listed() and time.time() - t0 < 4


PARTS = [formulas, normal, few, changes, everything, *(grouping(x) for x in ("refused", "half", "cut", "too long", "swapped", "silent", "dropped")),
         grouping("answered", largest=4), culprit, recording, summary, below, too_long, page_gone, new_reader, engine_off, too_heavy, missing, silent, trouble, script, lists]


def run(part):
    began = time.time()
    try:
        return part.__qualname__, list(part()), time.time() - began
    except Exception as e:
        return part.__qualname__, [(f"{part.__qualname__} broke: {e!r}", False)], time.time() - began


if __name__ == "__main__":
    fails = count = 0
    with cf.ThreadPoolExecutor(len(PARTS)) as pool:
        for name, results, took in pool.map(run, PARTS):
            for what, good in results:
                print("ok  " if good else "FAIL", "monitor:", what)
                fails += not good
                count += 1
    print(f"{count - fails} of {count} good")
    sys.exit(fails != 0)
