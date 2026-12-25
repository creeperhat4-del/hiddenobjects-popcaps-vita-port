// native/mpine/winw.c: the Windows functions Mystery P.I. - Counterfeit Cove imports that pop86's Windows layer does not have
// (2026-12-24, ~/Documents/popcaps2-vita/GAMES.md). Mostly the wide-character (W) versions of functions the layer has as A: the
// strings are converted to ASCII in guest memory and the A version is called with the same stack. Kept here, not in the
// shared win_*.h, so the other games' builds stay unchanged; they can move to the shared layer once another game needs them.
#include "../common.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <lzma.h>

u32 galloc(u32 n); void gfree(u32 a);
#define ARG(i) M32(c->esp + 4 + 4 * (i))
#define RET(v, n) do { c->eax = (u32)(v); c->esp += 4 + 4 * (n); return; } while (0)
#define STR(a) ((char *)(G + (a)))
#define IMP(name) void I_##name(cpu_t *c)
void I_FindFirstFileA(cpu_t *c); void I_FindNextFileA(cpu_t *c); void I_CreateDirectoryA(cpu_t *c); void I_DeleteFileA(cpu_t *c);
void I_SetCurrentDirectoryA(cpu_t *c); void I_GetCurrentDirectoryA(cpu_t *c); void I_FindResourceA(cpu_t *c);

// a wide string in guest memory as a new ASCII copy (galloc; the caller frees it); characters over 127 become '?'
static u32 w2a(u32 w) { if (!w) return 0; u32 n = 0; while (M16(w + 2 * n)) n++; u32 a = galloc(n + 1);
  for (u32 i = 0; i < n; i++) { u16 ch = M16(w + 2 * i); M8(a + i) = (u8)(ch < 128 ? ch : '?'); } M8(a + n) = 0; return a; }
// ASCII (n bytes at most, with its 0) into a wide buffer of cap characters; returns the length without the 0
static u32 a2w(const char *s, u32 w, u32 cap) { u32 i = 0; for (; s[i] && i + 1 < cap; i++) M16(w + 2 * i) = (u8)s[i]; if (cap) M16(w + 2 * i) = 0; return i; }
static void lgw(const char *what, u32 w) { char b[300]; u32 i = 0; for (; w && i < 299 && M16(w + 2 * i); i++) b[i] = (char)M16(w + 2 * i); b[i] = 0; fprintf(stderr, "[mpine] %s %s\n", what, b); }

// one-string functions: the string argument replaced by its ASCII copy, then the A version
#define W1(name, argi) IMP(name##W) { u32 a = w2a(ARG(argi)); M32(c->esp + 4 + 4 * (argi)) = a; I_##name##A(c); gfree(a); }
W1(CreateDirectory, 0) W1(DeleteFile, 0) W1(SetCurrentDirectory, 0)

// WIN32_FIND_DATA: A has cFileName[260] at +44 and cAlternateFileName[14] at +304 (320 bytes); W the same as WCHAR (592 bytes)
static void fd_widen(u32 a, u32 w) { memcpy(G + w, G + a, 44); a2w(STR(a + 44), w + 44, 260); a2w(STR(a + 304), w + 44 + 520, 14); }
IMP(FindFirstFileW) { const u32 name = ARG(0), out = ARG(1), a = w2a(name), fd = galloc(320); memset(G + fd, 0, 320); M32(c->esp + 4) = a; M32(c->esp + 8) = fd;
  I_FindFirstFileA(c); if (c->eax != 0xffffffffu) fd_widen(fd, out); gfree(a); gfree(fd); }
IMP(FindNextFileW) { const u32 out = ARG(1), fd = galloc(320); memset(G + fd, 0, 320); M32(c->esp + 8) = fd; I_FindNextFileA(c); if (c->eax) fd_widen(fd, out); gfree(fd); }
IMP(GetCurrentDirectoryW) { const u32 n = ARG(0), out = ARG(1), t = galloc(320); M32(c->esp + 4) = 320; M32(c->esp + 8) = t; I_GetCurrentDirectoryA(c);
  const u32 l = (u32)strlen(STR(t)); if (out && n > l) { a2w(STR(t), out, n); c->eax = l; } else c->eax = l + 1; gfree(t); }
