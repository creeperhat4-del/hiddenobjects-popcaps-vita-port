// hogpad.c: the controller's targets for every gf hidden object game (pad.h), read from the running game's widget tree.
// One file for all of them (native/<game>/hogpad.c is a link): nothing per game is typed in. The classes are recognised by their RTTI
// names, the two layouts (mpi and mpveg: 0x1c more in every control) by the button's own code, the root by its class in the static data.
// The walk is the game's own picking walk (xuiPickingTraversal; facts and addresses: popcaps2-vita/CATALOGUE.md, "Widget tree"):
// skip a node unless (flags & 5) == 5, follow a "use", children last to first. The hidden items (EyeSpy*) are never targets: a highlight
// on them would solve the scene; while a scene can be played the stick steers the pointer freely instead (game_pad_free).
// PC: POP_HOGLOG=1 prints the tree whenever its shape changes.
#include "../common.h"
#include "../../pad_api.h"
#include <stdio.h>
#include <stdlib.h>
enum { K_OTHER = 1, K_BUTTON, K_CONTAINER, K_GROUP, K_USE, K_CHECK, K_SLIDER, K_TILE, K_SPY, K_CONTROL, K_DIALOG, K_LIST, K_ROW };
typedef struct { u32 vt; int kind, search, turn; char name[40]; } cls_t; // (search: a game played with the free pointer; turn: a jigsaw whose pieces a right click turns)
static cls_t C[256]; static int nc; static u32 img_end, delta; static int spy_, over_;
static int in_img(u32 a) { return a >= 0x400000u && a + 4 <= img_end && !(a & 3); }
static int img_ok(void) { if (img_end) return img_end != 1; img_end = 1; if (M16(0x400000u) != 0x5a4d) return 0; u32 pe = 0x400000u + M32(0x40003cu); if (pe > 0x401000u || M32(pe) != 0x4550) return 0;
  img_end = 0x400000u + M32(pe + 0x50); return 1; }
static int has(const char *s, const char *w) { return strstr(s, w) != 0; }
static const cls_t *cls(u32 vt) { for (int i = 0; i < nc; i++) if (C[i].vt == vt) return &C[i];
  if (nc == 256 || !in_img(vt) || !in_img(vt - 4)) return 0;
  cls_t *c = &C[nc]; memset(c, 0, sizeof *c); c->vt = vt; c->kind = K_OTHER; u32 col = M32(vt - 4); if (!in_img(col) || !in_img(col + 16) || M32(col) != 0) return 0;
  u32 td = M32(col + 12), ch = M32(col + 16); if (!in_img(td) || !in_img(ch)) return 0; u32 nb = M32(ch + 8), arr = M32(ch + 12); if (nb > 32 || !in_img(arr)) return 0;
  const char *n = (const char *)&M8(td + 8); if (strncmp(n, ".?AV", 4)) return 0; for (int i = 0; i < 39 && n[4 + i] && n[4 + i] != '@'; i++) c->name[i] = n[4 + i];
  int button = 0, cont = 0, group = 0, use = 0, control = 0, dialog = 0;
  for (u32 i = 0; i < nb; i++) { u32 bd = M32(arr + 4 * i); if (!in_img(bd) || !in_img(M32(bd))) return 0; const char *b = (const char *)&M8(M32(bd) + 12);
    if (!strncmp(b, "xuiButton@", 10)) button = 1; else if (!strncmp(b, "xuiDialog@", 10)) dialog = 1; else if (!strncmp(b, "xuiContainer@", 13)) cont = 1; else if (!strncmp(b, "xuiGroup@", 9)) group = 1; else if (!strncmp(b, "xuiUse@", 7)) use = 1; else if (!strncmp(b, "xuiControl@", 11)) control = 1; }
  const char *m = c->name; const size_t L = strlen(m);
  c->search = cont && (has(m, "SpotDiffGame") || has(m, "PlaceGame") || has(m, "Silhouette") || has(m, "JigSaw") || has(m, "FinalPuzzle") || has(m, "FinaleLevel") || (has(m, "EyeSpy") && !has(m, "Leave"))); // (searching or placing: never a highlight there, the user 2026-12-24)
  c->kind = has(m, "EyeSpy") && !cont && !button ? K_SPY : button ? K_BUTTON : dialog ? K_DIALOG : cont ? K_CONTAINER : group ? K_GROUP : use ? K_USE : !control ? K_OTHER : has(m, "ListBox") ? K_LIST : has(m, "Checkbox") ? K_CHECK : has(m, "Slider") ? K_SLIDER
    : (L > 4 && !strcmp(m + L - 4, "Tile")) || (L > 5 && !strcmp(m + L - 5, "Piece")) || has(m, "TileGameObject") || has(m, "TileRotGameObject") ? K_TILE : K_CONTROL;
  if (button && !delta) { u32 f = M32(vt + 32); if (in_img(f & ~3u)) for (u32 a = f; a < f + 48 && a + 7 < img_end; a++) // "cmp dword [reg + state], 4": the state's offset tells the layout
      if (M8(a) == 0x83 && (M8(a + 1) & 0xf8) == 0xb8 && M8(a + 3) == 0 && M8(a + 4) == 0 && M8(a + 5) == 0 && M8(a + 6) == 4) { delta = M8(a + 2) - 0x88u + 1; break; } }
  if (cont && has(m, "JigSawGame")) { u32 f = M32(vt + 32); if (f >= 0x401000u && f + 0x60 < img_end) for (u32 a = f; a < f + 0x60; a++) if (M8(a) == 0x3c && M8(a + 1) == 4) c->turn = 1; } // (its event handler starts with "is it button 4", cmp al, 4; mpsf's final jigsaw does not)
  if (!strcmp(m, "xuiMPIJigSawGame")) c->turn = 1; // (mpi: the pieces themselves take button 4, xuiMPIJigSawPiece 46edfa, only while held)
  nc++; return c; }
