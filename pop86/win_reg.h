// ---- registry: keys with full paths ("HKCU\Software\..."), values of any size, kept in <save>/registry.bin
// (FF2 and Pizza Frenzy keep one key per player and find them with RegEnumKeyExA; the high-score tables alone are 100 values)
typedef struct { char *p; } rkey; typedef struct { int k; char n[80]; u32 t, l; u8 *d; } rval;
static rkey *RK; static int nrk, crk; static rval *RV; static int nrv, crv; static int rg_dirty; static char *RH[64];
static void reg_file(char *p, size_t n) { snprintf(p, n, "%s/registry.bin", g_save); }
static int rk_find(const char *p) { for (int i = 0; i < nrk; i++) if (RK[i].p && !strcasecmp(RK[i].p, p)) return i; return -1; }
static int rk_add(const char *p) { int i = rk_find(p); if (i >= 0) return i; const char *s = strrchr(p, '\\'); if (s) { char q[512]; snprintf(q, sizeof q, "%.*s", (int)(s - p), p); rk_add(q); }
  if (nrk == crk) { crk = crk ? crk * 2 : 64; RK = realloc(RK, sizeof *RK * (size_t)crk); } RK[nrk].p = strdup(p); rg_dirty = 1; return nrk++; }
static rval *rv_find(int k, const char *n) { for (int i = 0; i < nrv; i++) if (RV[i].k == k && !strcasecmp(RV[i].n, n)) return &RV[i]; return 0; }
// the path of a handle (a root like 0x80000001 or one of ours) joined with a sub key
static int reg_path(u32 h, u32 sub, char *o, size_t n) { const char *b; static const char *root[] = { "HKCR", "HKCU", "HKLM", "HKU", "HKPD", "HKCC" };
  if (h >= 0x80000000u && h <= 0x80000005u) b = root[h - 0x80000000u]; else if (h >= 0x5000 && h < 0x5000 + 64 * 4 && RH[(h - 0x5000) / 4]) b = RH[(h - 0x5000) / 4]; else return 0;
  const char *s = sub ? STR(sub) : ""; while (*s == '\\') s++; snprintf(o, n, *s ? "%s\\%s" : "%s", b, s); size_t l = strlen(o); while (l && o[l - 1] == '\\') o[--l] = 0; return 1; }
static u32 rh_new(const char *p) { for (int i = 0; i < 64; i++) if (!RH[i]) { RH[i] = strdup(p); return 0x5000 + 4 * (u32)i; } return 0; }
static void reg_load(void) { char p[600]; reg_file(p, sizeof p); FILE *f = fopen(p, "rb"); if (!f) return; char m[4]; u32 nk = 0, nv = 0;
  if (fread(m, 4, 1, f) == 1 && !memcmp(m, "PRG2", 4) && fread(&nk, 4, 1, f) == 1) { for (u32 i = 0; i < nk; i++) { u16 l = 0; char q[512]; if (fread(&l, 2, 1, f) != 1 || l >= sizeof q || fread(q, 1, l, f) != l) goto bad; q[l] = 0; rk_add(q); }
    if (fread(&nv, 4, 1, f) != 1) goto bad; for (u32 i = 0; i < nv; i++) { rval v; memset(&v, 0, sizeof v); u16 l = 0; if (fread(&v.k, 4, 1, f) != 1 || fread(&l, 2, 1, f) != 1 || l >= sizeof v.n || fread(v.n, 1, l, f) != l || fread(&v.t, 4, 1, f) != 1 || fread(&v.l, 4, 1, f) != 1 || v.l > (1u << 20)) goto bad;
      v.d = malloc(v.l + 1); if (fread(v.d, 1, v.l, f) != v.l) { free(v.d); goto bad; } if (v.k < 0 || v.k >= nrk) { free(v.d); continue; } if (nrv == crv) { crv = crv ? crv * 2 : 256; RV = realloc(RV, sizeof *RV * (size_t)crv); } RV[nrv++] = v; } }
  else lg("[reg] %s is from an older version; starting with an empty registry\n", p);
bad: fclose(f); rg_dirty = 0; }
// saving: the file is built in memory on the game's thread (microseconds) and written by a background thread,
// because a card write on RegCloseKey stalled the game 50-160 ms on the Vita; reg_flush (on exit) writes the last one itself
#include <pthread.h>
static pthread_mutex_t rg_mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t rg_cv = PTHREAD_COND_INITIALIZER; static u8 *rg_buf; static size_t rg_len; static int rg_busy, rg_thr;
typedef struct { u8 *b; size_t n, c; } rgb_t; static void rgb_put(rgb_t *o, const void *d, size_t n) { if (o->n + n > o->c) { o->c = (o->n + n) * 2 + 4096; o->b = realloc(o->b, o->c); } memcpy(o->b + o->n, d, n); o->n += n; }
static void sv_poke(void);
static void reg_write(const u8 *d, size_t n) { char p[600], t[610]; reg_file(p, sizeof p); snprintf(t, sizeof t, "%s.new", p); FILE *f = fopen(t, "wb"); if (!f) return; int ok = fwrite(d, 1, n, f) == n; if (!fclose(f) && ok) { remove(p); rename(t, p); sv_poke(); } }
static void *rg_thread(void *u) { (void)u; pthread_mutex_lock(&rg_mx); for (;;) { while (!rg_buf) pthread_cond_wait(&rg_cv, &rg_mx); u8 *d = rg_buf; size_t n = rg_len; rg_buf = 0; rg_busy = 1; pthread_mutex_unlock(&rg_mx);
    reg_write(d, n); free(d); pthread_mutex_lock(&rg_mx); rg_busy = 0; pthread_cond_broadcast(&rg_cv); } return 0; }
