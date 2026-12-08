// I56 chunks 1-2/3 (sessions 285-286): M108_reply.txt game-stats screen + lobby
// saved-state restore, prepared by AI Studio (P108a..h_prep.txt), Gemini-audited (the
// 0x0051985b double-deref and the 0x0051a060 y/erase-rect fixes included).
//
//   0x00519120 CMultiplayerLobbySavedState_RestoreToScreen  (fast path, Argon audit)
//   0x005194d0 CGameStatsScreen_Constructor                 (fast path)
//   0x00519560 CGameStatsScreen_Destructor                  (fast path)
//   0x005195f0 CGameStatsScreen_TickAndRender               (asm-checked this session)
//   0x00519d40 CGameStatsScreen_RenderRowLabelsAndHeaders   (asm-checked this session)
//   0x0051a060 CGameStatsScreen_RenderNumericStatColumns    (asm-checked this session)
//   0x0051a3a0 CGameStatsScreen_ComputeTallyStepIncrements  (self-tested)
//   0x0051a6e0 CGameStatsScreen_AdvanceTallyCounters        (self-tested)
//   0x0051aab0 CGameStatsScreen_RenderTitleAndObjectiveStatuses (asm-checked session 286)
//   0x0051ad30 CGameStatsScreen_CalculateAccuracyAndTotalScores (self-tested, session 286)
//   0x0051aed0 CGameStatsScreen_InitCampaignSavegameFortPaths  (self-tested, session 287)
//   0x0051b060/0a0/0e0/120/160 five stat adders -> op-3D broadcast (self-tested, 287)
//   0x0051b1a0/1d0/200/230/260/290/2c0 seven stat setters -> op-3C (self-tested, 287)
//   0x0051b2f0 eighth setter (+0x1c) -> op-3C (self-tested, 288)
//   I57 chunk 1 (P109a, session 292): 0x0051b320/350/380/3b0/3e0 five setters
//   (+0x20..+0x30), 0x0051b420/4a0/520 objective setters, 0x0051b5a0/5d0
//   victory/mission-time, 0x0051b600/640/680 three team setters -> op-3E
//   I57 chunk 2 (P109b/P109c, session 294): 0x0051b6c0 team setter (+0x0c),
//   0x0051b700/850/9f0 Record* -> op-3D/3F, 0x0051bb90 GetTeamDispName,
//   0x0051bc00 GetActiveSlotOrDefault, 0x0051bc20 ResetAllMatchCounters,
//   0x0051c090 CLoadingProgressBar_Destructor (asm-checked IN FULL)
//
// CMultiplayerSetupScreen / CMultiplayerLobbySavedState / CSingleLineTextEdit /
// SPlayerFortEntry come from mpsetup.h, CSpriteSurface from sprite.h. The
// PlayerStats / TeamStats / CGameStatsScreen models below are new (no repo header
// covers [0x005bc4a8]); the I55 asm notes (0x005158b0 body: per-player 0xb4 stride,
// per-team 0x4c stride, fields +0x55..+0x5a/+0x5d/+0x71) gave the field offsets.
#include "../core/re.h"

#include <windows.h>
#include <ddraw.h>    // IDirectDrawSurface2, BlitFast, DDBLTFAST_WAIT
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "sprite.h"        // CSpriteSurface
#include "loading_bar.h"   // CLoadingProgressBar
#include "strat.h"         // Mem_Alloc / Mem_Free
#include "vfs.h"           // CDaveArchive
#include "mpsetup.h"       // CMultiplayerSetupScreen + CMultiplayerLobbySavedState
#include "menu_widgets.h"  // CFontManager_DrawTextLine, CSpriteSurface_BlitTransparentTo
#include "cursor.h"         // DDrawUtil_GetSurfaceRect 0x00422100, COM_Release (stdcall vtable helpers)
#include "../data/globals.h"

// ---------------------------------------------------------------------------
// CGameStatsScreen ([0x005bc4a8], 0x74 bytes) and its stat arrays
// ---------------------------------------------------------------------------
#pragma pack(push, 1)
struct PlayerStats {                        // 0xb4, per-player block in [self+0x28]
    int32_t m_nEnemyUnitsKilled;            // +0x00
    int32_t m_nEnemyUnitValueKilled;        // +0x04
    int32_t m_nEnemyFortsKilled;            // +0x08
    int32_t m_nEnemyFortValueKilled;        // +0x0c
    int32_t m_nOwnUnitsLost;                // +0x10
    int32_t m_nOwnUnitValueLost;            // +0x14
    int32_t m_nOwnFortsLost;                // +0x18
    int32_t m_nOwnFortValueLost;            // +0x1c
    int32_t m_nShotsFired;                  // +0x20
    int32_t m_nShotsHit;                    // +0x24
    int32_t m_nFloatstoneGathered;          // +0x28
    int32_t m_nOreGathered;                 // +0x2c
    int32_t m_nCrystalGathered;             // +0x30
    int32_t m_nObjective1Status;            // +0x34
    int32_t m_nObjective2Status;            // +0x38
    int32_t m_nObjective3Status;            // +0x3c
    int32_t m_bIsVictorious;                // +0x40
    int32_t m_nMissionTimeSeconds;          // +0x44
    int32_t m_nAccuracy;                    // +0x48
    int32_t m_nTargetMissionTime;           // +0x4c
    int32_t m_nTotalScore;                  // +0x50
    uint8_t m_bCheated;                     // +0x54
    uint8_t m_teamId;                       // +0x55 (I55: one BYTE each at +0x56..+0x59)
    uint8_t unk_56[4];                      // +0x56..+0x59
    uint8_t m_bActive;                      // +0x5a
    uint8_t unk_5b[2];                      // +0x5b..+0x5c
    char    m_szPlayerName[20];             // +0x5d..+0x70
    char    m_szSaveFort1[32];              // +0x71..+0x90
    char    m_szSaveFort2[35];              // +0x91..+0xb3
};
static_assert(sizeof(PlayerStats) == 0xb4, "PlayerStats size");
static_assert(offsetof(PlayerStats, m_bIsVictorious) == 0x40, "+0x40");
static_assert(offsetof(PlayerStats, m_nMissionTimeSeconds) == 0x44, "+0x44");
static_assert(offsetof(PlayerStats, m_nTotalScore) == 0x50, "+0x50");
static_assert(offsetof(PlayerStats, m_bActive) == 0x5a, "+0x5a");
static_assert(offsetof(PlayerStats, m_szPlayerName) == 0x5d, "+0x5d");
static_assert(offsetof(PlayerStats, m_szSaveFort1) == 0x71, "+0x71");
static_assert(offsetof(PlayerStats, m_szSaveFort2) == 0x91, "+0x91");

struct TeamStats {                          // 0x4c, per-team block in [self+0x34]
    int32_t m_nEnemyUnitsKilled;            // +0x00
    int32_t m_nEnemyFortsKilled;            // +0x04
    int32_t m_nOwnUnitsLost;                // +0x08
    int32_t m_nOwnFortsLost;                // +0x0c
    char    m_szTeamName[48];               // +0x10..+0x3f
    int32_t m_nObjective1Status;            // +0x40
    int32_t m_nObjective2Status;            // +0x44
    int32_t m_nObjective3Status;            // +0x48
};
static_assert(sizeof(TeamStats) == 0x4c, "TeamStats size");

struct CGameStatsScreen {                   // 0x74
    uint8_t m_state;                        // +0x00 (0..4; MOVSX jump table at +0x00)
    uint8_t m_numActivePlayers;             // +0x01
    uint8_t m_localPlayerIndex;             // +0x02 (MOVSX-indexed, can be negative)
    uint8_t m_hasNonZeroTallyStep;          // +0x03
    uint8_t m_mvpPlayerIndex;               // +0x04
    uint8_t unk_05;                         // +0x05
    uint16_t unk_06;                        // +0x06
    int32_t *m_pColumnX;                    // +0x08 column x table
    int32_t m_headerBaseY;                  // +0x0c
    int32_t m_titleX;                       // +0x10
    int32_t m_titleY;                       // +0x14
    int32_t m_animTick18;                   // +0x18
    int32_t m_animTick1c;                   // +0x1c
    int32_t m_colSpacing;                   // +0x20
    int32_t m_tallyStepCount;               // +0x24 (capped at 140)
    PlayerStats *m_pPlayerStats;            // +0x28 4 x 0xb4 (targets)
    PlayerStats *m_pDisplayedStats;         // +0x2c 4 x 0xb4 (animated display)
    PlayerStats *m_pStepIncrements;         // +0x30 4 x 0xb4 (per-step deltas)
    TeamStats *m_pTeamStats;                // +0x34 4 x 0x4c
    CSpriteSurface m_backdropSprite;        // +0x38..+0x73 (0x3c, ctor 0x00502ef0)
};
static_assert(sizeof(CGameStatsScreen) == 0x74, "CGameStatsScreen size");
static_assert(offsetof(CGameStatsScreen, m_pPlayerStats) == 0x28, "+0x28");
static_assert(offsetof(CGameStatsScreen, m_pDisplayedStats) == 0x2c, "+0x2c");
static_assert(offsetof(CGameStatsScreen, m_pStepIncrements) == 0x30, "+0x30");
static_assert(offsetof(CGameStatsScreen, m_pTeamStats) == 0x34, "+0x34");
static_assert(offsetof(CGameStatsScreen, m_backdropSprite) == 0x38, "+0x38");
#pragma pack(pop)

// ---------------------------------------------------------------------------
// locals for globals with no canonical repo name; shared names from globals.h
// are NOT redefined here.
// ---------------------------------------------------------------------------
// score multipliers, .rdata constants read by 0x0051ad30 (0x0051ae13..8d FPU body)
// Three consecutive char* slots read by 0x0051aed0 (MOV EDI,[slot] + REP SCASB/MOVSD
// at 0x0051af04/af38/af81). globals.h:572 calls 0x0056d668 g_biomeTechTable_56d668
// (24-byte float rows) - that claim is from the unverified AI index; the asm here
// reads char* at all three slots (session 287), so this file-local name wins for
// this function.
// g_SoundMgr_5b78c8 comes from globals.h:881

// ---------------------------------------------------------------------------
// externals (conventions per the repo files noted; RET n verified at call sites
// during this session's asm reads)
// ---------------------------------------------------------------------------
// font manager (font.cpp rebuilds 0x004ffc10/0x004fff50; call through the VAs
// like mpsetup/menu do). CFontManager_SelectAndLoadFont + CFontManager_DrawTextLine
// + FM_GetLeftPress macros come from menu_widgets.h.
#define CFontManager_DrawFormattedIntOrTime RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, void *, int32_t, int32_t, uint8_t, int32_t), 0x004fff50) // font.cpp:1369, RET 0x18 (six stack dwords)
// text edits / mouse / cursor / menu (canonical names: dialogs.cpp, mpsetup.cpp)
#define CSingleLineTextEdit_SetText    RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *), 0x004058a0) // RET 4 (dialogs.cpp:769)
#define FM_GetRightPress               RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1800) // RET 0xc (st_fastmouse:254 "R press")
#define CursorGallery_SetCursorStyle   RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030) // RET 4 (mpsetup.cpp:64)
#define FreePointerIfNonNull           RE_FUNC(void (__attribute__((thiscall)) *)(void **), 0x00508ce0) // frees *ECX, leaves it dangling (dialogs.cpp:760)
#define CSpriteSurface_Ctor            RE_FUNC(CSpriteSurface *(__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502ef0) // zeroes 0x3c (mpsetup.cpp:70)
#define CSpriteSurface_Dtor            RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502f30) // RET 0 (dialogs.cpp:112)
#define CNetWorldSyncManager_PumpNetwork RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0041cef0) // ECX = manager (mpsetup.cpp:2791)
#define SoundPlayChannel                RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0) // RET 4 (explore.cpp:1226)
#define ResetAllMainMenuButtons        RE_FUNC(void (__cdecl *)(void), 0x00509f80) // menu.cpp:6113 (rebuilt)
#define CDRom_ReverifySetupFiles       RE_FUNC(void (__cdecl *)(void), 0x00522e80) // menu.cpp:5573
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // font.cpp:1192
// dave archive helpers (rebuilt in font.cpp / image_util.cpp; direct calls)
void __attribute__((thiscall)) CDaveArchive_FreeAllLoadedChunks(CDaveArchive *self);   // font.cpp:584
void __attribute__((thiscall)) CDaveArchive_ClearDirectoryPointers(CDaveArchive *self); // image_util.cpp:683
// MP setup screen (rebuilt in mpsetup.cpp:96/403; direct calls)
CMultiplayerSetupScreen *__attribute__((thiscall)) CMultiplayerSetupScreen_Construct(
    CMultiplayerSetupScreen *self, int32_t slotIdx, int32_t unkParam); // RET 0x8, returns this
void __attribute__((thiscall)) CMultiplayerSetupScreen_Destruct(CMultiplayerSetupScreen *self);
void __attribute__((thiscall)) CGameStatsScreen_InitScreenLayoutAndSurface(CGameStatsScreen *self); // 0x005199f0 RET 0 (landed below; direct call from TickAndRender, orig CALL 0x005199f0 at 0x0051960d)
// externals for 0x005199f0 (conventions from the canonical sites; RET forms seen
// at ITS call sites in decomp/strat_all.asm 0x00519a4e..0x00519d24 THIS session;
// CDaveArchive_OpenAndReadDirectory comes from vfs.h, direct call)
#define RenderMainMenuScreen           RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00509350) // ECX = [0x005fe230]; plain RET (mpsetup.cpp:525; rebuilt menu.cpp:5737)
#define File_ResolveAssetPath          RE_FUNC(void (__attribute__((fastcall)) *)(char *out_path, const char *name, const void *search_paths, const void *extensions), 0x004d3f90) // RET 8 (mpsetup.cpp:65; rebuilt explore_render.cpp:645)
#define SpriteSheet_Load3              RE_FUNC(int (__attribute__((thiscall)) *)(CSpriteSurface *, int chunkId, uint32_t archive, int scaleFlag), 0x00502f80) // RET 0xc (mpsetup.cpp:71; no ADD ESP after 0x00519b80 CALL)
#define CFontManager_GetStringWidth    RE_FUNC(int (__attribute__((thiscall)) *)(void *, char *), 0x00500550) // RET 4 (dialogs.cpp:775; rebuilt font.cpp:1511)
#define CTextInputBuffer_Clear         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e3f40) // RET 0 (screens.cpp:428; rebuilt input.cpp:237)
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // entities.cpp:107 canonical
#define FM_ClearMouse                  RE_FUNC(int (__cdecl *)(void), 0x004e19e0) // fastmouse.cpp:328 rebuilt cdecl; original set ECX=0x005b9cdc, rebuild ignores it (tacmap.cpp:199/2229)
#define TintSurfaceRectWithFeather     RE_FUNC(void (__attribute__((fastcall)) *)(void *surface, const RECT *rc, float maxTint), 0x00501750) // ECX/EDX + PUSH float; no ADD ESP at 0x00519cf9 (image_util.cpp:676)
// 0x0051aed0 InitCampaignSavegameFortPaths landed below (chunk 3/3) -> direct call
// at the Constructor call site 0x0051954a.
void __attribute__((thiscall)) CGameStatsScreen_InitCampaignSavegameFortPaths(CGameStatsScreen *self); // RET 0
// 0x0051aab0 RenderTitleAndObjectiveStatuses landed below (chunk 2/3) -> direct call.
// 0x0051bb90 CGameStatsScreen_GetTeamDispName landed in this file (P109c, session
// 294; body verified IN FULL at decomp/strat_all.asm 366848..3668f1) -> prototype.
const char *__attribute__((thiscall)) CGameStatsScreen_GetTeamDispName(CGameStatsScreen *self, char teamId); // RET 4 (0x0051bba1/bbb2/bbf1)
// 0x0047e960 HUD status invalidator (asm decomp/strat_all.asm 163253..163259 THIS
// session): thiscall ECX = [0x005b6dfc] (g_HudState_5b6dfc, globals.h:799), one int
// code; if code == [0x005b6f50] it sets [ECX+0x48]=1; RET 4 at 0x0047e974, caller
// 0x0051b447 PUSH 2 with no ADD ESP.
#define CHudState_InvalidateStatus       RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x0047e960)
// typed view of the back buffer for IDirectDrawSurface2::BltFast in 0x0051a060
// default team names, POINTER ARRAY at 0x0056f038 itself (0x0051bbe8 MOV EAX,
// [EDX*4+0x56f038]): ONE dereference at index, so cast the address, do NOT
// RE_GLOBAL (that would load slot 0 and index it = double deref; caught by the
// 0051bb90 self-test case 9, session 294).
#define g_TeamNames_56f038           ((const char *const *)(uintptr_t)0x0056f038)

// ---- externs for CLoadingProgressBar_Destructor 0x0051c090 (I57 chunk P109c,
// session 294; calling conventions per the asm sites listed at the body) ----
#define VFS_RemoveListener           RE_FUNC(void (__attribute__((fastcall)) *)(void *), 0x004de310) // ECX = listener, no stack args (st_vfs.cpp:99; site 0x0051c0a2 keeps ECX=self from the entry)
// ---- extern for CLoadingProgressBar_Constructor 0x0051bed0 (I57 last chunk,
// session 296): site 0x0051c06e MOV ECX,EBP / CALL 0x004de2f0 with NO pushes and
// NO ADD ESP (asm THIS session); same ECX-only fastcall shape as the dtor's
// Remove (vfs.cpp:95/100 rebuilt, st_vfs differential). ----
#define VFS_AddListener              RE_FUNC(void (__attribute__((fastcall)) *)(void *), 0x004de2f0)
// ---- extern for CLoadingProgressBar_Constructor 0x0051bed0: QueryValue macro
// MOVED UP from the EnsureDefaultRegistryHashes section (session 295) because
// the ctor at 0x0051bed0 precedes it in address order; arg-shape comment there.
#define CRegistryKey_QueryValue       RE_FUNC(int (__attribute__((thiscall)) *)(void *pHandle, const char *name, DWORD type, void *pData, DWORD size), 0x0041abb0)
#define PresentBackBuffer            RE_FUNC(int (__attribute__((fastcall)) *)(int), 0x00425530) // ECX = flags; menu.cpp:2151 (site 0x0051c109 MOV ECX,1)
#define Hook_RegCreateKey            RE_FUNC(void (__attribute__((thiscall)) *)(void *pHandle, const char *subKey, HKEY root), 0x0041ab20) // RET 8; tacmap.cpp:116 (rebuilt in registry_fixes.cpp)
#define CRegistryKey_SetValue        RE_FUNC(void (__attribute__((thiscall)) *)(void *pHandle, const char *name, DWORD type, void *data, DWORD size), 0x0041ab80) // RET 0x10 (0x0051c22b, no ADD ESP); tacmap.cpp:117
#define CRegistryKey_Close           RE_FUNC(void (__attribute__((thiscall)) *)(void *pHandle), 0x0041ab60) // RET 0 (0x0051c234); tacmap.cpp:118
#define CRT_itoa crt_itoa  // M124i bridge (was RE_FUNC at 0x005373c0)  // // modelmgr.cpp:47 (site 0x0051c20d, ADD ESP,0xc at 0x0051c212)
// 0x0051cf50 (still original): stack args seen at 0x0051c101..04 = backbuffer,
// &destRect, srcSurface 0, srcRect 0, flags, &fx; ECX = progress bar; no ADD
// ESP at either call site -> RET 0x18.
#define CLoadingProgressBar_SafeBlt  RE_FUNC(int (__attribute__((thiscall)) *)(CLoadingProgressBar *, void *pDestSurface, const RECT *pDestRect, void *pSrcSurface, const RECT *pSrcRect, DWORD dwFlags, const void *pBltFx), 0x0051cf50)
// ---- externs for CLoadingProgressBar_AdvanceBarPixels 0x0051c2b0 (I57 chunk P109d,
// session 295; calling conventions per the asm sites at the body) ----
// 0x0051ce50 (still original): sites PUSH color; PUSH &rect; MOV ECX,self; CALL with NO
// ADD ESP at 0x0051c38b/0x0051c398/0x0051c3af -> RET 8.
#define CLoadingProgressBar_FillRect RE_FUNC(void (__attribute__((thiscall)) *)(CLoadingProgressBar *, const RECT *, uint32_t), 0x0051ce50)
// 0x0051ced0 (still original, entry PUSH ECX at asm 368049): site 0x0051c34e MOV ECX,
// [ESP+0x14] / 0x0051c352 CALL, result EAX used at 0x0051c367, no stack args / no ADD
// ESP -> ECX-only, RET 0.
#define CLoadingProgressBar_ConvertRgbToSurfacePixel RE_FUNC(uint32_t (__attribute__((thiscall)) *)(uint32_t color), 0x0051ced0)
typedef void (__stdcall *SleepFn)(DWORD);
#define imp_Sleep                        Sleep // CALL [0x00600570] with one PUSHed arg (0x0051c48c..8e) -> stdcall RET 4
// 0x004d67e0 is REBUILT in sky.cpp: __fastcall r in CL, g in DL, b on stack, RET 4
// (sky.h:436/sky.cpp:558; st_sky 300-case differential). Redeclared here in the same
// decoration; see the 0x0051c2ff site for how the original fills the three bytes.
extern uint8_t __attribute__((fastcall)) FindClosestPaletteIndexRGB(uint8_t r, uint8_t g, uint8_t b);

// stats functions defined later in this file (needed by the state machine):
void __attribute__((thiscall)) CGameStatsScreen_RenderRowLabelsAndHeaders(CGameStatsScreen *self, void *pSurface);   // 0x00519d40 RET 4
void __attribute__((thiscall)) CGameStatsScreen_RenderNumericStatColumns(CGameStatsScreen *self, void *pSurface);    // 0x0051a060 RET 4
void __attribute__((thiscall)) CGameStatsScreen_RenderTitleAndObjectiveStatuses(CGameStatsScreen *self, void *pSurface); // 0x0051aab0 RET 4
void __attribute__((thiscall)) CGameStatsScreen_AdvanceTallyCounters(CGameStatsScreen *self);                       // 0x0051a6e0 RET 0
void __attribute__((thiscall)) CGameStatsScreen_ComputeTallyStepIncrements(CGameStatsScreen *self);                 // 0x0051a3a0 RET 0 (called by 0x005199f0 at 0x00519b48)
void __attribute__((thiscall)) CGameStatsScreen_CalculateAccuracyAndTotalScores(CGameStatsScreen *self);            // 0x0051ad30 RET 0 (called by 0x005199f0 at 0x00519b41)

