// src/game/image_util.cpp - image load / pixel-format conversion / scale helpers,
// surface feather/tint/outline primitives, from decomp/aistudio_chunks/
// rebuild_replies/M044_reply.txt (milestone I29; all 3 chunks: 25 of 25 fns).
//
// Every RET n, sig byte, global address, struct offset and float constant in the
// comments below was read off decomp/strat_all.asm / live Ghidra output in THIS
// session (2026-10-30).  Status: builds + asm-checked; NOT yet run in game.
//
// Deviations from the reply are listed in RE_NOTES.md under "I29 chunk 1".

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>   // strcpy/strcat/memcpy in the chunk-2 dir + blit helpers

#include "../data/globals.h"
#include "strat.h"
#include "vfs.h"
#include "menu_widgets.h" // RECT (windows.h), FortFindData + CRT_FindFirst/Next/Close
#include "sprite.h"       // CSpriteSurface (0x3c) for the ctor at 0x00502ef0
#include "x87.h"          // H3 2026-11-14: ld/x87_ftol/x87_c0 for 0x00501300's FPU chains

// H1 (session 181): menu_widgets.h now names the 0x00502220 RE_FUNC macro
// Surface_SoftwareBlit - the name of the rebuilt function defined in this TU; the
// macro would clobber its definition and RE_REPLACE_SIG, so remove it here (same
// pattern as font.cpp's #undef Stratosphere_FatalErrorBox).
#undef Surface_SoftwareBlit

// ---------------------------------------------------------------------------
// CRT / error helpers (same guarded tokens as font.cpp).
// ---------------------------------------------------------------------------
#ifndef CRT_malloc
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
#ifndef CRT_sprintf
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#endif
#ifndef Explore_FatalErrorExit
#define Explore_FatalErrorExit RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x004ad770)
#endif
#ifndef NullSub_00403f60
#define NullSub_00403f60 RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x00403f60)
#endif
// g_SoundErrBuf (shared sprintf scratch, font.cpp:1202) comes from src/data/globals.h.

// "Cannot SafeLock surface" (0x0056e4a8, shown by fnctx for 0x00501300/1750/1a00):
// kStrCannotSafeLock is in src/data/globals.h.

// ---------------------------------------------------------------------------
// Pixel-format globals.  The three bit-count bytes are the same globals font.cpp
// names g_fmtSel_* (0x00500d80 CMPs bytes at 0x5b78c4/0x5b9a28/0x5ba2e0 with 6);
// 0x5bb3fc is the surface bpp WORD.  The mask trio is read by 0x00501300/1750:
// MOV EAX,[0x005bc4c0] (red), MOV ECX,[0x005bc4c4] (green),
// MOV DL,[0x005bc4c8] (blue byte), 0x00501530/0x00501546/0x0050154c read this
// session; g_lastBlitResult_5b3a50 = the DDraw HRESULT scratch (font.cpp:1163).
// All of these names are in src/data/globals.h.
// ---------------------------------------------------------------------------

// The wrapped-surface descriptor the game passes to its surface vtable
// (0x6c bytes; GetSurfaceDesc slot +0x58, Lock +0x64, Unlock +0x80 - the exact
// slots and push counts the font.cpp copies document, and the ones the asm of
// 0x00501300/1750/1a00 uses: CALL [EAX+0x58] with 2 pushes, CALL [+0x64] with 5
// pushes, CALL [+0x80] with 2 pushes).  In 0x00501300/1750/1a00 the STRIDE is
// taken from the GetSurfaceDesc copy (field +0x10, SAR'd by 1 to get pixels) and
// the bits pointer from the Lock copy (field +0x24) - e.g. 0x00501a00 reads
// [ESP+0x30]=descGds+0x10 at 0x00501ad9 and [ESP+0xb0]=descLock+0x24 there, and
// 0x00501750 reads [ESP+0x54]=descGds+0x10 at 0x005017e7, [ESP+0xd4]=
// descLock+0x24 at 0x005017ff.  Two separate structs, as in the original.
#pragma pack(push, 1)
typedef struct ImageSfcDesc {
    uint32_t size00;                   // +0x00 (0x6c written by the original)
    uint32_t flags04;                  // +0x04
    uint32_t height;                   // +0x08 (clamp source @0x00501a64)
    uint32_t width;                    // +0x0c (clamp source @0x00501a4c)
    uint32_t lPitch10;                 // +0x10 (stride bytes; SAR 1 -> pixels)
    uint32_t gap14[(0x24 - 0x14) / 4]; // +0x14..0x23
    uint32_t lpSurface;                // +0x24 (bits pointer from Lock)
    uint32_t gap28[(0x6c - 0x28) / 4]; // +0x28..0x67
} ImageSfcDesc;
#pragma pack(pop)
static_assert(offsetof(ImageSfcDesc, lPitch10) == 0x10, "lPitch10");
static_assert(offsetof(ImageSfcDesc, lpSurface) == 0x24, "lpSurface");
static_assert(sizeof(ImageSfcDesc) == 0x6c, "ImageSfcDesc");

typedef int32_t (__stdcall *SfcGetDescFn)(void *self, void *desc);           // RET 8
typedef int32_t (__stdcall *SfcLockFn)(void *self, void *rc, void *desc,
        uint32_t flags, void *hEvent);                                       // RET 0x14
typedef int32_t (__stdcall *SfcUnlockFn)(void *self, void *reserved);        // RET 8

static inline int32_t Sfc_GetDesc(void *surface, ImageSfcDesc *desc) {       // slot +0x58
    return ((SfcGetDescFn)((*(void ***)surface)[0x58 / 4]))(surface, desc);
}
static inline int32_t Sfc_Lock(void *surface, ImageSfcDesc *desc) {          // slot +0x64
    // pushes seen at 0x005017aa-0x005017ca: 0, 1, &desc, 0, self -> flags = 1
    // (DDLOCK_WAIT; DDLOCK_SURFACEMEMORYPTR is 0), rc = NULL, hEvent = NULL.
    return ((SfcLockFn)((*(void ***)surface)[0x64 / 4]))(surface, 0, desc, 1, 0);
}
static inline int32_t Sfc_Unlock(void *surface) {                            // slot +0x80
    return ((SfcUnlockFn)((*(void ***)surface)[0x80 / 4]))(surface, 0);
}

// Lock + fatal-error path shared by 0x00501300/1750/1a00: the HRESULT goes to
// 0x005b3a50 first (0x005013db, 0x005017cf, 0x00501ac1), then NullSub_00403f60
// with ECX = hr (0x005013e2/0x005017d6/0x00501ac8) and Strat_FatalError with
// ECX = 0x0056e4a8 (0x005013e9/0x005017dd/0x00501acf).  The original CONTINUES
// after FatalError (it never returns in practice); the rebuild matches.
static inline void Sfc_LockOrFail(void *surface, ImageSfcDesc *desc) {
    int32_t hr = Sfc_Lock(surface, desc);
    g_lastBlitResult_5b3a50 = hr;
    if (hr != 0) {
        NullSub_00403f60((const char *)(uintptr_t)hr);
        Explore_FatalErrorExit(kStrCannotSafeLock);
    }
}

// ===========================================================================
// 0x00500d10  ConvertSurfaceKeepLow5_00500d10
// __attribute__((fastcall)) ECX = pixel WORDs, EDX = columns, [ESP+4] = rows,
// RET 4 (sig "8b44240485" = the entry MOV EAX,[ESP+4]; TEST EAX).  In-place
// (v & 0x1f) | ((v & 0xffe0) << 1) per WORD; rows tested once, columns re-tested
// per row.  Canonical name/Ghidra rename from session 81 (font.cpp:2102 macro).
// ===========================================================================
void __attribute__((fastcall)) ConvertSurfaceKeepLow5_00500d10(
        uint16_t *pixels, int32_t columns, int32_t rows)
{
    if (rows <= 0) return;                                   // 0x00500d16 JLE
    for (int32_t y = rows; y > 0; --y) {
        if (columns > 0) {                                   // 0x00500d1d
            for (int32_t x = columns; x > 0; --x) {
                uint16_t v = *pixels;                        // 0x00500d23-0x00500d39
                *pixels = (uint16_t)((v & 0x1f) | ((v & 0xffe0) << 1));
                pixels++;
            }
        }
    }
}
RE_REPLACE_SIG(0x00500d10, ConvertSurfaceKeepLow5_00500d10, "video", "8b44240485");

// ===========================================================================
// 0x00500d50  ConvertSurfaceShiftAll_00500d50
// Same shape (ECX=pixels, EDX=columns, [ESP+4]=rows, RET 4, sig "8b44240485");
// shifts every WORD up one bit (SHL word ptr [ECX],0x1 at 0x00500d61).
// ===========================================================================
void __attribute__((fastcall)) ConvertSurfaceShiftAll_00500d50(
        uint16_t *pixels, int32_t columns, int32_t rows)
{
    if (rows <= 0) return;
    for (int32_t y = rows; y > 0; --y) {
        if (columns > 0) {
            for (int32_t x = columns; x > 0; --x) {
                *pixels = (uint16_t)(*pixels << 1);          // 0x00500d61
                pixels++;
            }
        }
    }
}
RE_REPLACE_SIG(0x00500d50, ConvertSurfaceShiftAll_00500d50, "video", "8b44240485");

// ===========================================================================
// 0x00500d80  ConvertColor1555ToNative16Bit
// __attribute__((fastcall)) ECX = 15-bit colour, plain RET (sig "5166894c24"
// = PUSH ECX; 66 89 4C 24 = the start of "MOV word [ESP+disp8],CX" (the disp8
// byte 0x00 is the 6th byte, outside the 5-byte sig) - the colour round-trips
// through a WORD slot, so the result is zero-extended).  Branches on the bit-count globals; same
// macro/prototype as menu.cpp:2227 and screens.cpp:576.
// ===========================================================================
uint16_t __attribute__((fastcall)) ConvertColor1555ToNative16Bit(uint16_t color)
{
    uint32_t val = color;                                    // 0x00500d84 word round-trip
    if (g_fmtSel_5b78c4 == 6) {                              // red has 6 bits
        return (uint16_t)((val & 0x3ff) | ((val & 0xfffffc00) << 1));
    }
    if (g_fmtSel_5b9a28 == 6) {                              // green has 6 bits
        return (uint16_t)((val & 0x1f) | ((val & 0xffffffe0) << 1));
    }
    if (g_fmtSel_5ba2e0 == 6) {                              // blue has 6 bits
        val <<= 1;
    }
    return (uint16_t)val;
}
RE_REPLACE_SIG(0x00500d80, ConvertColor1555ToNative16Bit, "video", "5166894c24");

// ===========================================================================
// 0x00500de0  Atlas8To16bpp_00500de0
// __attribute__((fastcall)) ECX = 8bpp index bytes, EDX = RGB24 palette, stack
// (columns, rows, dst) with RET 0xc.  Linear walk, no stride; dst =
// ((pal[3i] & 0xf8) << 5 | (pal[3i+1] & 0xf8)) << 2 | (pal[3i+2] >> 3).
// Canonical name/Ghidra rename from session 81 (font.cpp:2126 macro).
// ===========================================================================
void __attribute__((fastcall)) Atlas8To16bpp_00500de0(const uint8_t *indices,
        const uint8_t *palette, int16_t columns, int16_t rows, uint16_t *dst)
{
    if (rows <= 0) return;
    for (int32_t y = 0; y < (int32_t)rows; ++y) {
        if (columns > 0) {
            for (int32_t x = 0; x < (int32_t)columns; ++x) {
                uint32_t idx = *indices++;                   // zero-extended byte
                const uint8_t *rgb = &palette[idx * 3];
                *dst++ = (uint16_t)((((rgb[0] & 0xf8) << 5 | (rgb[1] & 0xf8)) << 2)
                                    | ((rgb[2] >> 3) & 0x1f));
            }
        }
    }
}
RE_REPLACE_SIG(0x00500de0, Atlas8To16bpp_00500de0, "video", "510fbf4424");

