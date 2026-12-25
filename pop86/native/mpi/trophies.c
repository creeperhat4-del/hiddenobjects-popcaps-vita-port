// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>16" },
  { 5, "isgamereplayed=true" },
  { 6, "keys>1" },
  { 7, "keys>10" },
  { 8, "keys>20" },
  { 9, "rank>3" },
  { 10, "rank>6" },
  { 11, "rank>8" },
  { 12, "rank>12" },
  { 13, "rank>15" },
  { 14, "unlimitedscore>1000000" },
  { 15, "unlimitedscore>5000000" },
  { -1, 0 } };
