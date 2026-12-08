// src/game/dialogs.cpp - modal dialog objects shown over the menus/game (M042 chunk 1,
// milestone I27: 12 of the 25 functions of decomp/aistudio_chunks/rebuild_replies/M042_reply.txt).
//
// Every RET n, offset and immediate below was re-checked against decomp/strat_all.asm or the
// live Ghidra project in session 75 (2026-10-29); where the reply disagreed with the asm, the
// asm won. Deviations from the reply are listed in RE_NOTES.md under "I27 chunk 1".
//
// The dialog object hangs off ONE global: g_pModalDialog_5b9a18 (0x5b9a18; != 0 also gates menu
// input - menu.cpp:2069). Vtables (Ghidra read_memory at 0x0053da30 this session):
//   0x0053da30 base:      [0] dtor 0x004fcab0, [1] 0x00528770, [2] 0x004fcae0
//   0x0053da40 OK:        [0] 0x004fccb0, [1] ProcessInput 0x004fccf0, [2] Render 0x004fce30
//   0x0053da50 OK/Cancel: [0] 0x004fd150, [1] ProcessInput 0x004fd1b0, [2] Render 0x004fd340
// UpdateAndRenderActiveModalDialog (0x004fd490) calls vt[1] (0x004fd4a7 CALL [EAX+4]) then
// vt[2] (0x004fd4f8 CALL [EDX+8]), or vt[0] (0x004fd4d8) when the result says "dismissed".
//
// NOTE: the text/button bounds in both constructors read [ESI+0x34]/[ESI+0x38] with ESI =
// the DIALOG (0x004fcc13/18, 0x004fd04b/4e, 0x004fd0ba/c0). bgSprite sits at dialog +0x08,
// so these are bgSprite.offsetX/offsetY (+0x2c/+0x30): the bg's screen position, which turns
// screen coordinates into bg-surface coordinates. (PT5: an older note read them as
// bgSprite +0x34/+0x38 = always 0; the text then landed off-centre and the software blit of
// the buttons wrote past the bg surface -> CRASH in the Fortress Builder "not saved" box.)

#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include "../data/globals.h"
#include "strat.h"
#include "dx_raw.h"   // DDBLTFX_Min
#include "sprite.h"
#include "vfs.h"        // CDaveArchive + the rebuilt dave/font prototypes (font.cpp)
#include "cursor.h"     // I31 chunk 1 (session 95): <windows.h> (RECT/POINT/CRITICAL_SECTION),
                        // CSoftwareCursorManager + FixedToPixel/SaveUnderAndDraw, imp_timeGetTime,
                        // COM_Release / DDSurf_Blt, IDirectDrawSurface2. Verified this session that
                        // it defines no g_/RE_FUNC name that collides with the macros below.
#include "../core/config.h"

// Callback invoked on accept/cancel with the code in ECX/CL:
// MOV CL,n + CALL ESI at 0x004fcd58 (4), 0x004fce04 (3), 0x004fd219 (4), 0x004fd2af (2),
// 0x004fd31b (1).
typedef void (__attribute__((fastcall)) *ModalCallback)(uint32_t code);

struct CModalDialogBase {                     // 0x44 bytes, vtable 0x0053da30
    void           **vtable;                  // +0x00
    int32_t         frameCount;               // +0x04 (Render increments it each frame)
    CSpriteSurface  bgSprite;                 // +0x08
};
static_assert(offsetof(CModalDialogBase, frameCount) == 0x04, "frameCount");
static_assert(offsetof(CModalDialogBase, bgSprite) == 0x08, "bgSprite");
static_assert(sizeof(CModalDialogBase) == 0x44, "CModalDialogBase size");

struct COkModalDialog {                       // 0x88 bytes (PUSH 0x88 at 0x004fd3b0)
    void           **vtable;                  // +0x00 (0x0053da40 after the ctor)
    int32_t         frameCount;               // +0x04
    CSpriteSurface  bgSprite;                 // +0x08
    uint8_t         okHovered;                // +0x44
    uint8_t         unk_45;                   // +0x45 (never touched in this class)
    uint8_t         unk_46_47[2];             // +0x46
    ModalCallback   callback;                 // +0x48
    CSpriteSurface  okSprite;                 // +0x4c
};
static_assert(offsetof(COkModalDialog, okHovered) == 0x44, "okHovered");
static_assert(offsetof(COkModalDialog, callback) == 0x48, "callback");
static_assert(offsetof(COkModalDialog, okSprite) == 0x4c, "okSprite");
static_assert(sizeof(COkModalDialog) == 0x88, "COkModalDialog size");

struct COkCancelModalDialog {                 // 0x13c bytes (PUSH 0x13c at 0x004fd430)
    void           **vtable;                  // +0x00 (0x0053da50 after the ctor)
    int32_t         frameCount;               // +0x04
    CSpriteSurface  bgSprite;                 // +0x08
    uint8_t         okHovered;                // +0x44 (0x004fcee2)
    uint8_t         cancelHovered;            // +0x45 (0x004fcee9)
    uint8_t         unk_46_47[2];             // +0x46
    ModalCallback   callback;                 // +0x48 (0x004fcee6)
    CSpriteSurface  okNormalSprite;           // +0x4c
    CSpriteSurface  okHoverSprite;            // +0x88
    CSpriteSurface  cancelNormalSprite;       // +0xc4
    CSpriteSurface  cancelHoverSprite;        // +0x100
};
static_assert(offsetof(COkCancelModalDialog, okHovered) == 0x44, "okHovered");
static_assert(offsetof(COkCancelModalDialog, cancelHovered) == 0x45, "cancelHovered");
static_assert(offsetof(COkCancelModalDialog, callback) == 0x48, "callback");
static_assert(offsetof(COkCancelModalDialog, okNormalSprite) == 0x4c, "okNormalSprite");
static_assert(offsetof(COkCancelModalDialog, okHoverSprite) == 0x88, "okHoverSprite");
static_assert(offsetof(COkCancelModalDialog, cancelNormalSprite) == 0xc4, "cancelNormalSprite");
static_assert(offsetof(COkCancelModalDialog, cancelHoverSprite) == 0x100, "cancelHoverSprite");
static_assert(sizeof(COkCancelModalDialog) == 0x13c, "COkCancelModalDialog size");

// ---------------------------------------------------------------------------
// Globals: all names here come from src/data/globals.h (D8 task). Renames in
// this file: g_nScreenWidth_5b75e0 -> g_nScreenWidth_5b75e0, g_nScreenHeight_5b7834 ->
// g_nScreenHeight_5b7834, g_CursorX_5b7874/Y -> g_CursorX_5b7874/78,
// g_SoundMgr_5b78c8 -> g_SoundMgr_5b78c8, g_pCursorGallery_5b78dc -> g_pCursorGallery_5b78dc,
// g_pFontManager_5b7e50 -> g_pFontManager_5b7e50, g_pModalDialog_5b9a18 -> g_pModalDialog_5b9a18_5b9a18,
// g_pBackBuffer_5fe230 -> g_pBackBuffer_5fe230, g_KeyFlag_5ee5db/4d3/1bb ->
// g_KeyFlag_5ee5db/4d3/1bb (menu.cpp names).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// External functions (all RE_FUNC to the originals; conventions verified this
// session against the call sites inside the 12 bodies below, using the names
// already established in screens.cpp / menu.cpp)
// ---------------------------------------------------------------------------
#define File_ResolveAssetPath    RE_FUNC(void (__attribute__((fastcall)) *)(char *out_path, const char *name, const void *search_paths, const void *extensions), 0x004d3f90) // RET 8 (screens.cpp:512)
// CDaveArchive_OpenAndReadDirectory (0x004fd830) and CDaveArchive_FreeAllLoadedChunks
// (0x004fe570) are rebuilt in font.cpp (I27 chunk 2) and declared in vfs.h; the calls
// below go to the rebuilt code, whose conventions match the call sites (0x004fcba0:
// MOV EDX,0x5bb2b8 before the CALL with no ADD ESP; 0x004fcc05: RET 0).
#define CursorGallery_SetCursorStyle      RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030)               // RET 4 (0x004fced6 PUSH 3, no ADD ESP)
#define FM_GetLeftPress                   RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1760) // RET 0xc (0x004fcdd7 three PUSH 0, out ptrs nullable)
#define Mouse_FlushEvents                 RE_FUNC(int (__cdecl *)(void), 0x004e19e0)                   // menu.cpp:414 (0x004fd4e9 MOV ECX,0x5b9cdc unused by 0x004e19e0)
#define CFontManager_SelectAndLoadFont    RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, uint8_t), 0x004ff140)           // RET 4 (0x004fcc6e)
#define CFontManager_DrawWrappedTextBox      RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *text, void *surface, RECT bounds, int flags), 0x00500370) // RECT by value, RET 0x1c (0x004fcc9b)
#define CSpriteSurface_Ctor               RE_FUNC(CSpriteSurface *(__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502ef0) // RET 0, zeroes 0x3c
#define CSpriteSurface_Dtor               RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502f30)          // RET 0
#define SpriteSheet_Load3                 RE_FUNC(int (__attribute__((thiscall)) *)(CSpriteSurface *, int chunkId, uint32_t archive, int scaleFlag), 0x00502f80) // RET 0xc (0x004fcbb4 three pushes)
#define CSpriteSurface_OffsetPosition     RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *, int dx, int dy), 0x005035a0) // RET 8; rcDest and +0x2c/+0x30 += dx,dy (Ghidra decompile 0x005035a0)
#define CSpriteSurface_BlitTransparentTo  RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *, void *target), 0x00503550) // RET 4 (screens.cpp:495)
#define SoundPlayChannel                   RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)              // RET 4 (0x004fcd48; screens.cpp:504)

// ".\rdata", ".\data", NULL search dirs (stores 0x004fcb37-0x004fcb47; strings
// confirmed by read_memory of 0x559d00/0x559cf8 and the fnctx strings list).
// 0x005d49b8 is a zero buffer used as the extensions argument (read_memory).
static const void *const kDaveSearchPaths[3] = {
    ADDR_DIR0_559d00, ADDR_DIR1_559cf8, 0
};

// ---------------------------------------------------------------------------
// 0x004fcab0  CModalDialogBase scalar deleting destructor
// thiscall ECX=self, RET 0x4 (flag byte at [ESP+8]). 0x004fcac9 CALL 0x00523220 =
// Mem_Free(self) with PUSH self / ADD ESP,4 (cdecl) - matches strat.h:28.
// ---------------------------------------------------------------------------
CModalDialogBase *__attribute__((thiscall)) CModalDialogBase_ScalarDeletingDestructor(
        CModalDialogBase *self, uint8_t flags) {
    self->vtable = g_Vtbl_ModalDialogBase_53da30;             // 0x004fcab6
    CSpriteSurface_Dtor(&self->bgSprite);           // 0x004fcabc (LEA ECX,[ESI+8])
    if (flags & 1) Mem_Free(self);                // 0x004fcac6 TEST byte [ESP+8],1
    return self;                                    // 0x004fcad1 MOV EAX,ESI; RET 0x4
}
RE_REPLACE_SIG(0x004fcab0, CModalDialogBase_ScalarDeletingDestructor, "dialog", "568bf18d4e");

// ---------------------------------------------------------------------------
// 0x004fcae0  CModalDialogBase Render (M142l-7 gap-LAB; the ONLY reference is
// the vtable cell 0x0053da38 = vft 0x0053da30 slot +8 - dialogs.cpp:10;
// Ghidra get_xrefs_to shows just that one DATA xref. Bytes from objdump
// original/strat.exe THIS session: 12 ins-bytes, no function in Ghidra.)
// thiscall ECX=self, RET 0x4 (target surface, unused by the base): bump the
// frame counter and report "rendered"; the derived dialogs blit through their
// own slot-2 Renders (0x004fce30 / 0x004fd340).
// ---------------------------------------------------------------------------
uint8_t __attribute__((thiscall)) CModalDialogBase_Render(CModalDialogBase *self,
                                                          void *target) {
    self->frameCount++;   // 0x004fcae0-4 MOV EAX,[ECX+4] / INC EAX / MOV [ECX+4],EAX
    return 1;             // 0x004fcae7-9 MOV AL,1 / RET 4
}
RE_REPLACE_SIG(0x004fcae0, CModalDialogBase_Render, "dialog", "8b41044089");

// ---------------------------------------------------------------------------
// 0x004fcaf0  COkModalDialog constructor
// thiscall ECX=self, RET 0xc: (msg, fontIdx, callback) - arg3 [ESP+0x138] ->
// [ESI+0x48], arg2 -> SelectAndLoadFont. Object size proven by ShowOkModalDialog
// (PUSH 0x88 at 0x004fd3b0).
// ---------------------------------------------------------------------------
COkModalDialog *__attribute__((thiscall)) COkModalDialog_Construct(
        COkModalDialog *self, const char *msg, int fontIdx, ModalCallback callback) {
    CSpriteSurface_Ctor(&self->bgSprite);            // 0x004fcb01
    self->vtable = g_Vtbl_ModalDialogBase_53da30;              // 0x004fcb0d
    self->frameCount = 0;                            // 0x004fcb13
    CSpriteSurface_Ctor(&self->okSprite);            // 0x004fcb16 (LEA ECX,[ESI+0x4c])
    self->vtable = g_Vtbl_ModalDialogOK_53da40;              // 0x004fcb22
    self->callback = callback;                       // 0x004fcb28
    self->okHovered = 0;                             // 0x004fcb2b

    // archive name 0x004fcb2e-0x004fcb8d (strings read_memory this session):
    // "rdata\FileLow.blk" / "rdata\FileHi8.blk" / "rdata\FileHi16.blk"
    const char *archiveName;
    if (g_nScreenWidth_5b75e0 == 320 && g_nScreenHeight_5b7834 == 240)     archiveName = kStrFileLowBlk_56de3c;
    else if (g_wPixelBpp_5bb3fc == 8)                      archiveName = kStrFileHi8Blk_56de28;
    else                                                   archiveName = kStrFileHi16Blk_56de14;

    char resolvedPath[260];
    File_ResolveAssetPath(resolvedPath, archiveName, kDaveSearchPaths, g_ExtListBuf_5d49b8); // 0x004fcb92
    CDaveArchive_OpenAndReadDirectory(resolvedPath, g_daveArchive); // 0x004fcba0

    SpriteSheet_Load3(&self->bgSprite, 0x1b, 0x005bb2b8, 0);  // 0x004fcbaf
    SpriteSheet_Load3(&self->okSprite, 0x1d, 0x005bb2b8, 0);  // 0x004fcbbe

    int dx = 0, dy = 0;
    if (g_nScreenWidth_5b75e0 > 640) {                        // 0x004fcbc9 CMP AX,0x280 JLE skip (signed)
        dx = ((int)g_nScreenWidth_5b75e0 >> 1) - 320;         // 0x004fcbd6 MOVSX, SAR 1, SUB 0x140
        dy = ((int)g_nScreenHeight_5b7834 >> 1) - 240;        // 0x004fcbd9 MOVSX, SAR 1, SUB 0xf0
        CSpriteSurface_OffsetPosition(&self->bgSprite, dx, dy); // 0x004fcbed
        CSpriteSurface_OffsetPosition(&self->okSprite, dx, dy); // 0x004fcbf7
    }

    CDaveArchive_FreeAllLoadedChunks(g_daveArchive);  // 0x004fcc05

    // text box RECT (0x004fcc0a-0x004fcc5a; signed word compares, JGE -> wide branch)
    RECT rc;
    if (g_nScreenWidth_5b75e0 < 640) {
        rc.left   = 0x50  - self->bgSprite.offsetX;
        rc.top    = 0x4a  - self->bgSprite.offsetY;
        rc.right  = 0xea  - self->bgSprite.offsetX;
        rc.bottom = 0xa0  - self->bgSprite.offsetY;
    } else {
        rc.left   = dx - self->bgSprite.offsetX + 0xa0;   // 0x004fcc4a LEA ECX,[EDI+0xa0]
        rc.top    = dy - self->bgSprite.offsetY + 0x92;   // 0x004fcc44 LEA EBP,[EBX+0x92]
        rc.right  = dx - self->bgSprite.offsetX + 0x1d6;  // 0x004fcc50 ADD EDI,0x1d6
        rc.bottom = dy - self->bgSprite.offsetY + 0x140;  // 0x004fcc5a ADD EBX,0x140
    }
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, fontIdx);              // 0x004fcc6e
    CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, (char *)msg, self->bgSprite.surface, rc, 3); // 0x004fcc9b
    return self;                                        // 0x004fcca0 MOV EAX,ESI; RET 0xc
}
// RE_SELFTEST_SKIP(0x004fcaf0): the ctor runs real file/archive I/O unconditionally - 0x004fcb92 CALL 0x004d3f90 resolves rdata\File{Low,Hi8,Hi16}.blk, 0x004fcba0 CALL 0x004fd830 opens the DAVE archive 0x005bb2b8, 0x004fcbaf/0x004fcbbe CALL 0x00502f80 load sprites 0x1b/0x1d from it, and 0x004fcc6e/0x004fcc9b CALL 0x004ff140/0x00500370 draw text through g_pFontManager_5b7e50 (0 at image start) onto bgSprite.surface. No deterministic fixture covers all of that.
RE_REPLACE_SIG(0x004fcaf0, COkModalDialog_Construct, "dialog", "81ec1c0100");

// ---------------------------------------------------------------------------
// 0x004fccb0  COkModalDialog scalar deleting destructor (thiscall, RET 0x4)
// ---------------------------------------------------------------------------
COkModalDialog *__attribute__((thiscall)) COkModalDialog_ScalarDeletingDestructor(
        COkModalDialog *self, uint8_t flags) {
    self->vtable = g_Vtbl_ModalDialogOK_53da40;              // 0x004fccb6
    CSpriteSurface_Dtor(&self->okSprite);            // 0x004fccbc (LEA ECX,[ESI+0x4c])
    self->vtable = g_Vtbl_ModalDialogBase_53da30;              // 0x004fccc4
    CSpriteSurface_Dtor(&self->bgSprite);            // 0x004fccca
    if (flags & 1) Mem_Free(self);                 // 0x004fccd4 TEST [ESP+8],1
    return self;                                     // RET 0x4
}
RE_REPLACE_SIG(0x004fccb0, COkModalDialog_ScalarDeletingDestructor, "dialog", "568bf18d4e");

// ---------------------------------------------------------------------------
// 0x004fccf0  COkModalDialog ProcessInput (thiscall ECX, RET 0x8: x, y)
// Return codes as they appear in the asm: 0 dismissed, 3 hovering OK w/o click,
// 5 too early / inside bg but not strictly inside the OK rect, 6 outside bg.
// Enter gate (0x004fcd0b): (!5ee5db || 5ee4d3) && 5ee1bb - the 5ee4d3==0 case
// jumps straight to the false-XOR at 0x004fcd2a, NOT to the key read. The
// OK/Cancel dialog's gate (0x004fd1cd) has the SAME shape (JZ 0x004fd1e1 key
// read / JZ 0x004fd1eb false; fixed by A906a, session 190).
// Callback code in CL, no stack args -> fastcall(code).
// ---------------------------------------------------------------------------
uint8_t __attribute__((thiscall)) COkModalDialog_ProcessInput(
        COkModalDialog *self, int mouseX, int mouseY) {
    self->okHovered = 0;                             // 0x004fccfc
    if (self->frameCount <= 1) return 5;             // 0x004fcd00 CMP EAX,EDX(1); JG past

    if ((!g_KeyFlag_5ee5db || g_KeyFlag_5ee4d3) && g_KeyFlag_5ee1bb) {     // Enter
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x004fcd30
        if (self->callback) self->callback(4);       // 0x004fcd58 MOV CL,4; CALL ESI
        return 0;                                    // 0x004fcd5c XOR AL,AL
    }
    if ((!g_byte_5ee5cd || g_byte_5ee4c5) && g_byte_5ee1ad) {     // Escape (0x004fcd63, same shape)
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
        if (self->callback) self->callback(3);       // 0x004fce04 MOV CL,3; CALL ESI
        return 0;
    }
    // bg rect test is INCLUSIVE (0x004fcd99 JL / JG -> 0x004fce1d return 6)
    if (mouseX < self->bgSprite.rcDest.left  || mouseX > self->bgSprite.rcDest.right ||
        mouseY < self->bgSprite.rcDest.top   || mouseY > self->bgSprite.rcDest.bottom)
        return 6;
    // OK sprite (+0x4c) test is STRICT (0x004fcdb5 JLE / JGE -> 0x004fce16 return 5)
    if (mouseX <= self->okSprite.rcDest.left || mouseX >= self->okSprite.rcDest.right ||
        mouseY <= self->okSprite.rcDest.top  || mouseY >= self->okSprite.rcDest.bottom)
        return 5;
    self->okHovered = 1;                             // 0x004fcdd4 MOV [ESI+0x44],DL (EDX=1) - set
    if (!FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0))      // 0x004fcdcf MOV ECX,0x5b9cdc = the
                                                   // manager object itself (A906a fix, session 190)
        return 3;                                    // 0x004fce0f
    SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x004fcde0
    if (self->callback) self->callback(3);           // 0x004fce04
    return 0;                                        // 0x004fce08 NULL callback also returns 0
}
RE_REPLACE_SIG(0x004fccf0, COkModalDialog_ProcessInput, "dialog", "568bf1ba01");

// ---------------------------------------------------------------------------
// 0x004fce30  COkModalDialog Render (thiscall ECX, RET 0x4: target surface)
// ---------------------------------------------------------------------------
uint8_t __attribute__((thiscall)) COkModalDialog_Render(COkModalDialog *self, void *target) {
    self->frameCount++;                              // 0x004fce38/0x004fce40 (INC + store)
    CSpriteSurface_BlitTransparentTo(&self->bgSprite, target);          // 0x004fce43
    if (self->okHovered)                                                // 0x004fce4b
        CSpriteSurface_BlitTransparentTo(&self->okSprite, target);      // 0x004fce53 (+0x4c)
    return 1;                                        // 0x004fce59 MOV AL,1; RET 0x4
}
RE_REPLACE_SIG(0x004fce30, COkModalDialog_Render, "dialog", "568bf1578b");

