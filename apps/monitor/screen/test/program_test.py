#!/usr/bin/env python3
"""Runs screen.sh and the screen program on the Mac against a fake CIC: program_test.py PROGRAM EMPTY_FOLDER [name of one test]
Everything the program takes has to be back at the end, whatever happens to it. Each test has its own CIC, they run side by side."""
import os, re, shutil, signal, struct, subprocess, sys, threading, time

PROGRAM, WORK = sys.argv[1:3]
ONLY = sys.argv[3] if len(sys.argv) > 3 else None
HERE = os.path.dirname(os.path.abspath(__file__))
FAST = 10
ORDER = (0, 6, 1, 3, 4, 5, 7, 2)
LAYERS = 8
CAMERA = 6
CONTROLLER, TURNS, COPY, SOUND = 0x9202000, 0x9204000, 0x9206000, 0x85b4444
MODE = CONTROLLER + 0xb4
PRESSES = TURNS + 0x94
REST = 'rest'
results = []


class Cic:
    def __init__(self, name, shell): # the program only takes short names like /proc/123
        self.shell, self.root = shell, os.path.join(WORK, name)
        self.app = self.root + '/mnt/hbdebug/cic-tools/apps/monitor'
        for d in ('/tmp', '/fs', '/proc/11', '/proc/77'):
            os.makedirs(self.root + d)
        os.makedirs(self.app + '/logs')
        shutil.copy(HERE + '/../../screen.sh', self.app)
        os.symlink(os.path.abspath(PROGRAM), self.app + '/screen')
        self.write(self.app + '/read.sh', 'echo "$1" >> "$CICTOOLS_ROOT/readers"\n')
        with open(self.root + '/screen', 'wb') as f:
            f.write(struct.pack('<8i', 0, 0, 1, 0, 0, 0, 0, 0) + struct.pack('<8i', 0, 0, 1279, 479, 0, 0, 1279, 479) * LAYERS)
            f.write(struct.pack('<8I', *ORDER) + bytes(5 * 4 + 1280 * 480 * 4 + 100))
        self.write(self.root + '/proc/11/name', 'usr/HBproject/CicHighEceUsaRoot')
        self.memory(11, 0x8040000, 0x464c457f); self.memory(11, 0x8040084, 0x466444); self.memory(11, 0x804009c, 0x84a7444)
        self.memory(11, SOUND, 0x842fb80); self.memory(11, SOUND + 8, 0x10017); self.memory(11, SOUND + 0x4c, 38); self.memory(11, SOUND + 0x60, 0)
        self.write(self.root + '/proc/77/name', 'usr/Hmi/bin/HmiMain')
        for at, v in ((0x8040000, 0x464c457f), (0x8040084, 0x1139924), (0x804009c, 0x917a924), (0x920fffc, 0),
                      (CONTROLLER, 0x917eb60), (MODE, 3), (CONTROLLER + 0x44, COPY), (COPY + 0x20, 100 << 16),
                      (TURNS, 0x920c874), (TURNS + 0x84, 100 << 16), (PRESSES, 0x920c830)):
            self.memory(77, at, v)
        self.position, self.presses = 100, 0
        self.values = {'oil': 100}
        self.words, self.ends, self.silent = 'Live', False, False
        self.count = 0
        self.page = 'M----'
        self.write(self.tmp('screen.page'), self.page)
        self.before = open(self.root + '/proc/77/as', 'rb').read()

    def tmp(self, name):
        return self.root + '/tmp/cictools-' + name

    @staticmethod
    def write(name, text):
        with open(name, 'w') as f:
            f.write(text)

    @staticmethod
    def read(name):
        try:
            with open(name) as f:
                return f.read()
        except OSError:
            return ''

    def has(self, name):
        return os.path.exists(self.tmp(name))

    def memory(self, pid, at, value=None):
        name = '%s/proc/%d/as' % (self.root, pid)
        f = os.open(name, os.O_RDWR | os.O_CREAT, 0o644)
        try:
            if value is None:
                return struct.unpack('<I', os.pread(f, 4, at))[0]
            os.pwrite(f, struct.pack('<I', value), at)
        finally:
            os.close(f)

    # the screen: on, view, order, bad, updates, hang, full, no_picture, dots
    def screen(self, at, value=None):
        f = os.open(self.root + '/screen', os.O_RDWR)
        try:
            if value is None:
                return struct.unpack('<i', os.pread(f, 4, at * 4))[0]
            os.pwrite(f, struct.pack('<i', value), at * 4)
        finally:
            os.close(f)

    def on(self, layer, value=None): return self.screen(layer, value)
    def order(self): return tuple(self.screen(72 + i) for i in range(LAYERS))
    def bad(self): return self.screen(80)
    def hang(self): self.screen(82, 1)
    def full(self): self.screen(83, 1)
    def no_picture(self): self.screen(84, 1)
    def picture(self): return open(self.root + '/screen', 'rb').read()[85 * 4:85 * 4 + 1280 * 480 * 4]
    def mode(self, value=None): return self.memory(77, MODE, value)
    def sound(self, value): self.memory(11, SOUND + 0x4c, value)

    def start(self, view=None):
        env = dict(os.environ, CICTOOLS_ROOT=self.root, FAST=str(FAST), ASAN_OPTIONS='detect_leaks=0:handle_segv=0')
        with open(self.root + '/errors', 'a') as e:
            return subprocess.Popen([self.shell, self.app + '/screen.sh'] + ([view] if view else []), env=env, stdout=e, stderr=e, stdin=subprocess.DEVNULL, start_new_session=True)

    # the reader: a new page now and then for as long as it is wanted
    def serve(self):
        want, ids = self.read(self.tmp('monitor.want')), self.read(self.root + '/readers').split()
        if self.silent or len(want) < 5 or not ids or want[0] != ids[-1]:
            return
        self.count = (self.count + 1) % 10
        shown = self.read(self.tmp('monitor.list')).split('\n')[0].split(',')
        text = '%s%d%s\n%s%s\n' % (want[0], self.count, '.' if self.ends else '+', self.words, ', recording' if want[2] == 'R' and 'full' not in self.words else '')
        for k in shown:
            v = self.values.get(k, 40 + self.count)
            text += '%s %s\n' % (k, 'x - -' if v is None else '%d -5 %d' % (v, max(v, 50)))
        page = text.encode().ljust(4095, b'\0') + str(self.count).encode()
        with open(self.tmp('monitor.txt'), 'r+b' if self.has('monitor.txt') else 'wb') as f:
            f.write(page)

    def until(self, what, seconds=8):
        end = time.time() + seconds
        while time.time() < end:
            self.serve()
            if what():
                return True
            time.sleep(0.015)
        return False

    def rest(self, seconds):
        self.until(lambda: False, seconds)

    def turn(self, by):
        self.position += by
        self.memory(77, TURNS + 0x84, (self.position & 0xffff) << 16)
        self.rest(0.08)

    def key(self, field, bits):
        for state in (1, 0):
            self.presses = (self.presses + 1) & 0xff
            self.memory(77, PRESSES + 0x90, field); self.memory(77, PRESSES + 0x94, bits); self.memory(77, PRESSES + 0x88, state)
            self.memory(77, PRESSES + 0x84, self.presses)
            self.rest(0.08)

    def press(self): self.key(0x1e, 1)
    def back(self): self.key(0, 2)
    def shows(self): return self.on(5) == 1 and self.mode() == 0
    def log(self): return self.read(self.tmp('screen.log'))
    def want(self): return self.read(self.tmp('monitor.want'))

    def kill(self, how):
        pid = int(self.read(self.tmp('screen.pid')) or 0)
        if pid < 2: raise RuntimeError('it does not run') # 0 would be this test itself
        os.kill(pid, how)


