// native/aa1/resdll.c: the older hidden object games' data DLL (Resource.dll / Resources.dll: RAWDATA resources by name), read
// from the player's own file without loading or converting it.
// Used by aa1, aa2, mpi, mpny and mpveg (the others symlink this file). The games' gfvfs opens "res:NAME" through
// FindResourceW(module, NAME, "RAWDATA") + SizeofResource + LoadResource + LockResource on the module LoadLibraryW gave.
// - resdll_open(name), called by game_lib: indexes only the DLL's resource directory (names -> file offset, size) and returns a
//   module handle of its own (RD_MOD).
// - resdll_find(module, name, type), called by FindResourceW first: for RD_MOD and type RAWDATA it reads that one resource into
//   guest memory and returns a guest pointer to an 8-byte data entry {data - pop_base, size}, so
//   win32.c's LoadResource (pop_base + M32(h)), SizeofResource (M32(h + 4)) and LockResource work unchanged. 0 = not ours.
// - Pictures (PNG, JPEG) are decoded right after they are opened and not read again, so when more than RD_KEEP bytes of them are
//   held, the ones not looked up for the last RD_AGE lookups are dropped (and read again if asked for). Everything else stays:
//   music plays straight from this memory.
// RESDLL_TEST (PC): `cc -DRESDLL_TEST resdll.c -o t && ./t Resource.dll <folder of the extracted RAWDATA files>` checks the index
// and every resource's bytes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/types.h>

typedef struct { char name[80]; uint32_t off, size, entry, data, used, part; } rd_ent; // (entry: guest address of the data entry, data: of the bytes; 0 = not read yet / dropped; used: number of the last lookup; part: only the first RD_FRONT bytes are there)
static rd_ent *E; static int nE; static FILE *F;

static uint8_t *W; static uint32_t w0, wn; // (while indexing: the resource directory in one piece; ~80,000 tiny file reads take minutes on the Vita)
#ifdef RESDLL_TEST
static int nreads;
#define RD_COUNT nreads++,
#else
#define RD_COUNT
#endif
static int rd_at(uint32_t off, void *p, uint32_t n) { if (W && off >= w0 && n <= wn && off - w0 <= wn - n) { memcpy(p, W + (off - w0), n); return 1; }
  RD_COUNT 0; // (straight from the system, not through the C library's buffer: that gave about 3 MB a second on the Vita, 3980 ms for the menu's 11.5 MB, 12-24.
  // Reading ahead in 256 KB pieces was tried and made it worse, 8161 ms: the amount counts there, not the number of reads)
  const int fd = fileno(F); if (lseek(fd, (off_t)off, SEEK_SET) != (off_t)off) return 0;
  for (uint32_t k = 0; k < n; ) { const ssize_t r = read(fd, (uint8_t *)p + k, n - k); if (r <= 0) return 0; k += (uint32_t)r; } return 1; }
static uint32_t r32(uint32_t off) { uint32_t v = 0; uint8_t b[4]; if (rd_at(off, b, 4)) v = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; return v; }
static uint32_t r16(uint32_t off) { uint8_t b[2]; return rd_at(off, b, 2) ? (uint32_t)(b[0] | b[1] << 8) : 0; }
// a resource directory string (u16 length, UTF-16) as ASCII; 0 if it does not fit or is not ASCII
static int rd_name(uint32_t off, char *out, int cap) { uint32_t n = r16(off); if (!n || (int)n >= cap) return 0;
  for (uint32_t i = 0; i < n; i++) { uint32_t ch = r16(off + 2 + 2 * i); if (!ch || ch > 126) return 0; out[i] = (char)ch; } out[n] = 0; return 1; }
static int rd_cmp(const void *a, const void *b) { return strcasecmp(((const rd_ent *)a)->name, ((const rd_ent *)b)->name); }

