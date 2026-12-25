"""plays the CIC's service, the engine and the page and checks what monitor shows: monitor_test.py MONITOR_TEST"""
import concurrent.futures as cf
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

# id: (raw value, bytes)
IDLE = {0x58DD: (6000, 2), 0x4201: (25900, 2), 0x4AB0: (28000, 2), 0x4807: (2800, 2), 0x4300: (187, 1), 0x4402: (196, 2),
        0x586F: (2950, 2), 0x580F: (110, 1), 0x59D4: (12800, 2), 0x4650: (170, 1), 0x58EF: (20000, 2), 0x5889: (4096, 2),
        0x4A49: (-35, 2), 0x586A: (32000, 2)}
OFF = {**IDLE, 0x58DD: (12955, 2), 0x4807: (0, 2), 0x586F: (964, 2), 0x5889: (65535, 2), 0x586A: (25200, 2)}


def frame(body):
    return struct.pack(">H", len(body) + 2) + body


class Car:
    values, network, silent = IDLE, b"\x03\x04", False
    drop_after = 0

    def __init__(self):
        self.bad, self.asked, self.calls = [], [], 0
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
            if tester != 0xF7 or q[0] != 0x22 or len(q) != 3 or (module, q) != (0x10, b"\x22\xf1\x50") and module != 0x12:
                self.bad.append(m.hex())
            v = q[1] << 8 | q[2]
            if module == 0x12:
                self.asked.append(v)
                n += 1
                if self.silent:
                    continue
                if self.drop_after and self.calls == 2 and n == self.drop_after:
                    return
            a = b"\x62\xf1\x50\x0f\x13\x10" if module == 0x10 else self.engine(v)
            c.sendall(frame(b"\x02\xdb\0\0\x06\xf7\0\x50\x0c\0" + bytes([module, tester]) + a))


class EngineOff(Car):
    values = OFF


class Missing(Car):
    values = {k: v for k, v in IDLE.items() if k not in (0x59D4, 0x4650)}


class NoPressureOutside(Car):
    values = {k: v for k, v in IDLE.items() if k != 0x4201}


class Silent(Car):
    silent = True


class NetworkOff(Car):
    network = b"\x03\x05"


class Drops(Car):
    drop_after = 30


class Pull(Car):
    """boost goes up and down again"""
    n = 0

    def engine(self, v):
        if v == 0x58DD:
            self.n += 1
            return b"\x62\x58\xdd" + (26000 if 3 <= self.n <= 5 else 6000).to_bytes(2, "big")
        return super().engine(v)


class GoesQuiet(Car):
    def engine(self, v):
        self.silent = len(self.asked) > 40
        return super().engine(v)


IDLE_ROWS = ["Live", "Boost: -7.9 psi (max -7.9)", "Boost target: 1.2 psi", "Engine speed: 700 rpm", "Coolant: 92 C", "Oil temperature: 99 C",
             "Oil pressure: 28 psi", "Intake air: 35 C", "Charge air: 27 C", "Gearbox: 80 C", "Fuel rail: 1450 psi", "Air fuel ratio: 14.7",
             "Ignition timing: -3.5 deg", "Battery: 14.0 V"]
EMPTY = ["Boost: --", "Coolant: --", "Battery: --"]


class Page:
    def __init__(self, car, env=None):
        d = Path(tempfile.mkdtemp())
        self.out, self.want, self.log = d / "out", d / "want", d / "log"
        self.id, self.alive, self.rec, self.trace = "c", True, "-", "F"
        self.beat = 0
        self.tell()
        self.p = subprocess.Popen([sys.argv[1], self.out, self.want, self.log, "c", str(car.port if car else 1)], env={**os.environ, **(env or {})})
        threading.Thread(target=self.keep_telling, daemon=True).start()

    def tell(self):
        self.beat = (self.beat + 1) % 10
        with open(self.want, "r+b" if self.want.exists() else "wb") as f:
            f.write(f"{self.id}{self.beat}{self.rec}{self.trace}".encode().ljust(32, b"\0"))

    def keep_telling(self):
        while self.p.poll() is None:
            if self.alive:
                self.tell()
            time.sleep(0.3)

    def rows(self):
        b = self.out.read_bytes() if self.out.exists() else b""
        if len(b) != 1024 or b[1] != b[-1] or b[:1] != b"c":
            return None, []
        t = b[4:].split(b"\0")[0].decode().split("\n")
        assert t[-1] == "" and len(t) == 15 and all(len(x) < 48 for x in t), t
        return chr(b[2]), t[:-1]

    def wait(self, good, s=12):
        end = time.time() + s
        while time.time() < end:
            if good(*self.rows()):
                return True
            time.sleep(0.01)
        return False

    def ends(self, s):
        try:
            return self.p.wait(s) == 0
        except subprocess.TimeoutExpired:
            self.p.kill()
            return False


