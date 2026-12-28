// native/eri/packrd_old.c: one file out of the old .z packs (eri, mpla, aa3, ewv, mplon, mpsf by symlink), read from the card in one piece. The
// game's fseek + fread took three reads a file: the pages it covers, the 16 KB around its end, and around its start again (found by the
// as in mpine, native/mpine/packrd.c: opening 389 pictures 2.6 -> 1.35 s on the Vita). Both calls and their pushes are
// replaced, in the branch for packed files and in the one for files stored as they are. Unpacking stays the game's.
#include "../common.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
FILE *pop_open_game(const char *rel);
static FILE *F, *F2; static u32 fsz; static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER, m2 = PTHREAD_MUTEX_INITIALIZER;
int gf_rd_defer(u32 off, u32 n) __attribute__((weak)); int gf_z_defer(u32 off, u32 n, u32 full) __attribute__((weak)); // (gf.c: a picture is being loaded and may be read later, by the threads that unpack them)
static const char *const names[] = { "EscapeRosecliffIsland.z", "MysteryPILosAngeles.z", "AmazingAdventures3.z", "EscapeWhisperValley.z", "MysteryPILondon.z", "data/MysteryPISanFrancisco.z", 0 };
static int rd(FILE *F, u32 off, u8 *d, u32 n) { const int fd = fileno(F); if (lseek(fd, (off_t)off, SEEK_SET) != (off_t)off) return 0; u32 g = 0; while (g < n) { const long r = (long)read(fd, d + g, n - g); if (r <= 0) return 0; g += (u32)r; } return 1; }
int pack_read(int who, u32 off, u8 *d, u32 n) { if (who && F2) { pthread_mutex_lock(&m2); const int ok = rd(F2, off, d, n); pthread_mutex_unlock(&m2); if (ok) return 1; } pthread_mutex_lock(&mx); const int ok = F && rd(F, off, d, n); pthread_mutex_unlock(&mx); if (!ok) fprintf(stderr, "[pack] STOP: %u bytes at %u not read later\n", n, off); return ok; } // who: 0 the game's thread, 1 a background one
static void one(u32 pack, u32 off, u32 n, u32 d, char kind, u32 full) { static int st, lg = -1; pthread_mutex_lock(&mx);
  if (!st) { st = -1; for (int i = 0; names[i] && !F; i++) { F = pop_open_game(names[i]); if (F) F2 = pop_open_game(names[i]); } if (F) { fseek(F, 0, SEEK_END); fsz = (u32)ftell(F); st = 1; } lg = getenv("POP_PACK_LOG") != 0; fprintf(stderr, "[pack] one read a file: %u KB, files from %u on\n", fsz >> 10, M32(pack + 0x48)); }
  const int ok = st > 0 && off >= M32(pack + 0x48) && off <= fsz && n <= fsz - off; int late = 0, got = ok;
  if (ok && kind == 'z' && n >= 8 && gf_z_defer && gf_z_defer(off, n, full)) { static const u8 none[8] = { 0x78, 0x9c, 3, 0, 0, 0, 0, 1 }; memcpy(G + d, none, 8); late = 2; } // (the game unpacks an empty file)
  else if (ok) { if (kind == 's' && gf_rd_defer) late = gf_rd_defer(off, n); got = late == 2 || rd(F, off, G + d, late ? 4096 : n); } pthread_mutex_unlock(&mx);
  if (!got) fprintf(stderr, "[pack] STOP: %u bytes at %u not read\n", n, off);
  if (lg > 0 && !late) { u32 h = 2166136261u; for (u32 i = 0; i < n; i++) h = (h ^ M8(d + i)) * 16777619u; fprintf(stderr, "[pack] file %c %u %u %08x\n", kind, off, n, h); } } // (packchk_old.py)
// ebx = the pack, esi = the file's entry (+0x2c size, +0x30 packed size)
void H_pack_rd_z(cpu_t *c) { one(c->ebx, c->edx, M32(c->esi + 0x30), c->edi, 'z', M32(c->esi + 0x2c)); c->esp -= 0x10; } // (fread's four arguments: the game takes them off the stack later)
void H_pack_rd_eax(cpu_t *c) { one(c->ebx, c->eax, M32(c->esi + 0x2c), M32(c->edi + 4), 's', 0); }
void H_pack_rd_ecx(cpu_t *c) { one(c->ebx, c->ecx, M32(c->esi + 0x2c), M32(c->edi + 4), 's', 0); } // (mpsf)
