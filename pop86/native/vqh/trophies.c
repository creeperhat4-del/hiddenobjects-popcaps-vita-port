// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>15" },
  { 4, "gamesplayed>1" },
  { 5, "specialitem1>1" },
  { 6, "specialitem1>50" },
  { 7, "daysunlocked>1" },
  { 8, "daysunlocked>7" },
  { 9, "score>1000000" },
  { 10, "score>5000000" },
  { 11, "isunlimitedsaffinish=true" },
  { 12, "isunlimitedbonusfinish=true" },
  { 13, "specialitem1>25" },
  { 14, "daysunlocked>3" },
  { 15, "isfinalpuzzle=true" },
  { -1, 0 } };
