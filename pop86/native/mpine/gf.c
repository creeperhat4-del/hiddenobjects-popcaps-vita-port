// native/mpine/gf.c: gf.dll, the engine library of the PopCap hidden-object games (SDL 1.2 with its own software 2D renderer), as
// native code. The game loads it with LoadLibraryW("gf.dll") and takes 59 functions with GetProcAddress (all cdecl) into a table;
// win32.c's game_lib / game_proc hooks hand out 0xF5000000 + 4k for function k, and p_dyn calls game_call(k).
// All 17 games ask for the same 59 functions, and the 10 gf.dll builds have identical code for them (CATALOGUE.md), so this file
// serves every game.
//
// What the game sees, kept in guest memory with gf.dll's layouts:
//  texture (0x54): +0 surface flags, +4 offset, +8 bits per pixel, +0xc..+0x18 R G B A masks, +0x1c..+0x1f shifts, +0x20..+0x23
//    losses, +0x24 refcount, +0x28 locked, +0x2c w, +0x30 h, +0x34 surface alpha, +0x38 pitch, +0x3c..+0x48 clip x y w h (floats),
//    +0x4c pixels, +0x50 the SDL_Surface (here a guest copy of SDL 1.2's layout; +0x28 holds our surface index)
//  display (0x38): w, h, bpp, flags, texture, surface, hwnd
//  geometry: u32 type (1 point, 2 line, 3 triangle, 4 rectangle, 5 quad), then 0x24-byte vertices: x, y, ..., u +0x18, v +0x1c,
//    colour +0x20 (a pixel value of the target's format)
//  event (20 bytes): u32 type (SDL 1.2's numbers), then per type (see ev_*)
#include "../common.h"
#include "host.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <png.h>
#include <jpeglib.h>
#include <setjmp.h>
#include <stdarg.h>

#define ARG(i) M32(c->esp + 4 + 4 * (i))
#define ARGF(i) MF(c->esp + 4 + 4 * (i))
#define CRET(v) do { c->eax = (u32)(v); c->esp += 4; return; } while (0)   // cdecl: the caller pops the arguments
void die(cpu_t *c, const char *f, ...); void p_dyn(cpu_t *c, u32 a); u32 galloc(u32 n); void gfree(u32 a); void I_PeekMessageA(cpu_t *c);
#define GF_MOD 0x76000000u
static int gf_log = -1;
#define LOG(...) do { if (gf_log) fprintf(stderr, "[gf] " __VA_ARGS__); } while (0)

// a call into the game: fn(args...) cdecl, the return value
static u32 guest(cpu_t *c, u32 fn, int n, ...) { u32 save = c->esp; va_list a; va_start(a, n); c->esp -= 4 * n + 4; M32(c->esp) = 0xdead0000;
  for (int i = 0; i < n; i++) M32(c->esp + 4 + 4 * i) = va_arg(a, u32); va_end(a); p_dyn(c, fn); c->esp = save; return c->eax; }

// ---- surfaces
enum { SRCCOLORKEY = 0x1000, SRCALPHA = 0x10000, NS = 8192 };
// Pixels live outside guest memory (the game loads all its art up front: ~170 MB at 300 images): host memory (hp), decoded on first use
// from the image file's bytes (src), and dropped again when not drawn for a while if they still match the file (not dirty).
// The game reaches pixels itself only between LockTexture and UnlockTexture (texture +0x4c): then they are copied into guest memory (gp).
// A texture made by CreateTextureFrom on the game's own pixel buffer stays there (gb: guest-backed).
typedef struct { u32 T, S, F; u32 gp; u8 *hp; u8 *src; u32 srcn; u8 kind, gb, dirty, locked, pinned, shared, lzp[5], late; /* late: src is filled or replaced by the unpacking threads */ u32 rdo; /* src is still to be read: its place in the pack + 1 */ u32 full; /* full: src is still LZMA-packed (its settings lzp), this many bytes unpacked */ int w, h, pitch, bpp; u32 m[4]; u8 sh[4], ls[4]; u32 flags, key; u8 alpha;
  int cx, cy, cw, ch; int used; u32 seen; u8 *occ; /* see occ_make */ volatile u8 pre; u8 *pp, *po; /* unpacking ahead: 0 no, 1 waiting, 2 running, 3 ready in pp / po (see pre_thread) */ u8 inq; /* in the queue of collected draws: 1 as a source, 2 as the target (see q_flush) */ } surf;
static surf SF[NS]; static int nsf = 1;   // (0 = none)
#include <malloc.h>
static double heap_mb(void) { // (host heap in use: the Vita's newlib heap is HEAP_MB)
#ifdef __vita__
  return mallinfo().uordblks / 1048576.0;
#else
  return mallinfo2().uordblks / 1048576.0;
#endif
}
static u64 tex_bytes, src_bytes; static int tex_n; static u32 frame_no;   // (decoded pixels and kept image files, for the log and the budget)
static u8 *decode(surf *s); static int qn; static void q_flush_(const char *why);
#define q_flush() q_flush_(__func__)
#define q_wr(s) q_wr_(s, __func__)
#define P(s) P_(s, __func__)
static int disp_k(void); void host_frame_wait(void);
static inline void q_wr_(surf *s, const char *why) { if (s->inq) q_flush_(why); else if (s == &SF[disp_k()]) host_frame_wait(); /* (the screen: the last picture may still be being copied) */ } // (before s's pixels change or go away)
// where a slow picture's time went (logged by present): 0 image decoding, 1 scaling / rotating, 2 drawing, 3 image files, 4 sleeping
// ---- picture files packed with LZMA (the newer games' .z packs: PNG and JPEG files packed once more). Unpacking them when they are opened was
// ~5 s of the Vita's 15 s start (389 files, 20 MB). LoadTexture only needs the size at the front, so only that is unpacked there; the
// packed file is kept and unpacked by the threads that decode ahead (or by the first use).
#include <lzma.h>
#include <zlib.h>
// (the dictionary never needs to be bigger than the file). Returns the bytes written, up to n.
u32 gf_lz_go(const u8 *props, u32 np, const u8 *src, u32 sn, u32 *used, u8 *out, u32 n, u32 full) { lzma_filter f[2] = { { LZMA_FILTER_LZMA1, 0 }, { LZMA_VLI_UNKNOWN, 0 } }; if (lzma_properties_decode(&f[0], 0, props, np) != LZMA_OK) return 0;
  lzma_options_lzma *o = f[0].options; if (o->dict_size > full) o->dict_size = full < 4096 ? 4096 : full; lzma_stream z = LZMA_STREAM_INIT; if (lzma_raw_decoder(&z, f) != LZMA_OK) { free(o); return 0; }
  z.next_in = src; z.avail_in = sn; z.next_out = out; z.avail_out = n; lzma_code(&z, n < full ? LZMA_RUN : LZMA_FINISH); n = (u32)z.total_out; if (used) *used = (u32)z.total_in; lzma_end(&z); free(o); return n; }
enum { LZ_FRONT = 4096 }; static int lz_want; static struct { u8 *c; const u8 *front; u32 n, full; u8 p[5]; } lz_got;
// from the game's own LzmaUncompress call (winw.c): 1 = kept for later, only the front written
// The same for files stored plainly in the pack (native/mpine/packrd.c, weak: only there): LZ_FRONT bytes now, the rest when it is unpacked
int pack_read(int who, u32 off, u8 *d, u32 n) __attribute__((weak)); static struct { u32 off, n; } rd_got; static u32 rd_n; static pthread_t main_t;
// Pictures whose size is known (out_<game>/pop_zsizes.c, made by tools/picsizes.py): nothing is read when the game opens them, not even their
// front. On the Vita an open cost 1.2 ms for its 4 KB: 1.7 s at a start, 110 ms at each new scene; the old .z packs read and unpacked every file there.
extern const unsigned game_sizes_n __attribute__((weak)), game_sizes[][3] __attribute__((weak)); static u32 rd_info, rd_full; // (rd_info: of the picture in rd_got, w | h << 13 | alpha << 26 | jpeg << 27; rd_full: it is zlib-packed, its size)
static u32 sz_find(u32 off, u32 n) { static int on = -1; if (on < 0) on = &game_sizes_n && !getenv("POP_GF_NOSIZES"); if (!on) return 0; u32 a = 0, b = game_sizes_n; while (a < b) { const u32 m = (a + b) / 2; if (game_sizes[m][0] < off) a = m + 1; else b = m; } return a < game_sizes_n && game_sizes[a][0] == off && game_sizes[a][1] == n ? game_sizes[a][2] : 0; }
// 0: read it all now, 1: LZ_FRONT bytes, 2: nothing
int gf_rd_defer(u32 off, u32 n) { static int on = -1; if (on < 0) on = pack_read && !getenv("POP_GF_NORD"); if (!on || !lz_want || lz_got.c || rd_got.n) return 0; rd_info = sz_find(off, n); rd_full = 0; if (!rd_info && n < 8 * LZ_FRONT) return 0; rd_got.off = off; rd_got.n = n; return rd_info ? 2 : 1; }
int gf_z_defer(u32 off, u32 n, u32 full) { if (!pack_read || !lz_want || lz_got.c || rd_got.n || !(rd_info = sz_find(off, n))) return 0; rd_got.off = off; rd_got.n = n; rd_full = full; return 1; } // (a zlib-packed one, native/eri/packrd_old.c)
int gf_lz_defer(u8 *dst, u32 full, const u8 *src, u32 n, const u8 *props, u32 np) { if (!lz_want || lz_got.c || np != 5 || full < 4 * LZ_FRONT || gf_lz_go(props, np, src, n, 0, dst, LZ_FRONT, full) != LZ_FRONT) return 0;
  u8 *c = malloc(n); if (!c) return 0; memcpy(c, src, n); lz_got.c = c; lz_got.n = n; lz_got.full = full; lz_got.front = dst; memcpy(lz_got.p, props, 5); return 1; }
static u32 lz_n, rd_us[5], ld_us[2]; /* reading a picture file: open, read, close, copy, buffers; making its texture, handing it to the unpack threads */
static u64 tm_us[5], tm_n[5], tm_px[5]; // (decoding inside a draw is counted as decoding only)
static u32 fl_n; static u64 fl_us; // (painting the collected draws: counted as drawing, not where it happened to be triggered)
#define TM0 const u64 tm0_ = host_us(), tmi_ = tm_us[0] + fl_us
#define TM1(k, px) do { tm_us[k] += host_us() - tm0_ - (tm_us[0] + fl_us - tmi_); tm_n[k]++; tm_px[k] += (u64)(px); } while (0)
static int sidx(u32 T) { if (!T) return 0; u32 S = M32(T + 0x50); if (!S) return 0; u32 k = M32(S + 0x28); return k > 0 && k < NS && SF[k].used && SF[k].T == T ? (int)k : 0; }
static void mask_shift(u32 m, u8 *sh, u8 *ls) { u8 s = 0, l = 8; if (m) { while (!(m >> s & 1)) s++; u32 v = m >> s; l = 8; while (v & 1) { v >>= 1; l--; } } *sh = s; *ls = l; }
// the game-visible fields from the host copy (surface, its pixel format, the texture)
static void s_sync(int k) { surf *s = &SF[k]; u32 T = s->T, S = s->S, F = s->F;
  M32(F + 0) = 0; M8(F + 4) = (u8)s->bpp; M8(F + 5) = (u8)((s->bpp + 7) / 8); for (int i = 0; i < 4; i++) { M8(F + 6 + i) = s->ls[i]; M8(F + 10 + i) = s->sh[i]; M32(F + 0x10 + 4 * i) = s->m[i]; }
  M32(F + 0x20) = s->key; M8(F + 0x24) = s->alpha;
  M32(S + 0) = s->flags; M32(S + 4) = F; M32(S + 8) = (u32)s->w; M32(S + 0xc) = (u32)s->h; M16(S + 0x10) = (u16)s->pitch; M32(S + 0x14) = s->gp; M32(S + 0x18) = 0; M32(S + 0x1c) = 0;
  M16(S + 0x20) = (u16)s->cx; M16(S + 0x22) = (u16)s->cy; M16(S + 0x24) = (u16)s->cw; M16(S + 0x26) = (u16)s->ch; M32(S + 0x28) = (u32)k; M32(S + 0x2c) = 0; M32(S + 0x38) = 1;
  M32(T + 0) = s->flags; M32(T + 4) = 0; M32(T + 8) = (u32)s->bpp; for (int i = 0; i < 4; i++) { M32(T + 0xc + 4 * i) = s->m[i]; M8(T + 0x1c + i) = s->sh[i]; M8(T + 0x20 + i) = s->ls[i]; }
  M32(T + 0x28) = 0; M32(T + 0x2c) = (u32)s->w; M32(T + 0x30) = (u32)s->h; M8(T + 0x34) = s->alpha; M32(T + 0x38) = (u32)s->pitch;
  MF(T + 0x3c) = (float)s->cx; MF(T + 0x40) = (float)s->cy; MF(T + 0x44) = (float)s->cw; MF(T + 0x48) = (float)s->ch; M32(T + 0x4c) = s->gp; M32(T + 0x50) = S; }
// a new surface (pixels: 0 = allocate, cleared); returns its texture object
static u32 s_new(int w, int h, int bpp, u32 rm, u32 gm, u32 bm, u32 am, u32 pix, int pitch) {
  int k = 0; for (int i = 1; i < nsf; i++) if (!SF[i].used) { k = i; break; } if (!k) { if (nsf >= NS) { fprintf(stderr, "[gf] out of surfaces\n"); return 0; } k = nsf++; }
  surf *s = &SF[k]; memset(s, 0, sizeof *s); s->used = 1; s->w = w; s->h = h; s->bpp = bpp;
  if (bpp == 32 && !rm && !gm && !bm) { rm = 0xff0000; gm = 0xff00; bm = 0xff; } if (bpp == 24 && !rm && !gm && !bm) { rm = 0xff0000; gm = 0xff00; bm = 0xff; }
  if (bpp == 16 && !rm && !gm && !bm) { rm = 0xf800; gm = 0x7e0; bm = 0x1f; }
  s->m[0] = rm; s->m[1] = gm; s->m[2] = bm; s->m[3] = am; for (int i = 0; i < 4; i++) mask_shift(s->m[i], &s->sh[i], &s->ls[i]);
  s->pitch = pix ? pitch : ((w * ((bpp + 7) / 8)) + 3) & ~3; s->gb = pix != 0; s->gp = pix; tex_n++;
  s->flags = am ? SRCALPHA : 0; s->alpha = 255; s->cw = w; s->ch = h;
  s->T = galloc(0x54); s->S = galloc(0x3c); s->F = galloc(0x28); memset(G + s->T, 0, 0x54); memset(G + s->S, 0, 0x3c); memset(G + s->F, 0, 0x28);
  s_sync(k); return s->T; }
static void s_drop(surf *s) { q_wr(s); free(s->occ); s->occ = 0; if (s->hp) { free(s->hp); s->hp = 0; tex_bytes -= (u64)s->pitch * (u64)s->h; } }
static void pre_drop(surf *s);
// A picture that goes away while draws of it still wait (the flying item, the sparkles: scaled anew for every picture and freed at once)
// keeps its pixels until they are painted. Painting at once cut the picture into 5 to 7 passes, and what a later pass covers was drawn (12-24)
static void q_keep(surf *s);
static void s_free(int k) { surf *s = &SF[k]; if (s->inq == 1 && s->hp && !s->gb && !s->locked && !s->pinned) q_keep(s); q_wr(s); pre_drop(s); if ((s->locked || s->pinned) && s->gp && !(s->gb && !s->pinned)) gfree(s->gp); s_drop(s); if (s->src) { free(s->src); src_bytes -= s->srcn; s->src = 0; } tex_n--; gfree(s->T); gfree(s->S); gfree(s->F); s->used = 0; }
// the fields the game may have changed in the texture object (surface alpha at +0x34)
static void s_pull(int k) { SF[k].alpha = M8(SF[k].T + 0x34); }

// the pixels of a surface, wherever they are now (decoded or allocated on first use)
static void ahead(surf *s, u32 was);
static inline u8 *P_(surf *s, const char *why) { if (s->inq == 2) q_flush_(why); const u32 was = s->seen; s->seen = frame_no; if (s->gb || s->locked) return G + s->gp; if (s->hp) return s->hp; if (s->src && !s->pre) ahead(s, was); return decode(s); }
// pixel access: any format to 8-bit r g b a and back
static inline u32 px_get(surf *s, int x, int y) { const u8 *p = P(s) + (size_t)y * (size_t)s->pitch;
  switch (s->bpp) { case 32: return *(const u32 *)(const void *)(p + 4 * x); case 24: p += 3 * x; return p[0] | p[1] << 8 | (u32)p[2] << 16; case 16: return *(const u16 *)(const void *)(p + 2 * x); default: return p[x]; } }
