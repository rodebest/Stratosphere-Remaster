// Stratosphere rebuild - src/game/bitmap_font.cpp
//
// Milestone I82 chunk 1 (reply M070_reply.txt, "m070_world" blocks): the six
// bitmap-font helpers 0x00471700, 0x00471e10, 0x00471ea0, 0x00471fa0, 0x00472050,
// 0x00472110.  Every body below was read IN FULL from decomp/strat_all.asm THIS
// session; deviations from the reply are marked "REPLY FIX" and logged in
// RE_NOTES.md session 404.
//
// The V070 review (docs/rebuild_progress.md line 80) confirmed these are
// __fastcall with an int font index (EDX/EBX = ECX*0x608, table 0x005b41b8),
// not this-pointers; callers go through the function-pointer slot
// [0x005b3fb0] (= 0x00471700, written by GraphicsEngine_Init, see
// projectile.cpp:5062) and direct CALLs.
//
// Names: CBitmapFont_* = the names already used by RE_FUNC macros in
// world_editor.cpp:126/128 and scriptvm.cpp:4366-4372 (one canonical name).
//
// Status: builds, asm-checked; NOT run in game.  A/B aid:
//   STRAT_RE_DISABLE 0x00471700 0x00471e10 0x00471ea0 0x00471fa0 0x00472050 0x00472110

#include "bitmap_font.h"

#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../core/re.h"
#include "../data/globals.h"

// ---------------------------------------------------------------------------
// Font/surface globals (each address read from the asm of a function here;
// g_BackBufferBits 0x005b8a08 is globals.h:960).  The same-named macros in
// projectile.cpp are this same game state seen from the sprite-init side.
#define g_BitmapFonts                 ((BitmapFont *)(uintptr_t)0x005b41b8u) // table of 5 (00471723 etc.)

// ===========================================================================
// 0x00471700  CBitmapFont_DrawString8Bit
// __fastcall(ECX = int font index, DL = palette color; stack x, y, str,
// clipRect), RET 0x10.  Body 0x00471700..0x00471877 (read IN FULL, asm lines
// 146432-146467 below + slices; the next function starts at 0x00471880, so the
// V070 "RET 0x10/0x14" pair belongs to that neighbour, not here: every exit of
// THIS body is POP EBX / ADD ESP,0x10 / RET 0x10 at 0x00471873..77, reached
// early via JZ 0x00471873 for the empty string 0x00471731).
// Blits each glyph from the font atlas (row stride 0x280 = 640 px) into the
// locked back buffer, clipped to the RECT.
// ===========================================================================
void __attribute__((fastcall)) CBitmapFont_DrawString8Bit(int32_t fontIdx, uint8_t color,
                                                          int32_t x, int32_t y,
                                                          const char *str,
                                                          const RECT *clipRect) {
    const BitmapFont *font = &g_BitmapFonts[fontIdx];   // 00471708..18 EDX = idx*0x608
    int32_t fontHeight = font->height;                  // 00471723 MOV EAX,[EDX+0x5b41b8]
    signed char c = (signed char)*str;                  // 0047172d MOV AL,[ECX]
    if (c == 0) {                                       // 0047172f TEST / 00471731 JZ tail
        return;
    }

    // The char test is CMP AL,0x20 + JLE 0x00471850 (opcode 0F 8E = SIGNED jle at
    // 00471740): bytes >= 0x80 are "negative" and take the space path - only ' '
    // advances there, everything else is SKIPPED (no draw, no advance).  So the
    // MOVSX glyph index (00471746) never actually addresses a negative slot;
    // high-bit chars are invisible to this function in the original.
    // (Earlier this session the dump was first read as an unsigned branch and the
    // reply was "fixed" - the self-test differential caught that; the reply's
    // signed `c > ' '` is correct.)
    int32_t curX = x;                                   // 0047170b (kept in the x stack slot [ESP+0x18] = E+0x4 arg1)
    do {
        if (c > ' ') {                                  // 0047173e-40, signed
            int32_t glyphIdx = (int32_t)c;              // 00471746 MOVSX EAX,AL (0x21..0x7f here)
            int32_t srcY = font->glyphs[glyphIdx].srcY; // 00471753 [EAX+0x5b41c4]
            int32_t srcX = font->glyphs[glyphIdx].srcX; // 00471759 [EAX+0x5b41c0]
            int32_t drawW = font->glyphs[glyphIdx].width; // 0047175f [EAX+0x5b41c8]
            int32_t drawH = fontHeight;                 // 00471749 ESI = [ESP+0x18] (height slot)
            int32_t drawY = y;                          // 00471738 EDI = y (re-read from the arg slot at 00471835 each glyph)

            if (drawY < clipRect->top) {                // 0047176d-72 CMP y, [clip+4]
                srcY += clipRect->top - drawY;          // 00471774-78
                drawH = (fontHeight + drawY) - clipRect->top; // 0047177a-81 ESI = height+y-top
                drawY = clipRect->top;                  // 0047177f
            }

            int32_t drawX = curX;                       // 00471787 EDX = [ESP+0x24]
            if (curX < clipRect->left) {                // 0047178b-8f CMP, [clip+0]
                srcX += clipRect->left - curX;          // 00471791-9d ([ESP+0x14] srcX copy)
                drawX = clipRect->left;                 // 0047179b
                drawW += curX - clipRect->left;         // 004717a5-7a7
            }

            if (drawY + drawH > clipRect->bottom) {     // 004717ad- b5 [clip+0xc], JLE keeps
                drawH = clipRect->bottom - drawY;       // 004717b7-9
            }
            if (drawX + drawW > clipRect->right) {      // 004717bf-5 [clip+8]
                drawW = clipRect->right - drawX;        // 004717c9-cb
            }

            if (drawH > 0 && drawW > 0) {               // 004717cd-7d3 TEST/JLE twice
                const uint8_t *src = font->bitmap + (uintptr_t)srcY * 0x280 + srcX; // 004717d5-eb
                uint8_t *dst = (uint8_t *)(uintptr_t)g_BackBufferBits              // 004717f5 [0x5b8a08]
                             + g_RowStartTable_5b9a38[drawY]                              // 004717ed-f2 [0x5b9a38][row*4]
                             + drawX;                                            // 004717fb
                int32_t rowsLeft = drawH;                                        // 00471824 DEC ESI
                do {
                    int32_t colsLeft = drawW;                                    // 00471803 MOV EDI,EBP
                    do {
                        if (*src != 0) {                                         // 00471805 CMP byte,[ECX],0
                            *dst = color;                                        // 0047180a MOV [EAX],BL
                        }
                        ++src;                                                   // 0047180c-0d
                        ++dst;
                        --colsLeft;                                              // 0047180e-0f
                    } while (colsLeft != 0);
                    src += 0x280 - drawW;                                        // 00471811-18
                    dst += g_FrameWidth_5b3f90 - drawW;                               // 0047181a-22 (pitch re-read per row)
                    --rowsLeft;
                } while (rowsLeft != 0);
            }

            // 00471839-4a: advance by the CURRENT char's width re-read from the
            // table (the glyph entries are never written - srcX/width adjustments
            // lived in registers/stack copies only), +1 px between glyphs.
            curX = curX + font->glyphs[glyphIdx].width + 1;
        } else if (c == ' ') {                          // 00471850 JNZ keeps; 00471852-5c
            curX = curX + font->glyphs[32].width + 1;   // [EDX+0x5b4348]
        }
        // chars <= 0x20 that are not ' ' (0x01..0x1f, 0x7f...): no advance at all
        // (the reply agrees).

        c = (signed char)str[1];                        // 00471860 MOV AL,[ECX+1]
        ++str;                                          // 00471863 INC ECX
    } while (c != 0);                                   // 0047186a JNZ 0047173e
}
RE_REPLACE_SIG(0x00471700, CBitmapFont_DrawString8Bit, "gfx2d", "83ec108854");

