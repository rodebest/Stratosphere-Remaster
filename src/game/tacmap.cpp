// I33 chunk 1 (session 104): M048_reply functions integrated into the tactical-map
// translation unit. 12 functions: three main-menu scalar deleting destructors, the whole
// CSubMenuPopup popup (Play Game menuId 0x12 / Tutorial menuId 0x14) and
// CTacticalMapScreen_Construct. The other 13 M048 functions (0x0050c3b0..0x0050e2e0)
// follow in later chunks; the popup is rebuilt here because the task order puts the
// tactical-map file first and the popup shares its headers.
//
// All bodies re-read from decomp/strat_all.asm 345531..346850 (0x0050b320..0x0050c3ad)
// in this session; every address below was in that output or in Ghidra output shown this
// session (the two exitCode jump tables 0x0050be44/0x0050be54).
//
// Notable faithful quirks (kept as in the original):
// - 0x0050bbc0 ProcessInput: the "Tutorial item 2" disable (sel==2 && menuId==0x14) is a
//   shared tail check at 0x0050bcbf reachable from BOTH the CD-gate branch (JNZ at
//   0x0050bcaa) and the CD-ready branch (fallthrough at 0x0050bcbd); the M048 reply had
//   put it in an exclusive else-branch. The AI audit flagged this; the asm confirms it.
// - 0x0050be70 case 4: when Mem_Alloc(0x3e4) fails, [0x005bb3f8] is zeroed and the
//   original then stores byte [EAX+0x22]=1 with EAX=0 (0x0050bf56) - a guaranteed fault.
//   Rebuilt as the same unconditional store; flagged for the runtime gate (no selftest).
// - 0x0050bc8c/0x0050bd70 read int32 [0x00574b24] (menu.cpp g_hasCdCheck) as the CD
//   requirement flag together with g_cdRomDriveReady_5f00bc.
// - 0x0050be70 case 0 writes [g_pMenuBg_5bc4ac + 4] with no NULL check (0x0050bec8).
#include "../core/re.h"

#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>   // getenv (STRAT_RE_TRACE_POPUP)

#include "tacmap.h"
#include "dx_raw.h"   // DDBLTFX_Min
#include "cursor.h"   // CSoftwareCursorManager/CCursorSprite fields, FixedToPixel,
                      // AdvanceAnimation, SaveUnderAndDraw, imp_timeGetTime, DDSurf_Blt
#include "strat.h"    // Mem_Alloc / Mem_Free
#include "x87.h"      // ld / x87_ftol (0x0050e6c0 rebuild, I34 chunk)
#include "menu_widgets.h"  // UiSkin (*0x5bda78) with arrowA/arrowB (0x0050f780 scroll
#include "../data/globals.h"
                           // arrows, I34 chunk 3). Its CFontManager_*/BlitTransparentTo/
                           // FM_GetLeftPress RE_FUNC defines are overridden below by
                           // this TU's equivalent ones (redefinition warnings are noise).

// ---------------------------------------------------------------------------
// Globals (canonical names shared with menu.cpp/screens.cpp/dialogs.cpp/input.h).
// CMouseHookManager: the instance lives AT 0x005b9cdc (call sites use the immediate,
// e.g. 0x0050bc34 MOV ECX,0x5b9cdc) - not a pointer stored there.

// ---------------------------------------------------------------------------
// Original functions not rebuilt (or rebuilt in other TUs - call the VA).
#define CMainMenuButton_Destruct      RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00509650)          // RET 0 (menu.cpp:5819)
#define MenuEngine_Destruct           RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e9f10)          // RET 0 (menu.cpp:2956)
#define CMainMenuBackground_Destruct  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00508f60)          // RET 0 (menu.cpp:5426)
#define ResetAllMainMenuButtons       RE_FUNC(void (__cdecl *)(void), 0x00509f80)                             // no args at 0x0050bed7
#define RenderMainMenuScreen          RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00509350)          // RET 0; ECX=[0x005fe230] at 0x0050bedc
#define FM_GetLeftPress               RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1760) // RET 0xc, out ptrs nullable
#define CursorGallery_SetCursorStyle  RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030)     // RET 4
#define SoundPlayChannel               RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)     // RET 4
// (canonical names = font.cpp's rebuilt 0x004ff140/0x004ffc10)
#define CFontManager_SelectAndLoadFont RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, uint8_t), 0x004ff140)  // RET 4
#define CFontManager_DrawTextLine     RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *, void *, int, int, int, int), 0x004ffc10) // RET 0x18
#define CFontManager_GetStringWidth   RE_FUNC(int (__attribute__((thiscall)) *)(void *, char *), 0x00500550) // RET 4 (dialogs.cpp:806; rebuilt in font.cpp)
#define CFontManager_GetStringMaxHeight RE_FUNC(int (__attribute__((thiscall)) *)(void *, char *), 0x005005d0) // RET 4 (0x0050f263, no ADD ESP; rebuilt in font.cpp:1559; caller uses MOVSX of AX)
#define CFontManager_DrawWrappedTextBox RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *text, void *surface, RECT bounds, int flags), 0x00500370) // RECT by value, RET 0x1c (dialogs.cpp:122; rebuilt in font.cpp)
// P at [0x005b7e3c] is char ***: P[tableIdx] is a char* array (0x0050f249 MOV ECX,[EAX+EDX*4]),
// and P[tableIdx][k] is a string (0x0050f24c/0x0050f18c second [..]). k=0 is the world/objectives
// title; k=4+i is objective i's text (0x0050f18c [.. +EDI*4+0x10], 0x10 = element 4).
#define CSpriteSurface_Ctor           RE_FUNC(CSpriteSurface *(__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502ef0) // RET 0
#define CSpriteSurface_Dtor           RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502f30)              // RET 0
#define CSpriteSurface_BlitTransparentTo RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *, void *), 0x00503550)  // RET 4
#define CAnimatedSprite_Init          RE_FUNC(void (__attribute__((thiscall)) *)(CAnimatedSprite *), 0x005035f0) // RET 0
#define SpriteSheet_Load3             RE_FUNC(int (__attribute__((thiscall)) *)(CSpriteSurface *, int, uint32_t, int), 0x00502f80) // RET 0xc
#define File_ResolveAssetPath         RE_FUNC(void (__attribute__((fastcall)) *)(char *out_path, const char *name, const void *search_paths, const void *extensions), 0x004d3f90) // RET 8 (dialogs.cpp:113)
#define CDaveArchive_OpenAndReadDirectory RE_FUNC(void (__attribute__((fastcall)) *)(void *path, void *archive), 0x004fd830) // ECX/EDX, RET 0 (screens.cpp:518)
#define CDaveArchive_FreeAllLoadedChunks  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fe570) // RET 0; this = 0x005bb2b8 immediate at 0x0050b7be
#define DimSurfaceRect50Percent       RE_FUNC(void (__attribute__((fastcall)) *)(void *, RECT *), 0x00501dd0) // rebuilt in image_util.cpp:906
#define CChronicleScreen_Ctor         RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004fadb0) // RET 0, returns this (screens.cpp:3079; CALL 0x004fadb0 at 0x0050bf35)
#define CMultiplayerSetupScreen_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0050ff50) // RET 8 (0x0050bfc4 PUSH 0; PUSH -1)
#define CMultiplayerSetupScreen_Destruct  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00510970) // RET 0 (0x0050bf9a)
#define CNetLobbyStateMachine_ResetState  RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0041ae00) // RET 0: MOV EAX,ECX; MOV byte[EAX],1; RET (0x0050c044)
#define CFileDialogScreen_Construct   RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int, const char *, int, int), 0x00504ed0) // RET 0x10 (menu.cpp:425)
#define CGameStatsScreen_Constructor  RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x005194d0) // RET 0 (dialogs.cpp:835)
#define CGameStatsScreen_Destructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00519560) // RET 0 (dialogs.cpp:836)
#define Hook_RegCreateKey             RE_FUNC(void (__attribute__((thiscall)) *)(void *pHandle, const char *subKey, HKEY root), 0x0041ab20) // RET 8; rebuilt in registry_fixes.cpp (registry_fix.h:4)
#define CRegistryKey_SetValue         RE_FUNC(void (__attribute__((thiscall)) *)(void *pHandle, const char *name, DWORD type, void *data, DWORD size), 0x0041ab80) // RET 0x10 (0x0050beb4, no ADD ESP)
#define CRegistryKey_Close            RE_FUNC(void (__attribute__((thiscall)) *)(void *pHandle), 0x0041ab60) // RET 0 (0x0050bebd)
// ---------------------------------------------------------------------------
// I33 chunk 2 (session 105): declarations for 0x0050c3b0..0x0050e110.
// All bodies re-read from decomp/strat_all.asm 346809..349330 THIS session;
// asm addresses in the comments below come from those reads.
// Rebuilt later in THIS file (called from Construct and from each other):
void __attribute__((thiscall)) CTacticalMapScreen_Destruct(CTacticalMapScreen *self);                   // 0x0050c3b0
void __attribute__((thiscall)) CTacticalMapScreen_InitializeAssetsAndLayout(CTacticalMapScreen *self); // 0x0050c510
void __attribute__((thiscall)) CTacticalMapScreen_LoadWorldMapBackground(CTacticalMapScreen *self);    // 0x0050cae0

// Globals (canonical spellings shared with menu.cpp/dialogs.cpp/font.cpp/
// screens.cpp/globals.h; each TU re-declares its own RE_GLOBAL view).

// Original functions not rebuilt (or rebuilt in other TUs - call the VA).
// M127d-4: the old CAnimatedSprite_dtor RE_FUNC(0x00503610) - 0x00503610 holds
// E9 DB 02 00 00 = JMP 0x005038f0 (asm.py 2026-11-15), the thunk of the function
// rebuilt in sprite.cpp as CAnimatedSprite_ReleaseAllFrames (RE_REPLACE_SIG 0x005038f0).
#define CAnimatedSprite_ReleaseAllFrames RE_FUNC(void (__attribute__((thiscall)) *)(CAnimatedSprite *), 0x005038f0) // RET 0
#define CFogOfWarSpanMap_Construct  RE_FUNC(CFogOfWarSpanMap *(__attribute__((thiscall)) *)(CFogOfWarSpanMap *, uint16_t rowCount, uint16_t startX, uint16_t endX), 0x00504010) // RET 0xc (0x0050ca59/0x0050cac0; ctor head 336707: [E+4]->+0x08, [E+8]->node x1, [E+0xc]->node x2)
#define CFogOfWarSpanMap_Destruct   RE_FUNC(void (__attribute__((thiscall)) *)(CFogOfWarSpanMap *), 0x005040d0) // RET 0 (0x0050c3c8)
#define CFogOfWarSpanMap_RevealScanlineSpan RE_FUNC(void (__attribute__((thiscall)) *)(CFogOfWarSpanMap *, int row, int startX, int endX), 0x00504140) // RET 0xc (e110 0x0050e2xx)
#define CTooltipBox_Destruct        RE_FUNC(void (__attribute__((thiscall)) *)(CTooltipBox *), 0x00504b20) // RET 0 (0x0050c441)
#define CTooltipBox_Render          RE_FUNC(void (__attribute__((thiscall)) *)(CTooltipBox *, void *surface), 0x00504b40) // RET 4
// 0x0050e6c0 REBUILT (I34 M049 chunk 1, session 112) - body at the end of this file,
// after 0x0050e2e0. RET 4 (0x0050ca27 PUSH 800.0f).
void __attribute__((thiscall)) CTacticalMapScreen_BuildRadarCircleMask(CTacticalMapScreen *self, float radius);
// 0x0050e760 REBUILT (I34 M049 chunk 1, session 112) - body at the end of this file.
// RET 8 (0x0050d023).
void __attribute__((thiscall)) CTacticalMapScreen_BlitClearRadarCircle(CTacticalMapScreen *self, int px, int py);
// 0x0050e990 REBUILT (I34 M049 chunk 1, session 112) - body at the end of this file. RET 0.
void __attribute__((thiscall)) CTacticalMapScreen_ProcessInput(CTacticalMapScreen *self);
// 0x0050ebf0 REBUILT (I34 M049 chunk 2, session 113) - body at the end of this file. RET 0.
void __attribute__((thiscall)) CTacticalMapScreen_ProcessBriefingInput(CTacticalMapScreen *self);
// 0x0050efd0 REBUILT (I34 M049 chunk 2, session 113) - body at the end of this file. RET 4.
void __attribute__((thiscall)) CTacticalMapScreen_RenderMissionObjectivesList(
    CTacticalMapScreen *self, void *pDestSurface);
// 0x0050f210 REBUILT (I34 M049 chunk 2, session 113) - body at the end of this file. RET 4.
void __attribute__((thiscall)) CTacticalMapScreen_RenderWorldTitleCentered(
    CTacticalMapScreen *self, void *pDestSurface);
// (0x0050f430/0x0050f780 rebuilt in this TU - I34 chunk 3 session 114; prototypes
// only, direct calls from d7b0 below now land in the rebuilt code)
void __attribute__((thiscall)) CTacticalMapScreen_StepBriefingOpenTransition(CTacticalMapScreen *self); // 0x0050f430, RET 0
void __attribute__((thiscall)) CTacticalMapScreen_RenderBriefingScrollArrows(CTacticalMapScreen *self, void *surface); // 0x0050f780, RET 4
// 0x0050f2c0 is only called from 0x0050f430; defined above it in VA order.
void __attribute__((thiscall)) CTacticalMapScreen_RenderBriefingTextToSurface(CTacticalMapScreen *self, void *pSurface); // 0x0050f2c0, RET 4
// 0x0050f890 REBUILT (I34 M049 chunk 4, session 115) - body at the end of this file.
// RET 0 (0x0050fd91); other caller 0x0050d62d (CTacticalMapScreen_UpdateAndRenderInGameMap
// 0x0050ce20, rebuilt at :1420 below) hits the hook.
void __attribute__((thiscall)) CTacticalMapScreen_RenderMapCalloutLabels(CTacticalMapScreen *self);
// 0x0050e2e0 is rebuilt further down in this file (I33 last chunk, session 109).
// RET 0xc (0x0050e6b4; callers 0x0050cec6/0x0050cfxx push surface,y0,y1).
void __attribute__((thiscall)) CTacticalMapScreen_RenderFogOfWarCheckerboard(
    CTacticalMapScreen *self, void *targetSurf, int32_t startRow, int32_t endRow);
#define CDirtyRectTracker_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004feb80) // RET 4 (0x0050c8c5 PUSH 0xa; EAX=this from the alloc is stored)
#define CDirtyRectTracker_Destruct  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fec50) // RET 0 (0x0050c421)
#define CDirtyRectTracker_AddDirtyRect RE_FUNC(void (__attribute__((thiscall)) *)(void *, RECT *rect, int page, RECT *srcRect), 0x004fed10) // RET 0xc
#define CDirtyRectTracker_RestoreDirtyRectsFromSurface RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *surface, int page), 0x004fee80) // RET 8
#define QuickSurfaceCreate          RE_FUNC(void *(__attribute__((fastcall)) *)(int w, int h), 0x00500bc0) // ECX=w EDX=h, RET 0 (font.cpp:1726 rebuild)
#define LockSurfaceAndGetPixelsWithDesc RE_FUNC(void *(__attribute__((fastcall)) *)(void *surface, void *desc), 0x00500b80) // ECX=surf EDX=StratSfcDesc*, RET 0, EAX=pixels (font.cpp:1703 rebuild)
#define ConvertColor1555ToNative16Bit RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint32_t), 0x00500d80) // result in AX (image_util.cpp:152 rebuild)
#define Draw16BitSolidRectClipped   RE_FUNC(void (__attribute__((fastcall)) *)(void *surface, int32_t x, int32_t y, int32_t width, int32_t height, uint16_t color), 0x00502a40) // ECX=surf EDX=x origin, y/w/h/color stack, RET 0x10 (rebuilt image_util.cpp:1440)
#define Draw8BitSolidRectClipped    RE_FUNC(void (__attribute__((fastcall)) *)(void *surface, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t color), 0x00502b40) // same shape at 8bpp, RET 0x10 (rebuilt image_util.cpp:1472)
#define CSpriteSurface_ReleaseSurface RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *), 0x00503500) // RET 0 (0x0050cb61)
#define MenuEngine_LoadBorderSpritesAndCreateSurfaces RE_FUNC(void (__attribute__((thiscall)) *)(uint8_t *engine), 0x004ea5b0) // RET 0 (0x0050c523, ECX=[0x5bda78])
#define CursorGallery_RestoreCursorBackground RE_FUNC(void (__attribute__((thiscall)) *)(void *gallery, void *surface), 0x004e7310) // RET 4 (menu.cpp:211)
#define Sound_Stop                  RE_FUNC(void (__attribute__((thiscall)) *)(void *sndMgr, void *pStream), 0x00520a60) // RET 4 (menu.cpp:5630; the d7b0 epilogue POPx3/ADD ESP,0x8 at 0x0050d7fa..0x0050d800 balances only if the callee pops the PUSHed slot)
#define Sound_DestroyStream         RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520bb0) // RET 4
#define FastMath_Cos                RE_FUNC(float (__attribute__((stdcall)) *)(float angle), 0x004ada30) // RET 4 (integer degree table)
#define Draw16BitMapMarkerIcon      RE_FUNC(void (__attribute__((fastcall)) *)(void *surface, int x, int y, int icon, int color), 0x005027b0) // ECX=surf EDX=x, RET 0xc
#define Draw8BitMapMarkerIcon       RE_FUNC(void (__attribute__((fastcall)) *)(void *surface, int x, int y, int icon, int color), 0x00502920) // ECX=surf EDX=x, RET 0xc
#define SpawnPoints_Fill            RE_FUNC(void (__attribute__((fastcall)) *)(int worldId, int entryVal, void *outBuf, int count, RECT *rect), 0x00459a30) // ECX=[lvl+8] EDX=[lvl+0xc]; stack out, max, arg3 (world_editor.cpp:1051); RET 0xc (0x0050cdd8)
#define FM_ClearMouse               RE_FUNC(int (__cdecl *)(void), 0x004e19e0) // screens.cpp:479 (fastmouse.cpp rebuild)
#define CInputMapper_WasKeyPressed  RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t nKey, int bUseRemap), 0x004e4780) // input.cpp:512 rebuild; CL=key EDX=remap flag (menu.cpp:416)
#define Tooltip_DestroyHover        RE_FUNC(void (__cdecl *)(void), 0x004e90a0) // screens.cpp:536
#define Tooltip_UpdateHover         RE_FUNC(int32_t (__fastcall *)(int32_t id, int32_t forceHide, const char *text, const int32_t *bounds), 0x004e90d0) // screens.cpp:482, RET 8
// 0x0048b960 REBUILT in world.cpp (I89 chunk 3) as CRadarDisplay_UpdateEffective-
// RangeAndScale: the old "name hypothesis" CRadarDisplay_UpdateEffectiveRangeAndScale is replaced by the
// canonical name; this alias keeps calling the (now hooked) VA.
#define CRadarDisplay_UpdateEffectiveRangeAndScale \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint8_t), 0x0048b960) // RET 4; reads [[0x5bde80]], FSTP [this+0x28]

// .rdata constants used below (all seen as immediates in the asm of this chunk):

// .rdata floats used by chunk 2 (values verified with Ghidra read_memory of
// 0x0053db78..0x0053dba8 earlier THIS session). Referenced as memory operands in
// the original, so we do the same: reading the VA keeps the C build bit-identical
// to the FMUL/FCOM immediates in the asm.

// Data tables (all seen as indexed memory operands in this chunk's asm):
// - per-world entry at 0x00558640 + worldId*0x1c: +0x00 X scale float,
//   +0x04 Y scale float, +0x08 originX int16, +0x0a originY int16
//   (0x0050cc4d FMUL [ECX*0x4+0x558644] with ECX = worldId*7 -> stride 0x1c;
//   layout confirmed with Ghidra read_memory of the table this session).
#define WORLD_SCALE_X(w)   (*(const float *)(WORLD_TBL_558640 + (w) * 0x1c + 0x00))
#define WORLD_SCALE_Y(w)   (*(const float *)(WORLD_TBL_558640 + (w) * 0x1c + 0x04))
#define WORLD_ORIGIN_X(w)  (*(const int16_t *)(WORLD_TBL_558640 + (w) * 0x1c + 0x08))
#define WORLD_ORIGIN_Y(w)  (*(const int16_t *)(WORLD_TBL_558640 + (w) * 0x1c + 0x0a))
// - level table 0x0056d670, stride 0x18 indexed by g_wCurrentBiomeId*3*8
//   (0x0050caea LEA *3 then [EAX*8+0x56d678]): entry+0x08 worldId, entry+0x0c
//   small value passed to SpawnPoints_Fill (0x0050cdc7/0x0050cdd5).
// - fortress-direction blip tables (db40; addresses seen as base operands,
//   contents read this session with Ghidra read_memory 0x0056eae0..0x0056ebd0):
//   shape 1: X int[12] @0x0056eae0, Y int[12] @0x0056eb10, flag int[12] @0x0056eb40;
//   shape 2: X int[5] @0x0056eb70, Y int[5] @0x0056eb88, flag int[5] @0x0056eba0.
// CDaveArchive instance whose address the map screen's sprite loads pass as a
// plain immediate (PUSH 0x5ba198 at 0x0050c543 etc.).
#define ARCHIVE_5ba198     ((uint32_t)(uintptr_t)0x005ba198)

// {void *data; int32_t count; int32_t elemSize} header of the three radar
// arrays; the slot pattern in ce20/db40 is MSVC's inlined bounds test
// `idx < count ? &data[idx] : 0` (negative indices branch to 0x0050d7a0, which
// repeats the same test).
struct ArrHdr {
    void    *data;      // +0x00
    int32_t  count;     // +0x04
    int32_t  elemSize;  // +0x08
};

// COM-style Release on a bare surface: MOV ECX,[surf]; PUSH surf; CALL [ECX+0x08]
// (0x0050c478-0x0050c47b) -> stdcall(void* surf), RET 4.
static inline void Sfc_Release(void *surface)
{
    ((void (__attribute__((stdcall)) *)(void *))((*(void ***)surface)[0x08 / 4]))(surface);
}

// ---------------------------------------------------------------------------
// 0x0050b320: scalar deleting destructor for the CMainMenuButton rebuilt at
// 0x00509650. PUSH ESI; MOV ESI,ECX; CALL 0x00509650; TEST byte [ESP+8],1;
// PUSH ESI; CALL Mem_Free 0x00523220; ADD ESP,4; MOV EAX,ESI (0x0050b338);
// POP ESI; RET 4 (asm 345531..345543). MSVC scalar deleting destructors RETURN
// this in EAX: the original callers (e.g. the dtor sites at 0x0050ab46/79/90)
// rely on it, so return self.
void *__attribute__((thiscall)) CMainMenuButton_ScalarDeletingDestructor(void *self, int deleteFlag)
{
    CMainMenuButton_Destruct(self);
    if (deleteFlag & 1)
        Mem_Free(self);
    return self; // MOV EAX,ESI at 0x0050b338
}
RE_REPLACE_SIG(0x0050b320, CMainMenuButton_ScalarDeletingDestructor, "tacmap", "568bf1e828");

// 0x0050b340: same pattern for MenuEngine_Destruct 0x004e9f10 (asm 345545..345557);
// MOV EAX,ESI at 0x0050b358 -> returns self (asm re-read this session).
void *__attribute__((thiscall)) CMenuEngine_ScalarDeletingDestructor(void *self, int deleteFlag)
{
    MenuEngine_Destruct(self);
    if (deleteFlag & 1)
        Mem_Free(self);
    return self; // MOV EAX,ESI at 0x0050b358
}
RE_REPLACE_SIG(0x0050b340, CMenuEngine_ScalarDeletingDestructor, "tacmap", "568bf1e8c8");

// 0x0050b360: same pattern for CMainMenuBackground_Destruct 0x00508f60 (asm 345559..345571);
// MOV EAX,ESI at 0x0050b378 -> returns self (asm re-read this session).
void *__attribute__((thiscall)) CMainMenuBackground_ScalarDeletingDestructor(void *self, int deleteFlag)
{
    CMainMenuBackground_Destruct(self);
    if (deleteFlag & 1)
        Mem_Free(self);
    return self; // MOV EAX,ESI at 0x0050b378
}
RE_REPLACE_SIG(0x0050b360, CMainMenuBackground_ScalarDeletingDestructor, "tacmap", "568bf1e8f8");

// ---------------------------------------------------------------------------
// 0x0050b520: CSubMenuPopup constructor (thiscall ECX=self, int32 menuId stack, RET 4,
// returns this). Loads frame 1 of the background sheet from the DAVE archive after
// resolving "rdata\FileHi16.blk", then deep-copies itemCount strings out of
// g_pMenuTooltipStrings_5ba2e8[menuId] (asm 345639..345692; the SCASB/MOVSD pair is the
// inlined strlen+memcpy of the CRT).
CSubMenuPopup *__attribute__((thiscall)) CSubMenuPopup_Construct(CSubMenuPopup *self, int32_t menuId)
{
    char pathbuf[0x10c]; // SUB ESP,0x10c at 0x0050b520; the dir table is buf+0..8
                         // (0x0050b552..0x0050b562, passed as search_paths 0x0050b53d/48)
                         // and the out path is buf+0xc (ECX = LEA [ESP+0x24] at 0x0050b54e
                         // after 2 pushes), the same buf+0xc later opened at 0x0050b573.
    const char **dirs = (const char **)pathbuf;
    dirs[0] = ADDR_DIR0_559d00;
    dirs[1] = ADDR_DIR1_559cf8;
    dirs[2] = 0;

    CSpriteSurface_Ctor(&self->surface);                       // 0x00502ef0 at 0x0050b531
    self->menuId = menuId;                                     // 0x0050b566 (before the resolve call)
    File_ResolveAssetPath(pathbuf + 0xc, kStrFileHi16Blk_56de14, dirs, g_ExtListBuf_5d49b8); // 0x004d3f90
    CDaveArchive_OpenAndReadDirectory(pathbuf + 0xc, g_daveArchive); // 0x004fd830 at 0x0050b577 (ECX = buffer + 0xc)
    SpriteSheet_Load3(&self->surface, 1, 0x005bb2b8, 0);       // 0x00502f80 at 0x0050b586

    self->state = 1;                                           // 0x0050b58e
    self->selectedIndex = -1;                                  // 0x0050b595
    self->exitCode = 0;                                        // 0x0050b59c
    if (menuId == 0x12)
        self->itemCount = 7;                                   // 0x0050b5af
    else if (menuId == 0x14)
        self->itemCount = 4;                                   // 0x0050b5a6
    // other menuIds: itemCount is never written here (faithful).

    self->itemTexts = (char **)Mem_Alloc(self->itemCount << 2); // 0x0050b5bd
    for (int32_t i = 0; i < self->itemCount; ++i) {            // 0x0050b5cf loop
        char *src = g_pMenuTooltipStrings_5ba2e8[menuId][i];
        size_t len = strlen(src) + 1;                          // SCASB strlen 0x0050b5e3
        char *dst = (char *)Mem_Alloc(len);                  // 0x0050b5e8
        self->itemTexts[i] = dst;                              // stored 0x0050b5f3 before the copy
        memcpy(dst, src, len);                                 // MOVSD/MOVSB 0x0050b61c
    }

    self->itemX = 0x13c;                                       // 0x0050b62b
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);              // 0x004ff140 at 0x0050b63a
    uint8_t *fm = (uint8_t *)g_pFontManager_5b7e50;
    int32_t h = (int8_t)*(uint8_t *)(*(uint32_t *)(fm + 8) + 0x21d); // MOVSX 0x0050b64a
    self->itemSpacing = h + (h >> 1);                          // 0x0050b664 (SAR 1)
    int32_t total = self->itemCount * self->itemSpacing;       // IMUL 0x0050b65f
    self->top = ((0xe7 - total) >> 1) + 0x8e;                  // 0x0050b677..0x0050b67f
    self->itemsRect.left = 0x9a;                               // 0x0050b669
    self->itemsRect.top = self->top;                           // 0x0050b685
    self->itemsRect.right = 0x1df;                             // 0x0050b670
    self->itemsRect.bottom = self->top + total;                // 0x0050b682
    return self;                                               // 0x0050b688 RET 4
}
RE_REPLACE_SIG(0x0050b520, CSubMenuPopup_Construct, "tacmap", "81ec0c0100");

// Forward declarations of the popup methods (all rebuilt in this file below).
static void  __attribute__((thiscall)) CSubMenuPopup_DimScreenAndInitTransition(CSubMenuPopup *self);
static uint8_t __attribute__((thiscall)) CSubMenuPopup_StepOpenTransition(CSubMenuPopup *self);
static void  __attribute__((thiscall)) CSubMenuPopup_ProcessInput(CSubMenuPopup *self);
static void  __attribute__((thiscall)) CSubMenuPopup_RenderMenuItems(CSubMenuPopup *self);
static void  __attribute__((thiscall)) CSubMenuPopup_MapSelectionToActionID(CSubMenuPopup *self);
static void  __attribute__((thiscall)) CSubMenuPopup_ExecuteSelectedAction(CSubMenuPopup *self);

// ---------------------------------------------------------------------------
// 0x0050b6a0: popup tick (thiscall, RET 0). Switch on signed byte state (+0x20),
// states >4 and negative return (JA at 0x0050b6ac on a MOVSX value). Jump table
// 0x0050b7e8 order 1,2,3,4,0 (asm 345758..345890).
void __attribute__((thiscall)) CSubMenuPopup_UpdateAndRender(CSubMenuPopup *self)
{
    switch ((int8_t)self->state) {
    case 1:
        CSubMenuPopup_DimScreenAndInitTransition(self);        // 0x0050b800
        self->state = 2;
        return;
    case 2:
        if (!CSubMenuPopup_StepOpenTransition(self))           // AL==0 -> return
            return;
        self->state = 3;
        return;
    case 3:
        self->mouseZonePrev = self->mouseZone;                 // 0x0050b6df..e2
        {
            int32_t mx = g_CursorX_5b7874, my = g_CursorY_5b7878;
            const RECT *rd = &self->surface.rcDest;            // popup +0x70..0x7c
            if (mx < rd->left || mx > rd->right || my < rd->top || my > rd->bottom)
                self->mouseZone = 0;                           // 0x0050b726 (strict inside)
            else if (mx <= self->itemsRect.left || mx >= self->itemsRect.right ||
                     my <= self->itemsRect.top  || my >= self->itemsRect.bottom)
                self->mouseZone = 2;                           // 0x0050b720 (inclusive edges)
            else
                self->mouseZone = 1;                           // 0x0050b71a
        }
        if (self->frameCount < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) // 0x0050b735
            CSpriteSurface_BlitTransparentTo(&self->surface, g_pBackBuffer_5fe230); // 0x00503550
        ++self->frameCount;                                    // 0x0050b74e (unconditional)
        CSubMenuPopup_ProcessInput(self);                      // 0x0050bbc0
        CSubMenuPopup_RenderMenuItems(self);                   // 0x0050bd50
        return;
    case 4:
        self->state = 0;                                       // 0x0050b761
        return;
    case 0:
        CSubMenuPopup_ExecuteSelectedAction(self);             // 0x0050be70
        {
            CSubMenuPopup *p = (CSubMenuPopup *)g_pSubMenuPopup_5b7590; // read fresh, 0x0050b770
            if (!p)
                return;
            for (int32_t i = 0; i < p->itemCount; ++i) {       // 0x0050b783
                if (p->itemTexts[i]) {
                    Mem_Free(p->itemTexts[i]);
                    p->itemTexts[i] = 0;
                }
            }
            if (p->itemTexts) {                                // 0x0050b7a7
                Mem_Free(p->itemTexts);
                p->itemTexts = 0;
            }
            CDaveArchive_FreeAllLoadedChunks(g_daveArchive); // 0x004fe570 at 0x0050b7c3 (this = VA)
            CSpriteSurface_Dtor(&p->surface);                  // 0x00502f30
            Mem_Free(p);
            g_pSubMenuPopup_5b7590 = 0;                        // 0x0050b7d9
        }
        return;
    default:
        return;
    }
}
RE_REPLACE_SIG(0x0050b6a0, CSubMenuPopup_UpdateAndRender, "tacmap", "53568bf157");

