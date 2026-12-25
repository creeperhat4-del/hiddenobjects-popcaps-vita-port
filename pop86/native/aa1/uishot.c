// native/aa1/uishot.c (aa1, aa2, mpi, mpny, mpveg, by symlink; Vita build only): pictures of the finished screen for tests in Vita3K. uishots.txt in the game
// folder lists the seconds ("12 20 31.5"); each gives ui_<tenths>.bmp (960x544) in the game folder. Without the file only one failed open at the start.
#ifdef __vita__
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char list_[1024];
static int run(SceSize n, void *a) { (void)n; (void)a; char *p = list_, *e; for (double at; at = strtod(p, &e), e != p; p = e) {
    while ((double)sceKernelGetProcessTimeWide() / 1e6 < at) sceKernelDelayThread(20000);
    SceDisplayFrameBuf fb; memset(&fb, 0, sizeof fb); fb.size = sizeof fb; const int r = sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME); if (r < 0 || !fb.base) { fprintf(stderr, "[uishot] %.1f: no screen (%x)\n", at, r); continue; }
    char nm[128]; snprintf(nm, sizeof nm, GAME_DIR "/ui_%04d.bmp", (int)(at * 10)); const unsigned w = fb.width, h = fb.height, sz = w * h * 4; unsigned *q = malloc(sz); if (!q) continue;
    for (unsigned y = 0; y < h; y++) { const unsigned *s = (const unsigned *)fb.base + y * fb.pitch; for (unsigned x = 0; x < w; x++) { const unsigned c = s[x]; q[y * w + x] = (c & 0xff00) | (c & 255) << 16 | (c >> 16 & 255); } }
    unsigned char hd[54] = { 'B', 'M' }; const unsigned t = sz + 54, o = 54, l = 40, pl = 1 | 32 << 16; const int hh = -(int)h; memcpy(hd + 2, &t, 4); memcpy(hd + 10, &o, 4); memcpy(hd + 14, &l, 4); memcpy(hd + 18, &w, 4); memcpy(hd + 22, &hh, 4); memcpy(hd + 26, &pl, 4);
    FILE *f = fopen(nm, "wb"); if (f) { fwrite(hd, 1, 54, f); fwrite(q, 1, sz, f); fclose(f); fprintf(stderr, "[uishot] %s %ux%u\n", nm, w, h); } free(q); }
  return 0; }
__attribute__((constructor)) static void start(void) { FILE *f = fopen(GAME_DIR "/uishots.txt", "r"); if (!f) return; list_[fread(list_, 1, sizeof list_ - 1, f)] = 0; fclose(f);
  const int t = sceKernelCreateThread("uishot", run, 0x10000100 + 10, 0x8000, 0, 0, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); }
#endif
