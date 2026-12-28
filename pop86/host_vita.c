#include <time.h>
#include <malloc.h>
// host_vita.c: the PS Vita's side: picture (vita2d: the game's frame copied into an uncached texture, the GPU scales it), sound (SDL2 audio), on-screen keyboard (IME dialog), touch, stick and buttons as the mouse, a log file
#include "host.h"
#include "bars.h"
#include <SDL2/SDL.h>
#include <vita2d.h>
#include <psp2/ime_dialog.h>
#include <psp2/common_dialog.h>
#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <psp2/gxm.h>
#include <psp2/display.h>
#include <vitashark.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef GAME_DIR
#error GAME_DIR, GAME_EXE
#endif
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024; 
#if defined(PAD_KB) && PAD_KB > 0 // vita-elf-create fails when the code ends just before a 64 KB boundary; vita.sh then builds again with this padding
const unsigned char pop_pad[PAD_KB * 1024] __attribute__((used)) = {1};
#endif
#ifndef HEAP_MB
#define HEAP_MB 48
#endif
int _newlib_heap_size_user = HEAP_MB * 1024 * 1024; // (the host's own; the game's memory is one block of its own)
static int rd_on; // (a pointer redraw is running, see draw_frame)
static vita2d_texture *t_; static int v2d_on; static u32 tw = 640, th = 480, tb; static int px = 117, pw = 725, frames, cursor_on, ring_on; static float cx = 320, cy = 240; static u64 t_fps;
static int test_mode;
#include <stdlib.h>
#ifdef POP_FPROF /* function profiler (vita.sh with FPROF=1): 1000 samples a second of pf_cur / pf_imp; every 5 s the top 25 go to prof.txt */
volatile u32 pf_cur; const char *volatile pf_imp;
typedef struct { u32 id; const char *imp; u32 n; } pf_ent; static pf_ent PT[8192];
static int pf_cmp(const void *a, const void *b) { return (int)((const pf_ent *)b)->n - (int)((const pf_ent *)a)->n; }
static struct { u32 id; const char *imp; } pf_ring[1024]; static volatile u32 pf_rw; static FILE *pf_f; // the last 1024 samples (1 a ms), for the spike report
// a picture that took over 40 ms on the game's thread: what the samples during it were (top 10) -> prof.txt, "spike" lines
static void pf_frame_end(void) { static u64 t0; static u32 r0; u64 t = sceKernelGetProcessTimeWide(); u32 r1 = pf_rw;
  if (t0 && t - t0 > 40000 && pf_f && r1 - r0 <= 1024) { pf_ent S[64]; int ns = 0; for (u32 k = r0; k != r1; k++) { u32 id = pf_ring[k & 1023].id; const char *im = pf_ring[k & 1023].imp; int j = 0; while (j < ns && !(S[j].id == id && S[j].imp == im)) j++; if (j == ns) { if (ns == 64) continue; S[ns].id = id; S[ns].imp = im; S[ns].n = 0; ns++; } S[j].n++; }
    qsort(S, (size_t)ns, sizeof S[0], pf_cmp); fprintf(pf_f, "spike %.0f ms at %.1f s:", (t - t0) / 1000.0, t / 1e6); for (int j = 0; j < ns && j < 10; j++) { if (S[j].imp) fprintf(pf_f, " %u [%s]", S[j].n, S[j].imp); else fprintf(pf_f, " %u F_%08x", S[j].n, (unsigned)S[j].id); } fprintf(pf_f, "\n"); fflush(pf_f); }
  t0 = t; r0 = r1; }
static int pf_thread(SceSize as, void *ap) { FILE *f = pf_f; u32 tot = 0, win = 0; u64 t0 = sceKernelGetProcessTimeWide();
  for (;;) { sceKernelDelayThread(1000); const char *im = pf_imp; u32 id = im ? 0 : pf_cur; pf_ring[pf_rw & 1023].id = id; pf_ring[pf_rw & 1023].imp = im; __sync_synchronize(); pf_rw++; u32 h = ((id ? id : (u32)(uintptr_t)im) * 2654435761u) >> 19;
    for (int k = 0; k < 8192; k++, h = (h + 1) & 8191) { if (!PT[h].n) { PT[h].id = id; PT[h].imp = im; PT[h].n = 1; break; } if (PT[h].id == id && PT[h].imp == im) { PT[h].n++; break; } }
    tot++; if (++win < 5000 || !f) continue; win = 0;
    static pf_ent S[8192]; memcpy(S, PT, sizeof S); memset(PT, 0, sizeof PT); qsort(S, 8192, sizeof S[0], pf_cmp); u32 sum = 0; for (int k = 0; k < 8192; k++) sum += S[k].n;
    fprintf(f, "== %.1f s, %u samples\n", (sceKernelGetProcessTimeWide() - t0) / 1e6, sum);
    for (int k = 0; k < 25 && S[k].n; k++) { if (S[k].imp) fprintf(f, "%5.1f %%  [%s]\n", 100.0 * S[k].n / sum, S[k].imp); else fprintf(f, "%5.1f %%  F_%08x\n", 100.0 * S[k].n / sum, (unsigned)S[k].id); }
    fflush(f); }
  return 0; }
static void pf_start(void) { pf_f = fopen(GAME_DIR "/prof.txt", "w"); SceUID t = sceKernelCreateThread("pf_sampler", pf_thread, 0x10000100 - 10, 0x10000, 0, 0x40000 /* core 2 */, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); }
#define PF_MARK(n) const char *pf_o_ = pf_imp; pf_imp = n
#define PF_UNMARK() pf_imp = pf_o_
#else
static void pf_start(void) {}
static void pf_frame_end(void) {}
#define PF_MARK(n) (void)0
#define PF_UNMARK() (void)0
#endif
u64 host_us(void) { return sceKernelGetProcessTimeWide(); } u64 host_wall(void) { return (u64)time(0); } u64 host_tick(void) { return sceKernelGetProcessTimeWide(); }
void host_sleep(u32 ms) { u64 t0 = host_us(); sceKernelDelayThread(ms ? ms * 1000 : 100); pop_st[0]++; pop_st[1] += host_us() - t0; } void host_vsync(void) { sceKernelDelayThread(1000); }
static void v2d_init(void) { if (v2d_on) return; v2d_on = 1; vita2d_init(); vita2d_set_clear_color(0xff000000u); vita2d_set_vblank_wait(1); vita2d_texture_set_alloc_memblock_type(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE); }
void host_begin(const char *d) { (void)d; v2d_init();
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE); sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START); }
// (in the hidden-object collection every game is app0:<g>.self: leaving one starts the collection's menu again; a package of one game has no launcher folder)
static void back_to_launcher(void) { SceIoStat s; if (sceIoGetstat("app0:launcher", &s) < 0) return; char *const av[] = { (char *)"back", 0 }; static const char *const P[] = { "app0:eboot.bin", "app0:/eboot.bin", "app0:launcher.self", "app0:/launcher.self" };
  for (int i = 0; i < 4; i++) { if (sceIoGetstat(P[i], &s) < 0) continue; fprintf(stderr, "back to the collection: %s\n", P[i]); fflush(stderr); const int r = sceAppMgrLoadExec(P[i], av, 0); fprintf(stderr, "  refused: %08x\n", r); fflush(stderr); } }
void host_end(void) { fprintf(stderr, "%d frames in %.1f s\n", frames, (double)host_us() / 1e6); fflush(stderr); back_to_launcher(); sceKernelExitProcess(0); } // (the game's Quit: saves are written by now; straight back to the LiveArea, no other thread can hold the exit up)
static void scb(void *u, Uint8 *b, int n) { (void)u; snd_mix((s16 *)b, (u32)n / 4, 44100); }
void host_sound(void) { static int on; if (on) return; on = 1; SDL_InitSubSystem(SDL_INIT_AUDIO); SDL_AudioSpec w = {.freq = 44100, .format = AUDIO_S16, .channels = 2, .samples = 1024, .callback = scb}, g; SDL_AudioDeviceID d = SDL_OpenAudioDevice(0, 0, &w, &g, 0); if (d) SDL_PauseAudioDevice(d, 0); else fprintf(stderr, "no sound: %s\n", SDL_GetError()); }
#include "touch.h"
#include "zoom.h" // (hidden-object games: picture at the left, zoom window at the right; game_zoom_window)
static u32 pos(void) { return (u32)((int)cy << 16 | (int)cx); }
// the controller's target ring: 48 dots on a circle (radius 26 screen pixels), dark under light, gently pulsing
static void draw_ring(float x, float y) { static int ph; ph++; float r = 26 + 1.5f * __builtin_sinf((float)ph * 0.15f);
  for (int i = 0; i < 48; i++) { float a = (float)i * 0.1309f, ox = __builtin_cosf(a) * r, oy = __builtin_sinf(a) * r;
    vita2d_draw_rectangle(x + ox - 2, y + oy - 2, 4, 4, 0x90000000u); } 
  for (int i = 0; i < 48; i++) { float a = (float)i * 0.1309f, ox = __builtin_cosf(a) * r, oy = __builtin_sinf(a) * r;
    vita2d_draw_rectangle(x + ox - 1, y + oy - 1, 2, 2, 0xe0ffffffu); } }
static void moveto(float x, float y) { if (x < 0) x = 0; if (y < 0) y = 0; if (x > tw - 1) x = (float)tw - 1; if (y > th - 1) y = (float)th - 1; if ((int)x == (int)cx && (int)y == (int)cy) { cx = x; cy = y; return; } cx = x; cy = y; win_mouse((int)x, (int)y); win_post(0x200, 0, pos()); tc_cx = (int)x; tc_cy = (int)y; tc_mvf = tc_frame; }
static void button(int r, int down) { win_mouse((int)cx, (int)cy); win_post(r ? (down ? 0x204 : 0x205) : (down ? 0x201 : 0x202), (u32)down, pos()); }
static void key(u32 vk, int down) { win_post(down ? 0x100 : 0x101, vk, 1); }
#include "host_script.h"
// tests in Vita3K: touches.txt in the game folder, read only when clicks.txt is there too: "30:850,420 33:200,200+850,420" = from this second a finger on the screen (960x544) for 0.15 s; "+" a second one with it
static int test_mode; static void tap_script(SceTouchData *t) { static char b[2048]; static const char *p; static int init; if (!test_mode) return; if (!init) { init = 1; FILE *f = fopen(GAME_DIR "/touches.txt", "r"); if (f) { b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); p = b; fprintf(stderr, "TEST: scripted touches: %s\n", b); } }
  double at; int x, y, x2 = -1, y2 = -1, n = 0; const double now = (double)host_us() / 1e6; while (p && *p == ' ') p++; if (!p || sscanf(p, "%lf:%d,%d%n", &at, &x, &y, &n) != 3 || !n || now < at) return; { int k = 0; if (p[n] == '+' && sscanf(p + n, "+%d,%d%n", &x2, &y2, &k) == 2) n += k; }
  double len = 0.15; { int k = 0, x3, y3; if (p[n] == '>' && sscanf(p + n, ">%d,%d%n", &x3, &y3, &k) == 2) { n += k; len = 1.1; double f = (now - at - 0.1) / 0.7; if (f < 0) f = 0; if (f > 1) f = 1; x += (int)((x3 - x) * f); y += (int)((y3 - y) * f); } } // ("30:100,100>300,100": a drag, 0.7 s, then a short rest)
  if (now > at + len) { p += n; return; } t->reportNum = x2 >= 0 ? 2 : 1; t->report[0].id = 100; t->report[0].x = (SceInt16)(x * 2); t->report[0].y = (SceInt16)(y * 2); t->report[1].id = 101; t->report[1].x = (SceInt16)(x2 * 2); t->report[1].y = (SceInt16)(y2 * 2); }
static const char *clicks_file(void) { static char b[4096]; FILE *f = fopen(GAME_DIR "/clicks.txt", "r"); if (!f) return 0; size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0; for (char *q = b; *q; q++) if (*q == '\n' || *q == '\r') *q = ' '; fprintf(stderr, "test clicks: %s\n", b); return b; }
static void host_events_(void);
// On-screen keyboard (Triangle): the system's IME dialog; its text goes to the game as WM_CHAR. The render thread keeps the dialog drawn.
static SceWChar16 ime_buf[64], ime_title[] = {'N','a','m','e',0}; static volatile int ime_open_;
static int ime_max = 20, ime_clear, ime_enter; // (host_text_entry: a text to start from, the box's length, clear the box first, Enter after)
static int zw_on(void); static u64 ime_t0;
static void ime_open(void) { if (ime_open_) return; const u64 it0 = host_us(); SceImeDialogParam p; sceImeDialogParamInit(&p); p.supportedLanguages = 0; p.languagesForced = SCE_FALSE; p.type = SCE_IME_TYPE_BASIC_LATIN; p.option = 0; p.title = ime_title; p.maxTextLength = (SceUInt32)ime_max; p.initialText = ime_buf; p.inputTextBuffer = ime_buf; if (sceImeDialogInit(&p) >= 0) ime_open_ = 1; else fprintf(stderr, "IME dialog failed\n"); ime_t0 = host_us(); if (zw_on()) fprintf(stderr, "[ime] opened at %.1f s, the call took %.0f ms\n", ime_t0 / 1e6, (ime_t0 - it0) / 1e3); }
static void ime_plain(void) { if (ime_open_) return; ime_max = 20; ime_clear = ime_enter = 0; memset(ime_buf, 0, sizeof ime_buf); ime_open(); }
// the keyboard for a name box of the game: starts with initial (ASCII), at most max characters; on OK the box is cleared, the text typed
// in and Enter pressed (the game's OK); on Back nothing happens and the game's box stays as it is
void host_text_entry(const char *initial, int max, int clear, int enter) { if (ime_open_) return; memset(ime_buf, 0, sizeof ime_buf); for (int i = 0; i < 63 && initial[i]; i++) ime_buf[i] = (u8)initial[i];
  ime_max = max > 0 && max < 63 ? max : 20; ime_clear = clear; ime_enter = enter; ime_open(); }