// ---------------------------------------------------------------------------
// 0x004fce60  COkCancelModalDialog constructor (thiscall ECX, RET 0xc)
// Same asset flow as the OK dialog but chunks 0,0x23,0x25,0x1f,0x21 into the five
// sprites at +0x08/+0x4c/+0x88/+0xc4/+0x100 (all five Ctor calls run before the
// vtable switch at 0x004fceb0). Cursor style 3 is set at 0x004fced6 BEFORE the
// hover/callback stores (0x004fcee2/e6/e9). After the text is drawn, the two
// NORMAL buttons are pre-blitted into the bg surface (0x004fd0e7, 0x004fd134)
// with their rcDest reduced by the bg's screen position (dialog +0x34/+0x38 =
// bgSprite.offsetX/offsetY, see header note).
// ---------------------------------------------------------------------------
COkCancelModalDialog *__attribute__((thiscall)) COkCancelModalDialog_Construct(
        COkCancelModalDialog *self, const char *msg, int fontIdx, ModalCallback callback) {
    CSpriteSurface_Ctor(&self->bgSprite);            // 0x004fce71 (+0x08)
    self->vtable = g_Vtbl_ModalDialogBase_53da30;              // 0x004fce79
    self->frameCount = 0;                            // 0x004fce81
    CSpriteSurface_Ctor(&self->okNormalSprite);      // 0x004fce88 (+0x4c)
    CSpriteSurface_Ctor(&self->okHoverSprite);       // 0x004fce95 (+0x88)
    CSpriteSurface_Ctor(&self->cancelNormalSprite);  // 0x004fcea0 (+0xc4)
    CSpriteSurface_Ctor(&self->cancelHoverSprite);   // 0x004fceab (+0x100)
    self->vtable = g_Vtbl_ModalDialogOKCancel_53da50;              // 0x004fceb0
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3);            // 0x004fced6
    self->okHovered = 0;                             // 0x004fcee2
    self->callback = callback;                       // 0x004fcee6 (arg3 [ESP+0x138])
    self->cancelHovered = 0;                         // 0x004fcee9

    const char *archiveName;                         // 0x004fceed-0x004fcf38 (same pick)
    if (g_nScreenWidth_5b75e0 == 320 && g_nScreenHeight_5b7834 == 240)     archiveName = kStrFileLowBlk_56de3c;
    else if (g_wPixelBpp_5bb3fc == 8)                      archiveName = kStrFileHi8Blk_56de28;
    else                                                   archiveName = kStrFileHi16Blk_56de14;

    char resolvedPath[260];
    File_ResolveAssetPath(resolvedPath, archiveName, kDaveSearchPaths, g_ExtListBuf_5d49b8); // 0x004fcf3d
    CDaveArchive_OpenAndReadDirectory(resolvedPath, g_daveArchive); // 0x004fcf4b

    SpriteSheet_Load3(&self->bgSprite,           0x00, 0x005bb2b8, 0); // 0x004fcf5b
    SpriteSheet_Load3(&self->okNormalSprite,     0x23, 0x005bb2b8, 0); // 0x004fcf6b
    SpriteSheet_Load3(&self->okHoverSprite,      0x25, 0x005bb2b8, 0); // 0x004fcf7b
    SpriteSheet_Load3(&self->cancelNormalSprite, 0x1f, 0x005bb2b8, 0); // 0x004fcf8f
    SpriteSheet_Load3(&self->cancelHoverSprite,  0x21, 0x005bb2b8, 0); // 0x004fcfa3

    int dx = 0, dy = 0;
    if (g_nScreenWidth_5b75e0 > 640) {                        // 0x004fcfb2 JLE -> XOR EDI/EBX (0/0)
        dx = ((int)g_nScreenWidth_5b75e0 >> 1) - 320;         // 0x004fcfc8 SUB EDI,0x140
        dy = ((int)g_nScreenHeight_5b7834 >> 1) - 240;        // 0x004fcfc2 SUB EBX,0xf0
        CSpriteSurface_OffsetPosition(&self->bgSprite, dx, dy);           // 0x004fcfd2
        CSpriteSurface_OffsetPosition(&self->okNormalSprite, dx, dy);     // 0x004fcfdc
        CSpriteSurface_OffsetPosition(&self->okHoverSprite, dx, dy);      // 0x004fcfe9
        CSpriteSurface_OffsetPosition(&self->cancelNormalSprite, dx, dy); // 0x004fcff6
        CSpriteSurface_OffsetPosition(&self->cancelHoverSprite, dx, dy);  // 0x004fd003
    }

    CDaveArchive_FreeAllLoadedChunks(g_daveArchive);  // 0x004fd013

    RECT rc;                                          // 0x004fd018-0x004fd06d, same constants
    if (g_nScreenWidth_5b75e0 < 640) {                        // as the OK ctor (CMP word,0x280; JGE wide)
        rc.left   = 0x50 - self->bgSprite.offsetX;
        rc.top    = 0x4a - self->bgSprite.offsetY;
        rc.right  = 0xea - self->bgSprite.offsetX;
        rc.bottom = 0xa0 - self->bgSprite.offsetY;
    } else {
        rc.left   = dx - self->bgSprite.offsetX + 0xa0;   // 0x004fd057 LEA ECX,[EDI+0xa0]
        rc.top    = dy - self->bgSprite.offsetY + 0x92;   // 0x004fd063 LEA EBX,[EAX+0x92]
        rc.right  = dx - self->bgSprite.offsetX + 0x1d6;  // 0x004fd05d ADD EDI,0x1d6
        rc.bottom = dy - self->bgSprite.offsetY + 0x140;  // 0x004fd06d ADD EAX,0x140
    }
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, fontIdx);              // 0x004fd084
    CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, (char *)msg, self->bgSprite.surface, rc, 3); // 0x004fd0b5

    // okNormalSprite rcDest -= (bg +0x34, +0x38) (0x004fd0ba-0x004fd0e4:
    // +0x50/+0x58 -= [ESI+0x34]; +0x54/+0x5c -= [ESI+0x38]) then pre-blit into bg
    self->okNormalSprite.rcDest.left   -= self->bgSprite.offsetX;
    self->okNormalSprite.rcDest.top    -= self->bgSprite.offsetY;
    self->okNormalSprite.rcDest.right  -= self->bgSprite.offsetX;
    self->okNormalSprite.rcDest.bottom -= self->bgSprite.offsetY;
    CSpriteSurface_BlitTransparentTo(&self->okNormalSprite, self->bgSprite.surface); // 0x004fd0e7

    // same for cancelNormalSprite (+0xc8/+0xd0 -= [ESI+0x34]; +0xcc/+0xd4 -= [ESI+0x38])
    self->cancelNormalSprite.rcDest.left   -= self->bgSprite.offsetX;
    self->cancelNormalSprite.rcDest.top    -= self->bgSprite.offsetY;
    self->cancelNormalSprite.rcDest.right  -= self->bgSprite.offsetX;
    self->cancelNormalSprite.rcDest.bottom -= self->bgSprite.offsetY;
    CSpriteSurface_BlitTransparentTo(&self->cancelNormalSprite, self->bgSprite.surface); // 0x004fd134

    return self;                                     // 0x004fd139 MOV EAX,ESI; RET 0xc
}
// RE_SELFTEST_SKIP(0x004fce60): unconditional side effects the harness cannot provide - 0x004fced6 CALL 0x004e7030 (CursorGallery_SetCursorStyle on g_pCursorGallery_5b78dc = 0 at image start), file/archive I/O at 0x004fcf3d CALL 0x004d3f90 and 0x004fcf4b CALL 0x004fd830 (rdata\File*.blk into archive 0x005bb2b8), sprite loads 0x004fcf5b..0x004fcfa3 CALL 0x00502f80 (chunks 0,0x23,0x25,0x1f,0x21), font text 0x004fd084/0x004fd0b5 CALL 0x004ff140/0x00500370, and the two pre-blits 0x004fd0e7/0x004fd134 CALL 0x00503550 onto bgSprite.surface.
RE_REPLACE_SIG(0x004fce60, COkCancelModalDialog_Construct, "dialog", "81ec1c0100");

// ---------------------------------------------------------------------------
// 0x004fd150  COkCancelModalDialog scalar deleting destructor (thiscall, RET 0x4)
// Destroys the four button sprites hover-to-normal (0x100, 0xc4, 0x88, 0x4c),
// then the base half (vt 0x53da30 at 0x004fd185, Dtor(+0x8) at 0x004fd18b).
// ---------------------------------------------------------------------------
COkCancelModalDialog *__attribute__((thiscall)) COkCancelModalDialog_ScalarDeletingDestructor(
        COkCancelModalDialog *self, uint8_t flags) {
    self->vtable = g_Vtbl_ModalDialogOKCancel_53da50;              // 0x004fd159
    CSpriteSurface_Dtor(&self->cancelHoverSprite);   // 0x004fd15f
    CSpriteSurface_Dtor(&self->cancelNormalSprite);  // 0x004fd16a
    CSpriteSurface_Dtor(&self->okHoverSprite);       // 0x004fd175
    CSpriteSurface_Dtor(&self->okNormalSprite);      // 0x004fd17d
    self->vtable = g_Vtbl_ModalDialogBase_53da30;              // 0x004fd185
    CSpriteSurface_Dtor(&self->bgSprite);            // 0x004fd18b
    if (flags & 1) Mem_Free(self);                 // 0x004fd190 TEST, 0x004fd198 CALL 0x523220
    return self;                                     // 0x004fd1a0 RET 0x4
}
RE_REPLACE_SIG(0x004fd150, COkCancelModalDialog_ScalarDeletingDestructor, "dialog", "568bf18d8e");

// ---------------------------------------------------------------------------
// 0x004fd1b0  COkCancelModalDialog ProcessInput (thiscall ECX, RET 0x8: x, y)
// NO Escape handling here (0x004fd1cd reads only the Enter trio 0x5ee5db/4d3/1bb).
// The gate is IDENTICAL to the OK dialog's: 0x004fd1d5 JZ lands on the key read
// at 0x004fd1e1, and 0x004fd1df JZ lands on the false path 0x004fd1eb (XOR
// EAX,EAX), so it is (!5ee5db || 5ee4d3) && 5ee1bb. The earlier '!' on 5ee4d3
// and the "gate differs" note were invented; fixed per A906a/A606a (session 190).
// Hover tests use the HOVER sprite rects strictly inside (0x004fd253 +0x88,
// 0x004fd2bf +0x100). Callback codes: Enter 4 (0x004fd219), OK click 2
// (0x004fd2af), Cancel click 1 (0x004fd31b); NULL callback -> return 0 (0x004fd31f).
// Returns: 2 = over OK w/o click (0x004fd2b9), 1 = over Cancel w/o click
// (0x004fd325), 5 = too early / inside bg on neither button (0x004fd32b),
// 6 = outside bg (0x004fd331).
// ---------------------------------------------------------------------------
uint8_t __attribute__((thiscall)) COkCancelModalDialog_ProcessInput(
        COkCancelModalDialog *self, int mouseX, int mouseY) {
    self->okHovered = 0;                             // 0x004fd1bb
    self->cancelHovered = 0;                         // 0x004fd1c1
    if (self->frameCount <= 1) return 5;             // 0x004fd1c5 CMP ECX,EAX(1); JG past

    if ((!g_KeyFlag_5ee5db || g_KeyFlag_5ee4d3) && g_KeyFlag_5ee1bb) {     // Enter only (asm: JZ
                                                   // key-read at e1 / false at eb, no '!')
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x004fd1f1
        if (self->callback) self->callback(4);       // 0x004fd219 MOV CL,4; CALL ESI
        return 0;                                    // 0x004fd21d / 0x004fd31f (NULL cb)
    }
    // bg rect INCLUSIVE (JL/JG -> 0x004fd331)
    if (mouseX < self->bgSprite.rcDest.left  || mouseX > self->bgSprite.rcDest.right ||   // 0x004fd223
        mouseY < self->bgSprite.rcDest.top   || mouseY > self->bgSprite.rcDest.bottom)
        return 6;
    if (mouseX > self->okHoverSprite.rcDest.left   && mouseX < self->okHoverSprite.rcDest.right &&
        mouseY > self->okHoverSprite.rcDest.top    && mouseY < self->okHoverSprite.rcDest.bottom) {
        self->okHovered = 1;                         // 0x004fd27e MOV byte [ESI+0x44],1 - set
        if (!FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0))    // 0x004fd279 MOV ECX,0x5b9cdc
            return 2;                                // 0x004fd2b9
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x004fd28b
        if (self->callback) self->callback(2);       // 0x004fd2af
        return 0;
    }
    if (mouseX > self->cancelHoverSprite.rcDest.left  && mouseX < self->cancelHoverSprite.rcDest.right &&
        mouseY > self->cancelHoverSprite.rcDest.top   && mouseY < self->cancelHoverSprite.rcDest.bottom) {
        self->cancelHovered = 1;                     // 0x004fd2ea MOV byte [ESI+0x45],1
        if (!FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0))    // 0x004fd2e5 MOV ECX,0x5b9cdc
            return 1;                                // 0x004fd325
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x004fd2f7
        if (self->callback) self->callback(1);       // 0x004fd31b
        return 0;
    }
    return 5;                                        // 0x004fd32b
}
RE_REPLACE_SIG(0x004fd1b0, COkCancelModalDialog_ProcessInput, "dialog", "568bf1b801");

// ---------------------------------------------------------------------------
// 0x004fd340  COkCancelModalDialog Render (thiscall ECX, RET 0x4: target)
// The HOVER sprites draw over the pre-blitted normal buttons from the ctor.
// ---------------------------------------------------------------------------
uint8_t __attribute__((thiscall)) COkCancelModalDialog_Render(COkCancelModalDialog *self, void *target) {
    self->frameCount++;                              // 0x004fd348/0x004fd350
    CSpriteSurface_BlitTransparentTo(&self->bgSprite, target);            // 0x004fd353
    if (self->okHovered)                                                 // 0x004fd35b
        CSpriteSurface_BlitTransparentTo(&self->okHoverSprite, target);  // 0x004fd366 (+0x88)
    if (self->cancelHovered)                                             // 0x004fd36b
        CSpriteSurface_BlitTransparentTo(&self->cancelHoverSprite, target); // 0x004fd379 (+0x100)
    return 1;                                        // 0x004fd37f MOV AL,1; RET 0x4
}
RE_REPLACE_SIG(0x004fd340, COkCancelModalDialog_Render, "dialog", "568bf1578b");

// ---------------------------------------------------------------------------
// Vtable slot function-pointer types (slots verified via read_memory 0x0053da30
// and the virtual call sites 0x004fd3a4/0x004fd4a7/0x004fd4d8/0x004fd4f8).
// ---------------------------------------------------------------------------
typedef void    (__attribute__((thiscall)) *ModalDtorFn)(CModalDialogBase *, uint8_t);
typedef uint8_t (__attribute__((thiscall)) *ModalProcessInputFn)(CModalDialogBase *, int, int);
typedef uint8_t (__attribute__((thiscall)) *ModalRenderFn)(CModalDialogBase *, void *);

// ---------------------------------------------------------------------------
// 0x004fd390  ShowOkModalDialog
// __fastcall: msg in ECX (->EDI 0x004fd392), fontIdx in EDX (->ESI 0x004fd394),
// callback on the stack (RET 0x4). Destroys the previous dialog through vt[0]
// with flag 1 (0x004fd3a2 PUSH 1; 0x004fd3a4 CALL [EAX]), clears the global,
// then Mem_Alloc(0x88) (0x004fd3b0 PUSH 0x88; CALL 0x523420 + ADD ESP,4 =
// cdecl) and constructs. Alloc failure leaves g_pModalDialog_5b9a18 = 0 (0x004fd3d6).
// UI-open cue: 0x0B in menu mode (0x005ba2dc == 5) else 0x9B (0x004fd3e0).
// ---------------------------------------------------------------------------
void __attribute__((fastcall)) ShowOkModalDialog(const char *msg, int fontIdx, ModalCallback callback) {
    if (g_pModalDialog_5b9a18) {                            // 0x004fd39c
        CModalDialogBase *d = (CModalDialogBase *)g_pModalDialog_5b9a18;
        ((ModalDtorFn)d->vtable[0])(d, 1);           // 0x004fd3a4
        g_pModalDialog_5b9a18 = 0;                          // 0x004fd3a6
    }
    COkModalDialog *d = (COkModalDialog *)Mem_Alloc(0x88);   // 0x004fd3b5
    if (d) g_pModalDialog_5b9a18 = COkModalDialog_Construct(d, msg, fontIdx, callback); // 0x004fd3ca
    else   g_pModalDialog_5b9a18 = 0;                       // 0x004fd3d6
    SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x0b : 0x9b);      // 0x004fd3e0
}
// RE_SELFTEST_SKIP(0x004fd390): unconditional Mem_Alloc(0x88) (CALL 0x00523420 at 0x004fd3b5), COkModalDialog_Construct (CALL 0x004fcaf0 at 0x004fd3ca; itself a SKIP: DAVE archive I/O CALL 0x004fd830 at 0x004fcba0) and SoundPlayChannel (CALL 0x005220f0 at 0x004fd3f1/0x004fd406) on ECX=[0x005b78c8].
RE_REPLACE_SIG(0x004fd390, ShowOkModalDialog, "dialog", "56578bf98b");

// ---------------------------------------------------------------------------
// 0x004fd410  ShowOkCancelModalDialog - identical shape, PUSH 0x13c (0x004fd430)
// and CALL 0x004fce60 (0x004fd44a). screens.cpp:483 already calls this VA
// through its RE_FUNC macro, so that call lands on this rebuild once patched.
// ---------------------------------------------------------------------------
void __attribute__((fastcall)) ShowOkCancelModalDialog(const char *msg, int fontIdx, ModalCallback callback) {
    if (g_pModalDialog_5b9a18) {                            // 0x004fd41c
        CModalDialogBase *d = (CModalDialogBase *)g_pModalDialog_5b9a18;
        ((ModalDtorFn)d->vtable[0])(d, 1);           // 0x004fd424
        g_pModalDialog_5b9a18 = 0;                          // 0x004fd426
    }
    COkCancelModalDialog *d = (COkCancelModalDialog *)Mem_Alloc(0x13c); // 0x004fd435
    if (d) g_pModalDialog_5b9a18 = COkCancelModalDialog_Construct(d, msg, fontIdx, callback); // 0x004fd44a
    else   g_pModalDialog_5b9a18 = 0;                       // 0x004fd456
    SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x0b : 0x9b);      // 0x004fd460
}
// RE_SELFTEST_SKIP(0x004fd410): unconditional Mem_Alloc(0x13c) (CALL 0x00523420 at 0x004fd435), COkCancelModalDialog_Construct (CALL 0x004fce60 at 0x004fd44a; itself a SKIP: DAVE archive I/O CALL 0x004fd830 at 0x004fcf4b) and SoundPlayChannel (CALL 0x005220f0 at 0x004fd471/0x004fd486) on ECX=[0x005b78c8].
RE_REPLACE_SIG(0x004fd410, ShowOkCancelModalDialog, "dialog", "56578bf98b");

// ---------------------------------------------------------------------------
// 0x004fd490  UpdateAndRenderActiveModalDialog (cdecl, no args, plain RET)
// Called from the game loop (0x004d0404 / 0x004d0599 / 0x004d08a0) which must
// already have g_pModalDialog_5b9a18 != 0: the original dereferences the vtable
// unconditionally at 0x004fd4a4, so the reply's `if (!dialog) return;` guard
// was INVENTED and is not replicated here.
// Mouse position comes from g_CursorX_5b7874/Y (0x004fd490/0x004fd49e) - the
// caller keeps those updated with the current cursor position.
// ---------------------------------------------------------------------------
void __cdecl UpdateAndRenderActiveModalDialog(void) {
    CModalDialogBase *d = (CModalDialogBase *)g_pModalDialog_5b9a18;            // 0x004fd496
    uint8_t res = ((ModalProcessInputFn)d->vtable[1])(d, g_CursorX_5b7874, g_CursorY_5b7878); // 0x004fd4a7
    // cursor hand over buttons: 1 for res in [1,3] (signed byte TEST/JLE + CMP 3/JG
    // at 0x004fd4ac-0x004fd4b9), else 0; SetCursorStyle 0x004fd4c1.
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, (res >= 1 && res <= 3) ? 1 : 0);
    d = (CModalDialogBase *)g_pModalDialog_5b9a18;          // 0x004fd4c6 reload after ProcessInput
    if (res == 0) {                                   // 0x004fd4cc TEST BL,BL; JNZ render
        if (d) {                                      // 0x004fd4d0 TEST ECX; JZ flush
            ((ModalDtorFn)d->vtable[0])(d, 1);        // 0x004fd4d8 CALL [EAX]
            g_pModalDialog_5b9a18 = 0;                       // 0x004fd4da
        }
        // mouse flush runs whenever res==0 (0x004fd4e4 ECX=0x5b9cdc; CALL 0x004e19e0)
        Mouse_FlushEvents();  // ECX = 0x5b9cdc itself (A906b fix, session 190)
    } else {
        ((ModalRenderFn)d->vtable[2])(d, g_pBackBuffer_5fe230); // 0x004fd4f0/0x004fd4f8 CALL [EDX+8]
    }
}
RE_REPLACE_SIG(0x004fd490, UpdateAndRenderActiveModalDialog, "dialog", "8b1578785b");

// ===========================================================================
// I31 chunk 1 - the Load/Save file-dialog screen (12 of the 22 functions of
// decomp/aistudio_chunks/rebuild_replies/M046_reply.txt; session 95, 2026-10-30).
//
// Hook tag stays "dialog" (this file's tag; the reply used "sky" - tags only group
// signature patches).
//
// Every offset, immediate and RET n below was re-read this session from the live
// Ghidra project (decompile_function_by_address for 0x00504ed0, 0x00505770,
// 0x00505d00, 0x00506130, 0x00506250, 0x005063c0, 0x00506420, 0x00506950,
// 0x00506bd0, 0x00507080, 0x00507320) or from decomp/strat_all.asm slices
// (CTooltipBox_Render 0x00504b40, the popup border blits 0x00506daf-0x00506f80, the
// RenderBackgroundAndList fill 0x00506287-0x005062c0, the FM_GetLeftPress/IsLeftDown
// call sites inside 0x00506420, the CRT wrappers 0x0052a0e0/0x0052a260/0x0052a290/
// 0x0052a2e0/0x00528b90, FreePointerIfNonNull 0x00508ce0). Status labels: these
// bodies are builds/asm-checked; none of them has been run in game.
// Where the reply and the binary disagreed, the binary won - see RE_NOTES.md
// "I31 chunk 1" for the list.
//
// The object is 0x530 bytes with sixteen CSpriteSurface members at +0x118..+0x49c
// (stride 0x3c) plus a seventeenth at +0x4ec. The +0x24/+0x28 fields of those
// members (sprite.h width/height, written by SpriteSheet_Load3) are what the file
// dialog reads for its arrow/path/popup sizes - NOT the +0x2c/+0x30 offsetX/offsetY
// pair that OffsetPosition maintains, although M046_reply.txt calls them nOffsetX/
// nOffsetY. Verified this session at sprite_460 (+0x484/+0x488, Construct scroll
// rects), sprite_208 (+0x22c/+0x230, RenderCurrentDirectoryPath), sprite_3e8
// (+0x410), sprite_424 (+0x44c), sprite_370 (+0x394), sprite_3ac (+0x3d0) (popup
// borders) and the hover-sprite size at 0x005068a6/0x005068b2 (+0x24/+0x28).
// ===========================================================================

// ---------------------------------------------------------------------------
// File-dialog data structures
// ---------------------------------------------------------------------------
struct CDriveNode {                       // +0x108 list node, 0x14 bytes (Mem_Alloc(0x14))
    CDriveNode *prev;                     // +0x00
    CDriveNode *next;                     // +0x04
    char       *str;                      // +0x08 "A:\\" .. "Z:\\" (allocated copy)
    char       *label;                    // +0x0c "Local Drive" etc. (allocated copy)
    uint32_t    driveType;                // +0x10 GetDriveTypeA() result
};
static_assert(offsetof(CDriveNode, prev)       == 0x00, "CDriveNode::prev");
static_assert(offsetof(CDriveNode, next)       == 0x04, "CDriveNode::next");
static_assert(offsetof(CDriveNode, str)        == 0x08, "CDriveNode::str");
static_assert(offsetof(CDriveNode, label)      == 0x0c, "CDriveNode::label");
static_assert(offsetof(CDriveNode, driveType)  == 0x10, "CDriveNode::driveType");
static_assert(sizeof(CDriveNode)               == 0x14, "CDriveNode size");

struct CFileNode {                        // +0xf4 list node, 0x310 bytes. Only +0x30c
                                          // (next) is read by this chunk; the rest of the
                                          // layout is M046_reply.txt's and belongs to the
                                          // RefreshDirectoryFileList chunk for verification.
    int32_t     type;                     // +0x00 (-2 = directory entry)
    char        path[256];                // +0x04 full path
    char        name[256];                // +0x104 file name
    char        desc[256];                // +0x204 description text
    int32_t     unk_304;                  // +0x304
    int32_t     unk_308;                  // +0x308
    CFileNode  *next;                     // +0x30c
};
static_assert(offsetof(CFileNode, next) == 0x30c, "CFileNode::next");
static_assert(sizeof(CFileNode)         == 0x310, "CFileNode size");

