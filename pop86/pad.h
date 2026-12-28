// pad.h: the controller without the mouse - a highlight that jumps between the game's targets, and button prompts
// (2026-12-23; port/INPUT_PLAN.md phase 3). Shared by host_vita.c (the pads) and host_sdl.c (PC checks: POP_PAD script, POP_PADLOG).
//
// The game lists its targets (game_pad_targets: centre, size, kind, a stable id) once a game frame; the highlight stays on a target
// by its id. The mouse pointer is moved to the highlighted target (hidden) so the game's own hover and clicks work; the arrow shows
// only while the left stick steers the pointer freely (pd_mode 0). Only for games with game_pad_targets: other games keep the host's
// older controls (pad_on() = 0, pad_frame does nothing).
// The game may also move the highlight after its state changes (game_pad_follow: an order picked up -> its kitchen), decide what
// L / R / Triangle / Square / Circle do (game_pad_button), and list the prompts (game_pad_prompts: the side bars, and the label of
// Cross on the highlighted target). All weak: absent = defaults (Circle = Esc, Triangle = keyboard, no prompts).
// Included by touch.h (it needs tc_cx / tc_cy; tch_frame calls pad_frame). The host defines pad_host_move(x, y) (pointer, game
// pixels), pad_host_button(right, down), pad_host_key(vk, down), pad_host_keyboard(), and calls pad_input(buttons held) from its input poll, pad_stick() when the stick moved the pointer,
// pad_touch() on a touch, and pad_frame() once a game frame (touch.h tch_frame does).
// Gameplay may ask for the free pointer instead (game_pad_free): no highlight; prompts name what is under the pointer.
#ifndef PAD_H
#define PAD_H
#include "pad_api.h"
static void pad_host_move(int x, int y); static void pad_host_button(int right, int down); static void pad_host_key(u32 vk, int down); static void pad_host_keyboard(void);
static int pad_on(void) { return game_pad_targets != 0; }
// what the picture shows (written by the game's thread each frame, read by the render thread: two copies, flipped)
#define PAD_NP 12
#define PD_MAX 240 /* (a word search has over 100 letters; 64 until 1.1.0) */
typedef struct { int show, focus, kind; float x, y, w, h; char item[24]; int np; pad_prompt p[PAD_NP]; } pad_view;
static pad_view pv_[2]; static volatile int pv_i;
static int pd_mode, pd_show = 1, pd_has, pd_frame_n, pd_movef = -100, pd_nt; static pad_tgt pd_cur, pd_T[PD_MAX];
static u32 pd_old, pd_new, pd_rel; static int pd_xq, pd_xup; // (Cross: a press waiting for the pointer to settle; its release waits for the press)
static int pd_dg, pd_dgx, pd_dgy, pd_dgx1, pd_dgf; // (PA_DRAG: 1 the pointer went to the start, 2 pressed, 3 moved to the end)
static int pd_log = -1, pd_free; // (pd_free: the game wants the free pointer now, game_pad_free)
int game_pad_renew(void) __attribute__((weak)); // (1: the engine notices the pointer over a button only when it moves; a screen that opens under the resting pointer needs a move first, gf games 2026-12-24)
static void pad_input(u32 held) { pd_new |= held & ~pd_old; pd_rel |= ~held & pd_old; pd_old = held; if (held) pd_show = 1; }
static int pd_steered; // (the pointer is where the player put it)
static int pd_bx = -1, pd_by, pd_bt, pd_fx = -1, pd_fy, pd_wasfree, pd_grab; // (grab: a dialog has opened over a free-pointer screen and takes the selection) (searching a picture, the user's pointer comes back after a click on Hint or Menu: bx, by = where to, bt = frames to wait; fx, fy = its last own place)
static void pad_stick(void) { pd_grab = 0; pd_mode = 0; pd_show = 1; pd_steered = 1; } // (a tilted stick does not cancel the way back: it goes on from there)
static int pd_plate; // 1 = the host draws the prompts on a plate that can be touched (pad_skin.h): they stay after a touch
static void pad_tap(int b) { pd_new |= (u32)b; pd_rel |= (u32)b; } // a prompt was tapped: the button, without bringing the controller's look back
static void pad_touch(void) { pd_grab = 0; pd_mode = 0; pd_show = 0; pd_steered = 1; pd_bx = -1; }
static void pad_focus(const pad_tgt *t) { int moved = !pd_has || t->x != pd_cur.x || t->y != pd_cur.y; pd_cur = *t; pd_has = 1; pd_mode = 1; pd_steered = 0;
  if (moved) { int st = game_pad_step ? game_pad_step() : 0; // (a game that limits how far one pointer move may drag: steps of at most st pixels, all in this frame)
    if (st > 0 && tc_cx >= 0) { int x0 = tc_cx, y0 = tc_cy, dx = t->x - x0, dy = t->y - y0, ad = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), k = (ad + st - 1) / st;
      for (int i = 1; i < k; i++) pad_host_move(x0 + dx * i / k, y0 + dy * i / k); }
    pad_host_move(t->x, t->y); pd_movef = pd_frame_n; }
  if (pd_log > 0) fprintf(stderr, "[pad] f%d focus kind %d sub %d id %08x at %d,%d\n", pd_frame_n, t->kind, t->sub, t->id, t->x, t->y); }
