// Differential self-tests for the bitmap-font helpers (src/game/bitmap_font.cpp).
// See src/core/selftest.h. I82 chunk 1 (session 404).
//
// The font table at 0x005b41b8 is RUNTIME data (filled by Font_InitAllFonts at
// game init), so each case seeds it first: every dword 0x005b3bb8..0x005b5fdf
// (the slots reachable by a MOVSX'd glyph index from all five records, i.e.
// rec+0x08-0x600 .. rec4+0x608) gets a bounded random value, then the per-test
// surface globals are pinned. Values are drawn from the shared random stream,
// so both sides seed identically; the whole .data is compared after each side.
//
// Widths are seeded 0..100, and Count/Extract get maxWidth >= 500: a first
// char that already exceeds maxWidth makes WrapLineToWidth return 0 (it would
// truncate str[0] and CountWrappedLines would loop forever - a real original
// hang, reproduced faithfully in the rebuild, but not something a test may
// trigger).  WrapLineToWidth is called directly with any maxWidth, where the
// 0 return is fine.
#include "../core/selftest.h"
#include "../game/bitmap_font.h"
#include "../data/globals.h"

#define BF_TABLE      ((uint8_t *)(uintptr_t)0x005b41b8u)
#define BF_GLYPHMIN   ((uint8_t *)(uintptr_t)0x005b3bb8u) // rec0 + 0x08 - 128*12
#define BF_GLYPHMAX   (0x005b41b8u + 5u * 0x608u)         // end of rec4's glyphs

static void bf_seed_fonts(re_st_ctx &st, int32_t widthMax) {
    for (uintptr_t a = (uintptr_t)BF_GLYPHMIN; a < BF_GLYPHMAX; a += 4) {
        *(int32_t *)(uintptr_t)a = (int32_t)st.range(0, (uint32_t)widthMax);
    }
}

// ---------------------------------------------------------------------------
// 0x00471700 CBitmapFont_DrawString8Bit: draws into the locked back buffer.
// The body sets up the whole surface state it reads (bitmap pointers, pitch,
// row table, back-buffer base), and the clip box is kept small (<=16 px) so
// drawW/drawH are bounded regardless of the seeded glyph widths, with the
// atlas/back-buffer sized so no access can fault.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00471700, "CBitmapFont_DrawString8Bit", 250) {
    enum { kAtlasRows = 256, kPitch = 512, kRows = 200 };
    bf_seed_fonts(st, 40);                       // srcX/srcY/width/height <= 40
    uint8_t *atlas = (uint8_t *)st.buf(0, kAtlasRows * 640);
    st.fill(atlas, kAtlasRows * 640);
    uint8_t *back = (uint8_t *)st.buf(1, kPitch * kRows);
    int32_t *rowTab = (int32_t *)st.buf(2, kRows * 4);
    for (int32_t r = 0; r < kRows; ++r) rowTab[r] = r * kPitch;
    for (int32_t f = 0; f < 5; ++f) *(int32_t *)(BF_TABLE + (uintptr_t)f * 0x608 + 0x04) = (int32_t)(uintptr_t)atlas;
    g_FrameWidth_5b3f90 = kPitch;     // g_SurfacePitch
    g_RowStartTable_5b9a38 = rowTab;   // g_RowStartTable
    g_BackBufferBits = (uint32_t)(uintptr_t)back; // g_BackBufferBits

    char *str = (char *)st.buf(3, 34);
    int32_t len = (int32_t)st.range(1, 32);
    for (int32_t i = 0; i < len; ++i) str[i] = (char)(int32_t)st.range(1, 255); // never 0
    str[len] = '\0';
    RECT *clip = (RECT *)st.buf(4, sizeof(RECT));
    clip->left   = (LONG)st.range(0, 300);
    clip->top    = (LONG)st.range(0, 100);
    clip->right  = clip->left  + (LONG)st.range(1, 16);
    clip->bottom = clip->top   + (LONG)st.range(1, 16);

    st.call<void(__attribute__((fastcall)) *)(int32_t, uint8_t, int32_t, int32_t, const char *, const RECT *)>(
        (int32_t)st.range(0, 4), (uint8_t)st.range(1, 255),
        (int32_t)st.range(0, 300), (int32_t)st.range(0, 150), str, clip);
}

// ---------------------------------------------------------------------------
// 0x00471e10 CBitmapFont_MeasureStringWidth - pure, only reads the font table.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00471e10, "CBitmapFont_MeasureStringWidth", 250) {
    bf_seed_fonts(st, 100);
    char *str = (char *)st.buf(0, 48);
    int32_t len = (int32_t)st.range(0, 40);
    for (int32_t i = 0; i < len; ++i) str[i] = (char)(int32_t)st.range(1, 255);
    str[len] = '\0';
    st.ret(st.call<int32_t(__attribute__((fastcall)) *)(int32_t, const char *)>(
        (int32_t)st.range(0, 4), str));
}

