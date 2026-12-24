#!/usr/bin/env python3
"""Writes the whole-file sums install checks the stick against: sums.py APPS_DIR > APPS/install/sums"""
import os, sys

FNV_START, FNV_PRIME = 0x811c9dc5, 0x01000193


def fnv1a(data):
    h = FNV_START
    for b in data:
        h = ((h ^ b) * FNV_PRIME) & 0xffffffff
    return h


top = sys.argv[1]
for d, dirs, files in sorted(os.walk(top)):
    dirs.sort()
    for f in sorted(files):
        name = os.path.relpath(os.path.join(d, f), top)
        if f in ('off', 'sums'):
            continue
        print(f'{fnv1a(open(os.path.join(d, f), "rb").read()):08x} {name}')