// the target in direction (dx, dy) from (x, y): within 60 degrees of it, nearest by distance + twice the sideways offset
static int pad_dir(int x, int y, int dx, int dy) { int best = -1; float bc = 1e9f;
  for (int i = 0; i < pd_nt; i++) { float vx = (float)(pd_T[i].x - x), vy = (float)(pd_T[i].y - y), along = vx * dx + vy * dy, side = vx * dy - vy * dx; if (side < 0) side = -side;
    if (along < 12 || side > along * 1.73f) continue; float c = along + 2 * side; if (c < bc) { bc = c; best = i; } }
  if (best < 0) for (int i = 0; i < pd_nt; i++) { float vx = (float)(pd_T[i].x - x), vy = (float)(pd_T[i].y - y), along = vx * dx + vy * dy, side = vx * dy - vy * dx; if (side < 0) side = -side; // (nothing in the cone: the nearest on that side, Chuzzle's Options sliders 12-24)
    if (along < 12) continue; float c = along + 2 * side; if (c < bc) { bc = c; best = i; } }
  return best; }
// the target under the pointer (inside its box; the nearest centre if several)
static int pad_under(int x, int y) { int best = -1; float bd = 1e9f;
  for (int i = 0; i < pd_nt; i++) { int hw = (pd_T[i].w > 0 ? pd_T[i].w : 48) / 2, hh = (pd_T[i].h > 0 ? pd_T[i].h : pd_T[i].w > 0 ? pd_T[i].w : 48) / 2, dx = pd_T[i].x - x, dy = pd_T[i].y - y;
    if (dx < -hw || dx > hw || dy < -hh || dy > hh) continue; float d = (float)(dx * dx + dy * dy); if (d < bd) { bd = d; best = i; } } return best; }
static int pad_nearest(int x, int y) { int best = -1; float bd = 1e9f;
  for (int i = 0; i < pd_nt; i++) { float vx = (float)(pd_T[i].x - x), vy = (float)(pd_T[i].y - y), d = vx * vx + vy * vy; if (d < bd) { bd = d; best = i; } } return best; }