// ===========================================================================
// 0x00500e80  Load8BitMaskImageFromArchive
// __attribute__((fastcall)) ECX = chunk id, EDX = CDaveArchive, plain RET.
// Verified this session: GetOrLoadChunkData at 0x00500e8b keeps ECX/EDX; bpp
// byte at archive+0xb9 AND 0xf8 CMP 8 (0x00500e90-0x00500ebd); the CRT sprintf
// at 0x00500ed5 uses the EXACT exe format "Mask #%d is not an 8 bit image"
// (0x0056e568, fnctx `strings:` for this fn) into g_SoundErrBuf, then
// Explore_FatalErrorExit(g_SoundErrBuf) (0x00500ed-0xee2) and flow continues; the
// allocation is CRT_malloc 0x005230f0 (PUSH h*w+0x10 at 0x00500eed) - the
// reply wrote Mem_Alloc 0x00523420, wrong address; DecompressImageChunk is
// thiscall on archive+0x8a (LEA ECX,[ESI+0x8a] 0x00500efc) with EDX = img+0x10
// and the chunk data pushed; the chunk is released through CDaveDirEntry_-
// FreeChunk 0x004fe620 (thiscall, ECX = entries + id*0x1e, 0x00500f0b-0x00500f1a).
// ===========================================================================
uint8_t *__attribute__((fastcall)) Load8BitMaskImageFromArchive(
        int chunkIdx, CDaveArchive *archive)
{
    void *chunkData = CDaveArchive_GetOrLoadChunkData((int16_t)chunkIdx, archive);
    uint8_t bpp = archive->chunkHeader.bpp;                  // +0xb9
    int16_t height = archive->chunkHeader.height;            // +0xb2
    int16_t offsetX = archive->chunkHeader.offsetX;          // +0xb4
    int16_t offsetY = archive->chunkHeader.offsetY;          // +0xb6
    int16_t width = archive->chunkHeader.width;              // +0xb0

    if ((bpp & 0xf8) != 8) {                                 // 0x00500eb6-0x00500ec8
        CRT_sprintf(g_SoundErrBuf, "Mask #%d is not an 8 bit image", chunkIdx);
        Explore_FatalErrorExit(g_SoundErrBuf);                     // 0x00500edd-0x00500ee2
    }

    // 140l: 0x005063c0 tests maskRect right/bottom inclusively (mouseX > right, mouseY > bottom),
    // reading 1 row+1 col past h*w when mouse lands on maskOy+maskH (e.g. y=406). Pad a zeroed
    // guard row+1 byte so standalone matches 1998 SmartHeap MEM_ZEROINIT in strict mode instead of
    // reading random Windows LFH/heap metadata.
    uint32_t dataSize  = (uint32_t)height * (uint32_t)width;     // 0x00500ee7
    uint32_t guardSize = (getenv("STRAT_RE_SELFTEST") != NULL) ? 0u
                       : ((width > 0) ? ((uint32_t)width + 1u) : 1u);
    uint32_t allocSize = dataSize + 0x10u + guardSize;
    uint8_t *img = (uint8_t *)CRT_malloc(allocSize);             // 0x00500eee (NOT Mem_Alloc)
    if (guardSize > 0u) memset(img + 0x10u + dataSize, 0, guardSize);
    CDaveArchive_DecompressImageChunk(&archive->chunkHeader, img + 0x10,
                                      (const uint8_t *)chunkData);
    CDaveDirEntry_FreeChunk(&archive->entries[chunkIdx]);    // 0x00500f1a

    *(int32_t *)(img + 0x00) = (int32_t)width;               // 0x00500f2e
    *(int32_t *)(img + 0x04) = (int32_t)height;              // 0x00500f2b
    *(int32_t *)(img + 0x08) = (int32_t)offsetX;             // 0x00500f30
    *(int32_t *)(img + 0x0c) = (int32_t)offsetY;             // 0x00500f33
    return img;
}
RE_REPLACE_SIG(0x00500e80, Load8BitMaskImageFromArchive, "dave", "83ec105355");
// RE_SELFTEST_SKIP(0x00500e80): (M136ac s531, asm read this session) needs a
// live CDaveArchive: entry lookup CALL 0x004fe480 at 0x00500e8b, chunk-data
// seek CALL 0x004fe690 (ECX = archive+0x8a) at 0x00500f06 and payload read
// CALL 0x004fe620 (from archive+0xe0) at 0x00500f1a - that stream chain is
// the open Q77 LZH bitstream gap (same reason SpriteSheet_Load3/Load4 and
// 0x00502f80 stay skipped). The format-mismatch arm (AND DL,0xf8/CMP DL,8 at
// 0x00500eb6/0x00500ebd) runs CRT printf CALL 0x00528320 at 0x00500ed5 then
// Explore_FatalErrorExit CALL 0x004ad770 at 0x00500ee2 (kills the process).

// ===========================================================================
// 0x00500f40  Load16BitImageFromArchive
// __attribute__((fastcall)) ECX = chunk id, EDX = CDaveArchive, plain RET
// (screens.cpp:553 macro, call-site RET proof 0x004fc0e4).  bpp is read as a
// BYTE then MOVSX'd and SAR'd by 3 (bytes-per-pixel); the palette index is
// chunkHeader+0xca checked == -1.  The three error strings are the EXE texts
// (Ghidra list_strings this session): "Image #%d is not an 8 bit image"
// (0x0056e5b4), "Cannot find a palette for Mart image #%d" (0x0056e588) - both
// run NullSub_0x00403f60 and CONTINUE, matching the asm.  Allocs/frees:
// CRT_malloc 0x005230f0 / Mem_Free 0x00523220 (the reply's Mem_Alloc is
// the wrong allocator, 0x00523420).
// ===========================================================================
uint8_t *__attribute__((fastcall)) Load16BitImageFromArchive(
        int chunkIdx, CDaveArchive *archive)
{
    void *chunkData = CDaveArchive_GetOrLoadChunkData((int16_t)chunkIdx, archive);
    int16_t offsetX = archive->chunkHeader.offsetX;
    int16_t height = archive->chunkHeader.height;
    int16_t width = archive->chunkHeader.width;
    int16_t offsetY = archive->chunkHeader.offsetY;
    int8_t bppVal = (int8_t)archive->chunkHeader.bpp;        // MOVSX byte

    uint32_t allocSize = (uint32_t)height * (uint32_t)width * 2 + 0x10;
    int bppShifted = bppVal >> 3;                            // SAR 3

    uint8_t *rawImg = (uint8_t *)CRT_malloc(allocSize);
    CDaveArchive_DecompressImageChunk(&archive->chunkHeader, rawImg + 0x10,
                                      (const uint8_t *)chunkData);
    CDaveDirEntry_FreeChunk(&archive->entries[chunkIdx]);

    if (g_wPixelBpp_5bb3fc == 8 && bppShifted > 1) {
        CRT_sprintf(g_SoundErrBuf, "Image #%d is not an 8 bit image", chunkIdx);
        NullSub_00403f60(g_SoundErrBuf);                     // flow continues
    }

    uint8_t *outImg = rawImg;
    if (bppShifted == 1 && g_wPixelBpp_5bb3fc != 8) {
        uint8_t *palette = (uint8_t *)CRT_malloc(0x300);
        uint8_t *newImg = (uint8_t *)CRT_malloc(allocSize);
        int16_t palIdx = archive->chunkHeader.paletteChunkIdx; // +0xca
        if (palIdx == -1) {
            CRT_sprintf(g_SoundErrBuf, "Cannot find a palette for Mart image #%d", chunkIdx);
            NullSub_00403f60(g_SoundErrBuf);                 // flow continues
        } else {
            CDaveArchive_LoadPaletteChunk(palette, palIdx, archive);
        }
        Atlas8To16bpp_00500de0(rawImg + 0x10, palette, width, height,
                               (uint16_t *)(newImg + 0x10));
        Mem_Free(rawImg);
        Mem_Free(palette);
        outImg = newImg;
    }

    *(int32_t *)(outImg + 0x00) = (int32_t)width;
    *(int32_t *)(outImg + 0x04) = (int32_t)height;
    *(int32_t *)(outImg + 0x08) = (int32_t)offsetX;
    *(int32_t *)(outImg + 0x0c) = (int32_t)offsetY;

    if (g_wPixelBpp_5bb3fc == 16) {                          // tail re-packing
        uint16_t *px = (uint16_t *)(outImg + 0x10);
        if (g_fmtSel_5b78c4 == 6) {
            for (int32_t y = height; y > 0; --y)
                for (int32_t x = width; x > 0; --x) {
                    *px = (uint16_t)((*px & 0x3ff) | ((*px & 0xfc00) << 1));
                    px++;
                }
        } else if (g_fmtSel_5b9a28 == 6) {
            for (int32_t y = height; y > 0; --y)
                for (int32_t x = width; x > 0; --x) {
                    *px = (uint16_t)((*px & 0x1f) | ((*px & 0xffe0) << 1));
                    px++;
                }
        } else if (g_fmtSel_5ba2e0 == 6) {
            for (int32_t y = height; y > 0; --y)
                for (int32_t x = width; x > 0; --x) {
                    *px = (uint16_t)(*px << 1);
                    px++;
                }
        }
    }
    return outImg;
}
RE_REPLACE_SIG(0x00500f40, Load16BitImageFromArchive, "dave", "83ec1c5355");
// RE_SELFTEST_SKIP(0x00500f40): (M136ac s531, asm read this session) same live
// CDaveArchive chain as 0x00500e80: CALL 0x004fe480 at 0x00500f4b, CALL
// 0x004fe690 at 0x00500fb2, payload CALL 0x004fe620 at 0x00500fc6, and the
// 15-bit-palette arm reads a SECOND chunk via CALL 0x004fe0a0 at 0x0050103e
// (archive+0xca != -1) - all on the open Q77 LZH bitstream gap. The
// bpp-mismatch / palette-missing arms run CRT printf CALL 0x00528320 at
// 0x00500fe5/0x00501050. st_sprite.cpp:349 already refuses the same reason.

// ===========================================================================
// 0x00501170  Scale8BitImageNearest
// __attribute__((fastcall)) ECX = src bytes, DX = width delta (stored as a WORD
// at the entry, MOVSX'd back at 0x005011ab - 0x00501188 MOV [ESP+0x10],DX),
// stack (param_1, param_2, param_3) int16-read (sig "83ec0c0fbf"), RET 0xc.
// Mapping verified this session off 0x00501170-0x00501215: gate/outer counter/
// threshold = param_1, accumY init/+ = param_3, accumX init/+ = param_2; the
// destination is CRT_malloc 0x005230f0 sized param_3*param_2 (IMUL 0x00501185,
// CALL 0x0050118e - the reply's Mem_Alloc is the wrong allocator).
// ===========================================================================
uint8_t *__attribute__((fastcall)) Scale8BitImageNearest(const uint8_t *src,
        int16_t widthDelta, int16_t param_1, int16_t param_2, int16_t param_3)
{
    uint8_t *dst = (uint8_t *)CRT_malloc((uint32_t)param_3 * (uint32_t)param_2);
    int32_t dstIdx = 0;
    int32_t srcOffset = 0;
    int32_t accumY = (int32_t)param_3;
    int32_t outerCount = (int32_t)param_1;

    if (outerCount > 0) {                                    // 0x005011a7 JLE
        int32_t dx = (int32_t)widthDelta;
        do {
            srcOffset += dx;                                 // 0x005011b9
            if (accumY >= (int32_t)param_1) {                // 0x005011bb JL
                do {
                    int32_t accumX = (int32_t)param_2;       // 0x005011bf
                    srcOffset -= dx;                         // 0x005011c4
                    if (dx > 0) {                            // 0x005011c6 JLE
                        for (int32_t i = dx; i > 0; --i) {
                            while (accumX >= dx) {           // 0x005011ce
                                dst[dstIdx++] = src[srcOffset]; // 0x005011d2-0x005011da
                                accumX -= dx;
                            }
                            accumX += (int32_t)param_2;      // 0x005011e4
                            srcOffset++;                     // 0x005011ea
                        }
                    }
                    accumY -= (int32_t)param_1;              // 0x005011fb
                } while (accumY >= (int32_t)param_1);        // 0x00501203 JGE
            }
            accumY += (int32_t)param_3;                      // 0x0050120a
            --outerCount;                                    // 0x00501210
        } while (outerCount != 0);                           // 0x00501219
    }
    return dst;
}
RE_REPLACE_SIG(0x00501170, Scale8BitImageNearest, "video", "83ec0c0fbf");

