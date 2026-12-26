#!/usr/bin/env python3
"""Runs screen.sh and the screen program on the Mac against a fake CIC: program_test.py PROGRAM EMPTY_FOLDER [name of one test]
Everything the program takes has to be back at the end, whatever happens to it. Each test has its own CIC, they run side by side."""
import os, re, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + '/../../../../shared/test')
from cic import *


class Monitor(Cic):
    def prepare(self):
        os.makedirs(self.app + '/logs')
        self.write(self.app + '/read.sh', 'echo "$1" >> "$CICTOOLS_ROOT/readers"\n')
        self.values = {'oil': 100}
        self.words, self.ends, self.silent = 'Live', False, False
        self.count = 0

    def want(self): return self.read(self.tmp('monitor.want'))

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
    c.cut_off(); c.rest(0.3)
    c.connect(OTHER_TURNS); c.rest(0.3)
    c.press(); c.press()
    check('turns moved' in c.log() and c.until(lambda: c.want()[2:3] == 'R'), 'the iDrive connects to its knob again: it works where it is now')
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
    check(all_back(c, p, mode=2) and 'the knob is not free' in c.log() and 'ended with 3' in c.log(), 'the knob is never ready: says why and closes')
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
    c.memory(77, CONTROLLER, 0); c.hmi(0)
    check(ok and all_back(c, p, mode=0) and 'nothing to give back' in c.log(), 'HmiMain gone: writes nothing there and closes')
    c.memory(77, CONTROLLER, 0x917eb60); c.hmi(1); c.mode(3)
    p, ok = opened(c)
    c.mode(1)
    check(ok and all_back(c, p, mode=1), 'the iDrive goes to sleep: closes and leaves its mode alone')
    c.mode(3)
    os.unlink(c.tmp('knob'))
    c.memory(77, 0x8040084, 1)
    c.before = open(c.root + '/proc/77/as', 'rb').read()
    p = c.start()
    check(all_back(c, p) and 'HmiMain is not there' in c.log(), 'another software version: closes')


def test_writer(c, check):
    f = c.writer() # another program of ours has the knob
    p = c.start()
    c.until(lambda: 'another program' in c.log())
    c.rest(0.5)
    check(not ended(p) and c.mode() == 3 and c.log().count('another program') == 1, 'another program writes to HmiMain: waits')
    f.close()
    check(c.until(c.shows) and not c.writer_is_free(), '  and has the knob as soon as that ends')
    c.back()
    check(all_back(c, p), '  and closes as always')


def test_hide(c, check):
    def hides(what, way, back_again):
        way()
        ok = c.until(lambda: c.mode() == 3 and not c.on(5) and not c.has('screen.own')) and c.order() == ORDER and c.writer_is_free()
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


run_all(Monitor, [(n[5:], t) for n, t in list(globals().items()) if n.startswith('test_')])
