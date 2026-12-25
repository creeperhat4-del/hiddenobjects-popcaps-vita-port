// native/mpine/hogtroph.c (every gf hidden object game, by symlink): Vita trophies from the game's own saves (2026-12-24).
// These games write each player's whole progress as XML text (save<N>.mse, in mpi and mpveg <name>.mse): one element "...playerprofile a="1" b="true" ...".
// Every time the game has written such a file (win32.c CloseHandle -> game_file_written), and once at the start for the files already there, the
// conditions of game_trophies[] (made from native/<game>/trophies.txt by hogtroph.py) are compared with it. Only reads; the game's logic is not touched.
// A condition: terms joined by '&'; term = name op value; op = '=' (same text), '>' (number at least), '<' (number at most), '#' (at least so many entries in a list a;b;c or a,b,c);
// value "max:<other>" = the number in another field of the same save.
#include "../common.h"
#include "host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
void trophy_unlock(int id);
typedef struct { int id; const char *cond; } hog_trophy;
extern const hog_trophy game_trophies[] __attribute__((weak)); // ends with id -1
static u8 got_[256];
static const char *attr(const char *p, const char *e, const char *n, int l, int *vl) { for (const char *q = p; q < e && (q = memchr(q, n[0], (size_t)(e - q))); q++) {
    if (q + l + 2 < e && !memcmp(q, n, (size_t)l) && q[l] == '=' && q[l + 1] == '"' && (q == p || q[-1] == ' ' || q[-1] == '\n' || q[-1] == '\t')) { const char *v = q + l + 2, *z = memchr(v, '"', (size_t)(e - v)); if (!z) return 0; *vl = (int)(z - v); return v; } } return 0; }
static double num(const char *v, int l) { char b[40]; snprintf(b, sizeof b, "%.*s", l < 39 ? l : 39, v); return atof(b); }
int hog_cond(const char *c, const char *p, const char *e) { while (*c) { int n = (int)strcspn(c, "=><#"), t = (int)strcspn(c, "&"), l = 0; if (n >= t) return 0;
    const char *v = attr(p, e, c, n, &l), *w = c + n + 1; const int wl = t - n - 1; if (!v) return 0; char want[80]; snprintf(want, sizeof want, "%.*s", wl < 79 ? wl : 79, w);
    if (c[n] == '=') { if (l != wl || memcmp(v, w, (size_t)l)) return 0; }
    else { double a, b; if (c[n] == '#') { int k = 0, in = 0; for (int i = 0; i < l; i++) { const int s = v[i] == ',' || v[i] == ';' || v[i] == ' ' || v[i] == '|'; if (!s && !in) k++; in = !s; } a = k; } else a = num(v, l);
      if (!strncmp(want, "max:", 4)) { int m = 0; const char *x = attr(p, e, want + 4, (int)strlen(want + 4), &m); if (!x) return 0; b = num(x, m); } else b = atof(want); if (c[n] == '<' ? a > b : a < b) return 0; }
    c += t; if (*c == '&') c++; } return 1; }
static void check(const char *path) { FILE *f = fopen(path, "rb"); if (!f) return; static char b[65536]; const size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0;
  const char *p = strstr(b, "playerprofile "); if (!p) return; p += 13; const char *e = strchr(p, '>'); if (!e) return;
  for (const hog_trophy *t = game_trophies; t->id >= 0; t++) if (t->id < 256 && !got_[t->id] && hog_cond(t->cond, p, e)) { got_[t->id] = 1; fprintf(stderr, "[hogtroph] %d earned (%s)\n", t->id, t->cond); trophy_unlock(t->id); } }
static int is_save(const char *p) { const char *b = strrchr(p, '/'); b = b ? b + 1 : p; const size_t l = strlen(b); return l > 4 && !strcasecmp(b + l - 4, ".mse") && strcasecmp(b, "players.mse") && strcasecmp(b, "highscore.mse"); }
static void walk(const char *d, int depth) { DIR *D = opendir(d); if (!D) return; for (struct dirent *x; (x = readdir(D)); ) { if (x->d_name[0] == '.') continue; char p[600]; snprintf(p, sizeof p, "%s/%s", d, x->d_name); if (is_save(p)) check(p); else if (depth < 4 && !strchr(x->d_name, '.')) walk(p, depth + 1); else if (depth < 4) { DIR *s = opendir(p); if (s) { closedir(s); walk(p, depth + 1); } } } closedir(D); }
void game_file_written(const char *path) { if (game_trophies && is_save(path)) check(path); }
void hog_trophies_start(const char *save) { if (!game_trophies) return; char p[400]; snprintf(p, sizeof p, "%s/data", save); walk(p, 0); }
