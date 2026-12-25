// native/mpine/snd.c: sound engine of the hidden-object games (2026-12-24), in place of win_bass.h's channels for games that link
// this file (native/<g>/snd.c -> ../mpine/snd.c). The games use BASS 2.x for OGG music (streams from memory) and OGG/WAV effects (samples).
//  - Nothing is decoded on the game thread or the audio thread. One worker thread fills each playing stream's ring (RING frames) and
//    decodes effects when they are first asked for. The audio thread copies, resamples and mixes.
//  - Effects keep their OGG bytes; decoded sound (own rate, own channel count) lives in a cache of CACHE_MB, least recently used out
//    first. An effect played before it is decoded starts when it is ready.
//  - Gains move over one mixing block, so volume changes, stops and slides do not click.
//  - Slide-end syncs (ONETIME | SLIDE) run on the game thread from gf.c's pump (bass_syncs -> game_snd_syncs).
// Handles as win_bass.h gave them: channels 0x401.., samples 0x10001... POP_SNDLOG=1 logs plays.
#include "../common.h"
#include <vorbis/vorbisfile.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define ARG(i) M32(c->esp + 4 + 4 * (i))
typedef int16_t i16; typedef int32_t i32; typedef int64_t i64;
u64 host_us(void); void host_sound(void); void p_dyn(cpu_t *c, u32 a);
enum { NCH = 96, NSM = 1024, RING = 65536, BLK = 2048, CACHE_MB = 8 };
#define SLOG(...) fprintf(stderr, "[snd] " __VA_ARGS__)
typedef struct { u8 *d; size_t n, p; } mem_t;
static size_t m_rd(void *p, size_t s, size_t k, void *u) { mem_t *m = u; size_t w = s * k; if (w > m->n - m->p) w = m->n - m->p; memcpy(p, m->d + m->p, w); m->p += w; return s ? w / s : 0; }
static int m_sk(void *u, ogg_int64_t o, int wh) { mem_t *m = u; i64 p = wh == 0 ? o : wh == 1 ? (i64)m->p + o : (i64)m->n + o; if (p < 0 || p > (i64)m->n) return -1; m->p = (size_t)p; return 0; }
static long m_tl(void *u) { return (long)((mem_t *)u)->p; }
static const ov_callbacks MCB = { m_rd, m_sk, 0, m_tl };

// a stream belongs to the worker once created: the game asks through seek_to / dead / loop, the audio thread moves rd
typedef struct stream { struct stream *next; mem_t m; OggVorbis_File ov; int ch, rate; i64 total; volatile int loop, dead, eof, want; volatile i64 seek_to; volatile u32 rd, wr; volatile i64 base; i16 *ring; } stream;
typedef struct { u8 *d; size_t n; u32 flags, max; int used; volatile int state; i16 *pcm; u32 frames; int ch, rate; u64 last; } sample; // state 0 not decoded, 1 asked for, 2 ready, 3 unreadable
typedef struct { int used, play, paused, loop, stop_end, kill; float vol, pan, v0, v1, gl, gr; u64 t0, t1, sl_end; stream *st; int sm; u32 pos, frac, peak; u32 sy[4][4]; } chan;
static chan CH[NCH]; static sample SM[NSM]; static stream *streams; static size_t cache; static float g_all = 1, g_smp = 1, g_str = 1, maxvol = 100;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER; static int run_;
#define LK pthread_mutex_lock(&mx)
#define UL pthread_mutex_unlock(&mx)

static i16 *wav(const u8 *b, size_t n, u32 *fr, int *ch, int *rate) { size_t p = 12; int c = 0, bits = 0, r = 0;
  while (p + 8 <= n) { u32 z; memcpy(&z, b + p + 4, 4); if (z > n - p - 8) z = (u32)(n - p - 8);
    if (!memcmp(b + p, "fmt ", 4) && z >= 16) { c = b[p + 10]; r = b[p + 12] | b[p + 13] << 8 | b[p + 14] << 16; bits = b[p + 22]; }
    else if (!memcmp(b + p, "data", 4) && c >= 1 && c <= 2 && (bits == 16 || bits == 8)) { u32 f = z / (u32)(c * bits / 8); i16 *o = malloc((size_t)f * c * 2 + 4); if (!o) return 0;
      if (bits == 16) memcpy(o, b + p + 8, (size_t)f * c * 2); else for (u32 i = 0; i < f * (u32)c; i++) o[i] = (i16)((b[p + 8 + i] - 128) * 256); *fr = f; *ch = c; *rate = r; return o; }
    p += 8 + z + (z & 1); } return 0; }
