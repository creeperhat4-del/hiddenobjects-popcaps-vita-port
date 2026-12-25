// Mystery P.I.: Lost in Los Angeles: the controller prompts' and the selected button's pictures (pad_skin.h), by their names in the player's game files
#include <stdint.h>
#include "../../pad_skin.h"
const skin_art game_skin_art = { "mpi_diag_tleft.png", "mpi_diag_tmid.png", "mpi_diag_tright.png", "mpi_diag_left.png", "mpi_diag_right.png", "mpi_diag_bleft.png", "mpi_diag_bmid.png", "mpi_diag_bright.png", 13, 11, 11, 36, 36, 1, "mpi_diag_mid.jpg", 60, 100, 80, 90, 90, 75, 130, 0x40c0ff, "fnt_dialogdata.png", .same_c = 12 }; // same_c: the dialog box has black bars at its top and bottom, so the button's border is made of its metal side line and corner