static void reg_build(rgb_t *o) { rgb_put(o, "PRG2", 4); u32 n = (u32)nrk; rgb_put(o, &n, 4);
  // deleted keys stay as empty slots so value key numbers keep pointing to the right key
  for (int i = 0; i < nrk; i++) { const char *q = RK[i].p ? RK[i].p : "\\deleted"; u16 l = (u16)strlen(q); rgb_put(o, &l, 2); rgb_put(o, q, l); }
  n = (u32)nrv; rgb_put(o, &n, 4); for (int i = 0; i < nrv; i++) { u16 l = (u16)strlen(RV[i].n); rgb_put(o, &RV[i].k, 4); rgb_put(o, &l, 2); rgb_put(o, RV[i].n, l); rgb_put(o, &RV[i].t, 4); rgb_put(o, &RV[i].l, 4); rgb_put(o, RV[i].d, RV[i].l); } }
static void reg_save(void) { if (!rg_dirty) return; rg_dirty = 0; rgb_t o = { 0 }; reg_build(&o); if (getenv("POP_REGSYNC")) { reg_write(o.b, o.n); free(o.b); return; }
  pthread_mutex_lock(&rg_mx); if (!rg_thr) { pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 64 << 10); if (!pthread_create(&t, &a, rg_thread, 0)) { pthread_detach(t); rg_thr = 1; } pthread_attr_destroy(&a); }
  if (!rg_thr) { pthread_mutex_unlock(&rg_mx); reg_write(o.b, o.n); free(o.b); return; }
  free(rg_buf); rg_buf = o.b; rg_len = o.n; pthread_cond_signal(&rg_cv); pthread_mutex_unlock(&rg_mx); }
// on exit: wait for the writer, then write what is still waiting (and anything changed since) on this thread
static void reg_flush(void) { pthread_mutex_lock(&rg_mx); while (rg_busy) pthread_cond_wait(&rg_cv, &rg_mx); u8 *d = rg_buf; size_t n = rg_len; rg_buf = 0; rg_busy = 1; pthread_mutex_unlock(&rg_mx);
  if (rg_dirty) { free(d); rg_dirty = 0; rgb_t o = { 0 }; reg_build(&o); d = o.b; n = o.n; } if (d) { reg_write(d, n); free(d); } }
