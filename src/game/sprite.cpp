// Stratosphere rebuild - I30 chunks 1+2+3: M045 sprite surfaces + animated sprites + fog-of-war
// span maps + tooltip box (all 25 fns)
// from decomp/aistudio_chunks/rebuild_replies/M045_reply.txt.  Canonical names are the ones the
// existing externs already use (dialogs.cpp:119-123, menu.cpp:441-446 + 2238-2247,
// screens.cpp:500, image_util.cpp:1503-1519):
//   0x00502f30  CSpriteSurface_Dtor                    thiscall RET 0
//   0x00502f80  SpriteSheet_Load3                      thiscall RET 0xc   (RE_WRAP removed in sprite_restore.cpp)
//   0x00503280  SpriteSheet_Load4                      thiscall RET 0x10  (RE_WRAP removed in sprite_restore.cpp)
//   0x00503500  CSpriteSurface_ReleaseSurface          thiscall RET 0
//   0x00503550  CSpriteSurface_BlitTransparentTo       thiscall RET 4
//   0x005035a0  CSpriteSurface_OffsetPosition          thiscall RET 8 (WORD args: MOVSX at 0x005035a0/0x005035a4)
//   0x005035f0  CAnimatedSprite_Init                   thiscall RET 0, EAX = self (MOV EAX,ECX prologue)
//   0x00503620  CAnimatedSprite_LoadFramesFromArchive  thiscall RET 0x18, AL = 0 / 0xff
//   0x00503780  CAnimatedSprite_LoadScaledFramesFromArchive  thiscall RET 0x1c, AL = 0 / 0xff
//   0x005038f0  CAnimatedSprite_ReleaseAllFrames       thiscall RET 0
//   0x005039c0  CAnimatedSprite_BlitWithBackground     thiscall RET 8, AL = 0 / 0xff
//   0x00503ae0  CAnimatedSprite_BlitCurrentFrame       thiscall RET 4, AL = 0 (XOR AL,AL)
// Chunk 2 (2026-10-30) added the 12 below it: 0x00503b30 0x00503cb0 0x00503d50 0x00503d90
// 0x00503e30 0x00504010 0x005040d0 0x00504140 0x00504270 0x00504340 0x00504710 0x005047d0.
// Chunk 3 (2026-10-30) added 0x00504b20 CTooltipBox_Destruct: M045 fully integrated.
//
// Verification this session: Ghidra decompile_function_by_address for all 12, plus raw
// disassembly (disassemble_function / decomp/strat_all.asm sed slices) for the parts the
// decompiler garbles - the FILD/FMUL/__ftol (0x005283d0) scale math in both loaders
// (0x00502fc1-0x005030dc, 0x005032ae-0x00503383) and the fastcall push order of the
// save-under blits (0x00503a61-0x00503a71).  Vtable slot/RET map is the font.cpp:1139-1160
// set, re-confirmed at 0x005033b6-0x00503448 (Load4: CreateSurface slot +0x18 RET 0x10,
// QueryInterface slot +0x00 RET 0xc, Release slot +0x08 RET 4, SetColorKey slot +0x74
// RET 0xc, GetSurfaceDesc slot +0x58 RET 8, Unlock slot +0x80 RET 8, Blt slot +0x14
// RET 0x18 at 0x00503a8f) and in the Load3 tail (0x00503202-0x00503237).
//
// Deliberate deviations from the reply (all asm-backed):
//  - The original has NO null guards the reply invented: no `if (tempSurf)` before QI, no
//    `if (self->surface)` before SetColorKey/GetSurfaceDesc, no `if (destBits ...)` before
//    the row copy, no `if (currentFrame)` in the Blit fns.  Not reproduced.
//  - The 0x6c desc block is NOT memset: only +0x00=0x6c, +0x04=7, +0x08=height,
//    +0x0c=width, +0x68=0x840 are written (0x00503397-0x005033b2), and the SAME block is
//    reused for GetSurfaceDesc (LEA ECX,[ESP+0x20] 0x0050345c) and Lock (0x00503469).
//  - startChunk/frameCount are SIGNED WORD reads, chunkStep/bgSaveMode/page SIGNED bytes
//    (MOVSX/CMP-signed at 0x00503625-0x00503641, 0x00503a3f-0x00503a4d, 0x00503896-0x005038b4).
//  - bgSaveMode/frameCount signed byte/WORD in src/game/sprite.h already models this.
//  - The reply's Config_Bool sprite_restore gate is NOT used (the loop rule forbids gates on
//    rebuilt originals); Sprites_TrackSurface() is called unconditionally instead - the
//    enable check lives inside sprite_restore.cpp's Track().
//  - Error blocks: the loaders never return early (fall through after sprintf/NullSub),
//    exactly like the original (0x005033c4-0x005033ee etc.).
#include "sprite.h"
#include "strat.h"            // Mem_Alloc 0x00523420, Mem_Free 0x00523220
#include "shared_structs.h"   // H2 (session 186): StratSfcDesc - one definition there
#include <stdint.h>
#include <string.h>
#include "x87.h"   // M142e: x87_ftol mirrors CALL 0x005283d0

// ---- original callees / globals (addresses read from the asm this session) ----
// Same spellings as font.cpp:1163-1186 / image_util.cpp:24-72 (each .cpp defines its own).
#ifndef CRT_malloc
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
#ifndef CRT_sprintf
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // ADD ESP,0xc (0x005033d6)
#endif
#ifndef NullSub_00403f60
#define NullSub_00403f60 RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x00403f60)
#endif
// The surface/sprite globals above are in src/data/globals.h (D8 task):
// g_lastBlitResult_5b3a50, g_pSfcFactory_5fe224, g_iid_53b7f0, g_colorKey_5b7a88,
// g_SoundErrBuf, g_nScreenWidth_5b75e0/g_nScreenHeight_5b7834 (renamed from
// g_nScreenWidth_5b75e0/g_nScreenHeight_5b7834 below), g_wPixelBpp_5bb3fc, g_bSoftwareBlit_5b7fe4,
// kScaleW_53dac8, kScaleH_53dacc and kFmtNoSfc_56e75c.

// Rebuilt originals called through their VAs (definitions live in image_util.cpp / font.cpp).
#define Load16BitImageFromArchive    RE_FUNC(uint8_t *(__attribute__((fastcall)) *)(int32_t, void *), 0x00500f40) // ECX=chunk EDX=archive, RET 0
#define Scale8BitImageNearest        RE_FUNC(uint8_t *(__attribute__((fastcall)) *)(const uint8_t *, int16_t, int16_t, int16_t, int16_t), 0x00501170) // ECX=pixels EDX=srcW; stack srcH,dstW,dstH; RET 0xc
#define Scale16BitImageNearest       RE_FUNC(uint16_t *(__attribute__((fastcall)) *)(const uint16_t *, int16_t, int16_t, int16_t, int16_t), 0x00501230) // same mapping, RET 0xc
#define Surface_SoftwareBlit         RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, const RECT *, void *, const RECT *, int32_t), 0x00502220) // ECX=src EDX=&srcRect; stack dst,dstRect,flags; RET 0xc
#define LockSurfaceAndGetPixelsWithDesc RE_FUNC(void *(__attribute__((fastcall)) *)(void *, void *), 0x00500b80) // ECX=surface EDX=desc -> desc.lpSurface
#define QuickSurfaceCreate           RE_FUNC(void *(__attribute__((fastcall)) *)(int32_t, int32_t), 0x00500bc0) // ECX=w EDX=h, RET 0

// ---- chunk-2 (I30, 12 more fns) externs; addresses read from the asm of those fns ----
// g_pFontManager_5b7e50 (MOV ECX,[0x005b7e50] at 0x0050475d) is in ../data/globals.h.
// Font manager methods: same spellings as dialogs.cpp:117-118, screens.cpp:533,
// menu.cpp:2153.  0x004ff140/0x00500550/0x005008e0/0x00500370 are RE_REPLACE'd in
// font.cpp, so calling the VA reaches the rebuilt original.
#ifndef CFontManager_SelectAndLoadFont
#define CFontManager_SelectAndLoadFont  RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, uint8_t), 0x004ff140) // RET 4 (0x00504764 PUSH EAX byte)
#endif
#ifndef CFontManager_GetStringWidth
#define CFontManager_GetStringWidth     RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const char *), 0x00500550) // RET 4, AX result (CMP AX,SI 0x0050479f)
#endif
#ifndef CFontManager_GetWrappedTextHeight
#define CFontManager_GetWrappedTextHeight RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const char *, int32_t), 0x005008e0) // RET 8 (0x00504770/0x00504777)
#endif
#ifndef CFontManager_DrawWrappedTextBox
#define CFontManager_DrawWrappedTextBox RE_FUNC(void (__attribute__((thiscall)) *)(void *, const char *, void *, RECT, int32_t), 0x00500370) // RECT by value, RET 0x1c (0x00504a52-0x00504a56)
#endif
#ifndef ConvertColor1555ToNative16Bit
#define ConvertColor1555ToNative16Bit   RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint32_t), 0x00500d80) // ECX=1555 colour, plain RET (0x00504986/0x00504a02)
#endif
#ifndef Draw16BitOutlineBox
#define Draw16BitOutlineBox             RE_FUNC(void (__attribute__((fastcall)) *)(void *, uint16_t, RECT, int32_t), 0x00501a00) // ECX=surface EDX=colour16, RECT by value + thickness; RET 0x14 (0x00504a28, screens.cpp:577)
#endif
#ifndef Draw8BitOutlineBox
#define Draw8BitOutlineBox              RE_FUNC(void (__attribute__((fastcall)) *)(void *, uint8_t, int32_t, int32_t, int32_t, int32_t, int16_t), 0x00501bf0) // ECX=surface EDX=colour BYTE, x1,y1,x2,y2,thickness; RET 0x14 (0x005049f6)
#endif
#ifndef SoftwareFillSurfaceRect
#define SoftwareFillSurfaceRect         RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, RECT *, uint32_t, int32_t), 0x00502580) // RET 8 (0x005049a9: ECX=surf EDX=&rect, PUSH colour, PUSH 0)
#endif

// Font rec (+0x08 of the manager) line-height BYTE, read with MOVSX (0x00504788
// `MOVSX AX,byte ptr [EDX + 0x21d]`, same byte font.cpp:2101 uses).
static inline int16_t Font_LineHeightByte(void *manager)
{
    return (int16_t)(int8_t)*((uint8_t *)*(void **)((char *)manager + 0x08) + 0x21d);
}

// Minimal DDBLTFX: only dwSize and dwFillColor are written by the original
// (0x00504973 / 0x00504996); the rest stays stack garbage, as in the original.
// Same shape menu.cpp:1815 calls MenuBltFx.
typedef struct StratBltFx {
    uint32_t dwSize;                        // +0x00 (0x64)
    uint32_t dwDDFX;                        // +0x04 (untouched here)
    uint32_t gap08[(0x50 - 0x08) / 4];      // +0x08..0x4f (untouched here)
    uint32_t dwFillColor;                   // +0x50
    uint32_t gap54[(0x64 - 0x54) / 4];      // +0x54..0x63 (dwSize claims 0x64 bytes)
} StratBltFx;
static_assert(sizeof(StratBltFx) == 0x64, "StratBltFx");
static_assert(offsetof(StratBltFx, dwFillColor) == 0x50, "StratBltFx.dwFillColor");

// The 0x10 header 0x00504270 returns (its +0x04/+0x08/+0x0c writes are
// 0x0050432a/0x00504332/0x00504339).  savegame.h:195 spells the same block
// SFogOfWarSerializedSpans; kept separate so sprite.cpp does not need it.
typedef struct CFogOfWarSerializedSpans {
    void    *pSpanData;   // +0x00 float pairs (normalized), terminated by -1.0 per row
    uint32_t spanWidth;   // +0x04 = map +0x04
    uint32_t rowCount;    // +0x08 = map +0x08 (WORD value in a dword slot)
    int32_t  spanCount;   // +0x0c = map +0x00
} CFogOfWarSerializedSpans;
static_assert(sizeof(CFogOfWarSerializedSpans) == 0x10, "CFogOfWarSerializedSpans");

// StratSfcDesc: ONE definition in src/game/shared_structs.h (H2, session 186;
// this TU's pinning sites 0x00503397/0x0050339f/0x005033b2/0x0050337f/
// 0x00503493 (lPitch)/0x005033a7 are listed in the header note).
// COM vtable wrappers, same layout/conventions as font.cpp (shared now).

typedef int32_t (__stdcall *SfcReleaseFn)(void *self);                        // slot +0x08, RET 4 (0x00503409)
typedef int32_t (__stdcall *SfcBltFn)(void *self, const RECT *dst, void *dstSfc, // slot +0x14, RET 0x18 (0x00503a8f)
                                      const RECT *src, uint32_t flags, uint32_t fx);
typedef int32_t (__stdcall *SfcBltFastFn)(void *self, int32_t x, int32_t y,   // slot +0x1c, RET 0x18
                                          void *srcSfc, const RECT *srcRect, uint32_t flags);
typedef int32_t (__stdcall *SfcCreateSurfaceFn)(void *self, void *desc,       // slot +0x18, RET 0x10 (0x005033ba)
                                                void **ppOut, void *outer);
