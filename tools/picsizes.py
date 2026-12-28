#!/usr/bin/env python3
"""picsizes.py <game folder> <out folder>: the hidden object games' pictures (place in the pack, size there, width, height, alpha) as <out>/pop_zsizes.c.
With it the game's "open" of a known picture reads nothing: native/mpine/gf.c lets its two unpacking threads read it. Without it (no pack found, another
version of the pack: place and size do not match) everything works as before, only slower. Made at build time from the player's own files; never in a repository."""
import sys, os, struct, zlib, glob

def png(d):
    if d[:8] != b'\x89PNG\r\n\x1a\n': return None
    w, h, bd, ct = struct.unpack_from('>IIBB', d, 16); a = bool(ct & 4); p = 8
    while p + 8 <= len(d):
        l, t = struct.unpack_from('>I4s', d, p)
        if t == b'IDAT': return w, h, a, 1
        if t == b'tRNS': a = True
        p += 12 + l
    return None
def jpg(d):
    if d[:2] != b'\xff\xd8': return None
    p = 2
    while p + 9 < len(d):
        if d[p] != 0xff: return None
        m = d[p + 1]
        if m == 0xff: p += 1; continue
        l = struct.unpack_from('>H', d, p + 2)[0]
        if 0xc0 <= m <= 0xcf and m not in (0xc4, 0xc8, 0xcc): h, w = struct.unpack_from('>HH', d, p + 5); return w, h, False, 2
        p += 2 + l
    return None

def z_pack(b):
    """(offset, bytes there, size, name) of a .z pack, old layout (4 numbers a file, zlib) or new one (7 numbers, LZMA)"""
    n = struct.unpack_from('<I', b)[0]
    for k in (4, 7):
        e, r = 4, []
        try:
            for _ in range(n):
                v = struct.unpack_from(f'<{k}I', b, e); l = v[-1]
                if l > 1024: raise ValueError
                nm = b[e + 4 * k: e + 4 * k + 2 * l].decode('utf-16-le'); e += 4 * k + ((l + (l & 1)) >> 1) * 4
                r.append((v[0], v[3 if k == 7 else 2], v[2 if k == 7 else 1], nm))
            if sum(x[1] for x in r) + e == len(b): return k, [(e + o, p, s, nm) for o, p, s, nm in r]
        except (struct.error, ValueError, UnicodeDecodeError): pass
    return 0, []
def dll(b):
    """the RAWDATA resources of a PE file"""
    u16 = lambda o: struct.unpack_from('<H', b, o)[0]; u32 = lambda o: struct.unpack_from('<I', b, o)[0]
    pe = u32(0x3c); opt = pe + 24; rva = u32(opt + 112); base = raw = 0; name = lambda o: b[o + 2: o + 2 + 2 * u16(o)].decode('utf-16-le')
    for i in range(u16(pe + 6)):
        s = opt + u16(pe + 20) + 40 * i; vs, va, rs, ro = struct.unpack_from('<4I', b, s + 8)
        if va <= rva < va + max(vs, rs): base, raw = va, ro
    root = rva - base + raw; r = []
    for t in range(u16(root + 12) + u16(root + 14)):
        i, d = struct.unpack_from('<2I', b, root + 16 + 8 * t)
        if not (i >> 31 and d >> 31) or name(root + (i & 0x7fffffff)).upper() != 'RAWDATA': continue
        d2 = root + (d & 0x7fffffff)
        for k in range(u16(d2 + 12) + u16(d2 + 14)):
            i, d = struct.unpack_from('<2I', b, d2 + 16 + 8 * k)
            if not (i >> 31 and d >> 31): continue
            de = root + u32(root + (d & 0x7fffffff) + 20); r.append((u32(de) - base + raw, u32(de + 4), u32(de + 4), name(root + (i & 0x7fffffff))))
    return r

def main(game, out):
    f = sorted(p for p in glob.glob(game + '/**/*', recursive=True) if p.lower().endswith('.z') or os.path.basename(p).lower() in ('resource.dll', 'resources.dll'))
    R, seen = [], set()
    for p in f[:1]:
        b = open(p, 'rb').read(); k, L = (4, dll(b)) if p.lower().endswith('.dll') else z_pack(b)
        for o, n, s, nm in L:
            x = nm.replace('\\', '/').rsplit('/', 1)[-1].lower()
            if not x.endswith(('.png', '.jpg', '.jpeg')) or x.startswith('fnt') or n < 64 or (o, n) in seen: continue # (the fonts are read whole: native/aa1/fontcols.c)
            d = b[o:o + n]
            if s != n:
                if k != 4: continue # (LZMA: left to the game)
                try: d = zlib.decompress(d)
                except zlib.error: continue
                if len(d) != s: continue
            v = png(d) if d[:1] == b'\x89' else jpg(d)
            if not v or v[0] > 8191 or v[1] > 8191: continue
            seen.add((o, n)); R.append((o, n, v[0] | v[1] << 13 | v[2] << 26 | (v[3] - 1) << 27))
    R.sort(); t = '// made by tools/picsizes.py\n' + f'const unsigned game_sizes_n = {len(R)};\nconst unsigned game_sizes[][3] = {{' + ''.join(f'{{{a},{b},{c}}},' for a, b, c in R or [(0, 0, 0)]) + '};\n'
    q = out + '/pop_zsizes.c'
    if not os.path.exists(q) or open(q).read() != t: open(q, 'w').write(t)
    print(f'picture sizes: {len(R)} from {os.path.basename(f[0]) if f else "no pack"}')
if __name__ == '__main__': main(*sys.argv[1:3])
