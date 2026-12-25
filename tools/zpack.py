#!/usr/bin/env python3
# zpack.py list|extract|check <pack.z> [outdir]: the data packs of the Hidden Object Treasure Trove games (<Game>.z)
#   u32 file count, then the directory, entries padded to 4 bytes, in one of two layouts:
#     old (2009-2010 games): u32 offset, u32 size, u32 stored size, u32 name length (chars), UTF-16 name
#     new (2010-2011 games): u32 offset, u32 A, u32 size, u32 stored size, 8-byte FILETIME, u32 name length, UTF-16 name
#       (A is larger than size for some re-encoded PNGs; not needed)
#   The data follows the directory; each offset = the previous offset + the previous stored size. The stored bytes are the
#   file as is, zlib (78 xx), or LZMA "alone" (5d 00 00 40 00 + u64 size). No encryption.
import sys, struct, os, lzma, zlib
def _name_ok(b, p, nl): return 0 < nl < 400 and p + 2 * nl <= len(b) and all(b[p + 2 * i + 1] == 0 and 0x20 <= b[p + 2 * i] < 0x7f for i in range(nl))
def entries(b):
    cnt = struct.unpack_from('<I', b, 0)[0]
    old = _name_ok(b, 20, struct.unpack_from('<I', b, 16)[0])
    pos = 4; out = []
    for _ in range(cnt):
        if old: off, size, st, nl = struct.unpack_from('<IIII', b, pos); pos += 16
        else: off, a, size, st, t, nl = struct.unpack_from('<IIIIQI', b, pos); pos += 28
        name = b[pos:pos + 2 * nl].decode('utf-16le'); pos = (pos + 2 * nl + 3) & ~3
        out.append((name, off, size, st))
    return pos, out, ('old' if old else 'new')
def content(b, base, e):
    name, off, size, st = e; d = b[base + off:base + off + st]
    if size != st or d[:5] == b'\x5d\0\0\x40\0':
        if d[:5] == b'\x5d\0\0\x40\0': d = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE).decompress(d)
        elif d[:1] == b'\x78': d = zlib.decompress(d)
    if len(d) != size: raise SystemExit(f'{name}: {len(d)} bytes, expected {size}')
    return d
if __name__ == '__main__':
    b = open(sys.argv[2], 'rb').read(); base, es, kind = entries(b)
    end = max(e[1] + e[3] for e in es) + base
    if end != len(b): raise SystemExit(f'directory does not match the file: data ends at {end}, file is {len(b)}')
    if sys.argv[1] == 'list':
        for e in es: print(f'{e[1]:9d} {e[2]:9d} {e[3]:9d} {e[0]}')
        print(f'{len(es)} files, {kind} layout, data from {base}')
    elif sys.argv[1] == 'check':
        n = sum(len(content(b, base, e)) for e in es); print(f'{len(es)} files, {kind} layout, {n} bytes unpacked, all sizes ok')
    elif sys.argv[1] == 'extract':
        out = sys.argv[3]
        for e in es:
            p = os.path.join(out, *e[0].replace('\\', '/').split('/')); os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(content(b, base, e))
        print(len(es), 'files ->', out)