#define D (delta ? delta - 1 : 0)
static int wstr(u32 s_, char *o, int max) { u32 len = M32(s_ + 0x14), cap = M32(s_ + 0x18); o[0] = 0; if (!len || len > 200 || cap < len || cap > 4096) return 0; u32 p = cap >= 8 ? M32(s_ + 4) : s_ + 4; if (p < 0x10000u) return 0; // (std::wstring of VC8: text at +4 (or a pointer), length +0x14, capacity +0x18); lower case
  int i = 0; for (; i < (int)len && i < max - 1; i++) { u32 c = M16(p + 2 * (u32)i); o[i] = c < 128 ? (char)(c >= 'A' && c <= 'Z' ? c + 32 : c) : '?'; } o[i] = 0; return i; }
static int name_of(u32 n, char *o, int max) { return wstr(n + 0x10, o, max); } // (the layout's id)
static int caption(u32 n, char *o, int max) { if (!wstr(n + 0x6c + D, o, max)) return 0; int k = 0; for (int i = 0; o[i];) { int sp = o[i] == ' ' || (u8)o[i] < 32; if (o[i] == '\\' && o[i + 1]) { i += 2; while (o[i] >= '0' && o[i] <= '9') i++; sp = 1; } else i++; if (!sp) o[k++] = o[i - 1]; else if (k && o[k - 1] != ' ') o[k++] = ' '; }
  while (k && o[k - 1] == ' ') k--; o[k] = 0; return k; } // (a button's text; the engine's marks "\\n", "\\h20" become a space)
// the documents: static nodes whose class is xuiDocument / xuiGroup (several: the screens, the dialogs; walked from the last to the first)
static u32 docs[16]; static int nd;
#ifdef MEM_MB
#define HEAP_END ((u32)(MEM_MB) << 20)
#else
#define HEAP_END (64u << 20) // (the smallest guest memory of these games)
#endif
static void find_docs(void) { static int wait; if (wait-- > 0 || !img_ok()) return; wait = 60; int was = nd; nd = 0;
  u32 pe = 0x400000u + M32(0x40003cu), sec = pe + 24 + M16(pe + 20); for (u32 i = 0; i < M16(pe + 6); i++, sec += 40) { if (memcmp(&M8(sec), ".data", 5)) continue; u32 a = 0x400000u + M32(sec + 12), e = a + M32(sec + 8); if (e > img_end) e = img_end;
    for (; a + 0x40 <= e && nd < 16; a += 4) { u32 v = M32(a); if (v < 0x401000u || !in_img(v) || (M32(a + 12) & ~0xffu) || !M32(a + 12)) continue; const cls_t *c = cls(v); if (c && c->kind == K_GROUP) docs[nd++] = a; } }
  if (!nd) { sec = pe + 24 + M16(pe + 20); for (u32 i = 0; i < M16(pe + 6); i++, sec += 40) { if (memcmp(&M8(sec), ".data", 5)) continue; u32 q = 0x400000u + M32(sec + 12), e = q + M32(sec + 8); if (e > img_end) e = img_end; // (mpi, mpveg: the documents are members of the application object, on the heap; a static pointer leads to it)
    for (; q + 4 <= e && !nd; q += 4) { const u32 p = M32(q); if (p < 0x1000000u || p >= HEAP_END - 0x840 || (p & 3) || !in_img(M32(p))) continue; const cls_t *c = cls(M32(p)); if (!c || !has(c->name, "Application")) continue;
      for (u32 a = p + 4; a < p + 0x800 && nd < 16; a += 4) { u32 v = M32(a); if (v < 0x401000u || !in_img(v) || (M32(a + 12) & ~0xffu) || !M32(a + 12)) continue; const cls_t *d = cls(v); if (d && d->kind == K_GROUP) docs[nd++] = a; } } } }
  static int looked; if (nd && !delta && !looked) { looked = 1; sec = pe + 24 + M16(pe + 20); for (u32 i = 0; i < M16(pe + 6); i++, sec += 40) { if (memcmp(&M8(sec), ".rdata", 6)) continue; // (the layout from xuiButton's own class: the containers cannot be walked to a button without it)
    for (u32 a = 0x400000u + M32(sec + 12), e = a + M32(sec + 8); a + 40 <= e && a + 40 <= img_end && !delta; a += 4) { const u32 col = M32(a); if (!in_img(col) || !in_img(col + 16) || M32(col)) continue; const u32 td = M32(col + 12); if (in_img(td) && td + 24 < img_end && !strncmp((const char *)&M8(td + 8), ".?AVxuiButton@", 14)) cls(a + 4); } } }
  if (nd != was) { fprintf(stderr, "[hog] %d documents:", nd); for (int i = 0; i < nd; i++) fprintf(stderr, " %08x (parent %x, flags %x, %u children)", docs[i], M32(docs[i] + 8), M32(docs[i] + 12), (M32(docs[i] + 0x3c) - M32(docs[i] + 0x38)) / 4); fprintf(stderr, "\n"); } }
