// native/aa1/wordcell.c (every hidden-object game with a word search, by symlink; hooks/<game>.txt "<addr> func H_word_dir"): which way two letters
// of the board lie from each other. A fault of the original game: the end cell stays -1,-1 until the pointer moves to a second letter, but a click
// without any move is looked at too. On a letter that lies exactly diagonal from -1,-1 (column = row) the game then read the letter before the first
// one and stopped (mpveg 12-25: "invalid parameter", caller 46fcd0). Here a cell outside answers 8 = "no line", what the game itself says for two
// letters that share no line; every caller compares with 8 and drops the selection. All else as the original.
// eax = the end cell, edx = the start cell (column, row). Answer: 0 up, 1 up right, 2 right, 3 down right, 4 down, 5 down left, 6 left, 7 up left, 8 no line, 9 the same letter.
#include "../common.h"
void H_word_dir(cpu_t *c) { const s32 ex = (s32)M32(c->eax), ey = (s32)M32(c->eax + 4), sx = (s32)M32(c->edx), sy = (s32)M32(c->edx + 4); c->esp += 4;
  if (ex < 0 || ey < 0 || sx < 0 || sy < 0) { c->eax = 8; return; }
  const s32 x = ex - sx, y = ey - sy;
  if (!x) c->eax = !y ? 9 : y > 0 ? 4 : 0;
  else if (!y) c->eax = x > 0 ? 2 : 6;
  else if ((x < 0 ? -x : x) != (y < 0 ? -y : y)) c->eax = 8;
  else c->eax = y > 0 ? (x > 0 ? 3 : 5) : (x > 0 ? 1 : 7); }