W(RegOpenKeyExA) { char p[512]; if (!reg_path(ARG(0), ARG(1), p, sizeof p)) RET(6, 5); if (rk_find(p) < 0 && strchr(p, '\\')) { if (g_trace) lg("[reg] no key %s\n", p); RET(2, 5); } u32 h = rh_new(p); if (!h) RET(8, 5); M32(ARG(4)) = h; RET(0, 5); }
W(RegOpenKeyA) { char p[512]; if (!reg_path(ARG(0), ARG(1), p, sizeof p)) RET(6, 3); if (rk_find(p) < 0 && strchr(p, '\\')) RET(2, 3); u32 h = rh_new(p); if (!h) RET(8, 3); M32(ARG(2)) = h; RET(0, 3); }
W(RegCreateKeyExA) { char p[512]; if (!reg_path(ARG(0), ARG(1), p, sizeof p)) RET(6, 9); int had = rk_find(p) >= 0; if (strchr(p, '\\')) rk_add(p); u32 h = rh_new(p); if (!h) RET(8, 9); M32(ARG(7)) = h; if (ARG(8)) M32(ARG(8)) = had ? 2 : 1; RET(0, 9); }
W(RegCloseKey) { u32 h = ARG(0); if (h >= 0x5000 && h < 0x5000 + 64 * 4) { free(RH[(h - 0x5000) / 4]); RH[(h - 0x5000) / 4] = 0; } reg_save(); RET(0, 1); }
W(RegQueryValueExA) { char p[512]; const char *s = ARG(1) ? STR(ARG(1)) : ""; rval *v = reg_path(ARG(0), 0, p, sizeof p) ? rv_find(rk_find(p), s) : 0; if (!v) { if (g_trace) lg("[reg] %s\\%s?\n", p, s); RET(2, 6); } if (g_trace > 1) lg("[reg] %s\\%s = %x (%u bytes)\n", p, s, v->l >= 4 ? *(u32 *)v->d : 0, v->l);
  if (ARG(3)) M32(ARG(3)) = v->t; u32 l = ARG(5) ? M32(ARG(5)) : 0; if (ARG(5)) M32(ARG(5)) = v->l; if (ARG(4)) { if (l < v->l) RET(234, 6); memcpy(G + ARG(4), v->d, v->l); } RET(0, 6); }
// every value the game writes goes to game_reg_set (weak; native/<game>/: trophies watch progress values); POP_REGLOG=1 (PC) logs them
void game_reg_set(const char *name, u32 type, const u8 *data, u32 len) __attribute__((weak));
W(RegSetValueExA) { char p[512]; const char *s = ARG(1) ? STR(ARG(1)) : ""; if (!reg_path(ARG(0), 0, p, sizeof p)) RET(6, 6); int k = rk_add(p); rval *v = rv_find(k, s);
  if (!v) { if (nrv == crv) { crv = crv ? crv * 2 : 256; RV = realloc(RV, sizeof *RV * (size_t)crv); } v = &RV[nrv++]; memset(v, 0, sizeof *v); v->k = k; snprintf(v->n, sizeof v->n, "%s", s); }
  free(v->d); v->t = ARG(3); v->l = ARG(5); v->d = malloc(v->l + 1); memcpy(v->d, G + ARG(4), v->l); v->d[v->l] = 0; rg_dirty = 1;
#ifndef __vita__
  { static int lg_ = -1; if (lg_ < 0) lg_ = getenv("POP_REGLOG") != 0; if (lg_) fprintf(stderr, "[regset] %s = %s\n", s, v->t == 1 ? (const char *)v->d : v->t == 4 && v->l == 4 ? (snprintf(p, sizeof p, "%u", *(u32 *)v->d), p) : "(binary)"); }
#endif
  if (game_reg_set) game_reg_set(s, v->t, v->d, v->l); RET(0, 6); }
static void rk_del(int k) { for (int i = 0; i < nrv; ) if (RV[i].k == k) { free(RV[i].d); RV[i] = RV[--nrv]; } else i++; free(RK[k].p); RK[k].p = 0; rg_dirty = 1; }
W(RegDeleteKeyA) { char p[512]; if (!reg_path(ARG(0), ARG(1), p, sizeof p)) RET(6, 2); int k = rk_find(p); if (k < 0) RET(2, 2); size_t l = strlen(p);
  for (int i = 0; i < nrk; i++) if (RK[i].p && !strncasecmp(RK[i].p, p, l) && RK[i].p[l] == '\\') rk_del(i); rk_del(k); RET(0, 2); }