typedef struct { pad_tgt *t; int n, max; } out_t;
// a dialog by its name: the names of the layout files' dialogs.mse (12 games; lab/dlgnames.py). mpine, aa5, vqa and others build the menu with a plain picture, so that the class of the
// picture does not tell (found by the user in mpine 12-24: the selection stayed on a place of the map behind the open menu). Not here, because maps use them as well: startmission, bonuslevelunlocked, maplocation
static int name_of(u32 n, char *o, int max);
static int dialog_name(u32 n) { char a[40]; const int l = name_of(n, a, 40); if (l < 6 || !strncmp(a, "mainoverlay", 11) || !strcmp(a, "missiondialog")) return 0; if (has(a, "dlg") || has(a, "dialog") || !strncmp(a, "match3_help_db", 14) || has(a, "howto") || !strncmp(a, "help", 4)) return 1;
  static const char *const w[] = { "achievementunlockedpopup", "allspecialitem1found", "allspecialitemsfound", "beginlevel", "beginmission", "cluefound", "continuemission", "endmission", "finaljigsawcomplete", "finaljigsawgamecomplete", "finalminemapcomplete", "finalpuzzlecomplete", "finalpuzzlecompletestage1", "finalpuzzlecompletestage2", "finalpuzzlecompletestage3", "finalpuzzlecompletestage4", "finalpuzzlecorrect", "finalpuzzlelost", "finalpuzzleoutoftime", "finalpuzzletryagain", "finalslidegamecomplete", "finaltilerotcomplete", "findthehiddenkeys", "findthehiddenlocks", "findthehiddenspecialitem1", "findthehiddenspecialitems", "finishbonusgame", "finishunlimited", "firsttimerestartgame", "foundallbadges", "foundallhiddenitems", "foundalllocks", "foundallmagnifyingglass", "foundthebadge", "foundthehiddenitem", "foundthekey", "foundthelock", "foundthemagnifyingglass", "foundthereel", "foundthespecialitem1", "foundthespecialitem2", "gamelost", "ispycomplete", "itemspickedsolve", "jigsawgamewon", "leavegame", "mahjongnomoremoves", "match3nomoremoves", "midwaypuzzlelost", "newplayer", "nextbonusgamelevel", "nextlocation", "perfectinvestigation", "perfectsearchbonus", "rankup", "restartgame", "restartunlimited", "restartunlimitedbonusgame", "selectplayer", "simonsayscorrect", "simonsaysoutoftime", "simonsaystryagain", "skippuzzle", "spotdiffgamedone", "tilegamewon", "timewarning", "unlimitedmodesunlocked", "unlockedbonusgame", "wincontainer", 0 }; for (int i = 0; w[i]; i++) if (w[i][0] == a[0] && !strcmp(w[i], a)) return 1; return 0; }
