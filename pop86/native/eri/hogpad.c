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
typedef struct { u32 vt; int kind, search, turn, find, puzzle, swap; char name[40]; } cls_t; // (find: a picture to be searched; puzzle: any other game screen; swap: tiles that change places by two clicks)
// // (search: a game played with the free pointer; turn: a jigsaw whose pieces a right click turns)
static cls_t C[256]; static int nc; static u32 img_end, delta; static int spy_, over_;
static int in_img(u32 a) { return a >= 0x400000u && a + 4 <= img_end && !(a & 3); }
static int img_ok(void) { if (img_end) return img_end != 1; img_end = 1; if (M16(0x400000u) != 0x5a4d) return 0; u32 pe = 0x400000u + M32(0x40003cu); if (pe > 0x401000u || M32(pe) != 0x4550) return 0;
  img_end = 0x400000u + M32(pe + 0x50); return 1; }
static int has(const char *s, const char *w) { return strstr(s, w) != 0; }
static const cls_t *cls_(u32 vt);
// (asked for every node of the screen in every picture: a direct table before the list)
static inline const cls_t *cls(u32 vt) { static u16 T[1024]; const u32 h = (vt >> 2 ^ vt >> 12) & 1023; const int i = T[h]; if (i && C[i - 1].vt == vt) return C[i - 1].kind ? &C[i - 1] : 0; const cls_t *c = cls_(vt); if (c) T[h] = (u16)(c - C + 1); return c; }
static const cls_t *cls_(u32 vt) { for (int i = 0; i < nc; i++) if (C[i].vt == vt) return &C[i];
  if (nc == 256 || !in_img(vt) || !in_img(vt - 4)) return 0;
  cls_t *c = &C[nc]; memset(c, 0, sizeof *c); c->vt = vt; c->kind = K_OTHER; u32 col = M32(vt - 4); if (!in_img(col) || !in_img(col + 16) || M32(col) != 0) return 0;
  u32 td = M32(col + 12), ch = M32(col + 16); if (!in_img(td) || !in_img(ch)) return 0; u32 nb = M32(ch + 8), arr = M32(ch + 12); if (nb > 32 || !in_img(arr)) return 0;
  const char *n = (const char *)&M8(td + 8); if (strncmp(n, ".?AV", 4)) return 0; for (int i = 0; i < 39 && n[4 + i] && n[4 + i] != '@'; i++) c->name[i] = n[4 + i];
  int button = 0, cont = 0, group = 0, use = 0, control = 0, dialog = 0;
  for (u32 i = 0; i < nb; i++) { u32 bd = M32(arr + 4 * i); if (!in_img(bd) || !in_img(M32(bd))) return 0; const char *b = (const char *)&M8(M32(bd) + 12);
    if (!strncmp(b, "xuiButton@", 10)) button = 1; else if (!strncmp(b, "xuiDialog@", 10)) dialog = 1; else if (!strncmp(b, "xuiContainer@", 13)) cont = 1; else if (!strncmp(b, "xuiGroup@", 9)) group = 1; else if (!strncmp(b, "xuiUse@", 7)) use = 1; else if (!strncmp(b, "xuiControl@", 11)) control = 1; }
  const char *m = c->name; const size_t L = strlen(m);
  c->search = cont && (has(m, "SpotDiffGame") || has(m, "PlaceGame") || has(m, "Silhouette") || has(m, "JigSaw") || has(m, "FinalPuzzle") || has(m, "FinaleLevel") || (has(m, "EyeSpy") && !has(m, "Leave"))); // (searching or placing: never a highlight there)
  c->kind = has(m, "EyeSpy") && !cont && !button ? K_SPY : button ? K_BUTTON : dialog ? K_DIALOG : cont ? K_CONTAINER : group ? K_GROUP : use ? K_USE : !control ? K_OTHER : has(m, "ListBox") ? K_LIST : has(m, "Checkbox") ? K_CHECK : has(m, "Slider") ? K_SLIDER
    : (L > 4 && !strcmp(m + L - 4, "Tile")) || (L > 5 && !strcmp(m + L - 5, "Piece")) || has(m, "TileGameObject") || has(m, "TileRotGameObject") || has(m, "SwapAndRotateGameObject") || has(m, "BlockPuzzleGameBlock") || (has(m, "SimonSaysGameObject")) ? K_TILE : K_CONTROL;
  if (button && !delta) { u32 f = M32(vt + 32); if (in_img(f & ~3u)) for (u32 a = f; a < f + 48 && a + 7 < img_end; a++) // "cmp dword [reg + state], 4": the state's offset tells the layout
      if (M8(a) == 0x83 && (M8(a + 1) & 0xf8) == 0xb8 && M8(a + 3) == 0 && M8(a + 4) == 0 && M8(a + 5) == 0 && M8(a + 6) == 4) { delta = M8(a + 2) - 0x88u + 1; break; } }
  c->find = cont && ((has(m, "EyeSpy") && !has(m, "Leave")) || has(m, "SpotDiffGame") || has(m, "SilhouetteGame") || has(m, "FinaleLevel"));
  c->puzzle = cont && !c->find && !has(m, "MiniGame") && ((L > 4 && !strcmp(m + L - 4, "Game")) || (L > 6 && !strcmp(m + L - 6, "Puzzle")) || has(m, "MatchBoard"));
  c->swap = cont && (has(m, "TileGame") || has(m, "TileSwapAndRotateGame")) && !has(m, "Objects");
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
static u32 docs[16]; static int nd, lg = -1;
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
// ---- puzzles: what hangs on the pointer. The games carry a jigsaw piece or an object by click, move, click; which one is carried is a
// field at another place in every class of every game, but a carried thing moves exactly as the pointer moves. So the places of the puzzle's nodes are
// compared from frame to frame: one that made the pointer's step (this frame's or the last one's) is being carried. A press ends that until the next move shows it.
void win_mouse_pos(int *x, int *y); extern u32 win_presses;
typedef struct { u32 id; int x, y; const cls_t *c; int w, h, box; } fnode; // (w, h: as drawn; box: in a scrolling tray)
static fnode fn_[2][320]; static int fnn_[2], fi_; static int hold_, find_, swap_, tray_; static u32 hold_id, puz_n; static int piece(int dir, pad_tgt *want); static int puz_x, puz_y;
static struct { int on, x, y, w, h; } bx_; // (the tray whose content is being walked)
static void fol(u32 n, int x, int y, int depth) { const cls_t *c = n < 0x10000u ? 0 : cls(M32(n)); if (!c || depth > 8 || (M32(n + 12) & 5) != 5) return; int *k = &fnn_[fi_];
  if (depth && c->kind != K_USE && c->kind != K_GROUP && *k < 320) { fnode *f = &fn_[fi_][(*k)++]; f->id = n; f->x = x; f->y = y; f->c = c; f->w = (s32)M32(n + 0x34); f->h = (s32)M32(n + 0x38); f->box = bx_.on;
    if (!strcmp(c->name, "mpiJigSawGamePiece") && M32(n) == 0x4ee998u) { u32 q = M32(n + 0xc8); if (q >= 0x10000u && (q = M32(q + 0x88)) >= 0x10000u) { const int w = (s32)M32(q + 0x2c), h = (s32)M32(q + 0x30); if (w > 0 && h > 0 && w <= f->w && h <= f->h) { f->w = w; f->h = h; } } } // (mpveg: its tray shows and tests a smaller copy of the piece, at the box's upper left corner)
    if (bx_.on && f->w > 0 && f->h > 0) { float k = bx_.h > bx_.w ? 2.0f * ((float)bx_.x + (float)bx_.w / 2 - (float)x) / (float)f->w : 2.0f * ((float)bx_.y + (float)bx_.h / 2 - (float)y) / (float)f->h; if (k < 0.1f || k > 1) k = 1; f->w = (int)((float)f->w * k); f->h = (int)((float)f->h * k); } } // (a tray shows a jigsaw's pieces smaller and centres them, mpine: a third; the size kept in the piece is the full one)
  u32 b, e; if (c->kind == K_USE) { fol(M32(n + 0x6c + D), x, y, depth + 1); return; }
  if (c->kind == K_GROUP) b = M32(n + 0x38), e = M32(n + 0x3c); else if (c->kind == K_CONTAINER || c->kind == K_DIALOG) b = M32(n + 0x78 + D), e = M32(n + 0x7c + D); else return;
  const int tray = c->kind == K_CONTAINER && has(c->name, "Scroll") && has(c->name, "Box"); if (tray) { bx_.on = 1; bx_.x = x; bx_.y = y; bx_.w = (s32)M32(n + 0x34); bx_.h = (s32)M32(n + 0x38); tray_ = 1; }
  if (e > b && e - b < 16384 && b >= 0x10000u) for (u32 p = b; p < e; p += 4) { const u32 m = M32(p); if (m < 0x10000u || !cls(M32(m))) continue; const int g = cls(M32(m))->kind == K_GROUP; fol(m, x + (g ? 0 : (s32)M32(m + 0x2c)), y + (g ? 0 : (s32)M32(m + 0x30)), depth + 1); }
  if (tray) bx_.on = 0; }
#ifdef __vita__
#define getenv_test() 0
#else
static int getenv_test(void) { static int v = -1; if (v < 0) v = getenv("POP_PUZTEST") != 0; return v; }
#endif
static int near_(int a, int b) { return a - b <= 2 && b - a <= 2; }
static void carry(void) { static int qx[2], qy[2]; static u32 np; int x, y; win_mouse_pos(&x, &y); const int d1x = x - qx[0], d1y = y - qy[0], d0x = qx[0] - qx[1], d0y = qy[0] - qy[1]; qx[1] = qx[0]; qy[1] = qy[0]; qx[0] = x; qy[0] = y;
  if (np != win_presses) { np = win_presses; hold_ = 0; } if (!puz_n) { hold_ = 0; fnn_[0] = fnn_[1] = 0; return; } const int m1 = abs(d1x) + abs(d1y) >= 3, m0 = abs(d0x) + abs(d0y) >= 3; static u32 z; static int age; // (the pointer rests: a look every tenth picture)
  if (!m1 && !m0 && z == puz_n && ++age < 10 && !getenv_test()) return; z = puz_n; age = 0; fi_ = !fi_; fnn_[fi_] = 0; tray_ = 0; bx_.on = 0; fol(puz_n, puz_x, puz_y, 0); if (!m1 && !m0) return; const fnode *A = fn_[fi_], *P = fn_[!fi_]; const int n = fnn_[fi_], pn = fnn_[!fi_];
  for (int i = 0; i < n; i++) { int j = i < pn && P[i].id == A[i].id ? i : 0; if (j != i) while (j < pn && P[j].id != A[i].id) j++; if (j >= pn) continue; const int vx = A[i].x - P[j].x, vy = A[i].y - P[j].y; if (abs(vx) + abs(vy) < 3) { if (hold_ && A[i].id == hold_id && m1 && m0) hold_ = 0; continue; }
    if ((m1 && near_(vx, d1x) && near_(vy, d1y)) || (m0 && near_(vx, d0x) && near_(vy, d0y))) { if (!hold_ && lg > 0) fprintf(stderr, "[hog] carried: %s at %d,%d\n", A[i].c->name, A[i].x, A[i].y); hold_ = 1; hold_id = A[i].id; return; } } }
static fnode tl_[240]; static int tln_; // (the tiles of the board, by their centres)
static int tile_at(int x, int y) { int best = -1, bd = 1 << 30; for (int i = 0; i < tln_; i++) { const int dx = tl_[i].x - x, dy = tl_[i].y - y, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = i; } } return bd < 45 * 45 ? best : -1; }
int game_holding(void) { return hold_; }
void game_touch_probe(void) { hold_ = 0; }
#ifndef __vita__
static void puztest(const pad_tgt *t, int n);
#endif
int game_touch_press(int x, int y) { (void)x; (void)y; return !find_; } // (zoom.h: everywhere but in a picture to be searched the finger is the mouse button)
int game_touch_carry(int sx, int sy, int x, int y) { if (swap_) { const int a = tile_at(sx, sy), b = tile_at(x, y); if (a >= 0 && b >= 0 && a != b) return 1; } return hold_ ? 2 : 0; }
static int pieces(void); int game_pad_slow(void) { return find_ || (spy_ && !pieces()); }
static void put(out_t *o, u32 node, int x, int y, int kind) { int w = (s32)M32(node + 0x34), h = (s32)M32(node + 0x38); if (w < 6 || h < 6 || w > 700 || h > 500 || o->n >= o->max) return;
  pad_tgt *t = &o->t[o->n++]; t->x = x + w / 2; t->y = y + h / 2; t->w = w; t->h = h; t->kind = 3; t->sub = kind; t->id = node; t->aux = node; }