W(RegDeleteValueA) { char p[512]; if (!reg_path(ARG(0), 0, p, sizeof p)) RET(6, 2); rval *v = rv_find(rk_find(p), ARG(1) ? STR(ARG(1)) : ""); if (!v) RET(2, 2); free(v->d); *v = RV[--nrv]; rg_dirty = 1; RET(0, 2); }
// sub keys come in alphabetical order, as Windows gives them
static int rk_cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
W(RegEnumKeyExA) { char p[512]; if (!reg_path(ARG(0), 0, p, sizeof p)) RET(6, 8); size_t l = strlen(p); const char **sub = malloc(sizeof *sub * (size_t)(nrk + 1)); int n = 0;
  for (int i = 0; i < nrk; i++) if (RK[i].p && !strncasecmp(RK[i].p, p, l) && RK[i].p[l] == '\\' && !strchr(RK[i].p + l + 1, '\\')) sub[n++] = RK[i].p + l + 1;
  qsort(sub, (size_t)n, sizeof *sub, rk_cmp); u32 ix = ARG(1); if (ix >= (u32)n) { free(sub); RET(259, 8); } u32 z = (u32)strlen(sub[ix]), cap = M32(ARG(3));
  if (z + 1 > cap) { free(sub); RET(234, 8); } memcpy(G + ARG(2), sub[ix], z + 1); M32(ARG(3)) = z; free(sub); RET(0, 8); }
W(RegEnumValueA) { char p[512]; if (!reg_path(ARG(0), 0, p, sizeof p)) RET(6, 8); int k = rk_find(p); u32 ix = ARG(1), j = 0; for (int i = 0; i < nrv; i++) if (RV[i].k == k && j++ == ix) { rval *v = &RV[i]; u32 z = (u32)strlen(v->n);
    if (z + 1 > M32(ARG(3))) RET(234, 8); memcpy(G + ARG(2), v->n, z + 1); M32(ARG(3)) = z; if (ARG(5)) M32(ARG(5)) = v->t; if (ARG(7)) { u32 cap = M32(ARG(7)); M32(ARG(7)) = v->l; if (ARG(6)) { if (cap < v->l) RET(234, 8); memcpy(G + ARG(6), v->d, v->l); } } RET(0, 8); }
  RET(259, 8); }
// ---- for the game's native code (native/<game>/): read and change the registry once it is loaded (game_reg_loaded, after reg_load)
void game_reg_loaded(void) __attribute__((weak));
// the names of a key's direct sub keys (e.g. a game's players), at most max of 64 characters each; returns how many
int reg_subkeys(const char *key, char (*o)[64], int max) { size_t l = strlen(key); int n = 0;
  for (int i = 0; i < nrk && n < max; i++) if (RK[i].p && !strncasecmp(RK[i].p, key, l) && RK[i].p[l] == '\\' && !strchr(RK[i].p + l + 1, '\\')) snprintf(o[n++], 64, "%s", RK[i].p + l + 1);
  return n; }
// a key and everything under it get a new name (no-op if the new name exists already); 1 if renamed
int reg_key_rename(const char *from, const char *to) { if (rk_find(to) >= 0 || rk_find(from) < 0) return 0; size_t l = strlen(from);
  for (int i = 0; i < nrk; i++) if (RK[i].p && !strncasecmp(RK[i].p, from, l) && (RK[i].p[l] == 0 || RK[i].p[l] == '\\')) { char q[512]; snprintf(q, sizeof q, "%s%s", to, RK[i].p + l); free(RK[i].p); RK[i].p = strdup(q); }
  rg_dirty = 1; return 1; }
// string values under key (and its sub keys) whose name ends in suffix and whose text is from become to; returns how many
int reg_str_replace(const char *key, const char *suffix, const char *from, const char *to) { size_t l = strlen(key), ls = strlen(suffix); int n = 0;
  for (int i = 0; i < nrv; i++) { rval *v = &RV[i]; const char *p = RK[v->k].p; size_t ln = strlen(v->n); if (!p || strncasecmp(p, key, l) || (p[l] && p[l] != '\\') || v->t != 1 || ln < ls || strcasecmp(v->n + ln - ls, suffix) || strcmp((const char *)v->d, from)) continue;
    free(v->d); v->l = (u32)strlen(to) + 1; v->d = malloc(v->l + 1); memcpy(v->d, to, v->l); n++; rg_dirty = 1; }
  return n; }