// ===========================================================================
// 0x00501230  Scale16BitImageNearest
// Same parameter mapping as 0x00501170 (gate/threshold/outer = param_1 verified
// at 0x0050125c-0x00501278, accumX = param_2 at 0x0050127a, accumY init/+ =
// param_3 at 0x0050123c/0x005012d3, dx = MOVSX of the saved WORD DX at
// 0x00501245/0x0050126d), RET 0xc; dest = CRT_malloc 0x005230f0 sized
// param_3*param_2*2 (IMUL+SHL 0x00501248-0x0050124f), WORD copies.
// ===========================================================================
uint16_t *__attribute__((fastcall)) Scale16BitImageNearest(const uint16_t *src,
        int16_t widthDelta, int16_t param_1, int16_t param_2, int16_t param_3)
{
    uint16_t *dst = (uint16_t *)CRT_malloc((uint32_t)param_3 * (uint32_t)param_2 * 2);
    int32_t dstIdx = 0;
    int32_t srcOffset = 0;
    int32_t accumY = (int32_t)param_3;
    int32_t outerCount = (int32_t)param_1;

    if (outerCount > 0) {
        int32_t dx = (int32_t)widthDelta;
        do {
            srcOffset += dx;                                 // 0x00501274
            if (accumY >= (int32_t)param_1) {                // 0x00501276 JL
                do {
                    int32_t accumX = (int32_t)param_2;       // 0x0050127a
                    srcOffset -= dx;                         // 0x0050127f
                    if (dx > 0) {                            // 0x00501281 JLE
                        const uint16_t *srcPtr = src + srcOffset; // 0x00501289
                        srcOffset += dx;                     // 0x0050128e-0x00501290
                        for (int32_t i = dx; i > 0; --i) {
                            if (accumX >= dx) {              // 0x00501294 JL
                                uint16_t *dstPtr = dst + dstIdx; // 0x00501298-0x0050129c
                                do {
                                    accumX -= dx;            // 0x005012a2
                                    *dstPtr++ = *srcPtr;     // 0x0050129f/0x005012a4
                                    dstIdx++;
                                } while (accumX >= dx);      // 0x005012ad JGE
                            }
                            accumX += (int32_t)param_2;      // 0x005012b3-0x005012b8
                            srcPtr++;                        // 0x005012ba
                        }
                    }
                    accumY -= (int32_t)param_1;              // 0x005012c4-0x005012c9
                } while (accumY >= (int32_t)param_1);        // 0x005012d1 JGE
            }
            accumY += (int32_t)param_3;                      // 0x005012d3-0x005012d8
            --outerCount;                                    // 0x005012de
        } while (outerCount != 0);                           // 0x005012e7
    }
    return dst;
}
RE_REPLACE_SIG(0x00501230, Scale16BitImageNearest, "video", "83ec140fbf");

// ===========================================================================
// 0x00501300  BlendImageFeatherEdgesOntoSurface
// __attribute__((fastcall)) ECX = dst surface, EDX = src surface, stack
// (const RECT *rc, float alpha), RET 8 (frames: SUB ESP,0x208, two 0x6c descs;
// GetSurfaceDesc on BOTH surfaces first, result ignored, then Lock on dst then
// src; both Locks push flags = 1 only).  Replaces the old screens.cpp:555 name
// "BlitSurfaceScaled" (call site 0x004fc293).
//
// Corrections vs the reply, both proven in asm this session:
//  - effAlpha selects the MAX of the two ramps: at 0x005014f4 FCOM ST0,ST1 /
//    FNSTSW / TEST AH,0x1 / JZ->FLD ST0 (alphaX >= alphaY keeps alphaX) else
//    FLD ST1 (alphaX < alphaY or NaN picks... ST1).  (x87 FCOM sets C0 when
//    ST0 < ST1 or unordered; unordered therefore takes ST1 = alphaY.)
//  - the 0x3e0 chroma-key skip tests the DESTINATION pixel: 0x00501503 MOV
//    CX,[EBP] where EBP is the destination pixel pointer (the blend result is
//    stored through it at 0x005015fc MOV [EBP],DI).  effAlpha <= 0.0 skips too
//    (0x00501512 FCOM [0x0053daa0] = 0.0f, TEST AH,0x41, JNZ skip).
// Blend per component (0x005015ac-0x005015fc, __ftol at 0x005283d0):
//   out = (__ftol((src-dst)*effAlpha_80) + __ftol((dst-src)*invAlpha_80)
//         + src + dst) >> 1, packed ((r << greenBits) | g) << blueBits | b.
//   H3 (session 194): effAlpha/invAlpha are 80-bit registers (FMUL ST2/ST1), see
//   the loop body comments; the conversions are CALL __ftol (truncate), not FIST.
// Ramp step constant 0x0053da9c = 0.02f, clamp 0x0053daa0 = 0.0f, upper ramp
// FSUB 0x0053daa4 = -0.02f (Ghidra read_memory of 0x0053da94 this session).
// ===========================================================================
void __attribute__((fastcall)) BlendImageFeatherEdgesOntoSurface(
        void *dstSurface, void *srcSurface, const RECT *rc, float alpha)
{
    ImageSfcDesc dstGds, srcGds, dstLock, srcLock;
    dstGds.size00 = 0x6c;                                    // 0x0050133c
    srcGds.size00 = 0x6c;                                    // 0x00501340
    // GetSurfaceDesc BEFORE either Lock; results ignored (0x00501347, 0x00501355).
    Sfc_GetDesc(dstSurface, &dstGds);
    Sfc_GetDesc(srcSurface, &srcGds);

    // A917a: width/height and every bound are UNSIGNED: 0x00501382/0x00501390 SHR the
    // halves, gates TEST EAX,EAX/JBE at 0x0050143c+42 and TEST EDI,EDI/JBE at
    // 0x005014a1+ab, JNC at 0x00501460/0x005014bb, loop bottoms CMP/JC at
    // 0x005016de+e4 and 0x0050170c+18.
    uint32_t width  = (uint32_t)(rc->right - rc->left);      // 0x0050136a-0x00501377
    uint32_t height = (uint32_t)(rc->bottom - rc->top);
    uint32_t halfWidth  = width >> 1;                        // 0x00501382 SHR
    uint32_t halfHeight = height >> 1;                       // 0x00501390 SHR

    dstLock.size00 = 0x6c;                                   // 0x005013b4-ish
    Sfc_LockOrFail(dstSurface, &dstLock);
    srcLock.size00 = 0x6c;                                   // 0x005013cf
    Sfc_LockOrFail(srcSurface, &srcLock);

    // Stride from the GetSurfaceDesc copy (+0x10, SAR 1 -> pixels), bits from
    // the Lock copy (+0x24): 0x005013f3/0x0050140b (src), 0x00501417/0x00501420
    // (dst), matching the 0x00501750/0x00501a00 pattern.
    int pitchDst = (int)dstGds.lPitch10;
    int pitchSrc = (int)srcGds.lPitch10;
    uint16_t *dstRow = (uint16_t *)((uint8_t *)dstLock.lpSurface
                                    + (size_t)rc->top * (size_t)(pitchDst >> 1) * 2
                                    + (size_t)rc->left * 2);
    uint16_t *srcRow = (uint16_t *)((uint8_t *)srcLock.lpSurface
                                    + (size_t)rc->top * (size_t)(pitchSrc >> 1) * 2
                                    + (size_t)rc->left * 2);

    // H3 (session 194, 2026-11-14): alphaY lives in an x87 register (ST(1) during
    // the x loop) for the whole row ramp - 0x00501462/0x00501490 FSUB mem and
    // 0x00501468 FCOM mem work on the 80-bit value, the clamp does FSTP ST0 (drop)
    // + FLD dword [0.0f] (0x00501477/0x00501484): NO FSTP dword anywhere, so the
    // ramp accumulates at 80-bit. alphaX restarts from the float ARG slot every row
    // (FLD dword [ESP+0x220] at 0x00501496, the arg is still a float at the ABI
    // boundary) and lives in ST(0) the same way. effAlpha (FCOM ST0,ST1 + FLD ST0/
    // ST1 at 0x005014f4-0x00501501) and invAlpha (FLD 1.0f + FSUB ST0,ST1 at
    // 0x00501528/0x0050152e) are kept on the stack for all three channel blends:
    // after the pushes the stack is [invAlpha, effAlpha, alphaX, alphaY], and each
    // channel does FILD diff / FMUL ST2 (effAlpha) / CALL __ftol then FILD diff2 /
    // FMUL ST1 (invAlpha) / CALL __ftol (0x005015bc-0x005015d5, 0x0050160e-
    // 0x0050162b, 0x00501672-0x0050168f). The old `float` locals rounded every ramp
    // step to 24-bit and the bare (int) casts FIST-rounded (nearest) instead of
    // __ftol truncating -> all now `ld` + x87_ftol.
    // The clamp gate is TEST AH,0x1 (0x00501470/0x005014cb) = C0 = "a < 0 OR
    // unordered", so a NaN ramp value clamps to 0.0f: x87_c0 form, not `<`.
    ld alphaY = (ld)alpha;
    uint32_t limitY = 0;
    if (height != 0) {                                       // 0x0050143c/0x00501442 JBE
        for (uint32_t y = 0; y < height; ++y) {              // 0x0050170c CMP/JC unsigned
            if (y < halfHeight) {                            // 0x00501452/0x00501460 JNC
                alphaY -= 0.02f;                             // FSUB [0x0053da9c]=0.02f
                if (x87_c0(alphaY, 0.0f)) {                  // FCOM [0x0053daa0] TEST AH,0x1
                    if (limitY == 0) limitY = halfHeight * 2 - y; // 0x0050147b LEA/SUB
                    alphaY = 0.0f;                           // FLD [0x0053daa0]
                }
            } else if (limitY < y) {                         // 0x0050148c JBE
                alphaY -= -0.02f;                            // FSUB [0x0053daa4]=-0.02f
            }

            ld alphaX = (ld)alpha;
            uint32_t limitX = 0;
            uint16_t *pDst = dstRow, *pSrc = srcRow;
            if (width != 0) {                                // 0x005014a1/0x005014ab JBE
                for (uint32_t x = 0; x < width; ++x) {       // 0x005016de CMP/JC unsigned
                    if (x < halfWidth) {                     // 0x005014b7 JNC
                        alphaX -= 0.02f;                     // FSUB [0x0053da9c]
                        if (x87_c0(alphaX, 0.0f)) {          // FCOM [0x0053daa0] TEST AH,0x1
                            if (limitX == 0) limitX = halfWidth * 2 - x; // 0x005014d6 ADD/SUB
                            alphaX = 0.0f;                   // FLD [0x0053daa0]
                        }
                    } else if (limitX < x) {                 // 0x005014ea JBE
                        alphaX -= -0.02f;                    // FSUB [0x0053daa4]
                    }

                    // 0x005014f4: FCOM ST0(alphaX),ST1(alphaY); C0=0 (alphaX >=
                    // alphaY, ordered) keeps ST0, anything else (ST0 < ST1 or
                    // unordered) loads ST1 -> "greater-or-equal keeps X" form.
                    ld effAlpha = (alphaX >= alphaY) ? alphaX : alphaY;
                    uint16_t dstPx = *pDst;                  // 0x00501503 MOV CX,[EBP]
                    if (dstPx != 0x3e0 && effAlpha > 0.0f) { // 0x00501507/0x00501512
                        uint16_t srcPx = *pSrc;
                        ld invAlpha = 1.0f - effAlpha;       // 0x00501528/0x0050152e
                        uint8_t shiftR = g_fmtSel_5ba2e0 + g_fmtSel_5b9a28; // +0x1a 0x00501523
                        uint8_t shiftG = g_fmtSel_5ba2e0;    // +0x1b 0x0050153f

                        // A917a: every channel lives in a BYTE slot (0x00501552/0x0050156e/
                        // 0x0050157c/0x0050158d/0x005015b8/0x005015b0 MOV byte [ESP+..],AL;
                        // reloads AND 0xff at 0x00501568/0x005015a4/0x00501600/0x00501652/
                        // 0x00501662) and each sum is accumulated byte-wide
                        // (0x005015e2/e8/f0 ADD BL,AL/DL/CL, 0x005015f2 SHR BL,0x1; green
                        // 0x00501634/3e/40 + 0x00501646 SHR CL,0x1; blue 0x0050169c/a2/a7 +
                        // 0x005016ad SHR CL,0x1) - bit 8 of the int sums never survives, so
                        // >>1 is an unsigned 8-bit shift.
                        uint8_t rDst = (uint8_t)((dstPx & g_RedMask_5bc4c0) >> shiftR);
                        uint8_t gDst = (uint8_t)((dstPx & g_GreenMask_5bc4c4) >> shiftG);
                        uint8_t bDst = (uint8_t)(dstPx & g_BlueMask_5bc4c8);

                        uint8_t rSrc = (uint8_t)((srcPx & g_RedMask_5bc4c0) >> shiftR);
                        uint8_t gSrc = (uint8_t)((srcPx & g_GreenMask_5bc4c4) >> shiftG);
                        uint8_t bSrc = (uint8_t)(srcPx & g_BlueMask_5bc4c8);

                        // (uint8_t)(__ftol(diff1*eff80) + __ftol(diff2*inv80) + src + dst) >> 1
                        // (0x005015ac-0x005015fc: FILD/FMUL ST2 then FMUL ST1,
                        // __ftol 0x005283d0 each; MOV BL,AL at 0x005015c9 truncates the
                        // first product to a byte before the ADDs).
                        int r1 = (int)rSrc - (int)rDst, r2 = (int)rDst - (int)rSrc;
                        uint8_t rBlended = (uint8_t)(x87_ftol((ld)r1 * effAlpha)
                                                     + x87_ftol((ld)r2 * invAlpha)
                                                     + rSrc + rDst);
                        uint8_t rOut = rBlended >> 1;

                        int g1 = (int)gSrc - (int)gDst, g2 = (int)gDst - (int)gSrc;
                        uint8_t gBlended = (uint8_t)(x87_ftol((ld)g1 * effAlpha)
                                                     + x87_ftol((ld)g2 * invAlpha)
                                                     + gSrc + gDst);
                        uint8_t gOut = gBlended >> 1;

                        int b1 = (int)bSrc - (int)bDst, b2 = (int)bDst - (int)bSrc;
                        uint8_t bBlended = (uint8_t)(x87_ftol((ld)b1 * effAlpha)
                                                     + x87_ftol((ld)b2 * invAlpha)
                                                     + bSrc + bDst);
                        uint8_t bOut = bBlended >> 1;

                        *pDst = (uint16_t)(
                            (((((uint16_t)rOut << g_fmtSel_5b9a28) | gOut)
                              << g_fmtSel_5ba2e0) | bOut));   // 0x0050164c/0x005016b1 SHL
                    }
                    pSrc++;
                    pDst++;
                }
            }
            // A917a: row advance 0x005016f9/0x005016fb SAR pitch,0x1 then 0x005016fd/
            // 0x00501705 LEA [prev + pitch*0x2] - a uint16_t* step of pitch>>1 elements.
            srcRow += (pitchSrc >> 1);
            dstRow += (pitchDst >> 1);
        }
    }

    Sfc_Unlock(dstSurface);                                  // 0x0050171e-ish
    Sfc_Unlock(srcSurface);
}
RE_REPLACE_SIG(0x00501300, BlendImageFeatherEdgesOntoSurface, "video", "81ec080200");