def ended(p):
    return p.poll() is not None


def all_back(c, p, mode=3, tidy=True, seconds=8):
    """What has to be true whatever happened"""
    yes = c.until(lambda: ended(p), seconds)
    wrong = []
    if not yes: wrong.append('still runs')
    if c.mode() != mode: wrong.append('knob in mode %d' % c.mode())
    if [c.on(i) for i in range(LAYERS)] != [0, 0, 1, 0, 0, 0, c.on(CAMERA), 0]: wrong.append('layers')
    if c.order() != ORDER: wrong.append('order %s' % (c.order(),))
    if c.bad(): wrong.append('%d mistakes' % c.bad())
    if tidy and [f for f in ('screen.own', 'screen.pid', 'screen.open', 'screen.logs') if c.has(f)]: wrong.append('files')
    now = bytearray(open(c.root + '/proc/77/as', 'rb').read())
    for at in (MODE, TURNS + 0x84, PRESSES + 0x84, PRESSES + 0x88, PRESSES + 0x90, PRESSES + 0x94, COPY + 0x20, CONTROLLER):
        now[at:at + 4] = c.before[at:at + 4]
    if now != c.before: wrong.append("HmiMain's memory")
    if 'Sanitizer' in c.read(c.root + '/errors'): wrong.append('sanitizer')
    if wrong: print('       %s: %s' % (c.root, ', '.join(wrong)))
    return not wrong


