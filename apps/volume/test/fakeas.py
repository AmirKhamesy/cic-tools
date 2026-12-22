#!/usr/bin/env python3
"""Fake memory of BMW's main program for the Mac tests. Usage: fakeas.py FILE [wrong | muted]"""
import struct, sys
f = open(sys.argv[1], 'wb'); w = lambda a, *v: (f.seek(a), f.write(struct.pack('<%dI' % len(v), *v)))
w(0x8040000, 0x464c457f); w(0x8040084, 0x466000 if sys.argv[2:] == ['wrong'] else 0x466444); w(0x804009c, 0x84a7444)
def item(a, vid, tag, vol): w(a, 0x83f346c); w(a + 8, vid); w(a + 0x3c, tag); f.seek(a + 0x54); f.write(struct.pack('<H', vol))
item(0xb180000, 0x10016, 0x73726550, 5)          # others like it, found first
item(0xb190000, 0x10017, 0x0, 7)
item(0xb1a0000, 0x10017, 0x73726550, 18)         # the volume setting, 18 right after boot
w(0xb170000, 0x842fb80); w(0xb170008, 0x10017); f.seek(0xb170060); f.write(bytes([30])); f.seek(0xb17004c); f.write(bytes([4 if sys.argv[2:] == ['muted'] else 7]))   # sound on or muted
w(0x51000040, 0x83f346c); w(0x52000000, 0); f.close()
