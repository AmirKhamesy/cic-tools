#!/usr/bin/env python3
"""Runs screen.sh and the fault code screen on the Mac against a fake CIC: program_test.py PROGRAM EMPTY_FOLDER [name of one test]
Everything the program takes has to be back at the end, whatever happens to it."""
import os, re, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + '/../../../../shared/test')
from cic import *

FOUND = '? 12\n? 18\n> 12\t0\t2\n+ 12\t1\n- A\t0\t102A3B\t0\tP0100\tAir mass meter\tNo current.\tPlug\tLook\t\n> 18\t1\t2\n+ 18\t1\n= 1 fault in 1 module\n.\n'


class Codes(Cic):
    app_name, files, pid, page = 'codes', 'codes', 'codes-screen.pid', 'C----'

    def prepare(self):
        for name in ('read', 'clear'):
            self.write(self.app + '/%s.sh' % name, 'echo "%s $*" >> "$CICTOOLS_ROOT/started"\n' % name)

    def started(self): return self.read(self.root + '/started').splitlines()
    def checks(self): return len([s for s in self.started() if s.startswith('read')])

    def tell(self, text): # the reader found something
        with open(self.tmp('codes.txt'), 'a') as f:
            f.write(text)

    def ended_well(self, text, words): # the reader is done
        n = self.log().count(words)
        self.tell(text)
        return self.until(lambda: self.log().count(words) > n)


def checking(c): # opened, and a check of all modules has begun
    n = c.checks()
    p, ok = opened(c)
    if 'shows the last check' in c.log(): # to the first page
        c.turn(-9); c.press()
    c.press()
    return p, ok and c.until(lambda: c.checks() > n)


def checked(c): # and is done
    p, ok = checking(c)
    return p, ok and c.ended_well(FOUND, 'check ended: 1 error')


def test_check(c, check):
    p, ok = opened(c)
    c.rest(0.3)
    a = c.picture()
    c.rest(0.4)
    check(ok and c.checks() == 0 and a == c.picture() and c.order() == (0, 6, 1, 3, 4, 7, 2, 5) and c.has('codes.own'), 'opens in front of all, has the knob, and waits to be told what to check')
    c.press()
    check(c.until(lambda: c.started() == ['read read']), 'one press checks all modules')
    a = c.picture()
    check(c.until(lambda: a != c.picture()), 'the bar moves')
    c.tell(FOUND[:20])
    c.rest(0.3)
    a = c.picture()
    ok = c.ended_well(FOUND[20:], 'check ended: 1 error in 1 module')
    check(ok and c.until(lambda: a != c.picture()), 'shows what the reader finds')
    c.rest(0.2)
    a = c.picture()
    c.rest(0.4)
    check(a == c.picture(), '  then nothing moves any more')
    c.press(); c.press(); c.back(); c.back(); c.rest(0.2)
    check(a == c.picture() and not ended(p), 'the module, the fault, and back again')
    c.turn(-1); c.press(); c.turn(1); c.press()
    c.rest(0.2)
    c.turn(1); c.press(); c.turn(-9); c.press()
    check(c.until(lambda: c.started()[1:] == ['read read 12']), 'a new check of one module only')
    ok = c.ended_well('? 12\n> 12\t0\t1\n+ 12\t1\n= No faults found\n.\n', 'check ended: No errors found')
    c.memory(77, COPY + 0x20, 0)
    c.back()
    check(ok and all_back(c, p) and c.memory(77, COPY + 0x20) >> 16 == c.position & 0xffff, 'BACK closes it, everything is as before')
    p, ok = opened(c)
    c.rest(0.3)
    check(ok and c.checks() == 2 and 'shows the last check' in c.log() and 'knob: still at' in c.log(), 'opened again: at once, with the last check')
    c.kill(signal.SIGTERM)
    check(all_back(c, p), 'told to end: everything is as before')


def test_choose(c, check):
    p, ok = opened(c)
    c.turn(1); c.press()
    check(ok and c.until(lambda: c.started() == ['read find']), 'choosing asks for the modules')
    check(c.ended_well('= Looking for modules\n? 12\n? 18\n= 2 modules found\n.\n', 'search ended'), '  lists them')
    c.turn(2); c.press(); c.turn(-9); c.press()
    check(c.until(lambda: c.started()[1:] == ['read read 18']), '  and only the chosen one is checked')
    c.back()
    check(all_back(c, p), 'closed meanwhile: the reader is left alone')


CLEARED = '? 12\n> 12\t0\t1\nx 12\t1\n+ 12\t1\n= 1 code cleared\n.\n'