// the index of every RAWDATA resource of the open DLL (F); returns the count, -1 if the file is no PE with resources
static int rd_index(void) {
  if (r16(0) != 0x5a4d) return -1; const uint32_t pe = r32(0x3c); if (r32(pe) != 0x4550) return -1;
  const uint32_t ns = r16(pe + 6), opt = pe + 24, osz = r16(pe + 20); if (r16(opt) != 0x10b) return -1;
  const uint32_t rva = r32(opt + 96 + 2 * 8); if (!rva) return -1; // (data directory 2: resources)
  uint32_t base = 0, raw = 0;
  for (uint32_t i = 0; i < ns; i++) { const uint32_t s = opt + osz + 40 * i, vs = r32(s + 8), va = r32(s + 12), rs = r32(s + 16), ro = r32(s + 20);
    if (rva >= va && rva < va + (vs > rs ? vs : rs)) { base = va; raw = ro; } }
  if (!raw && !base) return -1;
  const uint32_t root = rva - base + raw; // (file offset of the root directory; directory offsets are relative to it)
  uint8_t *w = malloc(1u << 20); if (w) { const int fd = fileno(F); uint32_t k = 0; ssize_t r; if (lseek(fd, (off_t)root, SEEK_SET) == (off_t)root) while (k < 1u << 20 && (r = read(fd, w + k, (1u << 20) - k)) > 0) k += (uint32_t)r; w0 = root; wn = k; W = w; }
  int cap = 4096, n = 0; E = malloc(sizeof *E * (size_t)cap); if (!E) return -1;
  const uint32_t nt = r16(root + 12) + r16(root + 14);
  for (uint32_t t = 0; t < nt; t++) { const uint32_t te = root + 16 + 8 * t, tid = r32(te), tdir = r32(te + 4); char tn[32];
    if (!(tid >> 31) || !(tdir >> 31) || !rd_name(root + (tid & 0x7fffffff), tn, sizeof tn) || strcasecmp(tn, "RAWDATA")) continue;
    const uint32_t d2 = root + (tdir & 0x7fffffff), nn = r16(d2 + 12) + r16(d2 + 14);
    for (uint32_t k = 0; k < nn; k++) { const uint32_t ne = d2 + 16 + 8 * k, nid = r32(ne), ndir = r32(ne + 4);
      if (!(nid >> 31) || !(ndir >> 31)) continue; // (numeric ids: the games use names only)
      const uint32_t d3 = root + (ndir & 0x7fffffff); if (r16(d3 + 12) + r16(d3 + 14) < 1) continue;
      const uint32_t le = r32(d3 + 16 + 4); if (le >> 31) continue; // (the first language's data entry)
      const uint32_t de = root + le, drva = r32(de), dsz = r32(de + 4);
      if (n == cap) { cap *= 2; rd_ent *x = realloc(E, sizeof *E * (size_t)cap); if (!x) return -1; E = x; }
      if (!rd_name(root + (nid & 0x7fffffff), E[n].name, sizeof E[n].name)) continue;
      E[n].off = drva - base + raw; E[n].size = dsz; E[n].entry = E[n].data = E[n].used = E[n].part = 0; n++; } }
  free(W); W = 0; wn = 0;
  qsort(E, (size_t)n, sizeof *E, rd_cmp); return n; }
static rd_ent *rd_lookup(const char *name) { rd_ent k; snprintf(k.name, sizeof k.name, "%s", name); return bsearch(&k, E, (size_t)nE, sizeof *E, rd_cmp); }

