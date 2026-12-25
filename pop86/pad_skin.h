// pad_skin.h: the controller's prompts and the border around the selected button in a hidden-object game's own art (user 2026-12-24: the
// game's style, no see-through black box). Built once on the game thread by native/mpine/skin.c from the player's own files (nothing of
// a game is stored); which pictures: game_skin_art in native/<game>/art.c. Drawn by host_vita.c (PAD_SKIN_DRAW). Absent = pad.h's plain look.
#ifndef PAD_SKIN_H
#define PAD_SKIN_H
#include <stdint.h>
#include "side.h"
#define PS_X 25 /* the prompts' plate, in panel coordinates: under the zoom screen */
#define PS_Y (ZW_Y + ZW_H + 24)
#define PS_W (SIDE_W - PS_X - 11) /* (as wide as the zoom screen's frame) */
#define PS_H (SIDE_H_ - PS_Y - 8)
typedef struct { const char *tl, *tm, *tr, *l, *r, *bl, *bm, *br; // the game's dialog border: eight pieces
  int ox, oy, t, c, ch;    // its empty margin at the sides, at the top and bottom, the line's thickness, the corner's size, the corner's cut (0: square)
  int mirror;              // 1 = the top is the bottom upside down (the border's top carries a title bar)
  const char *bg; int bright, contrast, colour; // the plate's filling (repeated), in %, as in side_art
  int pscale, rscale;      // size of the line on the plate and around a button, in %
  int spacing;             // (not used since 12-25: letters are spaced by their visible width)
  int rbright;             // brightness of the button's border, in %
  uint32_t glow;           // 0xBBGGRR: the border pulses towards this colour (its own metal hardly shows on buttons of the same metal)
  const char *font; short cut[4], bgx, bgy, same_c; } skin_art; // same_c > 0: the button's border is made of l and tl only (turned and mirrored), for a game whose top and bottom carry a dark bar (mpla); its corner is same_c pixels. // bgx, bgy: where in bg the filling starts (a picture with a dark rim). cut: a game without the eight pieces names only tl, a whole box; the border is cut out of its part x, y, w, h (with ox, oy, c as above). font: a font strip of the engine: letters '!' to '~' side by side, parted by empty columns
extern const skin_art game_skin_art __attribute__((weak));
typedef struct { short x, y, w, l, r; } skin_glyph; // l..r: the letter's own columns inside w (the rest is its soft shadow)
typedef struct { uint32_t *plate; int e;       // PS_W x PS_H, and how far its line reaches in
  uint32_t *zoom; int zt;                      // the same border around the zoom screen's opening: ZW_W + 2 zt x ZW_H + 2 zt, open inside
  uint32_t *ring; int rs, rt, rc;              // rs x rs: corners rc, one stretch of side between them; line rt thick
  uint32_t *font; int fw, fh, gh, base, cap; skin_glyph g[127]; } skin_out; // (pictures: A8R8G8B8)
const skin_out *game_skin(void) __attribute__((weak)); // 0 until built
void game_skin_build(void *cpu) __attribute__((weak)); // game thread, once the game's files can be read
#endif
#ifdef PAD_SKIN_DRAW
#undef PAD_SKIN_DRAW
static vita2d_texture *ps_tex(const uint32_t *p, int w, int h) { vita2d_texture *t = vita2d_create_empty_texture_format((unsigned)w, (unsigned)h, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8); if (!t) return 0;
  u8 *q = vita2d_texture_get_datap(t); const u32 s = vita2d_texture_get_stride(t); for (int y = 0; y < h; y++) memcpy(q + (u32)y * s, p + y * w, (size_t)w * 4);
  vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); return t; }