static void ime_poll(void) { if (!ime_open_ || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) return; SceImeDialogResult r; memset(&r, 0, sizeof r); sceImeDialogGetResult(&r); if (r.button == SCE_IME_DIALOG_BUTTON_ENTER) { if (ime_clear) for (int i = 0; i < ime_max + 2; i++) { win_post(0x100, 8, 1); win_post(0x102, 8, 1); win_post(0x101, 8, 0xc0000001u); }
    for (int i = 0; i < 63 && ime_buf[i]; i++) if (ime_buf[i] >= 32 && ime_buf[i] < 127) win_post(0x102, (u32)ime_buf[i], 1); if (ime_enter) { win_post(0x100, 13, 1); win_post(0x102, 13, 1); win_post(0x101, 13, 0xc0000001u); } }
  const u64 it1 = host_us(); sceImeDialogTerm(); ime_open_ = 0; if (zw_on()) fprintf(stderr, "[ime] closed at %.1f s (open for %.1f s), button %d, the call took %.0f ms\n", host_us() / 1e6, (it1 - ime_t0) / 1e6, (int)r.button, (host_us() - it1) / 1e3); }
// pad.h's host side: the hidden pointer follows the highlight; the buttons are the game's mouse buttons and keys
static void pad_host_move(int x, int y) { moveto((float)x, (float)y); }
static void pad_host_button(int r, int down) { button(r, down); }
static void pad_host_key(u32 vk, int down) { key(vk, down); }
static void pad_host_keyboard(void) { ime_plain(); }
// the Vita's user name (the profile name of games with players: native/<game>/profile.c)
int host_username(char *o, int n) { static int init; if (!init) { init = 1; SceAppUtilInitParam ip; SceAppUtilBootParam bp; memset(&ip, 0, sizeof ip); memset(&bp, 0, sizeof bp); sceAppUtilInit(&ip, &bp); }
  char u[SCE_SYSTEM_PARAM_USERNAME_MAXSIZE]; memset(u, 0, sizeof u); if (sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, (SceChar8 *)u, sizeof u) < 0 || !u[0]) return 0;
  snprintf(o, (size_t)n, "%s", u); return 1; }
// pad.h's picture (render thread, inside the frame's drawing): the highlight, the label of Cross beside it, the prompts in the side bars.
// Glyphs are drawn shapes in the usual colours (no button art from anywhere); text in the system font.
static vita2d_pgf *pd_font;
static void pd_thick_line(float x0, float y0, float x1, float y1, u32 c) { for (int o = -1; o <= 1; o++) { vita2d_draw_line(x0 + o, y0, x1 + o, y1, c); vita2d_draw_line(x0, y0 + o, x1, y1 + o, c); } }
static void pd_pill(float x, float y, float w, float h, u32 c) { float r = h / 2; vita2d_draw_rectangle(x + r, y, w - 2 * r, h, c); vita2d_draw_fill_circle(x + r, y + r, r, c); vita2d_draw_fill_circle(x + w - r, y + r, r, c); }
static void pd_text_c(float x, float y, float sc, u32 c, const char *t) { if (!pd_font) return; int w = vita2d_pgf_text_width(pd_font, sc, t); vita2d_pgf_draw_text(pd_font, (int)(x - w / 2.0f), (int)(y + 6 * sc), c, sc, t); }
static void pd_glyph(int b, float x, float y) { // centre x, y; about 24 pixels
  if (b == PB_CROSS || b == PB_CIRCLE || b == PB_TRIANGLE || b == PB_SQUARE) { vita2d_draw_fill_circle(x, y, 12, 0xff5a5a5au); vita2d_draw_fill_circle(x, y, 11, 0xff202020u);
    if (b == PB_CROSS) { pd_thick_line(x - 5, y - 5, x + 5, y + 5, 0xffe8b27cu); pd_thick_line(x - 5, y + 5, x + 5, y - 5, 0xffe8b27cu); }
    else if (b == PB_CIRCLE) { vita2d_draw_fill_circle(x, y, 6.5f, 0xff6a6affu); vita2d_draw_fill_circle(x, y, 4.2f, 0xff202020u); }
    else if (b == PB_TRIANGLE) { pd_thick_line(x, y - 6, x - 6, y + 4.5f, 0xffa0e240u); pd_thick_line(x, y - 6, x + 6, y + 4.5f, 0xffa0e240u); pd_thick_line(x - 6, y + 4.5f, x + 6, y + 4.5f, 0xffa0e240u); }
    else { vita2d_draw_rectangle(x - 5.5f, y - 5.5f, 11, 2, 0xffdc82e6u); vita2d_draw_rectangle(x - 5.5f, y + 3.5f, 11, 2, 0xffdc82e6u); vita2d_draw_rectangle(x - 5.5f, y - 5.5f, 2, 11, 0xffdc82e6u); vita2d_draw_rectangle(x + 3.5f, y - 5.5f, 2, 11, 0xffdc82e6u); } return; }
  if (b == PB_L || b == PB_R) { pd_pill(x - 14, y - 9, 28, 18, 0xff5a5a5au); pd_pill(x - 13, y - 8, 26, 16, 0xff202020u); pd_text_c(x, y, 0.75f, 0xffffffffu, b == PB_L ? "L" : "R"); return; }
  if (b == PB_START || b == PB_SELECT) { pd_pill(x - 17, y - 7, 34, 14, 0xff5a5a5au); pd_pill(x - 16, y - 6, 32, 12, 0xff202020u); pd_text_c(x, y, 0.48f, 0xffffffffu, b == PB_START ? "START" : "SELECT"); return; }
  if (b == PB_DPAD) { vita2d_draw_fill_circle(x, y, 12, 0xff202020u); vita2d_draw_rectangle(x - 3, y - 9, 6, 18, 0xffc8c8c8u); vita2d_draw_rectangle(x - 9, y - 3, 18, 6, 0xffc8c8c8u); vita2d_draw_rectangle(x - 1, y - 1, 2, 2, 0xff202020u); return; }
  if (b == PB_STICK) { vita2d_draw_fill_circle(x, y, 12, 0xff5a5a5au); vita2d_draw_fill_circle(x, y, 11, 0xff202020u); vita2d_draw_fill_circle(x, y, 7, 0xff707070u); vita2d_draw_fill_circle(x, y, 5, 0xff404040u); return; } }
// rows of glyph + label in one side bar (x0, width bw), centred on the screen's height
// the prompts' words in the game's own font (pad_api.h game_pad_font: PopCap fontboy - an 8-bit grey PNG of alpha, glyphs in rows of
// height + 2 pixels, each glyph b + 2 wide with its pixels 1 in; advance a + b + c). Decoded once (zlib; no PNG library here); the system
// font when the game names none.
#include <zlib.h>
typedef struct { short x, y, w, a, c, ok; } gf_glyph;
static vita2d_texture *gf_tex; static gf_glyph gf_g[128]; static int gf_h, gf_asc, gf_space, gf_tried; static float gf_k = 1;
static const u8 *gf_pl; static u32 gf_npl; static int gf_ct; // (the last PNG's colour type: 0 grey, 3 palette (gf_pl, gf_npl entries))
static u8 *gf_png(const u8 *p, u32 n, u32 *ow, u32 *oh) { gf_pl = 0; gf_npl = 0; gf_ct = 0; // (8-bit grey, RGB, palette or RGBA; not interlaced: w * h * bytes per pixel)
  if (n < 33 || memcmp(p, "\x89PNG", 4)) return 0; u32 w = 0, h = 0, zn = 0, bp = 1; u8 *z = malloc(n), *raw = 0, *out = 0; if (!z) return 0;
  for (u32 o = 8; o + 12 <= n;) { u32 L = (u32)p[o] << 24 | p[o + 1] << 16 | p[o + 2] << 8 | p[o + 3]; const u8 *t = p + o + 4, *d = t + 4; if (o + 12 + L > n) break;
    if (!memcmp(t, "IHDR", 4)) { w = (u32)d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3]; h = (u32)d[4] << 24 | d[5] << 16 | d[6] << 8 | d[7];
      if (d[8] != 8 || (d[9] != 0 && d[9] != 2 && d[9] != 3 && d[9] != 6) || d[12] != 0 || w > 1024 || h > 1024) { free(z); return 0; } gf_ct = d[9]; bp = d[9] == 2 ? 3 : d[9] == 6 ? 4 : 1; }
    else if (!memcmp(t, "PLTE", 4)) { gf_pl = d; gf_npl = L / 3; }
    else if (!memcmp(t, "IDAT", 4)) { memcpy(z + zn, d, L); zn += L; } o += 12 + L; }
  u32 st = w * bp; uLongf rn = (uLongf)(st + 1) * h; if (!w || !h || !(raw = malloc(rn)) || uncompress(raw, &rn, z, zn) != Z_OK || rn != (uLongf)(st + 1) * h || !(out = malloc(st * h))) { free(z); free(raw); free(out); return 0; }
  for (u32 y = 0; y < h; y++) { const u8 *r = raw + y * (st + 1) + 1; u8 *q = out + y * st, *u = y ? q - st : 0; int f = r[-1];
    for (u32 x = 0; x < st; x++) { int A = x >= bp ? q[x - bp] : 0, B = u ? u[x] : 0, C = x >= bp && u ? u[x - bp] : 0, v = r[x];
      if (f == 1) v += A; else if (f == 2) v += B; else if (f == 3) v += (A + B) / 2; else if (f == 4) { int pp = A + B - C, pa = abs(pp - A), pb = abs(pp - B), pc = abs(pp - C); v += pa <= pb && pa <= pc ? A : pb <= pc ? B : C; }
      q[x] = (u8)v; } }
  free(z); free(raw); *ow = w; *oh = h; return out; }
static int gf_attr(const char *x, const char *end, const char *nm) { const char *f = x; size_t l = strlen(nm); while ((f = strstr(f, nm)) && f < end) { if (f[l] == '=' && f[l + 1] == '"') return atoi(f + l + 2); f += l; } return -9999; }
static void gf_load(void) { if (gf_tried) return; gf_tried = 1; const u8 *png; const char *xml; u32 np, nx; if (!game_pad_font || !game_pad_font(&png, &np, &xml, &nx)) return;
  char *x = malloc(nx + 1); if (!x) return; memcpy(x, xml, nx); x[nx] = 0; const char *fe = strchr(x, '>'); if (!fe) { free(x); return; }
  gf_h = gf_attr(x, fe, "height"); gf_asc = gf_attr(x, fe, "ascent"); gf_space = gf_attr(x, fe, "spaceWidth"); u32 w, h; u8 *a = gf_png(png, np, &w, &h);
  if (!a || gf_ct != 0 || gf_h <= 0 || gf_h > 200 || gf_asc <= 0) { free(x); free(a); fprintf(stderr, "[pad] the game's font: not readable, system font\n"); return; }
  int row = -1, cx = 0, n = 0; for (const char *q = x; *q; q++) { if (!strncmp(q, "<!-- row", 8)) { row++; cx = 0; continue; } if (strncmp(q, "<glyph", 6) || row < 0) continue; const char *e = strchr(q, '>'); if (!e) break;
    int ch = gf_attr(q, e, "char"), ga = gf_attr(q, e, "a"), gb = gf_attr(q, e, "b"), gc = gf_attr(q, e, "c"); if (gb < 0 || ga == -9999 || gc == -9999) break;
    if (ch > 32 && ch < 128) { gf_g[ch] = (gf_glyph){ (short)(cx + 1), (short)(row * (gf_h + 2) + 1), (short)gb, (short)ga, (short)gc, 1 }; n++; } cx += gb + 2; q = e; }
  free(x); if (n < 60 || (u32)((row + 1) * (gf_h + 2)) > h) { free(a); fprintf(stderr, "[pad] the game's font: %d glyphs, %d rows for %u pixels: system font\n", n, row + 1, h); return; }
  gf_tex = vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8); if (gf_tex) { u32 *d = vita2d_texture_get_datap(gf_tex), st = vita2d_texture_get_stride(gf_tex) / 4;
    for (u32 y = 0; y < h; y++) for (u32 i = 0; i < w; i++) d[y * st + i] = (u32)a[y * w + i] << 24 | 0xffffffu; vita2d_texture_set_filters(gf_tex, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); }
  free(a); gf_k = 17.0f / (float)gf_asc; fprintf(stderr, "[pad] the game's font for the prompts: %d glyphs, %ux%u\n", n, w, h); }
// width / drawing of words; sc as for the system font, y = its baseline
static float tx_w(float sc, const char *t) { if (!gf_tex) return pd_font ? (float)vita2d_pgf_text_width(pd_font, sc, t) : 0; float k = sc * gf_k, w = 0;
  for (; *t; t++) { int c = (u8)*t; if (c < 128 && gf_g[c].ok) w += (float)(gf_g[c].a + gf_g[c].w + gf_g[c].c) * k; else w += (float)gf_space * k; } return w; }
static void tx_draw(float x, float y, u32 col, float sc, const char *t) { if (!gf_tex) { if (pd_font) vita2d_pgf_draw_text(pd_font, (int)x, (int)y, col, sc, t); return; } float k = sc * gf_k, top = y - (float)gf_asc * k;
  for (int pass = 0; pass < 2; pass++) { float px_ = x + (pass ? 0 : 1.5f); for (const char *s = t; *s; s++) { int c = (u8)*s; if (c >= 128 || !gf_g[c].ok) { px_ += (float)gf_space * k; continue; } const gf_glyph *g = &gf_g[c];
      vita2d_draw_texture_tint_part_scale(gf_tex, px_ + (float)g->a * k, top + (pass ? 0 : 1.5f), g->x, g->y, g->w, gf_h, k, k, pass ? col : 0xc0000000u); px_ += (float)(g->a + g->w + g->c) * k; } } }