struct CFileDialogScreen {                 // 0x530 bytes (Mem_Alloc size in the caller chunk)
    int32_t       openTransitionStep;     // +0x00 (0x00505eed XOR EAX,EAX; MOV [EAX],EAX)
    int32_t       redrawCount;            // +0x04
    int32_t       numDrives;              // +0x08 (INC at 0x00506a80)
    int32_t       fontHeight;             // +0x0c (0x00506beb)
    int32_t       unk_10;                 // +0x10 popup fade countdown (0x005062e6)
    int32_t       unk_14;                 // +0x14 drive-label column x (0x00506f9f)
    int32_t       numFiles;               // +0x18
    int32_t       visibleLines;           // +0x1c (0x00505f1a)
    int32_t       scrollOffset;           // +0x20
    int32_t       selectedIndex;          // +0x24
    int32_t       hoveredIndex;           // +0x28 (0x00506440 = -1)
    int32_t       lastHoveredIndex;       // +0x2c
    int32_t       clickTime;              // +0x30 CRT_clock() at the press (0x0050657b)
    int32_t       blinkTime;              // +0x34 CRT_clock() (0x00505f43)
    int32_t       screenOffsetX;          // +0x38
    int32_t       screenOffsetY;          // +0x3c
    uint8_t       state;                  // +0x40 (= 8 on cancel, 0x005064d1/0x0050679e)
    uint8_t       mode;                   // +0x41 (0 = load, 1 = save; picks the tooltip)
    uint8_t       kind;                   // +0x42 (0x0b = save-slot dialog, see case 8)
    uint8_t       scrollHeld;             // +0x43 (0x00506449 = 0, = 1 after a 500 ms hold)
    uint8_t       cursorBlink;            // +0x44
    uint8_t       canScrollUp;            // +0x45
    uint8_t       canScrollDown;          // +0x46
    uint8_t       pad_47;                 // +0x47
    char         *path;                   // +0x48 -> g_forFilePath_5bd970 / g_defFilePath_5bbe68
    char         *ext;                    // +0x4c allocated ".for"/... (lower-cased)
    void         *callback_50;            // +0x50 (never touched in this chunk)
    void         *unk_54;                 // +0x54 (heap block, freed in Destruct)
    uint8_t       mouseHeld_58;           // +0x58 (press-and-hold bookkeeping)
    uint8_t       pad_59_5b[3];           // +0x59
    float         iris_dxLeft;            // +0x5c
    float         iris_left;              // +0x60
    float         iris_dxRight;           // +0x64
    float         iris_right;             // +0x68
    float         iris_dyTop;             // +0x6c
    float         iris_top;               // +0x70
    float         iris_dyBottom;          // +0x74
    float         iris_bottom;            // +0x78
    uint8_t       currentHitCode;         // +0x7c mask byte (read as a byte at 0x005066a5)
    uint8_t       prevHitCode;            // +0x7d
    uint8_t       pad_7e_7f[2];           // +0x7e
    void         *pMaskImage;             // +0x80 Load8BitMaskImageFromArchive(0x19) block
    RECT          rect_84;                // +0x84 iris step: the clamped destination RECT
    RECT          maskRect;               // +0x94 hit-mask rectangle (screen coords)
    RECT          rect_a4;                // +0xa4 popup local RECT {0,0,w,h}
    POINT         pt_b4;                  // +0xb4 popup top-left; +0xbc/+0xc0 close the RECT
    int32_t       dropdownRight;          // +0xbc
    int32_t       dropdownBottom;         // +0xc0
    RECT          fileListRect;           // +0xc4
    RECT          scrollUpRect;           // +0xd4
    RECT          scrollDownRect;         // +0xe4
    CFileNode    *pFileList;              // +0xf4
    void         *pTargetFileInfo;        // +0xf8 ctor arg1 (0 from the menu)
    CFileNode    *pSelectedFileNode;      // +0xfc
    void         *pActiveFileInfo;        // +0x100 g_forFileInfo_5bd508 / g_defFileInfo_5b82c0
    void         *pTextEdit;              // +0x104 CSingleLineTextEdit (other milestone; +0x18
                                          //        text pointer, +0x20 focus flag)
    CDriveNode   *pDriveList;             // +0x108
    CDriveNode   *pCurrentDrive;          // +0x10c
    CDriveNode   *pHoveredDrive;          // +0x110
    void         *pDirtyRectTracker;      // +0x114
    CSpriteSurface sprite_118;            // +0x118 background frame (chunk 2)
    CSpriteSurface sprite_154;            // +0x154 chunk 0
    CSpriteSurface sprite_190;            // +0x190 Cancel normal (chunk 0x0a)
    CSpriteSurface sprite_1cc;            // +0x1cc drive-button hover (chunk 0x0c)
    CSpriteSurface sprite_208;            // +0x208 current-path field (chunk 0x0e)
    CSpriteSurface sprite_244;            // +0x244 edit-box focus frame (chunk 0x10)
    CSpriteSurface sprite_280;            // +0x280 "up one directory" hover (chunk 0x12)
    CSpriteSurface sprite_2bc;            // +0x2bc Save hover (chunk 0x14)
    CSpriteSurface sprite_2f8;            // +0x2f8 Load normal (chunk 0x16)
    CSpriteSurface sprite_334;            // +0x334 Load hover (chunk 0x18)
    CSpriteSurface sprite_370;            // +0x370 popup left border (chunk 0x2b)
    CSpriteSurface sprite_3ac;            // +0x3ac popup right border (chunk 0x2d)
    CSpriteSurface sprite_3e8;            // +0x3e8 popup top border (chunk 0x27)
    CSpriteSurface sprite_424;            // +0x424 popup bottom border (chunk 0x29)
    CSpriteSurface sprite_460;            // +0x460 scroll arrows (chunk 0x2f)
    CSpriteSurface sprite_49c;            // +0x49c chunk 0x31
    CSpriteSurface *pActiveHoverSprite;   // +0x4d8
    CSpriteSurface *pScrollUpSprite;      // +0x4dc
    CSpriteSurface *pScrollDownSprite;    // +0x4e0
    CSpriteSurface *unk_4e4;              // +0x4e4 normal OK button (NULL in save mode)
    CSpriteSurface *unk_4e8;              // +0x4e8 hovered OK/Save button
    CSpriteSurface  sprite_4ec;           // +0x4ec title header (chunk 4/5/7/8)
    void           *pSurface_528;         // +0x528 popup content surface
    void           *pSurface_52c;         // +0x52c screen saved under the popup
};
static_assert(offsetof(CFileDialogScreen, openTransitionStep) == 0x000, "openTransitionStep");
static_assert(offsetof(CFileDialogScreen, redrawCount)        == 0x004, "redrawCount");
static_assert(offsetof(CFileDialogScreen, numDrives)          == 0x008, "numDrives");
static_assert(offsetof(CFileDialogScreen, fontHeight)         == 0x00c, "fontHeight");
static_assert(offsetof(CFileDialogScreen, unk_10)             == 0x010, "unk_10");
static_assert(offsetof(CFileDialogScreen, unk_14)             == 0x014, "unk_14");
static_assert(offsetof(CFileDialogScreen, numFiles)           == 0x018, "numFiles");
static_assert(offsetof(CFileDialogScreen, visibleLines)       == 0x01c, "visibleLines");
static_assert(offsetof(CFileDialogScreen, scrollOffset)       == 0x020, "scrollOffset");
static_assert(offsetof(CFileDialogScreen, selectedIndex)      == 0x024, "selectedIndex");
static_assert(offsetof(CFileDialogScreen, hoveredIndex)       == 0x028, "hoveredIndex");
static_assert(offsetof(CFileDialogScreen, lastHoveredIndex)   == 0x02c, "lastHoveredIndex");
static_assert(offsetof(CFileDialogScreen, clickTime)          == 0x030, "clickTime");
static_assert(offsetof(CFileDialogScreen, blinkTime)          == 0x034, "blinkTime");
static_assert(offsetof(CFileDialogScreen, screenOffsetX)      == 0x038, "screenOffsetX");
static_assert(offsetof(CFileDialogScreen, screenOffsetY)      == 0x03c, "screenOffsetY");
static_assert(offsetof(CFileDialogScreen, state)              == 0x040, "state");
static_assert(offsetof(CFileDialogScreen, mode)               == 0x041, "mode");
static_assert(offsetof(CFileDialogScreen, kind)               == 0x042, "kind");
static_assert(offsetof(CFileDialogScreen, scrollHeld)         == 0x043, "scrollHeld");
static_assert(offsetof(CFileDialogScreen, cursorBlink)        == 0x044, "cursorBlink");
static_assert(offsetof(CFileDialogScreen, path)               == 0x048, "path");
static_assert(offsetof(CFileDialogScreen, ext)                == 0x04c, "ext");
static_assert(offsetof(CFileDialogScreen, unk_54)             == 0x054, "unk_54");
static_assert(offsetof(CFileDialogScreen, mouseHeld_58)       == 0x058, "mouseHeld_58");
static_assert(offsetof(CFileDialogScreen, iris_dxLeft)        == 0x05c, "iris_dxLeft");
static_assert(offsetof(CFileDialogScreen, iris_bottom)        == 0x078, "iris_bottom");
static_assert(offsetof(CFileDialogScreen, currentHitCode)     == 0x07c, "currentHitCode");
static_assert(offsetof(CFileDialogScreen, pMaskImage)         == 0x080, "pMaskImage");
static_assert(offsetof(CFileDialogScreen, rect_84)            == 0x084, "rect_84");
static_assert(offsetof(CFileDialogScreen, maskRect)           == 0x094, "maskRect");
static_assert(offsetof(CFileDialogScreen, rect_a4)            == 0x0a4, "rect_a4");
static_assert(offsetof(CFileDialogScreen, pt_b4)              == 0x0b4, "pt_b4");
static_assert(offsetof(CFileDialogScreen, dropdownRight)      == 0x0bc, "dropdownRight");
static_assert(offsetof(CFileDialogScreen, fileListRect)       == 0x0c4, "fileListRect");
static_assert(offsetof(CFileDialogScreen, scrollUpRect)       == 0x0d4, "scrollUpRect");
static_assert(offsetof(CFileDialogScreen, pFileList)          == 0x0f4, "pFileList");
static_assert(offsetof(CFileDialogScreen, pTextEdit)          == 0x104, "pTextEdit");
static_assert(offsetof(CFileDialogScreen, pDriveList)         == 0x108, "pDriveList");
static_assert(offsetof(CFileDialogScreen, pDirtyRectTracker)  == 0x114, "pDirtyRectTracker");
static_assert(offsetof(CFileDialogScreen, sprite_118)         == 0x118, "sprite_118");
static_assert(offsetof(CFileDialogScreen, sprite_49c)         == 0x49c, "sprite_49c");
static_assert(offsetof(CFileDialogScreen, pActiveHoverSprite) == 0x4d8, "pActiveHoverSprite");
static_assert(offsetof(CFileDialogScreen, sprite_4ec)         == 0x4ec, "sprite_4ec");
static_assert(offsetof(CFileDialogScreen, pSurface_528)       == 0x528, "pSurface_528");
static_assert(sizeof(CFileDialogScreen)                       == 0x530, "CFileDialogScreen size");

// DDBLTFX as far as the file dialog uses it: dwSize at +0x00 (= 100) and dwFillColor
// at +0x50. The fill site is 0x00506d5e-0x00506d90 (`MOV [ESP+0x38],0x64`,
// `MOV [ESP+0x88],0x2`, `PUSH 0x1000400`, `CALL [EDX+0x14]`); 0x88 - 0x38 = 0x50.
// struct DDBLTFX_Min: one definition in dx_raw.h (work log 11.53)
static_assert(offsetof(DDBLTFX_Min, dwSize)     == 0x00, "DDBLTFX_Min::dwSize");
static_assert(offsetof(DDBLTFX_Min, dwFillColor)== 0x50, "DDBLTFX_Min::dwFillColor");
static_assert(sizeof(DDBLTFX_Min)               == 0x64, "DDBLTFX_Min size");

// cursor.h has COM_Release / DDSurf_Blt / IsLost / Restore / Flip but no BltFast;
// the file dialog uses it in five places, so it goes here in the same C form.
// Original sites: 0x00504b68 (CTooltipBox_Render), 0x00505090 (Construct header
// pre-blit), 0x0050633f (RenderBackgroundAndList), 0x00506d40 and
// 0x00506daf..0x00506f80 (OpenDriveDropdownPopup). All are CALL [ECX+0x1c].
static inline HRESULT DDSurf_BltFast(IDirectDrawSurface2 *pThis, DWORD x, DWORD y,
                                     IDirectDrawSurface2 *pSrc, RECT *pSrcRect,
                                     DWORD dwTrans) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *, DWORD, DWORD,
                                   IDirectDrawSurface2 *, RECT *, DWORD))
            (*(void ***)pThis)[0x1c / 4])(pThis, x, y, pSrc, pSrcRect, dwTrans);
}

// ---------------------------------------------------------------------------
// File-dialog globals: all names come from src/data/globals.h (D8 task);
// g_bSoftwareBlit_5b7fe4 was renamed to g_bSoftwareBlit_5b7fe4 below. The
// scroll/page key bytes are read directly by ProcessMainDialogInput (0x005064e8,
// 0x00506508, 0x00506528, 0x00506551 in decomp/strat_all.asm).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// File-dialog externals
// ---------------------------------------------------------------------------
#define CRT_clock crt_clock  // M124i bridge (was RE_FUNC at 0x0052a020)  // // screens.cpp:544
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)  // // modelmgr.cpp:46
#define CRT_strrchr crt_strrchr  // M124i bridge (was RE_FUNC at 0x0052a260)  // // 0x0052a264 MOV EDI,[EBP+8], SCASB strlen
#define CRT_getdrive crt_getdrive  // M124i bridge (was RE_FUNC at 0x0052a290)  // // wrapper over [0x00600564] (GetCurrentDirectory-based)
#define CRT_getdcwd crt_getdcwd  // M124i bridge (was RE_FUNC at 0x00528b90)  // // 0x00528b98-0x00528ba0 reads 3 stack args
#define CRT_toupper crt_toupper  // M124i bridge (was RE_FUNC at 0x0052a2e0)  // // 0x0052a2ed CMP 'a'/'z', -0x20
#define CRT_strlwr crt_strlwr  // M124i bridge (was RE_FUNC at 0x0052a0e0)  // // 0x0052a0e1 reads the locale flag [0x005f0430]
#define FM_IsLeftDown                RE_FUNC(int (__cdecl *)(void), 0x004e1730)          // menu.cpp:2148 (fastmouse.cpp rebuilds it; it reads the manager global itself)
// screens.cpp:490 form (the body is rebuilt in image_util.cpp:237 and hooked there).
#define Load8BitMaskImageFromArchive RE_FUNC(void *(__attribute__((fastcall)) *)(int, void *), 0x500e80)
// 0x00508ce0: ECX = void**, frees *ECX when non-NULL and leaves it dangling (the
// caller NULLs nothing). Call sites 0x005057d6/0x005057de: LEA ECX,[ESI+8] / +0xc.
#define FreePointerIfNonNull         RE_FUNC(void (__attribute__((thiscall)) *)(void **), 0x00508ce0)
// CSingleLineTextEdit (another milestone; only its entry points and two fields are
// seen here: +0x18 text pointer, +0x20 focus flag).
#define CSingleLineTextEdit_Ctor     RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int fontIdx, RECT *rect, int maxLen, int flags), 0x00405240) // RET 0x10
#define CSingleLineTextEdit_Dtor     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405330)
#define CSingleLineTextEdit_SetFocus RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405380) // 0x00505f37
#define CSingleLineTextEdit_KillFocus RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004053e0) // 0x00506590
#define CSingleLineTextEdit_SetText  RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *), 0x004058a0) // RET 4
#define QuickSurfaceCreate           RE_FUNC(void *(__attribute__((fastcall)) *)(int, int), 0x00500bc0) // menu.cpp:2248, ECX=w EDX=h
#define SoftwareFillSurfaceRect      RE_FUNC(int (__attribute__((fastcall)) *)(void *, RECT *, uint32_t, int), 0x00502580) // menu.cpp:2227, RET 8
#define ConvertColor1555ToNative16Bit RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint32_t), 0x00500d80) // menu.cpp:2228
#define Surface_SoftwareBlit         RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, const RECT *, void *, const RECT *, int32_t), 0x00502220) // H1 body normalized; menu.cpp:2226, RET 0xc
#define CFontManager_DrawTextLine    RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *, void *, int, int, int, int), 0x004ffc10) // H1: was Font_DrawTextLine; menu.cpp:2154, RET 0x18
#define CFontManager_GetStringWidth  RE_FUNC(int (__attribute__((thiscall)) *)(void *, char *), 0x00500550) // RET 4 (0x00506c0a/0x00506f8a)
#define PresentBackBuffer            RE_FUNC(int (__attribute__((fastcall)) *)(int), 0x00425530) // menu.cpp:2253
#define CDirtyRectTracker_Construct  RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004feb80) // menu.cpp:2249, RET 4 (maxRectCount = 10 here, 0x00505841)
#define CDirtyRectTracker_Destruct   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fec50) // menu.cpp:2250
#define CDirtyRectTracker_AddDirtyRect RE_FUNC(void (__attribute__((thiscall)) *)(void *, RECT *, uint8_t, RECT *), 0x004fed10) // menu.cpp:2259, RET 0xc
#define CDirtyRectTracker_RestoreDirtyRectsFromSurface RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, uint8_t), 0x004fee80) // screens.cpp:526, RET 8 (0x005062e1)
// Externals for the chunk-2 file-dialog functions (0x00507490..0x00508370).
// The five sibling RE_FUNC stubs this block replaces are gone: those VAs are now
// rebuilt below and reached through the forward declarations.
// Canonical names/prototypes verified in the tree:
//   ScanDirectoryAndBuildSortedFileList menu.cpp:4588/4659 (fastcall ECX/EDX +
//     one stack arg, RET 4; site 0x00507807),
//   EnsureEmptyDirectoryExists image_util.cpp:994/1040 (ECX = path, 0x0050800c),
//   FortFile_Check / Fortress_SaveFortFile fortfile.cpp:110/221 (RE_REPLACE at
//     0x0042a520/0x0042a7c0; sites 0x005083fd PUSH path / 0x00508088 ECX only),
//   Savegame_Save savegame.h:26 (RET 4: 0x00508473 PUSH path, no ADD ESP),
//   SaveGame_CheckSaveFileValid savegame.h:235 (fastcall ECX, RET 0: 0x005081fd),
//   MenuPage_InvokeAllCallbacksRecursive menu.cpp:4944/4957 (RET 0, 0x00508297),
//   CFortYardScreen_Load/Save... screens.cpp:1767/1776 (RET 4 / RET 8),
//   Options_Save/Options_Load options.cpp:266/273 hooks; RET 4 from the single
//     PUSH + no ADD ESP at 0x00508277/0x00508663.
#define ScanDirectoryAndBuildSortedFileList RE_FUNC(void *(__attribute__((fastcall)) *)(const char *, const char *, int32_t *), 0x004f3090) // RET 4
#define CSingleLineTextEdit_Render          RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00405410) // RET 4 (0x00507bd5 PUSH, no ADD ESP)
#define EnsureEmptyDirectoryExists          RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x00502060) // ECX = path (0x0050800c MOV ECX,0x545564)
#define FortFile_Check                      RE_FUNC(uint8_t (__attribute__((thiscall)) *)(const char *), 0x0042a7c0) // RET 0 (0x00508088): 0 fail, 1 OK, 2 needs repair
#define Fortress_SaveFortFile               RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, const char *), 0x0042a520) // RET 4 (0x005083fd)
#define Savegame_Save                       RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, const char *), 0x004be140) // RET 4 (0x00508473): non-zero = written
#define SaveGame_CheckSaveFileValid         RE_FUNC(uint8_t (__attribute__((fastcall)) *)(const char *), 0x004c6780) // RET 0 (0x005081fd): non-zero = valid
#define CSaveGameManager_ValidateAndApplyHeader RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, const char *), 0x004be560) // RET 0x4 (c20400 0x004be5cb/0x004be5db); ECX + ONE stack arg: the PUSH 0x005749d8 at 0x00507fa6 is the PENDING arg consumed by the CALL at 0x00507fc2 (and 0x004244e5 PUSH 0x5749d8; CALL 0x004244ea). The old "no path arg, RET 0" note was WRONG (session 173, asm of 0x004be560).
#define CGameStatsScreen_Constructor        RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x005194d0) // RET 0, EAX = object (0x00507ffd-0x00508007)
#define CGameStatsScreen_Destructor         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00519560) // RET 0 (0x00507fd9)
#define CFortYardScreen_LoadFortressFileIntoYard RE_FUNC(void (__attribute__((thiscall)) *)(void *, const char *), 0x004f8200) // RET 4 (0x005081cb-0x005081d0)
#define CFortYardScreen_SaveFortressFileFromYard RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, const char *, const char *), 0x004f83c0) // RET 8 (0x005084b0-0x005084ba; (fortName, filePath) screens.cpp:1776). 1126 #52: the caller tests ONLY AL at 0x005084bf (TEST AL,AL / 0f85cf0100 JNZ), so the return type is uint8_t like Fortress_SaveFortFile above - int made the C != 0 test see EAX bits 8..31
#define MenuPage_InvokeAllCallbacksRecursive RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f3ee0) // RET 0 (0x00508291-0x00508297)
#define Options_Save                        RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004f4740) // RET 4 (0x00508663; non-zero = saved)
#define Options_Load                        RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004f4870) // RET 4 (0x00508277; non-zero = loaded)
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // font.cpp:1212; caller pops (ADD ESP,0xc at 0x0050804b)

// The chunk-2 globals also come from src/data/globals.h (D8 task). Renames:
// g_pTargetFortress was renamed to g_pCameraController_5bde80
// (the two-level camera slot: [0x5bde80] = the yard controller, *it = fortress).
// The 0x005bd50c / 0x005bd60c name/path buffers are named g_szFilePath_5bd50c
// (Load filename 0x005081cb / Save filePath 0x005084b0) and g_szFortName_5bd60c
// (Save fortName 0x005084b5, "%s cannot be written." source).

// The Sleep import thunk, exactly as menu.cpp:2087-2088 declares it (the original
// Init-transition retry loop calls [0x00600570]).
typedef void (__stdcall *SleepFn)(uint32_t);
#define imp_Sleep                    Sleep

// Forward declarations (the members call each other in both directions).
CFileDialogScreen *__attribute__((thiscall)) CFileDialogScreen_Construct(
        CFileDialogScreen *self, int param1, const char *ext, int mode, int kind);