typedef int32_t (__stdcall *SfcQueryInterfaceFn)(void *self, const void *riid, // slot +0x00, RET 0xc (0x005033fb)
                                                 void **ppvOut);
typedef int32_t (__stdcall *SfcGetDescFn)(void *self, void *desc);            // slot +0x58, RET 8 (0x00503464)
typedef int32_t (__stdcall *SfcSetColorKeyFn)(void *self, uint32_t flags,     // slot +0x74, RET 0xc (0x00503448)
                                              const void *key);
typedef int32_t (__stdcall *SfcUnlockFn)(void *self, void *unused);           // slot +0x80, RET 8 (0x00503230)

// sprite_restore.cpp: feeds Track() so these surfaces survive a display loss.
// (Replaces the two sprite-sheet loader wrappers removed there in this milestone;
// never write the macro name followed by "(" in this file - check_hooks.py parses comments.)
void Sprites_TrackSurface(void *surface);

// ===========================================================================
// 0x00502f30  CSpriteSurface_Dtor
// thiscall ECX=self (EBP), RET 0 (disasm of 0x00502f30).
// Ghidra shows the body INLINED and IDENTICAL to 0x00503500 below (Release slot +0x08
// then zero all 15 dwords); no CALL to 0x00503500 in the asm, so the body is repeated.
// ===========================================================================
void __attribute__((thiscall)) CSpriteSurface_Dtor(CSpriteSurface *self)
{
    if (self->surface)
        ((SfcReleaseFn)((*(void ***)self->surface)[0x08 / 4]))(self->surface);
    memset(self, 0, sizeof(CSpriteSurface));
}
RE_REPLACE_SIG(0x00502f30, CSpriteSurface_Dtor, "sprite", "568bf15733"); // PUSH ESI; MOV ESI,ECX; PUSH EDI; XOR EDI,EDI.. (5B patch)

// ===========================================================================
// 0x00503500  CSpriteSurface_ReleaseSurface
// thiscall, RET 0; identical inlined body to the Dtor (see above).  The menu/dialog
// destructors call both entry points; keep both replaced.
// ===========================================================================
void __attribute__((thiscall)) CSpriteSurface_ReleaseSurface(CSpriteSurface *self)
{
    if (self->surface)
        ((SfcReleaseFn)((*(void ***)self->surface)[0x08 / 4]))(self->surface);
    memset(self, 0, sizeof(CSpriteSurface));
}
RE_REPLACE_SIG(0x00503500, CSpriteSurface_ReleaseSurface, "sprite", "568bf15733"); // identical prologue bytes to 0x00502f30 (0x00503500-0x00503504)

// ===========================================================================
// 0x00502f30/0x00503500 shared shape above; the loaders:
// ===========================================================================

// ===========================================================================
// 0x00502f80  SpriteSheet_Load3
// thiscall ECX=self (EBP = CSpriteSurface*, per the [EBP+0x24]-style field writes at
// 0x00502fb2-0x00502fbe; stack: chunkId, archive, bScale), RET 0xc (0x00503273 `c20c00`).
// Reads the 16-bit image chunk header
// (4 dwords at imgData+0x00: width,height,offsetX,offsetY -> self+0x24..+0x30),
// pixels = imgData+0x10.  If the bScale BYTE != 0 (0x00502fc1 MOV AL,byte[..]; TEST):
// scale factors from the screen globals: 320x240 -> 1.0f/1.0f (0x00502fe1-0x00502ffe),
// else sx = (float)(int16)g_nScreenWidth_5b75e0 * (1/640f), sy = ... * (1/480f)
// (MOVSX+FILD+FMUL 0x00503000-0x0050302a); Scale8/16 (bpp==8 test 0x00503031) with
// dstW=(int)(width*sx), dstH=(int)(height*sy); then Mem_Free(imgData) and the
// four header fields are REWRITTEN in place as (int16)(int)(field * s) (ftol chain
// 0x00503323-0x00503383 shape, Load3 mirrors it inside the bScale branch).
// Then the shared create/fill block: uninit 0x6c desc (5 writes), CreateSurface on
// [0x005fe224] slot +0x18, error block without early return (sprintf(buf,fmt,chunkId);
// NullSub(buf); NullSub(hr)), QI(temp, 0x0053b7f0, &self->surface), Release(temp),
// re-read g_lastBlitResult AFTER the Release, SetColorKey(self->surface,8,&0x005b7a88)
// (result NOT stored here), GetSurfaceDesc into the same block, row copy while
// height > 0 with pitch from desc+0x10 and NO destBits null check, Unlock, free the
// live pixel buffer, fill rcDest/rcSrc.
// ===========================================================================
// RE_SELFTEST_SKIP(0x00502f80): needs a live CArchiveFile: CALL 0x00500f40
// (0x00502f9c, Load16BitImageFromArchive) reads/seeks the archive FILE* stream
// (harness has no game archive state; synthesising a compressed stream hits the
// open Q77 LZH model gap), and the fill block runs a full IDirectDraw2 chain on
// [0x005fe224] vtable +0x18 CreateSurface (0x00503121) + QI +0x00 (0x00503162)
// + Release +0x08 (0x00503170) + SetColorKey +0x74 (0x005031b1) + +0x58 (0x005031ce).
void __attribute__((thiscall)) SpriteSheet_Load3(CSpriteSurface *self, int32_t chunkId,
                                                 void *archive, int32_t bScale)
{
    uint8_t *imgData = Load16BitImageFromArchive(chunkId, archive); // call ends at 0x00502fa1 (Ghidra frame comment)
    uint8_t *pixels = imgData + 0x10;
    void *toFree = imgData;
    self->width    = *(uint32_t *)(imgData + 0x00);                 // 0x00502fa5-0x00502fbe block
    self->height   = *(uint32_t *)(imgData + 0x04);                 // 0x00502fb2
    self->offsetX  = *(uint32_t *)(imgData + 0x08);                 // 0x00502fb8
    self->offsetY  = *(uint32_t *)(imgData + 0x0c);                 // 0x00502fbe

    float sx = 1.0f, sy = 1.0f;                                     // local floats [ESP+0x10]/[ESP+0x14]
    if ((uint8_t)bScale != 0) {                                     // byte read at 0x00502fc1
        if (g_nScreenWidth_5b75e0 == 0x140 && g_nScreenHeight_5b7834 == 0xf0) {     // 0x00502fe1-0x00502fec WORD cmps
            sx = 1.0f; sy = 1.0f;                                   // 0x00502fee/0x00502ff6 = 0x3f800000
        } else {                                                    // 0x00503000: MOVSX + FILD
            sx = (float)(int32_t)g_nScreenWidth_5b75e0  * kScaleW_53dac8;
            sy = (float)(int32_t)g_nScreenHeight_5b7834 * kScaleH_53dacc;
        }
        int32_t dstH = (int32_t)((float)self->height * sy);         // FILD +0x28, FMUL sy, ftol 0x0050302e
        int32_t dstW = (int32_t)((float)self->width  * sx);         // FILD +0x24, FMUL sx, ftol 0x00503044
        if (g_wPixelBpp_5bb3fc == 8)                                // 0x00503031
            pixels = (uint8_t *)Scale8BitImageNearest(pixels,
                    (int16_t)self->width, (int16_t)self->height, (int16_t)dstW, (int16_t)dstH); // 0x0050305d
        else
            pixels = (uint8_t *)Scale16BitImageNearest((const uint16_t *)pixels,
                    (int16_t)self->width, (int16_t)self->height, (int16_t)dstW, (int16_t)dstH); // 0x00503082
        Mem_Free(imgData);                                        // 0x00503087 (PUSH EDI; CALL 0x00523220)
        toFree = pixels;
        // in-place rewrites, each from the still-unscaled field, (int16_t) truncation
        // (MOVSX reg,AX after ftol; Load3 0x005030a6-0x005030dc mirrors Load4 0x0050333d-0x00503383)
        self->width   = (int16_t)(int32_t)((float)self->width   * sx);
        self->height  = (int16_t)(int32_t)((float)self->height  * sy);
        self->offsetX = (int16_t)(int32_t)((float)self->offsetX * sx);
        self->offsetY = (int16_t)(int32_t)((float)self->offsetY * sy);
    }

    StratSfcDesc desc;                    // original leaves the other fields uninitialised (see header)
    void *temp = 0;                       // CreateSurface out slot [ESP+0x18]; zero-init defensive,
                                          // original reads it even after a failed create (no early return)
    desc.size00 = 0x6c;                   // 0x00503397 (Load4 twin; Load3 same shape)
    desc.flags04 = 7;                     // DDSD_HEIGHT|DDSD_WIDTH
    desc.height  = (uint32_t)self->height;
    desc.width   = (uint32_t)self->width;
    desc.caps68  = 0x840;                 // OFFSCREENPLAIN|SYSTEMMEMORY
    int32_t hr = ((SfcCreateSurfaceFn)((*(void ***)g_pSfcFactory_5fe224)[0x18 / 4]))(
            g_pSfcFactory_5fe224, &desc, &temp, 0);
    g_lastBlitResult_5b3a50 = hr;
    if (hr != 0) {                        // 0x005033c4 shape; error block falls through, no early return
        CRT_sprintf(g_SoundErrBuf, kFmtNoSfc_56e75c, chunkId);
        NullSub_00403f60(g_SoundErrBuf);
        NullSub_00403f60((const char *)(uintptr_t)g_lastBlitResult_5b3a50);
    }
    hr = ((SfcQueryInterfaceFn)((*(void ***)temp)[0x00]))(temp, g_iid_53b7f0, &self->surface);
    g_lastBlitResult_5b3a50 = hr;
    ((SfcReleaseFn)((*(void ***)temp)[0x08 / 4]))(temp);            // unconditional
    if (g_lastBlitResult_5b3a50 != 0) {                            // re-read AFTER Release (0x0050340c)
        CRT_sprintf(g_SoundErrBuf, kFmtNoSfc_56e75c, chunkId);
        NullSub_00403f60(g_SoundErrBuf);
        NullSub_00403f60((const char *)(uintptr_t)g_lastBlitResult_5b3a50);
    }
    ((SfcSetColorKeyFn)((*(void ***)self->surface)[0x74 / 4]))(
            self->surface, 8, g_colorKey_5b7a88);                   // 0x00503448; HRESULT not stored here
    uint32_t rowBytes = (uint32_t)self->width;                      // EBP at 0x00503453
    if (g_wPixelBpp_5bb3fc != 8) rowBytes <<= 1;                    // 0x00503458 SHL 1
    ((SfcGetDescFn)((*(void ***)self->surface)[0x58 / 4]))(self->surface, &desc); // 0x00503464, same block
    uint8_t *dstBits = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(self->surface, &desc); // 0x0050346d
    if (self->height > 0) {                                         // 0x00503479 (no dstBits check)
        uint8_t *srcRow = pixels;
        int32_t pitch = (int32_t)desc.size10;                       // lPitch filled by Lock (desc+0x10)
        for (int32_t y = 0; y < self->height; ++y) {                // dword+byte copy loops (MOVSB.REP seen at 0x00503202)
            memcpy(dstBits + (size_t)y * (size_t)pitch, srcRow, rowBytes);
            srcRow += rowBytes;
        }
    }
    ((SfcUnlockFn)((*(void ***)self->surface)[0x80 / 4]))(self->surface, 0); // 0x00503230 (CALL [ECX+0x80])
    Mem_Free(toFree);                                             // 0x00503237 (PUSH EDI; CALL 0x00523220)
    self->rcDest.left   = self->offsetX;                            // 0x00503253..0x00503267
    self->rcDest.top    = self->offsetY;
    self->rcDest.right  = self->offsetX + self->width;
    self->rcDest.bottom = self->offsetY + self->height;
    self->rcSrc.left = 0; self->rcSrc.top = 0;
    self->rcSrc.right = self->width;  self->rcSrc.bottom = self->height;
    Sprites_TrackSurface(self->surface);                            // replaces the removed RE_WRAP hook
}
RE_REPLACE_SIG(0x00502f80, SpriteSheet_Load3, "sprite", "81ec800000"); // SUB ESP,0x80 first 5 of 6 bytes (0x00502f80-0x00502f84)