void reg_commit(void) { reg_save(); }
// ---- save backups (the user, 2026-12-23: "add save backup"; as in the Bejeweled 3 port). About 10 s after the game last wrote its
// save (registry.bin, or a file of its own in the save folder), a background thread copies every file of the save folder (not *.log,
// *.new, test screenshots *.bmp) into <save>/backup/1 with list.txt (name, size, FNV-1a 64 of each); older copies move to 2 and 3. At the start, sv_check()
// leaves the save alone unless registry.bin is missing or unreadable (a save cut short by closing the game or a flat battery):
// then registry.bin.new (a write cut between its last two steps) or the newest backup whose files all match its list is put back.
#include <dirent.h>
static volatile u64 sv_due; static int sv_thr; static pthread_mutex_t sv_mx = PTHREAD_MUTEX_INITIALIZER;
static int reg_ok(const char *p) { FILE *f = fopen(p, "rb"); if (!f) return 0; char m[4]; u32 nk = 0, nv = 0; int ok = 0;
  if (fread(m, 4, 1, f) != 1 || memcmp(m, "PRG2", 4) || fread(&nk, 4, 1, f) != 1 || nk > 100000) goto out;
  for (u32 i = 0; i < nk; i++) { u16 l; if (fread(&l, 2, 1, f) != 1 || fseek(f, l, SEEK_CUR)) goto out; }
  if (fread(&nv, 4, 1, f) != 1 || nv > 1000000) goto out;
  for (u32 i = 0; i < nv; i++) { s32 k; u16 l; u32 t, vl; if (fread(&k, 4, 1, f) != 1 || fread(&l, 2, 1, f) != 1 || fseek(f, l, SEEK_CUR) || fread(&t, 4, 1, f) != 1 || fread(&vl, 4, 1, f) != 1 || vl > (1u << 20) || fseek(f, vl, SEEK_CUR)) goto out; }
  { long at = ftell(f); fseek(f, 0, SEEK_END); ok = ftell(f) == at; }
out: fclose(f); return ok; }
static u64 sv_hash(const char *p, long *size) { FILE *f = fopen(p, "rb"); if (!f) return 0; u64 x = 1469598103934665603ull; u8 b[4096]; size_t n; long s = 0;
  while ((n = fread(b, 1, sizeof b, f)) > 0) { for (size_t i = 0; i < n; i++) x = (x ^ b[i]) * 1099511628211ull; s += (long)n; } fclose(f); *size = s; return x; }
static int sv_copy(const char *a, const char *b) { FILE *f = fopen(a, "rb"); if (!f) return 0; FILE *g = fopen(b, "wb"); if (!g) { fclose(f); return 0; } u8 buf[4096]; size_t n; int ok = 1;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) if (fwrite(buf, 1, n, g) != n) ok = 0; fclose(f); if (fclose(g)) ok = 0; return ok; }
static int sv_skip(const char *n) { size_t l = strlen(n); return n[0] == '.' || (l > 4 && (!strcasecmp(n + l - 4, ".log") || !strcasecmp(n + l - 4, ".new") || !strcasecmp(n + l - 4, ".bmp"))); }
// one line of list.txt: "<name> <size> <hash>", split from the right: names may hold spaces (gf games: "Escape Rosecliff Island", 2026-12-24).
// A line that is not complete (the list was cut short) counts as a file that cannot match: that backup is not used.
static int sv_line(FILE *L, char nm[256], long *s, unsigned long long *h) { char b[420]; do { if (!fgets(b, sizeof b, L)) return 0; } while (b[0] == '\n' || b[0] == '\r'); size_t l = strlen(b); const int whole = l && b[l - 1] == '\n'; while (l && (b[l - 1] == '\n' || b[l - 1] == '\r')) b[--l] = 0;
  *s = -2; *h = 0; char *q = strrchr(b, ' '), *e; if (q) { *q = 0; char *z = strrchr(b, ' '); if (z) { *z = 0; const long n = strtol(z + 1, &e, 10); const int ok = z[1] && !*e && whole && strlen(q + 1) == 16; const unsigned long long v = strtoull(q + 1, &e, 16); if (ok && !*e) { *s = n; *h = v; } } }
  snprintf(nm, 256, "%s", b); return 1; }