def opened(c, view=None):
    p = c.start(view)
    return p, c.until(c.shows)


def test_open(c, check):
    p, ok = opened(c)
    c.until(lambda: 'reader: Live' in c.log())
    check(ok and c.order() == (0, 6, 1, 3, 4, 7, 2, 5) and c.has('screen.own'), 'opens on layer 5, in front of all, and has the knob')
    check(c.until(lambda: c.read(c.tmp('monitor.list')).startswith('boost,boost_tgt,coolant,oil_press,intake,stft,ltft\nboost,boost_tgt,wgdc,')) and c.want()[0] == 'a', 'shows the first ready made set and logs the recommended values the first time')
    a = c.picture()
    check(c.until(lambda: a != c.picture()), 'the bar moves')
    c.press(); c.press()
    check(c.until(lambda: c.want()[2:3] == 'R'), 'record is two presses away')
    c.press(); c.press()
    check(c.until(lambda: c.want()[2:3] == '-'), '  and stop too')
    digit = c.want()[3]
    c.press(); c.turn(3); c.press(); c.turn(5); c.press()
    check(c.until(lambda: c.want()[3:4] not in ('', digit)), 'max is reset by the reader')
    digit = c.want()[4]
    c.back(); c.press(); c.turn(2); c.press(); c.turn(-2); c.press()
    check(c.until(lambda: c.read(c.tmp('monitor.list')).startswith('boost,boost_tgt,coolant,oil_press,intake,stft,ltft,rpm\n')) and c.until(lambda: c.want()[4:5] not in ('', digit)), 'another layout asks for more values')
    check(c.until(lambda: 'layout 3 + 3' in c.read(c.app + '/screen.txt')) and not os.path.exists(c.app + '/screen.new'), '  and is saved')
    c.memory(77, COPY + 0x20, 0)
    c.back()
    check(all_back(c, p) and c.memory(77, COPY + 0x20) >> 16 == c.position & 0xffff and c.want()[0] == '-', 'BACK closes it, everything is as before, the reader ends')
    p, ok = opened(c)
    check(ok and 'knob: still at' in c.log() and c.until(lambda: c.read(c.root + '/readers').split() == ['a', 'b']), 'opens again at once, with a new reader')
    check(c.until(lambda: c.read(c.tmp('monitor.list')).startswith('boost,boost_tgt,coolant,oil_press,intake,stft,ltft,rpm\n')), '  and the settings')
    c.kill(signal.SIGTERM)
    check(all_back(c, p) and c.want()[0] == '-', 'told to end: everything is as before')
    last = c.read(c.app + '/last.txt')
    check('CPU of 1000' in last and 'closed' in last and len(last) < 4000, 'how much work it was is on the hard disk')