// ===========================================================================
// 0x00471880  CBitmapFont_DrawString16Bit
// M142l-4 (session 570), gap-LAB, body read IN FULL from asm this session
// (asm.py 0x00471880: 0x00471880..0x00471a15, RET 0x10 at 00471a15). The 16-bit
// twin of CBitmapFont_DrawString8Bit: __fastcall(ECX = font index, DL = palette
// INDEX; stack x, y, str, clipRect), RET 0x10. Pen = g_Pal16Table_5b3fb8[DL]
// (00471887 DL->E-0x8, 0047188c/9d AND 0xff, 004718a9 DX from LUT, E-0x4 word,
// EDI re-read for the blit at 00471996). Destination is 16-bit:
// (uint16_t)g_BackBufferBits + g_RowStartTable_5b9a38[y] + x, doubled at
// 00471985-9c (LEA ECX,[ESI+ECX*2]); row pitch g_FrameWidth_5b3f90 re-read per
// row (004719b7-c0). Atlas test/stride (0x280) and the clip/advance structure are
// identical to the 8-bit body; EDI and the x arg slot E+0x4 are written together
// at 004719e4-ec / 004719f6-fa, so one running curX is faithful.
// ===========================================================================
void __attribute__((fastcall)) CBitmapFont_DrawString16Bit(int32_t fontIdx, uint8_t color,
                                                           int32_t x, int32_t y,
                                                           const char *str,
                                                           const RECT *clipRect) {
    const BitmapFont *font = &g_BitmapFonts[fontIdx];   // 00471884-94 EBP = idx*0x608
    uint16_t pen = g_Pal16Table_5b3fb8[color & 0xff];   // 0047189d AND 0xff / 004718a9
    int32_t fontHeight = font->height;                  // 004718b5..c0 -> E-0xc
    int32_t curX = x;                                   // 004718a2 arg1 slot E+0x4
    if (*str == 0) {                                    // 004718c4-8c8 JZ tail 0x00471a10
        return;
    }
    const char *p = str;
    for (;;) {
        signed char c = (signed char)*p;                // AL
        if (c > 0x20) {                                 // 004718d4-8d6 signed JLE
            const BitmapFontGlyph *g = &font->glyphs[(int32_t)c]; // 004718dc-e2 MOVSX, *0xc
            int32_t srcX = g->srcX;                     // 004718ec
            int32_t srcY = g->srcY;                     // 004718e6
            int32_t glyphW = g->width;                  // 004718f2
            int32_t drawH = fontHeight;                 // E-0xc (00471900/00471911)
            int32_t drawY = y;                          // ESI from the y arg slot E+0x8 (004718cf/004719cf; slot never written)
            if (drawY < clipRect->top) {                // 00471904-09
                srcY += clipRect->top - drawY;          // 0047190b-0f
                drawH = fontHeight + drawY - clipRect->top; // 00471911-19
                drawY = clipRect->top;                  // 00471917
            }
            int32_t drawX = curX;                       // EDI (== curX at loop top, see 004719e4)
            if (curX < clipRect->left) {                // 0047191f-27
                srcX += clipRect->left - curX;          // 00471929-39
                drawX = clipRect->left;                 // 0047193f
                glyphW += curX - clipRect->left;        // 00471937-3d
            }
            if (drawY + drawH > clipRect->bottom)       // 00471941-51
                drawH = clipRect->bottom - drawY;
            if (drawX + glyphW > clipRect->right)       // 00471953-63
                glyphW = clipRect->right - drawX;
            if (drawH > 0 && glyphW > 0) {              // 00471965-6b
                const uint8_t *src = font->bitmap + (uintptr_t)srcY * 0x280 + srcX; // 00471971-83
                uint16_t *dst = (uint16_t *)(uintptr_t)g_BackBufferBits   // 0047198e [0x5b8a08]
                              + g_RowStartTable_5b9a38[drawY]             // 00471985-8b [0x5b9a38][row*4]
                              + drawX;                                    // 00471994 +x, 0047199a *2
                int32_t rowsLeft = drawH;
                do {
                    int32_t colsLeft = glyphW;          // 0047199d MOV ESI,EBX
                    do {
                        if (*src != 0)                  // 0047199f-a2 CMP byte [EAX],0
                            *dst = pen;                 // 004719a4 MOV word [ECX],DI
                        ++src;                          // 004719a7
                        ++dst;                          // 004719a8 ADD ECX,2
                        --colsLeft;                     // 004719ab
                    } while (colsLeft != 0);
                    src += 0x280 - glyphW;              // 004719ae-b5
                    dst += g_FrameWidth_5b3f90 - glyphW; // 004719b7-c0 (pitch re-read per row)
                    --rowsLeft;                         // 004719bf
                } while (rowsLeft != 0);
            }
            // advance: the CURRENT char's width re-read from the table (+1 px),
            // written to EDI AND the x slot together (004719cb..ec).
            curX = curX + font->glyphs[(int32_t)c].width + 1;
        } else if (c == 0x20) {                         // 004719ee JNZ skips non-space
            curX = curX + font->glyphs[32].width + 1;   // 004719f0-f6 [EDX+0x5b4348]
        }
        // chars <= 0x20 that are not ' ': no draw, no advance (like the 8-bit body)

        c = (signed char)p[1];                          // 004719fe-01
        ++p;                                            // 00471a01 (slot E+0xc store 00471a04)
        if (c == 0)
            break;                                      // 00471a08 JNZ 0x004718d4
    }
}
RE_REPLACE_SIG(0x00471880, CBitmapFont_DrawString16Bit, "gfx2d", "83ec10558d");

