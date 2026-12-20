#!/usr/bin/env python3
"""Fake memory of BMW's audio program for the Mac tests. Usage: fakeas.py FILE [wrong]"""
import struct, sys
f = open(sys.argv[1], 'wb'); w = lambda a, *v: (f.seek(a), f.write(struct.pack('<%dI' % len(v), *v)))
w(0x8040000, 0x464c457f); w(0x8040084, 0x1f12938 if len(sys.argv) < 3 else 0x1f12000)
f.seek(0x99355e4); f.write(b'AM::handleMostEvent_GET VolumeActual = %d\0')
w(0x9fccc88, 0, 1, 63, 0)
w(0xb000100, 0x99372f8)                         # decoy: right first word, wrong rest
o = 0xb012340; w(o, 0x99372f8); w(o + 0x134, 0x9863cd0, 0, 0, 0x9fccc88, 0xf5, 0)
f.seek(o - 0x480 + 0x464); f.write(bytes([20])); f.seek(o - 0x480 + 0x1e40); f.write(bytes([20]))
w(0x51000040, 0x99372f8); w(0x52000000, 0); f.close()
