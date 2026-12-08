// src/game/bitmap_font.h - the 8-bit paletted bitmap-font text renderer.
//
// Milestone I82 (reply M070_reply.txt): the BitmapFont helpers at
// 0x00471700..0x00472110. Five font records live at 0x005b41b8 (stride 0x608;
// init in projectile.cpp Font_InitAllFonts 0x004715f0/0x00471650, T18).
// Names follow the existing CBitmapFont_* RE_FUNC macros in
// world_editor.cpp:126/128 and scriptvm.cpp:4366-4372 (canonical-name rule).
//
// Status: bodies asm-checked against decomp/strat_all.asm this session;
// builds, NOT run in game.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <windows.h>   // RECT (clipRect argument)

// One glyph entry: atlas x/y in source pixels + advance width (projectile.cpp:5256
// called the third dword "unk"; every reader here uses it as the advance).
struct BitmapFontGlyph {
    int32_t srcX;   // +0x00 (0x005b41c0 for glyph 0)
    int32_t srcY;   // +0x04 (0x005b41c4)
    int32_t width;  // +0x08 (0x005b41c8); glyphs[' '].width at +0x190 = 0x005b4348
};
static_assert(sizeof(BitmapFontGlyph) == 0x0c, "BitmapFontGlyph size");

// Font record at 0x005b41b8 + idx*0x608 (5 records). Field uses seen in asm this
// session: 00471723 (+0x00 height), 004717df (+0x04 atlas base), 00471753..5f
// (+0x08.. glyph entries), 00471852 (+0x190 = glyphs[32].width).
struct BitmapFont {
    int32_t height;          // +0x000 (0x005b41b8)
    uint8_t *bitmap;         // +0x004 (0x005b41bc) - atlas pixel base
    BitmapFontGlyph glyphs[128]; // +0x008 (0x005b41c0..0x005b47c7)
};
static_assert(offsetof(BitmapFont, height) == 0x000, "BitmapFont::height");
static_assert(offsetof(BitmapFont, bitmap) == 0x004, "BitmapFont::bitmap");
static_assert(offsetof(BitmapFont, glyphs) == 0x008, "BitmapFont::glyphs");
static_assert(offsetof(BitmapFont, glyphs[32].width) == 0x190, "BitmapFont::glyphs[' '].width");
static_assert(sizeof(BitmapFont) == 0x608, "BitmapFont size");

// __fastcall: ECX = int font index (0..4), EDX = second arg (byte color in DL
// where noted); stack args as listed. Sizes/RETs verified per-function in RE_NOTES
// session 404 / the asm comments in the .cpp.
void __attribute__((fastcall)) CBitmapFont_DrawString8Bit(int32_t fontIdx, uint8_t color,
                                                          int32_t x, int32_t y,
                                                          const char *str,
                                                          const RECT *clipRect);
// M142l-4 (session 570): 16-bit twin at 0x00471880 (DL = palette INDEX into
// g_Pal16Table_5b3fb8), installed into slot [0x005b3fb0] by the 16-bit table
// (projectile.cpp:5334).
void __attribute__((fastcall)) CBitmapFont_DrawString16Bit(int32_t fontIdx, uint8_t color,
                                                           int32_t x, int32_t y,
                                                           const char *str,
                                                           const RECT *clipRect);
// M142l-4 (session 570): the [0x005b3a3c] string-slot pair (opaque text: every
// glyph-cell pixel is written - glyph pixels in the pen, the rest in the second
// color; ' ' is painted as fontHeight H-lines through [0x005b3a40], and the
// advance gap after each drawn glyph as a V-line through [0x005b3898]).
// Stack args: (bgColor[, x, y, str, clipRect]), RET 0x14; the 8-bit body uses
// the bgColor byte directly, the 16-bit one indexes both pens into
// g_Pal16Table_5b3fb8 but still passes the raw bgColor dword to the line slots.
void __attribute__((fastcall)) CBitmapFont_DrawStringOpaque8Bit(int32_t fontIdx, uint32_t color,
                                                                uint32_t bgColor, int32_t x,
                                                                int32_t y, const char *str,
                                                                const RECT *clipRect);
void __attribute__((fastcall)) CBitmapFont_DrawStringOpaque16Bit(int32_t fontIdx, uint32_t color,
                                                                 uint32_t bgColorIndex, int32_t x,
                                                                 int32_t y, const char *str,
                                                                 const RECT *clipRect);
int32_t __attribute__((fastcall)) CBitmapFont_MeasureStringWidth(int32_t fontIdx, const char *str);
int32_t __attribute__((fastcall)) CBitmapFont_WrapLineToWidth(int32_t fontIdx, int32_t maxWidth, char *str);
int32_t __attribute__((fastcall)) CBitmapFont_CountWrappedLines(int32_t fontIdx, int32_t maxWidth, const char *str);
void __attribute__((fastcall)) CBitmapFont_ExtractWrappedLineByIndex(int32_t fontIdx, int32_t maxWidth,
                                                                     const char *str, char *outBuf,
                                                                     int32_t lineIndex);
int32_t __attribute__((fastcall)) CBitmapFont_HitTestCharIndexAtX(int32_t fontIdx, const char *str, int32_t targetX);