// (12-24) both side bars together: one text size for every prompt (the largest that fits the widest label; a label too long even so
// goes on two lines, split at the space nearest its middle), each bar's glyph + words block centred in its box, both boxes the same
// height and place. (Before: each label shrank alone to a floor of 0.58 and still ran past the box; sizes and boxes differed.)
static int pd_split(const char *t, char *l1, char *l2, int n) { int L = (int)strlen(t), best = -1; for (int i = 1; i < L - 1; i++) if (t[i] == ' ' && (best < 0 || abs(2 * i - L) < abs(2 * best - L))) best = i;
  if (best < 0 || best >= n || L - best > n) return 0; memcpy(l1, t, (size_t)best); l1[best] = 0; int e = best; while (e > 0 && l1[e - 1] == ' ') l1[--e] = 0; snprintf(l2, (size_t)n, "%s", t + best + 1); return 1; }
static void pd_bars(const pad_view *v, float lx, float lw, float rx, float rw) {
  int idx[2][PAD_NP], m[2] = { 0, 0 }; for (int i = 0; i < v->np; i++) { int b = v->p[i].btn, l = b == PB_DPAD || b == PB_L || b == PB_R || b == PB_STICK || b == PB_SELECT; idx[l ? 0 : 1][m[l ? 0 : 1]++] = i; }
  if (!m[0] && !m[1]) return; const int txt = pd_font || gf_tex; const float GL = 24, GAP = 7, PADX = 7, bw_[2] = { lw, rw }, bx_[2] = { lx, rx };
  const float avail = (lw < rw ? lw : rw) - 8 - 2 * PADX - GL - GAP; float sc = 0.82f; char L1[PAD_NP * 2][24], L2[PAD_NP * 2][24]; int two[2][PAD_NP];
  if (txt) for (; sc > 0.5f; sc -= 0.02f) { int ok = 1; for (int s_ = 0; s_ < 2 && ok; s_++) for (int j = 0; j < m[s_] && ok; j++) { const char *t = v->p[idx[s_][j]].label;
      if (tx_w(sc, t) <= avail) continue; char a1[24], a2[24]; if (!pd_split(t, a1, a2, 24) || tx_w(sc, a1) > avail || tx_w(sc, a2) > avail) ok = 0; } if (ok) break; }
  const float lh = 19 * sc, rh1 = 34, rh2 = 34 + lh * 0.85f; float hs[2] = { 0, 0 }, tw[2] = { 0, 0 };
  for (int s_ = 0; s_ < 2; s_++) for (int j = 0; j < m[s_]; j++) { const char *t = v->p[idx[s_][j]].label; char *a1 = L1[s_ * PAD_NP + j], *a2 = L2[s_ * PAD_NP + j];
      two[s_][j] = txt && tx_w(sc, t) > avail && pd_split(t, a1, a2, 24); if (!two[s_][j]) { snprintf(a1, 24, "%s", t); a2[0] = 0; }
      float w = txt ? tx_w(sc, a1) : 0; if (two[s_][j] && tx_w(sc, a2) > w) w = tx_w(sc, a2); if (w > tw[s_]) tw[s_] = w; hs[s_] += two[s_][j] ? rh2 : rh1; }
  const float H = (hs[0] > hs[1] ? hs[0] : hs[1]) + 16, top = 272 - H / 2;
  for (int s_ = 0; s_ < 2; s_++) { if (!m[s_]) continue; const float x0 = bx_[s_], bw = bw_[s_]; vita2d_draw_rectangle(x0 + 4, top, bw - 8, H, 0x90000000u);
    const float blk = GL + (txt ? GAP + tw[s_] : 0), bx = x0 + 4 + (bw - 8 - blk) / 2; float y = top + (H - hs[s_]) / 2;
    for (int j = 0; j < m[s_]; j++) { const float rh = two[s_][j] ? rh2 : rh1, yc = y + rh / 2; pd_glyph(v->p[idx[s_][j]].btn, bx + GL / 2, yc);
      if (txt) { const char *a1 = L1[s_ * PAD_NP + j], *a2 = L2[s_ * PAD_NP + j]; const float tx = bx + GL + GAP;
        if (two[s_][j]) { tx_draw(tx, yc - lh / 2 + 6.5f * sc, 0xfff0f0f0u, sc, a1); tx_draw(tx, yc + lh / 2 + 6.5f * sc, 0xfff0f0f0u, sc, a2); } else tx_draw(tx, yc + 7 * sc, 0xfff0f0f0u, sc, a1); }
      y += rh; } } }
#define PAD_SKIN_DRAW
#include "pad_skin.h" // (hidden-object games: prompts and highlight in the game's own art)
static void pad_draw(float ox, float sx, float sy, float gw) { if (!pd_font) pd_font = vita2d_load_default_pgf(); gf_load(); pad_view v = pv_[pv_i];
  const skin_out *S = zw_on() ? ps_get() : 0; if (S) { static int sp_; sp_ += !rd_on; const int sized = v.w > 0 && v.h > 0; const float w = sized ? v.w * sx : 40, h = sized ? v.h * sy : 40; // (absent: everything below as before)
    if (v.focus) ps_focus(S, ox + v.x * sx - w / 2, v.y * sy - h / 2, w, h, 0.5f + 0.5f * __builtin_sinf((float)sp_ * 0.12f)); else v.item[0] = 0;
    if (v.show) ps_prompts(S, &v, ox + gw * sx); return; }
  static int ph; ph++; float pulse = 0.5f + 0.5f * __builtin_sinf((float)ph * 0.12f); u32 a = (u32)(170 + 85 * pulse) << 24, gold = a | 0x30c8ffu;
  if (v.focus) { float x = ox + v.x * sx, y = v.y * sy;
    if (v.kind == 3 && v.w > 0 && v.h > 0) { float w = v.w * sx - 4, h = v.h * sy - 4, l = x - w / 2, t = y - h / 2; //
      vita2d_draw_rectangle(l + 4, t + 4, w - 8, h - 8, (u32)(0x18 + 0x20 * pulse) << 24 | 0x30c8ffu); // (a faint gold wash inside)
      for (int k = 0; k < 3; k++) { float e = k == 0 ? 2 + 2 * pulse : k == 1 ? 1 : 0, th = k == 0 ? 4 : k == 1 ? 6 : 4; u32 c = k == 0 ? (u32)(0x50 + 0x40 * pulse) << 24 | 0x30c8ffu : k == 1 ? 0xb0000000u : 0xff000000u | (pulse > 0.5f ? 0x60e0ffu : 0x30c8ffu);
        vita2d_draw_rectangle(l + 4 - e, t - e, w - 8 + 2 * e, th, c); vita2d_draw_rectangle(l + 4 - e, t + h - th + e, w - 8 + 2 * e, th, c);
        vita2d_draw_rectangle(l - e, t + 4 - e, th, h - 8 + 2 * e, c); vita2d_draw_rectangle(l + w - th + e, t + 4 - e, th, h - 8 + 2 * e, c);
        vita2d_draw_rectangle(l + 2 - e, t + 2 - e, th, th, c); vita2d_draw_rectangle(l + w - 2 - th + e, t + 2 - e, th, th, c); vita2d_draw_rectangle(l + 2 - e, t + h - 2 - th + e, th, th, c); vita2d_draw_rectangle(l + w - 2 - th + e, t + h - 2 - th + e, th, th, c); } }
    else { float r = ((v.w > v.h ? v.w : v.h) > 0 ? (v.w > v.h ? v.w : v.h) / 2 : 26) * sx + 3 + 2 * pulse;
      for (int i = 0; i < 64; i++) { float an = (float)i * 0.09817f, dx = __builtin_cosf(an) * r, dy = __builtin_sinf(an) * r; vita2d_draw_rectangle(x + dx - 3, y + dy - 3, 6, 6, 0x90000000u); }
      for (int i = 0; i < 64; i++) { float an = (float)i * 0.09817f, dx = __builtin_cosf(an) * r, dy = __builtin_sinf(an) * r; vita2d_draw_rectangle(x + dx - 2, y + dy - 2, 4, 4, gold); } }
    if (v.item[0] && (pd_font || gf_tex)) { float sc = 0.8f, tw2 = tx_w(sc, v.item); float w = 24 + 6 + tw2 + 12, h = 26, half = (v.h > 0 ? v.h : 52) * sy / 2;
      float l = x - w / 2, t = y - half - h - 6; if (t < 2) t = y + half + 6; if (l < ox + 2) l = ox + 2; if (l + w > ox + gw * sx - 2) l = ox + gw * sx - 2 - w;
      pd_pill(l, t, w, h, 0xd0101010u); pd_glyph(PB_CROSS, l + 14, t + h / 2); tx_draw(l + 30, t + h / 2 + 6, 0xffffffffu, sc, v.item); } }
  if (v.show && v.np) pd_bars(&v, 0, ox, ox + gw * sx, 960 - (ox + gw * sx)); }