// ===========================================================================
// 0x00471a20  CBitmapFont_DrawStringOpaque8Bit  (string slot [0x005b3a3c],
// 8-bit table projectile.cpp:5343)
// M142l-4 (session 570), gap-LAB, body read IN FULL from asm this session
// (asm.py 0x00471a20: 0x00471a20..0x00471bf4, RET 0x14 at 00471bf4).
// __fastcall(ECX = font index, DL = glyph color; stack: bgColor, x, y, str,
// clipRect). Differs from DrawString8Bit: the blit writes EVERY glyph-cell
// pixel - fg (DL, kept at E-0xd) where the atlas byte != 0 (00471b33-36),
// bgColor (stack arg 1, byte at E+0x4, 00471b3c) where it is 0 -> an opaque
// colored box behind the text. After each glyph the [0x005b3898] V-line slot
// paints the 1-px advance gap (00471b7e-8e: ECX = x+width (EBP-1 after the
// advance at 00471b7f), EDX = y, stack clip/bgColor/height); a ' ' char is
// painted instead as fontHeight H-lines through [0x005b3a40] (00471ba7-ca,
// x = current x, len = space width + 1), no atlas lookup. The x arg slot
// E+0x8 is OVERWRITTEN with font->height at 00471a3f-45 (all later [E+0x8]
// reads are the height); curX lives in EBP, y in EBX (re-read from the arg
// slot at 00471b65 after the blit; never written - one y for all glyphs).
// Clip order/shape identical to the other two bodies (top, left, bottom,
// right; blit skipped when h<=0 or w<=0). world.cpp:34977 names the two
// line slots (g_pfnDrawHLine/g_pfnDrawVLine, fastcall 3 stack args RET 0xc,
// world.cpp:3818-3907).
// ===========================================================================
// Stack order (143-R1 crash fix): every call site PUSHes clip FIRST, then the colour,
// then height / y LAST (00471b7e/87/88, 00471bb5/b9/ba, 00471d8c/95/96, 00471dc3/c7/c8),
// so the callee's first stack argument is height (V-line) or y (H-line) and clip is the
// third - the same (x, y, h, colour, clip) shape as RenderStaticHudFrame 00479c6b-88
// (world.cpp g_pfnDrawVLine). The old typedefs had the three reversed and passed the
// font height as the clip pointer (V-line write to address 7 at mission start).
typedef void (__attribute__((fastcall)) *BmpFont_DrawVLineFn)(int32_t x, int32_t y,
                                                              int32_t height, uint32_t color,
                                                              const RECT *clip);
