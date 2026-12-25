#!/usr/bin/env python3
# unpack.py <the game's data file: a .z pack, Resource.dll or Resources.dll> <out folder>: every file in it, for the pictures and icons the build makes.
# Your own copy of the game: never share the output, never commit it.
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zpack

def from_dll(b):  # ordinary program resources of the type RAWDATA
    u16 = lambda o: struct.unpack_from('<H', b, o)[0]; u32 = lambda o: struct.unpack_from('<I', b, o)[0]
    pe = u32(0x3c); opt = pe + 24; secs = [struct.unpack_from('<4I', b, opt + u16(pe + 20) + 40 * i + 8) for i in range(u16(pe + 6))]
    off = lambda rva: next(rva - va + ro for vs, va, rs, ro in secs if va <= rva < va + max(vs, rs))
    root = off(u32(opt + 96 + 16))
    def ents(d):
        for i in range(u16(d + 12) + u16(d + 14)):
            k, v = u32(d + 16 + 8 * i), u32(d + 20 + 8 * i)
            if k >> 31: s = root + (k & 0x7fffffff); k = b[s + 2:s + 2 + 2 * u16(s)].decode('utf-16le').lower()
            yield k, v
    for t, v in ents(root):
        if str(t).lower() != 'rawdata': continue
        for name, w in ents(root + (v & 0x7fffffff)):
            e = root + (next(ents(root + (w & 0x7fffffff)))[1] if w >> 31 else w); o = off(u32(e)); yield str(name), b[o:o + u32(e + 4)]

def main(src, out):
    b = open(src, 'rb').read(); os.makedirs(out, exist_ok=True); n = 0
    if b[:2] == b'MZ': files = from_dll(b)
    else: base, es, _ = zpack.entries(b); files = ((e[0], zpack.content(b, base, e)) for e in es)
    for name, d in files:
        name = os.path.basename(name.replace('\\', '/'))  # (no two files of a game share a name)
        if name in ('', '.', '..'): raise SystemExit('a file without a name')
        with open(os.path.join(out, name), 'wb') as f: f.write(d)
        n += 1
    if not n: raise SystemExit(f'no files found in {src}')
    print(n, 'files')

if __name__ == '__main__':
    if len(sys.argv) != 3: raise SystemExit('unpack.py <data file> <out folder>')
    main(*sys.argv[1:])