def test_warm(c, check):
    c.values.update(oil=20, coolant=25, gearbox=15)
    asked = lambda: c.read(c.tmp('monitor.list')).split('\n')[0]
    p, ok = opened(c)
    check(ok and c.until(lambda: asked() == 'coolant,oil,gearbox,afr,stft,ltft') and 'warm up deck: on' in c.log(), 'cold oil: the warm up deck, and only its values are asked for')
    c.press(); c.press()
    check(c.until(lambda: c.want()[2:3] == 'R'), '  recording works there too')
    c.values.update(oil=89)
    c.rest(0.5)
    check('warm up deck: off' not in c.log(), '  still there just before it is warm')
    c.values.update(oil=90)
    check(c.until(lambda: asked() == 'boost,boost_tgt,coolant,oil_press,intake,stft,ltft') and c.want()[2:3] == 'R', 'warm oil: the usual deck by itself, the recording goes on')
    c.values.update(oil=60)
    c.rest(0.5)
    check(c.log().count('warm up deck') == 2, '  and it stays')
    c.back()
    check(all_back(c, p), '  BACK closes it as always')


def test_crash(c, check):
    p, ok = opened(c)
    c.kill(signal.SIGKILL)
    check(ok and all_back(c, p) and c.want()[0] == '-' and 'cleaned up' in c.log(), 'killed: screen.sh gives everything back')
    p, ok = opened(c)
    c.hang()
    ok = c.until(lambda: c.mode() == 3)
    c.screen(82, 0)
    check(ok and ('ended with 142' in c.log() or 'ended with 270' in c.log()) and c.until(c.shows), 'hangs: it is ended, everything is given back, and it opens once more')
    c.hang()
    ok = c.until(lambda: c.mode() == 3)
    c.screen(82, 0)
    check(ok and all_back(c, p) and c.log().count('ended with') == 3, '  a second time it stays closed')
    kept = [c.read(c.app + '/ended-%d.txt' % i) for i in (1, 2, 3, 4)]
    check('ended with' in kept[0] and all(kept[:3]) and not kept[3] and max(map(len, kept)) < 40000, '  the end of the log is on the hard disk, three at most')
    p, ok = opened(c)
    c.press(); c.press()
    os.kill(p.pid, signal.SIGKILL)
    check(c.until(lambda: c.mode() == 3) and c.until(lambda: not c.on(5)) and all_back(c, p, tidy=False), 'without screen.sh it closes by itself')
    p, ok = opened(c)
    check(ok, '  and can be opened again')
    os.killpg(p.pid, signal.SIGKILL)
    c.until(lambda: ended(p))
    check(c.mode() == 0 and c.on(5) == 1, 'both killed: nobody is left to tidy up')
    c.rest(0.1)
    taken = c.log().count('taken from')
    p = c.start()
    check(c.until(lambda: c.log().count('taken from') > taken) and c.shows() and c.log().count('cleaned up') == 4, '  the next start does')
    c.back()
    check(all_back(c, p), '  and closes as always')