typedef void (__attribute__((fastcall)) *BmpFont_DrawHLineFn)(int32_t x, int32_t len,
                                                              int32_t y, uint32_t color,
                                                              const RECT *clip);
// CALL [0x005b3898] / CALL [0x005b3a40]: the slot is re-read at every call site
// exactly as the original does (RE_FN_VAR: a variable, not an original VA).
#define g_pfnBmpDrawVLine RE_FN_VAR(BmpFont_DrawVLineFn, RE_GLOBAL(uint32_t, 0x005b3898))
#define g_pfnBmpDrawHLine RE_FN_VAR(BmpFont_DrawHLineFn, RE_GLOBAL(uint32_t, 0x005b3a40))

void __attribute__((fastcall)) CBitmapFont_DrawStringOpaque8Bit(int32_t fontIdx, uint32_t color,
                                                                uint32_t bgColor, int32_t x,
                                                                int32_t y, const char *str,
                                                                const RECT *clipRect) {
    const BitmapFont *font = &g_BitmapFonts[fontIdx];   // 00471a28-3b EDX = idx*0x608
    const uint8_t fg = (uint8_t)color;                  // E-0xd (00471a23 DL)
    int32_t fontHeight = font->height;                  // 00471a3f-45 (also overwrites the x slot)
    int32_t curX = x;                                   // EBP (00471a2b)
    if (*str == 0) {                                    // 00471a49-4d JZ tail 0x00471bf0
        return;
    }
    const char *p = str;                                // arg4 slot E+0x10, advanced in place
    for (;;) {
        signed char c = (signed char)*p;                // AL
        if (c > 0x20) {                                 // 00471a5a-5c signed JLE
            const BitmapFontGlyph *g = &font->glyphs[(int32_t)c]; // 00471a62-6c
            int32_t srcX = g->srcX;                     // -> E-0x4 (00471a81)
            int32_t srcY = g->srcY;                     // ECX (00471a6f)
            int32_t glyphW = g->width;                  // -> E-0xc (00471a89)
            int32_t drawY = y;                          // ESI = EBX (00471a65)
            int32_t drawH = fontHeight;                 // EDX = height slot (00471a85)
            if (drawY < clipRect->top) {                // 00471a91-96
                srcY += clipRect->top - drawY;          // 00471a9c-9e
                drawH = fontHeight + drawY - clipRect->top; // 00471aa0-a6
                drawY = clipRect->top;                  // 00471a9a
            }
            int32_t drawX = curX;                       // EDI = EBP (00471a67)
            if (drawX < clipRect->left) {               // 00471aae-b0
                srcX += clipRect->left - drawX;         // 00471ab2-bc
                glyphW += curX - clipRect->left;        // 00471ac2-ca (curX = EBP, unchanged until 00471b7f)
                drawX = clipRect->left;                 // 00471aca
            }
            if (drawY + drawH > clipRect->bottom)       // 00471ad0-e0
                drawH = clipRect->bottom - drawY;
            if (drawX + glyphW > clipRect->right)       // 00471ae2-f7
                glyphW = clipRect->right - drawX;
            if (drawH > 0 && glyphW > 0) {              // 00471afd-b03
                const uint8_t *src = font->bitmap + (uintptr_t)srcY * 0x280 + srcX; // 00471b05-1b
                uint8_t *dst = (uint8_t *)(uintptr_t)g_BackBufferBits  // 00471b25 [0x5b8a08]
                             + g_RowStartTable_5b9a38[drawY]           // 00471b1d-22 [0x5b9a38][row*4]
                             + drawX;                                  // 00471b2b
                int32_t rowsLeft = drawH;               // EDI = EDX (00471b2d)
                do {
                    int32_t colsLeft = glyphW;          // 00471b31
                    do {
                        *dst = (*src != 0) ? fg : (uint8_t)bgColor;    // 00471b33-40 (store ALWAYS)
                        ++src;                          // 00471b42
                        ++dst;                          // 00471b43
                        --colsLeft;                     // 00471b44
                    } while (colsLeft != 0);
                    src += 0x280 - glyphW;              // 00471b47-4e
                    dst += g_FrameWidth_5b3f90 - glyphW; // 00471b50-58 (pitch re-read per row)
                    --rowsLeft;                         // 00471b5a
                } while (rowsLeft != 0);
            }
            // advance then V-line (00471b5d-94): width RE-READ from the table for
            // the current char; EBP-1 = old curX + width = the gap column.
            curX = curX + font->glyphs[(int32_t)c].width + 1; // 00471b5d-7f
            g_pfnBmpDrawVLine(curX - 1, y, fontHeight, bgColor, clipRect); // 00471b7e-8e
        } else if (c == 0x20) {                         // 00471b9a JNZ skips non-space
            const int32_t spaceW1 = font->glyphs[32].width + 1; // 00471b9c-a6 (EDI)
            if (fontHeight > 0) {                       // 00471ba9-ab TEST height-slot / JLE
                for (int32_t row = 0; row < fontHeight; ++row) {  // 00471bc5-ca signed JL
                    g_pfnBmpDrawHLine(curX, spaceW1, y + row, bgColor, clipRect); // 00471bad-bf
                }
            }
            curX = curX + font->glyphs[32].width + 1;   // 00471bd0-d6 (re-read)
        }
        // other chars <= 0x20 (and >= 0x80, signed): no draw, no V/H line, no advance

        ++p;                                            // 00471bda-df (str slot)
        if (*p == 0)
            break;                                      // 00471be3-e7 JNZ 0x00471a5a
    }
}
RE_REPLACE_SIG(0x00471a20, CBitmapFont_DrawStringOpaque8Bit, "gfx2d", "83ec108854");