// ===========================================================================
// 0x00501750  TintSurfaceRectWithFeather
// __attribute__((fastcall)) ECX = surface, EDX = const RECT *, stack float
// maxTint, RET 4 (sig "81ec0c0100" = SUB ESP,0x10c; rc fields at
// 0x0050178e-0x005017ab, alpha at [E+4] read by FCOM/FSUB at 0x005017fc+).
// Same feather skeleton as 0x00501300 but: the ramps start at tintY = 0.0
// (FLD [0x0053daa0] once, 0x005017f3) and tintX = 0.1 (FLD [0x0053daac] per
// row, 0x0050186b), step +/-0.1f ([0x0053daa8] = -0.1f, [0x0053daac] = 0.1f -
// Ghidra read_memory 0x0053da94 this session), and they clamp at maxTint
// (FCOM [E+4], clamp block 0x00501843-0x00501859) instead of at 0.
// The ramps NEVER feed the multiply: each non-key pixel is scaled by the
// constant (1.0f - maxTint) - FLD [0x0053da98] (1.0f) / FSUB [E+4] at
// 0x005018f6/0x005018fc, then three FILD + FMUL ST1 + __ftol products.  The
// 0x3e0 skip test reads the surface pixel itself (0x005018c6 CMP AX,0x3e0 on
// [ESI]).  Unpack with the mask globals (0x005018d0/0x005018d6/0x00501907),
// repack r<<greenBits | g, <<blueBits | b (0x00501960/0x00501984 SHL).
// ===========================================================================
void __attribute__((fastcall)) TintSurfaceRectWithFeather(
        void *surface, const RECT *rc, float maxTint)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x00501787
    Sfc_GetDesc(surface, &gds);                              // 0x0050178b (ignored)

    uint32_t width  = (uint32_t)(rc->right - rc->left);      // 0x0050178e-0x005017a7
    uint32_t height = (uint32_t)(rc->bottom - rc->top);
    uint32_t halfWidth  = width >> 1;                        // 0x0050179f SHR (unsigned)
    uint32_t halfHeight = height >> 1;                       // 0x005017ba SHR (unsigned)

    lck.size00 = 0x6c;                                       // 0x005017c3
    Sfc_LockOrFail(surface, &lck);

    uint16_t *row = (uint16_t *)((uint8_t *)lck.lpSurface    // +0x24 0x005017ff
                                 + (size_t)rc->top * (size_t)(gds.lPitch10 >> 1) * 2
                                 + (size_t)rc->left * 2);    // 0x005017e7-0x0050180c

    // H3 (2026-11-14, asm THIS session): tintY/tintX live in x87 ST(0) end-to-end -
    // FLD once (0x005017f3) / once per row (0x0050186b), FSUB dword mem, the clamp is
    // FSTP ST0 + FLD [E+4]; the only pops are FSTP ST0 at the row/loop ends
    // (0x0050198a/b9/c5/e0). No FSTP dword spill: the ramps are 80-bit (ld), never float.
    // 0x00501841/189f: FCOM [ESP+0x120]; FNSTSW; TEST AH,0x41; JNZ skip - the clamp runs
    // only when tintY > maxTint ORDERED (NaN or <= skips, same as the C > on a ld).
    ld tintY = (ld)0.0f;                                     // FLD [0x0053daa0]
    uint32_t limitY = 0;
    if (height != 0) {                                       // TEST EAX,EAX / JBE 0x00501811/0x00501817
        for (uint32_t y = 0; y < height; ++y) {              // INC ECX / CMP / JC 0x005019ab-0x005019bb
            if (y < halfHeight) {                            // CMP/JNC 0x0050182b (unsigned)
                tintY -= (ld)-0.1f;                          // FSUB [0x0053daa8]
                if (tintY > (ld)maxTint) {                   // FCOM [E+4], skip when <= or NaN
                    if (limitY == 0) limitY = halfHeight * 2 - y; // LEA [EDX+EDX];SUB 0x00501849/4c
                    tintY = (ld)maxTint;                     // FSTP ST0 (0x00501845) + FLD [E+4] (0x00501852)
                }
            } else if (limitY < y) {                         // CMP/JBE 0x0050185b (unsigned)
                tintY -= (ld)0.1f;                           // FSUB [0x0053daac]
            }

            ld tintX = (ld)0.1f;                             // FLD [0x0053daac] per row (0x0050186b)
            uint32_t limitX = 0;
            uint16_t *px = row;
            if (width != 0) {                                // TEST/JBE 0x00501877/0x00501879
                for (uint32_t x = 0; x < width; ++x) {       // INC EBP / CMP / JC 0x00501995-0x0050199b
                    if (x < halfWidth) {                     // CMP/JNC 0x00501889 (unsigned)
                        tintX -= (ld)-0.1f;                  // FSUB [0x0053daa8] (0x0050188d)
                        if (tintX > (ld)maxTint) {           // FCOM/TEST AH,0x41/JNZ (0x00501893-9f)
                            if (limitX == 0) limitX = halfWidth * 2 - x; // LEA/SUB 0x005018a7/aa
                            tintX = (ld)maxTint;             // FSTP ST0 (0x005018a3) + FLD [E+4] (0x005018b0)
                        }
                    } else if (limitX < x) {                 // CMP/JBE 0x005018b9 (unsigned)
                        tintX -= (ld)0.1f;                   // FSUB [0x0053daac] (0x005018bd)
                    }

                    if (*px != 0x3e0) {                      // 0x005018c6 JZ skip
                        uint8_t shiftR = g_fmtSel_5ba2e0 + g_fmtSel_5b9a28; // +0x13/+0x1a
                        uint8_t shiftG = g_fmtSel_5ba2e0;
                        // each channel truncated to a BYTE before FILD dword [ESP+0x14]:
                        // r 0x0050190e MOV byte [ESP+0x40],DL + 0x0050192d AND EDX,0xff;
                        // g 0x00501903 MOV byte [ESP+0x3c],AL + 0x0050194d AND EAX,0xff;
                        // b 0x005018f4/0x0050190c byte AND BlueMask + 0x00501912 AND ECX,0xff
                        uint32_t r = (uint8_t)((*px & g_RedMask_5bc4c0) >> shiftR);
                        uint32_t g = (uint8_t)((*px & g_GreenMask_5bc4c4) >> shiftG);
                        uint32_t b = (uint8_t)(*px & g_BlueMask_5bc4c8);

                        // factor = 1.0f - maxTint in 80-bit (FLD [0x0053da98] / FSUB [E+4]
                        // 0x005018f6/0x005018fc), ST(1) across all three products, popped by
                        // FSTP ST0 at 0x0050198a - never a float local.
                        ld factor = (ld)1.0f - (ld)maxTint;
                        // FILD int / FMUL ST1 -> CALL 0x005283d0 __ftol (TRUNCATES, not the
                        // C cast's nearest), results kept low-byte only:
                        // b 0x0050191c-2b MOV BL,AL; r 0x00501937-42 MOVZX DI,AL; g 0x0050195c-6f MOV CL,AL
                        uint8_t bOut = (uint8_t)x87_ftol((ld)b * factor);
                        uint8_t rOut = (uint8_t)x87_ftol((ld)r * factor);
                        uint8_t gOut = (uint8_t)x87_ftol((ld)g * factor);

                        *px = (uint16_t)(((((uint16_t)rOut << g_fmtSel_5b9a28) | gOut)
                                          << g_fmtSel_5ba2e0) | bOut);
                    }
                    px++;
                }
            }
            // M144-17: the advance MASKS bit 0 of the pitch - 005019a1 `8b442454
            // MOV EAX,[ESP+0x54]` (= GDS +0x10), 005019a9 `d1f8 SAR EAX,0x1`,
            // 005019ac `8d3442 LEA ESI,[EDX + EAX*0x2]` = row + ((pitch>>1)*2)
            // = row + (pitch & ~1). The initial row start does the same SAR
            // (0x005017ed), so an ODD gds.lPitch10 made the old `+ gds.lPitch10`
            // drift one byte further per row than the 1998 code (review 144-17).
            row = (uint16_t *)((uint8_t *)row
                               + (size_t)(((int32_t)gds.lPitch10 >> 1) * 2)); // 0x005019a1-ac
        }
    }
    Sfc_Unlock(surface);                                     // 0x005019cd
}
RE_REPLACE_SIG(0x00501750, TintSurfaceRectWithFeather, "video", "81ec0c0100");

// ===========================================================================
// 0x005019f0  CDaveArchive_ClearDirectoryPointers
// __thiscall ECX = CDaveArchive, plain RET; zeroes entries (+0xe0) and
// currentEntry (+0xe4).  Sig "33c08981e0" = XOR EAX,EAX; MOV [ECX+0xe0],EAX.
// ===========================================================================
void __attribute__((thiscall)) CDaveArchive_ClearDirectoryPointers(
        CDaveArchive *self)
{
    self->entries = NULL;                                    // +0xe0
    self->currentEntry = NULL;                               // +0xe4
}
RE_REPLACE_SIG(0x005019f0, CDaveArchive_ClearDirectoryPointers, "dave", "33c08981e0");