void __attribute__((thiscall)) CFileDialogScreen_Destruct(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_InitTransitionAndFileList(CFileDialogScreen *self);
uint8_t __attribute__((thiscall)) CFileDialogScreen_StepOpenTransition(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_RenderBackgroundAndList(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_HitTestMaskAtCursor(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_ProcessMainDialogInput(
        CFileDialogScreen *self, const char **pOutTooltip, int32_t *pOutStatusId);
void __attribute__((thiscall)) CFileDialogScreen_PopulateDrives(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_OpenDriveDropdownPopup(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_ProcessDriveDropdownInput(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_RenderCurrentDirectoryPath(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_RenderFileListItems(
        CFileDialogScreen *self, void *targetSurface);              // RET 4
void __attribute__((thiscall)) CFileDialogScreen_RenderScrollArrows(
        CFileDialogScreen *self, void *targetSurface);              // RET 4
void __attribute__((thiscall)) CFileDialogScreen_RefreshDirectoryFileList(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_ProcessFileListAndScrollInput(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_RenderFileNameEditBox(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_SyncSelectionWithEditBox(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_OnConfirmLoadOrSave(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_ExecuteFileLoad(CFileDialogScreen *self);
void __attribute__((thiscall)) CFileDialogScreen_ExecuteFileSave(CFileDialogScreen *self);

// ---------------------------------------------------------------------------
// 0x00504b40  CTooltipBox_Render (thiscall ECX=self, RET 0x4: target surface)
// asm 0x00504b40-0x00504b7f: MOV AL,[0x5b7fe4]; TEST AL,AL; JZ 0x00504b62 takes the
// DirectDraw branch (CALL [ECX+0x1c] BltFast with target, rcScreen.left [+0x14],
// rcScreen.top [+0x18], self->surface [+0x24], &rcSurface [+0x04], 0x10); the fall
// -through branch is Surface_SoftwareBlit(surface, &rcSurface, target, &rcScreen, 0).
// The reply passed a POINT {left, top} as the software destination; the asm passes
// &rcScreen, i.e. the whole RECT.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CTooltipBox_Render(CTooltipBox *self, void *targetSurface) {
    if (g_bSoftwareBlit_5b7fe4 != 0) {                       // 0x00504b4b TEST AL,AL
        Surface_SoftwareBlit(self->surface, &self->rcSurface,
                             targetSurface, &self->rcScreen, 0);
    } else {                                                // 0x00504b62
        DDSurf_BltFast((IDirectDrawSurface2 *)targetSurface,
                       (DWORD)self->rcScreen.left, (DWORD)self->rcScreen.top,
                       (IDirectDrawSurface2 *)self->surface,
                       &self->rcSurface, 0x10 /* DDBLTFAST_WAIT */);
    }
}                                                       // 0x00504b7f RET 0x4
RE_REPLACE_SIG(0x00504b40, CTooltipBox_Render, "dialog", "a0e47f5b00");

// ---------------------------------------------------------------------------
// 0x00504ed0  CFileDialogScreen_Construct (thiscall ECX=self, RET 0x10:
// param1 -> pTargetFileInfo, ext, mode -> +0x41, kind -> +0x42)
// menu.cpp:632 and screens.cpp:991/1019 call this VA; their RE_FUNC macro is renamed
// to this canonical name in this chunk (it used FileDialog_ctor).
// ---------------------------------------------------------------------------
CFileDialogScreen *__attribute__((thiscall)) CFileDialogScreen_Construct(
        CFileDialogScreen *self, int param1, const char *ext, int mode, int kind) {
    for (int32_t off = 0x118; off <= 0x49c; off += 0x3c)   // 0x00504ee1-0x00504fbb: 16 Ctors
        CSpriteSurface_Ctor((CSpriteSurface *)((char *)self + off));
    CSpriteSurface_Ctor(&self->sprite_4ec);                // 0x00504fc5 (the 17th)

    // (g_GameMode == 2 || == 8) && manager: drop both save-under buffers and allow
    // saving under both buffers again (0x00504fd0-0x00504ff5).
    if ((g_GameMode_5ba2dc == 2 || g_GameMode_5ba2dc == 8) && g_pSoftwareCursorManager) {
        g_pSoftwareCursorManager->bSaveUnder1Valid      = 0;  // +0x94
        g_pSoftwareCursorManager->bSaveUnderBothBuffers = 1;  // +0x54
    }

    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3);       // 0x00504fff

    // Same three archive names the modal-dialog ctors above use (verified in session 75).
    const char *assetName = kStrFileHi16Blk_56de14;       // "rdata\\FileHi16.blk"
    if (g_nScreenWidth_5b75e0 == 320 && g_nScreenHeight_5b7834 == 240)     assetName = kStrFileLowBlk_56de3c;
    else if (g_wPixelBpp_5bb3fc == 8)                     assetName = kStrFileHi8Blk_56de28;

    char resolvedPath[260];                                // 0x00505049 (local_110 array =
    File_ResolveAssetPath(resolvedPath, assetName,         // kDaveSearchPaths, Ghidra)
                          kDaveSearchPaths, g_ExtListBuf_5d49b8);
    CDaveArchive_OpenAndReadDirectory(resolvedPath, g_daveArchive);

    SpriteSheet_Load3(&self->sprite_118, 0x02, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_154, 0x00, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_190, 0x0a, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_1cc, 0x0c, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_208, 0x0e, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_244, 0x10, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_280, 0x12, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_2bc, 0x14, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_2f8, 0x16, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_334, 0x18, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_370, 0x2b, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_3ac, 0x2d, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_3e8, 0x27, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_424, 0x29, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_460, 0x2f, 0x005bb2b8, 0);
    SpriteSheet_Load3(&self->sprite_49c, 0x31, 0x005bb2b8, 0);

    self->pScrollUpSprite   = &self->sprite_460;           // 0x00505070/0x00505076 (EBX = this+0x460)
    self->pScrollDownSprite = &self->sprite_460;

    void *mask = Load8BitMaskImageFromArchive(0x19, g_daveArchive);  // ECX=chunk EDX=archive
    self->pMaskImage = mask;
    int32_t maskW  = *(int32_t *)((char *)mask + 0x00);    // 0x0050509a-0x005050b0
    int32_t maskH  = *(int32_t *)((char *)mask + 0x04);
    int32_t maskOx = *(int32_t *)((char *)mask + 0x08);
    int32_t maskOy = *(int32_t *)((char *)mask + 0x0c);
    self->maskRect.left   = maskOx;
    self->maskRect.top    = maskOy;
    self->maskRect.right  = maskOx + maskW;
    self->maskRect.bottom = maskOy + maskH;

    CFileDialogScreen_PopulateDrives(self);                // 0x005050d8

    self->pSurface_528 = 0;                                // 0x005050dd-0x005050f7
    self->pSurface_52c = 0;
    self->unk_54 = 0;
    self->pFileList = 0;
    self->pTargetFileInfo = (void *)(uintptr_t)param1;
    self->mode = (uint8_t)mode;
    self->kind = (uint8_t)kind;

    void *trackerMem = Mem_Alloc(0x10);                  // 0x00505103 (PUSH/ADD ESP,4)
    self->pDirtyRectTracker = trackerMem ? CDirtyRectTracker_Construct(trackerMem, 10) : 0;
    self->selectedIndex = -1;                              // 0x00505126

    size_t extLen = strlen(ext);                           // 0x00505130
    char *extStr = (char *)Mem_Alloc(extLen + 2);
    extStr[0] = '.';                                       // 0x0050514b
    strcpy(extStr + 1, ext);
    CRT_strlwr(extStr);                                    // 0x0050515d CALL 0x0052a0e0 (the
                                                           // reply hand-rolled the ASCII loop)
    self->ext = extStr;

    int chunk = 0;                                         // asm leaves this at [ESP+0x2c] (an
                                                           // uninitialised stack slot) when the
                                                           // mode byte is neither 0 nor 1; all
                                                           // callers pass 0/1, 0 is our stand-in
    if (CRT_stricmp(extStr, kStrExtFor_5678c0) == 0) {   // ".for" @0x005678c0
        self->path = g_forFilePath_5bd970;
        self->pActiveFileInfo = g_forFileInfo_5bd508;
        if ((int8_t)self->mode == 0) chunk = 4;            // 0x00505291 MOVSX byte [EBP+0x41],
        else if ((int8_t)self->mode == 1) chunk = 7;       // SUB 0/JZ 52a4, DEC/JNZ 52d6 (A906b)
    } else {
        self->path = g_defFilePath_5bbe68;
        self->pActiveFileInfo = g_defFileInfo_5b82c0;
        if ((int8_t)self->mode == 0) chunk = 5;            // 0x005052bc same test shape
        else if ((int8_t)self->mode == 1) chunk = 8;
    }
    SpriteSheet_Load3(&self->sprite_4ec, chunk, 0x005bb2b8, 0);

    int dx = 0, dy = 0;
    if (g_nScreenWidth_5b75e0 > 640) {                             // 0x00505229 CMP word,0x281 / JB
        dx = ((int)g_nScreenWidth_5b75e0 >> 1) - 0x140;
        dy = ((int)g_nScreenHeight_5b7834 >> 1) - 0xf0;
        self->screenOffsetX = dx;                          // 0x0050523e/0x00505244
        self->screenOffsetY = dy;
        for (int32_t off = 0x118; off <= 0x49c; off += 0x3c)   // 17 OffsetPosition calls
            CSpriteSurface_OffsetPosition((CSpriteSurface *)((char *)self + off), dx, dy);
        CSpriteSurface_OffsetPosition(&self->sprite_4ec, dx, dy);
        self->maskRect.left   += dx;                       // 0x0050533c-0x0050535e
        self->maskRect.right  += dx;
        self->maskRect.top    += dy;
        self->maskRect.bottom += dy;
    } else {
        self->screenOffsetX = 0;
        self->screenOffsetY = 0;
    }

    // Bake the title header into the background frame. The DirectDraw branch blits the
    // header's own rcSrc (+0x500); the software branch builds a destination RECT
    // {relX, relY, relX + width, relY + height} from the +0x24/+0x28 sizes (the reply
    // used a POINT and {0,0,w,h} in both branches).
    int relX = self->sprite_4ec.rcDest.left - self->sprite_118.rcDest.left;
    int relY = self->sprite_4ec.rcDest.top  - self->sprite_118.rcDest.top;
    if (g_bSoftwareBlit_5b7fe4 == 0) {                       // 0x0050536b
        DDSurf_BltFast((IDirectDrawSurface2 *)self->sprite_118.surface,
                       (DWORD)relX, (DWORD)relY,
                       (IDirectDrawSurface2 *)self->sprite_4ec.surface,
                       &self->sprite_4ec.rcSrc, 0x10);
    } else {
        RECT dst = { relX, relY,
                     relX + self->sprite_4ec.width, relY + self->sprite_4ec.height };
        Surface_SoftwareBlit(self->sprite_4ec.surface, &self->sprite_4ec.rcSrc,
                             self->sprite_118.surface, &dst, 0);
    }

    if ((int8_t)self->mode == 0) {                          // 0x0050553e MOVSX byte [EBP+0x41],
        self->unk_4e4 = &self->sprite_2f8;                  // Load normal   SUB 0/JZ, DEC/JNZ
        self->unk_4e8 = &self->sprite_334;                  // Load hover    (A906b: only 0/1)
    } else if ((int8_t)self->mode == 1) {
        self->unk_4e4 = 0;
        self->unk_4e8 = &self->sprite_2bc;                  // Save hover; neither -> both left
    }                                                     // as-is (0x00505548 JNZ 0x00505574)

    if (g_nScreenWidth_5b75e0 < 640) {                              // 0x0050541b CMP word,0x280
        self->fileListRect.left   = 0x50;
        self->fileListRect.top    = 0x54;
        self->fileListRect.right  = 0xec;
        self->fileListRect.bottom = 0x96;
    } else {
        self->fileListRect.left   = dx + 0xa0;
        self->fileListRect.top    = dy + 0xa6;
        self->fileListRect.right  = dx + 0x1da;
        self->fileListRect.bottom = dy + 0x12c;
    }

    int arrowW = self->sprite_460.width;                    // +0x484 (reply: nOffsetX)
    int arrowH = self->sprite_460.height;                   // +0x488 (reply: nOffsetY)
    self->scrollUpRect.left   = self->fileListRect.right - arrowW;
    self->scrollUpRect.top    = self->fileListRect.top;
    self->scrollUpRect.right  = self->fileListRect.right;
    self->scrollUpRect.bottom = self->fileListRect.top + arrowH;
    self->scrollDownRect.left   = self->fileListRect.right - arrowW;
    self->scrollDownRect.top    = self->fileListRect.bottom - arrowH;
    self->scrollDownRect.right  = self->fileListRect.right;
    self->scrollDownRect.bottom = self->fileListRect.bottom;

    CFileDialogScreen_RefreshDirectoryFileList(self);       // 0x005055a5
    self->pSelectedFileNode = self->pFileList;              // 0x005055b0

    RECT editRect;                                          // 0x005055b8-0x00505627
    if (g_nScreenWidth_5b75e0 < 640)      { editRect.left = 0x50;  editRect.top = 0xa0;
                                    editRect.right = 0xec; editRect.bottom = 0xa8; }
    else if (g_nScreenWidth_5b75e0 == 800)  { editRect.left = 0xf0;  editRect.top = 0x17e;
                                      editRect.right = 0x22a; editRect.bottom = 0x18a; }
    else if (g_nScreenWidth_5b75e0 == 1024) { editRect.left = 0x160; editRect.top = 0x1d2;
                                      editRect.right = 0x29a; editRect.bottom = 0x1de; }
    else                          { editRect.left = 0xa0;  editRect.top = 0x142;
                                    editRect.right = 0x1da; editRect.bottom = 0x14e; }

    int fontIdx = (g_nScreenWidth_5b75e0 >= 640) ? 7 : 0x0d;        // 0x0050562c
    void *editMem = Mem_Alloc(0x3c);
    self->pTextEdit = editMem ? CSingleLineTextEdit_Ctor(editMem, fontIdx, &editRect, 0x1e, 0)
                              : 0;                          // 0x00505666 CALL 0x00405240
    CSingleLineTextEdit_SetText(self->pTextEdit,            // 0x00505678 CALL 0x004058a0
                                (char *)self->pActiveFileInfo + 0x104);

    self->state = 1;                                        // 0x00505683
    g_mainMenuSel_5bd504 = 0x0c;                            // 0x0050568a
    return self;                                            // 0x00505691 RET 0x10
}
// the reply gave a 6-byte sig ("81ec20010000"); a REPLACE patch is 5 bytes, so this is
// the 5-byte prefix, as every other SUB ESP,imm32 entry in the tree does.
// RE_SELFTEST_SKIP(0x00504ed0): unconditional CDaveArchive_OpenAndReadDirectory (CALL 0x004fd830 at 0x00505046) on the resolved .blk path (CALL 0x004d3f90 at 0x00505038), 16 SpriteSheet_Load3 (CALL 0x00502f80 at 0x00505056..0x0050516c), Load8BitMaskImageFromArchive (CALL 0x00500e80 at 0x00505187), CFileDialogScreen_PopulateDrives (CALL 0x00506950 at 0x005051bb: Win32 GetDriveTypeA + Mem_Alloc), a DD BltFast/software blit at 0x0050551d/0x0050553b and RefreshDirectoryFileList (CALL 0x005077d0 at 0x005055a5).
RE_REPLACE_SIG(0x00504ed0, CFileDialogScreen_Construct, "dialog", "81ec200100");

// ---------------------------------------------------------------------------
// 0x00505770  CFileDialogScreen_Destruct (thiscall ECX=self, plain RET)
// Ghidra decompile read this session; the reply matches it except for the ordering
// of the file/drive loops (the original relinks from the head each pass).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_Destruct(CFileDialogScreen *self) {
    // 0x00505777-0x0050579e: reload the head every pass (MOV EAX,[EDI+0xf4] after the
    // free), i.e. a plain head-removal walk. Node +0x30c is the next pointer.
    while (self->pFileList) {
        CFileNode *node = self->pFileList;
        self->pFileList = node->next;
        Mem_Free(node);                                   // 0x0050578e CALL 0x00523220
    }

    while (self->pDriveList) {                              // 0x00505795-0x005057ec
        CDriveNode *node = self->pDriveList;
        self->pDriveList = node->next;
        if (node->prev) node->prev->next = node->next;
        if (node->next) node->next->prev = node->prev;
        node->prev = 0;
        node->next = 0;
        FreePointerIfNonNull((void **)&node->str);          // 0x005057d6 LEA ECX,[ESI+8]
        FreePointerIfNonNull((void **)&node->label);        // 0x005057de LEA ECX,[ESI+0xc]
        Mem_Free(node);                                  // 0x005057e3 PUSH/ADD ESP,4
    }

    CDaveArchive_FreeAllLoadedChunks(g_daveArchive);        // 0x005057f6 MOV ECX,0x5bb2b8 CALL 0x004fe570

    if (self->ext) { Mem_Free(self->ext); self->ext = 0; }          // +0x4c: 0x00505800-0x00505810
    if (self->unk_54) { Mem_Free(self->unk_54); self->unk_54 = 0; } // +0x54: 0x00505813-0x00505823
    if (self->pTextEdit) {                                  // +0x104: 0x00505826-0x00505840
        CSingleLineTextEdit_Dtor(self->pTextEdit);           //   CALL 0x00405330
        Mem_Free(self->pTextEdit);
        self->pTextEdit = 0;
    }
    if (self->pDirtyRectTracker) {                          // +0x114: 0x00505846-0x00505860
        CDirtyRectTracker_Destruct(self->pDirtyRectTracker);  // CALL 0x004fec50
        Mem_Free(self->pDirtyRectTracker);
        self->pDirtyRectTracker = 0;
    }
    if (self->pMaskImage) { Mem_Free(self->pMaskImage); self->pMaskImage = 0; } // +0x80: 0x00505866

    if (self->pSurface_528) { COM_Release(self->pSurface_528); self->pSurface_528 = 0; } // +0x528: 0x0050587f CALL [vt+8]
    if (self->pSurface_52c) { COM_Release(self->pSurface_52c); self->pSurface_52c = 0; } // +0x52c: 0x00505895 CALL [vt+8]

    if ((g_GameMode_5ba2dc == 2 || g_GameMode_5ba2dc == 8) && g_pSoftwareCursorManager) {
        // 0x005058ab-0x005058cc: MOV AL,[0x5ba2dc] CMP 2/8, [0x00574be0] NULL test
        g_pSoftwareCursorManager->bSaveUnder1Valid      = 0;  // +0x94
        g_pSoftwareCursorManager->bSaveUnderBothBuffers = 1;  // +0x54
    }

    // A906b FIX APPLIED (asm 0x005058d3-0x00505989, 17 inline CSpriteSurface dtors
    // CALL 0x00502f30): the +0x4ec one runs FIRST (0x005058d3), then the 0x3c-stride
    // chain +0x49c,0x460,...,0x118 (0x005058de..0x00505989, reverse order). The old src
    // dtor'd sprite_4ec AFTER the chain - wrong destruction order.
    CSpriteSurface_Dtor(&self->sprite_4ec);                  // 0x005058d3
    for (int32_t off = 0x49c; off >= 0x118; off -= 0x3c)    // 16 dtors, reverse order
        CSpriteSurface_Dtor((CSpriteSurface *)((char *)self + off));
}                                                        // 0x00505991 RET 0
RE_REPLACE_SIG(0x00505770, CFileDialogScreen_Destruct, "dialog", "5356578bf9");

// ---------------------------------------------------------------------------
// 0x00506130  CFileDialogScreen_StepOpenTransition (thiscall ECX=self, plain RET)
// asm 0x00506130-0x0050624e read this session. The iris fields +0x5c..+0x78 are
// FLOATS (FLD/FSUB/FADD/FSTP dword ptr [ESI+0x60] etc.), and the four values that
// drive rect_84 are (int) truncations of +0x60/+0x68/+0x70/+0x78 (__ftol =
// CALL 0x005283d0), clamped against sprite_118.rcDest (+0x11c..+0x128).
// The blit in BOTH branches is backBuffer(0x005fe230)->Blt(&rect_84,
// sprite_118.surface, &sprite_118.rcSrc (+0x12c), 0x1000000, 0).
// ---------------------------------------------------------------------------
uint8_t __attribute__((thiscall)) CFileDialogScreen_StepOpenTransition(CFileDialogScreen *self) {
    // 0x00506136-0x005061a6: rect_84 = (int)iris corners clamped to the frame RECT.
    int left   = (int)self->iris_left;                     // 0x00506136 FLD [+0x60]
    self->rect_84.left = left;
    if (left < self->sprite_118.rcDest.left)               // 0x0050614a CMP / JGE
        self->rect_84.left = self->sprite_118.rcDest.left;
    int right  = (int)self->iris_right;                    // 0x00506152 [+0x68]
    self->rect_84.right = right;
    if (right > self->sprite_118.rcDest.right)             // 0x00506166 CMP / JLE
        self->rect_84.right = self->sprite_118.rcDest.right;
    int top    = (int)self->iris_top;                      // 0x00506170 [+0x70]
    self->rect_84.top = top;
    if (top < self->sprite_118.rcDest.top)                 // 0x00506184 CMP / JGE
        self->rect_84.top = self->sprite_118.rcDest.top;
    int bottom = (int)self->iris_bottom;                   // 0x0050618e [+0x78]
    self->rect_84.bottom = bottom;
    if (bottom > self->sprite_118.rcDest.bottom)           // 0x005061a2 CMP / JLE
        self->rect_84.bottom = self->sprite_118.rcDest.bottom;

    self->openTransitionStep++;                            // 0x005061ac-0x005061b2
    if (self->openTransitionStep >= 1) {                   // 0x005061b4 JL -> 0x00506203
        self->rect_84 = self->sprite_118.rcDest;           // 0x005061c9-0x005061d7
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->rect_84,
                   (IDirectDrawSurface2 *)self->sprite_118.surface,
                   &self->sprite_118.rcSrc, 0x1000000 /*DDBLT_WAIT*/, 0);
        self->state = 3;                                   // 0x005061f1 MOV byte [+0x40],3
        self->redrawCount = 0;                             // 0x005061f5
        return 1;                                          // 0x005061fc MOV AL,0x1
    }
    DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->rect_84,
               (IDirectDrawSurface2 *)self->sprite_118.surface,
               &self->sprite_118.rcSrc, 0x1000000, 0);
    self->iris_left   -= self->iris_dxLeft;                // 0x00506224 FLD [+0x60] FSUB [+0x5c]
    self->iris_right   = self->iris_dxRight + self->iris_right;  // 0x00506230 FADD
    self->iris_top    -= self->iris_dyTop;                 // 0x00506239/+0x0050623c
    self->iris_bottom  = self->iris_dyBottom + self->iris_bottom;  // 0x00506242/+0x00506245
    return 0;                                              // 0x0050622b XOR AL,AL
}
RE_REPLACE_SIG(0x00506130, CFileDialogScreen_StepOpenTransition, "dialog", "5355568bf1");

// ---------------------------------------------------------------------------
// 0x00505d00  CFileDialogScreen_InitTransitionAndFileList (thiscall ECX=self, plain RET)
// asm 0x00505d00-0x0050612d read this session (three slices: the cursor-hide block,
// the page-2 blit/fill block, the field + iris init, the cursor-show block).
// Deviations from the M046 reply, all fixed here:
//  * the IAT call at 0x00505d70/0x00506093 is timeGetTime [0x006007b0], not
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
//    GetTickCount (the reply wrote GetTickCount);
//  * the retry loop re-tests the SAME hr after Sleep(8) (ESI is not refreshed at
//    0x00505e51), so that second test can never break - kept as the asm has it;
//  * the edit-box focus test at 0x00505f2a has NO null guard on pTextEdit;
//  * +0x5c..+0x78 are float fields (FILD/FSUB/FADD/FSTP), initialised from
//    (screenWidth>>1, screenHeight>>1) and sprite_118.rcDest.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_InitTransitionAndFileList(CFileDialogScreen *self) {
    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager;   // 0x00505d07
    if (mgr && mgr->bCursorHidden != 1) {                     // 0x00505d17-0x00505d21
        mgr->bCursorHidden = 1;                               // 0x00505d27 (dword write)
        EnterCriticalSection(&mgr->csLock);                   // 0x00505d35 IAT [0x0060058c]
        int32_t pixelX = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedX);  // 0x00505d4f
        mgr->nLastPixelX = -1;                                // 0x00505d44 [+0x78]
        IDirectDrawSurface2 *primary = mgr->pPrimarySurface;  // +0x08 (0x00505d3e)
        int32_t pixelY = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedY);  // 0x00505d5e
        CCursorSprite *cur = mgr->pActiveCursor;              // +0x5c (0x00505d63)
        bool frameAdvanced = false;                           // XOR EBX,EBX (0x00505d6e)
        if (cur) {
            uint32_t now = imp_timeGetTime();                 // 0x00505d70 CALL [0x006007b0]
            while (cur->nNumFrames > 1 && cur->dwNextFrameTime <= now) {  // 0x00505d76-0x00505d89
                                                              // CMP/JC = unsigned <=
                uint32_t prevNext = cur->dwNextFrameTime;
                int32_t frame = cur->nCurrentFrame + 1;       // 0x00505d8b-0x00505d94
                cur->nCurrentFrame = frame;
                if (frame == cur->nNumFrames)
                    cur->nCurrentFrame = 0;                   // 0x00505d9c
                cur->dwNextFrameTime = cur->dwFrameDelayMs + prevNext;  // 0x00505da6-0x00505dae
                frameAdvanced = true;                         // MOV EBX,1
            }
        }
        if (frameAdvanced || mgr->nLastPixelX != pixelX || mgr->nLastPixelY != pixelY) {
                                                              // 0x00505dbd-0x00505dd5
            CSoftwareCursorManager_SaveUnderAndDraw(mgr, primary, 1, 1);  // 0x00505de2
            mgr->nLastPixelX = pixelX;                        // 0x00505def
            mgr->nLastPixelY = pixelY;                        // 0x00505df2
        }
        LeaveCriticalSection(&mgr->csLock);                   // 0x00505dfa IAT [0x00600618]
    }

    if (g_nDrawPage_5b7bd4 == 2) {                            // 0x00505e00
        bool skipFill = false;
        if (g_bSoftwareBlit_5b7fe4 == 0) {                     // 0x00505e0d TEST CL,CL / JNZ
            int32_t hr;
            int32_t tries = 0x10;                             // 0x00505e1f MOV EDI,0x10
            for (;;) {                                        // LAB_00505e24
                hr = (int32_t)DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230,
                                         g_pScreenRect_5b9e60,
                                         (IDirectDrawSurface2 *)g_pPrimarySurface_5fe22c,
                                         g_pScreenRect_5b9e60, 0x1000000 /*DDBLT_WAIT*/, 0);
                if (hr == 0) break;                           // 0x00505e49 TEST/JZ
                imp_Sleep(8);                                 // 0x00505e4f CALL [0x00600570]
                if (hr == 0) break;                           // 0x00505e51 re-tests the same hr
                --tries;                                      // 0x00505e55-0x00505e58
                if (tries <= 0) break;
            }
            skipFill = (g_bSoftwareBlit_5b7fe4 == 0 && hr == 0);  // 0x00505e5a-0x00505e6d
        }
        if (!skipFill) {                                      // LAB_00505e6f
            uint32_t color = (g_wPixelBpp_5bb3fc == 16)
                           ? (ConvertColor1555ToNative16Bit(0) & 0xffff)   // 0x00505e81 AND
                           : 1;                               // 0x00505e8e PUSH 1
            SoftwareFillSurfaceRect(g_pPrimarySurface_5fe22c, g_pScreenRect_5b9e60, color, 0);
            PresentBackBuffer(1);                             // 0x00505ea5 CALL 0x00425530
            color = (g_wPixelBpp_5bb3fc == 16)
                  ? (ConvertColor1555ToNative16Bit(0) & 0xffff) : 1;
            SoftwareFillSurfaceRect(g_pPrimarySurface_5fe22c, g_pScreenRect_5b9e60, color, 0);
        }
    }

    self->redrawCount      = 0;                               // 0x00505ed8 [+0x04]
    self->unk_10           = 0;                               // 0x00505edb [+0x10]
    self->scrollOffset     = 0;                               // 0x00505ede [+0x20]
    self->selectedIndex    = -1;                              // 0x00505ee4 [+0x24]
    self->hoveredIndex     = -1;                              // 0x00505ee7 [+0x28]
    self->lastHoveredIndex = -1;                              // 0x00505eea [+0x2c]

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50,             // 0x00505eed-0x00505f04
                                   (g_nScreenWidth_5b75e0 >= 640) ? 7 : 0x0d);
    // 0x00505f09-0x00505f30: IDIV by the CURRENT font record's signed space-y advance
    // (record = *(void **)(g_pFontManager_5b7e50 + 8), advance byte at +0x21d; font.cpp:1449 calls
    // the same byte rec+0x21d). No zero guard, as in CFontManager_GetMaxLineCount.
    int32_t lineAdvance =
        (int32_t)(int8_t)*(char *)(*(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d);
    self->visibleLines = (self->fileListRect.bottom - self->fileListRect.top) / lineAdvance;

    if (**(char **)((char *)self->pTextEdit + 0x18) == 0)     // 0x00505f2a-0x00505f39
        CSingleLineTextEdit_SetFocus(self->pTextEdit);        // 0x00505f3b CALL 0x00405380

    self->cursorBlink = 1;                                    // 0x00505f40 byte [+0x44]
    self->blinkTime = CRT_clock();                            // 0x00505f44 CALL 0x0052a020
    CFileDialogScreen_SyncSelectionWithEditBox(self);         // 0x00505f4e CALL 0x00507c60

    int32_t centerX = (int32_t)g_nScreenWidth_5b75e0 >> 1;            // 0x00505f53-0x00505f6d MOVSX/SAR
    int32_t centerY = (int32_t)g_nScreenHeight_5b7834 >> 1;           // 0x00505f5a/0x00505f7d
    int32_t rightOut  = self->sprite_118.rcDest.right  - centerX;   // 0x00505f61 EDX
    int32_t leftOut   = centerX - self->sprite_118.rcDest.left;     // 0x00505f73 EDI
    int32_t topOut    = centerY - self->sprite_118.rcDest.top;      // 0x00505f85 EBX
    int32_t bottomOut = self->sprite_118.rcDest.bottom - centerY;   // 0x00505f8b ESI
    // x87 replay of 0x00505f8d-0x00506023: six FILD 80-bit values (leftOut, rightOut,
    // topOut, bottomOut, centerX, centerY) with FST/FSTP/FLD round-trips through
    // [ESP+0x10]/[ESP+0x20]. The four dx/dy fields get one float rounding each:
    // M140i-4 session 493 x87-ok 0x00505d00: x87expr 0x00505d00 shows every stored
    // value traces to an FILD (int(slot), e.g. 505fb7/505fcf/505fdf) or a +-product of
    // such copies (506017/506023) - all exact in float32 for the 0..65535 screen range,
    // so the 6 "round trips" the checker counts round nothing; the C rounds each field
    // once and re-reads it from self->, mirroring the FLD-back (exact either way).
    // dxLeft FST slot + FSTP [+0x5c] @0x00505fbb; dxRight FSTP slot @0x00505fcf ->
    // MOV EAX @0x00505fd3 -> MOV [+0x64] @0x0050601a; dyTop FSTP slot @0x00505fe9 ->
    // MOV ECX @0x00505ff9 -> [+0x6c]; dyBottom FSTP slot @0x00505ffd -> FLD -> [+0x74].
    // iris_left/top subtract the float dx/dy from the RAW 80-bit center (FSUB
    // [ESP+0x20] @0x00505ff3, FSUB [ESP+0x10] @0x00505fed); iris_right/bottom add the
    // FLOAT-rounded center copies (FST/FSTP [ESP+0x10] @0x00505fc5, @0x00505fdf).
    volatile float fCenterX = (float)(long double)centerX;   // 0x00505fc5 FST [ESP+0x10]
    volatile float fCenterY = (float)(long double)centerY;   // 0x00505fdf FST [ESP+0x10]
    self->iris_dxLeft   = (float)(long double)leftOut;        // 0x00505fbb FSTP [+0x5c]
    self->openTransitionStep = 0;                             // 0x00505fbe
    self->iris_dxRight  = (float)(long double)rightOut;       // 0x00505fcf / 0x0050601a [+0x64]
    self->iris_dyTop    = (float)(long double)topOut;         // 0x00505fe9 / 0x0050601d [+0x6c]
    self->iris_dyBottom = (float)(long double)bottomOut;      // 0x00505ffd / 0x00506012 [+0x74]
    // M142b (--exact-fp): same GCC store-forward trap as 0x004f9580 (screens.cpp): the
    // (float)(long double)int assignments above FST the field, but re-reading self->
    // forwards the UNROUNDED FILD value on the FPU stack (no FLD), while 1998 reloads the
    // rounded float (FSUB/FLD of the [ESP+slot]/[+0x5c..] value at 0x00505ff3/0x00505fed
    // and the raw dword MOVs at 0x00506012-0x00506023). volatile copies force the reload
    // (1-ULP at [self+0x60..0x78] for |out| > 2^24 under random bss screen dims).
    volatile float dLeft = self->iris_dxLeft;    // FLD operand of 0x00505ff3 FSUB [ESP+0x20]
    volatile float dRight = self->iris_dxRight;  // 0x00506017 FADD (via the [+0x64] copy)
    volatile float dTop = self->iris_dyTop;      // 0x00505fed FSUB [ESP+0x10] chain
    volatile float dBottom = self->iris_dyBottom; // 0x00506023 FADD
    self->iris_left     = (float)((long double)centerX - (long double)dLeft);     // 0x00505ff3 / 0x0050600d [+0x60]
    self->iris_right    = (float)((long double)fCenterX + (long double)dRight);   // 0x00505fd9 / 0x00506017 [+0x68]
    self->iris_top      = (float)((long double)centerY - (long double)dTop);      // 0x00505fed / 0x00506020 [+0x70]
    self->iris_bottom   = (float)((long double)fCenterY + (long double)dBottom);  // 0x00506003 / 0x00506023 [+0x78]

    mgr = g_pSoftwareCursorManager;                           // 0x00506026
    if (mgr && mgr->bCursorHidden != 0) {                     // 0x00506034-0x00506039
        mgr->bCursorHidden = 0;                               // 0x00506045 MOV [EDI+0x58],0
        EnterCriticalSection(&mgr->csLock);                   // 0x0050604c PUSH LEA [EDI+0x140];
                                                              // 0x00506051 CALL [0x0060058c]
        int32_t shift = mgr->nCoordShift;                     // 1126 #51: 0x00506057 MOV
                                                              // ECX,[EDI+0x4c] - the load comes
                                                              // AFTER the clear and AFTER
                                                              // EnterCriticalSection (the lock
                                                              // guards the field); the old
                                                              // "read before the clear below"
                                                              // comment was wrong
        IDirectDrawSurface2 *primary = mgr->pPrimarySurface;  // 0x0050605a
        int32_t pixelX = mgr->nFixedX;                        // 0x0050605d [+0x70]
        mgr->nLastPixelX = -1;                                // 0x00506060
        // FixedToPixel inlined by the compiler for X (0x00506067-0x00506077): the shift
        // count is masked to 5 bits by SHL/SAR, sign first.
        if (shift < 0)      pixelX <<= (-shift & 0x1f);
        else if (shift > 0) pixelX >>= (shift & 0x1f);
        int32_t pixelY = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedY);  // 0x00506081
        CCursorSprite *cur = mgr->pActiveCursor;              // 0x00506086
        bool frameAdvanced = false;
        if (cur) {
            uint32_t now = imp_timeGetTime();                 // 0x00506093
            while (cur->nNumFrames > 1 && cur->dwNextFrameTime <= now) {  // 0x00506099-0x005060ac
                uint32_t prevNext = cur->dwNextFrameTime;
                int32_t frame = cur->nCurrentFrame + 1;
                cur->nCurrentFrame = frame;
                if (frame == cur->nNumFrames)
                    cur->nCurrentFrame = 0;                   // 0x005060bf
                cur->dwNextFrameTime = cur->dwFrameDelayMs + prevNext;
                frameAdvanced = true;
            }
        }
        if (frameAdvanced || mgr->nLastPixelX != pixelX || mgr->nLastPixelY != pixelY) {
                                                              // 0x005060e0-0x005060f2
            CSoftwareCursorManager_SaveUnderAndDraw(mgr, primary, 1, 1);  // 0x005060ff
            mgr->nLastPixelX = pixelX;                        // 0x00506108
            mgr->nLastPixelY = pixelY;                        // 0x0050610b
        }
        LeaveCriticalSection(&mgr->csLock);                   // 0x00506113
    }
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);         // 0x00506119-0x00506121
}
// RE_SELFTEST_SKIP(0x00505d00): unconditional CFontManager_SelectAndLoadFont (CALL 0x004ff140 at 0x00505f04) plus IDIV through the live font record [[mgr]+8]+0x21d (0x00505f1d-0x00505f28), CRT_clock written into compared self+0x34 (CALL 0x0052a020 at 0x00505f44 - nondeterministic), and while g_pSoftwareCursorManager != 0 Win32 IAT calls (EnterCriticalSection [0x0060058c] at 0x00505d35, timeGetTime [0x006007b0] at 0x00505d70, LeaveCriticalSection [0x00600618] at 0x00505dfa) plus DD Blt/fill (0x00505e44, 0x00505e9b) when g_nDrawPage_5b7bd4 == 2.
RE_REPLACE_SIG(0x00505d00, CFileDialogScreen_InitTransitionAndFileList, "dialog", "83ec185355");

// ---------------------------------------------------------------------------
// 0x00506250  CFileDialogScreen_RenderBackgroundAndList (thiscall ECX=self, plain RET)
// asm 0x00506250-0x005063b9 read this session. Notes:
//  * the software-mode pre-fill target is (cursorGallery[+0x24 or +0x20] as a base
//    pointer) + ((blitPage+1)<<4) - a RECT inside the gallery's per-page table
//    (0x00506287-0x005062bb);
//  * the dropdown overlay: DirectDraw mode uses backBuffer->BltFast(pt_b4.x, pt_b4.y,
//    pSurface_52c, &rect_a4, 0x10); software mode fills the RECT at &pt_b4 (+0xb4..
//    +0xc0, i.e. the same rect the popup drew into) and resets redrawCount;
//  * unk_10 counts down and releases pSurface_52c when it reaches 0 (0x00506362);
//  * the frame gate is redrawCount < (uint8_t)g_nDrawPage (0x00506385-0x00506392,
//    XOR EDX,EDX + MOV DL,byte -> zero-extended).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_RenderBackgroundAndList(CFileDialogScreen *self) {
    if (g_bSoftwareBlit_5b7fe4 != 0) {                         // 0x00506258 TEST AL,AL / JZ
        int32_t galleryBase = (g_nDrawPage_5b7bd4 == 2)
                            ? *(int32_t *)((char *)g_pCursorGallery_5b78dc + 0x24)   // 0x00506271
                            : *(int32_t *)((char *)g_pCursorGallery_5b78dc + 0x20);  // 0x00506280
        if (galleryBase != 0) {                               // 0x00506274/0x00506283 TEST/JZ
            RECT *pageRect = (RECT *)((char *)(uintptr_t)galleryBase
                                      + (((int32_t)g_nBlitPage_5bc4d4 + 1) << 4)); // 0x00506291-0x00506297
            uint32_t color = (g_wPixelBpp_5bb3fc == 16)
                           ? (ConvertColor1555ToNative16Bit(0) & 0xffff) : 1;
            SoftwareFillSurfaceRect(g_pBackBuffer_5fe230, pageRect, color, 0);
            self->redrawCount = 0;                            // 0x005062c0
        }
    }

    CDirtyRectTracker_RestoreDirtyRectsFromSurface(           // 0x005062c7-0x005062e1
        self->pDirtyRectTracker, self->sprite_118.surface, g_nBlitPage_5bc4d4);

    if (self->unk_10 != 0 && self->pSurface_52c != 0) {       // 0x005062e6-0x005062f9
        if (g_bSoftwareBlit_5b7fe4 != 0) {                     // 0x00506305 JZ -> 0x0050633f
            uint32_t color = (g_wPixelBpp_5bb3fc == 16)
                           ? (ConvertColor1555ToNative16Bit(0) & 0xffff) : 1;
            SoftwareFillSurfaceRect(g_pBackBuffer_5fe230, (RECT *)&self->pt_b4, color, 0);
            self->redrawCount = 0;                            // 0x00506336
        } else {
            DDSurf_BltFast((IDirectDrawSurface2 *)g_pBackBuffer_5fe230,
                           (DWORD)self->pt_b4.x, (DWORD)self->pt_b4.y,   // +0xb4 / +0xb8
                           (IDirectDrawSurface2 *)self->pSurface_52c,
                           &self->rect_a4, 0x10 /*DDBLTFAST_WAIT*/);
        }
        if (--self->unk_10 == 0) {                            // 0x00506362-0x00506369
            if (self->pSurface_52c != 0) {                    // 0x0050636b-0x00506373
                COM_Release(self->pSurface_52c);              // 0x00506378 CALL [ECX+8]
                self->pSurface_52c = 0;                       // 0x0050637b
            }
        }
    }

    if (self->redrawCount < (int32_t)(uint32_t)g_nDrawPage_5b7bd4) {  // 0x00506385-0x00506392
        CSpriteSurface_BlitTransparentTo(&self->sprite_118, g_pBackBuffer_5fe230); // 0x0050639c
        CFileDialogScreen_RenderFileListItems(self, g_pBackBuffer_5fe230);         // 0x005063aa
    }
    self->redrawCount++;                                      // 0x005063af-0x005063b4
}
RE_REPLACE_SIG(0x00506250, CFileDialogScreen_RenderBackgroundAndList, "dialog", "a0e47f5b00");

// ---------------------------------------------------------------------------
// 0x005063c0  CFileDialogScreen_HitTestMaskAtCursor (thiscall ECX=self, plain RET)
// asm 0x005063c0-0x0050641c read this session: prevHitCode(+0x7d) = currentHitCode,
// then the mouse (0x005b7874/0x005b7878) is tested against maskRect (+0x94..+0xa0);
// inside, currentHitCode = pMaskImage(+0x80) byte [0x10 + (y-top)*width + (x-left)],
// outside, currentHitCode = 0.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_HitTestMaskAtCursor(CFileDialogScreen *self) {
    self->prevHitCode = self->currentHitCode;                 // 0x005063c0 / 0x005063cb
    int32_t mouseX = g_CursorX_5b7874;                         // 0x005063ce [0x005b7874]
    int32_t mouseY = g_CursorY_5b7878;                         // 0x005063e9 [0x005b7878]
    const int strict = Config_Strict1998();
    // 140l: maskRect = {ox, oy, ox+w, oy+h}; original JG reads 1 row/col OOB when mouse==right/bottom.
    if (mouseX < self->maskRect.left                          // 0x005063d5 JL
        || (strict ? (mouseX > self->maskRect.right) : (mouseX >= self->maskRect.right))   // 0x005063df JG
        || mouseY < self->maskRect.top                        // 0x005063f0 JL
        || (strict ? (mouseY > self->maskRect.bottom) : (mouseY >= self->maskRect.bottom))) { // 0x005063f8 JG
        self->currentHitCode = 0;                             // 0x00506417
        return;
    }
    int32_t idx = (mouseY - self->maskRect.top) * (self->maskRect.right - self->maskRect.left);
    idx += (int32_t)(uintptr_t)self->pMaskImage + mouseX - self->maskRect.left;  // 0x00506401-0x00506409
    self->currentHitCode = *(uint8_t *)(idx + 0x10);          // 0x0050640b MOV DL,[EAX+0x10]
}
RE_REPLACE_SIG(0x005063c0, CFileDialogScreen_HitTestMaskAtCursor, "dialog", "8a417c5356");