// ===========================================================================
// 0x00471c00  CBitmapFont_DrawStringOpaque16Bit  (string slot [0x005b3a3c]
// 16-bit target, installed by the 16-bit table projectile.cpp:5334)
// M142l-4 (session 570), gap-LAB, body read IN FULL from asm this session
// (asm.py 0x00471c00: 0x00471c00..0x00471e02, RET 0x14 at 00471e02).
// __fastcall(ECX = font index, DL = glyph palette index; stack: bgColorIndex,
// x, y, str, clipRect). Structure identical to CBitmapFont_DrawStringOpaque8Bit
// with three differences: (1) both pens go through g_Pal16Table_5b3fb8 -
// fg = LUT[DL] (00471c08-21 AND 0xff, 00471c15 DX from LUT, E-0x8) and
// bg = LUT[arg1 & 0xff] (00471c1d-33, E-0x4) - so the two slot line-calls
// still receive the RAW dword arg1 (PUSH ECX from E+0x4 at 00471d95/00471dc7)
// and convert there themselves; (2) the blit store is a WORD at
// (uint16_t)g_BackBufferBits + g_RowStartTable_5b9a38[y] + x, doubled
// (00471d25-36), pitch g_FrameWidth_5b3f90 in 16-bit units (00471d5d-66);
// (3) frame SUB ESP,0x14, locals E-0x4/E-0xc(E-0xc holds DL until the font
// base overwrites E-0x10 at 00471c47)/E-0x8/E-0xc/E-0x10. Same x-slot trick:
// arg2 slot E+0x8 overwritten with font->height at 00471c4b-51. V-line call
// ECX = EBX-1 = old x+width (00471d8d advance before 00471d99), y in EBP.
// ===========================================================================
void __attribute__((fastcall)) CBitmapFont_DrawStringOpaque16Bit(int32_t fontIdx, uint32_t color,
                                                                 uint32_t bgColorIndex, int32_t x,
                                                                 int32_t y, const char *str,
                                                                 const RECT *clipRect) {
    uint16_t penFg = g_Pal16Table_5b3fb8[color & 0xff];         // 00471c08-26 -> E-0x8
    uint16_t penBg = g_Pal16Table_5b3fb8[bgColorIndex & 0xff];  // 00471c1d-33 -> E-0x4
    const BitmapFont *font = &g_BitmapFonts[fontIdx];           // 00471c38-47 EDX -> E-0x10
    int32_t fontHeight = font->height;                          // 00471c4b-51 (also overwrites x slot)
    int32_t curX = x;                                           // EBX (00471c0c)
    if (*str == 0) {                                            // 00471c55-59 JZ tail 0x00471dfe
        return;
    }
    const char *p = str;                                        // arg4 slot E+0x10
    for (;;) {
        signed char c = (signed char)*p;                        // AL
        if (c > 0x20) {                                         // 00471c66-68 signed JLE
            const BitmapFontGlyph *g = &font->glyphs[(int32_t)c]; // 00471c6e-78
            int32_t srcX = g->srcX;                             // -> E-0xc (00471c8d)
            int32_t srcY = g->srcY;                             // ESI (00471c7b)
            int32_t glyphW = g->width;                          // -> E-0x14 (00471c95)
            int32_t drawY = y;                                  // EBP = arg3 slot (00471c62/00471d73)
            int32_t drawH = fontHeight;                         // height slot E+0x8 (00471c91)
            if (drawY < clipRect->top) {                        // 00471c9d-a2
                drawY = clipRect->top;                          // 00471ca4 (ECX)
                srcY += clipRect->top - y;                      // 00471caa
                drawH = fontHeight + y - clipRect->top;         // 00471ca6-ac
            }
            int32_t drawX = curX;                               // EDI = EBX (00471c73)
            if (drawX < clipRect->left) {                       // 00471cb6-b8
                srcX += clipRect->left - drawX;                 // 00471cba-c6
                glyphW += curX - clipRect->left;                // 00471cca-d4 (EBX unchanged until 00471d8d)
                drawX = clipRect->left;                         // 00471cd2
            }
            if (drawY + drawH > clipRect->bottom)               // 00471cd8-e8
                drawH = clipRect->bottom - drawY;
            if (drawX + glyphW > clipRect->right)               // 00471cea-fd
                glyphW = clipRect->right - drawX;
            if (drawH > 0 && glyphW > 0) {                      // 00471d05-b
                const uint8_t *src = font->bitmap + (uintptr_t)srcY * 0x280 + srcX; // 00471d0d-23
                uint16_t *dst = (uint16_t *)(uintptr_t)g_BackBufferBits  // 00471d2e [0x5b8a08]
                              + g_RowStartTable_5b9a38[drawY]            // 00471d25-2b [0x5b9a38][row*4]
                              + drawX;                                   // 00471d34, *2 at 00471d36
                int32_t rowsLeft = drawH;
                do {
                    int32_t colsLeft = glyphW;                  // 00471d39
                    do {
                        *dst = (*src != 0) ? penFg : penBg;     // 00471d3b-4a (store ALWAYS, word)
                        ++src;                                  // 00471d4d
                        ++dst;                                  // 00471d4e ADD ECX,2
                        --colsLeft;                             // 00471d51
                    } while (colsLeft != 0);
                    src += 0x280 - glyphW;                      // 00471d54-5b
                    dst += g_FrameWidth_5b3f90 - glyphW;        // 00471d5d-66 (pitch re-read per row)
                    --rowsLeft;                                 // 00471d65
                } while (rowsLeft != 0);
            }
            curX = curX + font->glyphs[(int32_t)c].width + 1;   // 00471d6b-8d (table re-read)
            g_pfnBmpDrawVLine(curX - 1, y, fontHeight, bgColorIndex, clipRect); // 00471d8c-9c
        } else if (c == 0x20) {                                 // 00471da8 JNZ skips non-space
            const int32_t spaceW1 = font->glyphs[32].width + 1; // 00471daa-b4 (EDI)
            if (fontHeight > 0) {                               // 00471db7-b9 TEST height slot / JLE
                for (int32_t row = 0; row < fontHeight; ++row) { // 00471dd3-d8 signed JL
                    g_pfnBmpDrawHLine(curX, spaceW1, y + row, bgColorIndex, clipRect); // 00471dbb-d1
                }
            }
            curX = curX + font->glyphs[32].width + 1;           // 00471dde-e4 (re-read)
        }
        // other chars <= 0x20 (and >= 0x80, signed): no draw, no line, no advance

        ++p;                                             // 00471de8-ed (str slot)
        if (*p == 0)
            break;                                       // 00471df1-f5 JNZ 0x00471c66
    }
}
RE_REPLACE_SIG(0x00471c00, CBitmapFont_DrawStringOpaque16Bit, "gfx2d", "83ec148854");