static int is_dialog(u32 b, u32 e) { for (u32 p = b; p < e; p += 4) { u32 m = M32(p); if (m < 0x10000u || (M32(m + 12) & 5) != 5) continue; const cls_t *c = cls(M32(m)); if (c && (has(c->name, "DialogImage") || has(c->name, "MissionDialog"))) return 1; } return 0; } // (the dialogs are plain containers with a frame picture)
static int auto_, say_, edit_, turn_, del_, hid_, nh_, in_; static u32 h_[64], first_; static u64 t_first; u64 host_us(void); // (hid_, h_: inside a screen that fades; the targets there)
static void hide(u32 id) { if (nh_ < 64) h_[nh_++] = id; }
// (in_: inside a search screen, where only buttons are listed)
static struct { int x, y; u32 id; } sp_[256]; static int nsp;
#ifndef __vita__
u64 host_us(void);
static void spies(u32 n, int x, int y, int depth) { const cls_t *c = n < 0x10000u ? 0 : cls(M32(n)); if (!c || depth > 8 || (M32(n + 12) & 5) != 5) return; // (the scene's items, for the PC test player only)
  static double sp_to = -1; static const char *only; if (sp_to < 0) { const char *v = getenv("POP_HOGSPECIAL"); sp_to = v ? atof(v) : 0; if (sp_to == 1) sp_to = 1e9; only = getenv("POP_HOGONLY"); }
  const int sp = (double)host_us() / 1e6 < sp_to; // (POP_HOGSPECIAL=1, or until that second: only the keys, locks, badges ..., for the trophy counters; POP_HOGONLY=class: only that class)
  if (only && sp ? has(c->name, only) : sp ? has(c->name, "SpecialItem") || has(c->name, "HiddenItem") || has(c->name, "hiLock") || has(c->name, "hiKey") || has(c->name, "mpiKey") || has(c->name, "mpiBadge") || has(c->name, "mpiReel") : has(c->name, "EyeSpyImage")) { if (nsp < 256) { sp_[nsp].x = x + (s32)M32(n + 0x34) / 2; sp_[nsp].y = y + (s32)M32(n + 0x38) / 2; sp_[nsp++].id = n; } return; }
  u32 b, e; if (c->kind == K_USE) { u32 m = M32(n + 0x6c + D); if (m >= 0x10000u) { const cls_t *d = cls(M32(m)); if (d) spies(m, x, y, depth + 1); } return; }
  if (c->kind == K_GROUP) b = M32(n + 0x38), e = M32(n + 0x3c); else if (c->kind == K_CONTAINER || has(c->name, "Objects") || has(c->name, "Area")) b = M32(n + 0x78 + D), e = M32(n + 0x7c + D); else return;
  if (e > b && e - b < 16384 && b >= 0x10000u) for (u32 p = b; p < e; p += 4) { u32 m = M32(p); if (m < 0x10000u) continue; spies(m, x + (s32)M32(m + 0x2c), y + (s32)M32(m + 0x30), depth + 1); } }
void win_mouse(int x, int y); void win_post(u32 msg, u32 w, u32 l); u64 host_us(void);
// POP_HOGAUTO=<seconds before the first click>: plays by itself: the most promising button of the screen, or the scene's items one after another
static int caption(u32 n, char *o, int max); static int name_of(u32 n, char *o, int max);
static void player(const pad_tgt *t, int n, u32 sh) { static double next = -1; static int st, x, y, turn; static u32 was; double now = (double)host_us() / 1e6; if (next < 0) next = atof(getenv("POP_HOGAUTO")); if (now < next) return;
  if (st == 1) { win_post(0x201, 1, (u32)(y << 16 | x)); st = 2; next = now + 0.1; return; } if (st == 2) { win_post(0x202, 0, (u32)(y << 16 | x)); st = 0; next = now + (nsp ? 0.5 : 1.2); return; }
  static const char *const good[] = { "ok", "yes", "continue", "next", "play", "start", "go", "accept", "done", "skip", 0 }, *const bad[] = { "cancel", "no", "quit", "exit", "menu", "help", "option", "score", "back", "change", "hint", "pause", 0 };
  static double typed = -100; if (edit_ && now - typed > 20) { typed = now; for (const char *k = "TEST"; *k; k++) win_post(0x102, (u8)*k, 1); fprintf(stderr, "[hogauto] %.1f typed TEST\n", now); next = now + 0.5; return; } // (a name box: the test player's name)
  if (sh != was) { was = sh; if (!nsp) turn = 0; } int best = -1, bs = -1000000; char a[40], what[40] = ""; static u32 tried[64]; static int nt; if (turn == 0) nt = 0;
  for (int i = 0; i < n; i++) { int s = t[i].w * t[i].h / 100; if (t[i].sub == K_ROW) continue; if (t[i].sub == K_CHECK || t[i].sub == K_SLIDER) s = -500; const cls_t *c = cls(M32(t[i].id)); if (c && has(c->name, "Quit")) s = -9000; if (c && has(c->name, "SceneButton")) s += 2000; if (t[i].w > 500) s = -600; int never = 0;
    if (caption(t[i].id, a, 40)) { for (int k = 0; good[k]; k++) if (!strcmp(a, good[k]) || (k > 1 && has(a, good[k]))) { s += 5000 - k; break; } for (int k = 0; bad[k]; k++) if (!strcmp(a, bad[k]) || (k > 1 && has(a, bad[k]))) { s -= 3000; break; } }
    if (caption(t[i].id, a, 40) && (has(a, "delete") || has(a, "exit") || has(a, "quit") || has(a, "change"))) never = 1; if (never || (c && has(c->name, "Quit"))) continue; // (never: they lose the test player or leave the game)
    if (name_of(t[i].id, a, 40) && !strncmp(a, "dis", 3)) s -= 2500; for (int k = 0; k < nt; k++) if (tried[k] == t[i].id) s -= 20000; if (s > bs) { bs = s; best = i; } }
  if (nsp && (bs < 3000 || turn % 4)) { int i = turn % nsp; x = sp_[i].x; y = sp_[i].y; snprintf(what, 40, "item %d of %d", i, nsp); if (name_of(sp_[i].id, a, 40)) snprintf(what, 40, "item %d of %d %.18s", i, nsp, a); }
  else if (best >= 0) { x = t[best].x; y = t[best].y; if (nt < 64) tried[nt++] = t[best].id; if (!caption(t[best].id, what, 40)) name_of(t[best].id, what, 40); if (nt >= n) nt = 0; } else { x = 400; y = 300; }
  turn++; if (x < 0) x = 0; if (y < 0) y = 0; fprintf(stderr, "[hogauto] %.1f click %d,%d %s\n", now, x, y, what); win_mouse(x, y); win_post(0x200, 0, (u32)(y << 16 | x)); st = 1; next = now + 0.1; }
