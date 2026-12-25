// fpsbox.h: the frame-rate box (2026-12-24, Chuzzle first; port/POLISH_FEATURES.md 1). Hold SELECT ~0.7 s: a small box over the game
// offers 30 or 60 frames a second; up / down chooses, Cross keeps it (saved as GAME_DIR/fps.txt), Circle closes it unchanged. While
// it is open (and until every button is let go after it) the game gets no buttons and no touches.
// Only for games that ask for it: game_fps_menu() (weak, native/<game>/) = the frame rate now (30 / 60); game_fps_set(fps) applies a choice.
// host_fps_choice() (host.h): the saved choice, 0 = none yet (the game's own default). Included by host_vita.c after the prompt drawing.
#ifndef FPSBOX_H
#define FPSBOX_H
int game_fps_menu(void) __attribute__((weak)); void game_fps_set(int fps) __attribute__((weak));
static volatile int fb_open; static int fb_sel; static u64 fb_t0; static u32 fb_old; // fb_open: 0 closed, 1 open, 2 closed and waiting for every button to be let go
int host_fps_choice(void) { static int v = -1; if (v < 0) { v = 0; FILE *f = fopen(GAME_DIR "/fps.txt", "r"); if (f) { if (fscanf(f, "%d", &v) != 1 || (v != 30 && v != 60)) v = 0; fclose(f); } } return v; }
static void fb_save(int fps) { FILE *f = fopen(GAME_DIR "/fps.txt", "w"); if (f) { fprintf(f, "%d\n", fps); fclose(f); } }
// the pads' buttons (SCE_CTRL_*) once a poll; 1 = the box has them (the game must not see them)
static int fb_input(u32 b) { if (!game_fps_menu) return 0; u64 now = host_us();
  { int host_flag(const char *n); static int tst = -1; static u64 t0; if (tst < 0) { tst = host_flag("fbtest.txt"); t0 = now; } // (test only: fbtest.txt opens the box 20 s in, the choice moves every 3 s)
    if (tst > 0 && now - t0 > 20000000) { if (fb_open != 1) { fb_open = 1; fb_old = b; fprintf(stderr, "[fps] box open (test)\n"); } fb_sel = (int)((now - t0) / 3000000) & 1; return 1; } }
  if (fb_open == 2) { if (b) return 1; fb_open = 0; fb_t0 = 0; return 1; }
  if (!fb_open) { if (!(b & SCE_CTRL_SELECT) || (b & ~SCE_CTRL_SELECT)) { fb_t0 = 0; return 0; }
    if (!fb_t0) { fb_t0 = now; return 0; } if (now - fb_t0 < 700000) return 0;
    fb_sel = game_fps_menu() >= 60 ? 1 : 0; fb_old = b; fb_open = 1; fprintf(stderr, "[fps] box open (now %d)\n", game_fps_menu()); return 1; }
  u32 nb = b & ~fb_old; fb_old = b;
  if (nb & (SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) fb_sel ^= 1;
  if (nb & SCE_CTRL_CROSS) { int fps = fb_sel ? 60 : 30; if (game_fps_set) game_fps_set(fps); fb_save(fps); fprintf(stderr, "[fps] %d chosen\n", fps); fb_open = 2; }
  else if (nb & SCE_CTRL_CIRCLE) fb_open = 2;
  return 1; }
// the box in the game's own art (pad_api.h game_fps_pic / game_fps_panel): textures made when it opens, freed a few frames after it
// closes (the GPU may still read the last frame's), so nothing stays in memory while it is shut. 0 / missing: the plain box.
static vita2d_texture *fb_tx[2]; static int fb_tw[2], fb_th[2], fb_art = -1, fb_gone;
static void fb_art_free(void) { if (++fb_gone < 8) return; for (int i = 0; i < 2; i++) if (fb_tx[i]) { vita2d_free_texture(fb_tx[i]); fb_tx[i] = 0; } fb_art = -1; }
static int fb_art_load(void) { if (fb_art >= 0) return fb_art; fb_art = 0; if (!game_fps_pic || !game_fps_panel) return 0;
  for (int i = 0; i < 2; i++) { int w = 0, h = 0; u32 *px = game_fps_pic(i, &w, &h); vita2d_texture *t = px ? vita2d_create_empty_texture((unsigned)w, (unsigned)h) : 0;
    if (t) { u8 *d = vita2d_texture_get_datap(t); const unsigned st = vita2d_texture_get_stride(t); for (int y = 0; y < h; y++) memcpy(d + (size_t)y * st, px + (size_t)y * w, (size_t)w * 4);
      vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); }
    free(px); fb_tx[i] = t; fb_tw[i] = w; fb_th[i] = h; }
  if (!fb_tx[0] || !fb_tx[1]) { fb_gone = 8; fb_art_free(); fb_art = 0; return 0; } return fb_art = 1; }