// ===========================================================================
// 0x00471e10  CBitmapFont_MeasureStringWidth
// __fastcall(ECX = int font index, EDX = str), plain RET (0x00471e90), body
// 0x00471e10..0x00471e90 (129 B, asm lines 147083-147142) - read IN FULL.
// Returns the widest line of the string. Newline 0x0A and '~' (0x7E) restart
// the line; '\t' = 4 space advances + 4; every '>' branch is SIGNED
// (00471e5c JLE after CMP BL,0x20 at 00471e42), so bytes >= 0x80 add nothing -
// the opposite of DrawString8Bit's unsigned branch. Reply matches exactly.
// ===========================================================================
int32_t __attribute__((fastcall)) CBitmapFont_MeasureStringWidth(int32_t fontIdx, const char *str) {
    const BitmapFont *font = &g_BitmapFonts[fontIdx];   // EDX/EDI/EBP = idx*0x608 (00471e2d-35)
    signed char c = (signed char)*str;                  // 00471e11 MOV BL,[EDX]
    int32_t curWidth = 0;                               // 00471e14 XOR ESI,ESI
    int32_t maxWidth = 0;                               // 00471e16 XOR EAX,EAX
    if (c == 0) {                                       // 00471e1a TEST / 00471e1a JZ 00471e8e
        return maxWidth;
    }
    do {
        if (c == '\n' || c == '~') {                    // 00471e1e-26 (CMP 0xa / CMP 0x7e)
            curWidth = 0;                               // 00471e7c XOR ESI,ESI
        } else if (c == '\t') {                         // 00471e28 CMP BL,9
            curWidth = curWidth + font->glyphs[32].width * 4 + 4; // 00471e3c
        } else if (c == ' ') {                          // 00471e42 CMP BL,0x20
            curWidth = curWidth + font->glyphs[32].width + 1;     // 00471e56
        } else if (c > ' ') {                           // signed: 00471e5c JLE keeps
            curWidth = curWidth + font->glyphs[(int32_t)c].width + 1; // 00471e5e-76 MOVSX
        }
        // the max check runs after EVERY char, including ones that added nothing
        if (curWidth > maxWidth) {                      // 00471e7e-82
            maxWidth = curWidth;
        }
        c = (signed char)str[1];                        // 00471e84 MOV BL,[EDX+1]
        ++str;                                          // 00471e87 INC EDX
    } while (c != 0);                                   // 00471e8a JNZ 0x00471e1e
    return maxWidth;                                    // EAX at RET (00471e90)
}
RE_REPLACE_SIG(0x00471e10, CBitmapFont_MeasureStringWidth, "gfx2d", "538a1a5633");

