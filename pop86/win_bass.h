// win_bass.h: the BASS sound library (2.0-2.3 calls, stdcall) on top of libopenmpt (music modules such as MO3) and libvorbisfile (OGG streams).
// Every BASS 2.x function name gets an address (SexyApp's loader refuses to start when one is missing). Functions no game has been seen
// calling log once and return 0. The music is mixed into the same output as DirectSound (snd_mix calls bass_mix). A lock keeps the sound
// thread and the game apart. Argument counts are the BASS 2.2/2.3 ones (offsets/positions: QWORD only where BASS 2.3 has QWORD).
#include <libopenmpt/libopenmpt.h>
#include <vorbis/vorbisfile.h>
#include <math.h>
typedef struct { openmpt_module *m; OggVorbis_File *ov; void *data; int used, play, paused, loop; float vol, pan, v0, v1; u64 t0, t1; int stop_at_end; float gv; u32 peak; volatile int pend; u32 ppos; int ppos_set; const s16 *pcm; u32 pn, pp; int smp; u64 sl_end; u32 sy[4][4]; } bchan; // (pend: c42 music still loading on its own thread; ppos: the position asked for meanwhile)
enum { NBC = 64 }; // channels (handles 0x401..): 16 until the hidden-object games, whose sound effects each take one
static bchan BC[NBC]; static volatile int block_; static float gvol_ = 1, gmus_ = 1, gstr_ = 1, gsam_ = 1, maxvol_ = 100; static u32 berr_;
static void lk(void) { while (__atomic_test_and_set(&block_, __ATOMIC_ACQUIRE)) {} } static void ulk(void) { __atomic_clear(&block_, __ATOMIC_RELEASE); }
// a game's own sound engine (weak; native/mpine/snd.c, the hidden-object games): takes the calls it knows (1 = handled), the mixing and the syncs
int game_bass_call(cpu_t *c, const char *fn, int na) __attribute__((weak)); void game_bass_mix(int *mix, u32 n, u32 rate) __attribute__((weak)); void game_snd_syncs(cpu_t *c) __attribute__((weak));
void bass_mix(int *mix, u32 n, u32 rate) { if (game_bass_mix) { game_bass_mix(mix, n, rate); return; } static s16 b[4096 * 2], t[4096 * 2]; if (n > 4096) n = 4096; lk(); u64 now = host_us();
  for (int k = 1; k < NBC; k++) { bchan *h = &BC[k]; if (!h->used || !h->play || h->paused || (!h->m && !h->ov && !h->pcm)) continue;
    if (h->t1) { if (now >= h->t1) { h->vol = h->v1; h->t1 = 0; if (h->stop_at_end) { h->play = 0; continue; } } else h->vol = h->v0 + (h->v1 - h->v0) * (float)(now - h->t0) / (float)(h->t1 - h->t0); }
    size_t got = 0;
    if (h->m) got = openmpt_module_read_interleaved_stereo(h->m, (s32)rate, n, b);
    else if (h->pcm) { // a sample: 16-bit stereo at 44100, decoded at SampleLoad
      while (got < n) { u32 w = h->pn - h->pp; if (w > n - got) w = (u32)(n - got); memcpy(b + 2 * got, h->pcm + 2 * (size_t)h->pp, (size_t)w * 4); got += w; h->pp += w; if (h->pp < h->pn) continue; if (!h->loop || !h->pn) break; h->pp = 0; } }
    else { // OGG: native rate assumed 44100 (all PopCap streams seen so far); mono is doubled
      vorbis_info *vi = ov_info(h->ov, -1); int ch = vi && vi->channels == 1 ? 1 : 2; size_t want = n * (size_t)ch * 2, have = 0; int bs;
      while (have < want) { long r = ov_read(h->ov, (char *)t + have, (int)(want - have), 0, 2, 1, &bs); if (r == 0 && h->loop && ov_raw_seek(h->ov, 0) == 0) continue; if (r <= 0) break; have += (size_t)r; }
      got = have / (2 * (size_t)ch); if (ch == 1) for (size_t i = 0; i < got; i++) b[2 * i] = b[2 * i + 1] = t[i]; else memcpy(b, t, got * 4); }
    float g = h->vol * gvol_ * (h->m ? gmus_ : h->pcm ? gsam_ : gstr_); int gl = (int)(g * (h->pan > 0 ? 1 - h->pan : 1) * 4096), gr = (int)(g * (h->pan < 0 ? 1 + h->pan : 1) * 4096); u32 pk = 0;
    for (size_t i = 0; i < got; i++) { int l = b[2 * i] * gl >> 12, r = b[2 * i + 1] * gr >> 12; mix[2 * i] += l; mix[2 * i + 1] += r; u32 a = (u32)(l < 0 ? -l : l); if (a > pk) pk = a; }
    h->peak = pk; if (got < n && !h->loop) h->play = 0; }
  ulk(); }