static inline void px_put(surf *s, int x, int y, u32 v) { u8 *p = P(s) + (size_t)y * (size_t)s->pitch;
  switch (s->bpp) { case 32: *(u32 *)(void *)(p + 4 * x) = v; break; case 24: p += 3 * x; p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); break; case 16: *(u16 *)(void *)(p + 2 * x) = (u16)v; break; default: p[x] = (u8)v; } }
static inline void unmap(const surf *s, u32 v, int *o) { for (int i = 0; i < 3; i++) o[i] = (int)(((v & s->m[i]) >> s->sh[i]) << s->ls[i]); o[3] = s->m[3] ? (int)(((v & s->m[3]) >> s->sh[3]) << s->ls[3]) : 255; }
static inline u32 map(const surf *s, const int *q) { u32 v = 0; for (int i = 0; i < 4; i++) if (s->m[i]) v |= ((u32)(q[i] >> s->ls[i]) << s->sh[i]) & s->m[i]; return v; }

// SDL 1.2's blit: per-pixel alpha (source with an alpha channel and SRCALPHA; the surface alpha is then ignored, as SDL 1.2 does),
// surface alpha (SRCALPHA without an alpha channel), colour key; the destination's alpha channel is kept when blending
// Blits onto a 32-bit BGRA target (the screen and most targets) from the three layouts pictures have: 1 = BGRA, 2 = RGBA (PNG with
// alpha as SDL_image gives it), 3 = 24-bit RGB (JPEG, opaque PNG). Each row is brought to BGRA, then copied or blended. The result
// must equal blit_any's (POP_GF_CHECK=1 compares every blit): an opaque pixel sets the target's alpha to 255, a blended one keeps it.
static int layout(const surf *s) {
  if (s->bpp == 32 && s->m[1] == 0xff00 && (!s->m[3] || s->m[3] == 0xff000000u)) { if (s->m[0] == 0xff0000 && s->m[2] == 0xff) return 1; if (s->m[0] == 0xff && s->m[2] == 0xff0000) return 2; }
  return s->bpp == 24 && s->m[0] == 0xff && s->m[1] == 0xff00 && s->m[2] == 0xff0000 ? 3 : 0; }
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
static void to_bgra(u32 *o, const u8 *p, int w, int lay) { int x = 0; // (alpha: the source's byte, 255 for 24-bit)
  if (lay == 1) { memcpy(o, p, 4 * (size_t)w); return; }
#ifdef __ARM_NEON
  if (lay == 2) for (; x + 16 <= w; x += 16) { __builtin_prefetch(p + 4 * x + 256); __builtin_prefetch(p + 4 * x + 288); uint8x16x4_t v = vld4q_u8(p + 4 * x); uint8x16_t t = v.val[0]; v.val[0] = v.val[2]; v.val[2] = t; vst4q_u8((u8 *)(o + x), v); }
  else for (; x + 16 <= w; x += 16) { __builtin_prefetch(p + 3 * x + 192); __builtin_prefetch(p + 3 * x + 224); uint8x16x3_t v = vld3q_u8(p + 3 * x); uint8x16x4_t q = {{ v.val[2], v.val[1], v.val[0], vdupq_n_u8(255) }}; vst4q_u8((u8 *)(o + x), q); }
#endif
  if (lay == 2) for (; x < w; x++) { u32 v; memcpy(&v, p + 4 * x, 4); o[x] = (v & 0xff00ff00u) | (v & 0xff) << 16 | (v >> 16 & 0xff); }
  else for (; x < w; x++) o[x] = 0xff000000u | (u32)p[3 * x] << 16 | (u32)p[3 * x + 1] << 8 | p[3 * x + 2]; }
static void blend_row(u32 *dp, const u32 *line, int w, int pa, int sa, int vec);
static void blit_row(u32 *dp, const u8 *p, int w, int lay, int sal, int dal, int pa, int sa) { u32 line[4096] __attribute__((aligned(16)));
  if (!pa && sa == 255) { to_bgra(dp, p, w, lay); if (!sal || !dal) for (int x = 0; x < w; x++) dp[x] |= 0xff000000u; return; }
  to_bgra(line, p, w, lay); blend_row(dp, line, w, pa, sa, 1); }
static void blend_row(u32 *dp, const u32 *line, int w, int pa, int sa, int vec) { int x = 0; (void)vec;
#ifdef __ARM_NEON
  // 8 pixels at once; exact: o + ((v - o) a >> 8) = (256 o - o a + v a) >> 8, and (a s + 127) / 255 = (t + 1 + (t >> 8)) >> 8 with t = a s + 127
  if (vec) { const uint8x8_t vs = vdup_n_u8((u8)sa), ff = vdup_n_u8(255); const uint16x8_t c127 = vdupq_n_u16(127), c1 = vdupq_n_u16(1);
    for (; x + 8 <= w; x += 8) { __builtin_prefetch(dp + x + 48); uint8x8x4_t v = vld4_u8((const u8 *)(line + x)); uint8x8_t a = pa ? v.val[3] : vs;
      if (pa && sa != 255) { uint16x8_t t = vaddq_u16(vmull_u8(a, vs), c127); a = vshrn_n_u16(vaddq_u16(vaddq_u16(t, c1), vshrq_n_u16(t, 8)), 8); }
      const u64 all = vget_lane_u64(vreinterpret_u64_u8(a), 0); if (!all) continue; if (all == ~0ull) { v.val[3] = ff; vst4_u8((u8 *)(dp + x), v); continue; }
      uint8x8x4_t o = vld4_u8((const u8 *)(dp + x)); const uint8x8_t op = vceq_u8(a, ff);
      for (int k = 0; k < 3; k++) { uint8x8_t r = vshrn_n_u16(vaddq_u16(vsubq_u16(vshll_n_u8(o.val[k], 8), vmull_u8(o.val[k], a)), vmull_u8(v.val[k], a)), 8); o.val[k] = vbsl_u8(op, v.val[k], r); }
      o.val[3] = vbsl_u8(op, ff, o.val[3]); vst4_u8((u8 *)(dp + x), o); } }
#endif
  for (; x < w; x++) { u32 v = line[x], a = pa ? v >> 24 : (u32)sa; if (pa && sa != 255) a = (a * (u32)sa + 127) / 255; if (!a) continue; u32 o = dp[x];
    if (a == 255) { dp[x] = v | 0xff000000u; continue; }
    // (per channel o + ((v - o) * a >> 8) with the sign kept, as blit_any)
    int ob = o & 0xff, og = o >> 8 & 0xff, or_ = o >> 16 & 0xff; ob += (((int)(v & 0xff) - ob) * (int)a) >> 8; og += (((int)(v >> 8 & 0xff) - og) * (int)a) >> 8; or_ += (((int)(v >> 16 & 0xff) - or_) * (int)a) >> 8;
    dp[x] = (o & 0xff000000u) | (u32)or_ << 16 | (u32)og << 8 | (u32)ob; } }
static void blit_any(surf *s, int sx, int sy, int w, int h, surf *d, int dx, int dy, int pa, int sa, int ck) {
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    u32 v = px_get(s, sx + x, sy + y); if (ck && (v & ~s->m[3]) == (s->key & ~s->m[3])) continue;
    int q[4]; unmap(s, v, q); int a = pa ? (sa == 255 ? q[3] : (q[3] * sa + 127) / 255) : sa;
    if (a == 255 || !(s->flags & SRCALPHA)) { if (!d->m[3]) q[3] = 255; else if (!s->m[3]) q[3] = 255; px_put(d, dx + x, dy + y, map(d, q)); continue; }
    if (!a) continue; int o[4]; unmap(d, px_get(d, dx + x, dy + y), o);
    for (int i = 0; i < 3; i++) o[i] += ((q[i] - o[i]) * a) >> 8; px_put(d, dx + x, dy + y, map(d, o)); } }
static u32 pn_n, pn_kb, pn_us; // (pictures copied into the game's memory, for the slow picture line)
static u32 clip_n, clip_max; static u64 clip_all; // (drawing areas set: one per object and changed area, region.c)
static u64 st_inv, st_invpx, st_fast, st_slow, st_scaled, st_slowpx, st_scaledpx; // (drawing counts, logged every 600 pictures: present)
// POP_GF_TRACE=<picture number>[,<count>]: every draw, target change and lock of those pictures, for planning the GPU drawing
static int trace_on(void) { static long a = -2, n = 3; if (a == -2) { const char *e = getenv("POP_GF_TRACE"); a = e ? strtol(e, (char **)&e, 10) : -1; if (e && *e == ',') n = atol(e + 1); } return a >= 0 && (long)frame_no >= a && (long)frame_no < a + n; }
// ---- the draws of a picture, collected and painted together on three cores (12-24). A scroll redraws the scene in ~300 draws of a few
// thousand pixels: 110 ms on the game's core alone. They are only noted (q_add) until the picture is shown or something needs or changes
// the pixels involved (q_wr, P: q_flush); then the screen is painted in bands of 32 rows, every band with all its draws in their order:
// the bands do not depend on each other, and a band stays in the cache. The game thread and helpers on cores 1 and 2 take band after band.
// A helper that comes too late finds the job closed and goes back to sleep. Off: onecore.txt / POP_GF_ONECORE (paints alone).
typedef struct { const surf *s, *d; const u8 *sb; u8 *db; int sx, sy, dx, dy, w, h, lay, pa, sa; const u8 *occ; u32 col; } bjob; // (s = 0: a filled rectangle of colour col)
static void rows_draw(const bjob *j, int y0, int y1) { const surf *s = j->s, *d = j->d;
  if (!s) { for (int y = y0; y < y1; y++) { u32 *dp = (u32 *)(void *)(j->db + (size_t)(j->dy + y) * d->pitch) + j->dx; for (int x = 0; x < j->w; x++) dp[x] = j->col; } return; }
  const int w = j->w, bw = (s->w + 31) / 32, dal = d->m[3] != 0, sx = j->sx;
  for (int y = y0; y < y1; y++) { const u8 *sp = j->sb + (size_t)(j->sy + y) * s->pitch; u32 *dp = (u32 *)(void *)(j->db + (size_t)(j->dy + y) * d->pitch) + j->dx;
    if (!j->occ) { blit_row(dp, sp + (size_t)sx * (s->bpp / 8), w, j->lay, s->m[3] != 0, dal, j->pa, j->sa); continue; }
    const u8 *o = j->occ + (size_t)(j->sy + y) * bw; // (empty parts skipped, opaque ones copied: occ_make)
    for (int x = 0; x < w; ) { const u8 k = o[(sx + x) >> 5]; int e = (((sx + x) >> 5) + 1) * 32 - sx; while (e < w && o[(sx + e) >> 5] == k) e += 32; if (e > w) e = w;
      if (k) blit_row(dp + x, sp + 4 * (size_t)(sx + x), e - x, j->lay, 1, dal, k == 1 && j->sa == 255 ? 0 : 1, j->sa); x = e; } } }
#include <semaphore.h>
enum { POOL_N = 2, POOL_ROWS = 32, POOL_CLOSED = 0x100, QMAX = 2048 };
static bjob Q[QMAX]; static surf *qd; static u64 qpx; static int qy0, qy1; // (the rows touched)
static volatile int pool_next, pool_state = POOL_CLOSED; // (state: helpers in the job, + CLOSED)
#ifdef __vita__
int sceKernelCreateSema(const char *, u32, int, int, void *); int sceKernelSignalSema(int, int); int sceKernelWaitSema(int, int, u32 *); int sceKernelCreateThread(const char *, int (*)(u32, void *), int, u32, u32, int, const void *); int sceKernelStartThread(int, u32, void *);
static int pool_sem[POOL_N];
#define SEM_WAIT(i) sceKernelWaitSema(pool_sem[i], 1, 0)
#define SEM_POST(i) sceKernelSignalSema(pool_sem[i], 1)
#else
static sem_t pool_sem[POOL_N];
#define SEM_WAIT(i) sem_wait(&pool_sem[i])
#define SEM_POST(i) sem_post(&pool_sem[i])
#endif
// One band. A draw that a later opaque one covers completely within the band is left out: when an item is found the game redraws the scene
// once around every sparkle, up to 20 times over (12-24: 18 Mpx in one picture for a screen of 0.8).
static volatile u32 cull_px;
// What a later opaque one covers at the left or right end only is cut off (12-24: the menus draw a whole background, then a second one over 87 % of it).
static void band_draw(int y, int e) { struct { u16 i; short x0, x1; } L[QMAX]; int n = 0, no = 0; struct { int x0, x1, y0, y1; } O[24]; u32 cut = 0;
  for (int i = qn - 1; i >= 0; i--) { const bjob *j = &Q[i]; const int a = y > j->dy ? y : j->dy, b = e < j->dy + j->h ? e : j->dy + j->h, w0 = j->dx, w1 = j->dx + j->w; if (a >= b) continue; int x0 = w0, x1 = w1;
    for (int again = 1; again && x0 < x1;) { again = 0; for (int k = 0; k < no && x0 < x1; k++) { if (O[k].y0 > a || O[k].y1 < b) continue;
        if (O[k].x0 <= x0 && O[k].x1 > x0) { x0 = O[k].x1; again = 1; } if (O[k].x1 >= x1 && O[k].x0 < x1) { x1 = O[k].x0; again = 1; } } }
    if (x0 >= x1) { cut += (u32)((w1 - w0) * (b - a)); continue; } cut += (u32)((w1 - w0 - (x1 - x0)) * (b - a));
    L[n].i = (u16)i; L[n].x0 = (short)x0; L[n++].x1 = (short)x1; if ((!j->s || (!j->pa && j->sa == 255)) && no < 24 && w1 - w0 >= 32) { O[no].x0 = w0; O[no].x1 = w1; O[no].y0 = a; O[no++].y1 = b; } }
  while (n--) { const bjob *j = &Q[L[n].i]; bjob t; if (L[n].x0 != j->dx || L[n].x1 != j->dx + j->w) { t = *j; t.sx += L[n].x0 - t.dx; t.dx = L[n].x0; t.w = L[n].x1 - L[n].x0; j = &t; }
    rows_draw(j, y > j->dy ? y - j->dy : 0, e - j->dy < j->h ? e - j->dy : j->h); } if (cut) __sync_fetch_and_add(&cull_px, cut); }
static void (*volatile pool_fn)(int, int) = band_draw; static volatile int pool_end; // (the job: rows y to e of it, up to pool_end)
static void pool_rows(void) { void (*const fn)(int, int) = pool_fn; const int end = pool_end; for (;;) { const int y = __sync_fetch_and_add(&pool_next, POOL_ROWS); if (y >= end) return; fn(y, y + POOL_ROWS < end ? y + POOL_ROWS : end); } }
static void pool_help(int i) { for (;;) { SEM_WAIT(i); for (;;) { const int v = pool_state; if (v & POOL_CLOSED) break; if (__sync_bool_compare_and_swap(&pool_state, v, v + 1)) { __sync_synchronize(); pool_rows(); __sync_fetch_and_sub(&pool_state, 1); break; } } } }
#ifdef __vita__
static int pool_thread(u32 n, void *a) { (void)n; pool_help(*(int *)a); return 0; }
static int pool_start(void) { for (int i = 0; i < POOL_N; i++) { pool_sem[i] = sceKernelCreateSema("gf_rows", 0, 0, 1, 0); const int t = sceKernelCreateThread("gf_rows", pool_thread, 0x10000100 - 24, 0x10000, 0, i ? 0x40000 : 0x20000, 0); if (pool_sem[i] < 0 || t < 0 || sceKernelStartThread(t, sizeof i, &i) < 0) return 0; } return 1; }
#else
static void *pool_thread(void *a) { pool_help((int)(size_t)a); return 0; }
static int pool_start(void) { for (int i = 0; i < POOL_N; i++) { pthread_t t; if (sem_init(&pool_sem[i], 0, 0) || pthread_create(&t, 0, pool_thread, (void *)(size_t)i)) return 0; } return 1; }
#endif
static int q_on(void) { static int on = -1; if (on < 0) on = getenv("POP_GF_NOQUEUE") == 0 && getenv("POP_GF_CHECK") == 0; return on; }
int host_flag(const char *n) __attribute__((weak));
// POP_GF_QCHECK=1 (PC): every draw is also done at once in a shadow of the screen, and compared after each painting (stale or misordered draws)
static int q_chk(void) { static int on = -1; if (on < 0) on = getenv("POP_GF_QCHECK") != 0; return on; }
static u8 *q_shadow; static size_t q_shn;
void host_frame_wait(void);
// rows y0 to y1 of a job, on three cores when it is worth it (game thread only; one job at a time)
static void pool_run(void (*fn)(int, int), int y0, int y1, int big) { static int on = -1; if (on < 0) { on = !getenv("POP_GF_ONECORE") && !(host_flag && host_flag("onecore.txt")) && pool_start(); LOG("drawing on %d cores\n", on ? POOL_N + 1 : 1); }
  pool_fn = fn; pool_end = y1; pool_next = y0; __sync_synchronize(); const int many = on && big && y1 - y0 > POOL_ROWS;
  if (many) { pool_state = 0; __sync_synchronize(); for (int i = 0; i < POOL_N; i++) SEM_POST(i); }
  pool_rows(); if (many) { __sync_fetch_and_or(&pool_state, POOL_CLOSED); while (pool_state != POOL_CLOSED) __sync_synchronize(); } __sync_synchronize(); }