def test_busy(c, check):
    def stands_still(seconds): # the iDrive takes all the time, as in its first minutes
        pid = int(c.read(c.tmp('screen.pid')))
        os.kill(pid, signal.SIGSTOP)
        time.sleep(seconds)
        try: os.kill(pid, signal.SIGCONT)
        except ProcessLookupError: pass
    p, ok = opened(c)
    c.until(lambda: 'Live' in c.log())
    stands_still(1.9) # the alarm comes after 1 s here
    check(ok and c.until(lambda: 'stood still for' in c.log()) and c.rest(0.5) is None and c.shows() and not ended(p), 'no time for 9 s: stays open and says so in the log')
    c.mode(2); c.rest(0.2)
    if c.mode() == 2: c.mode(3)
    check(c.until(c.shows) and not ended(p), 'the iDrive takes the knob back for a moment: stays open')
    c.back()
    check(all_back(c, p), '  and closes as always')
    os.unlink(c.tmp('knob'))
    c.mode(2)
    p = c.start()
    c.until(lambda: c.on(5) == 1)
    c.rest(0.1)
    c.mode(3)
    check(c.until(c.shows), 'the knob is only ready a little later: it looks again')
    c.back()
    check(all_back(c, p), '  and closes as always')
    os.unlink(c.tmp('knob'))
    c.mode(2)
    p = c.start()
    c.until(lambda: c.on(5) == 1)
    c.on(CAMERA, 1)
    check(c.until(lambda: c.on(5) == 0) and 'taken from' in c.log() and c.mode() == 2, 'the camera comes while the knob is looked for: hides at once')
    c.mode(3); c.on(CAMERA, 0)
    check(c.until(c.shows), '  and comes back with the knob')
    c.back()
    check(all_back(c, p), '  and closes as always')
    os.unlink(c.tmp('knob'))
    c.mode(2)
    p = c.start()
    check(all_back(c, p, mode=2) and 'the knob was not found' in c.log() and 'ended with 3' in c.log(), 'the knob is never ready: says why and closes')
    check(not [t for f in ('settings.h', 'gauges.h', 'graphs.h', 'warm.h', 'units.h', 'main.c') for t in re.findall(r'"([^"]*)"', re.sub(r'NOTE\([^;]*;|#include.*', '', open(os.path.join(HERE, '..', f)).read())) if re.search('knob|controller', t, re.I)], 'no text on the screen is about the knob')


def test_trouble(c, check):
    c.full()
    p = c.start()
    check(all_back(c, p) and 'taken from' not in c.log() and c.position == 100, 'no room in /tmp: takes nothing and closes')
    c.screen(83, 0)
    c.no_picture()
    p = c.start()
    check(all_back(c, p) and 'taken from' not in c.log(), 'no memory for the picture: closes')
    c.screen(84, 0)
    c.on(5, 1)
    p = c.start()
    check(c.until(lambda: c.on(4) == 1 and c.mode() == 0), 'takes the next layer when one is in use')
    c.back()
    c.until(lambda: ended(p))
    check(c.on(5) == 1 and not c.on(4), '  and leaves the other one alone')
    c.on(5, 0)
    p, ok = opened(c)
    c.memory(77, CONTROLLER, 0)
    check(ok and all_back(c, p, mode=0) and 'nothing to give back' in c.log(), 'HmiMain gone: writes nothing there and closes')
    c.memory(77, CONTROLLER, 0x917eb60); c.mode(3)
    p, ok = opened(c)
    c.mode(1)
    check(ok and all_back(c, p, mode=1), 'the iDrive goes to sleep: closes and leaves its mode alone')
    c.mode(3)
    os.unlink(c.tmp('knob'))
    c.memory(77, 0x8040084, 1)
    c.before = open(c.root + '/proc/77/as', 'rb').read()
    p = c.start()
    check(all_back(c, p) and 'HmiMain is not there' in c.log(), 'another software version: closes')


def test_hide(c, check):
    def hides(what, way, back_again):
        way()
        ok = c.until(lambda: c.mode() == 3 and not c.on(5) and not c.has('screen.own')) and c.order() == ORDER
        check(ok, 'makes way for ' + what)
        back_again()
        check(c.until(c.shows), '  and comes back')
    p, ok = opened(c)
    c.press(); c.press()
    check(c.until(lambda: c.want()[2:3] == 'R'), 'records')
    pages = lambda s: lambda: c.write(c.tmp('screen.page'), s)
    menu = subprocess.Popen(['sleep', '60'])
    hides('the camera', lambda: c.on(CAMERA, 1), lambda: c.on(CAMERA, 0))
    hides('another page', pages('-Y'), pages('MYF'))
    hides('the parking sensors', lambda: (c.sound(3), c.rest(0.3), c.sound(38)), lambda: c.sound(3))
    hides('the USB menu', lambda: c.write(c.tmp('menu.pid'), str(menu.pid)), lambda: menu.kill() or menu.wait())
    check(c.want()[2] == 'R' and len(c.read(c.root + '/readers').split()) == 1, 'the recording went on')
    c.on(CAMERA, 1)
    c.until(lambda: c.mode() == 3)
    c.rest(13)
    check(not ended(p), 'stays hidden for as long as it records')
    c.on(CAMERA, 0)
    c.until(c.shows)
    c.press(); c.press()
    c.write(c.tmp('screen.page'), '-V')
    check(all_back(c, p, seconds=16) and 'hidden for too long' in c.log(), 'closes when it is hidden for long without recording')
    c.write(c.tmp('screen.page'), 'M')
    p, ok = opened(c)
    c.key(0, 4)
    check(ok and all_back(c, p) and 'another key' in c.log(), 'any other key closes it')