// ===========================================================================
// 0x00503280  SpriteSheet_Load4
// thiscall ECX=self (EBX, 0x00503290), stack: chunkId(EBP=MOV [ESP+0x88] 0x00503289),
// archive (MOV EDX,[ESP+0x8] 0x00503280), then the TWO FLOATS scaleX=[ESP+0x98] (slot E+0xc, arg3),
// scaleY=[ESP+0x9c] (slot E+0x10, arg4) (FMUL sites: 0x00503331 [ESP+0x98], 0x00503343 [ESP+0x9c]), RET 0x10
// (epilogue 0x0050337x region).  Identical to Load3 EXCEPT: always scales (no bScale
// byte test, no 320x240 branch - the factors are the caller's floats), and
// Mem_Free(imgData) is unconditional after the Scale call (0x0050331e).
// Verified tail 0x0050343c-0x005034b5 (SetColorKey/GetSurfaceDesc/Lock/copy/Unlock).
// ===========================================================================
// RE_SELFTEST_SKIP(0x00503280): same blocker as 0x00502f80 (Load16BitImage-
// FromArchive needs a live CArchiveFile stream; surface fill needs the real
// IDirectDraw2 chain at [0x005fe224]). See the 0x00502f80 note for the slots.
void __attribute__((thiscall)) SpriteSheet_Load4(CSpriteSurface *self, int32_t chunkId,
                                                 void *archive, float scaleX, float scaleY)
{
    uint8_t *imgData = Load16BitImageFromArchive(chunkId, archive); // 0x00503296
    uint8_t *pixels = imgData + 0x10;                               // EDI, 0x0050329f
    self->width    = *(uint32_t *)(imgData + 0x00);                 // 0x005032a2
    self->height   = *(uint32_t *)(imgData + 0x04);                 // 0x005032a8
    self->offsetX  = *(uint32_t *)(imgData + 0x08);                 // 0x005032b1
    self->offsetY  = *(uint32_t *)(imgData + 0x0c);                 // 0x005032b7

    // M144-39: the asm multiplies in 80-bit and TRUNCATES via __ftol - no float32
    // product round and no current-CW conversion (x87expr THIS session:
    // ftol(int([EBX+0x28]) * slot[E+0x10]) CALL 0x005283d0 at 0x005032cb;
    // ftol(int([EBX+0x24]) * slot[E+0xc])  CALL 0x005283d0 at 0x005032db).
    int32_t dstH = x87_ftol((ld)self->height * (ld)scaleY); // FILD +0x28 0x005032ae, FMUL [E+0x10] 0x005032c2
    int32_t dstW = x87_ftol((ld)self->width  * (ld)scaleX); // FILD +0x24 0x005032d0, FMUL [E+0xc]  0x005032d4
    if (g_wPixelBpp_5bb3fc == 8)                                    // 0x005032ba
        pixels = (uint8_t *)Scale8BitImageNearest(pixels,
                (int16_t)self->width, (int16_t)self->height, (int16_t)dstW, (int16_t)dstH); // 0x005032ec
    else
        pixels = (uint8_t *)Scale16BitImageNearest((const uint16_t *)pixels,
                (int16_t)self->width, (int16_t)self->height, (int16_t)dstW, (int16_t)dstH); // 0x00503314
    Mem_Free(imgData);                                            // 0x0050331e unconditional
    // in-place rewrites from the unscaled fields, (int16_t) truncation:
    // width*sx ftol -> MOVSX ESI,AX (0x00503340); height*sy -> MOVSX EDI,AX (0x00503355);
    // offsetX*sx -> MOVSX ECX,AX (0x0050336a); offsetY*sy -> MOVSX EDX,AX (0x0050337c);
    // writes at 0x0050334a/0x0050335f/0x00503374/0x00503383.
    // M144-39: same 80-bit chain per product (x87expr: CALL 0x005283d0 at 0x00503338/
    // 0x0050334d/0x00503362/0x00503377 on int([EBX+0x24/28/2c/30]) * the scale slot), then
    // MOVSX reg,AX -> the (int16_t) view of the ftol dword.
    self->width   = (int16_t)x87_ftol((ld)self->width   * (ld)scaleX);
    self->height  = (int16_t)x87_ftol((ld)self->height  * (ld)scaleY);
    self->offsetX = (int16_t)x87_ftol((ld)self->offsetX * (ld)scaleX);
    self->offsetY = (int16_t)x87_ftol((ld)self->offsetY * (ld)scaleY);

    StratSfcDesc desc;                    // uninitialised except the 5 fields below, like the original
    void *temp = 0;                       // [ESP+0x18]; defensive zero (original reads it on failure too)
    desc.size00 = 0x6c;                   // 0x00503397 ([ESP+0x28] after the two pushes)
    desc.flags04 = 7;                     // 0x0050339f
    desc.height  = (uint32_t)self->height;// [ESP+0x30] write at 0x005033b2 (EDI result)
    desc.width   = (uint32_t)self->width; // [ESP+0x2c] write at 0x0050337f (ESI result)
    desc.caps68  = 0x840;                 // 0x005033a7
    int32_t hr = ((SfcCreateSurfaceFn)((*(void ***)g_pSfcFactory_5fe224)[0x18 / 4]))(
            g_pSfcFactory_5fe224, &desc, &temp, 0);                 // 0x005033ba
    g_lastBlitResult_5b3a50 = hr;                                   // 0x005033bf
    if (hr != 0) {                                                  // 0x005033c4; falls through
        CRT_sprintf(g_SoundErrBuf, kFmtNoSfc_56e75c, chunkId);      // 0x005033c6-0x005033d6 (PUSH EBP=chunk)
        NullSub_00403f60(g_SoundErrBuf);                            // 0x005033de
        NullSub_00403f60((const char *)(uintptr_t)g_lastBlitResult_5b3a50); // 0x005033e3-0x005033e9
    }
    hr = ((SfcQueryInterfaceFn)((*(void ***)temp)[0x00]))(temp, g_iid_53b7f0, &self->surface);
                                                                  // 0x005033fb (PUSH EBX = self = &surface)
    g_lastBlitResult_5b3a50 = hr;                                 // 0x005033fd
    ((SfcReleaseFn)((*(void ***)temp)[0x08 / 4]))(temp);           // 0x00503409 unconditional
    if (g_lastBlitResult_5b3a50 != 0) {                           // 0x0050340c re-read
        CRT_sprintf(g_SoundErrBuf, kFmtNoSfc_56e75c, chunkId);
        NullSub_00403f60(g_SoundErrBuf);
        NullSub_00403f60((const char *)(uintptr_t)g_lastBlitResult_5b3a50);
    }
    ((SfcSetColorKeyFn)((*(void ***)self->surface)[0x74 / 4]))(
            self->surface, 8, g_colorKey_5b7a88);                   // 0x0050343c-0x00503448
    uint32_t rowBytes = (uint32_t)self->width;                      // 0x00503453
    if (g_wPixelBpp_5bb3fc != 8) rowBytes <<= 1;                    // 0x00503456 JZ / 0x00503458 SHL
    ((SfcGetDescFn)((*(void ***)self->surface)[0x58 / 4]))(self->surface, &desc); // 0x0050345c LEA, same block
    uint8_t *dstBits = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(self->surface, &desc); // 0x0050346d
    if (self->height > 0) {                                        // 0x00503479 CMP/JLE (no dstBits check)
        uint8_t *srcRow = pixels;                                  // [ESP+0x10]
        int32_t pitch = (int32_t)desc.size10;                      // [ESP+0x30] = desc+0x10 lPitch (0x00503493)
        for (int32_t y = 0; y < self->height; ++y) {               // 0x005034ad JL
            memcpy(dstBits + (size_t)y * (size_t)pitch, srcRow, rowBytes); // REP MOVSD+MOVSB 0x00503485-91
            srcRow += rowBytes;                                    // 0x005034a4 ADD EDI,EBP
        }
    }
    ((SfcUnlockFn)((*(void ***)self->surface)[0x80 / 4]))(self->surface, 0); // 0x005034b5 region (Load3's site 0x00503230)
    Mem_Free(pixels);                                            // live buffer (Load4 always scaled)
    self->rcDest.left   = self->offsetX;                           // 0x00503253-0x00503267 (Load3 twin)
    self->rcDest.top    = self->offsetY;
    self->rcDest.right  = self->offsetX + self->width;
    self->rcDest.bottom = self->offsetY + self->height;
    self->rcSrc.left = 0; self->rcSrc.top = 0;
    self->rcSrc.right = self->width;  self->rcSrc.bottom = self->height;
    Sprites_TrackSurface(self->surface);                            // replaces the removed RE_WRAP hook
}
RE_REPLACE_SIG(0x00503280, SpriteSheet_Load4, "sprite", "8b54240883"); // MOV EDX,[ESP+8]; SUB ESP,0x7c first 5 bytes (0x00503280-0x00503284)

// ===========================================================================
// 0x00503550  CSpriteSurface_BlitTransparentTo
// thiscall ECX=self, stack: target; RET 4 (dialogs.cpp:123; full disasm this session,
// prologue "8bc156578b08").  Returns nothing; the early-exit on surface==NULL at the
// top IS in the original (disasm), unlike the animated-sprite blits below.
// ===========================================================================
void __attribute__((thiscall)) CSpriteSurface_BlitTransparentTo(CSpriteSurface *self, void *target)
{
    if (!self->surface)
        return;
    if (g_bSoftwareBlit_5b7fe4) {
        Surface_SoftwareBlit(self->surface, &self->rcSrc, target, &self->rcDest, 1);
        return;
    }
    ((SfcBltFastFn)((*(void ***)target)[0x1c / 4]))(
            target, self->rcDest.left, self->rcDest.top, self->surface, &self->rcSrc, 0x11);
            // 0x11 = DDBLTFAST_SRCCOLORKEY|DDBLTFAST_WAIT
}
RE_REPLACE_SIG(0x00503550, CSpriteSurface_BlitTransparentTo, "sprite", "8bc156578b"); // MOV EAX,ECX; PUSH ESI; PUSH EDI; MOV ECX,[EAX] first 5 (0x00503550-0x00503554)

// ===========================================================================
// 0x005035a0  CSpriteSurface_OffsetPosition
// thiscall ECX=self, stack args read as SIGNED WORDs (0x005035a0 `0fbf442408` =
// MOVSX EAX,word [ESP+8]), RET 8.  rcDest and +0x2c/+0x30 shift; right/bottom are
// RECOMPUTED from left/top + width/height (dialogs.cpp:122 decompile).
// ===========================================================================
void __attribute__((thiscall)) CSpriteSurface_OffsetPosition(CSpriteSurface *self,
                                                             int16_t dx, int16_t dy)
{
    self->rcDest.top   += dy;
    self->rcDest.left  += dx;
    self->rcDest.right  = self->rcDest.left + self->width;
    self->rcDest.bottom = self->rcDest.top + self->height;
    self->offsetX += dx;
    self->offsetY += dy;
}
RE_REPLACE_SIG(0x005035a0, CSpriteSurface_OffsetPosition, "sprite", "0fbf442408");

// ===========================================================================
// 0x00503780 twin of 0x00503620, and the CAnimatedSprite block:
// ===========================================================================

// ===========================================================================
// 0x005035f0  CAnimatedSprite_Init
// thiscall ECX=self; prologue `8bc133c98908` = MOV EAX,ECX keeps EAX = self (the
// menu.cpp:441 void extern just ignores it; returning self matches the original).
// Zeroes ONLY frames, currentFrame, bgSurfaces[0/1], frameChangedCount, frameAccum,
// the frameCount WORD, bgSaved[0/1] (sprite.h:37-38) - NOT bgSaveMode, NOT the rects.
// ===========================================================================
CAnimatedSprite *__attribute__((thiscall)) CAnimatedSprite_Init(CAnimatedSprite *self)
{
    self->frames = 0;
    self->currentFrame = 0;
    self->bgSurfaces[0] = 0;
    self->bgSurfaces[1] = 0;
    self->frameChangedCount = 0;
    self->frameAccum = 0;
    self->frameCount = 0;
    self->bgSaved[0] = 0;
    self->bgSaved[1] = 0;
    return self;
}
RE_REPLACE_SIG(0x005035f0, CAnimatedSprite_Init, "sprite", "8bc133c989"); // MOV EAX,ECX; XOR ECX,ECX; MOV [EAX],ECX first 5 (0x005035f0-0x005035f4)

// ===========================================================================
// 0x00503620  CAnimatedSprite_LoadFramesFromArchive
// thiscall ECX=self (param_1_00), stack: startChunk (SIGNED WORD), archive,
// frameCount (SIGNED WORD, `if (param_3 < 1)` at entry), chunkStep (SIGNED byte,
// added to the chunk), bgSaveMode (SIGNED byte), bScale (dword, passed through to
// SpriteSheet_Load3).  RET 0x18.  AL = 0xff when frames already set or count < 1
// (callers test `(uint8_t)r == 0xff`, menu.cpp:1546); AL = 0 on success (the original
// returns EAX = surfaceptr & 0xffffff00 - only AL is ever inspected).
// Frames come from Mem_Alloc 0x00523420 (Ghidra's stale name Db_FindById IS
// 0x00523420: search_functions_by_name this session), zeroed when non-NULL;
// SpriteSheet_Load3 is called even on a NULL frame (no guard in the original).
// maxW/maxH stay SIGNED WORDs (Ghidra: short sVar, MOVSX compare).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_LoadFramesFromArchive(
        CAnimatedSprite *self, int16_t startChunk, void *archive, int16_t frameCount,
        int8_t chunkStep, int8_t bgSaveMode, int32_t bScale)
{
    if (self->frames)
        return 0xff;
    if (frameCount < 1)
        return 0xff;
    self->frameCount = frameCount;                                 // short write (+0x5c)
    self->frames = (CSpriteSurface **)CRT_malloc((uint32_t)frameCount * 4); // 0x005230f0
    int16_t maxW = 0, maxH = 0;
    int16_t chunk = startChunk;
    for (int32_t i = 0; i < frameCount; ++i) {
        CSpriteSurface *frame = (CSpriteSurface *)Mem_Alloc(0x3c);
        if (frame)
            memset(frame, 0, sizeof(CSpriteSurface));               // 15 dwords (decompile 0x00503620)
        SpriteSheet_Load3(frame, chunk, archive, bScale);           // ECX=frame; no NULL guard (original)
        if ((int32_t)maxW < frame->width)  maxW = (int16_t)frame->width;
        if ((int32_t)maxH < frame->height) maxH = (int16_t)frame->height;
        self->frames[i] = frame;
        chunk = (int16_t)(chunk + chunkStep);
    }
    if (bgSaveMode > 0)
        self->bgSurfaces[0] = QuickSurfaceCreate((int32_t)maxW, (int32_t)maxH); // MOVSX'd WORD slots
    if (bgSaveMode == 2)
        self->bgSurfaces[1] = QuickSurfaceCreate((int32_t)maxW, (int32_t)maxH);
    self->bgSaveMode = bgSaveMode;                                  // byte (+0x50)
    self->frameAccum = 0;
    self->currentFrame = self->frames[0];
    return 0;
}
RE_REPLACE_SIG(0x00503620, CAnimatedSprite_LoadFramesFromArchive, "sprite", "83ec0c5355");