static void pad_frame(void) {
  if (!pad_on()) return; pd_frame_n++; if (pd_log < 0) { pd_log = 0;
#ifndef __vita__
    pd_log = getenv("POP_PADLOG") != 0;
#endif
  }
  pd_nt = game_pad_targets(pd_T, PD_MAX);
  if (pd_has) { int k = -1; for (int i = 0; i < pd_nt; i++) if (pd_T[i].id == pd_cur.id) { k = i; break; }
    if (k < 0) { pd_has = 0; if (pd_log > 0) fprintf(stderr, "[pad] f%d focus lost\n", pd_frame_n); } else if (pd_T[k].x != pd_cur.x || pd_T[k].y != pd_cur.y) { if (pd_mode && !(pd_xq == 2 && game_pad_dir)) pad_focus(&pd_T[k]); else pd_cur = pd_T[k]; } /* (a block being pushed with Cross held: the pointer leads, the frame follows) */ else pd_cur = pd_T[k]; }
  pad_tgt want; pd_free = game_pad_free && game_pad_free(); const pad_tgt *cur = pd_has ? &pd_cur : 0;
  if (pd_free) { pd_grab = 0; pd_mode = 0; pd_has = 0; cur = 0; int k = pad_under(tc_cx, tc_cy); if (k >= 0) cur = &pd_T[k]; } // (what is under the pointer)
  else { if (pd_wasfree && game_pad_first && pd_show) pd_grab = 1; // (without this, "Cross: Choose" pressed where the pointer happened to be, jigsaws and scenes with "How to play", 12-25)
    if (pd_grab && pd_nt && !pd_xq && !pd_xup) { pd_grab = 0; if (!pd_mode) { int k = game_pad_first(pd_T, pd_nt, 0); if (k < 0) k = pad_nearest(tc_cx, tc_cy); if (k >= 0) pad_focus(&pd_T[k]); } }
    if (game_pad_follow && game_pad_follow(cur, pd_T, pd_nt, &want) && (pd_mode || pd_show)) pad_focus(&want);
    if (!pd_has && pd_mode && pd_nt) { int k = game_pad_first ? game_pad_first(pd_T, pd_nt, &pd_cur) : -1; if (k < 0) k = pad_nearest(pd_cur.x, pd_cur.y); if (k >= 0) pad_focus(&pd_T[k]); } cur = pd_has ? &pd_cur : 0; }
  u32 nb = pd_new, rb = pd_rel; pd_new = pd_rel = 0;
  if ((nb & PB_DPAD) && game_pad_dir && (pd_free ? game_pad_jumps && game_pad_jumps() : pd_mode && pd_has)) { const int dx = nb & PB_LEFT ? -1 : nb & PB_RIGHT ? 1 : 0, dy = dx ? 0 : nb & PB_UP ? -1 : 1; const int r = game_pad_dir(cur, pd_T, pd_nt, dx, dy, &want);
    if (r) nb &= ~(u32)PB_DPAD; if (r == 1) pad_focus(&want); else if (r == 2) { const int x0 = tc_cx, y0 = tc_cy, ex = want.x - x0, ey = want.y - y0, a = abs(ex) > abs(ey) ? abs(ex) : abs(ey), k = (a + 5) / 6; for (int i = 1; i <= k; i++) pad_host_move(x0 + ex * i / k, y0 + ey * i / k); } }
  if ((nb & PB_DPAD) && !pd_free) { int dx = nb & PB_LEFT ? -1 : nb & PB_RIGHT ? 1 : 0, dy = dx ? 0 : nb & PB_UP ? -1 : 1;
    if (pd_nt) { if (!pd_mode || !pd_has) { int k = !pd_steered && game_pad_first ? game_pad_first(pd_T, pd_nt, 0) : -1; if (k < 0) k = pad_nearest(tc_cx, tc_cy); if (k >= 0) pad_focus(&pd_T[k]); } else { int k = pad_dir(pd_cur.x, pd_cur.y, dx, dy); if (k >= 0) pad_focus(&pd_T[k]); } } }
  if (game_pad_slow) { if (game_pad_slow() && (nb & PB_R)) nb = (nb & ~(u32)PB_R) | PB_CROSS; if (rb & PB_R) rb |= PB_CROSS; }
  static const int other[] = { PB_L, PB_R, PB_TRIANGLE, PB_SQUARE, PB_CIRCLE, PB_START, PB_SELECT }; const int no = game_pad_slow ? 7 : 5; // (START and SELECT: the hidden object games; elsewhere the keys below)
  for (int b = 0; b < no; b++) if (nb & other[b]) { u32 key = 0; int r = game_pad_button ? game_pad_button(other[b], cur, pd_T, pd_nt, &want, &key) : other[b] == PB_CIRCLE ? (key = 0x1b, PA_KEY) : other[b] == PB_TRIANGLE ? PA_KEYBOARD : PA_NONE;
    if (r && b >= 5) nb &= ~(u32)other[b];
    if (pd_log > 0 && r) fprintf(stderr, "[pad] f%d button %x -> action %d\n", pd_frame_n, other[b], r);
    if (r == PA_FOCUS) pad_focus(&want); else if (r == PA_CLICK) { if (pd_free && game_pad_first && tc_cx >= 0) { if (pd_bx < 0) { pd_bx = tc_cx; pd_by = tc_cy; } pd_bt = 4; } pad_focus(&want); pd_xq = 1; pd_xup = 1; } else if (r == PA_RCLICK) tc_putback(); // (touch.h: at a spot with nothing under it, if the game names one)
    else if (r == PA_KEY) { pad_host_key(key, 1); pad_host_key(key, 0); } else if (r == PA_KEYBOARD) pad_host_keyboard();
    else if (r == PA_DRAG && !pd_dg && !pd_xq) { pd_dg = 1; pd_dgx = want.x; pd_dgy = want.y; pd_dgx1 = want.x + (s32)key; pd_dgf = pd_frame_n; pad_host_move(pd_dgx, pd_dgy); } }
  if (pd_dg == 1 && pd_frame_n - pd_dgf >= 2) { pad_host_button(0, 1); pd_dg = 2; pd_dgf = pd_frame_n; }
  else if (pd_dg == 2 && pd_frame_n - pd_dgf >= 1) { int d = pd_dgx1 - pd_dgx; if (d > 4) d = 4; if (d < -4) d = -4; pd_dgx += d; pad_host_move(pd_dgx, pd_dgy); pd_dgf = pd_frame_n; if (pd_dgx == pd_dgx1) pd_dg = 3; } // (a step a frame)
  else if (pd_dg == 3 && pd_frame_n - pd_dgf >= 2) { pad_host_button(0, 0); pd_dg = 0; if (pd_has) pad_host_move(pd_cur.x, pd_cur.y); }
  if (game_pad_renew && game_pad_renew() && pd_mode && pd_has && !pd_dg && pd_xq != 2 && tc_cx >= 0 && pd_frame_n % 6 == 0) win_post(0x200, 0, (u32)tc_cy << 16 | (u32)(tc_cx & 0xffff));
  if (nb & PB_START) { pad_host_key('P', 1); pad_host_key('P', 0); }
  if (nb & PB_SELECT) { pad_host_key(8, 1); pad_host_key(8, 0); }
  if ((nb & PB_CROSS) && !pd_free && !pd_mode && !pd_steered && pd_nt && !pd_xq && game_pad_first && pad_under(tc_cx, tc_cy) < 0) { int k = game_pad_first(pd_T, pd_nt, 0); if (k >= 0) { pad_focus(&pd_T[k]); nb &= ~(u32)PB_CROSS; } } // (nothing chosen yet and nothing under the pointer: show the selection first; mpveg's title, the maps)
  if (nb & PB_CROSS) { pd_xq = 1; if (pd_has && pd_mode && game_pad_pressed) game_pad_pressed(&pd_cur); }
  if (rb & PB_CROSS) pd_xup = 1;
  if (pd_xq == 1 && pd_frame_n - pd_movef >= 2) { pd_xq = 2; pad_host_button(0, 1); if (pd_log > 0) fprintf(stderr, "[pad] f%d press at %d,%d\n", pd_frame_n, tc_cx, tc_cy); }
  else if (pd_xq == 2 && pd_xup) { pd_xq = 0; pd_xup = 0; pad_host_button(0, 0); }
  else if (!pd_xq && pd_xup) pd_xup = 0;
  if (game_pad_first) { if (!pd_free) pd_bx = -1; else { if (!pd_wasfree && !pd_steered && pd_fx >= 0 && pd_bx < 0 && !pd_xq) { pd_bx = pd_fx; pd_by = pd_fy; pd_bt = 2; } // (a menu has closed)
      if (pd_bx >= 0 && !pd_xq && !pd_xup && --pd_bt <= 0) { pad_host_move(pd_bx, pd_by); pd_bx = -1; if (pd_log > 0) fprintf(stderr, "[pad] f%d pointer back at %d,%d\n", pd_frame_n, tc_cx, tc_cy); }
      if (pd_bx < 0 && !pd_xq) { pd_fx = tc_cx; pd_fy = tc_cy; } } pd_wasfree = pd_free; }
  // the picture's view
  pad_view *v = &pv_[!pv_i]; v->show = (pd_show || pd_plate) && (pd_nt > 0 || pd_free); { static int fd; fd = pd_has && game_pad_fading && game_pad_fading(&pd_cur) ? fd + 1 : 0; v->focus = pd_show && pd_mode && pd_has && !(fd && fd < 105); } /* (an empty frame stood where the button was going to appear, mpny 12-25) */ v->kind = pd_cur.kind; v->x = (float)pd_cur.x; v->y = (float)pd_cur.y; v->w = (float)pd_cur.w; v->h = (float)pd_cur.h; v->item[0] = 0; v->np = 0;
  if (v->show && game_pad_prompts) v->np = game_pad_prompts(cur, pd_T, pd_nt, v->p, PAD_NP, v->item, sizeof v->item);
  if (!v->focus) v->item[0] = 0;
  if (!pd_show) { int k = 0; for (int i = 0; i < v->np; i++) if (v->p[i].btn != PB_CROSS && v->p[i].btn != PB_STICK && v->p[i].btn != PB_DPAD) v->p[k++] = v->p[i]; v->np = k; } // (touch: only what a finger cannot do itself)
  if (pd_log > 0) { static char last[512]; char s[512]; int o = snprintf(s, sizeof s, "item '%s' |", v->item); for (int i = 0; i < v->np && o < (int)sizeof s - 40; i++) o += snprintf(s + o, sizeof s - o, " %x:%s", v->p[i].btn, v->p[i].label);
    if (strcmp(s, last)) { strcpy(last, s); fprintf(stderr, "[pad] f%d %s\n", pd_frame_n, s); } }
  __sync_synchronize(); pv_i = !pv_i; }