#include "padq.h" // (every button press since the last read)
#include "fpsbox.h" // (hold SELECT: 30 / 60 frames a second, for games that ask: game_fps_menu)
void host_events(void) { u64 t0 = host_us(); host_events_(); pop_st[5] += host_us() - t0; }
// a stick pushed nearly straight goes straight: within about 9 degrees of an axis the other one is 0 (and it fades in from there)
static void stick_straight(float *ax, float *ay) { const float x = *ax < 0 ? -*ax : *ax, y = *ay < 0 ? -*ay : *ay; const float k = 0.16f; if (x + y <= 0) return; if (y < x * k) *ay = 0; else if (x < y * k) *ax = 0; else if (y < x) *ay *= (y - x * k) / (y * (1 - k)); else *ax *= (x - y * k) / (x * (1 - k)); }
static void host_events_(void) { // called by the game's message loop, often: the pads are read at most 120 times a second
  { static int i; static const char *src; if (!i) { i = 1; src = clicks_file(); test_mode = src != 0; } if (src) script(src);
    static const char *ps; static int pi; if (!pi) { pi = 1; if (src) { static char pb[2048]; FILE *f = fopen(GAME_DIR "/pads.txt", "r"); if (f) { size_t n = fread(pb, 1, sizeof pb - 1, f); fclose(f); while (n && (u8)pb[n - 1] <= 32) n--; pb[n] = 0; for (char *q = pb; *q; q++) if (*q == '\n' || *q == '\r') *q = ' '; if (n) { ps = pb; fprintf(stderr, "TEST: scripted buttons from pads.txt: %s\n", pb); } } } } if (ps) pad_script(ps); }
  static u64 last; static u32 old; static int tdown; u64 now = host_us(); if (now - last < 8000) return; float dt = last ? (float)(now - last) / 1e6f : 0; if (dt > 0.05f) dt = 0.05f; last = now; ime_poll(); // (the on-screen keyboard's text. The trophy setup dialog has no buttons: the game keeps its input while it shows, as in BJ3; blocking it froze the menus for its 5-10 s, 2026-12-23)
  SceCtrlData p; if (pad_on() && sceCtrlPeekBufferPositive(0, &p, 1) >= 0) { // pad.h: highlight and prompts (the game lists its targets)
    u32 b = 0; static const u32 m[][2] = { {SCE_CTRL_CROSS, PB_CROSS}, {SCE_CTRL_CIRCLE, PB_CIRCLE}, {SCE_CTRL_SQUARE, PB_SQUARE}, {SCE_CTRL_TRIANGLE, PB_TRIANGLE}, {SCE_CTRL_LTRIGGER, PB_L}, {SCE_CTRL_RTRIGGER, PB_R},
      {SCE_CTRL_START, PB_START}, {SCE_CTRL_SELECT, PB_SELECT}, {SCE_CTRL_UP, PB_UP}, {SCE_CTRL_DOWN, PB_DOWN}, {SCE_CTRL_LEFT, PB_LEFT}, {SCE_CTRL_RIGHT, PB_RIGHT} };
    for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) if (p.buttons & m[i][0]) b |= m[i][1];
    if (fb_input(p.buttons)) { b = 0; p.buttons = 0; p.lx = p.ly = 128; } // (fpsbox.h: the frame-rate box has the buttons)
    if (!zw_on()) pad_input(b); else { static SceCtrlData r[64]; pq_sample s[64]; const int rn = sceCtrlPeekBufferPositive(0, r, 64); // (the hidden object games: every press since the last read, padq.h)
      for (int k = 0; k < rn; k++) { s[k].t = r[k].timeStamp; s[k].b = 0; for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) if (r[k].buttons & m[i][0]) s[k].b |= m[i][1]; }
      if (rn > 0 && pq_read(s, rn, ime_open_ != 0, pd_frame_n, pd_xq || pd_xup ? PB_CROSS : 0, pad_input)) { p.buttons = 0; p.lx = p.ly = 128; } }
    float ax = (p.lx - 127.5f) / 127.5f, ay = (p.ly - 127.5f) / 127.5f, mm = ax * ax + ay * ay; stick_straight(&ax, &ay);
    if (!pd_nt || (pd_free && !(game_pad_jumps && game_pad_jumps()))) { float d = pd_free ? 0.3f : 0.6f; const int hx = ((p.buttons & SCE_CTRL_RIGHT) != 0) - ((p.buttons & SCE_CTRL_LEFT) != 0), hy = ((p.buttons & SCE_CTRL_DOWN) != 0) - ((p.buttons & SCE_CTRL_UP) != 0); if (hx || hy) { const float k = hx && hy ? 0.7071f : 1; ax = d * k * (float)hx; ay = d * k * (float)hy; mm = 1; } } // (both axes from the d-pad: the stick's resting value on the other one made the pointer drift sideways) // (nothing to jump to, or the free pointer of gameplay: the d-pad moves the pointer, slowly in gameplay)
    float fine = 1; if ((zw_on() || game_pad_slow) && pd_free) { const float rx = (p.rx - 127.5f) / 127.5f, ry = (p.ry - 127.5f) / 127.5f, rr = rx * rx + ry * ry; if (rr > 0.06f && mm <= 0.04f) { ax = rx; ay = ry; mm = rr; stick_straight(&ax, &ay); fine = 0.35f; } else if (game_pad_slow && game_pad_slow() && (b & PB_L)) fine = 0.35f; } // (the right stick, or L held: a slow pointer for small things)
    if (mm > 0.04f) { float sp = fine * 620 * dt * (0.35f + 0.65f * (mm > 1 ? 1 : mm)); pad_stick(); moveto(cx + ax * sp, cy + ay * sp); }
    cursor_on = !pd_mode && pd_show; old = p.buttons; }
  else if (sceCtrlPeekBufferPositive(0, &p, 1) >= 0) {
    // the game lists targets (native/<game>/input.c game_targets: x, y, kind): in a level / the bonus round (kinds 0, 1, 2, 4: orders,
    // kitchens, topping spots and buttons) the d-pad jumps to the next target that way, L / R = previous / next kitchen (topping
    // button; the police station too), Triangle = next waiting order (free spot for the picked topping), Square = next tip or coupon,
    // Cross = left button, Circle = right button (puts back what is carried). On menus
    // and dialogs (kind 3: their buttons) the d-pad jumps between buttons; L = right button, R = left button, Triangle = keyboard.
    // With no targets the d-pad moves the pointer. A ring marks the target the controller jumped to (until the stick or a touch moves on).
    int T[3]; int nt = game_targets ? game_targets(T, 1) : 0, lvl = nt > 0 && T[2] != 3, menu = nt > 0 && T[2] == 3; u32 nb = p.buttons & ~old;
    if (nt) { int tx, ty, ok = 0, dx = 0, dy = 0;
      if (nb & SCE_CTRL_LEFT) dx = -1; else if (nb & SCE_CTRL_RIGHT) dx = 1; else if (nb & SCE_CTRL_UP) dy = -1; else if (nb & SCE_CTRL_DOWN) dy = 1;
      if (dx || dy) { ok = nav_dir((int)cx, (int)cy, dx, dy, &tx, &ty); if (!ok && (menu || !ring_on)) ok = nav_near((int)cx, (int)cy, 30, &tx, &ty); }
      else if (lvl && (nb & SCE_CTRL_LTRIGGER)) ok = nav_kind((int)cx, (int)cy, 1, -1, &tx, &ty); else if (lvl && (nb & SCE_CTRL_RTRIGGER)) ok = nav_kind((int)cx, (int)cy, 1, 1, &tx, &ty);
      else if (lvl && (nb & SCE_CTRL_TRIANGLE)) ok = nav_kind((int)cx, (int)cy, 0, 1, &tx, &ty);
      else if (lvl && (nb & SCE_CTRL_SQUARE)) ok = nav_kind((int)cx, (int)cy, 4, 1, &tx, &ty);
      if (ok) { cursor_on = 1; ring_on = 1; moveto((float)tx, (float)ty); } }
    float ax = (p.lx - 127.5f) / 127.5f, ay = (p.ly - 127.5f) / 127.5f, m = ax * ax + ay * ay;
    if (!nt) { const int hx = ((p.buttons & SCE_CTRL_RIGHT) != 0) - ((p.buttons & SCE_CTRL_LEFT) != 0), hy = ((p.buttons & SCE_CTRL_DOWN) != 0) - ((p.buttons & SCE_CTRL_UP) != 0); if (hx || hy) { ax = 0.6f * (float)hx; ay = 0.6f * (float)hy; m = 1; } }
    if (m > 0.04f) { float v = 620 * dt * (0.35f + 0.65f * (m > 1 ? 1 : m)); cursor_on = 1; ring_on = 0; moveto(cx + ax * v, cy + ay * v); }
    u32 d = p.buttons ^ old, lb = lvl ? SCE_CTRL_CROSS : (SCE_CTRL_CROSS | SCE_CTRL_RTRIGGER), rb = lvl ? SCE_CTRL_CIRCLE : (SCE_CTRL_SQUARE | SCE_CTRL_LTRIGGER);
    if (d & lb) { int dn = (p.buttons & lb) != 0, od = (old & lb) != 0; if (dn != od) button(0, dn); if (dn) cursor_on = 1; }
    if (d & rb) { int dn = (p.buttons & rb) != 0, od = (old & rb) != 0; if (dn != od) button(1, dn); }
    if (!lvl && (d & p.buttons & SCE_CTRL_TRIANGLE)) ime_plain(); if (d & SCE_CTRL_SELECT) { int dn = (p.buttons & SCE_CTRL_SELECT) != 0; key(8, dn); if (dn) win_post(0x102, 8, 1); }
    if (d & SCE_CTRL_START) { key('P', (p.buttons & SCE_CTRL_START) != 0); } if (!lvl && (d & SCE_CTRL_CIRCLE)) key(0x1b, (p.buttons & SCE_CTRL_CIRCLE) != 0); old = p.buttons; }
  SceTouchData t; if (!fb_open && sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) >= 0) { tap_script(&t); // the front panel as the mouse: touch.h (press / drag / drop rules)
    if (zw_on()) { static u8 was[256]; static int main_ = -1; u8 is[256] = { 0 }; int m = -1; pd_plate = ps_plate != 0; // (was: 1 a finger on the picture, 2 one that began on the prompts' plate; each finger keeps its part)
      for (int i = 0; i < (int)t.reportNum && i < 6; i++) { const int id = t.report[i].id & 255; int st = was[id]; if (!st) { const int b = pd_plate ? ps_at(t.report[i].x * 0.5f, t.report[i].y * 0.5f) : 0; st = b ? 2 : 1; if (b) pad_tap(b); } is[id] = (u8)st; if (st == 1 && (m < 0 || id == main_)) m = i; }
      memcpy(was, is, sizeof was); main_ = m >= 0 ? t.report[m].id & 255 : -1; const float sx = m < 0 ? 0 : t.report[m].x * 0.5f, sy = m < 0 ? 0 : t.report[m].y * 0.5f;
      if (m >= 0) { cursor_on = 0; ring_on = 0; pad_touch(); if (!tdown) { tdown = 1; zt_down(sx, sy, pw, (int)tw, (int)th, now / 1000); } else zt_move(sx, sy, pw, (int)tw, (int)th, (old & (SCE_CTRL_CROSS | SCE_CTRL_RTRIGGER)) != 0, now / 1000); }
      else if (tdown) { tdown = 0; zt_up(now / 1000); }
      if (tc_cx >= 0 && ((int)cx != tc_cx || (int)cy != tc_cy)) { cx = (float)tc_cx; cy = (float)tc_cy; } }
    else if (t.reportNum) { float x = (t.report[0].x * 0.5f - px) * tw / pw, y = t.report[0].y * 0.5f * th / 544; if (x < 0) x = 0; if (y < 0) y = 0; if (x > tw - 1) x = (float)tw - 1; if (y > th - 1) y = (float)th - 1;
      cursor_on = 0; ring_on = 0; pad_touch(); if (!tdown) { tdown = 1; tch_down((int)x, (int)y); } else tch_move((int)x, (int)y); }
    else if (tdown) { tdown = 0; tch_up(); }
    if (!zw_on() && tc_cx >= 0) { cx = (float)tc_cx; cy = (float)tc_cy; } }
}
// test mode (clicks.txt given): a picture of the game every 10 s (shot_<s>.bmp in the game folder)
// (c45: gpushot.txt / shots.txt may hold the interval in ms, e.g. 500; under 1 s the names count tenths: shot_<tenths>.bmp)
static void test_shot(const u8 *p, u32 w, u32 h, u32 pitch, u32 bpp) { static u64 next = 10000000, iv; if (!iv) { iv = 10000000; const char *fn[2] = { GAME_DIR "/gpushot.txt", GAME_DIR "/shots.txt" }; for (int i = 0; i < 2; i++) { FILE *f = fopen(fn[i], "r"); if (f) { int ms = 0; if (fscanf(f, "%d", &ms) == 1 && ms >= 100) iv = (u64)ms * 1000; fclose(f); break; } } if (iv < 10000000) next = iv; }
  u64 now = host_us(); if (now < next) return; next = now + iv; char n[256]; if (iv < 1000000) snprintf(n, sizeof n, GAME_DIR "/shot_%05u.bmp", (unsigned)(now / 100000)); else snprintf(n, sizeof n, GAME_DIR "/shot_%03u.bmp", (unsigned)(now / 1000000)); FILE *f = fopen(n, "wb"); if (!f) return;
  u32 hd[14] = {0}; u8 *b = (u8 *)hd + 2; b[-2] = 'B'; b[-1] = 'M'; u32 sz = 54 + w * h * 4; memcpy(b, &sz, 4); u32 v = 54; memcpy(b + 8, &v, 4); v = 40; memcpy(b + 12, &v, 4); memcpy(b + 16, &w, 4); s32 hh = -(s32)h; memcpy(b + 20, &hh, 4); u16 pl = 1, bc = 32; memcpy(b + 24, &pl, 2); memcpy(b + 26, &bc, 2);
  fwrite((u8 *)hd, 1, 54, f); static u32 row[2048]; for (u32 y = 0; y < h; y++) { const u8 *r = p + y * pitch; for (u32 x = 0; x < w && x < 2048; x++) { if (bpp == 16) { u32 c = ((const u16 *)r)[x]; row[x] = (c >> 11 & 31) << 19 | (c >> 5 & 63) << 10 | (c & 31) << 3; } else row[x] = ((const u32 *)r)[x]; } fwrite(row, 4, w, f); } fclose(f); }
// The picture: a render thread (core 1) copies the primary surface into the uncached vita2d texture and presents it, so the game's thread only hands the
// frame over. host_frame_wait() (before a Blt writes into the primary surface) waits until the last copy is done: no torn pictures.
// Off switch: syncframe.txt in the game's data folder = everything on the game's thread as before.
static volatile int rf_busy; static SceUID s_go = -1, s_copied = -1; static const u8 *volatile rf_p; static volatile u32 rf_w, rf_h, rf_pitch, rf_bpp; static int rt_off;
static u64 pc_, pd_, pp_, pw_, pt_; static volatile int rframes;
// a game's natives with pending pixel work (Chuzzle defer.c, 12-23): submit on the game thread when a picture is handed over; ready (waits
// until the picture's own pixels are finished) and done (copied) where the picture is copied
// vita2d's GXM context shared with a game's own GPU drawing thread (Chuzzle gpu.c, c34): one at a time (no-op until a game creates it)
static SceUID gx_mtx = -1; void host_gxm_lock_init(void) { if (gx_mtx < 0) gx_mtx = sceKernelCreateMutex("pop_gxm", 0, 0, 0); }
void host_gxm_lock(void) { if (gx_mtx >= 0) sceKernelLockMutex(gx_mtx, 1, 0); } void host_gxm_unlock(void) { if (gx_mtx >= 0) sceKernelUnlockMutex(gx_mtx, 1); }
void game_gpu_yield(int on) __attribute__((weak)); int game_frame_gpu(const u8 *p) __attribute__((weak)); // (1: the picture p is in GPU memory and drawn by the GPU: drawn from there, no copy)
int game_frame_bars(void) __attribute__((weak)); // (a software-picture game that wants bars.h's side bars from its frame: Chuzzle)
void game_frame_submit(void) __attribute__((weak)); void game_frame_ready(void) __attribute__((weak)); void game_frame_done(void) __attribute__((weak));
int host_flag(const char *n);
u64 host_gxm_held_us; static u64 host_gxm_t0; volatile int host_rt_stage, host_gt_stage; // (c38 watchdog: the render thread's / game thread's step: 1 waits for a picture, 2 game_frame_ready, 3 GXM lock, 4 drawing, 5 swap; game 10 waits for the copy)
// the game's own pointer (side.h game_cursor; the hidden-object games): 1 = drawn (or switched off by the game). k: screen pixels per game pixel
static int cursor_own(float x, float y, float k) { side_cursor c; if (!game_cursor || !game_cursor(&c)) return 0; if (c.hidden) return 1; static vita2d_texture *T[32]; if (c.id >= 32) return 0;
  if (!T[c.id]) { if (!(T[c.id] = vita2d_create_empty_texture_format((unsigned)c.w, (unsigned)c.h, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8))) return 0; u8 *q = vita2d_texture_get_datap(T[c.id]); const u32 s = vita2d_texture_get_stride(T[c.id]);
    for (int i = 0; i < c.h; i++) memcpy(q + (u32)i * s, c.px + i * c.w, (size_t)c.w * 4); vita2d_texture_set_filters(T[c.id], SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); }
  if (!c.art) { k = 1; x = (float)(int)x; y = (float)(int)y; } vita2d_draw_texture_scale(T[c.id], x - (float)c.hx * k, y - (float)c.hy * k, k, k); return 1; }
