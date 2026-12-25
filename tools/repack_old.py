#!/usr/bin/env python3
"""repack_old.py <game's .z pack> <new file>: repack_z.py for the old layout (Stolen in San Francisco, The Hawaiian Islands).

Files that LZMA hardly makes smaller (PNG, JPG, OGG) are stored as they are; the game's loader takes a file whose stored size equals its size
as it is. Entry: u32 offset, size, stored size, name length; UTF-16 name padded to an even length. Every file is read back and compared."""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zpack
KEEP = 0.30
src, dst = sys.argv[1:3]
if os.path.exists(dst): raise SystemExit(f'{dst} exists already')
old = open(src, 'rb').read(); base, R, kind = zpack.entries(old)
if kind != 'old' or sum(e[3] for e in R) + base != len(old): raise SystemExit('not the old layout')
head = bytearray(old[:base]); body = []; at = stored = 0; pos = 4
for e in R:
    if e[2] != e[3] and e[3] >= KEEP * e[2]: d = zpack.content(old, base, e); stored += 1
    else: d = old[base + e[1]:base + e[1] + e[3]]
    struct.pack_into('<I', head, pos, at); struct.pack_into('<I', head, pos + 8, len(d)); body.append(d); at += len(d)
    pos = (pos + 16 + 2 * len(e[0]) + 3) & ~3
with open(dst + '.part', 'wb') as f:
    f.write(head)
    for d in body: f.write(d)
    f.flush(); os.fsync(f.fileno())
new = open(dst + '.part', 'rb').read(); nb, N, _ = zpack.entries(new)
bad = 0 if nb == base and len(N) == len(R) else 1
for a, b in zip(R, N):
    x = new[nb + b[1]:nb + b[1] + b[3]] if b[2] == b[3] else zpack.content(new, nb, b)
    if a[0] != b[0] or a[2] != b[2] or x != zpack.content(old, base, a): bad += 1
if bad: raise SystemExit(f'{bad} files differ: {dst}.part is not used')
os.rename(dst + '.part', dst)
print(f'{len(R)} files, {stored} now stored as they are, all read back and the same; {len(old) >> 10} KB -> {len(new) >> 10} KB')