// ===========================================================================
// 0x00519120  CMultiplayerLobbySavedState_RestoreToScreen
// __thiscall ECX = saved-state object ([0x005b7e44]), stack arg = screen, RET 4.
// FAST PATH: Argon-audited against the whole asm body 0x00519120..0x005192d3;
// not re-read this session, gated by the 00519120 self-test instead.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerLobbySavedState_RestoreToScreen(
        CMultiplayerLobbySavedState *self, CMultiplayerSetupScreen *screen)
{
    if (!self->m_bIsValid)                                    // 0x00519123 TEST [ECX+0x1d5]
        return;

    if (screen->m_bIsSinglePlayer != self->m_bIsSinglePlayer) {  // 0x0051913d..49 (screen+0x1d0 vs saved+0x1d4)
        // mismatch: only the first name edit is refreshed (0x0051914d..5a)
        CSingleLineTextEdit_SetText(screen->m_apNameEdits[0], self->m_aszPlayerNames[0]);
        return;
    }

    for (int32_t i = 0; i < 13; i++) {                        // 0x00519169..8f triple copy
        screen->m_anValleyScrollOffset[i]   = self->m_anValleyScrollOffset[i];    // saved +0x1c -> screen +0x40
        screen->m_anValleySelectedMission[i] = self->m_anValleySelectedMission[i];// saved +0x50 -> screen +0xa8
        screen->m_anValleyMissionCount[i]   = self->m_anValleyMissionCount[i];    // saved +0x84 -> screen +0x74
    }

    for (int32_t k = 0; k < 4; k++) {                        // 0x00519191..2b9 per-slot restore
        screen->m_anTeamIndex[k]         = self->m_anTeamIndex[k];         // saved +0x00 -> screen +0x0c
        screen->m_anSlotState[k]         = self->m_anSlotState[k];         // saved +0xc4 -> screen +0xec
        screen->m_anFortSelectionType[k] = self->m_anFortSelectionType[k]; // saved +0xd4 -> screen +0x10c

        CSingleLineTextEdit_SetText(screen->m_apNameEdits[k], self->m_aszPlayerNames[k]); // 0x005191d2 (screen+0x1c58+4k)
        CSingleLineTextEdit_SetText(screen->m_apTeamEdits[k], self->m_aszTeamEditNames[k]); // 0x005191e8 (screen+0x1c68+4k)

        char *old = screen->m_aTeamStrings[k].pszCurrent;    // 0x00519204..22 (screen+0x1c78+8k)
        if (old != NULL) {
            Mem_Free(old);
            screen->m_aTeamStrings[k].pszCurrent = NULL;
        }
        size_t len = strlen(self->m_aszTeamStrings[k]);      // 0x00519225..
        char *copied = (char *)Mem_Alloc(len + 1);
        screen->m_aTeamStrings[k].pszCurrent = copied;
        memcpy(copied, self->m_aszTeamStrings[k], len + 1);

        memcpy(&screen->m_aCurrentForts[k], &self->m_aCurrentForts[k], sizeof(SPlayerFortEntry)); // 0xc5-MOVSD (screen+0x3a8, saved+0x1d8)
        memcpy(&screen->m_aDefaultForts[k], &self->m_aDefaultForts[k], sizeof(SPlayerFortEntry)); // (screen+0xff8, saved+0xe28)
    }

    // scalars (0x005192bf..d3): the objective index is stored three times over
    // +0x38/+0x34/+0x30 by the original MOVs; the reply kept them as written.
    for (int32_t i = 0; i < 3; i++)
        screen->m_nObjectiveIndex = self->m_nObjectiveIndex;  // saved +0x18
    screen->m_nGameMode       = self->m_nGameMode;            // saved +0x10 -> screen +0x2c
    screen->m_nValleyIndex    = self->m_nValleyIndex;         // saved +0x14 -> screen +0x34
    screen->m_nLastValleyIndex = self->m_nValleyIndex;        //            -> screen +0x30
    screen->m_nResourceLevel  = self->m_nResourceLevel;       // saved +0xb8 -> screen +0xdc
    screen->m_nSkillLevel     = self->m_nSkillLevel;          // saved +0xbc -> screen +0xe0
    screen->m_nRegeneration   = self->m_nRegeneration;        // saved +0xc0 -> screen +0xe4
}
RE_REPLACE_SIG(0x00519120, CMultiplayerLobbySavedState_RestoreToScreen, "stats", "83ec188a81");

// ===========================================================================
// 0x005194d0  CGameStatsScreen_Constructor
// __thiscall ECX = 0-byte object from Mem_Alloc(0x74) (I55: 0x00515912-style
// call sites, e.g. ValidateAndLaunchGame), plain RET, returns this in EAX.
// FAST PATH (Argon-audited 0x005194d0..0x0051954f); gated by the self-test.
// ===========================================================================
CGameStatsScreen *__attribute__((thiscall)) CGameStatsScreen_Constructor(CGameStatsScreen *self)
{
    CSpriteSurface_Ctor(&self->m_backdropSprite);             // 0x005194d4 (LEA ECX,[ECX+0x38])

    self->m_pPlayerStats = (PlayerStats *)Mem_Alloc(4 * sizeof(PlayerStats)); // 0x005194dc PUSH 0x2d0
    memset(self->m_pPlayerStats, 0, 4 * sizeof(PlayerStats));
    self->m_pTeamStats = (TeamStats *)Mem_Alloc(4 * sizeof(TeamStats));       // 0x005194f5 PUSH 0x130
    memset(self->m_pTeamStats, 0, 4 * sizeof(TeamStats));

    CDaveArchive_ClearDirectoryPointers(kStatsScreenArchive); // 0x00519512 MOV ECX,0x5b76f0 CALL 0x005019f0

    self->m_state = 0;                                        // 0x0051951c..28
    self->m_pColumnX = NULL;
    self->m_pDisplayedStats = NULL;
    self->m_pStepIncrements = NULL;

    for (int32_t i = 0; i < 4; i++) {                         // 0x0051952b..43: clear first char of both save-fort paths
        self->m_pPlayerStats[i].m_szSaveFort1[0] = 0;
        self->m_pPlayerStats[i].m_szSaveFort2[0] = 0;
    }

    self->m_localPlayerIndex = 0;                             // 0x00519545
    CGameStatsScreen_InitCampaignSavegameFortPaths(self);     // 0x0051954a CALL 0x0051aed0 (later I56 chunk)
    return self;
}
RE_REPLACE_SIG(0x005194d0, CGameStatsScreen_Constructor, "stats", "568bf1578d");

// ===========================================================================
// 0x00519560  CGameStatsScreen_Destructor
// __thiscall ECX = self, plain RET. FAST PATH (Argon-audited 0x00519560..0x005195d7);
// gated by the self-test.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_Destructor(CGameStatsScreen *self)
{
    g_pMouseState_5b9cd4[4] = 0;                              // 0x00519560..6b MOV EAX,[0x5b9cd4]; MOV byte[EAX+4],0

    if (self->m_pPlayerStats != NULL) {                       // 0x0051956e..7e
        Mem_Free(self->m_pPlayerStats);
        self->m_pPlayerStats = NULL;
    }
    if (self->m_pTeamStats != NULL) {                         // 0x00519581..91
        Mem_Free(self->m_pTeamStats);
        self->m_pTeamStats = NULL;
    }
    if (self->m_pDisplayedStats != NULL) {                    // 0x00519594..a4
        Mem_Free(self->m_pDisplayedStats);
        self->m_pDisplayedStats = NULL;
    }
    if (self->m_pColumnX != NULL) {                           // 0x005195a7..b7
        Mem_Free(self->m_pColumnX);
        self->m_pColumnX = NULL;
    }
    if (self->m_pStepIncrements != NULL) {                    // 0x005195ba..ca
        Mem_Free(self->m_pStepIncrements);
        self->m_pStepIncrements = NULL;
    }

    CDaveArchive_FreeAllLoadedChunks(kStatsScreenArchive);    // 0x005195cd MOV ECX,0x5b76f0 CALL 0x004fe570
    CSpriteSurface_Dtor(&self->m_backdropSprite);             // 0x005195d7 LEA ECX,[ECX+0x38] CALL 0x00502f30
}
RE_REPLACE_SIG(0x00519560, CGameStatsScreen_Destructor, "stats", "a1d49c5b00");

// ===========================================================================
// 0x005195f0  CGameStatsScreen_TickAndRender
// __thiscall ECX = self, plain RET. State machine 0..4 (switch MOVSX byte +0x00,
// JA -> return at 0x005199ca). Body written from the reply; every block carries
// the asm address the reply cites; verified against decomp/strat_all.asm
// 0x005195f0..0x005199ea THIS SESSION (see RE_NOTES session 285).
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_TickAndRender(CGameStatsScreen *self)
{
    switch ((int8_t)self->m_state) {                          // 0x005195f7 MOVSX; CMP 4; JA 0x005199ca
    case 0:
        CGameStatsScreen_InitScreenLayoutAndSurface(self);    // 0x0051960b CALL 0x005199f0
        if (g_Byte_574a64 != 0 || g_nGameType_5b9a1c == 0) {  // 0x00519612..2a
            self->m_state = 4;                                // 0x00519700
            return;
        }
        self->m_state = 1;                                    // 0x0051962c
        return;

    case 1:
        self->m_state = 2;                                    // 0x00519636
        return;

    case 2: {
        if (g_NetSession_574644 != NULL)                      // 0x00519640..49
            CNetWorldSyncManager_PumpNetwork(g_NetSession_574644); // CALL 0x0041cef0

        if (self->m_animTick18 < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x0051964f..5c MOV AL,[0x5b7bd4] (byte->dword zero)
            CSpriteSurface_BlitTransparentTo(&self->m_backdropSprite, g_pBackBuffer_5fe230); // 0x0051965d..66
            CGameStatsScreen_RenderRowLabelsAndHeaders(self, g_pBackBuffer_5fe230);         // 0x0051966c
        }
        if (self->m_animTick1c < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x0051967a..87
            CGameStatsScreen_RenderNumericStatColumns(self, g_pBackBuffer_5fe230); // 0x00519688
        } else if (self->m_animTick1c < (int32_t)(uint8_t)g_nDrawPage_5b7bd4 * 2) { // 0x00519697 LEA EDX,[EAX+EAX]
            CGameStatsScreen_RenderTitleAndObjectiveStatuses(self, g_pBackBuffer_5fe230); // 0x0051969e CALL 0x0051aab0
        }
        self->m_animTick1c++;                                 // 0x005196ab..b2 INC EAX / MOV [EBP+0x1c]
        CGameStatsScreen_AdvanceTallyCounters(self);          // 0x005196b5 CALL 0x0051a6e0
        self->m_animTick18++;                                 // 0x005196b9 INC EBX / MOV [EBP+0x18]

        // 0x005196bc..f0: PUSH 0x0 x3, MOV ECX,0x5b9cdc, CALL FM_GetLeftPress; then
        // TEST EAX,EAX + JNZ 0x005196f6 (0x005196d0/d2) - with a left press the RIGHT
        // getter never runs; its own TEST/JNZ (0x005196e1/e3) skips the byte test.
        // True short-circuit: FM_GetRightPress drains the right-press queue ONLY when
        // the left press was 0.
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, NULL, NULL, NULL) != 0 ||
            FM_GetRightPress(&g_pMouseHookMgr_5b9cdc, NULL, NULL, NULL) != 0 ||
            g_pMouseState_5b9cd4[5] != 0) {                   // 0x005196e5 MOV AL,[ECX+5]
            self->m_state = 3;                                // 0x005196f6
            return;
        }
        break;                                                // 0x005199ca return
    }

    case 3:
        self->m_state = 4;                                    // 0x00519700
        return;

    case 4:
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3); // 0x0051970a..14

        if (self->m_pDisplayedStats != NULL) {                // 0x00519717..27
            Mem_Free(self->m_pDisplayedStats);
            self->m_pDisplayedStats = NULL;
        }
        if (self->m_pStepIncrements != NULL) {                // 0x0051972c..3c
            Mem_Free(self->m_pStepIncrements);
            self->m_pStepIncrements = NULL;
        }
        if (self->m_pColumnX != NULL) {                       // 0x0051973f..50
            Mem_Free(self->m_pColumnX);
            self->m_pColumnX = NULL;
        }

        CDRom_ReverifySetupFiles();                           // 0x00519752 CALL 0x00522e80

        int32_t mode = g_nGameType_5b9a1c;                    // 0x00519757
        if (mode == 0) {                                      // 0x00519761..79
            g_IsSinglePlayerCustom_574b34 = 0;
            g_IsMultiplayer_574b38 = 0;
            g_dword_574b88 = 0;
            *(int32_t *)((char *)g_pMenuBg_5bc4ac + 0x4) = 0;
            ResetAllMainMenuButtons();
            g_mainMenuSel_5bd504 = 0;
        } else if (mode == 2 && (g_cdRomDriveReady_5f00bc != 0 || g_hasCdCheck == 0)) { // 0x0051979a..9f
            g_IsSinglePlayerCustom_574b34 = 1;                // 0x005197a4..ac
            g_IsMultiplayer_574b38 = 0;
            g_dword_574b88 = 0;
            if (g_pObj_5b7cec != NULL) {                      // 0x005197b2..c8
                CMultiplayerSetupScreen_Destruct((CMultiplayerSetupScreen *)g_pObj_5b7cec);
                Mem_Free(g_pObj_5b7cec);
                g_pObj_5b7cec = NULL;
            }
            void *mem = Mem_Alloc(0x2dc8);                  // 0x005197d2 PUSH 0x2dc8
            if (mem == NULL) {                                // 0x005197dd
                g_pObj_5b7cec = NULL;
                g_mainMenuSel_5bd504 = 0xb;
            } else {
                g_pObj_5b7cec = (char *)CMultiplayerSetupScreen_Construct(
                    (CMultiplayerSetupScreen *)mem, -1, 0);   // 0x005197e8..f2 (PUSH 0; PUSH -1)
                g_mainMenuSel_5bd504 = 0xb;
            }
        } else if (mode == 3) {                               // 0x0051980c
            g_IsSinglePlayerCustom_574b34 = 0;                // 0x00519816..1e
            g_IsMultiplayer_574b38 = 1;
            g_dword_574b88 = 0;
            if (g_pObj_5b7cec != NULL) {                      // 0x00519824..3a
                CMultiplayerSetupScreen_Destruct((CMultiplayerSetupScreen *)g_pObj_5b7cec);
                Mem_Free(g_pObj_5b7cec);
                g_pObj_5b7cec = NULL;
            }
            void *mem = Mem_Alloc(0x2dc8);                  // 0x00519844
            if (mem == NULL) {
                g_pObj_5b7cec = NULL;
                g_mainMenuSel_5bd504 = 0xb;
            } else {
                // 0x0051985b..65: EAX=[0x574644], EDI=[EAX] (the CNetSession*), EDI += 4
                // -> the player table (same shape as the FindSlotByDPID sites).
                uint8_t *playerTable = *(uint8_t **)g_NetSession_574644;
                playerTable = playerTable + 4;                // 0x00519865 ADD EDI,4, no second deref
                // (0x00519862 already read [EDI(pre+4)+0x30] = the +0x2c slot field;
                //  EAX compared at 0x00519868 CMP EAX,EBX / JGE -> skip)
                if (*(int32_t *)(playerTable + 0x2c) < 0 && *(int32_t *)(playerTable + 0x28) != 0) { // 0x00519869..78
                    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)(playerTable + 0x30); // 0x0051987c LEA ECX,[EDI+0x30]
                    EnterCriticalSection(cs);                 // 0x00519880 CALL 0x00527470-ish (kernel)
                    int32_t count = *(int32_t *)(playerTable + 0x10);   // 0x00519887
                    int32_t foundIndex = -1;
                    if (count > 0) {                          // 0x00519891
                        int32_t target = *(int32_t *)(playerTable + 0x28);
                        int32_t *entries = *(int32_t **)(playerTable + 0x08); // 0x005198a0
                        for (int32_t i = 0; i < count; i++)   // stride 0x20 (i*8 dwords)
                            if (entries[i * 8] == target) {
                                foundIndex = i;
                                break;
                            }
                    }
                    LeaveCriticalSection(cs);                 // 0x005198c7
                    *(int32_t *)(playerTable + 0x2c) = foundIndex; // 0x005198cd
                    if (foundIndex >= 0) {                    // 0x005198d8..
                        uint32_t mask = g_PeerSlotClearMask_5423b8[foundIndex];
                        g_5745b4 &= mask;
                        g_5745b8 &= mask;
                        g_5745bc &= mask;
                    }
                }
                int32_t finalSlot = *(int32_t *)(playerTable + 0x2c); // 0x005198f0
                g_pObj_5b7cec = (char *)CMultiplayerSetupScreen_Construct(
                    (CMultiplayerSetupScreen *)mem, finalSlot, 0);
                g_mainMenuSel_5bd504 = 0xb;                   // 0x005198fc
            }
        } else {                                              // 0x0051990f..5e
            if (self->m_pPlayerStats[(int8_t)self->m_localPlayerIndex].m_bIsVictorious != 0 &&
                mode == 1 &&
                g_wCurrentBiomeId != 0x18 &&
                (g_cdRomDriveReady_5f00bc != 0 || g_hasCdCheck == 0)) {
                g_dword_574b88 = 0;
                g_mainMenuSel_5bd504 = 9;
            } else {
                *(int32_t *)((char *)g_pMenuBg_5bc4ac + 0x4) = 0;
                ResetAllMainMenuButtons();
                g_mainMenuSel_5bd504 = 0;
            }
        }

        self->m_state = 0;                                    // 0x0051995f

        CGameStatsScreen *stats = (CGameStatsScreen *)g_GameStats_5bc4a8; // 0x00519963 ESI
        if (stats != NULL) {
            g_pMouseState_5b9cd4[4] = 0;                      // 0x0051996d..73
            if (stats->m_pPlayerStats != NULL) {              // 0x00519976..87
                Mem_Free(stats->m_pPlayerStats);
                stats->m_pPlayerStats = NULL;
            }
            FreePointerIfNonNull((void **)&stats->m_pTeamStats);       // 0x00519989 LEA ECX,[ESI+0x34]
            FreePointerIfNonNull((void **)&stats->m_pDisplayedStats);  // 0x00519991
            FreePointerIfNonNull((void **)&stats->m_pColumnX);         // 0x00519999
            FreePointerIfNonNull((void **)&stats->m_pStepIncrements);  // 0x005199a1
            CDaveArchive_FreeAllLoadedChunks(kStatsScreenArchive);     // 0x005199a9
            CSpriteSurface_Dtor(&stats->m_backdropSprite);             // 0x005199b3 LEA ECX,[ESI+0x38]
            Mem_Free(stats);                                // 0x005199bb PUSH ESI CALL 0x00523220
            g_GameStats_5bc4a8 = NULL;                        // 0x005199c4
        }
        break;
    }
}
RE_REPLACE_SIG(0x005195f0, CGameStatsScreen_TickAndRender, "stats", "5153558be9");

