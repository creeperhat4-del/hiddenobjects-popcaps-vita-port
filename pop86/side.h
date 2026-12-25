// side.h: the fixed panel at the right of a hidden-object game's picture (user 2026-12-24: no blurred bars; a background from the game's own
// art, a board between it and the picture, the zoom shown as a screen with the game's own border). Built once by native/mpine/gf.c from the
// player's game files; which pictures: game_side_art, one per game in native/<game>/art.c. Drawn by host_vita.c over the zoom.
#ifndef SIDE_H
#define SIDE_H
#define SIDE_W 235
#define SIDE_H_ 544
#define SIDE_BOARD 14 /* the board: panel x 0..13 */
#define ZW_W 180 /* the screen's opening: panel x 34, y 28; its frame ends at y 343. Below it, x 20..229, y 352..536: the controller prompts (pad_skin.h) */
#define ZW_H 300
#define ZW_PX 34
#define ZW_Y 28
typedef struct { const char *bg; int bx, by, bw, bh; int tile, bright, contrast, colour; // background picture, the part of it used (bw 0 = the largest centred part of the right shape); 1 = repeat it as a texture; brightness, contrast and colour in %. Keep it calm: dark, little contrast (the user: easy on the eye, not distracting)
  const char *frame; int fx, fy, fw, fh, l, t, r, b, scale, pad; // border picture, the part used (fw 0 = all), its four edge widths (kept, the rest is stretched), size in %, how far it reaches out of the opening
  const char *board; int ox, oy, ow, oh; // the board's texture (repeated), the part used
  const char *cursor; short cx, cy, hole; } side_art; // a cursor picture; cx, cy: the point it points with, in its own pixels from the top left (0 0 = its middle; the red dot sits there too); hole: a solid lens is made see-through inside this radius around that point; 0 = the pointers the game makes in code (arrow, hand, text): right for all games so far (std_cursor.png is NOT the pointer: it marks the place on the other picture in spot the difference)
extern const side_art game_side_art __attribute__((weak));
const uint32_t *game_side_panel(void) __attribute__((weak)); // SIDE_W x SIDE_H_ BGRA, 0 until built; transparent where the zoom shows
// the pointer to draw (gf.c): the picture, or the shape the game chose last. id: a new number for every new picture; art 1 = from a file
// (drawn at the game picture's scale), 0 = made in code (32x32, drawn 1:1); hidden 1 = the game switched its pointer off
typedef struct { const uint32_t *px; int w, h, hx, hy, id, art, hidden; } side_cursor;
int game_cursor(side_cursor *c) __attribute__((weak)); // 0 = none yet
#endif