// ===========================================================================
// 0x00501a00  Draw16BitOutlineBox
// __attribute__((fastcall)) ECX = surface, EDX = colour WORD (0x00501a0b MOV
// SI,DX), stack: RECT by value ([E+4..0x13]) + int16 thickness at [E+0x14]
// (MOVSX word at 0x00501af8/0x00501b71/0x00501b92), RET 0x14 (c2 14 00 at
// 0x00501be7).  Clamps left/top to >= 0 and right/bottom to the GetSurfaceDesc
// width/height (+0x0c/+0x08, 0x00501a45-0x00501a75), swaps out-of-order edges
// (0x00501a75-0x00501a9c), then draws the two horizontal edges for `thickness`
// rows (0x00501b0c JLE skips when thickness <= 0) and the two vertical edges,
// `thickness` WORDs wide, per row over y2-y1 rows (0x00501b85 JGE skips).
// Top/bottom rows use (y2 - thickness); left/right columns use (x2 - thickness).
// Stride from the GetSurfaceDesc copy (SAR 1 -> words, 0x00501ae4-0x00501af1),
// bits pointer from the Lock copy (0x00501ad9 ECX=[descLock+0x24]).  Same name
// as the screens.cpp:577 macro.
// ===========================================================================
void __attribute__((fastcall)) Draw16BitOutlineBox(
        void *surface, uint16_t colour16, RECT rect, int16_t thickness)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x00501a19
    Sfc_GetDesc(surface, &gds);                              // 0x00501a21 (ignored)

    if (rect.left < 0) rect.left = 0;                        // 0x00501a2b-0x00501a2f
    if (rect.top < 0) rect.top = 0;                          // 0x00501a31-0x00501a3e
    if (rect.right > (int32_t)gds.width) rect.right = gds.width;   // 0x00501a45-0x00501a56
    if (rect.bottom > (int32_t)gds.height) rect.bottom = gds.height; // 0x00501a5d-0x00501a6e
    if (rect.left > rect.right) {                            // 0x00501a75-0x00501a7d
        int32_t t = rect.left; rect.left = rect.right; rect.right = t;
    }
    if (rect.top > rect.bottom) {                            // 0x00501a84-0x00501a9c
        int32_t t = rect.top; rect.top = rect.bottom; rect.bottom = t;
    }

    lck.size00 = 0x6c;                                       // 0x00501ab1
    Sfc_LockOrFail(surface, &lck);

    uint16_t *buf = (uint16_t *)lck.lpSurface;               // Lock desc +0x24
    int pitchWords = (int)gds.lPitch10 >> 1;                 // GetSurfaceDesc +0x10

    uint16_t *topRow = buf + (size_t)rect.top * pitchWords + rect.left;
    uint16_t *botRow = buf + (size_t)(rect.bottom - thickness) * pitchWords
                     + rect.left;                            // 0x00501af8-0x00501b09
    for (int32_t t = thickness; t > 0; --t) {                // 0x00501b0c JLE
        if (rect.left < rect.right) {                        // 0x00501b16/0x00501b21
            uint16_t *pTop = topRow, *pBot = botRow;
            for (int32_t x = rect.right - rect.left; x > 0; --x) {
                *pTop++ = colour16;                          // 0x00501b2c/0x00501b2f
                *pBot++ = colour16;
            }
        }
        topRow += pitchWords;                                // 0x00501b3f-0x00501b47
        botRow += pitchWords;
    }

    uint16_t *leftRow = buf + (size_t)rect.top * pitchWords + rect.left;
    uint16_t *rightRow = buf + (size_t)rect.top * pitchWords
                       + (rect.right - thickness);           // 0x00501b54-0x00501b87
    for (int32_t y = rect.bottom - rect.top; y > 0; --y) {   // 0x00501b85 JGE
        if (thickness > 0) {                                 // 0x00501b9a JLE
            uint16_t *pLeft = leftRow, *pRight = rightRow;
            for (int32_t t = thickness; t > 0; --t) {
                *pLeft++ = colour16;                         // 0x00501ba4/0x00501ba7
                *pRight++ = colour16;
            }
        }
        leftRow += pitchWords;                               // 0x00501bb7-0x00501bbf
        rightRow += pitchWords;
    }

    Sfc_Unlock(surface);                                     // 0x00501bd5
}
RE_REPLACE_SIG(0x00501a00, Draw16BitOutlineBox, "video", "81ece80000");

// ---------------------------------------------------------------------------
// CRT directory/file helpers used by the three dir utils below.  Addresses are
// the RET-verified CRT thunks seen in the 0x00501ec0/0x00502030/0x00502060 asm
// this session (calls with `ADD ESP,4` after each): _rmdir 0x0052a080,
// _mkdir 0x0052a0b0, _unlink 0x005287b0.  _findfirst/_findnext/_findclose and
// the 0x118-byte record come from menu_widgets.h (FortFindData, CRT_Find*).
// ---------------------------------------------------------------------------
#ifndef CRT_Rmdir
#define CRT_Rmdir crt_rmdir  // M124i bridge (was RE_FUNC at 0x0052a080)
#endif
#ifndef CRT_mkdir
#define CRT_mkdir crt_mkdir  // M124i bridge (was RE_FUNC at 0x0052a0b0)
#endif
#ifndef CRT_unlink
#define CRT_unlink crt_remove  // M124i bridge (was RE_FUNC at 0x005287b0)
#endif

// Inline string operands of the find loops (Ghidra strings at these VAs, read
// as the immediates in the 0x00501ec0/0x00502060 pushes): "\*.*" and "\\".
// Both are in src/data/globals.h (kStrFindAllFiles, kStrBackslash_54527c - menu.cpp
// has the same string as ADDR_Backslash).

// The two map-marker definition tables.  Immediates seen THIS session:
// 0x0056e380 at 0x0050286b/0x0050299d (first pass), and the 4-entry dword
// table at 0x0056e498 indexed by the icon argument at 0x005028f3/0x00502a1a
// (Ghidra read_memory 0x0056e498: 0x0056e418, 0x0056e438, 0x0056e458,
// 0x0056e478 - four definition blocks, three bytes per entry, a byte+2 of
// 0xff terminating the run).
// g_IconDef0 (0x0056e380) is in src/data/globals.h.
#ifndef g_IconPointers
#define g_IconPointers  ((const uint8_t *const *)0x0056e498)
#endif

// NullSub_0056eXXX strings used as the silent-error arguments by the blit and
// fill fns (ECX = string before CALL 0x00403f60; immediates in the asm dumps).
// kStrBlitWidthMismatch 0x0056e668 (0x00502242), kStrBlitHeightMismatch 0x0056e624
// (0x0050225a), kStrBlitBadBpp 0x0056e5ec (0x005022b6-ish), kStrFillRightNegative
// 0x0056e718 (0x005025e6), kStrFillBottomNegative 0x0056e6e0 (0x00502627) and
// kStrFillBadBpp 0x0056e6a8 (0x0050278e) are all in src/data/globals.h.

// ===========================================================================
// M044 chunk 2 (I29, 12 fns -> 24 of 25): 0x00501bf0..0x00502c40.
// Bodies follow the M044 reply (STEP 2) corrected against decomp/strat_all.asm
// read THIS session; deviations from the reply are flagged inline and listed
// in RE_NOTES.md "I29 chunk 2":
//  - 0x00502220: ECX/EDX are the SOURCE surface/RECT (font.cpp:650-653 macro
//    and the call at 0x004feecf; the reply header had dst/src swapped).
//  - 0x00501ec0/0x00502060: _findclose (0x00529e40) is called UNCONDITIONALLY,
//    even when _findfirst returned -1 (LAB_00501ff4 / LAB_005021c1).
//  - 0x00502060: the wipe loop is INLINED (0x005020f0-0x005021ba); it does NOT
//    call RemoveDirectoryRecursive - the STEP 4 note #3 is refuted by the asm.
//  - 0x00502580: an inverted vertical rect does not swap - top := bottom
//    (0x005025c3-0x005025ce, zero-height fill); only the horizontal pair swaps
//    (0x005025b5-0x005025c1).  Its bpp branch tests the BIT count (CMP 0x10 /
//    CMP 8 at 0x0050264b/0x0050265a) and both fill paths are live.
//  - 0x00502220: the bpp branch compares BYTES-per-pixel (stored 1|2 at
//    0x005022f4) against 8 (0x00502403 CMP) - the byte path is dead in the
//    original and is kept dead here for A/B fidelity.
//  - 0x005027b0/0x00502920/0x00502a40/0x00502b40: the bounds test uses the
//    loop-invariant ORIGIN x,y, not the per-entry/per-pixel position (the CMPs
//    at 0x0050287f-0x00502891, 0x005029b2-0x005029c4, 0x00502aea-0x00502afc,
//    0x00502be6-0x00502bf8).  In 0x005027b0 y is compared with the GetSurface-
//    Desc PITCH slot +0x10 (its height slot +0x08 had been overwritten with
//    the width at 0x005027e0) - a real quirk of the original, reproduced.
// ===========================================================================

// ===========================================================================
// 0x00501bf0  Draw8BitOutlineBox
// __attribute__((fastcall)) ECX = surface, EDX = fill BYTE (the reply passes it
// as uint8_t; the original MOVZXes it), stack x1, y1, x2, y2, thickness
// (int16 MOVSX), RET 0x14 (sig "81ece80000" = SUB ESP,0xe8).  Clamps left/top
// to >= 0 and right/bottom to the GetSurfaceDesc width/height, swaps
// out-of-order edges, then the same two-edge structure as Draw16BitOutlineBox
// with byte writes and the Lock-desc lpSurface (+0x24) / GDS pitch (+0x10)
// split.  Same shape as 0x00501a00 above; verified in this session's dump.
// ===========================================================================
void __attribute__((fastcall)) Draw8BitOutlineBox(
        void *surface, uint8_t color, int32_t x1, int32_t y1,
        int32_t x2, int32_t y2, int16_t thickness)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;
    Sfc_GetDesc(surface, &gds);                              // result ignored

    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > (int32_t)gds.width) x2 = (int32_t)gds.width;
    if (y2 > (int32_t)gds.height) y2 = (int32_t)gds.height;
    if (x1 > x2) { int32_t t = x1; x1 = x2; x2 = t; }
    if (y1 > y2) { int32_t t = y1; y1 = y2; y2 = t; }

    lck.size00 = 0x6c;                                       // 0x00501cab MOV [desc+0],0x6c
    Sfc_LockOrFail(surface, &lck);                           // right before CALL [vt+0x64]

    uint8_t *buf = (uint8_t *)lck.lpSurface;                 // Lock +0x24
    int32_t pitch = (int32_t)gds.lPitch10;                   // GDS +0x10

    uint8_t *topRow = buf + (size_t)y1 * pitch + x1;
    uint8_t *botRow = buf + (size_t)(y2 - thickness) * pitch + x1;
    for (int32_t t = thickness; t > 0; --t) {
        if (x1 < x2) {
            uint8_t *pTop = topRow, *pBot = botRow;
            for (int32_t x = x2 - x1; x > 0; --x) {
                *pTop++ = color;
                *pBot++ = color;
            }
        }
        topRow += pitch;
        botRow += pitch;
    }

    uint8_t *leftRow = buf + (size_t)y1 * pitch + x1;
    uint8_t *rightRow = buf + (size_t)y1 * pitch + (x2 - thickness);
    for (int32_t y = y2 - y1; y > 0; --y) {
        if (thickness > 0) {
            uint8_t *pLeft = leftRow, *pRight = rightRow;
            for (int32_t t = thickness; t > 0; --t) {
                *pLeft++ = color;
                *pRight++ = color;
            }
        }
        leftRow += pitch;
        rightRow += pitch;
    }

    Sfc_Unlock(surface);
}
RE_REPLACE_SIG(0x00501bf0, Draw8BitOutlineBox, "video", "81ece80000");

// ===========================================================================
// 0x00501dd0  DimSurfaceRect50Percent
// __attribute__((fastcall)) ECX = surface, EDX = const RECT *, plain RET
// (sig "81ece00000" = SUB ESP,0xe0).  Halves every WORD in the rect:
// (val >> 1) & mask, mask = 0x7bef when the GREEN bit count (0x005b9a28) is 6,
// else 0x3def (0x00501e2x CMP/MOV imm block).  GDS pitch +0x10 SAR 1 -> words,
// Lock desc lpSurface +0x24 (chunk-1 pattern).
// ===========================================================================
void __attribute__((fastcall)) DimSurfaceRect50Percent(
        void *surface, const RECT *rc)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;
    Sfc_GetDesc(surface, &gds);

    int32_t width  = rc->right - rc->left;
    int32_t height = rc->bottom - rc->top;
    int32_t pitchWords = (int32_t)gds.lPitch10 >> 1;
    uint32_t mask = (g_fmtSel_5b9a28 == 6) ? 0x7befu : 0x3defu;

    lck.size00 = 0x6c;                                       // 0x00501e38 MOV [desc+0],0x6c
    Sfc_LockOrFail(surface, &lck);                           // right before CALL [vt+0x64]

    // M144-17: the START multiplies the RAW pitch and shifts afterwards -
    // 00501e60 `8b442428 MOV EAX,[ESP+0x28]` (the GDS copy at E-0xd8, +0x10 =
    // pitch, written by GetDesc 0x00501df0), 00501e66 `0faf4604 IMUL EAX,[ESI+0x4]`
    // (rc->top), 00501e71 `d1f8 SAR EAX,0x1` = (pitch*top)>>1, 00501e73 `03c2
    // ADD EAX,EDX` (rc->left), 00501e77 `8d0441 LEA EAX,[ECX + EAX*0x2]` (ECX =
    // [ESP+0xa8] = Lock desc +0x24 lpSurface). Only the ROW STEP pre-shifts the
    // pitch (00501dff SAR / 0x00501e01 store to [ESP+0x14], reloaded 0x00501e96
    // and applied 0x00501e9b `8d0442 LEA EAX,[EDX + EAX*0x2]`), so an ODD pitch
    // with an ODD top put the first row one WORD off the 1998 start (review 144-17).
    uint16_t *row = (uint16_t *)lck.lpSurface
                  + ((int32_t)((uint32_t)gds.lPitch10 * (uint32_t)rc->top) >> 1)
                  + rc->left;
    for (int32_t y = height; y > 0; --y) {
        uint16_t *px = row;
        for (int32_t x = width; x > 0; --x) {
            uint16_t val = *px;
            *px++ = (uint16_t)((val >> 1) & mask);
        }
        row += pitchWords;
    }

    Sfc_Unlock(surface);
}
RE_REPLACE_SIG(0x00501dd0, DimSurfaceRect50Percent, "video", "81ece00000");

