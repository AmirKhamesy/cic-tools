#!/usr/bin/env python3
"""Turns a P6 picture into a PNG, optionally scaled up. Usage: png.py IN.ppm OUT.png [SCALE]"""
import struct, sys, zlib

def read_ppm(path):
    data = open(path, 'rb').read()
    magic, w, h, top = data.split(maxsplit=4)[:4]
    assert magic == b'P6' and top == b'255'
    w, h = int(w), int(h)
    return w, h, data[len(data) - w * h * 3:]

def write_png(path, w, h, pixels, scale):
    rows = []
    for y in range(h * scale):
        row = pixels[(y // scale) * w * 3:(y // scale + 1) * w * 3]
        rows.append(b'\0' + b''.join(row[x * 3:x * 3 + 3] * scale for x in range(w)))
    chunk = lambda kind, body: struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    head = struct.pack('>IIBBBBB', w * scale, h * scale, 8, 2, 0, 0, 0)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', head) + chunk(b'IDAT', zlib.compress(b''.join(rows))) + chunk(b'IEND', b''))

w, h, pixels = read_ppm(sys.argv[1])
write_png(sys.argv[2], w, h, pixels, int(sys.argv[3]) if len(sys.argv) > 3 else 1)