static i16 *decode_all(u8 *d, size_t n, u32 *fr, int *ch, int *rate) {
  if (n > 44 && !memcmp(d, "RIFF", 4)) return wav(d, n, fr, ch, rate);
  mem_t m = { d, n, 0 }; OggVorbis_File ov; if (ov_open_callbacks(&m, &ov, 0, 0, MCB)) return 0; vorbis_info *vi = ov_info(&ov, -1); int c = vi->channels, r = (int)vi->rate; i64 t = ov_pcm_total(&ov, -1);
  if (c < 1 || c > 2 || t <= 0 || t > 44100 * 60) { ov_clear(&ov); return 0; } size_t cap = (size_t)t * c * 2, have = 0; i16 *o = malloc(cap + 4); int bs;
  while (o && have < cap) { long g = ov_read(&ov, (char *)o + have, (int)(cap - have > 65536 ? 65536 : cap - have), 0, 2, 1, &bs); if (g == OV_HOLE) continue; if (g <= 0) break; have += (size_t)g; }
  ov_clear(&ov); *fr = (u32)(have / (size_t)(c * 2)); *ch = c; *rate = r; return o; }

// ---- worker
static void s_del(stream *s) { ov_clear(&s->ov); free(s->m.d); free(s->ring); free(s); }
static int fill(stream *s) { // one piece into the ring; 1 = did something. Only the worker touches ov
  if (s->seek_to >= 0) { LK; i64 t = s->seek_to; s->seek_to = -1; UL; ov_pcm_seek(&s->ov, t); LK; if (s->seek_to < 0) { s->rd = s->wr = 0; s->base = t; s->eof = 0; } UL; return 1; }
  if (s->eof || !s->want || s->wr - s->rd > RING - 4096) return 0;
  u32 at = s->wr % RING, room = RING - at; if (room > 4096) room = 4096; int bs; i16 *o = s->ring + (size_t)at * s->ch;
  long g = ov_read(&s->ov, (char *)o, (int)(room * s->ch * 2), 0, 2, 1, &bs); if (g == OV_HOLE) return 1;
  if (g <= 0) { if (s->loop && g == 0 && s->total > 0) { ov_pcm_seek(&s->ov, 0); return 1; } LK; if (s->seek_to < 0) s->eof = 1; UL; return 1; }
  LK; if (s->seek_to < 0) s->wr += (u32)g / (u32)(s->ch * 2); UL; return 1; }
static void *worker(void *u) { (void)u;
#ifdef __vita__
  extern int sceKernelChangeThreadCpuAffinityMask(int, int), sceKernelChangeThreadPriority(int, int), sceKernelGetThreadId(void);
  sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), 0x40000); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 0x60); // core 2: core 0 runs the game, core 1 draws
#endif
  for (;;) { int did = 0;
    LK; for (stream **q = &streams; *q;) { stream *s = *q; if (s->dead) { *q = s->next; UL; s_del(s); LK; q = &streams; } else q = &s->next; } stream *s = streams; UL; // (streams are only unlinked here)
    for (; s; s = s->next) for (int k = 0; k < 8 && !s->dead && fill(s); k++) did = 1;
    int j = 0; LK; for (int i = 1; i < NSM && !j; i++) if (SM[i].used && SM[i].state == 1) j = i;
    if (j) { sample t = SM[j]; u8 *d = malloc(t.n); if (d) memcpy(d, t.d, t.n); UL; u32 fr = 0; int ch = 0, rate = 0; i16 *o = d ? decode_all(d, t.n, &fr, &ch, &rate) : 0; free(d); did = 1;
      LK; sample *m = &SM[j]; if (!m->used || m->d != t.d || m->state != 1) { UL; free(o); continue; }
      if (!o) { m->state = 3; SLOG("effect %x: not readable\n", 0x10000 + j); } else { m->pcm = o; m->frames = fr; m->ch = ch; m->rate = rate; m->last = host_us(); m->state = 2; cache += (size_t)fr * ch * 2;
        while (cache > (size_t)CACHE_MB << 20) { int b = 0; for (int i = 1; i < NSM; i++) if (i != j && SM[i].used && SM[i].state == 2 && (!b || SM[i].last < SM[b].last)) { int busy = 0; for (int q = 1; q < NCH; q++) if (CH[q].used && CH[q].sm == i && CH[q].play) busy = 1; if (!busy) b = i; }
          if (!b) break; cache -= (size_t)SM[b].frames * SM[b].ch * 2; free(SM[b].pcm); SM[b].pcm = 0; SM[b].state = 0; } } }
    if (!did) { struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_nsec += 50000000; if (ts.tv_nsec >= 1000000000) { ts.tv_nsec -= 1000000000; ts.tv_sec++; } pthread_cond_timedwait(&cv, &mx, &ts); }
    UL; } return 0; }