enum { KEEP = 256 }; static surf *kept[KEEP]; static int nkept; static u64 kept_b;
static int disp_k(void);
// (any texture can be the target, not only the screen: pop-ups and screen changes are put together in one first, 90 ms on one core until 12-24)
static void q_flush_(const char *why) { if (!qn) return; if (trace_on()) fprintf(stderr, "[tr] %u paint: %d draws, by %s\n", frame_no, qn, why); const u64 t0 = host_us(); if (qd == &SF[disp_k()]) host_frame_wait(); /* (the last picture is still being copied: not painted into) */
  pool_run(band_draw, qy0, qy1, qpx >= 16000);
  for (int i = 0; i < qn; i++) if (Q[i].s) ((surf *)Q[i].s)->inq = 0; qd->inq = 0; fl_n++;
  if (q_chk()) { static u64 n, bad; n++; if (q_shadow && memcmp(q_shadow, qd->hp, q_shn) && bad++ < 10) { size_t k = 0; while (q_shadow[k] == qd->hp[k]) k++; LOG("QCHECK: picture %u: collected draws (%d) differ first at %d,%d\n", frame_no, qn, (int)(k % (size_t)qd->pitch / 4), (int)(k / (size_t)qd->pitch)); }
    if (n % 1000 == 0) LOG("QCHECK: %llu paintings compared, %llu differ\n", (unsigned long long)n, (unsigned long long)bad); }
  while (nkept) { surf *g = kept[--nkept]; free(g->hp); free(g->occ); free(g); } kept_b = 0;
  qn = 0; qd = 0; qpx = 0; const u64 dt = host_us() - t0; fl_us += dt; tm_us[2] += dt; }
static void q_keep(surf *s) { if (nkept == KEEP || kept_b > (8u << 20)) return; surf *g = malloc(sizeof *g); if (!g) return; *g = *s; g->src = 0; for (int i = 0; i < qn; i++) if (Q[i].s == s) Q[i].s = g;
  kept[nkept++] = g; kept_b += (u64)s->pitch * (u64)s->h; tex_bytes -= (u64)s->pitch * (u64)s->h; s->hp = 0; s->occ = 0; s->inq = 0; }
static void q_add(const bjob *j, surf *s, surf *d) { if (qn == QMAX || (qn && qd != d)) q_flush(); if (!qn) { qd = d; d->inq = 2; qy0 = j->dy; qy1 = j->dy + j->h; if (q_chk()) { q_shn = (size_t)d->pitch * (size_t)d->h; q_shadow = realloc(q_shadow, q_shn); memcpy(q_shadow, d->hp, q_shn); } }
  if (j->dy < qy0) qy0 = j->dy; if (j->dy + j->h > qy1) qy1 = j->dy + j->h; qpx += (u64)j->w * (u64)j->h; if (s) s->inq = 1; Q[qn++] = *j;
  if (q_chk()) { bjob k = *j; k.db = q_shadow; rows_draw(&k, 0, k.h); } }
static int disp_k(void);
static void blit_(int si, int sx, int sy, int w, int h, int di, int dx, int dy) {
  surf *s = &SF[si], *d = &SF[di];
  if (sx < 0) { w += sx; dx -= sx; sx = 0; } if (sy < 0) { h += sy; dy -= sy; sy = 0; } if (sx + w > s->w) w = s->w - sx; if (sy + h > s->h) h = s->h - sy;
  if (dx < d->cx) { int t = d->cx - dx; w -= t; sx += t; dx = d->cx; } if (dy < d->cy) { int t = d->cy - dy; h -= t; sy += t; dy = d->cy; }
  if (dx + w > d->cx + d->cw) w = d->cx + d->cw - dx; if (dy + h > d->cy + d->ch) h = d->cy + d->ch - dy; if (w <= 0 || h <= 0) return;
  // (test 12-24: the surface alpha also scales per-pixel alpha, unlike stock SDL 1.2: the game fades RGBA panels with it)
  const int pa = (s->flags & SRCALPHA) && s->m[3], sa = (s->flags & SRCALPHA) ? s->alpha : 255, ck = (s->flags & SRCCOLORKEY) != 0;
  if (trace_on()) fprintf(stderr, "[tr] %u blit %d(%dx%d%s%s) %d,%d %dx%d -> %d(%dx%d) %d,%d alpha %d%s\n", frame_no, si, s->w, s->h, s->src ? " file" : "", s->m[3] ? " A" : "", sx, sy, w, h, di, d->w, d->h, dx, dy, sa, pa ? " blend" : "");
  d->dirty = 1; const int lay = d->bpp == 32 && d->m[0] == 0xff0000 && d->m[1] == 0xff00 && d->m[2] == 0xff && (!d->m[3] || d->m[3] == 0xff000000u) && !ck && w <= 4096 ? layout(s) : 0;
  if (!lay) { st_slow++; st_slowpx += (u64)w * (u64)h;
    static int nl; if (nl < 8) { nl++; LOG("slow blit %dx%d: source %d bits masks %x %x %x %x key %d, target %d bits masks %x %x %x %x\n", w, h, s->bpp, s->m[0], s->m[1], s->m[2], s->m[3], ck, d->bpp, d->m[0], d->m[1], d->m[2], d->m[3]); }
    q_wr(d); blit_any(s, sx, sy, w, h, d, dx, dy, pa, sa, ck); return; }
  st_fast++; u8 *sb = P(s), *db; if (!sa) { st_inv++; st_invpx += (u64)w * (u64)h; return; } // (wholly transparent, as the game leaves panels between fades: changes nothing; the source still counts as used)
  const int qok = q_on() && si != di && !d->gb && !d->locked && d->hp && (!s->gb || (s->pinned && !s->shared)) && !s->locked; // (pinned: the game only reads those; not queueing them forced a painting per draw, 12-24)
  if (qok) { d->seen = frame_no; db = d->hp; } else { q_wr(d); db = P(d); }
  static int chk = -1; if (chk < 0) chk = getenv("POP_GF_CHECK") != 0; u32 *was = 0, *got = 0; const size_t rb = 4 * (size_t)w;
#define ROW(y) ((u32 *)(void *)(db + (size_t)(dy + (y)) * d->pitch) + dx)
  if (chk) { was = malloc(rb * (size_t)h); got = malloc(rb * (size_t)h); for (int y = 0; y < h; y++) memcpy(was + (size_t)y * w, ROW(y), rb); }
  const bjob jb = { s, d, sb, db, sx, sy, dx, dy, w, h, lay, pa, sa, pa && s->occ && !s->dirty && !s->locked ? s->occ : 0, 0 };
  if (qok) { q_add(&jb, s, d); return; }
  { const u64 t0 = host_us(); rows_draw(&jb, 0, h); tm_us[2] += host_us() - t0; }
  if (chk) { static u64 nb, bad; for (int y = 0; y < h; y++) { memcpy(got + (size_t)y * w, ROW(y), rb); memcpy(ROW(y), was + (size_t)y * w, rb); }
    blit_any(s, sx, sy, w, h, d, dx, dy, pa, sa, ck); int f = -1; const u32 mk = d->m[3] ? 0xffffffffu : 0xffffffu; for (int y = 0; y < h && f < 0; y++) for (int x = 0; x < w; x++) if ((ROW(y)[x] ^ got[(size_t)y * w + x]) & mk) { f = y * w + x; break; }
    nb++; if (f >= 0 && bad++ < 10) LOG("CHECK: fast blit differs: layout %d, source alpha %x, target alpha %x, per-pixel %d, surface alpha %d: was %08x, fast %08x, general %08x\n", lay, s->m[3], d->m[3], pa, sa, was[f], got[f], ROW(f / w)[f % w]);
    if (nb % 5000 == 0) LOG("CHECK: %llu fast blits compared, %llu differ\n", (unsigned long long)nb, (unsigned long long)bad); free(was); free(got); }
#undef ROW
}
static void blit(int si, int sx, int sy, int w, int h, int di, int dx, int dy) { tm_n[2]++; tm_px[2] += (u64)(w * h); blit_(si, sx, sy, w, h, di, dx, dy); } // (not timed one by one: a menu has 700 a picture; q_flush times the painting)
static void fill(int di, int x, int y, int w, int h, u32 col) { surf *d = &SF[di]; if (trace_on()) fprintf(stderr, "[tr] %u fill %d(%dx%d) %d,%d %dx%d %08x\n", frame_no, di, d->w, d->h, x, y, w, h, col);
  if (x < d->cx) { w -= d->cx - x; x = d->cx; } if (y < d->cy) { h -= d->cy - y; y = d->cy; } if (x + w > d->cx + d->cw) w = d->cx + d->cw - x; if (y + h > d->cy + d->ch) h = d->cy + d->ch - y;
  if (w <= 0 || h <= 0) return;
  if (q_on() && d->bpp == 32 && !d->gb && !d->locked && d->hp) { d->seen = frame_no; d->dirty = 1; const bjob jb = { 0, d, 0, d->hp, 0, 0, x, y, w, h, 0, 0, 255, 0, col }; q_add(&jb, 0, d); return; }
  q_wr(d); u8 *db = P(d); d->dirty = 1; for (int j = 0; j < h; j++) { if (d->bpp == 32) { u32 *p = (u32 *)(void *)(db + (size_t)(y + j) * d->pitch) + x; for (int i = 0; i < w; i++) p[i] = col; } else for (int i = 0; i < w; i++) px_put(d, x + i, y + j, col); } }
static void dot(int di, int x, int y, u32 col) { surf *d = &SF[di]; if (x >= d->cx && y >= d->cy && x < d->cx + d->cw && y < d->cy + d->ch) { q_wr(d); d->dirty = 1; px_put(d, x, y, col); } }
static void line(int di, int x0, int y0, int x1, int y1, u32 col) { int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
  for (;;) { dot(di, x0, y0, col); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } } }
// filled polygon (scanlines through pixel centres)
static void poly(int di, const int *xs, const int *ys, int n, u32 col) { int y0 = ys[0], y1 = ys[0]; for (int i = 1; i < n; i++) { if (ys[i] < y0) y0 = ys[i]; if (ys[i] > y1) y1 = ys[i]; }
  for (int y = y0; y <= y1; y++) { double xs_[16]; int m = 0; for (int i = 0; i < n && m < 16; i++) { int j = (i + 1) % n; double ya = ys[i], yb = ys[j]; if ((y >= ya && y < yb) || (y >= yb && y < ya)) xs_[m++] = xs[i] + (y - ya) * (xs[j] - xs[i]) / (yb - ya); }
    for (int a = 0; a < m; a++) for (int b = a + 1; b < m; b++) if (xs_[b] < xs_[a]) { double t = xs_[a]; xs_[a] = xs_[b]; xs_[b] = t; }
    for (int a = 0; a + 1 < m; a += 2) { int xa = (int)ceil(xs_[a]), xb = (int)floor(xs_[a + 1]); for (int x = xa; x <= xb; x++) dot(di, x, y, col); } } }

// ---- state
static u32 disp, target, bound, clear_col, enable_fl, blend_a, blend_b, stretch; static float clipf[4];
static u32 rw_open, rw_seek, rw_read, rw_write, rw_close, keys, wide_rb;
static u32 filt[16]; static int nfilt; static u8 mouse_b; static int mouse_x, mouse_y; static u32 modstate;
static u64 t_start;
static int disp_k(void) { return disp ? sidx(M32(disp + 0x10)) : 0; }
static int tgt(void) { return target ? sidx(target) : disp ? sidx(M32(disp + 0x10)) : 0; }

// ---- images: the whole file through the game's file callbacks, then libpng / libjpeg
// (the result is a copy of the exact size: the 1 MB reading buffer itself was kept per texture until 2026-12-24 and filled the Vita's
// 160 MB host heap after ~130 images)
// (the reading buffers are kept: they were asked for and given back for each of ~390 files at the start; the parts are timed for the log)
static u8 *read_all_(cpu_t *c, u32 name, size_t *n) { static u8 *b; static size_t cap; static u32 buf; u64 t = host_us(), t1;
#define RT(k) (t1 = host_us(), rd_us[k] += (u32)(t1 - t), t = t1)
  if (!b) b = malloc(cap = 1 << 20); if (!buf) buf = galloc(65536); if (!b) die(c, "no host memory to read a file (host heap %.1f MB)", heap_mb()); RT(4);
  u32 h = guest(c, rw_open, 2, name, wide_rb); RT(0); if (!h) return 0; size_t len = 0;
  if (lz_got.c) { u8 *e = malloc(LZ_FRONT); if (e) memcpy(e, lz_got.front, LZ_FRONT); guest(c, rw_close, 1, h); *n = lz_got.full; if (!e) die(c, "no host memory to read a file (host heap %.1f MB)", heap_mb()); RT(2); return e; }
  if (rd_got.n && rd_info) { guest(c, rw_close, 1, h); u8 *e = malloc(rd_got.n); if (!e) die(c, "no host memory to read a file (host heap %.1f MB)", heap_mb()); *n = rd_got.n; RT(2); return e; }
  if (rd_got.n) { const u32 r = guest(c, rw_read, 4, buf, 1, LZ_FRONT, h); guest(c, rw_close, 1, h); u8 *e = malloc(rd_got.n); if (!e || r != LZ_FRONT) die(c, "no host memory to read a file (host heap %.1f MB)", heap_mb()); memcpy(e, G + buf, LZ_FRONT); *n = rd_got.n; RT(2); return e; }
  for (;;) { u32 r = guest(c, rw_read, 4, buf, 1, 65536, h); if ((s32)r <= 0) break; if (len + r > cap) { size_t cap2 = (len + r) * 2; u8 *b2 = realloc(b, cap2); if (!b2) die(c, "no host memory to read a file (host heap %.1f MB)", heap_mb()); b = b2; cap = cap2; } memcpy(b + len, G + buf, r); len += r; if (r < 65536) break; }
  RT(1); guest(c, rw_close, 1, h); RT(2); *n = len; u8 *e = malloc(len ? len : 1); if (!e) die(c, "no host memory for a %u byte file (host heap %.1f MB)", (unsigned)len, heap_mb()); memcpy(e, b, len); RT(3);
  if (cap > (4u << 20)) { free(b); b = 0; } return e; }