// ===========================================================================
// 0x00503780  CAnimatedSprite_LoadScaledFramesFromArchive
// Same as 0x00503620 but the bScale dword is replaced by the TWO floats scaleX,
// scaleY passed straight to SpriteSheet_Load4, and RET is 0x1c.  Ghidra decompile
// this session: `if (0 < param_3) { ... } return 0xff` shape, identical loop
// (Mem_Alloc 0x3c, WORD maxW/maxH, QuickSurfaceCreate on SIGNED byte tests).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_LoadScaledFramesFromArchive(
        CAnimatedSprite *self, int16_t startChunk, void *archive, int16_t frameCount,
        int8_t chunkStep, int8_t bgSaveMode, float scaleX, float scaleY)
{
    if (self->frames)
        return 0xff;
    if (frameCount < 1)
        return 0xff;
    self->frameCount = frameCount;
    self->frames = (CSpriteSurface **)CRT_malloc((uint32_t)frameCount * 4);
    int16_t maxW = 0, maxH = 0;
    int16_t chunk = startChunk;
    for (int32_t i = 0; i < frameCount; ++i) {
        CSpriteSurface *frame = (CSpriteSurface *)Mem_Alloc(0x3c);
        if (frame)
            memset(frame, 0, sizeof(CSpriteSurface));
        SpriteSheet_Load4(frame, chunk, archive, scaleX, scaleY);   // no NULL guard (original)
        if ((int32_t)maxW < frame->width)  maxW = (int16_t)frame->width;
        if ((int32_t)maxH < frame->height) maxH = (int16_t)frame->height;
        self->frames[i] = frame;
        chunk = (int16_t)(chunk + chunkStep);
    }
    if (bgSaveMode > 0)
        self->bgSurfaces[0] = QuickSurfaceCreate((int32_t)maxW, (int32_t)maxH); // 0x005038a9 CALL 0x00500bc0
    if (bgSaveMode == 2)
        self->bgSurfaces[1] = QuickSurfaceCreate((int32_t)maxW, (int32_t)maxH); // 0x005038c0
    self->bgSaveMode = bgSaveMode;
    self->frameAccum = 0;
    self->currentFrame = self->frames[0];
    return 0;
}
RE_REPLACE_SIG(0x00503780, CAnimatedSprite_LoadScaledFramesFromArchive, "sprite", "83ec0c5355");

// ===========================================================================
// 0x005038f0  CAnimatedSprite_ReleaseAllFrames
// thiscall ECX=self, RET 0 (menu.cpp:443).  Releases bgSurfaces[0] then [1]
// (slot +0x08), then per frame: release its surface, zero the 15 dwords,
// Mem_Free the frame (0x00523220), NULL the array slot; loop index is a SIGNED
// WORD against the frameCount WORD.  Then frees the array itself (second guard),
// and zeroes frames/currentFrame/bgSurfaces[0/1]/frameAccum/frameCount/bgSaved[0/1]
// - NOT frameChangedCount, NOT bgSaveMode (decompile 0x005038f0 this session).
// ===========================================================================
void __attribute__((thiscall)) CAnimatedSprite_ReleaseAllFrames(CAnimatedSprite *self)
{
    for (int k = 0; k < 2; ++k) {
        void *s = self->bgSurfaces[k];
        if (s)
            ((SfcReleaseFn)((*(void ***)s)[0x08 / 4]))(s);
    }
    if (self->frames) {
        for (int16_t i = 0; i < self->frameCount; ++i) {            // short index, signed count
            CSpriteSurface *frame = self->frames[i];
            if (frame) {
                if (frame->surface)
                    ((SfcReleaseFn)((*(void ***)frame->surface)[0x08 / 4]))(frame->surface);
                memset(frame, 0, sizeof(CSpriteSurface));
                Mem_Free(frame);
                self->frames[i] = 0;
            }
        }
    }
    if (self->frames)
        Mem_Free(self->frames);
    self->frames = 0;
    self->currentFrame = 0;
    self->bgSurfaces[0] = 0;
    self->bgSurfaces[1] = 0;
    self->frameAccum = 0;
    self->frameCount = 0;
    self->bgSaved[0] = 0;
    self->bgSaved[1] = 0;
}
RE_REPLACE_SIG(0x005038f0, CAnimatedSprite_ReleaseAllFrames, "sprite", "5153558be9");

// ===========================================================================
// 0x005039c0  CAnimatedSprite_BlitWithBackground
// thiscall ECX=self (ESI), stack: target (EBP=[ESP+0x14] at 0x00503a2c after 4 pushes),
// page BYTE in BL; RET 0x8 (epilogue 0x00503a55 `c20800`).  page > 1 (signed) -> 0xff
// at entry.  Saves the screen area UNDER the current frame into bgSurfaces[page],
// then blits the frame; AL 0xff = "nothing blitted" (page 1 with single-page mode).
// Software save-under (0x00503a61-0x00503a71 push order, verified this session):
//   Surface_SoftwareBlit(src=target, srcRect=&frame->rcDest,
//                        dst=bgSurfaces[p], dstRect=&bgSrcRect[p], flags=0)
// HW save-under (0x00503a78-0x00503a8f): bgSurfaces[p]->Blt(&bgSrcRect[p], target,
//   &frame->rcDest, 0x1000000 /*DDBLT_WAIT*/, 0) - the DESTINATION is the bg buffer,
//   the SOURCE is the screen: screen -> bg, exactly the save.
// currentFrame is dereferenced with NO NULL check (0x00503a97 MOV ESI,[ESI+4];
// MOV ECX,[ESI] straight through).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_BlitWithBackground(
        CAnimatedSprite *self, void *target, int8_t page)
{
    if (page > 1)
        return 0xff;
    const int32_t p = page;
    CSpriteSurface *frame = self->currentFrame;
    self->bgSrcRect[p].left   = 0;                                  // 0x005039f6/0x005039fc
    self->bgSrcRect[p].top    = 0;
    self->bgSrcRect[p].right  = frame->rcDest.right  - frame->rcDest.left;  // 0x00503a01/0x00503a0d
    self->bgSrcRect[p].bottom = frame->rcDest.bottom - frame->rcDest.top;
    self->bgDestRect[p] = frame->rcDest;                            // copy at +0x10+p*0x10 (0x00503a33-0x3c)
    if (self->bgSaveMode > 0) {                                     // signed byte, 0x00503a3f TEST/JLE
        if (page == 1 && self->bgSaveMode == 1)
            return 0xff;                                            // 0x00503a46-0x00503a55 OR AL,0xff; RET 8
        if (g_bSoftwareBlit_5b7fe4) {                                // 0x00503a58
            Surface_SoftwareBlit(target, &frame->rcDest, self->bgSurfaces[p], &self->bgSrcRect[p], 0);
        } else {
            void *bg = self->bgSurfaces[p];
            ((SfcBltFn)((*(void ***)bg)[0x14 / 4]))(bg, &self->bgSrcRect[p], target,
                                                    &frame->rcDest, 0x1000000, 0);
        }
        self->bgSaved[p] = 1;                                       // 0x00503a92
    }
    frame = self->currentFrame;
    if (frame->surface) {                                           // no frame NULL check (original)
        if (g_bSoftwareBlit_5b7fe4) {                                // 0x00503aa0
            Surface_SoftwareBlit(frame->surface, &frame->rcSrc, target, &frame->rcDest, 1);
            return 0;                                               // 0x00503ab8 XOR AL,AL
        }
        ((SfcBltFastFn)((*(void ***)target)[0x1c / 4]))(target,
                frame->rcDest.left, frame->rcDest.top, frame->surface, &frame->rcSrc, 0x11);
    }
    return 0;
}
RE_REPLACE_SIG(0x005039c0, CAnimatedSprite_BlitWithBackground, "sprite", "538a5c240c");

// ===========================================================================
// 0x00503ae0  CAnimatedSprite_BlitCurrentFrame
// thiscall ECX=self, stack: target; RET 4 (prologue "8b41045657" = MOV EAX,[ECX+4]
// first - currentFrame fetched before anything, NO NULL check on the frame).
// Blits only the current frame (no background save).  AL = 0 (XOR AL,AL before RET).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_BlitCurrentFrame(CAnimatedSprite *self, void *target)
{
    CSpriteSurface *frame = self->currentFrame;
    if (frame->surface) {
        if (g_bSoftwareBlit_5b7fe4)
            Surface_SoftwareBlit(frame->surface, &frame->rcSrc, target, &frame->rcDest, 1);
        else
            ((SfcBltFastFn)((*(void ***)target)[0x1c / 4]))(target,
                    frame->rcDest.left, frame->rcDest.top, frame->surface, &frame->rcSrc, 0x11);
    }
    return 0;
}
RE_REPLACE_SIG(0x00503ae0, CAnimatedSprite_BlitCurrentFrame, "sprite", "8b41045657");

// ===========================================================================
// 0x00503b30  CAnimatedSprite_RestoreSaveNewAndBlit
// thiscall ECX=self (ESI); stack: target (EBP = [ESP+0x14] after the 4 pushes),
// page BYTE (AL at entry, MOVSX'd into EDI at 0x00503b68); RET 8.  Name as in
// menu.cpp:2229.  Body read from the disassembly THIS session:
//   0x00503b37-0x00503b56  guards: page==1 && (unsigned byte)bgSaveMode==1 -> 0xff;
//                          then page>1 (SIGNED byte compare) -> 0xff.
//   0x00503b60-0x00503b62  bgSaveMode <= 0 (signed) -> jumps straight to
//                          0x00503c5d: no restore, no save, no bgSaved write.
//   0x00503b6b-0x00503bbd  restore, only when bgSaved[page] != 0:
//                          SW Surface_SoftwareBlit(bgSurfaces[p], &bgSrcRect[p],
//                             target, &bgDestRect[p], 0)      (0x00503b7c-0x00503b94)
//                          HW target->Blt(&bgDestRect[p], bgSurfaces[p],
//                             &bgSrcRect[p], 0x1000000, 0)    (0x00503b9b-0x00503bbd)
//   0x00503bc0-0x00503c1b  rebuild bgSrcRect[p]={0,0,w,h} and bgDestRect[p]=
//                          currentFrame->rcDest.  This runs even when there was
//                          nothing to restore: the JZ at 0x00503b71 lands here.
//   0x00503c1e-0x00503c58  save the area under the frame (SW src=target,
//                          dst=bgSurfaces[p]; HW bg->Blt(&srcRect, target,
//                          &frame->rcDest, 0x1000000, 0)), then bgSaved[p] = 1.
//   0x00503c5d-0x00503ca3  blit the current frame (SW flags 1, HW BltFast 0x11);
//                          AL = 0 on every path that did not return 0xff
//                          (XOR AL,AL at 0x00503c7e and 0x00503ca0).
// currentFrame is dereferenced with no NULL check (0x00503c5d MOV ESI,[ESI+4]).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_RestoreSaveNewAndBlit(
        CAnimatedSprite *self, void *target, int8_t page)
{
    if (page == 1 && (uint8_t)self->bgSaveMode == 1)               // 0x00503b37-0x00503b43
        return 0xff;
    if (page > 1)                                                  // 0x00503b4c-0x00503b50
        return 0xff;
    const int32_t p = page;
    if (self->bgSaveMode > 0) {                                    // 0x00503b59 TEST CL,CL / JLE
        if (self->bgSaved[p]) {                                    // 0x00503b6b-0x00503b71
            if (g_bSoftwareBlit_5b7fe4) {
                Surface_SoftwareBlit(self->bgSurfaces[p], &self->bgSrcRect[p],
                                     target, &self->bgDestRect[p], 0);
            } else {
                void *bg = self->bgSurfaces[p];
                ((SfcBltFn)((*(void ***)target)[0x14 / 4]))(target, &self->bgDestRect[p],
                        bg, &self->bgSrcRect[p], 0x1000000, 0);
            }
        }
        CSpriteSurface *frame = self->currentFrame;                // 0x00503bdc
        self->bgSrcRect[p].left   = 0;                             // 0x00503bd6
        self->bgSrcRect[p].top    = 0;                             // 0x00503bcf
        self->bgSrcRect[p].right  = frame->rcDest.right  - frame->rcDest.left;   // 0x00503be5
        self->bgSrcRect[p].bottom = frame->rcDest.bottom - frame->rcDest.top;    // 0x00503bf1
        self->bgDestRect[p] = frame->rcDest;                       // 0x00503bfd-0x00503c1b
        if (g_bSoftwareBlit_5b7fe4) {                               // 0x00503c1e-0x00503c37
            Surface_SoftwareBlit(target, &frame->rcDest, self->bgSurfaces[p],
                                 &self->bgSrcRect[p], 0);
        } else {
            void *bg = self->bgSurfaces[p];                        // 0x00503c41
            ((SfcBltFn)((*(void ***)bg)[0x14 / 4]))(bg, &self->bgSrcRect[p],
                    target, &frame->rcDest, 0x1000000, 0);
        }
        self->bgSaved[p] = 1;                                      // 0x00503c58
    }
    CSpriteSurface *frame = self->currentFrame;                    // 0x00503c5d
    if (frame->surface) {                                          // 0x00503c62 TEST/JZ
        if (g_bSoftwareBlit_5b7fe4) {
            Surface_SoftwareBlit(frame->surface, &frame->rcSrc, target, &frame->rcDest, 1);
        } else {
            ((SfcBltFastFn)((*(void ***)target)[0x1c / 4]))(target,
                    frame->rcDest.left, frame->rcDest.top, frame->surface, &frame->rcSrc, 0x11);
        }
    }
    return 0;
}
RE_REPLACE_SIG(0x00503b30, CAnimatedSprite_RestoreSaveNewAndBlit, "sprite", "8a44240853");