// p 0 = the last picture once more, with the pointer, zoom window and prompts where they are now (render_thread, only with the zoom window)
static int rd_last, rd_cur; static float rd_x, rd_y; static volatile u32 rd_n; static u64 rd_t; // redraw running / the last one shown was a redraw / what was shown, when
static void draw_frame(const u8 *p, u32 w, u32 h, u32 pitch, u32 bpp, SceUID done) {
  if (zw_on()) { if (p && rd_last) { vita2d_wait_rendering_done(); } rd_last = !p; rd_x = cx; rd_y = cy; rd_cur = cursor_on; rd_t = host_us(); } // (a redraw just before this picture: the GPU may still read the texture)
  if (tw != w || th != h || tb != bpp || !t_) { if (t_) { vita2d_wait_rendering_done(); vita2d_free_texture(t_); } t_ = vita2d_create_empty_texture_format(w, h, bpp == 16 ? SCE_GXM_TEXTURE_FORMAT_U5U6U5_RGB : SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1RGB); if (!t_) fprintf(stderr, "texture %ux%u failed\n", w, h); else vita2d_texture_set_filters(t_, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); tw = w; th = h; tb = bpp; pw = (int)(544 * w / h); if (zw_on() && cx == 320 && cy == 240) { cx = w * 0.5f; cy = h * 0.5f; } // (not moved yet: start in the middle)
    if (pw > 960) pw = 960; px = zw_on() ? 0 : (960 - pw) / 2; }
  const int gm = p && game_frame_gpu && game_frame_gpu(p); // (c34: GPU-drawn picture: the lock from here to the swap, so the game's GPU thread
  // cannot finish its waits (CPU access to these pixels) before this picture's draw is done, and starts the next picture's drawing after it)
  const u64 a0 = host_us(); host_rt_stage = 2; if (p && game_frame_ready) game_frame_ready(); host_rt_stage = 3; if (gm) { if (game_gpu_yield) game_gpu_yield(1); host_gxm_lock(); host_gxm_t0 = host_us(); if (game_gpu_yield) game_gpu_yield(0); } host_rt_stage = 4; // (c38: the game's GPU thread may hold the lock in an open scene of the next picture: asked to end it)
  u64 a = host_us(); if (p && t_ && !gm) { u8 *q = vita2d_texture_get_datap(t_); u32 qp = vita2d_texture_get_stride(t_), rb = w * bpp / 8; if (qp == rb && pitch == rb) memcpy(q, p, rb * h); else for (u32 y = 0; y < h; y++) memcpy(q + y * qp, p + y * pitch, rb); } // (the GPU finished the last picture before: the texture is free)
  // side bars from the frame itself (bars.h bar_build_px; only games with game_frame_bars(), off: nobars.txt): 4 times a second the
  // strips next to the edges are copied out of the game's surface (cached memory; the texture's is slow to read), then rebuilt into
  // the bars only when they changed. The GPU is idle here (the last picture was waited for): the bar textures can be written.
  static int sb_on = -1, sb_n, sb_k; static bar_img SB[2]; static vita2d_texture *sbt[2]; static u8 *sb_strip[2]; static float sb_bw[2];
  if (sb_on < 0) { sb_on = game_frame_bars && game_frame_bars() && !host_flag("nobars.txt");
    for (int s = 0; s < 2 && sb_on; s++) { sbt[s] = vita2d_create_empty_texture_format(BAR_W, BAR_H, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8); if (!sbt[s]) sb_on = 0; else vita2d_texture_set_filters(sbt[s], SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); } }
  const int sb_go = p && sb_on && sb_n++ % 15 == 0 && h <= 1024 && (bpp == 16 || bpp == 32); const u32 sbb = bpp / 8;
  if (sb_go) { for (int s = 0; s < 2; s++) { sb_bw[s] = (float)(s ? 960 - px - pw : px) * (float)w / (float)pw; }
    int k = bar_strip_cols(w, sb_bw[0] > sb_bw[1] ? sb_bw[0] : sb_bw[1]); if (k > (int)w) k = (int)w;
    if (k != sb_k) { for (int s = 0; s < 2; s++) { free(sb_strip[s]); sb_strip[s] = malloc((size_t)k * sbb * 1024); } sb_k = k; }
    if (sb_strip[0] && sb_strip[1]) for (u32 y = 0; y < h; y++) { memcpy(sb_strip[0] + (size_t)y * k * sbb, p + (size_t)y * pitch, (size_t)k * sbb); memcpy(sb_strip[1] + (size_t)y * k * sbb, p + (size_t)y * pitch + (size_t)(w - k) * sbb, (size_t)k * sbb); } }
  if (p && game_frame_done && !gm) game_frame_done();
  if (done >= 0) { __sync_synchronize(); rf_busy = 0; sceKernelSignalSema(done, 1); } u64 a1 = host_us(); pc_ += a1 - a;
  u64 a1b = a1;
  // (12-24 test figures for the slow-picture line: the bars' time split per side, and this thread's own run time and preemptions over
  // the bar stage: tells real work from waiting for the core)
  // (c33: one side a turn, left then right: each bar is rebuilt twice a second, the render thread's hiccup is halved)
  static float sb_ms[2]; static u32 sb_turn; const int sb_side = sb_go ? (int)(sb_turn++ & 1) : 0;
  if (sb_go) { sb_ms[0] = sb_ms[1] = 0; }
  if (sb_go && sb_strip[0] && sb_strip[1]) for (int s = 0; s < 2; s++) if (s == sb_side) { u64 q0 = host_us(); if (bar_build_px(&SB[s], sb_strip[s], w, h, (u32)sb_k * sbb, bpp, s, sb_bw[s], s ? (int)w - sb_k : 0)) {
      u8 *d = vita2d_texture_get_datap(sbt[s]); u32 st = vita2d_texture_get_stride(sbt[s]); for (int y = 0; y < BAR_H; y++) memcpy(d + y * st, &SB[s].px[y * BAR_W], BAR_W * 4); } sb_ms[s] = (host_us() - q0) / 1e3f; }
  a1b = host_us();
  if (zw_on()) vita2d_wait_rendering_done(); // (12-25) one vertex pool for all pictures: the GPU must be through with the last one (torn triangles seen in Vita3K)
  vita2d_start_drawing(); vita2d_clear_screen();
  if (sb_on) for (int s = 0; s < 2; s++) if (SB[s].ok) { float x = s ? (float)(px + pw) : 0, bw = s ? (float)(960 - px - pw) : (float)px; vita2d_draw_texture_scale(sbt[s], x, 0, bw / BAR_W, 544.0f / BAR_H); }
  if (gm) { static vita2d_texture tv; tv = *t_; sceGxmTextureInitLinear(&tv.gxm_tex, p, bpp == 16 ? SCE_GXM_TEXTURE_FORMAT_U5U6U5_RGB : SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1RGB, w, h, 0);
    vita2d_texture_set_filters(&tv, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); vita2d_draw_texture_scale(&tv, (float)px, 0, (float)pw / (float)w, 544.0f / (float)h); }
  else if (t_) vita2d_draw_texture_scale(t_, (float)px, 0, (float)pw / (float)w, 544.0f / (float)h);
  if (zw_on() && t_ && !gm) { zw_follow(cx, cy, (int)w, (int)h); const float zx = (float)zw_x(pw), zy = (float)ZW_Y, mx = zx + (cx - zw_sx0) * zw_z, my = zy + (cy - zw_sy0) * zw_z;
    vita2d_draw_texture_part_scale(t_, zx, zy, zw_sx0, zw_sy0, ZW_W / zw_z, ZW_H / zw_z, zw_z, zw_z);
    for (int k = 0; k < 2; k++) { const u32 c = k ? 0xffffffffu : 0xff000000u; const float o = k ? 0 : 1; // (a cross with a free centre: the object stays visible)
      const float X[4] = { mx - 14, mx + 5, mx - 0.5f, mx - 0.5f }, Y[4] = { my - 0.5f, my - 0.5f, my - 14, my + 5 }; for (int j = 0; j < 4; j++) { float l = X[j] - o, t1 = Y[j] - o, r = l + (j < 2 ? 9 : 1) + 2 * o, b = t1 + (j < 2 ? 1 : 9) + 2 * o; if (l < zx) l = zx; if (t1 < zy) t1 = zy; if (r > zx + ZW_W) r = zx + ZW_W; if (b > zy + ZW_H) b = zy + ZW_H; if (r > l && b > t1) vita2d_draw_rectangle(l, t1, r - l, b - t1, c); } } }
  if (zw_on()) { static vita2d_texture *sp; const u32 *im; if (!sp && game_side_panel && (im = game_side_panel()) && (sp = vita2d_create_empty_texture_format(SIDE_W, SIDE_H_, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8))) { // (side.h: background, board and border)
      u8 *q = vita2d_texture_get_datap(sp); u32 qs = vita2d_texture_get_stride(sp); for (int y = 0; y < SIDE_H_; y++) memcpy(q + y * qs, im + y * SIDE_W, SIDE_W * 4); }
    if (sp) { vita2d_draw_texture(sp, (float)pw, 0); const skin_out *S = ps_get(); if (S) ps_frame(S, (float)pw); } else vita2d_draw_rectangle((float)pw, 0, (float)(960 - pw), 544, 0xff000000u); } // (nothing before the game's art can be read)
  if (pad_on()) pad_draw((float)px, (float)pw / (float)tw, 544.0f / (float)th, (float)tw); else if (cursor_on && ring_on) draw_ring(px + cx * (float)pw / (float)tw, cy * 544 / (float)th);
  if (cursor_on && !cursor_own((float)px + cx * (float)pw / (float)tw, cy * 544 / (float)th, (float)pw / (float)tw)) { int x = px + (int)(cx * (float)pw / (float)tw), y = (int)(cy * 544 / (float)th); for (int k = 0; k < 18; k++) { vita2d_draw_rectangle((float)(x - 1), (float)(y + k), (float)(k * 2 / 3 + 3), 1, 0xff000000u); if (k > 1 && k < 17) vita2d_draw_rectangle((float)x, (float)(y + k), (float)(k * 2 / 3), 1, 0xffffffffu); } }
  static int rtl = -1; if (rtl < 0) rtl = host_flag("czrtlocklong.txt"); const int early = gm && !rtl; // (c39, see below)
  fb_draw(); if (early) vita2d_set_vblank_wait(0); vita2d_end_drawing(); if (early) vita2d_set_vblank_wait(1); u64 a2 = host_us(); trophy_dialog_frame(); vita2d_common_dialog_update(); if (p) pd_ += host_us() - a1;
  // (c39: vita2d_end_drawing waits for the vblank (vita2d_set_vblank_wait(1)) - not while the GXM lock is held: after its release below.
  // c53: c39 had put this comment in front of the calls above, which took them out: no system dialog (the trophy set's setup, so no
  // trophies) on this path. vita2d_wait_rendering_done stays out as it has been since c39 (every Vita test since ran without it;
  // the display queue waits for the GPU).)
  { static int gs = -1; if (gs < 0) gs = host_flag("gpushot.txt") || (test_mode && host_flag("shots.txt")); if (gm && gs) test_shot(p, w, h, pitch, bpp); } // (c35: a GPU-drawn picture, finished here: shot_<s>.bmp every 10 s with gpushot.txt)
  u64 a3 = host_us(); host_rt_stage = 5;
  // (c39: the GXM lock is let go before the swap, which can wait for the display (vsync, up to ~16 ms): the game's GPU thread may begin its
  // next scene meanwhile (the swap uses the display queue, not the context). czrtlocklong.txt: held through the swap as c38.)
  if (early) { host_gxm_held_us += host_us() - host_gxm_t0; host_gxm_unlock(); sceDisplayWaitVblankStart(); }
  vita2d_swap_buffers(); host_rt_stage = 6; if (gm) { if (game_frame_done) game_frame_done(); if (!early) { host_gxm_held_us += host_us() - host_gxm_t0; host_gxm_unlock(); } } u64 b = host_us(); if (!p) { rd_n++; return; } pp_ += b - a3; pt_ += b - a; rframes++; (void)a2;
  // slow pictures (Chuzzle's Trophy Room stalled 0.3-1.2 s inside host_frame, 12-24): where the render thread's time went; only for games
  // with the worker hand-over (game_frame_ready), at most 60 lines
  { static int nslow; if (game_frame_ready && b - a0 > 50000 && nslow < 60) { nslow++; fprintf(stderr, "  slow picture %.0f ms: rows wait %.1f, copy %.1f, bars %.1f, draw %.1f, GPU+dialog %.1f, swap %.1f (%ux%u %u-bit, bars %d: sides %.1f + %.1f)\n", (b - a0) / 1e3, (a - a0) / 1e3, (a1 - a) / 1e3, (a1b - a1) / 1e3, (a2 - a1b) / 1e3, (a3 - a2) / 1e3, (b - a3) / 1e3, (unsigned)w, (unsigned)h, (unsigned)bpp, sb_go, sb_go ? sb_ms[0] : 0.f, sb_go ? sb_ms[1] : 0.f); } } }
// ---- GPU drawing (host_gframe; Pizza Frenzy's native/pizza/gdraw.c): the picture comes as textured quads over the game's images; they are
// drawn by GXM into a render target of the Vita's size (RW x RH, never cleared: parts the game does not redraw stay), which is then shown.
// One shader pair for every kind of draw: a = tex.a * mul.a, rgb = (tex.rgb * mul.rgb + add.rgb) * a, blended as dst * (1 - a) + that.
// Opaque copies sample through a view of the same texture that reads alpha as 1. The shaders are compiled once by libshacccg
// (ur0:data/libshacccg.suprx, via vitashark) and kept in ux0:data/popcap/gxp/ (own shader text, not game data).
#define RW 728 // (a multiple of 8: vita2d gives the render target's surface a row of exactly RW pixels, the texture reads rows padded to 8: 726 skewed the picture)
#define RH 544
#define GQMAX 4096
#define GTMAX 4096
typedef struct { float x, y, u, v; u8 m[4]; float a[4]; } gvert; // 36 bytes
typedef struct { SceGxmTexture tx, op; u8 *data; u32 stride, ver, w, h, off, size; vita2d_texture *t; } gtex; // (data in the CDRAM pool (off, size), or a vita2d texture t when the pool is full)
static gtex GX[GTMAX]; static vita2d_texture *rt_, rt_view; static SceGxmVertexProgram *g_vp; static SceGxmFragmentProgram *g_fp, *g_fpo; static u8 *g_vb; static u16 *g_ib; static int g_ok = -1, g_frames; static u32 g_tex_param;
static hg_quad *gq_s, *gq_r; static hg_tex *gt_s, *gt_r; static int gn_s, gnt_s, gn_r, gnt_r; static u32 gw_ = 800, gh_ = 600; static volatile int rf_g; static u64 g_up_us, g_up_n;
static const char g_vs[] = "void main(float2 aPos, float2 aUv, float4 aMul, float4 aAdd, out float4 oPos : POSITION, out float2 vUv : TEXCOORD0, out half4 vMul : TEXCOORD1, out half4 vAdd : TEXCOORD2)\n"
  "{ oPos = float4(aPos, 0.5f, 1.0f); vUv = aUv; vMul = aMul; vAdd = aAdd; }\n";
