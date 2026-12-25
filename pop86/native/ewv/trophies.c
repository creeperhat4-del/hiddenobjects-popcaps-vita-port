// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>19" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "specialitem1picked#1&specialitem2picked#1" },
  { 8, "specialitem1picked#13&specialitem2picked#13" },
  { 9, "specialitem1picked#25&specialitem2picked#25" },
  { 10, "score>1000000" },
  { 11, "score>3000000" },
  { 12, "score>6000000" },
  { 13, "pickedobjectsunlimited<1291&pickedobjectsunlimited>1" },
  { 14, "isunlimitedsaffinish=true" },
  { 15, "bonusgamelevel>12" },
  { 16, "isunlimitedbonusfinish=true" },
  { -1, 0 } };
