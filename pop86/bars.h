// bars.h: artwork for the Vita's side bars (2026-12-23; the game's 4:3 picture is 728x544 in the middle of 960x544: two bars of 116).
// Each bar shows the game's own picture continued past its edge: the topmost textured quad of the frame that covers the full height
// at that edge (the menu background, the level map on the left, the HUD's wooden border on the right) is sampled in a strip next to
// the edge, mirrored outward, blurred and darkened (darker toward the screen's edge). Built only when that quad changes (texture,
// version, place), into BAR_W x BAR_H pixels that the GPU stretches over the bar with linear filtering; frames without such a quad
// keep the last bars. Pixels in the game's own byte order (B, G, R, A in memory). Shared by host_vita.c (the bars) and host_sdl.c (a
// 960x544 preview with POP_BARS=1, written next to the test screenshots). Off on the Vita: nobars.txt.
#ifndef BARS_H
#define BARS_H
#define BAR_W 32
#define BAR_H 136
typedef struct { u64 key; int ok; u32 px[BAR_W * BAR_H]; } bar_img;
static float bar_acc[BAR_H][BAR_W][3], bar_tmp[BAR_H][BAR_W][3]; // (the sampled strip, then the blur's scratch)
static u64 bar_mix(u64 h, u64 v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); return h; }
// the sampled strip (bar_acc, B G R) blurred and darkened into b->px
static void bar_finish(bar_img *b, int side) {
  // blur: box radius 2 across, radius 3 down, three times (clamped at the borders)
  for (int pass = 0; pass < 3; pass++) {
    for (int v = 0; v < BAR_H; v++) for (int u = 0; u < BAR_W; u++) for (int c = 0; c < 3; c++) { float s = 0; for (int k = -2; k <= 2; k++) { int x = u + k; x = x < 0 ? 0 : x >= BAR_W ? BAR_W - 1 : x; s += bar_acc[v][x][c]; } bar_tmp[v][u][c] = s / 5; }
    for (int v = 0; v < BAR_H; v++) for (int u = 0; u < BAR_W; u++) for (int c = 0; c < 3; c++) { float s = 0; for (int k = -3; k <= 3; k++) { int y = v + k; y = y < 0 ? 0 : y >= BAR_H ? BAR_H - 1 : y; s += bar_tmp[y][u][c]; } bar_acc[v][u][c] = s / 7; } }
  for (int v = 0; v < BAR_H; v++) for (int u = 0; u < BAR_W; u++) {
    float d = (side == 0 ? (float)(BAR_W - 1 - u) : (float)u) / (BAR_W - 1), k = 0.62f - 0.30f * d; // darker toward the screen's edge
    u32 o = 0xff000000u; for (int c = 0; c < 3; c++) { float x = bar_acc[v][u][c] * k; o |= (u32)(x > 255 ? 255 : x) << (8 * c); } b->px[v * BAR_W + u] = o; }
}
// side 0 = left, 1 = right; bw = the bar's width in game pixels. Returns 1 when the picture changed.
static int bar_build(bar_img *b, const hg_quad *q, int n, const hg_tex *t, int nt, u32 gw, u32 gh, int side, float bw) {
  int best = -1; float fgw = (float)gw, fgh = (float)gh;
  for (int k = 0; k < n; k++) { const hg_quad *z = &q[k]; if (z->tex >= nt || !t[z->tex].w || !t[z->tex].bits) continue;
    if (z->h < fgh * 0.95f || z->y > fgh * 0.03f || z->w < 24.0f || !z->sw || !z->sh) continue;
    if (side == 0 ? z->x > 0.5f : z->x + z->w < fgw - 0.5f) continue;
    if (z->mode && z->mul[3] < 200) continue; // (faint overlays: not artwork)
    best = k; }
  if (best < 0) return 0;
  const hg_quad *z = &q[best]; const hg_tex *ht = &t[z->tex];
  u64 key = bar_mix(bar_mix(bar_mix(bar_mix(ht->bits, ht->ver), ((u64)z->sx << 48) | ((u64)z->sy << 32) | ((u64)z->sw << 16) | z->sh), (u64)z->fl << 32 | side),
                    ((u64)(s32)(z->x * 4) << 32) | (u32)(s32)(z->w * 4)) ^ (u64)z->tex << 40;
  if (b->ok && b->key == key) return 0;
  float strip = bw * 0.6f < z->w * 0.3f ? bw * 0.6f : z->w * 0.3f, /* (a strip next to the edge, stretched: colours, not shapes) */ edge = side == 0 ? (z->x > 0 ? z->x : 0) : (z->x + z->w < fgw ? z->x + z->w : fgw);
  for (int v = 0; v < BAR_H; v++) for (int u = 0; u < BAR_W; u++) {
    float s[3] = { 0, 0, 0 };
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { // 4x4 samples per output pixel
      float d = ((side == 0 ? (float)(BAR_W - 1 - u) : (float)u) + (i + 0.5f) / 4) / BAR_W * strip; // distance from the picture's edge
      float gx = side == 0 ? edge + d : edge - d, gy = ((float)v + (j + 0.5f) / 4) / BAR_H * fgh;
      float fu = (gx - z->x) / z->w, fv = (gy - z->y) / z->h; if (fu < 0) fu = 0; if (fu > 0.9999f) fu = 0.9999f; if (fv < 0) fv = 0; if (fv > 0.9999f) fv = 0.9999f;
      if (z->fl & 1) fu = 0.9999f - fu; if (z->fl & 2) fv = 0.9999f - fv;
      u32 tx = z->sx + (u32)(fu * z->sw), ty = z->sy + (u32)(fv * z->sh); if (tx >= ht->w) tx = ht->w - 1; if (ty >= ht->h) ty = ht->h - 1;
      const u8 *p = G + ht->bits + ((size_t)ty * ht->pitch + tx) * 4; s[0] += p[0]; s[1] += p[1]; s[2] += p[2]; }
    for (int c = 0; c < 3; c++) bar_acc[v][u][c] = s[c] / 16; }
  bar_finish(b, side); b->key = key; b->ok = 1; return 1;
}
// A game whose picture is one software surface (2026-12-24, Chuzzle Deluxe: game_frame_bars() = 1): the frame's own strip next to each
// edge (16-bit 565 or 32-bit XRGB), 2x2 samples per bar pixel, then the same blur and darkening. The frame's outermost 2 columns and
// rows are skipped (Chuzzle's software filler leaves a black 1-px frame). Returns 1 when the picture changed (key = the strip's hash).
// xoff: p holds the frame's columns from xoff on (a copy of just the strip: bar_strip_cols() columns from the edge).
#define BAR_PX_STRIP 0.35f // (a narrower strip than the quads' 0.6: a software picture has the game's pieces near its edges, e.g. Chuzzle's last board column)
static int bar_strip_cols(u32 w, float bw) { float strip = bw * BAR_PX_STRIP < (float)w * 0.3f ? bw * BAR_PX_STRIP : (float)w * 0.3f; return (int)strip + 5; }
// Integer version (2026-12-24: the float one took 23-37 ms a rebuild on the Vita's render thread, core 1, up to 4 times a second): the
// same sample places (tables per call), sums of 4 samples, the same three box blurs (5 across, 7 down, clamped; / 5 and / 7 as
// multiply-shift) and darkening (k in 1/256). Pixels may differ from the float one by a step of rounding (visual only).
static u16 bar_ia[BAR_H][BAR_W][3], bar_it[BAR_H][BAR_W][3];
static void bar_finish_i(bar_img *b, int side) {
  // sliding sums over a row / column padded with its end values (= the clamped taps; the same integer sums as tap by tap, which took
  // ~20 ms for the two bars on the Vita)
  for (int pass = 0; pass < 3; pass++) {
    for (int v = 0; v < BAR_H; v++) for (int c = 0; c < 3; c++) { u32 e[BAR_W + 4]; for (int x = 0; x < BAR_W + 4; x++) { int i = x - 2; i = i < 0 ? 0 : i >= BAR_W ? BAR_W - 1 : i; e[x] = bar_ia[v][i][c]; }
      u32 s = e[0] + e[1] + e[2] + e[3] + e[4]; for (int u = 0; u < BAR_W; u++) { bar_it[v][u][c] = (u16)((s * 13108u) >> 16); if (u + 1 < BAR_W) s += e[u + 5] - e[u]; } }
    for (int u = 0; u < BAR_W; u++) for (int c = 0; c < 3; c++) { u32 e[BAR_H + 6]; for (int y = 0; y < BAR_H + 6; y++) { int i = y - 3; i = i < 0 ? 0 : i >= BAR_H ? BAR_H - 1 : i; e[y] = bar_it[i][u][c]; }
      u32 s = 0; for (int y = 0; y < 7; y++) s += e[y]; for (int v = 0; v < BAR_H; v++) { bar_ia[v][u][c] = (u16)((s * 9363u) >> 16); if (v + 1 < BAR_H) s += e[v + 7] - e[v]; } } }
  for (int u = 0; u < BAR_W; u++) { const float d = (side == 0 ? (float)(BAR_W - 1 - u) : (float)u) / (BAR_W - 1); const u32 k = (u32)((0.62f - 0.30f * d) * 256.0f + 0.5f);
    for (int v = 0; v < BAR_H; v++) { u32 o = 0xff000000u; for (int c = 0; c < 3; c++) { u32 x = (bar_ia[v][u][c] * k) >> 10; o |= (x > 255 ? 255 : x) << (8 * c); } b->px[v * BAR_W + u] = o; } } // (sums of 4: >> 2, k: >> 8)
}
static int bar_build_px(bar_img *b, const u8 *p, u32 w, u32 h, u32 pitch, u32 bpp, int side, float bw, int xoff) {
  if (w < 64 || h < 64 || (bpp != 16 && bpp != 32)) return 0;
  const float fw = (float)w, strip = bw * BAR_PX_STRIP < fw * 0.3f ? bw * BAR_PX_STRIP : fw * 0.3f, edge = side == 0 ? 2.0f : fw - 3.0f, fh = (float)(h - 4);
  int gxs[BAR_W][2], gys[BAR_H][2]; // (the sample places, as the float version computed them)
  for (int u = 0; u < BAR_W; u++) for (int i = 0; i < 2; i++) { float d = ((side == 0 ? (float)(BAR_W - 1 - u) : (float)u) + (i + 0.5f) / 2) / BAR_W * strip;
    int gx = (int)(side == 0 ? edge + d : edge - d); if (gx < 0) gx = 0; if (gx >= (int)w) gx = (int)w - 1; gx -= xoff; if (gx < 0) gx = 0; gxs[u][i] = gx; }
  for (int v = 0; v < BAR_H; v++) for (int j = 0; j < 2; j++) { int gy = 2 + (int)(((float)v + (j + 0.5f) / 2) / BAR_H * fh); if (gy >= (int)h) gy = (int)h - 1; gys[v][j] = gy; }
  u64 key = 0x51ab ^ (u64)side;
  for (int v = 0; v < BAR_H; v++) { const u8 *r0 = p + (size_t)gys[v][0] * pitch, *r1 = p + (size_t)gys[v][1] * pitch;
    for (int u = 0; u < BAR_W; u++) { u32 s0 = 0, s1 = 0, s2 = 0;
      for (int j = 0; j < 2; j++) { const u8 *q = j ? r1 : r0; for (int i = 0; i < 2; i++) { const int gx = gxs[u][i];
        if (bpp == 16) { const u32 c = (u32)q[2 * gx] | (u32)q[2 * gx + 1] << 8; s0 += (c & 31) * 255 / 31; s1 += (c >> 5 & 63) * 255 / 63; s2 += (c >> 11) * 255 / 31; }
        else { const u8 *z = q + 4 * gx; s0 += z[0]; s1 += z[1]; s2 += z[2]; } } }
      key = bar_mix(key, (u64)s0 | (u64)s1 << 20 | (u64)s2 << 40); bar_ia[v][u][0] = (u16)s0; bar_ia[v][u][1] = (u16)s1; bar_ia[v][u][2] = (u16)s2; } }
  if (b->ok && b->key == key) return 0;
  bar_finish_i(b, side); b->key = key; b->ok = 1; return 1;
}
#endif