#else
static void spies(u32 n, int x, int y, int depth) { (void)n; (void)x; (void)y; (void)depth; }
#endif
static void put(out_t *o, u32 node, int x, int y, int kind) { int w = (s32)M32(node + 0x34), h = (s32)M32(node + 0x38); if (w < 6 || h < 6 || w > 700 || h > 500 || o->n >= o->max) return;
  pad_tgt *t = &o->t[o->n++]; t->x = x + w / 2; t->y = y + h / 2; t->w = w; t->h = h; t->kind = 3; t->sub = kind; t->id = node; t->aux = node; }
// a list box (the player list): its rows as targets. Entries of 40 bytes at +98 (text, id, chosen), the first visible one at +88 (seen in ewv, mpla, mpsf 12-24); a row is 28 pixels high
#define ROW_H 28
static void rows(out_t *o, u32 n, int x, int y) { const u32 b = M32(n + 0x98 + D), e = M32(n + 0x9c + D); const int w = (s32)M32(n + 0x34), h = (s32)M32(n + 0x38); if (b < 0x1000000u || e <= b || (e - b) % 40 || e - b > 40 * 64 || e >= 0x20000000u || w < 40 || w > 700) return;
  int top = (s32)M32(n + 0x88 + D); if (top < 0 || top >= (int)((e - b) / 40)) top = 0;
  for (int i = top; i < (int)((e - b) / 40) && (i - top + 1) * ROW_H <= h + 4 && o->n < o->max; i++) { pad_tgt *t = &o->t[o->n++]; t->x = x + w / 2; t->y = y + (i - top) * ROW_H + ROW_H / 2 + 1; t->w = w; t->h = ROW_H; t->kind = 3; t->sub = K_ROW; t->id = b + 40 * (u32)i; t->aux = n; } }