// ===========================================================================
// 0x005199f0  CGameStatsScreen_InitScreenLayoutAndSurface
// __thiscall(CGameStatsScreen *), RET 0 (prologue SUB ESP,0x11c + push EBX/EBP/
// ESI/EDI, epilogue POPx; ADD ESP,0x11c; RET at 0x00519d33; next fn 0x00519d40).
// Body read IN FULL against decomp/strat_all.asm 363733..363950 (0x005199f0..
// 0x00519d33) THIS session; every address below came from that read.
// NOT self-tested: Crt_Rand (0x005283a0 -> CRT per-thread locator 0x0052bdf0
// hangs the selftest process, RE_NOTES/projectile.cpp), the ScoreArt.blk Dave
// load via File_ResolveAssetPath, font manager + TintSurfaceRectWithFeather on
// a real surface, the mouse objects, and the main-menu bail path.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_InitScreenLayoutAndSurface(CGameStatsScreen *self)
{
    const char *searchPaths[3] = { ADDR_DIR0_559d00,   // ".\rdata"
                                   ADDR_DIR1_559cf8,   // ".\data"
                                   NULL };                     // 0x00519a05..15 writes into the frame

    if (g_IsMultiplayer_574b38 != 0) {                         // 0x005199f6 MOV EAX,[0x574b38]; CMP EAX,EBX; JZ 0x00519a72
        if (g_NetSession_574644 == NULL) {                     // 0x00519a1b..22 MOV EAX,[0x574644]; CMP; JZ 0x00519a45
            *(int32_t *)((char *)g_pMenuBg_5bc4ac + 0x4) = 0;  // 0x00519a45..4b MOV ECX,[5bc4ac]; MOV [ECX+4],0
            ResetAllMainMenuButtons();                         // 0x00519a4e CALL 0x00509f80
            g_mainMenuSel_5bd504 = 0;                          // 0x00519a59 MOV [0x5bd504],0
            RenderMainMenuScreen(g_pBackBuffer_5fe230);        // 0x00519a53 MOV ECX,[0x5fe230]; 0x00519a5f CALL 0x00509350
            self->m_state = 0;                                 // 0x00519a64 MOV byte[ESI],0
            return;
        }
        uint8_t *netObj = *(uint8_t **)g_NetSession_574644;    // 0x00519a24 MOV EDI,[EAX] (first field, session-287 idiom)
        CRITICAL_SECTION *cs = (CRITICAL_SECTION *)(netObj + 0x34); // 0x00519a26 ADD EDI,4 + 0x00519a29 LEA EBP,[EDI+0x30]
        EnterCriticalSection(cs);                              // 0x00519a2d CALL [0x0060058c] (imports: kernel32)
        int32_t *pId = *(int32_t **)(netObj + 0x0c);           // 0x00519a33 MOV EAX,[EDI+0x8], EDI = netObj+4
        int32_t netId = *pId;                                  // 0x00519a37 MOV EDI,[EAX] (ONE deref - Gemini audit fix verified in asm)
        LeaveCriticalSection(cs);                              // 0x00519a39 CALL [0x00600618]
        if (netId == 0) {                                      // 0x00519a3f CMP EDI,EBX; JZ 0x00519a45 (same bail block)
            *(int32_t *)((char *)g_pMenuBg_5bc4ac + 0x4) = 0;
            ResetAllMainMenuButtons();
            g_mainMenuSel_5bd504 = 0;
            RenderMainMenuScreen(g_pBackBuffer_5fe230);
            self->m_state = 0;
            return;
        }
    }

    if (g_nGameType_5b9a1c == 1) {                             // 0x00519a72 CMP dword[0x5b9a1c],1; JNZ 0x00519a9f
        self->m_pPlayerStats[1].m_bActive = 0;                 // 0x00519a7e MOV byte[EDX + 0x10e],0 (= 1*0xb4 + 0x5a)
        self->m_pPlayerStats[2].m_bActive = 0;                 // 0x00519a88 [EAX + 0x1c2]
        self->m_pPlayerStats[3].m_bActive = 0;                 // 0x00519a92 [ECX + 0x276]
        self->m_numActivePlayers = 1;                          // 0x00519a99 MOV byte[ESI+1],1
    } else {
        self->m_numActivePlayers = 0;                          // 0x00519aa2
        for (int32_t i = 0; i < 4; ++i) {                      // 0x00519aa6..bc: EAX = pStats + 0x5a, ADD EAX,0xb4, ECX=4
            if (self->m_pPlayerStats[i].m_bActive != 0)        // 0x00519aae CMP byte[EAX],0; JZ 0x00519ab6
                self->m_numActivePlayers++;                    // 0x00519ab3 INC byte[ESI+1]
        }
    }

    self->m_pDisplayedStats = (PlayerStats *)Mem_Alloc(4 * sizeof(PlayerStats));      // 0x00519abe PUSH 0x2d0; CALL 0x00523420
    self->m_pStepIncrements = (PlayerStats *)Mem_Alloc(4 * sizeof(PlayerStats));      // 0x00519ace PUSH 0x2d0
    self->m_pColumnX = (int32_t *)Mem_Alloc(((int32_t)(int8_t)self->m_numActivePlayers + 1) * sizeof(int32_t)); // 0x00519ad8 MOVSX; 0x00519ae2 LEA EAX,[EDX*4+4]
    memset(self->m_pDisplayedStats, 0, 4 * sizeof(PlayerStats));                        // 0x00519af5..fc MOV ECX,0xb4; XOR EAX; REP STOSD

    int32_t imageIndex;                                        // EDI after 0x00519b23/0x00519b3c
    if (self->m_pPlayerStats[(int8_t)self->m_localPlayerIndex].m_bIsVictorious != 0) {  // 0x00519afe..12 MOVSX byte; *9 dwords; CMP [+0x40],EBX
        imageIndex = Crt_Rand() % 2;                           // 0x00519b14..25 CALL 0x005283a0; CDQ/XOR/SUB/AND EAX,1/XOR/SUB = signed %2 (rand() >= 0)
    } else {
        imageIndex = Crt_Rand() % 2 + 2;                       // 0x00519b29..3c same, ADD EDI,2
    }

    CGameStatsScreen_CalculateAccuracyAndTotalScores(self);    // 0x00519b41 CALL 0x0051ad30 (rebuilt, direct)
    CGameStatsScreen_ComputeTallyStepIncrements(self);         // 0x00519b48 CALL 0x0051a3a0 (rebuilt, direct)

    char resolvedPath[260];                                    // 0x00519b5c LEA ECX,[ESP+0x34] (inside the 0x11c frame)
    File_ResolveAssetPath(resolvedPath, kStr_56f068, searchPaths, g_ExtListBuf_5d49b8); // 0x00519b4d..60 (ECX=buf, EDX="rdata\ScoreArt.blk", PUSH paths, PUSH ext-list 0x5d49b8)
    CDaveArchive_OpenAndReadDirectory(resolvedPath, kStatsScreenArchive);               // 0x00519b65..6e (ECX=buf, EDX=0x5b76f0, CALL 0x004fd830)
    SpriteSheet_Load3(&self->m_backdropSprite, imageIndex, (uint32_t)(uintptr_t)kStatsScreenArchive, 0);  // 0x00519b73..80 (ECX=ESI+0x38; PUSH 0; PUSH 0x5b76f0; PUSH EDI)

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10); // 0x00519b85..8f
    char *strTable = *(char **)((char *)g_pMenuTooltipStrings_5ba2e8 + 4);                    // 0x00519b99..9f
    int32_t maxLabelWidth = 0;                                 // EBP (XOR at 0x00519b8d)
    for (int32_t off = 8; off < 0x40; off += 4) {              // 0x00519b94 MOV EDI,8; 0x00519bb7..bd (labels 2..15)
        const char *label = *(const char **)(strTable + off);  // 0x00519ba8 MOV EAX,[EDX+EDI]
        int32_t w = CFontManager_GetStringWidth(g_pFontManager_5b7e50, (char *)label);  // 0x00519ba2..ac CALL 0x00500550
        if (w > maxLabelWidth)                                 // 0x00519bb1 CMP EAX,EBP; JLE 0x00519bb7
            maxLabelWidth = w;                                 // 0x00519bb5 MOV EBP,EAX
    }

    int32_t screenW = (int32_t)g_nScreenWidth_5b75e0;          // 0x00519bbf MOVSX word[0x5b75e0]
    int32_t colSpacing = (screenW - maxLabelWidth - 10) >> 2;  // 0x00519bca..cf SUB EAX,EBP; SUB EAX,0xa; SAR EAX,2 (plain SAR, not /4)
    self->m_colSpacing = colSpacing;                           // 0x00519bd2 MOV [ESI+0x20],EAX
    self->m_pColumnX[0] = (screenW - (colSpacing * (int32_t)(int8_t)self->m_numActivePlayers + maxLabelWidth)) >> 1; // 0x00519bd5..e8 IMUL; MOVSX w again; SAR 1
    for (int32_t i = 1; i <= (int32_t)(int8_t)self->m_numActivePlayers; ++i)            // 0x00519bea..c0e (guard CMP CL,1/JL; MOVSX; JLE loop)
        self->m_pColumnX[i] = self->m_pColumnX[i - 1] + self->m_colSpacing;             // 0x00519bfc..c06

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);  // 0x00519c10..19 (PUSH 0; EDI = 0 from 0x00519c16)
    int32_t font0Height = *(int8_t *)(*(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d); // 0x00519c1e..27 (dialogs.cpp:1268 idiom, MOVSX byte)
    self->m_titleY = font0Height;                              // 0x00519c32 MOV [ESI+0x14],ECX
    const char *title;
    if (self->m_pPlayerStats[(int8_t)self->m_localPlayerIndex].m_bIsVictorious != 0)   // 0x00519c2e..42 JZ 0x00519c6d
        title = *(const char **)strTable;                      // 0x00519c44..53 [strTable + 0x00]
    else
        title = *(const char **)(strTable + 4);                // 0x00519c6d..76 [strTable + 0x04]
    int32_t titleWidth = CFontManager_GetStringWidth(g_pFontManager_5b7e50, (char *)title); // 0x00519c56 / 0x00519c80
    self->m_titleX = (screenW >> 1) - (titleWidth >> 1);       // 0x00519c5b..68 / 0x00519c85..92 (SAR 1 both; /2 would round wrong when negative)
    self->m_headerBaseY = font0Height * 3;                     // 0x00519c95..a8 LEA EDX,[EAX+EAX*2]; 0x00519caf MOV [ESI+0xc]

    RECT tintRect;                                             // RECT lives at ESP+0x10..0x1c (0x00519ca4 top, 0x00519cb2 bottom, 0x00519cbe left, 0x00519cdf right)
    tintRect.top = 0;                                          // 0x00519ca4 MOV [ESP+0x14],EDI (EDI=0)
    tintRect.bottom = self->m_backdropSprite.height - 1;       // 0x00519cab MOV EAX,[ESI+0x60] (sprite +0x28 height); 0x00519cae DEC
    tintRect.left = self->m_pColumnX[0] - 25;                  // 0x00519cb6..cb MOV [ESI+8]; SUB ECX,0x19
    if (tintRect.left < 0)                                     // 0x00519cc2 JNS skips
        tintRect.left = 0;                                     // 0x00519cc4 MOV [ESP+0x10],EDI
    tintRect.right = self->m_pColumnX[(int32_t)(int8_t)self->m_numActivePlayers] + self->m_colSpacing + 25; // 0x00519cc8..d2 LEA ECX,[EAX+ECX+0x19]
    if (tintRect.right > screenW)                              // 0x00519cdd..e3 CMP; JLE skips
        tintRect.right = screenW;                              // 0x00519ce5 MOV [ESP+0x18],EAX

    TintSurfaceRectWithFeather(self->m_backdropSprite.surface, &tintRect, 0.6f);        // 0x00519ce9..f4 (ECX=[EBX]; PUSH 0x3f19999a = 0.6f; LEA EDX,[ESP+0x14] after that PUSH)

    self->m_animTick18 = 0;                                    // 0x00519cf9 MOV [ESI+0x18],EDI
    self->m_animTick1c = 0;                                    // 0x00519cfc MOV [ESI+0x1c],EDI
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);  // 0x00519cff..06 (MOV ECX,[0x5b78dc]; PUSH 0; CALL 0x004e7030)
    FM_ClearMouse();                                           // 0x00519d0b..10 (MOV ECX,0x5b9cdc; CALL 0x004e19e0)
    g_pMouseState_5b9cd4[4] = 1;                               // 0x00519d15..1a MOV EAX,[0x5b9cd4]; MOV byte[EAX+4],1
    CTextInputBuffer_Clear(g_pMouseState_5b9cd4);              // 0x00519d1e..24 (MOV ECX,[0x5b9cd4]; CALL 0x004e3f40)
}
RE_REPLACE_SIG(0x005199f0, CGameStatsScreen_InitScreenLayoutAndSurface, "stats", "81ec1c0100"); // prep 81ec1c010000 (6 B) trimmed to the 5-byte sig rule; entry bytes verified at 0x005199f0

// ===========================================================================
// 0x00519d40  CGameStatsScreen_RenderRowLabelsAndHeaders
// __thiscall ECX = self, stack arg = target surface, RET 4. Static labels,
// player names, team names and (single player) objective captions. Font metrics
// byte: MOVSX of byte [ [fm+8] +0x21d ] = line height (menu.cpp idiom).
// Body from the reply; asm-checked against decomp/strat_all.asm 0x00519d40..
// 0x0051a05f THIS SESSION.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_RenderRowLabelsAndHeaders(
        CGameStatsScreen *self, void *pSurface)
{
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10); // 0x00519d49

    int32_t y = self->m_headerBaseY;                          // 0x00519d4f
    int32_t fontH = *(int8_t *)(*(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d); // 0x00519d5b..
    int32_t step2 = fontH * 2, step3 = fontH * 3;

    int32_t colIdx = 1;                                       // 0x00519d62 loop EDI=1
    for (int32_t i = 0; i < 4; i++) {
        PlayerStats *pPl = &self->m_pPlayerStats[i];
        if (pPl->m_bActive) {
            int32_t x = self->m_pColumnX[colIdx] + (self->m_colSpacing >> 1); // 0x00519dad MOV EDX,[EDI+0x20]; 0x00519db6 SAR EDX,0x1 (no CDQ bias)
            char nameBuf[80];
            const char *drawName;
            if (pPl->m_bCheated) {                            // 0x00519d84..
                CRT_sprintf(nameBuf, kStr_56f0f0, pPl->m_szPlayerName); // "* %s (cheater)" format
                drawName = nameBuf;
            } else {
                drawName = pPl->m_szPlayerName;
            }
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, drawName, pSurface, x, y, 1, 0); // 0x00519df3
            if ((int8_t)self->m_numActivePlayers > 1) {       // 0x00519df8 CMP byte [EDI+1],1; 0x00519dfc JLE (signed; field is uint8_t at +0x01)
                const char *teamName = CGameStatsScreen_GetTeamDispName(self, (char)pPl->m_teamId); // CALL 0x0051bb90
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, teamName, pSurface,
                                          x, y + step3 + step2, 1, 0);
            }
            colIdx++;                                         // 0x00519e46
        }
    }

    y += step3 + step2;                                       // 0x00519e4d
    CFontManager_DrawTextLine(g_pFontManager_5b7e50,
        self->m_numActivePlayers == 1 ? kStr_56f0e4 : kStrTipTeam_56ed74,
        pSurface, self->m_pColumnX[0], y, 0, 0);              // "Mission time" / "Players"

    y += step3 * 2;                                           // 0x00519e8b
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f0d0, pSurface,
                              self->m_pColumnX[0], y, 0, 0);  // "Resources gathered"
    y += step2;                                               // 0x00519eaa
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f0c8, pSurface,
                              self->m_pColumnX[0] + 20, y, 0, 0); // "Rock"
    y += fontH;                                               // 0x00519ecf
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f0c4, pSurface,
                              self->m_pColumnX[0] + 20, y, 0, 0); // "Ore"
    y += fontH;                                               // 0x00519ef4
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f0bc, pSurface,
                              self->m_pColumnX[0] + 20, y, 0, 0); // "Crystal"

    y += step3;                                               // 0x00519f15
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f0b0, pSurface,
                              self->m_pColumnX[0], y, 0, 0);  // "Own losses"
    y += fontH;                                               // 0x00519f37
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f0a4, pSurface,
                              self->m_pColumnX[0], y, 0, 0);  // "Units"

    y += step3;                                               // 0x00519f55
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f090, pSurface,
                              self->m_pColumnX[0], y, 0, 0);  // "Enemy kills"
    y += fontH;                                               // 0x00519f77
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStr_56f07c, pSurface,
                              self->m_pColumnX[0], y, 0, 0);  // "Units"

    // objective captions: count = DWORD [0x0056d674 + 24*(int16)[0x005bb400]]
    // (tacmap.cpp:2270 idiom), strings via the STextStringTable at [0x005ba2e8]
    // (+0x04 table, +0x38/0x3c/0x40 the three objective entries).
    int32_t objCount = *(const int32_t *)((uintptr_t)0x0056d674 +
                                          (size_t)((int32_t)g_wCurrentBiomeId * 24)); // 0x00519f84..
    // M143k #30: 1998 loads the string table INSIDE each gated branch - 0x00519fb2
    // `MOV ECX,dword ptr [0x005ba2e8]` + 0x00519fbe `MOV EDX,dword ptr [ECX + 0x4]` (after
    // 0x00519fa5 `CMP dword ptr [ECX*0x8 + 0x56d674],0x1` / 0x00519fad `JL 0x00519fd3`), the
    // same pair at 0x00519fec/0x00519ff8 (CMP ...,0x2 / JL) and 0x0051a026/0x0051a032
    // (CMP ...,0x3 / 0x0051a021 `JNZ 0x0051a047`). A NULL [0x005ba2e8] therefore faults only
    // on the row that is actually drawn; do not hoist the load above the gates.
    y += step3;
    if (objCount >= 1) {
        const char *strTable = *(const char **)((char *)g_pMenuTooltipStrings_5ba2e8 + 4);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x38),
                                  pSurface, self->m_pColumnX[0], y, 0, 0); // 0x00519fd0
    }
    y += fontH;
    if (objCount >= 2) {
        const char *strTable = *(const char **)((char *)g_pMenuTooltipStrings_5ba2e8 + 4);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x3c),
                                  pSurface, self->m_pColumnX[0], y, 0, 0); // 0x0051a00a
    }
    y += fontH;
    if (objCount == 3) {
        const char *strTable = *(const char **)((char *)g_pMenuTooltipStrings_5ba2e8 + 4);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x40),
                                  pSurface, self->m_pColumnX[0], y, 0, 0); // 0x0051a044
    }
}
RE_REPLACE_SIG(0x00519d40, CGameStatsScreen_RenderRowLabelsAndHeaders, "stats", "83ec685355");

// ===========================================================================
// 0x0051a060  CGameStatsScreen_RenderNumericStatColumns
// __thiscall ECX = self, stack arg = target surface, RET 4. Erases each animated
// cell from the backdrop copy (BltFast) and redraws the current display value.
// Body from the reply incl. the P108e/Gemini fixes (Floatstone y = baseY +
// step3*2 + step2, erase height fontH, y += step3 not bottom += step3, single
// player time reads m_pDisplayedStats[0]). asm-checked 0x0051a060..0x0051a39f
// THIS SESSION.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_RenderNumericStatColumns(
        CGameStatsScreen *self, void *pSurface)
{
    // A945c (asm this session): 0x0051a07b MOV ESI,[ESP+0x38] = the pSurface param;
    // all 8 erase cells are blitted with this=ESI (MOV EAX,[ESI] + PUSH ESI +
    // CALL [EAX+0x1c] at 0x0051a11d/136/13b, 183/187/18c, 1cf/1d3/1d8, 201/21a/21f,
    // 264/268/26d, 296/2af/2b4, 2f9/2fd/302, 32a/343/348; ESI only PUSHed at
    // 0x0051a065 and POPped at 0x0051a38d, never reloaded).
    IDirectDrawSurface2 *pDstSurface = (IDirectDrawSurface2 *)pSurface;
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10); // 0x0051a069
    int32_t fontH = *(int8_t *)(*(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d); // 0x0051a087
    int32_t step2 = fontH * 2, step3 = fontH * 3;

    int32_t colIdx = 1;
    for (int32_t i = 0; i < 4; i++) {
        PlayerStats *pPl = &self->m_pPlayerStats[i];          // 0x0051a0a9..b7
        if (pPl->m_bActive) {
            int32_t colX = self->m_pColumnX[colIdx];          // 0x0051a0bd
            int32_t baseY = self->m_headerBaseY + step3 + step2; // 0x0051a0c5..
            // 0051a0d2 MOV EBX,EDX / 0051a0de SAR EBX,0x1 / 0051a0e0 ADD EBX,ECX:
            // an ARITHMETIC shift (floor for a negative m_colSpacing); the old `/ 2`
            // truncated toward zero (M138h asmc finding at 0x0051a060).
            int32_t midX = colX + (self->m_colSpacing >> 1);  // 0x0051a0d5..e0
            int32_t rightX = colX + self->m_colSpacing;       // 0x0051a0e1
            if (rightX > (int32_t)g_nScreenWidth_5b75e0)      // 0x0051a0eb CMP (WORD movsx?)
                rightX = (int32_t)g_nScreenWidth_5b75e0;      // 0x0051a0f3 CMOVS

            int32_t fontChoice = (pPl->m_bIsVictorious != 0) ? 10 : 11; // 0x0051a0f7..
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t)fontChoice);

            RECT eraseRect;                                   // [ESP+0x2c..0x3c] block
            eraseRect.left = colX;
            eraseRect.right = rightX;

            // 0x0051a113..52: single player: the mission time cell (the original
            // reads [EDI+0x2c]+0x44 WITHOUT the player stride -> element 0).
            if (self->m_numActivePlayers == 1) {
                eraseRect.top = baseY;
                eraseRect.bottom = baseY + fontH;
                pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                    (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
                CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                    self->m_pDisplayedStats[0].m_nMissionTimeSeconds, pSurface,
                    midX, baseY, 0x41, 0);                    // 0x0051a144.. (0x41 = time format)
            }

            // 0x0051a157..a8: Rock/Floatstone row (y = baseY + step3*2 + step2,
            // 0051a161 LEA EBP,[EBP+ECX*2] + 0051a169 ADD EBP,EDX)
            int32_t y = baseY + step3 * 2 + step2;
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;                     // 0051a174 LEA EAX,[EDX+EBP] (EDX=fontH)
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nFloatstoneGathered, pSurface, midX, y, 1, 0);

            y += fontH;                                       // 0x0051a1ad..: Ore
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nOreGathered, pSurface, midX, y, 1, 0);

            y += fontH;                                       // 0x0051a1f9..: Crystal
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nCrystalGathered, pSurface, midX, y, 1, 0);

            y += step3;                                       // 0x0051a240..: Own units lost (0051a248 ADD EBP,EDX=step3)
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nOwnUnitsLost, pSurface, midX, y, 1, 0);

            y += fontH;                                       // 0x0051a28e..: Own forts lost
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nOwnFortsLost, pSurface, midX, y, 1, 0);

            y += step3;                                       // 0x0051a2d5..: Enemy units killed (0051a2dd ADD EBP,EDX=step3)
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nEnemyUnitsKilled, pSurface, midX, y, 1, 0);

            y += fontH;                                       // 0x0051a322..: Enemy forts killed
            eraseRect.top = y;
            eraseRect.bottom = y + fontH;
            pDstSurface->BltFast(eraseRect.left, eraseRect.top,
                (IDirectDrawSurface2 *)self->m_backdropSprite.surface, &eraseRect, DDBLTFAST_WAIT);
            CFontManager_DrawFormattedIntOrTime(g_pFontManager_5b7e50,
                self->m_pDisplayedStats[i].m_nEnemyFortsKilled, pSurface, midX, y, 1, 0);

            colIdx++;                                         // 0x0051a369..70
        }
    }
}
RE_REPLACE_SIG(0x0051a060, CGameStatsScreen_RenderNumericStatColumns, "stats", "83ec245355");

// ===========================================================================
// 0x0051a3a0  CGameStatsScreen_ComputeTallyStepIncrements
// __thiscall ECX = self, plain RET. step = value / 140 (IDIV, truncates toward
// zero), floor 1; the total score keeps its sign (floor +1 / ceil -1). Offset
// order per the asm: +0x00..+0x1c, +0x48, +0x28..+0x30, +0x50, +0x44.
// Self-tested (RE_SELFTEST in src/selftest/st_stats.cpp).
// ===========================================================================
static inline void ComputeSingleStatStep(int32_t srcVal, int32_t &dstVal, uint8_t &hasNonZero)
{
    int32_t step = srcVal / 140;
    if (step < 1) {
        dstVal = 1;
    } else {
        dstVal = step;
        hasNonZero = 1;
    }
}

void __attribute__((thiscall)) CGameStatsScreen_ComputeTallyStepIncrements(CGameStatsScreen *self)
{
    self->m_hasNonZeroTallyStep = 0;                          // 0x0051a3a3
    self->m_tallyStepCount = 0;                               // 0x0051a3a7

    for (int32_t i = 0; i < 4; i++) {                         // 0x0051a3ae ESI<0x2d0 step 0xb4
        const PlayerStats *src = &self->m_pPlayerStats[i];
        PlayerStats *dst = &self->m_pStepIncrements[i];

        ComputeSingleStatStep(src->m_nEnemyUnitsKilled,    dst->m_nEnemyUnitsKilled,    self->m_hasNonZeroTallyStep); // 0x0051a3b5 +0x00
        ComputeSingleStatStep(src->m_nEnemyUnitValueKilled, dst->m_nEnemyUnitValueKilled, self->m_hasNonZeroTallyStep); // 0x0051a3e8 +0x04
        ComputeSingleStatStep(src->m_nEnemyFortsKilled,    dst->m_nEnemyFortsKilled,    self->m_hasNonZeroTallyStep); // 0x0051a41f +0x08
        ComputeSingleStatStep(src->m_nEnemyFortValueKilled, dst->m_nEnemyFortValueKilled, self->m_hasNonZeroTallyStep); // 0x0051a456 +0x0c
        ComputeSingleStatStep(src->m_nOwnUnitsLost,        dst->m_nOwnUnitsLost,        self->m_hasNonZeroTallyStep); // 0x0051a48d +0x10
        ComputeSingleStatStep(src->m_nOwnUnitValueLost,    dst->m_nOwnUnitValueLost,    self->m_hasNonZeroTallyStep); // 0x0051a4c4 +0x14
        ComputeSingleStatStep(src->m_nOwnFortsLost,        dst->m_nOwnFortsLost,        self->m_hasNonZeroTallyStep); // 0x0051a4fb +0x18
        ComputeSingleStatStep(src->m_nOwnFortValueLost,    dst->m_nOwnFortValueLost,    self->m_hasNonZeroTallyStep); // 0x0051a532 +0x1c
        ComputeSingleStatStep(src->m_nAccuracy,            dst->m_nAccuracy,            self->m_hasNonZeroTallyStep); // 0x0051a569 +0x48
        ComputeSingleStatStep(src->m_nFloatstoneGathered,  dst->m_nFloatstoneGathered,  self->m_hasNonZeroTallyStep); // 0x0051a5a0 +0x28
        ComputeSingleStatStep(src->m_nOreGathered,         dst->m_nOreGathered,         self->m_hasNonZeroTallyStep); // 0x0051a5d7 +0x2c
        ComputeSingleStatStep(src->m_nCrystalGathered,     dst->m_nCrystalGathered,     self->m_hasNonZeroTallyStep); // 0x0051a60e +0x30

        // +0x50 total score (0x0051a645..8b): reply/P108f form kept verbatim; the
        // differential self-test is the arbiter (if wrong: read 0x0051a645..8b).
        int32_t scoreStep = src->m_nTotalScore / 140;
        dst->m_nTotalScore = scoreStep;
        if (scoreStep < 1 && scoreStep > 0) {
            dst->m_nTotalScore = 1;
        } else if (scoreStep > -1 && scoreStep < 0) {
            dst->m_nTotalScore = -1;
        } else {
            self->m_hasNonZeroTallyStep = 1;
        }

        ComputeSingleStatStep(src->m_nMissionTimeSeconds,  dst->m_nMissionTimeSeconds,  self->m_hasNonZeroTallyStep); // 0x0051a691 +0x44
    }
}
RE_REPLACE_SIG(0x0051a3a0, CGameStatsScreen_ComputeTallyStepIncrements, "stats", "535657c641");

