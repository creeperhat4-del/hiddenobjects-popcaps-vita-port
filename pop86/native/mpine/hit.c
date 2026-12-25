// native/mpine/hit.c: Counterfeit Cove's hidden-object hit test (0x45ba40: the pixel under the cursor in an object's mask texture,
// [obj+0x6c]) reads the pixels at +0x4c without LockTexture. gf.c keeps pixels outside guest memory (+0x4c is 0 until a lock), so
// the pixel address add (0x45ba96, after the bounds check) pins the texture first: only masks actually under a click get pinned.
#include "../common.h"
void gf_pin(u32 T);
void H_hit_px(cpu_t *c) { gf_pin(c->ecx); c->eax += M32(c->ecx + 0x4c); } // add eax,[ecx+0x4c] (flags unused: xor ebx,ebx follows)