// ===========================================================================
// 0x00503cb0  CAnimatedSprite_RestoreBackground
// thiscall ECX=self, stack: target (dword), page BYTE; RET 8.  Name and RET match
// the extern menu.cpp:446.  Same two guards as 0x00503b30 (0x00503cb8-0x00503cd6),
// but this one only restores, and only when bgSaveMode > 0 AND bgSaved[page]:
//   SW 0x00503ced-0x00503d09 Surface_SoftwareBlit(bgSurfaces[p], &bgSrcRect[p],
//                                                 target, &bgDestRect[p], 0)
//   HW 0x00503d15-0x00503d3b target->Blt(&bgDestRect[p], bgSurfaces[p],
//                                        &bgSrcRect[p], 0x1000000, 0) and the
//      HRESULT is stored to g_lastBlitResult_5b3a50 (MOV [0x005b3a50],EAX) -
//      unlike 0x00503b30, which discards it.
// AL is 0 on every exit (OR AL,0xff only in the two guard paths).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_RestoreBackground(
        CAnimatedSprite *self, void *target, int8_t page)
{
    if (page == 1 && (uint8_t)self->bgSaveMode == 1)               // 0x00503cb5-0x00503cbf
        return 0xff;
    if (page > 1)                                                  // 0x00503cc6-0x00503cca
        return 0xff;
    const int32_t p = page;
    if (self->bgSaveMode > 0 && self->bgSaved[p]) {                // 0x00503cd4-0x00503ce1
        if (g_bSoftwareBlit_5b7fe4) {
            Surface_SoftwareBlit(self->bgSurfaces[p], &self->bgSrcRect[p],
                                 target, &self->bgDestRect[p], 0);
        } else {
            void *bg = self->bgSurfaces[p];
            g_lastBlitResult_5b3a50 =
                ((SfcBltFn)((*(void ***)target)[0x14 / 4]))(target, &self->bgDestRect[p],
                        bg, &self->bgSrcRect[p], 0x1000000, 0);
        }
    }
    return 0;
}
RE_REPLACE_SIG(0x00503cb0, CAnimatedSprite_RestoreBackground, "sprite", "8a44240856");

// ===========================================================================
// 0x00503d50  CAnimatedSprite_BlitIfFrameChanged
// thiscall ECX=self (ESI); args, left to right, from the RET 0xc slots:
//   target -> ECX (PUSHed at 0x00503d67), page BYTE -> BL (PUSHed at 0x00503d66,
//   MOVSX'd at 0x00503d6f), minChangedCount dword -> [ESP+0xc] at entry (the
//   first instruction reads it: MOV EAX,[ESP+0xc]; INC EAX).
// 0x00503d58 CMP dword [ESI+0x54],EAX / JGE -> if the frame has stayed put
// frameChangedCount+1 or more times, skip the blit and return NULL (0x00503d7d).
// Otherwise CAnimatedSprite_BlitWithBackground(target, page) (CALL 0x005039c0)
// and return the page's destination RECT: (char *)self + (MOVSX(BL)+1)*0x10
// = &self->bgDestRect[page] (0x00503d6f-0x00503d77).
// ===========================================================================
RECT *__attribute__((thiscall)) CAnimatedSprite_BlitIfFrameChanged(
        CAnimatedSprite *self, void *target, int8_t page, int32_t minChangedCount)
{
    if (self->frameChangedCount >= minChangedCount + 1)            // 0x00503d57-0x00503d5b
        return 0;
    CAnimatedSprite_BlitWithBackground(self, target, page);        // 0x00503d6a
    return &self->bgDestRect[(int32_t)page];                       // 0x00503d6f-0x00503d77
}
RE_REPLACE_SIG(0x00503d50, CAnimatedSprite_BlitIfFrameChanged, "sprite", "8b44240c56");

// ===========================================================================
// 0x00503d90  CAnimatedSprite_AdvanceFrameFixedPoint
// thiscall ECX=self, stack: delta (dword); RET 4, result in AL (0/1).
// 8.8 fixed point: one full cycle = frameCount << 8.
//   0x00503d98 MOVSX ECX,word [+0x5c]; total = fc << 8.
//   0x00503da0-0x00503dad  wrap the delta into (-total, total): the guard is
//        `delta > total || -delta > total` (NEG + JLE pair) - NOT >=, so a delta
//        exactly equal to total is left alone and goes through IDIV (0 % total).
//   0x00503db4-0x00503dcb  acc = delta + frameAccum; if (acc ^ frameAccum) has no
//        bit set at or above 0x100 the 8.8 integer part is unchanged -> the frame
//        did not move: ++frameChangedCount; otherwise frameChangedCount = 0.
//   0x00503dd1-0x00503e11  if ((acc>>8) > fc-1) acc -= total (forward wrap) and
//        store; else if (acc >= 0) keep; else acc += fc<<8 (backward wrap).
//        Each storing path also sets currentFrame = frames[acc>>8].
//   0x00503e14-0x00503e27  tail: currentFrame = frames[frameAccum>>8] always, and
//        with SUM = folded delta + frameAccum (ADD EAX,EDX 0x00503e01):
//        AL = (SUM>>8 > fc-1) ? 1 : (SUM < 0)  (SAR/CMP/JLE 0x00503e0e-0x00503e13,
//        TEST EAX,EAX/SETL AL 0x00503e20/0x00503e24) - the sign test is on SUM,
//        not on delta (selftest 0x00503d90 case 3, fixed session 125).
// ===========================================================================
uint8_t __attribute__((thiscall)) CAnimatedSprite_AdvanceFrameFixedPoint(
        CAnimatedSprite *self, int32_t delta)
{
    const int32_t fc = self->frameCount;                           // 0x00503d98 MOVSX
    const int32_t total = fc << 8;
    if (delta > total || -delta > total)                           // 0x00503da6 / 0x00503dab
        delta %= total;
    int32_t acc = delta + self->frameAccum;
    if ((acc ^ self->frameAccum) & (int32_t)0xffffff00)            // 0x00503dbd-0x00503dcb
        self->frameChangedCount = 0;
    else
        ++self->frameChangedCount;
    self->frameAccum = acc;
    const int32_t last = fc - 1;
    if ((acc >> 8) > last) {                                       // 0x00503dd1
        acc -= total;
        self->frameAccum = acc;
        self->currentFrame = self->frames[acc >> 8];
    } else if (acc >= 0) {                                         // 0x00503df2
        /* keep frameAccum as stored */
    } else {                                                       // 0x00503df8
        acc += fc << 8;
        self->frameAccum = acc;
        self->currentFrame = self->frames[acc >> 8];
    }
    acc = self->frameAccum;                                        // 0x00503e14
    self->currentFrame = self->frames[acc >> 8];
    const int32_t sum = delta + acc;                               // 0x00503e01 ADD EAX,EDX
    return ((sum >> 8) > last || sum < 0) ? 1 : 0;                 // 0x00503e11 CMP / 0x00503e24 SETL
}
RE_REPLACE_SIG(0x00503d90, CAnimatedSprite_AdvanceFrameFixedPoint, "sprite", "5355568b44");

// ===========================================================================
// 0x00503e30  CAnimatedSprite_SetFrameIndex
// thiscall ECX=self, stack: frame index (dword); RET 4, result unused.
// 0x00503e30 `MOV AX,[ECX+0x5c]` then a WORD TEST: fc == 0 -> return with nothing
// changed.  Index above the last frame wraps with IDIV (signed, so a negative
// index keeps its own sign - as in the original).  frameAccum is then
// index<<8 and currentFrame = frames[frameAccum>>8] (0x00503e4c-0x00503e5e).
// ===========================================================================
void __attribute__((thiscall)) CAnimatedSprite_SetFrameIndex(CAnimatedSprite *self, int32_t index)
{
    const int16_t fc = self->frameCount;                           // 0x00503e30 (WORD read)
    if (fc == 0)
        return;                                                    // 0x00503e36 TEST AX,AX / JZ
    if (index > (int32_t)fc - 1)
        index %= fc;
    self->frameAccum = index << 8;
    self->currentFrame = self->frames[self->frameAccum >> 8];
}
RE_REPLACE_SIG(0x00503e30, CAnimatedSprite_SetFrameIndex, "sprite", "668b415c66");

// ===========================================================================
// 0x00504010  CFogOfWarSpanMap_Construct
// thiscall ECX=self (ESI); RET 0xc, args left to right:
//   rowCount (WORD slot; 0x00504021 `MOV word [ESI+8],DI`), seedX1, spanWidth.
// Call site 0x0050ca80: `PUSH ECX([world+0x338]); PUSH 0; PUSH EDX([world+0x33c])`
// so the world record gives rowCount = +0x33c, spanWidth = +0x338, seed 0.
//   rows      = Mem_Alloc((rowCount & 0xffff) * 4)               0x00504029-0x00504035
//   sentinel  = Mem_Alloc(8) = {0xffff, 0xffff, next=0}          0x00504038-0x00504056
//               (written BEFORE the rowCount test, so a zero-count map still has one)
//   rowCount == 0 -> skip the row loop (0x00504048 `TEST DI,DI; JBE`: TEST only
//               sets ZF, so this is taken exactly when rowCount == 0)
//   per row: node = Mem_Alloc(8); curNode = node; node->x1 = seedX1;
//            node->x2 = (WORD)spanWidth; node->next = sentinel; rows[i] = node
//               (0x00504069-0x005040a1, post-decrement counter)
//   unk_0a = 0; prevNode = curNode = rows[0]  <- rows[0] is read with NO guard,
//               even when rowCount was 0 (0x005040b2) - original quirk
//   totalSpanCount = zero-extended rowCount << 1 as a dword: 0x005040a6 `XOR EDX,EDX` +
//               0x005040a8 `MOV DX,[ESI+8]` then 0x005040ba `SHL EDX,1` (32-bit shift,
//               d1e2) stored `MOV [ESI],EDX` at 0x005040c2 - NO 16-bit truncation
//   spanWidth field = spanWidth & 0xffff (0x005040b4 / 0x005040c4)
// Returns self (0x005040c7).
// ===========================================================================
CFogOfWarSpanMap *__attribute__((thiscall)) CFogOfWarSpanMap_Construct(
        CFogOfWarSpanMap *self, uint16_t rowCount, uint16_t seedX1, uint16_t spanWidth)
{
    self->rowCount = (int16_t)rowCount;                            // 0x00504021
    const uint32_t count = rowCount;                               // 0x0050401a AND 0xffff
    self->rows = (CFogOfWarSpanNode **)Mem_Alloc(count << 2);    // 0x0050402c-0x00504035
    CFogOfWarSpanNode *sentinel = (CFogOfWarSpanNode *)Mem_Alloc(8);
    sentinel->x1 = 0xffff;                                         // 0x0050404b
    sentinel->x2 = 0xffff;                                         // 0x00504050
    sentinel->next = 0;                                            // 0x00504056
    if (rowCount != 0) {
        for (uint32_t i = 1; i <= count; ++i) {                    // 0x00504098-0x005040a1
            CFogOfWarSpanNode *node = (CFogOfWarSpanNode *)Mem_Alloc(8);
            self->curNode = node;                                  // 0x00504075
            node->x1 = seedX1;                                     // 0x00504070/0x00504078
            node->x2 = spanWidth;                                  // 0x00504084 (BP, WORD store)
            node->next = sentinel;                                 // 0x0050408b
            self->rows[i - 1] = node;                              // 0x00504094 [EDX+EDI-4]
        }
    }
    self->unk_0a = 0;                                              // 0x005040ac
    CFogOfWarSpanNode *head = self->rows[0];                       // 0x005040b2 (no guard)
    self->prevNode = head;                                         // 0x005040bc
    self->curNode = head;                                          // 0x005040bf
    self->totalSpanCount = (int32_t)rowCount << 1;                   // 0x005040a6/0xa8 XOR EDX+MOV DX, +0x005040ba SHL EDX,1 (32-bit) / 0x005040c2 MOV [ESI],EDX
    self->spanWidth = (int32_t)(spanWidth & 0xffffu);               // 0x005040b4/0xc4
    return self;
}
RE_REPLACE_SIG(0x00504010, CFogOfWarSpanMap_Construct, "sprite", "535556578b");