#undef RT
static u8 *read_all(cpu_t *c, u32 name, size_t *n) { TM0; u8 *b = read_all_(c, name, n); TM1(3, *n); return b; }
typedef struct { const u8 *p; size_t n, at; } memrd;
static void png_rd(png_structp pp, png_bytep o, png_size_t n) { memrd *m = png_get_io_ptr(pp); if (m->at + n > m->n) png_error(pp, "short"); memcpy(o, m->p + m->at, n); m->at += n; }
// Loaded images keep SDL_image 1.2's layout (32-bit RGBA with alpha, else 24-bit RGB): some games copy bytes between textures
// assuming it. blit() converts to the screen's BGRA per row. POP_GF_BGRA=1: decoded as BGRA (tried 2026-12-24, for comparing).
static int bgra_ = -1;
static int bgra(void) { if (bgra_ < 0) bgra_ = getenv("POP_GF_BGRA") != 0; return bgra_; }
// PNG: palette and grey images are expanded (SDL_image keeps them 8-bit; the game is not known to need that).
// out = 0: only the size and channel count (4 = with alpha); else the pixels into out (rows of pitch bytes). 1 = done.
static int png_go(const u8 *b, size_t n, int *w, int *h, int *ch, u8 *out, int pitch) {
  png_structp pp = png_create_read_struct(PNG_LIBPNG_VER_STRING, 0, 0, 0); png_infop pi = png_create_info_struct(pp); png_bytep *volatile rows = 0;
  if (setjmp(png_jmpbuf(pp))) { png_destroy_read_struct(&pp, &pi, 0); free(rows); return 0; }
  memrd m = { b, n, 0 }; png_set_read_fn(pp, &m, png_rd); png_read_info(pp, pi);
  int ct = png_get_color_type(pp, pi), bd = png_get_bit_depth(pp, pi);
  if (bd == 16) png_set_strip_16(pp); if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(pp); if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(pp);
  const int al = (ct & PNG_COLOR_MASK_ALPHA) || png_get_valid(pp, pi, PNG_INFO_tRNS);
  if (png_get_valid(pp, pi, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(pp); if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(pp);
  if (bgra()) { png_set_bgr(pp); if (!al) png_set_filler(pp, 0xff, PNG_FILLER_AFTER); }
  png_read_update_info(pp, pi); *w = (int)png_get_image_width(pp, pi); *h = (int)png_get_image_height(pp, pi); *ch = al ? 4 : 3;
  if (out) { rows = malloc(sizeof *rows * (size_t)*h); for (int y = 0; y < *h; y++) rows[y] = out + (size_t)y * (size_t)pitch; png_read_image(pp, rows); png_read_end(pp, 0); }
  png_destroy_read_struct(&pp, &pi, 0); free(rows); return 1; }
typedef struct { struct jpeg_error_mgr e; jmp_buf j; } jerr;
static void jexit(j_common_ptr ci) { longjmp(((jerr *)(void *)ci->err)->j, 1); }
static void jquiet(j_common_ptr ci, int l) { (void)ci; (void)l; }
// JPEG: 32-bit BGRX (bgra()), else as SDL_image 1.2 gives it: 24-bit RGB (masks 0xff, 0xff00, 0xff0000)
static int jpg_go(const u8 *b, size_t n, int *w, int *h, u8 *out, int pitch) { struct jpeg_decompress_struct ci; jerr je; ci.err = jpeg_std_error(&je.e); je.e.error_exit = jexit; je.e.emit_message = jquiet;
  if (setjmp(je.j)) { jpeg_destroy_decompress(&ci); return 0; }
  jpeg_create_decompress(&ci); jpeg_mem_src(&ci, (unsigned char *)b, (unsigned long)n); jpeg_read_header(&ci, TRUE); ci.out_color_space = bgra() ? JCS_EXT_BGRX : JCS_RGB;
  if (!out) { *w = (int)ci.image_width; *h = (int)ci.image_height; jpeg_destroy_decompress(&ci); return 1; }
  jpeg_start_decompress(&ci); *w = (int)ci.output_width; *h = (int)ci.output_height;
  while (ci.output_scanline < ci.output_height) { u8 *row = out + (size_t)ci.output_scanline * (size_t)pitch; jpeg_read_scanlines(&ci, &row, 1); }
  jpeg_finish_decompress(&ci); jpeg_destroy_decompress(&ci); return 1; }

// decoded pixels may take this much; past it, images not drawn in the last frames and still as loaded are dropped (decoded again
// when next used). POP_GF_BUDGET=<MB> (PC; default 256). Vita: 64 MB (a scene's working set: background, item masks, the panel;
// the Gift Shop had 46 MB decoded in all at its load, most of it menus and the map no longer drawn).
#ifdef __vita__
#define GF_BUDGET_MB 64
#else
#define GF_BUDGET_MB 256
#endif
static u64 budget(void) { static u64 b; if (!b) { const char *e = getenv("POP_GF_BUDGET"); b = (u64)(e ? atoi(e) : GF_BUDGET_MB) << 20; } return b; }
static void make_room(u64 need) {
  while (tex_bytes + need > budget()) { int best = 0; for (int i = 1; i < nsf; i++) { surf *t = &SF[i]; if (t->used && t->hp && t->src && !t->dirty && !t->locked && t->seen + 2 < frame_no && (!best || t->seen < SF[best].seen)) best = i; }
    if (!best) break; s_drop(&SF[best]); } }
// memory for a picture's pixels: when the heap is full, the least recently drawn pictures go first; then a STOP with the numbers
static void pre_all_out(void); static u64 pre_bytes_(void);
static u8 *px_alloc(u64 n) { make_room(n); for (;;) { u8 *p = malloc(n ? n : 1); if (p) return p; if (pre_bytes_()) { pre_all_out(); continue; } int best = 0;
    for (int i = 1; i < nsf; i++) { surf *t = &SF[i]; if (t->used && t->hp && t->src && !t->dirty && !t->locked && t->seen + 2 < frame_no && (!best || t->seen < SF[best].seen)) best = i; }
    if (!best) { static cpu_t z; die(&z, "no host memory for %u KB of pixels (%.1f MB decoded, %.1f MB files, host heap %.1f MB)", (unsigned)(n >> 10), tex_bytes / 1048576.0, src_bytes / 1048576.0, heap_mb()); }
    s_drop(&SF[best]); } }
// Image files with an alpha channel: for each row and each 32 pixels across, 0 = all transparent, 1 = all opaque, 2 = mixed. A scene is a
// background with two scene-sized layers over it (mpine 882x768, items on nothing): blit skips their empty parts and copies the opaque ones.
// Only true while the pixels are still the file's (not dirty).
static u8 *occ_make(const surf *s, const u8 *px) { if (s->bpp != 32 || s->m[3] != 0xff000000u || s->w < 64) return 0; const int bw = (s->w + 31) / 32; u8 *oc = malloc((size_t)bw * (size_t)s->h); if (!oc) return 0;
  for (int y = 0; y < s->h; y++) { const u32 *p = (const u32 *)(const void *)(px + (size_t)y * (size_t)s->pitch); u8 *o = oc + (size_t)y * bw;
    for (int b = 0; b < bw; b++) { const int e = b * 32 + 32 < s->w ? b * 32 + 32 : s->w; u32 any = 0, all = 0xffffffffu; for (int x = b * 32; x < e; x++) { any |= p[x]; all &= p[x]; } o[b] = !(any >> 24) ? 0 : (all >> 24) == 255 ? 1 : 2; } } return oc; }
// POP_GF_SUM=1: a line for every picture file that gets unpacked (size, length, sum of its bytes): the same set with and without POP_GF_NORD
static void src_sum(const surf *s) { static int on = -1; if (on < 0) on = getenv("POP_GF_SUM") != 0; if (!on) return; u32 a = 2166136261u; for (u32 i = 0; i < s->srcn; i++) a = (a ^ s->src[i]) * 16777619u; fprintf(stderr, "[sum] %dx%d %u %08x\n", s->w, s->h, s->srcn, a); }
static int unpack(surf *s, u8 *out) { int w, h, ch; if (s->rdo) { if (!pack_read(!pthread_equal(pthread_self(), main_t), s->rdo - 1, s->src, s->srcn)) return 0; s->rdo = 0; }
  if (s->full) { u8 *f = malloc(s->full), *c = s->src; if (!f) return 0; uLongf zn = s->full; if (s->lzp[0] == 0xff ? uncompress(f, &zn, c, s->srcn) != Z_OK || zn != s->full : gf_lz_go(s->lzp, 5, c, s->srcn, 0, f, s->full, s->full) != s->full) { free(f); return 0; } // (0xff: no LZMA setting, zlib)
    __sync_fetch_and_add(&src_bytes, (u64)s->full - s->srcn); s->src = f; s->srcn = s->full; s->full = 0; free(c); } // (one thread at a time has the picture: pre 2, or the game's own thread)
  if (s->late == 2) { ch = 3; if (!(s->kind == 1 ? png_go(s->src, s->srcn, &w, &h, &ch, 0, 0) : jpg_go(s->src, s->srcn, &w, &h, 0, 0)) || w != s->w || h != s->h || (!bgra() && (ch == 4) != (s->bpp == 32))) { static int k; if (k++ < 20) LOG("STOP: a picture is not as listed: %dx%d, %d channels; listed %dx%d\n", w, h, ch, s->w, s->h); return 0; } s->late = 1; }
  src_sum(s); return s->kind == 1 ? png_go(s->src, s->srcn, &w, &h, &ch, out, s->pitch) : s->kind == 2 ? jpg_go(s->src, s->srcn, &w, &h, out, s->pitch) : 0; }
// Pictures are unpacked ahead on cores 1 and 2 (12-24: opening a level unpacked 92 pictures in one go, 450 ms; the first menu 400 ms): each
// loaded file is noted, two threads work through the list, and decode() takes the finished pixels. At most PRE_MAX bytes wait like that;
// past it the longest waiting ones are given up (unpacked when drawn, as before). Off: POP_GF_NOPRE.
enum { PRE_N = 2, PRE_Q = 1024 }; static const u64 PRE_MAX = 40u << 20;
static pthread_mutex_t pre_mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t pre_cv = PTHREAD_COND_INITIALIZER, pre_done = PTHREAD_COND_INITIALIZER;
static surf *pre_q[PRE_Q], *pre_r[PRE_Q]; static u32 pre_h, pre_t, pre_rh, pre_rt; static u64 pre_bytes; static u32 pre_hit, pre_wait, pre_miss; // (lists: waiting; ready, oldest first)
static void pre_out(surf *s) { if (s->pre == 3) { free(s->pp); free(s->po); s->pp = s->po = 0; pre_bytes -= (u64)s->pitch * (u64)s->h; } s->pre = 0; } // (locked)
#ifdef __vita__
int sceKernelChangeThreadCpuAffinityMask(int, int), sceKernelChangeThreadPriority(int, int), sceKernelGetThreadId(void);
#endif
static void *pre_thread(void *a) { (void)a;
#ifdef __vita__
  sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), a ? 0x40000 : 0x20000); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 0x10000100 + 20); // (behind everything else on those cores)
#endif
  pthread_mutex_lock(&pre_mx); for (;;) { surf *s = 0; while (pre_h != pre_t) { s = pre_q[pre_h++ % PRE_Q]; if (s && s->pre == 1) break; s = 0; } if (!s) { pthread_cond_wait(&pre_cv, &pre_mx); continue; }
    s->pre = 2; const u64 n = (u64)s->pitch * (u64)s->h; while (pre_bytes + n > PRE_MAX && pre_rh != pre_rt) { surf *o = pre_r[pre_rh++ % PRE_Q]; if (o && o->pre == 3) pre_out(o); }
    pthread_mutex_unlock(&pre_mx); u8 *b = n <= PRE_MAX / 4 ? malloc(n) : 0, *oc = 0; if (b && !unpack(s, b)) { free(b); b = 0; } if (b) oc = occ_make(s, b); pthread_mutex_lock(&pre_mx);
    if (b && pre_rt - pre_rh < PRE_Q) { s->pp = b; s->po = oc; pre_bytes += n; s->pre = 3; pre_r[pre_rt++ % PRE_Q] = s; } else { free(b); free(oc); s->pre = 0; } pthread_cond_broadcast(&pre_done); } return 0; }
static void pre_add(surf *s) { static int on = -1; if (on < 0) { on = !getenv("POP_GF_NOPRE"); for (int i = 0; i < PRE_N && on; i++) { pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 128 * 1024); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); if (pthread_create(&t, &a, pre_thread, (void *)(size_t)i)) on = i > 0; } }
  if (!on) return; pthread_mutex_lock(&pre_mx); if (pre_t - pre_h < PRE_Q) { s->pre = 1; pre_q[pre_t++ % PRE_Q] = s; pthread_cond_signal(&pre_cv); } pthread_mutex_unlock(&pre_mx); }
// the finished pixels, if any (waits when a thread is on them just now); the lists may keep the entry: its state says it is void
static u8 *pre_take(surf *s, u8 **oc) { if (!s->src) return 0; pthread_mutex_lock(&pre_mx); if (s->pre == 2) pre_wait++; while (s->pre == 2) pthread_cond_wait(&pre_done, &pre_mx); u8 *b = 0;
  if (s->pre == 3) { b = s->pp; *oc = s->po; s->pp = s->po = 0; pre_bytes -= (u64)s->pitch * (u64)s->h; pre_hit++; } else pre_miss++; s->pre = 0; pthread_mutex_unlock(&pre_mx); return b; }
// a picture goes away: out of both lists (its place in SF may be used again at once)
static void pre_drop(surf *s) { if (!s->src) return; pthread_mutex_lock(&pre_mx); while (s->pre == 2) pthread_cond_wait(&pre_done, &pre_mx); pre_out(s);
  for (u32 i = pre_h; i != pre_t; i++) if (pre_q[i % PRE_Q] == s) pre_q[i % PRE_Q] = 0; for (u32 i = pre_rh; i != pre_rt; i++) if (pre_r[i % PRE_Q] == s) pre_r[i % PRE_Q] = 0; pthread_mutex_unlock(&pre_mx); }
static u64 pre_bytes_(void) { return pre_bytes; }
static void pre_all_out(void) { pthread_mutex_lock(&pre_mx); while (pre_rh != pre_rt) { surf *o = pre_r[pre_rh++ % PRE_Q]; if (o && o->pre == 3) pre_out(o); } pthread_mutex_unlock(&pre_mx); }
// A screen comes back whose pictures were given up meanwhile (aa2: 43 pictures one after another, 246 ms on the game's core): at the first one
// that is missing, every other missing picture last drawn together with it (or, never drawn yet, loaded near it) goes to the two threads as well.
static u32 ah_n; static void ahead(surf *s, u32 was) { static u32 fr, w0; static int off = -1; if (off < 0) off = getenv("POP_GF_NOAHEAD") != 0; if (off || (fr == frame_no && w0 == was)) return; fr = frame_no; w0 = was; const int k = (int)(s - SF);
  for (int i = 1; i < nsf; i++) { surf *t = &SF[i]; if (t == s || !t->used || t->hp || t->gb || t->locked || !t->src || t->pre) continue; if (was ? t->seen + 3 >= was && t->seen <= was + 3 && t->seen : !t->seen && i > k - 48 && i < k + 48) { pre_add(t); ah_n++; } } }
static u8 *decode(surf *s) { const u64 td_ = host_us(); const u64 n = (u64)s->pitch * (u64)s->h; u8 *oc = 0, *b = pre_take(s, &oc); int ok = 1;
  if (b) { make_room(n); s->hp = b; tex_bytes += n; if (!s->dirty) s->occ = oc; else free(oc); tm_us[0] += host_us() - td_; return b; }
  s->hp = px_alloc(n); tex_bytes += n; ok = s->src ? unpack(s, s->hp) : 0;
  if (!ok) memset(s->hp, 0, n); else if (!s->dirty) s->occ = occ_make(s, s->hp); if (s->src && !ok) LOG("decode failed (%dx%d)\n", s->w, s->h); tm_us[0] += host_us() - td_; tm_n[0]++; tm_px[0] += (u64)s->w * (u64)s->h; return s->hp; }

// ---- scale and rotate (SDL_gfx's zoomSurface / rotozoomSurfaceXY sizes; 32-bit RGBA results as SDL_gfx gives for non-8-bit sources)
//XF
static inline u32 mix8(u32 a, u32 b, u32 t) { const u32 M = 0xff00ff, r = 0x800080; // two bytes at once, weight t of 256
  return ((((a & M) * (256 - t) + (b & M) * t + r) >> 8) & M) | (((a >> 8 & M) * (256 - t) + (b >> 8 & M) * t + r) & ~M); }
static inline u32 xf_at(const u8 *p, int pitch, int w, int h, int bp, int x, int y) { if ((unsigned)x >= (unsigned)w || (unsigned)y >= (unsigned)h) return 0;
  const u8 *q = p + (size_t)y * pitch + (size_t)x * bp; if (bp == 3) return 0xff000000u | (u32)q[2] << 16 | (u32)q[1] << 8 | q[0]; u32 v; memcpy(&v, q, 4); return v; }
// Scaling / rotation in whole numbers (12-24: the exact version below takes several ms on the Vita for one small picture; the sparkles and the
// flying item of a find use it for every picture). Source: 32-bit (any byte order, kept) or 24-bit RGB (alpha 255). (u0, v0): the source
// position of the target's first pixel, (dux, dvx) the step to the right, (duy, dvy) downwards. Differs from the exact one by a few levels of 255.
// Worked through in tiles (a rotated picture jumps a line of the source for every pixel), rows shared between the cores, two mixes at once
// with vectors; the same numbers as pixel by pixel (xf2_test.c).
static struct { const u8 *sp; u8 *dp; int spitch, sw, sh, bp, dpitch, dw, iu, iv, smooth; double u0, v0, duy, dvy; } XJ;
static void xf_rows(int y0, int y1) { const u8 *const sp = XJ.sp; const int spitch = XJ.spitch, sw = XJ.sw, sh = XJ.sh, bp = XJ.bp, dw = XJ.dw, iu = XJ.iu, iv = XJ.iv, smooth = XJ.smooth;
#ifdef __ARM_NEON
  const uint16x8_t half = vdupq_n_u16(128);
  static const u8 ia[8] = { 0, 1, 2, 255, 8, 9, 10, 255 }, ib[8] = { 3, 4, 5, 255, 11, 12, 13, 255 }; const uint8x8_t idx_a = vld1_u8(ia), idx_b = vld1_u8(ib); // (255: gives 0)
#endif
  for (int x0 = 0; x0 < dw; x0 += 32) { const int x1 = x0 + 32 < dw ? x0 + 32 : dw;
    for (int y = y0; y < y1; y++) { int u = (int)floor((XJ.u0 + y * XJ.duy) * 65536 + 0.5) + x0 * iu, v = (int)floor((XJ.v0 + y * XJ.dvy) * 65536 + 0.5) + x0 * iv; u32 *o = (u32 *)(void *)(XJ.dp + (size_t)y * XJ.dpitch);
      for (int x = x0; x < x1; x++, u += iu, v += iv) { const int X = u >> 16, Y = v >> 16;
        if (!smooth) { o[x] = xf_at(sp, spitch, sw, sh, bp, X, Y); continue; }
        if (X < -1 || Y < -1 || X >= sw || Y >= sh) { o[x] = 0; continue; } const u32 tu = (u32)u >> 8 & 255, tv = (u32)v >> 8 & 255; u32 a, b, c, d;
        if (bp == 4 && X >= 0 && Y >= 0 && X < sw - 1 && Y < sh - 1) { const u8 *q = sp + (size_t)Y * spitch + 4 * (size_t)X;
#ifdef __ARM_NEON
          const uint8x8_t r0 = vld1_u8(q), r1 = vld1_u8(q + spitch); if (!vget_lane_u64(vreinterpret_u64_u8(vorr_u8(r0, r1)), 0)) { o[x] = 0; continue; }
          const uint32x2x2_t t = vtrn_u32(vreinterpret_u32_u8(r0), vreinterpret_u32_u8(r1)); const uint8x8_t ac = vreinterpret_u8_u32(t.val[0]), bd = vreinterpret_u8_u32(t.val[1]), wu = vdup_n_u8((u8)tu), wv = vdup_n_u8((u8)tv);
          const uint8x8_t h = vshrn_n_u16(vaddq_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(ac, 8), bd, wu), ac, wu), half), 8), lo = vreinterpret_u8_u32(vdup_lane_u32(vreinterpret_u32_u8(h), 1));
          vst1_lane_u32(o + x, vreinterpret_u32_u8(vshrn_n_u16(vaddq_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(h, 8), lo, wv), h, wv), half), 8)), 0); continue;