static int lg = -1; static u32 shape;
static void walk(out_t *o, u32 n, int ox, int oy, int depth) { if (n < 0x10000u || depth > 24) return; const cls_t *c = cls(M32(n)); if (!c) return; u32 f = M32(n + 12); const int live = (f & 5) == 5;
  int x = ox, y = oy; if (c->kind != K_GROUP && c->kind != K_OTHER) { x += (s32)M32(n + 0x2c); y += (s32)M32(n + 0x30); }
  shape = shape * 16777619u ^ n ^ f << 20 ^ (c->kind == K_BUTTON ? M32(n + 0x88 + D) == 4 : 0);
  if (say_) { char nm[40]; name_of(n, nm, 40); int g = c->kind != K_GROUP && c->kind != K_OTHER; if (live && (c->kind != K_DIALOG || M32(n + 0x7c + D) != M32(n + 0x78 + D))) fprintf(stderr, "[hog] %*s%s '%s' f%x %d,%d %dx%d%s\n", depth * 2, "", c->name, nm, f, x, y, g ? (s32)M32(n + 0x34) : 0, g ? (s32)M32(n + 0x38) : 0, c->kind == K_BUTTON && M32(n + 0x88 + D) == 4 ? " off" : ""); if (c->kind == K_BUTTON && live && caption(n, nm, 40)) fprintf(stderr, "[hog] %*s  text '%s'\n", depth * 2, "", nm); }
  if (!live) return;
  if (c->turn) turn_ = 1;
  if (c->search) { spy_ = 1; if (auto_ && !say_ && !nsp && has(c->name, "EyeSpy")) spies(n, x, y, 0); } // (walked for its Hint and Menu buttons; the items are pictures, never buttons)
  if (has(c->name, "EditBox")) edit_ = 1;
  u32 b, e; switch (c->kind) {
    case K_USE: walk(o, M32(n + 0x6c + D), ox, oy, depth + 1); return;
    case K_SPY: spy_ = 1; return;
    case K_BUTTON: if (M32(n + 0x88 + D) != 4) { const int k = o->n; put(o, n, x, y, K_BUTTON); if (o->n > k && (hid_ || (has(c->name, "SceneButton") && !(f & 8)))) hide(n);
      if (o->n > k && (!strcmp(c->name, "hiSceneButton") || !strcmp(c->name, "stgEscapeSceneButton"))) o->t[k].h += 16, o->t[k].y += 8; } return; // (the map's photos of eri, ewv: the place's name hangs below the button's own box)
    case K_LIST: if (!in_) { const int k = o->n; rows(o, n, x, y); if (hid_) for (int i = k; i < o->n; i++) hide(o->t[i].id); } return;
    case K_CHECK: case K_SLIDER: case K_TILE: if (!in_) { put(o, n, x, y, c->kind); if (hid_) hide(n); } return;
    case K_DIALOG: case K_CONTAINER: b = M32(n + 0x78 + D); e = M32(n + 0x7c + D); break;
    case K_GROUP: b = M32(n + 0x38); e = M32(n + 0x3c); break;
    default: return; }
  if (e <= b || e - b > 16384 || b < 0x10000u) return; const int n0 = o->n, dlg = c->kind == K_DIALOG || (c->kind == K_CONTAINER && (is_dialog(b, e) || dialog_name(n)));
  const int was_in = in_, was_hid = hid_; if ((c->kind == K_CONTAINER || c->kind == K_DIALOG) && !(f & 10)) hid_ = 1; if (dlg) in_ = 0; else if (c->search) in_ = 1;
  for (u32 p = e - 4; p >= b; p -= 4) { walk(o, M32(p), x, y, depth + 1); if (over_) break; }
  in_ = was_in; hid_ = was_hid; if (over_) return;
  if (dlg && o->n > n0) { if (n0) { memmove(o->t, o->t + n0, (size_t)(o->n - n0) * sizeof *o->t); o->n -= n0; } spy_ = 0; nsp = 0; turn_ = 0; over_ = 1; char dn[40]; del_ = name_of(n, dn, 40) && !strncmp(dn, "deletedlg", 9); } } // (an open dialog with buttons takes everything: what is behind it cannot be clicked)
int game_pad_targets(pad_tgt *t, int max) { find_docs(); spy_ = 0; nsp = 0; edit_ = 0; turn_ = 0; del_ = 0; nh_ = 0; hid_ = 0; if (!nd) return 0; if (lg < 0) { lg = getenv("POP_HOGLOG") != 0; auto_ = getenv("POP_HOGAUTO") != 0; }
  static u32 was; out_t o = { t, 0, max }; shape = 1; over_ = 0; for (int i = nd - 1; i >= 0; i--) if (!M32(docs[i] + 8)) walk(&o, docs[i], 0, 0, 0);
  if (lg && shape != was) { was = shape; say_ = 1; over_ = 0; pad_tgt q[64]; out_t r = { q, 0, 64 }; fprintf(stderr, "[hog] ---- tree (layout +%x)\n", D); for (int i = nd - 1; i >= 0; i--) if (!M32(docs[i] + 8)) walk(&r, docs[i], 0, 0, 0); say_ = 0; }
#ifndef __vita__
  if (auto_) player(t, o.n, shape);
#endif
  if (lg) { static u32 said; int menu = 0, scene = 0, all = 0; char a[40]; for (int i = 0; i < o.n; i++) { if (t[i].sub != K_BUTTON) continue; all++; const cls_t *c = cls(M32(t[i].id)); if (c && has(c->name, "SceneButton")) scene++; if (caption(t[i].id, a, 40) && (has(a, "resume") || has(a, "main menu"))) menu++; }
    if (menu && said != shape) { said = shape; fprintf(stderr, "[hog] MENU open: %d buttons, %d of the menu, %d places%s\n", all, menu, scene, scene || all > 6 ? " WARNING: something behind the menu can be chosen" : ""); } } // (lab/step5.sh)
  for (int i = 0; i < o.n; i++) { if (t[i].sub == K_ROW) continue; static u32 told[32]; static int ntold; const cls_t *c = cls(M32(t[i].id)); if (!c || has(c->name, "SimonSays") || has(c->name, "Hint") || has(c->name, "Tile")) continue; // a target that could be something to find: say so once a class
    static const char *const w[] = { "Object", "Scarab", "Gem", "Key", "SpecialItem", "HiddenItem", "EyeSpy", "FinaleHotSpot", "FinaleClock", "Piece", 0 }; int k = 0; while (w[k] && !has(c->name, w[k])) k++; if (!w[k]) continue;
    int j = 0; while (j < ntold && told[j] != c->vt) j++; if (j == ntold && ntold < 32) { told[ntold++] = c->vt; fprintf(stderr, "[hog] WARNING: a target of class %s\n", c->name); } }
  return o.n; }