// ===========================================================================
// 0x00501ec0  RemoveDirectoryRecursive
// __attribute__((fastcall)) ECX = path, plain RET (sig "81ec1c0200" = SUB
// ESP,0x21c; AL = 1/0 success).  Try _rmdir first (0x00501ec9); if that fails
// walk "<path>\*.*" with _findfirst 0x00529bf0 / _findnext 0x00529d20, CRT
// _unlink (0x005287b0) every entry, then (UNCONDITIONALLY, even with handle
// -1 - deviation from the reply, LAB_00501ff4) _findclose 0x00529e40, and try
// _rmdir again.  The record is the 0x118-byte FortFindData (name at +0x14,
// SCASB walk over [ESP+0x128] in the asm).
// ===========================================================================
int32_t __attribute__((fastcall)) RemoveDirectoryRecursive(const char *path)
{
    if (CRT_Rmdir(path) != -1) {                             // 0x00501ec9-0x00501ed7
        return 1;
    }

    char filespec[260];                                      // [ESP+0x14]
    strcpy(filespec, path);
    strcat(filespec, kStrFindAllFiles);                      // "\*.*" 0x0056e5e4

    FortFindData fd;                                         // [ESP+0x114]
    int32_t handle = CRT_FindFirst(filespec, &fd);           // 0x00501f1c
    if (handle != -1) {                                      // 0x00501f24
        do {
            char filePath[260];                              // [ESP+0x10]
            strcpy(filePath, path);
            strcat(filePath, kStrBackslash_54527c);                 // "\\" 0x0054527c
            strcat(filePath, fd.name);                       // record +0x14
            CRT_unlink(filePath);                            // 0x00501f96
        } while (CRT_FindNext(handle, &fd) != -1);           // 0x00501fb4
    }
    CRT_FindClose(handle);                                   // 0x00501ff4, ALWAYS

    if (CRT_Rmdir(path) == -1)                               // 0x00501ffc
        return 0;
    return 1;
}
RE_REPLACE_SIG(0x00501ec0, RemoveDirectoryRecursive, "vfs", "81ec1c0200");
// RE_SELFTEST_SKIP(0x00501ec0): (M136ac s531, asm read this session) the body
// is pure live file-system mutation: CALL 0x0052a080 (rmdir) at 0x00501ecd and
// 0x00501ffe, CALL 0x00529bf0 (_findfirst "\*.*" 0x0056e5e4) at 0x00501f3b,
// CALL 0x005287b0 (unlink) at 0x00501fd2, CALL 0x00529d20 (_findnext) at
// 0x00501fe3, CALL 0x00529e40 (_findclose) at 0x00501ff5. Any arm deletes real
// files/directories on the user's disk in every self-test run.

// ===========================================================================
// 0x00502030  CreateDirectoryForce
// __attribute__((fastcall)) ECX = path, plain RET (sig "568bf156e8" = PUSH
// ESI; MOV ESI,ECX; PUSH ESI; CALL...).  _mkdir; on failure _unlink(path)
// (drop a same-named FILE) and _mkdir again.  AL = 1 when either mkdir
// succeeded, 0 otherwise (0x0050205c MOV AL,1 paths).
// ===========================================================================
int32_t __attribute__((fastcall)) CreateDirectoryForce(const char *path)
{
    if (CRT_mkdir(path) != -1)                               // 0x00502035
        return 1;
    CRT_unlink(path);                                        // 0x00502043
    if (CRT_mkdir(path) != -1)                               // 0x0050204c
        return 1;
    return 0;
}
RE_REPLACE_SIG(0x00502030, CreateDirectoryForce, "vfs", "568bf156e8");
// RE_SELFTEST_SKIP(0x00502030): (M136ac s531, asm read this session) every arm
// performs real file-system mutation: CALL 0x0052a0b0 (CRT mkdir) at
// 0x00502034/0x0050204b and CALL 0x005287b0 (CRT unlink) at 0x00502042, gated
// only by CMP EAX,-1 at 0x0050203c/0x00502053. Same "must not touch the user's
// disk" class as the HKCU registry arm refusal in the 0x0050be70 test note.

// ===========================================================================
// 0x00502060  EnsureEmptyDirectoryExists
// __attribute__((fastcall)) ECX = path, plain RET (sig "81ec1c0200" = SUB
// ESP,0x21c - same 5 bytes as 0x00501ec0, fine for per-address sig checks).
// mkdir; on failure unlink+mkdir; if that fails too: rmdir, and when the
// rmdir fails the file-wipe loop is INLINED (0x005020f0-0x005021ba - the asm
// has no CALL 0x00501ec0, refuting STEP 4 note #3), unconditional _findclose,
// second rmdir attempt, then a final _mkdir whose success (EAX == 0,
// 0x005021ed TEST EAX / JZ) decides the return.
// ===========================================================================
int32_t __attribute__((fastcall)) EnsureEmptyDirectoryExists(const char *path)
{
    if (CRT_mkdir(path) != -1)                               // 0x0050206b
        return 1;
    CRT_unlink(path);                                        // 0x00502079
    if (CRT_mkdir(path) != -1)                               // 0x00502082
        return 1;

    bool rmdirOk = true;
    if (CRT_Rmdir(path) == -1) {                             // 0x0050209b
        char filespec[260];
        strcpy(filespec, path);
        strcat(filespec, kStrFindAllFiles);                  // "\*.*"

        FortFindData fd;
        int32_t handle = CRT_FindFirst(filespec, &fd);       // 0x00502125
        if (handle != -1) {
            do {
                char filePath[260];
                strcpy(filePath, path);
                strcat(filePath, kStrBackslash_54527c);             // "\\"
                strcat(filePath, fd.name);
                CRT_unlink(filePath);                        // 0x0050218a
            } while (CRT_FindNext(handle, &fd) != -1);       // 0x005021a5
        }
        CRT_FindClose(handle);                               // 0x005021c1, ALWAYS

        if (CRT_Rmdir(path) == -1)                           // 0x005021c9
            rmdirOk = false;
    }

    if (!rmdirOk)
        return 0;
    if (CRT_mkdir(path) == 0)                                // 0x005021ed
        return 1;
    return 0;
}
RE_REPLACE_SIG(0x00502060, EnsureEmptyDirectoryExists, "vfs", "81ec1c0200");
// RE_SELFTEST_SKIP(0x00502060): (M136ac s531, asm read this session) live
// file-system mutation on every path: CALL 0x0052a0b0 (mkdir) at 0x0050206d/
// 0x00502088/0x005021ee, CALL 0x005287b0 (unlink) at 0x0050207f/0x0050219f,
// CALL 0x0052a080 (rmdir) at 0x0050209a/0x005021cb, CALL 0x00529bf0
// (_findfirst) at 0x00502108, CALL 0x00529d20 (_findnext) at 0x005021b0,
// CALL 0x00529e40 (_findclose) at 0x005021c2 - and the wipe loop is INLINED
// (no CALL 0x00501ec0), so no arm avoids touching the user's disk.

// ===========================================================================
// 0x00502c40  Surface_SoftwareBlitScanlines16Bit
// __attribute__((fastcall)) ECX = const RECT *srcRect, EDX = src WORDs, stack
// (dst WORDs, colorKey WORD, flags byte, stepX, stepSrcRow, dst GDS desc),
// RET 0x18 (c2 18 00 at 0x00502cda/0x00502d41; sig "518b410c53" = PUSH ECX;
// MOV EAX,[ECX+0xc]; PUSH EBX).  Slot map from the 0x00502220 push sequence
// (6 pushes + RET 0x18): [S+4] dst, [S+8] colorKey (CMP CX), [S+0xc] flags
// (TEST CL,1), [S+0x10] stepX, [S+0x14] stepSrcRow, [S+0x18] desc (pitch
// read at desc+0x10, 0x00502cc5).  Keyed path skips colorKey WORDs; reverse
// path (stepX <= 0) walks src backwards, dst forwards.  Non-keyed forward is
// the memcpy block (MOVSD/MOVSB copy of 2*width, 0x00502d0e-0x00502d2e).
// ===========================================================================
void __attribute__((fastcall)) Surface_SoftwareBlitScanlines16Bit(
        const RECT *srcRect, const uint16_t *srcPixels, uint16_t *dstPixels,
        uint16_t colorKey, uint32_t flags, int32_t stepX, int32_t stepSrcRow,
        const ImageSfcDesc *dstDesc)
{
    int32_t width  = srcRect->right - srcRect->left;         // 0x00502c46-0x00502c52
    int32_t height = srcRect->bottom - srcRect->top;
    // The original reads desc+0x10 only in the row-advance (0x00502cc5, 0x00502d30),
    // AFTER the height>0 gate (0x00502c63/0x00502cdf JLE -> RET without touching
    // desc): with height <= 0 and an unmapped desc the original returns, so the
    // read must stay inside the row loop (127i-20 repro 00502c40.json).

    if (flags & 1u) {                                        // TEST CL,1
        for (int32_t y = height; y > 0; --y) {
            const uint16_t *pSrc = srcPixels;
            uint16_t *pDst = dstPixels;
            if (stepX > 0) {                                 // 0x00502c6f
                for (int32_t x = width; x > 0; --x) {
                    uint16_t c = *pSrc++;
                    if (c != colorKey)                       // 0x00502c82 JZ skip
                        *pDst = c;
                    pDst++;
                }
            } else {                                         // 0x00502c94 reverse
                for (int32_t x = width; x > 0; --x) {
                    uint16_t c = *pSrc--;
                    if (c != colorKey)
                        *pDst = c;
                    pDst++;
                }
            }
            srcPixels = (const uint16_t *)                   // ADD EDX,ESI 0x00502cc3
                ((const uint8_t *)srcPixels + stepSrcRow);
            dstPixels = (uint16_t *)                         // ADD EBX,[desc+0x10]
                ((uint8_t *)dstPixels + (int32_t)dstDesc->lPitch10); // 0x00502cc5
        }
    } else {
        for (int32_t y = height; y > 0; --y) {
            const uint16_t *pSrc = srcPixels;
            uint16_t *pDst = dstPixels;
            if (stepX > 0) {
                // 0x00502cf1-0x00502d05: LEA ECX,[EBP+EBP] (bytes = width*2),
                // REP MOVSD of (bytes>>2) dwords then REP MOVSB of (bytes&3)
                // bytes - inline copies, NOT a CRT memcpy call.
                uint32_t nBytes = (uint32_t)width * 2u;      // 0x00502cf1
                const uint8_t *s8 = (const uint8_t *)pSrc;
                uint8_t *d8 = (uint8_t *)pDst;
                uint32_t *d32 = (uint32_t *)d8;
                const uint32_t *s32 = (const uint32_t *)s8;
                for (uint32_t k = nBytes >> 2; k; --k)       // 0x00502cfe f3 a5
                    *d32++ = *s32++;
                d8 = (uint8_t *)d32; s8 = (const uint8_t *)s32;
                for (uint32_t k = nBytes & 3u; k; --k)       // 0x00502d05 f3 a4
                    *d8++ = *s8++;
            } else {
                for (int32_t x = width; x > 0; --x)          // reverse WORD copy
                    *pDst++ = *pSrc--;
            }
            srcPixels = (const uint16_t *)                   // ADD EDX,EDI 0x00502d2e
                ((const uint8_t *)srcPixels + stepSrcRow);
            dstPixels = (uint16_t *)                         // ADD EBX,[desc+0x10]
                ((uint8_t *)dstPixels + (int32_t)dstDesc->lPitch10); // 0x00502d30
        }
    }
}
RE_REPLACE_SIG(0x00502c40, Surface_SoftwareBlitScanlines16Bit, "video", "518b410c53");