// a word in the game's font with a dark rim (the game's titles are outlined)
static void fb_rim(float x, float y, u32 c, float sc, const char *s) { for (int i = 0; i < 8; i++) { static const signed char d[8][2] = { {-2,0},{2,0},{0,-2},{0,2},{-1,-1},{1,-1},{-1,1},{1,1} };
    tx_draw(x + d[i][0], y + d[i][1], 0xe0100818u, sc, s); } tx_draw(x, y, c, sc, s); }
// drawn by the render thread over the picture (vita2d, 960 x 544)
static void fb_draw(void) { if (fb_open != 1) { if (fb_art >= 0) fb_art_free(); return; } fb_gone = 0; if (!pd_font) pd_font = vita2d_load_default_pgf();
  static int ph; ph++; float pulse = 0.5f + 0.5f * __builtin_sinf((float)ph * 0.12f);
  static const char *const nm[2] = { "30 fps", "60 fps" }, *const note[2] = { "Saves battery", "Smoother" };
  vita2d_draw_rectangle(0, 0, 960, 544, 0x80000000u);
  if (fb_art_load()) { // the game's star dialog: the title on the star above the panel, the two choices with the game's option buttons in it
    int pr[4]; game_fps_panel(pr); const float k = 500.0f / (float)fb_th[0], dw = fb_tw[0] * k, dx = (960 - dw) / 2, dy = (544 - fb_th[0] * k) / 2;
    const float px = dx + pr[0] * k, py = dy + pr[1] * k, pw = pr[2] * k, ph2 = pr[3] * k;
    vita2d_draw_texture_scale(fb_tx[0], dx, dy, k, k);
    fb_rim(dx + dw / 2 - tx_w(1.5f, "Frame Rate") / 2, py - 14, 0xffc070ffu, 1.5f, "Frame Rate");
    const float rs = 32.0f / (float)fb_th[1], bw = fb_tw[1] / 2.0f; // (the option button ~32 px)
    for (int i = 0; i < 2; i++) { const float ry = py + 18 + i * 74, rh = 62, rx = px + 14, rw = pw - 28;
      if (i == fb_sel) vita2d_draw_rectangle(rx, ry, rw, rh, (u32)(0x30 + 0x38 * pulse) << 24 | 0xffd090u);
      vita2d_draw_texture_part_scale(fb_tx[1], rx + 10, ry + (rh - fb_th[1] * rs) / 2, i == fb_sel ? bw : 0, 0, bw, (float)fb_th[1], rs, rs);
      const float tx = rx + 10 + bw * rs + 14; tx_draw(tx, ry + 30, 0xffffffffu, 1.1f, nm[i]); tx_draw(tx, ry + 52, 0xffffd0a0u, 0.75f, note[i]); }
    const float by = py + ph2 - 30, cx = dx + dw / 2, w1 = 20 + tx_w(0.8f, "Keep"), w2 = 20 + tx_w(0.8f, "Close"), x0 = cx - (w1 + 28 + w2) / 2;
    pd_glyph(PB_CROSS, x0, by); tx_draw(x0 + 18, by + 6, 0xfff0f0f0u, 0.8f, "Keep");
    pd_glyph(PB_CIRCLE, x0 + w1 + 28, by); tx_draw(x0 + w1 + 46, by + 6, 0xfff0f0f0u, 0.8f, "Close");
    return; }
  const float w = 400, h = 232, x = (960 - w) / 2, y = (544 - h) / 2;
  vita2d_draw_rectangle(x - 4, y - 4, w + 8, h + 8, 0xff30c8ffu); vita2d_draw_rectangle(x, y, w, h, 0xf8402010u); // (a gold frame, dark blue inside)
  tx_draw(x + w / 2 - tx_w(1.1f, "Frame rate") / 2, y + 40, 0xff60e0ffu, 1.1f, "Frame rate");
  for (int i = 0; i < 2; i++) { float ry = y + 64 + i * 58, rx = x + 40, rw = w - 80, rh = 48;
    if (i == fb_sel) { u32 c = (u32)(0x90 + 0x60 * pulse) << 24 | 0x30c8ffu; vita2d_draw_rectangle(rx - 3, ry - 3, rw + 6, rh + 6, c); }
    vita2d_draw_rectangle(rx, ry, rw, rh, i == fb_sel ? 0xff704020u : 0xff3a2010u);
    tx_draw(rx + 16, ry + 31, 0xffffffffu, 0.95f, nm[i]); tx_draw(rx + rw - 16 - tx_w(0.7f, note[i]), ry + 30, 0xffc0c0c0u, 0.7f, note[i]); }
  float by = y + h - 26; pd_glyph(PB_CROSS, x + 120, by); tx_draw(x + 136, by + 6, 0xfff0f0f0u, 0.75f, "Keep"); pd_glyph(PB_CIRCLE, x + 230, by); tx_draw(x + 246, by + 6, 0xfff0f0f0u, 0.75f, "Close"); }
#endif