def test_clear(c, check):
    p, ok = checked(c)
    c.turn(-2); c.press(); c.press()
    c.turn(-1); c.rest(0.2)
    check(ok and len(c.started()) == 1, 'Clear codes and Cancel: nothing is cleared')
    c.press(); c.turn(9); c.press()
    check(c.until(lambda: c.started()[1:] == ['clear 12']), 'only the module with codes is cleared, after the question')
    c.tell(CLEARED[:20])
    c.back()
    check(all_back(c, p) and len(c.started()) == 2, 'BACK closes the screen, the clear goes on')
    c.tell(CLEARED[20:])
    p, ok = opened(c)
    check(ok and c.until(lambda: 'shows the last check' in c.log()) and len(c.started()) == 2, '  opened again: shows how it went')
    c.back()
    check(all_back(c, p), '  and closes as always')
    p, ok = checked(c)
    c.press(); c.turn(-1); c.press(); c.turn(9); c.press()
    check(ok and c.until(lambda: c.started()[-1] == 'clear 12'), 'one module is cleared from its page')
    check(c.ended_well('? 12\n! E\n= Turn the engine off first\n.\n', 'not cleared: E'), '  not while the engine runs')
    c.back()
    check(all_back(c, p), '  and closes as always')


def test_save(c, check):
    p, ok = checked(c)
    c.turn(-9); c.press(); c.back()
    c.rest(0.3)
    check(ok and 'saving' not in c.log() and not c.has('codes.report') and not ended(p), 'without a USB drive there is nothing to press')
    os.makedirs(c.root + '/fs/usb0')
    c.write(c.tmp('codes.when'), '2026-12-25 18:20')
    a = c.picture()
    check(c.until(lambda: 'USB plugged in' in c.log()) and c.until(lambda: a != c.picture()), 'a drive is noticed')
    c.turn(-9); c.press()
    folder = c.root + '/fs/usb0/FAULT-CODES'
    check(c.until(lambda: 'saved: Saved to USB' in c.log()) and any('102A3B / P0100' in c.read(folder + '/' + n) for n in os.listdir(folder)) and not c.has('codes.report'), 'the report is on it')
    os.rename(c.root + '/fs/usb0', c.root + '/fs/gone')
    check(c.until(lambda: 'USB gone' in c.log()), 'pulling it out is noticed too')
    os.rename(c.root + '/fs/gone', c.root + '/fs/usb0')
    c.until(lambda: c.log().count('USB plugged in') == 2)
    c.turn(-9)
    c.screen(83, 1)
    c.press()
    c.rest(0.3)
    check(not ended(p) and c.log().count('saved:') == 1, 'no room in /tmp: goes on')
    c.screen(83, 0)
    c.back()
    check(all_back(c, p) and c.until(lambda: not c.has('codes.usb')), '  and closes as always')


def test_crash(c, check):
    p, ok = checked(c)
    c.kill(signal.SIGKILL)
    check(ok and all_back(c, p) and 'cleaned up' in c.log() and 'ended with' in c.read(c.app + '/ended.txt'), 'killed: screen.sh gives everything back and keeps the log')
    p, ok = opened(c)
    c.hang(); c.turn(1)
    ok = c.until(lambda: c.mode() == 3)
    c.screen(82, 0)
    check(ok and c.until(c.shows) and c.checks() == 1, 'hangs: it is ended, everything is given back, and it opens once more with the last check')
    c.hang(); c.turn(1)
    ok = c.until(lambda: c.mode() == 3)
    c.screen(82, 0)
    check(ok and all_back(c, p), '  a second time it stays closed')
    p, ok = opened(c)
    os.killpg(p.pid, signal.SIGKILL)
    c.until(lambda: ended(p))
    check(ok and c.mode() == 0 and c.on(5) == 1, 'both killed: nobody is left to tidy up')
    c.rest(0.1)
    taken = c.log().count('taken from')
    p = c.start()
    check(c.until(lambda: c.log().count('taken from') > taken) and c.shows(), '  the next start does')
    c.back()
    check(all_back(c, p), '  and closes as always')


def test_trouble(c, check):
    c.full()
    p = c.start()
    check(all_back(c, p) and 'taken from' not in c.log(), 'no room in /tmp: takes nothing and closes')
    c.screen(83, 0)
    c.no_picture()
    p = c.start()
    check(all_back(c, p) and 'taken from' not in c.log(), 'no memory for the picture: closes')
    c.screen(84, 0)
    p, ok = opened(c)
    c.memory(77, CONTROLLER, 0); c.hmi(0)
    check(ok and all_back(c, p, mode=0) and 'nothing to give back' in c.log(), 'HmiMain gone: writes nothing there and closes')
    c.memory(77, CONTROLLER, 0x917eb60); c.hmi(1); c.mode(3)
    p, ok = opened(c)
    c.mode(1)
    check(ok and all_back(c, p, mode=1), 'the iDrive goes to sleep: closes and leaves its mode alone')
    os.unlink(c.tmp('knob'))
    c.mode(2)
    p = c.start()
    check(all_back(c, p, mode=2) and 'the knob is not free' in c.log(), 'the knob is never ready: says why and closes')
    c.mode(3)
    c.memory(77, 0x8040084, 1)
    c.before = open(c.root + '/proc/77/as', 'rb').read()
    p = c.start()
    check(all_back(c, p) and 'HmiMain is not there' in c.log(), 'another software version: closes')
    words = [t for f in ('car.h', 'report.h', 'view.h', 'main.c') for t in re.findall(r'"([^"]*)"', re.sub(r'NOTE\([^;]*;|#include.*', '', open(os.path.join(HERE, '..', f)).read()))]
    check(not [w for w in words if re.search('knob|controller', w, re.I)], 'no text on the screen is about the knob')