// ---------------------------------------------------------------------------
// 0x00506420  CFileDialogScreen_ProcessMainDialogInput
// (thiscall ECX=self, RET 8: EDX/stack = out tooltip char**, out status id int*)
// asm 0x00506420-0x0050691c + Ghidra read this session. Notes:
//  * FM_GetLeftPress (0x004e1760) is called SEPARATELY in every branch - seven sites
//    (0x0050645b, 0x0050656c, 0x00506611, 0x0050665c, 0x00506711, 0x0050676f, 0x005067c0),
//    the result is never cached; FM_IsLeftDown (0x004e1730) at 0x00506469/0x005065bf;
//  * key gates are the asm form (!k1 || k2) && k3 (0x00506481-0x005064a4 and the
//    matching block at 0x005064b4): the 0x5ee5cd trio confirms, the 0x5ee5db trio
//    cancels (state = 8). The comment at the top of this file calls those trios
//    "Esc"/"Enter" the other way round; the addresses are what the asm shows;
//  * the switch is on the BYTE currentHitCode with a jump table at 0x0050692c
//    (hit > 8 falls through to the tail);
//  * the hover-sprite blit rect uses the sprite's +0x24/+0x28 sizes (NOT +0x2c/+0x30)
//    offset from sprite_118's +0x144/+0x148 (0x00506862-0x0050688c).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_ProcessMainDialogInput(
        CFileDialogScreen *self, const char **pOutTooltip, int32_t *pOutStatusId) {
    g_bCursorStyleTouched_5bb404 = 0;                         // 0x00506433
    self->pActiveHoverSprite = 0;                             // 0x0050643f [+0x4d8]
    self->pScrollUpSprite   = &self->sprite_460;              // 0x00506445 [+0x4dc]
    self->pScrollDownSprite = &self->sprite_460;              // 0x0050644b [+0x4e0]
    self->hoveredIndex = -1;                                  // 0x00506451 [+0x28]
    self->scrollHeld = 0;                                     // 0x00506458 byte [+0x43]

    if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0  // 0x0050643a MOV ECX,0x5b9cdc -> CALL 0x0050645b
        && FM_IsLeftDown() == 0) {                            // 0x00506469
        self->mouseHeld_58 = 0;                               // 0x00506472 byte [+0x58]
    }
    *pOutTooltip = 0;                                         // 0x0050647d
    *pOutStatusId = 0;                                        // 0x0050647f

    if ((!g_byte_5ee5cd || g_byte_5ee4c5) && g_byte_5ee1ad) { // 0x00506481-0x005064a4
        CFileDialogScreen_SyncSelectionWithEditBox(self);      // 0x005064a8
        CFileDialogScreen_OnConfirmLoadOrSave(self);           // 0x005064af
    }
    if ((!g_KeyFlag_5ee5db || g_KeyFlag_5ee4d3) && g_KeyFlag_5ee1bb) { // 0x005064b4-0x005064d9
        self->state = 8;                                      // 0x005064d9 byte [+0x40],8
    }

    if (g_keyUp_5ee0c6 && self->scrollOffset > 0) {           // 0x005064dd-0x005064f0
        self->redrawCount = 0;
        self->scrollOffset--;
    }
    if (g_keyPageUp_5ee0c1) {                                 // 0x005064f3-0x00506512
        self->scrollOffset += 1 - self->visibleLines;         // MOV ECX,1 / SUB ECX,EDX
        if (self->scrollOffset < 0) self->scrollOffset = 0;   // 0x0050650d JNS
        self->redrawCount = 0;
    }
    if (g_keyDown_5ee0c8) {                                   // 0x00506515-0x00506534
        if (self->numFiles > self->visibleLines               // 0x00506525 JLE skip
            && self->visibleLines + self->scrollOffset < self->numFiles) { // 0x0050652e JGE skip
            self->redrawCount = 0;
            self->scrollOffset++;
        }
    }
    if (g_keyPageDown_5ee0c2) {                               // 0x00506537-0x00506561
        if (self->numFiles > self->visibleLines) {            // 0x00506547 JLE skip
            self->scrollOffset += self->visibleLines - 1;     // 0x0050654c LEA EDX,[ECX-1]
            if (self->scrollOffset + self->visibleLines >= self->numFiles)
                self->scrollOffset = self->numFiles - self->visibleLines;  // 0x0050655a JL
            self->redrawCount = 0;
        }
    }

    if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x00506567 MOV ECX,0x5b9cdc -> CALL 0x0050656c
        self->clickTime = CRT_clock();              // CALL 0x0052a020 at the head of the
                                                    // 0x0050656c branch (Ghidra), -> [+0x30]
        // A906d FIX APPLIED: 0x0050657d MOV EAX,[EBP+0x104] = pTextEdit, 0x00506583
        // CMP byte ptr [EAX+0x20],BL - a DIRECT byte test at +0x20, no *(uint32_t*) deref.
        if (*((char *)self->pTextEdit + 0x20) != 0) {
            SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
            CSingleLineTextEdit_KillFocus(self->pTextEdit);         // 0x005065aa CALL 0x004053e0
            CFileDialogScreen_SyncSelectionWithEditBox(self);       // 0x005065b1
        }
        self->mouseHeld_58 = 1;                                    // 0x005065b6
    }
    if (FM_IsLeftDown() != 0 && self->mouseHeld_58 != 0             // 0x005065bf
        && CRT_clock() - self->clickTime > 500) {                   // 0x005065d5 JLE
        self->scrollHeld = 1;                                      // 0x005065dc
    }

    if (self->pSurface_528 != 0) {                                 // 0x005065e0
        CFileDialogScreen_ProcessDriveDropdownInput(self);         // 0x005065ea
        goto tail;                                                 // 0x005065ef JMP 0x005068ef
    }

    switch (self->currentHitCode) {                                // 0x005065f6 jump table
    case 3:   // "Select Drive"
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x0050660c MOV ECX,0x5b9cdc -> CALL 0x00506611
            SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
            CFileDialogScreen_OpenDriveDropdownPopup(self);            // 0x00506bd0
        }
        self->pActiveHoverSprite = &self->sprite_1cc;                  // 0x00506... [+0x1cc]
        *pOutTooltip = (const char *)0x0056e7fc;                       // "Select Drive"
        break;
    case 4:   // "Up one directory"
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x00506657 MOV ECX,0x5b9cdc -> CALL 0x0050665c
            // A906d FIX APPLIED: asm strlen is OR ECX,-1 / REPNE SCASB / NOT / DEC
            // (0x00506668-0x00506673), then 0x00506674 CMP CL,0x3 and 0x00506679
            // MOVSX ESI,CL: the length is truncated to the low BYTE and sign-extended
            // before use (a path >= 128 chars would index path[len-1] negatively -
            // the original does exactly that, reproduced here).
            int32_t len = (int32_t)(int8_t)strlen(self->path);
            if (len != 3) {                                            // "X:\" = a root
                self->path[len - 1] = '\0';
                char *slash = CRT_strrchr(self->path, 0x5c);           // CALL 0x0052a260
                if (slash != 0) {
                    slash[1] = '\0';
                    CFileDialogScreen_RefreshDirectoryFileList(self);  // 0x005077d0
                    SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
                    CFileDialogScreen_SyncSelectionWithEditBox(self);
                    goto up_tail;
                }
                self->path[len - 1] = '\\';                            // put the root bar back
            }
            SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x01 : 0x9d);
        }
