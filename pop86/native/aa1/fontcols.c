// native/aa1/fontcols.c (the older hidden-object games, by symlink; hooks/<game>.txt "<addr> func H_font_cols" or "..._mpi"): where the letters
// of a font picture begin and how wide they are. The game measures every font at the menu load (aa1: 41 pictures, 5.45 Mpx) and needs the
// unpacked pixels for that (pin.c). Here the finished table is kept in a file, by the picture file's length and hash: found there, the
// picture is not unpacked now, only when it is first drawn (by the background threads if they get to it earlier).
// aa1 498190, aa2 4ad770, mpny 4bb710, eri 4cbef0 (the same code); mpi 44ebf0, mpveg 455e70 (other offsets). eax = the font, its only input
// besides the picture (the letters themselves are paired with the table later). Table: eax+0xa4 (mpi +0xc0), 256 starts, then 256 widths;
// what the scan does not reach stays as it was. The caller reads none of eax, ecx, edx afterwards.
// Checks: POP_NATIVE=2 (against the translated one), POP_FONT_CHECK=1 (each table from the file against a fresh scan).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common.h"
void H_pin_font(cpu_t *c); void H_pin_font_mpi(cpu_t *c); // pin.c: ecx = the font's texture, its pixels made readable
int gf_src(u32 T, const u8 **p, u32 *n) __attribute__((weak)); // gf.c: the loaded file's bytes
u64 host_us(void);
typedef struct { u64 h; u32 len, w, n, open; u32 v[512]; } ent; // n letters finished; open: one more was begun (its start is written, not its width)
enum { MAXE = 256, MAGIC = 0x31544e46 }; static ent *E; static u32 nE; static int state;
static const char *file(void) {
#ifdef __vita__
  return GAME_DIR "/fonts.bin";
#else
  return getenv("POP_FONT_FILE"); // (PC: only for tests)
#endif
}
// the file: MAGIC, then one entry after another, each added when its font is measured. A file of another kind or cut short: from the start again
static int restart;
static void load(void) { state = 1; E = calloc(MAXE, sizeof *E); if (!E) { state = 2; return; } const char *p = file(); FILE *f = p ? fopen(p, "rb") : 0; restart = 1; if (!f) return; u32 m = 0;
  if (fread(&m, 4, 1, f) == 1 && m == MAGIC) { nE = (u32)fread(E, sizeof *E, MAXE, f); fseek(f, 0, SEEK_END); restart = ftell(f) != (long)(4 + nE * sizeof *E); } fclose(f);
  for (u32 i = 0; i < nE; i++) if (E[i].n > 256 || E[i].open > 1 || E[i].n + E[i].open > 256) restart = 1; if (restart) nE = 0; }
static void keep(const ent *e) { const char *p = file(); if (!p) return; FILE *f = fopen(p, restart ? "wb" : "ab"); if (!f) return; const u32 m = MAGIC; if (restart) fwrite(&m, 4, 1, f); fwrite(e, sizeof *e, 1, f); fclose(f); restart = 0; }
static u64 hash(const u8 *p, u32 n) { u64 h = 1469598103934665603ull; for (; n >= 8; n -= 8, p += 8) { u64 v; memcpy(&v, p, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; } while (n--) h = (h ^ *p++) * 1099511628211ull; return h ^ h >> 32; }
static int scan(u32 P, ent *e) { const s32 W = (s32)M32(P + 0x2c), H = (s32)M32(P + 0x30); e->n = e->open = 0; if (W <= 0) return 1;
  const s32 st = (s32)M32(P + 0x38) / 4; const u32 px = M32(P + 0x4c); s32 b = 0;
  for (s32 x = 0; x < W; x++) { s32 y = 0; while (y < H && M32(px + 4u * (u32)(st * y + x)) >> 24 <= 4) y++; const int ink = y < H;
    if (ink && !e->open) { if (e->n > 255) return 0; e->open = 1; b = x; e->v[e->n] = (u32)x; }
    else if (!ink && e->open) { e->v[256 + e->n++] = (u32)(x - b); e->open = 0; if (e->n > 255) break; } } return 1; }
static void put(u32 tab, const ent *e) { for (u32 i = 0; i < e->n + e->open; i++) M32(tab + 4 * i) = e->v[i]; for (u32 i = 0; i < e->n; i++) M32(tab + 0x400 + 4 * i) = e->v[256 + i]; }
static void go(cpu_t *c, u32 tab, u32 T, void (*pin)(cpu_t *)) { static u32 calls, hits; static u64 us_pin, us_all; const u64 t0 = host_us(); NC_VOID(); c->esp += 4; if (!T) return; if (!state) load();
  const u8 *p = 0; u32 len = 0; ent *e = 0; u64 h = 0; static ent one; static int chk = -1; if (chk < 0) chk = getenv("POP_FONT_CHECK") != 0;
  const int key = state == 1 && pop_native != 2 && gf_src && gf_src(T, &p, &len) && len; if (key) { h = hash(p, len); for (u32 i = 0; i < nE && !e; i++) if (E[i].h == h && E[i].len == len && E[i].w == M32(T + 0x2c)) e = &E[i]; }
  if (e) hits++;
  if (!e || chk) { const u64 t1 = host_us(); pin(c); us_pin += host_us() - t1; scan(c->ecx, &one); one.h = h; one.len = len; one.w = M32(T + 0x2c);
    if (e) { static u32 bad; if (e->n != one.n || e->open != one.open || memcmp(e->v, one.v, 4 * (one.n + one.open)) || memcmp(e->v + 256, one.v + 256, 4 * one.n)) bad++; fprintf(stderr, "[font] CHECK: %u from the file, %u wrong\n", hits, bad); }
    else { e = &one; if (key && nE < MAXE) { E[nE++] = one; keep(&one); } } }
  put(tab, e); us_all += host_us() - t0; calls++;
  if (calls % 10 == 0) fprintf(stderr, "[font] %u fonts measured in %u ms (%u ms of it making the pixels ready), %u from the file\n", calls, (unsigned)(us_all / 1000), (unsigned)(us_pin / 1000), hits); }
void H_font_cols(cpu_t *c) { go(c, c->eax + 0xa4, M32(M32(c->eax + 0x78) + 0x6c), H_pin_font); }
void H_font_cols_mpi(cpu_t *c) { go(c, c->eax + 0xc0, M32(M32(c->eax + 0x94) + 0x88), H_pin_font_mpi); }