#ifndef RESDLL_TEST
#include "../common.h"
u32 galloc(u32 n); void gfree(u32 a); FILE *pop_open_game(const char *rel); // (pop_base: pop.h)
// Pictures of 32 KB and more are read later (gf.c gf_rd_defer, as native/mpine/packrd.c): the game gets the first 4 KB, the threads that unpack
// them read the file themselves, through a handle of their own. Not the fonts: fontcols.c needs the whole file for its key.
#include <pthread.h>
int gf_rd_defer(u32 off, u32 n) __attribute__((weak)); // (1: gf is loading a picture and the rest may come later)
enum { RD_FRONT = 4096 }; static FILE *F2; static pthread_mutex_t m2 = PTHREAD_MUTEX_INITIALIZER; static u32 nlate, blate;
int pack_read(int who, u32 off, u8 *d, u32 n) { int ok = 0; // who: 0 the game's thread, 1 a background thread
  if (!who) ok = F && rd_at(off, d, n);
  else { pthread_mutex_lock(&m2); if (F2 && lseek(fileno(F2), (off_t)off, SEEK_SET) == (off_t)off) { u32 g = 0; while (g < n) { const ssize_t k = read(fileno(F2), d + g, n - g); if (k <= 0) break; g += (u32)k; } ok = g == n; } pthread_mutex_unlock(&m2); }
  if (!ok) fprintf(stderr, "[resdll] STOP: %u bytes at %u not read later\n", n, off); return ok; }
#define RD_MOD 0x77000000u // (a module handle of its own: 0x71-0x75 are the A loaders', 0x76 gf.dll)

u32 resdll_open(const char *name) {
  if (F) return RD_MOD; F = pop_open_game(name);
  if (!F) { fprintf(stderr, "[resdll] %s: not in the game folder\n", name); return 0; }
  nE = rd_index(); if (nE <= 0) { fprintf(stderr, "[resdll] %s: no RAWDATA resources (%d)\n", name, nE); fclose(F); F = 0; return 0; }
  F2 = pop_open_game(name); fprintf(stderr, "[resdll] %s: %d resources indexed\n", name, nE); return RD_MOD; }

// a guest string argument of FindResourceW (UTF-16, or a number below 0x10000) as ASCII; 0 for a number
static int wname(u32 w, char *out, int cap) { if (w < 0x10000) return 0; int i = 0;
  for (; i < cap - 1; i++) { u32 ch = M16(w + 2 * i); if (!ch) break; out[i] = (char)(ch < 127 ? ch : '?'); } out[i] = 0; return 1; }

#define RD_KEEP (6u << 20)
#define RD_AGE 32u
u64 host_us(void); static u64 rd_us, rd_kb; static u32 rd_n; // (time spent reading: a log line now and then)
static u32 tick, held; // (lookups so far; bytes of pictures in guest memory)
static int is_pic(const rd_ent *e) { const char *x = strrchr(e->name, '.'); return x && (!strcasecmp(x, ".png") || !strcasecmp(x, ".jpg")); }
static int late(const rd_ent *e) { return F2 && gf_rd_defer && is_pic(e) && strncasecmp(e->name, "fnt", 3) ? gf_rd_defer(e->off, e->size) : 0; } // (0 all of it now, 1 its first RD_FRONT bytes, 2 nothing)
// make room for a picture of `need` bytes: drop the pictures not looked up lately
static void rd_drop(u32 need) { if (held + need <= RD_KEEP) return;
  const u32 h0 = held;
  for (int i = 0; i < nE; i++) { rd_ent *e = &E[i]; if (!e->data || tick - e->used < RD_AGE || !is_pic(e)) continue;
    if (getenv("POP_RD_POISON")) memset(G + e->data, 0xdb, e->size); // (PC test: a late reader fails visibly)
    gfree(e->data); held -= e->size; e->data = 0; }
  if (getenv("POP_RD_POISON")) fprintf(stderr, "[resdll] pictures held: %u -> %u KB\n", h0 >> 10, held >> 10); }

