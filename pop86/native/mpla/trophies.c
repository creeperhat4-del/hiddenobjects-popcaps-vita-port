// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>19" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "keyspicked#1" },
  { 8, "filmcanspicked#1" },
  { 9, "keyspicked#25&filmcanspicked#25" },
  { 10, "badgespicked#25" },
  { 11, "rank>7" },
  { 12, "rank>11" },
  { 13, "rank>14" },
  { 14, "pickedobjectsunlimited<1368&pickedobjectsunlimited>1" },
  { 15, "isunlimitedsaffinish=true" },
  { 16, "bonusgamelevel>12" },
  { 17, "isunlimitedbonusfinish=true" },
  { -1, 0 } };