// ===========================================================================
// 0x0051a6e0  CGameStatsScreen_AdvanceTallyCounters
// __thiscall ECX = self, plain RET. Rolls the display values toward the targets
// (14 stat fields per player, order +0x00..+0x1c,+0x48,+0x28..+0x30,+0x50,+0x44),
// clamps, plays UI cue 6 per step and 7 at completion. Self-tested.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_AdvanceTallyCounters(CGameStatsScreen *self)
{
    if (self->m_tallyStepCount >= 140)                        // 0x0051a6e4..ec
        return;

    SoundPlayChannel(g_SoundMgr_5b78c8, 6);                    // 0x0051a6f2..

    static const int32_t s_statOffsets[14] = {
        0x00, 0x04, 0x08, 0x0c, 0x10, 0x14, 0x18, 0x1c, 0x48, 0x28, 0x2c, 0x30, 0x50, 0x44
    };

    for (int32_t i = 0; i < 4; i++) {                         // 0x0051a700..986
        uint8_t *dispBytes = (uint8_t *)&self->m_pDisplayedStats[i];
        const uint8_t *incBytes = (const uint8_t *)&self->m_pStepIncrements[i];
        const uint8_t *targetBytes = (const uint8_t *)&self->m_pPlayerStats[i];
        for (int32_t j = 0; j < 14; j++) {
            int32_t off = s_statOffsets[j];
            int32_t *dispVal = (int32_t *)(dispBytes + off);
            *dispVal += *(const int32_t *)(incBytes + off);
            int32_t targetVal = *(const int32_t *)(targetBytes + off);
            if (*dispVal > targetVal)
                *dispVal = targetVal;
        }
    }

    self->m_tallyStepCount++;                                 // 0x0051a98c..92
    if (!self->m_hasNonZeroTallyStep)                         // 0x0051a994..9a
        self->m_tallyStepCount = 140;

    // 0x0051a99d..b2: MOVSX byte [ESI+2] - a negative local index reads before the
    // array; kept faithfully.
    int32_t localPlayerIdx = (int8_t)self->m_localPlayerIndex;
    if (self->m_pPlayerStats[localPlayerIdx].m_nTotalScore == 0)
        self->m_tallyStepCount = 140;

    if (self->m_tallyStepCount == 140) {                      // 0x0051a9b5..aa9a: snap to targets + cue 7
        for (int32_t i = 0; i < 4; i++) {
            uint8_t *dispBytes = (uint8_t *)&self->m_pDisplayedStats[i];
            const uint8_t *targetBytes = (const uint8_t *)&self->m_pPlayerStats[i];
            for (int32_t j = 0; j < 14; j++) {
                int32_t off = s_statOffsets[j];
                *(int32_t *)(dispBytes + off) = *(const int32_t *)(targetBytes + off);
            }
        }
        SoundPlayChannel(g_SoundMgr_5b78c8, 7);
    }

    self->m_animTick1c = 0;                                   // 0x0051aa9f
}
RE_REPLACE_SIG(0x0051a6e0, CGameStatsScreen_AdvanceTallyCounters, "stats", "568bf157bf");

// ===========================================================================
// 0x0051aab0  CGameStatsScreen_RenderTitleAndObjectiveStatuses
// __thiscall ECX = self, stack arg = target surface, RET 4. Victory/defeat
// title (font 0/1, string table entry 0/1) then, for every ACTIVE player,
// one green (font 10) or red (font 11) objective-status line per objective at
// columnX[1..4] + colSpacing/2, starting at headerBaseY + 26 * fontH.
// asm read IN FULL session 286 (0x0051aab0..0x0051ad2a): y chain 0x0051ab87
// ..0x0051aba0 (3f + 2f + 2*3f + 2f, *2 + baseY = baseY + 26f); column index
// [ESP+0x14] starts 4, +4 per active player only (0x0051ab41/0x0051acfa);
// gates CMP 1 / CMP 2 / CMP 3-JNZ (>=1, >=2, ==3); y += fontH unconditional
// between objectives (0x0051ac17/0x0051ac8e). NOT self-testable: font
// manager, string table and a DirectDraw surface.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_RenderTitleAndObjectiveStatuses(
    CGameStatsScreen *self, void *pSurface)
{
    char *strTable = *(char **)((char *)g_pMenuTooltipStrings_5ba2e8 + 4);       // 0x0051aaf0

    // local player's victory flag (MOVSX byte +0x02, stats +0x40) picks title + font
    // A945d: 0x0051aab5 MOV EBP,ECX; 0x0051aab9 MOVSX EAX,byte [EBP+0x2] then
    // 0x0051aac0/c3 LEA *5,*9 (=> *0xb4/4 stride) - the index is SIGN-extended;
    // a uint8_t field zero-extends (MOVZX) and indexes far OOB when negative.
    if (self->m_pPlayerStats[(int8_t)self->m_localPlayerIndex].m_bIsVictorious) { // 0x0051aab9..0x0051aacc
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);         // 0x0051aad6
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x00),
                                  pSurface, self->m_titleX, self->m_titleY, 0, 0); // 0x0051ab24
    } else {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 1);         // 0x0051ab02
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x04),
                                  pSurface, self->m_titleX, self->m_titleY, 0, 0); // 0x0051ab24
    }

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10);            // 0x0051ab37
    int32_t fontH = (int32_t)(int8_t)*(char *)(                           // MOVSX (0x0051ab49..4c)
        *(char **)((char *)g_pFontManager_5b7e50 + 8) + 0x21d);           // dialogs.cpp:1268 idiom

    int colIdx = 1;                       // byte index 4, +4 per ACTIVE player (0x0051ab41, 0x0051acfa)
    for (int i = 0; i < 4; ++i) {         // EDX 0..0x2d0 step 0xb4 (0x0051ad0d..0x0051ad1d)
        PlayerStats *pPl = &self->m_pPlayerStats[i];
        if (pPl->m_bActive) {                                             // +0x5a (0x0051ab70)
            int x = self->m_pColumnX[colIdx] + (self->m_colSpacing >> 1); // 0x0051ab7d..0x0051ab8b (SAR)
            int y = self->m_headerBaseY + fontH * 26;                     // 0x0051ab87..0x0051aba0

            // objective count table [0x0056d674 + 24*(int16)[0x005bb400]] (RenderRowLabelsAndHeaders idiom)
            int32_t objCount = *(const int32_t *)((uintptr_t)0x0056d674 +
                                                  (size_t)((int32_t)g_wCurrentBiomeId * 24)); // 0x0051aba3..0x0051abad
            if (objCount >= 1) {                                          // CMP 1 / JL 0x0051abb5
                if (pPl->m_nObjective1Status != 0) {                      // +0x34 (0x0051abb7)
                    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10); // 0x0051abc6
                    CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x48),
                                              pSurface, x, y, 1, 0);      // 0x0051ac00
                } else {
                    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 11); // 0x0051abe8
                    CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x4c),
                                              pSurface, x, y, 1, 0);      // 0x0051ac00
                }
            }
            y += fontH;                                                   // 0x0051ac17 (unconditional)
            if (objCount >= 2) {                                          // CMP 2 / JL 0x0051ac24
                if (pPl->m_nObjective2Status != 0) {                      // +0x38 (0x0051ac2d)
                    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10); // 0x0051ac3d
                    CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x48),
                                              pSurface, x, y, 1, 0);      // 0x0051ac77
                } else {
                    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 11); // 0x0051ac5f
                    CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x4c),
                                              pSurface, x, y, 1, 0);      // 0x0051ac77
                }
            }
            y += fontH;                                                   // 0x0051ac8e
            if (objCount == 3) {                                          // CMP 3 / JNZ 0x0051ac9b
                if (pPl->m_nObjective3Status != 0) {                      // +0x3c (0x0051aca4)
                    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10); // 0x0051acb4
                    CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x48),
                                              pSurface, x, y, 1, 0);      // 0x0051acee
                } else {
                    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 11); // 0x0051acd6
                    CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(const char **)(strTable + 0x4c),
                                              pSurface, x, y, 1, 0);      // 0x0051acee
                }
            }
            colIdx++;                                                     // 0x0051acfa (not on the inactive skip)
        }
    }
}
RE_REPLACE_SIG(0x0051aab0, CGameStatsScreen_RenderTitleAndObjectiveStatuses, "stats", "83ec105355");

// x87.h + excess-precision pragma for the one 80-bit body below (M127i-10); this TU
// has no other floating-point bodies (grep double|float: 0x00501750 float ARG only).
// Pattern as scenevis.cpp:667-668 (mid-file, affects only bodies below it).
#include "x87.h"
#pragma GCC optimize("excess-precision=standard")

// ===========================================================================
// 0x0051ad30  CGameStatsScreen_CalculateAccuracyAndTotalScores
// __thiscall ECX = self, RET 0. Per player 0..3 (active or not): accuracy %,
// accuracy/time/objective bonuses and penalties, the FPU score total into
// +0x50, and the running best into m_mvpPlayerIndex (+0x04). Objective count
// table as in RenderRowLabelsAndHeaders. Self-tested (st_stats.cpp): the
// differential arbitrates the P108h shape - (diff/1000)*2 timeBonus
// (orig fixed-point reciprocal) and the g_Double_53dbd8/e0/e8 term order.
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_CalculateAccuracyAndTotalScores(CGameStatsScreen *self)
{
    int32_t maxScore = 0;

    for (int i = 0; i < 4; ++i) {
        PlayerStats *pPl = &self->m_pPlayerStats[i];

        if (pPl->m_nShotsFired == 0)                                      // accuracy %
            pPl->m_nAccuracy = 0;
        else
            pPl->m_nAccuracy = (pPl->m_nShotsHit * 100) / pPl->m_nShotsFired;

        int32_t accBonus = 0;                                             // bonus for good aim
        if (pPl->m_nAccuracy > 50)
            accBonus = pPl->m_nAccuracy * 10;

        int32_t timeBonus = 0;                                            // faster than target
        if (pPl->m_nMissionTimeSeconds < pPl->m_nTargetMissionTime) {
            int32_t diff = pPl->m_nTargetMissionTime - pPl->m_nMissionTimeSeconds;
            timeBonus = (diff / 1000) * 2;                                // fixed-point x1/1000 x2
        }

        int32_t objCount = *(const int32_t *)((uintptr_t)0x0056d674 +     // objective gates
                                              (size_t)((int32_t)g_wCurrentBiomeId * 24));
        int32_t objBonus = 0, objPenalty = 0;
        if (objCount >= 1) {
            if (pPl->m_nObjective1Status > 0) objBonus += pPl->m_nObjective1Status;
            else                              objPenalty += pPl->m_nObjective1Status;
        }
        if (objCount >= 2) {
            if (pPl->m_nObjective2Status > 0) objBonus += pPl->m_nObjective2Status;
            else                              objPenalty += pPl->m_nObjective2Status;
        }
        if (objCount == 3) {
            if (pPl->m_nObjective3Status > 0) objBonus += pPl->m_nObjective3Status;
            else                              objPenalty += pPl->m_nObjective3Status;
        }

        // 0x0051ae13..0x0051ae8d: FPU score accumulation. The whole chain runs
        // 80-bit: exact integer FILD/FIADD, only the three FMUL qword .rdata
        // doubles round (0x0051ae34 [0x0053dbd8], 0x0051ae5a [0x0053dbe0],
        // 0x0051ae81 [0x0053dbe8]). 0x0051ae8f CALL 0x005283d0 (__ftol: FISTP
        // qword, truncate toward zero, low dword in EAX), store [ESI+0x50] at
        // 0x0051ae96. Out of int32 range the value WRAPS (mod 2^32); a bare
        // (int32_t) cast compiles to cvttsd2si and SATURATES to 0x80000000 -
        // that was the M127i-10 diff_emulate mismatch (mem 46/200, repro
        // seed 1436776127: orig 888404ec new 80000000).
        ld resources = (ld)(pPl->m_nFloatstoneGathered +
                            pPl->m_nCrystalGathered * 9 + pPl->m_nOreGathered * 4);
        resources *= (ld)g_Double_53dbd8;                 // 0x0051ae34 FMUL qword

        ld score = resources + (ld)(pPl->m_nEnemyFortValueKilled * 100);
        score += (ld)pPl->m_nEnemyUnitValueKilled * (ld)g_Double_53dbe0;  // 0x0051ae54-5a FILD+FMUL, FADDP 0x0051ae66
        score += (ld)timeBonus;                           // FIADD [ESP+0x18] 0x0051ae68
        score += (ld)objBonus;                            // FIADD [ESP+0x10] 0x0051ae6c
        score += (ld)accBonus;                            // FIADD [ESP+0x1c] 0x0051ae70
        score -= (ld)(objPenalty * 2);                    // FILD 0x0051ae74, FSUBP 0x0051ae7c
        score -= (ld)pPl->m_nOwnUnitValueLost * (ld)g_Double_53dbe8;      // 0x0051ae7e-81, FSUBP 0x0051ae87
        score -= (ld)(pPl->m_nOwnFortValueLost * 300);    // FILD 0x0051ae89, FSUBP 0x0051ae8d

        pPl->m_nTotalScore = x87_ftol(score);             // 0x0051ae8f CALL __ftol, EAX -> [ESI+0x50]
        if (pPl->m_nTotalScore > maxScore) {              // 0x0051ae94 CMP EAX,EDI / JLE
            maxScore = pPl->m_nTotalScore;
            self->m_mvpPlayerIndex = (uint8_t)i;          // 0x0051aea1 MOV [EBX+0x4],AL
        }
    }
}
RE_REPLACE_SIG(0x0051ad30, CGameStatsScreen_CalculateAccuracyAndTotalScores, "stats", "83ec185355");

// ===========================================================================
// 0x0051aed0  CGameStatsScreen_InitCampaignSavegameFortPaths
// __thiscall ECX = self, plain RET (c3 at 0x0051af6b/afde/aff4? no: af6b, afde,
// b03c; guard exit jumps to b03d). Guard 0x0051aed0..eeb: g_DWord_544ea8 != 0
// (CMP EAX,ECX=0; JZ) and g_nGameType_5b9a1c == 1 (CMP dword [5b9a1c],1; JNZ);
// otherwise (0x0051b03d..57, loop EAX += 0xb4 until CMP 0x2d0) nulls
// m_szSaveFort1[0] (+0x71 = EAX-0x43) and m_szSaveFort2[0] (+0x91 = EAX-0x23)
// for players 0..3. In campaign, only the LOCAL player (MOVSX byte [self+2],
// 0x0051aefd) gets the two paths, as strcpy of the three char* slots at
// 0x0056d660/64/68: biome WORD == 1 (0x0051aef7 CMP AX,1) -> [56d660],[56d664];
// low bit set (0x0051af6c TEST AL,1) -> [56d668],[56d664]; even ->
// [56d664],[56d668]. The bodies are MOV EDI,[slot]; REPNE SCASB; NOT; REP
// MOVSD+MOVSB (0x0051af04..af66 etc.) = strlen+1 byte copy = strcpy.
// (P108i body + session-287 asm read 0x0051aed0..0x0051b05c.)
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_InitCampaignSavegameFortPaths(CGameStatsScreen *self)
{
    if (g_DWord_544ea8 == 0 || g_nGameType_5b9a1c != 1) {       // 0x0051aedb JZ / 0x0051aeeb JNZ
        for (int32_t i = 0; i < 4; i++) {                       // 0x0051b03f..57 stride 0xb4, CMP 0x2d0
            self->m_pPlayerStats[i].m_szSaveFort1[0] = '\0';    // [ESI+EAX-0x43]
            self->m_pPlayerStats[i].m_szSaveFort2[0] = '\0';    // [ESI+EAX-0x23]
        }
        return;
    }

    // 0x0051aefd MOVSX byte [EDX+2]: a negative local index reads before the
    // array (same idiom as stats.cpp:787); kept faithfully.
    PlayerStats *pLocal = &self->m_pPlayerStats[(int8_t)self->m_localPlayerIndex];
    const char **ppsz = kCampaignFortPathSlots_56d660;
    if (g_wCurrentBiomeId == 1) {                               // 0x0051aef7 CMP AX,0x1
        strcpy(pLocal->m_szSaveFort1, ppsz[0]);                 // 0x0051af04 [0x0056d660]
        strcpy(pLocal->m_szSaveFort2, ppsz[1]);                 // 0x0051af38 [0x0056d664]
    } else if (g_wCurrentBiomeId & 1) {                         // 0x0051af6c TEST AL,1; JZ even
        strcpy(pLocal->m_szSaveFort1, ppsz[2]);                 // 0x0051af81 [0x0056d668]
        strcpy(pLocal->m_szSaveFort2, ppsz[1]);                 // 0x0051afab [0x0056d664]
    } else {
        strcpy(pLocal->m_szSaveFort1, ppsz[1]);                 // 0x0051afdf [0x0056d664]
        strcpy(pLocal->m_szSaveFort2, ppsz[2]);                 // 0x0051b009 [0x0056d668]
    }
}
RE_REPLACE_SIG(0x0051aed0, CGameStatsScreen_InitCampaignSavegameFortPaths, "stats", "a1a84e5400");

// ---------------------------------------------------------------------------
// 0x0040d970 (wire op g_abyWireOpcodeTable_573d3c[0x3c]) / 0x0040d9d0 ([0x3d]): broadcast one
// player's stat to the peers. Convention (disassembled THIS session):
//   ECX  = dispatcher object (the [[0x00574644]] load the caller passes,
//          0x0040d978/0x0040d9d8 MOV ESI,ECX -> this for CNetTransport_SendPacketByPeerMask)
//   EDX  = player index, stored into payload byte 0 (0x0040d989 / 0x0040da09
//          MOV byte [ESP+4],DL; payload 6 bytes {player, field, value})
//   stack: field (0..0x30 PlayerStats offset), value; RET 0x8 at 0x0040d9c5 /
//          0x0040da25, and the callers at 0x0051b08c/0x0051b1c4 have no ADD
//          ESP after the CALL.
// EDX is a register argument no prototype can express -> naked stubs
// (savegame.cpp:106 idiom). Gate g_bNetOpcodeTableInit_573d38 + init via 0x00407520 live in
// the callee (mpsetup.cpp I55 opcode-table pattern).
// ---------------------------------------------------------------------------
__attribute__((naked)) static void NetSend_BroadcastOpcode_3C(
    void *self, int32_t player, int32_t field, int32_t value)
{
    (void)self; (void)player; (void)field; (void)value;
#ifdef STRAT_STANDALONE
    // M127i-1: the M128-fix-4 operand form CANNOT work in a naked function: GCC
    // loaded the "r" target into EDX right before the body, and the
    // "movl 8(%esp), %edx" line overwrote it, so "movl %0, %eax; call *%eax"
    // called the player index (crash on every call). Load the generated pointer
    // variable by its symbol instead: nm build/strat_re.exe shows
    // "R _strat_re_callee_0x0040d970" (defined by the net_sync.cpp hook).
    // No operands -> basic asm, single % like the proxy body below.
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // dispatcher object
        "movl 8(%esp), %edx\n\t"      // player (register arg at 0x0040d989)
        "pushl 16(%esp)\n\t"          // value  (caller: PUSH EAX at 0x0051b1c1)
        "pushl 16(%esp)\n\t"          // field  (PUSH imm at 0x0051b1c2)
        "movl _strat_re_callee_0x0040d970, %eax\n\t"
        "call *%eax\n\t"              // RET 8 pops both (0x0040d9c5)
        "ret\n\t");
#else
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // self
        "movl 8(%esp), %edx\n\t"      // player (register arg at 0x0040d989)
        "pushl 16(%esp)\n\t"          // value  (caller: PUSH EAX at 0x0051b1c1)
        "pushl 16(%esp)\n\t"          // field  (PUSH imm at 0x0051b1c2)
        "movl $0x0040d970, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // RET 8 pops both (0x0040d9c5)
        "ret\n\t");
#endif
}

__attribute__((naked)) static void NetSend_BroadcastOpcode_3D(
    void *self, int32_t player, int32_t field, int32_t value)
{
    (void)self; (void)player; (void)field; (void)value;
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function (GCC loaded the target into EDX
    // and the body overwrote it -> the call went to the player index). Load the
    // generated pointer by symbol: nm "R _strat_re_callee_0x0040d9d0".
    // Basic asm (no operands), single %.
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"
        "movl 8(%esp), %edx\n\t"
        "pushl 16(%esp)\n\t"          // PUSH ECX(delta) at 0x0051b087
        "pushl 16(%esp)\n\t"          // PUSH 0x20..0x30 at 0x0051b08a
        "movl _strat_re_callee_0x0040d9d0, %eax\n\t"
        "call *%eax\n\t"              // RET 8 pops both (0x0040da25)
        "ret\n\t");
#else
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"
        "movl 8(%esp), %edx\n\t"
        "pushl 16(%esp)\n\t"          // PUSH ECX(delta) at 0x0051b087
        "pushl 16(%esp)\n\t"          // PUSH 0x20..0x30 at 0x0051b08a
        "movl $0x0040d9d0, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // RET 8 pops both (0x0040da25)
        "ret\n\t");
#endif
}