// ---------------------------------------------------------------------------
// 0x0050b800: draw the dimmed iris background and seed the transition (thiscall, RET 0,
// 0x20 local frame; asm 345891..346116). Pass 1 (cursor VISIBLE, [mgr+0x58]!=1) hides
// the software cursor and redraws the surface without it; the dim, the DAVE-free blit,
// the (screen-center)/10 iris deltas, then pass 2 shows the cursor again with its
// frame loop advanced by wall-clock time.
static void __attribute__((thiscall)) CSubMenuPopup_DimScreenAndInitTransition(CSubMenuPopup *self)
{
    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager;    // [0x00574be0], 0x0050b807
    if (mgr) {
        if (mgr->bCursorHidden != 1) {                         // 0x0050b81f CMP ECX,1 JZ skip
            mgr->bCursorHidden = 1;                            // 0x0050b829
            EnterCriticalSection(&mgr->csLock);                // IAT [0x0060058c]
            mgr->nLastPixelX = -1;                             // 0x0050b83c
            int32_t px = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedX); // 0x00428220
            int32_t py = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedY); // 0x00428220 at 0x0050b854
            int changed = 0;
            if (mgr->pActiveCursor)                            // [mgr+0x5c], 0x0050b859
                changed = CSoftwareCursorSprite_AdvanceAnimation(mgr->pActiveCursor); // 0x00428470
            if (changed || mgr->nLastPixelX != px || mgr->nLastPixelY != py) { // 0x0050b86d
                CSoftwareCursorManager_SaveUnderAndDraw(mgr, mgr->pPrimarySurface, 1, 1); // 0x00427e10
                mgr->nLastPixelX = px;
                mgr->nLastPixelY = py;
            }
            LeaveCriticalSection(&mgr->csLock);                // IAT [0x00600618]
        }
    }

    DimSurfaceRect50Percent(g_pBackBuffer_5fe230, g_pScreenRect_5b9e60); // 0x00501dd0 at 0x0050b8a9
    if (g_nDrawPage_5b7bd4 == 2)                               // 0x0050b8ae
        DDSurf_Blt((IDirectDrawSurface2 *)g_pPrimarySurface_5fe22c, g_pScreenRect_5b9e60,
                   (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, g_pScreenRect_5b9e60,
                   0x01000000 /*DDBLT_WAIT*/, 0);              // vtbl +0x14 at 0x0050b8d7

    self->frameCount = 0;                                      // 0x0050b8df
    self->stepCount = 0;                                       // 0x0050b925
    int32_t midX = (int32_t)g_nScreenWidth_5b75e0 >> 1;        // MOVSX+SAR 0x0050b8e7
    int32_t midY = (int32_t)g_nScreenHeight_5b7834 >> 1;       // 0x0050b918/0x0050b92f
    const RECT *rd = &self->surface.rcDest;
    int32_t dL = (midX - rd->left) / 10;                       // IMUL 0x66666667 signed /10
    int32_t dR = (rd->right - midX) / 10;
    int32_t dT = (midY - rd->top) / 10;
    int32_t dB = (rd->bottom - midY) / 10;
    // x87: dL..dB computed FILD dword -> FST dword [slot] + FSTP dword [field]
    // (slots [ESP+0x18]/0x24/0x28 = E-0x18/E-0xc/E-0x8 are reloaded as 32-bit float;
    // dL's 80-bit copy stays on the FPU stack for the FSUB at 0x0050b997).
    long double ld_dL = (long double)dL;                       // FILD [ESP+0x10] 0x0050b914
    self->unk_28 = (float)ld_dL;                               // FST [ESI+0x28] 0x0050b91f (dL copy kept)
    volatile float f_dR = (float)(long double)dR;              // 0x0050b942 FILD [ESP+0x10] (slot E-0x20) / 0x0050b946 FST [ESP+0x18] (slot E-0x18)
    self->unk_30 = f_dR;                                       // FSTP [ESI+0x30] 0x0050b94a
    volatile float f_dT = (float)(long double)dT;              // 0x0050b96b FILD [ESP+0x10] (slot E-0x20) / 0x0050b96f FST [ESP+0x24] (slot E-0xc)
    self->unk_38 = f_dT;                                       // FSTP [ESI+0x38] 0x0050b973
    volatile float f_dB = (float)(long double)dB;              // 0x0050b984 FILD [ESP+0x10] (slot E-0x20) / 0x0050b988 FST [ESP+0x28] (slot E-0x8)
    self->unk_40 = f_dB;                                       // FSTP [ESI+0x40] 0x0050b98c
    long double ld_midX = (long double)midX;                   // FILD [ESP+0x14] 0x0050b98f
    volatile float f_midX = (float)ld_midX;                    // FST [ESP+0x10] 0x0050b993 (overwrites the dL int slot)
    self->unk_2c = (float)(ld_midX - ld_dL);                   // FSUB ST0,ST1 0x0050b997 / FSTP [ESI+0x2c] 0x0050b999; FSTP ST0 0x0050b99c drops dL
    self->unk_34 = (float)((long double)f_midX + (long double)f_dR); // FLD [ESP+0x10]/FADD [ESP+0x18] 0x0050b99e..0x0050b9a6 (32-bit reloads)
    long double ld_midY = (long double)midY;                   // FILD [ESP+0x1c] 0x0050b9a9, FLD ST0 dup 0x0050b9ad
    self->unk_3c = (float)(ld_midY - (long double)f_dT);       // FSUB [ESP+0x24] 0x0050b9af, FXCH 0x0050b9b3, FSTP [ESI+0x3c] 0x0050b9bb
    self->unk_44 = (float)(ld_midY + (long double)f_dB);       // FADD [ESP+0x28] 0x0050b9b5 (on the kept copy), FXCH, FSTP [ESI+0x44] 0x0050b9be

    mgr = g_pSoftwareCursorManager;                            // reload 0x0050b9c1
    if (mgr) {
        mgr->bSaveUnderBothBuffers = 1;                        // 0x0050b9ce
        mgr = g_pSoftwareCursorManager;                        // reload 0x0050b9d5
        if (mgr->bCursorHidden != 0) {                         // 0x0050b9db CMP,EBX JZ skip
            mgr->bCursorHidden = 0;                            // 0x0050b9ea (cursor visible again)
            EnterCriticalSection(&mgr->csLock);                // 0x0060058c
            mgr->nLastPixelX = -1;                             // 0x0050ba01
            int32_t px = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedX); // 0x0050ba0c
            int32_t py = CSoftwareCursorManager_FixedToPixel(mgr, mgr->nFixedY); // 0x0050ba1b
            int changed = 0;
            CCursorSprite *sp = mgr->pActiveCursor;            // 0x0050ba20
            if (sp) {
                uint32_t now = imp_timeGetTime();              // IAT [0x006007b0] at 0x0050ba2b
                while (sp->nNumFrames > 1 && now >= sp->dwNextFrameTime) { // unsigned (JA/JB chain)
                    int32_t nf = sp->nCurrentFrame + 1;        // 0x0050ba46
                    if (nf == sp->nNumFrames)
                        nf = 0;                                // wrap 0x0050ba57
                    sp->nCurrentFrame = nf;
                    sp->dwNextFrameTime += sp->dwFrameDelayMs; // 0x0050ba61..69
                    changed = 1;
                }
            }
            if (changed || mgr->nLastPixelX != px || mgr->nLastPixelY != py) { // 0x0050ba78
                CSoftwareCursorManager_SaveUnderAndDraw(mgr, mgr->pPrimarySurface, 1, 1); // 0x00427e10 at 0x0050ba9d
                mgr->nLastPixelX = px;
                mgr->nLastPixelY = py;
            }
            LeaveCriticalSection(&mgr->csLock);                // 0x0050bab5
        }
    }
    self->mouseZone = 2;                                       // 0x0050babb
}
RE_REPLACE_SIG(0x0050b800, CSubMenuPopup_DimScreenAndInitTransition, "tacmap", "83ec205355");

// ---------------------------------------------------------------------------
// 0x0050bad0: one iris-transition step (thiscall, RET 0, returns 1 when done).
// ftol(CALL 0x005283d0) the floats, clamp each edge into rcDest, 10 steps, blit the
// growing rect from the background sheet (asm 346118..346185).
static uint8_t __attribute__((thiscall)) CSubMenuPopup_StepOpenTransition(CSubMenuPopup *self)
{
    self->transitionRect.left   = (int32_t)self->unk_2c;
    if (self->transitionRect.left < self->surface.rcDest.left)   // JGE/JLE clamp chain
        self->transitionRect.left = self->surface.rcDest.left;
    self->transitionRect.right  = (int32_t)self->unk_34;
    if (self->transitionRect.right > self->surface.rcDest.right)
        self->transitionRect.right = self->surface.rcDest.right;
    self->transitionRect.top    = (int32_t)self->unk_3c;
    if (self->transitionRect.top < self->surface.rcDest.top)
        self->transitionRect.top = self->surface.rcDest.top;
    self->transitionRect.bottom = (int32_t)self->unk_44;
    if (self->transitionRect.bottom > self->surface.rcDest.bottom)
        self->transitionRect.bottom = self->surface.rcDest.bottom;

    if (++self->stepCount >= 10) {                             // 0x0050bb32
        self->transitionRect = self->surface.rcDest;           // 0x0050bb47..4f
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->transitionRect,
                   (IDirectDrawSurface2 *)(uintptr_t)self->surface.surface,
                   &self->surface.rcSrc, 0x01000000, 0);       // vtbl +0x14 at 0x0050bb60
        self->state = 3;                                       // 0x0050bb63
        self->frameCount = 0;                                  // 0x0050bb67
        return 1;
    }
    DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->transitionRect,
               (IDirectDrawSurface2 *)(uintptr_t)self->surface.surface,
               &self->surface.rcSrc, 0x01000000, 0);           // 0x0050bb90 (same blit first)
    self->unk_2c -= self->unk_28;                              // expand the iris 0x0050bb93..
    self->unk_34 += self->unk_30;
    self->unk_3c -= self->unk_38;
    self->unk_44 += self->unk_40;
    return 0;
}
RE_REPLACE_SIG(0x0050bad0, CSubMenuPopup_StepOpenTransition, "tacmap", "5355568bf1");

// ---------------------------------------------------------------------------
// 0x0050bbc0: popup input (thiscall, RET 0; asm 346187..346351). Enter combo
// (5ee5db/5ee4d3/5ee1bb, same trio as menu.cpp:3884) cancels; mouseZone 0 = click
// outside cancels, 1 = hit-test the rows, 2 = border click only plays the cue.
static void __attribute__((thiscall)) CSubMenuPopup_ProcessInput(CSubMenuPopup *self)
{
    g_bCursorStyleTouched_5bb404 = 0;                          // 0x0050bbc4
    self->selectedIndex = -1;                                  // 0x0050bbcc

    if ((g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0) { // 0x0050bbd3..
        self->state = 4;                                       // 0x0050bbfe
        if (self->menuId == 0x12)
            self->exitCode = 0;                                // 0x0050bc12
        else if (self->menuId == 0x14)
            self->exitCode = 2;                                // 0x0050bc0c
    }

    switch (self->mouseZone) {
    case 0:
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) { // 0x0050bd10 (MOV ECX,0x5b9cdc @0x0050bd0b)
            self->state = 4;                                   // 0x0050bd1c
            if (self->menuId == 0x12)
                self->exitCode = 0;                            // 0x0050bd30
            else if (self->menuId == 0x14)
                self->exitCode = 2;                            // 0x0050bd2a
        }
        break;
    case 1: {
        int32_t y = self->top + self->itemSpacing;             // 0x0050bc58..61
        for (int32_t i = 0; i < self->itemCount; ++i) {        // CMP/JL chain 0x0050bc6f
            if (g_CursorY_5b7878 < y) {                    // strict JL
                self->selectedIndex = i;
                break;
            }
            y += self->itemSpacing;
        }
        // Row disable (0x0050bc83..0x0050bcc8), as in the asm:
        // cdReady==0 && hasCd!=0 -> rows 0..2 greyed when menuId==0x12 (0x0050bca6
        // JMP to the cursor-reset tail); sel>2 skips the tail check (JNZ 0x0050bcca).
        // cdReady!=0 OR hasCd==0 -> JNZ/JZ to 0x0050bcb1: sel==5 && 0x12 greyed.
        // The sel==2 && menuId==0x14 check at 0x0050bcbf is SHARED by both branches
        // (audit fix: the reply had it in an exclusive else - see header comment).
        int disabled = 0;
        int sel = self->selectedIndex;
        if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {
            if (sel == 0 || sel == 1 || sel == 2) {
                if (self->menuId == 0x12)
                    disabled = 1;
                else if (sel == 2 && self->menuId == 0x14)
                    disabled = 1;
            }
        } else {
            if (sel == 5 && self->menuId == 0x12)
                disabled = 1;
            else if (sel == 2 && self->menuId == 0x14)
                disabled = 1;
        }
        if (!disabled) {                                       // 0x0050bcca
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);     // 0x004e7030 (sets 5bb404)
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) { // 0x0050bce2 (MOV ECX,0x5b9cdc @0x0050bcdd)
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);            // 0x005220f0 at 0x0050bcf3
                CSubMenuPopup_MapSelectionToActionID(self);    // 0x0050bdf0
                self->state = 4;                               // 0x0050bcff
            }
        }
        break;
    }
    case 2:
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0))   // 0x0050bc39 (MOV ECX,0x5b9cdc @0x0050bc34)
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);                // 0x0050bc4e (no state change)
        break;
    default:
        break;
    }

    if (g_bCursorStyleTouched_5bb404 == 0)                     // 0x0050bd34
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);         // 0x004e7030 at 0x0050bd45

    // STRAT_RE_TRACE_POPUP diagnostics (not in the original): log why the popup closed.
    static int s_trace = -1;
    if (s_trace < 0) s_trace = getenv("STRAT_RE_TRACE_POPUP") != NULL;
    if (s_trace && self->state == 4) {
        const RECT *rd = &self->surface.rcDest;
        re_log("subpopup close: menu=%d zone=%d cur=%d,%d rcDest=%ld,%ld,%ld,%ld items=%ld,%ld,%ld,%ld "
               "top=%d sp=%d n=%d sel=%d exit=%d cd=%d/%d",
               self->menuId, self->mouseZone, g_CursorX_5b7874, g_CursorY_5b7878,
               rd->left, rd->top, rd->right, rd->bottom, self->itemsRect.left, self->itemsRect.top,
               self->itemsRect.right, self->itemsRect.bottom, self->top, self->itemSpacing,
               self->itemCount, self->selectedIndex, self->exitCode,
               g_cdRomDriveReady_5f00bc, g_hasCdCheck);
    }
}
// RE_SELFTEST_SKIP(0x0050bbc0): popup input handler - the row-disable gates read the live
// CD globals [0x005f00bc]/hasCd and cursor position [0x005b7878], and the click arms call
// CursorGallery_SetCursorStyle 0x004e7030 and SoundPlayChannel 0x005220f0 on live managers.
RE_REPLACE_SIG(0x0050bbc0, CSubMenuPopup_ProcessInput, "tacmap", "55568bf1c6");

// ---------------------------------------------------------------------------
// 0x0050bd50: draw the rows (thiscall, RET 0; asm 346353..346439). Draws the ORIGINAL
// tooltip strings from [0x005ba2e8], not the deep copies. Font 4 = greyed (CD rows of
// menuId 0x12), 1 = selected, 0 = normal.
static void __attribute__((thiscall)) CSubMenuPopup_RenderMenuItems(CSubMenuPopup *self)
{
    int32_t y = self->top;                                     // 0x0050bd5a
    for (int32_t i = 0; i < self->itemCount; ++i) {
        uint8_t font;
        if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0 && i <= 2 &&
            self->menuId == 0x12)                              // 0x0050bd67..87
            font = 4;
        else
            font = (i == self->selectedIndex) ? 1 : 0;         // 0x0050bd90
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, font);       // 0x004ff140 at 0x0050bda1
        CFontManager_DrawTextLine(g_pFontManager_5b7e50,
                          g_pMenuTooltipStrings_5ba2e8[self->menuId][i], // [EAX+EDX*4]+[EDI*4] 0x0050bdb8
                          g_pBackBuffer_5fe230, self->itemX, y, 1, 0);  // 0x004ffc10, RET 0x18
        y += self->itemSpacing;                                // 0x0050bdd6
    }
}
RE_REPLACE_SIG(0x0050bd50, CSubMenuPopup_RenderMenuItems, "tacmap", "53568bf157");

// ---------------------------------------------------------------------------
// 0x0050bdf0: selection -> exitCode (thiscall, RET 0; asm 346442..346485). Unsigned
// bounds (JA): menuId 0x12 rows 0..6, menuId 0x14 rows 0..3. Jump-table values read
// from 0x0050be54/0x0050be44 (case bodies visible in the asm; tables via Ghidra
// read_memory this session).
static void __attribute__((thiscall)) CSubMenuPopup_MapSelectionToActionID(CSubMenuPopup *self)
{
    if (self->menuId == 0x12) {
        static const uint8_t codes[7] = { 5, 4, 7, 6, 1, 0, 0 }; // table @0x0050be54; entries 5 and 6
                                                                 // both point at 0x0050be3e (code 0)
        if ((uint32_t)self->selectedIndex <= 6)
            self->exitCode = codes[self->selectedIndex];
    } else if (self->menuId == 0x14) {
        static const uint8_t codes[4] = { 1, 2, 0, 3 };          // table @0x0050be44
        if ((uint32_t)self->selectedIndex <= 3)
            self->exitCode = codes[self->selectedIndex];
    }
}
RE_REPLACE_SIG(0x0050bdf0, CSubMenuPopup_MapSelectionToActionID, "tacmap", "8b410883e8");

// ---------------------------------------------------------------------------
// 0x0050be70: run the selected action (thiscall on the popup, RET 0; asm
// 346487..346720, the whole 0x0050be70..0x0050c136 range).
// switch((int8_t)self->exitCode) - CMP 7 / JA 0x0050c131 returns for >7 and for
// negatives. Jump table 0x0050c138 (objdump caseD labels 0..7). case 3 falls into
// case 2 (no RET at 0x0050bec2) falls into case 0 (no RET at 0x0050bec8): the
// Play-game path ends in "clear registry flag, stop speech, reset main menu".
static void __attribute__((thiscall)) CSubMenuPopup_ExecuteSelectedAction(CSubMenuPopup *self)
{
    int8_t code = (int8_t)self->exitCode;      // MOVSX [ECX+0x22] at 0x0050be70
    if (code < 0 || code > 7)                  // CMP EAX,7 / JA 0x0050c131
        return;
    switch (code) {
    case 3: {                                  // 0x0050be8b: "Show Tutorial Menu" = 0
        HKEY hKey = 0;                         // handle slot; Create writes it at 0x0041ab20
        Hook_RegCreateKey(&hKey, SZ_SUBKEY_PATH, (HKEY)0x80000002u); // RET 8, no ADD ESP
        uint32_t zero = 0;                     // MOV dword [ESP+0x18],EBX at 0x0050beb0
        CRegistryKey_SetValue(&hKey, SZ_SHOW_TUTMENU, 4 /*REG_DWORD*/, &zero, 4); // RET 0x10
        CRegistryKey_Close(&hKey);             // 0x0041ab60 at 0x0050beb9
        /* fall through (no RET between 0x0050bebd and 0x0050bec2) */
    }
    case 2:
        g_bSpeaking_5efd7c = 0;                // MOV byte [0x005efd7c],BL at 0x0050bec2
        /* fall through */
    case 0:                                    // 0x0050bec8: back to the main menu
        g_mainMenuSel_5bd504 = 0;              // 0x0050bece
        *(uint32_t *)(g_pMenuBg_5bc4ac + 4) = 0; // 0x0050bed4 - NO NULL check (faithful)
        ResetAllMainMenuButtons();             // 0x00509f80 at 0x0050bed7
        RenderMainMenuScreen(g_pBackBuffer_5fe230); // ECX=[0x005fe230] 0x0050bedc
        return;                                // 0x0050bee7..ec
    case 4:                                    // 0x0050beed: mission briefing (chronicle)
        g_SkipInitialScriptSlice_574b3c = 0;                    // 0x0050befb..0x0050bf0d: flags cleared
        g_IsSinglePlayerCustom_574b34 = 0;
        g_IsMultiplayer_574b38 = 0;
        g_dword_574b88 = 0;
        g_wCurrentBiomeId = 1;                 // MOV word [0x005bb400],SI (SI=1) 0x0050bf13
        g_nGameType_5b9a1c = 1;                // 0x0050bf1a
        {
            uint8_t *scr = (uint8_t *)g_pChronicle_5bb3f8;
            if (!scr) {
                scr = (uint8_t *)Mem_Alloc(0x3e4); // 0x00523420 at 0x0050bf27
                if (scr)
                    scr = (uint8_t *)CChronicleScreen_Ctor(scr); // 0x004fadb0 at 0x0050bf35 (returns this)
                g_pChronicle_5bb3f8 = scr;     // 0x0050bf3a; also 0 when alloc failed (0x0050bf4f-51)
            }
            scr[0x22] = 1;                     // 0x0050bf56 MOV byte [EAX+0x22],1. When the
                                               // Mem_Alloc above failed EAX=0, so the ORIGINAL
                                               // faults right here; kept unconditional (see header).
        }
        g_mainMenuSel_5bd504 = 1;              // 0x0050bf5a / 0x0050bf43
        return;
    case 5:                                    // 0x0050bf66: multiplayer setup screen
        g_IsSinglePlayerCustom_574b34 = 1;                    // 0x0050bf70
        g_SkipInitialScriptSlice_574b3c = 0;
        g_IsMultiplayer_574b38 = 0;
        g_dword_574b88 = 0;
        g_nGameType_5b9a1c = 2;                // 0x0050bf8c
        if (g_pObj_5b7cec) {
            CMultiplayerSetupScreen_Destruct(g_pObj_5b7cec); // 0x00510970 at 0x0050bf9a
            Mem_Free(g_pObj_5b7cec);         // 0x00523220 at 0x0050bfa0
            g_pObj_5b7cec = 0;
        }
        {
            void *p = Mem_Alloc(0x2dc8);     // 0x00523420 at 0x0050bfb3
            if (p)
                p = CMultiplayerSetupScreen_Construct(p, -1, 0); // 0x0050ff50 at 0x0050bfc4, RET 8
            g_pObj_5b7cec = (char *)p;         // 0 (alloc failed, 0x0050bfde) or this
            g_mainMenuSel_5bd504 = 0xb;        // both paths (0x0050bfce / 0x0050bfe4)
        }
        return;
    case 6:                                    // 0x0050bff4: net-lobby wizard
        g_IsMultiplayer_574b38 = 1;                    // 0x0050bffd
        g_SkipInitialScriptSlice_574b3c = 0;
        g_IsSinglePlayerCustom_574b34 = 0;
        g_dword_574b88 = 0;
        g_nGameType_5b9a1c = 3;                // 0x0050c019
        if (g_NetLobbyWizard) {
            Mem_Free(g_NetLobbyWizard);      // 0x00523220 at 0x0050c026
            g_NetLobbyWizard = 0;
        }
        {
            void *p = Mem_Alloc(8);          // 0x00523420 at 0x0050c036
            if (p)
                p = CNetLobbyStateMachine_ResetState(p); // 0x0041ae00 at 0x0050c044 (returns this)
            g_NetLobbyWizard = (char *)p;      // 0x0050c049 / 0x0050c05e
            g_mainMenuSel_5bd504 = 0xa;        // 0x0050c04e / 0x0050c064
        }
        return;
    case 7:                                    // 0x0050c074: "sav" file-open dialog
        {
            void *p = Mem_Alloc(0x530);      // 0x00523420 at 0x0050c079
            if (p)
                p = CFileDialogScreen_Construct(p, 0, kStrExtSav_56c674, 0, 0); // 0x00504ed0 at 0x0050c091, RET 0x10
            g_pFileDialog = (void *)p;         // 0x0050c096; NULL stored on alloc fail (0x0050c0a1).
                                               // g_mainMenuSel is NOT touched in this case (faithful).
        }
        return;
    case 1:                                    // 0x0050c0ad: game-stats screen
        g_wCurrentBiomeId = 1;                 // MOV [0x005bb400],AX (AX=1) at 0x0050c0bc
        g_dword_574b88 = 1;                    // 0x0050c0c2
        g_IsSinglePlayerCustom_574b34 = 0;
        g_IsMultiplayer_574b38 = 0;
        g_bSpeaking_5efd7c = 0;                // 0x0050c0d3
        g_nGameType_5b9a1c = 0;                // 0x0050c0d9
        if (g_GameStats_5bc4a8) {
            CGameStatsScreen_Destructor(g_GameStats_5bc4a8); // 0x00519560 at 0x0050c0e3
            Mem_Free(g_GameStats_5bc4a8);    // 0x00523220 at 0x0050c0e9
            g_GameStats_5bc4a8 = 0;
        }
        {
            void *p = Mem_Alloc(0x74);       // 0x00523420 at 0x0050c0f9
            if (p)
                p = CGameStatsScreen_Constructor(p); // 0x005194d0 at 0x0050c107 (returns this)
            g_GameStats_5bc4a8 = p;            // 0x0050c10c / 0x0050c121
            g_mainMenuSel_5bd504 = 5;          // 0x0050c111 / 0x0050c127
        }
        return;
    default:
        return;
    }
}
RE_REPLACE_SIG(0x0050be70, CSubMenuPopup_ExecuteSelectedAction, "tacmap", "0fbe412283");

// ---------------------------------------------------------------------------
// 0x0050c300: CTacticalMapScreen constructor (thiscall, RET 0, returns this;
// asm 346766..346812). Seven CSpriteSurfaces and one CAnimatedSprite constructed in
// place, then the listed pointers zeroed; InitializeAssetsAndLayout (0x0050c510)
// is rebuilt below in this file (chunk 2).
CTacticalMapScreen *__attribute__((thiscall)) CTacticalMapScreen_Construct(CTacticalMapScreen *self)
{
    self->unk_1a4 = 0;                                         // 0x0050c30c (before the CTORs)
    self->unk_1a8 = 0;                                         // 0x0050c312
    CSpriteSurface_Ctor(&self->surf_1ac);                      // 0x00502ef0 x7
    CSpriteSurface_Ctor(&self->surf_1e8);
    CSpriteSurface_Ctor(&self->surf_224);
    CSpriteSurface_Ctor(&self->surf_260);
    CSpriteSurface_Ctor(&self->surf_29c);
    CSpriteSurface_Ctor(&self->surf_2d8);
    CSpriteSurface_Ctor(&self->surf_314);
    CAnimatedSprite_Init(&self->animSprite_350);               // 0x005035f0 at 0x0050c365
    self->isInitialized = 0;                                   // 0x0050c36c
    self->isOpen = 0;                                          // 0x0050c36e
    self->fogOfWarMap = 0;                                     // 0x0050c371
    self->radarMask = 0;                                       // 0x0050c377
    self->camPosX = 0;                                         // 0x0050c37a
    self->camPosZ = 0;                                         // 0x0050c37d
    self->dirtyRectTracker = 0;                                // 0x0050c380
    self->unk_58 = 0;                                          // 0x0050c386 (before unk_54)
    self->unk_54 = 0;                                          // 0x0050c389
    self->surf_3b0 = 0;                                        // 0x0050c38c
    self->surf_3b4 = 0;                                        // 0x0050c392
    // surf_3b8 is NOT zeroed here (faithful; 0x0050c398 skips it).
    self->surf_3bc = 0;                                        // 0x0050c398
    self->spawnPoints = 0;                                     // 0x0050c39e
    CTacticalMapScreen_InitializeAssetsAndLayout(self);        // 0x0050c510 (later chunk)
    return self;                                               // 0x0050c3a9
}
RE_REPLACE_SIG(0x0050c300, CTacticalMapScreen_Construct, "tacmap", "53568bf133");

// ===========================================================================
// I33 chunk 2 (session 105): 0x0050c3b0..0x0050e110.
// ===========================================================================

// ---------------------------------------------------------------------------
// 0x0050c3b0: CTacticalMapScreen destructor (thiscall, RET 0; asm 346809..346850
// re-read this session). Owns the fog map, radar mask, camera arrays, dirty-rect
// tracker, tooltip box, spawn points and three bare surfaces; +0x3b8 is NOT
// released here (0x0050c49a tests +0x3bc right after +0x3b4 - faithful).
void __attribute__((thiscall)) CTacticalMapScreen_Destruct(CTacticalMapScreen *self)
{
    Tooltip_DestroyHover();                                   // 0x004e90a0 at 0x0050c3b5
    if (self->fogOfWarMap) {                                  // 0x0050c3ba
        CFogOfWarSpanMap_Destruct(self->fogOfWarMap);         // 0x005040d0 at 0x0050c3c8
        Mem_Free(self->fogOfWarMap);
        self->fogOfWarMap = 0;
    }
    if (self->radarMask) { Mem_Free(self->radarMask); self->radarMask = 0; }              // 0x0050c3dc
    if (self->camPosX)   { Mem_Free(self->camPosX);   self->camPosX = 0; }                // 0x0050c3ef
    if (self->camPosZ)   { Mem_Free(self->camPosZ);   self->camPosZ = 0; }                // 0x0050c402
    if (self->dirtyRectTracker) {                             // 0x0050c415
        CDirtyRectTracker_Destruct(self->dirtyRectTracker);   // 0x004fec50 at 0x0050c421
        Mem_Free(self->dirtyRectTracker);
        self->dirtyRectTracker = 0;
    }
    if (self->tooltipBox) {                                   // 0x0050c435
        CTooltipBox_Destruct(self->tooltipBox);               // 0x00504b20 at 0x0050c441
        Mem_Free(self->tooltipBox);
        self->tooltipBox = 0;
    }
    if (self->spawnPoints) { Mem_Free(self->spawnPoints); self->spawnPoints = 0; }        // 0x0050c455
    if (self->surf_3b0) { Sfc_Release(self->surf_3b0); self->surf_3b0 = 0; }                // 0x0050c46e
    if (self->surf_3b4) { Sfc_Release(self->surf_3b4); self->surf_3b4 = 0; }                // 0x0050c484
    if (self->surf_3bc) { Sfc_Release(self->surf_3bc); self->surf_3bc = 0; }                // 0x0050c49a
    CAnimatedSprite_ReleaseAllFrames(&self->animSprite_350);  // CALL 0x00503610 at 0x0050c4b6 (thunk -> 0x005038f0)
    CSpriteSurface_Dtor(&self->surf_314);                     // 0x00502f30 x7, highest
    CSpriteSurface_Dtor(&self->surf_2d8);                     // member first (reverse of
    CSpriteSurface_Dtor(&self->surf_29c);                     // C++ destruction order).
    CSpriteSurface_Dtor(&self->surf_260);
    CSpriteSurface_Dtor(&self->surf_224);
    CSpriteSurface_Dtor(&self->surf_1e8);
    CSpriteSurface_Dtor(&self->surf_1ac);
}
RE_REPLACE_SIG(0x0050c3b0, CTacticalMapScreen_Destruct, "tacmap", "5356578bf1");

