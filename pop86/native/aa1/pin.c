// native/aa1/pin.c (shared by aa1, eri, mpi, mpla: symlinks): the older hidden-object engine reads gf texture pixels (+0x4c)
// directly, without LockTexture. native/mpine/gf.c keeps pixels outside guest memory (+0x4c is 0 until Lock), so these hooks pin the
// texture first: gf_pin(T) decodes it into guest memory and keeps +0x4c valid from then on. Each hook replaces the instruction(s)
// that load the texture pointer with the same loads plus the pin. Sites (hooks/<game>.txt; found by pitch +0x38 and pixels +0x4c read
// from one register; notes ~/Documents/popcaps2-vita/CATALOGUE.md):
//  font load, the glyph-column alpha scan: ecx = [[eax+0x78]+0x6c] (aa1, eri, mpla), [[eax+0x94]+0x88] (mpi)
//  image crops (jigsaw tiles and the like): eax = [eax+0x6c], then a sub-surface from [eax+0x4c]
//  hit tests (getpixel under the cursor): see H_pin_addpx at the end
#include "../common.h"
#include <stdio.h>
void gf_pin(u32 T) __attribute__((weak));   // native/mpine/gf.c
static void pin(u32 T) { static int warned; if (!T) return; if (gf_pin) gf_pin(T); else if (!warned++) fprintf(stderr, "[pin] gf_pin missing: pixels at +0x4c may be 0\n"); }
void H_pin_font(cpu_t *c) { c->ecx = M32(M32(c->eax + 0x78) + 0x6c); pin(c->ecx); }       // mov ecx,[eax+0x78]; mov ecx,[ecx+0x6c]
void H_pin_font_mpi(cpu_t *c) { c->ecx = M32(M32(c->eax + 0x94) + 0x88); pin(c->ecx); }   // mov ecx,[eax+0x94]; mov ecx,[ecx+0x88]
void H_pin_eax(cpu_t *c) { c->eax = M32(c->eax + 0x6c); pin(c->eax); }                     // mov eax,[eax+0x6c]
// hit test, the pixel under the cursor (getpixel: bounds on +0x2c/+0x30, then bpp +8 and pitch +0x38): "add eax,[ecx+0x4c]"
// (aa1 49af41, eri 4ce481, mpi 454204, mpla 464fa1; mpine 45ba96 has its own hit.c). Flags: the next instruction is "xor ebx,ebx".
void H_pin_addpx(cpu_t *c) { pin(c->ecx); c->eax += M32(c->ecx + 0x4c); }
// mpveg (as mpi, the texture is at +0x88 of the image): "mov eax,[eax+0x88]" before an image crop
void H_pin_eax88(cpu_t *c) { c->eax = M32(c->eax + 0x88); pin(c->eax); }
