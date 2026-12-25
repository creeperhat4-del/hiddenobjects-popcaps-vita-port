// padq.h: every button press since the last read, not only what is held now (host_vita.c, the hidden object games). A slow picture means few reads,
// and a tap between two of them was lost (eri on the Vita, 2026-12-24). At most one press and one release of a button per picture: several taps in
// one slow picture count as one, so nothing piles up and lands on the next screen. No Vita calls here: checked on the PC with made-up samples.
#ifndef PADQ_H
#define PADQ_H
typedef struct { unsigned long long t; u32 b; } pq_sample;
static struct { unsigned long long t; u32 raw, fed, owed, pressed, released; int frame, begun, kb, wait; } pq;
// s: the samples in any order (n > 0); keyboard: the on-screen keyboard is open; frame: the picture's number; busy: buttons whose last press the
// game has not finished; in(held): pad_input. Returns 1 while the controller belongs to the keyboard (the caller leaves the stick alone too)
static int pq_read(pq_sample *s, int n, int keyboard, int frame, u32 busy, void (*in)(u32)) {
  for (int i = 1; i < n; i++) { pq_sample k = s[i]; int j = i; for (; j > 0 && s[j - 1].t > k.t; j--) s[j] = s[j - 1]; s[j] = k; }
  const pq_sample now = s[n - 1]; if (frame != pq.frame) { pq.frame = frame; pq.pressed = pq.released = 0; }
  if (keyboard || pq.kb) { if (!pq.kb && pq.fed) { pq.released |= pq.fed; pq.fed = 0; in(0); } pq.kb = keyboard; pq.wait = 1; pq.owed = 0; } // (also the first read after it closed: those samples may be typing)
  if (pq.wait) { pq.t = now.t; pq.raw = now.b; pq.begun = 1; if (keyboard || now.b) return 1; pq.wait = 0; return 0; }
  u32 up = 0; if (!pq.begun) { pq.begun = 1; pq.owed = now.b; pq.raw = now.b; pq.t = now.t; }
  for (int i = 0; i < n; i++) if (s[i].t > pq.t) { pq.owed |= s[i].b & ~pq.raw; up |= pq.raw & ~s[i].b; pq.raw = s[i].b; pq.t = s[i].t; }
  const u32 r = pq.fed & (up | ~pq.raw); if (r) { pq.fed &= ~r; pq.released |= r; in(pq.fed); }
  const u32 p = pq.owed & ~pq.fed & ~pq.released & ~pq.pressed & ~busy; if (p) { pq.fed |= p; pq.pressed |= p; pq.owed &= ~p; in(pq.fed); }
  const u32 q = p & ~pq.raw; if (q) { pq.fed &= ~q; pq.released |= q; in(pq.fed); }
  return 0; }
#endif