up_tail:
        self->pActiveHoverSprite = &self->sprite_280;                  // [+0x280]
        *pOutTooltip = (const char *)0x0056e7e8;                       // "Up one directory"
        break;
    case 5:   // the file list and its scroll bar
        CFileDialogScreen_ProcessFileListAndScrollInput(self);         // 0x00507880
        break;
    case 6:   // "File Name" (the edit box)
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x0050670c MOV ECX,0x5b9cdc -> CALL 0x00506711
            SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
            CSingleLineTextEdit_SetFocus(self->pTextEdit);             // 0x00405380
            self->cursorBlink = 1;                                     // byte [+0x44]
        }
        // A906d FIX APPLIED: same direct byte test (0x00506745 MOV EAX,[EBP+0x104],
        // 0x0050674b CMP byte ptr [EAX+0x20],BL).
        if (*((char *)self->pTextEdit + 0x20) == 0)
            self->pActiveHoverSprite = &self->sprite_244;              // [+0x244]
        *pOutTooltip = (const char *)0x0056e7dc;                       // "File Name"
        break;
    case 7:   // Load / Save button
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0)    // 0x0050676a MOV ECX,0x5b9cdc -> CALL 0x0050676f
            CFileDialogScreen_OnConfirmLoadOrSave(self);               // 0x00507d40
        if (self->mode == 0) {
            *pOutTooltip = (const char *)0x0056e7cc;                   // "Load"
        } else if (self->mode == 1) {
            *pOutTooltip = (const char *)0x0056e7d4;                   // "Save"
        }
        self->pActiveHoverSprite = self->unk_4e8;                      // on every path
        break;
    case 8:   // Cancel
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x005067c0 MOV ECX,0x5b9cdc
            SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
            self->state = 8;
            if (self->kind == 0x0b) {                       // 0x0050680e CMP,0xb
                char *obj = g_pObj_5b7cec;                  // 0x005b7cec
                int32_t slot = (int32_t)(int8_t)*(char *)(obj + 0x1d1);
                *(int32_t *)(obj + 0x10c + slot * 4) = 0;   // 0x0050681a
                uint32_t *src = (uint32_t *)(obj + slot * 0x314 + 0xff8);
                uint32_t *dst = (uint32_t *)(obj + slot * 0x314 + 0x3a8);
                for (int32_t n = 0xc5; n != 0; --n) *dst++ = *src++;  // 0x0050682f REP MOVSD
            }
        }
        self->pActiveHoverSprite = &self->sprite_190;                  // 0x00506835 [+0x190]
        *pOutTooltip = (const char *)0x0056e7c4;                       // "Cancel"
        break;
    default:
        break;
    }

    *pOutStatusId = (int32_t)self->currentHitCode + 10000;             // 0x00506847-0x00506856
    if (self->pActiveHoverSprite != 0) {                               // 0x00506858-0x00506860
        CSpriteSurface *h = self->pActiveHoverSprite;
        int32_t x = h->rcDest.left - self->sprite_118.offsetX;         // +0x144
        int32_t y = h->rcDest.top  - self->sprite_118.offsetY;         // +0x148
        RECT rc = { x, y, h->width + x, h->height + y };               // +0x24 / +0x28
        CSpriteSurface_BlitTransparentTo(h, g_pBackBuffer_5fe230);      // 0x00506898
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);              // 0x005068a5
        if (g_bSoftwareBlit_5b7fe4 == 0) {                              // 0x005068aa
            CDirtyRectTracker_AddDirtyRect(self->pDirtyRectTracker, &h->rcDest,
                                           g_nBlitPage_5bc4d4, &rc);   // 0x005068ce
        }
    }
    if (self->currentHitCode != 7 && self->unk_4e4 != 0)               // 0x005068d3-0x005068e1
        CSpriteSurface_BlitTransparentTo(self->unk_4e4, g_pBackBuffer_5fe230); // 0x005068ea

tail:
    if (self->hoveredIndex != self->lastHoveredIndex)                 // 0x005068ef-0x005068f9
        self->redrawCount = 0;
    self->lastHoveredIndex = self->hoveredIndex;                      // 0x005068fc
    if (g_bCursorStyleTouched_5bb404 == 0)                            // 0x005068ff
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);             // 0x0050690f
}
RE_REPLACE_SIG(0x00506420, CFileDialogScreen_ProcessMainDialogInput, "dialog", "83ec105355");

// ---------------------------------------------------------------------------
// 0x00506950  CFileDialogScreen_PopulateDrives (thiscall ECX=self, plain RET)
// asm 0x00506950-0x005069ff read this session + Ghidra for the rest. The drive-path
// template is the string at 0x0056e850 ("A:\", verified by read_memory in session 94)
// copied into an 8-byte stack buffer by an inlined strlen(len+1)+MOVSD/MOVSB, then
// its first character is bumped once per iteration (26 iterations, 0x00506b7a exit on
// index > 0x19). GetDriveTypeA is the IAT call at [0x0060055c]; nodes are
// Mem_Alloc(0x14) (0x005069c6) and the strings are inlined strdup equivalents
// (strlen+1 bytes, 0x005069fe/0x00506a04). Labels verified by read_memory in session 94:
// 2 "Disk Drive" 0x0056e844, 3 "Local Drive" 0x0056e838, 4 "Remote Drive" 0x0056e828,
// 5 "CD ROM Drive" 0x0056e818, 6 "RAM Drive" 0x0056e80c.
// The alloc failure is NOT handled: 0x005069d2 JZ skips the linking, but the label
// store at 0x00506a6d+ writes through the NULL node anyway.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_PopulateDrives(CFileDialogScreen *self) {
    CDriveNode *tail = 0;                                   // XOR EBP,EBP (0x00506959)
    char drivePath[8];                                      // [ESP+0x20]
    strcpy(drivePath, kStrDriveA_56e850);            // "A:\" (0x0050696b-0x0050698d)
    self->pDriveList   = 0;                                 // 0x00506965 [+0x108]
    self->numDrives    = 0;                                 // 0x0050698f [+0x08]
    self->pCurrentDrive = 0;                                // 0x00506998 [+0x10c]
    int32_t currentDrive = CRT_getdrive() - 1;              // 0x00506992 CALL 0x0052a290, DEC

    for (int32_t i = 0; i <= 25; ++i) {                     // 26 passes (0x00506b7a)
        uint32_t type = GetDriveTypeA(drivePath);           // 0x005069ab CALL [0x0060055c]
        if (type != 0 && type != 1) {                       // 0x005069b5/0x005069bb
            CDriveNode *node = (CDriveNode *)Mem_Alloc(0x14);  // 0x005069c6
            if (node != 0) {                                // 0x005069d2 JZ -> 0x00506a39
                node->next = 0;                             // 0x005069d8 [+0x04]
                node->prev = tail;                          // 0x005069e1 [+0x00]
                if (tail) tail->next = node;                // 0x005069e5
                if (node->next) node->next->prev = node;    // 0x005069e8-0x005069ef: dead,
                                                            // +0x04 was just cleared
                node->str = (char *)Mem_Alloc(strlen(drivePath) + 1);  // 0x005069fe
                strcpy(node->str, drivePath);               // 0x00506a04-0x00506a38 (inlined)
                node->label = 0;                            // [+0x0c] = 0 (Ghidra)
                node->driveType = type;                     // [+0x10] (Ghidra)
            }
            if (self->pDriveList == 0) self->pDriveList = node;   // 0x00506a39
            const char *label;
            switch (type) {
            case 2:  label = kStrDiskDrive_56e844; break;     // "Disk Drive"
            case 3:  label = kStrLocalDrive_56e838; break;     // "Local Drive"
            case 4:  label = kStrRemoteDrive_56e828; break;     // "Remote Drive"
            case 5:  label = kStrCdRomDrive_56e818; break;     // "CD ROM Drive"
            case 6:  label = kStrRamDrive_56e80c; break;     // "RAM Drive"
            default: label = kStrSpace_541314; break;     // default label (text
                                                            // not read this session)
            }
            node->label = (char *)Mem_Alloc(strlen(label) + 1);
            strcpy(node->label, label);
            if (i == currentDrive) self->pCurrentDrive = node;
            self->numDrives++;
            tail = node;
        }
        drivePath[0]++;                                     // "A:\" -> "B:\" ... (Ghidra)
    }
    if (self->pCurrentDrive == 0) self->pCurrentDrive = self->pDriveList;   // 0x00506b7a
}
// RE_SELFTEST_SKIP(0x00506950): the loop unconditionally calls CRT_getdrive (CALL 0x0052a290 at 0x00506992), Win32 GetDriveTypeA via IAT [0x0060055c] (0x005069ab) and Mem_Alloc (CALL 0x00523420 at 0x005069c6/0x005069ff); the fresh heap nodes land in self+0x08/+0x108/+0x10c, so no differential comparison is possible.
RE_REPLACE_SIG(0x00506950, CFileDialogScreen_PopulateDrives, "dialog", "83ec185355");

// ---------------------------------------------------------------------------
// 0x00506bd0  CFileDialogScreen_OpenDriveDropdownPopup (thiscall ECX=self, plain RET)
// Ghidra decompile read this session; the RECTs of the software-mode border blits and
// the QuickSurfaceCreate(w,h) argument pair were taken from the asm in session 94
// (the reply passed POINTs here and invented {0,0,w,h} src rects). Sizes/offsets used:
// sprite_3e8.height +0x410, sprite_424.height +0x44c, sprite_370.width +0x394,
// sprite_3ac.width +0x3d0, sprite_208.rcDest.left +0x20c and .bottom +0x218 (the two
// reads at 0x00506c8a/0x00506c90).
// The DDBLTFX only gets dwSize (+0x00 = 100) and dwFillColor (+0x50 = 2) written; the
// rest stays uninitialised, as in the original.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_OpenDriveDropdownPopup(CFileDialogScreen *self) {
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7);
    char *fontRec = *(char **)((char *)g_pFontManager_5b7e50 + 8);   // current font record
    self->fontHeight = (int32_t)(int8_t)fontRec[0x21d];      // [+0x0c] space-y advance
    int32_t popupHeight = self->numDrives * self->fontHeight + 0x14;

    CDriveNode *node = self->pDriveList;                    // no null guards in these loops
    int32_t widest = 0;
    int32_t n = 0;
    if (self->numDrives > 0) {
        do {
            int32_t w = CFontManager_GetStringWidth(g_pFontManager_5b7e50, node->label)
                      + CFontManager_GetStringWidth(g_pFontManager_5b7e50, node->str)
                      + (int32_t)(int8_t)fontRec[0x21c];     // tracking
            if (widest < w) widest = w;
            node = node->next;
            ++n;
        } while (n < self->numDrives);
    }
    int32_t popupWidth = widest + 0x14;

    self->rect_a4.left   = 0;                               // [+0xa4..+0xb0]
    self->rect_a4.top    = 0;
    self->rect_a4.right  = popupWidth;
    self->rect_a4.bottom = popupHeight;
    self->pt_b4.x = self->sprite_208.rcDest.left;           // [+0xb4] <- +0x20c (0x00506c90)
    self->pt_b4.y = self->sprite_208.rcDest.bottom;         // [+0xb8] <- +0x218 (0x00506c8a)
    self->dropdownRight  = self->sprite_208.rcDest.left   + popupWidth;   // [+0xbc]
    self->dropdownBottom = self->sprite_208.rcDest.bottom + popupHeight;  // [+0xc0]
    if ((int32_t)g_nScreenHeight_5b7834 < self->dropdownBottom) {   // push the popup up
        self->pt_b4.y        = (int32_t)g_nScreenHeight_5b7834 - popupHeight;
        self->dropdownBottom = (int32_t)g_nScreenHeight_5b7834;
    }

    if (self->pSurface_52c) { COM_Release(self->pSurface_52c); self->pSurface_52c = 0; }
    if (self->pSurface_528) { COM_Release(self->pSurface_528); self->pSurface_528 = 0; }
    self->pSurface_52c = QuickSurfaceCreate(popupWidth, popupHeight);  // session 94 asm:
    self->pSurface_528 = QuickSurfaceCreate(popupWidth, popupHeight);  // ECX=w, EDX=h

    if (g_bSoftwareBlit_5b7fe4 == 0) {          // save the screen area under the popup
        DDSurf_BltFast((IDirectDrawSurface2 *)self->pSurface_52c, 0, 0,
                       (IDirectDrawSurface2 *)g_pBackBuffer_5fe230,
                       (RECT *)&self->pt_b4, 0x10 /*DDBLTFAST_WAIT*/);
    }

    DDBLTFX_Min fx;                            // the struct starts at [ESP+0x38]: dwSize
    fx.dwSize = sizeof(fx);                    // 0x64 at 0x00506d63, dwFillColor 2 at
    fx.dwFillColor = 2;                        // [ESP+0x88] (offset +0x50) at 0x00506d6d
    if (g_bSoftwareBlit_5b7fe4 == 0) {
        DDSurf_Blt((IDirectDrawSurface2 *)self->pSurface_528, &self->rect_a4, 0, 0,
                   0x1000400 /*DDBLT_COLORFILL|DDBLT_WAIT*/, &fx);
    } else {
        SoftwareFillSurfaceRect(self->pSurface_528, &self->rect_a4, 2, 0);
    }

    int32_t topH   = self->sprite_3e8.height;               // +0x410
    int32_t botH   = self->sprite_424.height;               // +0x44c
    int32_t leftW  = self->sprite_370.width;                // +0x394
    int32_t rightW = self->sprite_3ac.width;                // +0x3d0
    int32_t sideH  = popupHeight - botH - topH;

    RECT srcTop = { 0, 0, popupWidth, topH };               // the four border strips
    if (g_bSoftwareBlit_5b7fe4 == 0) {
        DDSurf_BltFast((IDirectDrawSurface2 *)self->pSurface_528, 0, 0,
                       (IDirectDrawSurface2 *)self->sprite_3e8.surface, &srcTop, 0x10);
    } else {
        // Review 1126 CHECK 0x00506bd0 (site 0x00506df6): 00506dcf `MOV ECX,[ESI+0x3e8]`
        // = sprite surface is the SOURCE register arg (0x00502220 fastcall ECX=src,
        // EDX=srcRect); the last push 00506de5 `PUSH EAX` with EAX=[ESI+0x528] is the
        // DESTINATION stack arg 1. Twin wrapper 0050356f-72 same shape (dst = stack
        // arg 1). The old call had (dst,src) swapped - blit direction reversed.
        Surface_SoftwareBlit(self->sprite_3e8.surface, &srcTop, self->pSurface_528, &srcTop, 0);
    }
    RECT srcBot = { 0, 0, popupWidth, botH };
    if (g_bSoftwareBlit_5b7fe4 == 0) {
        DDSurf_BltFast((IDirectDrawSurface2 *)self->pSurface_528, 0,
                       (DWORD)(popupHeight - botH),
                       (IDirectDrawSurface2 *)self->sprite_424.surface, &srcBot, 0x10);
    } else {
        // Site 0x00506e58: 00506e40 `MOV ECX,[ESI+0x424]` = sprite surface (SRC reg
        // arg), 00506e47 `PUSH EAX` with EAX=[ESI+0x528] = DESTINATION (stack arg 1);
        // EDX at the CALL = LEA 00506e48 = the {0,0,W,botH} cell (SRC rect), the pushed
        // &E+0x10 cell is {0,H-botH,W,H} (DST rect). Same swap as the site above.
        RECT dstBot = { 0, popupHeight - botH, popupWidth, popupHeight };
        Surface_SoftwareBlit(self->sprite_424.surface, &srcBot,
                             self->pSurface_528, &dstBot, 0);
    }
    RECT srcLeft = { 0, 0, leftW, sideH };
    if (g_bSoftwareBlit_5b7fe4 == 0) {
        DDSurf_BltFast((IDirectDrawSurface2 *)self->pSurface_528, 0, (DWORD)topH,
                       (IDirectDrawSurface2 *)self->sprite_370.surface, &srcLeft, 0x10);
    } else {
        // Site 0x00506ee0: 00506ece `MOV ECX,[ESI+0x370]` SRC, 00506ecd `PUSH ECX`
        // with ECX=[ESI+0x528] DST (stack arg 1), EDX = LEA 00506ed4 src-rect cell.
        RECT dstLeft = { 0, topH, popupWidth, popupHeight - botH };
        Surface_SoftwareBlit(self->sprite_370.surface, &srcLeft,
                             self->pSurface_528, &dstLeft, 0);
    }
    RECT srcRight = { 0, 0, rightW, sideH };
    if (g_bSoftwareBlit_5b7fe4 == 0) {
        DDSurf_BltFast((IDirectDrawSurface2 *)self->pSurface_528, (DWORD)(popupWidth - rightW),
                       (DWORD)topH, (IDirectDrawSurface2 *)self->sprite_3ac.surface,
                       &srcRight, 0x10);
    } else {
        // Site 0x00506f56: 00506f48 `MOV ECX,[ESI+0x3ac]` SRC, 00506f47 `PUSH ECX`
        // with ECX=[ESI+0x528] DST, EDX = LEA 00506f4e src-rect cell, flags 0.
        RECT dstRight = { popupWidth - rightW, topH, popupWidth, popupHeight - botH };
        Surface_SoftwareBlit(self->sprite_3ac.surface, &srcRight,
                             self->pSurface_528, &dstRight, 0);
    }

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7);
    // [+0x14] = the label column: width of the sample string at 0x0056e854 (session 94)
    // plus 10 plus two tracking units.
    self->unk_14 = CFontManager_GetStringWidth(g_pFontManager_5b7e50, (char *)kStrDriveW_56e854) + 10
                 + (int32_t)(int8_t)fontRec[0x21c] * 2;
    int32_t rowY = 10;
    node = self->pDriveList;
    n = 0;
    if (self->numDrives > 0) {
        do {
            uint8_t fontIdx;
            if (node == self->pCurrentDrive) fontIdx = (g_nScreenWidth_5b75e0 < 640) ? 0x0e : 8;
            else                             fontIdx = (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7;
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, fontIdx);
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, node->str, self->pSurface_528, 10, rowY, 0, 0);
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, node->label, self->pSurface_528,
                              self->unk_14, rowY, 0, 0);
            node = node->next;
            rowY += self->fontHeight;
            ++n;
        } while (n < self->numDrives);
    }
    self->pHoveredDrive = self->pCurrentDrive;              // [+0x110] = [+0x10c]
}
// RE_SELFTEST_SKIP(0x00506bd0): unconditional CFontManager_SelectAndLoadFont (CALL 0x004ff140 at 0x00506bf3) and QuickSurfaceCreate (CALL 0x00500bc0 at 0x00506d1d/0x00506d2c): the new surface pointers are stored at +0x528/+0x52c; the row loop also draws through CFontManager_DrawTextLine (0x0050702b/0x0050704a).
RE_REPLACE_SIG(0x00506bd0, CFileDialogScreen_OpenDriveDropdownPopup, "dialog", "81ec8c0000");

// ---------------------------------------------------------------------------
// 0x00507080  CFileDialogScreen_ProcessDriveDropdownInput (thiscall ECX=self, RET)
// asm 0x00507080-0x0050731a read this session. Two things the reply got wrong and the
// asm settles: the click test here is FM_GetLeftPress on the mouse-manager global
// (0x0050708b-0x00507093, three NULL out-params), not FM_IsLeftDown; and the hover scan
// keeps its result in EBP but RELOADS pHoveredDrive into it at 0x00507207 when the walk
// moves to the next row, so a mouse in the popup's bottom border resets the hover to the
// old value instead of the last row. The redraw loop compares a popup-local row y
// (starts at 10) with the screen-coordinate dropdownBottom - 10 - the original's own
// mismatch, kept. getdcwd/toupper at 0x005070df/0x005070f4; the "\\" append copies
// strlen+1 bytes (REP MOVSD/MOVSB, 0x0050714d/0x00507154) from 0x0054527c.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_ProcessDriveDropdownInput(CFileDialogScreen *self) {
    if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {      // 0x00507093
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
        if (self->pSurface_528) {                                    // 0x005070bc-0x005070cc
            COM_Release(self->pSurface_528);
            self->pSurface_528 = 0;
        }
        // 0x005070d2-0x005070f9: CRT_getdcwd(toupper(str[0]) - 0x40, self->path, 0x104)
        char *cwd = CRT_getdcwd(CRT_toupper((int)*(char *)self->pHoveredDrive->str) - 0x40,
                                 self->path, 0x104);
        if (cwd != 0) {                                              // 0x005070fe
            char *path = self->path;
            self->pCurrentDrive = self->pHoveredDrive;               // 0x00507109
            uint32_t len = 0;
            while (path[len]) ++len;                                 // SCASB strlen 0x00507111
            if (path[len - 1] != '\\') {                             // 0x0050711b CMP byte,0x5c
                const char *lit = kStrBackslash_54527c;          // "\\" (read_memory, session 94)
                uint32_t n = 0;
                while (lit[n]) ++n;                                  // 0x0050712c
                char *dst = path + len;
                for (uint32_t i = 0; i <= n; ++i) dst[i] = lit[i];   // includes the NUL
            }
        }
        CFileDialogScreen_RefreshDirectoryFileList(self);            // 0x00507158
        CFileDialogScreen_SyncSelectionWithEditBox(self);            // 0x0050715f
        self->redrawCount = 0;                                       // 0x00507166
        self->unk_10 = (uint32_t)g_nDrawPage_5b7bd4;                 // 0x00507169 MOV AL of a
        return;                                                      // byte onto a zeroed EAX
    }

    // no click: hover test against the popup box (0x00507179-0x005071b1, all four
    // bounds jumps go straight to RET)
    if (!(self->pt_b4.x <= g_CursorX_5b7874 && g_CursorX_5b7874 <= self->dropdownRight
          && self->pt_b4.y <= g_CursorY_5b7878 && g_CursorY_5b7878 <= self->dropdownBottom)) {
        return;
    }
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);                // 0x005071b7-0x005071bf
    CDriveNode *walk = self->pDriveList;                             // 0x005071d0
    CDriveNode *found = self->pHoveredDrive;                         // 0x005071d6
    int32_t fh = self->fontHeight;
    int32_t rowY = self->pt_b4.y + 10;                               // 0x005071c4/0x005071dc
    int32_t bottomLimit = self->dropdownBottom - 10;                 // 0x005071ca/0x005071df
    if (rowY <= bottomLimit) {                                       // 0x005071e2 JG
        while (walk != 0) {                                          // 0x005071f6
            if (g_CursorY_5b7878 >= rowY) {                           // 0x005071fa
                if (g_CursorY_5b7878 < rowY + fh) { found = walk; break; }  // 0x00507203/0x00507217
                found = self->pHoveredDrive;                         // 0x00507207
            }
            rowY += fh;                                              // 0x0050720b
            walk = walk->next;                                       // 0x0050720e
            if (rowY > bottomLimit) break;                           // 0x00507211
        }
    }
    if (found == self->pHoveredDrive) return;                        // 0x00507219
    if (bottomLimit >= 10) {                                         // 0x00507228
        CDriveNode *it = self->pDriveList;                           // ESI was never advanced
        int32_t y = 10;                                              // EDI
        do {
            if (it == 0) break;                                      // 0x00507232
            if (it == self->pHoveredDrive) {                         // 0x00507238
                CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, it->str, self->pSurface_528, 10, y, 0, 0);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, it->label, self->pSurface_528,
                                  self->unk_14, y, 0, 0);
            }
            if (it == found) {                                       // 0x00507298
                CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (g_nScreenWidth_5b75e0 < 640) ? 0x0e : 8);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, it->str, self->pSurface_528, 10, y, 0, 0);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, it->label, self->pSurface_528,
                                  self->unk_14, y, 0, 0);
            }
            it = it->next;                                           // 0x005072f7
            y += self->fontHeight;                                   // 0x005072fa
            bottomLimit = self->dropdownBottom - 10;                 // 0x005072fc-0x00507302
        } while (y <= bottomLimit);                                  // 0x00507305
    }
    self->pHoveredDrive = found;                                     // 0x0050730d
}
RE_REPLACE_SIG(0x00507080, CFileDialogScreen_ProcessDriveDropdownInput, "dialog", "83ec085355");