// ---------------------------------------------------------------------------
// 0x0050ca80: rebuild the fog-of-war span map from scratch (thiscall, RET 0;
// asm 347246..347281 re-read this session). Row count = map surface height
// ([+0x33c] WORD read at 0x0050cab3), endX = map surface width ([+0x338]).
void __attribute__((thiscall)) CTacticalMapScreen_ResetFogOfWarSpanMap(CTacticalMapScreen *self)
{
    if (self->fogOfWarMap) {                                  // 0x0050ca84
        CFogOfWarSpanMap_Destruct(self->fogOfWarMap);         // 0x005040d0 at 0x0050ca90
        Mem_Free(self->fogOfWarMap);
    }
    CFogOfWarSpanMap *fog = (CFogOfWarSpanMap *)Mem_Alloc(0x1c); // 0x0050ca9e
    if (fog) {
        self->fogOfWarMap = CFogOfWarSpanMap_Construct(fog,
            (uint16_t)self->surf_314.height, 0, (uint16_t)self->surf_314.width); // 0x0050cac0
    } else {
        self->fogOfWarMap = 0;                                // 0x0050cace
    }
}
RE_REPLACE_SIG(0x0050ca80, CTacticalMapScreen_ResetFogOfWarSpanMap, "tacmap", "568bf1578b");

// ---------------------------------------------------------------------------
// 0x0050cae0: (re)load the big world background into surf_314, re-place its
// rcDest inside mapViewportRect, recompute all five scale fields and the three
// inverse-scale WORDs, seed the camera position arrays, clear markers and the
// briefing rects, and refill spawnPoints (thiscall, RET 0; asm 347282..347506
// re-read this session).
void __attribute__((thiscall)) CTacticalMapScreen_LoadWorldMapBackground(CTacticalMapScreen *self)
{
    const uint8_t *lvl = LEVEL_TBL_56d670 + (int32_t)g_wCurrentBiomeId * 0x18; // 0x0050cae1-0x0050caf1
    int32_t worldId = *(const int32_t *)(lvl + 0x08);          // 0x0050caf1
    self->worldId = worldId;                                  // 0x0050cafb

    int bitmapId;                                             // EBX
    if (worldId > 0xc) {                                      // 0x0050cafe JA -> 0x0050cb54
        bitmapId = 0x13;
    } else {
        // Jump table at 0x0050cdec, 13 entries 0x0050cdec..0x0050ce1f (Ghidra
        // read_memory of those 52 bytes this session): index 0xc EXISTS and
        // reuses the case-5 target 0x0050cb4d, so only worldId > 0xc (the JA
        // at 0x0050cafe) falls to the default.
        switch (worldId) {
        case 0x0: bitmapId = 0x0d; break;                     // [0]  0x0050cb07
        case 0x1: bitmapId = 0x19; break;                     // [1]  0x0050cb0e
        case 0x2: bitmapId = 0x1d; break;                     // [2]  0x0050cb15
        case 0x3: bitmapId = 0x0f; break;                     // [3]  0x0050cb1c
        case 0x4: bitmapId = 0x21; break;                     // [4]  0x0050cb23
        case 0x5: bitmapId = 0x15; break;                     // [5]  0x0050cb4d
        case 0x6: bitmapId = 0x17; break;                     // [6]  0x0050cb2a
        case 0x7: bitmapId = 0x23; break;                     // [7]  0x0050cb31
        case 0x8: bitmapId = 0x11; break;                     // [8]  0x0050cb38
        case 0x9: bitmapId = 0x1f; break;                     // [9]  0x0050cb3f
        case 0xa: bitmapId = 0x13; break;                     // [10] 0x0050cb54 (caseD_a)
        case 0xb: bitmapId = 0x1b; break;                     // [11] 0x0050cb46
        case 0xc: bitmapId = 0x15; break;                     // [12] 0x0050cb4d
        default:  bitmapId = 0x13; break;                     // worldId > 0xc: 0x0050cb54
        }
    }

    CSpriteSurface_ReleaseSurface(&self->surf_314);           // 0x00503500 at 0x0050cb61
    SpriteSheet_Load3(&self->surf_314, bitmapId, ARCHIVE_5ba198, 1); // 0x00502f80 at 0x0050cb73

    // rcDest centred inside mapViewportRect when the viewport is bigger than
    // the loaded surface (0x0050cb78..0x0050cc02).
    int32_t left = self->mapViewportRect.left;                // EDX
    int32_t top  = self->mapViewportRect.top;                 // EDI
    int32_t wpx  = self->mapViewportRect.right  - left;       // EAX
    int32_t hpx  = self->mapViewportRect.bottom - top;        // ECX
    if (wpx > self->surf_314.width)
        left += (wpx - self->surf_314.width) >> 1;            // 0x0050cba6 SAR
    self->surf_314.rcDest.left = left;                        // [+0x318]
    if (hpx > self->surf_314.height)
        top += (hpx - self->surf_314.height) >> 1;            // 0x0050cbca SAR
    self->surf_314.rcDest.top = top;                          // [+0x31c]
    self->surf_314.rcDest.right  = left + self->surf_314.width;   // 0x0050cbf0 [+0x320]
    self->surf_314.rcDest.bottom = top  + self->surf_314.height;  // 0x0050cc02 [+0x324]

    // World scale -> display scale (0x0050cc08..0x0050cc7f). Each chain is
    // FILD int + FMUL table float + FMUL 1/640|1/480 on the 80-bit stack: the
    // intermediate product is NOT rounded, one rounding at the FSTP into the field.
    // M140i-12: all three m32 round trips of this block go through volatile float
    // slots now — the asm reloads each rounded store (FLD [ESI+0x9c] 0x0050cc60,
    // FLD [ESI+0xa0] 0x0050cc6f, FDIV dword [ESP+0x10] 0x0050cc97); a plain float
    // field read lets GCC fold the (ld)(float) round trip (memory: float-cast-to-
    // long-double-roundtrip-is-folded) and multiply/divide the unrounded register.
    volatile float vScaleX9c = (float)((long double)(int32_t)g_nScreenWidth_5b75e0
                      * (long double)WORLD_SCALE_X(worldId) * (long double)FLT_INV640_53db90);
    self->scaleX_9c = vScaleX9c;              // FSTP [+0x9c] 0x0050cc2e
    volatile float vScaleYa0 = (float)((long double)(int32_t)g_nScreenHeight_5b7834
                      * (long double)WORLD_SCALE_Y(worldId) * (long double)FLT_INV480_53db94);
    self->scaleY_a0 = vScaleYa0;              // FSTP [+0xa0] 0x0050cc5a
    long double aRadar = (long double)vScaleX9c * (long double)FLT_RADAR_53db98; // FLD [+0x9c]/FMUL 0x0050cc60..66, kept in ST1
    self->scaleX_5c = (float)aRadar;                                   // FST [+0x5c] 0x0050cc6c (rounded copy, 80-bit copy kept)
    volatile float vScaleY60 = (long double)vScaleYa0 * (long double)FLT_RADAR_53db98; // FST [ESP+0x10] 0x0050cc7b (rounded slot)
    self->scaleY_60 = vScaleY60;                                       // FSTP [+0x60] 0x0050cc7f (same rounded value)
    // ftol(1.0/scale) into the 16-bit words (0x0050cc82..0x0050ccb0): invX divides
    // the UNROUNDED 80-bit aRadar (FDIV ST0,ST1 0x0050cc88, kept in DI at 0x0050cc9b);
    // invY divides the ROUNDED float slot (FDIV dword [ESP+0x10] 0x0050cc97).
    int16_t invX = (int16_t)(int32_t)((long double)FLT_ONE_53db8c / aRadar);
    int16_t invY = (int16_t)(int32_t)((long double)FLT_ONE_53db8c / (long double)vScaleY60);
    self->invScaleX2_word = invX;                             // [+0x26] 0x0050cc9e
    self->invScaleY_word  = invY;                             // [+0x28] 0x0050cca7
    self->invScaleX_word  = invX;                             // [+0x24] 0x0050ccb0

    self->unk_40 = 0; self->briefingFrameCount = 0;           // 0x0050ccb4/0x0050ccb7
    self->isBriefingOpenTransitionDone = 0;                   // 0x0050ccba
    self->briefingScrollDone = 0;                             // 0x0050ccbd
    self->unk_0d = 0xff;                                      // 0x0050ccc0
    self->unk_3a = 0xffff;                                    // 0x0050ccc3
    self->scrollCounter = 0;                                  // 0x0050ccc7

    // Seed every saved camera slot with the screen centre (0x0050cccb..0x0050cd04).
    if ((uint8_t)g_nDrawPage_5b7bd4 != 0) {
        for (int32_t i = 0; i < (int32_t)(uint8_t)g_nDrawPage_5b7bd4; i++) {
            self->camPosX[i] = (int16_t)(g_nScreenWidth_5b75e0 >> 1);   // SAR CX,1
            self->camPosZ[i] = (int16_t)(g_nScreenHeight_5b7834 >> 1);
        }
    }

    for (int32_t i = 0; i < 3; i++)                          // zero the 3 markers
        for (int32_t j = 0; j < 4; j++)                      // (0x0050cd06..0x0050cd20)
            ((int32_t *)&self->markers[i])[j] = 0;

    // Briefing/status geometry from statusBoxRect (0x0050cd22..0x0050cd8d):
    int32_t stW = self->statusBoxRect.right  - self->statusBoxRect.left;   // [+0xfc]-[+0xf4]
    int32_t stH = self->statusBoxRect.bottom - self->statusBoxRect.top;    // [+0x100]-[+0xf8]
    self->briefingPanelRect.left = 0; self->briefingPanelRect.top = 0;  // 0x0050cd36/0x0050cd3c
    self->briefingPanelRect.right = stW - 0x14;               // 0x0050cd42/0x0050cd4d
    self->scrollOffsetMaxFloat = (float)stH;                  // FILD->FSTP 0x0050cd69 [+0x98]
    self->briefingPanelRect.bottom = stH * 6;                 // *3 then SHL 1 (0x0050cd67)
    self->briefingTextRect.right  = self->briefingPanelRect.right - 2; // [+0xdc] 0x0050cd57
    self->briefingTextRect.left   = 0;                        // [+0xd4] 0x0050cd61
    self->briefingTextRect.top    = 0;                        // [+0xd8] 0x0050cd7b
    self->briefingTextRect.bottom = stH;                      // [+0xe0] 0x0050cd81
    self->scrollOffsetFloat = 0;                              // [+0x94] 0x0050cd87

    if (self->spawnPoints) { Mem_Free(self->spawnPoints); self->spawnPoints = 0; } // 0x0050cd8d
    self->spawnPoints = Mem_Alloc(0x320);                   // 0x0050cda6 (no NULL check)
    // push order EBP (= &mapViewportRect, LEA EBP,[ESI+0xb4] 0x0050cb90) / 0x14 / EAX
    // (the new buffer) at 0x0050cdc0..c6: out = spawnPoints, max = 0x14, arg3 = rect.
    SpawnPoints_Fill(worldId, *(const int32_t *)(lvl + 0x0c),
                     self->spawnPoints, 0x14, &self->mapViewportRect);    // 0x0050cdd8
    self->unk_1a4 = 0;                                        // 0x0050cddd
}
RE_REPLACE_SIG(0x0050cae0, CTacticalMapScreen_LoadWorldMapBackground, "tacmap", "510fbf0500");

// ---------------------------------------------------------------------------
// 0x0050c510: first-time asset + layout initialisation (thiscall, RET 0;
// asm 346923..347245 re-read this session). Loads the six sheet sprites from
// archive 0x005ba198, lays out the three boxes scaled to the screen mode,
// allocates the camera arrays / dirty-rect tracker / background surfaces,
// converts the three UI colours, then chains into LoadWorldMapBackground,
// BuildRadarCircleMask(800.0f) and the fog-map allocation.
// NOTE (audit A050 confirmed): 0x0050c518 loads [0x005bda78] and checks
// byte [ECX] with NO NULL guard on the pointer itself - faithful below.
void __attribute__((thiscall)) CTacticalMapScreen_InitializeAssetsAndLayout(CTacticalMapScreen *self)
{
    if (*(const uint8_t *)g_pMenuEngine_5bda78 == 0)          // 0x0050c518-0x0050c521
        MenuEngine_LoadBorderSpritesAndCreateSurfaces((uint8_t *)g_pMenuEngine_5bda78); // 0x004ea5b0 at 0x0050c523
    if (self->isInitialized) {                                // 0x0050c528
        CTacticalMapScreen_LoadWorldMapBackground(self);      // 0x0050cae0 at 0x0050c52f
        return;
    }
    self->isInitialized = 1;                                  // 0x0050c54c (mid-push)
    SpriteSheet_Load3(&self->surf_1ac, 0x1, ARCHIVE_5ba198, 1);   // 0x0050c54f
    SpriteSheet_Load3(&self->surf_1e8, 0x5, ARCHIVE_5ba198, 0);   // 0x0050c564
    SpriteSheet_Load3(&self->surf_224, 0x3, ARCHIVE_5ba198, 0);   // 0x0050c577
    SpriteSheet_Load3(&self->surf_260, 0x7, ARCHIVE_5ba198, 1);   // 0x0050c58b
    SpriteSheet_Load3(&self->surf_29c, 0xb, ARCHIVE_5ba198, 1);   // 0x0050c59f
    SpriteSheet_Load3(&self->surf_2d8, 0x9, ARCHIVE_5ba198, 1);   // 0x0050c5b3

    // kx lives on the 80-bit FPU stack (FLD [0x53db8c] 0x0050c628, or FILD w +
    // FMUL [0x53db90] 0x0050c684/0x0050c68b) and is only used via FMUL ST1 until
    // the leftover is dropped by FSTP ST0 at 0x0050c81a: NEVER a 32-bit rounding.
    long double kx;
    // ky lives in the [ESP+0xc] slot as a 32-bit float: MOV 0x3f800000 0x0050c662
    // or FILD h / FMUL [0x53db94] / FSTP dword 0x0050c69f..0x0050c716; every use
    // is FMUL dword ptr [ESP + 0xc].
    volatile float ky;
    if (g_nScreenWidth_5b75e0 == 0x140 && g_nScreenHeight_5b7834 == 0xf0) {  // 0x0050c5b8-0x0050c5d4
        self->mapViewportRect = { 0x7, 0x23, 0xc1, 0xad };    // 0x0050c5df..0x0050c5fa
        self->objectivesRect  = { 0xd0, 0x23, 0x138, 0x7c };  // 0x0050c604..0x0050c61e
        self->statusBoxRect   = { 0x8, 0xb9, 0xc1, 0xd7 };    // 0x0050c62e..0x0050c648
        self->fontIds[0] = 0x10; self->fontIds[1] = 0x11;     // 0x0050c652..0x0050c65e
        self->fontIds[2] = 0x12; self->fontIds[3] = 0x0b;
        self->scaledFontSel = 5;                              // 0x0050c66a
        kx = (long double)FLT_ONE_53db8c;                     // 0x0050c628 FLD dword (1.0f into ST1, 80-bit)
        ky = 1.0f;                                            // 0x0050c662 MOV dword [ESP+0xc],0x3f800000
    } else {
        int32_t w = (int32_t)g_nScreenWidth_5b75e0;           // MOVSX 0x0050c673
        int32_t h = (int32_t)g_nScreenHeight_5b7834;          // MOVSX 0x0050c688
        kx = (long double)w * (long double)FLT_INV640_53db90; // FILD/FMUL 0x0050c684/0x0050c68b (result stays 80-bit)
        ky = (float)((long double)h * (long double)FLT_INV480_53db94); // FILD/FMUL/FSTP 0x0050c69f..0x0050c716 (one rounding into the slot)
        self->mapViewportRect = { 0xf, 0x46, 0x184, 0x14f };  // 0x0050c67a..0x0050c6ad
        self->objectivesRect  = { 0x1a5, 0x4b, 0x26b, 0xf8 }; // 0x0050c6b7..0x0050c6db
        self->statusBoxRect   = { 0x1a, 0x172, 0x179, 0x1ae };// 0x0050c6e5..0x0050c703
        if (h == 0x190) {                                     // 0x0050c70d
            self->fontIds[0] = 0x10; self->fontIds[1] = 0x11; // 0x0050c71c..0x0050c728
            self->fontIds[2] = 0x12; self->fontIds[3] = 0x0b;
        } else {
            self->fontIds[0] = 0x0a; self->fontIds[1] = 0x0b; // 0x0050c72e..0x0050c73a
            self->fontIds[2] = 0x0c; self->fontIds[3] = 0x0a;
        }
        self->scaledFontSel = 8;                              // 0x0050c73e
    }
    // Font id byte MOVSX'd to int (0x0050c742), FILD + FMUL dword [ESP+0xc] (ky as
    // 32-bit), __ftol 0x0050c752, stored back as a byte (0x0050c757).
    self->scaledFontSel = (uint8_t)(int32_t)((long double)(int32_t)(int8_t)self->scaledFontSel * (long double)ky);
    // Scale every rect edge: left/right by the 80-bit kx (FMUL ST1, 0x0050c75a..0x0050c846),
    // top/bottom by the 32-bit ky slot (FMUL dword [ESP+0xc]); __ftol at each site,
    // the 0x0050c81a FSTP ST0 discards the leftover kx after the last FMUL ST1.
    self->mapViewportRect.left   = (int32_t)((long double)self->mapViewportRect.left   * kx);
    self->mapViewportRect.right  = (int32_t)((long double)self->mapViewportRect.right  * kx);
    self->mapViewportRect.top    = (int32_t)((long double)self->mapViewportRect.top    * (long double)ky);
    self->mapViewportRect.bottom = (int32_t)((long double)self->mapViewportRect.bottom * (long double)ky);
    self->objectivesRect.left    = (int32_t)((long double)self->objectivesRect.left    * kx);
    self->objectivesRect.right   = (int32_t)((long double)self->objectivesRect.right   * kx);
    self->objectivesRect.top     = (int32_t)((long double)self->objectivesRect.top     * (long double)ky);
    self->objectivesRect.bottom  = (int32_t)((long double)self->objectivesRect.bottom  * (long double)ky);
    self->statusBoxRect.left     = (int32_t)((long double)self->statusBoxRect.left     * kx);
    self->statusBoxRect.right    = (int32_t)((long double)self->statusBoxRect.right    * kx);
    self->statusBoxRect.top      = (int32_t)((long double)self->statusBoxRect.top      * (long double)ky);
    self->statusBoxRect.bottom   = (int32_t)((long double)self->statusBoxRect.bottom   * (long double)ky);

    self->briefingPanelRect.left = 0;                         // 0x0050c84c
    self->briefingPanelRect.right = (self->statusBoxRect.right - self->statusBoxRect.left) - 0x12; // 0x0050c852-0x0050c86b
    self->briefingPanelRect.top = 0;                          // 0x0050c879
    self->briefingPanelRect.bottom = (self->statusBoxRect.bottom - self->statusBoxRect.top) * 6;    // 0x0050c87f/0x0050c867

    self->camPosX = (int16_t *)Mem_Alloc((size_t)((uint32_t)g_nDrawPage_5b7bd4 * 2)); // 0x0050c88a-0x0050c898
    self->camPosZ = (int16_t *)Mem_Alloc((size_t)((uint32_t)g_nDrawPage_5b7bd4 * 2)); // 0x0050c89d-0x0050c8ad
    CDirtyRectTracker *trk = (CDirtyRectTracker *)Mem_Alloc(0x10);          // 0x0050c8b0-0x0050c8bd
    if (trk) CDirtyRectTracker_Construct(trk, 10);            // 0x004feb80 at 0x0050c8c5, EAX kept
    else     trk = 0;                                         // 0x0050c8cc
    self->dirtyRectTracker = trk;                             // 0x0050c8ce

    uint8_t mode = g_GameMode_5ba2dc;                         // 0x0050c8d4
    if (mode == 7 || mode == 8) {                             // 0x0050c8d9/0x0050c8e1
        self->unk_02 = 0; self->unk_03 = 0;                   // 0x0050c9be/0x0050c9c5
        CTacticalMapScreen_RenderWorldTitleCentered(self, self->surf_1ac.surface); // 0x0050f210 at 0x0050c9c9
    } else {
        self->unk_02 = 1;                                     // 0x0050c8e9
        self->surf_3b0 = (IDirectDrawSurface2 *)              // QuickSurfaceCreate
            QuickSurfaceCreate((int32_t)g_nScreenWidth_5b75e0,                  // 0x0050c8ed-0x0050c90c
                               (int32_t)g_nScreenHeight_5b7834);
        self->surf_3b8 = (IDirectDrawSurface2 *)              // 0x0050c912
            QuickSurfaceCreate(self->briefingPanelRect.right, self->briefingPanelRect.bottom);
        if ((uint8_t)g_nDrawPage_5b7bd4 > 1)                  // 0x0050c91d
            self->surf_3b4 = (IDirectDrawSurface2 *)          // 0x0050c934
                QuickSurfaceCreate((int32_t)g_nScreenWidth_5b75e0,
                                   (int32_t)g_nScreenHeight_5b7834);
        // Status-box sub-rects shrunk by the menu-engine border sizes
        // (0x0050c93f..0x0050c9b4; engine dwords at +0x334/+0x338).
        // statusBoxRect: +0xf4 left, +0xf8 top, +0xfc right, +0x100 bottom.
        int32_t eW = *(const int32_t *)((const uint8_t *)g_pMenuEngine_5bda78 + 0x334); // byte offset (0x0050c94e MOV ECX,[0x5bda78])
        int32_t eH = *(const int32_t *)((const uint8_t *)g_pMenuEngine_5bda78 + 0x338); // byte offset (0x0050c94e MOV ECX,[0x5bda78])
        int32_t sbT2 = self->statusBoxRect.top + 2;           // 0x0050c945 ([+0xf8]+2)
        int32_t sbR2 = self->statusBoxRect.right  - 2;        // 0x0050c968 ([+0xfc]-2)
        int32_t sbB2 = self->statusBoxRect.bottom - 2;        // 0x0050c98b ([+0x100]-2)
        self->briefingScrollUpRect.top = sbT2;                // 0x0050c948 -> [+0x108]
        self->briefingScrollUpRect.bottom = eH + sbT2;        // 0x0050c962 -> [+0x110]
        self->briefingScrollUpRect.right = sbR2;              // 0x0050c96b -> [+0x10c]
        self->briefingScrollUpRect.left = sbR2 - eW;          // 0x0050c97f -> [+0x104]
        self->briefingScrollDownRect.bottom = sbB2;           // 0x0050c98e -> [+0x120]
        self->briefingScrollDownRect.right = sbR2;            // 0x0050c9a0 -> [+0x11c]
        self->briefingScrollDownRect.top = sbB2 - eH;         // 0x0050c9a6 -> [+0x118]
        self->briefingScrollDownRect.left = self->briefingScrollUpRect.left; // 0x0050c9b4 -> [+0x114]
    }

    // UI colours (0x0050c9ce..0x0050ca0d): native 16-bit forms of the 1555
    // constants 0/0x3e0/0x7c00 when the mode is 16bpp, else fixed 8-bit-ish
    // values (0x0050ca01-0x0050ca0d). ConvertColor returns in AX only.
    if (g_wPixelBpp_5bb3fc == 0x10) {                         // 0x0050c9ce
        self->color_2a = (uint16_t)ConvertColor1555ToNative16Bit(0x0000); // 0x0050c9da
        self->color_2c = (uint16_t)ConvertColor1555ToNative16Bit(0x3e0);  // 0x0050c9e8
        self->color_2e = (uint16_t)ConvertColor1555ToNative16Bit(0x7c00); // 0x0050c9f6
    } else {
        self->color_2a = 1;                                   // 0x0050ca01
        self->color_2c = 0x7e;
        self->color_2e = 0x49;
    }

    self->tooltipBox = 0;                                     // 0x0050ca15 (EBP=0)
    CTacticalMapScreen_LoadWorldMapBackground(self);          // 0x0050cae0 at 0x0050ca1b
    CTacticalMapScreen_BuildRadarCircleMask(self, 800.0f);    // 0x0050e6c0 at 0x0050ca27 (0x44480000)
    self->radarRadiusPrev = self->radarRadiusWorld;           // 0x0050ca31 (+0x64 -> +0x68)
    self->radarCenterMapY = 0;                                // 0x0050ca34
    self->radarCenterMapX = 0;                                // 0x0050ca37
    CFogOfWarSpanMap *fog = (CFogOfWarSpanMap *)Mem_Alloc(0x1c); // 0x0050ca3a
    if (fog) {
        self->fogOfWarMap = CFogOfWarSpanMap_Construct(fog,  // 0x0050ca59 (same shape
            (uint16_t)self->surf_314.height, 0, (uint16_t)self->surf_314.width); // as cae0/0x0050cabd)
    } else {
        self->fogOfWarMap = 0;                                // 0x0050ca6b
    }
}
RE_REPLACE_SIG(0x0050c510, CTacticalMapScreen_InitializeAssetsAndLayout, "tacmap", "83ec085556");

// ===========================================================================
// I33 chunk 3 (session 107): 0x0050ce20.
// Body re-read from decomp/strat_all.asm 347507..348390 THIS session; every
// address in the comments below comes from that output or from Ghidra output
// shown this session (0x0050daa0 CTacticalMapScreen_WorldToMapPixelCoords / 0x0050db40 /
// 0x0050e110 decompiles, the 13-entry jump
// table read at 0x0050cdec).
// ---------------------------------------------------------------------------
// extra globals for this chunk (canonical names shared with menu.cpp)

// extra original functions not rebuilt yet (calling conventions checked against
// the call sites in this function: PUSH count + absence of ADD ESP):
// 0x0050e110 is rebuilt further down in this file (I33 last chunk, session 109).
// RET 8 (0x0050cf16: PUSH [EDI+0x174] then [EDI+0x16c], CALL, no ADD ESP).
void __attribute__((thiscall)) CTacticalMapScreen_RevealRadarCircleInFogOfWar(
    CTacticalMapScreen *self, float worldX, float worldZ);
// 0x0050daa0 and 0x0050db40 are rebuilt in this file (I33 chunk 5); declared here so
// the in-game-map function above can call them (canonical names, one per VA).
// RET 0x10 (0x0050d208/0x0050d2d0/0x0050d3af, no ADD ESP).
void __attribute__((thiscall)) CTacticalMapScreen_WorldToMapPixelCoords(
    CTacticalMapScreen *self, float worldX, float worldZ, int32_t *outX, int32_t *outY);
// RET 0x10 (0x0050d463, 4 pushes, no ADD ESP). The original pushes a dword whose HIGH
// half is stale (the vis pointer, 0x0050d435 then MOV AX at 0x0050d441/447, PUSH EAX at
// 0x0050d457); the callee only reads the low WORD (uint16_t param -> low 16 bits used).
void __attribute__((thiscall)) CTacticalMapScreen_DrawFortressDirectionIndicator(
    CTacticalMapScreen *self, float worldX, float worldZ, float heading, uint16_t color);
#define FM_IsLeftDown             RE_FUNC(int (__cdecl *)(void), 0x004e1730) // RET 0 (asm 291674: MOV AL,[0x005ee770]; AND EAX,0x10; RET); menu.cpp:2148 same name

// The compiler inlines this element lookup at every use (0x0050d0fa..0x0050d118,
// 0x0050d128..0x0050d14d, ...): array = {data @+0x00, count @+0x04, elemSize @+0x08}.
// arr == NULL -> NULL, idx < 0 -> count-1, idx >= count -> NULL; the caller then
// dereferences the result WITHOUT a check (MOV ECX,[ECX] at 0x0050d118), i.e. the
// original faults on a NULL result. Faithful: return NULL and let it fault.
static inline uint8_t *TacMap_DynArrayElem(void *arr, int32_t idx)
{
    if (!arr) return 0;
    int32_t count = *(int32_t *)((uint8_t *)arr + 0x04);
    if (idx < 0) idx = count - 1;
    else if (idx >= count) return 0;
    return *(uint8_t **)arr + idx * *(int32_t *)((uint8_t *)arr + 0x08);
}