static bchan *bh(u32 x) { return x > 0x400 && x < 0x400 + NBC && BC[x - 0x400].used ? &BC[x - 0x400] : 0; }
// a free channel; when none, a sample channel that has finished playing is taken back (its old handle then names the new channel)
static int bnew(void) { int k = 1; while (k < NBC && BC[k].used) k++; if (k < NBC) return k;
  for (k = 1; k < NBC; k++) if (BC[k].pcm && !BC[k].play) { lk(); memset(&BC[k], 0, sizeof BC[k]); ulk(); return k; } return 0; }
typedef struct { u8 *d; size_t n, p; } omem;
static void bfree(bchan *h) { lk(); if (h->m) openmpt_module_destroy(h->m); if (h->ov) { ov_clear(h->ov); free(h->ov); } if (h->data) { free(((omem *)h->data)->d); free(h->data); } memset(h, 0, sizeof *h); ulk(); }
static void bgain(bchan *h) { openmpt_module_set_render_param(h->m, OPENMPT_MODULE_RENDER_MASTERGAIN_MILLIBEL, h->gv >= 64 ? 0 : h->gv <= 0 ? -10000 : (int32_t)(2000 * log10f(h->gv / 64))); }
// c42 (12-24): a game's weak game_bass_async() = 1 (Chuzzle): BASS_MusicLoad hands the module to a thread of its own and returns at once
// (Chuzzle loads its MO3 twice at the start: ~2.5 s of sample decoding each on the Vita, on the game thread). The channel is silent until
// the module is there; play / pause / stop / volume / pan / flags / position calls meanwhile are kept and applied when it arrives; any
// other call on that channel waits for it (bwait). A module that cannot be read leaves the channel silent (before: MusicLoad failed)
int game_bass_async(void) __attribute__((weak));
#include <pthread.h>
#include <unistd.h>
typedef struct { int i; void *d; size_t n; char name[200]; openmpt_module *m; } bjob;
// one loader thread, one module at a time, and the modules go to their channels only once the queue is empty: nothing else calls
// libopenmpt while it loads one (the Vita's C++ runtime does not guard function statics between threads: two loads at once ended in
// recursive_init_error in Vita3K, c42 first build)
static pthread_mutex_t bq_mx = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t bq_cv = PTHREAD_COND_INITIALIZER; static bjob *bq_[16]; static int bq_n, bq_run;
static void *bload_run(void *u) { (void)u; bjob *done[16]; int nd = 0;
  for (;;) { pthread_mutex_lock(&bq_mx);
    if (!bq_n && nd) { lk(); for (int q = 0; q < nd; q++) { bjob *j = done[q]; bchan *h = &BC[j->i]; openmpt_module *m = j->m;
          if (m) { h->m = m; openmpt_module_set_repeat_count(m, h->loop ? -1 : 0); if (h->ppos_set) openmpt_module_set_position_order_row(m, (s32)(h->ppos & 0xffff), (s32)(h->ppos >> 16 & 0x7fff)); if (h->gv != 64) bgain(h); }
          h->ppos_set = 0; __sync_synchronize(); h->pend = 0; free(j); } ulk(); nd = 0; }
    while (!bq_n) pthread_cond_wait(&bq_cv, &bq_mx);
    bjob *j = bq_[0]; for (int q = 1; q < bq_n; q++) bq_[q - 1] = bq_[q]; bq_n--; pthread_mutex_unlock(&bq_mx);
    const u64 a = host_tick(); j->m = openmpt_module_create_from_memory2(j->d, j->n, 0, 0, 0, 0, 0, 0, 0); free(j->d);
    if (j->m) lg("[bass] music %s: %d orders, %.0f s (loaded on its own thread in %.0f ms)\n", j->name, openmpt_module_get_num_orders(j->m), openmpt_module_get_duration_seconds(j->m), (double)(host_tick() - a) / 1000.0); else lg("[bass] module %s not readable\n", j->name);
    done[nd++] = j; } return 0; }
static void bload_queue(bjob *j) { pthread_mutex_lock(&bq_mx);
  if (!bq_run) { pthread_t th; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 1u << 20); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); bq_run = !pthread_create(&th, &at, bload_run, 0); pthread_attr_destroy(&at); }
  if (!bq_run || bq_n == 16) { pthread_mutex_unlock(&bq_mx); j->m = openmpt_module_create_from_memory2(j->d, j->n, 0, 0, 0, 0, 0, 0, 0); free(j->d); lk(); bchan *h = &BC[j->i]; h->m = j->m; if (h->m) openmpt_module_set_repeat_count(h->m, h->loop ? -1 : 0); h->pend = 0; ulk(); free(j); return; } // (no thread: as before)
  bq_[bq_n++] = j; pthread_cond_signal(&bq_cv); pthread_mutex_unlock(&bq_mx); }
