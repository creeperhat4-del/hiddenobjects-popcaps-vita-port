// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "mission>2" },
  { 2, "mission>6" },
  { 3, "mission>11" },
  { 4, "mission>19" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "specialitem1>1" },
  { 8, "specialitem1>25" },
  { 9, "specialitem1>50" },
  { 10, "rank>4" },
  { 11, "rank>7" },
  { 12, "rank>14" },
  { 13, "pickedobjectsunlimited<1336&pickedobjectsunlimited>1" },
  { 14, "isunlimitedsaffinish=true" },
  { 15, "bonusgamelevel>12" },
  { 16, "isunlimitedbonusfinish=true" },
  { -1, 0 } };
