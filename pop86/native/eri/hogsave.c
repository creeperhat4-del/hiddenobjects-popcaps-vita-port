// native/eri/hogsave.c (every gf hidden object game, by symlink): the save backups of win_reg.h for these games.
// The saves are XML text in <save>/data/<company>/<game>/: players.mse (the player list), save<N>.mse (one per player), options.mso, highscore.mse.
#include <stdio.h>
#include "../common.h"
#include <string.h>
#include <strings.h>
int save_file_exists(const char *rel) __attribute__((weak)); // win_reg.h
const char *const *game_save_subdirs(void) { static const char *const d[] = { "data", 0 }; return d; }
// good = an XML text from its first line (<?xml or, in mpi, mpveg and some tables, <xui>) to the closing </xui>, without zero bytes. Missing: wrong for the three files every game keeps;
// a player's file (save<N>.mse; <name>.mse in mpi and mpveg) may be missing (the game deletes it with the player), except when the player list is gone as well.
int game_save_file_ok(const char *rel, const u8 *d, long n) { const char *b = strrchr(rel, '/'); b = b ? b + 1 : rel; const size_t l = strlen(b);
  static int no_list = -1; if (no_list < 0 && save_file_exists) { char p[300]; snprintf(p, sizeof p, "%.*splayers.mse", (int)(b - rel) < 280 ? (int)(b - rel) : 280, rel); no_list = !save_file_exists(p); } // (asked once, before anything is put back)
  if (strncasecmp(rel, "data/", 5) || l < 4 || (strcasecmp(b + l - 4, ".mse") && strcasecmp(b + l - 4, ".mso"))) return 1;
  if (!d) return strcasecmp(b, "players.mse") && strcasecmp(b, "highscore.mse") && strcasecmp(b, "options.mso") && no_list != 1;
  long s = n >= 3 && d[0] == 0xef && d[1] == 0xbb && d[2] == 0xbf ? 3 : 0, e = n; while (e > s && (d[e - 1] == '\n' || d[e - 1] == '\r' || d[e - 1] == ' ')) e--;
  return e - s >= 12 && (!memcmp(d + s, "<?xml", 5) || !memcmp(d + s, "<xui>", 5)) && !memcmp(d + e - 6, "</xui>", 6) && !memchr(d, 0, (size_t)n); }
// Safe saves (win32.c): a file is written beside the old one and takes its place when complete; unfinished ones are cleared and damaged ones put back from the backups at the first file
// access. Without this, game_save_file_ok above was never asked (found 12-24 23:20: these games had no protection against being closed while saving).
int game_atomic_writes(void) { return 1; }