// ===========================================================================
// 0x005040d0  CFogOfWarSpanMap_Destruct
// thiscall ECX=self (ESI), plain RET (the pushed ECX is popped back at 0x0050413e).
//   EBX starts as SELF (0x005040d0 `PUSH ECX`, 0x005040d2 `MOV EBX,[ESP+4]`) and
//   is the "sentinel" candidate: the row walks replace it with the first node
//   whose x1 == 0xffff.  If no row list ever reaches a sentinel, the tail
//   `Mem_Free(EBX)` at 0x00504126 frees the MAP ITSELF - the original quirk,
//   kept (the owner at 0x0050ca90 also frees it, i.e. a double free there).
//   rowCount == 0 -> the whole walk is skipped (0x005040dc JBE).
//   Rows are indexed with an UNSIGNED WORD counter (0x00504120 `CMP DI,word; JC`).
//   Per node: prevNode = node (0x005040fb), curNode = node->next (0x00504101),
//   free the node unless x1 == 0xffff.  Then Mem_Free(rows) (0x00504133).
// ===========================================================================
void __attribute__((thiscall)) CFogOfWarSpanMap_Destruct(CFogOfWarSpanMap *self)
{
    CFogOfWarSpanNode *sentinel = (CFogOfWarSpanNode *)self;       // 0x005040d2 (the quirk)
    if ((uint16_t)self->rowCount != 0) {                           // 0x005040dc
        for (uint32_t row = 0; row < (uint32_t)(uint16_t)self->rowCount; ++row) {
            self->curNode = self->rows[row];                       // 0x005040f1
            while (self->curNode) {
                CFogOfWarSpanNode *node = self->curNode;
                self->prevNode = node;                             // 0x005040fb
                self->curNode = node->next;                        // 0x00504101
                if (node->x1 == 0xffff)
                    sentinel = node;                               // 0x0050410b
                else
                    Mem_Free(node);                              // 0x00504110
            }
        }
    }
    Mem_Free(sentinel);                                          // 0x00504126
    Mem_Free(self->rows);                                        // 0x00504133
}
RE_REPLACE_SIG(0x005040d0, CFogOfWarSpanMap_Destruct, "sprite", "51538b5c24");

// ===========================================================================
// 0x00504140  CFogOfWarSpanMap_RevealScanlineSpan
// thiscall ECX=self (ESI); RET 0xc, args: row (WORD compare at 0x0050414a
// `CMP AX,word [ESI+8]` / JNC -> row >= rowCount returns), then the two x
// arguments (dwords, compared as WORDs).  0x0050415c-0x00504165 orders them:
// after the optional swap, DI = xLo = min(xa,xb), BX = xHi = max(xa,xb)
// (16-bit UNSIGNED compares throughout).
// 0x00504167 `CMP AX,0x77 / JNZ`, and the 0x77 branch is `MOV EAX,0x77` - a
// clamp that cannot change anything, kept as a no-op (the AND EAX,0xffff at
// 0x00504172 is what actually limits the row index).
// Walk of rows[row] (curNode/nextNode member scratch at 0x00504185/0x00504196/
// 0x00504212), per node with n1 = x1, n2 = x2:
//   n1 >  xHi           -> return (0x0050419f JA: the rest of the row is further right)
//   n2 <  xLo           -> next node (0x005041ac JC)
//   n1 >= xLo, n2 <= xHi -> the reveal covers the node: unlink it from the list
//        (head slot at 0x005041d1, else the predecessor found by a scan from the
//        head at 0x005041df-0x005041eb), Mem_Free, --totalSpanCount, next (0x005041ee)
//   n1 >= xLo, n2 >  xHi -> node->x1 = xHi+1, return (0x0050425e-0x00504262)
//   n1 <  xLo, n2 >  xHi -> SPLIT: new node {xHi+1, old x2, old next},
//        node->x2 = xLo-1, node->next = new, ++totalSpanCount, return
//        (0x00504222-0x00504255)
//   n1 <  xLo, n2 <= xHi -> node->x2 = xLo-1, next (0x00504206-0x00504209)
// No return value (RET 0xc, EAX dead).
// ===========================================================================
void __attribute__((thiscall)) CFogOfWarSpanMap_RevealScanlineSpan(
        CFogOfWarSpanMap *self, int16_t row, uint16_t xa, uint16_t xb)
{
    if ((uint16_t)row >= (uint16_t)self->rowCount)                 // 0x0050414a-0x0050414e
        return;
    uint16_t xLo = xa, xHi = xb;
    if (xLo > xHi) {                                               // 0x0050415c-0x00504165
        const uint16_t t = xLo; xLo = xHi; xHi = t;
    }
    if (row == 0x77)                                               // 0x00504167-0x0050416d
        row = 0x77;                                                // no-op, as in the original
    const uint32_t r = (uint32_t)(uint16_t)row;                    // 0x00504172-0x0050417a
    self->curNode = self->rows[r];                                 // 0x00504185
    while (self->curNode) {
        CFogOfWarSpanNode *node = self->curNode;                   // 0x0050418e
        self->nextNode = node->next;                               // 0x00504196
        const uint16_t n1 = node->x1, n2 = node->x2;
        if (n1 > xHi)                                              // 0x0050419f
            return;
        if (n2 >= xLo) {                                           // 0x005041ac (JC = n2 < xLo)
            if (n1 >= xLo) {                                       // 0x005041b1
                if (n2 > xHi) {                                    // 0x005041c0
                    node->x1 = (uint16_t)(xHi + 1u);               // 0x00504261-0x00504262
                    return;
                }
                CFogOfWarSpanNode **link = &self->rows[r];         // 0x005041c2-0x005041cf
                if (*link != node) {
                    CFogOfWarSpanNode *prev = *link;               // 0x005041d8-0x005041e6
                    while (prev->next != node)
                        prev = prev->next;
                    link = &prev->next;
                }
                *link = node->next;                                // 0x005041d4/0x005041eb
                Mem_Free(node);                                  // 0x005041f2
                --self->totalSpanCount;                            // 0x005041f7-0x005041fd
            } else if (n2 > xHi) {                                 // 0x005041b6 -> 0x00504222
                CFogOfWarSpanNode *node2 = (CFogOfWarSpanNode *)Mem_Alloc(8);
                node2->x1 = (uint16_t)(xHi + 1u);                  // 0x0050422c-0x0050422d
                node2->x2 = node->x2;                              // 0x00504234-0x00504238
                node2->next = node->next;                          // 0x0050423c-0x00504242
                node->x2 = (uint16_t)(uint16_t)(xLo - 1u);         // 0x00504233/0x00504248
                node->next = node2;                                // 0x0050424c-0x0050424f
                ++self->totalSpanCount;                            // 0x00504252-0x00504255
                return;
            } else {
                node->x2 = (uint16_t)(uint16_t)(xLo - 1u);         // 0x00504206-0x00504209
            }
        }
        self->curNode = self->nextNode;                            // 0x0050420d-0x00504215
    }
}
RE_REPLACE_SIG(0x00504140, CFogOfWarSpanMap_RevealScanlineSpan, "sprite", "8b44240453");

// ===========================================================================
// 0x00504270  CFogOfWarSpanMap_SerializeToNormalizedSpans
// thiscall ECX=self (ESI), plain RET (PUSH ECX / POP ECX), EAX = the result.
// savegame.cpp:1245 calls this VA for the chunk-12 payload.
//   floats = Mem_Alloc(totalSpanCount << 3)   (0x00504277-0x0050428d; NO NULL
//       check - EBX is used as the write cursor whatever Mem_Alloc returned)
//   for row in 0..rowCount-1 (guard 0x00504289 JBE, bound `JL` 0x00504309 against
//   a zero-extended WORD), walk rows[row] through curNode (0x0050429a/0x005042fb):
//     node->x1 == 0xffff (the shared sentinel) -> write the pair -1.0f, -1.0f
//        (0x005042b6/0x005042bc store the 0xbf800000 bit pattern directly)
//     else -> x1/spanWidth and x2/spanWidth, each FILD of a ZERO-EXTENDED WORD
//        divided by the SIGNED dword at +0x04 (0x005042cd-0x005042d8,
//        0x005042e1-0x005042ec).  Index++ per node (floats + 8).
//   hdr = Mem_Alloc(0x10); when non-NULL hdr->pSpanData is zeroed first
//   (0x00504319), then hdr->pSpanData = floats is written UNGUARDED - with a NULL
//   hdr that is a write to address 0 (0x00504321 XOR EAX,EAX / 0x00504323).
//   hdr+0x04 = spanWidth dword, hdr+0x08 = (uint32)(uint16)rowCount,
//   hdr+0x0c = totalSpanCount (0x0050432a/0x00504332/0x00504339).  Returns hdr.
// The 0x10 header is spelled SFogOfWarSerializedSpans in savegame.h:193.
// ===========================================================================
CFogOfWarSerializedSpans *__attribute__((thiscall)) CFogOfWarSpanMap_SerializeToNormalizedSpans(
        CFogOfWarSpanMap *self)
{
    float *floats = (float *)Mem_Alloc((uint32_t)self->totalSpanCount << 3);   // 0x0050427c
    uint32_t idx = 0;                                                            // EDX
    if ((uint16_t)self->rowCount != 0) {                                         // 0x00504289
        for (int32_t row = 0; row < (int32_t)(uint16_t)self->rowCount; ++row) {   // 0x00504302-0x00504309
            self->curNode = self->rows[row];                                     // 0x0050429a
            while (self->curNode) {
                CFogOfWarSpanNode *node = self->curNode;                         // 0x005042a9
                float *out = floats + (idx << 1);                                // 0x005042a6 LEA EBX+EDX*8
                if (node->x1 == 0xffff) {                                        // 0x005042af
                    out[0] = -1.0f;                                              // 0xbf800000
                    out[1] = -1.0f;                                              // 0xbf800000
                } else {
                    // FILD (zero-extended word) / FIDIV signed dword [ESI+0x04] in 80-bit,
                    // one FSTP dword rounding (0x005042cd-0x005042ec): long double operands.
                    out[0] = (long double)(int32_t)(uint16_t)node->x1
                             / (long double)self->spanWidth;                     // 0x005042d1/0x005042d5
                    out[1] = (long double)(int32_t)(uint16_t)node->x2
                             / (long double)self->spanWidth;                     // 0x005042e5/0x005042e9
                }
                ++idx;                                                           // 0x005042f2
                self->curNode = node->next;                                      // 0x005042f6-0x005042fb
            }
        }
    }
    CFogOfWarSerializedSpans *hdr = (CFogOfWarSerializedSpans *)Mem_Alloc(0x10);  // 0x0050430d
    if (hdr)
        hdr->pSpanData = 0;                                                      // 0x00504319
    hdr->pSpanData = floats;                       // 0x00504323: writes to NULL if the alloc failed
    hdr->spanWidth = (uint32_t)self->spanWidth;                                  // 0x0050432a
    hdr->rowCount = (uint32_t)(uint16_t)self->rowCount;                          // 0x00504332
    hdr->spanCount = self->totalSpanCount;                                       // 0x00504339
    return hdr;
}
RE_REPLACE_SIG(0x00504270, CFogOfWarSpanMap_SerializeToNormalizedSpans, "sprite", "515355568b");