u32 resdll_find(u32 module, u32 name, u32 type) {
  if (module != RD_MOD || !F) return 0; char n[96], t[32];
  if (!wname(type, t, sizeof t) || strcasecmp(t, "RAWDATA") || !wname(name, n, sizeof n)) { fprintf(stderr, "[resdll] FindResourceW: not a RAWDATA name\n"); return 0; }
  rd_ent *e = rd_lookup(n); if (!e) { fprintf(stderr, "[resdll] %s: no such resource\n", n); return 0; }
  e->used = ++tick;
  if (e->data && e->part && !late(e)) { if (!rd_at(e->off, G + e->data, e->size)) { fprintf(stderr, "[resdll] %s: cannot read %u bytes\n", n, e->size); return 0; } e->part = 0; } // (asked for again, not as a picture that can wait: all of it now)
  if (!e->data) { if (is_pic(e)) rd_drop(e->size);
    const u32 d = galloc(e->size ? e->size : 1), h = e->entry ? e->entry : galloc(8);
    const u64 t0 = host_us(); const int lt = d && h ? late(e) : 0; const u32 m = lt == 2 ? 0 : lt ? RD_FRONT : e->size; const int ok = d && h && rd_at(e->off, G + d, m); rd_us += host_us() - t0; rd_kb += m; if (lt) { nlate++; blate += e->size >> 10; if (getenv("POP_RD_POISON")) memset(G + d + m, 0xdb, e->size - m); } if (++rd_n == 100 || rd_n == 350 || rd_n % 1000 == 0) fprintf(stderr, "[resdll] %u reads, %u KB, %u ms; %u pictures (%u KB) left to be read later\n", rd_n, (unsigned)(rd_kb >> 10), (unsigned)(rd_us / 1000), nlate, blate);
    if (!ok) { fprintf(stderr, "[resdll] %s: cannot read %u bytes\n", n, e->size); return 0; }
    M32(h) = d - pop_base; M32(h + 4) = e->size; e->entry = h; e->data = d; e->part = (u32)lt; if (is_pic(e)) held += e->size; }
  return e->entry; }
// one resource (e.g. "mini_background.jpg") as a malloc'ed host copy, for native code; guest memory is not touched. Caller frees; 0 = none
uint8_t *resdll_read(const char *name, u32 *size) {
  rd_ent *e = F ? rd_lookup(name) : 0; if (!e) return 0; uint8_t *p = malloc(e->size ? e->size : 1);
  if (!p || !rd_at(e->off, p, e->size)) { free(p); return 0; } if (size) *size = e->size; return p; }
#else
// PC check: the index against the extracted files, byte by byte, and lookups in lower case
int main(int argc, char **argv) {
  if (argc < 3 || !(F = fopen(argv[1], "rb"))) { fprintf(stderr, "usage: t <Resource.dll> <extracted RAWDATA folder>\n"); return 2; }
  nE = rd_index(); printf("%d resources, %d file reads outside the window\n", nE, nreads); if (nE <= 0) return 1; int bad = 0; long long tot = 0;
  for (int i = 0; i < nE; i++) { char p[1024]; snprintf(p, sizeof p, "%s/%s", argv[2], E[i].name); FILE *x = fopen(p, "rb");
    if (!x) { printf("missing on disk: %s\n", E[i].name); bad++; continue; }
    fseek(x, 0, SEEK_END); long xs = ftell(x); rewind(x); unsigned char *a = malloc(E[i].size + 1), *b = malloc((size_t)xs + 1);
    int ok = xs == (long)E[i].size && rd_at(E[i].off, a, E[i].size) && fread(b, 1, (size_t)xs, x) == (size_t)xs && !memcmp(a, b, (size_t)xs);
    if (!ok) { printf("differs: %s (%u vs %ld)\n", E[i].name, E[i].size, xs); bad++; } tot += E[i].size; free(a); free(b); fclose(x); }
  char low[80]; snprintf(low, sizeof low, "%s", E[nE / 2].name); for (char *q = low; *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 32;
  printf("lookup '%s': %s\n", low, rd_lookup(low) ? "found" : "NOT FOUND"); printf("%lld bytes, %d bad\n", tot, bad); return bad != 0; }
#endif