// 0x0050ce20: the in-game tactical map overlay, once per frame (thiscall, RET 0;
// the frame's locals are the SUB ESP,0x1c frame + 4 pushes). Caller: 0x004d046f.
void __attribute__((thiscall)) CTacticalMapScreen_UpdateAndRenderInGameMap(CTacticalMapScreen *self)
{
    const char *hoverText = 0;                            // MOV [ESP+0x28],EBP at 0x0050ce34

    // 0x0050ce23..0x0050ce43: no NULL guard on the slot [0x005bde80] itself, and
    // the "map already closed" case shares the cleanup block at 0x0050d743.
    if (!*(void **)g_pCameraController_5bde80 || self->isClosing) {
        self->isOpen = 0;                                 // 0x0050d743
        SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);            // 0x0050d752 (ECX=[0x005b78c8])
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x0050d763
        if (g_pSoftwareCursorManager) {                   // 0x0050d768..0x0050d77c
            *(int32_t *)((uint8_t *)g_pSoftwareCursorManager + 0x94) = 0;
            // the global is RE-READ for the second store (0x0050d777)
            *(int32_t *)((uint8_t *)g_pSoftwareCursorManager + 0x54) = 1;
        }
        FM_ClearMouse();                                  // 0x0050d784 (ECX=0x5b9cdc, 0 stack args)
        if (g_pModal573bbc)                               // 0x0050d789
            *(int32_t *)((uint8_t *)g_pModal573bbc + 0xa4) = 1;
        return;
    }

    g_MenuEngineFlag_5b7be0 = 1;                          // 0x0050ce55 (written between the
    if (g_pSoftwareCursorManager || g_GameMode_5ba2dc == 5) {   //   test and its JNZ: 0x0050ce53/5b
        CursorGallery_RestoreCursorBackground(g_pCursorGallery_5b78dc, g_pBackBuffer_5fe230); // 0x0050ce78
    } else {
        self->unk_40 = 0;                                 // 0x0050ce66
    }

    g_bCursorStyleTouched_5bb404 = 0;                     // 0x0050ce82
    if (!g_pModalDialog_5b9a18)                                  // 0x0050ce89
        CTacticalMapScreen_ProcessInput(self);            // 0x0050e990 at 0x0050ce8f

    CDirtyRectTracker_RestoreDirtyRectsFromSurface(       // 0x0050cea8
        self->dirtyRectTracker, self->surf_1ac.surface, (int32_t)g_nBlitPage_5bc4d4);

    if (g_fogOfWarDirty_5efe08) {                         // 0x0050cead
        CTacticalMapScreen_RenderFogOfWarCheckerboard(    // 0x0050cec6
            self, g_pBackBuffer_5fe230, 0, self->surf_314.height);
        CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker,
            &self->mapViewportRect, (int32_t)g_nBlitPage_5bc4d4, 0); // 0x0050cedf
        g_fogOfWarDirty_5efe08 = 0;                       // 0x0050cee4
    }

    // Allied (team 6) fortresses reveal the fog under their radar circle.
    // 0x0050cef4: no NULL guard on the [node+0x144] unit-data pointer.
    for (uint8_t *node = (uint8_t *)g_pObjListA_5acc40; node; node = *(uint8_t **)node) {
        if (*(uint8_t *)(*(uint8_t **)(node + 0x144) + 0x01) == 6) {   // 0x0050cefa
            g_fogOfWarDirty_5efe08 = 1;                   // 0x0050cf00
            CTacticalMapScreen_RevealRadarCircleInFogOfWar(self,
                *(float *)(node + 0x16c), *(float *)(node + 0x174));   // 0x0050cf16
        }
    }

    if (self->unk_40 < (int32_t)(uint8_t)g_nDrawPage_5b7bd4)           // 0x0050cf2c
        CSpriteSurface_BlitTransparentTo(&self->surf_1ac, g_pBackBuffer_5fe230); // 0x0050cf3c

    // Player position in map pixels (0x0050cf41..0x0050cfd9). X uses fortress-origin,
    // Y uses origin-fortress (the SUB direction differs: 0x0050cf9b vs 0x0050cfc7).
    uint8_t *focus = (uint8_t *)*(void **)g_pCameraController_5bde80;   // 0x0050cf44/51: MOV ECX,[0x5bde80]; MOV EBX,[ECX]
    int32_t wOff = self->worldId * 0x1c;                        // SHL 3, SUB, SHL 2
    // Each product is FILD/FLD + FMUL dword + CALL 0x005283d0 (__ftol) with NO float
    // store between: the multiply runs 80-bit on the FPU stack (A976c, session 137).
    int32_t iOriginX = x87_ftol((long double)((long double)(int16_t)RE_GLOBAL(int16_t, 0x00558648 + wOff) * self->scaleX_9c));  // FILD [ESP+0x1c] 0x0050cf61, FMUL [+0x9c] 0x0050cf65
    int32_t iFortX   = x87_ftol((long double)((long double)*(float *)(focus + 0x1fc) * self->scaleX_5c));  // FLD [EBX+0x1fc] 0x0050cf70, FMUL [+0x5c] 0x0050cf76
    int32_t playerPx = (iFortX - iOriginX) + (self->surf_314.width >> 1);   // [ESP+0x20]; SUB on the ftol RESULTS (0x0050cf9b)
    int32_t iOriginZ = x87_ftol((long double)((long double)(int16_t)RE_GLOBAL(int16_t, 0x0055864a + wOff) * self->scaleY_a0));  // FILD 0x0050cf9d, FMUL [+0xa0] 0x0050cfa5
    int32_t iFortZ   = x87_ftol((long double)((long double)*(float *)(focus + 0x200) * self->scaleY_60));  // FLD [EBX+0x200] 0x0050cfb4, FMUL [+0x60] 0x0050cfba
    int32_t playerPy = (iOriginZ - iFortZ) + (self->surf_314.height >> 1);  // [ESP+0x24]

    // Redraw the fog checkerboard in the strip around the saved camera Y, then the
    // whole map while the frame counter is still short, then clear the player's
    // radar circle (0x0050cff9, 0x0050d01e, 0x0050d027 - the BlitClearRadarCircle
    // call is UNCONDITIONAL, the M048 reply had wrapped it in a camera-changed test).
    int32_t prevCamZ = (int32_t)self->camPosZ[g_nBlitPage_5bc4d4];  // 0x0050cfdb MOVSX
    int32_t radius = self->radarRadiusMaskUnits;                    // [+0x3c]
    CTacticalMapScreen_RenderFogOfWarCheckerboard(self, g_pBackBuffer_5fe230,
        prevCamZ - radius - 10, prevCamZ + radius + 10);            // 0x0050cfe6..0x0050cff9
    if (self->unk_40 < (int32_t)(uint8_t)g_nDrawPage_5b7bd4)        // 0x0050d009
        CTacticalMapScreen_RenderFogOfWarCheckerboard(self, g_pBackBuffer_5fe230,
            0, self->surf_314.height);                              // 0x0050d01e
    CTacticalMapScreen_BlitClearRadarCircle(self, playerPx, playerPy); // 0x0050d027

    // ... and the same clear under every allied fortress (0x0050d03a..0x0050d0da);
    // same mapping as above but from the node's own +0x16c/+0x174 floats.
    for (uint8_t *node = (uint8_t *)g_pObjListA_5acc40; node; node = *(uint8_t **)node) {
        if (*(uint8_t *)(*(uint8_t **)(node + 0x144) + 0x01) != 6) continue;
        int32_t nOff = self->worldId * 0x1c;
        // same 80-bit FILD/FLD + FMUL + __ftol chains as above (A976c, session 137)
        int32_t nOriginX = x87_ftol((long double)((long double)(int16_t)RE_GLOBAL(int16_t, 0x00558648 + nOff) * self->scaleX_9c));  // FILD [ESP+0x1c] 0x0050d062, FMUL [+0x9c]
        int32_t nX = x87_ftol((long double)((long double)*(float *)(node + 0x16c) * self->scaleX_5c));  // FLD [EBX+0x16c] 0x0050d071, FMUL [+0x5c]
        int32_t nodePx = (nX - nOriginX) + (self->surf_314.width >> 1);   // int SUB 0x0050d09c
        // M144-52 row: both conversions are CALL 0x005283d0 __ftol (0x0050d0ac /
        // 0x0050d0bc), not a C cast - x87_ftol, same idiom as the lines above.
        int32_t nOriginZ = x87_ftol((long double)((long double)(int16_t)RE_GLOBAL(int16_t, 0x0055864a + nOff) * self->scaleY_a0));  // FILD 0x0050d09e, FMUL [+0xa0], CALL 0x0050d0ac
        int32_t nZ = x87_ftol((long double)((long double)*(float *)(node + 0x174) * self->scaleY_60));  // FLD [EBX+0x174] 0x0050d0b1, FMUL [+0x60], CALL 0x0050d0bc
        int32_t nodePy = (nOriginZ - nZ) + (self->surf_314.height >> 1);
        CTacticalMapScreen_BlitClearRadarCircle(self, nodePx, nodePy); // 0x0050d0d1
    }

    // ---- marker loop 1: g_ObjectArrayOwner_5acb90 (0x0050d0e0..0x0050d33a) ----
    void *arr = *(void **)(uintptr_t)&g_ObjectArrayOwner_5acb90;  // pArray contents (clock_fixes idiom)
    int32_t count = arr ? *(int32_t *)((uint8_t *)arr + 0x04) : 0;      // 0x0050d0eb
    for (int32_t i = 0; i < count; i++) {
        uint8_t *o = *(uint8_t **)TacMap_DynArrayElem(arr, i);          // 0x0050d118
        if (!*(void **)(*(uint8_t **)(o + 0x04) + 0x10)) continue;      // 0x0050d120
        uint8_t *o2 = *(uint8_t **)TacMap_DynArrayElem(arr, i);         // inlined again
        if ((*(uint32_t *)(*(uint8_t **)(*(uint8_t **)(o2 + 0x04) + 0x10) + 0x20) & 0x10000) == 0)
            continue;                                                   // 0x0050d15c
        uint8_t *o3 = *(uint8_t **)TacMap_DynArrayElem(arr, i);
        uint8_t *s3 = *(uint8_t **)(o3 + 0x04);
        uint8_t flag = *(uint8_t *)(*(uint8_t **)(s3 + 0x10) + 0x32);   // 0x0050d18f
        uint8_t *o4 = *(uint8_t **)TacMap_DynArrayElem(arr, i);
        uint8_t *s4 = *(uint8_t **)(o4 + 0x04);
        int32_t mx, my;
        CTacticalMapScreen_WorldToMapPixelCoords(self,
            *(float *)(s4 + 0x14), *(float *)(s4 + 0x1c), &mx, &my);    // 0x0050d208
        mx += self->surf_314.rcDest.left;                               // 0x0050d21d
        my += self->surf_314.rcDest.top;                                // 0x0050d227
        if (flag) {                                       // 0x0050d196 JZ -> 0x0050d264
            if (g_wPixelBpp_5bb3fc == 0x10)
                Draw16BitMapMarkerIcon(g_pBackBuffer_5fe230, mx, my, 1,
                    ConvertColor1555ToNative16Bit(0x3e0));              // 0x0050d237
            else
                Draw8BitMapMarkerIcon(g_pBackBuffer_5fe230, mx, my, 1, 0x7e); // 0x0050d25d
        } else {
            if (g_wPixelBpp_5bb3fc == 0x10)
                Draw16BitMapMarkerIcon(g_pBackBuffer_5fe230, mx, my, 1,
                    ConvertColor1555ToNative16Bit(0x7c00));             // 0x0050d2ff
            else
                Draw8BitMapMarkerIcon(g_pBackBuffer_5fe230, mx, my, 1, 0x49); // 0x0050d322
        }
        arr = *(void **)(uintptr_t)&g_ObjectArrayOwner_5acb90;   // reload at 0x0050d332 (count is not)
    }

    // ---- marker loop 2: g_pJumpgateArr_5b74e0 (0x0050d340..0x0050d419) ----
    arr = g_pJumpgateArr_5b74e0;
    count = arr ? *(int32_t *)((uint8_t *)arr + 0x04) : 0;
    for (int32_t i = 0; i < count; i++) {
        uint8_t *sub = *(uint8_t **)(*(uint8_t **)TacMap_DynArrayElem(arr, i) + 0x70); // 0x0050d385/387
        if (!*(void **)(sub + 0x10)) continue;                         // 0x0050d38d
        int32_t mx, my;
        CTacticalMapScreen_WorldToMapPixelCoords(self,
            *(float *)(sub + 0x14), *(float *)(sub + 0x1c), &mx, &my); // 0x0050d3af
        mx += self->surf_314.rcDest.left;
        my += self->surf_314.rcDest.top;
        if (g_wPixelBpp_5bb3fc == 0x10)
            Draw16BitMapMarkerIcon(g_pBackBuffer_5fe230, mx, my, 1,
                ConvertColor1555ToNative16Bit(0x7e00));                 // 0x0050d3dd
        else
            Draw8BitMapMarkerIcon(g_pBackBuffer_5fe230, mx, my, 1, 0x5b); // 0x0050d406
        arr = g_pJumpgateArr_5b74e0;                   // 0x0050d410
    }

    // ---- fortress direction blips: g_pEntityListHead_574c80 (0x0050d41f..0x0050d46c) ----
    for (uint8_t *ent = (uint8_t *)g_pEntityListHead_574c80; ent; ent = *(uint8_t **)ent) {
        uint8_t *vis = *(uint8_t **)(ent + 0x18);                      // 0x0050d42e
        if (vis && (*(uint32_t *)(vis + 0x20) & 0x10000)) {            // 0x0050d435
            uint32_t col = *(uint8_t *)(vis + 0x32) ? self->color_2c : self->color_2e; // 0x0050d43a
            CTacticalMapScreen_DrawFortressDirectionIndicator(self,
                *(float *)(ent + 0x1fc), *(float *)(ent + 0x200),
                *(float *)(ent + 0x20c), col);                         // 0x0050d463
        }
    }

    // ---- marker loop 4: g_DynArrayOwner_5b7508 (0x0050d46e..0x0050d625);
    // its pixels come from the world-origin table directly, NOT from daa0. ----
    arr = *(void **)(uintptr_t)&g_DynArrayOwner_5b7508;    // pArray contents (clock_fixes idiom)
    count = arr ? *(int32_t *)((uint8_t *)arr + 0x04) : 0;
    for (int32_t i = 0; i < count; i++) {
        uint8_t *e1 = TacMap_DynArrayElem(arr, i);                     // 0x0050d4b1
        uint8_t *inner = *(uint8_t **)*(uint8_t **)e1;                 // elem[0][0]
        if (!*(void **)(inner + 0x10)) continue;                       // 0x0050d4ba
        uint8_t *e2 = TacMap_DynArrayElem(arr, i);                     // 0x0050d4e5
        uint8_t *v2 = *(uint8_t **)(**(uint8_t ***)e2 + 0x10);         // inner[0x10]
        if ((*(uint32_t *)(v2 + 0x20) & 0x10000) == 0) continue;       // 0x0050d4ec
        uint8_t *zObj = *(uint8_t **)TacMap_DynArrayElem(arr, i);      // 0x0050d51e -> [ESP+0x14]
        uint8_t *xObj = *(uint8_t **)TacMap_DynArrayElem(arr, i);      // 0x0050d570
        int32_t wOff2 = self->worldId * 0x1c;
        // same 80-bit chains; the slot [ESP+0x18] only ever holds the ftol RESULTS
        // (0x0050d574 MOV [ESP+0x18],EDX), the int SUB is 0x0050d5a0 (A976c, session 137)
        int32_t iOriginX2 = x87_ftol((long double)((long double)(int16_t)RE_GLOBAL(int16_t, 0x00558648 + wOff2) * self->scaleX_9c));  // FILD [ESP+0x18] 0x0050d561, FMUL [+0x9c]
        // M144-52 row: loop-4 products convert via CALL 0x005283d0 __ftol
        // (0x0050d580 / 0x0050d5ac / 0x0050d5bf), not C casts.
        int32_t iWorldX = x87_ftol((long double)((long double)*(float *)(*(uint8_t **)xObj + 0x14) * self->scaleX_5c)); // FLD [EAX+0x14] 0x0050d57a, FMUL [+0x5c], CALL 0x0050d580
        int32_t iOriginZ2 = x87_ftol((long double)((long double)(int16_t)RE_GLOBAL(int16_t, 0x0055864a + wOff2) * self->scaleY_a0));  // FILD 0x0050d59c, FMUL [+0xa0], CALL 0x0050d5ac
        int32_t iWorldZ = x87_ftol((long double)((long double)*(float *)(*(uint8_t **)zObj + 0x1c) * self->scaleY_60)); // FLD [EDX+0x1c] 0x0050d5b9, FMUL [+0x60], CALL 0x0050d5bf
        int32_t px = (iWorldX - iOriginX2) + (self->surf_314.width >> 1) + self->surf_314.rcDest.left;
        int32_t py = (iOriginZ2 - iWorldZ) + (self->surf_314.height >> 1) + self->surf_314.rcDest.top;
        if (g_wPixelBpp_5bb3fc == 0x10)
            Draw16BitMapMarkerIcon(g_pBackBuffer_5fe230, px, py, 1,
                ConvertColor1555ToNative16Bit(0x7fe0));                 // 0x0050d5ea
        else
            Draw8BitMapMarkerIcon(g_pBackBuffer_5fe230, px, py, 1, 0x7f); // 0x0050d60d
        arr = *(void **)(uintptr_t)&g_DynArrayOwner_5b7508;  // 0x0050d619
    }

    CTacticalMapScreen_RenderMapCalloutLabels(self);      // 0x0050d62d

    // Scroll counter: 16-bit ADD, then reset when it exceeds 10 * the step
    // (0x0050d632..0x0050d64d: LEA 5x + SHL 1, JLE keeps the value).
    self->scrollCounter = (int16_t)(self->scrollCounter + self->invScaleX_word);
    if ((int32_t)self->scrollCounter > (int32_t)self->invScaleX_word * 10)
        self->scrollCounter = 0;

    self->camPosX[g_nBlitPage_5bc4d4] = (int16_t)playerPx; // 0x0050d653 (unconditional)
    self->camPosZ[g_nBlitPage_5bc4d4] = (int16_t)playerPy; // 0x0050d667

    if ((uint8_t)self->unk_58 & 1) {                      // 0x0050d67b
        CSpriteSurface_BlitTransparentTo(&self->surf_260, g_pBackBuffer_5fe230); // 0x0050d68f
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x0050d69c
        hoverText = SZ_RETURN_TO_GAME_56ebb4;             // 0x0050d6a1
    }

    CTacticalMapScreen_RenderMissionObjectivesList(self, g_pBackBuffer_5fe230); // 0x0050d6b5

    if (self->tooltipBox)                                 // 0x0050d6ba
        CTooltipBox_Render(self->tooltipBox, g_pBackBuffer_5fe230);   // 0x0050d6ca

    if (g_bCursorStyleTouched_5bb404 == 0)                // 0x0050d6cf
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);    // 0x0050d6e0

    if (g_bSoftwareBlit_5b7fe4) {                          // 0x0050d6e5
        // AddDirtyRect(tracker, &((*(CAnimatedSprite*[gallery+0x1c])->currentFrame)->rcDest), page, 0)
        CAnimatedSprite *anim = *(CAnimatedSprite **)((uint8_t *)g_pCursorGallery_5b78dc + 0x1c);
        CSpriteSurface *frame = anim->currentFrame;       // 0x0050d700
        CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker,
            &frame->rcDest, (int32_t)g_nBlitPage_5bc4d4, 0);           // 0x0050d70d
    }

    // The two pushes at 0x0050d715/0x0050d718 are the Tooltip_UpdateHover stack
    // args (bounds, text); FM_IsLeftDown (0x004e1730, RET 0) is called between them.
    self->unk_40++;                                       // 0x0050d717/0x0050d71e
    int32_t leftDown = FM_IsLeftDown();                   // 0x0050d721
    if (Tooltip_UpdateHover(self->unk_58, leftDown, hoverText, 0))     // 0x0050d72b, RET 8
        self->unk_40 = 0;                                 // 0x0050d734
}
// 5-byte sig (check_hooks: sig length == patch length; the packet's 8-byte
// "83ec1ca180de5b00" was rejected): first five bytes at 0x0050ce20 are
// 83 ec 1c a1 80 (SUB ESP,0x1c; MOV EAX,[0x005bde80]).
RE_REPLACE_SIG(0x0050ce20, CTacticalMapScreen_UpdateAndRenderInGameMap, "tacmap", "83ec1ca180");

// ---------------------------------------------------------------------------
// I33 chunk 5 (session 108): 0x0050d7b0, 0x0050da80, 0x0050daa0, 0x0050db40.
// Bodies re-read from decomp/strat_all.asm THIS session; addresses in comments
// come from that output or from Ghidra output shown this session.
// ---------------------------------------------------------------------------

// 0x0050da80: opens the in-game tactical map overlay (thiscall, RET 0, size 29).
// Callers: 0x00487891, 0x004d0870 (in Render_MasterFrameUpdate 0x004d0350). asm (this session):
//   33c0 XOR EAX,EAX / c6410101 MOV byte[ECX+1],1 (isOpen) /
//   894140 MOV [ECX+0x40],EAX (unk_40) / 884104 MOV byte[ECX+4],AL (isClosing) /
//   8b0dc8785b00 MOV ECX,[0x005b78c8] / 689c000000 PUSH 0x9c / CALL 0x005220f0 / c3 RET
void __attribute__((thiscall)) CTacticalMapScreen_OpenInGameMapOverlay(CTacticalMapScreen *self)
{
    self->isOpen = 1;                                     // 0x0050da82
    self->unk_40 = 0;                                     // 0x0050da86
    self->isClosing = 0;                                  // 0x0050da89 (AL = 0 from XOR EAX)
    SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);                // 0x0050da97 (ECX=[0x005b78c8], RET 4)
}
// 5-byte sig: 33 c0 c6 41 01 at 0x0050da80 (XOR EAX,EAX; MOV byte[ECX+1],1).
RE_REPLACE_SIG(0x0050da80, CTacticalMapScreen_OpenInGameMapOverlay, "tacmap", "33c0c64101");

// 0x0050daa0: world (x,z) -> map pixel in surf_314 (thiscall, RET 0x10, size 149).
// Callers: 0x0050d208/0x0050d2d0/0x0050d3af inside 0x0050ce20 (prologue "51 56 8b f1 57",
// index = worldId*28 via SHL 3 / SUB, MOVSX words at 0x00558648/0x0055864a, the four
// __ftol (0x005283d0) conversions at 0x0050dac5/dad3/db0a/db18, surf_314 width +0x338
// and height +0x33c halved with SAR (floor), stores at 0x0050dae8/db2d, RET 0x10).
// Z axis is inverted: py = iOriginZ - iWorldZ.
void __attribute__((thiscall)) CTacticalMapScreen_WorldToMapPixelCoords(
    CTacticalMapScreen *self, float worldX, float worldZ, int32_t *outX, int32_t *outY)
{
    // index = worldId*28 (SHL 3/SUB at 0x0050daaa), word loads at 0x00558648/0x0055864a.
    // 127i-27 (session 416): the plain (int32_t) cast made GCC emit FSTCW/fldcw-truncate +
    // FISTP DWORD (objdump of the twin: fistpl at 0x006f0be7/0x006f0c07), which SATURATES to
    // 0x80000000 when |product| >= 2^31. The 1998 body CALLs __ftol 0x005283d0, which does
    // FSTCW, OR AH,0x0c, FLDCW, FISTP QWORD, FLDCW-restore, and returns the LOW DWORD
    // (Ghidra disassembly of 0x005283d0..0x005283f6 this session): out-of-int32 WRAPS, and
    // out-of-int64 gives the x87 indefinite value 0x8000000000000000 -> low dword 0.
    // x87.h's x87_ftol reproduces that exactly; the 80-bit product is unrounded (FILD int +
    // FMUL dword at 0x0050dabb/0x0050dabf, and FLD+FMUL dword at 0x0050daca/0x0050dacf).
    int32_t iOriginX = x87_ftol((ld)(int32_t)WORLD_ORIGIN_X(self->worldId) * (ld)self->scaleX_9c);  // 0x0050dabb..0x0050dac5
    int32_t iWorldX  = x87_ftol((ld)self->scaleX_5c * (ld)worldX);                                  // 0x0050daca..0x0050dad3
    *outX = (iWorldX - iOriginX) + (self->surf_314.width >> 1);   // 0x0050dae2..0x0050dae8

    int32_t iOriginZ = x87_ftol((ld)(int32_t)WORLD_ORIGIN_Y(self->worldId) * (ld)self->scaleY_a0);  // 0x0050db00..0x0050db0a
    int32_t iWorldZ  = x87_ftol((ld)self->scaleY_60 * (ld)worldZ);                                  // 0x0050db0f..0x0050db18
    *outY = (iOriginZ - iWorldZ) + (self->surf_314.height >> 1);   // 0x0050db21..0x0050db2d
}
// 5-byte sig: 51 56 8b f1 57 (PUSH ECX; PUSH ESI; MOV ESI,ECX; PUSH EDI).
RE_REPLACE_SIG(0x0050daa0, CTacticalMapScreen_WorldToMapPixelCoords, "tacmap", "51568bf157");

// 0x0050db40: fortress blip + heading indicator, drawn straight into the front
// buffer (thiscall, RET 0x10, 0x0050db40..0x0050def9). Single caller 0x0050d463 in
// 0x0050ce20 (4 pushes, no ADD ESP; the pushed colour dword keeps the caller's
// stale high half - the callee reads only the WORD: MOV DX,[ESP+0x9c] at
// 0x0050dde1 / MOV BL,[ESP+0x9c] at 0x0050de8b).
// Frame: SUB ESP,0x7c + PUSH EBX/EBP/ESI/EDI (0x0050db40..0x0050db48); args then
// live at [ESP+0x90]=worldX, +0x94=worldZ, +0x98=heading, +0x9c=colour at that
// level. The two PUSH ECX (0x0050dbff, 0x0050dc97) are the float argument slots
// the FSTP [ESP] at 0x0050dc39/0x0050dcae fill; FastMath_Cos RETs 4, so after
// each call the frame returns to the base level and every [ESP+..] below is
// read at that base level.
void __attribute__((thiscall)) CTacticalMapScreen_DrawFortressDirectionIndicator(
    CTacticalMapScreen *self, float worldX, float worldZ, float heading, uint16_t color)
{
    int32_t halfX = self->invScaleX2_word >> 1;   // 0x0050db53 MOV AX,[+0x26]; 0x0050db57 SAR AX,1; MOVSX
    int32_t halfY = self->invScaleY_word >> 1;    // 0x0050dbbd MOV DX,[+0x28]; 0x0050dbc3 SAR DX,1; MOVSX
    // dx stays 80-bit for the scale multiply (FLD ST0 at 0x0050db89). Before its
    // FSTP [ESP+0x14] at 0x0050dc00 the exe subtracts worldX from it once more
    // (FSUB dword [ESP+0x90] at 0x0050dbec): dx = (worldX-halfX) - worldX =
    // -halfX, the original's own cancellation; iWorldX above used un-subtracted
    // dx80. dz is FILD'd from the INT scrollCounter
    // (no float round-trip) and cancelled against worldZ (0x0050dc0c..0x0050dc22).
    long double dx80 = (long double)worldX - (long double)halfX;  // 0x0050db64 FILD [ESP+0x18] (slot E-0x74) / 0x0050db6f FSUBR [ESP+0x90] (slot E+0x4, arg1)
    // M140i-12: vDz/vDx are volatile because the asm reloads BOTH rounded slots
    // in the rotation blocks. vDz: FSTP slot E-0x78 at 0x0050dc22, reloaded by FLD
    // slot E-0x78 at 0x0050dc52 and FMUL slot E-0x78 at 0x0050dcc7. vDx: FSTP slot
    // E-0x7c at 0x0050dc00, used by FMUL slot E-0x7c at 0x0050dc58 and FLD slot
    // E-0x7c at 0x0050dcbd. a plain float local lets GCC fold the (ld)(float) trip back to
    // the 80-bit register (memory: float-cast-to-long-double-roundtrip-is-folded).
    volatile float vDz = (float)(((long double)(int32_t)self->scrollCounter + (long double)worldZ)
                       - (long double)worldZ);                    // 0x0050dc10 FILD [ESP+0x1c] (slot E-0x74)..0x0050dc22 FSTP [ESP+0x18] (slot E-0x78)
    volatile float vDx = (float)(dx80 - (long double)worldX);  // 0x0050dbec FSUB [ESP+0x90], FSTP [ESP+0x14] 0x0050dc00

    // blip centre in surf_314 pixels (0x0050db76..0x0050dbe0, then 0x0050dbec..0x0050dc06):
    int32_t iOriginX = x87_ftol((long double)((float)WORLD_ORIGIN_X(self->worldId) * self->scaleX_9c));  // FILD; FMUL [+0x9c]; ftol 0x0050db84
    int32_t iWorldX  = x87_ftol((long double)(dx80 * (long double)self->scaleX_5c));                     // FLD ST0; FMUL [+0x5c]; ftol 0x0050db90
    int32_t px = (iWorldX - iOriginX) + (self->surf_314.width >> 1) + self->surf_314.rcDest.left;  // +0x338 SAR; +0x318

    int32_t iOriginZ = x87_ftol((long double)((float)WORLD_ORIGIN_Y(self->worldId) * self->scaleY_a0));  // 0x0050dba2.. ftol 0x0050dbb8
    int32_t iWorldZ  = x87_ftol((long double)(((long double)halfY + (long double)worldZ) * (long double)self->scaleY_60)); // 0x0050dbcd.. ftol 0x0050dbdb
    int32_t py = (iOriginZ - iWorldZ) + (self->surf_314.height >> 1) + self->surf_314.rcDest.top;   // +0x33c SAR; +0x31c

    // heading indicator (0x0050dc26..0x0050dcf4). Both angles go through
    // FastMath_Cos (0x004ada30, RET 4, float arg): cosA = Cos(heading -
    // FLT_PI_53db78*FLT_HALF_53db84) at 0x0050dc3c and recomputed at 0x0050dcae,
    // cosB = Cos(heading) at 0x0050dc4d and 0x0050dcb8 (arg = PUSH EBX,
    // EBX = [ESP+0x98] at 0x0050dc41 = the heading float bits).
    //   rx = cosB*dx + dz*cosA   (0x0050dc52..0x0050dc62 FLD/FXCH/FMUL/FXCH/FMUL/FADDP)
    //   rz = cosB*dz - dx*cosA   (0x0050dcbd..0x0050dcd1, FCHS before FADDP)
    // with dx/dz read from their rounded float slots. FCOM/FNSTSW/TEST AH,0x41
    // (<= or unordered): !v>0 -> v -= FLT_HALF(0.5), v>0 -> v -= FLT_M1(-1.0)
    // (0x0050dc64..0x0050dc7f, repeated 0x0050dcd1..0x0050dce6). The ftol results
    // wrap through MOVSX AX (int16) at 0x0050dc90 / 0x0050dcf1.
    float cosA = FastMath_Cos(heading - FLT_PI_53db78 * FLT_HALF_53db84);  // FSTP rounds the arg at 0x0050dc39
    float cosB = FastMath_Cos(heading);
    long double rx = (long double)cosB * (long double)vDx + (long double)vDz * (long double)cosA;
    if (!(rx > (long double)FLT_ZERO_53dba0)) rx -= (long double)FLT_HALF_53db84;  // JNZ -> 0x0050dc79
    else                                      rx -= (long double)FLT_M1_53dba4;    // 0x0050dc71
    int16_t rotX = (int16_t)(int32_t)rx;
    float cosA2 = FastMath_Cos(heading - FLT_PI_53db78 * FLT_HALF_53db84);  // 0x0050dcae
    float cosB2 = FastMath_Cos(heading);                                    // 0x0050dcb8
    long double rz = (long double)cosB2 * (long double)vDz - (long double)vDx * (long double)cosA2;
    if (!(rz > (long double)FLT_ZERO_53dba0)) rz -= (long double)FLT_HALF_53db84;  // JNZ -> 0x0050dce6
    else                                      rz -= (long double)FLT_M1_53dba4;    // 0x0050dcde
    int16_t rotZ = (int16_t)(int32_t)rz;

    // second projection with the rotated offsets (0x0050dcf8..0x0050ddb6):
    // rotX is rounded through a float slot (FSTP [ESP+0x20] at 0x0050dca7, FLD at
    // 0x0050dd2e) but rotZ is FILD'd from the int (0x0050dcfb) - keep both halves
    // in 80-bit for the scale multiply, as the original does.
    int32_t iOriginX2 = x87_ftol((long double)((float)WORLD_ORIGIN_X(self->worldId) * self->scaleX_9c));  // 0x0050dd1f.. ftol 0x0050dd29
    int32_t iArrowX   = x87_ftol((long double)(((long double)(float)rotX + (long double)worldX) * (long double)self->scaleX_5c)); // 0x0050dd2e.. ftol 0x0050dd3e
    int32_t arrowPx = (iArrowX - iOriginX2) + (self->surf_314.width >> 1) + self->surf_314.rcDest.left;  // 0x0050dd4f..0xdd5b
    int32_t iOriginZ2 = x87_ftol((long double)((float)WORLD_ORIGIN_Y(self->worldId) * self->scaleY_a0));  // 0x0050dd5f.. ftol 0x0050dd74
    int32_t iArrowZ   = x87_ftol((long double)(((long double)rotZ + (long double)worldZ) * (long double)self->scaleY_60));          // FILD; FADD [+0x94]; FMUL [+0x60] ftol 0x0050dd7e
    int32_t arrowPy = (iOriginZ2 - iArrowZ) + (self->surf_314.height >> 1) + self->surf_314.rcDest.top;  // 0x0050dd89..0xdda5

    // the desc block (SUB ESP locals +0x20) is NOT initialised by the original;
    // LockSurfaceAndGetPixelsWithDesc (0x00500b80, rebuilt in font.cpp:1711)
    // writes +0x00 and the Lock fills the rest. The pixel stride is read from
    // desc+0x10 (IMUL [ESP+0x30] at 0x0050ddd0/0x0050de19/0x0050de78/0x0050deb5),
    // NOT the DDSURFACEDESC lPitch the M048 reply used.
    uint32_t desc[27];                                   // 0x6c bytes, uninitialised like the original
    const int32_t *mX = BLIP1_X_56eae0, *mY = BLIP1_Y_56eb10,
                  *mC = (const int32_t *)(uintptr_t)0x0056eb40;
    const int32_t *aX = BLIP2_X_56eb70, *aY = BLIP2_Y_56eb88,
                  *aC = (const int32_t *)(uintptr_t)0x0056eba0;

    if (g_wPixelBpp_5bb3fc == 0x10) {                    // 0x0050dd97 CMP word [0x005bb3fc],0x10
        uint8_t *bits = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(g_pBackBuffer_5fe230, desc);  // 0x0050dd9f/0xddad (JNZ)/0xddb3; no NULL check (0x0050ddb8 stores bits straight away)
        int32_t pitch = (int32_t)desc[4];                // [ESP+0x30] = desc+0x10
        for (int i = 0; i < 12; i++)                     // CMP ECX,0x30 step 4 (0x0050ddf8)
            *(uint16_t *)(bits + (mY[i] + py) * pitch + (mX[i] + px) * 2) =
                mC[i] ? color : self->color_2a;          // 0x0050dde1 MOV DX,colour / 0x0050ddee fallback [+0x2a]
        for (int i = 0; i < 5; i++)                      // CMP ECX,0x14 (0x0050de44)
            *(uint16_t *)(bits + (aY[i] + arrowPy) * pitch + (aX[i] + arrowPx) * 2) =
                aC[i] ? color : self->color_2a;          // 0x0050de30/0xde3a
        // Unlock: vtable slot +0x80 on [0x005fe230] with arg 0 (0x0050de49..0xde53, no ADD ESP -> stdcall RET 4)
        ((void (__attribute__((stdcall)) *)(void *, uint32_t))
            (*(void ***)g_pBackBuffer_5fe230)[0x80 / 4])(g_pBackBuffer_5fe230, 0);
    } else {
        uint8_t *bits = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(g_pBackBuffer_5fe230, desc);  // 0x0050de63
        int32_t pitch = (int32_t)desc[4];
        uint8_t c8 = (uint8_t)color;                     // 0x0050de8b MOV BL,[ESP+0x9c] (low BYTE of the colour WORD)
        uint8_t fb8 = (uint8_t)self->color_2a;           // 0x0050de94 MOV BL,[ESI+0x2a]
        for (int i = 0; i < 12; i++)                     // 0x0050de9c CMP EDX,0x30
            *(bits + (mY[i] + py) * pitch + mX[i] + px) = mC[i] ? c8 : fb8;
        for (int i = 0; i < 5; i++)                      // 0x0050dedd CMP EDX,0x14
            *(bits + (aY[i] + arrowPy) * pitch + aX[i] + arrowPx) = aC[i] ? c8 : fb8;
        ((void (__attribute__((stdcall)) *)(void *, uint32_t))
            (*(void ***)g_pBackBuffer_5fe230)[0x80 / 4])(g_pBackBuffer_5fe230, 0);  // 0x0050dee2..0xdeec
    }
}
// 5-byte sig: 83 7c 53 55 -> bytes at 0x0050db40 are 83 ec 7c 53 55 (SUB ESP,0x7c; PUSH EBX; PUSH EBP).
RE_REPLACE_SIG(0x0050db40, CTacticalMapScreen_DrawFortressDirectionIndicator, "tacmap", "83ec7c5355");

