// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "mission>2" },
  { 2, "mission>6" },
  { 3, "mission>11" },
  { 4, "mission>16" },
  { 5, "isfinalpuzzle=true" },
  { 6, "isgamerestarted=true" },
  { 7, "scarabs>1" },
  { 8, "scarabs>10" },
  { 9, "scarabs>21" },
  { 10, "rank>4" },
  { 11, "rank>6" },
  { 12, "rank>9" },
  { 13, "rank>11" },
  { 14, "rank>14" },
  { 15, "isunlimitedfinish=true" },
  { -1, 0 } };