def has(*lines):
    return lambda over, rows: all(x in rows for x in lines)


def normal():
    car = Car(); p = Page(car)
    yield "every row of an idling engine", p.wait(lambda o, r: r == IDLE_ROWS and o == "+")
    time.sleep(3)
    quick, slow = car.asked.count(0x58DD), car.asked.count(0x4300)
    yield "quick values are read more often than slow ones", quick > 3 * slow > 0
    p.id = "-"
    yield "stops when the page is left", p.ends(1.5) and "the page was left" in p.log.read_text()
    yield "only asks for values", not car.bad
    yield "logs the page events", "page events F" in p.log.read_text() and "58DD=6000" in p.log.read_text()


def chosen_rows():
    car = Car(); p = Page(car, {"ROWS": "ma"})
    yield "only boost and battery chosen", p.wait(has("Live", IDLE_ROWS[1], IDLE_ROWS[13], "Coolant: --", "Fuel rail: --"))
    time.sleep(1)
    yield "the others are not read", set(car.asked) == {0x58DD, 0x4201, 0x4807, 0x586A}
    yield "the chosen slow ones take turns", car.asked.count(0x586A) > 3 and car.asked.count(0x4201) > 3
    p.id = "-"; p.ends(2)
    car = Car(); p = Page(car, {"ROWS": "-------------"})
    yield "nothing chosen still knows whether the engine runs", p.wait(has("Live")) and set(car.asked) == {0x4807}
    p.id = "-"
    yield "  and stops", p.ends(2)


def recording():
    t = Path(tempfile.mkdtemp()) / "log-01.part"
    p = Page(Pull(), {"ROWS": "cak----------", "TABLE": str(t)})
    p.wait(has("Live"))
    yield "no log until it is asked for", not t.exists()
    p.rec = "R"
    yield "says it records", p.wait(has("Live, recording"))
    time.sleep(4)
    yield "the disk is left alone while it records", not t.exists()
    p.rec = "-"
    yield "stops recording", p.wait(has("Live")) and t.exists()
    rows = [x.split(",") for x in t.read_text().splitlines()]
    yield "a table of the chosen values in their order", rows[0] == ["Time (s)", "Engine speed (rpm)", "Boost (psi)", "Air fuel ratio"] and rows[1][1:] == ["700", rows[1][2], "14.7"]
    times = [float(r[0]) for r in rows[1:]]
    yield "  with the time of each row", len(times) > 4 and times == sorted(times) and 3 < times[-1] < 9 and all(len(r) == 4 for r in rows)
    n = len(rows); p.rec = "R"
    p.wait(has("Live, recording")); time.sleep(0.5); p.id = "-"
    yield "leaving the page saves the rest", p.ends(2) and len(t.read_text().splitlines()) > n and t.read_text().count("Time") == 1

    p = Page(Car(), {"SMALL": "1", "TABLE": str(t.with_name("small"))}); p.rec = "R"
    p.wait(has("Live, recording")); time.sleep(4); p.rec = "-"; p.wait(has("Live")); p.rec = "R"
    yield "a log has a largest size, the page goes on", p.wait(has("Live, log full", IDLE_ROWS[1]))
    p.id = "-"; p.ends(2)
    for what, where in (("no place left", ""), ("no folder", "/nowhere/log")):
        p = Page(Car(), {"TABLE": where}); p.rec = "R"
        p.wait(has("Live, recording") if where else has("Live, log full")); time.sleep(3.5); p.rec = "-"; time.sleep(1); p.rec = "R"
        yield what + ", the page goes on", p.wait(has(IDLE_ROWS[1])) and p.p.poll() is None
        p.id = "-"
        yield "  and stops", p.ends(2)