static void kick(void) { if (!run_) { run_ = 1; pthread_t th; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 * 1024); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); if (pthread_create(&th, &a, worker, 0)) SLOG("no worker thread\n"); pthread_attr_destroy(&a); } pthread_cond_signal(&cv); }

// ---- audio thread
void game_bass_mix(int *mix, u32 n, u32 rate) { LK; const u64 now = host_us();
  for (int k = 1; k < NCH; k++) { chan *h = &CH[k]; if (!h->used || !h->play) continue; stream *s = h->st; sample *m = s ? 0 : &SM[h->sm]; const int hold = h->paused || h->kill; if (hold && h->gl == 0 && h->gr == 0) { if (h->kill) { h->play = 0; h->kill = 0; } continue; }
    if (h->t1) { if (now >= h->t1) { h->vol = h->v1; h->t1 = 0; if (h->stop_end) h->kill = 1; } else h->vol = h->v0 + (h->v1 - h->v0) * (float)(now - h->t0) / (float)(h->t1 - h->t0); }
    if (!s && m->state < 2) { if (h->kill) { h->play = 0; h->kill = 0; } continue; } if (!s && m->state == 3) { h->play = 0; continue; }
    if (s && s->seek_to >= 0) continue; // (the worker is moving it)
    const int ch = s ? s->ch : m->ch; const u32 st = (u32)(((u64)(s ? s->rate : m->rate) << 16) / rate), len = s ? s->wr - s->rd : m->frames; const i16 *d = s ? s->ring : m->pcm; u32 p = s ? s->rd : h->pos, f = h->frac; const u32 end = s ? s->wr : len;
    const float g = h->paused || h->kill ? 0 : h->vol * g_all * (s ? g_str : g_smp); const float tl = g * (h->pan > 0 ? 1 - h->pan : 1), tr = g * (h->pan < 0 ? 1 + h->pan : 1);
    int gl = (int)(h->gl * 65536), gr = (int)(h->gr * 65536), dl = ((int)(tl * 65536) - gl) / (int)n, dr = ((int)(tr * 65536) - gr) / (int)n; int pk = 0; u32 i = 0;
    for (; i < n; i++) { if (p + (s ? 1 : 0) >= end && !(s && s->eof && p < end)) { if (!s && h->loop && len) p %= len; else break; }
      u32 q = p + 1; if (s) { if (q >= end) q = p; } else if (q >= len) q = h->loop ? 0 : p; const i16 *a = d + (size_t)(s ? p % RING : p) * ch, *b = d + (size_t)(s ? q % RING : q) * ch; const int w = (int)(f >> 2);
      int l = a[0] + ((b[0] - a[0]) * w >> 14), r = ch == 2 ? a[1] + ((b[1] - a[1]) * w >> 14) : l; l = (int)((i64)l * gl >> 16); r = (int)((i64)r * gr >> 16);
      mix[2 * i] += l; mix[2 * i + 1] += r; if (l > pk) pk = l; else if (-l > pk) pk = -l; gl += dl; gr += dr; f += st; p += f >> 16; f &= 65535; }
    h->frac = f; h->peak = (u32)pk; h->gl = i == n ? tl : (float)gl / 65536; h->gr = i == n ? tr : (float)gr / 65536;
    if (s) { if ((i32)(p - end) > 0) p = end; s->rd = p; if (i < n && s->eof) h->play = 0; else if (i < n) { static u32 dry; if (dry++ < 5) SLOG("music ran dry (%u of %u)\n", i, n); } }
    else { h->pos = p; if (i < n) h->play = 0; else m->last = now; }
    if (h->kill && i == n) { h->play = 0; h->kill = 0; h->gl = h->gr = 0; } if (!h->play) h->gl = h->gr = 0; }
  UL; pthread_cond_signal(&cv); }

