// native/eri/tree.c: the engine's walk over its tree of screen objects, twice a picture (update, draw), after native/mpine/tree.c
// for any gf game: the visitor's methods are read from its own vtable (+0xc container, +0x10 leaf, +0x14 root,
// +0x18 list, +0x1c visit), so only the two hook lines differ.
// New here: a branch whose flag went off is not walked. The leaf acts only while the flag is on ([T+0xc] update, [T+9] draw: 4ccf50,
// 4cf4f0), a visit only clears flags below it and puts them back afterwards, so nothing under a hidden object can act. One side effect
// is kept: the first root object met is stored in the visitor, so a branch is skipped only when that is already set.
#include <stdio.h>
#include <stdlib.h>
#include "../common.h"
static u32 call1(cpu_t *c, u32 fn, u32 self, u32 arg) { const u32 sp = c->esp; c->esp -= 8; M32(c->esp) = 0xdead0000; M32(c->esp + 4) = arg; c->ecx = self; p_dyn(c, fn); c->esp = sp; return c->eax; } // (thiscall, one argument)
enum { K5 = 1, K2 = 2, K15 = 4, K14 = 8 };
// "are you a 5 / 2 / 15 / 14?": answers kept per (function, type number), only for functions of the known pattern
// (mov eax,[esp+4]; cmp eax,1: eri 4d05d0; or push ebp; mov ebp,esp; mov eax,[ebp+8]; cmp eax: mpine), which read nothing but [+4]
static u32 kinds(cpu_t *c, u32 n) { static struct { u32 fn, ty, m; } T[1024]; const u32 fn = M32(M32(n) + 4), ty = M32(n + 4), h = (fn >> 4 ^ fn >> 13 ^ ty * 37) & 1023;
  if (T[h].fn == fn && T[h].ty == ty) return T[h].m;
  const u32 m = (call1(c, fn, n, 5) & 255 ? K5 : 0) | (call1(c, fn, n, 2) & 255 ? K2 : 0) | (call1(c, fn, n, 15) & 255 ? K15 : 0) | (call1(c, fn, n, 14) & 255 ? K14 : 0);
  if ((M32(fn) == 0x0424448b && (M32(fn + 4) & 0xffff) == 0xf883) || (M32(fn) == 0x8bec8b55 && M32(fn + 4) == 0xf8830845)) { T[h].fn = fn; T[h].ty = ty; T[h].m = m; } return m; }
typedef struct { u32 visit, leaf, first, all, many; int fo, so, lo, draw; u32 kids; } vkind; // methods; where the flags, the root and the leaf's own flag are
static u32 n_seen, n_cut; static int full; // (full: PC check POP_TREE=1, nothing skipped)
static void visit(cpu_t *c, const vkind *K, u32 T, u32 n);
static void child(cpu_t *c, const vkind *K, u32 T, u32 n) { const u32 f = M32(M32(T) + 0x1c); if (f == K->visit) visit(c, K, T, n); else call1(c, f, T, n); }
static void list(cpu_t *c, const vkind *K, u32 T, u32 v) { const int cnt = (s32)(M32(v + 4) - M32(v)) >> 2; for (int i = 0; i < cnt; i++) { const u32 b = M32(v); if ((u32)i >= (u32)((s32)(M32(v + 4) - b) >> 2)) continue; const u32 k = M32(b + 4 * (u32)i); if (k) child(c, K, T, k); } }
static void method(cpu_t *c, const vkind *K, u32 T, u32 n, u32 f) {
  if (f == K->all) { method(c, K, T, n, M32(M32(T) + 0x10)); list(c, K, T, n + K->kids); }
  else if (f == K->many) list(c, K, T, n + 0x38);
  else if (f == K->first) { if (!M32(T + K->so)) M32(T + K->so) = n; method(c, K, T, n, M32(M32(T) + 0x18)); }
  else if (f == K->leaf && !K->draw) { if (M8(T + 0xc)) call1(c, M32(M32(n) + 0x18), n, M32(T + 4)); }
  else if (f == K->leaf && (!M32(T + 4) || !M8(T + 9))) {}
  else call1(c, f, T, n); }