static vita2d_texture *ps_plate, *ps_ring, *ps_zoom;
// the textures, once (render thread); the font takes the place of pad_api.h's
static const skin_out *ps_get(void) { static const skin_out *S; if (S || !game_skin) return S; const skin_out *s = game_skin(); if (!s) return 0;
  ps_plate = ps_tex(s->plate, PS_W, PS_H); ps_ring = ps_tex(s->ring, s->rs, s->rs); ps_zoom = ps_tex(s->zoom, ZW_W + 2 * s->zt, ZW_H + 2 * s->zt);
  if (s->font && !gf_tex && (gf_tex = ps_tex(s->font, s->fw, s->fh))) { gf_h = s->gh; gf_asc = s->base; gf_k = 12.5f / (float)s->cap; gf_space = (s->cap * 2 + 2) / 5;
    for (int i = 33; i < 127; i++) gf_g[i] = (gf_glyph){ s->g[i].x, s->g[i].y, s->g[i].w, (short)-s->g[i].l, (short)(s->g[i].r - s->g[i].w + (s->cap + 5) / 10), s->g[i].w > 0 }; } // (12-25) letters a tenth of a capital apart, shadows overlapping
  return S = s; }
// the border around x, y, w, h (screen): corners as they are, the sides repeated; pulse 0..1 moves it a little
#define PS_P(x, y, u, v, w, h) vita2d_draw_texture_tint_part_scale(ps_ring, x, y, u, v, w, h, 1, 1, tint)
static void ps_focus(const skin_out *S, float x, float y, float w, float h, float pulse) { if (!ps_ring) return; const float o = (float)S->rt - 2 + 2 * pulse, gk = 0.35f + 0.65f * pulse; u32 tint = 0xff000000u;
  for (int i = 0; i < 24; i += 8) tint |= (u32)(255 - gk * (float)(255 - (game_skin_art.glow >> i & 255))) << i; // (from nearly the art's own colour to the glow's)
  x -= o; y -= o; w += 2 * o; h += 2 * o;
  float c = (float)S->rc; if (c > w / 2) c = w / 2; if (c > h / 2) c = h / 2; const float m = (float)(S->rs - 2 * S->rc), R = (float)S->rs, RC = (float)S->rc, T = (float)S->rt;
  PS_P(x, y, 0, 0, c, c); PS_P(x + w - c, y, R - c, 0, c, c);
  PS_P(x, y + h - c, 0, R - c, c, c); PS_P(x + w - c, y + h - c, R - c, R - c, c, c);
  for (float p = c; p < w - c; p += m) { const float n = w - c - p < m ? w - c - p : m; PS_P(x + p, y, RC, 0, n, T); PS_P(x + p, y + h - T, RC, R - T, n, T); }
  for (float p = c; p < h - c; p += m) { const float n = h - c - p < m ? h - c - p : m; PS_P(x, y + p, 0, RC, T, n); PS_P(x + w - T, y + p, R - T, RC, T, n); } }
// a frame with cut or round corners: what lies outside its line gets the panel's own background, or the square picture under it would show there
static void ps_corners(const skin_out *S) { const uint32_t *pn = game_side_panel ? game_side_panel() : 0; if (!pn || !ps_zoom) return; const int W = ZW_W + 2 * S->zt, H = ZW_H + 2 * S->zt, R = game_skin_art.ch * game_skin_art.pscale / 100;
  u8 *q = vita2d_texture_get_datap(ps_zoom); const u32 st = vita2d_texture_get_stride(ps_zoom);
  for (int k = 0; k < 4; k++) for (int dy = 0; dy < R; dy++) for (int dx = 0; dx + dy < R; dx++) { const int x = k & 1 ? W - 1 - dx : dx, y = k & 2 ? H - 1 - dy : dy; u32 *o = (u32 *)(void *)(q + (u32)y * st) + x; const u32 a = *o >> 24; if (a >= 200) break; // (the line)
      const int ix = dx - S->zt, X = k & 1 ? ZW_PX + ZW_W + (ix < 0 ? -ix - 1 : ix) : ZW_PX - 1 - (ix < 0 ? -ix - 1 : ix), Y = ZW_Y - S->zt + y; if (ix < 0 || dy < S->zt || X < 0 || X >= SIDE_W || Y < 0 || Y >= SIDE_H_) continue; // (outside the opening the panel shows anyway)
      const u32 b = pn[Y * SIDE_W + X]; u32 v = 0xff000000u; for (int i = 0; i < 24; i += 8) v |= ((*o >> i & 255) * a + (b >> i & 255) * (255 - a)) / 255 << i; *o = v; } }