// ---------------------------------------------------------------------------
// 0x00471ea0 CBitmapFont_WrapLineToWidth - truncates str in place (buffer is
// compared by the runner). Any maxWidth; the i=0 truncation (return 0) is a
// valid result the original also produces.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00471ea0, "CBitmapFont_WrapLineToWidth", 250) {
    bf_seed_fonts(st, 100);
    char *str = (char *)st.buf(0, 48);
    int32_t len = (int32_t)st.range(0, 40);
    for (int32_t i = 0; i < len; ++i) str[i] = (char)(int32_t)st.range(1, 255);
    str[len] = '\0';
    st.ret(st.call<int32_t(__attribute__((fastcall)) *)(int32_t, int32_t, char *)>(
        (int32_t)st.range(0, 4), (int32_t)st.range(0, 4000), str));
}

// ---------------------------------------------------------------------------
// 0x00471fa0 CBitmapFont_CountWrappedLines - loops over WrapLineToWidth;
// maxWidth >= 500 with widths <= 100 keeps every step >= 1 (see header note).
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00471fa0, "CBitmapFont_CountWrappedLines", 250) {
    bf_seed_fonts(st, 100);
    char *str = (char *)st.buf(0, 48);
    int32_t len = (int32_t)st.range(0, 40);
    // alphabet: printable 0x20..0x7e plus tab and newline ONLY: a segment-start
    // control char (0x01..0x08, 0x0b..0x1f) makes WrapLineToWidth reuse the
    // primed pointer-as-width and return 0 -> CountWrappedLines advances 0
    // forever (real original hang, faithfully rebuilt but not a testable input).
    for (int32_t i = 0; i < len; ++i) {
        int32_t r = (int32_t)st.range(0, 96);            // 0x20..0x7e, tab, newline
        str[i] = (char)(r < 95 ? 0x20 + r : (r == 95 ? 0x09 : 0x0a));
    }
    str[len] = '\0';
    st.ret(st.call<int32_t(__attribute__((fastcall)) *)(int32_t, int32_t, const char *)>(
        (int32_t)st.range(0, 4), (int32_t)st.range(500, 4000), str));
}

// ---------------------------------------------------------------------------
// 0x00472050 CBitmapFont_ExtractWrappedLineByIndex - same loop + strcpy to
// outBuf (st.buf slot 1, 64 bytes >= any wrapped line + NUL). Empty str makes
// both sides copy the UNINITIALISED local buffer; the exception/ .data rules
// make that comparable but noisy, so len >= 1 here; the empty case is covered
// by CountWrappedLines with len == 0.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00472050, "CBitmapFont_ExtractWrappedLineByIndex", 250) {
    bf_seed_fonts(st, 100);
    char *str = (char *)st.buf(0, 48);
    int32_t len = (int32_t)st.range(1, 40);
    for (int32_t i = 0; i < len; ++i) {                       // same no-hang alphabet as Count
        int32_t r = (int32_t)st.range(0, 96);                 // 0x20..0x7e, tab, newline
        str[i] = (char)(r < 95 ? 0x20 + r : (r == 95 ? 0x09 : 0x0a));
    }
    str[len] = '\0';
    char *out = (char *)st.buf(1, 64);
    st.call<void(__attribute__((fastcall)) *)(int32_t, int32_t, const char *, char *, int32_t)>(
        (int32_t)st.range(0, 4), (int32_t)st.range(500, 4000), str, out,
        (int32_t)st.range(0, 8));
}

// ---------------------------------------------------------------------------
// 0x00472110 CBitmapFont_HitTestCharIndexAtX - pure.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x00472110, "CBitmapFont_HitTestCharIndexAtX", 250) {
    bf_seed_fonts(st, 100);
    char *str = (char *)st.buf(0, 48);
    int32_t len = (int32_t)st.range(0, 40);
    for (int32_t i = 0; i < len; ++i) str[i] = (char)(int32_t)st.range(1, 255);
    str[len] = '\0';
    st.ret(st.call<int32_t(__attribute__((fastcall)) *)(int32_t, const char *, int32_t)>(
        (int32_t)st.range(0, 4), str, (int32_t)st.range(0, 6000) - 500));
}

