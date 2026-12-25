// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "mission>2" },
  { 2, "mission>6" },
  { 3, "mission>11" },
  { 4, "mission>19" },
  { 5, "isfinalpuzzle=true" },
  { 6, "gamesplayed>1" },
  { 7, "gems>1" },
  { 8, "gems>10" },
  { 9, "gems>25" },
  { 10, "gems>50" },
  { 11, "rank>4" },
  { 12, "rank>7" },
  { 13, "rank>11" },
  { 14, "rank>14" },
  { 15, "isunlimitedsaffinish=true" },
  { 16, "isunlimitedstdfinish=true" },
  { -1, 0 } };