IMP(GetModuleHandleW) { if (ARG(0)) lgw("GetModuleHandleW", ARG(0)); RET(!ARG(0) ? pop_base : 0x70000000u, 1); }
// FindResourceW(module, name, type): numeric ids as the A version; resources by name are not supported (logged)
u32 resdll_find(u32 module, u32 wname, u32 wtype) __attribute__((weak));   // native/aa1/resdll.c (the oldest games' Resource.dll)
IMP(FindResourceW) { if (resdll_find) { u32 h = resdll_find(ARG(0), ARG(1), ARG(2)); if (h) RET(h, 3); } if (ARG(1) >= 0x10000 || ARG(2) >= 0x10000) { lgw("FindResourceW by name:", ARG(1) >= 0x10000 ? ARG(1) : ARG(2)); RET(0, 3); } I_FindResourceA(c); }
// FormatMessageW(flags, source, id, lang, buffer, size, args): "error <id>" (flag 0x100: allocated, freed by the game with LocalFree)
IMP(FormatMessageW) { char t[32]; snprintf(t, sizeof t, "error %u", ARG(2)); fprintf(stderr, "[mpine] FormatMessageW %s (flags %x) from %08x; frames", t, ARG(0), M32(c->esp)); for (u32 f = c->ebp, i = 0; f && i < 8; f = M32(f), i++) fprintf(stderr, " %08x", M32(f + 4)); fprintf(stderr, "\n"); u32 n = (u32)strlen(t);
  if (ARG(0) & 0x100) { u32 b = galloc(2 * n + 2); a2w(t, b, n + 1); M32(ARG(4)) = b; RET(n, 7); }
  if (!ARG(4) || !ARG(5)) RET(0, 7); RET(a2w(t, ARG(4), ARG(5)), 7); }
// PathCompactPathExW(out, path, max chars, flags): the path as it is, cut to fit
IMP(PathCompactPathExW) { const u32 o = ARG(0), s = ARG(1), n = ARG(2); u32 i = 0; for (; n && i + 1 < n && M16(s + 2 * i); i++) M16(o + 2 * i) = M16(s + 2 * i); if (n) M16(o + 2 * i) = 0; RET(1, 4); }
// version information: the program's own VS_VERSION_INFO resource (type 16, id 1), whatever file is asked for; VerQueryValueW
// knows "\\" (the VS_FIXEDFILEINFO) only
static u32 ver_res(cpu_t *c, u32 *size) { u32 s = c->esp; c->esp -= 16; M32(c->esp) = 0; M32(c->esp + 4) = 0; M32(c->esp + 8) = 1; M32(c->esp + 12) = 16;
  I_FindResourceA(c); c->esp = s; u32 h = c->eax; if (!h) return 0; *size = M32(h + 4); return pop_base + M32(h); }
IMP(GetFileVersionInfoSizeW) { u32 n = 0; u32 d = ver_res(c, &n); if (ARG(1)) M32(ARG(1)) = 0; RET(d ? n : 0, 2); }
IMP(GetFileVersionInfoW) { u32 n = 0, d = ver_res(c, &n); if (!d) RET(0, 4); memcpy(G + ARG(3), G + d, n < ARG(2) ? n : ARG(2)); RET(1, 4); }
IMP(VerQueryValueW) { const u32 b = ARG(0), sub = ARG(1); if (M16(sub) == '\\' && !M16(sub + 2)) { u32 n = M16(b); for (u32 i = 0; i + 52 <= n; i += 4) if (M32(b + i) == 0xfeef04bdu) {
      M32(ARG(2)) = b + i; if (ARG(3)) M32(ARG(3)) = 52; RET(1, 4); } } lgw("VerQueryValueW: not found:", sub); RET(0, 4); }
IMP(InitializeCriticalSectionAndSpinCount) { RET(1, 2); }
IMP(SetEnvironmentVariableW) { RET(1, 2); }
IMP(DebugBreak) { fprintf(stderr, "[mpine] DebugBreak from %08x\n", M32(c->esp)); RET(0, 0); }
// SHGetFolderPathW(hwnd, csidl, token, flags, path): every folder is C:\data (pop86 maps it into the save folder for writing)
IMP(SHGetFolderPathW) { fprintf(stderr, "[mpine] SHGetFolderPathW csidl %#x\n", ARG(1)); a2w("C:\\data", ARG(4), 260); RET(0, 5); }

