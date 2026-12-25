// Mystery P.I. Lost in Los Angeles: the side panel's pictures (side.h), all from the player's own files. First choice, not yet seen on a screen
#include <stdint.h>
#include "side.h"
const side_art game_side_art = { "mpi_diag_mid.jpg", 85, 0, 130, 300, 0, 55, 80, 80,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // (no frame picture: pad_skin.h draws the zoom frame from the dialog border, repeated, not stretched)
  "mpi_diag_mid.jpg", 0, 0, 0, 0,
  "sc_desk_magnifingglass.png", 34, 33, 0 }; // the pointer: the black glass of the desk scene (no picture of its own for that); points with the middle of the lens
