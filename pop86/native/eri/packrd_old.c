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
static FILE *F; static u32 fsz; static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static const char *const names[] = { "EscapeRosecliffIsland.z", "MysteryPILosAngeles.z", "AmazingAdventures3.z", "EscapeWhisperValley.z", "MysteryPILondon.z", "data/MysteryPISanFrancisco.z", 0 };
static int rd(u32 off, u8 *d, u32 n) { const int fd = fileno(F); if (lseek(fd, (off_t)off, SEEK_SET) != (off_t)off) return 0; u32 g = 0; while (g < n) { const long r = (long)read(fd, d + g, n - g); if (r <= 0) return 0; g += (u32)r; } return 1; }
static void one(u32 pack, u32 off, u32 n, u32 d, char kind) { static int st, lg = -1; pthread_mutex_lock(&mx);
  if (!st) { st = -1; for (int i = 0; names[i] && !F; i++) F = pop_open_game(names[i]); if (F) { fseek(F, 0, SEEK_END); fsz = (u32)ftell(F); st = 1; } lg = getenv("POP_PACK_LOG") != 0; fprintf(stderr, "[pack] one read a file: %u KB, files from %u on\n", fsz >> 10, M32(pack + 0x48)); }
  const int ok = st > 0 && off >= M32(pack + 0x48) && off <= fsz && n <= fsz - off && rd(off, G + d, n); pthread_mutex_unlock(&mx);
  if (!ok) fprintf(stderr, "[pack] STOP: %u bytes at %u not read\n", n, off);
  if (lg > 0) { u32 h = 2166136261u; for (u32 i = 0; i < n; i++) h = (h ^ M8(d + i)) * 16777619u; fprintf(stderr, "[pack] file %c %u %u %08x\n", kind, off, n, h); } } // (packchk_old.py)
// ebx = the pack, esi = the file's entry (+0x2c size, +0x30 packed size)
void H_pack_rd_z(cpu_t *c) { one(c->ebx, c->edx, M32(c->esi + 0x30), c->edi, 'z'); c->esp -= 0x10; } // (fread's four arguments: the game takes them off the stack later)
void H_pack_rd_eax(cpu_t *c) { one(c->ebx, c->eax, M32(c->esi + 0x2c), M32(c->edi + 4), 's'); }
void H_pack_rd_ecx(cpu_t *c) { one(c->ebx, c->ecx, M32(c->esi + 0x2c), M32(c->edi + 4), 's'); } // (mpsf)