// a list box (the player list): its rows as targets. Entries of 40 bytes at +98 (text, id, chosen), the first visible one at +88 (seen in ewv, mpla, mpsf 12-24); a row is 28 pixels high
#define ROW_H 28
static void rows(out_t *o, u32 n, int x, int y) { const u32 b = M32(n + 0x98 + D), e = M32(n + 0x9c + D); const int w = (s32)M32(n + 0x34), h = (s32)M32(n + 0x38); if (b < 0x1000000u || e <= b || (e - b) % 40 || e - b > 40 * 64 || e >= 0x20000000u || w < 40 || w > 700) return;
  int top = (s32)M32(n + 0x88 + D); if (top < 0 || top >= (int)((e - b) / 40)) top = 0;
  for (int i = top; i < (int)((e - b) / 40) && (i - top + 1) * ROW_H <= h + 4 && o->n < o->max; i++) { pad_tgt *t = &o->t[o->n++]; t->x = x + w / 2; t->y = y + (i - top) * ROW_H + ROW_H / 2 + 1; t->w = w; t->h = ROW_H; t->kind = 3; t->sub = K_ROW; t->id = b + 40 * (u32)i; t->aux = n; } }
static u32 shape;
static void walk(out_t *o, u32 n, int ox, int oy, int depth) { if (n < 0x10000u || depth > 24) return; const cls_t *c = cls(M32(n)); if (!c) return; u32 f = M32(n + 12); const int live = (f & 5) == 5;
  int x = ox, y = oy; if (c->kind != K_GROUP && c->kind != K_OTHER) { x += (s32)M32(n + 0x2c); y += (s32)M32(n + 0x30); }
  shape = shape * 16777619u ^ n ^ f << 20 ^ (c->kind == K_BUTTON ? M32(n + 0x88 + D) == 4 : 0);
  if (say_) { char nm[40]; name_of(n, nm, 40); int g = c->kind != K_GROUP && c->kind != K_OTHER; if (live && (c->kind != K_DIALOG || M32(n + 0x7c + D) != M32(n + 0x78 + D))) fprintf(stderr, "[hog] %*s%s '%s' f%x %d,%d %dx%d%s\n", depth * 2, "", c->name, nm, f, x, y, g ? (s32)M32(n + 0x34) : 0, g ? (s32)M32(n + 0x38) : 0, c->kind == K_BUTTON && M32(n + 0x88 + D) == 4 ? " off" : ""); if (c->kind == K_BUTTON && live && caption(n, nm, 40)) fprintf(stderr, "[hog] %*s  text '%s'\n", depth * 2, "", nm); }
  if (!live) return;
  if (c->turn) turn_ = 1;
  if (c->find) find_ = 1; if (c->swap) swap_ = 1; if (c->puzzle && !puz_n) { puz_n = n; puz_x = x; puz_y = y; }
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
  if (dlg && o->n > n0) { if (n0) { memmove(o->t, o->t + n0, (size_t)(o->n - n0) * sizeof *o->t); o->n -= n0; } spy_ = 0; nsp = 0; turn_ = 0; find_ = 0; swap_ = 0; puz_n = 0; over_ = 1; char dn[40]; del_ = name_of(n, dn, 40) && !strncmp(dn, "deletedlg", 9); } } // (an open dialog with buttons takes everything: what is behind it cannot be clicked)