static void visit(cpu_t *c, const vkind *K, u32 T, u32 n) { const u32 a = T + (u32)K->fo; const u8 f0 = M8(a), fl = M8(n + 0xc); n_seen++; if (!(fl & 2)) M8(a) = 0; const u8 f1 = M8(a + 1); if (!(fl & 4)) M8(a + 1) = 0;
  if (fl & 1) { if (!full && !M8(T + K->lo) && M32(T + K->so)) n_cut++;
    else { const u32 m = kinds(c, n), s = m & K5 ? 0xc : m & K2 ? 0x10 : m & K15 ? 0x14 : m & K14 ? 0x18 : 0; if (s) method(c, K, T, n, M32(M32(T) + s)); } }
  M8(a + 1) = f1; M8(a) = f0; }
// (a container's list: +0x78, in mpi and mpveg +0x94; read from the container method itself)
static u32 kids(u32 all) { static u32 k; if (!k) { k = 0x78; for (u32 a = all; a < all + 0x40; a++) if (M32(a) == 0x94) { k = 0x94; break; } } return k; }
static void go(cpu_t *c, vkind k0) { vkind *const K = &k0; const u32 T = c->ecx, v = M32(T), sp = c->esp, bx = c->ebx, si = c->esi, di = c->edi, bp = c->ebp;
  K->all = M32(v + 0xc); K->leaf = M32(v + 0x10); K->first = M32(v + 0x14); K->many = M32(v + 0x18); K->visit = M32(v + 0x1c); K->kids = kids(K->all); visit(c, K, T, M32(sp + 4));
  c->ebx = bx; c->esi = si; c->edi = di; c->ebp = bp; c->esp = sp + 8; c->eax = (c->eax & ~255u) | 1;
  static u32 k; if (++k % 6000 == 0) fprintf(stderr, "[tree] a walk: %u objects, %u branches skipped\n", n_seen / 6000, n_cut / 6000), n_seen = n_cut = 0; }
