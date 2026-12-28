// zoom.h: hidden-object games (opt-in: game_zoom_window() = 1, weak; native/mpine/gf.c). The game's picture stands at the left edge of
// the screen; in the free strip at the right a window shows the place under the pointer enlarged, from the full-size picture (user 2026-12-24).
// Touch, in these games:
// - a tap on the picture, however long = a click there (sent when the finger lets go; until 1.1.0 only taps under 0.3 s, so slow taps were lost);
// - dragging = aiming: the pointer follows the finger without a button, the window shows what is under it; letting go after the finger has stood
//   still for ZT_REST clicks there, letting go in the middle of a move does not;
// - a tap in the window = a click on exactly the spot shown there (the window stands still while it is touched);
// - with the finger on the picture, X or R is the mouse button at the finger: click, or hold it to drag something;
// - game_touch_press(x, y) = 1 (weak): this screen or spot wants the plain rules of touch.h (press at touch-down, drag with the button held).
// Included after touch.h. Coordinates: s* screen pixels (960x544), others game pixels.
#ifndef ZOOM_H
#define ZOOM_H
int game_zoom_window(void) __attribute__((weak)); int game_touch_press(int x, int y) __attribute__((weak));
#include "side.h" // (the window's place in the panel at the right)
static float zw_z = 1.5f; // screen pixels per game pixel: 2.1 times what the main picture shows (1024x768: 1.49, 800x600: 1.9)
#define ZT_REST 200 /* ms */
#define ZT_MOVE 14 /* game pixels: more than this is aiming, not a tap */
static int zw_on(void) { static int on = -1; if (on < 0) on = game_zoom_window ? game_zoom_window() > 0 : 0; return on; }
static float zw_sx0, zw_sy0; static int zw_hold; // the part of the picture shown: its top left corner; 1 = the window is being touched
static int zw_x(int pw) { return pw + ZW_PX; }
static void zw_follow(float cx, float cy, int w, int h) { if (zw_hold) return; zw_z = 2.1f * 544 / h; const float sw = ZW_W / zw_z, sh = ZW_H / zw_z; float x = cx - sw / 2, y = cy - sh / 2;
  if (x > w - sw) x = w - sw; if (y > h - sh) y = h - sh; if (x < 0) x = 0; if (y < 0) y = 0; zw_sx0 = x; zw_sy0 = y; }
static int zt_st, zt_x, zt_y, zt_moved, zt_lx, zt_ly, zt_btn; static u64 zt_t0, zt_still; // (lx, ly, still: where and since when the finger rests; btn: a button did the click)
// // 0 none, 1 on the picture, 2 in the window, 3 plain rules, 4 ignored (the strip beside the window)
static int zt_idle(void) { return !tc_st && !tc_click && !tc_crel && !tc_rel && !tc_pickrel && !tc_pickmv && !tc_pbst && !tc_qd && !tc_prf; }
static void zt_click(int x, int y) { tch_down(x, y); tch_up(); }
static int zt_cl(int v, int n) { return v < 0 ? 0 : v > n - 1 ? n - 1 : v; }
// (sx, sy): the finger on the screen; the picture is pw x 544 at x = 0; ms: the time
static void zt_down(float sx, float sy, int pw, int w, int h, u64 ms) { zt_t0 = zt_still = ms; zt_moved = zt_btn = 0;
  if (sx >= pw) { const float wx = sx - zw_x(pw), wy = sy - ZW_Y; if (wx < 0 || wy < 0 || wx >= ZW_W || wy >= ZW_H) { zt_st = 4; return; }
    zt_st = 2; zw_hold = 1; zt_x = zt_cl((int)(zw_sx0 + wx / zw_z), w); zt_y = zt_cl((int)(zw_sy0 + wy / zw_z), h); return; }
  zt_x = zt_cl((int)(sx * w / pw), w); zt_y = zt_cl((int)(sy * h / 544), h);
  if (game_touch_press && game_touch_press(zt_x, zt_y) > 0) { zt_st = 3; tch_down(zt_x, zt_y); return; }
  zt_st = 1; zt_lx = zt_x; zt_ly = zt_y; if (zt_idle()) tc_mv(zt_x, zt_y, 0); }
static void zt_move(float sx, float sy, int pw, int w, int h, int btn, u64 ms) { if (zt_st != 1 && zt_st != 3) return; const int x = zt_cl((int)(sx * w / pw), w), y = zt_cl((int)(sy * h / 544), h);
  if (zt_st == 3) { tch_move(x, y); return; }
  if (btn) zt_btn = zt_moved = 1; if ((x - zt_lx) * (x - zt_lx) + (y - zt_ly) * (y - zt_ly) > 5 * 5) { zt_lx = x; zt_ly = y; zt_still = ms; } // (the button did the click: letting go must not click again)
  if ((x - zt_x) * (x - zt_x) + (y - zt_y) * (y - zt_y) > ZT_MOVE * ZT_MOVE) zt_moved = 1;
  if (zt_moved && zt_idle()) tc_mv(x, y, btn); }
static void zt_up(u64 ms) { const int st = zt_st; zt_st = 0; zw_hold = 0;
  if (st == 3) tch_up(); else if (st == 2) zt_click(zt_x, zt_y); else if (st == 1 && !zt_btn && !zt_moved) zt_click(zt_x, zt_y); else if (st == 1 && !zt_btn && ms - zt_still >= ZT_REST) zt_click(tc_cx, tc_cy); }
#endif