static void sv_rmdir(const char *d) { DIR *o = opendir(d); if (o) { struct dirent *e; char p[700]; struct stat st; while ((e = readdir(o))) { if (e->d_name[0] == '.') continue; snprintf(p, sizeof p, "%s/%s", d, e->d_name); if (!stat(p, &st) && S_ISDIR(st.st_mode)) sv_rmdir(p); else remove(p); } closedir(o); } rmdir(d); }
// (a game's weak game_save_subdirs(): folders of the save folder whose files are saves too, e.g. Chuzzle's "Profiles"; copied with their
// subfolders, 3 levels deep, names in list.txt with their folders. Other games: only the save folder's own files, as before)
const char *const *game_save_subdirs(void) __attribute__((weak));
static void sv_mkparents(const char *p) { char t[700]; snprintf(t, sizeof t, "%s", p); for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(t, 0755); *q = '/'; } }
static int sv_tree(const char *rel, int depth, const char *d1, FILE *L) { char p[700], q[700], r[512]; snprintf(p, sizeof p, "%s/%s", g_save, rel); DIR *o = opendir(p); if (!o) return 0; struct dirent *e; int n = 0;
  while ((e = readdir(o))) { if (e->d_name[0] == '.') continue; snprintf(r, sizeof r, "%s/%s", rel, e->d_name); snprintf(p, sizeof p, "%s/%s", g_save, r); struct stat st; if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (depth < 5) n += sv_tree(r, depth + 1, d1, L); continue; }
    size_t l = strlen(e->d_name); if (!S_ISREG(st.st_mode) || (l > 4 && !strcmp(e->d_name + l - 4, ".new"))) continue;
    snprintf(q, sizeof q, "%s/%s", d1, r); sv_mkparents(q); if (!sv_copy(p, q)) continue; long s = 0; u64 h = sv_hash(q, &s); fprintf(L, "%s %ld %016llx\n", r, s, (unsigned long long)h); n++; }
  closedir(o); return n; }
// nothing changed since backup 1 (and its files still match its list): no new backup. The games write their options at every start; three starts
// without playing pushed every older save out, and the card work held up the first menu pictures (aa1 on the Vita: 0.2-0.5 s each, 2026-12-24)
static int sv_good(int i);
static int sv_count(const char *rel, int depth) { char p[700], r[512]; snprintf(p, sizeof p, "%s/%s", g_save, rel); DIR *o = opendir(p); if (!o) return 0; struct dirent *e; int n = 0;
  while ((e = readdir(o))) { if (e->d_name[0] == '.') continue; snprintf(r, sizeof r, "%s/%s", rel, e->d_name); snprintf(p, sizeof p, "%s/%s", g_save, r); struct stat st; if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (depth < 5) n += sv_count(r, depth + 1); continue; } size_t l = strlen(e->d_name); if (S_ISREG(st.st_mode) && !(l > 4 && !strcmp(e->d_name + l - 4, ".new"))) n++; }
  closedir(o); return n; } // (the files sv_tree copies)
static int sv_same(void) { char p[700], nm[256]; snprintf(p, sizeof p, "%s/backup/1/list.txt", g_save); FILE *L = fopen(p, "r"); if (!L) return 0; long s; unsigned long long h; int ok = 1, n = 0;
  while (ok && sv_line(L, nm, &s, &h)) { long s2 = -1; snprintf(p, sizeof p, "%s/%s", g_save, nm); if (sv_hash(p, &s2) != h || s2 != s) ok = 0; n++; } fclose(L); if (!ok || !n) return 0;
  DIR *o = opendir(g_save); if (!o) return 0; struct dirent *e; while ((e = readdir(o))) { if (sv_skip(e->d_name)) continue; snprintf(p, sizeof p, "%s/%s", g_save, e->d_name); struct stat st; if (!stat(p, &st) && S_ISREG(st.st_mode)) n--; } closedir(o);
  if (game_save_subdirs) for (const char *const *sd = game_save_subdirs(); sd && *sd; sd++) n -= sv_count(*sd, 1); return n == 0 && sv_good(1); }
static void sv_backup(void) { if (sv_same()) { lg("[save] nothing changed since backup 1\n"); return; } char b[600], d1[620], d2[620], p[700], q[700]; snprintf(b, sizeof b, "%s/backup", g_save); mkdir(b, 0755); sv_dirty();
  snprintf(d1, sizeof d1, "%s/3", b); sv_rmdir(d1); for (int i = 2; i >= 1; i--) { snprintf(d1, sizeof d1, "%s/%d", b, i); snprintf(d2, sizeof d2, "%s/%d", b, i + 1); rename(d1, d2); }
  snprintf(d1, sizeof d1, "%s/1", b); mkdir(d1, 0755); snprintf(p, sizeof p, "%s/list.txt", d1); FILE *L = fopen(p, "w"); if (!L) return; int n = 0;
  DIR *o = opendir(g_save); if (o) { struct dirent *e; while ((e = readdir(o))) { if (sv_skip(e->d_name)) continue; snprintf(p, sizeof p, "%s/%s", g_save, e->d_name); struct stat st; if (stat(p, &st) || !S_ISREG(st.st_mode)) continue;
      snprintf(q, sizeof q, "%s/%s", d1, e->d_name); if (!sv_copy(p, q)) continue; long s = 0; u64 h = sv_hash(q, &s); fprintf(L, "%s %ld %016llx\n", e->d_name, s, (unsigned long long)h); n++; } closedir(o); }
  if (game_save_subdirs) for (const char *const *sd = game_save_subdirs(); sd && *sd; sd++) n += sv_tree(*sd, 1, d1, L);
  fclose(L); lg("[save] backup of %d files\n", n); }