// ===========================================================================
// 0x00471ea0  CBitmapFont_WrapLineToWidth
// __fastcall(ECX = int font index, EDX = int maxWidth; stack char *str),
// RET 0x4 at EVERY exit (0x00471f4d/6f/7e/8b/95 - V070 single form here).
// Body 0x00471ea0..0x00471f95 (246 B, asm lines 147144-147258) read IN FULL.
// Truncates str at the last space/tab that fits before curWidth >= maxWidth;
// returns the number of chars CONSUMED (advance past the NUL written).
// Quirk kept from the original: charWidth (ESI) is primed with the STRING
// POINTER at 0x00471ec5, and control chars <= 0x20 (other than \t and space)
// jump at 0x00471f13 straight to the add at 0x00471f37 WITHOUT setting it -
// they reuse the PREVIOUS char's charWidth.  The signed CMP at 0x00471f13 also
// makes bytes >= 0x80 take that "old width" path (like MeasureStringWidth,
// unlike DrawString8Bit).  Reply reproduces all of this; REPLY FIX none.
// ===========================================================================
int32_t __attribute__((fastcall)) CBitmapFont_WrapLineToWidth(int32_t fontIdx, int32_t maxWidth, char *str) {
    const BitmapFont *font = &g_BitmapFonts[fontIdx];   // EBP (00471eac MOV EBP,ECX)
    int32_t len = (int32_t)strlen(str);                 // 00471eb1-8b SCASB / NOT / DEC
    if (len <= 0) {                                     // 00471ebd TEST / JLE 0x00471f8e
        return len;                                     // 00471f91 MOV EAX,ECX
    }

    int32_t charWidth = (int32_t)(uintptr_t)str;        // 00471ec5 (quirk prime, see header)
    int32_t curWidth = 0;                               // 00471eb9 XOR EDI,EDI
    int32_t i = 0;                                      // EAX
    do {
        signed char c = (signed char)str[i];            // 00471ec9 MOV BL,[EAX+EDX]
        if (c == '\n' || c == '~') {                    // 00471ecc-1ed8 -> 0x00471f81
            str[i] = '\0';                              // 00471f81 MOV byte [EAX+EDX],0
            return i + 1;                               // 00471f85 INC EAX
        }
        if (c == '\t') {                                // 00471ede
            charWidth = font->glyphs[32].width * 4 + 4; // 00471ee3-1ef3
        } else if (c == ' ') {                          // 00471efc
            charWidth = font->glyphs[32].width;         // 00471f01-1f0a; INC at 00471f36
            ++charWidth;
        } else if (c > ' ') {                           // signed: 00471f13 JLE 0x00471f37
            charWidth = font->glyphs[(int32_t)c].width; // 00471f15-1f2f
            ++charWidth;
        }
        // else: charWidth keeps the PREVIOUS value (00471f13 JLE path)

        curWidth += charWidth;                          // 00471f3b ADD EDI,ESI
        if (curWidth >= maxWidth) {                     // 00471f3d-3f JGE 0x00471f50
            int32_t j = i;                              // 00471f52 MOV ESI,EAX
            if (j >= 0) {                               // 00471f50/54 TEST/JL -> 0x00471f66
                do {
                    signed char wc = (signed char)str[j]; // 00471f56 MOV CL,[ESI+EDX]
                    if (wc == ' ' || wc == '\t') {        // 00471f59-1f61
                        str[j] = '\0';                    // 00471f72
                        return j + 1;                     // 00471f76
                    }
                    --j;                                  // 00471f63 DEC ESI
                } while (j >= 0);                         // 00471f64 JNS 0x00471f56
            }
            str[i] = '\0';                                // 00471f66
            return i;
        }
        ++i;                                              // 00471f41 INC EAX
    } while (i < len);                                    // 00471f42-44 CMP/JL

    return len;                                           // 00471f46 MOV EAX,ECX
}
RE_REPLACE_SIG(0x00471ea0, CBitmapFont_WrapLineToWidth, "gfx2d", "5153895424");

// ===========================================================================
// 0x00471fa0  CBitmapFont_CountWrappedLines
// __fastcall(ECX = int font index, EDX = int maxWidth; stack const char *str),
// RET 0x4 (0x0047204d; single form).  Body 0x00471fa0..0x0047204d (173 B, asm
// lines 147260-147330) read IN FULL.  Counts word-wrapped lines by repeatedly
// running WrapLineToWidth over a LOCAL COPY of the string (frame 0x110,
// buffer at [ESP+0x20] = 240 usable bytes; the reply's 256 is safely larger -
// the game never passed strings that long, the copy is len+1 bytes via
// MOVSD/MOVSB 0x00471fc0..1fe2).
// 0047200e MOV EDX,[ESP+0x1c] + 00472023 MOV ECX,[ESP+0x18] before the CALL
// 0x00471ea0: Ghidra's C drops ECX/EDX - they ARE passed (the V070 table note
// for this batch is confirmed in the asm).  Reply matches; REPLY FIX none.
// ===========================================================================
int32_t __attribute__((fastcall)) CBitmapFont_CountWrappedLines(int32_t fontIdx, int32_t maxWidth, const char *str) {
    char localBuf[256];                                              // [ESP+0x20], 00471fc6
    strcpy(localBuf, str);                                           // 00471fb5-1fe2 (dead here, kept as original)
    int32_t totalLen = (int32_t)strlen(str);                         // 00471fe4-1fed (second scan)
    int32_t lineCount = 0;                                           // 00471fdb XOR EBX,EBX
    if (totalLen > 0) {                                              // 00471fee CMP / JLE 0x0047203f
        int32_t offset = 0;                                          // EBX
        do {
            strcpy(localBuf, str + offset);                          // 00471ff6-201c
            // PUSH buffer(00472022), ECX=fontIdx, EDX=maxWidth, CALL WrapLineToWidth
            offset += CBitmapFont_WrapLineToWidth(fontIdx, maxWidth, localBuf); // 00472027/2c
            ++lineCount;                                             // 00472036 INC ECX slot
        } while (offset < totalLen);                                 // 00472037-39 JL
    }
    return lineCount;                                                // 0047203f MOV EAX,[ESP+0x10]
}
RE_REPLACE_SIG(0x00471fa0, CBitmapFont_CountWrappedLines, "gfx2d", "81ec100100");