// ---- the BASS calls (game thread)
static chan *ch_(u32 x) { return x > 0x400 && x < 0x400 + NCH && CH[x - 0x400].used ? &CH[x - 0x400] : 0; }
static void c_free(chan *h) { if (h->st) h->st->dead = 1; memset(h, 0, sizeof *h); }
static int c_new(void) { for (int k = 1; k < NCH; k++) if (!CH[k].used) return k; for (int k = 1; k < NCH; k++) if (!CH[k].st && !CH[k].play) { c_free(&CH[k]); return k; } return 0; } // (finished effects give their channel back, as BASS does)
static u8 *load(u32 mem, u32 f, u32 off, u32 len, size_t *n) { if (!mem || !len) { SLOG("sound from %s: not supported\n", mem ? "memory of unknown size" : "a file"); return 0; } u8 *d = malloc(len); if (d) memcpy(d, G + f + off, len); *n = len; return d; }
static void need(int i) { if (SM[i].state == 0) { SM[i].state = 1; kick(); } }
static int syncn = 0x10000, logp = -1;
int game_bass_call(cpu_t *c, const char *fn, int na) { fn += 5; u32 a0 = ARG(0), r = 0; chan *h = ch_(a0); c->edx = c->edx; // (fn: without "BASS_"); 0 = not handled here
#define IS(x) !strcmp(fn, x)
#define DONE(v) do { r = (u32)(v); goto out; } while (0)
  if (logp < 0) logp = getenv("POP_SNDLOG") != 0;
  if (IS("Init")) { host_sound(); kick(); DONE(1); }
  if (IS("Free")) { LK; for (int i = 1; i < NCH; i++) if (CH[i].used) c_free(&CH[i]); UL; DONE(1); }
  if (IS("SetConfig") || IS("GetConfig")) { float *p = a0 == 4 ? &g_smp : a0 == 5 ? &g_str : 0; u32 old = p ? (u32)(*p * 100 + .5f) : a0 == 3 ? (u32)maxvol : 0; if (IS("SetConfig")) { if (p) *p = (float)ARG(1) / 100; else if (a0 == 3 && ARG(1)) maxvol = (float)ARG(1); } DONE(old); }
  if (IS("SetVolume")) { g_all = (float)a0 / 100; DONE(1); } if (IS("GetVolume")) DONE(g_all * 100 + .5f);
  if (IS("StreamCreateFile")) { size_t n = 0; u8 *d = load(a0, ARG(1), ARG(2), ARG(3), &n); if (!d) DONE(0); stream *s = calloc(1, sizeof *s); s->m = (mem_t){ d, n, 0 };
    if (ov_open_callbacks(&s->m, &s->ov, 0, 0, MCB)) { SLOG("stream: not OGG\n"); free(d); free(s); DONE(0); }
    vorbis_info *vi = ov_info(&s->ov, -1); s->ch = vi->channels; s->rate = (int)vi->rate; s->total = ov_pcm_total(&s->ov, -1); s->seek_to = -1; s->loop = (ARG(4) & 4) != 0; if (s->ch < 1 || s->ch > 2 || !(s->ring = malloc((size_t)RING * s->ch * 2))) { SLOG("stream: %d channels or no memory\n", s->ch); ov_clear(&s->ov); free(d); free(s); DONE(0); }
    LK; int i = c_new(); if (i) { CH[i].used = 1; CH[i].vol = 1; CH[i].st = s; CH[i].loop = s->loop; s->next = streams; streams = s; } UL; if (!i) { s_del(s); DONE(0); } DONE(0x400 + i); }
  if (IS("StreamFree")) { LK; if (h) c_free(h); UL; kick(); DONE(1); }
  if (IS("SampleLoad")) { size_t n = 0; int i = 1; while (i < NSM && SM[i].used) i++; if (i == NSM) DONE(0); u8 *d = load(a0, ARG(1), ARG(2), ARG(3), &n); if (!d) DONE(0); LK; SM[i] = (sample){ .d = d, .n = n, .flags = ARG(5), .max = ARG(4), .used = 1 }; UL; DONE(0x10000 + i); }
  if (!strncmp(fn, "Sample", 6)) { u32 i = a0 - 0x10000; if (!i || i >= NSM || !SM[i].used) { if (IS("SampleGetChannel") || IS("SamplePlay") || IS("SampleStop") || IS("SampleFree")) DONE(0); return 0; }
    if (IS("SampleGetChannel") || IS("SamplePlay")) { // at most .max channels per effect (the games load all with 1): past it the oldest one is taken over, so a replay restarts the sound
      LK; int k = 0; u32 cnt = 0; for (int q = 1; q < NCH; q++) if (CH[q].used && !CH[q].st && CH[q].sm == (int)i) { cnt++; if (!k || !CH[q].play || (CH[k].play && CH[q].pos > CH[k].pos)) k = q; }
      if (cnt && cnt >= (SM[i].max ? SM[i].max : 1)) c_free(&CH[k]); else k = c_new(); if (k) { CH[k].used = 1; CH[k].vol = 1; CH[k].sm = (int)i; CH[k].loop = (SM[i].flags & 4) != 0; CH[k].play = IS("SamplePlay"); need((int)i); } UL; DONE(k ? 0x400 + k : 0); }
    if (IS("SampleStop") || IS("SampleFree")) { LK; for (int k = 1; k < NCH; k++) if (CH[k].used && !CH[k].st && CH[k].sm == (int)i) { if (IS("SampleFree")) c_free(&CH[k]); else CH[k].play = 0; }
      if (IS("SampleFree")) { if (SM[i].pcm) cache -= (size_t)SM[i].frames * SM[i].ch * 2; free(SM[i].pcm); free(SM[i].d); memset(&SM[i], 0, sizeof SM[i]); } UL; DONE(1); }
    return 0; }
  if (strncmp(fn, "Channel", 7)) return 0; fn += 7;
  if (IS("RemoveSync")) { if (h) for (int q = 0; q < 4; q++) if (h->sy[q][0] == ARG(1)) h->sy[q][0] = 0; DONE(1); }
  if (!h) { if (IS("GetPosition") || IS("GetLength")) { c->edx = (u32)-1; DONE(-1); } if (IS("GetInfo") || IS("GetData") || IS("GetLevel") || IS("SetSync") || IS("IsActive") || IS("Play") || IS("Stop") || IS("Pause") || IS("Resume") || IS("SetAttributes") || IS("GetAttributes") || IS("SlideAttributes") || IS("IsSliding") || IS("SetFlags") || IS("SetPosition")) DONE(0); return 0; }
  LK;
  if (IS("Play")) { const int again = ARG(1) != 0; h->kill = 0; h->paused = 0; if (h->st) { h->st->want = 1; if (again || (h->st->eof && !h->play)) { h->st->seek_to = 0; h->frac = 0; } } else { if (again || !h->play) { if (again) h->pos = 0; h->frac = 0; } need(h->sm); }
    h->play = 1; if (logp) SLOG("play %x (%s %x) volume %.2f\n", a0, h->st ? "music" : "effect", h->sm, h->vol); r = 1; }
  else if (IS("Stop")) { if (h->play) h->kill = 1; h->paused = 0; h->t1 = 0; r = 1; }
  else if (IS("Pause")) { if (h->play) h->paused = 1; r = 1; } else if (IS("Resume")) { h->paused = 0; r = 1; }
  else if (IS("IsActive")) r = !h->play || h->kill ? 0 : h->paused ? 3 : 1;
  else if (IS("SetAttributes")) { i32 v = (i32)ARG(2), p = (i32)ARG(3); if (v >= 0) { h->vol = (float)v / maxvol; h->t1 = 0; } if (p >= -100 && p <= 100) h->pan = (float)p / 100; if (!h->play) h->gl = h->gr = 0; r = 1; }
  else if (IS("GetAttributes")) { if (ARG(1)) M32(ARG(1)) = h->st ? (u32)h->st->rate : SM[h->sm].state == 2 ? (u32)SM[h->sm].rate : 44100; if (ARG(2)) M32(ARG(2)) = (u32)(h->vol * maxvol + .5f); if (ARG(3)) M32(ARG(3)) = (u32)(i32)(h->pan * 100); r = 1; }
  else if (IS("SlideAttributes")) { i32 v = (i32)ARG(2); if (v != -1) { h->v0 = h->vol; h->v1 = v < 0 ? 0 : (float)v / maxvol; h->stop_end = v < -1; h->t0 = host_us(); h->t1 = h->t0 + (u64)ARG(4) * 1000 + 1; h->sl_end = h->t1; } r = 1; }
  else if (IS("IsSliding")) r = h->t1 != 0;
  else if (IS("SetFlags")) { h->loop = (ARG(1) & 4) != 0; if (h->st) h->st->loop = h->loop; r = 1; }
  else if (IS("SetPosition")) { u64 p = (u64)ARG(2) << 32 | ARG(1); if (h->st) { h->st->seek_to = (i64)(p / (u32)(h->st->ch * 2)); h->frac = 0; } else if (SM[h->sm].state == 2) h->pos = (u32)(p / (u32)(SM[h->sm].ch * 2)); r = 1; }
  else if (IS("GetPosition") || IS("GetLength")) { u64 v; if (h->st) { stream *s = h->st; i64 t = s->total > 0 ? s->total : 0; v = IS("GetLength") ? (u64)t : s->seek_to >= 0 ? (u64)s->seek_to : (u64)(s->base + s->rd); if (IS("GetPosition") && s->loop && t) v %= (u64)t; v *= (u32)(s->ch * 2); } else { sample *m = &SM[h->sm]; v = m->state == 2 ? (u64)(IS("GetLength") ? m->frames : h->pos) * (u32)(m->ch * 2) : 0; } c->edx = (u32)(v >> 32); r = (u32)v; }
  else if (IS("GetLevel")) { u32 p = h->play ? h->peak > 32768 ? 32768 : h->peak : 0; r = p | p << 16; }
  else if (IS("GetInfo")) { u32 p = ARG(1); memset(G + p, 0, 20); M32(p) = h->st ? (u32)h->st->rate : 44100; M32(p + 4) = h->st ? (u32)h->st->ch : 2; M32(p + 12) = h->st ? 0x10002 : 1; r = 1; }
  else if (IS("SetSync")) { u32 t = ARG(1); int q = 0; while (q < 4 && h->sy[q][0]) q++; if ((t & 0xffff) != 5) { static int nw; if (nw++ < 4) SLOG("sync type %x is not fired\n", t); } r = (u32)++syncn; if (q < 4) { h->sy[q][0] = r; h->sy[q][1] = t; h->sy[q][2] = ARG(4); h->sy[q][3] = ARG(5); } }
  else { UL; return 0; }
  UL; if (IS("Play") || IS("SetPosition")) kick();
out: c->eax = r; c->esp += 4 + 4 * (u32)na; return 1; }
void game_snd_syncs(cpu_t *c) { static int busy; if (busy) return; busy = 1; const u64 now = host_us();
  for (int k = 1; k < NCH; k++) { LK; chan *h = &CH[k]; if (!h->used || !h->sl_end || now < h->sl_end) { UL; continue; } h->sl_end = 0; u32 f[4][4]; memcpy(f, h->sy, sizeof f); for (int q = 0; q < 4; q++) if ((f[q][1] & 0xffff) == 5 && f[q][1] >> 31) h->sy[q][0] = 0; UL;
    for (int q = 0; q < 4; q++) if (f[q][0] && (f[q][1] & 0xffff) == 5) { u32 e = c->esp; c->esp -= 20; M32(c->esp) = 0xdead0000; M32(c->esp + 4) = f[q][0]; M32(c->esp + 8) = 0x400 + (u32)k; M32(c->esp + 12) = 0; M32(c->esp + 16) = f[q][3]; p_dyn(c, f[q][2]); c->esp = e; } }
  busy = 0; }