// (K is per walk: an update may start a nested walk with a visitor of another class)
#ifndef __vita__
// PC checks, every game with its hook lines. POP_TREE=0: the original walk; 1: the new walk, nothing skipped; 2: the original walk, compared inside the run:
// first a dry walk by the rules above (nothing called except the type questions, everything restored) lists every visit with the flags
// at its start, and looks into each branch the new walk would skip: a leaf that would act there, or a root stored there, is a fault.
// Then the original walks; its visits come through H_tree_* one by one and must be the same list. Kept type answers are asked again.
#include <string.h>
// the original functions (update, draw) of each game; only the game's own two exist in its build
void T_004cceb0(cpu_t *) __attribute__((weak)); void T_004cf370(cpu_t *) __attribute__((weak)); // eri
void T_00460b30(cpu_t *) __attribute__((weak)); void T_00462d50(cpu_t *) __attribute__((weak)); // mpla
void T_0045c970(cpu_t *) __attribute__((weak)); void T_0045e5e0(cpu_t *) __attribute__((weak)); // aa3
void T_00457120(cpu_t *) __attribute__((weak)); void T_00456dd0(cpu_t *) __attribute__((weak)); // ewv
void T_0045d1f0(cpu_t *) __attribute__((weak)); void T_0045f3e0(cpu_t *) __attribute__((weak)); // mplon
void T_00454900(cpu_t *) __attribute__((weak)); void T_004545b0(cpu_t *) __attribute__((weak)); // mpsf
void T_00499150(cpu_t *) __attribute__((weak)); void T_0049be20(cpu_t *) __attribute__((weak)); // aa1
void T_004ae730(cpu_t *) __attribute__((weak)); void T_004b0c00(cpu_t *) __attribute__((weak)); // aa2
void T_0044fc00(cpu_t *) __attribute__((weak)); void T_004509a0(cpu_t *) __attribute__((weak)); // mpi
void T_004bc6d0(cpu_t *) __attribute__((weak)); void T_004be660(cpu_t *) __attribute__((weak)); // mpny
void T_00456e80(cpu_t *) __attribute__((weak)); void T_00457cf0(cpu_t *) __attribute__((weak)); // mpveg
void T_00457be0(cpu_t *) __attribute__((weak)); void T_00457890(cpu_t *) __attribute__((weak)); // mpine
static void (*t_upd)(cpu_t *), (*t_drw)(cpu_t *);
static void t_find(void) { void (*const f[][2])(cpu_t *) = { { T_004cceb0, T_004cf370 }, { T_00460b30, T_00462d50 }, { T_0045c970, T_0045e5e0 }, { T_00457120, T_00456dd0 }, { T_0045d1f0, T_0045f3e0 }, { T_00454900, T_004545b0 }, { T_00499150, T_0049be20 }, { T_004ae730, T_004b0c00 }, { T_0044fc00, T_004509a0 }, { T_004bc6d0, T_004be660 }, { T_00456e80, T_00457cf0 }, { T_00457be0, T_00457890 } }; for (unsigned i = 0; i < sizeof f / sizeof f[0]; i++) if (f[i][0] && f[i][1]) { t_upd = f[i][0]; t_drw = f[i][1]; } }
typedef struct { u32 n, fl; } vis; typedef struct { u32 T; vis *v; int n, at, bad; } chk; static chk CH[8]; static int nch;
static u64 k_walk[2], k_vis[2], k_cut[2], k_act[2], k_bad[2], k_fault[2], k_moved[2], k_kind; // (update, draw)
static u32 flags(const vkind *K, u32 T) { return M8(T + (u32)K->fo) | (u32)M8(T + (u32)K->fo + 1) << 8 | (u32)(M32(T + (u32)K->so) != 0) << 16; }
static void dry(cpu_t *c, const vkind *K, u32 T, u32 n, chk *q, int cut);
static void dlist(cpu_t *c, const vkind *K, u32 T, u32 v, chk *q, int cut) { const int cnt = (s32)(M32(v + 4) - M32(v)) >> 2; for (int i = 0; i < cnt; i++) { const u32 k = M32(M32(v) + 4 * (u32)i); if (k) dry(c, K, T, k, q, cut); } }
static void dmethod(cpu_t *c, const vkind *K, u32 T, u32 n, u32 f, chk *q, int cut) { const int d = K->draw;
  if (f == K->all) { dmethod(c, K, T, n, M32(M32(T) + 0x10), q, cut); dlist(c, K, T, n + K->kids, q, cut); }
  else if (f == K->many) dlist(c, K, T, n + 0x38, q, cut);
  else if (f == K->first) { if (!M32(T + K->so)) { M32(T + K->so) = n; if (cut) k_fault[d]++; } dmethod(c, K, T, n, M32(M32(T) + 0x18), q, cut); }
  else if (f == K->leaf) { if (d ? M32(T + 4) && M8(T + 9) : M8(T + 0xc)) { k_act[d]++; if (cut) { if (k_fault[d]++ < 5) fprintf(stderr, "[tree] FAULT: %s acts in a skipped branch, object %x\n", d ? "draw" : "update", n); } } }
  else { k_fault[d]++; fprintf(stderr, "[tree] FAULT: unknown method %x\n", f); } }
static void dry(cpu_t *c, const vkind *K, u32 T, u32 n, chk *q, int cut) { const u32 a = T + (u32)K->fo; const int d = K->draw;
  if (q->n % 4096 == 0) q->v = realloc(q->v, sizeof(vis) * (size_t)(q->n + 4096)); q->v[q->n++] = (vis){ n, flags(K, T) };
  const u8 f0 = M8(a), fl = M8(n + 0xc); if (!(fl & 2)) M8(a) = 0; const u8 f1 = M8(a + 1); if (!(fl & 4)) M8(a + 1) = 0;
  if (fl & 1) { if (!M8(T + K->lo) && M32(T + K->so)) { if (!cut) k_cut[d]++; cut = 1; }
    const u32 m = kinds(c, n), fn = M32(M32(n) + 4); static const u32 ask[4] = { 5, 2, 15, 14 }; for (int i = 0; i < 4; i++) if (((call1(c, fn, n, ask[i]) & 255) != 0) != ((m >> i & 1) != 0) && k_kind++ < 5) fprintf(stderr, "[tree] FAULT: kept answer %u of %x differs, object %x\n", ask[i], fn, n);
    const u32 s = m & K5 ? 0xc : m & K2 ? 0x10 : m & K15 ? 0x14 : m & K14 ? 0x18 : 0; if (s) dmethod(c, K, T, n, M32(M32(T) + s), q, cut); }
  M8(a + 1) = f1; M8(a) = f0; }