#else
          memcpy(&a, q, 4); memcpy(&b, q + 4, 4); memcpy(&c, q + spitch, 4); memcpy(&d, q + spitch + 4, 4); if (!(a | b | c | d)) { o[x] = 0; continue; }
#endif
        }
#ifdef __ARM_NEON
        else if (bp == 3 && X >= 0 && Y >= 0 && X < sw - 2 && Y < sh - 1) { // (pictures without alpha, 12-24: 160 ms a megapixel without this; 8 bytes read per row: up to the third pixel)
          const u8 *q = sp + (size_t)Y * spitch + 3 * (size_t)X; const uint8x8_t r0 = vld1_u8(q), r1 = vld1_u8(q + spitch), wu = vdup_n_u8((u8)tu), wv = vdup_n_u8((u8)tv);
          const uint8x8_t ac = vtbl2_u8((uint8x8x2_t){{ r0, r1 }}, idx_a), bd = vtbl2_u8((uint8x8x2_t){{ r0, r1 }}, idx_b);
          const uint8x8_t h = vshrn_n_u16(vaddq_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(ac, 8), bd, wu), ac, wu), half), 8), lo = vreinterpret_u8_u32(vdup_lane_u32(vreinterpret_u32_u8(h), 1));
          vst1_lane_u32(o + x, vorr_u32(vreinterpret_u32_u8(vshrn_n_u16(vaddq_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(h, 8), lo, wv), h, wv), half), 8)), vdup_n_u32(0xff000000u)), 0); continue; }
#endif
        else { a = xf_at(sp, spitch, sw, sh, bp, X, Y); b = xf_at(sp, spitch, sw, sh, bp, X + 1, Y); c = xf_at(sp, spitch, sw, sh, bp, X, Y + 1); d = xf_at(sp, spitch, sw, sh, bp, X + 1, Y + 1); }
        o[x] = mix8(mix8(a, b, tu), mix8(c, d, tu), tv); } } } }
static void xf_fast(const u8 *sp, int spitch, int sw, int sh, int bp, u8 *dp, int dpitch, int dw, int dh, double u0, double v0, double dux, double dvx, double duy, double dvy, int smooth) {
  if (smooth) { u0 -= 0.5; v0 -= 0.5; } XJ.sp = sp; XJ.spitch = spitch; XJ.sw = sw; XJ.sh = sh; XJ.bp = bp; XJ.dp = dp; XJ.dpitch = dpitch; XJ.dw = dw; XJ.iu = (int)lrint(dux * 65536); XJ.iv = (int)lrint(dvx * 65536); XJ.smooth = smooth; XJ.u0 = u0; XJ.v0 = v0; XJ.duy = duy; XJ.dvy = dvy;
  pool_run(xf_rows, 0, dh, dw * dh >= 4000); }
//XFEND
static u32 transform_(int si, double ang, double zx, double zy, int smooth) {
  surf *s = &SF[si]; const int rot = fabs(ang) > 0.001; double ra = ang * M_PI / 180.0, sn = sin(ra), cs = cos(ra); int dw, dh;
  if (rot) { double x = s->w / 2.0, y = s->h / 2.0, cx = cs * zx * x, cy = cs * zy * y, sx = sn * zx * x, sy = sn * zy * y;
    double wh = fmax(fmax(fabs(cx + sy), fabs(cx - sy)), fmax(fabs(-cx + sy), fabs(-cx - sy))), hh = fmax(fmax(fabs(sx + cy), fabs(sx - cy)), fmax(fabs(-sx + cy), fabs(-sx - cy)));
    int whi = (int)ceil(wh), hhi = (int)ceil(hh); if (whi < 1) whi = 1; if (hhi < 1) hhi = 1; dw = 2 * whi; dh = 2 * hhi; }
  else { dw = (int)floor(s->w * fabs(zx) + 0.5); dh = (int)floor(s->h * fabs(zy) + 0.5); if (dw < 1) dw = 1; if (dh < 1) dh = 1; }
  const int keep = s->bpp == 32 && s->m[3]; u32 T = keep ? s_new(dw, dh, 32, s->m[0], s->m[1], s->m[2], s->m[3], 0, 0) : bgra() ? s_new(dw, dh, 32, 0xff0000, 0xff00, 0xff, 0xff000000u, 0, 0) : s_new(dw, dh, 32, 0xff, 0xff00, 0xff0000, 0xff000000u, 0, 0);
  int di = sidx(T); surf *d = &SF[di];
  s = &SF[si]; const int bytes = s->bpp == 32 && s->m[3] ? 4 : s->bpp == 24 && s->m[0] == 0xff && s->m[1] == 0xff00 && s->m[2] == 0xff0000 && !bgra() ? 3 : 0;
  const double ix = rot ? zx : zx < 0 ? zx : fabs(zx), iy = rot ? zy : zy < 0 ? zy : fabs(zy);
  if (bytes && !(s->flags & SRCCOLORKEY) && d->bpp == 32) { const u8 *sp = P(s); u8 *dp = P(d); double u0, v0, a, b, e, f;
    if (rot) { a = cs / zx; b = sn / zy; e = -sn / zx; f = cs / zy; u0 = a * (0.5 - dw / 2.0) + e * (0.5 - dh / 2.0) + s->w / 2.0; v0 = b * (0.5 - dw / 2.0) + f * (0.5 - dh / 2.0) + s->h / 2.0; }
    else { a = 1 / ix; b = 0; e = 0; f = 1 / iy; u0 = 0.5 * a + (zx < 0 ? s->w : 0); v0 = 0.5 * f + (zy < 0 ? s->h : 0); }
    xf_fast(sp, s->pitch, s->w, s->h, bytes, dp, d->pitch, dw, dh, u0, v0, a, b, e, f, smooth); d->flags = SRCALPHA; s_sync(di); return T; }
  { static int nl; if (nl++ < 5) LOG("exact (slow) scaling of a %dx%d picture, %d bits, masks %x %x %x %x\n", s->w, s->h, s->bpp, s->m[0], s->m[1], s->m[2], s->m[3]); }
  for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
    double u, v; if (rot) { double px = x + 0.5 - dw / 2.0, py = y + 0.5 - dh / 2.0; u = (cs * px - sn * py) / zx + s->w / 2.0; v = (sn * px + cs * py) / zy + s->h / 2.0; }
    else { u = (x + 0.5) / fabs(zx); v = (y + 0.5) / fabs(zy); if (zx < 0) u = s->w - u; if (zy < 0) v = s->h - v; }
    int q[4] = { 0, 0, 0, 0 };
    if (smooth) { double fu = u - 0.5, fv = v - 0.5; int iu = (int)floor(fu), iv = (int)floor(fv); double au = fu - iu, av = fv - iv; double acc[4] = { 0, 0, 0, 0 }, wsum = 0;
      for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { int xx = iu + i, yy = iv + j; double wgt = (i ? au : 1 - au) * (j ? av : 1 - av); if (xx < 0 || yy < 0 || xx >= s->w || yy >= s->h || wgt <= 0) continue;
        int t[4]; u32 pv = px_get(s, xx, yy); unmap(s, pv, t); if ((s->flags & SRCCOLORKEY) && pv == s->key) t[3] = 0; for (int k = 0; k < 4; k++) acc[k] += t[k] * wgt; wsum += wgt; }
      if (wsum > 0) for (int k = 0; k < 4; k++) q[k] = (int)(acc[k] + 0.5); }
    else { int xx = (int)floor(u), yy = (int)floor(v); if (xx >= 0 && yy >= 0 && xx < s->w && yy < s->h) { u32 pv = px_get(s, xx, yy); unmap(s, pv, q); if ((s->flags & SRCCOLORKEY) && pv == s->key) q[3] = 0; } }
    px_put(d, x, y, map(d, q)); }
  d->flags = SRCALPHA; s_sync(di); return T; }

static u32 transform(int si, double ang, double zx, double zy, int smooth) { TM0; u32 T = transform_(si, ang, zx, zy, smooth); int k = sidx(T); TM1(1, SF[k].w * SF[k].h); return T; }

// ---- events
static u32 evq[64][5]; static int evn;
static void ev_deliver(cpu_t *c, const u32 *e) { if (gf_log > 1 && (e[0] == 5 || e[0] == 6 || e[0] == 2)) LOG("event %u: %08x %08x %08x, %d filters\n", e[0], e[1], e[2], e[3], nfilt); if (nfilt) { u32 b = galloc(20); memcpy(G + b, e, 20); for (int i = 0; i < nfilt; i++) guest(c, filt[i], 1, b); gfree(b); return; }
  if (evn < 64) memcpy(evq[evn++], e, 20); }
static u32 vk2sym(u32 vk) { return vk == 37 ? 276 : vk == 38 ? 273 : vk == 39 ? 275 : vk == 40 ? 274 : vk >= 'A' && vk <= 'Z' ? vk + 32 : vk < 128 ? vk : 0; }
// the host's input, which pop86's Windows layer queues as window messages, as gf events
void bass_syncs(cpu_t *c) __attribute__((weak)); // (win_bass.h: BASS syncs due, on the game thread)
int game_zoom_window(void) { return 1; } // (zoom.h: picture at the left edge, zoom window at the right)
int game_big_reads(void) { return 1; } // (win32.c: read the data pack in 256 KB pieces)
int game_bass_syncs(void) { return 1; } // (all gf games: the music manager finishes each fade in a SLIDE sync, mpine 0x464a00, aa1 0x490840)
static void pump(cpu_t *c) {
  if (bass_syncs) bass_syncs(c);
  u32 m = galloc(28);
  for (;;) { c->esp -= 24; M32(c->esp) = 0; M32(c->esp + 4) = m; M32(c->esp + 8) = 0; M32(c->esp + 12) = 0; M32(c->esp + 16) = 0; M32(c->esp + 20) = 1; I_PeekMessageA(c); if (!c->eax) break;
    u32 msg = M32(m + 4), wp = M32(m + 8), lp = M32(m + 12), e[5] = { 0, 0, 0, 0, 0 }; int x = (s16)(lp & 0xffff), y = (s16)(lp >> 16);
    if (msg == 0x200) { e[0] = 4; e[1] = (u32)mouse_b << 8 | (u32)(u16)x << 16; e[2] = (u32)(u16)y | (u32)(u16)(x - mouse_x) << 16; e[3] = (u16)(y - mouse_y); mouse_x = x; mouse_y = y; }
    else if (msg >= 0x201 && msg <= 0x205) { int dn = msg == 0x201 || msg == 0x204; u8 bt = msg >= 0x204 ? 4 : 1; mouse_b = dn ? (u8)(mouse_b | (msg >= 0x204 ? 4 : 1)) : (u8)(mouse_b & ~(msg >= 0x204 ? 4 : 1));
      e[0] = dn ? 5 : 6; e[1] = (u32)bt << 8 | (u32)dn << 16; e[2] = (u32)(u16)x | (u32)(u16)y << 16; mouse_x = x; mouse_y = y; }
    else if (msg == 0x100 || msg == 0x101) { u32 sym = vk2sym(wp); if (!sym) continue; e[0] = msg == 0x100 ? 2 : 3; e[1] = (u32)(msg == 0x100) << 8; e[2] = sym; e[3] = modstate; e[4] = sym < 128 ? sym : 0; if (sym < 0x143) M8(keys + sym) = msg == 0x100; }
    else if (msg == 0x102) { // WM_CHAR (the Vita keyboard, test scripts' "c"): a key press and release carrying the character
      u32 ch = wp & 0xffff; if (!ch) continue; u32 sym = ch >= 'A' && ch <= 'Z' ? ch + 32 : ch < 128 ? ch : 0;
      e[0] = 2; e[1] = 1u << 8; e[2] = sym; e[3] = modstate; e[4] = ch < 256 ? ch : '?'; ev_deliver(c, e); e[0] = 3; e[1] = 0; }
    else if (msg == 0x12 || msg == 0x10) { e[0] = 0xc; }
    else continue;
    ev_deliver(c, e); }
  gfree(m); }

// ---- timers (the game's callbacks run on the main thread, at event polls)
typedef struct { u32 id, ms, fn, data, fl; u64 at; } gtimer; static gtimer TMR[32]; static int ntmr; static u32 next_tid = 1;
static u32 st_tick; // (the game's 33 ms ticks; a tick with nothing to redraw sends no picture)
static void timers(cpu_t *c) { u64 now = host_us(); for (int i = 0; i < ntmr; i++) { gtimer *t = &TMR[i]; if (!t->id || now < t->at) continue;
    u32 id = t->id, fn = t->fn, data = t->data, ms = t->ms; if (t->fl & 1) t->id = 0; else { t->at += (u64)ms * 1000; if (t->at <= now) t->at = now + (u64)ms * 1000; } st_tick++; if (fn) guest(c, fn, 2, data, ms); (void)id; } }

// ---- the 59 functions
static void f_init(cpu_t *c) { t_start = host_us(); CRET(1); }   // 1: ready (0 when SDL could not start)
static void f_term(cpu_t *c) { CRET(0); }
static void f_rwops(cpu_t *c) { rw_open = ARG(0); rw_seek = ARG(1); rw_read = ARG(2); rw_write = ARG(3); rw_close = ARG(4); CRET(0); }
// SetOpenDisplayCallback(fn, user): gf.dll's OpenDisplay first calls fn(user, &st) and then uses st instead of its own arguments:
// st (0x24 bytes) = w, h, bpp, flags (2 window), background r, g, b, title (char *), show-window flag. (aa1/eri: 800x600 from there.)
static u32 od_fn, od_user;
static void f_set_od_cb(cpu_t *c) { od_fn = ARG(0); od_user = ARG(1); CRET(0); }
static void f_open_display(cpu_t *c) { int w = (int)ARG(0), h = (int)ARG(1), bpp = (int)ARG(2); u32 fl = ARG(3);
  if (disp) CRET(disp);
  if (od_fn) { u32 st = galloc(0x24); memset(G + st, 0, 0x24); guest(c, od_fn, 2, od_user, st); w = (int)M32(st); h = (int)M32(st + 4); bpp = (int)M32(st + 8); fl = M32(st + 12); gfree(st); }
  if (bpp != 16) bpp = 32; LOG("OpenDisplay %dx%d %d bits, flags %x\n", w, h, (int)ARG(2), fl);
  u32 T = s_new(w, h, bpp, 0, 0, 0, 0, 0, 0); disp = galloc(0x38); memset(G + disp, 0, 0x38);
  M32(disp) = (u32)w; M32(disp + 4) = (u32)h; M32(disp + 8) = (u32)bpp; M32(disp + 12) = fl; M32(disp + 0x10) = T; M32(disp + 0x14) = M32(T + 0x50); M32(disp + 0x18) = 0x200;
  if (!target) target = T; CRET(disp); }
static void f_close_display(cpu_t *c) { CRET(0); }
// DisplayMode(display, 1 full screen / 2 window): the game puts the wanted w, h, bpp into the display first; gf.dll frees the old
// screen texture and sets the video mode again, which makes a new one (the render target too, if none is set)
static void f_display_mode(cpu_t *c) { const u32 D = ARG(0), mode = ARG(1); if (!D || (mode != 1 && mode != 2)) CRET(0);
  int w = (int)M32(D), h = (int)M32(D + 4), bpp = (int)M32(D + 8) == 16 ? 16 : 32; LOG("DisplayMode %dx%d %d bits, mode %u\n", w, h, (int)M32(D + 8), mode);
  if (w <= 0 || h <= 0) { w = 1024; h = 768; }
  int k = sidx(M32(D + 0x10)); if (k) { if (target == SF[k].T) target = 0; if (bound == SF[k].T) bound = 0; s_free(k); }
  u32 T = s_new(w, h, bpp, 0, 0, 0, 0, 0, 0); M32(D) = (u32)w; M32(D + 4) = (u32)h; M32(D + 8) = (u32)bpp; M32(D + 12) = mode; M32(D + 0x10) = T; M32(D + 0x14) = M32(T + 0x50);
  if (!target) target = T; CRET(0); }
