#!/usr/bin/env python3
# program.py <game folder's .dat> [<out.exe>]: the game's own program from the installed copy, for the translator (build.sh calls it). Without <out.exe>: only print its SHA-256.
# The disc versions keep the program encrypted in a .dat file beside the program that starts it:
#   header: u32 0, the program's SHA-256 (32 bytes), an AES-256 key (32 bytes)
#   then:   AES-256-CBC with ciphertext stealing: IV (16 bytes), body
#   body:   "PCWE", u32 size, the same SHA-256, u32 number of chunks; each chunk: u8 0, u16, u32 offset, u32 size, bytes
# The result is part of your own copy of the game: never share it.
import hashlib, struct, sys

def tables():
    ex, lg, x = [0] * 512, [0] * 256, 1
    for i in range(255): ex[i] = ex[i + 255] = x; lg[x] = i; x ^= (x << 1) ^ (0x11b if x & 0x80 else 0)
    mul = lambda a, b: ex[lg[a] + lg[b]] if a and b else 0
    sb = [0] * 256
    for i in range(256):
        v = ex[255 - lg[i]] if i else 0; r = v
        for _ in range(4): v = (v << 1 | v >> 7) & 0xff; r ^= v
        sb[i] = r ^ 0x63
    inv = [0] * 256
    for i, v in enumerate(sb): inv[v] = i
    mix = [[(mul(v, 14) << 24 | mul(v, 9) << 16 | mul(v, 13) << 8 | mul(v, 11)) for v in range(256)]]
    for _ in range(3): mix.append([(v >> 8 | (v & 0xff) << 24) for v in mix[-1]])
    return sb, inv, mix

SB, INV, MIX = tables(); D = [[m[v] for v in INV] for m in MIX]

def schedule(key):  # the round keys for decryption (equivalent inverse cipher), last round first
    w = list(struct.unpack('>8I', key)); rc = 1; sub = lambda v: SB[v >> 24] << 24 | SB[v >> 16 & 255] << 16 | SB[v >> 8 & 255] << 8 | SB[v & 255]
    for i in range(8, 60):
        t = w[i - 1]
        if i % 8 == 0: t = sub((t << 8 | t >> 24) & 0xffffffff) ^ rc << 24; rc <<= 1
        elif i % 8 == 4: t = sub(t)
        w.append(w[i - 8] ^ t)
    R = [w[i:i + 4] for i in range(56, -1, -4)]; m = lambda v: MIX[0][v >> 24] ^ MIX[1][v >> 16 & 255] ^ MIX[2][v >> 8 & 255] ^ MIX[3][v & 255]
    return [R[0]] + [[m(v) for v in r] for r in R[1:14]] + [R[14]]

def block(K, b):
    a, b_, c, d = (x ^ k for x, k in zip(struct.unpack('>4I', b), K[0])); D0, D1, D2, D3 = D
    for k in K[1:14]:
        a, b_, c, d = (D0[a >> 24] ^ D1[d >> 16 & 255] ^ D2[c >> 8 & 255] ^ D3[b_ & 255] ^ k[0], D0[b_ >> 24] ^ D1[a >> 16 & 255] ^ D2[d >> 8 & 255] ^ D3[c & 255] ^ k[1],
                       D0[c >> 24] ^ D1[b_ >> 16 & 255] ^ D2[a >> 8 & 255] ^ D3[d & 255] ^ k[2], D0[d >> 24] ^ D1[c >> 16 & 255] ^ D2[b_ >> 8 & 255] ^ D3[a & 255] ^ k[3])
    s = lambda p, q, r, t: INV[p >> 24] << 24 | INV[q >> 16 & 255] << 16 | INV[r >> 8 & 255] << 8 | INV[t & 255]
    k = K[14]; return struct.pack('>4I', s(a, d, c, b_) ^ k[0], s(b_, a, d, c) ^ k[1], s(c, b_, a, d) ^ k[2], s(d, c, b_, a) ^ k[3])

xor = lambda a, b: bytes(x ^ y for x, y in zip(a, b))

def decrypt(key, iv, ct):
    K = schedule(key); r = len(ct) % 16; full = len(ct) - (r + 16 if r else 0)
    raw = b''.join(block(K, ct[i:i + 16]) for i in range(0, full, 16)); prev = (iv + ct[:full])[:full]
    out = (int.from_bytes(raw, 'big') ^ int.from_bytes(prev, 'big')).to_bytes(full, 'big')
    if r:  # the last two blocks are swapped, the short one last
        last, tail = block(K, ct[full:full + 16]), ct[full + 16:]
        out += xor(block(K, tail + last[r:]), (iv + ct[:full])[-16:]) + xor(last[:r], tail)
    return out

def main(src, dst=None):
    d = open(src, 'rb').read()
    if len(d) < 0x74 or d[:4] != b'\0\0\0\0': raise SystemExit(f'{src}: not a file of the kind expected')
    want = d[4:0x24]
    if not dst: print(want.hex()); return
    p = decrypt(d[0x24:0x44], d[0x44:0x54], d[0x54:]); magic, size, h, n = struct.unpack_from('<4sI32sI', p, 0)
    if magic != b'PCWE' or h != want or size > 16 << 20: raise SystemExit(f'{src}: damaged')
    out = bytearray(size); at = 0x2c
    for _ in range(n):
        kind, _u, off, k = struct.unpack_from('<BHII', p, at); at += 11
        if kind or off + k > size or at + k > len(p): raise SystemExit(f'{src}: damaged')
        out[off:off + k] = p[at:at + k]; at += k
    if hashlib.sha256(out).digest() != want: raise SystemExit(f'{src}: the result does not match its checksum')
    with open(dst, 'wb') as f: f.write(out)
    print(f'{size} bytes, checksum right')

if __name__ == '__main__':
    if len(sys.argv) not in (2, 3): raise SystemExit('program.py <game .dat> [<out.exe>]')
    main(*sys.argv[1:])
