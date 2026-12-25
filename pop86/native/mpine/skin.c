// native/mpine/skin.c: builds the prompts' plate, the selected button's border and the font for pad_skin.h, once, from the player's own
// game files (gf.c's gf_picture; the names come from game_skin_art in native/<game>/art.c). SKIN_TEST (PC): the caller brings gf_picture.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../../pad_skin.h"
uint8_t *gf_picture(void *c, const char *name, int *w, int *h);
typedef struct { uint8_t *p; int w, h; } im;
static skin_out O; static const skin_out *volatile done_; const skin_out *game_skin(void) { return done_; }
static im load(void *c, const char *n) { im i = { 0, 0, 0 }; if (n) { i.p = gf_picture(c, n, &i.w, &i.h); if (!i.p) fprintf(stderr, "[skin] %s: not found\n", n); } return i; }
static im make(int w, int h) { im i = { calloc((size_t)w * (size_t)h, 4), w, h }; return i; }
static void copy(im *d, int dx, int dy, const im *s, int sx, int sy, int w, int h) { for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (dx + x >= 0 && dy + y >= 0 && dx + x < d->w && dy + y < d->h && sx + x >= 0 && sy + y >= 0 && sx + x < s->w && sy + y < s->h)
  memcpy(d->p + 4 * ((dy + y) * d->w + dx + x), s->p + 4 * ((sy + y) * s->w + sx + x), 4); }
static void flip(im *i) { for (int y = 0; y < i->h / 2; y++) for (int x = 0; x < 4 * i->w; x++) { uint8_t *a = i->p + y * 4 * i->w + x, *b = i->p + (i->h - 1 - y) * 4 * i->w + x, t = *a; *a = *b; *b = t; } }
// area average to w x h, colours weighted by alpha; out as A8R8G8B8
static uint32_t *shrink(const im *s, int w, int h) { uint32_t *o = malloc((size_t)w * (size_t)h * 4); if (!o) return 0; const float fx = (float)s->w / (float)w, fy = (float)s->h / (float)h;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float r = 0, g = 0, b = 0, a = 0, ws = 0; const float x0 = (float)x * fx, x1 = x0 + fx, y0 = (float)y * fy, y1 = y0 + fy;
    for (int j = (int)y0; (float)j < y1 && j < s->h; j++) for (int i = (int)x0; (float)i < x1 && i < s->w; i++) { const float wt = (fminf((float)(i + 1), x1) - fmaxf((float)i, x0)) * (fminf((float)(j + 1), y1) - fmaxf((float)j, y0)); if (wt <= 0) continue;
      const uint8_t *q = s->p + 4 * (j * s->w + i); const float k = wt * (float)q[3]; r += k * (float)q[0]; g += k * (float)q[1]; b += k * (float)q[2]; a += k; ws += wt; }
    o[y * w + x] = a <= 0 ? 0 : (uint32_t)(a / ws + 0.5f) << 24 | (uint32_t)(r / a + 0.5f) << 16 | (uint32_t)(g / a + 0.5f) << 8 | (uint32_t)(b / a + 0.5f); }
  return o; }
// the border w x h with its empty margin cut off: corners c, sides repeated; only the line itself (thickness t, corner cut ch) unless all
static im border(const skin_art *A, const im *p, int w, int h, int c) { im o = make(w, h); if (!o.p) return o; const int ox = A->ox, oy = A->oy, t = A->t;
  const im *tl = &p[0], *tm = &p[1], *tr = &p[2], *l = &p[3], *r = &p[4], *bl = &p[5], *bm = &p[6], *br = &p[7];
  for (int x = c; x < w - c; x += tm->w) { const int n = w - c - x < tm->w ? w - c - x : tm->w; copy(&o, x, 0, tm, 0, oy, n, c); copy(&o, x, h - c, bm, 0, bm->h - oy - c, n, c); }
  for (int y = c; y < h - c; y += l->h) { const int n = h - c - y < l->h ? h - c - y : l->h; copy(&o, 0, y, l, ox, 0, c, n); copy(&o, w - c, y, r, r->w - ox - c, 0, c, n); }
  copy(&o, 0, 0, tl, ox, oy, c, c); copy(&o, w - c, 0, tr, tr->w - ox - c, oy, c, c); copy(&o, 0, h - c, bl, ox, bl->h - oy - c, c, c); copy(&o, w - c, h - c, br, br->w - ox - c, br->h - oy - c, c, c);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const int dx = x < w - 1 - x ? x : w - 1 - x, dy = y < h - 1 - y ? y : h - 1 - y; if (dx >= t && dy >= t && dx + dy >= A->ch) o.p[4 * (y * w + x) + 3] = 0; }
  return o; }