// ---------------------------------------------------------------------------
// 0x00507320  CFileDialogScreen_RenderCurrentDirectoryPath (thiscall ECX=self, RET)
// asm 0x00507320-0x00507486 read this session. Ghidra's output mangles the AddDirtyRect
// call (it shows the sprite RECT as `this` and folds g_nBlitPage into a CONCAT31); the
// asm at 0x00507373-0x00507386 is ECX = [self+0x114], PUSH &sprite_208.rcDest (LEA
// [ESI+0x20c], 0x0050733a), DL = [0x005bc4d4], PUSH &local rect. Sprite fields:
// sprite_208 rcDest.left +0x20c, rcDest.top +0x210, width +0x22c, height +0x230;
// sprite_118 offsetX +0x144, offsetY +0x148.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_RenderCurrentDirectoryPath(CFileDialogScreen *self) {
    RECT rect;                                       // [ESP+0xc..0x18]
    rect.left   = self->sprite_208.rcDest.left - self->sprite_118.offsetX;  // 0x00507328-0x00507348
    rect.right  = rect.left + self->sprite_208.width;                       // 0x0050734c-0x00507354
    rect.top    = self->sprite_208.rcDest.top  - self->sprite_118.offsetY;  // 0x00507358-0x00507360
    rect.bottom = rect.top + self->sprite_208.height;                       // 0x0050734e-0x0050736b
    if (g_bSoftwareBlit_5b7fe4 == 0) {                                        // 0x00507366-0x00507371
        CDirtyRectTracker_AddDirtyRect(self->pDirtyRectTracker,
                                       &self->sprite_208.rcDest,
                                       g_nBlitPage_5bc4d4, &rect);
    }
    int32_t fieldW = self->sprite_208.width;         // EDI, [ESI+0x22c]
    int32_t slack = fieldW - 6;                      // EBX, 0x005073b3/0x00507411
    if (g_nScreenWidth_5b75e0 < 640) {                       // 0x0050738b CMP word,0x280 / JGE
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0x0d);
        if (CFontManager_GetStringWidth(g_pFontManager_5b7e50, self->path) <= slack) {   // 0x005073bb
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->path, g_pBackBuffer_5fe230,
                              0x50, 0x44, 0, 0);
            return;
        }
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->path, g_pBackBuffer_5fe230,        // 0x005073bf-0x005073ca
                          fieldW + 0x48, 0x44, 0x88, slack);                     // + tail 0x0050746a
    } else {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);                        // 0x005073f4-0x005073fc
        if (CFontManager_GetStringWidth(g_pFontManager_5b7e50, self->path) <= slack) {   // 0x0050741b
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->path, g_pBackBuffer_5fe230,    // 0x00507453-0x00507469
                              self->screenOffsetX + 0xa0, self->screenOffsetY + 0x8a, 0, 0);
            return;
        }
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->path, g_pBackBuffer_5fe230,        // 0x0050741d-0x00507447
                          self->screenOffsetX + 0x98 + fieldW,
                          self->screenOffsetY + 0x8a, 0x88, slack);
    }
}
// RE_SELFTEST_SKIP(0x00507320): both width branches call CFontManager_SelectAndLoadFont (0x0050739e/0x005073fc), GetStringWidth (0x005073b6/0x00507414) and CFontManager_DrawTextLine onto g_pBackBuffer (0x005073e8/0x00507447/0x0050747b) - no deterministic path through the body; the fake font manager fixture hung/faulted (Q59).
RE_REPLACE_SIG(0x00507320, CFileDialogScreen_RenderCurrentDirectoryPath, "dialog", "83ec105356");

// ---------------------------------------------------------------------------
// 0x00507490  CFileDialogScreen_RenderFileListItems
// thiscall ECX=self, stack = target surface, RET 0x4 (called 0x005063aa).
// Deviations from M046_reply.txt, both proven in the asm:
//  - the description column x uses sprite_460 +0x24 (CSpriteSurface width) at
//    0x0050751f/0x0050752e, not the reply's offset field +0x2c;
//  - the scrollOffset skip-walk (0x005074f4-0x005074fb) has NO node-null guard.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_RenderFileListItems(
        CFileDialogScreen *self, void *targetSurface) {
    CFileNode *node = self->pFileList;                     // 0x0050749d
    if (node == 0) {                                       // 0x005074da-0x005074db (JZ block 0x005074a5-0x005074b6)
        self->canScrollUp = 0;
        self->canScrollDown = 0;
        return;                                            // RET 0x4
    }
    int32_t shown = self->visibleLines;                    // 0x005074b9-0x005074cb
    if (shown > self->numFiles) shown = self->numFiles;    // min(visibleLines, numFiles)
    self->canScrollUp = (self->scrollOffset != 0) ? 1 : 0; // 0x005074cd-0x005074db
    self->canScrollDown =                                  // 0x005074df-0x005074ec
        (shown + self->scrollOffset < self->numFiles) ? 1 : 0;
    if (self->scrollOffset > 0) {                          // 0x005074f0 TEST/JLE
        int32_t skip = self->scrollOffset;                 // 0x005074f4-0x005074fb
        do { node = node->next; } while (--skip);          // no NULL guard (original)
    }
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50,          // 0x005074fd-0x00507514
                                   (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7);
    int32_t descX = self->scrollUpRect.left - self->sprite_460.width;  // 0x00507519-0x0050752e
    int32_t y = self->fileListRect.top;                    // fileListRect +0xc8 (0x00507528)
    int32_t index = self->scrollOffset;                    // 0x0050753c
    for (int32_t i = 0; i < shown; i++) {                  // 0x00507542 JLE / 0x00507647 JL
        if (node == 0) break;                              // 0x0050755a
        int32_t fontIdx;                                   // 0x00507560-0x0050758c
        if (index == self->selectedIndex || index == self->hoveredIndex)
            fontIdx = (g_nScreenWidth_5b75e0 < 640) ? 0x0e : 8;    // highlight face
        else
            fontIdx = (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7;
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, fontIdx);   // 0x0050758e
        int32_t nameX = self->fileListRect.left;           // +0xc4 (0x005075c4/0x005075ec)
        int32_t clipW = descX - nameX;                     // 0x005075f2-0x005075f6
        if (node->desc[0] != 0) {                          // 0x00507593-0x005075a1
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, node->desc, targetSurface,
                              descX, y, 8, 0);             // 0x005075ab-0x005075b9
            int32_t descW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, node->desc);  // 0x005075c4
            int32_t tracking = (int32_t)(int8_t)*(char *)( // 0x005075d0-0x005075d9 MOVSX +0x21c
                *(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21c);
            clipW = descX - tracking - nameX - descW;      // 0x005075e0-0x005075e8
        }
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, node->name, targetSurface,
                          nameX, y, 0x80, clipW);          // 0x005075f8-0x00507612
        index++;                                           // 0x0050761d-0x0050762b
        node = node->next;                                 // 0x00507622
        y += (int32_t)(int8_t)*(char *)(                   // 0x00507628-0x0050763a +0x21d
            *(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d);
    }
}                                                          // 0x00507654 RET 0x4
RE_REPLACE_SIG(0x00507490, CFileDialogScreen_RenderFileListItems, "dialog", "83ec145355");

// ---------------------------------------------------------------------------
// 0x00507660  CFileDialogScreen_RenderScrollArrows
// thiscall ECX=self, stack = target surface, RET 0x4.
// The screen-relative rects use sprite_118 +0x2c/+0x30 (offsetX/offsetY) as base
// (0x0050767d/0x005076a4) and the arrow sprites' +0x24/+0x28 (width/height) for
// size - NOT the reply's sprite_154.rcDest / nOffsetX bases. The DirectDraw Blt
// is vtable [0x14/4] (IDirectDrawSurface2::Blt) with source rect = the sprite's
// own rcSrc (+0x14). The down arrow's DDBLTFX only has dwSize/dwDDFX set
// (0x00507759/0x00507761); the rest of the 0x64-byte struct is untouched.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_RenderScrollArrows(
        CFileDialogScreen *self, void *targetSurface) {
    RECT rel;                                              // local rect ESP+0xc..0x18
    if (self->canScrollUp) {                               // 0x0050766c
        rel.left   = self->scrollUpRect.left - self->sprite_118.offsetX;   // 0x00507677-0x00507689
        rel.right  = rel.left + self->pScrollUpSprite->width;              // 0x0050768b-0x005076a0
        rel.top    = self->scrollUpRect.top  - self->sprite_118.offsetY;   // 0x0050769a-0x005076aa
        rel.bottom = rel.top  + self->pScrollUpSprite->height;             // 0x005076b0-0x005076b8
        if (g_bSoftwareBlit_5b7fe4 != 0) {                  // 0x005076b5-0x005076bc
            Surface_SoftwareBlit(self->pScrollUpSprite->surface,
                                 &self->pScrollUpSprite->rcSrc,
                                 targetSurface, &self->scrollUpRect, 1);   // 0x005076c2-0x005076cb
        } else {
            CDirtyRectTracker_AddDirtyRect(self->pDirtyRectTracker,
                                           &self->scrollUpRect, g_nBlitPage_5bc4d4, &rel); // 0x005076d2-0x005076e5
            DDSurf_Blt((IDirectDrawSurface2 *)targetSurface, &self->scrollUpRect,
                       (IDirectDrawSurface2 *)self->pScrollUpSprite->surface,
                       &self->pScrollUpSprite->rcSrc, 0x1008000, NULL);    // 0x005076f0-0x00507702
        }
    }
    if (self->canScrollDown) {                             // 0x00507705
        rel.left   = self->scrollDownRect.left - self->sprite_118.offsetX; // 0x00507710-0x00507722
        rel.right  = rel.left + self->pScrollDownSprite->width;            // 0x00507724-0x00507739
        rel.top    = self->scrollDownRect.top  - self->sprite_118.offsetY; // 0x00507733-0x00507743
        rel.bottom = rel.top  + self->pScrollDownSprite->height;           // 0x00507749-0x0050774c
        if (g_bSoftwareBlit_5b7fe4 != 0) {                  // 0x00507755
            Surface_SoftwareBlit(self->pScrollDownSprite->surface,
                                 &self->pScrollDownSprite->rcSrc,
                                 targetSurface, &self->scrollDownRect, 5); // 0x0050776b-0x00507774
            return;                                        // 0x00507779 early RET 0x4
        }
        DDBLTFX_Min fx;                                    // 0x00507759-0x00507761: ONLY these
        fx.dwSize = sizeof(DDBLTFX_Min);                   //   two fields written (dwSize=0x64,
        fx.dwDDFX = 4;                                     //   dwDDFX=4 = MIRRORUPDOWN)
        CDirtyRectTracker_AddDirtyRect(self->pDirtyRectTracker,
                                       &self->scrollDownRect, g_nBlitPage_5bc4d4, &rel); // 0x00507782-0x00507795
        DDSurf_Blt((IDirectDrawSurface2 *)targetSurface, &self->scrollDownRect,
                   (IDirectDrawSurface2 *)self->pScrollDownSprite->surface,
                   &self->pScrollDownSprite->rcSrc, 0x1008800, &fx);       // 0x005077a0-0x005077b5
    }
}                                                          // 0x005077be RET 0x4
RE_REPLACE_SIG(0x00507660, CFileDialogScreen_RenderScrollArrows, "dialog", "83ec74538b");

// ---------------------------------------------------------------------------
// 0x005077d0  CFileDialogScreen_RefreshDirectoryFileList
// thiscall ECX=self, plain RET. Frees the old list, rescans through
// ScanDirectoryAndBuildSortedFileList (0x004f3090: ECX=path, EDX=ext,
// PUSH &numFiles, RET 4 - 0x005077fd-0x0050780c), drops a leading "..\\" entry
// (0x0056c8f8, confirmed via Ghidra read_memory 2026-10-30; the brief's "winss"
// guess is refuted), then resets scroll/selection.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_RefreshDirectoryFileList(CFileDialogScreen *self) {
    CFileNode *node = self->pFileList;                     // 0x005077d4
    while (node) {                                         // 0x005077de-0x005077fb
        self->pFileList = node->next;                      // 0x005077e5
        Mem_Free(node);                                  // CALL 0x00523220 cdecl
        node = self->pFileList;
    }
    self->pFileList = (CFileNode *)ScanDirectoryAndBuildSortedFileList( // 0x005077fd-0x0050780e
        self->path, self->ext, &self->numFiles);
    if (self->pFileList &&                                 // 0x0050780e JZ 0x0050784d
        CRT_stricmp(self->pFileList->name,
                    kStrDotDotSlash_56c8f8) == 0) {       // "..\\" 0x00507816-0x00507829
        CFileNode *head = self->pFileList;                 // 0x0050782d-0x00507840
        self->pFileList = head->next;
        Mem_Free(head);
        self->numFiles--;                                  // 0x00507845-0x0050784b
    }
    self->scrollOffset = 0;                                // 0x00507853
    self->selectedIndex = -1;                              // 0x0050785a
    self->pSelectedFileNode = self->pFileList;             // 0x0050784d/0x00507861
    self->redrawCount = 0;                                 // 0x00507867
}                                                          // 0x00507870 RET
RE_REPLACE_SIG(0x005077d0, CFileDialogScreen_RefreshDirectoryFileList, "dialog", "568bf1578b");

// ---------------------------------------------------------------------------
// 0x00507880  CFileDialogScreen_ProcessFileListAndScrollInput
// thiscall ECX=self, plain RET. File-list hover/click (mouse left of the
// scroll-arrow column) plus the two arrow buttons.
// Deviations from the reply, both from the asm: the selection walk (0x0050798c)
// and the node-type test (0x0050799b [EAX] deref) carry NO null guard, and the
// click gate compares the hoveredIndex FIELD against -1 (0x00507952).
// FM_GetLeftPress is called separately in every branch (see the 0x00506420 notes
// above); its ECX self is ignored (fastmouse.cpp rebuild reads globals only).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_ProcessFileListAndScrollInput(CFileDialogScreen *self) {
    if (g_CursorX_5b7874 < self->scrollUpRect.left) {       // 0x00507880-0x00507890 (JGE -> arrows)
        if (self->pFileList) {                             // 0x00507896-0x005078a1 (JZ skips hover)
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50,  // 0x005078a7-0x005078be
                                           (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7);
            int32_t lineH = (int32_t)(int8_t)*(char *)(    // 0x005078c3-0x005078d5 (+0x21d)
                *(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d);
            int32_t y = self->fileListRect.top + lineH;
            self->hoveredIndex = self->scrollOffset;       // 0x005078db-0x005078de
            while (y < g_CursorY_5b7878) {                  // 0x005078e1-0x0050790c (JGE exits)
                y += lineH;
                self->hoveredIndex++;
            }
            if (self->hoveredIndex == self->scrollOffset + self->visibleLines)  // 0x0050790e-0x0050791b
                self->hoveredIndex--;
            if (self->hoveredIndex > self->numFiles - 1)   // 0x0050791e-0x00507929
                self->hoveredIndex = -1;
            if (self->hoveredIndex != -1)                  // 0x0050792c-0x0050792f
                CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        }
        if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0)   // 0x0050793e-0x0050794d
            && self->hoveredIndex != -1) {                     // 0x00507952-0x00507959
            SoundPlayChannel(g_SoundMgr_5b78c8,                    // 0x0050795f-0x00507977
                            g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c);
            self->selectedIndex = self->hoveredIndex;          // 0x00507987
            CFileNode *scan = self->pFileList;                 // 0x0050797f
            if (self->hoveredIndex > 0) {                      // 0x00507985 JLE
                int32_t skip = self->hoveredIndex;
                do { scan = scan->next; } while (--skip);      // 0x0050798c: NO null guard
            }
            self->pSelectedFileNode = scan;                    // 0x00507995
            if (scan->type == -2) {                            // 0x0050799b-0x005079a0 (scan==0 would fault, faithful)
                strcpy(self->path, scan->path);                // inline strcpy 0x005079a2-0x005079c0
                CFileDialogScreen_RefreshDirectoryFileList(self); // CALL 0x005077d0
                CFileDialogScreen_SyncSelectionWithEditBox(self); // CALL 0x00507c60
            } else {
                CSingleLineTextEdit_SetText(self->pTextEdit, scan->name); // 0x005079d2-0x005079de RET 4
            }
            self->redrawCount = 0;                             // 0x005079e3
        }
    }
    if (self->canScrollUp &&                                 // 0x005079ea-0x005079ef
        g_CursorX_5b7874 > self->scrollUpRect.left &&          // 0x005079f5-0x00507a0d
        g_CursorX_5b7874 < self->scrollUpRect.right &&
        g_CursorY_5b7878 > self->scrollUpRect.top &&           // 0x00507a14-0x00507a29
        g_CursorY_5b7878 < self->scrollUpRect.bottom) {
        self->pScrollUpSprite = &self->sprite_49c;           // 0x00507a2b-0x00507a33
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x00507a39-0x00507a3f
        if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) // 0x00507a44-0x00507a5d
            || self->scrollHeld) {
            if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0))  // second, separate call
                SoundPlayChannel(g_SoundMgr_5b78c8,
                                g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x00507a73-0x00507a8b
            self->redrawCount = 0;                           // 0x00507a90
            self->scrollOffset--;                            // 0x00507a9a-0x00507aa0
        }
    }
    if (self->canScrollDown &&                               // 0x00507aa1-0x00507aac
        g_CursorX_5b7874 > self->scrollDownRect.left &&       // 0x00507ab2-0x00507aca
        g_CursorX_5b7874 < self->scrollDownRect.right &&
        g_CursorY_5b7878 > self->scrollDownRect.top &&        // 0x00507ad1-0x00507ae6
        g_CursorY_5b7878 < self->scrollDownRect.bottom) {
        self->pScrollDownSprite = &self->sprite_49c;         // 0x00507ae8-0x00507af0
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x00507af6-0x00507afc
        if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) // 0x00507b01-0x00507b1a
            || self->scrollHeld) {
            if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0))
                SoundPlayChannel(g_SoundMgr_5b78c8,
                                g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x00507b30-0x00507b48
            self->redrawCount = 0;                           // 0x00507b44
            self->scrollOffset++;                            // 0x00507b4b-0x00507b51
        }
    }
}                                                            // 0x00507b55 RET
RE_REPLACE_SIG(0x00507880, CFileDialogScreen_ProcessFileListAndScrollInput, "dialog", "a174785b00");

// ---------------------------------------------------------------------------
// 0x00507b60  CFileDialogScreen_RenderFileNameEditBox
// thiscall ECX=self, plain RET. Relative rect: sprite_244.rcDest base minus
// sprite_118 offsetX/offsetY, size from sprite_244 +0x24/+0x28. The blink timer
// is SIGNED (0x00507c3c CMP EAX,0x1f4 / 0x00507c40 JL): the reply's unsigned
// cast is wrong. Focus flag is the byte at pTextEdit+0x20 (0x00507be0).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_RenderFileNameEditBox(CFileDialogScreen *self) {
    RECT rel;                                                // local RECT ESP+0x4..0x10
    rel.left   = self->sprite_244.rcDest.left - self->sprite_118.offsetX;  // 0x00507b66-0x00507b78
    rel.right  = rel.left + self->sprite_244.width;          // 0x00507b7a-0x00507b84
    rel.top    = self->sprite_244.rcDest.top  - self->sprite_118.offsetY;  // 0x00507b86-0x00507b96
    rel.bottom = rel.top  + self->sprite_244.height;         // 0x00507b98-0x00507ba9
    if (g_bSoftwareBlit_5b7fe4 == 0) {                        // 0x00507bad JNZ skips
        CDirtyRectTracker_AddDirtyRect(self->pDirtyRectTracker,
                                       &self->sprite_244.rcDest, g_nBlitPage_5bc4d4, &rel); // 0x00507bb1-0x00507bc4
    }
    CSingleLineTextEdit_Render(self->pTextEdit, g_pBackBuffer_5fe230);   // 0x00507bc9-0x00507bd5 RET 4
    if (*(char *)((char *)self->pTextEdit + 0x20) != 0) {    // focus byte, 0x00507bda-0x00507be5
        if (self->cursorBlink) {                             // 0x00507be7-0x00507bec
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50,    // 0x00507bee-0x00507c05
                                           (g_nScreenWidth_5b75e0 < 640) ? 0x0d : 7);
            CFontManager_DrawTextLine(g_pFontManager_5b7e50,
                              kStrUnderscore_557a44 /* "_" */, g_pBackBuffer_5fe230,   // 0x00507c0a-0x00507c2e
                              *(int32_t *)((char *)self->pTextEdit + 0x10),
                              *(int32_t *)((char *)self->pTextEdit + 0x14), 0, 0);
        }
        if ((int32_t)(CRT_clock() - self->blinkTime) >= 500) {  // signed CMP/JL 0x00507c33-0x00507c40
            self->blinkTime = CRT_clock();                   // 0x00507c42-0x00507c47
            self->cursorBlink ^= 1;                          // 0x00507c4a-0x00507c4f
        }
    }
}                                                            // 0x00507c56 RET
RE_REPLACE_SIG(0x00507b60, CFileDialogScreen_RenderFileNameEditBox, "dialog", "83ec10568b");

// ---------------------------------------------------------------------------
// 0x00507c60  CFileDialogScreen_SyncSelectionWithEditBox
// thiscall ECX=self, plain RET. Match the edit-box text against node names
// (CRT_stricmp); two passes, the second only reached when the first found
// nothing and without the scrollOffset+visibleLines clamp's numFiles branch
// (that clamp at 0x00507d30 sets scrollOffset=idx directly - dead in practice
// next to the first pass but present). The second pass runs even with an empty
// list (loop exits at once). Reply body verified line-by-line.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_SyncSelectionWithEditBox(CFileDialogScreen *self) {
    // M144-10 (session 591, t3_s0403): the edit-box text load must NOT be hoisted above
    // the list walk. 00507c70 CMP EDI,[ESI+0xf4-list] / 00507c7c JZ 0x00507cde keeps pass
    // 1's MOV EAX,[ESI+0x104]; MOV ECX,[EAX+0x18] (00507c7e/0x00507c8a) off for an empty
    // list, and 00507cea TEST EDI,EDI / 00507cec JZ 0x00507d3b guards the reload pair
    // 00507cee/0x00507cfa the same way; with pTextEdit NULL AND pFileList NULL the
    // original returns after only the +0x4/+0x24 stores, the old hoisted load faulted
    // first. The asm reloads [ESI+0x104] every iteration, so the load lives in the loops.
    self->redrawCount = 0;
    self->selectedIndex = -1;

    CFileNode *node = self->pFileList;
    int32_t idx = 0;
    bool found = false;

    while (node) {                                         // pass 1 (0x00507c6b-0x00507ce8)
        const char *editText = *(const char **)((char *)self->pTextEdit + 0x18); // 0x00507c7e/8a
        if (CRT_stricmp(node->name, editText) == 0) {
            self->selectedIndex = idx;
            self->pSelectedFileNode = node;
            if (idx >= self->scrollOffset + self->visibleLines) {
                if (idx + self->visibleLines > self->numFiles)
                    self->scrollOffset = self->numFiles - self->visibleLines;
                else
                    self->scrollOffset = idx;
            }
            if (idx < self->scrollOffset)
                self->scrollOffset = idx;
            found = true;
            break;
        }
        node = node->next;
        idx++;
    }

    if (!found) {                                          // pass 2 (0x00507cf2-0x00507d3b)
        node = self->pFileList;                            // re-read 0x00507ce2
        idx = 0;
        while (node) {                                     // guard 0x00507cea/0x00507cec
            const char *editText = *(const char **)((char *)self->pTextEdit + 0x18); // 0x00507cee/fa
            if (CRT_stricmp(node->name, editText) == 0) {
                self->selectedIndex = idx;
                self->pSelectedFileNode = node;
                if (idx >= self->scrollOffset + self->visibleLines)
                    self->scrollOffset = idx;              // 0x00507d30 (no numFiles clamp)
                if (idx < self->scrollOffset)
                    self->scrollOffset = idx;
                break;
            }
            node = node->next;
            idx++;
        }
    }
}
RE_REPLACE_SIG(0x00507c60, CFileDialogScreen_SyncSelectionWithEditBox, "dialog", "5355568bf1");

