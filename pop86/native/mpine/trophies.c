// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>18" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "totalscenescompleted>10" },
  { 8, "totalscenescompleted>50" },
  { 9, "specialitem1picked#1" },
  { 10, "specialitem2picked#1" },
  { 11, "specialitem1picked#25&specialitem2picked#25" },
  { 12, "hiddenitempicked#25" },
  { 13, "rank>7" },
  { 14, "rank>11" },
  { 15, "rank>14" },
  { 16, "totalpickeditems>500" },
  { 17, "totalpickeditems>1000" },
  { 18, "isunlimitedsaffinish=true" },
  { 19, "isunlimitedbonusfinish=true" },
  { -1, 0 } };