// ===========================================================================
// 0x00502220  Surface_SoftwareBlit
// __attribute__((fastcall)) ECX = SOURCE surface, EDX = SOURCE RECT (font.cpp
// :650-653 macro, call at 0x004feecf; the reply header swapped them), stack
// (dstSurface [S+4] -> EBP 0x005022b3, dstRECT [S+8], flags [S+0xc]), RET 0xc
// (sig "81ecc40100" = SUB ESP,0x1c4).  Width/height of the two rects must
// match (NullSub 0x0056e668 / 0x0056e624, return 0); bpp read from the SOURCE
// GDS desc +0x54 (0x005022c2): 16 -> bytesPerPixel 2, 8 -> 1, else NullSub
// 0x0056e5ec + return 0.  Locks SOURCE first then DEST (0x00502303 / 0x00502340
// order).  flags&2 = horizontal mirror (stepX = -1, source start += (dstW-1)
// *bpp), flags&4 = vertical flip (stepSrcRow = -srcPitch, source start +=
// (srcH-1)*srcPitch).  The byte-keying block at 0x0050240e is guarded by a
// compare of bytesPerPixel (1|2, stored at 0x005022f4) against 8 (0x00502403)
// - DEAD in the original (Ghidra: "Removing unreachable block (ram,0x0050240e)
// "), kept dead here: 8-bit blits go through the 16-bit scanline routine in
// the original too.  Chroma key 0x3e0 becomes 0x7c0 when the RED count is not
// 6 and GREEN or BLUE is 6 (0x005024ed-0x00502507).  Unlock SOURCE first
// ([ESP+0x20], EDI saved from ECX at 0x00502235/0x00502243) then DEST
// ([ESP+0x1d8] stack arg, same slot read at 0x005022b3) at
// 0x00502525-0x00502540, return 1.
// ===========================================================================
int32_t __attribute__((fastcall)) Surface_SoftwareBlit(
        void *srcSurface, const RECT *srcRect,
        void *dstSurface, const RECT *dstRect, uint32_t flags)
{
    int32_t srcW = srcRect->right - srcRect->left;           // 0x0050222c-0x0050223b
    int32_t dstW = dstRect->right - dstRect->left;
    if (dstW != srcW) {
        NullSub_00403f60(kStrBlitWidthMismatch);             // 0x0056e668
        return 0;
    }
    int32_t srcH = srcRect->bottom - srcRect->top;
    int32_t dstH = dstRect->bottom - dstRect->top;
    if (dstH != srcH) {
        NullSub_00403f60(kStrBlitHeightMismatch);            // 0x0056e624
        return 0;
    }

    ImageSfcDesc srcGds, dstGds;
    srcGds.size00 = 0x6c;                                    // 0x00502296 block
    dstGds.size00 = 0x6c;
    Sfc_GetDesc(srcSurface, &srcGds);                        // 0x0050229d
    Sfc_GetDesc(dstSurface, &dstGds);                        // 0x005022ac

    uint32_t bpp = srcGds.gap28[(0x54 - 0x28) / 4];          // desc+0x54 0x005022c2
    int32_t bytesPerPixel;
    if (bpp == 16) {
        bytesPerPixel = 2;
    } else if (bpp == 8) {
        bytesPerPixel = 1;
    } else {
        NullSub_00403f60(kStrBlitBadBpp);                    // 0x0056e5ec
        return 0;
    }

    ImageSfcDesc srcLock, dstLock;
    srcLock.size00 = 0x6c;
    Sfc_LockOrFail(srcSurface, &srcLock);                    // SOURCE first 0x00502303
    dstLock.size00 = 0x6c;
    Sfc_LockOrFail(dstSurface, &dstLock);                    // then DEST 0x00502340

    uint8_t *srcPixels = (uint8_t *)srcLock.lpSurface        // Lock +0x24
                       + (size_t)srcRect->top * (size_t)srcGds.lPitch10
                       + (size_t)srcRect->left * bytesPerPixel;
    uint8_t *dstPixels = (uint8_t *)dstLock.lpSurface
                       + (size_t)dstRect->top * (size_t)dstGds.lPitch10
                       + (size_t)dstRect->left * bytesPerPixel;

    int32_t stepX = 1;
    if (flags & 2u) {                                        // mirror
        stepX = -1;
        srcPixels += (size_t)(dstW - 1) * bytesPerPixel;     // 0x005023b1-0x005023c7
    }
    int32_t stepSrcRow = (int32_t)srcGds.lPitch10;
    if (flags & 4u) {                                        // vertical flip
        stepSrcRow = -stepSrcRow;
        srcPixels += (size_t)(srcH - 1) * (size_t)srcGds.lPitch10; // 0x005023d6-0x005023e7
    }

    if (bytesPerPixel == 8) {          // DEAD in the original (CMP 1|2 vs 8 at
                                       // 0x00502403); kept faithful - the
                                       // original never takes this path.
        if (flags & 1u) {
            for (int32_t y = srcH; y > 0; --y) {
                uint8_t *pSrc = srcPixels, *pDst = dstPixels;
                if (stepX > 0) {
                    for (int32_t x = srcW; x > 0; --x) {
                        uint8_t c = *pSrc++;
                        if (c != 0) *pDst = c;
                        pDst++;
                    }
                } else {
                    for (int32_t x = srcW; x > 0; --x) {
                        uint8_t c = *pSrc--;
                        if (c != 0) *pDst = c;
                        pDst++;
                    }
                }
                srcPixels += stepSrcRow;
                dstPixels += dstGds.lPitch10;
            }
        } else {
            for (int32_t y = srcH; y > 0; --y) {
                if (stepX > 0) {
                    memcpy(dstPixels, srcPixels, (size_t)srcW);
                } else {
                    uint8_t *pSrc = srcPixels, *pDst = dstPixels;
                    for (int32_t x = srcW; x > 0; --x)
                        *pDst++ = *pSrc--;
                }
                srcPixels += stepSrcRow;
                dstPixels += dstGds.lPitch10;
            }
        }
    } else {
        uint16_t colorKey = 0x3e0;                           // 0x005024e6+
        if (g_fmtSel_5b78c4 != 6 &&
            (g_fmtSel_5b9a28 == 6 || g_fmtSel_5ba2e0 == 6)) {
            colorKey = 0x7c0;                                // 0x005024ed-0x00502507
        }
        Surface_SoftwareBlitScanlines16Bit(
            srcRect, (const uint16_t *)srcPixels, (uint16_t *)dstPixels,
            colorKey, flags, stepX, stepSrcRow, &dstGds);    // CALL 0x00502c40
    }

    Sfc_Unlock(srcSurface);                                  // 0x00502525 [ESP+0x20]=EDI=src, CALL [vt+0x80] 0x0050252e
    Sfc_Unlock(dstSurface);                                  // 0x00502534 [ESP+0x1d8]=stack arg dstSurface (same slot read at 0x005022b3), CALL [vt+0x80] 0x00502540
    return 1;
}
RE_REPLACE_SIG(0x00502220, Surface_SoftwareBlit, "video", "81ecc40100");

// ===========================================================================
// 0x00502580  SoftwareFillSurfaceRect
// __attribute__((fastcall)) ECX = surface, EDX = const RECT *, stack color
// ([S+4] - byte-replicated at 8bpp, WORD-replicated at 16bpp) and an UNUSED
// second stack arg ([S+8], never read - matches the menu.cpp:2227 macro RET 8;
// sig "81ecf00000" = SUB ESP,0xf0).  Horizontal pair swaps when inverted
// (0x005025b5-0x005025c1); vertical does NOT: top := bottom (0x005025c3-
// 0x005025ce) -> zero rows.  Clamps x to desc width (+0x0c) with right < 0 ->
// NullSub 0x0056e718 return 0, and y to desc height (+0x08) with bottom < 0 ->
// NullSub 0x0056e6e0 return 0.  bpp from desc+0x54 (0x00502647): 16 -> 2,
// 8 -> 1, else NullSub 0x0056e6a8 return 0 (0x0050278e).  The slot then gets
// CMP,8 + JNZ 0x00502712 (0x005026ac/0x005026af): it holds 1 or 2, so the
// BYTE-replicate branch at 0x005026b1-0x00502710 is DEAD in the original -
// even an 8bpp fill runs the WORD-replicate branch, with row base
// lpSurface + top*pitch + left*bytesPerPixel (IMUL ECX(left),EAX(bpp-slot)
// at 0x00502716-0x00502718).  Row stride desc+0x10, bits from Lock desc
// +0x24.  Callers
// check the 0/1 result (0x004eb9ec per menu.cpp:2227).
// ===========================================================================
int32_t __attribute__((fastcall)) SoftwareFillSurfaceRect(
        void *surface, const RECT *rc, uint32_t color, uint32_t unused)
{
    (void)unused;                                            // [S+8] never read
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x0050259c
    Sfc_GetDesc(surface, &gds);                              // 0x005025a4

    int32_t left = rc->left, top = rc->top;
    int32_t right = rc->right, bottom = rc->bottom;

    if (left > right) { int32_t t = left; left = right; right = t; }  // 0x005025bc
    if (top > bottom) top = bottom;                          // NO swap 0x005025c5

    if (left < 0) left = 0;
    else if (left > (int32_t)gds.width) left = (int32_t)gds.width;
    if (right < 0) {
        NullSub_00403f60(kStrFillRightNegative);             // 0x005025e6
        return 0;
    }
    if (right > (int32_t)gds.width) right = (int32_t)gds.width;

    if (top < 0) top = 0;
    else if (top > (int32_t)gds.height) top = (int32_t)gds.height;
    if (bottom < 0) {
        NullSub_00403f60(kStrFillBottomNegative);            // 0x00502627
        return 0;
    }
    if (bottom > (int32_t)gds.height) bottom = (int32_t)gds.height;

    uint32_t bpp = gds.gap28[(0x54 - 0x28) / 4];             // desc+0x54 0x00502647
    int32_t bytesPerPixel;
    if (bpp == 16) {
        bytesPerPixel = 2;
    } else if (bpp == 8) {
        bytesPerPixel = 1;
    } else {
        NullSub_00403f60(kStrFillBadBpp);                    // 0x0050278e
        return 0;
    }

    lck.size00 = 0x6c;                                       // 0x00502680 MOV [lockdesc+0],0x6c (DDSURFACEDESC.dwSize; Lock fails E_INVALIDARG without it)
    Sfc_LockOrFail(surface, &lck);

    int32_t width  = right - left;                           // 0x005026c7/0x00502729
    int32_t height = bottom - top;
    if (bytesPerPixel == 8) {          // DEAD: slot is 1 or 2 (CMP,8 0x005026ac)
        uint8_t *row = (uint8_t *)lck.lpSurface
                     + (size_t)top * (size_t)gds.lPitch10 + left;
        uint8_t c = (uint8_t)color;                          // MOVSX byte
        for (int32_t y = height; y > 0; --y) {               // 0x005026cf
            uint8_t *p = row;                                // STOSD/STOSB block
            for (int32_t x = width; x > 0; --x) *p++ = c;    // no width guard here
            row += gds.lPitch10;
        }
    } else {                                               // live for bpp 8 AND 16
        uint8_t *row = (uint8_t *)lck.lpSurface
                     + (size_t)top * (size_t)gds.lPitch10
                     + (size_t)left * bytesPerPixel;         // IMUL 0x00502718
        uint16_t c = (uint16_t)color;                        // low+high dup WORD
        for (int32_t y = height; y > 0; --y) {               // 0x0050272f
            if (width > 0) {                                 // 0x0050273e/0x00502740
                uint16_t *p = (uint16_t *)row;               // STOSD/STOSW block
                for (int32_t x = width; x > 0; --x) *p++ = c;
            }
            row += gds.lPitch10;
        }
    }

    Sfc_Unlock(surface);                                     // 0x00502776
    return 1;
}
RE_REPLACE_SIG(0x00502580, SoftwareFillSurfaceRect, "video", "81ecf00000");