// 0x0040dae0 (wire op g_abyWireOpcodeTable_573d3c[0x3e]): broadcast one TEAM's stat (used by
// 0x0051b420/4a0/520 and 0x0051b600..0x0051b680). Body read IN FULL at
// decomp/strat_all.asm 16726..16744 THIS session: same register-arg trick as
// 3C/3D - ECX = dispatcher object (the [[0x00574644]] the caller passes),
// EDX = team index stored at payload byte 0 (0x0040daf9 MOV byte [ESP+4],DL),
// stack: field (TeamStats offset, 0x0040dae3 MOV AL,[ESP+0xc] -> payload byte
// 1) then value (0x0040daf3 MOV ECX,[ESP+0x14] -> payload +2 dword); payload
// 6 bytes {team, field, value} behind the g_bNetOpcodeTableInit_573d38 gate (init CALL
// 0x00407520 at 0x0040db03), sent via CNetTransport_SendPacketByPeerMask; ADD ESP,8 + RET 0x8 at
// 0x0040db32..35 and no caller ADD ESP at 0x0051b629/0x0051b487.
__attribute__((naked)) static void NetSend_BroadcastOpcode_3E(
    void *self, int32_t team, int32_t field, int32_t value)
{
    (void)self; (void)team; (void)field; (void)value;
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function (GCC loaded the target into EDX
    // and the body overwrote it -> the call went to the team index). Load the
    // generated pointer by symbol: nm "R _strat_re_callee_0x0040dae0".
    // Basic asm (no operands), single %.
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // dispatcher object
        "movl 8(%esp), %edx\n\t"      // team (register arg at 0x0040daf9)
        "pushl 16(%esp)\n\t"          // value  (PUSH EAX at 0x0051b626/0051b480)
        "pushl 16(%esp)\n\t"          // field  (PUSH imm at 0x0051b627/0051b481)
        "movl _strat_re_callee_0x0040dae0, %eax\n\t"
        "call *%eax\n\t"              // RET 8 pops both (0x0040db35)
        "ret\n\t");
#else
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // self
        "movl 8(%esp), %edx\n\t"      // team (register arg at 0x0040daf9)
        "pushl 16(%esp)\n\t"          // value  (PUSH EAX at 0x0051b626/0051b480)
        "pushl 16(%esp)\n\t"          // field  (PUSH imm at 0x0051b627/0051b481)
        "movl $0x0040dae0, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // RET 8 pops both (0x0040db35)
        "ret\n\t");
#endif
}

// 0x0040db40 (wire op g_abyWireOpcodeTable_573d3c[0x3f]): broadcast one TEAM's stat, used by
// RecordFortDestruction/RecordUnitDestruction/RecordFortValueDamage. Body read
// IN FULL at decomp/strat_all.asm 16758..16795 THIS session: same register-arg
// ABI as 3C/3D/3E - ECX = dispatcher object (0x0040db48 MOV ESI,ECX, 0x0040db8a
// MOV ECX,ESI before CALL 0x00414650), EDX = team index -> payload byte 0
// (0x0040db59 MOV byte [ESP+4],DL), field -> payload byte 1 (0x0040db43 MOV AL,byte [ESP+0xc], slot E+0x4,
// arg1 after SUB ESP,8), value -> payload +2 (0x0040db53 MOV ECX,[ESP+0x14],
// 0x0040db5d), gate g_bNetOpcodeTableInit_573d38 + init CALL 0x00407520 (0x0040db4e/57/61/63),
// wire opcode byte [EAX+0x3f] with EAX=[0x00573d3c] at 0x0040db73/7e, payload
// len 0x6 (PUSH 6 at 0x0040db81), ADD ESP,8 + RET 0x8 at 0x0040db92..95.
__attribute__((naked)) static void NetSend_BroadcastOpcode_3F(
    void *self, int32_t team, int32_t field, int32_t value)
{
    (void)self; (void)team; (void)field; (void)value;
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function (GCC loaded the target into EDX
    // and the body overwrote it -> the call went to the team index). Load the
    // generated pointer by symbol: nm "R _strat_re_callee_0x0040db40".
    // Basic asm (no operands), single %.
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // dispatcher object
        "movl 8(%esp), %edx\n\t"      // team (register arg at 0x0040db59)
        "pushl 16(%esp)\n\t"          // value
        "pushl 16(%esp)\n\t"          // field
        "movl _strat_re_callee_0x0040db40, %eax\n\t"
        "call *%eax\n\t"              // RET 8 pops both (0x0040db95)
        "ret\n\t");
#else
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // self
        "movl 8(%esp), %edx\n\t"      // team (register arg at 0x0040db59)
        "pushl 16(%esp)\n\t"          // value
        "pushl 16(%esp)\n\t"          // field
        "movl $0x0040db40, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // RET 8 pops both (0x0040db95)
        "ret\n\t");
#endif
}

// ===========================================================================
// 0x0051b060..0x0051b160 five adders, 0x0051b1a0..0x0051b2f0 eight setters (+0x00..+0x1c).
// All __thiscall ECX = self + (int32_t player, int32_t delta/value) stack args,
// RET 0x8 (0x0051b092 / 0x0051b1ca). Entry shape verified at EVERY VA in
// decomp/strat_all.asm 365759..365984 (session 287): 8b542404 MOV EDX,[ESP+4]
// (player; it stays in EDX to the CALL, which is why the stubs set it),
// 8b4928 MOV ECX,[ECX+0x28], then LEA 5/9/*4 = 0xb4 stride. Adders (+0x20..+0x30):
// field += delta (0x0051b06e..7c), gate 0x0051b07e MOV EAX,[0x00574644];
// TEST; JZ, then CALL 0x0040d9d0 with ECX=[EAX] (0x0051b088). Setters
// (+0x00..+0x18): field = value (0x0051b1b2), gate 0x0051b1b5 MOV ECX,
// [0x00574644]; TEST; JZ, then CALL 0x0040d970 with ECX=[ECX] (0x0051b1bf).
// Broadcast field = PlayerStats offset (PUSH 0x20/0x24 at 0x0051b08a/0x0051b0ca,
// PUSH 0x0 at 0x0051b1c2; the sibling immediates follow the same pattern).
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_AddShotsFired(
    CGameStatsScreen *self, int32_t player, int32_t delta)
{
    self->m_pPlayerStats[player].m_nShotsFired += delta;                    // 0x0051b06e..7c +0x20
    if (g_NetSession_574644 != NULL)                                        // 0x0051b07e..85
        NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, player, 0x20, delta); // 0x0051b088..8c
}
RE_REPLACE_SIG(0x0051b060, CGameStatsScreen_AddShotsFired, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_AddShotsHit(
    CGameStatsScreen *self, int32_t player, int32_t delta)
{
    self->m_pPlayerStats[player].m_nShotsHit += delta;                      // 0x0051b0ae..bc +0x24
    if (g_NetSession_574644 != NULL)                                        // 0x0051b0be..c5
        NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, player, 0x24, delta); // 0x0051b0c8..cc
}
RE_REPLACE_SIG(0x0051b0a0, CGameStatsScreen_AddShotsHit, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_AddFloatstoneGathered(
    CGameStatsScreen *self, int32_t player, int32_t delta)
{
    self->m_pPlayerStats[player].m_nFloatstoneGathered += delta;            // +0x28
    if (g_NetSession_574644 != NULL)                                        // 0x0051b0fe..05
        NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, player, 0x28, delta); // 0x0051b108
}
RE_REPLACE_SIG(0x0051b0e0, CGameStatsScreen_AddFloatstoneGathered, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_AddOreGathered(
    CGameStatsScreen *self, int32_t player, int32_t delta)
{
    self->m_pPlayerStats[player].m_nOreGathered += delta;                   // +0x2c
    if (g_NetSession_574644 != NULL)                                        // 0x0051b13e..45
        NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, player, 0x2c, delta); // 0x0051b148
}
RE_REPLACE_SIG(0x0051b120, CGameStatsScreen_AddOreGathered, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_AddCrystalGathered(
    CGameStatsScreen *self, int32_t player, int32_t delta)
{
    self->m_pPlayerStats[player].m_nCrystalGathered += delta;               // +0x30
    if (g_NetSession_574644 != NULL)                                        // 0x0051b17e..85
        NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, player, 0x30, delta); // 0x0051b188
}
RE_REPLACE_SIG(0x0051b160, CGameStatsScreen_AddCrystalGathered, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetEnemyUnitsKilled(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nEnemyUnitsKilled = value;               // 0x0051b1b2 +0x00
    if (g_NetSession_574644 != NULL)                                        // 0x0051b1b5..bd
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x00, value); // 0x0051b1bf..c4
}
RE_REPLACE_SIG(0x0051b1a0, CGameStatsScreen_SetEnemyUnitsKilled, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetEnemyUnitValueKilled(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nEnemyUnitValueKilled = value;           // +0x04
    if (g_NetSession_574644 != NULL)                                        // 0x0051b1e6..ee
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x04, value); // 0x0051b1f0
}
RE_REPLACE_SIG(0x0051b1d0, CGameStatsScreen_SetEnemyUnitValueKilled, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetEnemyFortsKilled(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nEnemyFortsKilled = value;               // +0x08
    if (g_NetSession_574644 != NULL)                                        // 0x0051b216..1e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x08, value); // 0x0051b220
}
RE_REPLACE_SIG(0x0051b200, CGameStatsScreen_SetEnemyFortsKilled, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetEnemyFortValueKilled(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nEnemyFortValueKilled = value;           // +0x0c
    if (g_NetSession_574644 != NULL)                                        // 0x0051b246..4e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x0c, value); // 0x0051b250
}
RE_REPLACE_SIG(0x0051b230, CGameStatsScreen_SetEnemyFortValueKilled, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetOwnUnitsLost(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nOwnUnitsLost = value;                   // +0x10
    if (g_NetSession_574644 != NULL)                                        // 0x0051b276..7e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x10, value); // 0x0051b280
}
RE_REPLACE_SIG(0x0051b260, CGameStatsScreen_SetOwnUnitsLost, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetOwnUnitValueLost(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nOwnUnitValueLost = value;               // +0x14
    if (g_NetSession_574644 != NULL)                                        // 0x0051b2a6..ae
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x14, value); // 0x0051b2b0
}
RE_REPLACE_SIG(0x0051b290, CGameStatsScreen_SetOwnUnitValueLost, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetOwnFortsLost(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nOwnFortsLost = value;                   // +0x18
    if (g_NetSession_574644 != NULL)                                        // 0x0051b2d6..de
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x18, value); // 0x0051b2e0
}
RE_REPLACE_SIG(0x0051b2c0, CGameStatsScreen_SetOwnFortsLost, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetOwnFortValueLost(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nOwnFortValueLost = value;               // 0x0051b302 +0x1c
    if (g_NetSession_574644 != NULL)                                        // 0x0051b306..0e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x1c, value); // 0x0051b310..15
}
RE_REPLACE_SIG(0x0051b2f0, CGameStatsScreen_SetOwnFortValueLost, "stats", "8b5424048b");

// ===========================================================================
// I57 chunk 1 (P109a, session 292): thirteen more setters, all __thiscall
// ECX=self + (int32_t index, int32_t value) stack args, RET 0x8 (0x0051b34b
// etc.). Player setters 0x0051b320/350/380/3b0 (+0x20..+0x2c) and
// 0x0051b5a0/5d0 (+0x40 victorious / +0x44 mission time) match the
// session-287 siblings exactly; bodies read IN FULL at decomp/strat_all.asm
// 366021..366105 + 366256..366295 THIS session: entry MOV EDX,[ESP+4] (the
// index stays in EDX to the CALL, why the stubs set it), MOV ECX,[ECX+0x28],
// LEA 5/9 = 0xb4 stride, store, gate MOV ECX,[0x00574644];TEST;JZ,
// MOV ECX,[ECX], PUSH value / PUSH imm (= PlayerStats field offset),
// CALL 0x0040d970 (op-3C). 0x0051b3e0 (+0x30) and the team setters
// 0x0051b600/640/680 (TeamStats +0x00/0x04/0x08, 0x4c stride via
// MOV ECX,[ECX+0x34] + LEA 9/19 then *4) instead PUSH ESI and guard
// CMP EDX,-1 / JZ epilogue (0x0051b3e5..e8, 0x0051b605..08; 680 body
// 366336..366355, store +0x8 + PUSH 0x8 verified) and CALL 0x0040dae0
// (op-3E). Objective setters 0x0051b420/4a0/520: 0x0051b420 read IN FULL
// (366118..366163), 4a0/520 are that body with field immediates 0x38/0x44
// and 0x3c/0x48; team = MOVSX byte playerStats[player]+0x55 (0x0051b43e),
// HUD gate MOV ECX,[0x005b6dfc];TEST;JZ + CALL 0x0047e960 PUSH 2
// (0x0051b42c..47), store player then team (0x0051b456/60), then op-3C with
// EDX=player (0x0051b46d, CALL 0x0040d970 at 476) and op-3E with
// EDX=EDI=team (0x0051b483, CALL 0x0040dae0 at 487). Entry bytes verified
// at every VA (strat_all.asm 366021/040/059/078/097/118/164/210/256/275/
// 294/315/336), so the 5-byte sigs are 8b5424048b / 8b54240456 (PUSH ESI)
// / 8b44240453 (PUSH EBX).
// ===========================================================================
void __attribute__((thiscall)) CGameStatsScreen_SetShotsFired(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nShotsFired = value;                   // 0x0051b332 +0x20
    if (g_NetSession_574644 != NULL)                                      // 0x0051b336..3e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x20, value); // 0x0051b340..45
}
RE_REPLACE_SIG(0x0051b320, CGameStatsScreen_SetShotsFired, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetShotsHit(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nShotsHit = value;                     // 0x0051b362 +0x24
    if (g_NetSession_574644 != NULL)                                      // 0x0051b366..6e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x24, value); // 0x0051b370..75
}
RE_REPLACE_SIG(0x0051b350, CGameStatsScreen_SetShotsHit, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetFloatstoneGathered(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nFloatstoneGathered = value;           // 0x0051b392 +0x28
    if (g_NetSession_574644 != NULL)                                      // 0x0051b396..9e
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x28, value); // 0x0051b3a0..a5
}
RE_REPLACE_SIG(0x0051b380, CGameStatsScreen_SetFloatstoneGathered, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetOreGathered(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nOreGathered = value;                  // 0x0051b3c2 +0x2c
    if (g_NetSession_574644 != NULL)                                      // 0x0051b3c6..ce
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x2c, value); // 0x0051b3d0..d5
}
RE_REPLACE_SIG(0x0051b3b0, CGameStatsScreen_SetOreGathered, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetCrystalGathered(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    if (player != -1)                                                     // 0x0051b3e5..e8 CMP EDX,-1 / JZ
    {
        self->m_pPlayerStats[player].m_nCrystalGathered = value;          // 0x0051b3f7 +0x30
        if (g_NetSession_574644 != NULL)                                  // 0x0051b3fb..403
            NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x30, value); // 0x0051b405..0a
    }
}
RE_REPLACE_SIG(0x0051b3e0, CGameStatsScreen_SetCrystalGathered, "stats", "8b54240456");

void __attribute__((thiscall)) CGameStatsScreen_SetObjective1Status(
    CGameStatsScreen *self, int32_t player, int32_t status)
{
    int32_t team = (int32_t)(int8_t)self->m_pPlayerStats[player].m_teamId; // 0x0051b43e MOVSX +0x55
    if (g_HudState_5b6dfc != NULL)                                        // 0x0051b42c/3c/43
        CHudState_InvalidateStatus(g_HudState_5b6dfc, 2);                 // 0x0051b445..47 PUSH 2, ECX=[0x005b6dfc]
    self->m_pPlayerStats[player].m_nObjective1Status = status;            // 0x0051b456 +0x34
    self->m_pTeamStats[team].m_nObjective1Status = status;                // 0x0051b460 +0x40, 0x4c stride
    if (g_NetSession_574644 != NULL) {                                    // 0x0051b464..6b
        void *session = *(void **)g_NetSession_574644;                    // 0x0051b471 MOV ECX,[EAX]
        NetSend_BroadcastOpcode_3C(session, player, 0x34, status);        // 0x0051b46d EDX=player, 473..76
        NetSend_BroadcastOpcode_3E(session, team, 0x40, status);          // 0x0051b480..87 EDX=team, PUSH 0x40
    }
}
RE_REPLACE_SIG(0x0051b420, CGameStatsScreen_SetObjective1Status, "stats", "8b44240453");

void __attribute__((thiscall)) CGameStatsScreen_SetObjective2Status(
    CGameStatsScreen *self, int32_t player, int32_t status)
{
    int32_t team = (int32_t)(int8_t)self->m_pPlayerStats[player].m_teamId; // 0x0051b4be MOVSX +0x55
    if (g_HudState_5b6dfc != NULL)                                        // 0x0051b4ac..c7
        CHudState_InvalidateStatus(g_HudState_5b6dfc, 2);                 // CALL 0x0047e960 PUSH 2
    self->m_pPlayerStats[player].m_nObjective2Status = status;            // +0x38
    self->m_pTeamStats[team].m_nObjective2Status = status;                // +0x44, 0x4c stride
    if (g_NetSession_574644 != NULL) {                                    // 0x0051b4e4..eb
        void *session = *(void **)g_NetSession_574644;                    // 0x0051b4f1 MOV ECX,[EAX]
        NetSend_BroadcastOpcode_3C(session, player, 0x38, status);        // 0x0051b4ed EDX=player, 4f3..f6
        NetSend_BroadcastOpcode_3E(session, team, 0x44, status);          // 0x0051b503 EDX=team, PUSH 0x44
    }
}
RE_REPLACE_SIG(0x0051b4a0, CGameStatsScreen_SetObjective2Status, "stats", "8b44240453");

void __attribute__((thiscall)) CGameStatsScreen_SetObjective3Status(
    CGameStatsScreen *self, int32_t player, int32_t status)
{
    int32_t team = (int32_t)(int8_t)self->m_pPlayerStats[player].m_teamId; // 0x0051b53e MOVSX +0x55
    if (g_HudState_5b6dfc != NULL)                                        // 0x0051b52c..47
        CHudState_InvalidateStatus(g_HudState_5b6dfc, 2);                 // CALL 0x0047e960 PUSH 2
    self->m_pPlayerStats[player].m_nObjective3Status = status;            // +0x3c
    self->m_pTeamStats[team].m_nObjective3Status = status;                // +0x48, 0x4c stride
    if (g_NetSession_574644 != NULL) {                                    // 0x0051b564..6b
        void *session = *(void **)g_NetSession_574644;                    // 0x0051b571 MOV ECX,[EAX]
        NetSend_BroadcastOpcode_3C(session, player, 0x3c, status);        // 0x0051b56d EDX=player, 473..76
        NetSend_BroadcastOpcode_3E(session, team, 0x48, status);          // 0x0051b583 EDX=team, PUSH 0x48
    }
}
RE_REPLACE_SIG(0x0051b520, CGameStatsScreen_SetObjective3Status, "stats", "8b44240453");

void __attribute__((thiscall)) CGameStatsScreen_SetPlayerVictoryFlag(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_bIsVictorious = value;                 // 0x0051b5b2 +0x40
    if (g_NetSession_574644 != NULL)                                      // 0x0051b5b6..be
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x40, value); // 0x0051b5c0..c5
}
RE_REPLACE_SIG(0x0051b5a0, CGameStatsScreen_SetPlayerVictoryFlag, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetPlayerMissionTime(
    CGameStatsScreen *self, int32_t player, int32_t value)
{
    self->m_pPlayerStats[player].m_nMissionTimeSeconds = value;           // 0x0051b5e2 +0x44
    if (g_NetSession_574644 != NULL)                                      // 0x0051b5e6..ee
        NetSend_BroadcastOpcode_3C(*(void **)g_NetSession_574644, player, 0x44, value); // 0x0051b5f0..f5
}
RE_REPLACE_SIG(0x0051b5d0, CGameStatsScreen_SetPlayerMissionTime, "stats", "8b5424048b");

void __attribute__((thiscall)) CGameStatsScreen_SetTeamEnemyUnitsKilled(
    CGameStatsScreen *self, int32_t team, int32_t value)
{
    if (team != -1)                                                       // 0x0051b605..08 CMP EDX,-1 / JZ
    {
        self->m_pTeamStats[team].m_nEnemyUnitsKilled = value;             // 0x0051b617 +0x00
        if (g_NetSession_574644 != NULL)                                  // 0x0051b61a..22
            NetSend_BroadcastOpcode_3E(*(void **)g_NetSession_574644, team, 0x00, value); // 0x0051b624..29
    }
}
RE_REPLACE_SIG(0x0051b600, CGameStatsScreen_SetTeamEnemyUnitsKilled, "stats", "8b54240456");

void __attribute__((thiscall)) CGameStatsScreen_SetTeamEnemyFortsKilled(
    CGameStatsScreen *self, int32_t team, int32_t value)
{
    if (team != -1)                                                       // 0x0051b645..48
    {
        self->m_pTeamStats[team].m_nEnemyFortsKilled = value;             // 0x0051b657 +0x04
        if (g_NetSession_574644 != NULL)                                  // 0x0051b65b..63
            NetSend_BroadcastOpcode_3E(*(void **)g_NetSession_574644, team, 0x04, value); // 0x0051b665..6a
    }
}
RE_REPLACE_SIG(0x0051b640, CGameStatsScreen_SetTeamEnemyFortsKilled, "stats", "8b54240456");

void __attribute__((thiscall)) CGameStatsScreen_SetTeamOwnUnitsLost(
    CGameStatsScreen *self, int32_t team, int32_t value)
{
    if (team != -1)                                                       // 0x0051b685..88
    {
        self->m_pTeamStats[team].m_nOwnUnitsLost = value;                 // 0x0051b697 +0x08
        if (g_NetSession_574644 != NULL)                                  // 0x0051b69b..a3
            NetSend_BroadcastOpcode_3E(*(void **)g_NetSession_574644, team, 0x08, value); // 0x0051b6a5..aa
    }
}
RE_REPLACE_SIG(0x0051b680, CGameStatsScreen_SetTeamOwnUnitsLost, "stats", "8b54240456");

// ===========================================================================
// I57 chunk P109b/P109c (session 294, self-tests in st_stats.cpp):
// 0x0051b6c0 team setter (+0x0c, exact sibling of 0x0051b600/640/680 above:
// CMP EDX,-1 guard, gate [0x00574644], op-3E), the three Record* hit-fitters
// 0x0051b700/0x0051b850/0x0051b9f0 (entry bytes 8a442404 seen THIS session at
// strat_all.asm 366378/366510/366679; 0x0051b6c0 entry 8b542404 at 366357),
// 0x0051bb90 GetTeamDispName (body IN FULL 366848..3668f1 THIS session),
// 0x0051bc00 GetActiveSlotOrDefault (body IN FULL 366895..3668cd: MOV EAX,
// [0x00574644]; TEST; MOV EAX,1; JZ ret; EAX=[ESP+4]; RET 8 at 0x0051bc12) and
// 0x0051bc20 ResetAllMatchCounters (entry 33d25633c0 at 366904).
// Victim/killer byte code: 0xff = none; &0x10 set -> team id = low nibble, no
// player; else player index and its team from PlayerStats +0x55 (MOVSX).
// Net broadcasts go through the naked stubs above (op-3D player / op-3F team).
// ===========================================================================

// 0x0051b6c0 __thiscall(self, int team, int value) RET 8. TeamStats +0x0c.
void __attribute__((thiscall)) CGameStatsScreen_SetTeamOwnFortsLost(
    CGameStatsScreen *self, int32_t team, int32_t value)
{
    if (team != -1)                                                       // 0x0051b6c5..c8 CMP EDX,-1 / JZ
    {
        self->m_pTeamStats[team].m_nOwnFortsLost = value;                 // 0x0051b6ca..d7 +0x0c
        if (g_NetSession_574644 != NULL)                                  // 0x0051b6db..e3
            NetSend_BroadcastOpcode_3E(*(void **)g_NetSession_574644, team, 0x0c, value); // 0x0051b6e5..ea
    }
}
RE_REPLACE_SIG(0x0051b6c0, CGameStatsScreen_SetTeamOwnFortsLost, "stats", "8b54240456");

// 0x0051b700 __thiscall(self, byte victim, byte killer) RET 8.
// 127i-32 (session 420, asm re-read IN FULL): the decode uses a MOVSX index for the
// PlayerStats teamId lookup (0x0051b724/0x0051b758: bytes >= 0x80 read the array BELOW
// it) and the TeamStats counter is guarded only by CMP EDX,-1 / JZ (0x0051b7a1 JZ 831,
// 0x0051b7d4 JZ 7fe): a team byte >= 0x80 (or any negative looked-up teamId) still
// increments TeamStats[negative] (0x0051b7a7 LEA 19-dword stride + 0x0051b7b0 store) and
// still broadcasts op-3F with EDX = that negative team. The previous C used a uint8_t
// lookup index and a >= 0 team guard: 9/200 diff_emulate runs mismatched (dwords at the
// OOB TeamStats slot and the missing 0x0040db40 call).
void __attribute__((thiscall)) CGameStatsScreen_RecordFortDestruction(
    CGameStatsScreen *self, uint8_t victim, uint8_t killer)
{
    int8_t victimPlayer, victimTeam, killerPlayer, killerTeam;
    if (victim == 0xff)                                                   // 0x0051b706..12
        victimPlayer = victimTeam = -1;                                   // OR CL,AL / slot 0xff
    else if (victim & 0x10)
    {
        victimPlayer = -1;                                                // 0x0051b718 OR CL,0xff
        victimTeam = (int8_t)(victim & 0x0f);                             // 0x0051b71b AND AL,0xf
    }
    else
    {
        victimPlayer = (int8_t)victim;                                    // 0x0051b71f MOV CL,AL
        victimTeam = (int8_t)self->m_pPlayerStats[victimPlayer].m_teamId; // 0x0051b721..2d MOVSX index
    }
    if (killer == 0xff)                                                   // 0x0051b739..43
        killerPlayer = killerTeam = -1;                                   // slot 0xff / OR BL,AL
    else if (killer & 0x10)
    {
        killerPlayer = -1;                                                // 0x0051b74b MOV slot,0xff
        killerTeam = (int8_t)(killer & 0x0f);                             // 0x0051b749/50 MOV BL,AL
    }
    else
    {
        killerPlayer = (int8_t)killer;                                    // 0x0051b754 slot
        killerTeam = (int8_t)self->m_pPlayerStats[killerPlayer].m_teamId; // 0x0051b758..64 MOVSX index
    }

    if (victimPlayer >= 0)                                                // 0x0051b768 TEST CL,CL / JL 795
    {
        self->m_pPlayerStats[victimPlayer].m_nOwnFortsLost++;             // 0x0051b778 +0x18
        if (g_NetSession_574644 != NULL)                                  // 0x0051b781..85
            NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, victimPlayer, 0x18, 1); // 0x0051b78a..90 EDX=player
    }

    if (killerTeam == victimTeam)                                         // 0x0051b795 CMP BL,byte slot / JNZ d1
    {
        if (killerTeam != -1)                                             // 0x0051b7a1 CMP EDX,-1 / JZ 831
        {
            self->m_pTeamStats[killerTeam].m_nOwnFortsLost++;             // 0x0051b7a7..b9 TeamStats +0x0c,
                                                                          //   signed index (negative = OOB, as in orig)
            if (g_NetSession_574644 != NULL)                              // 0x0051b7bb..c2
                NetSend_BroadcastOpcode_3F(*(void **)g_NetSession_574644, killerTeam, 0x0c, 1); // 0x0051b7c4..ca EDX=team
        }
    }
    else
    {
        if (killerTeam != -1)                                             // 0x0051b7d1/7d4 CMP EDX,-1 / JZ 7fe
        {
            self->m_pTeamStats[killerTeam].m_nEnemyFortsKilled++;         // 0x0051b7d6..e8 TeamStats +0x04,
                                                                          //   same signed-index class
            if (g_NetSession_574644 != NULL)                              // 0x0051b7ea..f1
                NetSend_BroadcastOpcode_3F(*(void **)g_NetSession_574644, killerTeam, 0x04, 1); // 0x0051b7f3..f9
        }
        if (killerPlayer >= 0)                                            // 0x0051b7fe reload slot / 0x0051b804 JL 831
        {
            self->m_pPlayerStats[killerPlayer].m_nEnemyFortsKilled++;     // 0x0051b812..1b PlayerStats +0x08
            if (g_NetSession_574644 != NULL)                              // 0x0051b81d..24
                NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, killerPlayer, 0x08, 1); // 0x0051b826..2c
        }
    }

    if (g_HudState_5b6dfc != NULL)                                        // 0x0051b831..38
        CHudState_InvalidateStatus(g_HudState_5b6dfc, 2);                 // 0x0051b83d CALL 0x0047e960 PUSH 2
}
RE_REPLACE_SIG(0x0051b700, CGameStatsScreen_RecordFortDestruction, "stats", "8a44240453");

// 0x0051b850 __thiscall(self, byte victim, byte killer, int value) RET 0xc.
// 127i-32 (session 420, asm re-read IN FULL): same two fixes as 0x0051b700 above:
// MOVSX index for the teamId lookups (0x0051b876 / 0x0051b8aa) and team guards of the
// form CMP EDX,-1 / JZ only (0x0051b925 JZ 9e5, 0x0051b961 JZ 989) - a negative looked-up
// teamId still writes TeamStats[negative] (0x0051b931..3d +0x08, 0x0051b969..73 +0x00)
// and broadcasts op-3F with EDX = that team (0x0051b94c..52 / 0x0051b97e..84). The
// equal-team path jumps straight to the RET, it never runs the killerPlayer block.
void __attribute__((thiscall)) CGameStatsScreen_RecordUnitDestruction(
    CGameStatsScreen *self, uint8_t victim, uint8_t killer, int32_t value)
{
    int8_t victimPlayer, victimTeam, killerPlayer, killerTeam;
    if (victim == 0xff)                                                   // 0x0051b858..64
        victimPlayer = victimTeam = -1;                                   // OR CL,AL / slot 0xff
    else if (victim & 0x10)
    {
        victimPlayer = -1;                                                // 0x0051b86a OR CL,0xff
        victimTeam = (int8_t)(victim & 0x0f);                             // 0x0051b86d AND AL,0xf
    }
    else
    {
        victimPlayer = (int8_t)victim;                                    // 0x0051b871 MOV CL,AL
        victimTeam = (int8_t)self->m_pPlayerStats[victimPlayer].m_teamId; // 0x0051b873..83 MOVSX index
    }
    if (killer == 0xff)                                                   // 0x0051b88b..95
        killerPlayer = killerTeam = -1;                                   // slot 0xff / OR BL,AL
    else if (killer & 0x10)
    {
        killerPlayer = -1;                                                // 0x0051b89d MOV slot,0xff
        killerTeam = (int8_t)(killer & 0x0f);                             // 0x0051b89b/a2 MOV BL,AL
    }
    else
    {
        killerPlayer = (int8_t)killer;                                    // 0x0051b8a6 slot
        killerTeam = (int8_t)self->m_pPlayerStats[killerPlayer].m_teamId; // 0x0051b8aa..b6 MOVSX index
    }

    if (victimPlayer >= 0)                                                // 0x0051b8be TEST CL,CL / JL 919
    {
        self->m_pPlayerStats[victimPlayer].m_nOwnUnitsLost++;             // 0x0051b8ce..d7 +0x10
        if (g_NetSession_574644 != NULL)                                  // 0x0051b8d9..dd
            NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, victimPlayer, 0x10, 1); // 0x0051b8e2..ea ESI=EDX=player
        self->m_pPlayerStats[victimPlayer].m_nOwnUnitValueLost += value;  // 0x0051b8ef..02 +0x14, += EBP(arg3 0x0051b8ba)
        if (g_NetSession_574644 != NULL)                                  // 0x0051b904..0b
            NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, victimPlayer, 0x14, value); // 0x0051b90d..14
    }

    if (killerTeam == victimTeam)                                         // 0x0051b919 CMP BL,byte slot / JNZ 95e
    {
        if (killerTeam != -1)                                             // 0x0051b922/925 CMP EDX,-1 / JZ e5
        {
            self->m_pTeamStats[killerTeam].m_nOwnUnitsLost++;             // 0x0051b92b..3d TeamStats +0x08,
                                                                          //   signed index (negative = OOB, as in orig)
            if (g_NetSession_574644 != NULL)                              // 0x0051b93f..46
                NetSend_BroadcastOpcode_3F(*(void **)g_NetSession_574644, killerTeam, 0x08, 1); // 0x0051b94c..52 EDX=team
        }
    }
    else
    {
        if (killerTeam != -1)                                             // 0x0051b95e/961 CMP EDX,-1 / JZ 989
        {
            self->m_pTeamStats[killerTeam].m_nEnemyUnitsKilled++;         // 0x0051b963..73 TeamStats +0x00,
                                                                          //   same signed-index class
            if (g_NetSession_574644 != NULL)                              // 0x0051b975..7c
                NetSend_BroadcastOpcode_3F(*(void **)g_NetSession_574644, killerTeam, 0x00, 1); // 0x0051b97e..84
        }
        if (killerPlayer >= 0)                                            // 0x0051b989 reload slot / 0x0051b98d JL e5
        {
            self->m_pPlayerStats[killerPlayer].m_nEnemyUnitsKilled++;     // 0x0051b991..a3 +0x00
            if (g_NetSession_574644 != NULL)                              // 0x0051b9a5..ac
                NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, killerPlayer, 0x00, 1); // 0x0051b9ae..b6
            self->m_pPlayerStats[killerPlayer].m_nEnemyUnitValueKilled += value; // 0x0051b9bb..ce +0x04, += EBP
            if (g_NetSession_574644 != NULL)                              // 0x0051b9d0..d7
                NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, killerPlayer, 0x04, value); // 0x0051b9d9..e0
        }
    }
}
RE_REPLACE_SIG(0x0051b850, CGameStatsScreen_RecordUnitDestruction, "stats", "8a44240453");