def test_twice(c, check):
    p, ok = opened(c)
    q = c.start()
    c.until(lambda: ended(q))
    c.rest(0.3)
    check(ok and ended(q) and not c.has('screen.open') and c.shows() and len(c.read(c.root + '/readers').split()) == 1, 'opened twice: there is one')
    c.write(c.tmp('screen.page'), 'L')
    check(c.until(lambda: c.mode() == 3), 'hides on the page with the logs')
    q = c.start('graphs')
    check(c.until(c.shows) and 'opened once more with graphs' in c.log(), '  and comes back with the graphs from there')
    c.back()
    check(c.until(lambda: c.mode() == 3) and not ended(p), 'BACK there hides the gauges again')
    c.write(c.tmp('screen.page'), 'M')
    check(c.until(c.shows), '  until its own page is there')
    many = [c.start() for i in range(4)]
    c.until(lambda: all(ended(q) for q in many))
    c.back()
    check(all_back(c, p), 'closes as always')
    many = [c.start() for i in range(4)]
    c.until(c.shows)
    c.until(lambda: sum(ended(q) for q in many) == 3)
    check(c.shows() and c.log().count('== opened with') == 2, 'four starts at once: there is one')
    c.back()
    check(all(all_back(c, q) for q in many), '  and closes')


def test_reader(c, check):
    c.values = {'boost': None}
    p, ok = opened(c)
    c.until(lambda: 'Live' in c.log())
    c.press(); c.press()
    c.until(lambda: c.want()[2:3] == 'R')
    c.words = 'Live, log full'
    check(c.until(lambda: c.want()[2:3] == '-') and 'recording ended: No room' in c.log(), 'no room for a log: the recording ends and it says so')
    c.words = 'Live'
    c.press(); c.press()
    check(c.until(lambda: c.want()[2:3] == 'R'), '  it can be tried again')
    c.silent = True
    check(c.until(lambda: len(c.read(c.root + '/readers').split()) == 2), 'a reader that says nothing is started again')
    c.silent = False
    c.rest(0.5)
    check(c.want()[2] == 'R' and c.want()[0] == 'b', '  and the recording goes on')
    c.ends, c.words = True, 'Paused, the engine is off. Open again'
    check(all_back(c, p) and 'the reader ended' in c.log() and c.want()[0] == '-', 'closes a minute after the reader ended')


def test_load(c, check):
    c.write(c.root + '/load', '60 300')
    p, ok = opened(c)
    check(ok and c.until(lambda: 'pace 1' in c.log()) and c.until(lambda: 'pace 2' in c.log()), 'uses too much of the processor: slows down, twice')
    c.write(c.root + '/load', '10 300')
    check(c.until(lambda: 'pace 0' in c.log(), 15), '  and goes faster again once it is calm')
    c.write(c.root + '/load', '10 950')
    before = c.log().count('pace 1')
    check(c.until(lambda: c.log().count('pace 1') > before), 'the iDrive itself is busy: slows down too')
    c.press(); c.press()
    check(c.until(lambda: c.want()[2:3] == 'R', 1), '  the knob does not')
    c.back()
    check(all_back(c, p), '  and closes as always')