static void f_set_active(cpu_t *c) { disp = ARG(0); CRET(0); }
static void f_get_active(cpu_t *c) { CRET(disp); }
static void present(void) {
  { static u64 last; static int nl; u64 now = host_us(), all = last ? now - last : 0, busy = all > tm_us[4] ? all - tm_us[4] : 0; last = now; // (over 40 ms of work: the game cannot keep its 30 pictures a second)
    static u32 lim; if (!lim) { const char *e = getenv("POP_SLOWMS"); lim = e ? (u32)atoi(e) * 1000 : 40000; } if (busy > lim && nl < 600) { nl++; const u64 kn = tm_us[0] + tm_us[1] + tm_us[2] + tm_us[3];
      LOG("slow picture %u: %u ms: areas %u, sent ahead %u, pinned %u (%u KB, %u ms), decoding %u (%.1f Mpx, %u ms), scaling %u (%.2f Mpx, %u ms), drawing %u (%.1f Mpx, %.1f hidden, %u paintings, %u ms), image files %u (%u KB, %u ms), rest %u ms\n", frame_no, (unsigned)(busy / 1000), clip_n, ah_n, pn_n, pn_kb, pn_us / 1000, (unsigned)tm_n[0], tm_px[0] / 1e6, (unsigned)(tm_us[0] / 1000), (unsigned)tm_n[1], tm_px[1] / 1e6, (unsigned)(tm_us[1] / 1000), (unsigned)tm_n[2], tm_px[2] / 1e6, cull_px / 1e6, fl_n, (unsigned)(tm_us[2] / 1000), (unsigned)tm_n[3], (unsigned)(tm_px[3] >> 10), (unsigned)(tm_us[3] / 1000), busy > kn ? (unsigned)((busy - kn) / 1000) : 0);
      if (tm_n[3]) LOG("  files: open %u ms, read %u, close %u, copy %u, buffers %u; textures made %u ms, queued %u ms; %u files to be unpacked later, %u to be read later\n", rd_us[0] / 1000, rd_us[1] / 1000, rd_us[2] / 1000, rd_us[3] / 1000, rd_us[4] / 1000, ld_us[0] / 1000, ld_us[1] / 1000, lz_n, rd_n); }
    clip_all += clip_n; if (clip_n > clip_max) clip_max = clip_n; clip_n = 0; ah_n = 0; pn_n = pn_kb = pn_us = 0; cull_px = 0; fl_n = 0; memset(tm_us, 0, sizeof tm_us); memset(tm_n, 0, sizeof tm_n); memset(tm_px, 0, sizeof tm_px); memset(rd_us, 0, sizeof rd_us); memset(ld_us, 0, sizeof ld_us); }
  { static u32 np; static u64 np_t; if (++np % 600 == 0) { const u64 nt_ = host_us(); LOG("last 600 pictures: %u ticks in %u ms; areas set %llu, most in one %u\n", st_tick, (unsigned)((nt_ - np_t) / 1000), (unsigned long long)clip_all, clip_max); clip_all = 0; clip_max = 0; st_tick = 0; np_t = nt_; LOG("pictures ready when needed %u, waited for %u, unpacked late %u; %.1f MB ready\n", pre_hit, pre_wait, pre_miss, pre_bytes / 1048576.0); LOG("drawing, last 600 pictures: %llu fast blits, %llu slow (%.1f Mpx), %llu scaled (%.1f Mpx scaled)\n", (unsigned long long)st_fast, (unsigned long long)st_slow, st_slowpx / 1e6, (unsigned long long)st_scaled, st_scaledpx / 1e6); st_fast = st_slow = st_scaled = st_slowpx = st_scaledpx = 0; } }
  if (!disp) return; int k = sidx(M32(disp + 0x10)); if (!k) return; surf *s = &SF[k]; host_frame(P(s), (u32)s->w, (u32)s->h, (u32)s->pitch, (u32)s->bpp); }
static void f_update_rect(cpu_t *c) { present(); CRET(0); }
static void f_flip(cpu_t *c) { if (trace_on()) fprintf(stderr, "[tr] %u flip\n", frame_no); present(); frame_no++; CRET(0); }
static void f_show_display(cpu_t *c) { CRET(0); }
static void f_set_cb(cpu_t *c) { CRET(0); }
static void f_hwnd(cpu_t *c) { CRET(ARG(0) ? M32(ARG(0) + 0x18) : 0); }
static void f_set_target(cpu_t *c) { u32 o = target; target = ARG(0); CRET(o); }
static void f_get_target(cpu_t *c) { CRET(target); }
static void f_clear_color(cpu_t *c) { clear_col = ARG(0); CRET(0); }
static void f_clear(cpu_t *c) { int k = tgt(); if (k) fill(k, SF[k].cx, SF[k].cy, SF[k].cw, SF[k].ch, clear_col); CRET(0); }
static void f_set_clip(cpu_t *c) { clip_n++; int x = (int)ARG(0), y = (int)ARG(1), w = (int)ARG(2), h = (int)ARG(3), k = tgt(); if (!k) CRET(0);
  if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } clipf[0] = (float)x; clipf[1] = (float)y; clipf[2] = (float)w; clipf[3] = (float)h;
  surf *s = &SF[k]; if (w + x > s->w) w = s->w; if (y + h > s->h) h = s->h;   // (gf.dll's own clamp, kept as it is)
  int x1 = x + w, y1 = y + h; if (x1 > s->w) x1 = s->w; if (y1 > s->h) y1 = s->h; s->cx = x; s->cy = y; s->cw = x1 > x ? x1 - x : 0; s->ch = y1 > y ? y1 - y : 0;
  M16(s->S + 0x20) = (u16)s->cx; M16(s->S + 0x22) = (u16)s->cy; M16(s->S + 0x24) = (u16)s->cw; M16(s->S + 0x26) = (u16)s->ch;
  if (target && s->T == target) { MF(s->T + 0x44) = (float)w; MF(s->T + 0x48) = (float)h; } CRET(0); }
static void f_get_clip(cpu_t *c) { for (int i = 0; i < 4; i++) MF(ARG(0) + 4 * i) = clipf[i]; CRET(ARG(0)); }
static inline int rnd(float v) { return (int)(v + 0.5f); }   // gf.dll: (int)(x + 0.5), truncated
static unsigned geo_seen[8];
static void geometry(u32 g) {
  int k = tgt(); if (!k) return; u32 ty = M32(g); u32 col = M32(g + 0x24); if (ty < 8 && !geo_seen[ty]++) LOG("geometry type %u, flags %x, texture %x\n", ty, enable_fl, bound);
  float *v = (float *)(void *)(G + g + 4);  // vertex i: v[9 i + 0] x, + 1 y, + 6 u, + 7 v
  if (ty == 1) fill(k, rnd(v[0]), rnd(v[1]), 1, 1, col); // (queued)
  else if (ty == 2) line(k, rnd(v[0]), rnd(v[1]), rnd(v[9]), rnd(v[10]), col);
  else if (ty == 3) { if (!(enable_fl & 4) && (enable_fl & 0x20)) { int xs[3] = { rnd(v[0]), rnd(v[9]), rnd(v[18]) }, ys[3] = { rnd(v[1]), rnd(v[10]), rnd(v[19]) }; poly(k, xs, ys, 3, col); } }
  else if (ty == 4) { int x0 = rnd(v[0]), y0 = rnd(v[1]), x1 = rnd(v[9]), y1 = rnd(v[10]); int ti = bound ? sidx(bound) : 0;
    if ((enable_fl & 4) && ti) { if (enable_fl & 0x20) return;
      int su = rnd(v[6]), sv = rnd(v[7]), sw = (int)(v[15] - v[6] + 0.5f), sh = (int)(v[16] - v[7] + 0.5f); s_pull(ti);
      if (enable_fl & 1) SF[ti].flags |= SRCALPHA;
      if (enable_fl & 0x80) { if (ti != k) blit(ti, su, sv, sw, sh, k, x0, y0); return; }
      // gf.dll scales the whole texture by (source size / texture size) into a new texture, then blits the source rectangle of it
      double zx = (double)(float)sw / SF[ti].w, zy = (double)(float)sh / SF[ti].h; if (zx == 1.0 && zy == 1.0) { blit(ti, su, sv, sw, sh, k, x0, y0); return; }
      st_scaled++; st_scaledpx += (u64)SF[ti].w * (u64)SF[ti].h; u32 T = transform(ti, 0, zx, zy, 1); int si = sidx(T); blit(si, su, sv, sw, sh, k, x0, y0); s_free(si); return; }
    if (enable_fl & 0x20) fill(k, x0, y0, x1 - x0, y1 - y0, col);
    else if (enable_fl & 0x40) { line(k, x0, y0, x1, y0, col); line(k, x1, y0, x1, y1, col); line(k, x1, y1, x0, y1, col); line(k, x0, y1, x0, y0, col); } }
  else if (ty == 5) { if (!(enable_fl & 4) && (enable_fl & 0x20)) { int xs[4], ys[4]; for (int i = 0; i < 4; i++) { xs[i] = rnd(v[9 * i]); ys[i] = rnd(v[9 * i + 1]); } poly(k, xs, ys, 4, col); } } }
static void f_draw(cpu_t *c) { if (ARG(0)) geometry(ARG(0)); CRET(0); }
static void f_draws(cpu_t *c) { u32 a = ARG(0); int n = (int)ARG(1); for (int i = 0; i < n; i++) if (M32(a + 4 * i)) geometry(M32(a + 4 * i)); CRET(0); }
static void f_enable(cpu_t *c) { enable_fl |= ARG(0); CRET(0); }
static void f_disable(cpu_t *c) { enable_fl &= ~ARG(0); CRET(0); }
static void f_blend(cpu_t *c) { blend_a = ARG(0); blend_b = ARG(1); CRET(0); }
static void f_stretch(cpu_t *c) { stretch = ARG(0); CRET(0); }
static void f_nop(cpu_t *c) { CRET(0); }
static void f_bind(cpu_t *c) { bound = ARG(0); CRET(0); }
static void f_modstate(cpu_t *c) { CRET(modstate); }
static void f_keystate(cpu_t *c) { if (ARG(0)) M32(ARG(0)) = 0x143; CRET(keys); }
static void f_mouse(cpu_t *c) { if (ARG(0)) M32(ARG(0)) = (u32)mouse_x; if (ARG(1)) M32(ARG(1)) = (u32)mouse_y; CRET(mouse_b); }
static void f_move_mouse(cpu_t *c) { mouse_x = (s16)ARG(0); mouse_y = (s16)ARG(1); CRET(0); }
#include "side.h"
uint8_t *gf_picture(cpu_t *c, const char *name, int *w, int *h);
// ---- the pointer (user 2026-12-24: the game's own instead of the port's arrow). SDL's CreateCursor(data, mask, w, h, hot x, hot y): one bit
// a pixel, the highest first; mask 1: data 1 = black, 0 = white; mask 0: data 1 = inverted (drawn black), 0 = nothing
enum { NCUR = 16 }; static struct { u32 o; u32 *px; int w, h, hx, hy; } CUR[NCUR]; static u32 *cur_art; static int cur_aw, cur_ah, cur_px, cur_py; static volatile int cur_k = -1, cur_hid;
int game_cursor(side_cursor *r) { r->hidden = cur_hid; if (cur_art) { r->px = cur_art; r->w = cur_aw; r->h = cur_ah; r->hx = cur_px; r->hy = cur_py; r->id = 1; r->art = 1; return 1; }
  const int k = cur_k; if (k < 0) return 0; r->px = CUR[k].px; r->w = CUR[k].w; r->h = CUR[k].h; r->hx = CUR[k].hx; r->hy = CUR[k].hy; r->id = 2 + k; r->art = 0; return 1; }
static void cursor_art(cpu_t *c) { if (!&game_side_art || !game_side_art.cursor) return; int w, h; u8 *p = gf_picture(c, game_side_art.cursor, &w, &h); if (!p) return; const int in = (game_side_art.cx || game_side_art.cy) && game_side_art.cx < w && game_side_art.cy < h, px_ = in ? game_side_art.cx : w / 2, py_ = in ? game_side_art.cy : h / 2; u32 *q = malloc(4 * (size_t)w * (size_t)h);
  if (q) { for (int i = 0; i < w * h; i++) q[i] = (u32)p[4 * i + 3] << 24 | (u32)p[4 * i] << 16 | (u32)p[4 * i + 1] << 8 | p[4 * i + 2]; // (user 12-24: a dot where it points, so it is clear what gets clicked: a small red point with a thin dark edge: it must not cover the object)
    if (game_side_art.hole > 0) { const int R = game_side_art.hole; for (int y = -R - 1; y <= R + 1; y++) for (int x = -R - 1; x <= R + 1; x++) { const int X = px_ + x, Y = py_ + y; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; float a = (float)R + 0.5f - __builtin_sqrtf((float)(x * x + y * y)); if (a <= 0) continue; if (a > 1) a = 1;
      u32 *d = &q[Y * w + X]; const u32 o = *d >> 24; if (o > 40) *d = (*d & 0xffffff) | (u32)((float)o + (40 - (float)o) * a + 0.5f) << 24; } }
    for (int y = -8; y <= 8; y++) for (int x = -8; x <= 8; x++) { const int X = px_ + x, Y = py_ + y; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; const float r = __builtin_sqrtf((float)(x * x + y * y)); float a = 2.5f - r; if (a <= 0) continue; if (a > 1) a = 1;
      const u32 k = r < 1.6f ? 0xff3020u : 0x1a1410u; if (a >= 1) q[Y * w + X] = 0xff000000u | k; else { const u32 d = q[Y * w + X]; const float da = (float)(d >> 24) / 255 * (1 - a), oa = a + da; u32 o = (u32)(oa * 255 + 0.5f) << 24; for (int b = 0; b < 24; b += 8) o |= (u32)(((float)(k >> b & 255) * a + (float)(d >> b & 255) * da) / oa + 0.5f) << b; q[Y * w + X] = o; } }
    cur_aw = w; cur_ah = h; cur_px = px_; cur_py = py_; __sync_synchronize(); cur_art = q; LOG("the game's cursor: %s, %dx%d, points with %d,%d\n", game_side_art.cursor, w, h, px_, py_); } free(p); }
static void f_create_cursor(cpu_t *c) { u32 o = galloc(0x2c); memset(G + o, 0, 0x2c); const u32 da = ARG(0), ma = ARG(1); const int w = (int)ARG(2), h = (int)ARG(3), rb = (w + 7) / 8; int k = 0;
  while (k < NCUR && CUR[k].px) k++; // (a freed shape keeps its place: its picture may still be on the screen; the games make three or four)
  if (k < NCUR && da && ma && w > 0 && h > 0 && w <= 64 && h <= 64) { u32 *q = malloc(4 * (size_t)w * (size_t)h); if (q) { for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const int s = 7 - (x & 7), d = M8(da + (u32)(y * rb + x / 8)) >> s & 1, m = M8(ma + (u32)(y * rb + x / 8)) >> s & 1; q[y * w + x] = d ? 0xff000000u : m ? 0xffffffffu : 0; }
      CUR[k].o = o; CUR[k].w = w; CUR[k].h = h; CUR[k].hx = (int)ARG(4); CUR[k].hy = (int)ARG(5); CUR[k].px = q; LOG("cursor %d made by the game: %dx%d, points with %d,%d\n", k, w, h, CUR[k].hx, CUR[k].hy); } }
  CRET(o); }
static void f_set_cursor(cpu_t *c) { const u32 o = ARG(0); for (int k = 0; k < NCUR; k++) if (CUR[k].px && CUR[k].o == o) cur_k = k; CRET(0); }
static void f_show_cur(cpu_t *c) { const int v = (int)ARG(0), was = !cur_hid; if (v == 0 || v == 1) cur_hid = !v; CRET(was); }
static void f_free_cursor(cpu_t *c) { if (ARG(0)) gfree(ARG(0)); CRET(0); }
static void f_show_cursor(cpu_t *c) { CRET(1); }
// PollEvents(buf, n, action 1 peek / 2 get, mask): gf.dll passes SDL's user-event mask when mask & 0x18, else an empty mask (so nothing):
// the game drains its timer's user events here; every other event reaches it through WaitEvent
static int w_tick = 1, w_moved; // WaitEvent's last event was the timer's; a mouse move was handed out since the last tick
static void f_poll(cpu_t *c) { u32 buf = ARG(0); int n = (int)ARG(1), act = (int)ARG(2); const int want = (ARG(3) & 0x18) != 0; static int seen; if (!seen++) LOG("PollEvents(%x, %d, %d, %x)\n", buf, n, act, ARG(3));
  // The game's loop: WaitEvent, handle that event, then PollEvents until no timer event is left (thrown away), and a picture only if WaitEvent's
  // own event was the timer's. A tick that is due while a mouse move is handled was made and thrown away here: 6-7 % of the pictures were
  // lost while the pointer moved (Vita, 12-24). So: ticks are made by WaitEvent only, and only a tick's own drain removes further ones.
  if (!w_tick && act == 2 && want) CRET(0);
  host_events(); if (!want) timers(c); pump(c); int got = 0;
  for (int i = 0; i < evn && got < n && want; ) { if (evq[i][0] != 0x18) { i++; continue; } memcpy(G + buf + 20 * got, evq[i], 20); got++;
    if (act == 2) { memmove(evq + i, evq + i + 1, sizeof evq[0] * (size_t)(evn - i - 1)); evn--; } else i++; }
  CRET(got); }