// 0x0050d7b0: the pre-mission briefing screen, once per frame (thiscall, RET 0,
// 0x0050d7b0..0x0050da74). Frame: SUB ESP,0x8 + PUSH EBP/ESI/EDI; local [ESP+0xc]
// holds the tooltip string pointer (0x0050d7c1 = 0). The two early exits (not
// screen 6; transition still opening) run POPx3 + ADD ESP,0x8 + RET (the pushed
// Sound_Stop slot is popped by that callee, RET 4 - see the extern fix).
void __attribute__((thiscall)) CTacticalMapScreen_UpdateAndRenderMissionBriefing(CTacticalMapScreen *self)
{
    const char *tooltipText = 0;                          // 0x0050d7c1
    g_bCursorStyleTouched_5bb404 = 0;                     // 0x0050d7c5 (reply "g_CursorFlag")
    if (!g_pModalDialog_5b9a18)                                  // 0x0050d7b3 CMP [0x005b9a18] (reply "g_Unk9a18")
        CTacticalMapScreen_ProcessBriefingInput(self);    // 0x0050d7ce (0x0050ebf0, RET 0)

    if (g_mainMenuSel_5bd504 != 6) {                      // 0x0050d7d3 (reply "g_NextScreenMode"; the asm global is 0x005bd504)
        Sound_Stop(g_SoundMgr_5b78c8, &self->unk_1a4);       // 0x0050d7e9 (ADD ESI,0x1a4; PUSH ESI; ECX=[0x005b78c8])
        Sound_DestroyStream(g_SoundMgr_5b78c8, &self->unk_1a4); // 0x0050d7f5 (0x00520bb0, RET 4)
        return;                                           // 0x0050d7fa..0x0050d800
    }

    if (!self->isBriefingOpenTransitionDone) {            // 0x0050d801
        CTacticalMapScreen_StepBriefingOpenTransition(self); // 0x0050d80a (0x0050f430, RET 0)
        if (!self->isBriefingOpenTransitionDone)          // 0x0050d80f
            return;                                       // JZ 0x0050da6e
        self->briefingFrameCount = 0;                     // 0x0050d81a
        return;
    }

    self->briefingFrameCount++;                           // 0x0050d824..0x0050d82e
    CDirtyRectTracker_RestoreDirtyRectsFromSurface(       // 0x0050d844 (0x004fee80, RET 8)
        self->dirtyRectTracker, self->surf_1ac.surface, (int32_t)g_nBlitPage_5bc4d4); // [0x005bc4d4]

    if (!self->briefingScrollDone) {                      // 0x0050d849
        // 0x0050d850..0x0050d872: FSUB the FLOAT [-0.2f] at 0x0053db9c (reply said
        // "-= 0.5f" - the constant is -0.2 and the sign is FSUB, so the offset grows
        // by 0.2). FST (not FSTP) at 0x0050d85c leaves the un-rounded 80-bit value on
        // the stack: top = ftol(un-rounded), bottom = ftol of the rounded FST'd copy.
        long double off = (long double)self->scrollOffsetFloat - (long double)FLT_M02_53db9c;
        self->scrollOffsetFloat = (float)off;             // FST 0x0050d85c
        long double offMax = (long double)self->scrollOffsetMaxFloat - (long double)FLT_M02_53db9c;
        // volatile forces the store to the 4-byte slot and the reload before the
        // second ftol, so bottom converts the ROUNDED float (FLD [ESP+0x10] at
        // 0x0050d87d), not an excess-precision register copy (A976d, session 137).
        volatile float roundedMax = (float)offMax;        // FST [ESP+0x10] 0x0050d86e
        self->scrollOffsetMaxFloat = roundedMax;          // FSTP 0x0050d872 (same rounded value)
        int32_t top = x87_ftol((long double)off), bottom = x87_ftol((long double)roundedMax);   // ftol 0x0050d878/0x0050d889
        self->briefingTextRect.top = top;                 // 0x0050d883 (+0xd8)
        self->briefingTextRect.bottom = bottom;           // 0x0050d894 (+0xe0)
        if (bottom >= self->briefingPanelRect.bottom) {   // 0x0050d89a JL
            self->briefingTextRect.top = top + self->briefingPanelRect.bottom - bottom;  // 0x0050d89e..0x0050d8ac
            self->briefingTextRect.bottom = self->briefingPanelRect.bottom;
            self->briefingScrollDone = 1;
        }
    }

    if (self->isBriefingOpenTransitionDone) {             // 0x0050d8b2 (always taken here)
        if (self->unk_40 < (int32_t)g_nDrawPage_5b7bd4) { // 0x0050d8b9/0x0050d8be (reply "g_NumBackBuffers"; asm global 0x005b7bd4)
            CSpriteSurface_BlitTransparentTo(&self->surf_1ac, g_pBackBuffer_5fe230);  // 0x0050d8d0
            if (g_wCurrentBiomeId != 0x10 && g_wCurrentBiomeId != 0x18)   // 0x0050d8d5 (reply "g_CurrentMissionIndex")
                CSpriteSurface_BlitTransparentTo(&self->surf_314, g_pBackBuffer_5fe230); // 0x0050d8f4
            // 0x0050d902 inside the unk_40 branch (the AI audit flagged the reply's
            // STEP 1 placement; the JGE at 0x0050d8c6 skips this call):
            CTacticalMapScreen_RenderMissionObjectivesList(self, g_pBackBuffer_5fe230); // 0x0050efd0, RET 4
        }
    }

    // 0x0050d907..0x0050d92f: front-buffer vtable slot +0x1c BltFast(front,
    // x = statusBoxRect.left [+0xf4], y = statusBoxRect.top [+0xf8], surf_3b8,
    // &briefingTextRect [+0xd4], 0x11) - push order 0x11 / ESI+0xd4 / [+0x3b8] /
    // [+0xf8] / [+0xf4] / this:
    ((void (__attribute__((stdcall)) *)(void *, int, int, void *, void *, uint32_t))
        (*(void ***)g_pBackBuffer_5fe230)[0x1c / 4])(
            g_pBackBuffer_5fe230, self->statusBoxRect.left, self->statusBoxRect.top,
            self->surf_3b8, &self->briefingTextRect, 0x11);

    if (self->tooltipBox)                                 // 0x0050d932..0x0050d942
        CTooltipBox_Render(self->tooltipBox, g_pBackBuffer_5fe230);   // 0x00504b40, RET 4

    CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker, &self->statusBoxRect,
                                   (int32_t)g_nBlitPage_5bc4d4, 0);    // 0x0050d957 (0x004fed10, RET 0xc)

    CTacticalMapScreen_RenderMapCalloutLabels(self);      // 0x0050d95e (0x0050f890, RET 0)

    if (self->unk_58 & 1) {                               // 0x0050d963
        if (self->hoverActionId == 0xb) {                 // 0x0050d96c
            CSpriteSurface_BlitTransparentTo(&self->surf_2d8, g_pBackBuffer_5fe230);  // 0x0050d97d
            tooltipText = kStr_56ebe0;         // "Return to Game Setup" (0x0050d98a)
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);             // 0x0050d992
        } else {
            CSpriteSurface_BlitTransparentTo(&self->surf_260, g_pBackBuffer_5fe230);  // 0x0050d9a5
            tooltipText = kStrPlayGame_56d4fc;         // "Play Game" (0x0050d9b2)
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);             // 0x0050d9ba
        }
    } else if (self->hoverActionId == 0xb) {              // 0x0050d9c1
        CSpriteSurface_BlitTransparentTo(&self->surf_29c, g_pBackBuffer_5fe230);      // 0x0050d9d2
    }

    if (self->unk_58 & 2) {                               // 0x0050d9d7
        CSpriteSurface_BlitTransparentTo(&self->surf_224, g_pBackBuffer_5fe230);      // 0x0050d9ea
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x0050d9f7
        tooltipText = SZ_GO_BACK_PREV;             // "Go Back to Previous Screen" (0x0050d9fc)
    } else if (self->hoverActionId == 1) {                // 0x0050da06
        CSpriteSurface_BlitTransparentTo(&self->surf_1e8, g_pBackBuffer_5fe230);      // 0x0050da18
    }

    CTacticalMapScreen_RenderBriefingScrollArrows(self, g_pBackBuffer_5fe230);  // 0x0050da26 (0x0050f780, RET 4)
    self->unk_40++;                                       // 0x0050da2b..0x0050da2f

    if (g_bCursorStyleTouched_5bb404 == 0)                // 0x0050da32
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);    // 0x0050da43

    int32_t isLeftDown = FM_IsLeftDown();                 // 0x0050da54 (0x004e1730, RET 0; ECX=0x5b9cdc set but the body reads [0x005ee770])
    if (Tooltip_UpdateHover(self->unk_58, isLeftDown, tooltipText, 0)) // 0x0050da5e (0x004e90d0, RET 8)
        self->unk_40 = 0;                                 // 0x0050da67
}
// 5-byte sig: 83 ec 08 a1 18 at 0x0050d7b0 (SUB ESP,8; MOV EAX,[0x005b9a18]).
// (The packet's 8-byte "83ec08a1189a5b00" must be trimmed to 5: check_hooks requires
// sig length == patch length.)
RE_REPLACE_SIG(0x0050d7b0, CTacticalMapScreen_UpdateAndRenderMissionBriefing, "tacmap", "83ec08a118");

// ---------------------------------------------------------------------------
// I33 last chunk (session 109): 0x0050df00 / 0x0050e040 / 0x0050e110 / 0x0050e2e0.
// Bodies re-read from decomp/strat_all.asm 348945..349061 (df00),
// 349062..349187 (e040), 349656..349734 (e6c0 caller, NOT rebuilt: only caller of
// both helpers) THIS session. Pack/audit bodies are hypotheses; corrections noted.
// ---------------------------------------------------------------------------

// 0x0050df00: __stdcall(buffer, pitch, cx, cy, radius), RET 0x14, size 314.
// Draws the 8 symmetric points of a 1-pixel circle outline into an 8-bit mask.
// NOT the classic midpoint "d" form the M048 reply used: the exe keeps a
// squared-error pair (frame slots [ESP+0x1C]/[ESP+0x10] after the prologue
// SUB ESP,0x18 + PUSH EBX/EBP/ESI + PUSH EDI at 0x0050df2c):
//   e = r*r (0x0050df10), k = (r-1)*r (0x0050df17), twoY = 2r (0x0050df21);
//   per iteration e += 1 - 2*x_new (0x0050dfde..0x0050dff0, slot [ESP+0x18]=2x);
//   branch taken when (uint32_t)e <= (uint32_t)k (CMP 0x0050dff6 / JA 0x0050dffc
//   is UNSIGNED, A946e: at radius 0 e goes to -1, unsigned skips the correction,
//   signed ran it), and it
//   does rowY1 -= pitch (EDI, 0x0050e006), rowY2 += pitch (arg4 slot,
//   0x0050e00c SUB EBP,EBX with EBX=-pitch), twoY -= 2 (0x0050e01a), y--
//   (0x0050e01d DEC ESI), k -= twoY_new (0x0050e01e).
// The two "equator" rows start at cx*pitch: [ESP+0x14] moves DOWN one row per
// iteration (0x0050dfcc MOV [ESP+0x14] E-0x14), [ESP+0x3C] (E+0x14 arg5 slot, reused as scratch at 0x0050dfda) moves UP
// by adding -pitch (0x0050dfd0/0x0050dfd4). Loop back-edge 0x0050e02a JLE, exit
// test x > y at 0x0050e028.
// T10 chunk 4 (this session): frame map re-checked from the raw asm. After
// SUB ESP,0x18 + PUSH EBX/EBP/ESI the args sit at [ESP+0x28]=buffer, +0x2c=pitch,
// +0x30=cx, +0x34=cy, +0x38=radius; after PUSH EDI at 0x0050df2c each moves +4.
// 0x0050df28 loads [ESP+0x34] (E+0x10 arg4) BEFORE that push, so EAX = cy (rows); 0x0050df45 (E+0xc arg3, stores [ESP+0x14] (E-0x14) at 0x0050df49)
// loads the same spelling AFTER it, so EAX = cx (columns) in the loop. Frame
// slots after PUSH EDI: e [+0x1c], k [+0x10], twoY [+0x24], -pitch [+0x20],
// 2x [+0x18], rowDown [+0x14], rowUp [+0x3c] (arg5 slot), rowY2 [+0x38] (arg4
// slot, dead after 0x0050df34).
// Sole caller CTacticalMapScreen_BuildRadarCircleMask 0x0050e6c0 (not rebuilt,
// RET 4): 0x0050e72a..0x0050e735 pushes (maskUnits, maskUnits, maskUnits, pitch,
// buffer) then CALL, so cx = cy = radius = radarRadiusMaskUnits [+0x3c] and the
// pitch arg is (int16)radarMaskPitch [+0x20] = 2*(maskUnits+1) (0x0050e6da..
// 0x0050e6e7: MOV CX,[+0x3c]; INC CX; SHL ECX,1; MOV [+0x20],CX).
void __attribute__((stdcall)) RasterizeCircleOutlineMask(
    uint8_t *buffer, int32_t pitch, int32_t cx, int32_t cy, int32_t radius)
{
    int32_t e = radius * radius;            // 0x0050df10
    int32_t k = (radius - 1) * radius;      // 0x0050df17
    int32_t twoY = 2 * radius;              // 0x0050df21
    int32_t rowY1 = (cy + radius) * pitch;  // EDI, 0x0050df2f/0x0050df3b
    int32_t rowY2 = (cy - radius) * pitch;  // 0x0050df34..0x0050df43 (kept in the arg4 slot)
    int32_t rowDown = cy * pitch;           // [ESP+0x14], +pitch per iteration (0x0050dfcc)
    int32_t rowUp   = cy * pitch;           // [ESP+0x3C], -pitch per iteration (0x0050dfd4)
    int32_t x = 0, y = radius;              // EDX / ESI
    for (;;) {
        buffer[rowY2 + cx + x] = 1;         // 0x0050df67..0x0050df77
        buffer[rowY2 + cx - x] = 1;
        buffer[rowY1 + cx + x] = 1;         // 0x0050df7c..0x0050df90
        buffer[rowY1 + cx - x] = 1;
        buffer[rowUp + cx + y] = 1;         // 0x0050df94..0x0050dfa3 ([ESP+0x3C])
        buffer[rowUp + cx - y] = 1;
        buffer[rowDown + cx + y] = 1;       // 0x0050dfa8..0x0050dfbd ([ESP+0x14])
        buffer[rowDown + cx - y] = 1;
        x++;                                // 0x0050dfb6 INC EDX
        rowDown += pitch;                   // 0x0050dfc2..0x0050dfcc
        rowUp   -= pitch;                   // 0x0050dfd0..0x0050dfda
        e += 1 - 2 * x;                     // 0x0050dfde..0x0050dff0 (slot [ESP+0x18] = 2x)
        if ((uint32_t)e <= (uint32_t)k) {   // 0x0050dff6 CMP EBX(new e),EBP(k) / 0x0050dffc JA (unsigned)
            rowY1 -= pitch;                 // 0x0050e006
            rowY2 += pitch;                 // 0x0050e00c
            twoY -= 2;                      // 0x0050e01a
            y--;                            // 0x0050e01d
            k -= twoY;                      // 0x0050e01e (k -= twoY after it is decremented)
        }
        if (x > y) break;                   // 0x0050e028 CMP EDX,ESI / 0x0050e02a JLE back
    }
}
// 5-byte sig: 83 ec 18 53 55 (SUB ESP,0x18; PUSH EBX; PUSH EBP).
RE_REPLACE_SIG(0x0050df00, RasterizeCircleOutlineMask, "tacmap", "83ec185355");

// 0x0050e040: __stdcall(buffer, width, height, cx, cy, radius), RET 0x18, size 202.
// For each row minY..maxY (inclusive, driven by a counter maxY-minY+1 at
// 0x0050e08b/0x0050e097/0x0050e0f2..0x0050e101): scan right from minX for the
// first NONZERO byte (0x0050e0a6..0x0050e0bd), scan left from maxX for the last
// one (0x0050e0c3..0x0050e0d3), then fill the columns [left, right) with 1 via
// REP STOSD 0x01010101 + REP STOSB tail (0x0050e0df..0x0050e0f0).
// CORRECTION (session 529, audit A946e + second check A646e): the M048 reply WAS
// right; the Session-126 "dead flag clamp" note was a MISREAD. This session read
// the prologue asm: SUB EBP,ECX at 0x0050e04d (EBP = cx, ECX = radius) is the
// flag-setting instruction (SUB writes SF), the PUSH EDI at 0x0050e04f does not
// touch flags, and JNS 0x0050e050 / XOR EBP,EBP at 0x0050e052 clamp EBP to 0 -
// so minX = max(cx - radius, 0) is LIVE and never depended on caller SF. At the
// only call site (0x0050e74c) cx == radius, so the original scans from column 0
// while the pre-fix rebuild (minX = cx) started at the centre and left the whole
// left half of the radar circle unfilled.
// Clamps: minX = max(cx-radius,0) (0x0050e04d/0x0050e050/0x0050e052),
// maxX = min(cx+radius, width) (0x0050e058..0x0050e05f,
// signed JLE), maxY = min(cy+radius, height) (0x0050e069..0x0050e070),
// minY = max(cy-radius, 0) (0x0050e072..0x0050e076 JNS/XOR after the SUB), and
// return when minY > maxY (0x0050e078 CMP / JG 0x0050e103 epilogue).
// Note row[maxX] is read even when maxX == width (one byte past the row width):
// kept faithful - in the only real use the buffer is pitch*pitch and the next
// row's byte 0 stands there.
void __attribute__((stdcall)) FillRasterizedCircleInteriorMask(
    uint8_t *buffer, int32_t width, int32_t height, int32_t cx, int32_t cy, int32_t radius)
{
    int32_t minX = cx - radius;             // 0x0050e04d SUB EBP,ECX
    if (minX < 0) minX = 0;                 // 0x0050e050 JNS / 0x0050e052 XOR EBP,EBP
    int32_t maxX = cx + radius;             // 0x0050e058 LEA EBX,[ECX+EAX]
    if (maxX > width) maxX = width;         // 0x0050e05b..0x0050e05f
    int32_t maxY = cy + radius;             // 0x0050e069 LEA EAX,[ECX+EDX]
    if (maxY > height) maxY = height;       // 0x0050e06c..0x0050e070
    int32_t minY = cy - radius;             // 0x0050e072 SUB EDX,ECX
    if (minY < 0) minY = 0;                 // 0x0050e074..0x0050e076
    if (minY > maxY) return;                // 0x0050e078 CMP / 0x0050e07a JG epilogue
    for (int32_t y = minY; y <= maxY; y++) { // counter loop 0x0050e0f2..0x0050e101
        uint8_t *row = buffer + y * width;  // ESI base: +minY*width at 0x0050e086/0x0050e091
        int32_t left = minX;                // cursor starts at EBP (0x0050e0ae MOV EAX,EBP)
        while (left < maxX && row[left] == 0) left++;   // 0x0050e0a6..0x0050e0bd
        if (left < maxX) {                  // 0x0050e0bf CMP EAX,EBX / JGE next row
            int32_t right = maxX;           // 0x0050e0c6 MOV EDX,EBX
            while (right > left && row[right] == 0) right--; // 0x0050e0c3..0x0050e0d3
            if (right > left)               // 0x0050e0d5 CMP EDX,EAX JLE / 0x0050e0d9 CMP EDI,ECX JZ
                memset(row + left, 1, (size_t)(right - left)); // 0x0050e0df..0x0050e0f0
        }
    }
}
// 5-byte sig: 8b 44 24 10 8b (the reply's "8b4424108b4c2418" is 8 bytes; the patch
// and the checker require exactly the 5 patch bytes).
RE_REPLACE_SIG(0x0050e040, FillRasterizedCircleInteriorMask, "tacmap", "8b4424108b");

// 0x0050e110: __thiscall(self, worldX, worldZ), RET 8 (0x0050e2d2; callers push two
// floats, no ADD ESP), size 464 (0x0050e110..0x0050e2d2). Prologue PUSH ECX/EBX/EBP/
// ESI/EDI (0x0050e110..0x0050e119); args then at [ESP+0x18]=worldX, [ESP+0x1C]=worldZ;
// py kept at [ESP+0x10] (0x0050e196), rem/endY/col0 at [ESP+0x18]/[ESP+0x1C].
// World->map pixel conversion is the same four __ftol (0x005283d0) products as
// 0x0050daa0: MOVSX word [0x00558648/0x0055864a + worldId*28] (SHL3/SUB/SHL2 at
// 0x0050e11c..0x0050e121), FILD + FMUL [+0x9c]/[+0xa0] for the origin, FLD [+0x5c]/
// [+0x60] * world coord (0x0050e124..0x0050e17d); px partial = (iWorldX-iOriginX) +
// (surf_314.width [+0x338] SAR 1) at 0x0050e161..0x0050e16d, py at 0x0050e188..0x0050e192.
// Radar block 0x0050e182..0x0050e1cb: ECX = [0x005b6ed0] (g_pFocusObj) TESTed at
// 0x0050e194 (NOT the width); thiscall CRadarDisplay_UpdateEffectiveRangeAndScale(0x0048b960) PUSH 0 RET 4 at
// 0x0050e19e; radius = MOVSX word [obj+6] FILD'd then FST to a slot (float round),
// FCOMP [+0x64] - BuildRadarCircleMask(0x0050e6c0, RET 4) runs ONLY when they differ
// (0x0050e1bc..0x0050e1c1 JNZ skips on EQUAL - the reply's != direction is right).
// Early-out 0x0050e1cf..0x0050e1e4: px==[+0x6c] && py==[+0x70] && [+0x64]==[+0x68]
// float compare. startX = max(radius-px,0) 0x0050e1f3..0x0050e1ff; maskDim = MOVSX
// word [+0x20]; rem = maskDim - radius (0x0050e205/0x0050e207 - the STEP 2 audit fix
// is confirmed: endX/endY use rem, not radius); endX = min(rem + (g_nScreenWidth_5b75e0
// - px), maskDim) 0x0050e209..0x0050e21c; startY = max(radius-py,0) 0x0050e21e..
// 0x0050e225; endY = min(rem + (g_nScreenHeight_5b7834 - py), maskDim) 0x0050e227..
// 0x0050e244. Loop rows: EBP = mapRow (py+startY-radius), EDX = mapRowEnd (py+endY-
// radius), test (mapRow AND 0xffff) < mapRowEnd SIGNED (0x0050e279..0x0050e280 entry,
// 0x0050e2c4..0x0050e2cb back; mapRowEnd is re-loaded from the slot after the CALL at
// 0x0050e2b7, so clobbering EDX in the span scan is harmless). Cols in map space:
// col0 = px+startX-radius, colEnd = px+endX-radius (0x0050e24a/0x0050e259/0x0050e263).
// CFogOfWarSpanMap_RevealScanlineSpan (0x00504140, thiscall RET 0xc) is called with
// ECX = [+0x19c] WITHOUT a NULL check (0x0050e2a8).
void __attribute__((thiscall)) CTacticalMapScreen_RevealRadarCircleInFogOfWar(
    CTacticalMapScreen *self, float worldX, float worldZ)
{
    // M142b (edge-fp sweep): the four conversions are CALL 0x005283d0 __ftol (FISTP
    // QWORD, RC=toward-zero; NaN/overflow -> low dword 0), not the C (int32_t) cast
    // (FISTP DWORD, indefinite 0x80000000) - an injected NaN worldX made
    // radarCenterMapX 0x80000000 vs the original 0 (orig 00000000 new 80000000).
    // Same pattern as the 0x0050daa0 twin at tacmap.cpp:1474 (x87.h x87_ftol).
    int32_t iOriginX = x87_ftol((ld)(int32_t)WORLD_ORIGIN_X(self->worldId) * (ld)self->scaleX_9c);  // 0x0050e124.. FILD/FMUL [+0x9c]/ftol
    int32_t iWorldX  = x87_ftol((ld)self->scaleX_5c * (ld)worldX);                                  // 0x0050e133.. FLD/FMUL/ftol
    int32_t px = (iWorldX - iOriginX) + (self->surf_314.width >> 1);   // 0x0050e16b SAR [+0x338]

    int32_t iOriginZ = x87_ftol((ld)(int32_t)WORLD_ORIGIN_Y(self->worldId) * (ld)self->scaleY_a0);  // 0x0050e146.. FILD/FMUL [+0xa0]/ftol
    int32_t iWorldZ  = x87_ftol((ld)self->scaleY_60 * (ld)worldZ);                                  // 0x0050e155.. FLD/FMUL/ftol
    int32_t py = (iOriginZ - iWorldZ) + (self->surf_314.height >> 1);  // 0x0050e190 SAR [+0x33c]

    if (g_pFocusObj_5b6ed0) {                                        // 0x0050e182/0x0050e194
        CRadarDisplay_UpdateEffectiveRangeAndScale(g_pFocusObj_5b6ed0, 0);                    // 0x0050e19e CALL 0x0048b960
        // MOVSX word [obj+6] (0x0050e1a9), FILD + FST slot (0x0050e1b1/0x0050e1b5):
        // an exact int->float, passed to BuildRadarCircleMask as that rounded float.
        float curRadius = (float)(int16_t)*(const int16_t *)((const uint8_t *)g_pFocusObj_5b6ed0 + 6);
        // 0x0050e1b9 FCOMP dword [+0x64] / 0x0050e1be TEST AH,0x40 / 0x0050e1c1 JNZ
        // 0x0050e1cf: rebuild the mask ONLY when C3=0, i.e. ORDERED and unequal.
        // C3=1 covers EQUAL *AND UNORDERED* (memory: x87-fcom-flags-cmp-style) -
        // with radarRadiusWorld a NaN the old `!=` built the mask where 1998 skips
        // it (M144-11 row 0x0050e110 X87_COMPARE_FLAGS, asm THIS session; armed by
        // the fArm==3 case of RE_SELFTEST(0x0050e110)).
        const float rwGate = self->radarRadiusWorld;
        if ((curRadius < rwGate) || (rwGate < curRadius))
            CTacticalMapScreen_BuildRadarCircleMask(self, curRadius); // 0x0050e6c0 RET 4
    }

    // 0x0050e1d9 FLD dword [+0x64]; 0x0050e1dc FCOMP [+0x68]; 0x0050e1e1 TEST
    // AH,0x40; 0x0050e1e4 JNZ 0x0050e2cd - and 0x0050e2cd is the POP/RET 8
    // epilogue, so the branch RETURNS when C3 (AH bit6) is set, i.e. EQUAL
    // *OR UNORDERED* (memory: x87-fcom-flags-cmp-style). The old mirror note
    // "JNZ->work" was wrong and `==` continued on NaN where 1998 returns -
    // fixed session 539, proven by the NaN arms of RE_SELFTEST(0x0050e110).
    float rw = self->radarRadiusWorld, rp = self->radarRadiusPrev;
    bool orderedUnequal = (rw < rp) || (rp < rw);   // C0/C2 set = ordered !=
    if (px == self->radarCenterMapX && py == self->radarCenterMapY &&
        !orderedUnequal)
        return;

    // 0x0050e1ea MOV ECX,[+0x64] / 0x0050e1f0 MOV [+0x68],ECX: a RAW dword
    // copy, an sNaN payload survives (memory: float-assignment-can-quiet-
    // snan; a C++ float assignment may be folded through fld/fstp).
    memcpy(&self->radarRadiusPrev, &self->radarRadiusWorld, 4);
    self->radarCenterMapX = px;                                      // 0x0050e1f7
    self->radarCenterMapY = py;                                      // 0x0050e1fa

    int32_t radius  = self->radarRadiusMaskUnits;                    // [+0x3c] 0x0050e1ed
    int32_t startX  = radius - px;  if (startX < 0) startX = 0;      // 0x0050e1f5 JNS/XOR
    int32_t maskDim = (int32_t)self->radarMaskPitch;                 // MOVSX [+0x20] 0x0050e201
    int32_t rem     = maskDim - radius;                              // 0x0050e205/0x0050e207
    int32_t endX    = rem + ((int32_t)g_nScreenWidth_5b75e0 - px);   // 0x0050e209..0x0050e216
    if (endX > maskDim) endX = maskDim;                              // 0x0050e218..0x0050e21c
    int32_t startY  = radius - py;  if (startY < 0) startY = 0;      // 0x0050e221..0x0050e225
    int32_t endY    = rem + ((int32_t)g_nScreenHeight_5b7834 - py);  // 0x0050e227..0x0050e234
    if (endY > maskDim) endY = maskDim;                              // 0x0050e23e..0x0050e244

    uint8_t *maskRow = self->radarMask + startY * maskDim + startX;  // 0x0050e24c..0x0050e257
    int32_t col0     = px + startX - radius;                         // [ESP+0x1C] 0x0050e25b..0x0050e263
    int32_t colEnd   = px + endX - radius;                           // ESI 0x0050e24a/0x0050e259
    int32_t mapRow    = py + startY - radius;                        // EBP 0x0050e26d..0x0050e277
    int32_t mapRowEnd = py + endY - radius;                          // EDX 0x0050e267..0x0050e26f

    for (; (uint16_t)mapRow < mapRowEnd; mapRow++) {  // AND 0xffff + signed CMP 0x0050e279/0x0050e2c4
        uint8_t *pMask = maskRow;
        int32_t curX = col0;
        while (curX < colEnd && *pMask == 0) { curX++; pMask++; }    // 0x0050e288..0x0050e295
        if (curX < colEnd) {                                         // 0x0050e297 CMP/JGE
            int32_t revStart = curX;                                 // 0x0050e29b MOV EDX,EAX
            while (curX < colEnd && *pMask != 0) { curX++; pMask++; } // 0x0050e29d..0x0050e2a6
            CFogOfWarSpanMap_RevealScanlineSpan(self->fogOfWarMap,   // ECX [+0x19c] 0x0050e2a8
                                                mapRow, revStart, curX - 1); // 0x0050e2ae..0x0050e2b2
        }
        maskRow += maskDim;                                          // 0x0050e2bb/0x0050e2bf
    }
}
// 5-byte sig: 51 53 8b d9 55 (PUSH ECX; PUSH EBX; MOV EBX,ECX; PUSH EBP).
RE_REPLACE_SIG(0x0050e110, CTacticalMapScreen_RevealRadarCircleInFogOfWar, "tacmap", "51538bd955");