static int scene_; int game_pad_free(void) { if (spy_) scene_ = 1; return spy_ != 0; }
// a screen that fades in or out belongs to the engine's transition document meanwhile: its container has flags 5 instead of f (all layouts, lab/fadeprobe.c); a map's photo comes in after
// the map, up to 1.6 s later: flags 5, 7, then f. Noted while walking (walk), not from the parents: the shared Menu / Pause / Hint block (xuiUse) has a parent that is never shown
static u64 t_map;
int game_pad_fading(const pad_tgt *t) { int map = 0; if (t->sub != K_ROW) for (u32 i = 0, n = t->id; i < 24 && n >= 0x10000u && n < HEAP_END - 0x40; i++, n = M32(n + 8)) { const cls_t *c = cls(M32(n)); if (!c) break; if (c->kind == K_CONTAINER && has(c->name, "Map")) map = 1; }
  for (int i = 0; i < nh_; i++) if (h_[i] == t->id) { t_map = 0; if (map) scene_ = 0; return 1; }
  if (map && scene_) { scene_ = 0; t_map = host_us(); } if (!map) t_map = 0; // (mpi, mpveg: from a scene back to the map without that mark, HO 12-25: a fixed time there)
  return t_map && host_us() - t_map < 1300000u; }
// aa3, aa4: the place comes onto the map after the Menu button: a selection the map made by itself goes on to the place
int game_pad_follow(const pad_tgt *cur, const pad_tgt *t, int n, pad_tgt *want) { if (!first_ || !cur) return 0; if (cur->id != first_ || host_us() - t_first > 4000000u) { first_ = 0; return 0; }
  const cls_t *c = cur->sub == K_BUTTON ? cls(M32(cur->id)) : 0; if (!c || has(c->name, "SceneButton")) { first_ = 0; return 0; }
  for (int i = 0; i < n; i++) { const cls_t *d = t[i].sub == K_BUTTON ? cls(M32(t[i].id)) : 0; if (d && has(d->name, "SceneButton")) { *want = t[i]; first_ = 0; return 1; } } return 0; }
// a map: a place to visit; first press: a list's first row (the players), a puzzle's tile, else the biggest button (the menu's "play"); after a screen has changed: the nearest, but never a list's little arrow
int game_pad_first(const pad_tgt *t, int n, const pad_tgt *ref) { int best = -1, hck = 0; float bs = -1e18f; for (int i = 0; i < n; i++) if (t[i].sub == K_CHECK) hck = 1; for (int i = 0; i < n; i++) { const int arrow = t[i].sub == K_BUTTON && t[i].w < 48 && t[i].h < 48; float s;
  if (ref) { const float dx = (float)(t[i].x - ref->x), dy = (float)(t[i].y - ref->y); s = -(dx * dx + dy * dy); if (t[i].sub == K_ROW) s += 1e8f; /* a dialog has opened: a real button before a checkbox or slider ("Leave current game?" opened on "Don't show me this again", HO 12-25); there Yes first, but No first where a player would be deleted */ if (t[i].sub == K_CHECK || t[i].sub == K_SLIDER) s -= 1e8f; if (t[i].sub == K_BUTTON && (del_ || hck)) { char y[40]; if (caption(t[i].id, y, 40) && !strcmp(y, del_ ? "no" : "yes")) s += 1e7f; } } else s = t[i].sub == K_TILE ? 1e7f - (float)i : t[i].sub != K_BUTTON ? 0 : (float)(t[i].w * t[i].h) - .01f * (float)t[i].y; char nm2[40]; { char nm[40]; if (!ref && t[i].sub == K_BUTTON && name_of(t[i].id, nm, 40) && !strncmp(nm, "dis", 3)) s -= 1e6f; } if (!ref && t[i].sub == K_BUTTON && caption(t[i].id, nm2, 40) && (has(nm2, "resume") || has(nm2, "continue") || !strcmp(nm2, "ok") || !strcmp(nm2, "done") || !strcmp(nm2, "start"))) s += 5e5f; // (dis...: a mode still locked, in mpi as big as the play button)
    if (arrow) s -= 1e12f; if (t[i].sub == K_ROW && !ref) s = 1e8f - (float)i; { const cls_t *c = t[i].sub == K_BUTTON ? cls(M32(t[i].id)) : 0; if (c && has(c->name, "SceneButton")) s += 1e9f; } if (s > bs) { bs = s; best = i; } } if (ref && best >= 0) { first_ = t[best].id; t_first = host_us(); } return best; }