static void turn_tick(void); static int pieces(void); int win_button(void);
int game_pad_targets(pad_tgt *t, int max) { find_docs(); spy_ = 0; nsp = 0; edit_ = 0; turn_ = 0; del_ = 0; nh_ = 0; hid_ = 0; find_ = 0; swap_ = 0; puz_n = 0; if (!nd) return 0; if (lg < 0) { lg = getenv("POP_HOGLOG") != 0; auto_ = getenv("POP_HOGAUTO") != 0; }
  static u32 was; out_t o = { t, 0, max }; shape = 1; over_ = 0; for (int i = nd - 1; i >= 0; i--) if (!M32(docs[i] + 8)) walk(&o, docs[i], 0, 0, 0);
  tln_ = 0; if (swap_) for (int i = 0; i < o.n && tln_ < 240; i++) if (t[i].sub == K_TILE) { tl_[tln_].x = t[i].x; tl_[tln_].y = t[i].y; tl_[tln_++].id = t[i].id; }
  { const int f = find_, s = swap_; const u32 z = puz_n; carry(); find_ = f; swap_ = s; puz_n = z; }
  turn_tick();
  if (lg && shape != was) { was = shape; say_ = 1; over_ = 0; static pad_tgt q[240]; out_t r = { q, 0, 240 }; const int f = find_, sw = swap_, sp = spy_, tu = turn_; const u32 z = puz_n; puz_n = 1; fprintf(stderr, "[hog] ---- tree (layout +%x)\n", D); for (int i = nd - 1; i >= 0; i--) if (!M32(docs[i] + 8)) walk(&r, docs[i], 0, 0, 0); say_ = 0; find_ = f; swap_ = sw; spy_ = sp; turn_ = tu; puz_n = z; }
#ifndef __vita__
  if (auto_ && !((getenv("POP_PUZTEST") || getenv("POP_TOUCH") || getenv("POP_PAD")) && puz_n)) player(t, o.n, shape);
  { static int pt = -1; if (pt < 0) pt = getenv("POP_PUZTEST") != 0; if (pt) puztest(t, o.n); }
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
static int back(const pad_tgt *t, int n) { static const char *const w[] = { "cancel", "close", "back", "return", "resume", "menu", "pause", 0 }; return by_name(t, n, w); } // (menu before pause: many scenes have both buttons, and Circle is the menu)
// L / R: the next loose piece of a jigsaw (or object to be placed) after the one at the pointer, in reading order; elsewhere the next place, button or row, in a board three tiles on
static int before(int ax, int ay, int bx, int by) { const int r = ay / 40 - by / 40; return r ? r < 0 : ax < bx; }
static int is_piece(const fnode *f) { const char *m = f->c->name; const size_t L = strlen(m); if (!((L > 5 && !strcmp(m + L - 5, "Piece")) || (L > 6 && !strcmp(m + L - 6, "Object")) || (L > 10 && !strcmp(m + L - 10, "PieceGroup")))) return 0; if (has(m, "PlaceGameObject") && M32(f->id + 0x10 + 0x14)) return 0; /* (those with a name stand in the picture: that would be the answer; the tray's have none) */ if ((has(m, "FinalPuzzle") || has(m, "FinalSilhouette")) && !f->box) return 0; /* (a last puzzle's own parts, or pictures that are mostly see-through, aa2's rings) */ const int x = f->x + f->w / 2, y = f->y + f->h / 2; return x >= 4 && y >= 4 && x <= 1020 && y <= 764; }
static int piece(int dir, pad_tgt *want) { int x, y, best = -1, end = -1; win_mouse_pos(&x, &y); const fnode *A = fn_[fi_];
  #define CX(i) (A[i].x + A[i].w / 2)
  #define CY(i) (A[i].y + A[i].h / 2)
  int cur = -1, cd = 40 * 40; for (int pass = 0; pass < 2; pass++) for (int i = 0; i < fnn_[fi_]; i++) { if (!is_piece(&A[i])) continue;
      const int cx = CX(i), cy = CY(i); if (cx < 4 || cy < 4 || cx > 1020 || cy > 764) continue;
      if (!pass) { const int d = (cx - x) * (cx - x) + (cy - y) * (cy - y); if (d < cd) { cd = d; cur = i; } continue; }
      if (i == cur) continue; const int rx = cur >= 0 ? CX(cur) : x, ry = cur >= 0 ? CY(cur) : y; const int after = dir > 0 ? before(rx, ry, cx, cy) : before(cx, cy, rx, ry);
      if (after && (best < 0 || (dir > 0 ? before(cx, cy, CX(best), CY(best)) : before(CX(best), CY(best), cx, cy)))) best = i;
      if (end < 0 || (dir > 0 ? before(cx, cy, CX(end), CY(end)) : before(CX(end), CY(end), cx, cy))) end = i; }
  if (best < 0 && tray_ && cur >= 0 && A[cur].box) return -1; if (best < 0) best = end; if (best < 0) return 0; memset(want, 0, sizeof *want); want->x = CX(best); want->y = CY(best); want->w = want->h = 40; want->kind = 3; want->id = A[best].id; return 1; }
#ifndef __vita__
// POP_PUZTEST=1 (PC): once a puzzle has stood for 4 s: finger gestures and controller presses, and what they moved
void host_test_touch(int what, int x, int y) __attribute__((weak)); void host_test_pad(u32 held) __attribute__((weak)); void host_test_stick(int x, int y) __attribute__((weak));
static int step(const pad_tgt *cur, const pad_tgt *t, int n, int dir, pad_tgt *want);
static fnode s0_[320]; static int s0n;
static void pt_snap(void) { s0n = fnn_[fi_]; memcpy(s0_, fn_[fi_], sizeof s0_); }
static void pt_diff(const char *what, int wx, int wy) { int m = 0, big = 0, bi = -1, bx = 0, by = 0; const fnode *A = fn_[fi_]; for (int i = 0; i < fnn_[fi_]; i++) for (int j = 0; j < s0n; j++) if (s0_[j].id == A[i].id) { const int dx = A[i].x - s0_[j].x, dy = A[i].y - s0_[j].y; if (abs(dx) + abs(dy) > 3) { m++; if (abs(dx) + abs(dy) > big) { big = abs(dx) + abs(dy); bi = i; bx = dx; by = dy; } } break; }
  fprintf(stderr, "[puztest] %s: finger went %d,%d; %d things moved%s%s, most %d,%d; carried now %d, nodes %d->%d\n", what, wx, wy, m, bi >= 0 ? ", " : "", bi >= 0 ? A[bi].c->name : "", bx, by, hold_, s0n, fnn_[fi_]); }
static void puztest(const pad_tgt *t, int n) { static int st, k; static double t0, nx; static u32 who; static int ax, ay, bx, by; const double now = (double)host_us() / 1e6; if (!puz_n || !host_test_touch) { if (st < 100) st = 0; t0 = 0; return; } if (who != puz_n) { who = puz_n; st = 0; t0 = 0; }
  if (!t0) { t0 = now; return; } if (st == 0) { if (now - t0 < 4) return; const cls_t *c = cls(M32(puz_n)); int cn = 0; static char seen[600]; seen[0] = 0; for (int i = 0; i < fnn_[fi_]; i++) if (!has(seen, fn_[fi_][i].c->name) && strlen(seen) < 520) { strcat(seen, " "); strcat(seen, fn_[fi_][i].c->name); cn++; }
    fprintf(stderr, "[puztest] %s: %d targets, %d tiles, %d nodes, turn %d swap %d free %d:%s\n", c->name, n, tln_, fnn_[fi_], turn_, swap_, spy_, seen); st = 1; nx = now; }
  if (now < nx) return; pad_tgt w;
  switch (st) {
    case 1: { int a = -1, b = -1; for (int i = 0; i < n; i++) if (t[i].sub == K_TILE) { if (a < 0) { if (i > 8 || n < 12) a = i; } else if (b < 0 && abs(t[i].y - t[a].y) < 6 && t[i].x != t[a].x && abs(t[i].x - t[a].x) < 2 * t[a].w) b = i; }
      if (a >= 0 && b >= 0) { ax = t[a].x; ay = t[a].y; bx = t[b].x; by = t[b].y; } else if (puz_n && (win_mouse_pos(&ax, &ay), piece(1, &w))) { ax = w.x; ay = w.y; bx = ax > 400 ? ax - 170 : ax + 170; by = ay > 300 ? ay - 90 : ay + 90; } else { fprintf(stderr, "[puztest] nothing to take\n"); st = 100; return; }
      pt_snap(); host_test_touch(0, ax, ay); k = 0; st = 2; nx = now + 0.15; return; }
    case 2: k++; host_test_touch(1, ax + (bx - ax) * k / 12, ay + (by - ay) * k / 12); nx = now + 0.04; if (k == 12) { st = 3; nx = now + 0.1; } return;
    case 3: host_test_touch(2, bx, by); st = 4; nx = now + 1.5; return;
    case 4: pt_diff("drag", bx - ax, by - ay); st = 5; nx = now + 1.5; return;
    case 5: win_mouse_pos(&ax, &ay); host_test_pad(PB_R); st = 6; nx = now + 0.1; return; // (controller: R = next piece, Cross, stick, Cross)
    case 6: host_test_pad(0); st = 7; nx = now + 0.3; return;
    case 7: win_mouse_pos(&bx, &by); fprintf(stderr, "[puztest] R: the pointer went from %d,%d to %d,%d\n", ax, ay, bx, by); pt_snap(); ax = bx; ay = by; host_test_pad(PB_CROSS); st = 8; nx = now + 0.1; return;
    case 8: host_test_pad(0); st = 9; k = 0; nx = now + 0.3; return;
    case 9: if (!spy_) { host_test_pad(PB_RIGHT); st = 11; nx = now + 0.1; return; } k++; host_test_stick(ax + (ax > 400 ? -22 : 22) * k, ay + (ay > 300 ? -7 : 7) * k); nx = now + 0.04; if (k == 12) st = 11; return;
    case 11: host_test_pad(0); st = turn_ && hold_ ? 20 : 12; nx = now + 0.3; return;
    case 20: host_test_pad(PB_R); st = 21; nx = now + 0.1; return; case 21: host_test_pad(0); st = 22; nx = now + 0.8; return; // (a turn each way)
    case 22: host_test_pad(PB_L); st = 23; nx = now + 0.1; return; case 23: host_test_pad(0); st = 12; nx = now + 1.2; return;
    case 12: host_test_pad(PB_CROSS); st = 13; nx = now + 0.1; return;
    case 13: host_test_pad(0); st = 14; nx = now + 1.5; return;
    case 14: win_mouse_pos(&bx, &by); pt_diff("controller", bx - ax, by - ay); st = 100; fprintf(stderr, "[puztest] done\n"); return; } }
#endif
// the nearest of the allowed targets in a direction: within 60 degrees, by distance + twice the sideways offset (as pad.h pad_dir)
int win_button(void);
static int towards(const pad_tgt *t, int n, int x, int y, int dx, int dy, int tiles) { int best = -1; float bc = 1e9f; for (int i = 0; i < n; i++) { if ((t[i].sub == K_TILE) != tiles) continue; char a[40]; const cls_t *c = cls(M32(t[i].id));
    if (!tiles && t[i].sub == K_BUTTON && ((c && has(c->name, "Hint")) || (caption(t[i].id, a, 40) && (has(a, "menu") || has(a, "pause") || has(a, "hint") || !strcmp(a, "map"))) || (name_of(t[i].id, a, 40) && (has(a, "menu") || has(a, "pause") || has(a, "hint"))))) continue; // (they have buttons of their own)
    const float vx = (float)(t[i].x - x), vy = (float)(t[i].y - y), al = vx * dx + vy * dy; float sd = vx * dy - vy * dx; if (sd < 0) sd = -sd; if (al < 8 || sd > al * 1.73f) continue; const float k = al + 2 * sd; if (k < bc) { bc = k; best = i; } } return best; }
static int pieces(void) { return puz_n && spy_ && cls(M32(puz_n)) && (has(cls(M32(puz_n))->name, "JigSaw") || has(cls(M32(puz_n))->name, "PlaceGame") || tray_); }
int game_pad_jumps(void) { return pieces() && !hold_ && !win_button(); }
int game_pad_dir(const pad_tgt *cur, const pad_tgt *t, int n, int dx, int dy, pad_tgt *want) { if (!puz_n) return 0;
  if (spy_) { static pad_tgt q[160]; int m = 0, x, y; win_mouse_pos(&x, &y); const fnode *A = fn_[fi_]; for (int i = 0; i < fnn_[fi_] && m < 160; i++) if (is_piece(&A[i])) { const int w = A[i].w, h = A[i].h; pad_tgt *z = &q[m++]; memset(z, 0, sizeof *z); z->x = A[i].x + w / 2; z->y = A[i].y + h / 2; z->w = w; z->h = h; z->kind = 3; z->sub = K_TILE; z->id = A[i].id; }
    if (!m) return 0; const int k = towards(q, m, x, y, dx, dy, 1); if (k < 0) return -1; *want = q[k]; return 1; }
  int tiles = 0; for (int i = 0; i < n; i++) tiles += t[i].sub == K_TILE; if (!tiles || !cur) return 0;
  if (cur->sub == K_TILE && win_button()) { const cls_t *c = cls(M32(cur->id)); if (c && has(c->name, "Block")) { const int u = cur->w < cur->h ? cur->w : cur->h; int x, y; win_mouse_pos(&x, &y); *want = *cur; want->x = x + dx * u; want->y = y + dy * u; return 2; } } // (Cross held on a block: push it by one cell)
  int k = towards(t, n, cur->x, cur->y, dx, dy, 1); if (k < 0) { if (win_button()) return -1; k = towards(t, n, cur->x, cur->y, dx, dy, 0); } if (k < 0) return -1; *want = t[k]; return 1; }
static int step(const pad_tgt *cur, const pad_tgt *t, int n, int dir, pad_tgt *want) { int best = -1, end = -1, map = 0; if (!n) return 0;
  if (!cur) { int x, y, bd = 1 << 30; win_mouse_pos(&x, &y); for (int i = 0; i < n; i++) { const int d = (t[i].x - x) * (t[i].x - x) + (t[i].y - y) * (t[i].y - y); if (d < bd) { bd = d; best = i; } } *want = t[best]; return 1; }
  if (cur && cur->sub == K_TILE) { int bd = 0; for (int i = 0; i < n; i++) { if (t[i].sub != K_TILE || abs(t[i].y - cur->y) > cur->h / 2) continue; const int d = (t[i].x - cur->x) * dir; if (d > bd && d <= cur->w * 7 / 2) { bd = d; best = i; } } if (best < 0) return 0; *want = t[best]; return 1; }
  for (int i = 0; i < n; i++) { const cls_t *c = t[i].sub == K_BUTTON ? cls(M32(t[i].id)) : 0; if (c && has(c->name, "SceneButton")) map = 1; }
  for (int i = 0; i < n; i++) { if (map) { const cls_t *c = t[i].sub == K_BUTTON ? cls(M32(t[i].id)) : 0; if (!c || !has(c->name, "SceneButton")) continue; } if (cur && t[i].id == cur->id) continue;
    if (cur && (dir > 0 ? before(cur->x, cur->y, t[i].x, t[i].y) : before(t[i].x, t[i].y, cur->x, cur->y)) && (best < 0 || (dir > 0 ? before(t[i].x, t[i].y, t[best].x, t[best].y) : before(t[best].x, t[best].y, t[i].x, t[i].y)))) best = i;
    if (end < 0 || (dir > 0 ? before(t[i].x, t[i].y, t[end].x, t[end].y) : before(t[end].x, t[end].y, t[i].x, t[i].y))) end = i; }
  if (best < 0) best = end; if (best < 0) return 0; *want = t[best]; return 1; }
// L / R turn: the piece in the hand, or the chosen tile. The rotating tiles take both mouse buttons, one for each way. A jigsaw piece
// turns one way only, by 90 degrees in 0.25 s (every game: re/turn.py); the other way is three of the game's own turns, each shortened: the piece keeps
// its state at +0xc0 (mpveg +0xdc; 2 = turning), then "how long" (0.25) and the time gone by.
enum { PIECE_RCLICK_RIGHT = 1, TILE_RCLICK_RIGHT = 0 }; // (which way a right click turns them)
static int tn_n, tn_b, tn_f, tn_o, tn_long; static u32 tn_id; void win_post(u32, u32, u32);
static int tilerot(void) { const cls_t *c = puz_n ? cls(M32(puz_n)) : 0; return !c ? 0 : has(c->name, "TileRotGame") ? 1 : has(c->name, "SwapAndRotateGame") ? 2 : 0; } // (2, aa5: a right click turns, the left one changes places)
static void tn_go(void) { int x, y; win_mouse_pos(&x, &y); const u32 l = (u32)y << 16 | (u32)(x & 0xffff); tn_o = 0; tn_f = 0; if (tn_b) { win_post(0x204, 2, l); win_post(0x205, 0, l); } else { win_post(0x201, 1, l); win_post(0x202, 0, l); } }
static void turn(int right) { if (tn_n) return; const int r = tilerot(); if (r) { tn_id = 0; tn_n = r == 1 || right ? 1 : 3; tn_b = r == 2 || right == TILE_RCLICK_RIGHT; } else { tn_id = hold_id; tn_n = right == PIECE_RCLICK_RIGHT ? 1 : 3; tn_long = tn_n > 1; tn_b = 1; } tn_go(); }
// (a piece just picked up has not moved yet, so nobody knows it is in the hand: the pointer goes 4 pixels aside and back)
void win_mouse(int x, int y); static void nudge(void) { static u32 np; static int f = -1, x, y; if (np != win_presses) { np = win_presses; f = 0; } if (f < 0 || win_button()) return; f++; int cx, cy; win_mouse_pos(&cx, &cy);
  if (f == 6) { if (hold_ || !turn_ || !pieces()) { f = -1; return; } x = cx; y = cy; cx += x > 400 ? -4 : 4; win_mouse(cx, cy); win_post(0x200, 0, (u32)cy << 16 | (u32)(cx & 0xffff)); } else if (f == 9) { if (abs(cx - x) <= 4 && cy == y) { win_mouse(x, y); win_post(0x200, 0, (u32)y << 16 | (u32)(x & 0xffff)); } f = -1; } }
static void turn_tick(void) { nudge(); if (!tn_n) return; tn_f++; if (!tn_id) { if (tn_f > 9 && --tn_n) tn_go(); return; } if (!hold_) { tn_n = 0; return; }
  if (!tn_o && tn_f < 6) for (int i = 0; i < fnn_[fi_]; i++) { const fnode *q = &fn_[fi_][i]; if (!has(q->c->name, "Piece")) continue; // (joined pieces turn together: all of them)
    const u32 S = M32(q->id) == 0x4ee998u ? 0xdc : 0xc0; if (M32(q->id + S) != 2) continue; for (u32 o = S + 4; o <= S + 12; o += 4) if (M32(q->id + o) == 0x3e800000u && MF(q->id + o + 4) >= 0 && MF(q->id + o + 4) < 0.25f) { tn_id = q->id; tn_o = (int)S; if (tn_long) MF(q->id + o) = 0.09f; break; } }
  if (tn_o ? M32(tn_id + (u32)tn_o) != 2 || tn_f > 20 : tn_f > 9) { if (lg > 0) fprintf(stderr, "[hog] turned: %d left to do, %d pictures, place %x\n", tn_n - 1, tn_f, tn_o); if (--tn_n) tn_go(); } }
int game_pad_button(int btn, const pad_tgt *cur, const pad_tgt *t, int n, pad_tgt *want, u32 *key) {
  if (btn == PB_START) { static const char *const w[] = { "resume", "menu", "pause", 0 }; int i = by_name(t, n, w); char a[40]; if (i >= 0 && caption(t[i].id, a, 40) && has(a, "main menu")) i = -1; /* (never out of the game with one press) */ if (i < 0) return PA_NONE; *want = t[i]; return PA_CLICK; }
  if (btn == PB_SELECT) { static const char *const w[] = { "how to play", "howto", "help", 0 }; if (edit_) return PA_NONE; int i = hint(t, n); if (i < 0) i = by_name(t, n, w); if (i < 0) return PA_NONE; *want = t[i]; return PA_CLICK; }
  if (btn == PB_L || btn == PB_R) { const int dir = btn == PB_R ? 1 : -1; if (puz_n && (tilerot() || (turn_ && hold_ && pieces()))) { turn(dir > 0); return PA_NONE; } if (game_pad_slow()) return PA_NONE; // (there: slow pointer, second Cross)
    if (puz_n && spy_ && pieces()) { if (hold_) return PA_NONE; const int k = piece(dir, want); if (k > 0) return PA_FOCUS; if (k < 0) { static const char *const dn[] = { "arrowdown", "arrowright", "downarrow", "rightarrow", 0 }, *const up[] = { "arrowup", "arrowleft", "uparrow", "leftarrow", 0 }; const int a = by_name(t, n, dir > 0 ? dn : up); if (a >= 0) { *want = t[a]; return PA_CLICK; } } return PA_NONE; } // (the end of the tray: scroll it)
    if (spy_) return PA_NONE;
    return step(cur, t, n, dir, want) ? PA_FOCUS : PA_NONE; }
  int i = btn == PB_TRIANGLE ? hint(t, n) : btn == PB_CIRCLE ? back(t, n) : -1;
  if (i >= 0) { *want = t[i]; return PA_CLICK; } if (btn == PB_CIRCLE) { *key = 0x1b; return PA_KEY; } if (btn == PB_SQUARE) return turn_ ? PA_RCLICK : edit_ ? PA_KEYBOARD : PA_NONE; return PA_NONE; }
static int say(pad_prompt *p, int np, int max, int b, const char *s) { if (np < max) { p[np].btn = b; snprintf(p[np].label, sizeof p[np].label, "%s", s); np++; } return np; }
// (at most six lines; Menu / Pause is START, going back is Circle)
int game_pad_prompts(const pad_tgt *cur, const pad_tgt *t, int n, pad_prompt *p, int max, char *item, int item_n) { int np = 0, map = 0; item[0] = 0; const cls_t *cc = cur && cur->sub != K_ROW ? cls(M32(cur->id)) : 0;
  for (int i = 0; i < n; i++) { const cls_t *c = t[i].sub == K_BUTTON ? cls(M32(t[i].id)) : 0; if (c && has(c->name, "SceneButton")) map++; }
  if (cur && !spy_) { char a[40]; int L = cur->sub == K_BUTTON ? caption(cur->id, a, 40) : 0; if (L > 0 && L <= 14) { a[0] = (char)(a[0] >= 'a' && a[0] <= 'z' ? a[0] - 32 : a[0]); snprintf(item, (size_t)item_n, "%s", a); }
    else snprintf(item, (size_t)item_n, cur->sub == K_CHECK ? "Tick" : cc && has(cc->name, "WordSearch") ? "Hold and mark" : cc && has(cc->name, "BlockPuzzleGameBlock") ? "Hold and push" : "Select"); }
  if (spy_) { np = say(p, np, max, PB_STICK, "Move"); if (pieces() && !hold_) np = say(p, np, max, PB_DPAD, "Next piece"); np = say(p, np, max, PB_CROSS, hold_ ? "Put down" : "Pick up"); if (game_pad_slow()) np = say(p, np, max, PB_L, "Slow"); }
  else np = say(p, np, max, PB_DPAD, "Choose");
  if ((turn_ && hold_ && pieces()) || (puz_n && tilerot())) { np = say(p, np, max, PB_L, "Turn left"); np = say(p, np, max, PB_R, "Turn right"); } else if (edit_) np = say(p, np, max, PB_SQUARE, "Type name");
  if (!spy_ && map > 1) np = say(p, np, max, PB_R, "Next place");
  if (hint(t, n) >= 0) np = say(p, np, max, PB_TRIANGLE, "Hint");
  int b = back(t, n); if (b >= 0) { char a[40]; if (!caption(t[b].id, a, 40)) name_of(t[b].id, a, 40); const int menu = has(a, "menu"), pause = has(a, "pause");
    if (menu || pause) np = say(p, np, max, PB_START, menu ? "Menu" : "Pause"); else if (!cur || spy_ || cur->id != t[b].id) np = say(p, np, max, PB_CIRCLE, has(a, "cancel") ? "Cancel" : "Back"); } // (Cross already does it: not the same word twice)
  return np; }
int game_pad_renew(void) { return 1; } // (pad.h: a move at the resting place now and then, as a real mouse gives; without it the first press on a new menu only lights the button)
