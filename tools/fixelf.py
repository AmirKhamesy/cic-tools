#!/usr/bin/env python3
"""Makes a GCC-built SH4 program look like the CIC's own. Usage: fixelf.py file"""
import struct, sys
p = sys.argv[1]; d = bytearray(open(p, 'rb').read())
assert d[:4] == b'\x7fELF' and d[4] == 1 and d[5] == 1 and struct.unpack_from('<H', d, 18)[0] == 42, 'not ELF32 LE SH'
struct.pack_into('<I', d, 36, 1)
phoff, = struct.unpack_from('<I', d, 28); es, n = struct.unpack_from('<HH', d, 42)
for i in range(n):
    t, = struct.unpack_from('<I', d, phoff + i * es)
    if 0x6474e550 <= t <= 0x6474e553:
        struct.pack_into('<I', d, phoff + i * es, 0)
open(p, 'wb').write(d)