// (half precision: colours are 8 bits a channel anyway; the opaque copies, most of the screen area, use a second program without
// blending: no read of the picture underneath)
static const char g_fs[] = "half4 main(float2 vUv : TEXCOORD0, half4 vMul : TEXCOORD1, half4 vAdd : TEXCOORD2, uniform sampler2D tex) : COLOR\n"
  "{ half4 t = tex2D(tex, vUv); half a = t.a * vMul.a; return half4((t.rgb * vMul.rgb + vAdd.rgb) * a, a); }\n";
static const char g_fso[] = "half4 main(float2 vUv : TEXCOORD0, half4 vMul : TEXCOORD1, half4 vAdd : TEXCOORD2, uniform sampler2D tex) : COLOR\n"
  "{ half4 t = tex2D(tex, vUv); return half4(t.rgb * vMul.rgb + vAdd.rgb, 1); }\n";
// texture memory: one CDRAM block (the GPU reads it much faster than main memory), first-fit list of free pieces (256-byte units)
#define TP_MAX 2048
static u8 *tp_base; static u32 tp_size, tp_n; static struct { u32 off, size; } tp_free[TP_MAX];
static void tp_init(void) { static const u32 mb[] = {48, 32, 24, 16}; for (int i = 0; i < 4; i++) { u32 n = mb[i] << 20; SceUID b = sceKernelAllocMemBlock("gd_tex", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, n, 0); void *p = 0;
    if (b < 0) continue; if (sceKernelGetMemBlockBase(b, &p) < 0 || sceGxmMapMemory(p, n, SCE_GXM_MEMORY_ATTRIB_READ) < 0) { sceKernelFreeMemBlock(b); continue; }
    tp_base = p; tp_size = n; tp_free[0].off = 0; tp_free[0].size = n; tp_n = 1; fprintf(stderr, "GPU drawing: %u MB of CDRAM for textures\n", (unsigned)mb[i]); return; }
  fprintf(stderr, "GPU drawing: no CDRAM for textures (main memory)\n"); }
static int tp_alloc(u32 n, u32 *off) { n = (n + 255) & ~255u; for (u32 i = 0; i < tp_n; i++) if (tp_free[i].size >= n) { *off = tp_free[i].off; tp_free[i].off += n; tp_free[i].size -= n;
    if (!tp_free[i].size) { memmove(&tp_free[i], &tp_free[i + 1], (tp_n - i - 1) * sizeof tp_free[0]); tp_n--; } return 1; } return 0; }
static void tp_release(u32 off, u32 n) { n = (n + 255) & ~255u; u32 i = 0; while (i < tp_n && tp_free[i].off < off) i++;
  if (i > 0 && tp_free[i - 1].off + tp_free[i - 1].size == off) { tp_free[i - 1].size += n; if (i < tp_n && off + n == tp_free[i].off) { tp_free[i - 1].size += tp_free[i].size; memmove(&tp_free[i], &tp_free[i + 1], (tp_n - i - 1) * sizeof tp_free[0]); tp_n--; } return; }
  if (i < tp_n && off + n == tp_free[i].off) { tp_free[i].off = off; tp_free[i].size += n; return; }
  if (tp_n == TP_MAX) return; memmove(&tp_free[i + 1], &tp_free[i], (tp_n - i) * sizeof tp_free[0]); tp_free[i].off = off; tp_free[i].size = n; tp_n++; }
static void shark_log(const char *m, shark_log_level l, int line) { fprintf(stderr, "libshacccg %d, line %d: %s\n", (int)l, line, m); }
// The first launch (the user, 2026-12-23: "add a screen for shader compilation like the bj3", then "make it match the bj3 one (the
// pizza as the loading bar was cool)"): while the shaders that are not in the cache yet compile, a screen like Bejeweled 3's: the
// kitchen dimmed with the logo (app0:art/shader_bg.png), the pizza dark and filling with its own light from the bottom as they are
// done (app0:art/shader_pizza.png; a glint at the edge of the light), "Preparing shaders  k of n" and "This only happens the first
// time" in the game's font. The pictures are made from the player's own copy at build time (tools/livearea_pizza.py); without them
// the words show on black. A thread of its own draws it, smooth while the main thread compiles (which draws nothing meanwhile).
// Later launches never get here.
#define SS_PX 480
#define SS_PY 302
// A game may place its object elsewhere (weak game_shader_place, Chuzzle 12-24: its chuzzles where the title shows them, under the
// logo) and name it app0:art/shader_obj.png (else shader_pizza.png, as Pizza Frenzy's).
void game_shader_place(int *cx, int *cy) __attribute__((weak)); static int ss_cx = SS_PX, ss_cy = SS_PY;
static vita2d_texture *ss_bg, *ss_lit, *ss_dark, *ss_glint; static volatile int ss_total, ss_done, ss_end; static int ss_shown; static SceUID ss_th = -1; static u64 ss_t0;
static vita2d_texture *ss_pic(const char *path, int kind) { // kind 0: as it is; 1: unlit (dark); 2: the glint (bright, opaque part only)
  FILE *f = fopen(path, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); u8 *b = n > 0 && n < 4 << 20 ? malloc((size_t)n) : 0;
  u32 w = 0, h = 0; u8 *px = b && fread(b, 1, (size_t)n, f) == (size_t)n ? gf_png(b, (u32)n, &w, &h) : 0; fclose(f); vita2d_texture *t = 0;
  if (px && (gf_ct != 3 || gf_pl) && (t = vita2d_create_empty_texture(w, h))) { u32 *d = vita2d_texture_get_datap(t), st = vita2d_texture_get_stride(t) / 4;
    for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { u32 i = y * w + x, r, g, bl, al = 255;
      if (gf_ct == 3) { u32 k = px[i]; const u8 *c = k < gf_npl ? gf_pl + 3 * k : (const u8 *)"\0\0\0"; r = c[0]; g = c[1]; bl = c[2]; }
      else if (gf_ct == 6) { r = px[4 * i]; g = px[4 * i + 1]; bl = px[4 * i + 2]; al = px[4 * i + 3]; } else if (gf_ct == 2) { r = px[3 * i]; g = px[3 * i + 1]; bl = px[3 * i + 2]; } else r = g = bl = px[i];
      if (kind == 1) { u32 l = (2 * r + 5 * g + bl) >> 3; r = l * 44 >> 8; g = l * 36 >> 8; bl = l * 32 >> 8; } // (as Bejeweled 3's dark gem, warm)
      else if (kind == 2) { r = r + 90 > 255 ? 255 : r + 90; g = g + 90 > 255 ? 255 : g + 90; bl = bl + 90 > 255 ? 255 : bl + 90; al = al >= 250 ? 255 : 0; }
      d[y * st + x] = al << 24 | bl << 16 | g << 8 | r; }
    vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); }
  free(px); free(b); return t; }
static void ss_draw(float part, const char *l1, const char *l2) {
  vita2d_start_drawing(); vita2d_clear_screen();
  if (ss_bg) vita2d_draw_texture(ss_bg, 0, 0);
  if (ss_dark && ss_lit) { int w = (int)vita2d_texture_get_width(ss_lit), h = (int)vita2d_texture_get_height(ss_lit); float x = ss_cx - w / 2, y = ss_cy - h / 2;
    int cut = h - (int)((float)h * (part < 0 ? 0 : part > 1 ? 1 : part) + 0.5f); vita2d_draw_texture(ss_dark, x, y);
    if (part > 0) vita2d_draw_texture_part(ss_lit, x, y + cut, 0, cut, w, h - cut);
    if (part > 0 && part < 1 && ss_glint) for (int k = 0; k < 3 && cut + k < h; k++) vita2d_draw_texture_tint_part(ss_glint, x, y + cut + k, 0, cut + k, w, 1, k == 0 ? 0xffffffffu : k == 1 ? 0xb4ffffffu : 0x70ffffffu); }
  tx_draw(480 - tx_w(1.5f, l1) / 2, 482, 0xffffffffu, 1.5f, l1);
  tx_draw(480 - tx_w(1.0f, l2) / 2, 520, 0xffd8d8d8u, 1.0f, l2);
  vita2d_end_drawing(); vita2d_wait_rendering_done(); vita2d_swap_buffers(); }
static int ss_thread(SceSize as, void *ap) { (void)as; (void)ap;
  const char *ob = "app0:art/shader_obj.png"; { SceIoStat st; if (sceIoGetstat(ob, &st) < 0) ob = "app0:art/shader_pizza.png"; } if (game_shader_place) game_shader_place(&ss_cx, &ss_cy);
  ss_bg = ss_pic("app0:art/shader_bg.png", 0); ss_lit = ss_pic(ob, 0); ss_dark = ss_pic(ob, 1); ss_glint = ss_pic(ob, 2);
  if (!pd_font) pd_font = vita2d_load_default_pgf(); gf_load();
  fprintf(stderr, "[shaders] first launch screen: pictures %s, shown after %.2f s\n", ss_bg && ss_lit ? "from the VPK" : "missing (words only)", (double)(host_us() - ss_t0) / 1e6);
  float shown = -1; char l[64]; const char *sm = "This only happens the first time";
  for (;;) { int end = ss_end, tot = ss_total > 0 ? ss_total : 1, done = end == 1 ? tot : ss_done < tot ? ss_done : tot; float want = (float)done / (float)tot;
    if (end == 2) { for (int i = 0; i < 2; i++) ss_draw(0, "The shader compiler is missing", "Put libshacccg.suprx in ur0:data (see the README)"); sceKernelDelayThread(6000000); break; }
    if (shown < 0) shown = want; else if (shown < want) { float st = (want - shown) * 0.12f; shown += st < 0.008f ? 0.008f : st; if (shown > want) shown = want; }
    snprintf(l, sizeof l, "Preparing shaders  %d of %d", done < tot ? done + 1 : tot, tot); ss_draw(shown, l, sm);
    if (end == 1 && shown >= 1) { ss_draw(1, l, sm); sceKernelDelayThread(350000); break; } } // (both buffers full: the last picture stays until the game draws)
  vita2d_wait_rendering_done(); vita2d_texture *tx[4] = {ss_bg, ss_lit, ss_dark, ss_glint}; for (int i = 0; i < 4; i++) if (tx[i]) vita2d_free_texture(tx[i]); ss_bg = ss_lit = ss_dark = ss_glint = 0;
  sceKernelExitThread(0); return 0; }
static void ss_start(void) { if (ss_shown) return; ss_shown = 1; ss_t0 = host_us(); ss_th = sceKernelCreateThread("pop_shader_screen", ss_thread, 0x10000100, 0x40000, 0, 0, NULL); if (ss_th >= 0) sceKernelStartThread(ss_th, 0, NULL); }
static void ss_finish(int missing) { if (ss_th < 0) return; ss_end = missing ? 2 : 1; SceUInt to = 15000000; sceKernelWaitThreadEnd(ss_th, NULL, &to); sceKernelDeleteThread(ss_th); ss_th = -1;
  fprintf(stderr, "[shaders] first launch screen: %d of %d compiled, %.2f s in all\n", ss_done, ss_total, (double)(host_us() - ss_t0) / 1e6); }
static void g_path(const char *src, char *p, size_t n) { u32 hs = 2166136261u; for (const char *c = src; *c; c++) hs = (hs ^ (u8)*c) * 16777619u; snprintf(p, n, "ux0:data/popcap/gxp/%08x.gxp", (unsigned)hs); }
static int g_cached(const char *src) { char p[96]; g_path(src, p, sizeof p); SceIoStat st; return sceIoGetstat(p, &st) >= 0 && st.st_size > 0; }
static SceGxmProgram *g_prog(const char *src, int frag, int *sh) {
  char p[96]; g_path(src, p, sizeof p);
  FILE *f = fopen(p, "rb"); if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); void *b = n > 0 ? malloc((size_t)n) : 0; if (b && fread(b, 1, (size_t)n, f) == (size_t)n && !sceGxmProgramCheck((const SceGxmProgram *)b)) { fclose(f); return (SceGxmProgram *)b; } free(b); fclose(f); }
  if (ss_total && *sh >= 0) ss_start();
  if (!*sh) { shark_install_log_cb(shark_log); shark_set_warnings_level(SHARK_WARN_SILENT); if (shark_init_simple(NULL) < 0) { fprintf(stderr, "GPU drawing: libshacccg missing (ur0:data/libshacccg.suprx)\n"); *sh = -1; return 0; } *sh = 1; }
  if (*sh < 0) return 0;
  uint32_t n = (uint32_t)strlen(src); SceGxmProgram *r = shark_compile_shader(src, &n, frag ? SHARK_FRAGMENT_SHADER : SHARK_VERTEX_SHADER); if (!r) { fprintf(stderr, "GPU drawing: shader compile failed\n"); shark_clear_output(); return 0; }
  void *b = malloc(n); memcpy(b, r, n); shark_clear_output(); sceIoMkdir("ux0:data/popcap/gxp", 0777); f = fopen(p, "wb"); if (f) { fwrite(b, 1, n, f); fclose(f); } fprintf(stderr, "GPU drawing: compiled %s shader (%u bytes) -> %s\n", frag ? "fragment" : "vertex", (unsigned)n, p); ss_done++; return (SceGxmProgram *)b; }