// wsprintfW(buf, format, ...) (cdecl): %s %S %c %d %i %u %x %X %ld %lu %lx, with flags, width and precision
IMP(wsprintfW) { const u32 out = ARG(0), f = ARG(1); u32 ai = 2, k = 0; char spec[32], tmp[512];
  for (u32 i = 0; M16(f + 2 * i) && k < 1023; i++) { u16 ch = M16(f + 2 * i);
    if (ch != '%') { M16(out + 2 * k++) = ch; continue; }
    u32 j = 0; spec[j++] = '%'; i++;
    while (M16(f + 2 * i) && strchr("-+ #0123456789.l", (char)M16(f + 2 * i)) && j < 28) { if ((char)M16(f + 2 * i) != 'l') spec[j++] = (char)M16(f + 2 * i); i++; }
    const char t = (char)M16(f + 2 * i);
    if (t == '%') { M16(out + 2 * k++) = '%'; continue; }
    if (t == 's' || t == 'S') { u32 p = ARG(ai++); spec[j++] = 's'; spec[j] = 0; char s[300]; u32 n = 0;
      if (t == 's') for (; p && n < 299 && M16(p + 2 * n); n++) s[n] = (char)M16(p + 2 * n); else for (; p && n < 299 && M8(p + n); n++) s[n] = (char)M8(p + n);
      s[n] = 0; snprintf(tmp, sizeof tmp, spec, s); }
    else if (t == 'c') { spec[j++] = 'c'; spec[j] = 0; snprintf(tmp, sizeof tmp, spec, (int)ARG(ai++)); }
    else if (t == 'd' || t == 'i') { spec[j++] = 'd'; spec[j] = 0; snprintf(tmp, sizeof tmp, spec, (int)ARG(ai++)); }
    else if (t == 'u' || t == 'x' || t == 'X') { spec[j++] = t; spec[j] = 0; snprintf(tmp, sizeof tmp, spec, (unsigned)ARG(ai++)); }
    else { fprintf(stderr, "[mpine] wsprintfW: %%%c not supported\n", t); tmp[0] = 0; }
    for (char *q = tmp; *q && k < 1023; q++) M16(out + 2 * k++) = (u8)*q; }
  M16(out + 2 * k) = 0; RET(k, 0); }

// LZMA.dll LzmaUncompress (stdcall, 6 arguments; LZMA SDK LzmaLib.h): dest, &destLen, src, &srcLen, props, propsSize. 0 = SZ_OK,
// 1 = SZ_ERROR_DATA, 4 = SZ_ERROR_UNSUPPORTED, 6 = SZ_ERROR_INPUT_EOF. Decoded with liblzma's raw LZMA1 decoder.
int gf_lz_defer(u8 *dst, u32 full, const u8 *src, u32 n, const u8 *props, u32 np) __attribute__((weak)); // native/mpine/gf.c
IMP(LzmaUncompress) { const u32 dst = ARG(0), pdl = ARG(1), src = ARG(2), psl = ARG(3), props = ARG(4), np = ARG(5);
  if (gf_lz_defer && gf_lz_defer(G + dst, M32(pdl), G + src, M32(psl), G + props, np)) RET(0, 6); // (a picture being loaded: gf.c)
  lzma_filter flt[2] = { { LZMA_FILTER_LZMA1, NULL }, { LZMA_VLI_UNKNOWN, NULL } };
  if (lzma_properties_decode(&flt[0], NULL, G + props, np) != LZMA_OK) RET(4, 6);
  lzma_stream s = LZMA_STREAM_INIT; if (lzma_raw_decoder(&s, flt) != LZMA_OK) { free(flt[0].options); RET(4, 6); }
  s.next_in = G + src; s.avail_in = M32(psl); s.next_out = G + dst; s.avail_out = M32(pdl);
  lzma_ret r = lzma_code(&s, LZMA_FINISH); const u32 out = (u32)s.total_out, in = (u32)s.total_in; lzma_end(&s); free(flt[0].options);
  M32(pdl) = out; M32(psl) = in;
  RET(r == LZMA_STREAM_END || r == LZMA_OK || (r == LZMA_BUF_ERROR && s.avail_out == 0) ? 0 : r == LZMA_BUF_ERROR ? 6 : 1, 6); }

// needed by other games of the series (CATALOGUE.md); mpine does not import them
IMP(ShellExecuteW) { lgw("ShellExecuteW", ARG(2)); RET(33, 6); }
IMP(CreateMutexW) { RET(0x710, 3); }
IMP(ReleaseMutex) { RET(1, 1); }
// zlib1.dll uncompress(dest, &destLen, src, srcLen): cdecl (zlib1.dll is built without ZLIB_WINAPI); Z_OK 0, Z_MEM_ERROR -4,
// Z_BUF_ERROR -5, Z_DATA_ERROR -3, as zlib's own
#include <zlib.h>
IMP(uncompress) { uLongf dl = M32(ARG(1)); int r = uncompress(G + ARG(0), &dl, G + ARG(2), ARG(3)); M32(ARG(1)) = (u32)dl; c->eax = (u32)r; c->esp += 4; }