// ---------------------------------------------------------------------------
// 0x00507d40  CFileDialogScreen_OnConfirmLoadOrSave
// thiscall ECX=self, plain RET. The edit text is taken unguarded
// (0x00507d45-0x00507d4f only tests byte [text]==0). Load: cue, copy the
// selected node into pTargetFileInfo (guarded) AND pActiveFileInfo
// (UNCONDITIONAL, 0x00507f12), then ExecuteFileLoad, state=8. Save with an
// existing selection: copy node -> pActiveFileInfo (0x00507e81, unguarded) and
// take the overwrite callback from the scrub-table chain
// [[0x005b7cf0]+0x1c]+4 with NO guards (0x00507e94-0x00507e9c), state=4. Save
// with a new name: pAF+0x104 = editText, pAF+4 = path + editText + ext
// (0x00507d99-0x00507e58), guarded copy to pTargetFileInfo, ExecuteFileSave,
// state=8.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_OnConfirmLoadOrSave(CFileDialogScreen *self) {
    const char *editText = *(const char **)((char *)self->pTextEdit + 0x18); // 0x00507d45-0x00507d4c
    if (editText[0] == 0) {                                // 0x00507d4f CMP byte; JMP 0x00507eb8
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x01 : 0x9d); // 0x00507eb8-0x00507ee2
        return;
    }
    if ((int8_t)self->mode == 0) {                         // 0x00507d5e-0x00507d65
        if (self->selectedIndex == -1) {                   // 0x00507eab-0x00507eb1
            SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x01 : 0x9d); // 0x00507eb8-0x00507ee2
            return;
        }
        SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x00507ee3-0x00507ef6
        if (self->pTargetFileInfo)                         // 0x00507efb-0x00507f03
            memcpy(self->pTargetFileInfo, self->pSelectedFileNode, 0xc5 * 4); // 0x00507f05-0x00507f10
        memcpy(self->pActiveFileInfo, self->pSelectedFileNode, 0xc5 * 4); // 0x00507f12-0x00507f23 unguarded
        CFileDialogScreen_ExecuteFileLoad(self);           // CALL 0x00507f40 at 0x00507f27
        self->state = 8;                                   // 0x00507f2c
        return;
    }
    if ((int8_t)self->mode != 1) return;                   // 0x00507d6b-0x00507d6c -> 0x00507f30
    SoundPlayChannel(g_SoundMgr_5b78c8, g_GameMode_5ba2dc == 5 ? 0x00 : 0x9c); // 0x00507d72-0x00507d8a
    if (self->selectedIndex != -1) {                       // 0x00507d8f -> LAB_00507e81
        memcpy(self->pActiveFileInfo, self->pSelectedFileNode, 0xc5 * 4); // 0x00507e81-0x00507e92
        void *table = g_ScrubStringTable0;                 // 0x00507e94 (no null guard)
        void *link  = *(void **)((char *)table + 0x1c);    // 0x00507e99
        self->callback_50 = *(void **)((char *)link + 4);  // 0x00507e9c/0x00507ea3
        self->state = 4;                                   // 0x00507e9f
        return;
    }
    strcpy((char *)self->pActiveFileInfo + 0x104, editText);        // 0x00507d99-0x00507dcb
    strcpy((char *)self->pActiveFileInfo + 4, self->path);          // 0x00507dcd-0x00507df4
    strcat((char *)self->pActiveFileInfo + 4, editText);            // 0x00507df6-0x00507e29
    strcat((char *)self->pActiveFileInfo + 4, self->ext);           // 0x00507e2b-0x00507e58
    if (self->pTargetFileInfo)                              // 0x00507e5a-0x00507e62
        memcpy(self->pTargetFileInfo, self->pActiveFileInfo, 0xc5 * 4); // 0x00507e64-0x00507e6f
    CFileDialogScreen_ExecuteFileSave(self);                // CALL 0x00508370 at 0x00507e73
    self->state = 8;                                        // 0x00507e78
}
RE_REPLACE_SIG(0x00507d40, CFileDialogScreen_OnConfirmLoadOrSave, "dialog", "538bd95556");

#ifdef STRAT_STANDALONE
// 128-fix-12b: the modal callbacks passed to ShowOkModalDialog/ShowOkCancelModalDialog
// inside CFileDialogScreen_ExecuteFileLoad below. 0x00508c70/0x00508c90 are mid-block
// LAB_ entries (menu.cpp:6639: "separate unnamed code, NOT part of" 0x00508b..), so
// check_hooks rule (a) forbids RE_REPLACE: the proxy keeps RE_FUNC into the 1998 code,
// standalone gets these rebuilds. Both are ModalCallback (dialogs.cpp:39: fastcall,
// answer uint32 in ECX, byte used in CL).
#define FM_ClearMouse_12b RE_FUNC(int (__cdecl *)(void), 0x004e19e0) // fastmouse.cpp:306
static void __attribute__((fastcall)) FileDialog_OKModalCallback_00508c70(uint32_t code) {
    (void)code;                                   // 00508c70: answer unused (OK dialog)
    CFileDialogScreen *fd = (CFileDialogScreen *)(uintptr_t)g_pFileDialog; // 00508c70 unguarded
    fd->redrawCount = 0;                          // 00508c75 MOV [EAX+4],0
    fd->state = 3;                                // 00508c82 MOV byte [ECX+0x40],3
    FM_ClearMouse_12b();                          // 00508c8b tail JMP 0x004e19e0 (cdecl twin;
                                                  // original sets ECX=0x5b9cdc, FM ignores ECX)
}
static void __attribute__((fastcall)) FileDialog_OKCancelModalCallback_00508c90(uint32_t code) {
    uint8_t answer = (uint8_t)code;               // 00508c91 MOV BL,CL
    FM_ClearMouse_12b();                          // 00508c98 CALL 0x004e19e0
    switch (answer) {                             // 00508c9d-00508ca9 MOVSX/DEC/SUB chain
    case 2:                                       // 00508ca4 JZ 00508cad -> LOAD the fort file
        // (M144-39: this arm is the "is out of bounds and will be fixed" continue path -
        // 00508cad-00508cbe loads g_szFilePath_5bd50c; an older "(Cancel -> no action)"
        // note here contradicted the call below it.)
        CFortYardScreen_LoadFortressFileIntoYard( // 00508cad MOV ECX,[0x005b78d0] unguarded
            g_pGameModeState_5b78d0,              // + 00508cb3 PUSH 0x5bd50c / 00508cb8 CALL
            g_szFilePath_5bd50c);                 // RET 4 (dialogs.cpp:801 twin)
        return;
    case 1:                                       // 00508ca1 JZ 00508cbf (OK)
    case 4:                                       // 00508ca9 SUB EAX,2 JZ 00508cbf
        break;
    default:
        return;                                   // 00508cab-cc POP EBX / RET
    }
    CFileDialogScreen *fd = (CFileDialogScreen *)(uintptr_t)g_pFileDialog; // 00508cbf unguarded
    fd->redrawCount = 0;                          // 00508cc5 MOV [EAX+4],0
    fd->state = 3;                                // 00508cd2 MOV byte [ECX+0x40],3
}                                                 // 00508cd6 RET
#define kFileModalCallback_00508c70 ((ModalCallback)&FileDialog_OKModalCallback_00508c70)
#define kFileModalCallback_00508c90 ((ModalCallback)&FileDialog_OKCancelModalCallback_00508c90)
#else
#define kFileModalCallback_00508c70 RE_FUNC(ModalCallback, 0x00508c70)
#define kFileModalCallback_00508c90 RE_FUNC(ModalCallback, 0x00508c90)
#endif

// ---------------------------------------------------------------------------
// 0x00507f40  CFileDialogScreen_ExecuteFileLoad
// thiscall ECX=self, plain RET. switch((int8_t)kind) (0x00507f4b MOVSX, jump
// table 0x00508348): kinds 0, 2, 4, 0xb, 0xe do work; kinds 1/3/5..10/12/13 and
// >0xe reach the shared RET at 0x0050833c.
// Corrections to the reply, all proven in the asm:
//  - CSaveGameManager_ValidateAndApplyHeader (0x004be560) gets ECX + ONE stack
//    arg = g_szCurrentSaveFilename (0x005749d8): PUSH at 0x00507fa6 (delayed, while
//    the name copy at 0x00507f92-0x00507fbe runs), CALL at 0x00507fc2 pops it
//    (RET 4 at 0x004be5cb). Earlier sessions had this as "no arg, RET 0" - WRONG;
//    fixed with the 0x004be560 rebuild in session 173;
//  - FortFile_Check is called ONCE per case (reply calls it twice);
//  - the savegame tail free at 0x00508061 is UNCONDITIONAL and zeroes
//    g_pSaveGameManager (EDI=0, 0x0050806f) - runs on both OK and error paths;
//  - MenuPage call at 0x00508291 has NO null guard on [0x005ef318];
//  - session 191 (F1/A906f chunk): all 7 Mouse_FlushEvents sites pass the IMMEDIATE
//    0x5b9cdc (MOV ECX,0x5b9cdc -> CALL 0x004e19e0 at 0x00508025, 0x00508091, 0x005080de,
//    0x00508136, 0x00508180, 0x0050820a, 0x00508301) -> &g_pMouseHookMgr_5b9cdc (the
//    session-190 LEAD fix, same deref bug as 0x004fccf0 etc.); A906f's stack-arg finding
//    was ALREADY fixed in session 173 (re-verified: PUSH 0x5749d8 0x00507fa6, RET 0x4).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_ExecuteFileLoad(CFileDialogScreen *self) {
    char msgBuf[128];                                      // SUB ESP,0x80; buffer ESP+0xc
    switch ((int8_t)self->kind) {                          // 0x00507f4b MOVSX / 0x00507f60 table
    case 0: {                                              // savegame slot (caseD_0, 0x00507f67)
        if (CRT_stricmp(self->ext, kStrSavExt_56e90c /* ".sav" */) != 0)
            break;                                         // 0x00507f70 JNZ 0x0050833c
        void *mgr = Mem_Alloc(0x74);                     // 0x00507f80-0x00507f87
        g_pSaveGameManager = mgr;                          // 0x00507f8c
        strcpy(g_szCurrentSaveFilename,
               (const char *)self->pActiveFileInfo + 4);   // 0x00507f92-0x00507fbe
        if (CSaveGameManager_ValidateAndApplyHeader(mgr, g_szCurrentSaveFilename)) {
            // 0x00507fa6 PUSH 0x5749d8 (pending arg) -> CALL 0x00507fc2, TEST AL JZ
            if (g_GameStats_5bc4a8) {                             // 0x00507fcd-0x00507fe7
                CGameStatsScreen_Destructor(g_GameStats_5bc4a8);
                Mem_Free(g_GameStats_5bc4a8);
                g_GameStats_5bc4a8 = 0;
            }
            void *stats = Mem_Alloc(0x74);               // 0x00507fed-0x00507ff9
            if (stats) g_GameStats_5bc4a8 = CGameStatsScreen_Constructor(stats); // 0x00507ffb-0x00508007
            else       g_GameStats_5bc4a8 = 0;                    // 0x00508018
            EnsureEmptyDirectoryExists(                    // ECX=0x545564 "CFD"
                kStrCfd_545564);                 // 0x00508002-0x0050800c / 0x00508013-0x0050801e
        } else {                                           // 0x00508025
            Mouse_FlushEvents();    // 0x00508025 MOV ECX,0x5b9cdc -> CALL 0x0050802a
            CRT_sprintf(msgBuf,                            // 0x0050802f-0x0050804b
                        kStrWrongVersion_56e8e4 /* "%s is wrong version or has bad data." */,
                        self->pSelectedFileNode->name);    // node deref unguarded
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70); // 0x00508057
        }
        Mem_Free(g_pSaveGameManager);                    // 0x00508061-0x0050806c unguarded
        g_pSaveGameManager = 0;                            // 0x0050806f
        return;                                            // 0x0050807e
    }
    case 0xb: {                                            // fort-definition load (caseD_b, 0x0050807f)
        uint8_t chk = FortFile_Check(self->pSelectedFileNode->path); // 0x0050807f-0x0050808d
        if (chk == 0) {                                    // 0x0050808f JNZ -> 0x005080d6
            Mouse_FlushEvents();    // 0x00508091 MOV ECX,0x5b9cdc -> CALL 0x00508096
            CRT_sprintf(msgBuf,                            // 0x005080ab "%s"= name
                        kStrErrorLoading_56e8d0 /* "Error loading %s." */,
                        self->pSelectedFileNode->name);
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x005080d5
        }
        if (chk == 2) {                                    // 0x005080d6 CMP AL,2; JNZ end
            Mouse_FlushEvents();    // 0x005080de MOV ECX,0x5b9cdc -> CALL 0x005080e3
            CRT_sprintf(msgBuf,                            // 0x005080f9
                        kStrNeedsFixBuilder_56e89c /* "File %s needs to be fixed, use Fortress Builder." */,
                        self->pSelectedFileNode->name);
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x00508123
        }
        break;                                             // chk==1: fall to 0x0050833c
    }
    case 4: {                                              // yard fort load (caseD_4, 0x00508124)
        uint8_t chk = FortFile_Check(self->pSelectedFileNode->path); // 0x00508124-0x00508132
        if (chk == 0) {                                    // 0x00508134 JNZ -> 0x0050817c
            Mouse_FlushEvents();    // 0x00508136 MOV ECX,0x5b9cdc -> CALL 0x0050813b
            CRT_sprintf(msgBuf, kStrErrorLoading_56e8d0,
                        self->pSelectedFileNode->name);    // 0x00508151
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x0050817b
        }
        if (chk == 2) {                                    // 0x0050817c CMP AL,2
            Mouse_FlushEvents();    // 0x00508180 MOV ECX,0x5b9cdc -> CALL 0x00508185
            CRT_sprintf(msgBuf,                            // 0x0050819a
                        kStrOutOfBounds_56e858 /* "%s is out of bounds and will be fixed.  Do you wish to continue?" */,
                        self->pSelectedFileNode->name);
            ShowOkCancelModalDialog(msgBuf, 1, kFileModalCallback_00508c90); // 0x005081b1-0x005081b6
            return;                                        // 0x005081c4
        }
        CFortYardScreen_LoadFortressFileIntoYard(          // chk==1: 0x005081c5-0x005081d0
            g_pGameModeState_5b78d0,                       // ECX = [0x5b78d0] (yard screen)
            g_szFilePath_5bd50c);                     // file path buffer
        return;                                            // 0x005081de
    }
    case 2: {                                              // options / savegame load (caseD_2, 0x005081df)
        if (CRT_stricmp(self->ext, kStrSavExt_56e90c /* ".sav" */) == 0) { // 0x005081e2
            if (SaveGame_CheckSaveFileValid((const char *)self->pActiveFileInfo + 4) != 0)
                break;                                     // 0x00508204 JNZ end (valid -> done)
            Mouse_FlushEvents();    // 0x0050820a MOV ECX,0x5b9cdc -> CALL 0x0050820f
            CRT_sprintf(msgBuf, kStrWrongVersion_56e8e4,  // 0x00508224
                        self->pSelectedFileNode->name);
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x0050824e
        }
        if (CRT_stricmp(self->ext, kStrExtStr_56c8c0) == 0) { // 0x00508258
            if (Options_Load(g_OptionsEdit_5ef1b0,         // 0x00508268-0x0050827c
                             (const char *)self->pActiveFileInfo + 4) != 0) {
                memcpy(g_OptionsLive_5ef048, g_OptionsEdit_5ef1b0, 0x55 * 4); // REP MOVSD 0x00508280-0x0050828f
                MenuPage_InvokeAllCallbacksRecursive(g_pOptionsPage_5ef318); // 0x00508291-0x00508297 no guard
                return;                                    // 0x005082a5
            }
            CRT_sprintf(msgBuf, kStrWrongVersion_56e8e4,  // 0x005082a6-0x005082b5
                        g_szFortName_5bd60c);
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x005082d9
        }
        break;
    }
    case 0xe:                                              // campaign savegame (caseD_e, 0x005082da)
        if (CRT_stricmp(self->ext, kStrSavExt_56e90c) != 0)
            break;                                         // 0x005082ed JNZ end
        if (SaveGame_CheckSaveFileValid((const char *)self->pActiveFileInfo + 4) != 0)
            break;                                         // 0x005082ff JNZ end
        Mouse_FlushEvents();        // 0x00508301 MOV ECX,0x5b9cdc -> CALL 0x00508306
        CRT_sprintf(msgBuf, kStrWrongVersion_56e8e4,      // 0x0050831b
                    self->pSelectedFileNode->name);
        ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70); // then 0x0050833c
        break;
    default:
        break;                                             // 0x0050833c
    }
}                                                          // 0x00508345 RET
RE_REPLACE_SIG(0x00507f40, CFileDialogScreen_ExecuteFileLoad, "dialog", "81ec800000");

// ---------------------------------------------------------------------------
// 0x00508370  CFileDialogScreen_ExecuteFileSave
// thiscall ECX=self, plain RET. Dispatch on (int8_t)kind by subtraction chain
// (0x0050837c-0x00508395): kind 2 -> 0x005084fc, kind 4 -> 0x005084aa,
// kind 14 -> 0x0050839b, everything else -> end (0x00508696).
// Corrections to the reply, proven in the asm:
//  - the savegame tail at 0x00508602 frees g_pSaveGameManager UNCONDITIONALLY
//    and does NOT clear the global (unlike ExecuteFileLoad 0x0050806f);
//  - kind 4 argument order: PUSH 0x005bd50c first at 0x005084b0, PUSH 0x005bd60c
//    second at 0x005084b5 -> cdecl (fortName = 0x005bd60c, filePath =
//    0x005bd50c) matching screens.cpp:1776 (the reply has them swapped);
//  - kind 2's ".str" test is an INLINE CASE-SENSITIVE strcmp
//    (0x0050861b-0x00508650), while ExecuteFileLoad's ".str" test at
//    0x00508258 uses CRT_stricmp - keep the asymmetry.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFileDialogScreen_ExecuteFileSave(CFileDialogScreen *self) {
    char msgBuf[128];                                      // SUB ESP,0x80; buffer ESP+0x10/0x14
    switch ((int8_t)self->kind) {                          // 0x0050837c
    case 14: {                                             // 0x0050839b
        if (CRT_stricmp(self->ext, kStrExtFor_5678c0 /* ".for" */) == 0) { // 0x005083a4
            void *fort = *(void **)g_pCameraController_5bde80;               // 0x005083b4-0x005083c6
            strcpy((char *)fort + 0x2ed,                   // 0x005083d3-0x005083e9
                   (const char *)self->pActiveFileInfo + 0x104);
            if (Fortress_SaveFortFile(fort,                // 0x005083eb-0x00508404
                                      (const char *)self->pActiveFileInfo + 4) != 0)
                break;                                     // saved -> end (0x00508696)
            CRT_sprintf(msgBuf, kStrCannotBeWritten_56e914   // 0x00508413 "%s cannot be written."
                        , g_szFortName_5bd60c);
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x0050843e
        }
        if (CRT_stricmp(self->ext, kStrSavExt_56e90c /* ".sav" */) != 0)
            break;                                         // 0x00508452 JNZ end
        {
            void *mgr = Mem_Alloc(0x74);                 // 0x00508458-0x0050845f
            g_pSaveGameManager = mgr;                      // 0x0050845f
            if (Savegame_Save(mgr,                         // 0x00508464-0x0050847a
                              (const char *)self->pActiveFileInfo + 4) == 0) {
                CRT_sprintf(msgBuf, kStrCannotBeWritten_56e914, // 0x00508489
                            g_szFortName_5bd60c);
                ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70); // 0x005084a5 JMP 0x005085fd
            }
            Mem_Free(g_pSaveGameManager);                // 0x00508602-0x0050860d unconditional
            return;                                        // 0x0050861a; global NOT cleared
        }
    }
    case 4:                                                // yard fort save (0x005084aa)
        if (CFortYardScreen_SaveFortressFileFromYard(
                g_pGameModeState_5b78d0,                   // ECX = [0x5b78d0]
                g_szFortName_5bd60c,                  // fortName (2nd push 0x005084b5)
                g_szFilePath_5bd50c) != 0)            // filePath (1st push 0x005084b0)
            break;                                         // 0x005084c1 JNZ end
        CRT_sprintf(msgBuf, kStrCannotBeWritten_56e914,      // 0x005084d0
                    g_szFortName_5bd60c);
        ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
        return;                                            // 0x005084fb
    case 2: {                                              // 0x005084fc
        if (CRT_stricmp(self->ext, kStrExtFor_5678c0 /* ".for" */) == 0) { // 0x00508505
            void *fort = *(void **)g_pCameraController_5bde80;               // 0x00508515-0x0050852b
            strcpy((char *)fort + 0x2ed,                   // 0x00508533-0x00508549
                   (const char *)self->pActiveFileInfo + 0x104);
            if (Fortress_SaveFortFile(fort,                // 0x0050854b-0x00508564
                                      (const char *)self->pActiveFileInfo + 4) != 0)
                break;                                     // saved -> end
            CRT_sprintf(msgBuf, kStrCannotBeWritten_56e914,  // 0x00508573
                        g_szFortName_5bd60c);
            ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            return;                                        // 0x0050859e
        }
        if (CRT_stricmp(self->ext, kStrSavExt_56e90c /* ".sav" */) == 0) { // 0x005085a8
            void *mgr = Mem_Alloc(0x74);                 // 0x005085b4-0x005085bb
            g_pSaveGameManager = mgr;
            if (Savegame_Save(mgr,                         // 0x005085c0-0x005085d6
                              (const char *)self->pActiveFileInfo + 4) == 0) {
                CRT_sprintf(msgBuf, kStrCannotBeWritten_56e914, // 0x005085e1
                            g_szFortName_5bd60c);
                ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70); // 0x005085fd
            }
            Mem_Free(g_pSaveGameManager);                // 0x00508602-0x0050860d
            return;                                        // 0x0050861a; global NOT cleared
        }
        if (strcmp(self->ext, kStrExtStr_56c8c0) == 0) { // inline CASE-SENSITIVE 0x0050861b-0x00508650
            if (Options_Save(g_OptionsEdit_5ef1b0,         // 0x00508654-0x00508668
                             (const char *)self->pActiveFileInfo + 4) == 0) {
                CRT_sprintf(msgBuf, kStrCannotBeWritten_56e914, // 0x00508675
                            g_szFortName_5bd60c);
                ShowOkModalDialog(msgBuf, 1, kFileModalCallback_00508c70);
            }
        }
        return;                                            // 0x00508696
    }
    default:
        return;                                            // 0x00508696
    }
}                                                          // 0x005086a0 RET
RE_REPLACE_SIG(0x00508370, CFileDialogScreen_ExecuteFileSave, "dialog", "81ec800000");