// ---------------------------------------------------------------------------
// 143-R1 (2026-11-28): the 16-bit DrawString and the opaque string pair
// (string slot [0x005b3a3c]). The opaque pair calls the V-line slot [0x005b3898]
// and the H-line slot [0x005b3a40]; both slots hold recorders here that log every
// argument, so a wrong stack order (the mission-start crash: clip and height were
// swapped, 00471b7e-88 / 00471d8c-96) is a mismatch. 16-bit frames are 2 bytes/px.
// ---------------------------------------------------------------------------
static uint32_t *s_bf_log;
static int32_t s_bf_n;
static void bf_log5(uint32_t tag, int32_t a, int32_t b, uint32_t c, uint32_t d, uint32_t e) {
    if (s_bf_n >= 160) return;
    uint32_t *p = s_bf_log + s_bf_n * 6;
    p[0] = tag; p[1] = (uint32_t)a; p[2] = (uint32_t)b; p[3] = c; p[4] = d; p[5] = e;
    ++s_bf_n;
}
// fastcall(ECX, EDX) + 3 stack dwords, callee pops 0xc (the slot functions' RET 0xc).
static void __attribute__((fastcall)) bf_vline(int32_t x, int32_t y, uint32_t s1, uint32_t s2, uint32_t s3) {
    bf_log5(0x56u, x, y, s1, s2, s3);
}
static void __attribute__((fastcall)) bf_hline(int32_t x, int32_t len, uint32_t s1, uint32_t s2, uint32_t s3) {
    bf_log5(0x48u, x, len, s1, s2, s3);
}

static RECT *bf_draw_setup(re_st_ctx &st, char **pstr) {
    enum { kAtlasRows = 256, kPitch = 512, kRows = 200 };
    bf_seed_fonts(st, 40);
    uint8_t *atlas = (uint8_t *)st.buf(0, kAtlasRows * 640);
    st.fill(atlas, kAtlasRows * 640);
    uint8_t *back = (uint8_t *)st.buf(1, kPitch * kRows * 2);
    int32_t *rowTab = (int32_t *)st.buf(2, kRows * 4);
    for (int32_t r = 0; r < kRows; ++r) rowTab[r] = r * kPitch;
    for (int32_t f = 0; f < 5; ++f) *(int32_t *)(BF_TABLE + (uintptr_t)f * 0x608 + 0x04) = (int32_t)(uintptr_t)atlas;
    g_FrameWidth_5b3f90 = kPitch;
    g_RowStartTable_5b9a38 = rowTab;
    g_BackBufferBits = (uint32_t)(uintptr_t)back;
    char *str = (char *)st.buf(3, 34);
    int32_t len = (int32_t)st.range(1, 32);
    for (int32_t i = 0; i < len; ++i)            // a quarter spaces (the H-line arm)
        str[i] = st.range(0, 3) == 0 ? ' ' : (char)(int32_t)st.range(1, 255);
    str[len] = '\0';
    RECT *clip = (RECT *)st.buf(4, sizeof(RECT));
    clip->left   = (LONG)st.range(0, 300);
    clip->top    = (LONG)st.range(0, 100);
    clip->right  = clip->left  + (LONG)st.range(1, 16);
    clip->bottom = clip->top   + (LONG)st.range(1, 16);
    s_bf_log = (uint32_t *)st.buf(5, 160 * 6 * 4);
    s_bf_n = 0;
    RE_GLOBAL(uint32_t, 0x005b3898) = (uint32_t)(uintptr_t)&bf_vline;
    RE_GLOBAL(uint32_t, 0x005b3a40) = (uint32_t)(uintptr_t)&bf_hline;
    *pstr = str;
    return clip;
}

// 0x00471880 CBitmapFont_DrawString16Bit fastcall(font, DL colour; x, y, str, clip) RET 0x10.
RE_SELFTEST(0x00471880, "CBitmapFont_DrawString16Bit", 250) {
    char *str;
    RECT *clip = bf_draw_setup(st, &str);
    st.call<void(__attribute__((fastcall)) *)(int32_t, uint8_t, int32_t, int32_t, const char *, const RECT *)>(
        (int32_t)st.range(0, 4), (uint8_t)st.range(1, 255),
        (int32_t)st.range(0, 300), (int32_t)st.range(0, 150), str, clip);
    st.ret(s_bf_n);
}

typedef void (__attribute__((fastcall)) *BfOpaque_t)(int32_t, uint32_t, uint32_t, int32_t, int32_t,
                                                     const char *, const RECT *);
// 0x00471a20 CBitmapFont_DrawStringOpaque8Bit fastcall(font, DL fg; bg, x, y, str, clip) RET 0x14.
RE_SELFTEST(0x00471a20, "CBitmapFont_DrawStringOpaque8Bit", 250) {
    char *str;
    RECT *clip = bf_draw_setup(st, &str);
    st.call<BfOpaque_t>((int32_t)st.range(0, 4), (uint32_t)st.range(0, 255), st.rand(),
        (int32_t)st.range(0, 300), (int32_t)st.range(0, 150), str, clip);
    st.ret(s_bf_n);
}

// 0x00471c00 CBitmapFont_DrawStringOpaque16Bit - same shape, both pens via the 16-bit LUT.
RE_SELFTEST(0x00471c00, "CBitmapFont_DrawStringOpaque16Bit", 250) {
    char *str;
    RECT *clip = bf_draw_setup(st, &str);
    st.call<BfOpaque_t>((int32_t)st.range(0, 4), (uint32_t)st.range(0, 255), st.rand(),
        (int32_t)st.range(0, 300), (int32_t)st.range(0, 150), str, clip);
    st.ret(s_bf_n);
}