def summary():
    d = Path(tempfile.mkdtemp())
    (d / "clock").write_text("2026-12-24 20:15")
    env = {"ROWS": "abcfjkl", "TABLE": str(d / "t"), "SUMMARY": str(d / "s"), "CLOCK": str(d / "clock")}

    class Drive(Pull):
        """boost climbs to 14.8 psi and falls, everything else moves with it"""
        def engine(self, v):
            self.n = getattr(self, "n", 0) + (v == 0x58DD)
            x = max(0, 1 - abs(self.n - 25) / 15)
            now = {0x58DD: 6000 + int(20000 * x), 0x4AB0: 58000 if x > 0.3 else 28000, 0x4807: 2800 + int(20000 * x), 0x58EF: 40000 - int(10000 * x),
                   0x5889: 4096 - int(800 * x), 0x4A49: 120 - int(100 * x), 0x586F: 2950 + int(2000 * x)}
            return b"\x62" + v.to_bytes(2, "big") + now[v].to_bytes(2, "big") if v in now else Car.engine(self, v)

    p = Page(Drive(), env); p.rec = "R"
    p.wait(has("Live, recording")); time.sleep(8); p.id = "-"
    yield "ends with a summary", p.ends(3) and (d / "s").exists()
    t = (d / "s").read_text().split("\n")
    yield "  when it began, for the file name", t[0] == "2026-12-24_2015"
    yield "  a title", t[1].startswith("24 Dec 20:15, ") and t[1].endswith(" s, 14.8 psi")
    rows = dict(x.split(": ") for x in t[2:-1] if ": " in x)
    table = [x.split(",") for x in (d / "t").read_text().splitlines()][1:]
    boost = [float(r[1]) for r in table if r[1]]
    yield "  the highest boost and its speed", rows["Highest boost"] == f"{max(boost)} psi at {next(r[3] for r in table if r[1] == str(max(boost)))} rpm"
    under = [r for r in table if r[1] and float(r[1]) >= 5]
    yield "  the lowest fuel rail under boost", rows["Lowest fuel rail under boost"] == f"{min(int(r[5]) for r in under)} psi"
    yield "  the leanest under boost", rows["Leanest air fuel ratio under boost"] == str(max(float(r[6]) for r in under))
    yield "  the lowest oil pressure at speed", rows["Lowest oil pressure over 3000 rpm"].endswith(" psi")
    yield "  every line fits the page", all(len(x) < 48 for x in t)
    yield "  nothing but values", len(rows) == len(t) - 3 and "|" not in "".join(t)

    (d / "clock").unlink()
    p = Page(Car(), {**env, "ROWS": "d", "TABLE": str(d / "t2"), "SUMMARY": str(d / "s2")}); p.rec = "R"
    p.wait(has("Live, recording")); time.sleep(4); p.id = "-"; p.ends(3)
    t = (d / "s2").read_text().split("\n")
    yield "without the car's clock or boost", t[0] == "-" and t[1].endswith(" s") and t[2:] == ["Highest coolant: 92 C", ""]
    p = Page(Car(), {**env, "TABLE": str(d / "t3"), "SUMMARY": str(d / "s3")}); p.rec = "R"
    p.wait(has("Live, recording")); time.sleep(0.5); p.id = "-"; p.ends(3)
    yield "a slip of a second leaves no log", not (d / "t3").exists() and not (d / "s3").exists()


def below():
    d = Path(tempfile.mkdtemp())

    class Leak(Pull):
        """boost gets to its target, then falls 4 psi short"""
        def engine(self, v):
            self.n = getattr(self, "n", 0) + (v == 0x58DD)
            now = {0x4AB0: 52000, 0x58DD: 15000 if self.n < 8 else 26000 if self.n < 14 else 22500}
            return b"\x62" + v.to_bytes(2, "big") + now[v].to_bytes(2, "big") if v in now else Car.engine(self, v)

    p = Page(Leak(), {"ROWS": "ba", "TABLE": str(d / "t"), "SUMMARY": str(d / "s")}); p.rec = "R"
    p.wait(has("Live, recording")); time.sleep(5); p.id = "-"; p.ends(3)
    yield "most below target leaves out the turbo getting going", "Most below boost target: 4.0 psi" in (d / "s").read_text() or print((d / "s").read_text())


def too_long():
    p = Page(Car(), {"SHORT": "1"})
    yield "ends by itself after a long time", p.wait(lambda o, r: o == "." and r[0].startswith("Paused after")) and p.ends(1)


def page_gone():
    p = Page(Car())
    p.wait(has("Live"))
    p.alive = False
    yield "stops by itself when the page is gone", p.ends(9) and "the page is gone" in p.log.read_text()


def new_reader():
    p = Page(Car())
    p.wait(has("Live"))
    p.id = "d"
    yield "makes room for a newer reader", p.ends(1.5)