static void bwait(bchan *h) { if (!h || !h->pend) return; const u64 a = host_tick(); while (h->pend) usleep(1000); lg("[bass] waited %.0f ms for a module still loading\n", (double)(host_tick() - a) / 1000.0); }
// (name, stdcall argument count)
#define BASS_FN X(Init, 5) X(Free, 0) X(Start, 0) X(Stop, 0) X(Pause, 0) X(SetVolume, 1) X(GetVolume, 0) X(SetConfig, 2) X(GetConfig, 1) X(SetGlobalVolumes, 3) \
  X(GetGlobalVolumes, 3) X(GetInfo, 1) X(GetVersion, 0) X(ErrorGetCode, 0) X(Update, 0) X(GetCPU, 0) X(GetDevice, 0) X(SetDevice, 1) X(GetDeviceDescription, 1) \
  X(GetDSoundObject, 1) X(PluginLoad, 1) X(PluginFree, 1) X(MusicLoad, 6) X(MusicFree, 1) X(MusicGetAttribute, 2) X(MusicSetAttribute, 3) X(MusicGetOrders, 1) \
  X(MusicGetOrderPosition, 1) X(MusicGetName, 1) X(MusicGetLength, 2) X(MusicPlay, 1) X(MusicPlayEx, 4) X(MusicSetAmplify, 2) X(MusicSetPositionScaler, 2) \
  X(StreamCreateFile, 5) X(StreamFree, 1) X(StreamGetLength, 1) X(StreamPlay, 3) X(StreamCreate, 5) X(StreamCreateURL, 5) X(StreamCreateFileUser, 4) \
  X(SampleLoad, 6) X(SampleFree, 1) X(SampleGetInfo, 2) X(SampleSetInfo, 2) X(SampleGetChannel, 2) X(SampleStop, 1) X(SampleCreate, 5) X(SampleCreateDone, 0) X(SamplePlay, 1) \
  X(ChannelPlay, 2) X(ChannelStop, 1) X(ChannelPause, 1) X(ChannelResume, 1) X(ChannelIsActive, 1) X(ChannelSetAttributes, 4) X(ChannelGetAttributes, 4) \
  X(ChannelSlideAttributes, 5) X(ChannelIsSliding, 1) X(ChannelSetFlags, 2) X(ChannelSetPosition, 3) X(ChannelGetPosition, 1) X(ChannelGetLength, 1) \
  X(ChannelGetLevel, 1) X(ChannelGetData, 3) X(ChannelSetSync, 6) X(ChannelRemoveSync, 2) X(ChannelSetFX, 3) X(ChannelRemoveFX, 2) X(ChannelSetDSP, 4) \
  X(ChannelRemoveDSP, 2) X(ChannelPreBuf, 1) X(ChannelGetInfo, 2) X(ChannelBytes2Seconds, 3) X(ChannelSeconds2Bytes, 2) X(ChannelGetDevice, 1) \
  X(ChannelSetLink, 2) X(ChannelRemoveLink, 2) X(ChannelGetEAXMix, 2) X(ChannelSetEAXMix, 2) X(FXSetParameters, 2) X(FXGetParameters, 2) X(FXReset, 1) \
  X(Set3DFactors, 3) X(Get3DFactors, 3) X(Set3DPosition, 4) X(Get3DPosition, 4) X(Apply3D, 0) X(SetEAXParameters, 4) X(GetEAXParameters, 4) \
  X(ChannelSet3DAttributes, 7) X(ChannelGet3DAttributes, 7) X(ChannelSet3DPosition, 4) X(ChannelGet3DPosition, 4) X(RecordInit, 1) X(RecordFree, 0) X(RecordStart, 4)