// one whole box instead of eight pieces: its corners, and of each side its middle line, 8 times (longer stretches showed seams: the light changes along a side)
static int pieces(const skin_art *A, im s, im *p) { if (!s.p) return 0; const int X = A->cut[0], Y = A->cut[1], w = A->cut[2], h = A->cut[3], a = A->ox + A->c, b = A->oy + A->c;
  if (X < 0 || Y < 0 || X + w > s.w || Y + h > s.h || w <= 2 * a || h <= 2 * b) { fprintf(stderr, "[skin] %s: the part to cut does not fit in %dx%d\n", A->tl, s.w, s.h); free(s.p); return 0; }
  const int q[8][4] = { { 0, 0, a, b }, { w / 2, 0, 1, b }, { w - a, 0, a, b }, { 0, h / 2, a, 1 }, { w - a, h / 2, a, 1 }, { 0, h - b, a, b }, { w / 2, h - b, 1, b }, { w - a, h - b, a, b } }; int ok = 1;
  for (int i = 0; i < 8; i++) { const int W = q[i][2] == 1 ? 8 : q[i][2], H = q[i][3] == 1 ? 8 : q[i][3]; p[i] = make(W, H); if (!p[i].p) { ok = 0; continue; }
    for (int j = 0; j < (W == q[i][2] && H == q[i][3] ? 1 : 8); j++) copy(&p[i], q[i][2] == 1 ? j : 0, q[i][3] == 1 ? j : 0, &s, X + q[i][0], Y + q[i][1], q[i][2], q[i][3]); } free(s.p); return ok; }
// the button's border from the left line and the top left corner only: turned for the top, mirrored for the other sides (same_c)
static int same(const skin_art *A, const im *tl, const im *l, im *p) { if (!tl->p) return 0; const int H = tl->h; int ok = 1; if (l->w < tl->w) return 0;
  p[0] = make(tl->w, H); p[1] = make(l->h, H); p[2] = make(tl->w, H); p[3] = make(l->w, l->h); p[4] = make(l->w, l->h); p[5] = make(tl->w, H); p[6] = make(l->h, H); p[7] = make(tl->w, H); for (int i = 0; i < 8; i++) if (!p[i].p) ok = 0;
  if (!ok) return 0; copy(&p[0], 0, 0, tl, 0, 0, tl->w, H); copy(&p[3], 0, 0, l, 0, 0, l->w, l->h);
  for (int y = 0; y < H; y++) for (int x = 0; x < l->h; x++) copy(&p[1], x, y, l, A->ox + y - A->oy, x, 1, 1); // (the line's outer edge at row oy)
  for (int y = 0; y < H; y++) for (int x = 0; x < tl->w; x++) { copy(&p[2], tl->w - 1 - x, y, tl, x, y, 1, 1); copy(&p[5], x, H - 1 - y, tl, x, y, 1, 1); copy(&p[7], tl->w - 1 - x, H - 1 - y, tl, x, y, 1, 1); }
  for (int y = 0; y < H; y++) copy(&p[6], 0, H - 1 - y, &p[1], 0, y, l->h, 1);
  for (int x = 0; x < l->w; x++) copy(&p[4], l->w - 1 - x, 0, l, x, 0, 1, l->h); return 1; }
static int clamp(float v) { return v < 0 ? 0 : v > 255 ? 255 : (int)v; }
static void font(void *c, const char *name) { im s = load(c, name); if (!s.p) return; int x0[95], w[95], n = 0, in = 0, mw = 0;
  for (int x = 0; x < s.w && n < 94; x++) { int on = 0; for (int y = 0; y < s.h && !on; y++) on = s.p[4 * (y * s.w + x) + 3] > 4; // (the engine's own rule, aa1 498190)
    if (on && !in) { x0[n] = x; in = 1; } else if (!on && in) { w[n] = x - x0[n]; if (w[n] > mw) mw = w[n]; n++; in = 0; } }
  if (n < 94 || mw > 200) { fprintf(stderr, "[skin] %s: %d letters, system font\n", name, n); free(s.p); return; }
  int cx = 1, rows = 1; for (int i = 0; i < 94; i++) { if (cx + w[i] + 2 > 512) { cx = 1; rows++; } O.g[33 + i] = (skin_glyph){ (short)cx, (short)((rows - 1) * (s.h + 2) + 1), (short)w[i], 0, (short)w[i] }; cx += w[i] + 2;
    int l = -1, r = 0; for (int x = 0; x < w[i]; x++) for (int y = 0; y < s.h; y++) { const uint8_t *q = s.p + 4 * (y * s.w + x0[i] + x); if (q[3] > 128 && q[0] + q[1] + q[2] > 200) { if (l < 0) l = x; r = x + 1; break; } }
    if (l >= 0) { O.g[33 + i].l = (short)l; O.g[33 + i].r = (short)r; } }
  im a = make(512, rows * (s.h + 2)); if (a.p) { for (int i = 0; i < 94; i++) copy(&a, O.g[33 + i].x, O.g[33 + i].y, &s, x0[i], 0, w[i], s.h);
    const int H = 'H' - 33; int t = -1, b = 0; for (int y = 0; y < s.h; y++) for (int x = x0[H]; x < x0[H] + w[H]; x++) { const uint8_t *q = s.p + 4 * (y * s.w + x); if (q[3] > 128 && q[0] + q[1] + q[2] > 200) { if (t < 0) t = y; b = y + 1; } }
    if (t >= 0 && b > t) { O.font = shrink(&a, a.w, a.h); O.fw = a.w; O.fh = a.h; O.gh = s.h; O.base = b; O.cap = b - t; } }
  free(a.p); free(s.p); }