// 0x0050e2e0: __thiscall(self, targetSurf, startRow, endRow), RET 0xc (0x0050e6b4),
// size 986 (0x0050e2e0..0x0050e6b7). Frame SUB ESP,0x160 + PUSH EBX/EBP/ESI/EDI
// (0x0050e2e0..0x0050e2f2); after the 4 pushes the args sit at [ESP+0x174]=targetSurf
// (loaded into EBP at 0x0050e373), +0x17C=endRow (its slot is reused as the clamped
// end local); startRow is loaded at 0x0050e2e9 (BEFORE PUSH EDI, so then at +0x174)
// into ESI. Clamps 0x0050e2f3..0x0050e343: start/end -> [0,surf_314.height [+0x33c]],
// swap so ESI=min, end slot=max. mapWidth = WORD [+0x338] stored as a WORD at
// [ESP+0x1C] (0x0050e34a/0x0050e35d).
// Color-keyed fill (0x0050e351..0x0050e3bb): RECT at [ESP+0x24..0x30] = (rcLeft
// [+0x318], rcTop [+0x31C]+start, rcRight [+0x320], rcTop+end); "fx" buffer at
// [ESP+0x10C], DDBLTFX layout (ddraw.h _DDBLTFX, sizeof 0x64): +0x00 dwSize=100
// (0x0050e3bb), +0x50 dwFillColor = MOVSX word [+0x2a] (0x0050e387/0x0050e392,
// sign-extended to dword); rest of the 0x64 bytes is untouched stack, like the
// original (only these two fields are read with these flags). CALL [vtable+0x14]
// (0x0050e3bb) with this pushed on the stack: (surf, rect, 0, 0, flags, fx);
// flags 0x1000400 = DDBLT_COLORFILL|DDBLT_WAIT per MinGW ddraw.h:214/228
// (DDBLT_WAIT = 0x01000000 - the M048 reply's guess about DDBLT_WAIT=0x100 would
// have picked a different bit, the value pushed is what the exe has).
// Two StratSfcDesc descs (0x6c bytes, uninitialised like db40's 0x0050db40):
// desc1 at [ESP+0x34] for surf_314.surface, desc2 at [ESP+0xA0] for targetSurf,
// via LockSurfaceAndGetPixelsWithDesc (0x00500b80 fastcall); pixel strides read
// from desc+0x10 ([ESP+0x44]/[ESP+0xB0], IMUL at 0x0050e3ef/0x0050e3f7) - NOT
// DDSURFACEDESC.lPitch (audit/reply). NO NULL check on the returned bits:
// 0x0050e3dd uses EAX directly (audit fix applied).
// Row pointers start at mapBits + start*desc1pitch ([ESP+0x10]) and
// targetBits + (rcTop+start)*desc2pitch ([ESP+0x14]) (0x0050e3df..0x0050e411);
// advanced by the two pitches per row (0x0050e51c.. / 0x0050e65c..). Row loop
// EBP=row from start, signed CMP EBP,endRow (0x0050e53b / 0x0050e67b JL; entry
// test CMP start,end JGE epilogue 0x0050e41d/0x0050e54e).
// Per row (8bpp loop 0x0050e427..0x0050e541, 16bpp 0x0050e558..0x0050e681 - the
// bpp==8 test is OUTSIDE the loop, 0x0050e3fe CMP [0x005bb3fc],8 / JNZ 0x0050e54c,
// audit fix applied): fogMap [+0x19c] is DEREFERENCED WITHOUT a NULL test
// (0x0050e427/0x0050e42d CMP BP,word [+0x8] - the reply's/audit's "fogMap &&"
// guard is unreachable state: the original AVs there too, kept as in the asm).
// If (uint16_t)row < (uint16_t)rowCount (16-bit CMP + JNC 0x0050e431): set
// unk_0a [+0x0a] = (uint16_t)row (0x0050e43e) and prevNode [+0x0c] =
// rows[row&0xffff] (0x0050e442/0x0050e445). Whole-row test (0x0050e448..0x0050e492,
// again only for row < rowCount): walk node=rows[row] while x1!=0xffff and
// (uint16_t)row > x1 (0x0050e465..0x0050e481, sentinel or the walk leaving the
// list jumps straight to the span loop at 0x0050e498 - audit fix: the reply's
// simplified "node->x1==0 && x2>=width" skipped rows>0 wrongly); then when the
// stopped node has x1==0 (0x0050e483 CMP word,0 JA) and mapWidth <= x2
// (0x0050e489..0x0050e492, 16-bit JBE) the whole row is unrevealed: advance to
// the next row with NO drawing.
// Span loop 0x0050e49a (8bpp): curCol starts 0 (0x0050e498); re-reads
// fogMap->prevNode each pass; NULL ends the row (0x0050e4a5); else x1=SI,
// x2=DI, prevNode = node->next (0x0050e4b2/0x0050e4ba - audit fix: the reply
// dropped these iterator writes), curCol16 < limit16 16-bit compare (0x0050e4ea
// CMP AX,SI / JNC); limit = (x1 == 0xffff) ? mapWidth : x1 (0x0050e4c3..0x0050e4ca);
// dither copy dst[c] = src[c] only when ((row & 1) != (c & 1)) (0x0050e4ef..
// 0x0050e50c: row odd -> copy even cols, row even -> copy odd cols); there is NO
// trailing curCol<mapWidth block (audit fix - the sentinel is handled by the
// limit substitution inside the loop; after prevNode hits NULL the loop ends,
// 0x0050e518 reloads [ESP+0x14] and advances rows). curCol = x2 after each span
// (0x0050e512). 16bpp identical with LEA *2 addressing and word copies
// (0x0050e5ff..0x0050e649), also dither (row^col)&1.
// Epilogue 0x0050e687..0x0050e6a4: vtable+0x80 Unlock(this pushed, rect 0) on
// targetSurf FIRST, then on surf_314.surface (same call form as db40's
// 0x0050dee2 unlock above).
void __attribute__((thiscall)) CTacticalMapScreen_RenderFogOfWarCheckerboard(
    CTacticalMapScreen *self, void *targetSurf, int32_t startRow, int32_t endRow)
{
    if (startRow < 0) startRow = 0;                                   // 0x0050e2f3..0x0050e2fb
    else if (startRow > self->surf_314.height) startRow = self->surf_314.height; // 0x0050e2ff..0x0050e309
    if (endRow < 0) endRow = 0;                                       // 0x0050e30b..0x0050e316
    else if (endRow > self->surf_314.height) endRow = self->surf_314.height;     // 0x0050e323..0x0050e32d
    if (startRow > endRow) { int32_t t = startRow; startRow = endRow; endRow = t; } // 0x0050e334..0x0050e343

    uint16_t mapWidth = (uint16_t)self->surf_314.width;               // [ESP+0x1C] WORD, 0x0050e34a/0x0050e35d

    RECT fillRc;                                                      // [ESP+0x24..0x30]
    fillRc.left   = self->surf_314.rcDest.left;
    fillRc.top    = self->surf_314.rcDest.top + startRow;             // 0x0050e380/0x0050e3a5
    fillRc.right  = self->surf_314.rcDest.right;
    fillRc.bottom = self->surf_314.rcDest.top + endRow;               // 0x0050e37e/0x0050e383
    uint32_t fx[25];                                                  // DDBLTFX, sizeof 0x64, NOT zeroed
    fx[0x00 / 4] = 0x64;                                              // dwSize, 0x0050e3bb
    fx[0x50 / 4] = (uint32_t)(int32_t)(int16_t)self->color_2a;        // dwFillColor = MOVSX [+0x2a], 0x0050e387/0x0050e392
    ((void (__attribute__((stdcall)) *)(void *, RECT *, void *, RECT *, uint32_t, uint32_t *))
        (*(void ***)targetSurf)[0x14 / 4])                            // CALL [vtable+0x14] 0x0050e3bb
        (targetSurf, &fillRc, 0, 0, 0x01000400, fx);                  // DDBLT_COLORFILL|DDBLT_WAIT

    uint32_t mapDesc[27], targetDesc[27];                             // StratSfcDesc 0x6c, uninitialised
    uint8_t *mapBits = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(self->surf_314.surface, mapDesc);    // 0x0050e3c8
    uint8_t *targetBits = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(targetSurf, targetDesc);          // 0x0050e3d8
    int32_t mapPitch = (int32_t)mapDesc[0x10 / 4];                    // desc+0x10 stride ([ESP+0x44])
    int32_t targetPitch = (int32_t)targetDesc[0x10 / 4];              // desc+0x10 stride ([ESP+0xB0])
    uint8_t *pMapRow = mapBits + startRow * mapPitch;                 // [ESP+0x10] base, 0x0050e3f7/0x0050e3fc
    uint8_t *pTargetRow = targetBits + (self->surf_314.rcDest.top + startRow) * targetPitch; // [ESP+0x14], 0x0050e3e9..0x0050e3fa
    int32_t rcLeft = self->surf_314.rcDest.left;                      // [+0x318], re-read per span pass in the asm

    if (g_wPixelBpp_5bb3fc == 8) {                                    // 0x0050e3fe CMP word,8 / 0x0050e415 JNZ
        for (int32_t row = startRow; row < endRow; row++) {           // 0x0050e41b / 0x0050e53b
            CFogOfWarSpanMap *fogMap = self->fogOfWarMap;             // [+0x19c]; no NULL test (asm)
            if ((uint16_t)row < (uint16_t)fogMap->rowCount) {         // CMP BP,word [+8]; JNC 0x0050e431
                fogMap->unk_0a = (int16_t)(uint16_t)row;              // 0x0050e43e MOV word [+0xa],BP
                fogMap->prevNode = fogMap->rows[(uint16_t)row];       // 0x0050e442/0x0050e445
            }
            bool skipRow = false;
            if ((uint16_t)row < (uint16_t)fogMap->rowCount) {         // second test 0x0050e44e
                CFogOfWarSpanNode *node = fogMap->rows[(uint16_t)row];
                if (node->x1 != 0xffff) {                             // 0x0050e465 JZ span
                    while ((uint16_t)row > node->x1) {                // CMP BP,CX 0x0050e46c / walk 0x0050e471
                        node = node->next;
                        if (node->x1 == 0xffff) break;                // 0x0050e477 JZ span
                    }
                    if (node->x1 != 0xffff && node->x1 == 0 && mapWidth <= node->x2)
                        skipRow = true;                               // whole row unrevealed 0x0050e483..0x0050e492
                }
            }
            if (!skipRow) {
                uint16_t curCol = 0;                                  // 0x0050e498 XOR EAX
                for (;;) {
                    fogMap = self->fogOfWarMap;                       // re-read 0x0050e49a
                    CFogOfWarSpanNode *n = fogMap->prevNode;          // [+0x0c]
                    if (!n) break;                                    // 0x0050e4a5 -> nextRow
                    uint16_t x2 = n->x2;
                    fogMap->prevNode = n->next;                       // 0x0050e4ba
                    uint16_t limit = (n->x1 == 0xffff) ? mapWidth : n->x1; // 0x0050e4c3..0x0050e4ca
                    if (curCol < limit) {                             // 0x0050e4ea CMP AX,SI JNC
                        uint8_t *src = pMapRow + curCol;              // [ESP+0x10] + col (0x0050e4e4/0x0050e4e8)
                        uint8_t *dst = pTargetRow + rcLeft + curCol;  // [ESP+0x14] + col + rcLeft (0x0050e4ce..0x0050e4e2)
                        for (uint16_t c = curCol; c < limit; c++, src++, dst++)
                            if (((uint32_t)(row ^ c) & 1u) != 0)      // 0x0050e4ef..0x0050e500
                                *dst = *src;                          // 0x0050e502/0x0050e504 MOV BL
                    }
                    curCol = x2;                                      // 0x0050e512
                }
            }
            pMapRow += mapPitch;                                      // 0x0050e52b
            pTargetRow += targetPitch;                                // 0x0050e534
        }
    } else {
        for (int32_t row = startRow; row < endRow; row++) {           // 0x0050e54e / 0x0050e681
            CFogOfWarSpanMap *fogMap = self->fogOfWarMap;             // no NULL test (0x0050e55e)
            if ((uint16_t)row < (uint16_t)fogMap->rowCount) {         // JNC 0x0050e562
                fogMap->unk_0a = (int16_t)(uint16_t)row;              // 0x0050e56f
                fogMap->prevNode = fogMap->rows[(uint16_t)row];       // 0x0050e573/0x0050e576
            }
            bool skipRow = false;
            if ((uint16_t)row < (uint16_t)fogMap->rowCount) {         // 0x0050e57f
                CFogOfWarSpanNode *node = fogMap->rows[(uint16_t)row];
                if (node->x1 != 0xffff) {                             // 0x0050e596 JZ span
                    while ((uint16_t)row > node->x1) {                // 0x0050e59d / 0x0050e5a2
                        node = node->next;
                        if (node->x1 == 0xffff) break;                // 0x0050e5a8
                    }
                    if (node->x1 != 0xffff && node->x1 == 0 && mapWidth <= node->x2)
                        skipRow = true;                               // 0x0050e5b4..0x0050e5c3
                }
            }
            if (!skipRow) {
                uint16_t curCol = 0;                                  // 0x0050e5c9
                for (;;) {
                    fogMap = self->fogOfWarMap;                       // 0x0050e5cb
                    CFogOfWarSpanNode *n = fogMap->prevNode;
                    if (!n) break;                                    // 0x0050e5d6 -> nextRow
                    uint16_t x2 = n->x2;                              // SI 0x0050e5df
                    fogMap->prevNode = n->next;                       // 0x0050e5eb
                    uint16_t limit = (n->x1 == 0xffff) ? mapWidth : n->x1; // DI 0x0050e5f4..0x0050e5fb
                    if (curCol < limit) {                             // 0x0050e615 CMP DX,DI JNC
                        uint16_t *src = (uint16_t *)pMapRow + curCol; // 0x0050e61b/0x0050e61f (*2)
                        uint16_t *dst = (uint16_t *)(pTargetRow + rcLeft * 2) + curCol; // 0x0050e5ff..0x0050e618
                        for (uint16_t c = curCol; c < limit; c++, src++, dst++)
                            if (((uint32_t)(row ^ c) & 1u) != 0)      // 0x0050e624..0x0050e637
                                *dst = *src;                          // 0x0050e639/0x0050e63c MOV BX
                    }
                    curCol = x2;                                      // 0x0050e64f
                }
            }
            pMapRow += mapPitch;                                      // 0x0050e66b/0x0050e66d
            pTargetRow += targetPitch;                                // 0x0050e678
        }
    }

    ((void (__attribute__((stdcall)) *)(void *, uint32_t))
        (*(void ***)targetSurf)[0x80 / 4])(targetSurf, 0);            // Unlock vtable+0x80 0x0050e687..0x0050e693
    ((void (__attribute__((stdcall)) *)(void *, uint32_t))
        (*(void ***)self->surf_314.surface)[0x80 / 4])(self->surf_314.surface, 0); // 0x0050e699..0x0050e6a4
}
// 5-byte sig: 81 ec 60 01 00 (first five bytes of SUB ESP,0x160; the reply's
// 6-byte "81ec60010000" is longer than the patch).
RE_REPLACE_SIG(0x0050e2e0, CTacticalMapScreen_RenderFogOfWarCheckerboard, "tacmap", "81ec600100");

// 0x0050e6c0: __thiscall(self, float radius), RET 4, size 150. I34 M049 chunk 1
// (session 112); asm 0x0050e6c0..0x0050e753 re-read this session.
// Stores the world radius raw (0x0050e6cf MOV EAX,[ESP+4] -> +0x64), converts
// scale_5c * radius to int with x87 (FLD dword [self+0x5c] 0x0050e6c8, FMUL dword
// [ESP+0xc] 0x0050e6cb, CALL __ftol 0x005283d0 0x0050e6d2 - the T3 semantics:
// FISTP qword toward zero, low dword returned; the M049 reply's C (int) cast
// replaced by x87_ftol). Rebuilds self->radarMask (free old, alloc pitch^2,
// REP STOSD/STOSB zero) and rasterizes: outline 0x0050df00 then interior fill
// 0x0050e040. CALL ARG ORDER (0x0050e72a..0x0050e735 pushes r,r,r,pitch,mask;
// 0x0050e744..0x0050e749 pushes r,r,r,pitch,pitch,mask) matches the I33
// asm-checked __stdcall signatures above - NO this-pointer (the reply's
// "thiscall with self" extern was wrong); the MOV ECX,ESI before CALL is dead
// for these two (I33 verified neither body reads ECX).
void __attribute__((thiscall)) CTacticalMapScreen_BuildRadarCircleMask(
    CTacticalMapScreen *self, float radius)
{
    self->radarRadiusWorld = radius;                                // 0x0050e6cf -> +0x64
    self->radarRadiusMaskUnits = x87_ftol((ld)self->scaleX_5c * (ld)radius); // 0x0050e6d7 -> +0x3c
    // 0x0050e6da..0x0050e6e7: MOV CX,[+0x3c]; INC CX; SHL ECX,1; MOV word [+0x20],CX
    // -> stored word = ((uint16)r + 1) * 2 mod 65536.
    self->radarMaskPitch = (int16_t)((self->radarRadiusMaskUnits + 1) * 2); // +0x20
    if (self->radarMask != NULL) {                                  // 0x0050e6e5 TEST / 0x0050e6eb JZ
        Mem_Free(self->radarMask);                                // 0x00523220 cdecl at 0x0050e6ee (ADD ESP,4)
    }
    int32_t pitch = self->radarMaskPitch;                           // 0x0050e6f6 MOVSX
    int32_t size = pitch * pitch;                                   // 0x0050e6fc IMUL
    self->radarMask = (uint8_t *)Mem_Alloc(size);                 // 0x00523420 cdecl at 0x0050e700
    memset(self->radarMask, 0, (size_t)size);                       // 0x0050e715..0x0050e722 REP STOSD + STOSB
    int32_t r = self->radarRadiusMaskUnits;                         // 0x0050e724
    RasterizeCircleOutlineMask(self->radarMask, pitch, r, r, r);              // 0x0050e735
    FillRasterizedCircleInteriorMask(self->radarMask, pitch, pitch, r, r, r); // 0x0050e74c
}
// 5-byte sig: 8b 44 24 04 56 (MOV EAX,[ESP+4]; PUSH ESI).
RE_REPLACE_SIG(0x0050e6c0, CTacticalMapScreen_BuildRadarCircleMask, "tacmap", "8b44240456");

// 0x0050e760: __thiscall(self, int px, int py), RET 8, size 545. I34 M049 chunk 1
// (session 112); asm 0x0050e760..0x0050e97e re-read this session.
// Blits surf_314's terrain pixels through the circular radar mask onto the front
// buffer at screen position (px,py). Asm facts the M049 reply got wrong or sloppily:
// - the radius is loaded as a WORD (0x0050e779 MOV BP,word [+0x3c]) and ALL clamp
//   tests are 16-bit (TEST BX/DI 0x0050e786/0x0050e7b7, MOVSX CX/AX 0x0050e79e/
//   0x0050e7c0, spans sign-extended at 0x0050e88a/0x0050e8a9);
// - the width/height clamps compare the int16 value against the surf_314
//   width/height DWORDS at +0x338/+0x33c (0x0050e796/0x0050e7c3);
// - strides come from the StratSfcDesc (0x6c, uninitialised like the original's
//   [ESP+0x24]/[ESP+0x90]) at desc+0x10, NOT DDSURFACEDESC.lPitch (same finding
//   as 0x0050db40/0x0050e2e0 above);
// - bppBytes = (bpp==16)+1 via SETZ/INC (0x0050e780/0x0050e785); the loop form is
//   picked by CMP word [0x005bb3fc],8 / JNZ 0x0050e884 (everything that is NOT 8
//   takes the 16-bit word path);
// - epilogue unlocks vtable+0x80 on [0x005fe230] FIRST, then surf_314.surface
//   (0x0050e94f..0x0050e96e), opposite order to 0x0050e2e0.
void __attribute__((thiscall)) CTacticalMapScreen_BlitClearRadarCircle(
    CTacticalMapScreen *self, int px, int py)
{
    uint32_t bpp = (uint32_t)(g_wPixelBpp_5bb3fc == 16) + 1u;        // SETZ AL; INC EAX; AND 0xff at 0x0050e825
    int16_t r = (int16_t)self->radarRadiusMaskUnits;                 // 0x0050e779 MOV BP,word [+0x3c]
    int16_t minX = (int16_t)(px - r);                                // 0x0050e783 SUB; 0x0050e786 TEST BX
    if (minX < 0) minX = 0;                                          // 0x0050e792 JGE / 0x0050e794 XOR EBX,EBX
    int16_t maxX = (int16_t)(px + r);                                // 0x0050e79c ADD; 0x0050e79e MOVSX EAX,CX
    if ((int32_t)maxX > self->surf_314.width)                        // 0x0050e796 MOV ESI,d[+0x338]; 0x0050e7a1 CMP
        maxX = (int16_t)self->surf_314.width;                        // 0x0050e7a5 MOV CX,word [+0x338]
    int16_t minY = (int16_t)(py - r);                                // 0x0050e7b5 SUB EDI,EBP; 0x0050e7b7 TEST DI
    if (minY < 0) minY = 0;                                          // 0x0050e7ba JGE / 0x0050e7bc XOR EDI,EDI
    int16_t maxY = (int16_t)(py + r);                                // 0x0050e7be ADD; 0x0050e7c0 MOVSX ESI,AX
    if ((int32_t)maxY > self->surf_314.height)                       // 0x0050e7c3 CMP ESI,d[+0x33c]
        maxY = (int16_t)self->surf_314.height;                       // 0x0050e7cb MOV AX,word [+0x33c]
    int16_t spanX = (int16_t)(maxX - minX);                          // 0x0050e7d2 SUB ECX,EBX; MOVSX 0x0050e8a9
    int16_t spanY = (int16_t)(maxY - minY);                          // 0x0050e7d4 SUB EAX,EDI; MOVSX 0x0050e88a

    uint8_t *pMaskRow = self->radarMask                              // 0x0050e80d MOV EAX,[EDX+0x1c]
        + (int32_t)(int16_t)(minY - py + r) * (int32_t)self->radarMaskPitch // 0x0050e7de..0x0050e7f2 (MOVSX, IMUL [+0x20] MOVSX)
        + (int32_t)(int16_t)(minX - px + r);                         // 0x0050e7fc..0x0050e814

    uint32_t desc1[27], desc2[27];                                   // [ESP+0x24]/[ESP+0x90], not initialised (like db40/e2e0)
    uint8_t *pDestRow = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(g_pBackBuffer_5fe230, desc1); // ECX=[0x005fe230] 0x0050e805, CALL 0x0050e816
    int32_t pitch1 = (int32_t)desc1[0x10 / 4];                       // [ESP+0x34] (0x0050e848 IMUL)
    pDestRow += (self->surf_314.rcDest.left + minX) * (int32_t)bpp   // 0x0050e831..0x0050e83d (d[+0x318])
              + (self->surf_314.rcDest.top + minY) * pitch1;         // 0x0050e840..0x0050e848 (d[+0x31c])
    uint8_t *pSrcRow = (uint8_t *)LockSurfaceAndGetPixelsWithDesc(self->surf_314.surface, desc2); // d[+0x314] 0x0050e858, CALL 0x0050e85e
    int32_t pitch2 = (int32_t)desc2[0x10 / 4];                       // [ESP+0xa0]
    pSrcRow += (int32_t)minX * (int32_t)bpp + (int32_t)minY * pitch2; // 0x0050e863..0x0050e87a

    if (g_wPixelBpp_5bb3fc == 8) {                                   // 0x0050e87c CMP word,8 / 0x0050e884 JNZ
        for (int32_t yi = 0; yi < (int32_t)spanY; yi++) {            // entry 0x0050e88a TEST AX / JLE
            if (spanX > 0) {                                         // 0x0050e8a0 TEST DX / JLE
                uint8_t *d = pDestRow, *m = pMaskRow, *s = pSrcRow;  // 0x0050e89a..0x0050e8a3
                for (int32_t xi = 0; xi < (int32_t)spanX; xi++) {    // 0x0050e8ac..0x0050e8bf
                    if (*m != 0) *d = *s;                            // 0x0050e8ac CMP byte / 0x0050e8b2 MOV BL,[EAX+ECX] / 0x0050e8b5 MOV [EAX],BL
                    m++; d += bpp; s += bpp;                         // 0x0050e8bb ADD EAX,EBX / 0x0050e8bc DEC EDX (bpp==1)
                }
            }
            pDestRow += pitch1;                                      // 0x0050e8c5/0x0050e8d0 ADD EDI,[ESP+0x34]
            pSrcRow  += pitch2;                                      // 0x0050e8c9/0x0050e8d6 ADD ECX,[ESP+0xa0]
            pMaskRow += self->radarMaskPitch;                        // 0x0050e8d8 MOVSX EDX,[EAX+0x20] (re-read) / 0x0050e8e0
        }
    } else {
        for (int32_t yi = 0; yi < (int32_t)spanY; yi++) {            // entry 0x0050e8ef TEST AX / JLE
            if (spanX > 0) {                                         // 0x0050e901 TEST BP / JLE
                uint8_t *d = pDestRow, *m = pMaskRow, *s = pSrcRow;  // 0x0050e8fb..0x0050e904
                for (int32_t xi = 0; xi < (int32_t)spanX; xi++) {    // 0x0050e90d..0x0050e921
                    if (*m != 0) *(uint16_t *)d = *(uint16_t *)s;    // 0x0050e912 MOV BX,word [EAX+ECX] / 0x0050e916 MOV word [EAX],BX
                    m++; d += bpp; s += bpp;                         // 0x0050e91e ADD EAX,EBX (bpp==2) / 0x0050e920 DEC EBP
                }
            }
            pDestRow += pitch1;                                      // 0x0050e927/0x0050e936 ADD EDI,EBP
            pSrcRow  += pitch2;                                      // 0x0050e92b/0x0050e942 ADD ECX,EBX
            pMaskRow += self->radarMaskPitch;                        // 0x0050e938 MOVSX [+0x20] (re-read) / 0x0050e93c
        }
    }

    ((void (__attribute__((stdcall)) *)(void *, uint32_t))
        (*(void ***)g_pBackBuffer_5fe230)[0x80 / 4])(g_pBackBuffer_5fe230, 0);            // Unlock vtable+0x80, 0x0050e94f..0x0050e959
    ((void (__attribute__((stdcall)) *)(void *, uint32_t))
        (*(void ***)self->surf_314.surface)[0x80 / 4])(self->surf_314.surface, 0);          // 0x0050e95f..0x0050e96e
}
// 5-byte sig: 81 ec ec 00 00 (first five bytes of SUB ESP,0xec; the reply's
// 6-byte "81ecec000000" is longer than the patch).
RE_REPLACE_SIG(0x0050e760, CTacticalMapScreen_BlitClearRadarCircle, "tacmap", "81ecec0000");

// The close-to-game sequence written out THREE times inline by the original
// (0x0050e9f5..0x0050ea49 after the Return-button click, 0x0050eb35..0x0050eb83
// for Escape, 0x0050eb96..0x0050ebe4 for 'M'); shared here, same statements.
// The original sets ECX=0x5b9cdc before CALL 0x004e19e0; our rebuild
// FM_ClearMouse (fastmouse.cpp:323) ignores ECX, matching 0x0050d784 above.
static void MapOverlayCloseToGame(CTacticalMapScreen *self)
{
    self->isOpen = 0;                                              // MOV byte [ESI+0x1],0
    SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);                         // ECX=[0x005b78c8], PUSH 0x9c, CALL 0x005220f0
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);                 // ECX=[0x005b78dc], PUSH 1, CALL 0x004e7030
    if (g_pSoftwareCursorManager) {                                // TEST [0x00574be0]
        *(int32_t *)((uint8_t *)g_pSoftwareCursorManager + 0x94) = 0;
        *(int32_t *)((uint8_t *)g_pSoftwareCursorManager + 0x54) = 1;
    }
    FM_ClearMouse();                                               // CALL 0x004e19e0
    if (g_pModal573bbc) {                                          // TEST [0x00573bbc]
        *(int32_t *)((uint8_t *)g_pModal573bbc + 0xa4) = 1;
    }
}