// ===========================================================================
// 0x00472050  CBitmapFont_ExtractWrappedLineByIndex
// __fastcall(ECX = int font index, EDX = int maxWidth; stack const char *str,
// char *outBuf, int lineIndex), RET 0xc (0x004720fe; single form).  Body
// 0x00472050..0x004720fe (174 B, asm lines 147332-147399) read IN FULL.
// Walks the same wrapping loop as CountWrappedLines (ECX/EDX re-fed to the
// WrapLineToWidth call at 0x004720be/c2) but stops once curLine > lineIndex,
// then strcpy(outBuf, localBuf) (004720ce-20f2).  Quirk kept: with an EMPTY
// str the loop is skipped (TEST/JLE 0x00472079) and outBuf gets the
// UNINITIALISED local buffer - this function has no pre-loop strcpy (unlike
// 0x00471fa0).  Reply matches; REPLY FIX none.
// ===========================================================================
void __attribute__((fastcall)) CBitmapFont_ExtractWrappedLineByIndex(int32_t fontIdx, int32_t maxWidth,
                                                                     const char *str, char *outBuf,
                                                                     int32_t lineIndex) {
    char localBuf[256];                                    // ESP_A+12.. (00472094 LEA EDX,[ESP+0x1c])
    int32_t totalLen = (int32_t)strlen(str);               // 00472065-6e
    int32_t offset = 0;                                    // 0047206f XOR EBX,EBX
    int32_t curLine = 0;                                   // 00472071 XOR EBP,EBP
    int32_t step = 0;                                      // EAX (0 before first ADD at 00472088)
    if (totalLen > 0) {                                    // 00472077 TEST / JLE 0x004720ce
        do {
            if (curLine > lineIndex) {                     // 0047207f CMP [ESP+0x128] / JG exit
                break;
            }
            offset += step;                                // 00472088 ADD EBX,EAX
            strcpy(localBuf, str + offset);                // 0047208a-20b7
            // PUSH buffer, ECX=fontIdx, EDX=maxWidth, CALL 0x00471ea0 (004720bd-20c2)
            step = CBitmapFont_WrapLineToWidth(fontIdx, maxWidth, localBuf);
            ++curLine;                                     // 004720c7 INC EBP
        } while (offset < totalLen);                       // 004720c8-2cc JL
    }
    strcpy(outBuf, localBuf);                              // 004720ce-20f2
}
RE_REPLACE_SIG(0x00472050, CBitmapFont_ExtractWrappedLineByIndex, "gfx2d", "81ec0c0100");

// ===========================================================================
// 0x00472110  CBitmapFont_HitTestCharIndexAtX
// __fastcall(ECX = int font index, EDX = const char *str; stack int targetX),
// RET 0x4 (0x0047219e; single form).  Body 0x00472110..0x0047219e (143 B, asm
// lines 147401-147473) read IN FULL; next function starts at 0x004721b0.
// Advances curX like MeasureStringWidth (signed char classes: 0x80+ and
// control chars other than \t/' ' add NOTHING at all - 00472160 JLE jumps
// past the width add, no "old charWidth" reuse as in WrapLineToWidth) and
// returns the index of the first char whose cumulated end EXCEEDS targetX
// (0047218a CMP EBP,ESI / JL return - targetX < curX, signed); -1 when the
// whole string is too short (OR EAX,0xffffffff at 0x00472197, also the empty
// string result, reached by the JZ at 0x0047211c).
// Reply matches; REPLY FIX none.
// ===========================================================================
int32_t __attribute__((fastcall)) CBitmapFont_HitTestCharIndexAtX(int32_t fontIdx, const char *str, int32_t targetX) {
    const BitmapFont *font = &g_BitmapFonts[fontIdx];   // ECX kept; *0x608 at 00472131 etc.
    signed char c = (signed char)*str;                  // 00472111 MOV BL,[EDX]
    int32_t curX = 0;                                   // 00472115 XOR ESI,ESI
    int32_t index = 0;                                  // 00472117 XOR EAX,EAX
    if (c == 0) {                                       // 00472119/211c JZ 0x00472197
        return -1;                                      // 00472197 OR EAX,0xffffffff
    }
    do {
        if (c == '\n' || c == '~') {                    // 00472122-122a -> 0x00472188
            curX = 0;                                   // 00472188 XOR ESI,ESI
        } else if (c == '\t') {                         // 0047212c
            curX = curX + font->glyphs[32].width * 4 + 4; // 00472140
        } else if (c == ' ') {                          // 00472146
            curX = curX + font->glyphs[32].width + 1;     // 0047215a
        } else if (c > ' ') {                           // signed: 00472160 JLE skips
            curX = curX + font->glyphs[(int32_t)c].width + 1; // 0047216e-2182
        }
        if (targetX < curX) {                           // 0047218a-8c JL return index
            return index;
        }
        c = (signed char)str[1];                        // 0047218e MOV BL,[EDX+1]
        ++index;                                        // 00472191 INC EAX
        ++str;                                          // 00472192 INC EDX
    } while (c != 0);                                   // 00472195 JNZ 0x00472122
    return -1;                                          // falls into 0x00472197
}
RE_REPLACE_SIG(0x00472110, CBitmapFont_HitTestCharIndexAtX, "gfx2d", "538a1a5556");
