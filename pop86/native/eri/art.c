// Escape Rosecliff Island: the side panel's pictures (side.h), all from the player's own files. First choice, not yet seen on a screen
#include <stdint.h>
#include "side.h"
const side_art game_side_art = { "diag_background.jpg", 30, 30, 140, 324, 0, 45, 80, 80,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // (no frame picture: pad_skin.h draws the zoom frame from the dialog border, repeated, not stretched)
  "diag_background.jpg", 40, 40, 28, 300,
  "sc_bookshelf_magnifyingglass.png", 19, 21, 0 }; // the pointer: the brown glass of the bookshelf scene (no picture of its own for that); points with the middle of the lens