// 0x0051b9f0 __thiscall(self, byte victim, byte killer, int value) RET 0xc.
// Same decode/branch shape as 0x0051b850 but the FORT-VALUE fields: victim
// PlayerStats +0x10/+0x1c, killer +0x00/+0x0c, team +0x08 / +0x00
// (prep/audit line ranges 0x0051ba5e..bab4 / 0x0051bab9..bb80).
void __attribute__((thiscall)) CGameStatsScreen_RecordFortValueDamage(
    CGameStatsScreen *self, uint8_t victim, uint8_t killer, int32_t value)
{
    int8_t victimPlayer = (victim == 0xff) ? -1 : ((victim & 0x10) ? -1 : (int8_t)victim);
    // F7/A945m: the asm indexes PlayerStats with MOVSX EAX,AL (0x0051ba16,
    // 0x0051ba4a), i.e. the raw byte SIGN-extended, before any >= 0 guard.
    int8_t victimTeam   = (victim == 0xff) ? -1 : ((victim & 0x10) ? (int8_t)(victim & 0x0f) : (int8_t)self->m_pPlayerStats[(int8_t)victim].m_teamId); // 0x0051b9f8..a23
    int8_t killerPlayer = (killer == 0xff) ? -1 : ((killer & 0x10) ? -1 : (int8_t)killer);
    int8_t killerTeam   = (killer == 0xff) ? -1 : ((killer & 0x10) ? (int8_t)(killer & 0x0f) : (int8_t)self->m_pPlayerStats[(int8_t)killer].m_teamId); // 0x0051ba27..56

    if (victimPlayer >= 0)                                                // 0x0051ba5e
    {
        self->m_pPlayerStats[victimPlayer].m_nOwnUnitsLost++;             // +0x10
        if (g_NetSession_574644 != NULL)                                  // 0x0051ba79..88
            NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, victimPlayer, 0x10, 1); // 0x0051ba82..8a EDX=player
        self->m_pPlayerStats[victimPlayer].m_nOwnFortValueLost += value;  // +0x1c
        if (g_NetSession_574644 != NULL)
            NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, victimPlayer, 0x1c, value);
    }

    if (killerTeam == victimTeam)                                         // 0x0051bab9..
    {
        if (killerTeam != -1)                                             // CMP EDX,-1/JZ 0x0051bac2..c5
        {
            self->m_pTeamStats[killerTeam].m_nOwnUnitsLost++;             // TeamStats +0x08
            if (g_NetSession_574644 != NULL)
                NetSend_BroadcastOpcode_3F(*(void **)g_NetSession_574644, killerTeam, 0x08, 1);
        }
    }
    else
    {
        if (killerTeam != -1)                                             // CMP EDX,-1/JZ 0x0051bafe..bb01
        {
            self->m_pTeamStats[killerTeam].m_nEnemyUnitsKilled++;         // TeamStats +0x00
            if (g_NetSession_574644 != NULL)
                NetSend_BroadcastOpcode_3F(*(void **)g_NetSession_574644, killerTeam, 0x00, 1);
        }
        if (killerPlayer >= 0)
        {
            self->m_pPlayerStats[killerPlayer].m_nEnemyUnitsKilled++;     // +0x00
            if (g_NetSession_574644 != NULL)
                NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, killerPlayer, 0x00, 1);
            self->m_pPlayerStats[killerPlayer].m_nEnemyFortValueKilled += value; // +0x0c
            if (g_NetSession_574644 != NULL)
                NetSend_BroadcastOpcode_3D(*(void **)g_NetSession_574644, killerPlayer, 0x0c, value);
        }
    }
}
RE_REPLACE_SIG(0x0051b9f0, CGameStatsScreen_RecordFortValueDamage, "stats", "8a44240453");

// 0x0051bb90 __thiscall(self, char teamId) RET 4, returns const char* (name kept
// from the old RE_FUNC macro). Body verified IN FULL THIS session (asm 366848..
// 3668f1): signed TEST BL,BL -> negative teamId returns the ADDR_EmptyStr default
// (0x0051bb9a MOV EAX,0x574bf8); m_numActivePlayers==1 -> players[0].m_szPlayerName
// (0x0051bbaa ADD EAX,0x5d); count of the 4 players' BYTE +0x55 == teamId
// (0x0051bbc2 loop); count!=0 && team[idx].m_szTeamName[0] != 0 -> that name
// (0x0051bbd6..e3, 0x4c stride), else the pointer array g_TeamNames_56f038[idx]
// (0x0051bbe8 MOV EAX,[EDX*4+0x56f038]).
const char *__attribute__((thiscall)) CGameStatsScreen_GetTeamDispName(
    CGameStatsScreen *self, char teamId)
{
    if (teamId < 0)                                                       // 0x0051bb95 TEST BL,BL / 98 JGE
        return ADDR_EmptyStr;
    if (self->m_numActivePlayers == 1)                                    // 0x0051bba4 CMP byte [ECX+1],1
        return self->m_pPlayerStats[0].m_szPlayerName;
    int count = 0;                                                        // 0x0051bbb5..cf
    for (int i = 0; i < 4; i++)
        if (self->m_pPlayerStats[i].m_teamId == (uint8_t)teamId)          // 0x0051bbc2 CMP byte [EAX],BL
            count++;
    if (count != 0 && self->m_pTeamStats[(int)teamId].m_szTeamName[0] != 0) // 0x0051bbcf..e6
        return self->m_pTeamStats[(int)teamId].m_szTeamName;
    return g_TeamNames_56f038[(int)teamId];                               // 0x0051bbe8
}
RE_REPLACE_SIG(0x0051bb90, CGameStatsScreen_GetTeamDispName, "stats", "538a5c2408");

// 0x0051bc00 __stdcall(int slot, int unused) RET 8 (0x0051bc12). Multiplayer ->
// slot, single player -> 1 (MOV EAX,1 pre-loaded at 0x0051bc07, JZ keeps it).
int __attribute__((stdcall)) CGameStatsScreen_GetActiveSlotOrDefault(
    int32_t slot, int32_t unused)
{
    (void)unused;
    if (g_NetSession_574644 != NULL)                                      // 0x0051bc00..07
        return slot;                                                      // 0x0051bc0e MOV EAX,[ESP+4]
    return 1;
}
RE_REPLACE_SIG(0x0051bc00, CGameStatsScreen_GetActiveSlotOrDefault, "stats", "a144465700");

// 0x0051bc20 __thiscall(self) RET 0. Zeroes the 4 player counters +0x00..+0x54
// and the 4 team counters +0x00/04/08 and +0x40/44/48, PRESERVING TeamStats
// +0x0c (ownFortsLost) and all names (prep; the differential test arbitrates).
void __attribute__((thiscall)) CGameStatsScreen_ResetAllMatchCounters(
    CGameStatsScreen *self)
{
    for (int i = 0; i < 4; i++)                                           // 0x0051bc25..f0
    {
        PlayerStats *pPl = &self->m_pPlayerStats[i];
        pPl->m_nEnemyUnitsKilled = 0;
        pPl->m_nEnemyUnitValueKilled = 0;
        pPl->m_nEnemyFortsKilled = 0;
        pPl->m_nEnemyFortValueKilled = 0;
        pPl->m_nOwnUnitsLost = 0;
        pPl->m_nOwnUnitValueLost = 0;
        pPl->m_nOwnFortsLost = 0;
        pPl->m_nOwnFortValueLost = 0;
        pPl->m_nShotsFired = 0;
        pPl->m_nShotsHit = 0;
        pPl->m_nFloatstoneGathered = 0;
        pPl->m_nOreGathered = 0;
        pPl->m_nCrystalGathered = 0;
        pPl->m_nObjective1Status = 0;
        pPl->m_nObjective2Status = 0;
        pPl->m_nObjective3Status = 0;
        pPl->m_bIsVictorious = 0;
        pPl->m_nMissionTimeSeconds = 0;
        pPl->m_nAccuracy = 0;
        pPl->m_nTargetMissionTime = 0;
        pPl->m_nTotalScore = 0;
        pPl->m_bCheated = 0;
    }
    for (int i = 0; i < 4; i++)                                           // 0x0051bcf8..d2a
    {
        TeamStats *pTm = &self->m_pTeamStats[i];
        pTm->m_nEnemyUnitsKilled = 0;
        pTm->m_nEnemyFortsKilled = 0;
        pTm->m_nOwnUnitsLost = 0;
        pTm->m_nObjective1Status = 0;
        pTm->m_nObjective2Status = 0;
        pTm->m_nObjective3Status = 0;
    }
}
RE_REPLACE_SIG(0x0051bc20, CGameStatsScreen_ResetAllMatchCounters, "stats", "33d25633c0");

// ===========================================================================
// CLoadingProgressBar (first load-bar function of I57 to land; the rest of the
// 0x0051c... group comes in later chunks). Struct fields marked (prep) come
// from P109c for functions NOT yet read; only the offsets the destructor
// touches are static_asserted.
// ===========================================================================
#pragma pack(push, 1)
// struct CLoadingProgressBar: one definition in loading_bar.h (work log 11.53)
// offsets newly touched by AdvanceBarPixels 0x0051c2b0 (asm 367377..367602, this session)
static_assert(offsetof(CLoadingProgressBar, m_barColorRGB) == 0x08, "+0x08 (0x0051c3b8)");
static_assert(offsetof(CLoadingProgressBar, m_barFillRect) == 0x0c, "+0x0c (0x0051c458)");
static_assert(offsetof(CLoadingProgressBar, m_barRect) == 0x1c, "+0x1c (0x0051c2df LEA EDI)");
static_assert(offsetof(CLoadingProgressBar, m_barFillRect.right) == 0x14, "+0x14 (0x0051c433)");
static_assert(offsetof(CLoadingProgressBar, m_barRect.right) == 0x24, "+0x24 (0x0051c436)");
static_assert(offsetof(CLoadingProgressBar, m_bltFxBlock44) == 0x44, "+0x44 (0x0051c472 LEA)");
static_assert(offsetof(CLoadingProgressBar, m_bltFxBlock44) + 0x50 == 0x94, "dwFillColor +0x94 (0x0051c429)");
static_assert(offsetof(CLoadingProgressBar, m_bNeedsBorderDraw) == 0xac, "+0xac (0x0051c2b9)");
static_assert(offsetof(CLoadingProgressBar, m_borderThickness) == 0xb8, "+0xb8 (0x0051c2c7)");
static_assert(offsetof(CLoadingProgressBar, m_borderInnerColorRGB) == 0xb4, "+0xb4 (0x0051c2cd)");
static_assert(offsetof(CLoadingProgressBar, m_borderColorRGB) == 0xb0, "+0xb0 (0x0051c2d3)");
#pragma pack(pop)

// load-bar functions defined later in this file, called by the Constructor:
void __cdecl CLoadingProgressBar_EnsureDefaultRegistryHashes(void);                        // 0x0051c530 RET 0
int __attribute__((thiscall)) CLoadingProgressBar_DisplaySplashBitmap(CLoadingProgressBar *self, const char *splashBmp); // 0x0051cd00 RET 4

