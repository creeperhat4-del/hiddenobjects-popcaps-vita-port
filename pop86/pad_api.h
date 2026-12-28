// pad_api.h: what a game's native code answers for pad.h (the controller's highlight and button prompts; port/INPUT_PLAN.md phase 3)
#ifndef PAD_API_H
#define PAD_API_H
enum { PB_CROSS = 1, PB_CIRCLE = 2, PB_SQUARE = 4, PB_TRIANGLE = 8, PB_L = 16, PB_R = 32, PB_START = 64, PB_SELECT = 128,
       PB_UP = 256, PB_DOWN = 512, PB_LEFT = 1024, PB_RIGHT = 2048, PB_DPAD = 0xf00, PB_STICK = 0x1000 };
typedef struct { int x, y, w, h, kind, sub; u32 id, aux; } pad_tgt; // (sub, aux: the game's own; w, h = 0: a default size)
typedef struct { int btn; char label[24]; } pad_prompt;
enum { PA_NONE, PA_FOCUS, PA_RCLICK, PA_KEY, PA_KEYBOARD, PA_CLICK, PA_DRAG }; // game_pad_button: focus *want / right click / key *key / keyboard / focus and click *want
// PA_DRAG (Chuzzle 12-24, its sliders move only when dragged by the thumb): press at (want->x, want->y), move to want->x + (s32)*key in
// small steps, let go; over a few frames. The highlight stays where it was.
int game_pad_targets(pad_tgt *t, int max) __attribute__((weak));
int game_pad_follow(const pad_tgt *cur, const pad_tgt *t, int n, pad_tgt *want) __attribute__((weak));
int game_pad_button(int btn, const pad_tgt *cur, const pad_tgt *t, int n, pad_tgt *want, u32 *key) __attribute__((weak));
int game_pad_prompts(const pad_tgt *cur, const pad_tgt *t, int n, pad_prompt *p, int max, char *item, int item_n) __attribute__((weak));
void game_pad_pressed(const pad_tgt *cur) __attribute__((weak)); // (Cross went down on this target)
// free pointer (gameplay): no highlight, no jumps; the stick steers the
// pointer, the d-pad nudges it, Cross clicks. The targets still name what is under the pointer (cur of game_pad_button / _prompts).
int game_pad_free(void) __attribute__((weak));
// the d-pad in a puzzle (hidden object games):
// 0 = pad.h's own choice, 1 = focus *want, 2 = only the pointer goes to want->x, y (in small steps: something is being dragged), -1 = stay
int game_pad_dir(const pad_tgt *cur, const pad_tgt *t, int n, int dx, int dy, pad_tgt *want) __attribute__((weak));
int game_pad_jumps(void) __attribute__((weak)); // 1: with the free pointer the d-pad jumps (game_pad_dir) instead of moving the pointer
int game_pad_slow(void) __attribute__((weak));  // 1: L held slows the free pointer, R is a second Cross (searching a picture; hidden object games)
// pointer steps (Chuzzle 2026-12-24: the board takes only part of a long pointer move while a row is dragged): > 0 = a jump to another
// target is sent as moves of at most this many pixels (all at once); 0 / absent = one move
int game_pad_step(void) __attribute__((weak));
// the target of the first d-pad press on a screen where nobody has steered the pointer yet, and after the highlighted one has gone: an index,
// or -1 = the nearest one. ref: the last highlighted target, 0 for the first press.
int game_pad_first(const pad_tgt *t, int n, const pad_tgt *ref) __attribute__((weak));
int game_pad_fading(const pad_tgt *t) __attribute__((weak)); // the screen of this target is still fading in or out: no border yet (1.5 s at most)
// the prompts' font: the game's own bitmap font (PopCap fontboy: an 8-bit grey PNG of alpha and its .xml of glyph widths), copied
// out of the game's files at run time (nothing of the game is stored). 0 = the system font.
int game_pad_font(const u8 **png, u32 *npng, const char **xml, u32 *nxml) __attribute__((weak));
// the frame-rate box (fpsbox.h) in the game's own art (2026-12-24, Chuzzle): game_fps_pic(i, &w, &h) = a picture decoded from the
// game's files at run time, malloc'd (the caller frees it), u32 = A B G R (bytes R, G, B, A): 0 the dialog, 1 the option button (its
// two states side by side: off, on). game_fps_panel(r) = the dialog's inner panel {x, y, w, h} in the picture (the options go there).
// Missing (or a picture not readable): the plain box.
u32 *game_fps_pic(int i, int *w, int *h) __attribute__((weak)); void game_fps_panel(int r[4]) __attribute__((weak));
#endif