// the zoom screen's border (px: the panel's left edge on the screen); only where side_art names no frame of its own
static void ps_frame(const skin_out *S, float px) { if (ps_zoom && !(&game_side_art && game_side_art.frame)) { static int once; if (!once) { once = 1; ps_corners(S); } vita2d_draw_texture(ps_zoom, px + ZW_PX - (float)S->zt, ZW_Y - (float)S->zt); } }
static struct { float x, y, w, h; int btn; } ps_hit[8]; static volatile int ps_nhit; // where the prompts are on the screen, for touches (host_vita.c)
static int ps_at(float x, float y) { for (int i = 0; i < ps_nhit; i++) if (x >= ps_hit[i].x && x < ps_hit[i].x + ps_hit[i].w && y >= ps_hit[i].y && y < ps_hit[i].y + ps_hit[i].h) return ps_hit[i].btn; return 0; }
// the plate with every prompt (Cross on the selected button first): one text size, the largest at which all fit; long ones on two lines
// where the rows allow it; six in one column, more in two. px: the panel's left edge on the screen.
static void ps_prompts(const skin_out *S, const pad_view *v, float px) { pad_prompt P[PAD_NP + 1]; int n = 0;
  if (v->item[0]) { P[0].btn = PB_CROSS; snprintf(P[0].label, sizeof P[0].label, "%s", v->item); n = 1; }
  for (int i = 0; i < v->np; i++) if (!(v->item[0] && v->p[i].btn == PB_CROSS)) P[n++] = v->p[i];
  if (!n || !ps_plate) { ps_nhit = 0; return; } const float X = px + PS_X, Y = PS_Y; vita2d_draw_texture(ps_plate, X, Y);
  const int cols = n > 6 ? 2 : 1, rows = (n + cols - 1) / cols; const float in = (float)S->e + 5, GL = 24, GAP = 7, CG = 8, aw = ((float)PS_W - 2 * in - CG * (float)(cols - 1)) / (float)cols, ah = (float)PS_H - 2 * in;
  float rh = ah / (float)rows; if (rh > 36) rh = 36; const float avail = aw - GL - GAP; const int split = rh >= 29; float sc = 1.0f; char a1[24], a2[24];
  for (; sc > 0.5f; sc -= 0.02f) { int ok = 1; for (int i = 0; i < n && ok; i++) if (tx_w(sc, P[i].label) > avail) ok = split && sc * 26 <= rh && pd_split(P[i].label, a1, a2, 24) && tx_w(sc, a1) <= avail && tx_w(sc, a2) <= avail; if (ok) break; }
  float bw[2] = { 0, 0 }; for (int i = 0; i < n; i++) { float w = tx_w(sc, P[i].label); if (w > avail && split && pd_split(P[i].label, a1, a2, 24)) { w = tx_w(sc, a1); const float w2 = tx_w(sc, a2); if (w2 > w) w = w2; } w += GL + GAP; if (w > bw[i / rows]) bw[i / rows] = w; }
  const float top = Y + ((float)PS_H - rh * (float)rows) / 2;
  for (int i = 0; i < n && i < 8; i++) { ps_hit[i].x = X + in + (float)(i / rows) * (aw + CG); ps_hit[i].y = top + rh * (float)(i % rows); ps_hit[i].w = aw; ps_hit[i].h = rh; ps_hit[i].btn = P[i].btn == PB_STICK || P[i].btn == PB_DPAD || P[i].btn == PB_CROSS ? 0 : P[i].btn; } ps_nhit = n < 8 ? n : 8;
  for (int i = 0; i < n; i++) { const int k = i / rows; const float x = X + in + (float)k * (aw + CG) + (aw - bw[k]) / 2, yc = top + rh * ((float)(i % rows) + 0.5f), tx = x + GL + GAP; pd_glyph(P[i].btn, x + GL / 2, yc);
    if (tx_w(sc, P[i].label) > avail && split && pd_split(P[i].label, a1, a2, 24)) { tx_draw(tx, yc - 1.5f * sc, 0xffffffffu, sc, a1); tx_draw(tx, yc + 13.5f * sc, 0xffffffffu, sc, a2); } else tx_draw(tx, yc + 6.25f * sc, 0xffffffffu, sc, P[i].label); } }
#endif