// ===========================================================================
// 0x005027b0  Draw16BitMapMarkerIcon
// __attribute__((fastcall)) ECX = surface, EDX = x (-> EDI 0x005027c8), stack
// (y [S+4], iconIdx [S+8], color WORD [S+0xc]), RET 0xc (sig "81ecf00000" =
// SUB ESP,0xf0; duplicates 0x00502580's bytes - fine per address).  Two passes:
// first over g_IconDef0 (0x0056e380), then over g_IconPointers[iconIdx]
// (0x0056e498 table); three-byte entries, entry+2 == 0xff ends a pass.
// entry+0 = dx, entry+1 = dy (MOVSX int8), entry+2 = mode: 0 -> color,
// 1 -> 0x0000, 2 -> the "white" mask (0x7fff, or 0xfbff / 0xffdf / 0xfffe when
// the red / green / blue bit-count global is 6 - 0x00502822-0x00502860),
// anything else -> no write.  The bounds test is on the ORIGIN x,y, not on
// px,py (loop-invariant CMPs at 0x0050287f-0x00502891): x in (0, desc.width),
// y in (0, desc.height).  No pitch quirk: 0x005027d8-0x005027e0 copy desc+0x0c
// (width) into a local bound slot (read as [ESP+0x20] in the loop) and
// 0x005027dc/0x005027f3 copy desc+0x08 (height, read BEFORE anything else)
// into another slot that lands on [ESP+0x18] after Lock's RET 0x14.  (An
// earlier comment here claimed the y-test used the pitch slot - wrong.)
// Stride pitch>>1 words, bits from the Lock desc.
// ===========================================================================
void __attribute__((fastcall)) Draw16BitMapMarkerIcon(
        void *surface, int32_t x, int32_t y, int32_t iconIdx, uint16_t color)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x005027cf
    Sfc_GetDesc(surface, &gds);                              // 0x005027d3
    lck.size00 = 0x6c;                                       // 0x005027f7 MOV [lockdesc+0],0x6c (DDSURFACEDESC.dwSize; Lock fails E_INVALIDARG without it)
    Sfc_LockOrFail(surface, &lck);                           // 0x005027fe

    uint16_t whiteMask = 0x7fff;                             // 0x00502830
    if (g_fmtSel_5b78c4 == 6) {
        whiteMask = 0xfbff;                                  // 0x00502837
    } else if (g_fmtSel_5b9a28 == 6) {
        whiteMask = 0xffdf;                                  // 0x00502849
    } else if (g_fmtSel_5ba2e0 == 6) {
        whiteMask = 0xfffe;                                  // 0x0050285b
    }

    int32_t pitchWords = (int32_t)gds.lPitch10 >> 1;         // SAR 1 0x0050289d
    uint16_t *buf = (uint16_t *)lck.lpSurface;               // Lock +0x24

    const uint8_t *iconData = g_IconDef0;                    // pass 1 0x0050286b
    for (int32_t pass = 2; pass > 0; --pass) {               // 0x00502870 count 2
        while (iconData[2] != 0xff) {                        // 0x00502878-0x0050287d
            // ORIGIN test (x, y), not (x+dx, y+dy): see the block header.
            if (x < (int32_t)gds.width && x > 0 &&
                y < (int32_t)gds.height && y > 0) {         // 0x0050287f-0x00502891
                uint16_t *dst = buf
                    + (size_t)(y + (int8_t)iconData[1]) * (size_t)pitchWords
                    + x + (int8_t)iconData[0];               // 0x00502893-0x005028b5
                uint8_t mode = iconData[2];                  // 0x005028ad
                if (mode == 0) {
                    *dst = color;                            // 0x005028ce
                } else if (mode == 1) {
                    *dst = 0x0000;                           // 0x005028c7
                } else if (mode == 2) {
                    *dst = whiteMask;                        // 0x005028c0
                }                                            // else no write
            }
            iconData += 3;                                   // 0x005028dc
        }
        iconData = g_IconPointers[iconIdx];                  // pass 2 0x005028f3
    }

    Sfc_Unlock(surface);                                     // 0x00502909
}
RE_REPLACE_SIG(0x005027b0, Draw16BitMapMarkerIcon, "video", "81ecf00000");

// ===========================================================================
// 0x00502920  Draw8BitMapMarkerIcon
// Same shape as 0x005027b0 at 8bpp: ECX = surface, EDX = x (-> ESI 0x00502938),
// stack (y [S+4] 0x00502992, iconIdx [S+8] 0x00502a12, color BYTE [S+0xc]
// 0x005029f6), RET 0xc (sig "81ecec0000" = SUB ESP,0xec).  Mode byte: 0 ->
// color, 1 -> 1, 2 -> 0xff, else no write (0x005029e4-0x005029fd).  No "white
// mask" logic.  ORIGIN bounds (0x005029b2-0x005029c4): x in (0, desc.width)
// (width copied over desc+0x04 at 0x00502950), y in (0, desc.height +0x08) -
// no pitch-slot quirk here.  Stride = desc+0x10 bytes (no SAR), bits Lock +0x24.
// ===========================================================================
void __attribute__((fastcall)) Draw8BitMapMarkerIcon(
        void *surface, int32_t x, int32_t y, int32_t iconIdx, uint8_t color)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x0050293f
    Sfc_GetDesc(surface, &gds);                              // 0x00502943
    lck.size00 = 0x6c;                                       // 0x00502967 MOV [lockdesc+0],0x6c (DDSURFACEDESC.dwSize; Lock fails E_INVALIDARG without it)
    Sfc_LockOrFail(surface, &lck);                           // 0x0050296e

    int32_t pitch = (int32_t)gds.lPitch10;                   // 0x005029d0
    uint8_t *buf = (uint8_t *)lck.lpSurface;                 // Lock +0x24

    const uint8_t *iconData = g_IconDef0;                    // pass 1 0x0050299d
    for (int32_t pass = 2; pass > 0; --pass) {               // 0x005029a2 count 2
        while (iconData[2] != 0xff) {                        // 0x005029aa-0x005029b0
            if (x < (int32_t)gds.width && x > 0 &&
                y < (int32_t)gds.height && y > 0) {          // 0x005029b2-0x005029c4
                uint8_t *dst = buf
                    + (size_t)(y + (int8_t)iconData[1]) * (size_t)pitch
                    + x + (int8_t)iconData[0];               // 0x005029c6-0x005029df
                uint8_t mode = iconData[2];
                if (mode == 0) {
                    *dst = color;                            // 0x005029f6
                } else if (mode == 1) {
                    *dst = 1;                                // 0x005029f1
                } else if (mode == 2) {
                    *dst = 0xff;                             // 0x005029ec
                }                                            // else no write
            }
            iconData += 3;                                   // 0x00502a02
        }
        iconData = g_IconPointers[iconIdx];                  // pass 2 0x00502a1a
    }

    Sfc_Unlock(surface);                                     // 0x00502a2c
}
RE_REPLACE_SIG(0x00502920, Draw8BitMapMarkerIcon, "video", "81ecec0000");

// ===========================================================================
// 0x00502a40  Draw16BitSolidRectClipped
// __attribute__((fastcall)) ECX = surface, EDX = x origin (-> ESI 0x00502a59),
// stack (y [S+4], width [S+8], height [S+0xc], color WORD [S+0x10]), RET 0x10
// (sig "81ecec0000" = SUB ESP,0xec).  Outer rows y..y+height-1, inner cols
// x..x+width-1 (0x00502aad-0x00502add: ECX from [S+4] to [S+4]+[S+0xc]; EAX
// from ESI to [S+8]+ESI).  The bounds test at 0x00502aea-0x00502afc re-checks
// the SAME loop-invariant origin x,y every iteration - x in (0, desc.width),
// y in (0, desc.height moved into desc+0x04 at 0x00502a85) - so either the
// whole rect writes (with pixels possibly beyond the far edges) or nothing.
// Reply tested per-pixel cx,cy: corrected to the origin per the asm.
// ===========================================================================
void __attribute__((fastcall)) Draw16BitSolidRectClipped(
        void *surface, int32_t x, int32_t y, int32_t width, int32_t height,
        uint16_t color)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x00502a60
    Sfc_GetDesc(surface, &gds);                              // 0x00502a64
    lck.size00 = 0x6c;                                       // 0x00502a89 MOV [lockdesc+0],0x6c (DDSURFACEDESC.dwSize; Lock fails E_INVALIDARG without it)
    Sfc_LockOrFail(surface, &lck);                           // 0x00502a90

    uint16_t *buf = (uint16_t *)lck.lpSurface;               // Lock +0x24 0x00502abb
    int32_t pitchWords = (int32_t)gds.lPitch10 >> 1;         // 0x00502afe SAR 1

    for (int32_t cy = y; cy < y + height; ++cy) {            // 0x00502ac4 gate
        for (int32_t cx = x; cx < x + width; ++cx) {         // 0x00502ae4 gate
            if (x < (int32_t)gds.width && x > 0 &&           // ORIGIN test, not
                y < (int32_t)gds.height && y > 0) {          // cx/cy - see block
                buf[(size_t)cy * pitchWords + cx] = color;   // 0x00502b09
            }
        }
    }

    Sfc_Unlock(surface);                                     // 0x00502b29
}
RE_REPLACE_SIG(0x00502a40, Draw16BitSolidRectClipped, "video", "81ecec0000");

// ===========================================================================
// 0x00502b40  Draw8BitSolidRectClipped
// Same as 0x00502a40 at 8bpp (sig "81ecec0000" - third fn with these 5 bytes,
// fine per address; RET 0x10).  Color is a BYTE (MOV BL 0x00502bd3), stride =
// desc+0x10 bytes with no SAR (0x00502bfa), origin bounds x in (0, width),
// y in (0, height) at 0x00502be6-0x00502bf8.
// ===========================================================================
void __attribute__((fastcall)) Draw8BitSolidRectClipped(
        void *surface, int32_t x, int32_t y, int32_t width, int32_t height,
        uint8_t color)
{
    ImageSfcDesc gds, lck;
    gds.size00 = 0x6c;                                       // 0x00502b5f
    Sfc_GetDesc(surface, &gds);                              // 0x00502b63
    lck.size00 = 0x6c;                                       // 0x00502b87 MOV [lockdesc+0],0x6c (DDSURFACEDESC.dwSize; Lock fails E_INVALIDARG without it)
    Sfc_LockOrFail(surface, &lck);                           // 0x00502b8e

    uint8_t *buf = (uint8_t *)lck.lpSurface;                 // Lock +0x24 0x00502bb9
    int32_t pitch = (int32_t)gds.lPitch10;                   // 0x00502bfa

    for (int32_t cy = y; cy < y + height; ++cy) {            // 0x00502bc2 gate
        for (int32_t cx = x; cx < x + width; ++cx) {         // 0x00502be0 gate
            if (x < (int32_t)gds.width && x > 0 &&           // ORIGIN test
                y < (int32_t)gds.height && y > 0) {          // 0x00502be6-0x00502bf8
                buf[(size_t)cy * pitch + cx] = color;        // 0x00502c03
            }
        }
    }

    Sfc_Unlock(surface);                                     // 0x00502c21
}
RE_REPLACE_SIG(0x00502b40, Draw8BitSolidRectClipped, "video", "81ecec0000");

// ===========================================================================
// 0x00502ef0  CSpriteSurface_Ctor
// __attribute__((thiscall)) ECX = CSpriteSurface *, plain RET (c3 at
// 0x00502f20, no RET n).  EAX = this (MOV EAX,ECX at 0x00502ef0), XOR ECX,ECX
// (0x00502ef2), then 15 MOVs [EAX+0x00]..[EAX+0x38],ECX (0x00502ef4..
// 0x00502f1d): zero the whole 0x3c-byte struct and return this in EAX.
// Canonical src name = CSpriteSurface_Ctor (the RE_FUNC macros at
// dialogs.cpp:119, menu.cpp:2238, screens.cpp:491 already call it that; the
// reply's "CSpriteSurface_Construct" is NOT used).  Struct from sprite.h:107.
// Sig "8bc133c989" = MOV EAX,ECX; XOR ECX,ECX; MOV [EAX],ECX (the pack's
// 6-byte suggestion "8bc133c98908" truncated to the 5-byte rule).
// ===========================================================================
CSpriteSurface *__attribute__((thiscall)) CSpriteSurface_Ctor(CSpriteSurface *self)
{
    memset(self, 0, sizeof(CSpriteSurface));  // 0x00502ef4-0x00502f1d, 15 dwords
    return self;                              // 0x00502ef0 MOV EAX,ECX
}
RE_REPLACE_SIG(0x00502ef0, CSpriteSurface_Ctor, "ui", "8bc133c989");
