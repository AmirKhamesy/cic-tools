"""A fake CIC for the programs with a screen: its memory, its screen, its knob. mock.c is the other half.
A test runs as PROGRAM_TEST PROGRAM EMPTY_FOLDER [name of one test]. Each test has its own CIC, they run side by side."""
import fcntl, os, shutil, signal, struct, subprocess, sys, threading, time

PROGRAM, WORK = sys.argv[1:3]
ONLY = sys.argv[3] if len(sys.argv) > 3 else None
APPS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'apps')
FAST = 10
ORDER = (0, 6, 1, 3, 4, 5, 7, 2)
LAYERS = 8
CAMERA = 6
CONTROLLER, TURNS, COPY, SOUND = 0x9644000, 0x9704000, 0x9706000, 0x85b4444
SENDER, OTHER_TURNS = CONTROLLER + 0x34, 0x9714000 # the iDrive points to where the knob sends to
MODE = CONTROLLER + 0xb4
PRESSES = TURNS + 0x94
results = []


class Cic:
    app_name, files, pid, page = 'monitor', 'screen', 'screen.pid', 'M----' # another program changes these

    def __init__(self, name, shell): # the program only takes short names like /proc/123
        self.shell, self.root = shell, os.path.join(WORK, name)
        self.app = self.root + '/mnt/hbdebug/cic-tools/apps/' + self.app_name
        for d in ('/tmp', '/fs', '/proc/11', '/proc/77'):
            os.makedirs(self.root + d)
        os.makedirs(self.app)
        for script in ('screen.sh', 'save.sh'):
            if os.path.exists(os.path.join(APPS, self.app_name, script)): shutil.copy(os.path.join(APPS, self.app_name, script), self.app)
        os.symlink(os.path.abspath(PROGRAM), self.app + '/screen')
        with open(self.root + '/screen', 'wb') as f:
            f.write(struct.pack('<8i', 0, 0, 1, 0, 0, 0, 0, 0) + struct.pack('<8i', 0, 0, 1279, 479, 0, 0, 1279, 479) * LAYERS)
            f.write(struct.pack('<8I', *ORDER) + bytes(5 * 4 + 1280 * 480 * 4 + 100))
        self.write(self.root + '/proc/11/name', 'usr/HBproject/CicHighEceUsaRoot')
        self.memory(11, 0x8040000, 0x464c457f); self.memory(11, 0x8040084, 0x466444); self.memory(11, 0x804009c, 0x84a7444)
        self.memory(11, SOUND, 0x842fb80); self.memory(11, SOUND + 8, 0x10017); self.memory(11, SOUND + 0x4c, 38); self.memory(11, SOUND + 0x60, 0)
        self.write(self.root + '/proc/77/name', 'usr/Hmi/bin/HmiMain')
        for at, v in ((0x8040000, 0x464c457f), (0x8040084, 0x1139924), (0x804009c, 0x917a924), (0x971fffc, 0),
                      (CONTROLLER, 0x917eb60), (MODE, 3), (CONTROLLER + 0x44, COPY), (SENDER, TURNS - 0x754), (COPY + 0x20, 100 << 16),
                      (TURNS, 0x920c874), (TURNS + 0x84, 100 << 16), (PRESSES, 0x920c830)):
            self.memory(77, at, v)
        self.position, self.presses, self.turns = 100, 0, TURNS
        self.write(self.tmp('screen.page'), self.page)
        self.before = open(self.root + '/proc/77/as', 'rb').read()
        self.prepare()

    def prepare(self): pass
    def serve(self): pass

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
        self.memory(77, self.turns + 0x84, (self.position & 0xffff) << 16)
        self.rest(0.08)

    def key(self, field, bits):
        for state in (1, 0):
            self.presses = (self.presses + 1) & 0xff
            presses = self.turns + 0x94
            self.memory(77, presses + 0x90, field); self.memory(77, presses + 0x94, bits); self.memory(77, presses + 0x88, state)
            self.memory(77, presses + 0x84, self.presses)
            self.rest(0.08)

    def cut_off(self): # the iDrive lets go of its knob, the old place is something else now
        self.memory(77, SENDER, 0); self.memory(77, self.turns, 0x5550000)

    def connect(self, at): # and finds it again somewhere else
        self.turns, self.position, self.presses = at, 7000, 0
        for a, v in ((at, 0x920c874), (at + 0x84, 7000 << 16), (at + 0x94, 0x920c830), (at + 0x94 + 0x84, 0), (SENDER, at - 0x754)): self.memory(77, a, v)

    def writer(self): # to HmiMain's memory. Only one program can have it, None = one has
        f = open(self.root + '/proc/77/as', 'r+b')
        try: fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError: f.close(); return None
        return f

    def writer_is_free(self):
        f = self.writer()
        if f: f.close()
        return bool(f)

    def hmi(self, there): self.memory(77, 0x8040000, 0x464c457f if there else 0)
    def press(self): self.key(0x1e, 1)
    def back(self): self.key(0, 2)
    def shows(self): return self.on(5) == 1 and self.mode() == 0
    def log(self): return self.read(self.tmp(self.files + '.log'))

    def kill(self, how):
        pid = int(self.read(self.tmp(self.pid)) or 0)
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
    if not c.writer_is_free(): wrong.append('writes to HmiMain')
    if c.bad(): wrong.append('%d mistakes' % c.bad())
    if tidy and [f for f in (c.files + '.own', c.pid, c.files + '.open', c.files + '.logs') if c.has(f)]: wrong.append('files')
    now = bytearray(open(c.root + '/proc/77/as', 'rb').read())
    for at in (MODE, SENDER, COPY + 0x20, CONTROLLER, 0x8040000):
        now[at:at + 4] = c.before[at:at + 4]
    for at in (TURNS, OTHER_TURNS): # only the fake knob writes there
        now[at:at + 0x130] = c.before[at:at + 0x130]
    if now != c.before: wrong.append("HmiMain's memory")
    if 'Sanitizer' in c.read(c.root + '/errors'): wrong.append('sanitizer')
    if wrong: print('       %s: %s' % (c.root, ', '.join(wrong)))
    return not wrong


def opened(c, view=None):
    p = c.start(view)
    return p, c.until(c.shows)


def run(kind, short, name, test, shell):
    c = kind(short, shell)
    lines = []

    def check(ok, what):
        lines.append(('ok  ' if ok else 'FAIL') + ' %s: %s' % (name, what))
        if not ok: lines.extend(['       %s, its log ends with:' % c.root] + ['         ' + line for line in c.log().split('\n')[-12:]])
    try:
        test(c, check)
    except Exception as e:
        check(False, 'stopped with %r' % e)
    results.append((shell, name, lines))


def run_all(kind, tests): # tests: name and function
    shells = [s for s in ('ksh', 'dash') if shutil.which(s)]
    threads = [threading.Thread(target=run, args=(kind, chr(97 + i) + s[0], n, t, s)) for i, (n, t) in enumerate(tests) if not ONLY or n == ONLY for s in shells]
    for t in threads: t.start()
    for t in threads: t.join()
    failed = 0
    for shell, name, lines in sorted(results):
        for line in lines:
            failed += line.startswith('FAIL')
            print('%s (%s)' % (line, shell) if line[0] != ' ' else line)
    sys.exit(1 if failed else 0)
