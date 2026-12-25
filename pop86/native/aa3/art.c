// Amazing Adventures The Caribbean Secret: the side panel's pictures (side.h), all from the player's own files. First choice, not yet seen on a screen
#include <stdint.h>
#include "side.h"
const side_art game_side_art = { "diag_background.jpg", 30, 30, 140, 324, 0, 40, 80, 80,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // (no frame picture: pad_skin.h draws the zoom frame from the dialog border, repeated, not stretched)
  "diag_background.jpg", 40, 40, 28, 300,
  "spot_target.png" }; // the pointer: the crosshair of the "spot the difference" rounds, points with its middle
