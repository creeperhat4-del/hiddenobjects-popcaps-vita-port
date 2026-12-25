#!/usr/bin/env python3
"""repack_z.py <game's .z pack> <new file>: the same pack, with the files that LZMA hardly makes smaller stored as they are.

The packs hold PNG, JPG and OGG files (already compressed) packed once more with LZMA. Unpacking them takes the Vita about 0.4 s a megabyte.
The games' own loader takes a file whose packed size equals its size as it is, so only the pack changes, not the game.
New layout only (Counterfeit Cove): u32 number of files; per file u32 offset, original size, size, packed size, date (2), name length;
the name in UTF-16, an even number of characters; offsets count from the end of the list. A packed file: 5 bytes LZMA settings, u64 size, data.
Every file of the new pack is read back and compared. The old pack is only read."""
import sys, os, struct, lzma

KEEP = 0.30  # packed to less than this: unpacking is quicker than reading the rest from the card

def entries(b):
    n, e, r = struct.unpack_from('<I', b, 0)[0], 4, []
    for _ in range(n):
        v = struct.unpack_from('<7I', b, e); l = v[6]; r.append((e, v)); e += 0x1c + ((l + (l & 1)) >> 1) * 4
    return r, e

def content(b, base, v):
    d = b[base + v[0]: base + v[0] + v[3]]
    if len(d) != v[3]: raise SystemExit('a file reaches past the end of the pack: another layout?')
    if v[2] == v[3]: return d
    p, size = d[0], struct.unpack_from('<Q', d, 5)[0]
    if size != v[2] or p >= 225: raise SystemExit('not an LZMA file where one was expected: another layout?')
    f = [{'id': lzma.FILTER_LZMA1, 'dict_size': max(4096, struct.unpack_from('<I', d, 1)[0]), 'lc': p % 9, 'lp': p // 9 % 5, 'pb': p // 45}]
    u = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=f).decompress(d[13:], v[2])
    if len(u) != v[2]: raise SystemExit('a file did not unpack completely')
    return u

def main(src, dst):
    if os.path.exists(dst): raise SystemExit(f'{dst} exists already')
    old = open(src, 'rb').read(); R, base = entries(old); head = bytearray(old[:base]); body = []; at = stored = 0
    if sum(v[3] for _, v in R) + base != len(old): raise SystemExit('the sizes do not add up to the size of the pack: another layout?')
    for e, v in R:
        if v[2] != v[3] and v[3] >= KEEP * v[2]: d = content(old, base, v); stored += 1
        else: d = old[base + v[0]: base + v[0] + v[3]]
        struct.pack_into('<I', head, e, at); struct.pack_into('<I', head, e + 12, len(d)); body.append(d); at += len(d)
    with open(dst + '.part', 'wb') as f:
        f.write(head)
        for d in body: f.write(d)
        f.flush(); os.fsync(f.fileno())
    new = open(dst + '.part', 'rb').read(); N, nb = entries(new); bad = 0
    if nb != base or len(N) != len(R): raise SystemExit('the new list differs')
    for (e, v), (_, w) in zip(R, N):
        if v[1:3] + v[4:] != w[1:3] + w[4:] or content(old, base, v) != content(new, nb, w): bad += 1
    if bad: raise SystemExit(f'{bad} files differ: {dst}.part is not used')
    os.rename(dst + '.part', dst)
    print(f'{len(R)} files, {stored} now stored as they are, all read back and the same; {len(old) >> 10} KB -> {len(new) >> 10} KB')

if __name__ == '__main__':
    if len(sys.argv) != 3: raise SystemExit(__doc__)
    main(*sys.argv[1:])