// 0x0051bed0 __thiscall(self, int missionId, const RECT *pRect, int barColor,
// const char *splashBmp, int borderThickness, int borderColor, int
// borderInnerColor) RET 0x1c, entry sig 81ec8c0000 (SUB ESP,0x8c at asm line
// 0051bed0). Body read IN FULL decomp/strat_all.asm 0051bed0..0051c07f THIS
// session (fnctx asm dump + Ghidra C agree on every offset):
//   0x0051bedc vtable 0x0053dc04; 0x0051bee3 CALL 0x0051c530 (Ensure, REBUILT);
//   0x0051bee8..f9 m_missionId = arg1 ([ESP+0xa0] after SUB 0x8c + 4 pushes);
//   0x0051befc..11 m_barRect = *pRect (4 dwords); 0x0051bf14..1b left odd -> DEC,
//   0x0051bf1d..25 right odd -> INC (even-outward fixup); 0x0051bf28..47
//   m_barFillRect = { left, top, left, bottom } of the fixed-up m_barRect
//   (right = left: fill starts empty; stores +0x14,+0xc,+0x10,+0x18);
//   0x0051bf36..4a Hook_RegCreateKey(&key@ESP-slot, 0x0054252c, 0x80000002);
//   0x0051bf4f..7e strcpy "KMissionHash" (0x0056f0fc SCASB/MOVSD/MOVSB) into the
//   name buffer; 0x0051bf8c..97 CRT_itoa(missionId, name+strlen, 10) ADD ESP,0xc;
//   0x0051bf9a..ac CRegistryKey_QueryValue(&key, name, 4, &val, 4) RET 0x10;
//   0x0051bfb3..c7 gate: TEST EAX / JZ default; else MOV EDI,[val] CMP EDI,ESI(0)
//   JNZ keep -> val = 0x70800 when the query FAILED OR the value is 0;
//   0x0051bfc8..cc CRegistryKey_Close(&key);
//   0x0051bfd1..e1 width = m_barRect.right - left (EBX, +0x24); MOV EAX,EDI,
//   XOR EDX,EDX, DIV ECX = UNSIGNED val/width (no zero-guard in the original);
//   0x0051bfbc +0x2c = val; 0x0051bfeb/3c/40 +0x34/+0x3c/+0x40 = 0 (ESI);
//   0x0051bff4/38 +0x30 = +0x38 = step; 0x0051bffc STOSD 0x19 dwords zeroes
//   m_bltFxBlock44 + 0x0051bffe [EDX] = 0x64 (dwSize); 0x0051c004..0b +0x08 =
//   barColor; 0x0051c00e..25 g_pSoftwareCursorManager != NULL -> +0xa8 =
//   [cursor+0x54], [cursor+0x54] = 1 (mirror of the dtor's 0x0051c199..a8);
//   0x0051c02c..36 CALL 0x0051cd00 DisplaySplashBitmap(self, splashBmp) RET 4;
//   0x0051c050..68 +0xb8 = borderThickness, +0xac = 1, +0xb0 = borderColor,
//   +0xb4 = borderInnerColorRGB; 0x0051c06e CALL 0x004de2f0 VFS_AddListener
//   (ECX = self, no stack args); 0x0051c073..7f epilogue POP EDI/ESI/EBP/EBX
//   ADD ESP,0x8c RET 0x1c, EAX = self. NOT self-testable (HKLM registry +
//   cursor manager + VFS listener + DirectDraw splash); asm evidence above.
CLoadingProgressBar *__attribute__((thiscall)) CLoadingProgressBar_Constructor(
    CLoadingProgressBar *self, int32_t missionId, const RECT *pRect, int32_t barColor,
    const char *splashBmp, int32_t borderThickness, int32_t borderColor,
    int32_t borderInnerColorRGB)
{
    self->m_vtbl = g_p_53dc04;                                     // 0x0051bedc
    CLoadingProgressBar_EnsureDefaultRegistryHashes();                     // 0x0051bee3

    self->m_missionId = missionId;                                         // 0x0051bef9
    self->m_barRect = *pRect;                                              // 0x0051befc..11
    if (self->m_barRect.left & 1)                                          // 0x0051bf14..1b
        self->m_barRect.left--;
    if (self->m_barRect.right & 1)                                         // 0x0051bf1d..25
        self->m_barRect.right++;
    self->m_barFillRect.left   = self->m_barRect.left;                     // 0x0051bf30
    self->m_barFillRect.right  = self->m_barRect.left;                     // 0x0051bf2d
    self->m_barFillRect.top    = self->m_barRect.top;                      // 0x0051bf44
    self->m_barFillRect.bottom = self->m_barRect.bottom;                   // 0x0051bf47

    // M144-40 (row 0x0051bed0, STACK_SLOT_SIZE_MISMATCH): TRUE. The 1998 key
    // this-object spans TWO dwords: frame E-0x8c..E-0x89 hash, E-0x88..E-0x81
    // object, E-0x80 valName[128] (4+8+128 = the SUB ESP,0x8c exactly; slot comments on
    // 0051bf40/bf59/bf9a/bfa8/bfc8 THIS session). 0x0041ab20 itself writes the
    // object: `MOV dword [ESI],0` (0041ab2a) and `MOV dword [EAX],0xffffffff`
    // (0041ab39, EAX = LEA [ESI+0x4] at 0041ab27), and PUSHes EAX/ESI as
    // RegCreateKeyExA's lpdwDisposition/phkResult (0041ab30/31); its C rebuild
    // (registry_fixes.cpp:107-108 d[0]/d[1]) writes both too. QueryValue
    // (0041abb0 `MOV EAX,[ECX]`) and Close (0041ab63 `MOV EAX,[ESI]`) read +0x00
    // only. A 4-byte HKEY made the callee write past the declared local.
    // Now the d3dapp.cpp:4377 holder idiom (uninit pair: the callee stores both
    // dwords before any read, as 0041ab2a/39 do).
    uint32_t regKey[2];                                                    // key this-object (E-0x88..E-0x81)
    Hook_RegCreateKey(regKey, "Software\\Kodiak Interactive\\Stratosphere\\1.00.000",
                      HKEY_LOCAL_MACHINE);                                 // 0x0051bf36..4a
    char valName[128];                                                     // 0x0051bf59..7e dest buffer
    strcpy(valName, "KMissionHash");                                       // from 0x0056f0fc
    CRT_itoa(missionId, valName + strlen(valName), 10);                    // 0x0051bf8c..97

    uint32_t hash = 0;                                                     // out slot ESP+0x10
    int exists = CRegistryKey_QueryValue(regKey, valName, 4, &hash, 4);    // 0x0051bf9a..ac
    if (exists == 0 || hash == 0)                                          // 0x0051bfb3..c7 TEST/JZ + CMP/JNZ
        hash = 0x70800;
    CRegistryKey_Close(regKey);                                            // 0x0051bfc8..cc

    self->m_expectedHash = hash;                                           // 0x0051bfbc
    uint32_t width = (uint32_t)(self->m_barRect.right - self->m_barRect.left); // 0x0051bfd1..d6 SUB
    uint32_t step = hash / width;                                          // 0x0051bfdc..df XOR EDX / DIV (unsigned)
    self->m_stepHashIncrement = step;                                      // 0x0051bff4 +0x30
    self->m_nextHashThreshold = step;                                      // 0x0051bff7 +0x38
    self->m_accumulatedHash = 0;                                           // 0x0051bfeb +0x34
    self->m_nextTickTime = 0;                                              // 0x0051bfee +0x3c
    self->m_bAborted = 0;                                                  // 0x0051bff1 +0x40

    memset(self->m_bltFxBlock44, 0, sizeof(self->m_bltFxBlock44));         // 0x0051bffc STOSD 0x19
    *(uint32_t *)self->m_bltFxBlock44 = 0x64;                              // 0x0051bffe dwSize = 100
    self->m_barColorRGB = barColor;                                        // 0x0051c004..0b +0x08

    if (g_pSoftwareCursorManager != NULL)                                  // 0x0051c00e..15
    {
        self->m_savedCursorVisible = *(int32_t *)((char *)g_pSoftwareCursorManager + 0x54); // 0x0051c017..1a
        *(int32_t *)((char *)g_pSoftwareCursorManager + 0x54) = 1;         // 0x0051c020..25
    }

    CLoadingProgressBar_DisplaySplashBitmap(self, splashBmp);              // 0x0051c02c..36 RET 4

    self->m_borderThickness = borderThickness;                             // 0x0051c050 +0xb8
    self->m_bNeedsBorderDraw = 1;                                          // 0x0051c058 +0xac
    self->m_borderColorRGB = borderColor;                                  // 0x0051c062 +0xb0
    self->m_borderInnerColorRGB = borderInnerColorRGB;                     // 0x0051c068 +0xb4

    VFS_AddListener(self);                                                 // 0x0051c06e ECX=self
    return self;                                                           // 0x0051c074 MOV EAX,EBP
}
RE_REPLACE_SIG(0x0051bed0, CLoadingProgressBar_Constructor, "stats", "81ec8c0000");

// 0x0051c090 __thiscall(self) RET 0, entry sig 81ec940000 (SUB ESP,0x94 seen at
// strat_all.asm 367184). Body read IN FULL at decomp/strat_all.asm 367184..
// 367375 THIS session (Ghidra's C agrees on every call and offset):
//   0x0051c09c  vtable = 0x0053dc04;
//   0x0051c0a2  CALL 0x004de310 VFS_RemoveListener (ECX = self, unchanged since
//             the entry's MOV ESI,ECX);
//   0x0051c0a7..b1 DDrawUtil_GetSurfaceRect([0x005fe230], &screenRect at
//             ESP+0x10: left/top/right/bottom = +0x10/14/18/1c);
//   two identical fill passes: 0x0051c0b6..c6 REP STOSD 25 dwords = 0x64 zero
//             bytes at ESP+0x24 (DDBLTFX block), [ESP+0x24] = 0x64 (dwSize;
//             dwFillColor at +0x50 stays 0, re-zeroed at 0x0051c0d8/0x0051c12e
//             = ESP+0x74), guard left < right (0x0051c0d2 CMP + JGE skip) &&
//             top < bottom (0x0051c0e6/0x0051c0e8), then CALL 0x0051cf50
//             SafeBlt(self; backbuffer, &screenRect, NULL, NULL,
//             0x1000400 = DDBLT_COLORFILL|DDBLT_WAIT, &fx) RET 0x18;
//   0x0051c109..0e MOV ECX,1; CALL 0x00425530 PresentBackBuffer(1) between
//             the passes; second pass 0x0051c113..59 reuses the SAME
//             screenRect (EDX=[ESP+0x10] reload at 0x0051c113);
//   0x0051c15e  g_IsPalettizedMode != 0: [ESI+0xc0] (splash SURFACE, audit fix
//             - not +0xbc) pushed as arg to primary surface ([0x005fe22c])
//             vtable +0x7c (0x0051c176 PUSH pal, 0x0051c177 PUSH this, CALL
//             [EDX+0x7c]: this+arg pushed, callee pops both = the stdcall-style
//             COM convention of cursor.h:218); stdcall-style Release of
//             [ESI+0xbc] via its vtable +0x08 (0x0051c187..8a); both slots
//             NULLed (0x0051c18d/0x0051c193);
//   0x0051c199..a8 g_pSoftwareCursorManager != NULL -> [cursor+0x54] =
//             self->m_savedCursorVisible;
//   0x0051c1ab..234 registry: gate [ESI+0x40]==0 && (uint32_t)[ESI+0x34] != 0 (M143k #53:
//   0x0051c1b9 JBE opcode 76 = UNSIGNED, earlier "SIGNED" note was wrong);
//             key this-slot at ESP+0x18 (LEA ECX 0x0051c1c8), PUSH
//             0x80000002 / PUSH 0x0054252c then CALL 0x0041ab20 RET 8 - the
//             subkey bytes read via Ghidra read_memory THIS session:
//             "Software\\Kodiak Interactive\\Stratosphere\\1.00.000"; value
//             name = copy of 0x0056f0fc ("KMissionHash", read_memory too) into
//             the ESP+0x24 buffer with CRT_itoa([ESI+0x4], name+strlen, 10) at
//             0x0051c20d; hash [ESI+0x34] stored at ESP+0x20 (0x0051c227) and
//             CRegistryKey_SetValue(&key, name, REG_DWORD 4, ptr, 4) RET 0x10;
//             CRegistryKey_Close(&key);
//   0x0051c239.. pop EDI/ESI/EBP/EBX, RET (0x0051c23d).
// NOT self-testable: the fill/present path runs through the real DirectDraw
// surfaces (SafeBlt, vtable calls) and the registry block hits HKLM.
void __attribute__((thiscall)) CLoadingProgressBar_Destructor(CLoadingProgressBar *self)
{
    self->m_vtbl = g_p_53dc04;                                 // 0x0051c09c
    VFS_RemoveListener(self);                                          // 0x0051c0a2 ECX=self

    RECT screenRect;                                                   // ESP+0x10..0x1c
    DDrawUtil_GetSurfaceRect(g_pBackBufferSurf2_5fe230, &screenRect);// 0x0051c0a7..b1 ECX=[0x005fe230]

    uint32_t bltFx[25];                                                // ESP+0x24, 0x64 bytes
    memset(bltFx, 0, sizeof(bltFx));                                   // 0x0051c0b6..c6
    bltFx[0] = 0x64;                                                   // 0x0051c0d4 dwSize = 0x64
    if (screenRect.left < screenRect.right                             // 0x0051c0d2 JGE skip
        && screenRect.top < screenRect.bottom)                         // 0x0051c0e6 JGE skip
        CLoadingProgressBar_SafeBlt(self, g_pBackBuffer_5fe230, &screenRect,
                                    NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, bltFx); // 0x0051c104

    PresentBackBuffer(1);                                              // 0x0051c109 MOV ECX,1 / CALL 0x00425530

    memset(bltFx, 0, sizeof(bltFx));                                   // 0x0051c117..22
    bltFx[0] = 0x64;                                                   // 0x0051c128
    if (screenRect.left < screenRect.right                             // 0x0051c12c JGE skip
        && screenRect.top < screenRect.bottom)                         // 0x0051c13c JGE skip
        CLoadingProgressBar_SafeBlt(self, g_pBackBuffer_5fe230, &screenRect,
                                    NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, bltFx); // 0x0051c159

    if (g_IsPalettizedMode != 0)                                       // 0x0051c15e CMP [0x005fd268],0 / JZ
    {
        if (self->m_pSplashPalette != NULL)                            // 0x0051c166..6e MOV EAX,[ESI+0xc0]
            // SetPalette (vtable +0x7c): (this, pal) pushed, callee pops - the same
            // idiom as 0x004aca28..0x004aca32 (explore.cpp:3031), where the pushed
            // value is g_pDDPalette_574984.
            ((HRESULT (__stdcall *)(void *, void *))(*(void ***)g_pPrimarySurface_5fe22c)[0x7c / 4])(
                g_pPrimarySurface_5fe22c, self->m_pSplashPalette);     // 0x0051c170..7a
        if (self->m_pSplashSurface != NULL)                            // 0x0051c17d..85 MOV EAX,[ESI+0xbc]
            COM_Release(self->m_pSplashSurface);                       // 0x0051c187..8a CALL [ECX+0x8]
        self->m_pSplashPalette = NULL;                                 // 0x0051c18d [ESI+0xc0]
        self->m_pSplashSurface = NULL;                                 // 0x0051c193 [ESI+0xbc]
    }

    if (g_pSoftwareCursorManager != NULL)                              // 0x0051c199..a0
        *(int32_t *)((char *)g_pSoftwareCursorManager + 0x54) = self->m_savedCursorVisible; // 0x0051c1a2..a8

    if (self->m_bAborted == 0                                          // 0x0051c1ab JNZ -> 0x0051c239
        // M143k #53: 0x0051c1b9 `JBE 0x0051c239` (opcode 76) is UNSIGNED: the gate is
        // (uint32_t)m_accumulatedHash != 0, so a hash with the sign bit set enters the
        // KMissionHash write where a signed "> 0" would not.
        && (uint32_t)self->m_accumulatedHash > 0u)                    // 0x0051c1b7 CMP EBX,EBP / 0x0051c1b9 JBE (UNSIGNED)
    {
        // M144-40 (row 0x0051c090): the same 8-byte key object as the ctor fix
        // above (not claimed by the row, but proven in the same asm read:
        // 0x0041ab20 writes [obj] and [obj+4]). The dtor frame has room:
        // 0051c1c8 `LEA ECX,[ESP + 0x18]` (object), 0051c215 [ESP+0x20]
        // (hashVal), 0051c1db [ESP+0x24] (valName) - object+4 never collides.
        uint32_t regKey[2];                                            // key this-object (0051c1c8 ESP+0x18)
        Hook_RegCreateKey(regKey, "Software\\Kodiak Interactive\\Stratosphere\\1.00.000",
                          HKEY_LOCAL_MACHINE);                         // 0x0051c1be..cc bytes read via Ghidra read_memory 0x0054252c
        char valName[32];                                              // ESP+0x24 buffer
        strcpy(valName, "KMissionHash");                               // 0x0051c1d1 copy from 0x0056f0fc (read_memory)
        CRT_itoa(self->m_missionId, valName + strlen(valName), 10);    // 0x0051c20b..12
        uint32_t hashVal = self->m_accumulatedHash;                    // 0x0051c1b4 MOV EBX,[ESI+0x34] raw dword; 0x0051c227 stores at ESP+0x20
        CRegistryKey_SetValue(regKey, valName, 4, &hashVal, 4);        // 0x0051c22b RET 0x10
        CRegistryKey_Close(regKey);                                    // 0x0051c234
    }
}
RE_REPLACE_SIG(0x0051c090, CLoadingProgressBar_Destructor, "stats", "81ec940000");

// forward: defined below at 0x0051c2b0 (same TU); MaybeAdvanceBar calls it directly
void __attribute__((thiscall)) CLoadingProgressBar_AdvanceBarPixels(CLoadingProgressBar *self,
                                                                    int pixels);
// 0x0051c250 CLoadingProgressBar_MaybeAdvanceBar: the loading-bar vtable slot at
// .rdata 0x0053dc04 (only reference: filler_0053dc04_4, rdata.c:3313, read THIS
// session; Ghidra get_xrefs_to 0x0051c250 shows that one DATA xref). M142l-7
// gap-LAB; bytes are objdump original/strat.exe 0x0051c250..0x0051c2a6 THIS
// session (no function in Ghidra, no strat_all.asm lines).
// __thiscall ECX=self + THREE stack args, RET 0xc; only arg3 ([ESP+0xc]) is
// read (args 1/2 are stack cleanup only). Gate 1 (0x0051c258-62: MOV EDX,
// [ESI+0x34] / ADD EDX,EAX / MOV [ESI+0x34],EDX; 0x0051c265 CMP ECX /
// 0x0051c267 JBE -> end): the new m_accumulatedHash must EXCEED
// m_nextHashThreshold UNSIGNED. Gate 2 (0x0051c269-71 MOV EBX,[0x006007b0] /
// CALL *EBX = timeGetTime IAT (cursor.h:198); 0x0051c271 CMP EAX,[ESI+0x3c] /
// 0x0051c274 JB end): runs only when the tick >= m_nextTickTime. Loop
// 0x0051c276-93: EAX = m_nextHashThreshold reloaded each pass (0x0051c286),
// += m_stepHashIncrement ([ESI+0x30], EDI at 0x0051c283), stored back
// (0x0051c28e), ECX counts, while EAX <= the new accumulatedHash (EDX loaded
// at 0x0051c276); the 0x0051c280 JA skips the whole loop when
// m_nextHashThreshold is already past it (not reachable after gate 1 -
// mirrored anyway; it also skips the PUSH/POP EDI pair, no C effect).
// 0x0051c294 PUSH ECX / MOV ECX,ESI / 0x0051c297 CALL 0x0051c2b0 =
// CLoadingProgressBar_AdvanceBarPixels(self, steps) (rebuilt below, direct
// call); 0x0051c29c CALL *EBX again / 0x0051c29e ADD EAX,0x64 / 0x0051c2a1 MOV
// [ESI+0x3c] = timeGetTime() + 100. End 0x0051c2a4-2a6 POP ESI/EBX, RET 0xc.
void __attribute__((thiscall)) CLoadingProgressBar_MaybeAdvanceBar(
        CLoadingProgressBar *self, int32_t unused1, int32_t unused2, uint32_t hashInc)
{
    self->m_accumulatedHash = (int32_t)((uint32_t)self->m_accumulatedHash + hashInc);
    if ((uint32_t)self->m_accumulatedHash > self->m_nextHashThreshold)
    {
        uint32_t now = timeGetTime();
        if (now >= self->m_nextTickTime)
        {
            int steps = 0;
            // 140g-1 fix (diff_emulate --deep v2_greyvale1, 2026-11-30): the 1998
            // loop is a DO-WHILE, asm dump THIS session 0x0051c250:
            // 0051c286 MOV EAX,[ESI+0x38] / 0051c289 ADD EAX,EDI / 0051c28b INC ECX
            // / 0051c28c CMP EAX,EDX / 0051c28e MOV [ESI+0x38],EAX /
            // 0051c291 JBE 0x0051c286 - the increment is added AT LEAST ONCE and
            // the walk stops only when the NEW m_nextHashThreshold EXCEEDS
            // m_accumulatedHash. The old `while (thr + step <= acc)` stopped one
            // step short: the replay bar object ended steps 0x9f / thr 0x12c00 vs
            // the 1998 0xa0 / 0x12fc0. The 0x0051c280 JA guard (thr > acc) is the
            // `if` below; it cannot fire after gate 1 but is mirrored.
            if (self->m_nextHashThreshold <= (uint32_t)self->m_accumulatedHash)
            {
                do
                {
                    self->m_nextHashThreshold += self->m_stepHashIncrement;
                    ++steps;
                } while (self->m_nextHashThreshold <= (uint32_t)self->m_accumulatedHash);
            }
            CLoadingProgressBar_AdvanceBarPixels(self, steps);
            self->m_nextTickTime = timeGetTime() + 100;
        }
    }
}
RE_REPLACE_SIG(0x0051c250, CLoadingProgressBar_MaybeAdvanceBar, "stats", "8b44240c53");