void game_skin_build(void *cpu) { if (done_ || !&game_skin_art) return; const skin_art *A = &game_skin_art; const char *N[8] = { A->tl, A->tm, A->tr, A->l, A->r, A->bl, A->bm, A->br }; im p[8] = { { 0, 0, 0 } }; int ok = 1;
  const int one = A->tl && !A->tm && A->cut[2] > 0; if (one) ok = pieces(A, load(cpu, A->tl), p);
  for (int i = 0; i < 8 && !one; i++) { p[i] = load(cpu, N[A->mirror && i < 3 ? i + 5 : i]); if (!p[i].p) ok = 0; else if (A->mirror && i < 3) flip(&p[i]); }
  im bg = load(cpu, A->bg); const int c = A->c;
  if (ok) { const float k = (float)A->pscale / 100; const int W = (int)((float)PS_W / k + 0.5f), H = (int)((float)PS_H / k + 0.5f); im b = border(A, p, W, H, c); // the plate: at the border's own size, then shrunk
    if (b.p) { double av = 0; if (bg.p) { for (int i = 0; i < bg.w * bg.h; i++) av += 0.3 * bg.p[4 * i] + 0.59 * bg.p[4 * i + 1] + 0.11 * bg.p[4 * i + 2]; av /= bg.w * bg.h; }
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const int dx = x < W - 1 - x ? x : W - 1 - x, dy = y < H - 1 - y ? y : H - 1 - y; uint8_t *q = b.p + 4 * (y * W + x);
        if (dx < A->t / 2 || dy < A->t / 2 || dx + dy < A->ch - A->t / 2) continue; float f[3] = { 40, 40, 40 }; // (the filling starts under the middle of the line)
        if (bg.p) { const uint8_t *s = bg.p + 4 * ((y + A->bgy) % bg.h * bg.w + (x + A->bgx) % bg.w); const float L = 0.3f * s[0] + 0.59f * s[1] + 0.11f * s[2]; for (int i = 0; i < 3; i++) f[i] = ((float)av + (L - (float)av) * (float)A->contrast / 100 + ((float)s[i] - L) * (float)A->colour / 100) * (float)A->bright / 100; }
        const float al = (float)q[3] / 255; for (int i = 0; i < 3; i++) q[i] = (uint8_t)clamp((float)q[i] * al + f[i] * (1 - al)); q[3] = 255; }
      O.plate = shrink(&b, PS_W, PS_H); O.e = (int)((float)A->t * k + 0.99f); free(b.p); }
    O.zt = O.e; { const int zw = ZW_W + 2 * O.zt, zh = ZW_H + 2 * O.zt; im z = border(A, p, (int)((float)zw / k + 0.5f), (int)((float)zh / k + 0.5f), c); if (z.p) O.zoom = shrink(&z, zw, zh); free(z.p); }
    const float rk = (float)A->rscale / 100; const int m = p[1].w > p[3].h ? p[1].w : p[3].h, rc = A->same_c > 0 ? A->same_c : c, S = 2 * rc + m; skin_art B = *A; im sp[8] = { { 0, 0, 0 } }; if (A->same_c > 0) { B.c = rc; B.ch = 0; im tl = load(cpu, A->tl); int y = 0; const int cx = B.ox + rc; if (tl.p && cx < tl.w) while (y < tl.h / 2 && tl.p[4 * (y * tl.w + cx) + 3] < 250) y++; B.oy = y; if (!same(&B, &tl, &p[3], sp)) ok = 0; free(tl.p); } // the button's border: corners and one stretch of side
    im r = { 0, 0, 0 }; if (ok) r = border(&B, A->same_c > 0 ? sp : p, S, S, rc); for (int i = 0; i < 8; i++) free(sp[i].p);
    if (r.p) { for (int i = 0; i < 4 * S * S; i++) if (i % 4 != 3) r.p[i] = (uint8_t)clamp((float)r.p[i] * (float)A->rbright / 100);
      O.rc = (int)((float)rc * rk + 0.5f); O.rs = 2 * O.rc + (int)((float)m * rk + 0.5f); O.rt = (int)((float)A->t * rk + 0.99f); O.ring = shrink(&r, O.rs, O.rs); free(r.p); } }
  for (int i = 0; i < 8; i++) free(p[i].p); free(bg.p); if (A->font) font(cpu, A->font);
  if (O.plate && O.ring && O.zoom) { __sync_synchronize(); done_ = &O; fprintf(stderr, "[skin] built: font %s\n", O.font ? "from the game" : "system"); } else fprintf(stderr, "[skin] not built, plain look\n"); }