static void sv_run(void) { pthread_mutex_lock(&rg_mx); while (rg_busy || rg_buf) pthread_cond_wait(&rg_cv, &rg_mx); rg_busy = 1; pthread_mutex_unlock(&rg_mx); // (not while registry.bin is written)
  sv_backup(); pthread_mutex_lock(&rg_mx); rg_busy = 0; pthread_cond_broadcast(&rg_cv); pthread_mutex_unlock(&rg_mx); }
static void *sv_thread(void *u) { (void)u; for (;;) { usleep(500000); u64 d = sv_due; if (!d || host_tick() < d) continue; pthread_mutex_lock(&sv_mx); if (sv_due == d) { sv_due = 0; pthread_mutex_unlock(&sv_mx); sv_run(); } else pthread_mutex_unlock(&sv_mx); } return 0; }
static void sv_poke(void) { pthread_mutex_lock(&sv_mx); sv_due = host_tick() + 10000000ull;
  if (!sv_thr) { pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 64 << 10); if (!pthread_create(&t, &a, sv_thread, 0)) { pthread_detach(t); sv_thr = 1; } pthread_attr_destroy(&a); }
  pthread_mutex_unlock(&sv_mx); }
static void sv_final(void) { pthread_mutex_lock(&sv_mx); int due = sv_due != 0; sv_due = 0; pthread_mutex_unlock(&sv_mx); if (due) sv_backup(); } // (on exit, after reg_flush)
static int sv_restore(int i) { char d[620], p[700], q[700], nm[256]; snprintf(d, sizeof d, "%s/backup/%d", g_save, i); snprintf(p, sizeof p, "%s/list.txt", d); FILE *L = fopen(p, "r"); if (!L) return 0;
  long s; unsigned long long h; int ok = 1, n = 0, reg = 0; while (sv_line(L, nm, &s, &h)) { long s2 = 0; snprintf(q, sizeof q, "%s/%s", d, nm); if (sv_hash(q, &s2) != h || s2 != s) ok = 0; n++; if (!strcasecmp(nm, "registry.bin") && !reg_ok(q)) ok = 0; reg |= !strcasecmp(nm, "registry.bin"); }
  if (!ok || !n || !reg) { fclose(L); return 0; } rewind(L);
  while (sv_line(L, nm, &s, &h)) { snprintf(p, sizeof p, "%s/%s", d, nm); snprintf(q, sizeof q, "%s/%s", g_save, nm); sv_mkparents(q); sv_copy(p, q); } fclose(L); return 1; }
static int sv_has_reg(void) { char p[620], nm[256]; long s; unsigned long long h; for (int i = 1; i <= 3; i++) { snprintf(p, sizeof p, "%s/backup/%d/list.txt", g_save, i);
    FILE *L = fopen(p, "r"); if (!L) continue; int r = 0; while (!r && sv_line(L, nm, &s, &h)) r = !strcasecmp(nm, "registry.bin"); fclose(L); if (r) return 1; }
  return 0; }
// ---- the game's own save files (2026-12-24, Chuzzle: its saves are text files in Profiles/, no registry.bin). A game's weak
// game_save_file_ok(rel, d, n) judges one file (rel as in list.txt, e.g. "Profiles/config.cfg"; d = 0: the file is missing): 0 = damaged
// (or must not be missing). Run once, after the leftover .new are dealt with and before the game reads anything (win32.c CreateFileA):
// each file of the newest backup whose files all match its list is judged; a bad one is put back from that backup if the backup's copy
// passes the same test (written as .new, then renamed). Nothing else is touched: files newer than the backup stay as they are.
int game_save_file_ok(const char *rel, const u8 *d, long n) __attribute__((weak));
int save_file_exists(const char *rel) { char p[700]; struct stat st; snprintf(p, sizeof p, "%s/%s", g_save, rel); return !stat(p, &st); }
static u8 *sv_read(const char *p, long *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
  u8 *b = l >= 0 && l < (16 << 20) ? malloc((size_t)l + 1) : 0; if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = 0; } fclose(f); if (b) *n = l; return b; }
