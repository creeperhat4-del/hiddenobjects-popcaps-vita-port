// native/mpine/pack.c: the .z pack loader (mpine 0x4f4fa0) allocates the whole pack (53 MB), reads all of it, walks the file list at its
// front and frees it again; files are read from the pack one by one later. The list is 178-265 KB in the seven .z games: only the first
// 2 MB are allocated and read (Vita: 13,078 reads, 3.8 s at the start). Hooks: the two places that add up the pack's size.
#include "../common.h"
#include <stdio.h>
enum { PACK_FRONT = 2 << 20 };
static u32 front(u32 n) { if (n <= PACK_FRONT) return n; static int k; if (!k++) fprintf(stderr, "[pack] %u KB pack: the first %u KB read for its file list\n", n >> 10, (unsigned)PACK_FRONT >> 10); return PACK_FRONT; }
void H_pack_alloc(cpu_t *c) { c->eax = front(c->edx + c->ecx); } // lea eax,[edx+ecx]
void H_pack_read(cpu_t *c) { c->ecx = front(c->ecx + c->eax); }  // add ecx,eax (flags unused: push, call)
// after the read: mov eax,[esi]; mov [ebp-0x34],eax, and a check that the list really ends inside the part read (new layout: name length at +0x18)
void H_pack_list(cpu_t *c) { const u32 b = c->esi, n = M32(b); c->eax = n; M32(c->ebp - 0x34) = n; u32 e = 4; for (u32 i = 0; i < n; i++) { if (e + 0x1c > PACK_FRONT) { fprintf(stderr, "[pack] STOP: the file list is longer than %u KB (entry %u of %u)\n", (unsigned)PACK_FRONT >> 10, i, n); break; }
    const u32 l = M32(b + e + 0x18); e += 0x1c + ((l + (l & 1)) >> 1) * 4; } fprintf(stderr, "[pack] %u files, list %u KB\n", n, e >> 10); }
