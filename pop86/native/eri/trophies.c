// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>19" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "locks>1" },
  { 8, "locks>25" },
  { 9, "locks>50" },
  { 10, "score>1000000" },
  { 11, "score>3000000" },
  { 12, "score>6000000" },
  { 13, "pickedobjectsunlimited<1356&pickedobjectsunlimited>1" },
  { 14, "isunlimitedsaffinish=true" },
  { 15, "bonusgamelevel>8" },
  { 16, "isunlimitedbonusfinish=true" },
  { -1, 0 } };
