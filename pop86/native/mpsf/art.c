// Mystery P.I. Stolen in San Francisco: the side panel's pictures (side.h), all from the player's own files. First choice, not yet seen on a screen
#include <stdint.h>
#include "side.h"
const side_art game_side_art = { "mpi_diag_background.jpg", 0, 0, 0, 0, 1, 55, 80, 80,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // (no frame picture: pad_skin.h draws the zoom frame from the dialog border, repeated, not stretched)
  "mpi_diag_background.jpg", 0, 0, 0, 0, "std_cursor.png" };
// the pointer: std_cursor.png, the magnifying glass that marks the place on the other picture in "spot the difference" (the user, 2026-12-24:
// a pointer from the game's own art instead of the plain arrow, as in Counterfeit Cove)
