// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>19" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "apples>1" },
  { 8, "apples>25" },
  { 9, "keys>1" },
  { 10, "keys>25" },
  { 11, "magnifyinglasses>1" },
  { 12, "magnifyinglasses>25" },
  { 13, "rank>7" },
  { 14, "rank>11" },
  { 15, "rank>14" },
  { 16, "isunlimitedsaffinish=true" },
  { 17, "isunlimitedstdfinish=true" },
  { -1, 0 } };