// ===========================================================================
// 0x00504340  CFogOfWarSpanMap_DeserializeFromNormalizedSpans
// thiscall ECX=self (ESI), stack: const CFogOfWarSerializedSpans *src; RET 4,
// AL = 1 on success, 0 on either failure exit (0x0050455e XOR AL,AL).
// Four phases, all read from the asm this session (see the address notes below):
//  (1) 0x0050434b-0x00504395 drop the current lists but KEEP the shared sentinel
//      into local [ESP+0x18]. That slot is NOT initialized (no store between
//      0x00504349 and the loop): with rowCount == 0, or old lists containing no
//      0xffff node, phases 2/3 link the rows to UNINITIALIZED STACK GARBAGE at
//      0x00504436/0x005044f0 (original UB; the rebuild uses a deterministic 0).
//  (2) 0x005043bd-0x00504445 rebuild the file's rows into a temporary row-head
//      array of src->rowCount dwords.  A row's node pair is a terminator when its
//      SECOND float is -1.0f (0x005043c4 tests [EBX+4]); the node values are
//      ftol(spanWidth * float) (truncate toward zero, __ftol 0x005283d0), stored
//      as WORDs.  An empty source row (no node before the terminator) -> FAIL.
//      After the terminator 8 bytes are skipped and the row's tail gets `next =
//      sentinel`.  Each row's tail is tracked in the MEMBER self->curNode
//      ([ESI+0x14], zeroed per row at 0x005043bd), NOT in a local - the member
//      state on return (incl. the fail exit) is part of the original.
//  (3) 0x0050444c-0x005044f7 resample onto the map's own rowCount rows:
//      totalSpanCount restarts at (uint16)rowCount (the sentinels are pre-counted),
//      scale = (float)src->rowCount / (float)(uint16)self->rowCount (FILD/FIDIV
//      0x0050445f-0x00504465), and the source row for output row i is
//      __ftol(frac) with frac accumulated in float32 at the END of each iteration
//      (FLD/ftol 0x0050447b, FADD/FSTP 0x005044e3-0x005044f7).  Nodes are copied
//      while node->x2 != 0xffff (0x00504497 - the test is on x2); an empty source
//      row -> FAIL.  curNode is zeroed at 0x00504490.  Tail: next = sentinel.
//  (4) 0x00504505-0x00504551 free the temporary lists (skipping any node with
//      x1 == 0xffff, i.e. the shared sentinel).  The row-pointer ARRAY itself is
//      never freed: 0x00504552 `MOV AL,1` goes straight to the epilogue, so the
//      original LEAKS that block.  Confirmed this session (audit item b).
// ===========================================================================
uint8_t __attribute__((thiscall)) CFogOfWarSpanMap_DeserializeFromNormalizedSpans(
        CFogOfWarSpanMap *self, const CFogOfWarSerializedSpans *src)
{
    // (1) free the old lists, keep the sentinel
    CFogOfWarSpanNode *sentinel = 0;
    if ((uint16_t)self->rowCount != 0) {
        for (uint32_t row = 0; row < (uint32_t)(uint16_t)self->rowCount; ++row) {
            self->curNode = self->rows[row];                       // 0x00504365
            while (self->curNode) {
                CFogOfWarSpanNode *node = self->curNode;
                self->prevNode = node;                             // 0x00504372
                self->curNode = node->next;                        // 0x00504378
                if (node->x1 == 0xffff)
                    sentinel = node;                               // 0x00504380
                else
                    Mem_Free(node);                              // 0x00504385
            }
        }
    }

    // (2) rebuild the file's rows into a temporary array (leaked at the end).
    // M144-13 (row SIGNEDNESS_MISMATCH, asm re-read THIS session): the original
    // treats src->rowCount (DWORD at +0x08) SIGNED: 0x005043b5/0x005043b7
    // `TEST EAX,EAX; JLE 0x0050444b` skips the whole phase when <= 0, and the
    // loop tail 0x00504435-0x00504445 is `INC EBP; MOV EAX,EBP; AND EAX,0xffff;
    // CMP EAX,[EDI+8]; JL 0x005043bd` - the row counter is masked to 16 bits and
    // compared SIGNED; the tmp store 0x00504401-0x00504408 also indexes with
    // row & 0xffff. rowCount 0..0xffff loops exactly rowCount times (unchanged
    // behaviour), a negative rowCount skips the phase, and rowCount > 0xffff
    // loops forever rewriting tmp[0..0xffff] (the original's behaviour; not
    // armable in a self-test - both sides would hang).
    const int32_t srcRows = (int32_t)src->rowCount;
    CFogOfWarSpanNode **tmp = (CFogOfWarSpanNode **)Mem_Alloc((uint32_t)srcRows << 2); // 0x0050439b-0x005043a2 SHL EDX,2
    const float *data = (const float *)src->pSpanData;
    const ld denom = (ld)self->spanWidth;             // FILD dword [ESI+0x4] (0x005043d5/0x005043e7): the int enters the 80-bit register exactly
    uint32_t row = 0;                                                // EBP row counter
    if (srcRows > 0) {                                               // 0x005043b5/0x005043b7
        for (;;) {
            self->curNode = 0;                                       // 0x005043bd (member, not a local tail)
            while (data[1] != -1.0f) {                               // 0x005043c4 tests the pair's 2nd float
                CFogOfWarSpanNode *node = (CFogOfWarSpanNode *)Mem_Alloc(8);
                // 140h-9: the product MUST stay in the 80-bit register. 1998 is
                // FILD dword [ESI+4] / FMUL dword [EBX] / CALL 0x005283d0 with no
                // FSTP between: an exact 80-bit product, chopped. A float-typed
                // product (denom * data[0]) is spilled FSTP dword across the
                // fegetenv/fesetround calls inside x87_ftol (objdump 0x60100d98),
                // which turns 63.99999976 into 64.0 and shifts every near-integer
                // span by +1 (h_single01_monkey replay: 92 of 339 nodes).
                node->x1 = (uint16_t)x87_ftol(denom * (ld)data[0]);       // 0x005043d5-0x005043e1 (__ftol, WORD store)
                node->x2 = (uint16_t)x87_ftol(denom * (ld)data[1]);       // 0x005043e7-0x005043f5 (same unrounded 80-bit product)
                if (self->curNode) self->curNode->next = node;       // 0x005043f6-0x0050440d
                else tmp[row & 0xffff] = node;                       // 0x00504401-0x00504408 (AND EAX,0xffff)
                self->curNode = node;                                // 0x00504413
                data += 2;                                           // 0x00504410 ADD EBX,8
            }
            if (!self->curNode)
                return 0;                                            // 0x00504423-0x00504428 -> 0x0050455e
            data += 2;                                               // 0x00504432 skip the terminator pair
            self->curNode->next = sentinel;                          // 0x0050442e/0x00504436 (sentinel local [ESP+0x18])
            ++row;                                                   // 0x00504435 INC EBP
            if (!((int32_t)(row & 0xffff) < srcRows))                // 0x00504439-0x00504445 AND/CMP/JL
                break;
        }
    }

    // (3) resample onto the map's own rows
    self->totalSpanCount = (int32_t)(uint16_t)self->rowCount;      // 0x00504451/0x0050445b
    float frac = 0.0f;                                             // 0x00504469
    const float scale = (float)(int32_t)srcRows
                        / (float)(int32_t)(uint16_t)self->rowCount; // 0x0050445f-0x00504465
    for (uint32_t out = 0; out < (uint32_t)(uint16_t)self->rowCount; ++out) {
        CFogOfWarSpanNode *node = tmp[x87_ftol((long double)frac)];              // 0x0050447b FLD + __ftol
        self->curNode = 0;                                         // 0x00504490 (member tracks the output row tail)
        while (node->x2 != 0xffff) {                               // 0x00504497 (test on x2)
            CFogOfWarSpanNode *node2 = (CFogOfWarSpanNode *)Mem_Alloc(8);
            node2->x1 = node->x1;                                  // 0x005044a4
            node2->x2 = node->x2;                                  // 0x005044ac
            if (self->curNode) self->curNode->next = node2;        // 0x005044b5-0x005044c8
            else self->rows[out] = node2;                          // 0x005044bc-0x005044c3
            self->curNode = node2;                                 // 0x005044cd
            ++self->totalSpanCount;                                // 0x005044cb/0x005044d3-0x005044d4 (INC [ESI])
            node = node->next;                                     // 0x005044d0
        }
        if (!self->curNode)
            return 0;                                              // 0x005044dc-0x005044e1 -> 0x0050455e
        self->curNode->next = sentinel;                            // 0x005044eb/0x005044f0
        frac += scale;                                             // 0x005044e9-0x005044f7 (float32)
    }

    // (4) drop the temporary lists; the tmp ARRAY stays allocated (original leak).
    // The walk goes through the MEMBERS curNode/prevNode, like phase 1 (0x00504505-0x00504551).
    // M144-13: same SIGNED guard and masked index as phase 2 (asm THIS session):
    // 0x0050450a/0x0050450c `TEST EAX,EAX; JLE 0x00504552`; 0x00504510 reads
    // tmp at the masked counter; tail 0x00504546-0x00504550 `INC EBX; MOV EAX,EBX;
    // AND EAX,0xffff; CMP EAX,[EDI+8]; JL 0x00504510`.
    row = 0;                                                       // EBX row counter
    if (srcRows > 0) {                                             // 0x00504505-0x0050450c
        for (;;) {
            self->curNode = tmp[row & 0xffff];                     // 0x00504510-0x00504519 (member, stored even when 0)
            while (self->curNode) {                                // 0x0050451c
                CFogOfWarSpanNode *node = self->curNode;           // 0x0050451e
                self->prevNode = node;                             // 0x00504523
                self->curNode = node->next;                        // 0x00504529
                if (node->x1 != 0xffff)                            // 0x0050452c
                    Mem_Free(node);                              // 0x00504533-0x00504534
            }
            ++row;                                                 // 0x00504546 INC EBX
            if (!((int32_t)(row & 0xffff) < srcRows))              // 0x00504547-0x00504550
                break;
        }
    }
    return 1;                                                      // 0x00504552 MOV AL,1
}
RE_REPLACE_SIG(0x00504340, CFogOfWarSpanMap_DeserializeFromNormalizedSpans, "sprite", "83ec105355");

// ===========================================================================
// 0x00504710  MeasureTooltipDimensions
// fastcall: ECX = text (saved to EBP / [ESP+0x1c]), EDX = outWidth (saved to the
// local at [ESP+0x20]), stack arg = outHeight; RET 4.  Name as in menu.cpp:2136.
//   0x00504716 ESI = 0x140 (the "full width" reference), compared with
//       g_nScreenWidth_5b75e0: 640-wide -> EDI/EBX/the two slots = 5 and font 0xc
//       (0x00504745-0x00504755); 320-wide -> 3 and font 0x12
//       (0x0050472f-0x0050473f).  All four pad copies hold the SAME constant, so
//       they are one C local here.  The font id is only byte-written but is read
//       back as a dword at 0x00504759 (stale upper bytes); CFontManager_SelectAndLoadFont
//       takes the byte.
//   0x00504764 CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, fontId)
//   0x00504769-0x00504770 wrapW = (int16)(0x140 - pad - pad) (MOVSX of SI)
//   0x00504778 CFontManager_GetWrappedTextHeight(mgr, text, wrapW)
//   0x00504785-0x00504790 line height = MOVSX of the SIGNED BYTE at
//       [fontRec+0x21d] (rec = [mgr+8]); if the wrapped height equals it, the
//       text fits on one line: width = GetStringWidth(text) when that WORD is
//       <= wrapW (0x0050479f CMP AX,SI / JLE), else wrapW (0x005047a4).
//       Otherwise the width is wrapW.
//   0x005047ae-0x005047c4 *outWidth = (int16)(pad + pad + width),
//                               *outHeight = (int16)(pad + pad + wrappedH)
// ===========================================================================
void __attribute__((fastcall)) MeasureTooltipDimensions(
        const char *text, int16_t *outWidth, int16_t *outHeight)
{
    const int32_t fullW = 0x140;                                   // 0x00504716 MOV ESI,0x140
    int32_t pad;                                                   // EDI/EBX + two slots, one value
    uint8_t fontId;
    if ((int16_t)g_nScreenWidth_5b75e0 == (int16_t)fullW) {                // 0x0050471b / 0x0050472d
        pad = 3; fontId = 0x12;                                    // 0x0050472f-0x0050473f
    } else {
        pad = 5; fontId = 0x0c;                                    // 0x00504745-0x00504755
    }
    void *mgr = g_pFontManager_5b7e50;
    CFontManager_SelectAndLoadFont(mgr, fontId);                   // 0x00504763-0x00504764
    const int32_t wrapW = fullW - pad - pad;                       // 0x00504769-0x0050476b
    const int32_t wrappedH = CFontManager_GetWrappedTextHeight(
            mgr, text, (int32_t)(int16_t)(uint16_t)wrapW);         // 0x0050476d MOVSX ECX,SI
    int32_t width;
    if ((int16_t)wrappedH == Font_LineHeightByte(mgr)) {           // 0x00504785-0x00504793
        const int32_t oneLineW = CFontManager_GetStringWidth(mgr, text);   // 0x0050479a
        width = ((int16_t)oneLineW <= (int16_t)(uint16_t)wrapW) ? oneLineW : wrapW;
    } else {
        width = wrapW;                                             // 0x005047a4 MOV EAX,ESI
    }
    *outWidth  = (int16_t)(uint16_t)(pad + pad + width);           // 0x005047ae-0x005047bb
    *outHeight = (int16_t)(uint16_t)(pad + pad + wrappedH);        // 0x005047b0-0x005047c4
}
RE_REPLACE_SIG(0x00504710, MeasureTooltipDimensions, "sprite", "83ec145355");