static int gx_sh; SceGxmProgram *host_gxm_compile(const char *src, int frag) { return g_prog(src, frag, &gx_sh); } // (a game's own shaders, cached like the others)
// before a game's own shaders (Chuzzle 12-24: the user, "if we do need shader, do make the shader screen please, even if it's fast"):
// the ones not in the cache yet are counted, so the first launch shows the shader screen while they compile. optional = the game
// can do without them (Chuzzle: its CPU drawing): without libshacccg no screen and no message, only the log.
void host_gxm_compile_begin(const char *const *src, int n, int optional) { int t = 0; for (int i = 0; i < n; i++) if (src[i]) t += !g_cached(src[i]); ss_total = t;
  if (t && optional && !gx_sh) { shark_install_log_cb(shark_log); shark_set_warnings_level(SHARK_WARN_SILENT);
    if (shark_init_simple(NULL) < 0) { fprintf(stderr, "GPU drawing: libshacccg missing (ur0:data/libshacccg.suprx): drawn on the CPU instead\n"); gx_sh = -1; ss_total = 0; } else gx_sh = 1; } }
void host_gxm_compile_end(void) { const int missing = gx_sh < 0; if (gx_sh > 0) shark_end(); gx_sh = 0; if (ss_th >= 0) ss_finish(missing); }
static int g_init(void) {
  v2d_init(); ss_total = !g_cached(g_vs) + !g_cached(g_fs) + !g_cached(g_fso);
  int sh = 0; SceGxmProgram *vp = g_prog(g_vs, 0, &sh), *fp = vp ? g_prog(g_fs, 1, &sh) : 0, *fpo = fp ? g_prog(g_fso, 1, &sh) : 0; if (sh > 0) shark_end();
  if (ss_shown) ss_finish(sh < 0); // (the end of the first launch's screen: full, or what is missing)
  if (!vp || !fp || !fpo) return 0;
  SceGxmShaderPatcher *pt = vita2d_get_shader_patcher(); SceGxmShaderPatcherId vid, fid, fido; if (sceGxmShaderPatcherRegisterProgram(pt, vp, &vid) < 0 || sceGxmShaderPatcherRegisterProgram(pt, fp, &fid) < 0 || sceGxmShaderPatcherRegisterProgram(pt, fpo, &fido) < 0) { fprintf(stderr, "GPU drawing: register failed\n"); return 0; }
  static const char *an[4] = {"aPos", "aUv", "aMul", "aAdd"}; static const u8 off[4] = {0, 8, 16, 20}, cnt[4] = {2, 2, 4, 4}; SceGxmVertexAttribute at[4];
  for (int i = 0; i < 4; i++) { const SceGxmProgramParameter *pa = sceGxmProgramFindParameterByName(vp, an[i]); if (!pa) { fprintf(stderr, "GPU drawing: no %s\n", an[i]); return 0; } at[i].streamIndex = 0; at[i].offset = off[i]; at[i].format = i == 2 ? SCE_GXM_ATTRIBUTE_FORMAT_U8N : SCE_GXM_ATTRIBUTE_FORMAT_F32; at[i].componentCount = cnt[i]; at[i].regIndex = (unsigned short)sceGxmProgramParameterGetResourceIndex(pa); }
  SceGxmVertexStream st = {sizeof(gvert), SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
  if (sceGxmShaderPatcherCreateVertexProgram(pt, vid, at, 4, &st, 1, &g_vp) < 0) { fprintf(stderr, "GPU drawing: vertex program failed\n"); return 0; }
  SceGxmBlendInfo bi; memset(&bi, 0, sizeof bi); bi.colorMask = SCE_GXM_COLOR_MASK_ALL; bi.colorFunc = bi.alphaFunc = SCE_GXM_BLEND_FUNC_ADD; bi.colorSrc = bi.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE; bi.colorDst = bi.alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  if (sceGxmShaderPatcherCreateFragmentProgram(pt, fid, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4, SCE_GXM_MULTISAMPLE_NONE, &bi, vp, &g_fp) < 0 || sceGxmShaderPatcherCreateFragmentProgram(pt, fido, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4, SCE_GXM_MULTISAMPLE_NONE, NULL, vp, &g_fpo) < 0) { fprintf(stderr, "GPU drawing: fragment program failed\n"); return 0; }
  tp_init();
  const SceGxmProgramParameter *tp = sceGxmProgramFindParameterByName(fp, "tex"); g_tex_param = tp ? sceGxmProgramParameterGetResourceIndex(tp) : 0;
  SceUID b = sceKernelAllocMemBlock("gd_vb", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 1024 * 1024, 0); void *base = 0; if (b < 0 || sceKernelGetMemBlockBase(b, &base) < 0 || sceGxmMapMemory(base, 1024 * 1024, SCE_GXM_MEMORY_ATTRIB_READ) < 0) { fprintf(stderr, "GPU drawing: vertex memory failed\n"); return 0; }
  g_vb = (u8 *)base; g_ib = (u16 *)(g_vb + GQMAX * 4 * sizeof(gvert)); for (u32 i = 0; i < GQMAX; i++) { u16 *x = g_ib + 6 * i; u16 v = (u16)(4 * i); x[0] = v; x[1] = v + 1; x[2] = v + 2; x[3] = v + 1; x[4] = v + 3; x[5] = v + 2; }
  vita2d_texture_set_alloc_memblock_type(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW); rt_ = vita2d_create_empty_texture_rendertarget(RW, RH, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8); vita2d_texture_set_alloc_memblock_type(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE);
  if (!rt_) { fprintf(stderr, "GPU drawing: render target failed\n"); return 0; }
  vita2d_texture_set_filters(rt_, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT); rt_view = *rt_; sceGxmTextureSetFormat(&rt_view.gxm_tex, SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1BGR);
  vita2d_start_drawing_advanced(rt_, 0); vita2d_draw_rectangle(0, 0, RW, RH, 0xff000000u); vita2d_end_drawing(); vita2d_wait_rendering_done();
  gq_s = malloc(GQMAX * sizeof(hg_quad)); gq_r = malloc(GQMAX * sizeof(hg_quad)); gt_s = malloc(GTMAX * sizeof(hg_tex)); gt_r = malloc(GTMAX * sizeof(hg_tex)); if (!gq_s || !gq_r || !gt_s || !gt_r) return 0;
  fprintf(stderr, "GPU drawing ready (%dx%d)\n", RW, RH); return 1; }
int host_gpu_init(void) { if (g_ok < 0) g_ok = g_init(); return g_ok; }
static void g_setup(SceGxmTexture *x) { sceGxmTextureSetMinFilter(x, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(x, SCE_GXM_TEXTURE_FILTER_LINEAR);
  sceGxmTextureSetUAddrMode(x, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(x, SCE_GXM_TEXTURE_ADDR_CLAMP); } // (clamp: no bleeding of the opposite edge)
static void g_drop(gtex *g) { if (g->t) vita2d_free_texture(g->t); else if (g->data) tp_release(g->off, g->size); g->t = 0; g->data = 0; }
static gtex *g_tex(int i) { // the GPU copy of the game's image i, uploaded when its version changed
  gtex *g = &GX[i]; const hg_tex *t = &gt_r[i]; if (g->data && g->ver == t->ver) return g; if (!t->w || !t->h || t->w > 4096 || t->h > 4096) return 0;
  u64 a = host_us(); if (g->data && (g->w != t->w || g->h != t->h)) g_drop(g);
  if (!g->data) { u32 st = (t->w + 7) & ~7u, sz = st * 4 * t->h, off;
    if (tp_base && tp_alloc(sz, &off)) { g->data = tp_base + off; g->off = off; g->size = sz; g->stride = st * 4; sceGxmTextureInitLinear(&g->tx, g->data, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8, t->w, t->h, 0); }
    else { g->t = vita2d_create_empty_texture_format(t->w, t->h, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8); if (!g->t) { static int n; if (n++ < 4) fprintf(stderr, "GPU drawing: texture %ux%u failed\n", (unsigned)t->w, (unsigned)t->h); return 0; }
      g->data = vita2d_texture_get_datap(g->t); g->stride = vita2d_texture_get_stride(g->t); g->tx = g->t->gxm_tex; static int n; if (n++ < 4) fprintf(stderr, "GPU drawing: texture pool full, %ux%u in main memory\n", (unsigned)t->w, (unsigned)t->h); }
    g_setup(&g->tx); g->op = g->tx; sceGxmTextureSetFormat(&g->op, SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1RGB); g->w = t->w; g->h = t->h; }
  u8 *q = g->data; u32 qp = g->stride, rb = t->w * 4; const u8 *src = G + t->bits;
  if (qp == rb && t->pitch * 4 == rb) memcpy(q, src, rb * t->h); else for (u32 y = 0; y < t->h; y++) memcpy(q + y * qp, src + y * t->pitch * 4, rb);
  g->ver = t->ver; u64 du = host_us() - a; g_up_us += du; g_up_n++; if (du > 3000) fprintf(stderr, "  GPU: upload %ux%u took %.1f ms\n", (unsigned)t->w, (unsigned)t->h, du / 1000.0); return g; }
static void gpu_frame(void) {
  u64 a = host_us(); SceGxmContext *cx_ = vita2d_get_context(); gvert *v = (gvert *)g_vb; int n = gn_r; float iw = 1.0f / (float)gw_, ih = 1.0f / (float)gh_;
  static const SceGxmTexture *tx[GQMAX]; static u8 opq[GQMAX]; // (textures first: an upload must not happen while the GPU reads that memory: the last picture is done)
  for (int k = 0; k < n; k++) { const hg_quad *q = &gq_r[k]; gtex *g = q->tex < gnt_r ? g_tex(q->tex) : 0; tx[k] = g ? (q->mode ? &g->tx : &g->op) : 0; opq[k] = !q->mode && q->mul[3] == 255;
    if (!g) continue; float x0 = q->x * iw * 2 - 1, x1 = (q->x + q->w) * iw * 2 - 1, y0 = 1 - q->y * ih * 2, y1 = 1 - (q->y + q->h) * ih * 2;
    float u0 = (float)q->sx / (float)g->w, u1 = (float)(q->sx + q->sw) / (float)g->w, v0 = (float)q->sy / (float)g->h, v1 = (float)(q->sy + q->sh) / (float)g->h, sw_;
    if (q->fl & 1) { sw_ = u0; u0 = u1; u1 = sw_; } if (q->fl & 2) { sw_ = v0; v0 = v1; v1 = sw_; }
    gvert *o = v + 4 * k; float ad[4] = {q->add[0] / 255.0f, q->add[1] / 255.0f, q->add[2] / 255.0f, 0};
    o[0].x = x0; o[0].y = y0; o[0].u = u0; o[0].v = v0; o[1].x = x1; o[1].y = y0; o[1].u = u1; o[1].v = v0; o[2].x = x0; o[2].y = y1; o[2].u = u0; o[2].v = v1; o[3].x = x1; o[3].y = y1; o[3].u = u1; o[3].v = v1;
    for (int j = 0; j < 4; j++) { memcpy(o[j].m, q->mul, 4); memcpy(o[j].a, ad, 16); } }
  u64 a1 = host_us(); pc_ += a1 - a;
  vita2d_start_drawing_advanced(rt_, 0); sceGxmSetVertexProgram(cx_, g_vp); int cur = -1;
  for (int k = 0; k < n;) { if (!tx[k]) { k++; continue; } int e = k + 1; while (e < n && tx[e] == tx[k] && opq[e] == opq[k]) e++;
    if (opq[k] != cur) { cur = opq[k]; sceGxmSetFragmentProgram(cx_, cur ? g_fpo : g_fp); }
    sceGxmSetFragmentTexture(cx_, g_tex_param, tx[k]); sceGxmSetVertexStream(cx_, 0, v + 4 * k); sceGxmDraw(cx_, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, g_ib, (unsigned)(6 * (e - k))); k = e; }
  vita2d_end_drawing();
  static int gt_on = -1; static u64 gt_us, gt_n; if (gt_on < 0) gt_on = host_flag("gputime.txt"); // (GPU time of the game's picture: waits for it, only to measure)
  if (gt_on) { u64 t0 = host_us(); vita2d_wait_rendering_done(); gt_us += host_us() - t0; if (++gt_n == 150) { fprintf(stderr, "  GPU: game picture %.2f ms (CPU waited for the GPU after submitting)\n", gt_us / 1000.0 / gt_n); gt_us = gt_n = 0; } }
  // side bars (bars.h): the game's picture continued past its edges, rebuilt only when the screen's background changes (the GPU is idle
  // here for these textures: the last display pass was waited for); off: nobars.txt
  static int bars_on = -1; static bar_img BI[2]; static vita2d_texture *bt[2];
  if (bars_on < 0) { bars_on = !host_flag("nobars.txt"); for (int s = 0; s < 2 && bars_on; s++) { bt[s] = vita2d_create_empty_texture_format(BAR_W, BAR_H, SCE_GXM_TEXTURE_FORMAT_A8R8G8B8); if (!bt[s]) bars_on = 0; else vita2d_texture_set_filters(bt[s], SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR); } }
  if (bars_on) for (int s = 0; s < 2; s++) if (bar_build(&BI[s], gq_r, n, gt_r, gnt_r, gw_, gh_, s, (float)px * (float)gw_ / (float)RW)) {
    u8 *d = vita2d_texture_get_datap(bt[s]); u32 st = vita2d_texture_get_stride(bt[s]); for (int y = 0; y < BAR_H; y++) memcpy(d + y * st, &BI[s].px[y * BAR_W], BAR_W * 4); }
  vita2d_start_drawing();
  for (int s = 0; s < 2; s++) { float x = s ? (float)(px + RW) : 0, w = s ? (float)(960 - px - RW) : (float)px;
    if (bars_on && BI[s].ok) vita2d_draw_texture_scale(bt[s], x, 0, w / BAR_W, 544.0f / BAR_H); else vita2d_draw_rectangle(x, 0, w, 544, 0xff000000u); }
  vita2d_draw_texture(&rt_view, (float)px, 0);
  if (pad_on()) pad_draw((float)px, (float)RW / (float)gw_, (float)RH / (float)gh_, (float)gw_); else if (cursor_on && ring_on) draw_ring(px + cx * (float)RW / (float)gw_, cy * RH / (float)gh_);
  if (cursor_on) { int x = px + (int)(cx * (float)RW / (float)gw_), y = (int)(cy * RH / (float)gh_); for (int k = 0; k < 18; k++) { vita2d_draw_rectangle((float)(x - 1), (float)(y + k), (float)(k * 2 / 3 + 3), 1, 0xff000000u); if (k > 1 && k < 17) vita2d_draw_rectangle((float)x, (float)(y + k), (float)(k * 2 / 3), 1, 0xffffffffu); } }
  vita2d_end_drawing(); trophy_dialog_frame(); vita2d_common_dialog_update(); vita2d_wait_rendering_done(); u64 a3 = host_us(); pd_ += a3 - a1; vita2d_swap_buffers(); u64 b = host_us(); pp_ += b - a3; pt_ += b - a; rframes++; g_frames++; }
static void rt_lock(void) { if (game_gpu_yield) game_gpu_yield(1); host_gxm_lock(); if (game_gpu_yield) game_gpu_yield(0); } // (c39: the keyboard's redraw shares the context with a game's GPU thread (Chuzzle gpu.c); no-op lock for other games)
static int render_thread(SceSize as, void *ap) { for (;;) { const int zi = zw_on() && ime_open_, rd = zw_on() && !ime_open_; SceUInt to = rd ? 8000 : zi ? 33000 : 50000; host_rt_stage = 1; if (sceKernelWaitSema(s_go, 1, ime_open_ || rd ? &to : 0) < 0) {
    // (the game sends no picture while nothing moves in its scene, 15-25 a second: the pointer and the zoom window follow at up to 60)
    if (rd) { if (t_ && !rf_g && host_us() - rd_t >= 15000 && (cx != rd_x || cy != rd_y || cursor_on != rd_cur)) { rd_on = 1; draw_frame(0, tw, th, 0, tb, -1); rd_on = 0; } continue; }
    // (the keyboard is open and the game is slow: the last picture again with its panel, zoom and prompts; without them the two kinds alternated)
    if (zi && t_ && !rf_g) { rd_on = 1; draw_frame(0, tw, th, 0, tb, -1); rd_on = 0; continue; }
    if (ime_open_ && rf_g && rt_) { rt_lock(); vita2d_start_drawing(); vita2d_clear_screen(); vita2d_draw_texture(&rt_view, (float)px, 0); vita2d_end_drawing(); vita2d_common_dialog_update(); vita2d_swap_buffers(); host_gxm_unlock(); } else if (ime_open_ && t_) { rt_lock(); vita2d_start_drawing(); vita2d_clear_screen(); vita2d_draw_texture_scale(t_, (float)px, 0, (float)pw / (float)tw, 544.0f / (float)th); vita2d_end_drawing(); vita2d_common_dialog_update(); vita2d_swap_buffers(); host_gxm_unlock(); } continue; } if (rf_g) { memcpy(gq_r, gq_s, (size_t)gn_s * sizeof(hg_quad)); memcpy(gt_r, gt_s, (size_t)gnt_s * sizeof(hg_tex)); gn_r = gn_s; gnt_r = gnt_s; __sync_synchronize(); rf_busy = 0; sceKernelSignalSema(s_copied, 1); gpu_frame(); } else draw_frame(rf_p, rf_w, rf_h, rf_pitch, rf_bpp, s_copied); } return 0; }
int host_flag(const char *n) { char p[256]; snprintf(p, sizeof p, GAME_DIR "/%s", n); FILE *f = fopen(p, "r"); if (f) fclose(f); return f != 0; }
void host_frame_wait(void) { if (s_copied < 0 || !rf_busy) return; // (rf_busy: a copy is running; the game locks its back buffer ~150 times a frame)
  u64 a = host_us(); sceKernelWaitSema(s_copied, 1, 0); sceKernelSignalSema(s_copied, 1); pw_ += host_us() - a; }
static SceUID rt_id = -1;
// a picture that took over 200 ms: did the game's thread really run that long, or was it kept from its core? (measuring, games with the zoom window)
static void slow_clock(void) { static u64 last, g0, r0; static u32 p0, i0; if (!zw_on()) return; const u64 now = host_us(); SceKernelThreadInfo a, b; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); a.size = sizeof a; b.size = sizeof b;
  if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &a) < 0) return; if (rt_id >= 0) sceKernelGetThreadInfo(rt_id, &b); const u64 g1 = (u64)a.runClocks, r1 = (u64)b.runClocks;
  if (last && now - last > 200000) fprintf(stderr, "[clock] picture of %.0f ms at %.1f s: game thread ran %.0f ms (moved aside %u + %u times), render thread %.0f ms, keyboard %s\n", (now - last) / 1e3, now / 1e6, (g1 - g0) / 1e3, (unsigned)((u32)a.threadPreemptCount - p0), (unsigned)((u32)a.intrPreemptCount - i0), (r1 - r0) / 1e3, ime_open_ ? "open" : "closed");
  last = now; g0 = g1; r0 = r1; p0 = (u32)a.threadPreemptCount; i0 = (u32)a.intrPreemptCount; }
