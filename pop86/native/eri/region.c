// native/eri/region.c: the engine's lists of changed areas (every gf game).
// Each picture the engine notes what has changed (a letter, a sparkle, a tile: its old and its new place) as rectangles that do not overlap:
// a new one is cut out of the others, so thirty sparkles become a hundred slivers. Then every object of the screen is tested against, and drawn
// once for, each of them: opening a jigsaw made 3500 draws and 750 ms in one picture on the Vita, the painting itself 30 ms.
// Here a new area takes in what it touches (one rectangle around both) and at most RG_MAX are kept, the two that waste least joined. More is
// painted than changed, which is cheap (three cores, what is hidden is left out); the picture is the same, as everything inside an area is redrawn from the back to the front.
// They still never overlap: something half transparent would be drawn twice there.
// region: +0xc first rectangle, +0x10 end, +0x14 end of its memory (x, y, w, h: 16 bytes each). region += rectangle: ecx = region, the rectangle by value, ret 0x10.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common.h"
#define ORIG(X) X(004a2bb0) X(004b8210) X(004e70a0) X(004d6ad0) X(00493480) X(004e5c60) X(004ecbd0) X(004c61f0) X(004cae40) X(004de680) X(004f0fc0) X(004e0eb0) X(004eb0d0) X(00506350) X(004efb50) X(004fdf00) X(004e5a10)
#define X(a) void T_##a(cpu_t *) __attribute__((weak));
ORIG(X)
#undef X
enum { RG_MAX = 6 }; typedef struct { int x, y, w, h; } rc;
static void (*orig)(cpu_t *); static int inside, mode = 1;
static void find(void) {
#define X(a) if (T_##a) orig = T_##a;
  ORIG(X)
#undef X
#ifndef __vita__
  const char *e = getenv("POP_REGION"); if (e) mode = atoi(e); // (0: the original; 2: compared)
#endif
}
static inline int cut(const rc *a, const rc *b) { return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h; }
static inline rc join(const rc *a, const rc *b) { rc r; r.x = a->x < b->x ? a->x : b->x; r.y = a->y < b->y ? a->y : b->y; const int x = a->x + a->w > b->x + b->w ? a->x + a->w : b->x + b->w, y = a->y + a->h > b->y + b->h ? a->y + a->h : b->y + b->h; r.w = x - r.x; r.h = y - r.y; return r; }
static inline int area(const rc *a) { return a->w * a->h; }
// adds r to the n rectangles of L (none overlap, before and after); the new count
static int add(rc *L, int n, rc r) { for (int i = 0; i < n;) if (cut(&L[i], &r)) { r = join(&L[i], &r); L[i] = L[--n]; i = 0; } else i++; L[n++] = r; return n; }
static int tidy(rc *L, int n) { while (n > RG_MAX) { int a = 0, b = 1; long long best = 1ll << 60; for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++) { const rc j = join(&L[i], &L[k]); const long long w = (long long)area(&j) - area(&L[i]) - area(&L[k]); if (w < best) best = w, a = i, b = k; }
    const rc j = join(&L[a], &L[b]); L[b] = L[--n]; L[a] = L[--n]; n = add(L, n, j); } return n; }
static void original(cpu_t *c) { inside++; orig(c); inside--; } // (it calls itself through other list functions: those calls must stay exact)
void H_region_add(cpu_t *c) { static int init; if (!init) { init = 1; find(); if (!orig) { fprintf(stderr, "[region] STOP: no original function\n"); abort(); } }
  const u32 R = c->ecx, sp = c->esp; rc r = { (s32)M32(sp + 4), (s32)M32(sp + 8), (s32)M32(sp + 12), (s32)M32(sp + 16) };
  if (inside || !mode || r.w <= 0 || r.h <= 0 || r.w > 16384 || r.h > 16384) { original(c); return; }
  const u32 b = M32(R + 0xc), e = M32(R + 0x10), m = M32(R + 0x14); const int n = b ? (int)(e - b) / 16 : 0, room = b ? (int)(m - b) / 16 : 0; if (n > 60 || n < 0) { original(c); return; }
  rc L[64]; if (n) memcpy(L, G + b, 16 * (size_t)n);
  for (int i = 0; i < n; i++) if (r.x >= L[i].x && r.y >= L[i].y && r.x + r.w <= L[i].x + L[i].w && r.y + r.h <= L[i].y + L[i].h) { c->esp = sp + 20; return; }
  const int k = tidy(L, add(L, n, r)); if (k > room) { original(c); return; } // (its memory has to grow: the original does that)
#ifndef __vita__
  if (mode == 2) { static u64 calls, bad; static u8 M[1100][1400]; memset(M, 0, sizeof M); rc Q[64]; if (n) memcpy(Q, G + b, 16 * (size_t)n); Q[n] = r; calls++; int f = 0; // every old pixel and the new ones covered, none twice
    for (int i = 0; i < k; i++) for (int y = L[i].y; y < L[i].y + L[i].h; y++) for (int x = L[i].x; x < L[i].x + L[i].w; x++) if (x >= -100 && y >= -100 && x < 1300 && y < 1000 && M[y + 100][x + 100]++) f |= 1;
    for (int i = 0; i <= n; i++) for (int y = Q[i].y; y < Q[i].y + Q[i].h; y++) for (int x = Q[i].x; x < Q[i].x + Q[i].w; x++) if (x >= -100 && y >= -100 && x < 1300 && y < 1000 && !M[y + 100][x + 100]) f |= 2;
    if (f && bad++ < 5) fprintf(stderr, "[region] FAULT %d: %d + 1 -> %d\n", f, n, k); if (calls % 2000 == 0) fprintf(stderr, "[region] CHECK: %llu areas added, %llu faults\n", (unsigned long long)calls, (unsigned long long)bad); }
#endif
  if (k) memcpy(G + b, L, 16 * (size_t)k); M32(R + 0x10) = b + 16 * (u32)k; c->esp = sp + 20; }
