// native/mpine/packrd.c: one file out of the .z pack, stored as it is (mpine 0x466420, the branch "packed size = size"; the pack is made
// by tools/repack_z.py). The game's fseek + fread took three reads from the card per file: the pages it covers, the 16 KB around its end,
// and the 16 KB around its start again (Vita: 2.6 s for 389 pictures). Here: one read of exactly the file. Pictures of 32 KB and more: only
// their first 4 KB now, the rest by the threads that unpack them (gf.c gf_rd_defer, surf.rdo).
#include "../common.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
FILE *pop_open_game(const char *rel); extern const char game_pack_file[]; // (native/<game>/packname.c)
int gf_rd_defer(u32 off, u32 n) __attribute__((weak)); // (1: a picture is being loaded and the rest may come later; gf.c)
// two handles, so that the game never waits for a background read's place in the file; who: 0 the game's thread, 1 the background
static struct { FILE *f; pthread_mutex_t m; } F[2] = { { 0, PTHREAD_MUTEX_INITIALIZER }, { 0, PTHREAD_MUTEX_INITIALIZER } }; static u32 fsz;
int pack_read(int who, u32 off, u8 *d, u32 n) { int ok = 0; pthread_mutex_lock(&F[who].m); const int fd = F[who].f ? fileno(F[who].f) : -1;
  if (fd >= 0 && lseek(fd, (off_t)off, SEEK_SET) == (off_t)off) { u32 g = 0; while (g < n) { const long r = (long)read(fd, d + g, n - g); if (r <= 0) break; g += (u32)r; } ok = g == n; }
  pthread_mutex_unlock(&F[who].m); if (!ok) fprintf(stderr, "[pack] STOP: %u bytes at %u not read\n", n, off); return ok; }
static int open_(void) { static int st; if (st) return st > 0; st = -1; for (int i = 0; i < 2; i++) { F[i].f = pop_open_game(game_pack_file); if (!F[i].f) return 0; } fseek(F[0].f, 0, SEEK_END); fsz = (u32)ftell(F[0].f); st = 1; return 1; }
// at 0x4669a7: edx = the pack's FILE (not used), ecx = where the file starts, esi+0x2c its size, edi+4 the memory for it; both calls and their pushes are replaced
void H_pack_file(cpu_t *c) { const u32 off = c->ecx, n = M32(c->esi + 0x2c), d = M32(c->edi + 4); if (!open_() || off > fsz || n > fsz - off) { fprintf(stderr, "[pack] STOP: no file of %u bytes at %u\n", n, off); return; }
  static int lg_ = -1; if (lg_ < 0) lg_ = getenv("POP_PACK_LOG") != 0; if (lg_) fprintf(stderr, "[pack] file %u %u\n", off, n); // (packchk.py: every one must be an entry of the list)
  const int late = gf_rd_defer ? gf_rd_defer(off, n) : 0; pack_read(0, off, G + d, late == 2 ? 0 : late ? 4096 : n); } // (2: gf.c knows its size: nothing now)