static void rt_start(void) {
  static int started; if (!started) { started = 1; FILE *f = fopen(GAME_DIR "/syncframe.txt", "r"); if (f) { fclose(f); rt_off = 1; fprintf(stderr, "syncframe.txt: picture on the game's thread\n"); }
    if (!rt_off) { s_go = sceKernelCreateSema("rf_go", 0, 0, 1, 0); s_copied = sceKernelCreateSema("rf_copied", 0, 1, 1, 0); SceUID t = rt_id = sceKernelCreateThread("render", render_thread, 0x10000100 - 20, 0x10000, 0, 0x20000 /* core 1 */, 0); if (s_go < 0 || s_copied < 0 || t < 0 || sceKernelStartThread(t, 0, 0) < 0) { rt_off = 1; s_copied = -1; fprintf(stderr, "render thread failed: picture on the game's thread\n"); } } }
}
static void frame_stats(void) {
  pf_frame_end();
  frames++; static int f0, r0; u64 b = host_us(); if (!t_fps) t_fps = b;
  if (b - t_fps > 5000000) { { int rn = rframes - r0 ? rframes - r0 : 1; struct mallinfo mi = mallinfo(); fprintf(stderr, "%.1f fps, picture %.1f ms (copy %.1f, draw+limit %.1f, present %.1f; %s, game thread waited %.1f ms), heap %u KB\n", (frames - f0) * 1e6 / (double)(b - t_fps), (double)pt_ / 1000 / rn, (double)pc_ / 1000 / rn, (double)pd_ / 1000 / rn, (double)pp_ / 1000 / rn, rt_off ? "game thread" : "render thread", (double)pw_ / 1000 / (frames - f0), (unsigned)mi.uordblks >> 10); if (g_frames) { fprintf(stderr, "  GPU: %u texture uploads (%.0f ms) in 5 s\n", (unsigned)g_up_n, g_up_us / 1000.0); g_up_n = 0; g_up_us = 0; } pc_ = pd_ = pp_ = pw_ = pt_ = 0; r0 = rframes;
      if (zw_on()) { static u32 n0; const u32 n = rd_n; fprintf(stderr, "  pointer redraws in 5 s: %u\n", (unsigned)(n - n0)); n0 = n; }
      fprintf(stderr, "  main thread in 5 s: sleeps %u (%.0f ms), hand-overs %u (%.0f ms), PeekMessage %u, events %.0f ms, work between polls %u times, %.0f ms; file reads %u (%.0f ms), seeks %u (%.0f ms)\n", (unsigned)pop_st[0], pop_st[1] / 1e3, (unsigned)pop_st[2], pop_st[3] / 1e3, (unsigned)pop_st[4], pop_st[5] / 1e3, (unsigned)pop_st[6], pop_st[7] / 1e3, (unsigned)pop_st[8], pop_st[9] / 1e3, (unsigned)pop_st[10], pop_st[11] / 1e3); memset(pop_st, 0, sizeof pop_st); } fflush(stderr); t_fps = b; f0 = frames; sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); }
}
void host_frame(const u8 *p, u32 w, u32 h, u32 pitch, u32 bpp) { PF_MARK("(host_frame)"); slow_clock(); tch_frame();
  static int shots_on = -1; if (shots_on < 0) { FILE *f = fopen(GAME_DIR "/shots.txt", "r"); shots_on = f != 0; if (f) fclose(f); } if (test_mode && shots_on && !(game_frame_gpu && game_frame_gpu(p))) test_shot(p, w, h, pitch, bpp); // (screenshots stall the game for a second: only with shots.txt)
  rt_start();
  if (rt_off) { if (game_frame_submit) game_frame_submit(); draw_frame(p, w, h, pitch, bpp, -1); }
  else { u64 a = host_us(); host_gt_stage = 10; sceKernelWaitSema(s_copied, 1, 0); host_gt_stage = 11; pw_ += host_us() - a; if (game_frame_submit) game_frame_submit(); host_gt_stage = 12; rf_p = p; rf_w = w; rf_h = h; rf_pitch = pitch; rf_bpp = bpp; rf_g = 0; rf_busy = 1; __sync_synchronize(); sceKernelSignalSema(s_go, 1); }
  frame_stats();
  PF_UNMARK(); }
void host_gframe(const hg_quad *q, int n, const hg_tex *t, int nt, u32 w, u32 h) { PF_MARK("(host_frame)"); tch_frame();
  rt_start(); if (n > GQMAX) n = GQMAX; if (nt > GTMAX) nt = GTMAX; gw_ = w; gh_ = h; tw = w; th = h; pw = RW; px = zw_on() ? 0 : (960 - RW) / 2;
  if (rt_off) { memcpy(gq_r, q, (size_t)n * sizeof *q); memcpy(gt_r, t, (size_t)nt * sizeof *t); gn_r = n; gnt_r = nt; rf_g = 1; gpu_frame(); }
  else { u64 a = host_us(); sceKernelWaitSema(s_copied, 1, 0); pw_ += host_us() - a; memcpy(gq_s, q, (size_t)n * sizeof *q); memcpy(gt_s, t, (size_t)nt * sizeof *t); gn_s = n; gnt_s = nt; rf_g = 1; rf_busy = 1; __sync_synchronize(); sceKernelSignalSema(s_go, 1); }
  frame_stats();
  PF_UNMARK(); }
SceUID pop_guest_uid = -1; u32 pop_guest_bytes; // (the guest block: a game's GPU drawing maps it and writes its cache back by range, Chuzzle gpu.c)
u8 *guest_block(u32 n) { void *p = 0; n = (n + 0xfffff) & ~0xfffffu; SceUID m = sceKernelAllocMemBlock("guest", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, n, 0); if (m < 0) { fprintf(stderr, "guest memory %u: %08x\n", n, m); return 0; } sceKernelGetMemBlockBase(m, &p); pop_guest_uid = m; pop_guest_bytes = n; memset(p, 0, n); return p; }
int main(void) {
  scePowerSetArmClockFrequency(444); sceIoMkdir(GAME_DIR, 0777); freopen(GAME_DIR "/log.txt", "w", stderr); setvbuf(stderr, 0, _IOLBF, 4096);
  sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), 0x10000); /* the game thread on core 0; render thread core 1, profiler core 2 */ pf_start(); trophy_start(); extern int hooks_selftest(void); hooks_selftest(); int tr = 0; { FILE *f = fopen(GAME_DIR "/trace.txt", "r"); if (f) { tr = 1; fscanf(f, "%d", &tr); fclose(f); } } int r = pop_main(GAME_DIR, GAME_EXE, GAME_DIR "/save", tr); // (comes back only when the game could not start)
  { const char *m = r == 2 ? "Copy the folder of your PC version to\n" GAME_DIR "\n(" GAME_EXE " is missing)." : r == 3 ? GAME_EXE " is another version of the game\nthan the one this program was made for." : "Not enough memory."; fprintf(stderr, "cannot start: %s\n", m); fflush(stderr); v2d_init(); vita2d_pgf *f = vita2d_load_default_pgf(); for (int i = 0; i < 60 * 30; i++) { SceCtrlData c; sceCtrlPeekBufferPositive(0, &c, 1); if (i > 30 && (c.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_START))) break; vita2d_start_drawing(); vita2d_clear_screen(); if (f) { vita2d_pgf_draw_text(f, 60, 200, 0xffffffffu, 1.2f, "The game cannot start"); vita2d_pgf_draw_text(f, 60, 250, 0xffc0c0c0u, 1.0f, m); vita2d_pgf_draw_text(f, 60, 400, 0xff808080u, 0.9f, "Press X to quit."); } vita2d_end_drawing(); vita2d_swap_buffers(); } }
  back_to_launcher(); sceKernelExitProcess(0); return 0;
}
