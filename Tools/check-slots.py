#!/usr/bin/env python3
# Copyright 2026 Alex Garcia
# SPDX-License-Identifier: Apache-2.0
"""check-slots.py <Apple's AppleSMC program, from the kit> <program of our kext> <our class, mangled, as 9PitayaSMC>
Whether the table of virtual functions that our header gives fits Apple's class AppleSMC: same length, and in every place the same signature value
(16 bits made of the mangled name of the function that was declared first). To be run at every build against the kit that is used."""
import re, struct, subprocess, sys, tempfile
def load(path):
    b = open(path, "rb").read()
    if b[:4] == b"\xca\xfe\xba\xbe":
        rows = [struct.unpack_from(">5I", b, 8 + 20 * i) for i in range(struct.unpack_from(">I", b, 4)[0])]
        b = next(b[o:o + n] for c, s, o, n, a in rows if c == 0x100000C)
    with tempfile.NamedTemporaryFile() as f:
        f.write(b); f.flush(); lines = subprocess.run(["nm", f.name], capture_output=True, text=True, check=True).stdout.splitlines()
    names = {p[2]: int(p[0], 16) for p in map(str.split, lines) if len(p) == 3}; at, segments = 32, []
    for _ in range(struct.unpack_from("<I", b, 16)[0]):
        c, n = struct.unpack_from("<2I", b, at)
        if c == 0x19: segments.append(struct.unpack_from("<4Q", b, at + 24))
        at += n
    return b, names, segments
def table(path, name):
    b, names, segments = load(path); start = names["__ZTV" + name] + 16; end = min(v for v in names.values() if v > start); out = []
    for a in range(start, end, 8):
        q = next(struct.unpack_from("<Q", b, f + a - va)[0] for va, vs, f, fs in segments if va <= a < va + fs)
        if not q >> 63: break                     # the last place is an empty one
        out.append(q >> 32 & 0xFFFF)
    return out
def size(path, name):
    """What the class's MetaClass says when it registers: the size of an object, the fourth argument of OSMetaClass(), a mov w3 with the number in it"""
    b, names, segments = load(path); start = names[f"__ZN{name}9MetaClassC2Ev"] if f"__ZN{name}9MetaClassC2Ev" in names else names[f"__ZN{name}9MetaClassC1Ev"]
    for a in range(start, start + 160, 4):
        i = next(struct.unpack_from("<I", b, f + a - va)[0] for va, vs, f, fs in segments if va <= a < va + fs)
        if i & 0xFFE0001F == 0x52800003: return i >> 5 & 0xFFFF
    return None
sizes = {"8AppleSMC": 0x5F0, "14AppleSMCFamily": 0xC0}   # as AppleSMC.hpp has them
found = {name: size(sys.argv[1], name) for name in sizes}
theirs, ours = table(sys.argv[1], "8AppleSMC"), table(sys.argv[2], sys.argv[3])
wrong = [i for i, (a, b) in enumerate(zip(theirs, ours)) if a != b]
print(f"places: Apple's {len(theirs)}, ours {len(ours)}; different: {wrong or 'none'}")
print("sizes of Apple's objects: " + ("as in AppleSMC.hpp" if found == sizes else f"OTHERS: {found}, not {sizes}"))
sys.exit(found != sizes or bool(wrong) or len(ours) < len(theirs) or len(theirs) < 300)