#define X(n, a) B_##n,
enum { BASS_FN B_count };
#undef X
#define X(n, a) {"BASS_" #n, a},
static const struct { const char *n; int a; } BF[] = {BASS_FN};
#undef X
static void bass_call(cpu_t *c, u32 k);
#define X(n, a) void I_BASS_##n(cpu_t *c) { bass_call(c, B_##n); } // games that import bass.dll directly (Chuzzle)
BASS_FN
#undef X
static u32 bass_addr(const char *s) { for (u32 k = 0; k < B_count; k++) if (!strcmp(BF[k].n, s)) return 0xF2000000u + 4 * k; lg("[bass] unknown function %s\n", s); return 0; }
static u32 bass_version(void) { // MAKELONG(major, minor) from the game's own bass.dll (the format BASS used before 2.4)
  static u32 v; if (v) return v; v = 0x00030002; FILE *f = wopen("bass.dll", "rb"); if (!f) return v; static u8 d[256 * 1024]; size_t n = fread(d, 1, sizeof d, f); fclose(f);
  for (size_t i = 0; i + 16 < n; i += 4) if (d[i] == 0xbd && d[i + 1] == 4 && d[i + 2] == 0xef && d[i + 3] == 0xfe) { u32 ms; memcpy(&ms, d + i + 8, 4); v = (ms >> 16) | (ms & 0xffff) << 16; break; }
  lg("[bass] bass.dll version %u.%u\n", v & 0xffff, v >> 16); return v; }
static void *bload(u32 mem, u32 f, u32 off, u32 len, size_t *n) { // file or guest memory → malloc'd copy
  if (mem && !len) { // (length 0 = "all of it": BASS reads the size from the module; we take the size of the game's memory block)
    if (f >= 16 && M32(f - 8) == 0x706f70 && gsize(f) > off) len = gsize(f) - off; else { lg("[bass] module in memory of unknown size\n"); return 0; } }
  if (mem) { void *d = malloc(len ? len : 1); memcpy(d, G + f + off, len); *n = len; return d; }
  FILE *fp = wopen(STR(f), "rb"); if (!fp) { lg("[bass] no %s\n", STR(f)); return 0; } fseek(fp, 0, SEEK_END); size_t sz = (size_t)ftell(fp); if (off > sz) off = (u32)sz; sz -= off; if (len && len < sz) sz = len;
  fseek(fp, off, SEEK_SET); void *d = malloc(sz ? sz : 1); *n = fread(d, 1, sz, fp); fclose(fp); return d; }
static size_t om_read(void *p, size_t s, size_t k, void *u) { omem *m = u; size_t w = s * k; if (w > m->n - m->p) w = m->n - m->p; memcpy(p, m->d + m->p, w); m->p += w; return s ? w / s : 0; }
static int om_seek(void *u, ogg_int64_t o, int wh) { omem *m = u; s64 p = wh == 0 ? o : wh == 1 ? (s64)m->p + o : (s64)m->n + o; if (p < 0 || p > (s64)m->n) return -1; m->p = (size_t)p; return 0; }
static long om_tell(void *u) { return (long)((omem *)u)->p; }
typedef struct { s16 *pcm; u32 n, flags; } bsamp; enum { NBS = 512 }; static bsamp BS[NBS]; // samples: handles 0x10001..
// 16-bit stereo at 44100 from rate / channels (linear in between)
static s16 *bto44(const s16 *in, u32 frames, int ch, long rate, u32 *outn) { if (rate <= 0) rate = 44100; u64 on = (u64)frames * 44100 / (u64)rate; s16 *o = malloc((size_t)(on ? on : 1) * 4);
  for (u64 i = 0; i < on; i++) { double p = (double)i * rate / 44100.0; u32 a = (u32)p; double f = p - a; u32 b2 = a + 1 < frames ? a + 1 : a;
    for (int c2 = 0; c2 < 2; c2++) { int cc = ch == 1 ? 0 : c2; double v = in[(size_t)a * ch + cc] * (1 - f) + in[(size_t)b2 * ch + cc] * f; o[2 * i + c2] = (s16)v; } }
  *outn = (u32)on; return o; }
static s16 *bdecode(void *d, size_t n, u32 *frames) { u8 *b = d;
  if (n > 44 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4)) { size_t p = 12; int ch = 0, bits = 0; long rate = 0;
    while (p + 8 <= n) { u32 sz; memcpy(&sz, b + p + 4, 4); if (!memcmp(b + p, "fmt ", 4) && sz >= 16) { ch = b[p + 10] | b[p + 11] << 8; rate = (long)(b[p + 12] | b[p + 13] << 8 | b[p + 14] << 16 | (u32)b[p + 15] << 24); bits = b[p + 22]; }
      else if (!memcmp(b + p, "data", 4) && ch >= 1 && ch <= 2 && bits == 16) { if (sz > n - p - 8) sz = (u32)(n - p - 8); return bto44((const s16 *)(const void *)(b + p + 8), sz / (2u * (u32)ch), ch, rate, frames); }
      p += 8 + sz + (sz & 1); } return 0; }
  omem m = { b, n, 0 }; OggVorbis_File ov; ov_callbacks cb = {om_read, om_seek, 0, om_tell}; if (ov_open_callbacks(&m, &ov, 0, 0, cb)) return 0;
  vorbis_info *vi = ov_info(&ov, -1); int ch = vi && vi->channels == 1 ? 1 : 2; long rate = vi ? vi->rate : 44100; size_t cap = 1 << 16, have = 0; s16 *t = malloc(cap); int bs;
  for (;;) { if (cap - have < 8192) { cap *= 2; t = realloc(t, cap); } long r = ov_read(&ov, (char *)t + have, (int)(cap - have), 0, 2, 1, &bs); if (r <= 0) break; have += (size_t)r; }
  ov_clear(&ov); s16 *o = bto44(t, (u32)(have / (2 * (size_t)ch)), ch, rate, frames); free(t); return o; }