def test_busy(c, check):
    c.mode(2) # the iDrive has just started, nothing is where it will be
    c.memory(77, CONTROLLER, 0); c.memory(77, SENDER, 0)
    p = c.start()
    ok = c.until(lambda: c.on(5) == 1)
    c.rest(0.3)
    a = c.picture()
    check(ok and not ended(p) and c.until(lambda: a != c.picture()), 'opened while the iDrive starts: waits, and something moves')
    c.memory(77, CONTROLLER, 0x917eb60)
    c.rest(0.6)
    check(not ended(p) and c.mode() == 2, '  the knob is not connected yet: waits on')
    c.memory(77, SENDER, TURNS - 0x754); c.mode(3)
    check(c.until(c.shows) and c.log().count('== opened') == 1, '  then it is there at once')
    c.press()
    check(c.until(lambda: c.checks() == 1), '  and works')
    c.ended_well(FOUND, 'check ended: 1 error')
    c.back(); all_back(c, p)
    p, ok = opened(c)
    c.cut_off(); c.rest(0.3)
    check(ok and not ended(p), 'the iDrive loses its knob: stays open')
    c.connect(OTHER_TURNS); c.rest(0.3)
    c.turn(-1); c.press()
    c.press()
    check('turns moved' in c.log() and c.until(lambda: c.checks() == 2), '  it is somewhere else afterwards, and works there')
    c.mode(2); c.rest(0.4)
    c.mode(3)
    check(c.until(c.shows) and not ended(p), 'the iDrive takes the knob back for a moment: stays open')
    c.back()
    check(all_back(c, p), '  and closes as always')
    p, ok = opened(c)
    pid = int(c.read(c.tmp(c.pid)))
    os.kill(pid, signal.SIGSTOP); time.sleep(2.2); os.kill(pid, signal.SIGCONT)
    check(ok and c.until(lambda: 'stood still for' in c.log()) and c.rest(0.4) is None and c.shows() and not ended(p), 'no time at all for 10 s: stays open')
    c.back()
    check(all_back(c, p), '  and closes as always')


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
        ok = c.until(lambda: c.mode() == 3 and not c.on(5) and not c.has('codes.own')) and c.order() == ORDER and c.writer_is_free()
        check(ok, 'makes way for ' + what)
        back_again()
        check(c.until(c.shows), '  and comes back')
    p, ok = checking(c)
    pages = lambda s: lambda: c.write(c.tmp('screen.page'), s)
    menu = subprocess.Popen(['sleep', '60'])
    hides('the camera', lambda: c.on(CAMERA, 1), lambda: c.on(CAMERA, 0))
    hides('another page', pages('-Y'), pages('CYF'))
    hides('the parking sensors', lambda: (c.sound(3), c.rest(0.3), c.sound(38)), lambda: c.sound(3))
    hides('the USB menu', lambda: c.write(c.tmp('menu.pid'), str(menu.pid)), lambda: menu.kill() or menu.wait())
    c.on(CAMERA, 1)
    c.until(lambda: c.mode() == 3)
    c.tell(FOUND)
    c.until(lambda: 'check ended' in c.log())
    c.on(CAMERA, 0)
    check(ok and c.until(c.shows) and c.checks() == 1, 'the check went on meanwhile')
    c.write(c.tmp('screen.page'), 'M')
    check(all_back(c, p, seconds=16) and 'hidden for too long' in c.log(), 'closes when it is hidden for long')
    c.write(c.tmp('screen.page'), 'C')
    p, ok = opened(c)
    c.key(0, 4)
    check(ok and all_back(c, p) and 'another key' in c.log(), 'any other key closes it')


def test_twice(c, check):
    many = [c.start() for i in range(4)]
    c.until(c.shows)
    c.until(lambda: sum(ended(q) for q in many) == 3)
    check(c.shows() and c.log().count('== opened') == 1 and c.checks() == 0, 'four starts at once: there is one')
    c.back()
    check(all(all_back(c, q) for q in many), '  and closes')


run_all(Codes, [(n[5:], t) for n, t in list(globals().items()) if n.startswith('test_')])
