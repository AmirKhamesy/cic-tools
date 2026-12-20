#!/usr/bin/env python3
"""Fake memory of BMW's audio program for the Mac tests. Usage: fakeas.py FILE [wrong | near]"""
import struct, sys
f = open(sys.argv[1], 'wb'); w = lambda a, *v: (f.seek(a), f.write(struct.pack('<%dI' % len(v), *v)))
w(0x8040000, 0x464c457f); w(0x8040084, 0x1f12000 if sys.argv[2:] == ['wrong'] else 0x1f12938)
f.seek(0x99355e4); f.write(b'AM::handleMostEvent_GET VolumeActual = %d\0')
def obj(a, kind, vol): w(a, 0x9e3fc1c); w(a + 8, kind << 16 | 0xbc); f.seek(a + 0x7c); f.write(bytes([vol]))
obj(0xb180000, 1, 5); obj(0xb190000, 2, 0)      # others like it, found first
obj(0xa212340 if sys.argv[2:] == ['near'] else 0xb1a0000, 3, 18)   # the volume object, 18 right after boot
w(0x51000040, 0x9e3fc1c); w(0x52000000, 0); f.close()