// syncs (2026-12-24, Counterfeit Cove; a game's weak game_bass_syncs() = 1): BASS_ChannelSetSync of type SLIDE (5) is kept per channel
// (4 at most) and fired when the channel's volume slide ends, as stdcall fn(sync, channel, 0, user), ONETIME (0x80000000) ones once.
// bass_syncs() runs on the game thread only (gf.c's event pump calls it every frame), never from the sound thread. mpine's music
// manager registers one per fade and switches its music state in it. Other sync types are logged once and never fired (as before)
int game_bass_syncs(void) __attribute__((weak));
void bass_syncs(cpu_t *c) { if (game_snd_syncs) { game_snd_syncs(c); return; } static int busy; if (busy || !game_bass_syncs || !game_bass_syncs()) return; busy = 1; u64 now = host_us();
  for (int k = 1; k < NBC; k++) { bchan *h = &BC[k]; if (!h->used || !h->sl_end || now < h->sl_end) continue; h->sl_end = 0;
    for (int q = 0; q < 4; q++) { u32 *y = h->sy[q]; if (!y[0] || (y[1] & 0xffff) != 5) continue; u32 id = y[0], fn = y[2], us = y[3]; if (y[1] & 0x80000000u) y[0] = 0;
      u32 save = c->esp; c->esp -= 20; M32(c->esp) = 0xdead0000; M32(c->esp + 4) = id; M32(c->esp + 8) = 0x400u + (u32)k; M32(c->esp + 12) = 0; M32(c->esp + 16) = us;
      { static int nf; if (nf++ < 3) lg("[bass] sync %x fired (channel %x, fn %x)\n", id, 0x400u + (u32)k, fn); }
      p_dyn(c, fn); c->esp = save; if (!BC[k].used) break; } }
  busy = 0; }