static void compared(cpu_t *c, vkind k0, void (*orig)(cpu_t *)) { vkind *const K = &k0; const u32 T = c->ecx, n = M32(c->esp + 4); const int d = K->draw;
  for (int i = nch - 1; i >= 0; i--) if (CH[i].T == T) { chk *q = &CH[i]; const u32 f = flags(K, T); // (a visit inside a walk that is being compared)
      if (!q->bad && (q->at >= q->n || q->v[q->at].n != n || q->v[q->at].fl != f)) { q->bad = 1; if (k_bad[d]++ < 12) fprintf(stderr, "[tree] %s: visit %d of %d is object %x flags %x, expected %x %x\n", d ? "draw" : "update", q->at, q->n, n, f, q->at < q->n ? q->v[q->at].n : 0, q->at < q->n ? q->v[q->at].fl : 0); }
      q->at++; orig(c); return; }
  if (nch == 8) { orig(c); return; } chk *q = &CH[nch++]; q->T = T; q->n = q->at = q->bad = 0; const u32 v = M32(T), root = M32(T + (u32)K->so); const cpu_t was = *c;
  K->all = M32(v + 0xc); K->leaf = M32(v + 0x10); K->first = M32(v + 0x14); K->many = M32(v + 0x18); K->visit = M32(v + 0x1c); K->kids = kids(K->all); dry(c, K, T, n, q, 0); M32(T + (u32)K->so) = root; *c = was;
  q->at = 1; orig(c);
  if (q->bad || q->at != q->n) { chk r = { 0 }; const cpu_t now = *c; const u32 r1 = M32(T + (u32)K->so); const u64 a0 = k_act[d], c0 = k_cut[d]; M32(T + (u32)K->so) = root; dry(c, K, T, n, &r, 0); M32(T + (u32)K->so) = r1; *c = now; k_act[d] = a0; k_cut[d] = c0; // (did the update itself change the tree?)
    if (r.n != q->n || memcmp(r.v, q->v, sizeof(vis) * (size_t)r.n)) k_moved[d]++; else fprintf(stderr, "[tree] FAULT: another order although the tree did not change\n"), k_fault[d]++; free(r.v); }
  if (!q->bad && q->at != q->n) { k_bad[d]++; fprintf(stderr, "[tree] %s: %d visits, expected %d\n", d ? "draw" : "update", q->at, q->n); } k_walk[d]++; k_vis[d] += (u64)q->n; nch--;
  if (d && k_walk[1] % 300 == 0) for (int i = 0; i < 2; i++) fprintf(stderr, "[tree] CHECK %s: %llu walks, %llu visits, %llu leaves act, %llu branches skippable; walks that differ %llu (tree changed by the update itself: %llu), faults %llu, kept answers wrong %llu\n", i ? "draw" : "update", (unsigned long long)k_walk[i], (unsigned long long)k_vis[i], (unsigned long long)k_act[i], (unsigned long long)k_cut[i], (unsigned long long)k_bad[i], (unsigned long long)k_moved[i], (unsigned long long)k_fault[i], (unsigned long long)k_kind); }
static int mode(void) { static int o = -1; if (o < 0) { const char *e = getenv("POP_TREE"); t_find(); o = e && t_upd ? atoi(e) : 1; full = e && o == 1; if (!e) o = 1; } return o; }
#define CHECKED(K, T_) switch (mode()) { case 0: T_(c); return; case 2: compared(c, K, T_); return; }
#else
#define CHECKED(K, T_)
#endif
void H_tree_update(cpu_t *c) { const vkind K = { .fo = 0xc, .so = 8, .lo = 0xc }; CHECKED(K, t_upd) go(c, K); }
void H_tree_draw(cpu_t *c) { const vkind K = { .fo = 8, .so = 4, .lo = 9, .draw = 1 }; CHECKED(K, t_drw) go(c, K); }
