// packlist.c: the check behind native/mpine/pack.c for the old .z packs (eri, mpla, aa3, ewv, mplon, mpsf): only the first 2 MB of the pack are
// read at the start; say so loudly if the file list does not end inside them. Entry: three numbers, the name's length at +0x0c (UTF-16
// characters), the name at +0x10, padded to an even length. Hook: "mov eax,[esi]" right after the read (eri 4d922f)
#include "../common.h"
#include <stdio.h>
enum { PACK_FRONT = 2 << 20 }; // (as in pack.c)
void H_pack_list_old(cpu_t *c) { const u32 b = c->esi, n = M32(b); c->eax = n; u32 e = 4, i = 0; for (; i < n; i++) { if (e + 0x10 > PACK_FRONT) break; const u32 l = M32(b + e + 0x0c); if (l > 1024) break; e += 0x10 + ((l + (l & 1)) >> 1) * 4; }
  if (i < n || e > PACK_FRONT) fprintf(stderr, "[pack] STOP: the file list does not end in the first %u KB (entry %u of %u)\n", (unsigned)PACK_FRONT >> 10, i, n); else fprintf(stderr, "[pack] %u files, list %u KB\n", n, e >> 10); }