// 0x0050e990: __thiscall(self), RET 0, size 607. I34 M049 chunk 1 (session 112);
// asm 0x0050e990..0x0050ebee re-read this session.
// In-game map overlay input. Asm facts where the M049 reply was wrong:
// - the "Return to Game" rect is surf_260's rcDest (+0x264..+0x270, 0x0050e999
//   MOV ECX,[ESI+0x264] = CSpriteSurface+0x04 in tacmap.h layout), not a plain
//   RECT field of a 0x2dc8 struct as the reply had it;
// - the objective hover rects are the CalloutMarker quads at +0x124+0x10*i
//   (0x0050ea7d LEA EDI,[ESI+0x12c] reading [EDI-8]=left [EDI-4]=top [EDI]=right
//   [EDI+4]=bottom) - the reply's objRects[] name but the markers[] storage;
// - the hover count is the DWORD at 0x0056d674 + 24*(int16)[0x005bb400], loaded
//   via LEA EAX,EAX*3 / *8 and RE-READ on every loop-test (0x0050eab1..0x0050eac6);
//   the index byte lands via MOV [ESI+0xd],BL (last matching rect wins);
// - all rect tests are strict > / < (JLE/JGE pairs);
// - CInputMapper_WasKeyPressed 0x004e4780 is called with MOV CL,imm8 + MOV EDX,1
//   and its byte result tested (TEST AL,AL).
void __attribute__((thiscall)) CTacticalMapScreen_ProcessInput(CTacticalMapScreen *self)
{
    self->unk_54 = self->unk_58;                        // 0x0050e996 MOV EAX,[+0x58] / 0x0050e99f
    self->unk_58 = 0;                                   // 0x0050e9a2

    if (g_CursorX_5b7874 >  self->surf_260.rcDest.left &&   // 0x0050e9a9..0x0050e9b6
        g_CursorX_5b7874 <  self->surf_260.rcDest.right &&
        g_CursorY_5b7878 >  self->surf_260.rcDest.top  &&   // 0x0050e9c2..0x0050e9d7
        g_CursorY_5b7878 <  self->surf_260.rcDest.bottom) {
        self->unk_58 = 1;                               // 0x0050e9e9
        if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {  // 0x0050e9d9..0x0050e9f3 (3x PUSH 0, RET 0xc)
            MapOverlayCloseToGame(self);
        }
    }

    uint8_t prevHover = self->unk_0d;                   // 0x0050ea50 (runs on EVERY path,
    self->unk_0d = 0xff;                                //   incl. the rect-fail jump 0x0050ea4b)
    self->hoverObjectivePrev = prevHover;               // 0x0050ea57 -> +0x0e

    for (int32_t i = 0;                                 // entry TEST EAX/JLE 0x0050ea6d..0x0050ea6f
         i < *(int32_t *)((uintptr_t)0x0056d674 + (size_t)((int32_t)g_wCurrentBiomeId * 24));
         i++) {
        const RECT *rc = (const RECT *)&self->markers[i];       // +0x124 stride 0x10
        if (g_CursorX_5b7874 > rc->left && g_CursorX_5b7874 < rc->right &&
            g_CursorY_5b7878 > rc->top  && g_CursorY_5b7878 < rc->bottom) {
            self->unk_0d = (uint8_t)i;                          // 0x0050ea96 MOV [ESI+0xd],BL
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);      // 0x0050ea99..0x0050eaa0
        }
    }

    if (self->hoverObjectivePrev != self->unk_0d) {     // 0x0050eac8..0x0050ead0
        self->unk_40 = 0;                               // 0x0050ead2
    }

    self->hoverWord_38 = self->unk_3a;                  // 0x0050eadc MOV DX,[+0x3a] / 0x0050eae2
    self->unk_3a = 0xffff;                              // 0x0050eae6 MOV word [+0x3a],0xffff
    if ((self->unk_54 & 1) && !(self->unk_58 & 1)) {    // 0x0050eae0 TEST AL,1 / 0x0050eaee TEST [+0x58],1
        CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker, &self->surf_260.rcDest, 0, 0);   // 0x0050eaf4..0x0050eb05
        if (g_nDrawPage_5b7bd4 == 2) {                  // 0x0050eb0a CMP byte,2
            CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker, &self->surf_260.rcDest, 1, 0); // 0x0050eb13..0x0050eb23
        }
    }

    if (CInputMapper_WasKeyPressed(0x1b, 1)) {          // 0x0050eb28 MOV EDX,EBP / MOV CL,0x1b / TEST AL
        MapOverlayCloseToGame(self);
    }
    if (CInputMapper_WasKeyPressed(0x4d, 1)) {          // 0x0050eb89 MOV CL,0x4d ('M')
        MapOverlayCloseToGame(self);
    }
}
// 5-byte sig: 53 55 56 8b f1 (PUSH EBX; PUSH EBP; PUSH ESI; MOV ESI,ECX).
RE_REPLACE_SIG(0x0050e990, CTacticalMapScreen_ProcessInput, "tacmap", "5355568bf1");

// ---------------------------------------------------------------------------
// I34 chunk 2 (M049 briefing half; session 113). Bodies re-read from
// decomp/strat_all.asm THIS session; the M049 reply used its own struct copy
// (m049_sky.h) - tacmap.h names below are the shared ones, mapping noted per
// function.
// ---------------------------------------------------------------------------

// 0x0050ebf0: __thiscall(self), RET 0, size 980. I34 M049 chunk 2 (session 113);
// asm 0x0050ebf0..0x0050efc3 re-read this session. Pre-mission briefing screen
// mouse input: "Play Game" (hoverActionId 0xb -> screen 0xb, or start-campaign ->
// construct CGameStatsScreen and go to screen 5), "Back" (hoverActionId 1 ->
// chronicle+0x22=1, screen 1), the two briefing scroll-arrow zones, the objective
// hover rects (same markers[] quads + per-frame count re-read as 0x0050e990), the
// Enter/Space-style hotkey flags, and hover-bit dirty-rect bookkeeping.
// Reply mapping: its rect_264/rect_228 = surf_260.rcDest/surf_224.rcDest; its
// field_b/field_c = briefingScrollUpEnabled/DownEnabled (+0x0b/+0x0c, named in
// tacmap.h this session); its rect_104/rect_114 = briefingScrollUpRect/
// briefingScrollDownRect (+0x104/+0x114, written by c510 at 0x0050c948..); its
// scrollOffset_d8/e0 = briefingTextRect.top/.bottom; objRects = markers[].
void __attribute__((thiscall)) CTacticalMapScreen_ProcessBriefingInput(CTacticalMapScreen *self)
{
    self->unk_54 = self->unk_58;                        // 0x0050ebf8..0x0050ec04
    self->unk_58 = 0;

    if (g_CursorX_5b7874 >  self->surf_260.rcDest.left &&   // 0x0050ebfb..0x0050ec39
        g_CursorX_5b7874 <  self->surf_260.rcDest.right &&
        g_CursorY_5b7878 >  self->surf_260.rcDest.top  &&
        g_CursorY_5b7878 <  self->surf_260.rcDest.bottom) {
        self->unk_58 = 1;                               // 0x0050ec47 MOV dword [+0x58],1
        if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {  // 0x0050ec42..0x0050ec55
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);         // 0x0050ec61..0x0050ec62
            if (self->hoverActionId == 0xb) {           // 0x0050ec67 CMP byte [+0x10],0xb
                g_mainMenuSel_5bd504 = 0xb;             // 0x0050ec73
                *(int32_t *)(g_pObj_5b7cec + 4) = 0;    // 0x0050ec7d
            } else {
                if (g_GameStats_5bc4a8) {               // 0x0050ec8b
                    CGameStatsScreen_Destructor(g_GameStats_5bc4a8);   // 0x0050ec91
                    Mem_Free(g_GameStats_5bc4a8);                    // 0x0050ec97 (cdecl, ADD ESP,4)
                    g_GameStats_5bc4a8 = 0;                            // 0x0050ec9f
                }
                void *pNew = Mem_Alloc(0x74);         // 0x0050eca5 (cdecl, ADD ESP,4)
                g_GameStats_5bc4a8 = pNew ? CGameStatsScreen_Constructor(pNew) : 0;
                                                        // 0x0050ecb5 ctor RET 0 returns this in EAX;
                                                        // 0x0050ecbe MOV [0x5bc4a8],EAX
                g_mainMenuSel_5bd504 = 5;               // 0x0050ecc3
                g_IsSinglePlayerCustom_574b34 = 0;                     // 0x0050eccd
                g_IsMultiplayer_574b38 = 0;                     // 0x0050ecd3
                uint8_t *statsBlock = *(uint8_t **)((uint8_t *)g_GameStats_5bc4a8 + 0x28);
                                                        // 0x0050ecd9 MOV EDX,[EAX+0x28]; on the alloc-fail
                                                        // path EAX=0 and the ORIGINAL also writes through
                                                        // it - faithful (0x0050ecaf JZ only skips the ctor)
                statsBlock[0x5a]  = 1;                  // 0x0050ecdc
                statsBlock[0x10e] = 0;                  // 0x0050ece8
                statsBlock[0x1c2] = 0;                  // 0x0050ecf8
                statsBlock[0x276] = 0;                  // 0x0050ed08
            }
        }
    }

    if (self->hoverActionId == 1 &&                     // 0x0050ed0f CMP byte [+0x10],1 (tested
        g_CursorX_5b7874 >  self->surf_224.rcDest.left &&   //   before the rect loads)
        g_CursorX_5b7874 <  self->surf_224.rcDest.right &&
        g_CursorY_5b7878 >  self->surf_224.rcDest.top  &&   // 0x0050ed15..0x0050ed41
        g_CursorY_5b7878 <  self->surf_224.rcDest.bottom) {
        self->unk_58 |= 2;                              // 0x0050ed46 OR AL,2 / 0x0050ed50
        if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {  // 0x0050ed4b..0x0050ed5a
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);         // 0x0050ed62..0x0050ed63
            if (self->hoverActionId == 1) {             // 0x0050ed68 re-checked after the call
                *(uint8_t *)((uint8_t *)g_pChronicle_5bb3f8 + 0x22) = 1;  // 0x0050ed73
                g_mainMenuSel_5bd504 = 1;               // 0x0050ed77
            }
        }
    }

    if (self->briefingScrollUpEnabled &&                // 0x0050ed81 MOV AL,[+0xb]; TEST; JZ
        g_CursorX_5b7874 >  self->briefingScrollUpRect.left &&   // 0x0050ed8c..0x0050edb8
        g_CursorX_5b7874 <  self->briefingScrollUpRect.right &&
        g_CursorY_5b7878 >  self->briefingScrollUpRect.top  &&
        g_CursorY_5b7878 <  self->briefingScrollUpRect.bottom) {
        self->unk_58 |= 4;                              // 0x0050edbf OR EDI,4
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);  // 0x0050edbd..0x0050edcb
        if (FM_IsLeftDown()) {                          // 0x0050edd5 (ECX set but body reads [0x5ee770])
            if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {  // 0x0050ede6..0x0050eded
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);     // 0x0050edf6
            }
            self->briefingTextRect.top--;               // 0x0050ee07 DEC -> [+0xd8]
            self->briefingTextRect.bottom--;            // 0x0050ee08 DEC -> [+0xe0]
        }
    }

    if (self->briefingScrollDownEnabled &&              // 0x0050ee15 MOV AL,[+0xc]; TEST; JZ
        g_CursorX_5b7874 >  self->briefingScrollDownRect.left && // 0x0050ee20..0x0050ee4c
        g_CursorX_5b7874 <  self->briefingScrollDownRect.right &&
        g_CursorY_5b7878 >  self->briefingScrollDownRect.top  &&
        g_CursorY_5b7878 <  self->briefingScrollDownRect.bottom) {
        self->unk_58 |= 8;                              // 0x0050ee53 OR EDI,8
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);  // 0x0050ee51..0x0050ee5f
        if (FM_IsLeftDown()) {                          // 0x0050ee69
            if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {  // 0x0050ee7a..0x0050ee81
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);     // 0x0050ee8a
            }
            self->briefingTextRect.top++;               // 0x0050ee9b INC -> [+0xd8]
            self->briefingTextRect.bottom++;            // 0x0050ee9c INC -> [+0xe0]
        }
    }

    uint8_t prevHover = self->unk_0d;                   // 0x0050eea9 MOV CL,[+0xd]
    self->unk_0d = 0xff;                                // 0x0050eeac
    self->hoverObjectivePrev = prevHover;               // 0x0050eeb0 -> [+0xe]
    for (int32_t i = 0;                                 // entry: 0x0050eeb5 MOVSX EAX,word
         i < *(int32_t *)((uintptr_t)0x0056d674 +       //   [0x5bb400]; LEA *3; CMP
              (size_t)((int32_t)g_wCurrentBiomeId * 24));      //   [EDX*8+0x56d674],EBP; JLE exit
         i++) {                                         // count RE-READ per test (0x0050ef09..0x0050ef1e)
        const RECT *rc = (const RECT *)&self->markers[i];       // EDI starts +0x12c (0x0050eed4),
        if (g_CursorX_5b7874 > rc->left && g_CursorX_5b7874 < rc->right &&  // [EDI-8]=left,
            g_CursorY_5b7878 > rc->top  && g_CursorY_5b7878 < rc->bottom) { // [EDI]=right,
            self->unk_0d = (uint8_t)i;                  // [EDI-4]=top, [EDI+4]=bottom
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);      // 0x0050eeed MOV [+0xd],BL; 0x0050eef8
        }
    }

    if (self->hoverObjectivePrev != self->unk_0d) {     // 0x0050ef20..0x0050ef28 CMP CL,AL
        self->unk_40 = 0;                               // 0x0050ef2a
    }

    self->hoverWord_38 = self->unk_3a;                  // 0x0050ef2d MOV DX,[+0x3a]
    self->unk_3a = 0xffff;                              // 0x0050ef31 MOV word [+0x3a],0xffff

    if (((!g_KeyFlag_5ee5db || g_KeyFlag_5ee4d3) &&     // 0x0050ef3b..0x0050ef61 (EAX=1/0 then TEST AL)
         g_KeyFlag_5ee1bb)) {
        SoundPlayChannel(g_SoundMgr_5b78c8, 0);             // 0x0050ef63..0x0050ef6a
        if (self->hoverActionId == 0xb) {               // 0x0050ef6f
            g_mainMenuSel_5bd504 = 0xb;                 // 0x0050ef7a
            *(int32_t *)(g_pObj_5b7cec + 4) = 0;        // 0x0050ef84
        }
    }

    if ((self->unk_54 & 1) && !(self->unk_58 & 1)) {    // 0x0050ef87/0x0050ef8d TEST byte,1
        CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker, &self->surf_260.rcDest, 0, 0);
                                                        // 0x0050ef9a LEA EDI,[+0x264]; 0x0050efa2
        if (g_nDrawPage_5b7bd4 == 2) {                  // 0x0050efa7 CMP byte,2
            CDirtyRectTracker_AddDirtyRect(self->dirtyRectTracker, &self->surf_260.rcDest, 1, 0);
                                                        // 0x0050efb7 PUSH 1; 0x0050efba
        }
    }
}
// 5-byte sig: 53 55 56 8b f1 (PUSH EBX; PUSH EBP; PUSH ESI; MOV ESI,ECX).
RE_REPLACE_SIG(0x0050ebf0, CTacticalMapScreen_ProcessBriefingInput, "tacmap", "5355568bf1");

// Font-object accessors for the two slots this chunk reads; layout is font.cpp's
// CFontManager (raw-offset style as font.cpp:1045/1354): [fontObj+8] = metrics
// block, signed byte metrics+0x21d = glyph height (MOVSX at 0x0050f06a/0x0050f1aa),
// fontObj+0x3314 = the y cursor the last text draw stored (font.cpp:1354).
static inline int32_t Font_GlyphHeight(void *fontObj)
{
    void *metrics = *(void **)((uint8_t *)fontObj + 8);
    return (int8_t)*(uint8_t *)((uint8_t *)metrics + 0x21d);
}
static inline int32_t Font_LastDrawnY(void *fontObj)
{
    return *(int32_t *)((uint8_t *)fontObj + 0x3314);
}

// 0x0050efd0: __thiscall(self, pDestSurface), RET 4 (0x0050f200), size 563. I34
// M049 chunk 2 (session 113); asm 0x0050efd0..0x0050f203 re-read this session.
// Mission objectives checklist in the briefing box: title line centered in
// objectivesRect, then one wrapped text block per objective (g_pMissionBriefingStrings
// [briefingTableIdx][4+i]) whose hover rects ARE the markers[] quads at +0x124 that
// 0x0050ebf0 hit-tests. Asm facts where the reply/audit were checked:
// - titleX centering uses SAR (0x0050f022/0x0050f024): >>1, not /2;
// - completed flag stack slot [ESP+0x10] is NOT reset per iteration: for i>=3 and
//   unk_02 != 1 the store is skipped (0x0050f0e6 JNZ -> 0x0050f135) and the previous
//   iteration's value is reused; i<3 always assigns;
// - player index: MOVSX byte [ECX+2] (0x0050f0ee) - SIGNED index *180 into the
//   pPlayerStats block at [stats+0x28], completion dwords +0x34/0x38/0x3c;
// - lineY is ASSIGNED lastDrawnY+glyphH (0x0050f1c5..0x0050f1d2), not accumulated;
//   the extra spacing test is signed: CMP word [0x5b7834],0xf0 / JLE (0x0050f1d4);
// - the loop count is re-read from 0x0056d674+24*mission on every test (0x0050f1ec).
void __attribute__((thiscall)) CTacticalMapScreen_RenderMissionObjectivesList(
    CTacticalMapScreen *self, void *pDestSurface)
{
    if (g_wCurrentBiomeId == -1)                       // 0x0050efd3 CMP word [0x5bb400],-1; JZ exit
        return;

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, self->fontIds[0]);
                                                        // 0x0050efe7 MOV AL,[+5]; 0x0050eff1
    char *titleStr = (*g_missionTextTable_5b7e3c)[0];
                                                        // 0x0050eff6..0x0050f00a ECX=[0x5b7e3c]=P;
                                                        // EDX=[P]=P[0]; EAX=[P[0]]=P[0][0]
    int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, titleStr); // 0x0050f00d
    int32_t boxX1 = self->objectivesRect.left;          // 0x0050effc EDI [+0xe4]
    int32_t boxX2 = self->objectivesRect.right;         // 0x0050f014 [+0xec]
    int32_t boxY1 = self->objectivesRect.top;           // 0x0050f01a [+0xe8]
    int32_t titleX = boxX1 + ((boxX2 - boxX1) >> 1) - (textW >> 1);
                                                        // 0x0050f020 SUB / SAR / SAR / SUB / ADD
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, titleStr, pDestSurface,
                              titleX, boxY1, 0, 0);     // 0x0050f046 RET 0x18

    int32_t lineY = boxY1 + Font_GlyphHeight(g_pFontManager_5b7e50) * 2;
                                                        // 0x0050f04b..0x0050f074 LEA EBP,[EDI+EDX*2]
    int32_t briefingTableIdx = *(int32_t *)(LEVEL_TBL_56d670 +
              (size_t)((int32_t)g_wCurrentBiomeId * 24));
                                                        // 0x0050f07d MOV ECX,[EAX+0x56d670]
    int32_t completed = 0;                              // [ESP+0x10] slot (see header note)
    for (int32_t i = 0;                                 // entry TEST/JLE 0x0050f099..0x0050f09b
         i < *(int32_t *)((uintptr_t)0x0056d674 +
              (size_t)((int32_t)g_wCurrentBiomeId * 24));    // RE-READ at 0x0050f1ec each test
         i++) {
        RECT *m = (RECT *)&self->markers[i];            // 0x0050f0b5 LEA EAX,[(i*0x10)+ESI] +0x124 base
        m->top    = lineY;                              // 0x0050f0b8 [+0x128]
        m->left   = boxX1;                              // 0x0050f0be [+0x124]
        m->right  = boxX2;                              // 0x0050f0c4 [+0x12c]

        if (self->unk_02 == 1) {                        // 0x0050f0ca MOV AL,[+2]; CMP AL,1
            completed = 0;                              // 0x0050f0d1
        } else if (i == 0 || i == 1 || i == 2) {        // 0x0050f0db..0x0050f0e6 dispatch
            int32_t playerIdx = (int8_t)*(uint8_t *)((uint8_t *)g_GameStats_5bc4a8 + 2);
                                                        // 0x0050f0ee MOVSX byte [ECX+2]
            uint8_t *pStats = *(uint8_t **)((uint8_t *)g_GameStats_5bc4a8 + 0x28);
                                                        // LEA *5,*9 = *45, then [..+EAX*4+0x34..]
            completed = *(int32_t *)(pStats + playerIdx * 180 + 0x34 + 4 * i);
        }                                               // i>=3: keeps the previous value

        uint8_t fontId;
        if (completed == 0) {                           // 0x0050f139 TEST; JNZ -> [+5]
            if (i == (int32_t)(int8_t)self->unk_0d) {   // 0x0050f13d MOVSX byte [+0xd]
                fontId = self->fontIds[2];              // 0x0050f145 hovered colour
            } else {
                fontId = self->fontIds[1];              // 0x0050f14b normal colour
            }
        } else {
            fontId = self->fontIds[0];                  // 0x0050f151 completed colour
        }
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, fontId);  // 0x0050f15b RET 4

        char *objStr = g_missionTextTable_5b7e3c[briefingTableIdx][4 + i];
                                                        // 0x0050f189 [g+idx*4]; 0x0050f18c [t+0x10+i*4]
        RECT rc = { boxX1, lineY, boxX2, self->objectivesRect.bottom };
                                                        // 0x0050f16f..0x0050f17d bottom [+0xf0]
        CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, objStr, pDestSurface, rc, 0);
                                                        // 0x0050f197 RET 0x1c

        int32_t glyphH = Font_GlyphHeight(g_pFontManager_5b7e50);
                                                        // 0x0050f1aa RE-READ after the draw
        m->bottom = Font_LastDrawnY(g_pFontManager_5b7e50) + glyphH;
                                                        // 0x0050f1a4..0x0050f1b9 [+0x130+16i]
        lineY = Font_LastDrawnY(g_pFontManager_5b7e50) + glyphH;
                                                        // 0x0050f1c5..0x0050f1d2 ASSIGNED
        if (g_nScreenHeight_5b7834 > 240) {             // 0x0050f1d4 CMP word,0xf0; JLE signed
            lineY += glyphH;                            // 0x0050f1df
        }
    }
}
// 5-byte sig: 83 ec 18 66 83 (SUB ESP,0x18; start of CMP word [0x005bb400],-0x1).
RE_REPLACE_SIG(0x0050efd0, CTacticalMapScreen_RenderMissionObjectivesList, "tacmap", "83ec186683");

// 0x0050f210: __thiscall(self, pDestSurface), RET 4 (0x0050f2b5), size 168. I34
// M049 chunk 2 (session 113); asm 0x0050f210..0x0050f2b8 re-read this session.
// Centers and draws the world title g_pMissionBriefingStrings[briefingTableIdx][0]
// in statusBoxRect (+0xf4..+0x103). Asm facts (audit's /2 -> >>1 confirmed): all four
// centering halvings are SAR (0x0050f27f/281/296/298); GetStringWidth's return is
// sign-extended from BX (MOVSX EAX,BX at 0x0050f28f) and GetStringMaxHeight's from AX
// (MOVSX EAX,AX at 0x0050f274), so both are treated as int16 before the shift.
void __attribute__((thiscall)) CTacticalMapScreen_RenderWorldTitleCentered(
    CTacticalMapScreen *self, void *pDestSurface)
{
    if (g_wCurrentBiomeId == -1)                       // 0x0050f213 CMP word [0x5bb400],-1; JZ exit
        return;

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, self->fontIds[0]);  // 0x0050f221 MOV AL,[+5]
    int32_t briefingTableIdx = *(int32_t *)(LEVEL_TBL_56d670 +
              (size_t)((int32_t)g_wCurrentBiomeId * 24));   // 0x0050f242 [ECX*8+0x56d670]
    char *titleStr = g_missionTextTable_5b7e3c[briefingTableIdx][0];
                                                        // 0x0050f249 [g+idx*4]; 0x0050f24c [ECX]
    int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, titleStr);   // 0x0050f255
    int32_t textH = CFontManager_GetStringMaxHeight(g_pFontManager_5b7e50, titleStr); // 0x0050f263 RET 4

    int32_t x = self->statusBoxRect.left                // 0x0050f277 EDX [+0xf4]
              + ((self->statusBoxRect.right - self->statusBoxRect.left) >> 1)  // 0x0050f292/296
              - (((int32_t)(int16_t)textW) >> 1);        // 0x0050f28f MOVSX EAX,BX; 0x0050f298 SAR
    int32_t y = self->statusBoxRect.top                 // 0x0050f268 ECX [+0xf8]
              + ((self->statusBoxRect.bottom - self->statusBoxRect.top) >> 1)  // 0x0050f27d/27f
              - (((int32_t)(int16_t)textH) >> 1);        // 0x0050f274 MOVSX EAX,AX; 0x0050f281 SAR
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, titleStr, pDestSurface,
                              x, y, 0, 0);              // 0x0050f2ac RET 0x18
}
// 5-byte sig: 66 83 3d 00 b4 (CMP word ptr [0x005bb400],-0x1, first 5 of 8).
RE_REPLACE_SIG(0x0050f210, CTacticalMapScreen_RenderWorldTitleCentered, "tacmap", "66833d00b4");

// Minimal DDBLTFX (dialogs.cpp:725 / sky.h:158 pattern): the colour-fill Blt writes
// ONLY dwSize (+0x00) and dwFillColor (+0x50); the original does not even zero the
// rest of the 0x64-byte block (stack garbage, ignored under DDBLT_COLORFILL).
// struct DDBLTFX_Min: one definition in dx_raw.h (work log 11.53)
static_assert(offsetof(DDBLTFX_Min, dwSize)      == 0x00, "DDBLTFX_Min::dwSize");
static_assert(offsetof(DDBLTFX_Min, dwFillColor) == 0x50, "DDBLTFX_Min::dwFillColor");
static_assert(sizeof(DDBLTFX_Min)                == 0x64, "DDBLTFX_Min size");

// 0x0050f2c0: __thiscall(self, pSurface), RET 4 (0x0050f428), size 363. I34 M049
// chunk 3 (session 114); asm 0x0050f2c0..0x0050f42b re-read this session.
// Renders the full mission briefing onto the offscreen briefing surface: colour-fills
// briefingPanelRect (+0xc4) with the WORD colour [0x005bd500], centers the title string
// g_missionTextTable_5b7e3c[briefingTableIdx][0] and stores its baseline into
// briefingPanelRect.top (+0xc8, 0x0050f37e), then word-wraps body string [1] inside
// (left+5 [0x0050f3ad], lastDrawnY + 2*glyphH [0x0050f3c9] .. +0xcc, +0xd0) and finally
// updates briefingPanelRect.bottom (+0xd0, 0x0050f41e) = lastDrawnY + glyphH.
// Audit check: both titleX centering halvings are SAR (0x0050f38d/0x0050f38f); the
// GetStringWidth result is stored OVER the DDBLTFX fill-colour stack slot
// (MOV [ESP+0x7c] at 0x0050f347 vs MOV [ESP+0x78],EAX at 0x0050f303 - 3 arg pushes in
// between, RET 4 pops the rest) and re-read SIGNED 16-bit (MOVSX EDX,word 0x0050f376).
// GetStringMaxHeight's return is discarded (0x0050f34b, no store before next use).
void __attribute__((thiscall)) CTacticalMapScreen_RenderBriefingTextToSurface(
    CTacticalMapScreen *self, void *pSurface)
{
    if (g_wCurrentBiomeId == -1)                       // 0x0050f2c3 CMP word [0x5bb400],-1; JZ exit
        return;

    DDBLTFX_Min fx;                                    // LEA EDX,[ESP+0xc] 0x0050f2d6 (fx at ESP+0x24 at the call)
    fx.dwSize = sizeof(DDBLTFX_Min);                   // 0x0050f2fb MOV dword [ESP+0x28],0x64
    fx.dwFillColor = (uint32_t)(uint16_t)g_word_5bd500;
                                                        // 0x0050f2e5 XOR EAX,EAX; 0x0050f2e7 MOV AX,[0x5bd500];
                                                        // store 0x0050f303 MOV [ESP+0x78],EAX
    DDSurf_Blt((IDirectDrawSurface2 *)pSurface, &self->briefingPanelRect,
               NULL, NULL, 0x01000400, &fx);           // CALL [ECX+0x14] 0x0050f307: DDBLT_COLORFILL|DDBLT_WAIT

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, self->fontIds[0]);
                                                        // 0x0050f30a MOV AL,[+5]; CALL 0x0050f314 RET 4
    int32_t briefingTableIdx = *(int32_t *)(LEVEL_TBL_56d670 +
              (size_t)((int32_t)g_wCurrentBiomeId * 24));
                                                        // 0x0050f319 MOVSX; 0x0050f320 LEA *3; [ECX*8+0x56d670]
    char *titleStr = g_missionTextTable_5b7e3c[briefingTableIdx][0];
                                                        // 0x0050f323/0x0050f32f [g+idx*4]; 0x0050f332 [ECX]
    int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, titleStr);
                                                        // 0x0050f33b RET 4; stored 0x0050f347
    CFontManager_GetStringMaxHeight(g_pFontManager_5b7e50, titleStr);  // 0x0050f34b; EAX DISCARDED
                                                        // (it leaves the +0x3314 y-cursor state)
    int32_t titleY = self->statusBoxRect.bottom         // 0x0050f350 [+0x100]
                   - self->statusBoxRect.top            // 0x0050f356 [+0xf8]
                   + Font_GlyphHeight(g_pFontManager_5b7e50);
                                                        // 0x0050f368 [font+8]; 0x0050f36b MOVSX byte +0x21d
    self->briefingPanelRect.top = titleY;              // 0x0050f37e MOV dword [ESI+0xc8],EAX
    int32_t titleX = self->briefingPanelRect.left       // 0x0050f372 MOV ECX,[EDI] = [+0xc4]
                   + ((self->briefingPanelRect.right - self->briefingPanelRect.left) >> 1)
                                                        // 0x0050f385 [ESI+0xcc]; 0x0050f38b SUB; 0x0050f38d SAR
                   - (((int32_t)(int16_t)textW) >> 1);  // 0x0050f376 MOVSX word; 0x0050f38f SAR; f391 SUB; f393 ADD
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, titleStr, pSurface,
                              titleX, titleY, 0, 0);    // 0x0050f39e RET 0x18

    char *bodyStr = g_missionTextTable_5b7e3c[briefingTableIdx][1];
                                                        // 0x0050f3e1..0x0050f3fb re-derive table; [t+0x4]
    RECT rc = { self->briefingPanelRect.left + 5,       // 0x0050f3a9 MOV EDI,[EDI]; 0x0050f3ad ADD EDI,0x5
                Font_LastDrawnY(g_pFontManager_5b7e50) + Font_GlyphHeight(g_pFontManager_5b7e50) * 2,
                                                        // 0x0050f3bf [+0x3314]; 0x0050f3b8 MOVSX; 0x0050f3c9 LEA *2
                self->briefingPanelRect.right,          // 0x0050f3cc [+0xcc]
                self->briefingPanelRect.bottom };       // 0x0050f3d5 [+0xd0] (still the pre-draw value)
    CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, bodyStr, pSurface, rc, 0);
                                                        // 0x0050f3b3 SUB ESP,0x10 RECT; CALL 0x0050f3ff RET 0x1c
    self->briefingPanelRect.bottom =                    // 0x0050f41e MOV [ESI+0xd0],EAX
        Font_LastDrawnY(g_pFontManager_5b7e50) + Font_GlyphHeight(g_pFontManager_5b7e50);
                                                        // 0x0050f40f [+0x3314]; 0x0050f415 MOVSX glyph (re-read)
}
// 5-byte sig: 83 ec 64 66 83 (SUB ESP,0x64; start of CMP word [0x005bb400],-0x1).
RE_REPLACE_SIG(0x0050f2c0, CTacticalMapScreen_RenderBriefingTextToSurface, "tacmap", "83ec646683");