static void bass_call(cpu_t *c, u32 k) {
  if (k >= B_count) die(c, "BASS function %u", k);
  static u8 seen[B_count]; if (g_trace || !seen[k]) lg("[bass] %s (%x %x %x %x %x %x) from %x\n", BF[k].n, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), M32(c->esp)); seen[k] = 1;
  if (game_bass_call && game_bass_call(c, BF[k].n, BF[k].a)) return;
  int na = BF[k].a; bchan *h = 0; u32 a0 = ARG(0); berr_ = 0;
  if (k == B_Free) for (int i = 1; i < NBC; i++) bwait(&BC[i]);
  else if (k != B_MusicPlayEx && k != B_MusicPlay && k != B_ChannelPlay && k != B_MusicSetAttribute && k != B_MusicGetAttribute && k != B_ChannelSetAttributes && k != B_ChannelGetAttributes
    && k != B_ChannelStop && k != B_ChannelPause && k != B_ChannelResume && k != B_ChannelIsActive && k != B_ChannelSlideAttributes && k != B_ChannelIsSliding && k != B_ChannelSetFlags
    && k != B_ChannelSetPosition && k != B_ChannelGetLevel) bwait(bh(a0));
  switch (k) {
  case B_Init: host_sound(); RET(1, na);
  case B_Free: for (int i = 1; i < NBC; i++) if (BC[i].used) bfree(&BC[i]); RET(1, na);
  case B_Start: case B_Stop: case B_Pause: case B_Update: RET(1, na);
  case B_SetVolume: gvol_ = (float)a0 / 100; RET(1, na); case B_GetVolume: RET((u32)(gvol_ * 100 + .5f), na);
  case B_SetConfig: case B_GetConfig: { u32 o = a0; float *p = o == 4 ? &gsam_ : o == 5 ? &gstr_ : o == 6 ? &gmus_ : 0; u32 old = p ? (u32)(*p * 100 + .5f) : o == 3 ? (u32)maxvol_ : 0;
    if (k == B_SetConfig) { if (p) *p = (float)ARG(1) / 100; else if (o == 3 && ARG(1)) maxvol_ = (float)ARG(1); } RET(old, na); }
  case B_SetGlobalVolumes: if ((s32)a0 >= 0) gmus_ = (float)a0 / 100; if ((s32)ARG(1) >= 0) gsam_ = (float)ARG(1) / 100; if ((s32)ARG(2) >= 0) gstr_ = (float)ARG(2) / 100; RET(1, na);
  case B_GetGlobalVolumes: if (a0) M32(a0) = (u32)(gmus_ * 100); if (ARG(1)) M32(ARG(1)) = (u32)(gsam_ * 100); if (ARG(2)) M32(ARG(2)) = (u32)(gstr_ * 100); RET(1, na);
  case B_GetInfo: memset(G + a0, 0, 14 * 4); M32(a0 + 20) = 100; M32(a0 + 24) = 100000; M32(a0 + 36) = 9; M32(a0 + 48) = 2; RET(1, na);
  case B_GetVersion: RET(bass_version(), na); case B_ErrorGetCode: RET(berr_, na);
  case B_GetDevice: case B_SetDevice: RET(1, na);
  case B_PluginLoad: RET(0, na); // no plugins: MO3 and OGG are built in
  case B_MusicLoad: case B_StreamCreateFile: { // MusicLoad (mem, file, offset, length, flags, freq); StreamCreateFile (mem, file, offset, length, flags)
    size_t n; void *d = bload(a0, ARG(1), ARG(2), ARG(3), &n); u32 fl = ARG(4); if (!d) { berr_ = 2; RET(0, na); }
    int i = bnew(); if (!i) { free(d); berr_ = 1; RET(0, na); } bchan nb = {0}; nb.used = 1; nb.vol = 1; nb.gv = 64; nb.loop = (fl & 4) != 0;
    if (k == B_MusicLoad && game_bass_async && game_bass_async()) { bjob *j = malloc(sizeof *j);
      j->i = i; j->d = d; j->n = n; j->m = 0; snprintf(j->name, sizeof j->name, "%s", a0 ? "(memory)" : STR(ARG(1))); nb.pend = 1; lk(); BC[i] = nb; ulk(); bload_queue(j); RET(0x400 + (u32)i, na); }
    if (k == B_MusicLoad) { nb.m = openmpt_module_create_from_memory2(d, n, 0, 0, 0, 0, 0, 0, 0); free(d); if (!nb.m) { lg("[bass] module not readable\n"); berr_ = 41; RET(0, na); }
      openmpt_module_set_repeat_count(nb.m, nb.loop ? -1 : 0);
      lg("[bass] music %s: %d orders, %.0f s; host heap now %u KB\n", a0 ? "(memory)" : STR(ARG(1)), openmpt_module_get_num_orders(nb.m), openmpt_module_get_duration_seconds(nb.m), heap_kb()); }
    else { omem *m = malloc(sizeof *m); *m = (omem){d, n, 0}; nb.ov = malloc(sizeof(OggVorbis_File)); ov_callbacks cb = {om_read, om_seek, 0, om_tell};
      if (ov_open_callbacks(m, nb.ov, 0, 0, cb)) { free(nb.ov); free(d); free(m); lg("[bass] stream %s: not OGG\n", a0 ? "(memory)" : STR(ARG(1))); berr_ = 41; RET(0, na); }
      lg("[bass] stream %s; host heap now %u KB\n", a0 ? "(memory)" : STR(ARG(1)), heap_kb()); nb.data = m; }
    lk(); BC[i] = nb; ulk(); RET(0x400 + (u32)i, na); }
  case B_MusicFree: case B_StreamFree: if ((h = bh(a0))) bfree(h); RET(1, na);
  case B_MusicGetOrders: if (!(h = bh(a0)) || !h->m) { berr_ = 5; RET((u32)-1, na); } RET((u32)openmpt_module_get_num_orders(h->m), na);
  case B_MusicGetOrderPosition: case B_ChannelGetPosition: if (!(h = bh(a0))) { berr_ = 5; c->edx = (u32)-1; RET((u32)-1, na); } c->edx = 0;
    if (h->m) { lk(); u32 p = (u32)openmpt_module_get_current_order(h->m) | (u32)openmpt_module_get_current_row(h->m) << 16; ulk(); RET(p, na); }
    if (h->pcm) RET(h->pp * 4, na);
    { lk(); s64 p = ov_pcm_tell(h->ov) * 4; ulk(); c->edx = (u32)(p >> 32); RET((u32)p, na); }
  case B_ChannelGetLength: case B_StreamGetLength: if (!(h = bh(a0))) { berr_ = 5; c->edx = (u32)-1; RET((u32)-1, na); } c->edx = 0;
    if (h->m) RET((u32)openmpt_module_get_num_orders(h->m), na); if (h->pcm) RET(h->pn * 4, na); { s64 p = ov_pcm_total(h->ov, -1) * 4; c->edx = (u32)(p >> 32); RET((u32)p, na); }
  case B_MusicGetLength: if (!(h = bh(a0)) || !h->m) RET((u32)-1, na); RET(ARG(1) ? (u32)(openmpt_module_get_duration_seconds(h->m) * 176400) : (u32)openmpt_module_get_num_orders(h->m), na);
  case B_MusicGetAttribute: if (!(h = bh(a0))) RET((u32)-1, na); RET(ARG(1) == 5 ? (u32)h->gv : 0, na);
  case B_MusicSetAttribute: if (!(h = bh(a0))) RET(0, na); if (ARG(1) == 5 && (h->m || h->pend)) { lk(); h->gv = (float)ARG(2); if (h->m) bgain(h); ulk(); } RET(1, na);
  case B_ChannelPlay: case B_MusicPlay: case B_MusicPlayEx: case B_StreamPlay: { if (!(h = bh(a0))) { berr_ = 5; RET(0, na); } lk();
    int restart = k == B_ChannelPlay ? ARG(1) != 0 : k == B_StreamPlay ? ARG(1) != 0 : 1;
    if (k == B_MusicPlayEx) { h->loop = (ARG(2) & 4) != 0; if (h->m) { openmpt_module_set_repeat_count(h->m, h->loop ? -1 : 0); if ((s32)ARG(1) >= 0) openmpt_module_set_position_order_row(h->m, (s32)(ARG(1) & 0xffff), (s32)(ARG(1) >> 16)); } else if (h->pend && (s32)ARG(1) >= 0) { h->ppos = ARG(1); h->ppos_set = 1; } restart = 0; }
    if (k == B_StreamPlay) h->loop = (ARG(2) & 4) != 0;
    if (restart) { if (h->pcm) h->pp = 0; else if (h->m) openmpt_module_set_position_order_row(h->m, 0, 0); else if (h->pend) { h->ppos = 0; h->ppos_set = 1; } else if (h->ov) ov_raw_seek(h->ov, 0); }
    h->play = 1; h->paused = 0; ulk(); RET(1, na); }
  case B_ChannelStop: if ((h = bh(a0))) { h->play = 0; h->paused = 0; h->t1 = 0; } RET(h != 0, na);
  case B_ChannelPause: if ((h = bh(a0)) && h->play) h->paused = 1; RET(h != 0, na);
  case B_ChannelResume: if ((h = bh(a0)) && h->play) h->paused = 0; RET(h != 0, na);
  case B_ChannelIsActive: h = bh(a0); RET(!h || !h->play ? 0 : h->paused ? 3 : 1, na);
  case B_ChannelSetAttributes: if ((h = bh(a0))) { lk(); if ((s32)ARG(2) >= 0) { h->vol = (float)ARG(2) / maxvol_; h->t1 = 0; } if ((s32)ARG(3) >= -100 && (s32)ARG(3) <= 100) h->pan = (float)(s32)ARG(3) / 100; ulk(); } RET(h != 0, na);
  case B_ChannelGetAttributes: if (!(h = bh(a0))) RET(0, na); if (ARG(1)) M32(ARG(1)) = 44100; if (ARG(2)) M32(ARG(2)) = (u32)(h->vol * maxvol_ + .5f); if (ARG(3)) M32(ARG(3)) = (u32)(s32)(h->pan * 100); RET(1, na);
  case B_ChannelSlideAttributes: { s32 v = (s32)ARG(2); if ((h = bh(a0)) && v != -1) { lk(); h->v0 = h->vol; h->v1 = v < 0 ? 0 : (float)v / maxvol_; h->stop_at_end = v < -1; h->t0 = host_us(); h->t1 = h->t0 + (u64)ARG(4) * 1000 + 1; h->sl_end = h->t1; ulk(); } RET(h != 0, na); }
  case B_ChannelIsSliding: h = bh(a0); RET(h && h->t1 ? 1 : 0, na);
  case B_ChannelSetFlags: if ((h = bh(a0))) { lk(); h->loop = (ARG(1) & 4) != 0; if (h->m) openmpt_module_set_repeat_count(h->m, h->loop ? -1 : 0); ulk(); } RET(h != 0, na);
  case B_ChannelSetPosition: { u32 p = ARG(1); if ((h = bh(a0))) { lk(); if (h->m) openmpt_module_set_position_order_row(h->m, (s32)(p & 0xffff), (s32)(p >> 16 & 0x7fff)); else if (h->pend) { h->ppos = p; h->ppos_set = 1; } else if (h->pcm) h->pp = p / 4 < h->pn ? p / 4 : h->pn; else if (h->ov) ov_pcm_seek(h->ov, (s64)((u64)ARG(2) << 32 | p) / 4); ulk(); } RET(h != 0, na); }
  case B_ChannelGetLevel: h = bh(a0); if (!h || !h->play) RET(0, na); { u32 p = h->peak > 32768 ? 32768 : h->peak; RET(p | p << 16, na); }
  case B_ChannelGetData: if (ARG(1) && ARG(2) < 0x100000) memset(G + ARG(1), 0, ARG(2)); RET((ARG(2) & 0x80000000) ? 0 : ARG(2), na);
  case B_ChannelSetSync: if (game_bass_syncs && game_bass_syncs() && (h = bh(a0))) { u32 t = ARG(1); static u32 ns = 0x10000; int q = 0; while (q < 4 && h->sy[q][0]) q++;
      if ((t & 0xffff) != 5) { static u32 warned; if (!(warned & 1u << (t & 31))) lg("[bass] sync type %x not fired\n", t); warned |= 1u << (t & 31); }
      if (q < 4) { h->sy[q][0] = ++ns; h->sy[q][1] = t; h->sy[q][2] = ARG(4); h->sy[q][3] = ARG(5); RET(ns, na); } } // (fall through: a handle that does nothing, as before)
    /* fall through */
  case B_ChannelSetFX: case B_ChannelSetDSP: { static u32 nx = 0x100; RET(bh(a0) ? ++nx : 0, na); }
  case B_ChannelRemoveSync: if ((h = bh(a0))) for (int q = 0; q < 4; q++) if (h->sy[q][0] == ARG(1)) h->sy[q][0] = 0; RET(1, na);
  case B_ChannelRemoveFX: case B_ChannelRemoveDSP: case B_ChannelPreBuf: case B_FXSetParameters: RET(1, na);
  case B_ChannelGetInfo: { u32 p = ARG(1); memset(G + p, 0, 20); M32(p) = 44100; M32(p + 4) = 2; M32(p + 12) = (h = bh(a0)) && h->m ? 0x20000 : 0x10000; RET(1, na); }
  // samples (the hidden-object games' sound effects): SampleLoad (mem, file, offset, length, max, flags) decodes the whole OGG or
  // 16-bit WAV once, to 16-bit stereo at 44100; SampleGetChannel (sample, onlynew) gives a channel that plays it (not yet started)
  case B_SampleLoad: { size_t n; void *d = bload(a0, ARG(1), ARG(2), ARG(3), &n); if (!d) { berr_ = 2; RET(0, na); }
    int i = 1; while (i < NBS && BS[i].pcm) i++; if (i == NBS) { free(d); lg("[bass] too many samples\n"); berr_ = 1; RET(0, na); }
    u32 frames = 0; s16 *pcm = bdecode(d, n, &frames); free(d); if (!pcm) { lg("[bass] sample %s: not OGG or 16-bit WAV\n", a0 ? "(memory)" : STR(ARG(1))); berr_ = 41; RET(0, na); }
    BS[i] = (bsamp){ pcm, frames, ARG(5) }; RET(0x10000u + (u32)i, na); }
  case B_SampleGetChannel: case B_SamplePlay: { u32 si = a0 - 0x10000u; if (si == 0 || si >= NBS || !BS[si].pcm) { berr_ = 5; RET(0, na); }
    int i = bnew(); if (!i) { berr_ = 1; RET(0, na); } bchan nb = {0}; nb.used = 1; nb.vol = 1; nb.gv = 64; nb.pcm = BS[si].pcm; nb.pn = BS[si].n; nb.smp = (int)si; nb.loop = (BS[si].flags & 4) != 0;
    nb.play = k == B_SamplePlay; lk(); BC[i] = nb; ulk(); RET(0x400 + (u32)i, na); }
  case B_SampleStop: case B_SampleFree: { u32 si = a0 - 0x10000u; if (si == 0 || si >= NBS || !BS[si].pcm) RET(0, na);
    lk(); for (int i = 1; i < NBC; i++) if (BC[i].used && BC[i].pcm && BC[i].smp == (int)si) { if (k == B_SampleFree) memset(&BC[i], 0, sizeof BC[i]); else BC[i].play = 0; } ulk();
    if (k == B_SampleFree) { free(BS[si].pcm); BS[si].pcm = 0; } RET(1, na); }
  }
  static u8 warned[B_count]; if (!warned[k]) { warned[k] = 1; lg("[bass] %s: not implemented, returns 0\n", BF[k].n); } berr_ = 37; c->edx = 0; RET(0, na);
}