static int sv_good(int i) { char d[620], p[700], q[700], nm[256]; snprintf(d, sizeof d, "%s/backup/%d", g_save, i); snprintf(p, sizeof p, "%s/list.txt", d); FILE *L = fopen(p, "r"); if (!L) return 0;
  long s; unsigned long long h; int ok = 1, n = 0; while (sv_line(L, nm, &s, &h)) { long s2 = -1; snprintf(q, sizeof q, "%s/%s", d, nm); if (sv_hash(q, &s2) != h || s2 != s) ok = 0; n++; }
  fclose(L); return ok && n; }
static void sv_files_check(void) { if (!game_save_file_ok) return; int i = 1; while (i <= 3 && !sv_good(i)) i++;
  char d[620], p[700], q[700], t[710], nm[256]; long s; unsigned long long h; int bad = 0, fixed = 0;
  if (i > 3) { struct stat st; snprintf(p, sizeof p, "%s/backup/1/list.txt", g_save); if (!stat(p, &st)) lg("[save] files: no usable backup to check them against\n"); return; } // (silent for a new player: no backup yet)
  snprintf(d, sizeof d, "%s/backup/%d", g_save, i); snprintf(p, sizeof p, "%s/list.txt", d); FILE *L = fopen(p, "r"); if (!L) return;
  while (sv_line(L, nm, &s, &h)) { if (!strcasecmp(nm, "registry.bin")) continue; snprintf(q, sizeof q, "%s/%s", g_save, nm);
    long n = 0; u8 *live = sv_read(q, &n); const int had = live != 0; int ok = game_save_file_ok(nm, live, had ? n : 0); free(live); if (ok) continue; bad++;
    snprintf(p, sizeof p, "%s/%s", d, nm); long bn = 0; u8 *b = sv_read(p, &bn); const int bhad = b != 0; int bok = bhad && game_save_file_ok(nm, b, bn); free(b);
    if (!bok && !n && bhad && !bn) { bad--; continue; } // (empty or missing here and empty in the backup: the game has not filled it yet, e.g. a high-score table; it makes it again)
    int j = i; for (int k = i + 1; !bok && k <= 3; k++) if (sv_good(k)) { snprintf(p, sizeof p, "%s/backup/%d/%s", g_save, k, nm); bn = 0; b = sv_read(p, &bn); bok = b && game_save_file_ok(nm, b, bn); free(b); if (bok) j = k; } // (an older backup's copy)
    if (!bok) { lg("[save] %s %s; no backup has a good copy: left alone\n", nm, had ? "damaged" : "missing"); continue; }
    snprintf(t, sizeof t, "%s.new", q); sv_mkparents(q);
    if (sv_copy(p, t) && !rename(t, q)) { fixed++; lg("[save] %s %s: put back from backup %d\n", nm, had ? "damaged" : "missing", j); }
    else { remove(t); lg("[save] %s %s: could not be put back\n", nm, had ? "damaged" : "missing"); } }
  fclose(L); lg("[save] files checked against backup %d: %s\n", i, bad ? (fixed == bad ? "repaired" : "some left damaged") : "all fine"); }
static void sv_check(void) { char p[600], t[610]; reg_file(p, sizeof p); snprintf(t, sizeof t, "%s.new", p); struct stat st; int have = !stat(p, &st);
  if (have && reg_ok(p)) { remove(t); return; } // (the normal case: nothing to do)
  if (reg_ok(t)) { remove(p); rename(t, p); lg("[save] registry.bin %s: the last write (registry.bin.new) put in its place\n", have ? "unreadable" : "missing"); return; }
  if (!have) { char b[620]; snprintf(b, sizeof b, "%s/backup/1/list.txt", g_save); if (stat(b, &st)) return; } // (a new player: no save, no backup)
  if (!have && !sv_has_reg()) return; // (a game that keeps no registry.bin at all, e.g. Chuzzle: its own files are checked by sv_files_check)
  for (int i = 1; i <= 3; i++) if (sv_restore(i)) { lg("[save] registry.bin %s: backup %d put back\n", have ? "unreadable" : "missing", i); return; }
  lg("[save] registry.bin %s and no usable backup\n", have ? "unreadable" : "missing"); }