// how long to sleep: until the next timer is due, 5 ms at most (events). The game arms a 33 ms timer for each picture: with fixed 5 ms steps
// a picture took 36 ms on average (27.5 fps on the Vita, 12-24)
static u32 timer_wait(void) { u64 now = host_us(), d = 5000; for (int i = 0; i < ntmr; i++) if (TMR[i].id) { u64 k = TMR[i].at > now ? TMR[i].at - now : 0; if (k < d) d = k; } return d < 1000 ? 1 : (u32)((d + 999) / 1000); }
// mouse moves: one for each picture is enough (the Vita's pointer makes up to 120 a second, and the game searches all its objects for each):
// moves behind each other become one, a further one waits for the next tick or button
static void moves(void) { for (int i = 0; i + 1 < evn; ) { u32 *a = evq[i], *b = evq[i + 1]; if (a[0] != 4 || b[0] != 4) { i++; continue; }
    b[2] = (b[2] & 0xffff) | (u32)(u16)((a[2] >> 16) + (b[2] >> 16)) << 16; b[3] = (u16)(a[3] + b[3]); memmove(a, b, sizeof evq[0] * (size_t)(evn - i - 1)); evn--; } }
// After a jump of the pointer (D-pad to the next button, a touch) the same place is reported once more, before anything else: the button left
// behind takes the first move for itself, so the new one did not know the pointer was on it and ignored the press (seen in mpi, 12-24;
// a real mouse sends many moves).
static u32 w_again[5]; static int w_agn;
static void f_wait(cpu_t *c) { if (w_agn) { w_agn = 0; w_tick = 0; if (ARG(0)) memcpy(G + ARG(0), w_again, 20); CRET(1); } static int jit = -1; if (jit < 0) jit = getenv("POP_GF_JITTER") != 0; for (;;) { if (jit) { static u64 t; static int k; u64 now = host_us(); if (now - t > 8000) { t = now; k++; win_post(0x200, 0, (u32)(500 + k % 40) | 400u << 16); } } host_events(); timers(c); pump(c); moves(); if (evn && !(evn == 1 && evq[0][0] == 4 && w_moved && ntmr)) break; TM0; host_sleep(timer_wait()); TM1(4, 0); } w_tick = evq[0][0] == 0x18; if (w_tick) w_moved = 0; else if (evq[0][0] == 4) { w_moved = 1; if (abs((s16)(evq[0][2] >> 16)) + abs((s16)evq[0][3]) > 8) { memcpy(w_again, evq[0], 20); w_again[2] &= 0xffff; w_again[3] = 0; w_agn = 1; } } if (ARG(0)) memcpy(G + ARG(0), evq[0], 20); memmove(evq, evq + 1, sizeof evq[0] * (size_t)(--evn)); CRET(1); }
static void f_push(cpu_t *c) { if (evn < 64) { memcpy(evq[evn++], G + ARG(0), 20); CRET(0); } CRET((u32)-1); }
static void f_add_filter(cpu_t *c) { if (nfilt < 16) filt[nfilt++] = ARG(0); LOG("AddEventFilter %x\n", ARG(0)); CRET((u32)nfilt); }
static void f_remove_filter(cpu_t *c) { u32 k = ARG(0); if (k == 0x400) nfilt = 0; else if (k >= 1 && (int)k <= nfilt) { memmove(filt + k - 1, filt + k, 4 * (size_t)(nfilt - (int)k)); nfilt--; } CRET(0); }
static void f_create_tex(cpu_t *c) { CRET(s_new((int)ARG(0), (int)ARG(1), (int)ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), 0, 0)); }
// A texture on guest memory inside a pinned picture (the older games' image crops): drawing into it would change that picture unseen, so
// the picture is drawn at once and without its map of empty parts from here on
static void f_create_tex_from(cpu_t *c) { const u32 px = ARG(0); if (px) for (int i = 1; i < nsf; i++) { surf *t = &SF[i]; if (!t->used || !t->pinned || t->shared || px < t->gp || px >= t->gp + (u32)(t->pitch * t->h)) continue;
    q_wr(t); free(t->occ); t->occ = 0; t->shared = 1; LOG("picture %d (%dx%d) shares its pixels with a crop: drawn directly\n", i, t->w, t->h); }
  CRET(s_new((int)ARG(1), (int)ARG(2), (int)ARG(3), ARG(5), ARG(6), ARG(7), ARG(8), ARG(0), (int)ARG(4))); }
// ---- the panel at the right of the picture (side.h), built once from the game's own pictures
#include "side.h"
#include "pad_skin.h"
u8 *resdll_read(const char *name, u32 *size) __attribute__((weak)); // (native/aa1/resdll.c: games with their art in a Resource DLL)
static u32 *volatile side_px; const uint32_t *game_side_panel(void) { return side_px; }
typedef struct { u8 *p; int w, h, n; } pic; // n: 3 RGB, 4 RGBA (bgra(): 4 BGRX / BGRA, see side_at)
static pic side_pic(cpu_t *c, const char *nm) { pic r = { 0, 0, 0, 0 }; if (!nm) return r; size_t n = 0; u8 *b = 0; int ch = 0, k = 0;
  if (resdll_read) { u32 z = 0; b = resdll_read(nm, &z); n = z; }
  if (!b) { const u32 l = (u32)strlen(nm), g = galloc(2 * l + 2); for (u32 i = 0; i <= l; i++) M16(g + 2 * i) = (u8)nm[i]; b = read_all(c, g, &n); gfree(g); }
  if (b && n > 8) { if (!memcmp(b, "\x89PNG", 4) && png_go(b, n, &r.w, &r.h, &ch, 0, 0)) k = 1; else if (b[0] == 0xff && b[1] == 0xd8 && jpg_go(b, n, &r.w, &r.h, 0, 0)) { k = 2; ch = 3; } }
  if (k) { r.n = bgra() ? 4 : ch; r.p = malloc((size_t)r.w * (size_t)r.h * (size_t)r.n); if (r.p && !(k == 1 ? png_go(b, n, &r.w, &r.h, &ch, r.p, r.w * r.n) : jpg_go(b, n, &r.w, &r.h, r.p, r.w * r.n))) { free(r.p); r.p = 0; } }
  free(b); if (!r.p) LOG("side panel: %s not usable\n", nm); return r; }
// a named picture of the game as RGBA (host memory, the caller frees it; 0 = not there): for the prompts' plate and font. Game thread only.
uint8_t *gf_picture(cpu_t *c, const char *name, int *w, int *h) { pic r = side_pic(c, name); if (!r.p) return 0; *w = r.w; *h = r.h; const size_t n = (size_t)r.w * (size_t)r.h; u8 *o = malloc(4 * n); const int b = bgra() ? 2 : 0;
  if (o) for (size_t i = 0; i < n; i++) { const u8 *p = r.p + i * (size_t)r.n; o[4 * i] = p[b]; o[4 * i + 1] = p[1]; o[4 * i + 2] = p[2 - b]; o[4 * i + 3] = r.n == 4 ? p[3] : 255; } free(r.p); return o; }
// the average of the source rectangle [x0, x1) x [y0, y1) (parts of pixels count by their share): r g b a, colours weighted by alpha
static void side_at(const pic *s, double x0, double y0, double x1, double y1, float *o) { double sum[4] = { 0, 0, 0, 0 }, ws = 0; { const int X = (int)x0, Y = (int)y0; if (x0 == X && y0 == Y && x1 == X + 1 && y1 == Y + 1 && X >= 0 && Y >= 0 && X < s->w && Y < s->h) { const u8 *p = s->p + ((size_t)Y * (size_t)s->w + (size_t)X) * (size_t)s->n; const int b = bgra() ? 2 : 0; o[0] = p[b]; o[1] = p[1]; o[2] = p[2 - b]; o[3] = s->n == 4 ? p[3] / 255.0f : 1; return; } }
  if (x1 < x0 + 1) x1 = x0 + 1; if (y1 < y0 + 1) y1 = y0 + 1;
  for (int y = (int)floor(y0); y < y1; y++) for (int x = (int)floor(x0); x < x1; x++) { double wx = fmin(x + 1, x1) - fmax(x, x0), wy = fmin(y + 1, y1) - fmax(y, y0), g = wx * wy; if (g <= 0) continue;
    const int xx = x < 0 ? 0 : x >= s->w ? s->w - 1 : x, yy = y < 0 ? 0 : y >= s->h ? s->h - 1 : y; const u8 *p = s->p + ((size_t)yy * (size_t)s->w + (size_t)xx) * (size_t)s->n; const double a = s->n == 4 ? p[3] / 255.0 : 1; const int b = bgra() ? 2 : 0;
    sum[0] += p[b] * a * g; sum[1] += p[1] * a * g; sum[2] += p[2 - b] * a * g; sum[3] += a * g; ws += g; }
  for (int i = 0; i < 3; i++) o[i] = sum[3] > 0 ? (float)(sum[i] / sum[3]) : 0; o[3] = ws > 0 ? (float)(sum[3] / ws) : 0; }
// target position d (of D) to the source along one axis of a border: the two edges keep their size, the middle is stretched
static double side_slice(double d, double D, double S, double e0, double e1, double sc) { const double a = e0 * sc, b = D - e1 * sc; return d < a ? d / sc : d >= b ? S - (D - d) / sc : e0 + (d - a) * (S - e0 - e1) / (b - a); }
// The three pictures are loaded on the game's thread; the panel is put together in a thread of its own (0.5 s of the Vita's start, 12-24)
static pic side_in[3];
static void *side_make(void *v) { (void)v;
#ifdef __vita__
  sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), 0x40000); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 0x10000100 + 20);
#endif
  const side_art *A = &game_side_art; const u64 t0 = host_us(); float (*q)[4] = calloc(SIDE_W * SIDE_H_, sizeof *q); u32 *out = malloc(SIDE_W * SIDE_H_ * 4); if (!q || !out) { free(q); free(out); for (int i = 0; i < 3; i++) free(side_in[i].p); return 0; }
#define HOLE(x, y) ((x) >= ZW_PX && (x) < ZW_PX + ZW_W && (y) >= ZW_Y && (y) < ZW_Y + ZW_H)
  pic s = side_in[0]; double bx = A->bx, by = A->by, bw = A->bw, bh = A->bh; if (s.p && bw <= 0) { bh = s.h; bw = bh * SIDE_W / SIDE_H_; if (bw > s.w) { bw = s.w; bh = bw * SIDE_H_ / SIDE_W; } bx = (s.w - bw) / 2; by = (s.h - bh) / 2; }
  float avg = 0; for (int y = 0; y < SIDE_H_; y++) for (int x = 0; x < SIDE_W; x++) { float *o = q[y * SIDE_W + x]; if (!s.p) o[0] = o[1] = o[2] = 48; else if (A->tile) side_at(&s, x % s.w, y % s.h, x % s.w + 1, y % s.h + 1, o); else side_at(&s, bx + x * bw / SIDE_W, by + y * bh / SIDE_H_, bx + (x + 1) * bw / SIDE_W, by + (y + 1) * bh / SIDE_H_, o);
    avg += 0.3f * o[0] + 0.59f * o[1] + 0.11f * o[2]; }
  avg /= SIDE_W * SIDE_H_; for (int y = 0; y < SIDE_H_; y++) for (int x = 0; x < SIDE_W; x++) { float *o = q[y * SIDE_W + x]; const float grey = 0.3f * o[0] + 0.59f * o[1] + 0.11f * o[2], vx = (x - 124) / 124.0f, vy = (y - 272) / 272.0f;
    float k = A->bright / 100.0f * (1 - 0.18f * (vx * vx + vy * vy)); if (x >= SIDE_BOARD && x < SIDE_BOARD + 12) k *= 0.45f + 0.55f * (float)(x - SIDE_BOARD) / 12; // (darker towards the corners; the board's shadow falls on the background)
    for (int i = 0; i < 3; i++) { float v = grey + (o[i] - grey) * A->colour / 100.0f; v = (avg + (v - avg) * A->contrast / 100.0f) * k; o[i] = v < 0 ? 0 : v > 255 ? 255 : v; } o[3] = HOLE(x, y) ? 0 : 1; }
  free(s.p); s = side_in[1]; { const int ow = A->ow ? A->ow : s.w, oh = A->oh ? A->oh : s.h; static const u8 edge[4] = { 20, 90, 140, 70 }; // (muted metal lines along both sides)
    for (int y = 0; y < SIDE_H_; y++) for (int x = 0; x < SIDE_BOARD; x++) { float *o = q[y * SIDE_W + x]; const int e = x < SIDE_BOARD - 1 - x ? x : SIDE_BOARD - 1 - x; if (e < 4) o[0] = o[1] = o[2] = edge[e]; else if (s.p) side_at(&s, A->ox + x % ow, A->oy + y % oh, A->ox + x % ow + 1, A->oy + y % oh + 1, o); else o[0] = o[1] = o[2] = 48; o[3] = 1; } }
  free(s.p); s = side_in[2]; if (s.p) { const double fw = A->fw ? A->fw : s.w, fh = A->fh ? A->fh : s.h, sc = A->scale / 100.0; const int p = A->pad, W = ZW_W + 2 * p, H = ZW_H + 2 * p; const int seethru = s.n == 4;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const int X = ZW_PX - p + x, Y = ZW_Y - p + y; if (X < 0 || Y < 0 || X >= SIDE_W || Y >= SIDE_H_ || (!seethru && HOLE(X, Y))) continue; float f[4], *o = q[Y * SIDE_W + X];
      side_at(&s, A->fx + side_slice(x, W, fw, A->l, A->r, sc), A->fy + side_slice(y, H, fh, A->t, A->b, sc), A->fx + side_slice(x + 1, W, fw, A->l, A->r, sc), A->fy + side_slice(y + 1, H, fh, A->t, A->b, sc), f);
      if (o[3] > 0) for (int i = 0; i < 3; i++) o[i] += (f[i] - o[i]) * f[3]; else memcpy(o, f, sizeof f); } }
  free(s.p); for (int i = 0; i < SIDE_W * SIDE_H_; i++) out[i] = (u32)(q[i][3] * 255 + 0.5f) << 24 | (u32)(q[i][0] + 0.5f) << 16 | (u32)(q[i][1] + 0.5f) << 8 | (u32)(q[i][2] + 0.5f); free(q);
  __sync_synchronize(); side_px = out; LOG("side panel built in %u ms\n", (unsigned)((host_us() - t0) / 1000)); { const char *e = getenv("POP_GF_SIDE"); FILE *f = e ? fopen(e, "wb") : 0; if (f) { fwrite(out, 4, SIDE_W * SIDE_H_, f); fclose(f); } } return 0; }
static void side_build(cpu_t *c) { if (!game_zoom_window() || !&game_side_art) return; const side_art *A = &game_side_art; side_in[0] = side_pic(c, A->bg); side_in[1] = side_pic(c, A->board); side_in[2] = side_pic(c, A->frame);
  pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 128 * 1024); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); if (pthread_create(&t, &a, side_make, 0)) side_make(0); }
static void cursor_art(cpu_t *c);
// POP_GF_LZCHECK=1 (PC): the whole file at once with its own dictionary size, against the way it is done now
static void lz_check(int w, int h, int ch, int kind) { static int on = -1; if (on < 0) on = getenv("POP_GF_LZCHECK") != 0; if (!on) return; static u32 n, bad; const u32 L = lz_got.full; u8 *a = malloc(L), *b = malloc(L); lzma_filter f[2] = { { LZMA_FILTER_LZMA1, 0 }, { LZMA_VLI_UNKNOWN, 0 } }; lzma_properties_decode(&f[0], 0, lz_got.p, 5);
  static u32 dmax; if (((lzma_options_lzma *)f[0].options)->dict_size > dmax) dmax = ((lzma_options_lzma *)f[0].options)->dict_size; lzma_stream z = LZMA_STREAM_INIT; lzma_raw_decoder(&z, f); z.next_in = lz_got.c; z.avail_in = lz_got.n; z.next_out = a; z.avail_out = L; lzma_code(&z, LZMA_FINISH); const u32 got = (u32)z.total_out; lzma_end(&z); free(f[0].options);
  int w2 = 0, h2 = 0, c2 = 3; const int ok = got == L && gf_lz_go(lz_got.p, 5, lz_got.c, lz_got.n, 0, b, L, L) == L && !memcmp(a, b, L) && (kind == 1 ? png_go(a, L, &w2, &h2, &c2, 0, 0) : jpg_go(a, L, &w2, &h2, 0, 0)) && w2 == w && h2 == h && c2 == ch; n++; if (!ok) { bad++; LOG("LZCHECK: file %u differs\n", n); }
  if (n % 25 == 0) LOG("LZCHECK: %u files compared, %u differ; largest dictionary %u KB\n", n, bad, dmax >> 10); free(a); free(b); }