def test_long_drive(c, check):
    p, ok = opened(c)
    def stops_talking(n):
        c.silent = True
        came = c.until(lambda: len(c.read(c.root + '/readers').split()) == n)
        c.silent = False
        c.rest(0.3)
        return came
    check(ok and all([stops_talking(n) for n in (2, 3, 4)]), 'the reader stops talking three times: started again each time')
    c.rest(60 / FAST + 1)
    check(all([stops_talking(n) for n in (5, 6, 7)]) and not ended(p), '  after a minute of good work the count starts again')
    c.back()
    check(all_back(c, p), '  and closes as always')


def test_graphs(c, check):
    text = 'Time (s),Boost (psi),Engine speed (rpm)\n' + ''.join('%d.%02d,%d.0,%d\n' % (i // 5, i % 5 * 20, i % 15, 800 + i) for i in range(500))
    c.write(c.app + '/logs/log-0003.csv', text)
    c.write(c.app + '/logs/log-0003.sum', '2026-12-24_2015\n24 Dec 20:15, 2 min, 14.0 psi\nmore\n')
    c.write(c.app + '/logs/log-0004.part', text)
    os.makedirs(c.root + '/fs/usb0/MONITOR-LOGS')
    c.write(c.root + '/fs/usb0/MONITOR-LOGS/log-0003-2026-12-24_2015.csv', text)
    c.write(c.root + '/fs/usb0/MONITOR-LOGS/log-0009-2026-12-20_1200.csv', text)
    c.write(c.tmp('screen.page'), 'L')
    p, ok = opened(c, 'graphs')
    ok = ok and c.until(lambda: c.read(c.tmp('screen.logs')).endswith('.\n'))
    logs = c.read(c.tmp('screen.logs'))
    check(ok and logs.count('\n') == 4 and 'log-0003.csv 2026-12-24_2015 24 Dec 20:15, 2 min' in logs and '.part' not in logs, 'the logs of the CIC and of the stick are listed, not the one being recorded')
    c.rest(0.5)
    c.press()
    check(c.until(lambda: '500 rows, 2 values' in c.log()), 'a press opens the newest')
    c.turn(3); c.press(); c.turn(2); c.press(); c.back()
    c.rest(0.2)
    check(not ended(p) and not c.has('monitor.want') and not c.has('../readers'), 'nothing is asked from the car')
    c.back()
    check(all_back(c, p), 'BACK from the list closes it')
    c.write(c.tmp('screen.page'), 'M')
    p, ok = opened(c)
    c.press(); c.turn(1); c.press()
    check(c.until(lambda: 'log-0003' in c.read(c.tmp('screen.logs'))), 'Saved logs in the options opens the list')
    c.rest(0.4); c.press(); c.rest(0.3); c.back(); c.back(); c.rest(0.3)
    check(c.shows() and c.want()[0] != '-', 'back twice: the gauges, the reader went on')
    c.back()
    check(all_back(c, p), 'closes as always')


def run(short, name, test, shell):
    c = Cic(short, shell)
    lines = []

    def check(ok, what):
        lines.append(('ok  ' if ok else 'FAIL') + ' %s: %s' % (name, what))
        if not ok: lines.extend(['       %s, its log ends with:' % c.root] + ['         ' + line for line in c.log().split('\n')[-12:]])
    try:
        test(c, check)
    except Exception as e:
        check(False, 'stopped with %r' % e)
    results.append((shell, name, lines))


shells = [s for s in ('ksh', 'dash') if shutil.which(s)]
tests = [(n[5:], t) for n, t in list(globals().items()) if n.startswith('test_') and (not ONLY or n[5:] == ONLY)]
threads = [threading.Thread(target=run, args=(chr(97 + i) + s[0], n, t, s)) for i, (n, t) in enumerate(tests) for s in shells]
for t in threads: t.start()
for t in threads: t.join()
failed = 0
for shell, name, lines in sorted(results):
    for line in lines:
        failed += line.startswith('FAIL')
        print('%s (%s)' % (line, shell) if line[0] != ' ' else line)
sys.exit(1 if failed else 0)