// ===========================================================================
// RE_SELFTEST_SKIP(0x005047d0): the QuickSurfaceCreate 0x00500bc0 factory chain
// and the rcSurface Blt (surface vtable +0x14) are mockable like st_font.cpp,
// but BOTH color-depth branches then run an UNBUILT outline-box original that
// Lock()s the surface and writes its frame through the desc pitch:
// Draw8BitOutlineBox 0x00501bf0 (depth 8) stores at bits + pitch*row and AVs
// past any bounded mock bits buffer (fault at 0x00501d2c); the depth!=8 arm
// calls ConvertColor 0x00500d80 then 0x00501a00, whose row-count is a WORD read
// from E+0x14 — a slot the Ctor never pushes (the 1998 caller frame sits there).
// Those outline-box primitives need a dedicated locked-bits + pitch fixture
// (the font/surface batch owns 0x00501bf0/0x00501a00), so no case of the Ctor
// can reach its RET self. Fixture chain + arms documented in this session.
// ===========================================================================
// 0x005047d0  CTooltipBox_Ctor
// thiscall ECX=self (ESI); RET 0x14 with args, left to right, x, y, text,
// alignMode (BYTE, MOVSX at 0x005048a5), maxWidth (dword, 0x00504829).  Returns
// self (0x00504a5f MOV EAX,ESI).  menu.cpp:2137 spells the same extern with
// int16_t x/y, which is what survives the MOVSX reads below.
// Layout of the body (all addresses from the disassembly this session):
//   0x005047d6-0x00504819  pad/fontId pair as in 0x00504710, pad written to four
//       slots (+0x14/+0x18/+0x1c/+0x20 locals) and EBP; self->fontId byte.
//   0x0050481b-0x00504824  SelectAndLoadFont with the byte read back from the object.
//   0x00504829-0x0050484a  wrapW = maxWidth - pad - pad (EDI, untruncated; the
//       CALL argument is MOVSX of DI); GetWrappedTextHeight(mgr, text, wrapWarg).
//   0x00504855-0x00504879  the same one-line test as 0x00504710 (line-height BYTE
//       at rec+0x21d), giving textW.
//   0x00504883-0x0050489b  totalW = pad+pad+textW (EBP), totalH = wrappedH+pad+pad
//       (EBX, also kept in the local [ESP+0x10]); boxW = MOVSX of BP, boxH =
//       MOVSX of BX; QuickSurfaceCreate(ECX=boxW, EDX=boxH) -> self->surface.
//   0x005048a5-0x005048b2  switch on alignMode: CMP EAX,8 / JA skips, jump table
//       at 0x00504af4 read this session (9 entries: 0->0x005048cf, 1->0x005048b9,
//       2->0x00504a6e, 3->0x00504a7a, 4->0x00504ab4, 5->0x00504a85, 6->0x00504aad,
//       7->0x00504adc, 8->0x00504ac6).  x is written back to its slot, y only
//       travels in ECX (never stored).
//   0x005048d6-0x00504925  clamp: x is re-read as a SIGNED WORD, and when
//       x+boxW > g_nScreenWidth_5b75e0 the replacement is the 16-bit subtraction
//       g_nScreenWidth_5b75e0 - totalW (SUB AX,BP at 0x005048f1); a negative result
//       becomes 0.  Same for y with g_nScreenHeight_5b7834 and totalH (0x0050491b).
//   0x00504927-0x00504965  rcScreen = {x, y, x+boxW, y+boxH}, rcSurface =
//       {0, 0, boxW, boxH}; EBX/EDI become boxW-pad / boxH-pad for the text box.
//   0x00504967-0x005049c5  fill: colour 1 when bpp == 8 else ConvertColor1555(0)
//       & 0xffff; fx block (local +0x34) gets only dwSize=0x64 and, after the
//       colour is computed, dwFillColor at +0x50 - everything between is stack
//       garbage in the original too.  SW SoftwareFillSurfaceRect(surface,
//       &rcSurface, colour, 0); HW surface->Blt(&rcSurface, 0, 0, 0x1000400, &fx).
//   0x005049c8-0x00504a28  border, with the thickness 1 PUSHed first (0x005049d0)
//       so it serves both branches: 8bpp Draw8BitOutlineBox(surface, 0xff, the
//       rcSurface edges, 1) - 0x005049dc `OR DL,0xff` forces the colour byte to
//       0xff whatever EDX held, and only DL is read (image_util.cpp:847);
//       16bpp Draw16BitOutlineBox(surface, ConvertColor1555(0x7fff), rcSurface
//       by value, 1).
//   0x00504a2d-0x00504a5a  CFontManager_DrawWrappedTextBox(mgr, text, surface,
//       bounds, 3) with bounds = {pad, pad, boxW-pad, boxH-pad} (0x00504a42-0x00504a4f).
// ===========================================================================
CTooltipBox *__attribute__((thiscall)) CTooltipBox_Ctor(
        CTooltipBox *self, int32_t x, int32_t y, const char *text,
        int8_t alignMode, int32_t maxWidth)
{
    int32_t pad;                                                   // four slots + EBP, one value
    if ((int16_t)g_nScreenWidth_5b75e0 == 0x140) {                         // 0x005047d6 / 0x005047e5
        pad = 3;
        self->fontId = 0x12;                                       // 0x005047ec
    } else {
        pad = 5;
        self->fontId = 0x0c;                                       // 0x00504806
    }
    void *mgr = g_pFontManager_5b7e50;
    CFontManager_SelectAndLoadFont(mgr, self->fontId);             // 0x0050481b-0x00504824
    const int32_t wrapW = maxWidth - pad - pad;                    // 0x00504829-0x0050483d (EDI)
    const int32_t wrappedH = CFontManager_GetWrappedTextHeight(
            mgr, text, (int32_t)(int16_t)(uint16_t)wrapW);         // 0x0050483f MOVSX ECX,DI
    int32_t textW;
    if ((int16_t)wrappedH == Font_LineHeightByte(mgr)) {           // 0x00504857-0x00504865
        const int32_t oneLineW = CFontManager_GetStringWidth(mgr, text);   // 0x0050486f
        textW = ((int16_t)oneLineW <= (int16_t)(uint16_t)wrapW) ? oneLineW : wrapW;
    } else {
        textW = wrapW;                                             // 0x00504879 MOV EAX,EDI
    }
    const int32_t totalW = pad + pad + textW;                      // 0x00504883-0x00504885 (EBP)
    const int32_t totalH = wrappedH + pad + pad;                   // 0x00504887-0x0050488d (EBX)
    const int32_t boxW = (int16_t)(uint16_t)totalW;                // 0x00504896 MOVSX EBX,BP
    const int32_t boxH = (int16_t)(uint16_t)totalH;                // 0x00504893 MOVSX EDI,BX
    self->surface = QuickSurfaceCreate(boxW, boxH);                // 0x00504899-0x005048a2

    int32_t cx = x, cy = y;
    switch (alignMode) {
    case kTipAlignAnchor:                                          // 0 -> 0x005048cf
        break;
    case kTipAlignCenterH:                                         // 1 -> 0x005048b9 (SAR CX,1)
        cx -= boxW >> 1;
        break;
    case kTipAlignRightOfAnchor:                                   // 2 -> 0x00504a6e (SUB dword,EBP)
        cx -= totalW;
        break;
    case kTipAlignRightAboveHalf:                                  // 3 -> 0x00504a7a -> 0x00504ad5/0x00504adc
        cx -= totalW;
        cy -= boxH >> 1;
        break;
    case kTipAlignAbove:                                           // 4 -> 0x00504ab4 (dword totalH)
        cy -= totalH;
        break;
    case kTipAlignCenterHAbove:                                    // 5 -> 0x00504a85
        cx -= boxW >> 1;
        cy -= totalH;
        break;
    case kTipAlignRightAbove:                                      // 6 -> 0x00504aad, falls into 0x00504ab4
        cx -= totalW;
        cy -= totalH;
        break;
    case kTipAlignAboveHalf:                                       // 7 -> 0x00504adc (SAR DX,1)
        cy -= boxH >> 1;
        break;
    case kTipAlignCenterBoth:                                      // 8 -> 0x00504ac6 -> 0x00504ad5/0x00504adc
        cx -= boxW >> 1;
        cy -= boxH >> 1;
        break;
    default:                                                       // >8: JA 0x005048cf (also any negative mode)
        break;
    }

    int16_t sx = (int16_t)(uint16_t)cx;                            // 0x005048d6 MOVSX word
    if ((int32_t)sx + boxW > (int32_t)g_nScreenWidth_5b75e0)               // 0x005048e5-0x005048e9
        sx = (int16_t)(uint16_t)((uint16_t)(int16_t)g_nScreenWidth_5b75e0 - (uint16_t)totalW);   // 0x005048eb-0x005048f1
    if (sx < 0)
        sx = 0;                                                    // 0x005048fd-0x00504902

    int16_t sy = (int16_t)(uint16_t)cy;                            // 0x0050490b MOVSX CX
    if ((int32_t)sy + boxH > (int32_t)g_nScreenHeight_5b7834)              // 0x0050490e-0x00504912
        sy = (int16_t)(uint16_t)((uint16_t)(int16_t)g_nScreenHeight_5b7834 - (uint16_t)totalH);  // 0x00504914-0x0050491b
    if (sy < 0)
        sy = 0;                                                    // 0x00504920-0x00504925

    self->rcScreen.left   = sx;                                    // 0x00504927-0x0050492a
    self->rcScreen.right  = (int32_t)sx + boxW;                    // 0x0050492d
    self->rcScreen.top    = sy;                                    // 0x0050493a-0x00504942
    self->rcScreen.bottom = (int32_t)sy + boxH;                    // 0x00504945
    self->rcSurface.left   = 0;                                    // 0x00504955
    self->rcSurface.top    = 0;                                    // 0x0050495c
    self->rcSurface.right  = boxW;                                 // 0x0050494a
    self->rcSurface.bottom = boxH;                                 // 0x00504952
    const int32_t textBoundsW = boxW - pad;                        // 0x00504963 SUB EBX,ECX
    const int32_t textBoundsH = boxH - pad;                        // 0x00504965 SUB EDI,EDX

    uint32_t fillColour;
    if ((int16_t)g_wPixelBpp_5bb3fc == 8)
        fillColour = 1;                                            // 0x0050497d
    else
        fillColour = ConvertColor1555ToNative16Bit(0) & 0xffff;    // 0x00504984-0x0050498b
    StratBltFx fx;
    fx.dwSize = 0x64;                                              // 0x00504973
    fx.dwFillColor = fillColour;                                   // 0x00504996 (+0x50)
    if (g_bSoftwareBlit_5b7fe4) {                                   // 0x00504990-0x0050499f
        SoftwareFillSurfaceRect(self->surface, &self->rcSurface, fillColour, 0);
    } else {
        void *surf = self->surface;
        ((SfcBltFn)((*(void ***)surf)[0x14 / 4]))(surf, &self->rcSurface, 0, 0, 0x1000400,
                                                  (uint32_t)(uintptr_t)&fx);
    }

    if ((int16_t)g_wPixelBpp_5bb3fc == 8) {                        // 0x005049c8-0x005049d2
        Draw8BitOutlineBox(self->surface, 0xff,                      // 0x005049dc OR DL,0xff
                self->rcSurface.left, self->rcSurface.top,
                self->rcSurface.right, self->rcSurface.bottom, 1);
    } else {
        Draw16BitOutlineBox(self->surface,
                (uint16_t)ConvertColor1555ToNative16Bit(0x7fff),     // 0x005049fd-0x00504a0d
                self->rcSurface, 1);
    }

    RECT bounds;
    bounds.left   = pad;                                           // 0x00504a2d/0x00504a42
    bounds.top    = pad;                                           // 0x00504a44 (MOVSX slot +0x1c)
    bounds.right  = textBoundsW;                                   // 0x00504a4c
    bounds.bottom = textBoundsH;                                   // 0x00504a4f
    CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, text, self->surface, bounds, 3);
    return self;                                                   // 0x00504a5f
}
RE_REPLACE_SIG(0x005047d0, CTooltipBox_Ctor, "sprite", "81ec880000");

// ===========================================================================
// 0x00504b20  CTooltipBox_Destruct
// thiscall ECX=self, RET 0 (asm 0x00504b20..0x00504b38, size 25:
// PUSH ESI; MOV ESI,ECX; MOV EAX,[ESI+0x24]; TEST EAX,EAX; JZ epilogue;
// MOV ECX,[EAX]; PUSH EAX; CALL dword [ECX+0x8] (IDirectDrawSurface2
// Release, slot +0x08); MOV dword [ESI+0x24],0; POP ESI; RET).  Unlike the
// CSpriteSurface dtor above this does NOT zero the rest of the object: the
// callers (0x004e9069/0x004e90ad/0x004e92c7, see menu.cpp) clear the owning
// global BEFORE the dtor and Mem_Free the 0x28-byte object right after.
// ===========================================================================
void __attribute__((thiscall)) CTooltipBox_Destruct(CTooltipBox *self)
{
    if (self->surface) {
        ((SfcReleaseFn)((*(void ***)self->surface)[0x08 / 4]))(self->surface);
        self->surface = NULL;                                       // 0x00504b30
    }
}
RE_REPLACE_SIG(0x00504b20, CTooltipBox_Destruct, "sprite", "568bf18b46"); // PUSH ESI; MOV ESI,ECX; MOV EAX,[ESI+0x24] first 5 (0x00504b20-0x00504b24)