static void src_check(u32 T);
static void f_load_tex(cpu_t *c) { { static int k; if (++k == 4) { side_build(c); cursor_art(c); if (game_skin_build) game_skin_build(c); } } /* (the first three: the publishers' logos) */ size_t n = 0; static int lz_on = -1; if (lz_on < 0) lz_on = !getenv("POP_GF_NOLZ"); main_t = pthread_self(); rd_got.n = 0; rd_info = 0; rd_full = 0; lz_want = lz_on; u8 *b = read_all(c, ARG(0), &n); lz_want = 0; u32 T = 0; int w = 0, h = 0, ch = 0, kind = 0;
  if (b && rd_got.n && rd_info) { w = (int)(rd_info & 8191); h = (int)(rd_info >> 13 & 8191); ch = rd_info >> 26 & 1 ? 4 : 3; kind = rd_info >> 27 & 1 ? 2 : 1; }
  for (int pass = 0; pass < 2 && !kind; pass++) { if (pass) { if (rd_got.n) { const u32 m = rd_got.n; rd_got.n = 0; if (!b || !pack_read(0, rd_got.off, b, m)) break; goto again; } if (!lz_got.c) break; free(b); b = malloc(n); if (!b || gf_lz_go(lz_got.p, 5, lz_got.c, lz_got.n, 0, b, (u32)n, (u32)n) != n) { free(b); b = 0; } free(lz_got.c); lz_got.c = 0; if (!b) break; } // (the front did not say enough: all of it now)
    again:; const size_t hn = lz_got.c || rd_got.n ? LZ_FRONT : n;
  if (b && hn > 8) { if (!memcmp(b, "\x89PNG", 4) && png_go(b, hn, &w, &h, &ch, 0, 0)) kind = 1; else if (b[0] == 0xff && b[1] == 0xd8 && jpg_go(b, hn, &w, &h, 0, 0)) { kind = 2; ch = 3; } } }
  u64 lt = host_us(); if (kind) { T = bgra() ? s_new(w, h, 32, 0xff0000, 0xff00, 0xff, ch == 4 ? 0xff000000u : 0, 0, 0) : ch == 4 ? s_new(w, h, 32, 0xff, 0xff00, 0xff0000, 0xff000000u, 0, 0) : s_new(w, h, 24, 0xff, 0xff00, 0xff0000, 0, 0, 0);
    surf *s = &SF[sidx(T)]; const int lz = lz_got.c != 0; if (lz) { lz_check(w, h, ch, kind); free(b); s->src = lz_got.c; s->srcn = lz_got.n; s->full = lz_got.full; memcpy(s->lzp, lz_got.p, 5); s->late = 1; lz_got.c = 0; lz_n++; } else { s->src = b; s->srcn = (u32)n; if (rd_got.n) { s->rdo = rd_got.off + 1; s->late = 1; if (rd_info) s->late = 2; if (rd_full) { s->full = rd_full; s->lzp[0] = 0xff; } rd_got.n = 0; rd_n++; } } s->kind = (u8)kind; __sync_fetch_and_add(&src_bytes, (u64)s->srcn); b = 0; u64 l1 = host_us(); ld_us[0] += (u32)(l1 - lt); pre_add(s); ld_us[1] += (u32)(host_us() - l1); }
  char nm[260]; u32 i = 0; for (; i < 259 && M16(ARG(0) + 2 * i); i++) nm[i] = (char)M16(ARG(0) + 2 * i); nm[i] = 0;
  if (!T) LOG("LoadTexture %s: %s\n", nm, b ? "unknown format" : "not found");
  { static int nl; nl++; if (nl <= 3 || nl % 25 == 0) LOG("load %d: %s; %d surfaces, %.1f MB decoded, %.1f MB files; host heap %.1f MB\n", nl, nm, tex_n, tex_bytes / 1048576.0, src_bytes / 1048576.0, heap_mb()); }
  free(b); src_check(T); CRET(T); }
static void f_free_tex(cpu_t *c) { int k = sidx(ARG(0)); if (k && ARG(0) != (disp ? M32(disp + 0x10) : 0)) { if (target == ARG(0)) target = 0; if (bound == ARG(0)) bound = 0; s_free(k); } CRET(0); }
static void f_save_tex(cpu_t *c) { CRET(1); }   // (screenshots: not written)
// Lock: the pixels into guest memory at texture +0x4c (and the surface's +0x14) until Unlock, which copies them back
static void f_lock(cpu_t *c) { int k = sidx(ARG(0)); if (!k) CRET(0); surf *s = &SF[k]; q_wr(s);
  if (!s->gb && !s->locked) { u8 *p = P(s); u32 n = (u32)(s->pitch * s->h); s->gp = galloc(n ? n : 1); memcpy(G + s->gp, p, n); }
  s->locked++; s->dirty = 1; M32(s->T + 0x4c) = s->gp; M32(s->S + 0x14) = s->gp; M32(s->T + 0x28) = s->locked; M32(s->S + 0x2c) = s->locked; CRET(1); }
static void f_unlock(cpu_t *c) { int k = sidx(ARG(0)); if (!k) CRET(0); surf *s = &SF[k]; q_wr(s); if (!s->locked) CRET(0);
  if (!--s->locked && !s->gb) { u32 n = (u32)(s->pitch * s->h); if (!s->hp) { s->hp = px_alloc(n); tex_bytes += n; } memcpy(s->hp, G + s->gp, n); gfree(s->gp); s->gp = 0;
    M32(s->T + 0x4c) = 0; M32(s->S + 0x14) = 0; }
  M32(s->T + 0x28) = s->locked; M32(s->S + 0x2c) = s->locked; CRET(0); }
static void f_scale(cpu_t *c) { int k = sidx(ARG(0)); CRET(k ? transform(k, 0, ARGF(1), ARGF(2), (int)ARG(3)) : 0); }
static void f_rotate(cpu_t *c) { int k = sidx(ARG(0)); CRET(k ? transform(k, ARGF(1), 1, 1, (int)ARG(2)) : 0); }
static void f_transform(cpu_t *c) { int k = sidx(ARG(0)); CRET(k ? transform(k, ARGF(1), ARGF(2), ARGF(3), (int)ARG(4)) : 0); }
static void f_set_timer(cpu_t *c) { if (!ARG(1) || !(ARG(3) & 3)) CRET(0); int k = 0; while (k < ntmr && TMR[k].id) k++; if (k == ntmr) { if (ntmr == 32) CRET(0); ntmr++; }
  TMR[k] = (gtimer){ next_tid++, ARG(0), ARG(1), ARG(2), ARG(3), host_us() + (u64)ARG(0) * 1000 }; CRET(TMR[k].id); }
static void f_remove_timer(cpu_t *c) { u32 id = ARG(0); int r = 0; for (int i = 0; i < ntmr; i++) if (TMR[i].id && (!id || TMR[i].id == id)) { TMR[i].id = 0; r = 1; } CRET(r); }
static void f_ticks(cpu_t *c) { CRET((u32)((host_us() - t_start) / 1000)); }
static void f_sleep(cpu_t *c) { TM0; host_sleep(ARG(0)); TM1(4, 0); CRET(0); }

typedef void gf_fn(cpu_t *c);
#define GF_LIST(X) \
  X(SDLInitialize, f_init) X(SDLTerminate, f_term) X(gfSDLAddEventFilter, f_add_filter) X(gfSDLBindTexture, f_bind) X(gfSDLBlendMode, f_blend) \
  X(gfSDLClear, f_clear) X(gfSDLClearColor, f_clear_color) X(gfSDLCloseDisplay, f_close_display) X(gfSDLCreateCursor, f_create_cursor) \
  X(gfSDLCreateTexture, f_create_tex) X(gfSDLCreateTextureFrom, f_create_tex_from) X(gfSDLDisable, f_disable) X(gfSDLDisplayMode, f_display_mode) \
  X(gfSDLDrawGeometries, f_draws) X(gfSDLDrawGeometry, f_draw) X(gfSDLEnable, f_enable) X(gfSDLFlip, f_flip) X(gfSDLFlushTextureCache, f_nop) \
  X(gfSDLFreeCursor, f_free_cursor) X(gfSDLFreeTexture, f_free_tex) X(gfSDLGetActiveDisplay, f_get_active) X(gfSDLGetClipRect, f_get_clip) \
  X(gfSDLGetCursor, f_nop) X(gfSDLGetKeyState, f_keystate) X(gfSDLGetModState, f_modstate) X(gfSDLGetMouseState, f_mouse) \
  X(gfSDLGetRenderTarget, f_get_target) X(gfSDLGetTicks, f_ticks) X(gfSDLIsCursorVisible, f_show_cursor) X(gfSDLLoadTexture, f_load_tex) \
  X(gfSDLLockTexture, f_lock) X(gfSDLMoveMouse, f_move_mouse) X(gfSDLOpenDisplay, f_open_display) X(gfSDLPollEvents, f_poll) \
  X(gfSDLPushEvent, f_push) X(gfSDLRemoveEventFilter, f_remove_filter) X(gfSDLRemoveTimer, f_remove_timer) X(gfSDLRotateTexture, f_rotate) \
  X(gfSDLSaveTexture, f_save_tex) X(gfSDLScaleTexture, f_scale) X(gfSDLSetActiveDisplay, f_set_active) X(gfSDLSetCallBacksForRWOps, f_rwops) \
  X(gfSDLSetClipRect, f_set_clip) X(gfSDLSetCursor, f_set_cursor) X(gfSDLSetRenderTarget, f_set_target) X(gfSDLSetTimer, f_set_timer) \
  X(gfSDLShowCursor, f_show_cur) X(gfSDLShowDisplay, f_show_display) X(gfSDLSleep, f_sleep) X(gfSDLStretchMode, f_stretch) \
  X(gfSDLTextureCacheSize, f_nop) X(gfSDLTransformTexture, f_transform) X(gfSDLUnlockTexture, f_unlock) X(gfSDLUpdateRect, f_update_rect) \
  X(gfSDLUpdateRects, f_update_rect) X(gfSDLWaitEvent, f_wait) X(gfSDLWINGetDisplayHWND, f_hwnd) X(gfSDLWINSetOpenDisplayCallback, f_set_od_cb) \
  X(gfSDLWINSetWindowClassCallback, f_set_cb)
#define GF_ENUM(n, f) GF_##n,
enum { GF_LIST(GF_ENUM) GF_N };
#define GF_NAME(n, f) #n,
static const char *const gf_names[GF_N] = { GF_LIST(GF_NAME) };
#define GF_IMPL(n, f) f,
static gf_fn *const gf_impl[GF_N] = { GF_LIST(GF_IMPL) };
static u32 gf_calls[GF_N];

#ifdef __ARM_NEON
static void blend_selftest(void) { u32 r = 12345, v[64], a[64], b[64]; int bad = 0; for (int t = 0; t < 4000; t++) { const int pa = t & 1, sa = t & 2 ? 255 : (int)((r >> 5) & 255); if (!pa && sa == 255) continue;
    for (int i = 0; i < 64; i++) { r = r * 1664525 + 1013904223; v[i] = r ^ r >> 15; if ((r >> 28) < 4) v[i] |= 0xff000000u; else if ((r >> 28) < 8) v[i] &= 0xffffffu; r = r * 1664525 + 1013904223; a[i] = b[i] = r ^ r >> 13; }
    blend_row(a, v, 61, pa, sa, 1); blend_row(b, v, 61, pa, sa, 0); if (memcmp(a, b, sizeof a)) bad++; } LOG("vector blending self-test: %d of 3000 rows differ\n", bad); }
#else
static void blend_selftest(void) {}
#endif
static void gf_init(void) { if (gf_log < 0) gf_log = getenv("POP_GF_QUIET") ? 0 : getenv("POP_GF_EVENTS") ? 2 : 1; /* (POP_GF_EVENTS: log clicks and keys) */ { static int st; if (!st++) blend_selftest(); } if (!keys) { keys = galloc(0x144); memset(G + keys, 0, 0x144);
    wide_rb = galloc(6); M16(wide_rb) = 'r'; M16(wide_rb + 2) = 'b'; M16(wide_rb + 4) = 0; } }
// gf_pin(texture): its pixels into guest memory for good (texture +0x4c / surface +0x14 stay valid), for the older games' code that
// reads +0x4c without LockTexture (font glyph scans, aa1's jigsaw crops; the hooks call it before those reads)
void gf_pin(u32 T) { int k = sidx(T); if (!k) return; surf *s = &SF[k]; if (s->gb) return; const u64 t0_ = host_us(); pn_n++; pn_kb += (u32)(s->pitch * s->h) >> 10;
  if (!s->locked) { u8 *p = P(s); u32 n = (u32)(s->pitch * s->h); s->gp = galloc(n ? n : 1); memcpy(G + s->gp, p, n); }
  q_wr(s); u8 *const o = s->occ; s->occ = 0; s_drop(s); s->occ = o; /* (still right: the pixels stay the same) */ s->gb = 1; s->pinned = 1; M32(s->T + 0x4c) = s->gp; M32(s->S + 0x14) = s->gp; pn_us += (u32)(host_us() - t0_); }
// gf_src(texture): the bytes of the image file it was loaded from, without unpacking anything (the older games' letter tables are kept
// by them). 0 when the pixels may no longer be the file's, or the file is still LZMA-packed. Plain files never move until the picture
// is freed; packed ones (lzp set) are replaced once by whoever unpacks them, so wait for that thread. Game's thread only; the bytes
// are good until the texture is freed. The pixels also depend on w, h, bpp and the masks, which follow from the file.
int gf_src(u32 T, const u8 **p, u32 *n) { int k = sidx(T); if (!k) return 0; surf *s = &SF[k]; if (!s->src || s->dirty || s->locked || s->gb) return 0;
  int ok = 1; if (s->late) { pthread_mutex_lock(&pre_mx); while (s->pre == 2) pthread_cond_wait(&pre_done, &pre_mx); ok = !s->full && !s->rdo; pthread_mutex_unlock(&pre_mx); }
  if (ok) { *p = s->src; *n = s->srcn; } return ok; }
// POP_GF_SRCCHECK=1: after each load, the pictures loaded 0, 1 and 4 before (the background threads are busy with those): the bytes must be a whole file of that size
static void src_check(u32 T) { static int on = -1; static u32 r[8], i, n, no, bad; if (on < 0) on = getenv("POP_GF_SRCCHECK") != 0; if (!on || !T) return; r[i++ & 7] = T; static const u32 bk[3] = { 0, 1, 4 };
  for (int j = 0; j < 3; j++) { if (i <= bk[j]) continue; const u32 t = r[(i - 1 - bk[j]) & 7]; const int k = sidx(t); const u8 *p = 0; u32 m = 0; if (!k) continue; if (!gf_src(t, &p, &m)) { no++; continue; }
    int w = 0, h = 0, ch = 0; const surf *s = &SF[k]; n++; if (!(s->kind == 1 ? png_go(p, m, &w, &h, &ch, 0, 0) : jpg_go(p, m, &w, &h, 0, 0)) || w != s->w || h != s->h) { bad++; LOG("SRCCHECK: wrong bytes (%dx%d)\n", s->w, s->h); } }
  if (i % 100 == 0) LOG("SRCCHECK: %u asked and right, %u wrong, %u not given\n", n - bad, bad, no); }
// the five oldest games keep their data in a data-only Resource.dll / Resources.dll: native/aa1/resdll.c (weak: absent in the others)
u32 resdll_open(const char *name) __attribute__((weak));
static int ends_ci(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcasecmp(s + a - b, e); }
u32 game_lib(const char *name) { if (!strcasecmp(name, "gf.dll") || !strcasecmp(name, "gf")) { gf_init(); return GF_MOD; }
  if (resdll_open && (ends_ci(name, "resource.dll") || ends_ci(name, "resources.dll"))) return resdll_open(name); return 0; }
u32 game_proc(u32 mod, const char *name) {
  if (mod != GF_MOD) return 0;
  for (u32 k = 0; k < GF_N; k++) if (!strcmp(name, gf_names[k])) return 0xF5000000u + 4 * k;
  fprintf(stderr, "[gf] GetProcAddress %s: not in the list\n", name); return 0; }
void game_call(cpu_t *c, u32 k) { if (k >= GF_N) die(c, "gf call %u out of range", k); if (!gf_calls[k]++ && gf_log) fprintf(stderr, "[gf] first %s(%08x %08x %08x %08x) from %08x\n", gf_names[k], ARG(0), ARG(1), ARG(2), ARG(3), M32(c->esp)); gf_impl[k](c); }
