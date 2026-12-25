// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>16" },
  { 4, "specialitem1>5" },
  { 5, "specialitem1>25" },
  { 6, "specialitem1>50" },
  { 7, "isfinalpuzzle=true" },
  { 8, "gamesplayed>1" },
  { 9, "totalperfectsearches>1" },
  { 10, "totalperfectsearches>15" },
  { 11, "totalscenescompleted>50" },
  { 12, "totalpickeditems>500" },
  { 13, "totalpickeditems>1000" },
  { 14, "score>1000000" },
  { 15, "isunlimitedsaffinish=true" },
  { 16, "isunlimitedbonusfinish=true" },
  { -1, 0 } };