// PC checks, and the Vita with clicks.txt + pads.txt in the game folder (Vita3K): POP_PAD="12:X 13:D 14:R 15:dX 15.5:uX" - seconds and a button: X O S(quare) T(riangle) L R ST(art) SE(lect) U D LF RT;
// "d" before the name holds it, "u" lets go; without either it is pressed for one frame; "12:M300,200" = the stick moved the pointer there
static void pad_script(const char *src) { static const char *p; static int init; static u32 held, pulse; if (!src) return; if (!init) { init = 1; p = src; }
  if (pulse) { held &= ~pulse; pulse = 0; pad_input(held); }
  double t = (double)host_us() / 1e6, at; char w[8]; int n = 0; while (p && *p == ' ') p++; if (!p || !*p) return;
  { int x, y; if (sscanf(p, "%lf:M%d,%d%n", &at, &x, &y, &n) == 3) { if (t < at) return; p += n; pad_stick(); pad_host_move(x, y); return; } } // ("M": the stick moved the pointer there)
  if (sscanf(p, "%lf:%7[a-zA-Z]%n", &at, w, &n) != 2) { p = 0; return; } if (t < at) return; p += n;
  int mode = 0; char *nm = w; if ((w[0] == 'd' || w[0] == 'u') && w[1]) { mode = w[0]; nm = w + 1; }
  static const struct { const char *n; u32 b; } B[] = { {"X", PB_CROSS}, {"O", PB_CIRCLE}, {"S", PB_SQUARE}, {"T", PB_TRIANGLE}, {"L", PB_L}, {"R", PB_R}, {"ST", PB_START}, {"SE", PB_SELECT}, {"U", PB_UP}, {"D", PB_DOWN}, {"LF", PB_LEFT}, {"RT", PB_RIGHT} };
  u32 b = 0; for (unsigned i = 0; i < sizeof B / sizeof B[0]; i++) if (!strcmp(B[i].n, nm)) b = B[i].b; if (!b) return;
  if (mode == 'u') held &= ~b; else { held |= b; if (!mode) pulse = b; } pad_input(held); }
#endif
