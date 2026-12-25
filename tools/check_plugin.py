#!/usr/bin/env python3
"""Checks the built HMI plugin has the shape HmiMain loads: check_plugin.py CicTools.so"""
import struct, sys

MAX_BYTES = 20480
INFO_SIZE = 20
CREATE, DESTROY = 12, 16
IMPORTS = {'access', 'open', 'read', 'write', 'lseek', 'fsync', 'close', 'dlopen', 'dlsym', 'spawn', 'environ'}
R_SH_GLOB_DAT, R_SH_JMP_SLOT, R_SH_RELATIVE = 163, 164, 165
DT_NEEDED, DT_HASH, DT_STRTAB, DT_SYMTAB, DT_RELA, DT_RELASZ, DT_JMPREL, DT_PLTRELSZ, DT_INIT = 1, 4, 5, 6, 7, 8, 23, 2, 12
NOT_ALLOWED = {13: 'FINI', 22: 'TEXTREL', 25: 'INIT_ARRAY', 26: 'FINI_ARRAY', 0x6ffffef5: 'GNU_HASH', 0x6ffffffe: 'VERNEED'}

d = open(sys.argv[1], 'rb').read()
problems = []


def need(good, what):
    if not good:
        problems.append(what)


need(len(d) <= MAX_BYTES, f'{len(d)} bytes, more than {MAX_BYTES}')
need(d[:6] == b'\x7fELF\x01\x01' and struct.unpack_from('<HH', d, 16) == (3, 42), 'not a 32 bit SH shared library')
phoff, = struct.unpack_from('<I', d, 28)
es, n = struct.unpack_from('<HH', d, 42)
loads, dyn, code = [], None, None
for i in range(n):
    t, off, va, pa, fsz, msz, fl = struct.unpack_from('<7I', d, phoff + i * es)
    if t == 1:
        loads.append((va, off, fsz))
        if fl & 1:
            code = (va, va + fsz)
    if t == 2:
        dyn = (off, fsz)


def at(va):
    for v, o, size in loads:
        if v <= va < v + size:
            return o + va - v
    raise KeyError(hex(va))


tags = []
for o in range(dyn[0], dyn[0] + dyn[1], 8):
    tag, val = struct.unpack_from('<iI', d, o)
    if tag == 0:
        break
    tags.append((tag, val & 0xffffffff))
first = {}
for tag, val in tags:
    first.setdefault(tag, val)
    need(tag not in NOT_ALLOWED, f'has {NOT_ALLOWED.get(tag)}')
need(DT_HASH in first, 'no HASH table')
need(DT_INIT in first and code[0] <= first[DT_INIT] < code[1], 'init does not point into the code')


def name(off):
    s = at(first[DT_STRTAB]) + off
    return d[s:d.index(b'\0', s)].decode()


need([name(v) for t, v in tags if t == DT_NEEDED] == ['libc.so.2'], 'needs more than libc.so.2')
count, = struct.unpack_from('<I', d, at(first[DT_HASH]) + 4)
info = None
for i in range(1, count):
    nm, value, size, kind, other, shndx = struct.unpack_from('<IIIBBH', d, at(first[DT_SYMTAB]) + 16 * i)
    nm = name(nm)
    if shndx == 0:
        need(nm in IMPORTS, f'imports {nm}')
    elif nm == 'pluginAppInfo':
        info = value
        need(size == INFO_SIZE, f'pluginAppInfo is {size} bytes')
    else:
        need(False, f'exports {nm}')
need(info is not None, 'no pluginAppInfo')

relocs = {}
for start, size in ((DT_RELA, DT_RELASZ), (DT_JMPREL, DT_PLTRELSZ)):
    if start in first:
        for o in range(at(first[start]), at(first[start]) + first[size], 12):
            where, rinfo, addend = struct.unpack_from('<IIi', d, o)
            need(rinfo & 0xff in (R_SH_GLOB_DAT, R_SH_JMP_SLOT, R_SH_RELATIVE), f'relocation type {rinfo & 0xff}')
            relocs[where] = (rinfo & 0xff, addend)
if info is not None:
    need(d[at(info):at(info) + CREATE] == bytes(CREATE), 'pluginAppInfo does not start with three zero words')
    for field, what in ((CREATE, 'create'), (DESTROY, 'destroy')):
        kind, target = relocs.get(info + field, (None, 0))
        need(kind == R_SH_RELATIVE and code[0] <= target < code[1], f'{what} does not point into the code')

if problems:
    print('plugin NOT OK: ' + ', '.join(problems))
    sys.exit(1)
print(f'plugin ok: {len(d)} bytes, pluginAppInfo with create and destroy, needs only libc.so.2')