// IDirectDrawSurface2::BltFast = vtable +0x1c (CALL [ECX+0x1c] at 0x0050f585, asm
// seen this session; cursor.h COM-helper pattern).
static inline HRESULT DDSurf_BltFast(IDirectDrawSurface2 *p, int dxx, int dyy,
                                     IDirectDrawSurface2 *pSrc, RECT *pSrcRect, DWORD dwFlags) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *, int, int, IDirectDrawSurface2 *, RECT *, DWORD))
            (*(void ***)p)[0x1c / 4])(p, dxx, dyy, pSrc, pSrcRect, dwFlags);
}

// 0x0050f430: __thiscall(self), RET 0 (0x0050f77c), size 845. I34 M049 chunk 3
// (session 114); asm 0x0050f430..0x0050f77c re-read this session.
// Briefing iris-open animation on briefingFrameCount (+0x44, same slot d7b0
// resets/steps). Frame 0 (0x0050f438 TEST/JNZ): computes the eight iris floats from
// g_CursorX_5b7874/g_CursorY_5b7878 (the mouse position globals) and the
// (int16) screen size globals - signed integer /10 via the 0x66666667 magic
// (0x0050f449..0x0050f467) then FILD/FSTP as float; cur = cursor -/+ step
// (0x0050f4ec..0x0050f525). Blits the briefing frame sprites surf_314 (0x0050f4d1,
// before the float -/+ stores interleave) and surf_1ac onto surf_3b0 via
// CSpriteSurface_BlitTransparentTo, draws the objectives list on surf_3b0 (0x0050f54b)
// and the briefing text on surf_3b8 (0x0050f559), then BltFast-copies briefingTextRect
// from surf_3b8 into surf_3b0 at statusBoxRect.left/top with flags 0x11
// (DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY, 0x0050f56a..0x0050f585). If byte
// [0x005b7bd4] > 1 (0x0050f588) it also copies the front buffer into surf_3b4
// (0x0050f5b1 - the backdrop with the objectives already on it). Every frame:
// +0x44++ (0x0050f5b4..0x0050f5ba); while count < byte[0x5b7bd4] blit surf_3b4 ->
// front buffer full-screen (0x0050f5e9); count==10 (0x0050f5ef) sets briefingIrisRect
// to the full screen and blits surf_3b0 -> front, and ONLY if byte[0x5b7bd4]==1 sets
// isBriefingOpenTransitionDone (+0x09) - the JNZ at 0x0050f64a exits WITHOUT setting
// it (both paths RET); count == byte[0x5b7bd4]+9 (0x0050f663) blits the current iris
// rect and sets +0x09 (0x0050f68c); otherwise the four sides are x87_ftol of the four
// current floats (CALL 0x005283d0 at 0x0050f697/0x6b4/0x6d6/0x6f5 - the reply's C
// truncation casts are numerically equal, but this is the original call), clamped
// left/top >= 0 (0x0050f6a2/0x0050f6db TEST+JGE) and right/bottom <= the (int16)
// screen size (0x0050f6c6/0x0050f707 signed CMP/JLE), the blit runs (0x0050f72d), and
// the floats step outward (FSUB/FADD 0x0050f744..0x0050f772: x1-=, x2+=, y1-=, y2+=;
// FXCH ordering verified: +0x78/+0x80/+0x88/+0x90 each get their own update).
void __attribute__((thiscall)) CTacticalMapScreen_StepBriefingOpenTransition(
    CTacticalMapScreen *self)
{
    if (self->briefingFrameCount == 0)                    // 0x0050f438 MOV EAX,[+0x44]; TEST; JNZ 0x50f5b4
    {
        self->irisStepX1_74 = (float)(g_CursorX_5b7874 / 10);
                                                        // 0x0050f443 MOV ECX,[0x5b7874]; IMUL 0x66666667; SAR 2; FSTP 0x0050f467
        self->irisStepX2_7c = (float)(((int32_t)g_nScreenWidth_5b75e0 - g_CursorX_5b7874) / 10);
                                                        // 0x0050f46a MOVSX word [0x5b75e0]; SUB; FSTP 0x0050f490
        self->irisStepY1_84 = (float)(g_CursorY_5b7878 / 10);   // 0x0050f493; FSTP 0x0050f4b2
        self->irisStepY2_8c = (float)(((int32_t)g_nScreenHeight_5b7834 - g_CursorY_5b7878) / 10);
                                                        // 0x0050f4b8 MOVSX word [0x5b7834]; FSTP 0x0050f4e6
        // A976f: FILD loads the 32-bit int straight onto the 80-bit stack
        // (no float rounding of the operand); only the FSTP rounds to float.
        self->irisX1_78 = (long double)g_CursorX_5b7874 - (long double)self->irisStepX1_74;   // FILD 0x0050f4ec; FSUB; FSTP 0x0050f4f5
        self->irisX2_80 = (long double)g_CursorX_5b7874 + (long double)self->irisStepX2_7c;   // 0x0050f4f8..0x0050f501
        self->irisY1_88 = (long double)g_CursorY_5b7878 - (long double)self->irisStepY1_84;   // 0x0050f507..0x0050f513
        self->irisY2_90 = (long double)g_CursorY_5b7878 + (long double)self->irisStepY2_8c;   // 0x0050f519..0x0050f525

        CSpriteSurface_BlitTransparentTo(&self->surf_314, self->surf_3b0); // LEA ECX,[+0x314] 0x0050f4d1; CALL 0x0050f52b
        CSpriteSurface_BlitTransparentTo(&self->surf_1ac, self->surf_3b0); // 0x0050f536/0x0050f53d
        CTacticalMapScreen_RenderMissionObjectivesList(self, self->surf_3b0); // 0x0050f54b
        CTacticalMapScreen_RenderBriefingTextToSurface(self, self->surf_3b8); // 0x0050f559

        DDSurf_BltFast(self->surf_3b0, self->statusBoxRect.left, self->statusBoxRect.top,
                       self->surf_3b8, &self->briefingTextRect, 0x11);
                                                        // 0x0050f56a PUSH 0x11; [+0xf4]/[+0xf8]; [+0x3b8];
                                                        // &[+0xd4]; CALL [ECX+0x1c] 0x0050f585
        if ((int32_t)g_nDrawPage_5b7bd4 > 1) {          // 0x0050f588 CMP byte [0x5b7bd4],1; JBE skip
            DDSurf_Blt(self->surf_3b4, g_pScreenRect_5b9e60,
                       (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, g_pScreenRect_5b9e60,
                       0x01000000, NULL);               // 0x0050f5b1: front buffer -> surf_3b4 (DDBLT_WAIT)
        }
    }

    self->briefingFrameCount++;                         // 0x0050f5b4..0x0050f5ba MOV/INC/MOV [+0x44]
    if (self->briefingFrameCount < (int32_t)g_nDrawPage_5b7bd4) {
                                                        // 0x0050f5bd XOR ECX; MOV CL,[0x5b7bd4]; 0x0050f5c5 CMP; JGE
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, g_pScreenRect_5b9e60,
                   self->surf_3b4, g_pScreenRect_5b9e60,
                   0x01000000, NULL);                   // 0x0050f5e9: surf_3b4 -> front buffer
    }

    if (self->briefingFrameCount == 10)                 // 0x0050f5ec/0x0050f5ef CMP,0xa; JNZ
    {
        self->briefingIrisRect.left   = 0;              // 0x0050f607 MOV [EAX],0 ([+0xa4])
        self->briefingIrisRect.top    = 0;              // 0x0050f61f MOV [+0xa8],0
        self->briefingIrisRect.right  = (int32_t)g_nScreenWidth_5b75e0;    // 0x0050f612 MOVSX; [+0xac] 0x0050f619
        self->briefingIrisRect.bottom = (int32_t)g_nScreenHeight_5b7834;   // 0x0050f629 MOVSX; [+0xb0] 0x0050f630
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->briefingIrisRect,
                   self->surf_3b0, g_pScreenRect_5b9e60, 0x01000000, NULL);   // 0x0050f641
        if (g_nDrawPage_5b7bd4 == 1)                    // 0x0050f644 CMP byte,1; JNZ -> RET WITHOUT +0x09
            self->isBriefingOpenTransitionDone = 1;     // 0x0050f650 MOV byte [ESI+9],1
        return;                                         // 0x0050f653 pops + RET (f778 for the JNZ path)
    }

    if (self->briefingFrameCount == (int32_t)g_nDrawPage_5b7bd4 + 9) {
                                                        // 0x0050f658 XOR ECX; MOV CL; ADD ECX,9; CMP; JNZ
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->briefingIrisRect,
                   self->surf_3b0, g_pScreenRect_5b9e60, 0x01000000, NULL);   // 0x0050f689
        self->isBriefingOpenTransitionDone = 1;         // 0x0050f68c
        return;                                         // 0x0050f68f..0x0050f693
    }

    self->briefingIrisRect.left = x87_ftol(self->irisX1_78);       // 0x0050f694 FLD [+0x78]; CALL 0x005283d0; [+0xa4] 0x0050f6a4
    if (self->briefingIrisRect.left < 0)                // 0x0050f6a2 TEST; 0x0050f6a6 JGE
        self->briefingIrisRect.left = 0;                // 0x0050f6a8
    self->briefingIrisRect.right = x87_ftol(self->irisX2_80);      // 0x0050f6ae/0x0050f6b4; [+0xac] 0x0050f6b9
    if (self->briefingIrisRect.right > (int32_t)g_nScreenWidth_5b75e0)  // 0x0050f6bf MOVSX; CMP; JLE
        self->briefingIrisRect.right = (int32_t)g_nScreenWidth_5b75e0;    // 0x0050f6ca
    self->briefingIrisRect.top = x87_ftol(self->irisY1_88);        // 0x0050f6d0/0x0050f6d6; [+0xa8] 0x0050f6dd
    if (self->briefingIrisRect.top < 0)                 // 0x0050f6db TEST; JGE
        self->briefingIrisRect.top = 0;                 // 0x0050f6e5
    self->briefingIrisRect.bottom = x87_ftol(self->irisY2_90);     // 0x0050f6ef/0x0050f6f5; [+0xb0] 0x0050f6fa
    if (self->briefingIrisRect.bottom > (int32_t)g_nScreenHeight_5b7834)   // 0x0050f700 MOVSX; CMP; JLE
        self->briefingIrisRect.bottom = (int32_t)g_nScreenHeight_5b7834;    // 0x0050f70b
    DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->briefingIrisRect,
               self->surf_3b0, g_pScreenRect_5b9e60, 0x01000000, NULL);      // 0x0050f72d
    self->irisX1_78 -= self->irisStepX1_74;             // 0x0050f744 FSUB [+0x74]; FSTP [+0x78] 0x0050f761
    self->irisX2_80 += self->irisStepX2_7c;             // 0x0050f749 FADD; FSTP [+0x80] 0x0050f764
    self->irisY1_88 -= self->irisStepY1_84;             // 0x0050f751 FSUB; FSTP [+0x88] 0x0050f76c
    self->irisY2_90 += self->irisStepY2_8c;             // 0x0050f759 FADD; FSTP [+0x90] 0x0050f772
}
// 5-byte sig: 51 53 56 8b f1 (PUSH ECX; PUSH EBX; PUSH ESI; MOV ESI,ECX).
RE_REPLACE_SIG(0x0050f430, CTacticalMapScreen_StepBriefingOpenTransition, "tacmap", "5153568bf1");

// 0x0050f780: __thiscall(self, pDestSurface), RET 4 (0x0050f880), size 259. I34 M049
// chunk 3 (session 114); asm 0x0050f780..0x0050f883 re-read this session.
// Draws the briefing scroll up/down arrows and sets the enable bytes (+0x0b/+0x0c)
// that 0x0050ebf0 ProcessBriefingInput hit-tests. Runs only when briefingScrollDone
// (+0x0a) is set (0x0050f787 TEST byte; JZ exit).
// - up: enabled while briefingTextRect.top (+0xd8) > briefingPanelRect.top (+0xc8)
//   (load 0x0050f792/0x0050f798, CMP 0x0050f7a2, JLE); +0x0b=1 is stored BEFORE the
//   sprite choice (0x0050f7a9); "pressed" variant when BYTE [self+0x58] & 4
//   (MOV AL 0x0050f7a6, TEST AL,4 0x0050f7b1): UiSkin(*0x005bda78) arrowB (surface
//   +0x34c 0x0050f7c5, rectSrc +0x360 0x0050f7bf) else arrowA (+0x310/+0x324,
//   0x0050f7da/0x0050f7e0); dest briefingScrollUpRect (+0x104); flags 0x1008000 =
//   DDBLT_KEYSRC|DDBLT_WAIT, fx NULL;
// - down: enabled while briefingTextRect.bottom (+0xe0) < briefingPanelRect.bottom
//   (+0xd0) (0x0050f7f9/0x0050f7ff, CMP 0x0050f805, JGE disables); +0x0c=1 before the
//   choice (0x0050f810); DDBLTFX on the stack gets ONLY dwSize=100 (0x0050f81e) and
//   dwDDFX=4 = DDBLTFX_MIRRORUPDOWN (0x0050f826; menu_widgets.h:144 same value at
//   0x4ed963); flags 0x1008800 (adds DDBLT_DDFX); pressed = byte[+0x58] & 8
//   (TEST AL,8 0x0050f816) -> arrowB else arrowA; dest briefingScrollDownRect
//   (+0x114, ADD ESI,0x114 0x0050f842/0x0050f863).
// The reply was right; only its names changed (UiSkin->arrowA/arrowB instead of the
// "UiArchive" copy, briefingTextRect/panel/enable fields).
void __attribute__((thiscall)) CTacticalMapScreen_RenderBriefingScrollArrows(
    CTacticalMapScreen *self, void *pDestSurface)
{
    if (self->briefingScrollDone == 0)                  // 0x0050f787 MOV AL,[+0xa]; TEST; JZ exit
        return;

    if (self->briefingTextRect.top > self->briefingPanelRect.top) {
                                                        // 0x0050f792 [+0xd8]; 0x0050f798 [+0xc8]; CMP 0x0050f7a2
        self->briefingScrollUpEnabled = 1;              // 0x0050f7a9 MOV byte [+0xb],1 (pre-blit)
        UiSkin *skin = (UiSkin *)g_pMenuEngine_5bda78;                        // 0x0050f7b3 MOV EAX,[0x5bda78]
        if (self->unk_58 & 4) {                         // 0x0050f7a6 MOV AL,[+0x58]; 0x0050f7b1 TEST AL,4
            DDSurf_Blt((IDirectDrawSurface2 *)pDestSurface, &self->briefingScrollUpRect,
                       (IDirectDrawSurface2 *)skin->arrowB.surface, &skin->arrowB.rcSrc, 0x01008000, NULL);
                                                        // 0x0050f7bf/0x0050f7c5; CALL [ECX+0x14] 0x0050f7d5
        } else {
            DDSurf_Blt((IDirectDrawSurface2 *)pDestSurface, &self->briefingScrollUpRect,
                       (IDirectDrawSurface2 *)skin->arrowA.surface, &skin->arrowA.rcSrc, 0x01008000, NULL);
                                                        // 0x0050f7da/0x0050f7e0; CALL 0x0050f7f0
        }
    } else {
        self->briefingScrollUpEnabled = 0;              // 0x0050f7f5
    }

    if (self->briefingTextRect.bottom < self->briefingPanelRect.bottom) {
                                                        // 0x0050f7f9 [+0xe0]; 0x0050f7ff [+0xd0]; CMP 0x0050f805
        self->briefingScrollDownEnabled = 1;            // 0x0050f810 MOV byte [+0xc],1 (pre-blit)
        DDBLTFX_Min fx;                                 // [ESP+0x8] LEA 0x0050f80c; ONLY two fields written
        fx.dwSize = sizeof(DDBLTFX_Min);                // 0x0050f81e MOV dword [ESP+0xc],0x64
        fx.dwDDFX = 4;                                  // 0x0050f826 MOV [ESP+0x10],4 (DDBLTFX_MIRRORUPDOWN)
        UiSkin *skin = (UiSkin *)g_pMenuEngine_5bda78;                        // 0x0050f818
        if (self->unk_58 & 8) {                         // 0x0050f809 MOV AL,[+0x58]; 0x0050f816 TEST AL,8
            DDSurf_Blt((IDirectDrawSurface2 *)pDestSurface, &self->briefingScrollDownRect,
                       (IDirectDrawSurface2 *)skin->arrowB.surface, &skin->arrowB.rcSrc, 0x01008800, &fx);
                                                        // 0x0050f835/0x0050f83b; CALL 0x0050f84b
        } else {
            DDSurf_Blt((IDirectDrawSurface2 *)pDestSurface, &self->briefingScrollDownRect,
                       (IDirectDrawSurface2 *)skin->arrowA.surface, &skin->arrowA.rcSrc, 0x01008800, &fx);
                                                        // 0x0050f856/0x0050f85c; CALL 0x0050f86c
        }
    } else {
        self->briefingScrollDownEnabled = 0;            // 0x0050f877
    }
}
// 5-byte sig: 83 ec 64 56 8b (SUB ESP,0x64; PUSH ESI; start of MOV ESI,ECX).
RE_REPLACE_SIG(0x0050f780, CTacticalMapScreen_RenderBriefingScrollArrows, "tacmap", "83ec64568b");

// ===========================================================================
// 0x0050f890  CTacticalMapScreen_RenderMapCalloutLabels   __thiscall ECX=self,
// RET 0 (0x0050fd91). Body re-read from decomp/strat_all.asm THIS session
// (I34 chunk 4, session 115). Draws up to 20 boxed callout labels from the
// [self+0x1a0] "spawnPoints" buffer (0x28-byte records; a NUL first byte ends
// the run early - 0x0050f8ad CMP byte; JZ 0x0050fd8a; tail loop 0x0050fd73-84
// ADD 0x28, CMP 0x320). Record: label string +0x00..+0x1f ('@'=dir 1, '#'=dir
// 3, '$'=dir 2 prefix, skipped for drawing - 0x0050f988-0x0050f9aa), world
// float X [+0x20]/Y [+0x24]. The map anchor comes from the world-object table
// at 0x00558648/0x0055864a + worldId*28 as int16 (SHL3/SUB/SHL2 0x0050f8cf-dc,
// MOVSX 0x0050f8e3/0x0050f920). Screen position (all four conversions __ftol
// calls to 0x005283d0 -> x87_ftol; surf_314 halves are plain SAR 0x0050f92f/
// 0x0050f970, so >>1 not /2 - audit right). The marker tip (arrowX/arrowY,
// [ESP+0x14]/[ESP+0x1c] init at 0x0050f972/0x0050f984) is clamped SEPARATELY
// from the box (audit right: the clamps in cases 0/1 rewrite only the arrow
// slot at 0x0050fa1d/0x0050fa98, boxX stays). Bounds clamp against
// mapViewportRect (+0xb4..+0xc0). 16bpp box = 4 border rects + 1 fill +
// marker icon 0x7e31->native (0x00502a40/0x005027b0); 8bpp = same rects with
// literals 0xff/1 and marker 0x85 (0x00502b40/0x00502920); then the label is
// drawn at boxX+3,boxY+2 (0x0050fd6e). dir>3 switch fall-through (JA 0x0050fbb1)
// is unreachable: dir byte is 0..3.
// ===========================================================================
void __attribute__((thiscall)) CTacticalMapScreen_RenderMapCalloutLabels(
    CTacticalMapScreen *self)
{
    for (int32_t off = 0; off < 800; off += 0x28) {        // loop var [ESP+0x28] 0x0050fd73-84
        char *rec = (char *)self->spawnPoints + off;       // 0x0050f8a7 MOV EAX,[EBP+0x1a0]; EBX offset
        if (rec[0] == '\0')                               // 0x0050f8ad/0x0050f8b1
            return;
        CFontManager_SelectAndLoadFont(
            g_pFontManager_5b7e50, (uint32_t)(uint8_t)self->fontIds[3]);
                                                           // 0x0050f8b7 MOV CL,[+8]; PUSH ECX (full
                                                           // dword); CALL 0x004ff140 RET 4
        int32_t tableOff = self->worldId * 7 * 4;          // 0x0050f8cf SHL 3 / SUB / SHL 2 = *28
        int32_t screenX =
              x87_ftol((ld)*(float *)(rec + 0x20) * (ld)self->scaleX_5c)   // 0x0050f8fd FLD [+0x20]; FMUL [+0x5c]
            - x87_ftol((ld)(int16_t)RE_GLOBAL(int16_t, 0x00558648 + tableOff)
                       * (ld)self->scaleX_9c)              // 0x0050f8e3 MOVSX; FILD; FMUL [+0x9c]
            + (self->surf_314.width >> 1)                  // 0x0050f91a [+0x338]; SAR 0x0050f92f
            + self->surf_314.rcDest.left;                  // 0x0050f964 [+0x318]
        int32_t screenY =
              x87_ftol((ld)(int16_t)RE_GLOBAL(int16_t, 0x0055864a + tableOff)
                       * (ld)self->scaleY_a0)              // 0x0050f920 MOVSX; FMUL [+0xa0]
            - x87_ftol((ld)*(float *)(rec + 0x24) * (ld)self->scaleY_60)   // 0x0050f946 FLD [+0x24]; FMUL [+0x60]
            + (self->surf_314.height >> 1)                 // 0x0050f951 [+0x33c]; SAR 0x0050f970
            + self->surf_314.rcDest.top;                   // 0x0050f976 [+0x31c]

        int32_t dir = 0;                                   // byte [ESP+0x13] 0x0050f95d MOV 0
        char *label = rec;                                 // INC ECX only on a prefix hit (0x0050f9a9)
        if (rec[0] == '@')                                // 0x0050f88a CMP AL,0x40
            { dir = 1; label = rec + 1; }
        else if (rec[0] == '#')                           // 0x0050f995 CMP AL,0x23
            { dir = 3; label = rec + 1; }
        else if (rec[0] == '$')                           // 0x0050f9a0 CMP AL,0x24
            { dir = 2; label = rec + 1; }

        int32_t textH =
            CFontManager_GetStringMaxHeight(g_pFontManager_5b7e50, label) - 1;
                                                           // CALL 0x005005d0; DEC EAX 0x0050f9c4
        int32_t textW =
            CFontManager_GetStringWidth(g_pFontManager_5b7e50, label); // CALL 0x00500550
        int32_t boxW = textW + 6;                          // ADD EBX,6 0x0050f9d6

        int32_t arrowX = screenX, arrowY = screenY;        // 0x0050f972 [ESP+0x14]; 0x0050f984 [ESP+0x1c]
        int32_t boxX = arrowX, boxY = arrowY;
        switch (dir) {                                     // 0x0050f9d9 CMP 3; JA 0x0050fbb1 (dead);
        case 0:                                            // jump table 0x0050fd94
            boxX = arrowX - boxW / 2;                      // 0x0050f9ed-f8 (CDQ/SUB EAX,EDX/SAR 1 = /2)
            if (boxX + boxW > self->mapViewportRect.right) // 0x0050fa03 [+0xbc]
                boxX = self->mapViewportRect.right - boxW; // 0x0050fa07-09
            else if (boxX - 3 < self->mapViewportRect.left)// 0x0050fa16 [+0xb4]
                arrowX = self->mapViewportRect.left + 3;   // 0x0050fa1d arrow slot only, boxX unchanged
            boxY = arrowY - textH - 11;                    // 0x0050fa2f/31 SUB ECX; SUB 0xb
            if (boxY < self->mapViewportRect.top) {        // 0x0050fa34 [+0xb8]
                boxY = self->mapViewportRect.top;          // 0x0050fa38
                arrowY = boxY + textH + 11;                // 0x0050fa3a [ESP+0x1c]
            }
            if (arrowY + 3 > self->mapViewportRect.bottom) {// 0x0050fa4c/4f [+0xc0]
                arrowY = self->mapViewportRect.bottom - 3; // 0x0050fa57
                boxY = arrowY - textH - 11;                // 0x0050fa5e/60
            }
            break;
        case 1:
            boxX = arrowX - boxW / 2;                      // 0x0050fa68-73
            if (boxX + boxW > self->mapViewportRect.right) // 0x0050fa7e
                boxX = self->mapViewportRect.right - boxW; // 0x0050fa82-84
            else if (boxX - 3 < self->mapViewportRect.left)// 0x0050fa91
                arrowX = self->mapViewportRect.left + 3;   // 0x0050fa98 arrow slot only
            boxY = arrowY + 6;                             // 0x0050faa6 LEA EDI,[ECX+6]
            if (arrowY - 3 < self->mapViewportRect.top) {  // 0x0050faa9/ac
                arrowY = self->mapViewportRect.top - 3;    // 0x0050fab0/1b [ESP+0x1c] = top-3
                boxY = arrowY + 6;                         // 0x0050fab7 ADD EDI,6
            }
            if (boxY + 6 + textH > self->mapViewportRect.bottom) { // 0x0050fac4-0x0050faca
                boxY = self->mapViewportRect.bottom - textH - 6;   // 0x0050fad2-0x0050fad7
                arrowY = boxY - 6;                         // 0x0050fad9/da
            }
            break;
        case 2:
            boxX = arrowX - boxW - 5;                      // 0x0050fae9-ef (SUB EBX; SUB 5)
            if (boxX + boxW + 10 > self->mapViewportRect.right) { // 0x0050faf4-fa
                boxX = self->mapViewportRect.right - boxW - 10;    // 0x0050fafc-0x0050fb01
                arrowX = boxX + boxW + 10;                 // 0x0050fb03/07 [ESP+0x14]
            } else if (boxX < self->mapViewportRect.left) {// 0x0050fb13
                boxX = self->mapViewportRect.left;         // 0x0050fb17
                arrowX = boxX + boxW + 10;                 // 0x0050fb19/1d
            }                                              // else arrowX stays screenX
            boxY = arrowY - (textH + 6) / 2;               // 0x0050fb29-31 (CDQ/SUB/SAR)
            if (boxY < self->mapViewportRect.top)          // 0x0050fb39 JL 0x0050fbaf
                boxY = self->mapViewportRect.top;
            else if (boxY + textH + 6 > self->mapViewportRect.bottom) // 0x0050fb43-49
                boxY = self->mapViewportRect.bottom - textH - 6;      // 0x0050fba8/ac
            break;
        case 3:
            boxX = arrowX + 6;                             // 0x0050fb57 LEA ESI,[EDX+6]
            if (boxX + boxW > self->mapViewportRect.right) {// 0x0050fb5d
                boxX = self->mapViewportRect.right - boxW; // 0x0050fb61-63
                arrowX = boxX - 6;                         // 0x0050fb77/7a
            } else if (boxX - 10 < self->mapViewportRect.left) { // 0x0050fb70
                boxX = self->mapViewportRect.left + 10;    // 0x0050fb74
                arrowX = boxX - 6;                         // 0x0050fb77/7a
            }                                              // else arrowX stays screenX
            boxY = arrowY - (textH + 6) / 2;               // 0x0050fb86-8e
            if (boxY < self->mapViewportRect.top)          // 0x0050fb96
                boxY = self->mapViewportRect.top;          // 0x0050fbaf (JL path)
            else if (boxY + textH + 6 > self->mapViewportRect.bottom) // 0x0050fba0-0x0050fba6
                boxY = self->mapViewportRect.bottom - textH - 6;      // 0x0050fba8/ac
            break;
        default:
            break;                                         // unreachable (dir byte 0..3)
        }

        if (g_wPixelBpp_5bb3fc == 0x10) {                  // 0x0050fbb1 CMP word [0x5bb3fc],0x10
            uint16_t c = (uint16_t)ConvertColor1555ToNative16Bit(0x7fff); // 0x0050fbc4
            Draw16BitSolidRectClipped(g_pBackBuffer_5fe230, boxX, boxY,
                                      boxW, 1, c);         // 0x0050fbd6
            c = (uint16_t)ConvertColor1555ToNative16Bit(0x7fff);          // 0x0050fbe0
            Draw16BitSolidRectClipped(g_pBackBuffer_5fe230, boxX, boxY + textH + 5,
                                      boxW, 1, c);         // 0x0050fbf2/fbfa
            c = (uint16_t)ConvertColor1555ToNative16Bit(0x7fff);          // 0x0050fc0f
            Draw16BitSolidRectClipped(g_pBackBuffer_5fe230, boxX, boxY + 1,
                                      1, textH + 4, c);    // 0x0050fc03-06 h slot now textH+4; 0x0050fc28
            c = (uint16_t)ConvertColor1555ToNative16Bit(0x7fff);          // 0x0050fc32
            Draw16BitSolidRectClipped(g_pBackBuffer_5fe230, boxX + boxW - 1, boxY + 1,
                                      1, textH + 4, c);    // 0x0050fc42/4d
            c = (uint16_t)ConvertColor1555ToNative16Bit(0);               // XOR ECX 0x0050fc52
            Draw16BitSolidRectClipped(g_pBackBuffer_5fe230, boxX + 1, boxY + 1,
                                      boxW - 2, textH + 4, c); // 0x0050fc5e ADD EBX,-2; 0x0050fc70
            c = (uint16_t)ConvertColor1555ToNative16Bit(0x7e31);          // 0x0050fc7a
            Draw16BitMapMarkerIcon(g_pBackBuffer_5fe230, arrowX, arrowY,
                                   dir, c);               // 0x0050fc8a-94 (EDX=arrowX 0x0050fc8f)
        } else {
            Draw8BitSolidRectClipped(g_pBackBuffer_5fe230, boxX, boxY,
                                     boxW, 1, 0xff);       // 0x0050fcaf
            Draw8BitSolidRectClipped(g_pBackBuffer_5fe230, boxX, boxY + textH + 5,
                                     boxW, 1, 0xff);       // 0x0050fcbf/fcc0/fccd
            Draw8BitSolidRectClipped(g_pBackBuffer_5fe230, boxX, boxY + 1,
                                     1, textH + 4, 0xff);  // 0x0050fcd6 h slot textH+4; 0x0050fced
            Draw8BitSolidRectClipped(g_pBackBuffer_5fe230, boxX + boxW - 1, boxY + 1,
                                     1, textH + 4, 0xff);  // 0x0050fd0c/fd10
            Draw8BitSolidRectClipped(g_pBackBuffer_5fe230, boxX + 1, boxY + 1,
                                     boxW - 2, textH + 4, 1); // 0x0050fd21 ADD EBX,-2; 0x0050fd2d
            Draw8BitMapMarkerIcon(g_pBackBuffer_5fe230, arrowX, arrowY,
                                  dir, 0x85);              // 0x0050fd3e PUSH 0x85; CALL 0x0050fd4b
        }
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, label, g_pBackBuffer_5fe230,
                                  boxX + 3, boxY + 2, 0, 0); // 0x0050fd5d/58; CALL 0x0050fd6e
    }
}
// 5-byte sig: 83 ec 20 53 33 (SUB ESP,0x20; PUSH EBX; XOR EBX prefix of 0x0050f890 head).
RE_REPLACE_SIG(0x0050f890, CTacticalMapScreen_RenderMapCalloutLabels, "tacmap", "83ec205333");