def engine_off():
    p = Page(EngineOff())
    yield "engine off", p.wait(has("Live, engine off", "Boost: 0.0 psi (max 0.0)", "Oil pressure: 0 psi", "Air fuel ratio: --", "Battery: 12.3 V"))
    p.id = "-"; p.ends(2)
    p = Page(EngineOff(), {"OFF_LIMIT": "1"})
    yield "  leaves a parked car alone after a while", p.wait(lambda o, r: o == "." and r[0].startswith("Paused")) and p.ends(1)


def missing():
    p = Page(Missing())
    yield "values this engine does not have", p.wait(has("Live", "Charge air: not available", "Gearbox: not available", "Coolant: 92 C"))
    car = NoPressureOutside(); p2 = Page(car)
    yield "no outside pressure, no made up boost", p2.wait(has("Live", "Boost: not available", "Oil pressure: not available", "Coolant: 92 C"))
    time.sleep(1)
    yield "  and a refused value is asked once", car.asked.count(0x4201) == 1
    p.id = p2.id = "-"
    yield "  both stop", p.ends(2) and p2.ends(2)


def silent():
    p = Page(Silent())
    yield "ignition off", p.wait(has("No answer. Turn the ignition on", *EMPTY))
    p.id = "-"
    yield "  stops", p.ends(2)
    p = Page(NetworkOff())
    yield "network off", p.wait(has("No answer. Turn the ignition on", *EMPTY))
    p.id = "-"
    yield "  stops while it waits", p.ends(2)
    p = Page(None)
    yield "no service", p.wait(has("No answer. Turn the ignition on", *EMPTY))
    p.id = "-"
    yield "  stops", p.ends(2)


def trouble():
    car = Drops(); p = Page(car)
    yield "a lost connection comes back", p.wait(lambda o, r: car.calls >= 3 and r == IDLE_ROWS)
    p.id = "-"; p.ends(2)
    p = Page(GoesQuiet())
    p.wait(has("Live"))
    yield "no old numbers once the engine goes quiet", p.wait(has("No answer. Turn the ignition on", *EMPTY))
    p.id = "-"; p.ends(2)


def pull():
    p = Page(Pull())
    yield "boost", p.wait(has("Boost: 14.8 psi (max 14.8)"))
    yield "keeps the highest boost", p.wait(has("Boost: -7.9 psi (max 14.8)"))
    p.id = "-"; p.ends(2)


def script():
    d = Path(tempfile.mkdtemp()); (d / "tmp").mkdir()
    here = Path(__file__).resolve().parent.parent
    (d / "read.sh").write_bytes((here / "read.sh").read_bytes())
    (d / "monitor").write_text('#!/bin/sh\necho "$2 $3 $4 $5 $6 $7 $8 $LD_LIBRARY_PATH" > "$1"\n[ -n "$6" ] && [ -z "$NO_LOG" ] && echo data > "$6"\nexit 0\n')
    (d / "monitor").chmod(0o755)
    t, l = f"{d}/tmp/cictools-monitor", d / "logs"
    logs = lambda: sorted(x.name for x in l.iterdir())
    again = lambda **more: subprocess.run(["ksh", d / "read.sh", "b", "ca"], env={**os.environ, "CICTOOLS_ROOT": str(d), **more})
    again()
    yield "the script starts it with its files, its id, the rows and BMW's libraries", Path(t + ".txt").read_text().startswith(f"{t}.want {t}.log b ca {l}/log-0001.part {l}/log-0001.sum {t}.clock /usr/lib:")
    yield "a finished log is a csv", logs() == ["log-0001.csv"]
    again(NO_LOG="1")
    yield "nothing recorded, no log", logs() == ["log-0001.csv"]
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
    yield "at most 20 logs, none is lost that is not on a stick yet", len(logs()) == 20 and f" b ca   {t}.clock " in Path(t + ".txt").read_text()
    (l / "log-0010.copied").write_text(""); (l / "log-0010.sum").write_text(""); (l / "log-0011.copied").write_text("")
    again()
    yield "then the oldest one on a stick makes room", "log-0028.csv" in logs() and "log-0011.csv" in logs() and not [x for x in logs() if "0010" in x]
    [(l / f"log-{i:04}.csv").unlink() for i in range(12, 16)]; (l / "log-9999.csv").write_text(""); again()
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


fails = 0
with cf.ThreadPoolExecutor() as pool:
    for results in pool.map(lambda f: list(f()), (normal, chosen_rows, recording, summary, below, too_long, page_gone, new_reader, engine_off, missing, silent, trouble, pull, script, lists)):
        for what, good in results:
            print("ok  " if good else "FAIL", "monitor:", what)
            fails += not good
sys.exit(fails != 0)