// 0x0051c2b0 __thiscall(self, int pixels) RET 4, entry sig 83ec185355 (SUB ESP,0x18;
// PUSH EBX,EBP seen at strat_all.asm 367377 THIS session). Body read IN FULL at
// decomp/strat_all.asm 367377..367602 THIS session (Ghidra agrees on all offsets).
// NOT self-testable: it calls the rebuilt FindClosestPaletteIndexRGB, still-original
// FillRect 0x0051ce50 / ConvertRgb 0x0051ced0, DirectDraw surface Blt (vtable +0x14)
// on [0x005fe230], PresentBackBuffer 0x00425530 and imp Sleep [0x00600570].
// Asm facts that shaped the code:
//   +0xac gate 0x0051c2b9..c1; thickness +0xb8 SIGNED JLE skip at 0x0051c2e2 (the
//   barColor block at 0x0051c3b8 runs even when thickness <= 0);
//   RGB->pixel conversion (two copies, 0x0051c2e8..34c and 0x0051c3c5..427):
//     ECX = whole color dword (B in CL), EDX = G (MOV DL,CH), AL = R (SHR EAX,0x10);
//     palettized (g_IsPalettizedMode [0x005fd268]): stack byte = R, CALL 0x004d67e0,
//       result MOVSX EBP,AL / MOVSX ECX,AL = SIGNED int8 index;
//     else [0x00574ae4]==0x7e0: ((B&0xf8)<<5 | G&0xfc)<<3 | ((R>>3)&0x1f)
//          else:              ((B&0xf8)<<5 | G&0xf8)<<2 | ((R>>3)&0x1f);
//     (SAR EAX,0x3 == logical here: EAX = color>>16 has zero high bits)
//   dwFillColor = the dword at struct +0x94 (block +0x44 + 0x50) at 0x0051c429;
//   four FillRect calls with PresentBackBuffer(1) between #2 and #3 (0x0051c37e..b3);
//   Blt retry loops (even right at 0x0051c46a uses &m_barFillRect; odd uses a stack
//   RECT copy with right+1, 0x0051c4a7..c1): 100 tries (DEC/TEST/JG), break on
//   DD_OK, else CALL [0x00600570](8) and a SECOND TEST of the same value;
//   present retry loop 0x0051c4f9..51d: result==0 retries (up to 100), result!=0
//   calls Sleep(8) then breaks (TEST/JNZ same value).
void __attribute__((thiscall)) CLoadingProgressBar_AdvanceBarPixels(CLoadingProgressBar *self, int pixels)
{
    if (self->m_bNeedsBorderDraw != 0)                                   // 0x0051c2b9..c1 JZ -> 0x0051c42f
    {
        int32_t  thickness  = self->m_borderThickness;                   // 0x0051c2c7 [ESI+0xb8]
        uint32_t innerColor = (uint32_t)self->m_borderInnerColorRGB;     // 0x0051c2cd -> saved at [ESP+0x14] 0x0051c2d9
        uint32_t outerColor = (uint32_t)self->m_borderColorRGB;          // 0x0051c2d3 (stays in ECX to the CALL at 0x0051c304)

        if (thickness > 0)                                               // 0x0051c2dd TEST / 0x0051c2e2 JLE -> 0x0051c3b8
        {
            uint8_t chB = (uint8_t)outerColor;                           // ECX low byte (AND ECX,0xf8 0x0051c31a)
            uint8_t chG = (uint8_t)(outerColor >> 8);                    // 0x0051c2f7 MOV DL,CH
            uint8_t chR = (uint8_t)(outerColor >> 16);                   // 0x0051c2f2 SHR EAX,0x10
            int32_t outerPixel;
            if (g_IsPalettizedMode != 0)                                 // 0x0051c2e8/0x0051c2f5 JZ -> 0x0051c30e
                // original: r=CL of the whole color dword (B), g=DL (G), stack byte=R
                // (0x0051c2ff..04 PUSH [ESP+0x10]; CALL 0x004d67e0); sign-extend the
                // returned index (MOVSX EBP,AL at 0x0051c309).
                outerPixel = (int32_t)(int8_t)FindClosestPaletteIndexRGB(chB, chG, chR);
            else if (g_GreenBitMask_574ae4 == 0x7e0)                     // 0x0051c30e CMP / 0x0051c318 JNZ -> 0x0051c330
                outerPixel = (int32_t)(((((uint32_t)chB & 0xf8) << 5) | ((uint32_t)chG & 0xfc)) << 3)
                             | (int32_t)((chR >> 3) & 0x1f);             // 0x0051c31a..2b, 0x0051c344..4c
            else
                outerPixel = (int32_t)(((((uint32_t)chB & 0xf8) << 5) | ((uint32_t)chG & 0xf8)) << 2)
                             | (int32_t)((chR >> 3) & 0x1f);             // 0x0051c330..41
            innerColor = CLoadingProgressBar_ConvertRgbToSurfacePixel(innerColor);
                                                                         // 0x0051c34e..52, result -> [ESP+0x14] 0x0051c367
            RECT borderRect;                                             // [ESP+0x18..0x28]
            borderRect.left   = self->m_barRect.left   - thickness;      // 0x0051c357..60
            borderRect.top    = self->m_barRect.top    - thickness;      // 0x0051c359..6e
            borderRect.right  = self->m_barRect.right  + thickness;      // 0x0051c36b..82
            borderRect.bottom = self->m_barRect.bottom + thickness;      // 0x0051c364..7a

            CLoadingProgressBar_FillRect(self, &borderRect, (uint32_t)outerPixel);   // 0x0051c37e..86
            CLoadingProgressBar_FillRect(self, &self->m_barRect, innerColor);        // 0x0051c391..93
            PresentBackBuffer(1);                                        // 0x0051c398..9d MOV ECX,1 / CALL 0x00425530
            CLoadingProgressBar_FillRect(self, &borderRect, (uint32_t)outerPixel);   // 0x0051c3a2..aa
            CLoadingProgressBar_FillRect(self, &self->m_barRect, innerColor);        // 0x0051c3af..b3
        }

        uint32_t barColor = (uint32_t)self->m_barColorRGB;               // 0x0051c3b8 MOV ECX,[ESI+0x8]
        self->m_bNeedsBorderDraw = 0;                                    // 0x0051c3bb MOV [ESI+0xac],0
        uint8_t chB = (uint8_t)barColor;
        uint8_t chG = (uint8_t)(barColor >> 8);                          // 0x0051c3d4 MOV DL,CH
        uint8_t chR = (uint8_t)(barColor >> 16);                         // 0x0051c3cf SHR EAX,0x10
        int32_t barPixel;
        if (g_IsPalettizedMode != 0)                                     // 0x0051c3c5/0x0051c3d2 JZ -> 0x0051c3eb
            barPixel = (int32_t)(int8_t)FindClosestPaletteIndexRGB(chB, chG, chR);
                                                                         // 0x0051c3dc..e1; MOVSX ECX,AL 0x0051c3e6
        else if (g_GreenBitMask_574ae4 == 0x7e0)                         // 0x0051c3eb CMP / 0x0051c3f5 JNZ -> 0x0051c40d
            barPixel = (int32_t)(((((uint32_t)chB & 0xf8) << 5) | ((uint32_t)chG & 0xfc)) << 3)
                       | (int32_t)((chR >> 3) & 0x1f);                   // 0x0051c3f7..40b
        else
            barPixel = (int32_t)(((((uint32_t)chB & 0xf8) << 5) | ((uint32_t)chG & 0xf8)) << 2)
                       | (int32_t)((chR >> 3) & 0x1f);                   // 0x0051c40d..1e
        *(uint32_t *)&self->m_bltFxBlock44[0x50] = (uint32_t)barPixel;   // 0x0051c429 MOV [ESI+0x94],ECX = DDBLTFX.dwFillColor
    }

    self->m_barFillRect.right += pixels;                                 // 0x0051c42f..3d (pixels = [ESP+0x2c] -> RET 4)
    if (self->m_barFillRect.right > self->m_barRect.right)               // 0x0051c440 CMP / 0x0051c442 JLE skip
        self->m_barFillRect.right = self->m_barRect.right;               // 0x0051c444

    IDirectDrawSurface2 *backBuf = g_pBackBufferSurf2_5fe230;     // 0x0051c447 MOV EBX,[0x005fe230]
    if (backBuf != NULL                                                  // 0x0051c44d TEST / JZ -> 0x0051c51f
        && self->m_barFillRect.right > self->m_barFillRect.left)         // 0x0051c455..60 CMP / JLE -> 0x0051c51f
    {
        // vtable slot +0x14/4 = 5 (CALL [EDX+0x14] 0x0051c483, [EAX+0x14] 0x0051c4df;
        // the asm reloads the vtable from the surface each loop iteration - same slot)
        Surf_Blt_t blt = (Surf_Blt_t)(*(void ***)backBuf)[0x14 / 4];
        const RECT *pRect;
        RECT fillOdd;                                                    // odd branch: stack copy [ESP+0x18..0x24]
        if ((self->m_barFillRect.right & 1) == 0)                        // 0x0051c466 TEST AL,1 / JNZ -> 0x0051c4a7
            pRect = &self->m_barFillRect;                                // even: PUSH EDI = [ESI+0xc] 0x0051c481
        else {
            fillOdd = self->m_barFillRect;                               // 0x0051c4a7..c1
            fillOdd.right += 1;                                          // 0x0051c4b8 INC EAX
            pRect = &fillOdd;
        }
        for (int tries = 100; tries > 0; --tries)                        // 0x0051c46a [ESP+0x2c]=0x64 / DEC,TEST,JG 0x0051c49c..a3
        {
            HRESULT hr = blt(backBuf, (RECT *)pRect, NULL, NULL,         // 0x0051c47b..83 / 0x0051c4d5..df
                             DDBLT_COLORFILL | DDBLT_WAIT,               // PUSH 0x1000400 0x0051c478 / 0x0051c4d0
                             self->m_bltFxBlock44);                      // LEA [ESI+0x44] 0x0051c472 / 0x0051c4ca
            if (hr == DD_OK) break;                                      // 0x0051c488 TEST / JZ -> 0x0051c4f9
            imp_Sleep(8);                                                // 0x0051c48c..8e PUSH 8 / CALL [0x00600570]
            if (hr == DD_OK) break;                                      // 0x0051c494/0x0051c4f0: asm re-tests the SAME value
        }
        for (int tries = 100; tries > 0; --tries)                        // 0x0051c4f9 EDI=0x64 / DEC,TEST,JG 0x0051c51a..1d
        {
            int res = PresentBackBuffer(1);                              // 0x0051c4fe..503 MOV ECX,1 / CALL 0x00425530
            if (res != 0)                                                // 0x0051c50a TEST / JZ 0x0051c51a = RETRY on 0
            {
                imp_Sleep(8);                                            // 0x0051c50e..510
                break;                                                   // 0x0051c516 TEST / JNZ -> 0x0051c51f (same value: break)
            }
        }
    }
}
RE_REPLACE_SIG(0x0051c2b0, CLoadingProgressBar_AdvanceBarPixels, "stats", "83ec185355");

// ---- externs for CLoadingProgressBar_EnsureDefaultRegistryHashes 0x0051c530
// (I57 chunk P109d, session 295) ----
// 0x0041abb0 site 0x0051cc1b..33: LEA EDX out-buffer; LEA EAX name; LEA ECX key-slot;
// PUSH 0x4 (size); PUSH out; PUSH 0x4 (type); PUSH name; CALL - result in EAX used at
// 0x0051cc3c, NO ADD ESP -> RET 0x10 (same arg order as CRegistryKey_SetValue).
// The macro itself moved UP to the Constructor externs section (this chunk landed
// 0x0051bed0, which uses it first); second use in the repo is this site.

// 0x0051c530 __cdecl(void) RET 0, entry sig 81ec8c030000 (SUB ESP,0x38c at
// strat_all.asm 367603 THIS session). Body read IN FULL at decomp/strat_all.asm
// 367603..367868 THIS session. NOT self-testable: it opens/queries/writes HKLM
// registry values (Hook_RegCreateKey/QueryValue/SetValue/Close, all rebuilt or
// original registry wrappers).
// What the asm does: stores 78 (missionId, defaultHash) dword PAIRS onto the stack
// (0x0051c53a..cba1, one MOV imm per dword, slots ESP+0x28..0x294), then loops
// 78x (counter [ESP+0x10]=0x4e, DEC/JNZ at 0x0051ccd5..ce1, EBP steps +8):
//   0x0051cbb8..c6  Hook_RegCreateKey(&key1@ESP+0x18, [0x0054252c], 0x80000002);
//   0x0051cbcd..fb  strcpy(valName@ESP+0x29c, [0x0056f0fc] "KMissionHash") via
//                   SCASB/MOVSD/MOVSB (length = strlen+1, NUL copied);
//   0x0051cc02..18  CRT_itoa(missionId [EBP], valName+strlen(valName), 10) cdecl
//                   (ADD ESP,0xc);
//   0x0051cc1b..45  CRegistryKey_QueryValue(&key1, valName, 4, out@ESP+0x298, 4)
//                   RET 0x10 -> ESI; CRegistryKey_Close(&key1); 0x0051cc43 TEST
//                   ESI / JNZ 0x0051ccd5 = the SetValue block runs ONLY when the
//                   query result is 0 (value missing);
//   0x0051cc4b..d0  fresh key2 slot ESP+0x20: OpenOrCreate again, valName built
//                   AGAIN at ESP+0x31c (strcpy+itoa repeated, 0x0051cc5e..a8),
//                   hash [EBP+0x4] stored at ESP+0x14 (0x0051cc68/0x0051cca8/
//                   0x0051ccc3) and CRegistryKey_SetValue(&key2, name, 4,
//                   &hashSlot@ESP+0x14, 4) RET 0x10; CRegistryKey_Close(&key2).
// The 78 pairs below were checked against every MOV-imm line of 0x0051c53a..cba1
// THIS session (mission ids appear as hex immediates equal to the decimal ids,
// e.g. 0x41a = 1050; all 78 match the P109d table in the same order).
// Subkey string at 0x0054252c and value prefix at 0x0056f0fc: the two PUSH/MOV
// of those addresses are seen here THIS session; their CONTENTS were read via
// Ghidra read_memory in session 294 and are already used by the destructor above.
void __cdecl CLoadingProgressBar_EnsureDefaultRegistryHashes(void)
{
    static const struct { int32_t m_missionId; uint32_t m_defaultHash; }
        kDefaults[78] = {
        {    0, 0x00086cee }, {   50, 0x0008303d }, {   52, 0x00084076 }, {   53, 0x000830f4 },
        {  100, 0x0008ae15 }, {  101, 0x0008e487 }, {  102, 0x0008db4a }, {  103, 0x0008d8b9 },
        {   40, 0x0007b3fc }, {   41, 0x0007aa17 }, {   42, 0x0007e76d }, {   43, 0x0007d819 },
        {   30, 0x0008e32d }, {   31, 0x00091c94 }, {   32, 0x0008f957 }, {   33, 0x000913d6 },
        {   90, 0x0009853d }, {   91, 0x0009b0dd }, {   92, 0x0009a982 }, {   93, 0x0009a77c },
        {   80, 0x00084e54 }, {   81, 0x00084e99 }, {   82, 0x00084313 }, {   83, 0x00086ebe },
        {   20, 0x00074fe5 }, {   11, 0x0009b25f }, {   71, 0x0009ee4b }, {   60, 0x000828fe },
        {   70, 0x0009bd01 }, {  110, 0x00070a78 }, {   10, 0x00099048 }, {    1, 0x00087430 },
        {    2, 0x00087e11 }, {  111, 0x00072b3c }, {  112, 0x00072576 }, {   12, 0x0009a739 },
        {  150, 0x0003a40c }, {  160, 0x00000cae }, {   59, 0x000874fb }, {  120, 0x00087c2c },
        { 1050, 0x000ac7e6 }, { 1052, 0x000b381f }, { 1053, 0x000aaa9d }, { 1100, 0x000a6abe },
        { 1101, 0x000bc430 }, { 1102, 0x000b84f3 }, { 1103, 0x000b9a62 }, { 1040, 0x000970a5 },
        { 1041, 0x000966c0 }, { 1042, 0x000ad916 }, { 1043, 0x000a93c2 }, { 1030, 0x000b47d6 },
        { 1031, 0x000c953d }, { 1032, 0x000b9400 }, { 1033, 0x000c357f }, { 1090, 0x000bf5e6 },
        { 1091, 0x000ccf86 }, { 1092, 0x000cb92b }, { 1093, 0x000cc325 }, { 1080, 0x000b4bfd },
        { 1081, 0x000ada42 }, { 1082, 0x000aa7bc }, { 1083, 0x000c2067 }, { 1020, 0x0009098e },
        { 1000, 0x000add97 }, { 1011, 0x000cec08 }, { 1071, 0x000d8af4 }, { 1060, 0x000a99a7 },
        { 1070, 0x000bfdaa }, { 1110, 0x00099c21 }, { 1010, 0x000c0ff1 }, { 1001, 0x000ae4d9 },
        { 1002, 0x000b09ba }, { 1111, 0x000a2be5 }, { 1112, 0x000a0b1f }, { 1012, 0x000c86e2 },
        { 1059, 0x000ad6a4 }, { 1120, 0x000b79d5 }
    };

    for (int i = 0; i < 78; ++i)                                         // 0x0051cbb0 =0x4e / 0x0051ccdd DEC / 0x0051cce1 JNZ
    {
        HKEY hKey1 = 0;                                                  // key1 slot ESP+0x18 (tacmap.cpp idiom, as in the dtor)
        Hook_RegCreateKey(&hKey1, "Software\\Kodiak Interactive\\Stratosphere\\1.00.000",
                          HKEY_LOCAL_MACHINE);                           // 0x0051cbb8..c6 PUSH 0x80000002 / PUSH 0x0054252c

        char valName[128];                                               // ESP+0x29c buffer
        strcpy(valName, "KMissionHash");                                 // 0x0051cbcd..fb SCASB/MOVSD/MOVSB from 0x0056f0fc
        CRT_itoa(kDefaults[i].m_missionId, valName + strlen(valName), 10); // 0x0051cc11..18

        uint32_t queried = 0;                                            // out slot ESP+0x298
        int exists = CRegistryKey_QueryValue(&hKey1, valName, 4, &queried, 4); // 0x0051cc1b..33 RET 0x10
        CRegistryKey_Close(&hKey1);                                      // 0x0051cc38..3e

        if (exists == 0)                                                 // 0x0051cc43 TEST ESI / JNZ -> 0x0051ccd5
        {
            // fresh key slot + the WHOLE valName is rebuilt in this branch (asm
            // repeats strcpy AND itoa at 0x0051cc5e..a8, buffer ESP+0x31c)
            HKEY hKey2 = 0;                                              // key2 slot ESP+0x20
            Hook_RegCreateKey(&hKey2, "Software\\Kodiak Interactive\\Stratosphere\\1.00.000",
                              HKEY_LOCAL_MACHINE);                       // 0x0051cc4b..59
            char valName2[128];                                          // ESP+0x31c buffer
            strcpy(valName2, "KMissionHash");                            // 0x0051cc5e..89
            CRT_itoa(kDefaults[i].m_missionId, valName2 + strlen(valName2), 10); // 0x0051cc9a..ab
            uint32_t defaultHash = kDefaults[i].m_defaultHash;           // 0x0051cca8 [EBP+4] -> ESP+0x14 (0x0051ccc3)
            CRegistryKey_SetValue(&hKey2, valName2, 4, &defaultHash, 4); // 0x0051ccb9..c7 RET 0x10
            CRegistryKey_Close(&hKey2);                                  // 0x0051cccd..d0
        }
    }
}
RE_REPLACE_SIG(0x0051c530, CLoadingProgressBar_EnsureDefaultRegistryHashes, "stats", "81ec8c0300");

// 0x0051cd00 __thiscall(self, const char *splashBmp) RET 4, entry sig 8b54240483ec20
// (MOV EDX,[ESP+0x4]; SUB ESP,0x20 at strat_all.asm 367869 THIS session). Body read
// IN FULL at decomp/strat_all.asm 367869..367996 THIS session. NOT self-testable:
// loads a bitmap surface through the DDraw factory and blits/presents/sleeps.
// Asm map: 0x0051cd0f/15 [ECX+0xbc],[ECX+0xc0] = 0 FIRST; NULL or empty name ->
// return 1 (0x0051ce37); 0x0051cd2a..33 DDrawUtil_LoadBitmapSurface: ECX =
// [0x005fe224], EDX = filename STILL in EDX from the entry (fastcall 2nd arg),
// three PUSH 0 stack args (flags/modes), result NULL -> return 1;
// 0x0051cd42..66 GetSurfaceRect(src, &rect ESP+0x10) then (backbuffer [0x005fe230],
// &rect ESP+0x20), either nonzero result -> 0x0051ce24 Release(loaded) return 0;
// two identical Blt retry loops (0x0051cd6c..a4, 0x0051cdd4..e0c, 100 tries
// DEC/TEST/JG, EDI = [0x005fe230] reloaded at each loop head, vtable +0x14):
//   Blt(backbuffer, &dstRect, loaded, &srcRect, 0x1000000 = DDBLT_WAIT ONLY, NULL)
//   - break on 0, else CALL [0x00600570](8) + second TEST of the same value;
// present loop 0x0051cda6..dca = same shape as the 0x0051c2b0 one (result 0 retries,
// non-zero sleeps 8 ms and breaks); CALL [0x00600570](0x10) at 0x0051cdcc = Sleep(16)
// between the present and the second Blt; 0x0051ce0e..21 Release(loaded) via
// vtable+0x08 (stdcall, PUSH self) and return 1.
int __attribute__((thiscall)) CLoadingProgressBar_DisplaySplashBitmap(CLoadingProgressBar *self, const char *splashBmp)
{
    self->m_pSplashSurface = NULL;                                       // 0x0051cd0f [ECX+0xbc]
    self->m_pSplashPalette = NULL;                                       // 0x0051cd15 [ECX+0xc0]
    if (splashBmp == NULL || splashBmp[0] == '\0')                       // 0x0051cd0c/0x0051cd21
        return 1;                                                        // 0x0051ce37 MOV EAX,1

    IDirectDrawSurface2 *pLoaded = DDrawUtil_LoadBitmapSurface(
        (IDirectDraw2 *)g_pSfcFactory_5fe224, splashBmp, 0, 0, 0);       // 0x0051cd2a..33
    if (pLoaded == NULL)                                                 // 0x0051cd3a..3c
        return 1;                                                        // 0x0051ce37

    RECT srcRect, dstRect;                                               // ESP+0x10 / ESP+0x20
    if (DDrawUtil_GetSurfaceRect(pLoaded, &srcRect) != 0                 // 0x0051cd42..4f
        || DDrawUtil_GetSurfaceRect(g_pBackBufferSurf2_5fe230, &dstRect) != 0) // 0x0051cd55..66
    {
        COM_Release(pLoaded);                                            // 0x0051ce24..28 CALL [ECX+0x8]
        return 0;                                                        // 0x0051ce2b XOR EAX
    }

    for (int tries = 100; tries > 0; --tries)                            // 0x0051cd72 EBX=0x64 / DEC,TEST,JG 0x0051cda1..a4
    {
        IDirectDrawSurface2 *backBuf = g_pBackBufferSurf2_5fe230; // 0x0051cd6c reload at loop head
        Surf_Blt_t blt = (Surf_Blt_t)(*(void ***)backBuf)[0x14 / 4];     // 0x0051cd77/0x0051cd8c CALL [EAX+0x14]
        HRESULT hr = blt(backBuf, &dstRect, pLoaded, &srcRect, DDBLT_WAIT, NULL);
                                                                         // 0x0051cd79..8b (PUSH 0x1000000 = DDBLT_WAIT only, fx NULL)
        if (hr == DD_OK) break;                                          // 0x0051cd91 TEST / JZ -> 0x0051cda6
        imp_Sleep(8);                                                    // 0x0051cd95..97
        if (hr == DD_OK) break;                                          // 0x0051cd9d re-TEST of the same value (asm pattern)
    }

    for (int tries = 100; tries > 0; --tries)                            // 0x0051cda6 EDI=0x64 / DEC,TEST,JG 0x0051cdc7..ca
    {
        int res = PresentBackBuffer(1);                                  // 0x0051cdab..b0
        if (res != 0)                                                    // 0x0051cdb7 TEST / JZ 0x0051cdc7 = RETRY on 0
        {
            imp_Sleep(8);                                                // 0x0051cdbb..bd
            break;                                                       // 0x0051cdc3 TEST / JNZ -> 0x0051cdcc
        }
    }

    imp_Sleep(16);                                                       // 0x0051cdcc..ce PUSH 0x10 / CALL [0x00600570]

    for (int tries = 100; tries > 0; --tries)                            // 0x0051cdda EBX=0x64 / DEC,TEST,JG 0x0051ce09..0c
    {
        IDirectDrawSurface2 *backBuf = g_pBackBufferSurf2_5fe230; // 0x0051cdd4 reload at loop head
        Surf_Blt_t blt = (Surf_Blt_t)(*(void ***)backBuf)[0x14 / 4];     // 0x0051cddf/0x0051cdf4
        HRESULT hr = blt(backBuf, &dstRect, pLoaded, &srcRect, DDBLT_WAIT, NULL); // 0x0051cde1..f3
        if (hr == DD_OK) break;                                          // 0x0051cdf9 TEST / JZ -> 0x0051ce0e
        imp_Sleep(8);                                                    // 0x0051cdfd..ff
        if (hr == DD_OK) break;                                          // 0x0051ce05 re-TEST (asm pattern)
    }

    COM_Release(pLoaded);                                                // 0x0051ce0e..12 CALL [EAX+0x8]
    return 1;                                                            // 0x0051ce15 MOV EAX,1
}
RE_REPLACE_SIG(0x0051cd00, CLoadingProgressBar_DisplaySplashBitmap, "stats", "8b54240483");


