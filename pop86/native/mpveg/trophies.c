// made by hogtroph.py from trophies.txt
typedef struct { int id; const char *cond; } hog_trophy;
const hog_trophy game_trophies[] = {
  { 1, "level>2" },
  { 2, "level>6" },
  { 3, "level>11" },
  { 4, "level>19" },
  { 5, "isgamereplayed=true" },
  { 6, "keys>1" },
  { 7, "keys>25" },
  { 8, "chips>1" },
  { 9, "chips>25" },
  { 10, "fingerprints>1" },
  { 11, "fingerprints>25" },
  { 12, "rank>6" },
  { 13, "rank>8" },
  { 14, "rank>12" },
  { 15, "rank>15" },
  { 16, "unlimitedscore>1000000" },
  { 17, "unlimitedscore>5000000" },
  { -1, 0 } };