static int by_name(const pad_tgt *t, int n, const char *const *w) { char a[40]; for (; *w; w++) for (int i = 0; i < n; i++) if (t[i].sub == K_BUTTON && ((caption(t[i].id, a, 40) && has(a, *w)) || (name_of(t[i].id, a, 40) && has(a, *w)))) return i; return -1; }
static int by_class(const pad_tgt *t, int n, const char *w) { for (int i = 0; i < n; i++) if (t[i].sub == K_BUTTON) { const cls_t *c = cls(M32(t[i].id)); size_t L = c ? strlen(c->name) : 0, k = strlen(w); if (L >= k && !strcmp(c->name + L - k, w)) return i; } return -1; }
static int hint(const pad_tgt *t, int n) { static const char *const w[] = { "hint", 0 }; int i = by_class(t, n, "Hint"); return i >= 0 ? i : by_name(t, n, w); }
static int back(const pad_tgt *t, int n) { static const char *const w[] = { "cancel", "close", "back", "return", "resume", "menu", "pause", 0 }; return by_name(t, n, w); } // (menu before pause: many scenes have both buttons, and Circle is the menu, the user 2026-12-24)
int game_pad_button(int btn, const pad_tgt *cur, const pad_tgt *t, int n, pad_tgt *want, u32 *key) { (void)cur; int i = btn == PB_TRIANGLE ? hint(t, n) : btn == PB_CIRCLE ? back(t, n) : -1;
  if (i >= 0) { *want = t[i]; return PA_CLICK; } if (btn == PB_CIRCLE) { *key = 0x1b; return PA_KEY; } if (btn == PB_SQUARE) return turn_ ? PA_RCLICK : edit_ ? PA_KEYBOARD : PA_NONE; return PA_NONE; }
static int say(pad_prompt *p, int np, int max, int b, const char *s) { if (np < max) { p[np].btn = b; snprintf(p[np].label, sizeof p[np].label, "%s", s); np++; } return np; }
int game_pad_prompts(const pad_tgt *cur, const pad_tgt *t, int n, pad_prompt *p, int max, char *item, int item_n) { int np = 0; item[0] = 0; if (cur && !spy_) { char a[40]; int L = cur->sub == K_BUTTON ? caption(cur->id, a, 40) : 0; if (L > 0 && L <= 14) { a[0] = (char)(a[0] >= 'a' && a[0] <= 'z' ? a[0] - 32 : a[0]); snprintf(item, (size_t)item_n, "%s", a); } else snprintf(item, (size_t)item_n, cur->sub == K_CHECK ? "Tick" : "Select"); }
  np = say(p, np, max, spy_ ? PB_STICK : PB_DPAD, spy_ ? "Move" : "Choose"); if (spy_) np = say(p, np, max, PB_CROSS, "Pick up"); if (turn_) np = say(p, np, max, PB_SQUARE, "Turn"); else if (edit_) np = say(p, np, max, PB_SQUARE, "Type name");
  if (hint(t, n) >= 0) np = say(p, np, max, PB_TRIANGLE, "Hint"); int b = back(t, n); if (b >= 0 && (!cur || spy_ || cur->id != t[b].id)) { /* (Cross already does it: not the same word twice) */ char a[40]; if (!caption(t[b].id, a, 40)) name_of(t[b].id, a, 40); np = say(p, np, max, PB_CIRCLE, has(a, "menu") ? "Menu" : has(a, "pause") ? "Pause" : has(a, "cancel") ? "Cancel" : "Back"); }
  return np; }
int game_pad_renew(void) { return 1; } // (pad.h: a move at the resting place now and then, as a real mouse gives; without it the first press on a new menu only lights the button)
