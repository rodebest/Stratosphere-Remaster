// src/game/screens.cpp - the Fortress Yard screen object (CFortYardScreen).
//
// Milestone I25, chunk 1: 12 of the 19 functions of decomp/aistudio_chunks/rebuild_replies/M040_reply.txt.
// Every offset, immediate and callee address below was re-checked against decomp/strat_all.asm or the live
// Ghidra project in session 70 (2026-10-29); where the reply disagreed with the asm, the asm won.  The
// deviations from the reply are listed in RE_NOTES.md under "I25 chunk 1".
//
// Two objects hang off one global, and the asm uses them differently - this is the single most common
// mistake in this function set, so it gets names here:
//     g_pCameraController_5bde80  = the yard/screen controller object  ("mgr") - *0x5bde80
//     *(void **)g_pCameraController_5bde80 = the fortress being edited          ("fort") - **0x5bde80
// Fields 0x08-0x38, 0xe4 are on mgr; 0xbc, 0x12d, 0x1d68-0x1d79, 0x1fc-0x20c, 0x2a0-0x2ed are on fort.
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include "strat.h"
#include "sprite.h"
#include "dx_raw.h"            // SurfDesc (HC3)
#include "../data/globals.h"   // D10: canonical original-global names
#include "x87.h"   // M142e: x87_ftol mirrors CALL 0x005283d0

// CFortYardScreen (0xa68 bytes): ONE definition in src/game/sprite.h (HC3).

// ---------------------------------------------------------------------------
// CEncyclopediaScreen - the unit encyclopedia (allocated by OpenEncyclopediaScreen
// 0x004f8b70 with 0x140c bytes, built by CEncyclopediaScreen_Ctor 0x004f8bc0, both
// in this file).  The instance pointer lives in g_pEncyclopediaScreen (0x5b7870).
// Field names from the M041 chunk-1 rebuild (this file, 0x004f91f0..0x004fac00):
// every offset below was re-checked against decomp/strat_all.asm in session 72 -
// the +0x28 block is the per-category HOVERED unit index (0x004f99ef/0x004fa5c9),
// +0x44 the scroll offsets (0x004f9a48), +0x60 the list counts (0x004fa4d2),
// +0xdc..+0xeb the StepOpen transition RECT (0x004f97af), +0x13f4..+0x13fc three
// sprite pointers (0x004f99e4/0x004f96c2), NOT dead space as an earlier note said.
// CSpriteSurface/CAnimatedSprite come from sprite.h (width +0x24, height +0x28):
// the ctor's table math reads sprites[19] at +0x13a0/+0x13a4.
// ---------------------------------------------------------------------------
struct CEncyclopediaScreen {
    int32_t         m_transitionStep;            // +0x00 0x004f9693=0, 0x004f9824..29 ++, StepOpen tests <10
    int32_t         m_refreshTimer;              // +0x04 frame counter (case3 < [0x5b7bd4], ++, reset on change)
    int32_t         m_mode;                      // +0x08 0 = opened from main menu, 1 = in-game; gates the "New Units" tab, list population and case0 exit
    int32_t         m_selectedItems[7];          // +0x0c..+0x27 selected unit index per category
    int32_t         m_hoveredUnitIndices[7];     // +0x28..+0x43 hovered unit index per category (0x004f99ef, 0x004fa5c9)
    int32_t         m_scrollOffsets[7];          // +0x44..+0x5f first visible row per category (0x004f9a48)
    int32_t         m_listCounts[7];             // +0x60..+0x7b entries per category (Populate 0x004fa4d2)
    int32_t         m_activeTab;                 // +0x7c selected category 0..6, -1 = none
    int32_t         m_visibleCount;              // +0x80 rows that fit in the list box
    int32_t         m_lastClickTick;             // +0x84 clock() at last left click (0x004f9b60)
    int32_t         m_newUnitsCount;             // +0x88 units beyond the biome tech cap (0x004fa496)
    uint8_t         m_screenState;               // +0x8c MOVSX'd; switch 0..4 in UpdateAndRender
    uint8_t         m_hoveredControlId;          // +0x8d mask pixel / 9 = return button (0x004f9961/0x004f99a5)
    uint8_t         m_holdingClick;              // +0x8e click held > 250 ms (0x004f9b96)
    uint8_t         m_mouseHeld;                 // +0x8f left button currently down (0x004f9b66)
    uint8_t         m_canScrollUp;               // +0x90 (RenderUnitListBox 0x004fa680/89)
    uint8_t         m_canScrollDown;             // +0x91 (0x004fa6e1/f0)
    uint8_t         pad_92[2];                   // +0x92..+0x93
    void           *m_stringTable;               // +0x94 (from LoadStringTableResource(4))
    float           m_xLeftStep;                 // +0x98 mouseX/10  (0x004f95d3)
    float           m_xLeftCur;                  // +0x9c mouseX - step (0x004f9663)
    float           m_xRightStep;                // +0xa0 (screenW-mouseX)/10 (0x004f95ff)
    float           m_xRightCur;                 // +0xa4 mouseX + step (0x004f9675)
    float           m_yTopStep;                  // +0xa8 mouseY/10 (0x004f9624)
    float           m_yTopCur;                   // +0xac mouseY - step (0x004f9687)
    float           m_yBottomStep;               // +0xb0 (screenH-mouseY)/10 (0x004f9651)
    float           m_yBottomCur;                // +0xb4 mouseY + step (0x004f969f)
    void           *m_maskImage;                 // +0xb8 hit-mask image (archive id 0x2d); pixels at +0x10
    int32_t         m_listBox[4];                // +0xbc..+0xcb RECT left,top,right,bottom (ctor 0x1b3,top,0x275,bottom)
    int32_t         m_descBox[4];                // +0xcc..+0xdb description word-wrap RECT (30,0x127,400,400)
    int32_t         m_transitionRect[4];         // +0xdc..+0xeb iris RECT written by StepOpen, blitted from m_offscreenSurf
    int32_t         m_emptyNoticeBox[4];         // +0xec..+0xfb "NO %s ARE CURRENTLY" RECT (30,0x50,400,400)
    int32_t         m_scrollUpArrowRect[4];      // +0xfc..+0x10b (also the row hit-test x bound in HandleUnitListInput)
    int32_t         m_scrollDownArrowRect[4];    // +0x10c..+0x11b
    void           *m_maskHeader;                // +0x11c image header (same pointer as +0xb8): w,h,xoff,yoff dwords
    void           *m_dirtyTracker;              // +0x120 CDirtyRectTracker* (Ctor 0x4feb80, 10 rects)
    void           *m_unitEntries[889];          // +0x124..+0xf07 (7 categories x 127, filled by 0x4fa1f0)
    CSpriteSurface  m_sprites[21];               // +0xf08..+0x13f3
    CSpriteSurface *m_hoveredCategorySprite;     // +0x13f4 (0x004f99e4/0x004f9bcf)
    CSpriteSurface *m_selectedCategorySprite;    // +0x13f8 (0x004f96c2/0x004f9bf8)
    CSpriteSurface *m_activeCategorySprite;      // +0x13fc (0x004f96b8; != selected resets m_refreshTimer)
    CSpriteSurface *m_scrollUpSprite;            // +0x1400 = &m_sprites[19], sprites[20] when hovered (0x004f8f05)
    CSpriteSurface *m_scrollDownSprite;          // +0x1404 = &m_sprites[19], sprites[20] when hovered (0x004f8f0e)
    void           *m_offscreenSurf;             // +0x1408 QuickSurfaceCreate
};
// The +0x5b78d8 block that OpenEncyclopediaScreen's state came from and that
// case0 writes back before freeing this screen (0x004f9511..0x004f953b).
struct EncyclopediaState {
    int32_t m_selectedItems[7];                  // +0x00..+0x1b
    int32_t m_scrollOffsets[7];                  // +0x1c..+0x37
    int32_t m_activeTab;                         // +0x38
    uint8_t m_stateSaved;                        // +0x3c
};
static_assert(sizeof(EncyclopediaState) == 0x40, "EncyclopediaState size");
// The hit-mask image header (HitTest 0x004f996d..0x004f99a2 reads the four
// dwords); pixel data starts at +0x10 from the same base kept at +0xb8/+0x11c.
struct MaskImageHeader {
    int32_t m_width;                             // +0x00
    int32_t m_height;                            // +0x04
    int32_t m_xOffset;                           // +0x08
    int32_t m_yOffset;                           // +0x0c
};
static_assert(sizeof(CEncyclopediaScreen) == 0x140c, "CEncyclopediaScreen size");
static_assert(offsetof(CEncyclopediaScreen, m_mode) == 0x08, "m_mode");
static_assert(offsetof(CEncyclopediaScreen, m_selectedItems) == 0x0c, "m_selectedItems");
static_assert(offsetof(CEncyclopediaScreen, m_hoveredUnitIndices) == 0x28, "m_hoveredUnitIndices");
static_assert(offsetof(CEncyclopediaScreen, m_scrollOffsets) == 0x44, "m_scrollOffsets");
static_assert(offsetof(CEncyclopediaScreen, m_listCounts) == 0x60, "m_listCounts");
static_assert(offsetof(CEncyclopediaScreen, m_activeTab) == 0x7c, "m_activeTab");
static_assert(offsetof(CEncyclopediaScreen, m_lastClickTick) == 0x84, "m_lastClickTick");
static_assert(offsetof(CEncyclopediaScreen, m_newUnitsCount) == 0x88, "m_newUnitsCount");
static_assert(offsetof(CEncyclopediaScreen, m_xLeftStep) == 0x98, "m_xLeftStep");
static_assert(offsetof(CEncyclopediaScreen, m_yBottomCur) == 0xb4, "m_yBottomCur");
static_assert(offsetof(CEncyclopediaScreen, m_maskImage) == 0xb8, "m_maskImage");
static_assert(offsetof(CEncyclopediaScreen, m_listBox) == 0xbc, "m_listBox");
static_assert(offsetof(CEncyclopediaScreen, m_descBox) == 0xcc, "m_descBox");
static_assert(offsetof(CEncyclopediaScreen, m_transitionRect) == 0xdc, "m_transitionRect");
static_assert(offsetof(CEncyclopediaScreen, m_emptyNoticeBox) == 0xec, "m_emptyNoticeBox");
static_assert(offsetof(CEncyclopediaScreen, m_scrollUpArrowRect) == 0xfc, "m_scrollUpArrowRect");
static_assert(offsetof(CEncyclopediaScreen, m_scrollDownArrowRect) == 0x10c, "m_scrollDownArrowRect");
static_assert(offsetof(CEncyclopediaScreen, m_maskHeader) == 0x11c, "m_maskHeader");
static_assert(offsetof(CEncyclopediaScreen, m_hoveredCategorySprite) == 0x13f4, "m_hoveredCategorySprite");
static_assert(offsetof(CEncyclopediaScreen, m_scrollUpSprite) == 0x1400, "m_scrollUpSprite");
static_assert(offsetof(CEncyclopediaScreen, m_offscreenSurf) == 0x1408, "m_offscreenSurf");

// ---------------------------------------------------------------------------
// CChronicleScreen - the mission chronicle browser, 0x3e4 bytes (Mem_Alloc at
// 0x004f949f; the call site already in this file).  Field names/offsets from the
// 12 bodies read in decomp/strat_all.asm 0x004fadb0..0x004fc563 (session 73);
// offsets that no chronicle body touches are left as padding.
// ---------------------------------------------------------------------------
struct ChronicleObstacle {                    // 0x18 bytes, Mem_Alloc(0x18) 0x004fc1fb
    int32_t left;                             // +0x00 image x - 7
    int32_t right;                            // +0x04 image x + width + 7
    int32_t top;                              // +0x08 image y - 7
    int32_t bottom;                           // +0x0c image y + height + 7
    int32_t imageId;                          // +0x10 the embedded image id
    ChronicleObstacle *next;                  // +0x14
};
static_assert(offsetof(ChronicleObstacle, next) == 0x14, "ChronicleObstacle::next");
static_assert(sizeof(ChronicleObstacle) == 0x18, "ChronicleObstacle size");

struct CChronicleScreen {
    int32_t  missionId;            // +0x00 (int16 g_wCurrentBiomeId; 0x004fb8a9)
    uint32_t scriptHdr04;          // +0x04 first dword of the loaded script (0x004fbea6)
    int32_t  pageIdx;              // +0x08 current page in the mission (0x004fb261)
    uint32_t pageCount;            // +0x0c pages this mission has (0x004fb27d)
    int32_t  openTick;             // +0x10 shutter-open step counter (0x004fbb74)
    uint32_t cueMs;                // +0x14 CRT_clock() stamp for the arrow blinks
    int32_t  exitTo;               // +0x18 menu selection requested on exit
    int8_t   b1c;                  // +0x1c sheet blits done, vs g_nDrawPage_5b7bd4
    int8_t   b1d;                  // +0x1d shutter blits done, vs pageCount
    int8_t   b1e;                  // +0x1e arrow blits done, vs g_nDrawPage_5b7bd4
    uint8_t  b1f;                  // +0x1f zeroed by InitMissionPage
    uint8_t  b20;                  // +0x20 mission last loaded (0xff in Init)
    uint8_t  b21;                  // +0x21 set 1 by InitMissionPage
    uint8_t  state;                // +0x22 the UpdateAndRender state machine
    uint8_t  b23;                  // +0x23 set 5 when a page changes
    uint8_t  hoverId;              // +0x24 hit id from the +0x140 8-bit mask
    uint8_t  hoverPrev;            // +0x25 previous hoverId
    uint8_t  shutterActive;        // +0x26 1 while the shutter strip slides
    uint8_t  shutterDir;           // +0x27 slide direction byte (0xe2 = -30 in Init)
    uint8_t  b28;                  // +0x28 page-flip selector (0/1)
    uint8_t  b29;                  // +0x29 second page-flip selector (0/1)
    char     voiceName[1];         // +0x2a voice file name (File_ResolveAssetPath dst)
    uint8_t  pad2B[0x7f];          // +0x2b..+0xa9 rest of that buffer; size not verifiable
    int16_t  shutterTopOff;        // +0xaa mask header +0xc (low 16 bits)
    int16_t  shutterPos;           // +0xac animated position, clamped -15..0x186
    uint8_t  padAE[6];             // +0xae..+0xb3 (never read; holds b_b4 at +0xb4)
    int32_t  b_b4;                 // +0xb4 zeroed by InitMissionPage
    float    f_b8;                 // +0xb8 180.0 / scaled voice length (0x004fc07e)
    uint8_t  padBC[8];             // +0xbc..+0xc3
    float    f_c4, f_c8, f_cc, f_d0, f_d4, f_d8, f_dc, f_e0;  // +0xc4..+0xe0 open insets
    int32_t  openRect[4];          // +0xe4 left, +0xe8 top, +0xec right, +0xf0 bottom
    int32_t  d_f4, d_f8, d_fc, d_100;    // +0xf4 rect A (surf144 blit source rect)
    int32_t  d_104, d_108, d_10c, d_110; // +0x104 rect B (surf148 blit source rect)
    int32_t  d_114, d_118, d_11c, d_120; // +0x114 rect from the mask header (Init 0x004fb87e)
    void    *obstacles;            // +0x124 ChronicleObstacle list head
    uint32_t h128, h12c, h130, h134;     // +0x128 voice-stream handle block (Sound_Stop arg)
    void    *scriptBuf;            // +0x138 malloc'd mission script
    void    *p13c;                 // +0x13c second malloc'd block (freed, never set here)
    void    *hitMask;              // +0x140 8-bit hit mask (Load8BitMaskImageFromArchive(0))
    void    *surf144, *surf148, *surf14c;  // +0x144 QuickSurfaceCreate(w,h) pages
    CSpriteSurface sprites[11];    // +0x150 ids 0x15,4,6,8,2,0xa,0xc,0x10,0xe,0x12,0x14
};
static_assert(offsetof(CChronicleScreen, missionId) == 0x00, "missionId");
static_assert(offsetof(CChronicleScreen, pageIdx) == 0x08, "pageIdx");
static_assert(offsetof(CChronicleScreen, pageCount) == 0x0c, "pageCount");
static_assert(offsetof(CChronicleScreen, openTick) == 0x10, "openTick");
static_assert(offsetof(CChronicleScreen, cueMs) == 0x14, "cueMs");
static_assert(offsetof(CChronicleScreen, exitTo) == 0x18, "exitTo");
static_assert(offsetof(CChronicleScreen, state) == 0x22, "state");
static_assert(offsetof(CChronicleScreen, hoverId) == 0x24, "hoverId");
static_assert(offsetof(CChronicleScreen, shutterActive) == 0x26, "shutterActive");
static_assert(offsetof(CChronicleScreen, voiceName) == 0x2a, "voiceName");
static_assert(offsetof(CChronicleScreen, shutterTopOff) == 0xaa, "shutterTopOff");
static_assert(offsetof(CChronicleScreen, shutterPos) == 0xac, "shutterPos");
static_assert(offsetof(CChronicleScreen, b_b4) == 0xb4, "b_b4");
static_assert(offsetof(CChronicleScreen, f_b8) == 0xb8, "f_b8");
static_assert(offsetof(CChronicleScreen, f_c4) == 0xc4, "f_c4");
static_assert(offsetof(CChronicleScreen, openRect) == 0xe4, "openRect");
static_assert(offsetof(CChronicleScreen, d_f4) == 0xf4, "d_f4");
static_assert(offsetof(CChronicleScreen, d_114) == 0x114, "d_114");
static_assert(offsetof(CChronicleScreen, obstacles) == 0x124, "obstacles");
static_assert(offsetof(CChronicleScreen, h128) == 0x128, "h128");
static_assert(offsetof(CChronicleScreen, scriptBuf) == 0x138, "scriptBuf");
static_assert(offsetof(CChronicleScreen, hitMask) == 0x140, "hitMask");
static_assert(offsetof(CChronicleScreen, surf144) == 0x144, "surf144");
static_assert(offsetof(CChronicleScreen, surf14c) == 0x14c, "surf14c");
static_assert(offsetof(CChronicleScreen, sprites) == 0x150, "sprites");
static_assert(sizeof(CChronicleScreen) == 0x3e4, "CChronicleScreen size (0x004f949f alloc)");

// 136k chunk-4 audit (session 433): blind verdicts for the Chronicle group. The tested
// four (0x004fafa0, 0x004fb150, 0x004fbaf0, 0x004fbc50) live in st_screens.cpp.
// RE_SELFTEST_SKIP(0x004fadb0): (136k s433) CChronicleScreen_Ctor always calls QuickSurfaceCreate 0x00500bc0 (0x004fae68, 0x004fae81, 0x004fae9a): the callee derefs the DirectDraw device at [0x005fe224] (Ghidra 0x00500bc3 and 0x00500bfc) and calls its surface-creation slot CALL [ECX+0x18] (0x00500c00), NULL in the headless self-test; additionally SpriteSheet_Load3 0x00502f80 (0x004faeaf..0x004faf69) and Load8BitMaskImageFromArchive 0x00500e80 (0x004faf75) load the DAVE archive via PUSH 0x5bc208 (g_chronicleArchive).
// RE_SELFTEST_SKIP(0x004fb3c0): (136k s433) the tail CALL Tooltip_UpdateHover 0x004e90d0 at 0x004fb749 always runs; that function's first CALL 0x00504710 (0x004e90f2) unconditionally does MOV ECX,[0x005b7e50] + CALL 0x004ff140 (0x0050475d-0x00504764) which faults with the NULL font manager of a headless start (the blocker that made 0x004f99c0 a skip in session 432); the hover arms also call CursorGallery_SetCursorStyle 0x004e7030, CSpriteSurface_BlitTransparentTo 0x00503550 and SoundPlayChannel 0x005220f0.
// RE_SELFTEST_SKIP(0x004fb790): (136k s433) the unconditional CALL RenderPageContent 0x004fbed0 at 0x004fb8e0 starts with MOV ECX,[0x005b7e50] + CALL 0x004ff140 (0x004fbed8, 0x004fbee1) - faults with the NULL font manager (Q59 fixture pending); the 0x004fb8d8 CALL 0x004fbdc0 needs the file/VFS state of the skip below, and the 0x004fb8de push [ESI+EDX*4+0x144] needs QuickSurfaceCreate results.
// RE_SELFTEST_SKIP(0x004fbdc0): (136k s433) File_ResolveAssetPath 0x004d3f90 (0x004fbe21) and VFS_Open 0x004dbcf0 (0x004fbe40, thiscall on [0x005eaec0]) are unconditional and the failed-open arm CALLs Explore_FatalErrorExit 0x004ad770 (0x004fbe50); the file read walks the CVirtualFile vtable slots CALL [EAX+0x10] Seek, [EDX+0xc] GetPos, [EDX+0x20] Read (0x004fbe5d, 0x004fbe64, 0x004fbe71, 0x004fbe8b) over a real .scr file.

// I26 chunk-2 chronicle bodies: they call each other in a cycle, so every one is
// declared before the definitions below (which follow the encyclopedia block).
CChronicleScreen *__attribute__((thiscall)) CChronicleScreen_Ctor(CChronicleScreen *self);
void __attribute__((thiscall)) CChronicleScreen_Dtor(CChronicleScreen *self);
void __attribute__((thiscall)) CChronicleScreen_UpdateAndRender(CChronicleScreen *self);
void __attribute__((thiscall)) CChronicleScreen_ProcessButtonsAndNavigation(CChronicleScreen *self);
void __attribute__((thiscall)) CChronicleScreen_InitMissionPage(CChronicleScreen *self);
int  __attribute__((thiscall)) CChronicleScreen_StepOpenTransition(CChronicleScreen *self);
void __attribute__((thiscall)) CChronicleScreen_AnimateShutterAndRenderOverlay(CChronicleScreen *self, void *dstSurface);
void __attribute__((thiscall)) CChronicleScreen_LoadMissionScriptData(CChronicleScreen *self);
void __attribute__((thiscall)) CChronicleScreen_RenderPageContent(CChronicleScreen *self, void *pageSurface);
void __attribute__((thiscall)) CChronicleScreen_RenderPageEmbeddedImage(CChronicleScreen *self, void *pageSurface, const uint8_t *rec, int32_t *pConsumed);
void __attribute__((thiscall)) CChronicleScreen_RenderPageWrappedTextBlock(CChronicleScreen *self, void *pageSurface, const uint8_t *rec, int32_t *pConsumed);
void __attribute__((thiscall)) CChronicleScreen_RenderWordAroundImageBoxes(CChronicleScreen *self, const char *word, int32_t *pCurX, int32_t *pCurY, const int32_t *bounds, void *pageSurface);
void __attribute__((thiscall)) CChronicleScreen_UpdateDebugMissionJumpModal(CChronicleScreen *self);

// ---------------------------------------------------------------------------
// Globals.  Every original-global name used by this TU lives in
// src/data/globals.h (D10 task 2026-11-01); included via sprite.h and directly
// below.  Only the unit-record scan END constant stays here: 0x005898f6 is a
// one-past-end loop bound, not a .data/.bss object, so data_symbols.py does not
// list it.
// ---------------------------------------------------------------------------
#define g_unitTypeScanEnd        ((uintptr_t)0x005898f6)

// ---------------------------------------------------------------------------
// External callees.  Where another file already names a function at one of
// these addresses, the macro here uses that same name - menu.cpp,
// menu_widgets.h and fastmouse.cpp are the source of the canonical names; the
// repo rule is one name per address.  The five yard-screen functions of later
// I25 chunks are called through their VAs so this file links on its own.
// ---------------------------------------------------------------------------
#define Fortress_RebuildAllActiveMeshes         RE_FUNC(void (__cdecl *)(void), 0x430a40) // H1: was CFortress_RebuildAllActiveMeshes
#define CFortress_UpgradeFloatstone              RE_FUNC(void (__thiscall *)(void *), 0x435d00)
#define CFortress_DowngradeFloatstone            RE_FUNC(void (__thiscall *)(void *), 0x435de0)
#define CFortress_CanDowngradeFloatstone         RE_FUNC(int (__thiscall *)(void *), 0x43ad40)
#define CFortress_PruneUnfortifiedPerimeterHexes RE_FUNC(void (__thiscall *)(void *), 0x43b4f0)
#define CUiTreeNode_RebuildFortBuildTree         RE_FUNC(void (__thiscall *)(void *, void *, int), 0x47f7d0)
// REBUILT at I89 chunk 6 (world.cpp, 0x0048cf80): alias -> prototype; the calls
// at :723/:825 link to the rebuilt body directly. One reg arg (ECX = mode).
void __attribute__((fastcall)) Viewport_ConfigureUnitPreviewViewport(int32_t mode);
#define CCameraController_SnapToTargetFortress   RE_FUNC(void (__thiscall *)(void *), 0x4adf50) // this = *0x5bde80
#define CCameraController_InitDefaultUnitSelections RE_FUNC(void (__thiscall *)(void *), 0x4afe60)
#define CFogTableManager_SetFogParametersIfChanged RE_FUNC(void (__thiscall *)(void *, int, float, float), 0x4d4e30) // RET 0xc
// mouse state: fastmouse.cpp owns these addresses, the calls land on its rebuilds
// Review 1126 #50 verified: the whole body 0x004e1730..0x004e1738 is
// MOV AL,[0x005ee770] / AND EAX,0x10 / RET - it never reads ECX or the stack, although
// call sites load ECX=0x005b9cdc first (0x004fb739 `b9 dc 9c 5b 00`, 0x0050d719, 0x0050d77f).
#define FM_IsLeftDown                            RE_FUNC(int (__cdecl *)(void), 0x4e1730)
#define FM_GetLeftPress                          RE_FUNC(int (__thiscall *)(void *, uint32_t *, int32_t *, int32_t *), 0x4e1760) // out ptrs nullable, RET 0xc
#define FM_ClearMouse                            RE_FUNC(int (__cdecl *)(void), 0x4e19e0)
#define CursorGallery_SetCursorStyle             RE_FUNC(void (__thiscall *)(void *, int), 0x4e7030) // RET 4
// menu.cpp owns 0x4e90d0: fastcall(id ECX, forceHide EDX, text, bounds *) RET 8
#define Tooltip_UpdateHover                      RE_FUNC(int32_t (__fastcall *)(int32_t, int32_t, const char *, const int32_t *), 0x4e90d0)
#define ShowOkCancelModalDialog                  RE_FUNC(void (__fastcall *)(const char *, int, void (*)(char)), 0x4fd410) // RET 4
#define CFontManager_SelectAndLoadFont           RE_FUNC(uint8_t (__thiscall *)(void *, uint8_t), 0x4ff140)   // RET 4
#define CFontManager_DrawTextLine                RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *, void *, int, int, int, int), 0x004ffc10) // H1 body normalized; RET 0x18
#define CFontManager_DrawVerticalTextCentered    RE_FUNC(void (__thiscall *)(void *, char *, void *, int, int), 0x5000b0)
#define CFontManager_DrawVerticalTextBottomAligned RE_FUNC(void (__thiscall *)(void *, char *, void *, int, int), 0x500240)
#define CFontManager_GetStringWidth              RE_FUNC(int (__thiscall *)(void *, const char *), 0x500550) // RET 4
#define QuickSurfaceCreate                       RE_FUNC(void *(__fastcall *)(int, int), 0x500bc0) // ECX=w EDX=h
#define Load8BitMaskImageFromArchive             RE_FUNC(void *(__fastcall *)(int, void *), 0x500e80) // ECX=id EDX=archive
#define CSpriteSurface_Ctor                      RE_FUNC(CSpriteSurface *(__thiscall *)(CSpriteSurface *), 0x502ef0)
#define CSpriteSurface_Dtor                      RE_FUNC(void (__thiscall *)(CSpriteSurface *), 0x502f30)
#define SpriteSheet_Load3                        RE_FUNC(int (__thiscall *)(CSpriteSurface *, int, uint32_t, int), 0x502f80) // RET 0xc
#define CSpriteSurface_ReleaseSurface            RE_FUNC(void (__thiscall *)(CSpriteSurface *), 0x503500)
#define CSpriteSurface_BlitTransparentTo         RE_FUNC(void (__thiscall *)(CSpriteSurface *, void *), 0x503550) // RET 4
#define CAnimatedSprite_Init                     RE_FUNC(void (__thiscall *)(CAnimatedSprite *), 0x5035f0)
// M127d-4: 0x00503610 holds E9 DB 02 00 00 = JMP 0x005038f0 (asm.py 2026-11-15); the old
// CAnimatedSprite_dtor macro (RE_FUNC 0x00503610) is gone - call sites use the
// CAnimatedSprite_ReleaseAllFrames macro below (0x005038f0, rebuilt in sprite.cpp).
#define CAnimatedSprite_LoadFramesFromArchive    RE_FUNC(int (__thiscall *)(CAnimatedSprite *, uint32_t, uint32_t, uint32_t, int, int, int), 0x503620) // RET 0x18
#define CAnimatedSprite_ReleaseAllFrames         RE_FUNC(void (__thiscall *)(CAnimatedSprite *), 0x5038f0)
#define CAnimatedSprite_BlitCurrentFrame         RE_FUNC(void (__thiscall *)(CAnimatedSprite *, void *), 0x503ae0)
#define CAnimatedSprite_AdvanceFrameFixedPoint   RE_FUNC(void (__thiscall *)(CAnimatedSprite *, uint32_t), 0x503d90)
#define CAnimatedSprite_SetFrameIndex            RE_FUNC(void (__thiscall *)(CAnimatedSprite *, int), 0x503e30)
#define CFileDialogScreen_Construct                          RE_FUNC(void *(__thiscall *)(void *, int, const char *, int, int), 0x504ed0) // RET 0x10
#define SoundPlayChannel                          RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0) // RET 4
#define CDRom_ReverifySetupFiles                 RE_FUNC(void (__cdecl *)(void), 0x522e80)
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#define CRT_unlink crt_remove  // M124i bridge (was RE_FUNC at 0x005287b0)
// externals first needed by the last I25 chunk (0x004f8200..0x004f8bc0); all
// addresses/conventions seen in decomp/strat_all.asm this session.  Where another
// file owns the name (menu.cpp, fortfile.cpp, menu_widgets.cpp/.h) the macro uses
// that same name - one name per address.
#define File_ResolveAssetPath    RE_FUNC(void (__fastcall *)(char *out_path, const char *filename, const void *search_paths, const void *extensions), 0x4d3f90) // RET 8 (menu_widgets.h:515)
#define Fortress_SaveFortFile    RE_FUNC(char (__thiscall *)(void *, const char *), 0x42a520)   // fortfile.cpp: rebuilt, the call lands on it
#define Fortress_NormalizePower  RE_FUNC(void (__thiscall *)(void *), 0x43b9e0)                 // fortfile.cpp:88
#define CFortress_Shutdown       RE_FUNC(void *(__thiscall *)(void *), 0x42d870)                // menu.cpp:387 (RET 0, returns this)
#define CFortress_InitFromSpawn  RE_FUNC(void (__thiscall *)(void *, void *spawnParams, float, int), 0x42cf50) // menu.cpp:388 (RET 0xc)
#define CFortress_CalculateTotalPointCost RE_FUNC(int (__thiscall *)(void *), 0x43bc90)         // RET 0
#define CDaveArchive_OpenAndReadDirectory RE_FUNC(void (__fastcall *)(void *path, void *archive), 0x4fd830) // ECX/EDX, RET 0
#define Explore_LoadUnitData     RE_FUNC(void (__cdecl *)(void), 0x4a7040)                      // menu.cpp:402
#define CDirtyRectTracker_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004feb80)  // menu.cpp:2248 (RET 4, returns this)
// (0x4fa1f0 PopulateUnitCategoryLists was an RE_FUNC here; the M041 chunk-1
// rebuild below replaces it - call the C function via the forward decl.)
// New externals for chunk 1; every convention checked against the call sites in
// decomp/strat_all.asm this session (push counts + RET n at the callee).
#define CDaveArchive_FreeAllLoadedChunks      RE_FUNC(void (__thiscall *)(void *), 0x004fe570)            // RET 0 (0x004f9237/3c/46, no cleanup)
#define CDirtyRectTracker_RestoreDirtyRectsFromSurface RE_FUNC(void (__thiscall *)(void *, void *, uint8_t), 0x004fee80) // RET 8 (0x004f93f4 two pushes)
#define RenderMainMenuScreen                  RE_FUNC(void (__thiscall *)(void *), 0x00509350)            // RET 0 (0x004f94f7; ECX=backbuffer)
#define CMainMenuBackground_ResetState        RE_FUNC(void (__thiscall *)(void *), 0x00508fb0)            // menu.cpp:2256 (RET 0 at 0x004f9506)
#define ResetAllMainMenuButtons               RE_FUNC(void (__cdecl *)(void), 0x00509f80)                 // menu.cpp:2259 (cdecl, no args at 0x004f94ec)
// (0x004fadb0 CChronicleScreen_Constructor was an RE_FUNC here; the I26 chunk-2
// rebuild below replaces it - the call at 0x004f94ad binds to the C function.)
#define UnitDef_FormatStatLineByIndex         RE_FUNC(int (__fastcall *)(void *unit, int statIdx, char *outBuf, const void *fmtTable), 0x00477980) // ECX/EDX, RET 8 (0x004faa1b)
#define CFontManager_DrawWrappedTextBox          RE_FUNC(void (__thiscall *)(void *, char *text, void *surface, RECT bounds, int flags), 0x00500370) // RECT by value (SUB ESP,0x10+copy); RET 0x1c (0x00500545)
// Tooltip_DestroyHover: rebuilt body lives in menu.cpp (RE_REPLACE_SIG at
// menu.cpp:2525); calling the VA lands on that rebuild.
#define Tooltip_DestroyHover                  RE_FUNC(void (__cdecl *)(void), 0x004e90a0)
// menu_widgets.h:677 text (0x4f2370, ECX); Cleanup calls it unconditionally.
extern void __attribute__((fastcall)) FreeStringTableResource(char ***table);
// menu.cpp:2249/2258 (one name per VA); call sites 0x004f9275 (ECX=tracker, RET 0)
// and 0x004f94e7/0x004fa17d/0x004fa528 (PUSH 0; page byte; RECT*; RET 0xc).
#define CDirtyRectTracker_Destruct   RE_FUNC(void (__thiscall *)(void *), 0x004fec50) // RET 0
#define CDirtyRectTracker_AddDirtyRect RE_FUNC(void (__thiscall *)(void *, RECT *, uint8_t, int), 0x004fed10) // RET 0xc
// CRT clock(): called at 0x004f9b5b/0x004f9b84 (no pushes, no ADD ESP -> cdecl, no args).
#define CRT_clock crt_clock  // M124i bridge (was RE_FUNC at 0x0052a020)
// rebuilt in menu_widgets.cpp (RE_REPLACE_SIG at 0x4f2150), global symbol; the
// prototype mirrors menu_widgets.h:676 so the call links straight onto the rebuild.
extern char ***__attribute__((fastcall)) LoadStringTableResource(int sectionId);

// ---- externals for the I26 chunk-2 chronicle functions (session 73). Every
// convention below was read off the call sites in decomp/strat_all.asm this
// session: push counts at the site plus the absence/presence of ADD ESP after
// the CALL give the RET n.
#define Load16BitImageFromArchive      RE_FUNC(void *(__fastcall *)(int imageId, void *archive), 0x00500f40) // ECX=id EDX=archive, RET 0 (0x004fc0e4: CALL right after MOV EDX, no ADD ESP)
#define LockSurfaceAndGetBits          RE_FUNC(void *(__fastcall *)(void *surface), 0x00500b40)              // ECX=surface, no pushes, RET 0 (0x004fc17a/7f)
#define BlendImageFeatherEdgesOntoSurface RE_FUNC(void (__fastcall *)(void *dst, void *src, const RECT *box, float alpha), 0x00501300) // renamed from BlitSurfaceScaled (I29): ECX/EDX + 2 pushes, no ADD ESP -> RET 8 (0x004fc293/98); rebuilt in image_util.cpp
#define CTacticalMapScreen_LoadWorldMapBackground RE_FUNC(void (__thiscall *)(void *terrain), 0x0050cae0)     // RET 0 (0x004fb369, no pushes/ADD)
// 0x004fc570 CChronicleScreen_UpdateDebugMissionJumpModal is rebuilt in I26 chunk 3
// (below, after InitMissionPage); its original call site 0x004fb30c binds to the C
// function through the forward declaration at the chronicle forward-decl block.
#define Sound_Stop                     RE_FUNC(int (__thiscall *)(void *sndMgr, void *pStream), 0x00520a60)   // RET 4 (0x004fb462 one push, no ADD)
#define Sound_DestroyStream            RE_FUNC(int (__thiscall *)(void *sndMgr, void *pStream), 0x00520bb0)   // RET 4 (0x004fb46e)
#define SoundWavLength                 RE_FUNC(uint32_t (__thiscall *)(void *sndMgr, char *name), 0x00521e90) // RET 4 (0x004fc062, no ADD ESP)
#define CTextInputBuffer_Clear         RE_FUNC(void (__thiscall *)(void *buf), 0x004e3f40)                   // RET 0 (0x004fb8b4)
// menu.cpp:2177 (ECX = message, no pushes -> RET 0), call site 0x004fbe50.
#define Explore_FatalErrorExit         RE_FUNC(void (__fastcall *)(const char *msg), 0x4ad770)
#define VFS_Open                       RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x4dbcf0) // H1: was VFS_Open; RET 0x10 (0x004fbe40, 4 pushes)
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)      // RET 4 (0x004fbea6)
#define CVirtualFile_NotifyReadCallbacks RE_FUNC(void (__fastcall *)(void *file, int32_t bytesRead), 0x4de290) // ECX/EDX, RET 0 (0x004fbe92)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // 0x004fbe75 (PUSH + ADD ESP,4)
// New externals for I26 chunk 3 (0x004fc570 body, session 74); every convention
// read off the call sites inside the 0x004fc570 asm window seen this session.
#define CTextInputBuffer_SetMaxLength  RE_FUNC(void (__thiscall *)(void *buf, int maxLen), 0x004e3f80) // RET 4 (0x004fc758: ECX=buf, PUSH 2, no ADD ESP)
#define CRT_atoi crt_atoi  // M124i bridge (was RE_FUNC at 0x00528e60)  // // 0x004fc5b4-004fc5bf PUSH/CALL/ADD ESP,4; crt_atoi (0x00528e60) size 14 wraps _atol (0x00528dc0) ("Standard CRT atoi(str) wrapper", AI index part_14-16); name kept from M063_reply_s4
#define ConvertColor1555ToNative16Bit  RE_FUNC(uint32_t (__fastcall *)(uint32_t), 0x00500d80)          // ECX=colour1555, plain RET (c3 at 0x00500dd5); same macro/prototype as menu.cpp:2227; the PUSH 0x1 at 0x004fc8cb belongs to Draw16BitOutlineBox, not to this call
#define Draw16BitOutlineBox            RE_FUNC(void (__fastcall *)(void *surface, uint16_t colour16, RECT rect, int mode), 0x00501a00) // ECX=surface EDX=colour16, RECT by value (16B) + mode; RET 0x14 (c2 14 00 at 0x00501be7), no ADD ESP at 0x004fc8ff

// members that are used before their definition below
void __attribute__((thiscall)) CFortYardScreen_InitBackgroundSurfaceAndState(CFortYardScreen *self);
void __attribute__((thiscall)) CFortYardScreen_RenderCostDeltaPreview(CFortYardScreen *self, int delta);
void __attribute__((thiscall)) CFortYardScreen_DowngradeFortressClass(CFortYardScreen *self);
void __attribute__((thiscall)) CFortYardScreen_LoadFortressFileIntoYard(CFortYardScreen *self, const char *filename);
int  __attribute__((thiscall)) CFortYardScreen_SaveFortressFileFromYard(CFortYardScreen *self, const char *fortName, const char *filePath);
void __attribute__((thiscall)) CFortYardScreen_RecalculateResourceAllocations(CFortYardScreen *self);
void __attribute__((thiscall)) CFortYardScreen_ResetToBlankProtoFort(CFortYardScreen *self);

// ============================================================================
// 128-fix-12a: the six CFortYardScreen modal OK/Cancel callbacks (LAB_ code at
// 0x004f8830..0x004f89b0, NOT function entries -> check_hooks rule (a) forbids
// RE_REPLACE here; rebuilt standalone-only, asm read THIS session via
// tools/scripts/asm.py dumps, complete for every body). All six are invoked
// through the dialogs.cpp ModalCallback shape (fastcall, ECX = answer, the
// gate reads CL: 1/2 from the OkCancel dialog; RET 0). The screen is
// g_pGameModeState_5b78d0 (ESI/EAX reload in every body, NO NULL guard - the
// original faults on a store through it; kept).
// ============================================================================
#ifdef STRAT_STANDALONE
// screens.cpp:1672 (0x004f85f0, hooked) - callee of 0x004f8880; MOVSX EAX,byte
// [ESP+4] (sig "0fbe442404") -> only the low byte of the pushed dword matters,
// the 3 upper ECX bytes of the original (004f8881 MOV byte [ESP],CL over a
// PUSHed ECX) are caller residue that is never read.
void __attribute__((thiscall)) CFortYardScreen_ConfirmDecreaseTechLevelCallback(CFortYardScreen *self, char result);

static void __attribute__((fastcall)) FortYardScreen_ModalCallback_004f8830(uint32_t uCode) {
    // 004f8830-7d: gate MOVSX CL: answer==1 -> RET, ==2 -> body.
    if ((uint8_t)uCode != 2)
        return;
    CFortYardScreen *scr = (CFortYardScreen *)g_pGameModeState_5b78d0;  // 004f8834, unguarded
    void *dlg = Mem_Alloc(0x530);                     // 004f8840-4a (0x00523420 bridge)
    if (dlg != nullptr) {                             // 004f884d JZ 004f886e
        // 004f8851-63: PUSH 4/0/"for"/0; ECX=dlg; CALL 0x00504ed0; MOV [0x005b7a80],EAX
        g_pFileDialog = CFileDialogScreen_Construct(dlg, 0, (char *)kStrForExt_56c678, 0, 4);
    } else {
        g_pFileDialog = nullptr;                      // 004f886e MOV [0x005b7a80],0
    }
    scr->m_activeState = 2;                           // 004f8868 / 004f8878 MOV byte [ESI+0x14],2
}

static void __attribute__((fastcall)) FortYardScreen_ModalCallback_004f8880(uint32_t uCode) {
    // 004f8880-96: no gate; the answer byte goes to the thiscall callee's stack
    // argument (see prototype note above).
    CFortYardScreen_ConfirmDecreaseTechLevelCallback(
        (CFortYardScreen *)g_pGameModeState_5b78d0, (char)uCode);  // ECX=[0x005b78d0] 004f8889, unguarded
}

static void __attribute__((fastcall)) FortYardScreen_ModalCallback_004f88a0(uint32_t uCode) {
    // 004f88a0-ef: MOVSX gate (answer==2 body, else RET).
    if ((uint8_t)uCode != 2)
        return;
    CFortYardScreen *scr = (CFortYardScreen *)g_pGameModeState_5b78d0;  // 004f88a0, unguarded
    uint8_t t = scr->m_commandTier;                   // 004f88ae MOV CL,[0x11d]
    scr->m_fortPointsCurrent += scr->m_commandUpgradeCost[(int8_t)t];  // 004f88b5-be ([0x130+MOVSX*4], [0x164])
    scr->m_commandTier = (uint8_t)(t - 1);            // 004f88c7 DEC CL / 004f88cf byte store (wraps)
    CFortress_DowngradeFloatstone((void *)*(uint32_t *)g_pCameraController_5bde80); // 004f88d5-dc, unguarded
    SoundPlayChannel(g_SoundMgr_5b78c8, 0x1e);        // 004f88e1-e9 (0x005220f0)
}

static void __attribute__((fastcall)) FortYardScreen_ModalCallback_004f88f0(uint32_t uCode) {
    // 004f88f0-99: MOVSX gate (answer==2 body). The "class tier down confirmed"
    // path: mirrors CFortYardScreen_DowngradeFortressClass (screens.cpp:1449)
    // but reads the caps pair 0x00546340/0x00546344 = caps[idx]/caps[idx+1]
    // directly (g_budgetTierCap, globals.h:1110).
    if ((uint8_t)uCode != 2)
        return;
    CFortYardScreen *scr = (CFortYardScreen *)g_pGameModeState_5b78d0;  // 004f88f4, unguarded
    scr->m_pointAnimDown = 1;                         // 004f8908 MOV byte [ESI+0x120],1
    void *fort = (void *)*(uint32_t *)g_pCameraController_5bde80;       // 004f890f-1b EDI, unguarded
    SoundPlayChannel(g_SoundMgr_5b78c8, 0x1e);        // 004f8914-20
    uint8_t t = scr->m_classTier;                     // 004f8925 MOV BL,[ESI+0x119]
    uint8_t tNew = (uint8_t)(t - 1);                  // 004f892b DEC BL (byte wrap, kept)
    scr->m_classTier = tNew;                          // 004f892f MOV byte [ESI+0x119],BL
    int idx = (int8_t)tNew;                           // 004f8935 MOVSX EAX,CL / SHL 2
    const int32_t *caps = &g_budgetTierCap;           // 004f893b/41: [0x00546340..] & [0x00546344..]
    scr->m_classBtnState2 = 2;                        // 004f8951 MOV byte [ESI+0x11b],2 (before the 0x16c store)
    scr->m_fortPointsDelta += caps[idx] - caps[idx + 1]; // 004f8947-58 (EDX-EBX; [ESI+0x16c])
    *(uint8_t *)((uint8_t *)fort + 0x1d79) = tNew;    // 004f895e MOV CL,[EDI+0x1d79]... store CL=BL
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0043ba70)(fort); // 004f8964-66 CFortress_EnforceBudgetTierCap
    // 004f896b-79: FLD float [fort+0x1d74]; CALL _ftol (0x005283d0: trunc toward
    // zero -> EDX:EAX); DEC AL is a BYTE decrement of the low byte only; store AL.
    int32_t vTrunc = (int32_t)*(float *)((uint8_t *)fort + 0x1d74);
    scr->m_techLevel = (uint8_t)((uint8_t)vTrunc - 1u); // 004f8979 MOV byte [ESI+0x11c],AL
    // 004f897f-92: def = *(*(fort+0xbc)+0x54c); DL = [def+0x48]; DL -= 8 -> m_commandTier.
    void *objBC = *(void **)((uint8_t *)fort + 0xbc);
    void *def = *(void **)((uint8_t *)objBC + 0x54c);
    scr->m_commandTier = (uint8_t)(*(uint8_t *)((uint8_t *)def + 0x48) - 8u);
}

static void __attribute__((fastcall)) FortYardScreen_ModalCallback_004f89a0(uint32_t uCode) {
    // 004f89a0-ad: CMP CL,2 (plain byte, no MOVSX); m_activeState = 3 ("leaving").
    if ((uint8_t)uCode == 2)
        ((CFortYardScreen *)g_pGameModeState_5b78d0)->m_activeState = 3; // 004f89aa, unguarded
}

static void __attribute__((fastcall)) FortYardScreen_ModalCallback_004f89b0(uint32_t uCode) {
    // 004f89b0-bb: CMP CL,2; tail-JMP 0x004f8700 = ResetToBlankProtoFort (screens.cpp:1708).
    if ((uint8_t)uCode == 2)
        CFortYardScreen_ResetToBlankProtoFort((CFortYardScreen *)g_pGameModeState_5b78d0); // unguarded
}
#define kFortYardModalCallback_004f8830 ((void (*)(char))&FortYardScreen_ModalCallback_004f8830)
#define kFortYardModalCallback_004f8880 ((void (*)(char))&FortYardScreen_ModalCallback_004f8880)
#define kFortYardModalCallback_004f88a0 ((void (*)(char))&FortYardScreen_ModalCallback_004f88a0)
#define kFortYardModalCallback_004f88f0 ((void (*)(char))&FortYardScreen_ModalCallback_004f88f0)
#define kFortYardModalCallback_004f89a0 ((void (*)(char))&FortYardScreen_ModalCallback_004f89a0)
#define kFortYardModalCallback_004f89b0 ((void (*)(char))&FortYardScreen_ModalCallback_004f89b0)
#else
#define kFortYardModalCallback_004f8830 RE_FUNC(void (*)(char), 0x004f8830)
#define kFortYardModalCallback_004f8880 RE_FUNC(void (*)(char), 0x004f8880)
#define kFortYardModalCallback_004f88a0 RE_FUNC(void (*)(char), 0x004f88a0)
#define kFortYardModalCallback_004f88f0 RE_FUNC(void (*)(char), 0x004f88f0)
#define kFortYardModalCallback_004f89a0 RE_FUNC(void (*)(char), 0x004f89a0)
#define kFortYardModalCallback_004f89b0 RE_FUNC(void (*)(char), 0x004f89b0)
#endif

// I26 chunk-1 encyclopedia bodies (defined after the CEncyclopediaScreen ctor):
// it calls Populate at 0x004f8fa4 and ProcessInput calls HandleUnitListInput.
void __attribute__((thiscall)) CEncyclopediaScreen_Cleanup(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_UpdateAndRender(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_InitTransitionAndCategoryTab(CEncyclopediaScreen *self);
int  __attribute__((thiscall)) CEncyclopediaScreen_StepOpenTransition(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_HitTestMaskAtCursor(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_ProcessInputAndCategoryTabs(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_PopulateUnitCategoryLists(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_RenderUnitListBox(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_HandleUnitListInput(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_RenderUnitStatsTable(CEncyclopediaScreen *self);
void __attribute__((thiscall)) CEncyclopediaScreen_RenderUnitDescriptionAndSprite(CEncyclopediaScreen *self);
void *__attribute__((thiscall)) ClearByteAtOffset3C(void *self);

// ---------------------------------------------------------------------------
// 0x004f5320 __thiscall(self), RET 0.  Constructs the yard screen: 25 sprites,
// 7 animated meters, two hit masks, the offscreen background, the cost tables.
// ---------------------------------------------------------------------------
CFortYardScreen * __attribute__((thiscall)) CFortYardScreen_Ctor(CFortYardScreen *self) {
    for (int i = 0; i < 25; i++)
        CSpriteSurface_Ctor(&self->m_sprites[i]);
    for (int i = 0; i < 7; i++)
        CAnimatedSprite_Init(&self->m_animatedSprites[i]);

    // 0x2b is the yard backdrop, 0x46-0x48 the meter frames, then the 15 button
    // sprites (odd ids) from the yard archive.
    SpriteSheet_Load3(&self->m_sprites[0], 0x2b, (uint32_t)(uintptr_t)g_yardArchive,0);
    SpriteSheet_Load3(&self->m_sprites[1], 0x46, (uint32_t)(uintptr_t)g_yardMetersArchive, 0);
    SpriteSheet_Load3(&self->m_sprites[2], 0x47, (uint32_t)(uintptr_t)g_yardMetersArchive, 0);
    SpriteSheet_Load3(&self->m_sprites[3], 0x48, (uint32_t)(uintptr_t)g_yardMetersArchive, 0);
    for (int i = 0; i < 15; i++)
        SpriteSheet_Load3(&self->m_sprites[4 + i], 1 + i * 2, (uint32_t)(uintptr_t)g_yardArchive,0);

    // 10 frames each, taken from the meters archive at base ids 0, 10, 0x14, .. 0x3c.
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[0], 0x00, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[1], 0x0a, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_SetFrameIndex(&self->m_animatedSprites[1], 1);
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[2], 0x14, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_SetFrameIndex(&self->m_animatedSprites[2], 3);
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[3], 0x1e, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_SetFrameIndex(&self->m_animatedSprites[3], 5);
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[4], 0x28, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_SetFrameIndex(&self->m_animatedSprites[4], 7);
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[5], 0x32, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_SetFrameIndex(&self->m_animatedSprites[5], 9);
    CAnimatedSprite_LoadFramesFromArchive(&self->m_animatedSprites[6], 0x3c, (uint32_t)(uintptr_t)g_yardMetersArchive, 10, 1, 0, 0);
    CAnimatedSprite_SetFrameIndex(&self->m_animatedSprites[6], 0);

    for (int i = 0; i < 6; i++)
        SpriteSheet_Load3(&self->m_sprites[19 + i], 0x1f + i * 2, (uint32_t)(uintptr_t)g_yardArchive,0);

    self->m_hitMask1 = Load8BitMaskImageFromArchive(0x2e, g_yardArchive);   // 0x4f574c ECX=0x2e
    self->m_hitMask2 = Load8BitMaskImageFromArchive(0x2f, g_yardArchive);
    self->m_offscreenSurf = QuickSurfaceCreate(g_nScreenWidth_5b75e0, g_nScreenHeight_5b7834); // fastcall ECX=w, EDX=h

    self->m_fortressParam15 = 0;
    self->m_commandUpgradeCost[0] = 0;
    self->m_commandUpgradeCost[1] = 30000;
    self->m_commandUpgradeCost[2] = 35000;
    self->m_commandUpgradeCost[3] = 45000;
    self->m_commandUpgradeCost[4] = 75000;
    self->m_techUpgradeCost[0] = 0;
    self->m_techUpgradeCost[1] = 6000;
    self->m_techUpgradeCost[2] = 9000;
    self->m_techUpgradeCost[3] = 10000;
    self->m_techUpgradeCost[4] = 20000;
    self->m_techUpgradeCost[5] = 35000;
    self->m_techUpgradeCost[6] = 50000;
    self->m_techUpgradeCost[7] = 70000;
    self->m_techLevel = 0;
    self->m_commandTier = 0;

    CFortYardScreen_InitBackgroundSurfaceAndState(self);
    self->m_activeState = 1;
    return self;
}
// RE_SELFTEST_SKIP(0x004f5320): the Ctor loads the DAVE yard archives - 25 CALL
// 0x00502f80 (SpriteSheet_Load3, e.g. 0x004f548b), 7 CALL 0x00503620, 2 CALL 0x00500e80
// (Load8BitMaskImageFromArchive), QuickSurfaceCreate 0x00500bc0 (DirectDraw) and a
// tail CALL 0x004f5b10; the fixture needed is the archive + DirectDraw state.
RE_REPLACE_SIG(0x004f5320, CFortYardScreen_Ctor, "screens", "5355568bf1");

// ---------------------------------------------------------------------------
// 0x004f5830 __thiscall(self), RET 0.  Releases everything the Ctor built.
// Sprite 3 owns no surface of its own, so it is skipped - 18 ReleaseSurface
// calls, not 25.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_Dtor(CFortYardScreen *self) {
    for (int i = 0; i < 3; i++)
        CSpriteSurface_ReleaseSurface(&self->m_sprites[i]);
    for (int i = 4; i < 19; i++)
        CSpriteSurface_ReleaseSurface(&self->m_sprites[i]);

    if (self->m_offscreenSurf) {
        typedef int (__stdcall *ReleaseFn)(void *);
        ReleaseFn release = *(ReleaseFn *)(*(uintptr_t *)self->m_offscreenSurf + 0x8);
        release(self->m_offscreenSurf);
        self->m_offscreenSurf = nullptr;
    }

    for (int i = 0; i < 7; i++)
        CAnimatedSprite_ReleaseAllFrames(&self->m_animatedSprites[i]);

    if (self->m_hitMask1) {
        Mem_Free(self->m_hitMask1);
        self->m_hitMask1 = nullptr;
    }
    if (self->m_hitMask2) {
        Mem_Free(self->m_hitMask2);
        self->m_hitMask2 = nullptr;
    }

    for (int i = 6; i >= 0; i--)
        CAnimatedSprite_ReleaseAllFrames(&self->m_animatedSprites[i]); // 0x00503610 thunk -> 0x005038f0
    for (int i = 24; i >= 0; i--)
        CSpriteSurface_Dtor(&self->m_sprites[i]);
}
RE_REPLACE_SIG(0x004f5830, CFortYardScreen_Dtor, "screens", "83ec085355");

// ---------------------------------------------------------------------------
// 0x004f5b10 __thiscall(self), RET 0.  Colour-fills the offscreen background,
// blits the static yard UI into it and sets the starting resource ratios.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_InitBackgroundSurfaceAndState(CFortYardScreen *self) {
    uint32_t bltFx[26];
    memset(bltFx, 0, sizeof(bltFx));
    bltFx[0] = 100;   // DDBLTFX dwSize

    typedef int (__stdcall *BltFn)(void *, void *, void *, void *, uint32_t, void *);
    BltFn blt = *(BltFn *)(*(uintptr_t *)self->m_offscreenSurf + 0x14); // IDirectDrawSurface2::Blt
    blt(self->m_offscreenSurf, g_pScreenRect_5b9e60, nullptr, nullptr, 0x01000400, bltFx);

    // Integer /10 (IMUL 0x66666667 magic) into [ESP+8], then FILD->FSTP dword: one float
    // rounding per field (0x004f5b62..0x004f5bde). Width/height are MOVSX word loads
    // (0x004f5b6c/0x004f5bbd); the g_nScreenWidth/Height macros are already int16_t
    // (globals.h:876/879). The +,- lines keep 80-bit FILD intermediates:
    // FILD dword [0x005b7874] FSUB/FADD dword [ESI+..] FSTP dword (0x004f5be4..0x004f5c3b).
    self->m_uiBoundsX0 = (long double)(g_CursorX_5b7874 / 10);
    self->m_uiBoundsX2 = (long double)((g_nScreenWidth_5b75e0 - g_CursorX_5b7874) / 10);
    self->m_uiBoundsY0 = (long double)(g_CursorY_5b7878 / 10);
    self->m_uiBoundsY2 = (long double)((g_nScreenHeight_5b7834 - g_CursorY_5b7878) / 10);
    self->m_uiBoundsX1 = (long double)g_CursorX_5b7874 - self->m_uiBoundsX0;
    self->m_uiBoundsX3 = (long double)g_CursorX_5b7874 + self->m_uiBoundsX2;
    self->m_uiBoundsY1 = (long double)g_CursorY_5b7878 - self->m_uiBoundsY0;
    self->m_uiBoundsY3 = (long double)g_CursorY_5b7878 + self->m_uiBoundsY2;

    self->unk_12c = 0;
    self->m_stateStep = 0;
    self->m_isTestDriving = 0;
    self->m_classTier = 0;
    self->m_fortPointsCurrent = g_budgetTierCap;   // caps[0]
    self->m_fortPointsTarget = g_budgetTierCap;
    self->m_fortPointsDelta = 0;
    self->m_classBtnState = 0;
    self->m_classBtnState2 = 0;
    self->m_isModified = 0;
    self->m_pointAnimUp = 0;
    self->m_pointAnimDown = 0;

    g_MeshDetailFlag_558e88 = 0;
    g_dword_558e8c = 4;
    g_dword_5bdd80 = 0;

    CSpriteSurface_BlitTransparentTo(&self->m_sprites[2], self->m_offscreenSurf);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[1], self->m_offscreenSurf);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[0], self->m_offscreenSurf);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[3], self->m_offscreenSurf);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[19 + self->m_classBtnState], self->m_offscreenSurf);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[22 + self->m_classBtnState2], self->m_offscreenSurf);

    self->m_resourceEnergyRatio = 0.34f;   // 0x3eae147b
    self->m_resourceCrystalRatio = 0.33f;  // 0x3ea8f5c3
    self->m_resourceOreRatio = 0.33f;
}
RE_REPLACE_SIG(0x004f5b10, CFortYardScreen_InitBackgroundSurfaceAndState, "screens", "83ec685356");

// ---------------------------------------------------------------------------
// 0x004f5d40 __thiscall(self, int x, int y), RET 8.  Samples the two 8-bit hit
// masks at the cursor and stores the control id at +0x121.  The mask pointers
// are NOT null-checked by the original (0x4f5d7c loads +0x128 and reads it), so
// neither are they here.  Mask header: [0]=width, [1]=height, [2]=left,
// [3]=top, pixels start at +0x10.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_HitTestMaskAtCursor(CFortYardScreen *self, int x, int y) {
    if (x >= g_nScreenWidth_5b75e0 || y >= g_nScreenHeight_5b7834 || x < 0 || y < 0) {
        self->m_hoveredControlId = 0;
        return;
    }

    int32_t *mask2 = (int32_t *)self->m_hitMask2;
    if (x > mask2[2]) {
        uint8_t *pixels2 = (uint8_t *)mask2 + 0x10;
        uint8_t id = pixels2[(y - mask2[3]) * mask2[0] + x - mask2[2]];
        self->m_hoveredControlId = id;
        if (id != 0)
            return;
        int32_t *mask1 = (int32_t *)self->m_hitMask1;
        if (y < mask1[1] && x > mask1[2] && x < mask1[0] + mask1[2]) {
            self->m_hoveredControlId = ((uint8_t *)mask1)[y * mask1[0] + x - mask1[2] + 0x10];
        }
        return;
    }

    int32_t *mask1 = (int32_t *)self->m_hitMask1;
    if (y < mask1[1] && x > mask1[2] && x < mask1[0] + mask1[2]) {
        self->m_hoveredControlId = ((uint8_t *)mask1)[y * mask1[0] + x - mask1[2] + 0x10];
        return;
    }

    if (y < 0x3e) {              // top strip is never a control
        self->m_hoveredControlId = 0xff;
        return;
    }
    // Below the meters panel and right of x=0x80: the 3D yard itself.  The bound
    // is the top of sprite 3's destination rect, i.e. [self+0x2a8].
    if (y > self->m_sprites[3].rcDest.top && x > 0x80) {
        self->m_hoveredControlId = 0xff;
        return;
    }
    self->m_hoveredControlId = 0;
}
RE_REPLACE_SIG(0x004f5d40, CFortYardScreen_HitTestMaskAtCursor, "screens", "0fbf05e075");

// ---------------------------------------------------------------------------
// 0x004f5e60 __thiscall(self), RET 0 (locals via SUB ESP,8 + ADD ESP,8).
// Reads the mouse, resolves the hovered control, and runs the yard buttons.
// Facts re-verified in this session from the raw asm:
//  - EBP is zeroed at 0x4f5e69 and stays 0; EBX is set to 1 at 0x4f6056/61/81
//    and stays 1 - the "0"/"1" arguments below come from those registers.
//  - The mouse getters are the fastmouse.cpp rebuilds: FM_IsLeftDown is cdecl
//    with no args, FM_GetLeftPress takes three nullable out pointers.
//  - mgr = *0x5bde80 is dereferenced UNGUARDED for fields 0x08/0x0c/0x10/0x1c/
//    0x24/0x38/0xe4; fort = [mgr] is unguarded at 0x1d74, 0x1d79, 0x2a4,
//    0x2ed, 0x1d68-0x1d70 (0x4f6005, 0x4f6266, 0x4f627c, 0x4f6313, 0x4f72f4).
//  - The tooltip call at 0x4f742d pushes text first, then 0: 0x4e90d0 is
//    fastcall(id ECX, forceHide EDX, text, bounds *) RET 8 - see menu.cpp.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_ProcessInputAndActions(CFortYardScreen *self) {
    self->m_classBtnState = 0;
    self->m_classBtnState2 = 0;

    if (self->m_isTestDriving) {
        if (self->m_returnFromTestDrive) {
            CDRom_ReverifySetupFiles();
            SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);
            self->m_isTestDriving = 0;
            g_5b89bc = 0;

            uint8_t *mgr = (uint8_t *)g_pCameraController_5bde80;        // *0x5bde80, unguarded (0x4f5eaa)
            *(int32_t *)(mgr + 0x38) = 1;                       // MOV [EAX+0x38],EDI with EDI=1
            Fortress_RebuildAllActiveMeshes();
            uint8_t *fort = (uint8_t *)*(uint32_t *)mgr;        // [mgr]; guarded at 0x4f5ec9
            if (fort) {
                self->m_camDistance = *(float *)(fort + 0x1fc);
                self->m_camHeight = *(float *)(fort + 0x200);
                *(float *)(fort + 0x1fc) = self->m_defaultCamDistance;
                *(float *)(fort + 0x200) = self->m_defaultCamHeight;
            } else {
                self->m_camDistance = self->m_camDistSaved;
                self->m_camHeight = self->m_camHeightSaved;
            }

            if (g_pModal573bbc) {
                uint8_t *cam = (uint8_t *)g_pModal573bbc;
                *(int32_t *)(cam + 0xa0) = 0;
                *(int32_t *)(cam + 0xa4) = 1;                   // MOV [EAX+0xa4],EBX with EBX=1
            }

            *(int32_t *)(mgr + 0x0c) = self->m_savedCamParam0;  // all on mgr, single deref
            *(int32_t *)(mgr + 0x1c) = self->m_savedCamParam0;
            *(int32_t *)(mgr + 0x10) = self->m_savedCamParam1;
            *(int32_t *)(mgr + 0x24) = self->m_savedCamParam1;
            *(int32_t *)(mgr + 0x08) = self->m_savedCamParam2;
            g_camAnglePitch = self->m_savedCamParam3;
            g_camAngleYaw = self->m_savedCamParam4;
            CCameraController_SnapToTargetFortress(g_pCameraController_5bde80);   // this = *0x5bde80

            *(int32_t *)(mgr + 0xe4) = 2;
            g_MeshDetailFlag_558e88 = 0;
            CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, 3, -1.0f, -1.0f);
            Viewport_ConfigureUnitPreviewViewport(1);

            g_dwMapView_5b7194 = 0;
            g_MapViewActive_5b7158 = 1;
            g_5b7198 = 0;
            g_5b7214 = 1;
            g_pActiveUiNode_5b6ed8 = 0;

            CFortYardScreen_LoadFortressFileIntoYard(self, (const char *)kStrWinss_56c66c);
            CRT_unlink((const char *)kStrWinss_56c66c);

            // F2 G0275 r1: 004f6005 MOV EDX,[0x005bde80], 004f6013 MOV EAX,[EDX],
            // 004f6015 MOV [EAX+0x2a4],EDI (EDI=1) - the fortress pointer is RELOADED
            // after CFortYardScreen_LoadFortressFileIntoYard (004f5ff6), which shuts
            // down the old fortress and links a new one into [ctrl]; the cached
            // `fort` from 0x4f5ec9 is stale (and NULL on the else branch at line 700).
            // The earlier rebuild stored through that stale pointer.
            uint8_t *ctrl2 = (uint8_t *)g_pCameraController_5bde80;   // 004f6005
            *(int32_t *)(*(uint32_t *)ctrl2 + 0x2a4) = 1;             // 004f6013/15 unguarded
            FM_ClearMouse();
            self->m_stateStep = 3;
        }
        return;
    }

    if (g_KeyFlagRight_5ee0b1 != 0) {
        bool cond = ((g_byte_5ee603 == 0 || g_byte_5ee4fb != 0) && g_byte_5ee1e3 != 0);
        if (cond && (uint32_t)self->m_stateStep > 1u) {   // unsigned: 004f606a CMP [0x170],1 / JBE
            CFortress_PruneUnfortifiedPerimeterHexes((void *)*(uint32_t *)g_pCameraController_5bde80);
        }
    }

    if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr) != 0) {
        self->m_sliderIncrement = 0.01f;                        // 0x3c23d70a at 0x4f608f
    } else if (FM_IsLeftDown() != 0) {
        // Ladder compares are UNSIGNED (INC @0x004f60ba then CMP EAX,n / JBE at
        // 0x004f60c3/0x4f60d4/0x4f60e5/0x4f60f6/0x4f6107/0x4f6118): a held count of
        // 0x80000000+ is "above 50" there. Thresholds 0x32/0x1e/0x19/0x14/0xf/0xa,
        // stores 0x3dcccccd=0.1f, 0x3d4ccccd=0.05f, 0x3ca3d70a=0.02f, 0x3c23d70a=0.01f.
        uint32_t held = (uint32_t)self->m_mouseHeldFrames + 1u;
        self->m_mouseHeldFrames = (int32_t)held;                // 004f60bd MOV [ESI+0x174],EDX
        if (held > 50u) {
            self->m_sliderIncrement = 0.1f;                     // 004f60c8
        } else if (held > 30u) {
            self->m_sliderIncrement = 0.1f;                     // 004f60d9
        } else if (held > 25u) {
            self->m_sliderIncrement = 0.1f;                     // 004f60ea
        } else if (held > 20u) {
            self->m_sliderIncrement = 0.05f;                    // 004f60fb
        } else if (held > 15u) {
            self->m_sliderIncrement = 0.02f;                    // 004f610c
        } else if (held > 10u) {
            self->m_sliderIncrement = 0.01f;                    // 004f611d
        }
    } else {
        self->m_sliderIncrement = 0.0f;
        self->m_mouseHeldFrames = 0;
    }

    const char *tooltipText = nullptr;
    void *soundMgr = g_SoundMgr_5b78c8;

    switch (self->m_hoveredControlId) {
    case 6: { // Return to Main Menu
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            const char *prompt = (self->m_isModified != 0) ? (const char *)kStrNotSavedQ_56cfec : (const char *)kStrExitBuilderQ_56cfb8;
            ShowOkCancelModalDialog(prompt, 0, kFortYardModalCallback_004f89a0);
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[4], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrReturnToMainMenu_56cfa4;                 // EDI at 0x4f61b2
        break;
    }
    case 7: { // Test Drive
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            CDRom_ReverifySetupFiles();
            if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {
                SoundPlayChannel(soundMgr, 0x9d);
                tooltipText = (const char *)kStrCdMissing_56cf8c;
            } else {
                uint8_t *mgr = (uint8_t *)g_pCameraController_5bde80;
                uint8_t *fort = (uint8_t *)*(uint32_t *)mgr;    // unguarded (0x4f6262/0x4f6282)
                self->m_savedCamParam0 = *(int32_t *)(mgr + 0x0c);
                self->m_savedCamParam1 = *(int32_t *)(mgr + 0x10);
                self->m_savedCamParam2 = *(int32_t *)(mgr + 0x08);
                self->m_savedCamParam3 = g_camAnglePitch;
                self->m_savedCamParam4 = g_camAngleYaw;
                SoundPlayChannel(soundMgr, 0x9c);
                self->m_isTestDriving = 1;
                g_5b89bc = 0;
                self->m_returnFromTestDrive = 0;
                *(int32_t *)(mgr + 0x38) = 0;
                *(float *)(fort + 0x1fc) = self->m_camDistance;
                *(float *)(fort + 0x200) = self->m_camHeight;
                *(int32_t *)(mgr + 0x08) = 0;
                *(int32_t *)(mgr + 0xe4) = 0;
                g_MeshDetailFlag_558e88 = 1;
                if (g_pModal573bbc) {
                    uint8_t *cam = (uint8_t *)g_pModal573bbc;
                    *(int32_t *)(cam + 0xa0) = 0;
                    *(int32_t *)(cam + 0xa4) = 1;
                }
                CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, g_fogModeDefault, -1.0f, -1.0f);
                Viewport_ConfigureUnitPreviewViewport(0);       // XOR ECX,ECX at 0x4f62d2
                g_dwMapView_5b7194 = 0;
                g_MapViewActive_5b7158 = 1;
                g_5b7198 = 0;
                g_5b7214 = 1;
                g_pActiveUiNode_5b6ed8 = 0;
                g_camAnglePitch = g_defaultPitch;
                g_camAngleYaw = g_defaultYaw;
                *(int32_t *)(fort + 0x2a4) = 0;
                CFortYardScreen_SaveFortressFileFromYard(self, (char *)(fort + 0x2ed), (char *)kStrWinss_56c66c);
                *(float *)(fort + 0x1d68) = self->m_resourceOreQuantity;
                *(float *)(fort + 0x1d6c) = self->m_resourceCrystalQuantity;
                *(float *)(fort + 0x1d70) = self->m_resourceEnergyQuantity;
            }
        } else {
            if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {
                tooltipText = (const char *)kStrCdMissing_56cf8c;
            } else {
                tooltipText = (const char *)kStrTestDriveFortress_56cf70;         // EDI at 0x4f6388
            }
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[5], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        break;
    }
    case 8: { // Load
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            CDRom_ReverifySetupFiles();
            if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {
                SoundPlayChannel(soundMgr, 0x9d);
                tooltipText = (const char *)kStrCdMissing_56cf8c;
            } else {
                SoundPlayChannel(soundMgr, 0x9c);
                if (self->m_isModified == 0) {
                    void *dlg = Mem_Alloc(0x530);
                    g_pFileDialog = dlg ? CFileDialogScreen_Construct(dlg, 0, (char *)kStrForExt_56c678, 0, 4) : nullptr;
                    self->m_activeState = 2;
                } else {
                    ShowOkCancelModalDialog((const char *)kStrNotSavedQ_56cfec, 0, kFortYardModalCallback_004f8830);
                }
            }
        } else {
            tooltipText = (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0)
                        ? (const char *)kStrCdMissing_56cf8c : (const char *)kStrLoadSavedFortress_56cf58;
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[6], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        break;
    }
    case 9: { // Save
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            if (self->m_fortPointsDelta != 0) {
                tooltipText = (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0)
                            ? (const char *)kStrCdMissing_56cf8c : (const char *)kStrSaveFortress_56cf44;
            } else {
                CDRom_ReverifySetupFiles();
                if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {
                    SoundPlayChannel(soundMgr, 0x9d);
                    tooltipText = (const char *)kStrCdMissing_56cf8c;
                } else {
                    SoundPlayChannel(soundMgr, 0x9c);
                    void *dlg = Mem_Alloc(0x530);
                    g_pFileDialog = dlg ? CFileDialogScreen_Construct(dlg, 0, (char *)kStrForExt_56c678, 1, 4) : nullptr;
                    self->m_activeState = 2;
                }
            }
        } else {
            tooltipText = (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0)
                        ? (const char *)kStrCdMissing_56cf8c : (const char *)kStrSaveFortress_56cf44;
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[7], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        break;
    }
    case 10: { // Delete
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            SoundPlayChannel(soundMgr, 0x9c);
            if (self->m_isModified == 0) {
                CFortYardScreen_ResetToBlankProtoFort(self);
            } else {
                ShowOkCancelModalDialog((const char *)kStrNotSavedQ_56cfec, 0, kFortYardModalCallback_004f89b0);
            }
        } else {
            tooltipText = (const char *)kStrDeleteFortress_56cf2c;
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[8], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        break;
    }
    case 11: { // Increase Tech Level
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            if (self->m_techLevel < 7 && self->m_techUpgradeCost[self->m_techLevel + 1] <= self->m_fortPointsCurrent) {
                SoundPlayChannel(soundMgr, 0x9c);
                self->m_techLevel++;
                self->m_fortPointsCurrent -= self->m_techUpgradeCost[self->m_techLevel];
                uint8_t *fort = (uint8_t *)*(uint32_t *)g_pCameraController_5bde80;   // unguarded (0x4f6658)
                *(float *)(fort + 0x1d74) += 1.0f;
                CUiTreeNode_RebuildFortBuildTree(g_uiBuildTree1, fort, 1);
                CUiTreeNode_RebuildFortBuildTree(g_uiBuildTree2, fort, 0);
            } else {
                SoundPlayChannel(soundMgr, 0x9d);
            }
        }
        if (self->m_techLevel < 7)
            CFortYardScreen_RenderCostDeltaPreview(self, -self->m_techUpgradeCost[self->m_techLevel + 1]);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[9], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (self->m_techLevel == 7) ? (const char *)kStrTechLevelMax_56cf10 : (const char *)kStrIncTechLevel_56cef0;
        break;
    }
    case 12: { // Decrease Tech Level
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            if (self->m_techLevel < 1) {
                SoundPlayChannel(soundMgr, 0x9d);
            } else {
                SoundPlayChannel(soundMgr, 0x9c);
                bool hasExceedingComponent = false;
                uint8_t *fort = (uint8_t *)*(uint32_t *)g_pCameraController_5bde80;
                // M143-C2 (owner ruling 2026-11-27: exact 1998): no NULL tests - 0x004f6766
                // MOV ECX,[EAX+0x54c] and 0x004f676c FLD [ECX+0xc] dereference both pointers.
                // Count (0x004f674b) and list (0x004f6759) are re-read every round, as in 1998.
                for (int i = 0; i < *(int32_t *)(fort + 0x3d8c); i++) {
                    uint8_t *comp = (uint8_t *)(*(void ***)(fort + 0x3d90))[i];
                    uint8_t *def = *(uint8_t **)(comp + 0x54c);
                    // 0x004f676c..7d: FLD [def+0xc]; FSUB [0x0053d9c0] (= -1.0f, unrounded f80);
                    // FCOMP [fort+0x1d74]; TEST AH,0x41 / JNZ = skip when <= or unordered. Enter only
                    // when strictly greater (M143-C2 follow-up: was `float + 1.0f`, rounded to float
                    // under -fexcess-precision=fast; NaN already skipped either way).
                    if (!x87_c0c3((ld)*(float *)(def + 0x0c) - (ld)(-1.0f), (ld)*(float *)(fort + 0x1d74))) {
                        int16_t type = *(int16_t *)(def + 0x48);
                        if (type < 8 || type > 12) {
                            hasExceedingComponent = true;
                            break;
                        }
                    }
                }
                if (hasExceedingComponent) {
                    ShowOkCancelModalDialog((const char *)kStrUnitsLostQ_56cea8, 0, kFortYardModalCallback_004f8880);
                } else {
                    self->m_fortPointsCurrent += self->m_techUpgradeCost[self->m_techLevel];
                    self->m_techLevel--;
                    *(float *)(fort + 0x1d74) -= 1.0f;
                    CCameraController_InitDefaultUnitSelections(g_pCameraController_5bde80);   // this = mgr
                    CUiTreeNode_RebuildFortBuildTree(g_uiBuildTree1, fort, 1);
                    CUiTreeNode_RebuildFortBuildTree(g_uiBuildTree2, fort, 0);
                }
            }
        }
        if (self->m_techLevel > 0)
            CFortYardScreen_RenderCostDeltaPreview(self, self->m_techUpgradeCost[self->m_techLevel]);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[10], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (self->m_techLevel == 0) ? (const char *)kStrTechLevelMin_56ce8c : (const char *)kStrDecTechLevel_56ce6c;
        break;
    }
    case 13: { // Upgrade Command Center
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            if (self->m_commandTier < 4 && self->m_commandUpgradeCost[self->m_commandTier + 1] <= self->m_fortPointsCurrent) {
                SoundPlayChannel(soundMgr, 0x9c);
                self->m_commandTier++;
                self->m_fortPointsCurrent -= self->m_commandUpgradeCost[self->m_commandTier];
                CFortress_UpgradeFloatstone((void *)*(uint32_t *)g_pCameraController_5bde80);
            } else {
                SoundPlayChannel(soundMgr, 0x9d);
            }
        }
        if (self->m_commandTier < 4)
            CFortYardScreen_RenderCostDeltaPreview(self, -self->m_commandUpgradeCost[self->m_commandTier + 1]);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[11], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        switch (self->m_commandTier) {
        case 0: tooltipText = (const char *)kStrUpgToBetaCmd_56ce54; break;
        case 1: tooltipText = (const char *)kStrUpgToDeltaCmd_56ce38; break;
        case 2: tooltipText = (const char *)kStrUpgToEpsilonCmd_56ce1c; break;
        case 3: tooltipText = (const char *)kStrUpgToGammaCmd_56ce00; break;
        case 4: tooltipText = (const char *)kStrCantUpgGammaCmd_56cddc; break;
        }
        break;
    }
    case 14: { // Increase Crystal Ratio
        if (self->m_sliderIncrement != 0.0f && self->m_sliderIncrement == self->m_sliderIncrement) {
            // entry gate: FCOMP [0x0053d9c8] + TEST AH,0x40 (C3 = equal OR NaN) skips the block
            // 0x004f6ae8..0x004f6bba. NO half split anywhere: the FMUL at 0x004f6b38 uses
            // g_0053d9b8 = 1.0f (Ghidra read_memory), so the FULL delta cascades crystal
            // -> energy -> ore (the old C's `delta * 0.5f` was invented). Gate flags:
            // FCOM [0x53d9c4]+TEST AH,0x41 = clamp only when newC > 1.0 (NaN skips);
            // FCOMP [0x53d9c8]+TEST AH,0x1 = clamp when < 0.0 OR NaN; the ore gate re-reads
            // the rounded rem slot [ESP+0x14] (FSUB dword @0x004f6b75 after FSTP @0x004f6b71).
            volatile float delta = self->m_sliderIncrement;   // M140i-9: [ESP+0x10] float32 slot, re-FLD'd every use         // dword copy to [ESP+0x10] @0x004f6af9
            long double newC = (long double)delta + (long double)self->m_resourceCrystalRatio; // FLD/FADD, kept 80-bit
            if (newC > (long double)1.0f) {
                delta = (float)((long double)1.0f - (long double)self->m_resourceCrystalRatio); // FLD/FSUB/FSTP [0x10] @0x004f6b1c..0x004f6b30
                newC = 1.0l;                               // FLD [0x0053d9c4] @0x004f6b28
            }
            long double deltaE = (long double)delta * (long double)0.5f; // FMUL [0x0053d9b8], dword=3f000000=0.5f (Ghidra read 0x0053d9b8) @0x004f6b38, kept 80-bit
            self->m_resourceCrystalRatio = (float)newC;    // FSTP [ESI+0x1bc] @0x004f6b40, one rounding
            if (!(self->m_resourceEnergyRatio - deltaE >= 0.0l)) // FSUB ST0,ST1 + FCOMP [0x53d9c8], C0 incl NaN @0x004f6b4c/0x004f6b4e
                deltaE = (long double)self->m_resourceEnergyRatio; // FSTP ST0/FLD [ESI+0x1b8] @0x004f6b5b/0x004f6b5d
            volatile float remDelta = (float)((long double)delta - deltaE); // FLD [0x10]/FSUB ST0,ST1/FSTP [ESP+0x14] @0x004f6b63..0x004f6b71
            if (!(self->m_resourceOreRatio - (long double)remDelta >= 0.0l)) { // FSUB [ESP+0x14] @0x004f6b75
                remDelta = self->m_resourceOreRatio;       // MOV [ESP+0x14] bits @0x004f6b92
                deltaE = (long double)delta - (long double)remDelta; // FLD [0x10]/FSUB [0x14] @0x004f6b8e/0x004f6b96
            }
            self->m_resourceEnergyRatio = (float)((long double)self->m_resourceEnergyRatio - deltaE); // FLD/FSUB/FSTP [ESI+0x1b8] @0x004f6b9a..0x004f6ba2
            self->m_resourceOreRatio = (float)((long double)self->m_resourceOreRatio - (long double)remDelta); // FLD/FSUB [0x14]/FSTP @0x004f6baa..0x004f6bb4
            self->m_isModified = 1;                        // MOV byte [ESI+0x11e],1 @0x004f6bba
        }
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr))
            SoundPlayChannel(soundMgr, (self->m_resourceCrystalRatio >= 1.0f) ? 0x9d : 0x9c); // @0x004f6bd8: FCOMP+TEST AH,1/JZ - NaN plays 0x9c
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[13], g_pBackBuffer_5fe230);
                                                        // F2 G0275 r2: 004f6c0d LEA ECX,[ESI+0x4f8]
                                                        // = m_sprites[13] ((0x4f8-0x1ec)/0x3c)
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrIncCrystalRatio_56cca0;
        break;
    }
    case 15: { // Decrease Crystal Ratio
        if (self->m_sliderIncrement != 0.0f && self->m_sliderIncrement == self->m_sliderIncrement) {
            // entry gate: FCOMP [0x0053d9c8] + TEST AH,0x40 (C3 = equal OR NaN) skips the block
            // 0x004f6c2f..0x004f6cff (mirror of case 14, raw asm read this session).
            // Gate flags here: primary FCOM [0x53d9c8]+TEST AH,0x1 = clamp when newC < 0
            // OR NaN; secondary/tertiary FCOMP/TEST AH,0x41 = clamp only when strictly
            // above 1.0; the ore gate uses the 80-bit rem COPY kept by FST [ESP+0x14]
            // @0x004f6cae (unlike case 14's reloaded rounded slot).
            volatile float delta = self->m_sliderIncrement;   // M140i-9: [ESP+0x10] float32 slot, re-FLD'd every use         // MOV [ESP+0x10] @0x004f6c4c
            long double newC = (long double)self->m_resourceCrystalRatio - (long double)delta; // FLD/FSUB [0x10] @0x004f6c46/0x004f6c50
            if (!(newC >= 0.0l)) {
                delta = self->m_resourceCrystalRatio;      // MOV [ESP+0x10] bits @0x004f6c6f
                newC = 0.0l;                               // FLD [0x0053d9c8] @0x004f6c69
            }
            long double deltaE = (long double)delta * (long double)0.5f; // FMUL [0x0053d9b8], dword=3f000000=0.5f (Ghidra read 0x0053d9b8) @0x004f6c77
            self->m_resourceCrystalRatio = (float)newC;    // FSTP [ESI+0x1bc] @0x004f6c7f
            if (deltaE + (long double)self->m_resourceEnergyRatio > (long double)1.0f) // FLD ST0/FADD [ESI+0x1b8]/FCOMP [0x53d9c4] @0x004f6c85..0x004f6c8d
                deltaE = (long double)1.0f - (long double)self->m_resourceEnergyRatio; // FLD/FSUB, stays 80-bit @0x004f6c9c..0x004f6ca2
            long double rem80 = (long double)delta - deltaE; // FLD [0x10]/FSUB ST0,ST1 @0x004f6ca8/0x004f6cac
            volatile float remDelta = (float)rem80;                 // FST [ESP+0x14] copy @0x004f6cae
            if (rem80 + (long double)self->m_resourceOreRatio > (long double)1.0f) { // FADD [ESI+0x1b4]/FCOMP @0x004f6cb2/0x004f6cb8
                remDelta = (float)((long double)1.0f - (long double)self->m_resourceOreRatio); // FLD/FSUB/FSTP [0x14] @0x004f6cc7..0x004f6cd9
                deltaE = (long double)delta - (long double)remDelta; // FLD [0x10]/FSUB [ESP+0x14] (rounded reload) @0x004f6cdd
            }
            self->m_resourceEnergyRatio = (float)((long double)self->m_resourceEnergyRatio + deltaE); // FADD [ESI+0x1b8]/FSTP [ESI+0x1b8] @0x004f6ce1..0x004f6ced
            self->m_resourceOreRatio = (float)((long double)self->m_resourceOreRatio + (long double)remDelta); // FADD [ESI+0x1b4]/FSTP @0x004f6cf3/0x004f6cf9
            self->m_isModified = 1;                        // @0x004f6cff
        }
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr))
            SoundPlayChannel(soundMgr, (!(self->m_resourceCrystalRatio > 0.0f)) ? 0x9d : 0x9c); // TEST AH,0x41 @0x004f6d25: NaN plays 0x9d
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[14], g_pBackBuffer_5fe230);
                                                        // F2 G0275 r3: 004f6d52 LEA ECX,[ESI+0x534]
                                                        // = m_sprites[14] ((0x534-0x1ec)/0x3c)
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrDecCrystalRatio_56cc88;
        break;
    }
    case 16: { // Downgrade Command Center
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr)) {
            if (self->m_commandTier < 1) {
                SoundPlayChannel(soundMgr, 0x9d);
            } else {
                SoundPlayChannel(soundMgr, 0x9c);
                int canDowngrade = CFortress_CanDowngradeFloatstone((void *)*(uint32_t *)g_pCameraController_5bde80);
                if (canDowngrade == 2) {
                    ShowOkCancelModalDialog((const char *)kStrUnitsRemovedQ_56cd98, 0, kFortYardModalCallback_004f88a0);
                } else if (canDowngrade == 1) {
                    ShowOkCancelModalDialog((const char *)kStrLandRemovedQ_56cd54, 0, kFortYardModalCallback_004f88a0);
                } else {
                    self->m_fortPointsCurrent += self->m_commandUpgradeCost[self->m_commandTier];
                    self->m_commandTier--;
                    CFortress_DowngradeFloatstone((void *)*(uint32_t *)g_pCameraController_5bde80);
                }
            }
        }
        if (self->m_commandTier > 0)
            CFortYardScreen_RenderCostDeltaPreview(self, self->m_commandUpgradeCost[self->m_commandTier]);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[12], g_pBackBuffer_5fe230);
                                                        // F2 G0275 r4: 004f6a87 LEA ECX,[ESI+0x4bc]
                                                        // = m_sprites[12] ((0x4bc-0x1ec)/0x3c)
        g_MenuEngineFlag_5b7be0 = 1;
        switch (self->m_commandTier) {
        case 0: tooltipText = (const char *)kStrCantDowngAlphaCmd_56cd2c; break;
        case 1: tooltipText = (const char *)kStrDowngToAlphaCmd_56cd10; break;
        case 2: tooltipText = (const char *)kStrDowngToBetaCmd_56ccf4; break;
        case 3: tooltipText = (const char *)kStrDowngToDeltaCmd_56ccd8; break;
        case 4: tooltipText = (const char *)kStrDowngToEpsilonCmd_56ccb8; break;
        }
        break;
    }
    case 17: { // Increase Rock Ratio
        if (self->m_sliderIncrement != 0.0f && self->m_sliderIncrement == self->m_sliderIncrement) {
            // entry gate: FCOMP [0x0053d9c8] + TEST AH,0x40 (C3 = equal OR NaN) skips the block
            // 0x004f6d74..0x004f6e4a: case-14 shape, fields energy/crystal/ore
            // (stores FSTP [ESI+0x1bc] @0x004f6e2e, [ESI+0x1b4] @0x004f6e40; the
            // ore gate re-reads the rounded rem slot). Half split: FMUL [0x0053d9b8]=0.5f
            // @0x004f6dc4 (Ghidra read of the dword: 3f000000).
            volatile float delta = self->m_sliderIncrement;   // M140i-9: [ESP+0x10] float32 slot, re-FLD'd every use
            long double newE = (long double)delta + (long double)self->m_resourceEnergyRatio;
            if (newE > (long double)1.0f) {
                delta = (float)((long double)1.0f - (long double)self->m_resourceEnergyRatio);
                newE = 1.0l;
            }
            long double deltaE = (long double)delta * (long double)0.5f; // FMUL [0x0053d9b8], dword=3f000000=0.5f (Ghidra read 0x0053d9b8)
            self->m_resourceEnergyRatio = (float)newE;
            if (!(self->m_resourceCrystalRatio - deltaE >= 0.0l)) // C0 gate (< 0 or NaN)
                deltaE = (long double)self->m_resourceCrystalRatio;
            volatile float remDelta = (float)((long double)delta - deltaE); // FSTP rem slot
            if (!(self->m_resourceOreRatio - (long double)remDelta >= 0.0l)) { // gate on rounded slot
                remDelta = self->m_resourceOreRatio;
                deltaE = (long double)delta - (long double)remDelta;
            }
            self->m_resourceCrystalRatio = (float)((long double)self->m_resourceCrystalRatio - deltaE); // @0x004f6e2e
            self->m_resourceOreRatio = (float)((long double)self->m_resourceOreRatio - (long double)remDelta); // @0x004f6e40
            self->m_isModified = 1;
        }
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr))
            SoundPlayChannel(soundMgr, (self->m_resourceEnergyRatio >= 1.0f) ? 0x9d : 0x9c); // @0x004f6e64: TEST AH,1/JZ - NaN plays 0x9c
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[15], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrIncRockRatio_56cc74;
        break;
    }
    case 18: { // Decrease Rock Ratio
        if (self->m_sliderIncrement != 0.0f && self->m_sliderIncrement == self->m_sliderIncrement) {
            // entry gate: FCOMP [0x0053d9c8] + TEST AH,0x40 (C3 = equal OR NaN) skips the block
            // 0x004f6ebb..0x004f6f92: case-15 shape, fields energy/crystal/ore
            // (x87expr lines 0x004f6ee0/0x004f6f19/0x004f6f44: the crystal and ore gates
            // keep the 80-bit rem copy, FADD [ESI+0x1b4]; stores @0x004f6f79/@0x004f6f85).
            volatile float delta = self->m_sliderIncrement;   // M140i-9: [ESP+0x10] float32 slot, re-FLD'd every use
            long double newE = (long double)self->m_resourceEnergyRatio - (long double)delta;
            if (!(newE >= 0.0l)) {                         // C0 gate (< 0 or NaN)
                delta = self->m_resourceEnergyRatio;
                newE = 0.0l;
            }
            long double deltaE = (long double)delta * (long double)0.5f; // FMUL [0x0053d9b8], dword=3f000000=0.5f (Ghidra read 0x0053d9b8) @0x004f6f19
            self->m_resourceEnergyRatio = (float)newE;     // FSTP [ESI+0x1b8] @0x004f6f0b
            if (deltaE + (long double)self->m_resourceCrystalRatio > (long double)1.0f) // strict > gate
                deltaE = (long double)1.0f - (long double)self->m_resourceCrystalRatio; // stays 80-bit
            long double rem80 = (long double)delta - deltaE;
            volatile float remDelta = (float)rem80;                 // FST slot copy
            if (rem80 + (long double)self->m_resourceOreRatio > (long double)1.0f) { // gate on 80-bit copy
                remDelta = (float)((long double)1.0f - (long double)self->m_resourceOreRatio);
                deltaE = (long double)delta - (long double)remDelta; // rounded reload
            }
            self->m_resourceCrystalRatio = (float)((long double)self->m_resourceCrystalRatio + deltaE); // @0x004f6f79
            self->m_resourceOreRatio = (float)((long double)self->m_resourceOreRatio + (long double)remDelta); // @0x004f6f85
            self->m_isModified = 1;
        }
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr))
            SoundPlayChannel(soundMgr, (!(self->m_resourceEnergyRatio > 0.0f)) ? 0x9d : 0x9c);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[16], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrDecRockRatio_56cc60;
        break;
    }
    case 19: { // Increase Ore Ratio
        if (self->m_sliderIncrement != 0.0f && self->m_sliderIncrement == self->m_sliderIncrement) {
            // entry gate: FCOMP [0x0053d9c8] + TEST AH,0x40 (C3 = equal OR NaN) skips the block
            // 0x004f7000..0x004f70e0: case-14 shape, fields ore/crystal/energy
            // (x87expr 0x004f7025/0x004f7066/0x004f7091; stores [ESI+0x1bc] @0x004f70ba,
            // [ESI+0x1b8] @0x004f70cc; energy gate re-reads the rounded rem slot).
            volatile float delta = self->m_sliderIncrement;   // M140i-9: [ESP+0x10] float32 slot, re-FLD'd every use
            long double newO = (long double)delta + (long double)self->m_resourceOreRatio;
            if (newO > (long double)1.0f) {
                delta = (float)((long double)1.0f - (long double)self->m_resourceOreRatio);
                newO = 1.0l;
            }
            long double deltaE = (long double)delta * (long double)0.5f; // FMUL [0x0053d9b8], dword=3f000000=0.5f (Ghidra read 0x0053d9b8)
            self->m_resourceOreRatio = (float)newO;        // FSTP [ESI+0x1b4] @0x004f7058
            if (!(self->m_resourceCrystalRatio - deltaE >= 0.0l)) // C0 gate (< 0 or NaN)
                deltaE = (long double)self->m_resourceCrystalRatio;
            volatile float remDelta = (float)((long double)delta - deltaE); // FSTP rem slot
            if (!(self->m_resourceEnergyRatio - (long double)remDelta >= 0.0l)) { // gate on rounded slot
                remDelta = self->m_resourceEnergyRatio;
                deltaE = (long double)delta - (long double)remDelta;
            }
            self->m_resourceCrystalRatio = (float)((long double)self->m_resourceCrystalRatio - deltaE); // @0x004f70ba
            self->m_resourceEnergyRatio = (float)((long double)self->m_resourceEnergyRatio - (long double)remDelta); // @0x004f70cc
            self->m_isModified = 1;
        }
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr))
            SoundPlayChannel(soundMgr, (self->m_resourceOreRatio >= 1.0f) ? 0x9d : 0x9c); // @0x004f70f0: TEST AH,1/JZ - NaN plays 0x9c
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[17], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrIncOreRatio_56cc4c;
        break;
    }
    case 20: { // Decrease Ore Ratio
        if (self->m_sliderIncrement != 0.0f && self->m_sliderIncrement == self->m_sliderIncrement) {
            // entry gate: FCOMP [0x0053d9c8] + TEST AH,0x40 (C3 = equal OR NaN) skips the block
            // 0x004f7147..0x004f721c: case-15 shape, fields ore/crystal/energy
            // (x87expr 0x004f716c/0x004f71a5/0x004f71d0; stores [ESI+0x1bc] @0x004f7205,
            // [ESI+0x1b8] @0x004f7211; the energy gate keeps the 80-bit rem copy).
            volatile float delta = self->m_sliderIncrement;   // M140i-9: [ESP+0x10] float32 slot, re-FLD'd every use
            long double newO = (long double)self->m_resourceOreRatio - (long double)delta;
            if (!(newO >= 0.0l)) {                         // C0 gate (< 0 or NaN)
                delta = self->m_resourceOreRatio;
                newO = 0.0l;
            }
            long double deltaE = (long double)delta * (long double)0.5f; // FMUL [0x0053d9b8], dword=3f000000=0.5f (Ghidra read 0x0053d9b8) @0x004f71a5
            self->m_resourceOreRatio = (float)newO;        // FSTP [ESI+0x1b4] @0x004f7197
            if (deltaE + (long double)self->m_resourceCrystalRatio > (long double)1.0f) // strict > gate
                deltaE = (long double)1.0f - (long double)self->m_resourceCrystalRatio; // stays 80-bit
            long double rem80 = (long double)delta - deltaE;
            volatile float remDelta = (float)rem80;                 // FST slot copy
            if (rem80 + (long double)self->m_resourceEnergyRatio > (long double)1.0f) { // gate on 80-bit copy
                remDelta = (float)((long double)1.0f - (long double)self->m_resourceEnergyRatio);
                deltaE = (long double)delta - (long double)remDelta; // rounded reload
            }
            self->m_resourceCrystalRatio = (float)((long double)self->m_resourceCrystalRatio + deltaE); // @0x004f7205
            self->m_resourceEnergyRatio = (float)((long double)self->m_resourceEnergyRatio + (long double)remDelta); // @0x004f7211
            self->m_isModified = 1;
        }
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr))
            SoundPlayChannel(soundMgr, (!(self->m_resourceOreRatio > 0.0f)) ? 0x9d : 0x9c);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[18], g_pBackBuffer_5fe230);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = (const char *)kStrDecOreRatio_56cc38;
        break;
    }
    case 21:
        break;
    case 0x20: { // Upgrade Class (asm caseD_20 at 0x4f7286)
        int cursorStyle = 0;
        if (self->m_fortPointsDelta < 1) {
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr) == 0) {
                self->m_classBtnState = 1;
            } else if (self->m_classTier < 4) {
                SoundPlayChannel(soundMgr, 0x9c);
                self->m_classTier++;
                const int32_t *caps = &g_budgetTierCap;
                int diff = caps[self->m_classTier] - caps[self->m_classTier - 1];
                self->m_classBtnState = 2;
                self->m_fortPointsDelta += diff;
                *((uint8_t *)*(uint32_t *)g_pCameraController_5bde80 + 0x1d79) = self->m_classTier;  // unguarded
                self->m_pointAnimUp = 1;
            } else {
                SoundPlayChannel(soundMgr, 0x9d);
            }
            cursorStyle = 1;
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, cursorStyle);
        g_MenuEngineFlag_5b7be0 = 1;
        switch (self->m_classTier) {
        case 0: tooltipText = (const char *)kStrUpgToAtmus_56cc20; break;
        case 1: tooltipText = (const char *)kStrUpgToNimbus_56cc08; break;
        case 2: tooltipText = (const char *)kStrUpgToCumulus_56cbec; break;
        case 3: tooltipText = (const char *)kStrUpgToHurricane_56cbd0; break;
        case 4: tooltipText = (const char *)kStrCantUpgHurricane_56cba8; break;
        case 5: tooltipText = (const char *)kStrCantUpgApocalypse_56cb80; break;
        }
        break;
    }
    case 0x21: { // Downgrade Class
        int cursorStyle = 0;
        if (self->m_fortPointsDelta > -1) {
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, nullptr, nullptr, nullptr) == 0) {
                self->m_classBtnState2 = 1;
            } else {
                CFortYardScreen_DowngradeFortressClass(self);
            }
            cursorStyle = 1;
        }
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, cursorStyle);
        g_MenuEngineFlag_5b7be0 = 1;
        switch (self->m_classTier) {
        case 0: tooltipText = (const char *)kStrCantDowngIonus_56cb5c; break;
        case 1: tooltipText = (const char *)kStrDowngToIonus_56cb40; break;
        case 2: tooltipText = (const char *)kStrDowngToAtmus_56cb24; break;
        case 3: tooltipText = (const char *)kStrDowngToNimbus_56cb08; break;
        case 4: tooltipText = (const char *)kStrDowngToCumulus_56caec; break;
        case 5: tooltipText = (const char *)kStrDowngToHurricane_56cacc; break;
        }
        break;
    }
    case 0xff:
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);
        g_MenuEngineFlag_5b7be0 = 1;
        tooltipText = nullptr;
        break;
    default:
        tooltipText = nullptr;
        break;
    }

    Tooltip_UpdateHover(self->m_hoveredControlId, FM_IsLeftDown(), tooltipText, nullptr);
}
// RE_SELFTEST_SKIP(0x004f5e60): every hover/press arm (switch cases 6..0xf, jump
// table 0x004f743c) calls CursorGallery 0x004e7030 + a DD blit on g_pBackBuffer_5fe230,
// and the press arms reach SoundPlayChannel 0x005220f0 (0x004f5e9c), ShowOkCancelModalDialog
// 0x004fd410 (0x004f618a, modal loop), CFileDialogScreen_Construct 0x00504ed0, fortress
// file I/O 0x004f8200/0x004f83c0 and the fog/viewport D3D helpers 0x004d4e30/0x0048cf80.
RE_REPLACE_SIG(0x004f5e60, CFortYardScreen_ProcessInputAndActions, "screens", "83ec085355");

// members used before their definition below
void __attribute__((thiscall)) CFortYardScreen_AnimateFortPointBalanceChange(CFortYardScreen *self);

// Every resource/point meter is a bottom-anchored vertical bar: the frame's
// source and destination RECTs get their TOP raised by ratio*height (asm
// 0x4f7650..0x4f77e0: FILD/FIDIV or FMUL with the .rdata floats, FCOMP 1.0,
// then "MOV EAX,[frame+0x20]; SUB EAX,EDX; MOV [frame+0x18],EAX" and the same
// for +0x10/+0x08).  ratio is clamped to 1.0 before the multiply.
// H3 2026-11-14 (0x004f75e0): the original keeps ratio in x87 ST(0) (80 bit) from
// the FILD/FIDIV/FMUL source to the final CALL 0x5283d0 (__ftol) - there is no
// 32- or 64-bit round anywhere in the chain.  The clamp is FCOM dword [0x0053d9c4]
// (1.0f) + FNSTSW/TEST AH,0x41 + FSTP ST0/FLD: replace with 1.0 ONLY when
// ratio > 1.0 strictly; NaN (unordered, C0 set) keeps the NaN value.  Model all of
// it in long double so 24-bit-x87 (007f) callers cannot see a different n.
static void yardMeterClipFrame(CAnimatedSprite *meter, long double ratio) {
    if (ratio > (long double)g_float_1_0)          // 0x004f7687..89 (all six meters)
        ratio = (long double)g_float_1_0;          // FLD dword [0x0053d9c4]
    CSpriteSurface *f = meter->currentFrame;
    int n = x87_ftol((long double)(ratio * (long double)f->height)); // FILD [ESI+0x28]; FMUL ST1; __ftol
    f->rcSrc.top = f->rcSrc.bottom - n;     // +0x18 = +0x20 - n
    f->rcDest.top = f->rcDest.bottom - n;   // +0x08 = +0x10 - n
}

// ---------------------------------------------------------------------------
// 0x004f75e0 __thiscall(self), RET 0.  HUD blits, the six bar gauges, the
// class/fortress name and the numeric read-outs.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_RenderHUDAndResourceMeters(CFortYardScreen *self) {
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[2], g_pBackBuffer_5fe230);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[0], g_pBackBuffer_5fe230);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[1], g_pBackBuffer_5fe230);
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[3], g_pBackBuffer_5fe230);

    if (self->m_fortPointsCurrent > g_fortPointsCap)
        self->m_fortPointsCurrent = g_fortPointsCap;

    if ((uint32_t)self->m_stateStep > 1u) {   // unsigned: 004f7642 CMP [0x170],1 / JBE
        if (self->m_fortPointsDelta != 0)
            CFortYardScreen_AnimateFortPointBalanceChange(self);

        uint8_t *fort = (uint8_t *)*(uint32_t *)g_pCameraController_5bde80;   // unguarded (0x4f76a0..)

        yardMeterClipFrame(&self->m_animatedSprites[0],
                           (long double)self->m_fortPointsCurrent / (long double)g_gaugeDivisor);
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[0], g_pBackBuffer_5fe230);

        // 0x004f76cc: FLD [fort+0x1d74] -> __ftol -> FILD -> FMUL 0.125f, all in ST(0)
        yardMeterClipFrame(&self->m_animatedSprites[1],
                           (long double)(int)*(float *)(fort + 0x1d74) * (long double)g_float_0_125);
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[1], g_pBackBuffer_5fe230);

        uint8_t *comp = *(uint8_t **)(fort + 0xbc);   // 0x4f7737/0x4f773d: unguarded chain
        uint8_t *def = *(uint8_t **)(comp + 0x54c);   // (no TEST/Jcc in the asm)
        int cmdTier = (int)(*(int16_t *)(def + 0x48)) - 7;   // 0x4f7743 MOVSX word, 0x4f7747 SUB 7
        yardMeterClipFrame(&self->m_animatedSprites[2],
                           (long double)cmdTier * (long double)g_float_0_2);
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[2], g_pBackBuffer_5fe230);

        // 0x004f779c/0x004f7805/0x004f786e: ratio -> FMUL 100.0f -> __ftol -> int ->
        // FILD -> FMUL 0.01f -> clamp -> FMUL height -> __ftol; every step in ST(0)
        // (the float*float product is exact in 80 bit, and (int) truncates like __ftol).
        yardMeterClipFrame(&self->m_animatedSprites[3],
                           (long double)(int)((long double)self->m_resourceCrystalRatio * (long double)g_float_100_0) * (long double)g_float_0_01);
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[3], g_pBackBuffer_5fe230);

        yardMeterClipFrame(&self->m_animatedSprites[4],
                           (long double)(int)((long double)self->m_resourceEnergyRatio * (long double)g_float_100_0) * (long double)g_float_0_01);
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[4], g_pBackBuffer_5fe230);

        yardMeterClipFrame(&self->m_animatedSprites[5],
                           (long double)(int)((long double)self->m_resourceOreRatio * (long double)g_float_100_0) * (long double)g_float_0_01);
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[5], g_pBackBuffer_5fe230);

        CSpriteSurface_BlitTransparentTo(&self->m_sprites[19 + self->m_classBtnState], g_pBackBuffer_5fe230);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[22 + self->m_classBtnState2], g_pBackBuffer_5fe230);

        for (int i = 0; i < 6; i++)
            CAnimatedSprite_AdvanceFrameFixedPoint(&self->m_animatedSprites[i], 0x100);

        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0x14);
        const char **classNames = (const char **)kFortClassNames_56ca58;   // PTR_s_IONUS_CLASS_... table
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, (char *)classNames[self->m_classTier],
                                  g_pBackBuffer_5fe230, 0x140, 0x1ba, 1, 0);

        char *fortName = (char *)(fort + 0x2ed);
        int fontHeight = *(int8_t *)((uint8_t *)*(void ***)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, fortName, g_pBackBuffer_5fe230,
                                  0x140, fontHeight + 0x1ba, 0x81, 0x136);

        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0x13);

        // 0x004f7a00: FLD + FMUL 100.0f in ST(0), FSTP qword straight into the sprintf
        // arg slot - no float (24-bit) round of the product first.
        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0fPct_56d03c, (double)((long double)self->m_resourceOreRatio * (long double)g_float_100_0));
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x26c, 0x12c, 1, 0);
        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0f_56d034, (double)self->m_resourceOreQuantity);
        CFontManager_DrawVerticalTextBottomAligned(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x26e, 0x179);

        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0fPct_56d03c, (double)((long double)self->m_resourceEnergyRatio * (long double)g_float_100_0));  // 0x004f7a77
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x249, 0x138, 1, 0);
        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0f_56d034, (double)self->m_resourceEnergyQuantity);
        CFontManager_DrawVerticalTextBottomAligned(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x24a, 0x184);

        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0fPct_56d03c, (double)((long double)self->m_resourceCrystalRatio * (long double)g_float_100_0));  // 0x004f7aee
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x228, 0x12c, 1, 0);
        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0f_56d034, (double)self->m_resourceCrystalQuantity);
        CFontManager_DrawVerticalTextBottomAligned(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x229, 0x179);

        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPct0f_56d034, (double)*(float *)(fort + 0x1d74));
        CFontManager_DrawVerticalTextCentered(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x22d, 0xe0);
        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPctD_54a758, cmdTier);
        CFontManager_DrawVerticalTextCentered(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x270, 0xe0);

        CRT_sprintf(self->m_textBuffer, (const char *)kFmtPctI_56d030, self->m_fortPointsCurrent);
        int strW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, self->m_textBuffer);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, 0x24f - (strW >> 1), 0x15, 0, 0);
    } else {
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[19 + self->m_classBtnState], g_pBackBuffer_5fe230);
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[22 + self->m_classBtnState2], g_pBackBuffer_5fe230);
    }
}
RE_REPLACE_SIG(0x004f75e0, CFortYardScreen_RenderHUDAndResourceMeters, "screens", "51a130e25f");

// ---------------------------------------------------------------------------
// 0x004f7c80 __thiscall(self), RET 0 (tail-jumps into 0x4adf50).  Saves the
// camera state and re-seeds the Proto-Fort defaults.  The fortress pointer is
// used unguarded here, as in the original.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_InitDefaultProtoFortress(CFortYardScreen *self) {
    self->m_defaultCamDistance = 10000.0f;
    self->m_defaultCamHeight = 10000.0f;

    uint8_t *fort = (uint8_t *)*(uint32_t *)g_pCameraController_5bde80;
    float dist = *(float *)(fort + 0x1fc);
    self->m_camDistance = dist;
    self->m_camDistSaved = dist;
    float h = *(float *)(fort + 0x200);
    self->m_camHeight = h;
    self->m_camHeightSaved = h;
    self->m_camParam20c = *(int32_t *)(fort + 0x20c);
    self->m_camParam2a0 = *(int32_t *)(fort + 0x2a0);
    self->m_camParam12d = (int32_t)(*(int8_t *)(fort + 0x12d));

    *(float *)(fort + 0x1fc) = 10000.0f;
    *(float *)(fort + 0x200) = self->m_defaultCamHeight;
    *(int32_t *)(fort + 0x1d68) = 0;
    *(int32_t *)(fort + 0x1d70) = 0;
    *(int32_t *)(fort + 0x1d6c) = 0;
    *(float *)(fort + 0x1d74) = 1.0f;

    self->m_resourceOreQuantity = 0.0f;
    self->m_resourceEnergyQuantity = 0.0f;
    self->m_resourceCrystalQuantity = 0.0f;

    uint8_t *comp = *(uint8_t **)(fort + 0xbc);   // 0x4f7d7b/0x4f7d81: unguarded chain
    uint8_t *def = *(uint8_t **)(comp + 0x54c);   // (no TEST/Jcc in the asm)
    self->m_commandTier = *(uint8_t *)(def + 0x48) - 8;   // 0x4f7d87 byte DL, 0x4f7d8a SUB 8

    strcpy((char *)(fort + 0x2ed), (const char *)kStrProtoFort_56d044);   // "Proto-Fort"
    *(int32_t *)(fort + 0x2a4) = 1;

    CCameraController_SnapToTargetFortress(g_pCameraController_5bde80);  // tail JMP, this = *0x5bde80
}
// RE_SELFTEST_SKIP(0x004f7c80): the tail CALL 0x004adf50 always runs 0x004ae220 when
// the fortress pointer is non-NULL (0x004adf57 guard), and that reads [0x005bbe64]+0x1
// (0x004ae26e/7b - the image holds 0 there, Ghidra read_memory 2026-11-19) plus
// fort+0x4700/fort+0x1c18 (0x004ae236/47): the camera world-recompute fixture, not a
// yard-screen one.
RE_REPLACE_SIG(0x004f7c80, CFortYardScreen_InitDefaultProtoFortress, "screens", "ba00401c46");

// ---------------------------------------------------------------------------
// 0x004f7de0 __thiscall(self, int costDelta), RET 4.  Draws the "<balance>
// <+cost>" preview line under the point balance while a +/- button is hovered.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_RenderCostDeltaPreview(CFortYardScreen *self, int costDelta) {
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0x13);
    CRT_sprintf(self->m_textBuffer, (const char *)kFmtPctD_54a758, self->m_fortPointsCurrent);
    int curW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, self->m_textBuffer);

    int fontHeight = *(int8_t *)((uint8_t *)*(void ***)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
    int yPos = fontHeight + 0x15;

    const char *fmt = (costDelta < 0) ? (const char *)kFmtPctD_54a758    // "%d"
                                      : (const char *)kFmtPlusPctD_56d050;   // "+%d"
    CRT_sprintf(self->m_textBuffer, fmt, costDelta);
    int deltaW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, self->m_textBuffer);

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0x13);
    int xPos = (curW >> 1) + 0x24f - deltaW;
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_textBuffer, g_pBackBuffer_5fe230, xPos, yPos, 0, 0);
}
// RE_SELFTEST_SKIP(0x004f7de0): every path calls CFontManager_SelectAndLoadFont
// 0x004ff140 (0x004f7def/0x004f7e75), GetStringWidth 0x00500550 (0x004f7e13/0x004f7e5e)
// and DrawTextLine 0x004ffc10 (0x004f7e92) on g_pFontManager_5b7e50 - the font-manager
// fixture is the open Q59 item; CRT_sprintf 0x00528320 itself is fine.
RE_REPLACE_SIG(0x004f7de0, CFortYardScreen_RenderCostDeltaPreview, "screens", "515355568b");

// ---------------------------------------------------------------------------
// 0x004f7ea0 __thiscall(self), RET 0.  One class tier down, if the budget
// allows; otherwise the "not enough points" modal.  Verified byte-by-byte at
// 0x4f7ea0..0x4f7f5f in this session.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_DowngradeFortressClass(CFortYardScreen *self) {
    if (self->m_classTier <= 0) {              // MOV AL,[ESI+0x119]; TEST AL,AL; JLE
        SoundPlayChannel(g_SoundMgr_5b78c8, 0x9d);
        return;
    }
    const int32_t *caps = &g_budgetTierCap;
    int diff = caps[self->m_classTier] - caps[self->m_classTier - 1];
    if (diff > self->m_fortPointsCurrent) {
        ShowOkCancelModalDialog((const char *)kStrBuildPtsChangeQ_56d054, 0, kFortYardModalCallback_004f88f0);
        return;
    }

    SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);
    self->m_classTier--;
    *(uint8_t *)((uint8_t *)*(uint32_t *)g_pCameraController_5bde80 + 0x1d79) = self->m_classTier;  // unguarded
    self->m_fortPointsDelta += caps[self->m_classTier] - caps[self->m_classTier + 1];
    self->m_classBtnState2 = 2;
    self->m_pointAnimDown = 1;
}
// RE_SELFTEST_SKIP(0x004f7ea0): every path calls SoundPlayChannel 0x005220f0
// (0x004f7eec / 0x004f7f50 on g_SoundMgr_5b78c8) or ShowOkCancelModalDialog 0x004fd410
// (0x004f7eda, modal loop); the tier-cap table at 0x0054633c is game data no test body
// may write.
RE_REPLACE_SIG(0x004f7ea0, CFortYardScreen_DowngradeFortressClass, "screens", "568bf18a86");

// ---------------------------------------------------------------------------
// 0x004f7f60 __thiscall(self), RET 0.  Moves at most +-10000 points per frame
// from the pending Delta into Current, with the one-shot up/down sound cues.
// EBX is XORed to 0 at 0x4f7f64 and used as the zero operand.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_AnimateFortPointBalanceChange(CFortYardScreen *self) {
    if (self->m_fortPointsDelta < 0) {
        if (self->m_pointAnimDown != 0)
            SoundPlayChannel(g_SoundMgr_5b78c8, 0x9f);
        self->m_pointAnimDown = 0;
        self->m_classBtnState2 = 2;
        if (self->m_fortPointsDelta < -9999) {     // CMP EAX,0xffffd8f0
            self->m_fortPointsCurrent -= 10000;
            self->m_fortPointsDelta += 10000;
        } else {
            self->m_fortPointsCurrent += self->m_fortPointsDelta;
            self->m_fortPointsDelta = 0;
        }
    } else {
        if (self->m_pointAnimUp != 0)
            SoundPlayChannel(g_SoundMgr_5b78c8, 0x9e);
        self->m_pointAnimUp = 0;
        self->m_classBtnState = 2;
        if (self->m_fortPointsDelta < 10000) {
            self->m_fortPointsCurrent += self->m_fortPointsDelta;
            self->m_fortPointsDelta = 0;
        } else {
            self->m_fortPointsCurrent += 10000;
            self->m_fortPointsDelta -= 10000;
        }
        CAnimatedSprite_BlitCurrentFrame(&self->m_animatedSprites[6], g_pBackBuffer_5fe230);
        CAnimatedSprite_AdvanceFrameFixedPoint(&self->m_animatedSprites[6], 0x100);
    }

    if (self->m_fortPointsCurrent < 0)
        self->m_fortPointsCurrent = 0;
}
RE_REPLACE_SIG(0x004f7f60, CFortYardScreen_AnimateFortPointBalanceChange, "screens", "53568bf133");

// ---------------------------------------------------------------------------
// 0x004f8070 __thiscall(self, int x, int y), RET 8.  Hit-tests and reports the
// cursor zone (3 = an active UI zone).  Ghidra decompile of 0x4f8070 read in
// this session: g_MenuEngineFlag_5b7be0 = 0, call 0x4f5d40(x,y), the 0x16 byte gate, the
// g_pModalDialog_5b9a18 modal gate returning 3, then the switch over 6..0x15, 0x20,
// 0x21, 0xff.
// ---------------------------------------------------------------------------
int __attribute__((thiscall)) CFortYardScreen_HitTestUIZone(CFortYardScreen *self, int x, int y) {
    g_MenuEngineFlag_5b7be0 = 0;
    CFortYardScreen_HitTestMaskAtCursor(self, x, y);
    if (self->m_isTestDriving == 0) {
        if (g_pModalDialog_5b9a18 != nullptr)
            return 3;
        switch (self->m_hoveredControlId) {
        case 6: case 7: case 8: case 9: case 10:
        case 11: case 12: case 13: case 14: case 15:
        case 16: case 17: case 18: case 19: case 20:
        case 21: case 0x20: case 0x21: case 0xff:
            g_MenuEngineFlag_5b7be0 = 1;
            return 3;
        default:
            break;
        }
    }
    return 0;
}
RE_REPLACE_SIG(0x004f8070, CFortYardScreen_HitTestUIZone, "screens", "8b44240856");

// ---------------------------------------------------------------------------
// 0x004f81f0 __thiscall(self, int a, int b), RET 8.  A three-byte stub
// ("c2 08 00" then 13 bytes of 0x90 pad, next entry at 0x4f8200): the yard's
// do-nothing handler.  Hooking it is W7-allowed: the 5 patched bytes cover
// RET 8 plus two pad bytes, no function entry lies inside them.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_NoOp(CFortYardScreen *self, int a, int b) {
    (void)self; (void)a; (void)b;
}
RE_REPLACE_SIG(0x004f81f0, CFortYardScreen_NoOp, "screens", "c208009090");

// ============================================================================
// I25 final chunk (19/19): the yard load/save pair, the resource-slider
// rebalance, the tech-downgrade confirm callback, the reset-to-Proto-Fort
// helper, and the encyclopedia open/ctor pair.  All seven re-read from
// decomp/strat_all.asm this session (0x004f8200..0x004f8827, 0x004f8b70..
// 0x004f91ed).  Deviations from M040_reply.txt are listed in RE_NOTES.md
// ("I25 19/19").
// ============================================================================

// ---------------------------------------------------------------------------
// 0x004f8200 __thiscall(self, filename), RET 4.  Loads `filename` over the
// proto fortress (g_FortressFreeList) via CFortress_InitFromSpawn (0x42cf50),
// carrying the current camera/campaign state out of the live fortress (or the
// screen's defaults when there is none), then copies the loaded proto stats
// into the screen.  mgr = g_pCameraController_5bde80, fort = *mgr; no null guards.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004f8200): the tail CALL 0x0042cf50 (CFortress_InitFromSpawn,
// 0x004f82c1) is unconditional fortress load/heap work; its this is EDI = [0x00574cc0]
// (g_FortressFreeList, read at 0x004f8225, NULL at startup -> faults); the live-fort
// branch calls CFortress_Shutdown 0x0042d870 (0x004f827a) and the tail does unguarded
// writes through [0x005bde80] (mgr+0x38 at 0x004f82d0, fort+0x2a4 at 0x004f82da).
void __attribute__((thiscall)) CFortYardScreen_LoadFortressFileIntoYard(CFortYardScreen *self, const char *filename) {
    uint32_t spawnParams[8];                            // 0x004f8200: SUB ESP,0x20, none initialised first
    spawnParams[0] = (uint32_t)(uintptr_t)filename;     // 0x004f820c
    spawnParams[5] = 0x3fd7ef01u;                       // 0x004f8216: x87 constant bits pre-set
    spawnParams[7] = 0;                                 // 0x004f821e
    // spawnParams[6] is only ever given its LOW BYTE (0x004f8266 / 0x004f82b0);
    // the upper 24 bytes stay stack garbage in the original - reproduced.
    // EDI = [0x574cc0] is read at 0x004f8225, BEFORE CFortress_Shutdown, which links the
    // live fort into that free list (fortress.cpp 0x0042dad2). Reading it after the
    // shutdown inits the just-freed fort instead of the proto (PT5 crash, proto+0xbc NULL).
    uint8_t *proto = (uint8_t *)g_FortressFreeList;     // 0x004f8225 MOV EDI,[0x574cc0]
    if (*(void **)g_pCameraController_5bde80 != 0) {                      // 0x004f822b TEST fort
        uint8_t *fort = (uint8_t *)*(void **)g_pCameraController_5bde80;
        spawnParams[1] = *(uint32_t *)(fort + 0x1fc);   // 0x004f8236
        spawnParams[2] = *(uint32_t *)(fort + 0x200);   // 0x004f8242
        spawnParams[3] = *(uint32_t *)(fort + 0x20c);   // 0x004f824e
        spawnParams[4] = *(uint32_t *)(fort + 0x2a0);   // 0x004f825a
        *(uint8_t *)&spawnParams[6] = fort[0x12d];      // 0x004f8266
        *(uint32_t *)(fort + 0x1f8) = 0;                // 0x004f826c
        CFortress_Shutdown(fort);                       // 0x004f827a
    } else {
        memcpy(&spawnParams[1], &self->m_defaultCamDistance, 4);     // 0x004f8294 bit copy
        memcpy(&spawnParams[2], &self->m_defaultCamHeight, 4);       // 0x004f829e
        spawnParams[3] = (uint32_t)self->m_camParam20c;              // 0x004f82a8
        spawnParams[4] = (uint32_t)self->m_camParam2a0;              // 0x004f82ac
        *(uint8_t *)&spawnParams[6] = (uint8_t)self->m_camParam12d;  // 0x004f82b0
    }
    CFortress_InitFromSpawn((CFortress *)proto, spawnParams, -1.0f, 0);  // 0x004f82bf, ECX = EDI
    *(uint32_t *)((uint8_t *)g_pCameraController_5bde80 + 0x38) = 1;               // 0x004f82d0 mgr+0x38
    *(uint32_t *)((uint8_t *)*(void **)g_pCameraController_5bde80 + 0x2a4) = 1;             // 0x004f82da fort reloaded, unguarded
    self->m_classTier = (int8_t)proto[0x1d79];          // 0x004f82e0
    self->m_fortPointsDelta = 0;                        // 0x004f82ec
    self->m_fortressParam15 = proto[0x1d78];            // 0x004f82f2
    self->m_techLevel = (uint8_t)(x87_ftol((long double)*(float *)(proto + 0x1d74) )- 1); // 0x004f82fb: __ftol(0x5283d0) truncates
    uint8_t *comp = *(uint8_t **)(proto + 0xbc);        // 0x004f830e
    uint8_t *def = *(uint8_t **)(comp + 0x54c);         // 0x004f8315, no null tests
    self->m_commandTier = (uint8_t)(def[0x48] - 8);     // 0x004f8320
    self->m_resourceEnergyQuantity  = *(float *)(proto + 0x1d70);  // 0x004f8326
    self->m_resourceCrystalQuantity = *(float *)(proto + 0x1d6c);  // 0x004f8332
    self->m_resourceOreQuantity     = *(float *)(proto + 0x1d68);  // 0x004f833e
    Fortress_NormalizePower(proto);                     // 0x004f834c (call via VA lands on fortfile.cpp rebuild)
    self->m_resourceEnergyRatio  = *(float *)(proto + 0x1d70);     // 0x004f8351 re-read AFTER normalize
    self->m_resourceCrystalRatio = *(float *)(proto + 0x1d6c);     // 0x004f835d
    self->m_resourceOreRatio     = *(float *)(proto + 0x1d68);     // 0x004f8369
    *(float *)(proto + 0x1d70) = 0.0f;                  // 0x004f8377
    *(float *)(proto + 0x1d6c) = 0.0f;                  // 0x004f837d
    *(float *)(proto + 0x1d68) = 0.0f;                  // 0x004f8383
    int total = CFortress_CalculateTotalPointCost(proto);          // 0x004f8389 (RET 0), EAX
    int pts = (&g_budgetTierCap)[(int)self->m_classTier] - total;  // 0x004f838e MOVSX tier + [EDX*4+0x546340], SUB
    self->m_fortPointsCurrent = pts;                    // 0x004f839e
    self->m_fortPointsTarget = pts;                     // 0x004f83a4
    CFortYardScreen_RecalculateResourceAllocations(self);          // 0x004f83ac (lands on the rebuild below)
    self->m_isModified = 0;                             // 0x004f83b1
}
RE_REPLACE_SIG(0x004f8200, CFortYardScreen_LoadFortressFileIntoYard, "screens", "83ec208b44");

// ---------------------------------------------------------------------------
// 0x004f83c0 __thiscall(self, fortName, filePath), RET 8, returns 1 on a
// successful write.  Unguarded: the asm dereferences *0x5bde80 first thing
// (0x004f83c0..0x004f83c9).  The asm reloads mgr->fort before each of the
// trailing stores; the fortress cannot change there, so the cached pointer
// stands.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004f83c0): Fortress_SaveFortFile 0x0042a520 at 0x004f844f writes
// a file (fortfile.cpp); the body also inlines a strcpy into fort+0x2ed
// (0x004f83d0..0x004f83f1) through the unguarded [0x005bde80]+0 walk (0x004f83c5/0x004f83c9)
// and an inline strcmp vs kStrWinss_56c66c at 0x004f848a.
int __attribute__((thiscall)) CFortYardScreen_SaveFortressFileFromYard(CFortYardScreen *self, const char *fortName, const char *filePath) {
    uint8_t *fort = (uint8_t *)*(void **)g_pCameraController_5bde80;
    strcpy((char *)(fort + 0x2ed), fortName);                    // inline strcpy incl. NUL, 0x004f83d0..0x004f83f1
    *(int32_t *)(fort + 0x318) = self->m_fortPointsCurrent;      // 0x004f8406
    *(float *)(fort + 0x1d70) = self->m_resourceEnergyQuantity;  // 0x004f8419
    *(float *)(fort + 0x1d6c) = self->m_resourceCrystalQuantity; // 0x004f842d
    *(float *)(fort + 0x1d68) = self->m_resourceOreQuantity;     // 0x004f8441
    int ok = Fortress_SaveFortFile(fort, filePath) != 0;         // 0x004f844f; SETNZ of TEST AL,AL (0x004f8454)
    *(float *)(fort + 0x1d70) = 0.0f;                            // 0x004f8469..0x004f8484
    *(float *)(fort + 0x1d6c) = 0.0f;
    *(float *)(fort + 0x1d68) = 0.0f;
    if (strcmp((const char *)kStrWinss_56c66c, filePath) != 0) {       // inline strcmp vs "winss", 0x004f848a
        self->m_isModified = 0;                                  // 0x004f84bd
        self->m_fortPointsTarget = self->m_fortPointsCurrent;    // 0x004f84c3
    }
    return ok;
}
RE_REPLACE_SIG(0x004f83c0, CFortYardScreen_SaveFortressFileFromYard, "screens", "a180de5b00");

// ---------------------------------------------------------------------------
// 0x004f84e0 __thiscall(self), RET 0.  Clamps the three ratios into [0,1]
// (crystal, then energy, then ore = 1.0 - energy - crystal clamped) and
// derives the quantities from m_fortPointsCurrent.  i386 evaluates the float
// expressions in x87 extended precision (FLT_EVAL_METHOD=2), matching the
// original's single-rounded FSTP stores.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CFortYardScreen_RecalculateResourceAllocations(CFortYardScreen *self) {
    if (self->m_resourceCrystalRatio > g_float_1_0) self->m_resourceCrystalRatio = g_float_1_0; // 0x004f84e6
    // lower clamps: FCOMP + TEST AH,0x1 tests C0, which is ALSO set when the compare
    // is unordered -> NaN clamps to 0 (and -0.0 does not). Plain C `x < 0.0f` would
    // skip NaN (selftest 0x004f84e0 case 22: crystal/energy +0x1b8/+0x1bc stayed NaN).
    if (!(self->m_resourceCrystalRatio >= g_float_0_0)) self->m_resourceCrystalRatio = 0.0f;   // 0x004f84fd
    if (self->m_resourceEnergyRatio > g_float_1_0)  self->m_resourceEnergyRatio  = g_float_1_0; // 0x004f8518
    if (!(self->m_resourceEnergyRatio >= g_float_0_0))  self->m_resourceEnergyRatio  = 0.0f;    // 0x004f8535
    // 142-fix-4: 004f854e-66 is FLD dword 1.0, FSUB dword [ECX+0x1b8], FSUB dword
    // [ECX+0x1bc], FCOM dword [0x0053d9c4], FSTP dword [ECX+0x1b4]: the difference
    // chain sits 80-bit in ST(0) and the `> 1.0` compare (TEST AH,0x41 / JNZ) sees the
    // REGISTER value, not the stored float. A float-typed C chain rounds twice under
    // -ffloat-store (selftest 4f84e0 case 192 failed +0x1b4 by 1 ulp in the fstore
    // lane), so evaluate it long double and clamp against the long double.
    long double ore = (long double)g_float_1_0 - (long double)self->m_resourceEnergyRatio
                      - (long double)self->m_resourceCrystalRatio;
    self->m_resourceOreRatio = (float)ore;                                                        // FSTP @0x004f8566
    if (ore > (long double)g_float_1_0) self->m_resourceOreRatio = g_float_1_0;                   // 0x004f8560 FCOM before the store
    if (!(self->m_resourceOreRatio >= g_float_0_0)) self->m_resourceOreRatio = 0.0f;              // 0x004f857d reloads the float
    // 0x004f8596 FILD keeps the point count EXTENDED on the stack and every product
    // (FMUL ST2/ST3 at 0x004f85a8/5b2/5b6) reuses that one exact value; each quantity
    // is a single FSTP rounding. Declaring pts `float` adds a 24-bit rounding first.
    long double pts = (long double)self->m_fortPointsCurrent;
    // The quantity FLDs at 0x004f859c/5aa/5a8 read the clamp stores back from memory,
    // i.e. the FLOAT-ROUNDED ratios, not the x87 extended intermediates (GCC otherwise
    // keeps the extended `1.0 - energy - crystal` in a register; selftest 0x004f84e0
    // case 5: oreQuantity +0x1c0 was 1 ulp high). The volatile reads force that reload.
    volatile float *pe = &self->m_resourceEnergyRatio,
                 *pc = &self->m_resourceCrystalRatio,
                 *po = &self->m_resourceOreRatio;
    self->m_resourceEnergyQuantity  = *pe * pts;                       // FSTP +0x1c4 (0x004f85ca)
    self->m_resourceCrystalQuantity = *pc * pts * g_float_1_9;         // FSTP +0x1c8 (x1/9, 0x004f85ba)
    self->m_resourceOreQuantity     = *po * pts * g_float_0_25;        // FSTP +0x1c0 (x1/4, 0x004f85c2)
}
RE_REPLACE_SIG(0x004f84e0, CFortYardScreen_RecalculateResourceAllocations, "screens", "d981bc0100");

// ---------------------------------------------------------------------------
// 0x004f85f0 __thiscall(self, char result), RET 4.  Ok/Cancel confirmation
// callback (shown via 0x4fd410 from the gap stub at 0x004f8890, which calls
// this with the dialog result): only result == 2 runs the body (MOVSX/DEC
// sequence at 0x004f85f0).  Unguarded dereferences throughout.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004f85f0): result==2 (guards 0x004f85f5..0x004f85fd; other values
// return at 0x004f86fa without a single write, an empty test) runs the unguarded
// [0x005bde80]+0 fort walk (0x004f8603/0x004f860b, FSTP fort+0x1d74 at 0x004f861a),
// CCameraController_InitDefaultUnitSelections 0x004afe60 at 0x004f864c, a comp loop
// whose arm faults on [comp+0x54c] (0x004f867f, no null test) and reaches
// SoundPlayChannel 0x005220f0 (0x004f86ad), and two unconditional
// CUiTreeNode_RebuildFortBuildTree 0x0047f7d0 tails with the static UI trees
// [0x005b6ec8]/[0x005b6f5c] (0x004f86dd/0x004f86f1) - a live build-tree fixture.
void __attribute__((thiscall)) CFortYardScreen_ConfirmDecreaseTechLevelCallback(CFortYardScreen *self, char result) {
    if ((int)result != 2) return;                               // 0x004f85f0..: MOVSX EAX,[ESP+4]; DEC; JZ; DEC; JNZ exit
    uint8_t *fort = (uint8_t *)*(void **)g_pCameraController_5bde80;              // 0x004f8603, no guard
    *(float *)(fort + 0x1d74) -= g_float_1_0;                   // 0x004f860e
    self->m_fortPointsCurrent += self->m_techUpgradeCost[(int)(int8_t)self->m_techLevel]; // 0x004f8620: index BEFORE decrement
    self->m_techLevel = (uint8_t)(self->m_techLevel - 1);       // DEC at 0x004f8638, stored 0x004f8640
    CCameraController_InitDefaultUnitSelections(g_pCameraController_5bde80);   // 0x004f8646/0x004f864c: this = mgr VALUE
    for (int i = 0; ; i++) {                                    // loop head 0x004f865a (mgr/fort reloaded per iteration)
        uint8_t *f = (uint8_t *)*(void **)g_pCameraController_5bde80;
        int count = *(int32_t *)(f + 0x3d8c);
        if (i >= count) break;                                  // 0x004f866a
        uint8_t *comp = (*(uint8_t ***)(f + 0x3d90))[i];       // 0x4f8672 MOV ECX,[EAX+0x3d90] = ptr; 0x4f8678 [ECX+EDI*4]
        uint8_t *def = *(uint8_t **)(comp + 0x54c);             // 0x004f867f, no null test
        if (*(float *)(def + 0x0c) > *(float *)(f + 0x1d74)) {  // component tech > new fortress tech
            int16_t type = *(int16_t *)(def + 0x48);            // 0x004f8695 (word)
            if (type < 8 || type > 12) {                        // 0x004f8699 CMP,8 JL / 0x004f869f CMP,0xc JG
                SoundPlayChannel(g_SoundMgr_5b78c8, 0x1e);          // 0x004f86a5..ad
                *(int32_t *)(comp + 0x3dc) = 0;                 // 0x004f86b2..c4
                *(int32_t *)(comp + 0x3e4) = 0;
                *(int32_t *)(comp + 0x3e0) = 0;
                *(int32_t *)(comp + 0x3ec) = 0;
                *(int32_t *)(comp + 0x444) = 1;                 // 0x004f86ca
            }
        }
    }
    CUiTreeNode_RebuildFortBuildTree(g_uiBuildTree1, *(void **)g_pCameraController_5bde80, 1);  // 0x004f86d3..dd
    CUiTreeNode_RebuildFortBuildTree(g_uiBuildTree2, *(void **)g_pCameraController_5bde80, 0);  // 0x004f86e2..f1
}
RE_REPLACE_SIG(0x004f85f0, CFortYardScreen_ConfirmDecreaseTechLevelCallback, "screens", "0fbe442404");

// ---------------------------------------------------------------------------
// 0x004f8700 __thiscall(self), RET 0.  Re-enters the yard by loading the
// stock "winss"-style default fort and wiping it back to a blank Proto
// Fortress (class Ionus, budget caps[0], 34/33/33 % split).  Fully unguarded
// (0x004f872f.., 0x004f8802..).
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004f8700): File_ResolveAssetPath 0x004d3f90 at 0x004f871e (VFS/
// Win32 asset search) and CFortYardScreen_LoadFortressFileIntoYard 0x004f8200 at
// 0x004f872a (itself skipped above); the tail is an unguarded [0x005bde80]+0 walk:
// inline strcpy into fort+0x2ed (0x004f872f..0x004f875f) and the def chain
// [[mgr]+0]+0xbc -> +0x54c byte +0x48 (0x004f8802..0x004f881a).
void __attribute__((thiscall)) CFortYardScreen_ResetToBlankProtoFort(CFortYardScreen *self) {
    char pathBuf[260];                                          // SUB ESP,0x104 at 0x004f8700
    File_ResolveAssetPath(pathBuf, (const char *)kStrHuman_56d0a0,
                          (const void *)kFortSearchDirs_566e90, (const void *)g_FortExtList_566ea8); // dirs, then exts (.for/.frt)
    CFortYardScreen_LoadFortressFileIntoYard(self, pathBuf);    // 0x004f8733: direct call to the rebuild
    uint8_t *fort = (uint8_t *)*(void **)g_pCameraController_5bde80;
    strcpy((char *)(fort + 0x2ed), (const char *)kStrProtoFort_56d044);   // "Proto Fortress" (0x004f8745.. inline strcpy)
    self->m_classTier = 0;                                      // 0x004f8766
    self->m_fortPointsCurrent = g_budgetTierCap;                // 0x004f876c (dword [0x546340], caps[0])
    self->m_fortPointsTarget = g_budgetTierCap;                 // 0x004f8778
    self->m_fortPointsDelta = 0;                                // 0x004f8784
    self->m_isModified = 0;                                     // 0x004f878a
    *(float *)(fort + 0x1d68) = 0.0f;                           // 0x004f8794.. (fort reloaded 0x004f8790)
    *(float *)(fort + 0x1d70) = 0.0f;
    *(float *)(fort + 0x1d6c) = 0.0f;
    *(float *)(fort + 0x1d74) = 1.0f;                           // tech level 1
    *(uint32_t *)(fort + 0x2a4) = 1;                            // 0x004f87c2
    self->m_resourceOreQuantity = 0.0f;                         // 0x004f87cc.. (also crystal, energy: all three 0)
    self->m_resourceCrystalQuantity = 0.0f;
    self->m_resourceEnergyQuantity = 0.0f;
    self->m_resourceEnergyRatio = 0.34f;                        // 0x004f87dd (immediate 0x3eae147b)
    self->m_resourceCrystalRatio = 0.33f;                       // 0x004f87e7 (0x3ea8f5c3), stored to +0x1bc...
    self->m_resourceOreRatio = 0.33f;                           // ...and +0x1b4 (same EAX)
    // chain at 0x004f8802..: fort=[mgr]; comp=[fort+0xbc]; def=[comp+0x54c];
    // MOVSX byte [def+0x48], SUB 8 -> all unguarded, written inline below.
    uint8_t *fortNow = (uint8_t *)*(void **)g_pCameraController_5bde80;
    uint8_t *compNow = *(uint8_t **)(fortNow + 0xbc);
    uint8_t *defNow = *(uint8_t **)(compNow + 0x54c);
    self->m_commandTier = (uint8_t)(defNow[0x48] - 8);          // 0x004f881a
}
RE_REPLACE_SIG(0x004f8700, CFortYardScreen_ResetToBlankProtoFort, "screens", "81ec040100");

// ---------------------------------------------------------------------------
// 0x004f8bc0 __thiscall(self, int initialCategory), RET 4, returns self.
// Builds the encyclopedia screen: 21 sprite ctors, three DaveArchives
// (UnitArt1/UnitArt2/Library), 19 library sprites, an offscreen surface,
// the hit mask, a 10-rect dirty tracker, the unit tables and the UI layout.
// Re-read from 0x004f8bc0..0x004f91ed this session; where the reply differed
// (arg order at 0x004f8d06, +0x1400 = &sprites[19], no null checks,
// sprites[19].width/height instead of "scale/height") the asm stands.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004f8bc0): QuickSurfaceCreate 0x00500bc0 at 0x004f8cfd (DirectDraw
// surface create), three File_ResolveAssetPath 0x004d3f90 + CDaveArchive_OpenAndReadDirectory
// 0x004fd830 pairs (0x004f8d1b/29, 0x004f8d41/4f, 0x004f8d67/75 - DAVE archive file I/O
// into 0x005bbf70/0x005bc0b0/0x005bb410), 20 SpriteSheet_Load3 0x00502f80 calls
// (0x004f8d85..0x004f8f5c) and Load8BitMaskImageFromArchive 0x00500e80 at 0x004f8f6b;
// the layout tail also needs LoadStringTableResource 0x004f2150 (Win32 resource at
// 0x004f8fae) and CFontManager_SelectAndLoadFont 0x004ff140 (0x004f8fc1, Q59 fixture).
CEncyclopediaScreen *__attribute__((thiscall)) CEncyclopediaScreen_Ctor(CEncyclopediaScreen *self, int initialCategory) {
    for (int i = 0; i < 21; i++)                                // 0x004f8bd4..0x004f8cb4: 21 unrolled calls
        CSpriteSurface_Ctor(&self->m_sprites[i]);
    const void *dirList[3];                                     // 0x004f8cc1..: three dwords on the stack
    dirList[0] = (const void *)ADDR_DIR0_559d00;
    dirList[1] = (const void *)ADDR_DIR1_559cf8;
    dirList[2] = 0;
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3);           // 0x004f8cb9
    self->m_screenState = 1;                                       // 0x004f8ce5
    self->m_mode = initialCategory;                 // 0x004f8cde/0x004f8cec
    self->m_offscreenSurf = QuickSurfaceCreate(g_nScreenWidth_5b75e0, g_nScreenHeight_5b7834); // 0x004f8cef..0x004f8d15 (MOVSX w,h)
    char pathBuf[256];                                          // [ESP+0x100] region, 256 B
    File_ResolveAssetPath(pathBuf, (const char *)kStrRdataUnitArt1Blk_56d420, dirList, (const void *)g_ExtListBuf_5d49b8); // "UnitArt1"
    CDaveArchive_OpenAndReadDirectory(pathBuf, g_unitArt1Archive);           // 0x004f8d20/29
    File_ResolveAssetPath(pathBuf, (const char *)kStrRdataUnitArt2Blk_56d40c, dirList, (const void *)g_ExtListBuf_5d49b8); // "UnitArt2"
    CDaveArchive_OpenAndReadDirectory(pathBuf, g_unitArt2Archive);           // 0x004f8d46/4f
    File_ResolveAssetPath(pathBuf, (const char *)kStrRdataLibraryBlk_56d3f8, dirList, (const void *)g_ExtListBuf_5d49b8); // "Library"
    CDaveArchive_OpenAndReadDirectory(pathBuf, g_libraryArchive);            // 0x004f8d6c/75
    // Sprite ids in exact asm call order, all from g_libraryArchive with scale 0:
    SpriteSheet_Load3(&self->m_sprites[0],  0, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8d85
    SpriteSheet_Load3(&self->m_sprites[2],  4, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8d99
    SpriteSheet_Load3(&self->m_sprites[3],  6, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8dad
    SpriteSheet_Load3(&self->m_sprites[4],  8, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8dc1
    SpriteSheet_Load3(&self->m_sprites[5], 10, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8dd5
    SpriteSheet_Load3(&self->m_sprites[6], 14, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8de9
    SpriteSheet_Load3(&self->m_sprites[7], 16, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8dfd
    SpriteSheet_Load3(&self->m_sprites[8], 18, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e11
    SpriteSheet_Load3(&self->m_sprites[9], 20, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e25
    SpriteSheet_Load3(&self->m_sprites[11],30, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e39
    SpriteSheet_Load3(&self->m_sprites[12],32, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e4d
    SpriteSheet_Load3(&self->m_sprites[10],28, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e61
    SpriteSheet_Load3(&self->m_sprites[13],34, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e75
    SpriteSheet_Load3(&self->m_sprites[14],36, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e89
    SpriteSheet_Load3(&self->m_sprites[15],38, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8e9d
    SpriteSheet_Load3(&self->m_sprites[16],40, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8eb1
    SpriteSheet_Load3(&self->m_sprites[19],47, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8ec1 (EBP)
    SpriteSheet_Load3(&self->m_sprites[20],49, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8ed5
    SpriteSheet_Load3(&self->m_sprites[1],  2, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8ee5 (EBX)
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[1],  self->m_sprites[0].surface); // 0x004f8eef
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[10], self->m_sprites[0].surface); // 0x004f8efd
    self->m_scrollUpSprite = &self->m_sprites[19];           // 0x004f8f05 (MOV [ESI+0x1400],EBP)
    self->m_scrollDownSprite = &self->m_sprites[19];         // 0x004f8f0e
    if (self->m_mode == 1) {                      // 0x004f8f0b/0x004f8f16
        SpriteSheet_Load3(&self->m_sprites[17], 12, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8f28 jumps into 0x004f8f5c
    } else if (self->m_mode == 0) {               // 0x004f8f14 JZ 0x004f8f2a
        SpriteSheet_Load3(&self->m_sprites[17], 42, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8f3b
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[17], self->m_sprites[0].surface);    // 0x004f8f45
        CSpriteSurface_ReleaseSurface(&self->m_sprites[17]);                                   // 0x004f8f4c
        SpriteSheet_Load3(&self->m_sprites[17], 44, (uint32_t)(uintptr_t)g_libraryArchive, 0); // 0x004f8f5c
    }
    self->m_maskImage = Load8BitMaskImageFromArchive(0x2d, g_libraryArchive);  // 0x004f8f61..0x004f8f6b
    self->m_maskHeader = self->m_maskImage;                                  // 0x004f8f78 (same EAX)
    void *trackerMem = Mem_Alloc(0x10);                                    // 0x004f8f70/0x004f8f7e
    self->m_dirtyTracker = trackerMem ? CDirtyRectTracker_Construct(trackerMem, 10) : 0; // 0x004f8f88..0x004f8f97
    Explore_LoadUnitData();                                                  // 0x004f8f9d
    CEncyclopediaScreen_PopulateUnitCategoryLists(self);                     // 0x004f8fa4
    self->m_stringTable = LoadStringTableResource(4);                        // 0x004f8fa9/0x004f8fae (rebuild of 0x4f2150)
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10);                       // 0x004f8fb9..0x004f8fc1
    // font height = MOVSX byte [[g_pFontManager_5b7e50]+8 + 0x21d]; the asm reloads the
    // manager at 0x004f8fc6/0x004f9002/0x004f901d/0x004f9023 - one read stands.
    int fontHeight = (int)(int8_t)*(uint8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
    self->m_listBox[0] = 0x1b3;                               // 0x004f8fd6
    self->m_listBox[2] = 0x275;                               // 0x004f8fe0
    self->m_listBox[1] = 2 * fontHeight + 0x125;              // 0x004f8fea LEA ECX,[EAX+EAX+0x125]
    self->m_listBox[3] = 0x196;                               // 0x004f8ff1/0x004f8ffc
    self->m_visibleCount = (0x196 - self->m_listBox[1]) / fontHeight;        // 0x004f9008..0x004f9017 (CDQ/IDIV signed)
    self->m_listBox[3] = self->m_visibleCount * fontHeight + self->m_listBox[1]; // 0x004f902d..0x004f9038
    if (self->m_mode == 0) self->m_activeTab = 5; // 0x004f903e JZ -> 0x004f904c
    else if (self->m_mode == 1) self->m_activeTab = 6;           // 0x004f9040/0x004f9043
    for (int i = 0; i < 7; i++) {                             // 0x004f9053..0x004f9076
        self->m_scrollOffsets[i] = 0;                         // [EAX+0x1c]
        self->m_hoveredUnitIndices[i] = -1;                   // [EAX], EBP=-1
        self->m_selectedItems[i] = (self->m_listCounts[i] != 0) ? 0 : -1;    // [EAX+0x38] test
    }
    // Layout table (0x004f9078..0x004f910e); EDI=sprites[19].height, ECX=width.
    int height19 = self->m_sprites[19].height;                // +0x13a4 (0x004f907e)
    int width19  = self->m_sprites[19].width;                 // +0x13a0 (0x004f908c)
    int right    = self->m_listBox[2] - 7;                    // 0x004f90b3
    self->m_scrollUpArrowRect[1] = self->m_listBox[1];        // +0x100
    self->m_scrollUpArrowRect[3] = self->m_listBox[1] + height19; // +0x108
    self->m_descBox[1] = 0x127;                               // +0xd0
    self->m_emptyNoticeBox[1] = 0x50;                         // +0xf0
    self->m_scrollUpArrowRect[2] = right;                     // +0x104
    self->m_scrollUpArrowRect[0] = right - width19;           // +0xfc
    self->m_scrollDownArrowRect[3] = self->m_listBox[3];      // +0x118
    self->m_scrollDownArrowRect[1] = self->m_listBox[3] - height19; // +0x110
    self->m_scrollDownArrowRect[0] = self->m_scrollUpArrowRect[0];   // +0x10c
    self->m_scrollDownArrowRect[2] = right;                   // +0x114
    self->m_descBox[0] = 30;                                  // +0xcc (ECX=0x1e)
    self->m_emptyNoticeBox[0] = 30;                           // +0xec
    self->m_descBox[2] = 400;                                 // +0xd4 (EAX=0x190)
    self->m_descBox[3] = 400;                                 // +0xd8
    self->m_emptyNoticeBox[2] = 400;                          // +0xf4
    self->m_emptyNoticeBox[3] = 400;                          // +0xf8
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);         // 0x004f9114 (PUSH EBX=0 at 0x004f90b2)
    if (self->m_mode == 0) {                      // 0x004f911f CMP [ESI+8],0
        void *old = g_pFortYardScreenOld;                     // 0x004f9124, NO null check
        if (*(uint8_t *)((uint8_t *)old + 0x3c) != 0) {       // 0x004f912a TEST AL,AL
            for (int i = 0; i < 7; i++) {                     // 0x004f913b..0x004f914c
                // MOV EBX,[EAX]; ADD EAX,4 -> selItems[i] = old[0x00+4i]
                // MOV EBX,[EAX+0x18]      -> tabData[i]  = old[0x1c+4i] (reply was off by 4)
                self->m_selectedItems[i] = *(int32_t *)((uint8_t *)old + 4 * i);
                self->m_scrollOffsets[i] = *(int32_t *)((uint8_t *)old + 0x1c + 4 * i);
            }
            self->m_activeTab = *(int32_t *)((uint8_t *)old + 0x38); // 0x004f914e/0x004f9153
        }
        if (self->m_activeTab == 6) self->m_activeTab = 5;    // 0x004f915b..0x004f9166
        for (int i = 0; i < 7; i++)                           // 0x004f9168..0x004f917a
            if (self->m_selectedItems[i] == -1) self->m_selectedItems[i] = 0;
    }
    if (self->m_activeTab != -1) {                            // 0x004f917f CMP EAX,-1
        int selItem = self->m_selectedItems[self->m_activeTab];
        if (selItem != -1) {                                  // 0x004f9189
            // entry = m_unitEntries[activeTab*127 + selItem] (0x004f9193..0x004f919c), no null test
            uint8_t *entry = (uint8_t *)self->m_unitEntries[self->m_activeTab * 127 + selItem];
            int16_t typeId = *(int16_t *)(entry + 0x48);      // 0x004f91a3 MOVSX word
            CSpriteSurface_ReleaseSurface(&self->m_sprites[18]); // 0x004f91a7 (EDI = &sprites[18] at 0x004f918d)
            int16_t lookupIdx = (&g_unitArtIdxMap_56d2d0)[typeId];      // 0x004f91ac MOVSX word [EBX*2+0x56d2d0]
            int32_t chunkId = (&g_unitArtChunkMap_56d0d8)[lookupIdx];   // 0x004f91b4 [ECX*4+0x56d0d8] (index can be negative: original too)
            if (chunkId != -1) {                              // 0x004f91bb CMP,EBP(-1)
                void *archive = (lookupIdx >= 0x39) ? g_unitArt2Archive : g_unitArt1Archive; // 0x004f91bf..0x004f91cd
                SpriteSheet_Load3(&self->m_sprites[18], chunkId, (uint32_t)(uintptr_t)archive, 0); // 0x004f91d5
            }
            self->m_refreshTimer = 0;                         // 0x004f91da
        }
    }
    return self;                                              // 0x004f91e1 MOV EAX,ESI; RET 4
}
RE_REPLACE_SIG(0x004f8bc0, CEncyclopediaScreen_Ctor, "screens", "81ec0c0100");

// ---------------------------------------------------------------------------
// 0x004f8b70 __fastcall(category in ECX).  Marks the main menu selection 8
// (encyclopedia) FIRST, then returns if a screen instance already exists;
// otherwise Mem_Alloc(0x140c) + CEncyclopediaScreen_Ctor and store the
// result (0 on allocation failure, 0x004f8ba6).  The category is ignored on
// both early-exit paths (JNZ 0x004f8bb0 / JZ 0x004f8ba6).
// ---------------------------------------------------------------------------
void __attribute__((fastcall)) OpenEncyclopediaScreen(int category) {
    g_mainMenuSel_5bd504 = 8;                                 // 0x004f8b7a, before the existence test
    if (g_pEncyclopediaScreen != 0) return;                   // 0x004f8b70/0x004f8b84
    CEncyclopediaScreen *mem = (CEncyclopediaScreen *)Mem_Alloc(0x140c); // 0x004f8b86/0x004f8b8b
    if (mem != 0) {
        g_pEncyclopediaScreen = CEncyclopediaScreen_Ctor(mem, category); // 0x004f8b9a/0x004f8b9f
        return;                                               // 0x004f8ba4
    }
    g_pEncyclopediaScreen = 0;                                // 0x004f8ba6
}
RE_REPLACE_SIG(0x004f8b70, OpenEncyclopediaScreen, "screens", "a170785b00");

// ---------------------------------------------------------------------------
// I26 chunk 1: the encyclopedia screen bodies 0x004f91f0..0x004fac00.
// Every address cited below was read from decomp/strat_all.asm this session.
// ---------------------------------------------------------------------------

// The unit-portrait art load the original inlines at eight sites
// (0x004f9c23/0x004f9cb9/0x004f9d59/0x004f9df9/0x004f9e9f/0x004f9f3f/0x004f9fdf
// in ProcessInputAndCategoryTabs, 0x004fa98a in HandleUnitListInput):
// sprites[18].ReleaseSurface, unitId (entry+0x48) -> art map index -> chunk,
// Load3(chunk, mapIdx>=0x39 ? unitArt2Archive : unitArt1Archive, 0).
static void Encyclopedia_LoadUnitPortrait(CEncyclopediaScreen *self, int tab, int sel) {
    void *entry = self->m_unitEntries[tab * 127 + sel];      // 0x004f9c18
    int16_t unitId = *(int16_t *)((char *)entry + 0x48);     // 0x004f9c1f
    CSpriteSurface *sprite = &self->m_sprites[18];           // 0x004f9c28 LEA
    CSpriteSurface_ReleaseSurface(sprite);                   // 0x004f9c2e
    int16_t mapIdx = (&g_unitArtIdxMap_56d2d0)[unitId];      // 0x004f9c35 MOVSX
    int32_t chunk = (&g_unitArtChunkMap_56d0d8)[mapIdx];     // 0x004f9c3f
    if (chunk != -1)
        SpriteSheet_Load3(sprite, chunk,
            (uint32_t)(uintptr_t)(mapIdx >= 0x39 ? g_unitArt2Archive : g_unitArt1Archive), 0);
}

// ---------------------------------------------------------------------------
// 0x004f91f0 __thiscall, RET 0.  Frees what the ctor acquired: the category
// string table (FreeStringTableResource gets the VALUE at +0x94 in ECX,
// 0x004f91f5; called unconditionally, no guard, 0x004f91fb), the two global
// buffers, the three archives' loaded chunks, the hit mask (only +0xb8 is
// freed+nulled; +0x11c keeps the same pointer), the dirty tracker
// (destructor 0x004fec50 then free), the offscreen surface via COM Release
// (NOT nulled) and the 21 embedded sprites, dtor order [20] down to [0]
// (0x004f92ca..0x004f938c unrolled).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CEncyclopediaScreen_Cleanup(CEncyclopediaScreen *self) {
    FreeStringTableResource((char ***)self->m_stringTable);      // 0x004f91f5/0x004f91fb
    if (g_pUnitStringBlock_576948 != 0) {                               // 0x004f920b
        Mem_Free(g_pUnitStringBlock_576948);
        g_pUnitStringBlock_576948 = 0;
    }
    if (g_pUnitSoundTable_576980 != 0) {                               // 0x004f9223
        Mem_Free(g_pUnitSoundTable_576980);
        g_pUnitSoundTable_576980 = 0;
    }
    CDaveArchive_FreeAllLoadedChunks(g_libraryArchive);         // 0x004f9237
    CDaveArchive_FreeAllLoadedChunks(g_unitArt1Archive);        // 0x004f923c
    CDaveArchive_FreeAllLoadedChunks(g_unitArt2Archive);        // 0x004f9246
    if (self->m_maskImage != 0) {                               // 0x004f924e
        Mem_Free(self->m_maskImage);
        self->m_maskImage = 0;
    }
    if (self->m_dirtyTracker != 0) {                            // 0x004f9265
        CDirtyRectTracker_Destruct(self->m_dirtyTracker);       // 0x004f9275
        Mem_Free(self->m_dirtyTracker);
        self->m_dirtyTracker = 0;
    }
    if (self->m_offscreenSurf != 0) {                           // 0x004f9296
        typedef int(__stdcall *ReleaseFn)(void *);              // IUnknown vtable slot 2
        ReleaseFn release = *(ReleaseFn *)(*(uintptr_t *)self->m_offscreenSurf + 0x8);
        release(self->m_offscreenSurf);                         // +0x1408 NOT nulled
    }
    for (int i = 20; i >= 0; i--)                               // 0x004f92ca.. unrolled
        CSpriteSurface_Dtor(&self->m_sprites[i]);
}
RE_REPLACE_SIG(0x004f91f0, CEncyclopediaScreen_Cleanup, "screens", "53568bf157");

// ---------------------------------------------------------------------------
// 0x004f9390 __thiscall, RET 0.  MOVSX byte +0x8c, switch 0..4 (>4 no-op
// 0x004f93a0 JA).  Cases 1-4 RET after their block (case4 only sets state 0);
// ONLY case0 runs the destroy-tail at 0x004f9511: Tooltip_DestroyHover, mode
// 0 = full-screen dirty rect + main-menu re-render, mode 1 = clear the four
// 0x574b3x game globals, set game type 1 and open the chronicle, other modes
// straight to the tail; then write the 15 fields back to the state block at
// 0x5b78d8 (NO null check) and Cleanup+free the instance from the GLOBAL slot
// 0x5b7870 (re-read at 0x004f953e, not self) - self is dead after this.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CEncyclopediaScreen_UpdateAndRender(CEncyclopediaScreen *self) {
    switch ((int8_t)self->m_screenState) {                      // 0x004f9396
    case 1:
        CEncyclopediaScreen_InitTransitionAndCategoryTab(self); // 0x004f93af
        self->m_screenState = 2;                                // 0x004f93b4
        return;
    case 2:
        if (CEncyclopediaScreen_StepOpenTransition(self))       // 0x004f93c2
            self->m_screenState = 3;                            // 0x004f93cf
        return;
    case 3:
        CDirtyRectTracker_RestoreDirtyRectsFromSurface(         // 0x004f93f4 RET 8
            self->m_dirtyTracker, self->m_sprites[0].surface, g_nBlitPage_5bc4d4);
        CEncyclopediaScreen_HitTestMaskAtCursor(self);          // 0x004f93fb
        if (self->m_refreshTimer < (int)g_nDrawPage_5b7bd4) {   // 0x004f940b signed
            CSpriteSurface_BlitTransparentTo(&self->m_sprites[0], g_pBackBuffer_5fe230); // 0x004f9417
            CEncyclopediaScreen_RenderUnitStatsTable(self);     // 0x004f941e
            CEncyclopediaScreen_RenderUnitDescriptionAndSprite(self); // 0x004f9425
        }
        self->m_refreshTimer++;                                 // 0x004f942d
        if (!g_pModalDialog_5b9a18)                                    // 0x004f9438
            CEncyclopediaScreen_ProcessInputAndCategoryTabs(self); // 0x004f943c
        CEncyclopediaScreen_RenderUnitListBox(self);            // 0x004f9443
        return;
    case 4:
        self->m_screenState = 0;                                // 0x004f944d
        return;
    case 0:
        Tooltip_DestroyHover();                                 // 0x004f9459 cdecl
        if (self->m_mode == 0) {                                // 0x004f946a
            CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c,
                (RECT *)g_pScreenRect_5b9e60, g_nBlitPage_5bc4d4, 0); // 0x004f94e7
            ResetAllMainMenuButtons();                          // 0x004f94ec
            RenderMainMenuScreen(g_pBackBuffer_5fe230);          // 0x004f94f7 ECX=bb
            if (g_pMenuBg_5bc4ac)                               // 0x004f9502
                CMainMenuBackground_ResetState(g_pMenuBg_5bc4ac); // 0x004f9506
            g_mainMenuSel_5bd504 = 0;                           // 0x004f950b
        } else if (self->m_mode == 1) {                         // 0x004f946d JNZ->tail
            g_SkipInitialScriptSlice_574b3c = g_IsSinglePlayerCustom_574b34 = g_IsMultiplayer_574b38 = g_dword_574b88 = 0; // 0x004f9478..92
            g_nGameType_5b9a1c = 1;
            void *chron = g_pChronicle_5bb3f8;                  // 0x004f9473
            if (chron == 0) {
                void *fresh = Mem_Alloc(0x3e4);               // 0x004f949f
                if (fresh != 0) {
                    CChronicleScreen_Ctor((CChronicleScreen *)fresh); // 0x004f94ad (I26: rebuild now typed)
                    g_pChronicle_5bb3f8 = fresh;                // 0x004f94b2
                    chron = fresh;
                } else {
                    g_pChronicle_5bb3f8 = 0;                    // 0x004f94c4
                    // 0x004f94c9 with EAX=0: the original stores byte 1 at NULL+0x22
                    // (0x004f94c9 MOV byte [EAX+0x22],BL). Kept faithful; it faults
                    // in the original too when the allocation fails (asm-checked:
                    // XOR EAX,EAX at 0x004f94c2 falls into 0x004f94c9).
                    Strat_Fault(0x004f94c9);
                }
            }
            if (chron)                                          // 0x004f9498 JNZ 0x4f94c9
                *(uint8_t *)((char *)chron + 0x22) = 1;         // 0x004f94b7/0x004f94c9
            g_mainMenuSel_5bd504 = 1;                           // 0x004f94ba/0x004f94cc
        }
        break;
    default:
        return;
    }
    // tail 0x004f9511 (case0 only): write back to the yard state block, no null check.
    EncyclopediaState *st = (EncyclopediaState *)g_pFortYardScreenOld;
    st->m_stateSaved = 1;                                       // 0x004f9521 [EDI+0x3c]=1
    for (int i = 0; i < 7; i++) {                               // 0x004f9524 loop
        st->m_selectedItems[i] = self->m_selectedItems[i];      // [ECX-0x38] -> +0
        st->m_scrollOffsets[i] = self->m_scrollOffsets[i];      // [ECX-4] -> +0x1c
    }
    st->m_activeTab = self->m_activeTab;                        // 0x004f953b [EDI+0x38]
    void *enc = g_pEncyclopediaScreen;                          // 0x004f953e re-read global
    if (enc != 0) {
        CEncyclopediaScreen_Cleanup((CEncyclopediaScreen *)enc); // 0x004f954a
        Mem_Free(enc);                                        // 0x004f9550
        g_pEncyclopediaScreen = 0;                              // 0x004f9558
    }
}
RE_REPLACE_SIG(0x004f9390, CEncyclopediaScreen_UpdateAndRender, "screens", "5355568bf1");

// ---------------------------------------------------------------------------
// 0x004f9580 __thiscall, RET 0.  Composes the offscreen background (sprites
// 0 and 18), zeroes the frame counter, seeds the iris transition from the
// cursor-centre globals (integer /10 steps via IMUL 0x66666667+SAR 2, equal to
// signed C division; sign correction at 0x004f95ef etc.), and selects the
// jump-table category sprite for the active tab (unsigned compare; -1 and >6
// take the 0x004f96ec default).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CEncyclopediaScreen_InitTransitionAndCategoryTab(CEncyclopediaScreen *self) {
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[0], self->m_offscreenSurf);  // 0x004f9597
    CSpriteSurface_BlitTransparentTo(&self->m_sprites[18], self->m_offscreenSurf); // 0x004f95a1
    self->m_refreshTimer = 0;                                   // 0x004f95ac
    self->m_xLeftStep = (float)(g_CursorX_5b7874 / 10);          // 0x004f95d3
    self->m_xRightStep = (float)(((int)g_nScreenWidth_5b75e0 - g_CursorX_5b7874) / 10); // 0x004f95ff
    self->m_yTopStep = (float)(g_CursorY_5b7878 / 10);           // 0x004f9624
    self->m_yBottomStep = (float)(((int)g_nScreenHeight_5b7834 - g_CursorY_5b7878) / 10); // 0x004f9651
    // M142b (exact-fp sweep): the asm loads the int GLOBALS with FILD (exact 80-bit,
    // 004f9657/9669/967b/968d) and reads the STEP fields from MEMORY as float operands
    // (FSUB/FADD dword ptr [ESI+0x98] etc, 004f965d-969f): the (float)(q/10) store rounded
    // them at 24-bit and the arithmetic uses that ROUNDED value, one final FSTP rounding.
    // Two wrong models failed --exact-fp (1-ULP at [self+0x9c..0xb4]):
    //   * `(float)DAT - step` pre-rounds the >2^24 int global (double rounding);
    //   * plain `(float)((long double)DAT - (long double)self->field)` is WORSE: GCC
    //     store-forwards the still-unrounded FPU-stack value (objdump of the first try:
    //     FSTS 0x98(%ebx) at 6d4e3d, then FSUBP %st,%st(4) at 6d4eb9 with NO FLD reload)
    //     - the exact /10 integer never gets its 24-bit round. volatile copies force the
    //     memory reload the 1998 byte code performs. (Q row candidate: this GCC x87
    //     forwarding survives excess-precision=standard; -ffloat-store is the global switch.)
    volatile float sLeft = self->m_xLeftStep;      // FLD [ESI+0x98] operand of 004f965d FSUB
    volatile float sRight = self->m_xRightStep;    // 004f966f FADD [ESI+0xa0]
    volatile float sTop = self->m_yTopStep;        // 004f9681 FSUB [ESI+0xa8]
    volatile float sBottom = self->m_yBottomStep;  // 004f9699 FADD [ESI+0xb0]
    self->m_xLeftCur = (float)((long double)g_CursorX_5b7874 - (long double)sLeft);      // 004f9657/965d/9663
    self->m_xRightCur = (float)((long double)g_CursorX_5b7874 + (long double)sRight);    // 004f9669/966f/9675
    self->m_yTopCur = (float)((long double)g_CursorY_5b7878 - (long double)sTop);        // 004f967b/9681/9687
    self->m_yBottomCur = (float)((long double)g_CursorY_5b7878 + (long double)sBottom);  // 004f968d/9699/969f
    self->m_transitionStep = 0;                                 // 0x004f9693
    switch ((unsigned)self->m_activeTab) {                      // 0x004f969b jump table
    case 0: self->m_selectedCategorySprite = &self->m_sprites[4];  break;
    case 1: self->m_selectedCategorySprite = &self->m_sprites[6];  break;
    case 2: self->m_selectedCategorySprite = &self->m_sprites[13]; break;
    case 3: self->m_selectedCategorySprite = &self->m_sprites[8];  break;
    case 4: self->m_selectedCategorySprite = &self->m_sprites[15]; break;
    case 5: self->m_selectedCategorySprite = &self->m_sprites[2];  break;
    case 6: self->m_selectedCategorySprite = &self->m_sprites[11]; break;
    default: self->m_selectedCategorySprite = 0;                 break; // 0x004f96ec
    }
    self->m_activeCategorySprite = 0;                           // 0x004f96b8
}
RE_REPLACE_SIG(0x004f9580, CEncyclopediaScreen_InitTransitionAndCategoryTab, "screens", "51568bf18b");

// ---------------------------------------------------------------------------
// 0x004f97a0 __thiscall, RET 0, returns AL.  Iris open: clamps the float edge
// positions into m_transitionRect (0 at the low edges, screen size at the
// high; (int) = __ftol 0x005283d0), ++m_transitionStep.  At step 10 the RECT
// goes full-screen, one Blt (0x01000000, srcRect = the global full-screen
// RECT 0x5b9e60) finishes it, state=3, refresh=0, return 1; otherwise the
// same Blt with the clamped RECT, edges move outward by their step, return 0.
// ---------------------------------------------------------------------------
int __attribute__((thiscall)) CEncyclopediaScreen_StepOpenTransition(CEncyclopediaScreen *self) {
    int left = (int)self->m_xLeftCur;
    if (left < 0) left = 0;                                     // 0x004f97c4
    self->m_transitionRect[0] = left;                           // 0x004f97cc
    int right = (int)self->m_xRightCur;
    if (right > (int)g_nScreenWidth_5b75e0) right = (int)g_nScreenWidth_5b75e0; // 0x004f97e9
    self->m_transitionRect[2] = right;                          // 0x004f97f1
    int top = (int)self->m_yTopCur;
    if (top < 0) top = 0;                                       // 0x004f9804
    self->m_transitionRect[1] = top;                            // 0x004f980c
    int bottom = (int)self->m_yBottomCur;
    if (bottom > (int)g_nScreenHeight_5b7834) bottom = (int)g_nScreenHeight_5b7834; // 0x004f9821
    self->m_transitionRect[3] = bottom;                         // 0x004f9824
    self->m_transitionStep++;                                   // 0x004f9829
    typedef int(__stdcall *BltFn)(void *, void *, void *, void *, uint32_t, void *);
    BltFn blt = *(BltFn *)(*(uintptr_t *)g_pBackBuffer_5fe230 + 0x14); // vtable slot +0x14
    if (self->m_transitionStep >= 10) {                         // 0x004f9837
        self->m_transitionRect[0] = 0;                          // 0x004f9839
        self->m_transitionRect[1] = 0;
        self->m_transitionRect[2] = (int)g_nScreenWidth_5b75e0;         // 0x004f984f
        self->m_transitionRect[3] = (int)g_nScreenHeight_5b7834;
        blt(g_pBackBuffer_5fe230, &self->m_transitionRect[0], self->m_offscreenSurf,
            g_pScreenRect_5b9e60, 0x01000000, 0);                   // 0x004f9876
        self->m_screenState = 3;                                // 0x004f9881
        self->m_refreshTimer = 0;                               // 0x004f9888
        return 1;
    }
    blt(g_pBackBuffer_5fe230, &self->m_transitionRect[0], self->m_offscreenSurf,
        g_pScreenRect_5b9e60, 0x01000000, 0);                       // 0x004f98d6
    self->m_xLeftCur -= self->m_xLeftStep;                      // 0x004f98e1
    self->m_xRightCur += self->m_xRightStep;                    // 0x004f98ea
    self->m_yTopCur -= self->m_yTopStep;                        // 0x004f98f3
    self->m_yBottomCur += self->m_yBottomStep;                  // 0x004f98fc
    return 0;
}
RE_REPLACE_SIG(0x004f97a0, CEncyclopediaScreen_StepOpenTransition, "screens", "568bf157d9");

// ---------------------------------------------------------------------------
// 0x004f9910 __thiscall, RET 0.  Reads the cursor-centre globals into ESI/EDI
// (the original does NOT call the mouse getters here - 0x005b7874/0x005b7878
// are written by the input layer).  Out of screen -> id 0; inside the return-
// button sprite rect (+0x1314.., sprites[17].rcDest) -> 9; then the 8-bit
// mask: header at +0x11c (no null check), bounds test, pixel byte at
// +0x10 + (y-yoff)*width + (x-xoff) from the +0xb8 base -> stored byte +0x8d.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CEncyclopediaScreen_HitTestMaskAtCursor(CEncyclopediaScreen *self) {
    int x = g_CursorX_5b7874;                                    // 0x004f991d (MOVSX width)
    int y = g_CursorY_5b7878;                                    // 0x004f9927
    if (x >= (int)g_nScreenWidth_5b75e0 || y >= (int)g_nScreenHeight_5b7834 || x < 0 || y < 0) {
        self->m_hoveredControlId = 0;                           // 0x004f9945
        return;
    }
    CSpriteSurface *retBtn = &self->m_sprites[17];              // 0x004f994f LEA +0x1314
    if (x > retBtn->rcDest.left && x < retBtn->rcDest.right &&
        y > retBtn->rcDest.top && y < retBtn->rcDest.bottom) {
        self->m_hoveredControlId = 9;                           // 0x004f99a5
        return;
    }
    MaskImageHeader *hdr = (MaskImageHeader *)self->m_maskHeader; // 0x004f996d, no null check
    if (x < hdr->m_xOffset || x >= hdr->m_width + hdr->m_xOffset ||
        y < hdr->m_yOffset || y >= hdr->m_height + hdr->m_yOffset) {
        self->m_hoveredControlId = 0;                           // 0x004f9997
        return;
    }
    self->m_hoveredControlId = *(uint8_t *)((uint8_t *)self->m_maskImage + 0x10 +
        (y - hdr->m_yOffset) * hdr->m_width + (x - hdr->m_xOffset)); // 0x004f9986
}
RE_REPLACE_SIG(0x004f9910, CEncyclopediaScreen_HitTestMaskAtCursor, "screens", "0fbf05e075");

// ---------------------------------------------------------------------------
// 0x004f99c0 __thiscall, RET 0 (PUSH EBX/EBP/ESI/EDI).  Clears the cursor-
// suppress byte 0x5bb404, resets both scroll sprites to sprites[19], the
// hovered category sprite to 0, the hovered unit of the active tab to -1, and
// m_holdingClick.  Mouse-edge detection: if no fresh press AND no button down
// (short-circuit: IsLeftDown not called when GetLeftPress returns 1, 0x004f9a0d)
// clear m_mouseHeld; a fresh press re-arms the hold timer; held > 250 ms sets
// m_holdingClick (clock() = CRT cdecl 0x0052a020, 0x004f9b84).
// Keyboard scroll (0x004f9a3e..0x004f9b46) only runs with an active tab and
// per asm single-offset write-back.  Then the hovered-control switch (MOVSX
// +0x8d, >9 default): 1 = unit list, 2..8 = category tabs (tab 6 "New Units"
// additionally requires mode==1 AND counts[6]>0 AND selected!= -1 before the
// portrait load; tabs 0..5 check only counts[N]>0 - faithful), 9 = return
// button (sets state 4 on press; tooltip text from the mode).
// Tail 0x004fa0ba: selected-category blits (tab-strip 2 also blits 4,6,8,13,15
// in that order), hovered-category blit + AddDirtyRect, cursor reset to 0 when
// 0x5bb404 is still clear, and Tooltip_UpdateHover (a nonzero return forces a
// redraw by resetting m_refreshTimer).
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004f99c0): (136k s432) the 0x004fa0ba tail always CALLs
// Tooltip_UpdateHover 0x004e90d0 (0x004fa1ae: ECX = MOVSX byte [ESI+0x8d], EDX =
// FM_IsLeftDown, text EDI, bounds 0), and that function's first call is
// CALL 0x00504710 at 0x004e90f2 (MeasureTooltipDimensions, fnctx 2026-11-19):
// MOV ECX,[0x005b7e50]; CALL 0x004ff140 at 0x0050475d-64 faults on the NULL
// g_pFontManager_5b7e50 inside SelectAndLoadFont (selftest 2026-11-19: all 300
// cases faulted at 0x004ff230 on both sides - the Q59 font fixture is open). The
// press arms additionally need CursorGallery 0x004e7030 gallery state,
// SoundPlayChannel 0x005220f0 (0x004f9c04..0x004f9ffd) and SpriteSheet_Load3
// 0x00502f80 (0x004f9c61..0x004fa055); the scroll-key arithmetic 0x004f9a2d-
// 0x004f9b46 is testable once the font fixture lands.
void __attribute__((thiscall)) CEncyclopediaScreen_ProcessInputAndCategoryTabs(CEncyclopediaScreen *self) {
    g_bCursorStyleTouched_5bb404 = 0;                                          // 0x004f99c5
    self->m_scrollUpSprite = &self->m_sprites[19];              // 0x004f99d0
    self->m_scrollDownSprite = &self->m_sprites[19];            // 0x004f99dc
    self->m_hoveredCategorySprite = 0;                          // 0x004f99e4
    int tab = self->m_activeTab;
    if (tab != -1)
        self->m_hoveredUnitIndices[tab] = -1;                   // 0x004f99ef
    self->m_holdingClick = 0;                                   // 0x004f99f6
    if (!FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) && !FM_IsLeftDown()) // 0x004f9a06
        self->m_mouseHeld = 0;                                  // 0x004f9a1c
    tab = self->m_activeTab;
    if (tab != -1) {                                            // 0x004f9a2d
        int off = self->m_scrollOffsets[tab];
        if (self->m_canScrollUp) {                              // 0x004f9a42
            if (g_keyUp_5ee0c6) off--;                           // up key
            if (g_keyPageUp_5ee0c1) {                                // page-up
                off -= self->m_visibleCount;
                if (off < 0) off = 0;                           // 0x004f9a6a
            }
        }
        if (self->m_canScrollDown) {                            // 0x004f9a7c
            if (g_keyDown_5ee0c8) off++;                           // down key
            if (g_keyPageDown_5ee0c2) {                                // page-down
                off += self->m_visibleCount;
                int maxOff = self->m_listCounts[tab] - self->m_visibleCount;
                if (off > maxOff) off = maxOff;                 // 0x004f9ab3
            }
        }
        if (g_byte_5ee1c3 && (!g_byte_5ee5e3 || g_byte_5ee4db)) { // END (+modifier pair)
            off = self->m_listCounts[tab] - self->m_visibleCount; // 0x004f9ae1
            if (off < 0) off = 0;
        }
        if (g_byte_5ee1c4 && (!g_byte_5ee5e4 || g_byte_5ee4dc))  // HOME
            off = 0;                                            // 0x004f9b3e
        self->m_scrollOffsets[tab] = off;                       // 0x004f9b46
    }
    if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {         // 0x004f9b52
        self->m_lastClickTick = CRT_clock();                    // 0x004f9b60
        self->m_mouseHeld = 1;                                  // 0x004f9b66
    }
    if (FM_IsLeftDown() && self->m_mouseHeld &&
        CRT_clock() - self->m_lastClickTick > 250)              // 0x004f9b8e
        self->m_holdingClick = 1;                               // 0x004f9b96
    const char *text = 0;                                       // EDI=0 at entry
    switch ((int8_t)self->m_hoveredControlId) {                 // 0x004f9b9c
    case 1:
        CEncyclopediaScreen_HandleUnitListInput(self);          // 0x004f9ba6
        break;                                                  // text stays 0
    case 2:                                                    // "New Units"
        if (self->m_mode == 1) {                                // 0x004f9bc2 (EBX=1)
            self->m_hoveredCategorySprite = &self->m_sprites[12]; // 0x004f9bcc
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);   // 0x004f9bdb PUSH EBX
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) { // 0x004f9be8
                self->m_selectedCategorySprite = &self->m_sprites[11]; // 0x004f9bf8
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);             // 0x004f9c04
                self->m_activeTab = 6;                          // 0x004f9c0c
                if (self->m_listCounts[6] > 0 && self->m_selectedItems[6] != -1) { // 0x004f9c18
                    Encyclopedia_LoadUnitPortrait(self, 6, self->m_selectedItems[6]);
                    self->m_refreshTimer = 0;                   // 0x004f9c74
                }
            }
            text = (const char *)kStrNewUnits_56d4b0;  // 0x4f9c6d, only reached when m_mode==1
        }                                               // (0x4f9bc2 JNZ tail leaves EDI=0)
        break;
    case 3:
        self->m_hoveredCategorySprite = &self->m_sprites[3];    // 0x004f9c89
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {     // 0x004f9ca6
            self->m_selectedCategorySprite = &self->m_sprites[2];
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_activeTab = 5;                              // 0x004f9cc8
            if (self->m_listCounts[5] > 0) {                    // 0x004f9cd6 (no -1 test)
                Encyclopedia_LoadUnitPortrait(self, 5, self->m_selectedItems[5]);
                self->m_refreshTimer = 0;
            }
        }
        text = (const char *)kStrAllUnits_56d4a4;
        break;
    case 4:
        self->m_hoveredCategorySprite = &self->m_sprites[5];
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {
            self->m_selectedCategorySprite = &self->m_sprites[4];
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_activeTab = 0;                              // 0x004f9d68 MOV EDI=0
            if (self->m_listCounts[0] > 0) {
                Encyclopedia_LoadUnitPortrait(self, 0, self->m_selectedItems[0]);
                self->m_refreshTimer = 0;
            }
        }
        text = (const char *)kStrAttackUnits_56d494;
        break;
    case 5:
        self->m_hoveredCategorySprite = &self->m_sprites[7];
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {
            self->m_selectedCategorySprite = &self->m_sprites[6];
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_activeTab = 1;
            if (self->m_listCounts[1] > 0) {
                Encyclopedia_LoadUnitPortrait(self, 1, self->m_selectedItems[1]);
                self->m_refreshTimer = 0;
            }
        }
        text = (const char *)kStrDefenseUnits_56d484;
        break;
    case 6:
        self->m_hoveredCategorySprite = &self->m_sprites[14];
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {
            self->m_selectedCategorySprite = &self->m_sprites[13];
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_activeTab = 2;
            if (self->m_listCounts[2] > 0) {
                Encyclopedia_LoadUnitPortrait(self, 2, self->m_selectedItems[2]);
                self->m_refreshTimer = 0;
            }
        }
        text = (const char *)kStrEnergyUnits_56d474;
        break;
    case 7:
        self->m_hoveredCategorySprite = &self->m_sprites[9];
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {
            self->m_selectedCategorySprite = &self->m_sprites[8];
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_activeTab = 3;
            if (self->m_listCounts[3] > 0) {
                Encyclopedia_LoadUnitPortrait(self, 3, self->m_selectedItems[3]);
                self->m_refreshTimer = 0;
            }
        }
        text = (const char *)kStrManeuverUnits_56d464;
        break;
    case 8:
        self->m_hoveredCategorySprite = &self->m_sprites[16];
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {
            self->m_selectedCategorySprite = &self->m_sprites[15];
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_activeTab = 4;
            if (self->m_listCounts[4] > 0) {
                Encyclopedia_LoadUnitPortrait(self, 4, self->m_selectedItems[4]);
                self->m_refreshTimer = 0;
            }
        }
        text = (const char *)kStrTechnoMageUnits_56d450;
        break;
    case 9:                                                    // return button
        self->m_hoveredCategorySprite = &self->m_sprites[17];   // 0x004f9faa
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {     // 0x004f9fc8
            self->m_screenState = 4;                            // 0x004f9fd8
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);                 // 0x004f9fdf
        }
        text = self->m_mode == 0 ? (const char *)kStrReturnToMainMenu_56cfa4     // 0x004f9ff7
               : self->m_mode == 1 ? (const char *)kStrReturnToChronicle_56d434 : 0;
        break;
    default:
        break;                                                  // >9: nothing
    }
    // tail 0x004fa0ba
    CSpriteSurface *sel = self->m_selectedCategorySprite;
    if (self->m_activeCategorySprite != sel)                    // 0x004fa0c6
        self->m_refreshTimer = 0;                               // 0x004fa0c9
    if (sel != 0) {
        CSpriteSurface_BlitTransparentTo(sel, g_pBackBuffer_5fe230); // 0x004fa0d8
        self->m_activeCategorySprite = sel;                     // 0x004fa0e0
        if (sel == &self->m_sprites[2]) {                       // 0x004fa0eb
            CSpriteSurface_BlitTransparentTo(&self->m_sprites[4], g_pBackBuffer_5fe230);
            CSpriteSurface_BlitTransparentTo(&self->m_sprites[6], g_pBackBuffer_5fe230);
            CSpriteSurface_BlitTransparentTo(&self->m_sprites[8], g_pBackBuffer_5fe230);
            CSpriteSurface_BlitTransparentTo(&self->m_sprites[13], g_pBackBuffer_5fe230);
            CSpriteSurface_BlitTransparentTo(&self->m_sprites[15], g_pBackBuffer_5fe230);
        }
    }
    CSpriteSurface *hov = self->m_hoveredCategorySprite;        // 0x004fa15b
    if (hov != 0) {
        CSpriteSurface_BlitTransparentTo(hov, g_pBackBuffer_5fe230); // 0x004fa167
        CDirtyRectTracker_AddDirtyRect(self->m_dirtyTracker, (RECT *)&hov->rcDest,
                                         g_nBlitPage_5bc4d4, 0); // 0x004fa17d
    }
    if (!g_bCursorStyleTouched_5bb404)                                         // 0x004fa188
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);       // 0x004fa191 PUSH 0
    if (Tooltip_UpdateHover((int32_t)(int8_t)self->m_hoveredControlId,
                            FM_IsLeftDown(), text, 0))          // 0x004fa1a5
        self->m_refreshTimer = 0;                               // 0x004fa1b3
}
RE_REPLACE_SIG(0x004f99c0, CEncyclopediaScreen_ProcessInputAndCategoryTabs, "screens", "5355568bf1");

// ---------------------------------------------------------------------------
// 0x004fa1f0 __thiscall, RET 0 (SUB ESP,0x18).  Walks the unit records
// 0x00576988..0x005898f6 stride 0x268 (the scan cursor sits at record+0x3e,
// the type byte).  Skips per record, in asm order: mode==1 with tech
// (record+0xc, float) strictly greater than the NEXT biome row's field 0
// (0x56d668[biome*6+6], FCOMP does NOT pop + FSTSW/TEST AH,0x41 JZ = ST0 > src:
// AH bit0 = src <= ST0, proven at 0x004fa272..0x004fa27d where TEST AH,0x1 JZ is
// the known tech >= 11.0 drop); tech >= 11.0 (qword 0x53d9f8 = 11.0);
// unitId (record+0x48, int16) in {0x78,0x79,0x7a,0x7c,0x7d}.
// Then per category c: t = type&7; c0 t==1, c1 t==4, c2 t==2, c3 t==3, c4 t==5,
// c5 t!=6&&t!=7, c6 mode==1 AND tech > 0x56d668[biome*6] (0x004fa446 FCOMP,
// 0x004fa452 JNZ drop = tech <= newCap; also ++newUnitsCount at 0x004fa48f-96).
// Stores record base into m_unitEntries[c*127 + n], terminates with 0, writes
// the count into m_listCounts[c].
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CEncyclopediaScreen_PopulateUnitCategoryLists(CEncyclopediaScreen *self) {
    self->m_newUnitsCount = 0;                                  // 0x004fa1f8
    int biome = (int)g_wCurrentBiomeId;                         // 0x004fa25d MOVSX
    const float newCap = (&g_biomeTechTable_56d668)[biome * 6];      // row b field 0
    const float nextCap = (&g_biomeTechTable_56d668)[biome * 6 + 6]; // row b+1 field 0
    for (int c = 0; c < 7; c++) {
        int n = 0;                                              // EDX loop count
        for (uint8_t *tb = g_unitTypeScanStart; (uintptr_t)tb < g_unitTypeScanEnd; tb += 0x268) {
            float tech = *(float *)(tb - 0x32);                 // 0x004fa244 record+0xc
            if (self->m_mode == 1 && tech > nextCap)            // 0x004fa25d FCOMP, 0x004fa269 JZ = ST0 > nextCap
                continue;
            if (tech >= 11.0)                                   // 0x004fa272 FCOMP qword [0x53d9f8]=11.0,
                continue;                                       // 0x004fa27a TEST AH,0x1 (C0) + JZ: C0 SETS FOR UNORDERED
                                                                // TOO, so NaN tech CONTINUES (not dropped)
            int16_t id = *(int16_t *)(tb + 0xa);                // 0x004fa285 record+0x48
            if (id == 0x78 || id == 0x79 || id == 0x7a || id == 0x7c || id == 0x7d)
                continue;                                       // 0x004fa295..
            int t = tb[0] & 7;                                  // 0x004fa2d0
            int match;
            switch (c) {
            case 0: match = (t == 1); break;                    // defence
            case 1: match = (t == 4); break;                    // resource
            case 2: match = (t == 2); break;                    // structure? (asm order)
            case 3: match = (t == 3); break;
            case 4: match = (t == 5); break;
            case 5: match = (t != 6 && t != 7); break;
            default:                                           // c == 6, "New Units"
                match = (self->m_mode == 1 && tech > newCap);   // 0x004fa446 FCOMP, 0x004fa452 JNZ drop = tech <= newCap
                if (match) self->m_newUnitsCount++;             // 0x004fa48f-0x004fa496
                break;
            }
            if (match)
                self->m_unitEntries[c * 127 + n++] = tb - 0x3e; // 0x004fa4a8 store
        }
        self->m_unitEntries[c * 127 + n] = 0;                   // 0x004fa4ad terminator
        self->m_listCounts[c] = n;                              // 0x004fa4d2
    }
}
RE_REPLACE_SIG(0x004fa1f0, CEncyclopediaScreen_PopulateUnitCategoryLists, "screens", "83ec185355");

// ---------------------------------------------------------------------------
// 0x004fa500 __thiscall, RET 0 (SUB ESP,0x64).  No active tab: return.  Marks
// the list box dirty, font 7 draws the category caption centred in the box at
// y 0x125 (centre = left + (right-left)/2, signed SAR after SUB 0x004fa570),
// font 10 for the rows; row height = MOVSX byte [[fontmgr+8]+0x21d], stop
// bound 0x196-rowH.  Font per row: selected=0xb, hovered=0xc, else 0xa; the
// caption is *(char**)entry, except unitId 0x7b -> the literal at kStrArmoredWall_56d4bc.
// Sets m_canScrollUp/m_canScrollDown from the offsets and blits the arrows:
// both from their hovered/default sprite's surface + rcSrc, up flags 0x1008000
// fx NULL, down flags 0x1008800 with a full DDBLTFX block (0x64 = sizeof):
// dwSize=0x64 at +0 and dwDDFX=4 (DDBLTFX_MIRRORUPDOWN) at +4 - 0x004fa6b7 MOV
// [ESP+0x10],0x64 then PUSH EDI (the lpDDSoundFX arg) at 0x004fa6bf shifts ESP,
// so 0x004fa6c0 MOV [ESP+0x18],4 stores struct +4; the rest is uninitialised
// stack at 0x004fa6bb-0x004fa6c3 - we zero it.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004fa500): (136k s432) every non-guard arm drives the font
// manager: CFontManager_SelectAndLoadFont 0x004ff140 at 0x004fa535/0x004fa577/0x004fa5d5
// and CFontManager_DrawTextLine 0x004ffc10 at 0x004fa56a/0x004fa61c through
// g_pFontManager_5b7e50, which Ghidra read_memory 2026-11-19 shows NULL at image
// start (the Q59 fixture is open); the row loop reads the height as MOVSX byte
// [[mgr+8]+0x21d] (0x004fa590/0x004fa62a). Only tab == -1 (0x004fa509 JZ) is
// font-free; the arrow Blts CALL [EDX+0x14] (0x004fa67d/0x004fa6de on
// g_pBackBuffer_5fe230) are mockable but sit behind the font code.
void __attribute__((thiscall)) CEncyclopediaScreen_RenderUnitListBox(CEncyclopediaScreen *self) {
    int tab = self->m_activeTab;
    if (tab == -1) return;                                      // 0x004fa50a
    CDirtyRectTracker_AddDirtyRect(self->m_dirtyTracker, (RECT *)&self->m_listBox[0],
                                   g_nBlitPage_5bc4d4, 0);      // 0x004fa528
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);           // 0x004fa531
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, (&g_encCategoryTitles_56d0b8)[tab],
        g_pBackBuffer_5fe230,
        self->m_listBox[0] + (self->m_listBox[2] - self->m_listBox[0]) / 2, // 0x004fa570
        0x125, 1, 0);                                           // 0x004fa586
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10);          // 0x004fa590
    int rowH = (int)(int8_t)*(uint8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
    int limit = 0x196 - rowH;                                   // 0x004fa5b2
    int y = self->m_listBox[1];
    int idx = self->m_scrollOffsets[tab];
    void **list = &self->m_unitEntries[tab * 127];
    if (list[idx] != 0) {                                       // 0x004fa5be pre-test
        while (y < limit && list[idx] != 0) {                   // 0x004fa5c6/0x004fa637
            uint8_t font = (idx == self->m_selectedItems[tab]) ? 0xb
                           : (idx == self->m_hoveredUnitIndices[tab]) ? 0xc : 0xa;
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, font); // 0x004fa608
            void *entry = list[idx];
            int16_t uid = *(int16_t *)((char *)entry + 0x48);   // 0x004fa611
            CFontManager_DrawTextLine(g_pFontManager_5b7e50,
                (uid == 0x7b) ? (char *)kStrArmoredWall_56d4bc : *(char **)entry, // 0x004fa61d
                g_pBackBuffer_5fe230, 0x1b3, y, 0, 0);           // 0x004fa62f
            rowH = (int)(int8_t)*(uint8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
            y += rowH;                                          // 0x004fa640
            idx++;                                              // 0x004fa645
        }
    }
    self->m_canScrollUp = (self->m_scrollOffsets[tab] > 0) ? 1 : 0; // 0x004fa64e/680/89
    if (self->m_scrollOffsets[tab] > 0) {
        CSpriteSurface *up = self->m_scrollUpSprite;            // 0x004fa655
        typedef int(__stdcall *BltFn)(void *, void *, void *, void *, uint32_t, void *);
        BltFn blt = *(BltFn *)(*(uintptr_t *)g_pBackBuffer_5fe230 + 0x14);
        blt(g_pBackBuffer_5fe230, &self->m_scrollUpArrowRect[0], up->surface,
            &up->rcSrc, 0x1008000, 0);                          // 0x004fa678
    }
    self->m_canScrollDown =
        ((self->m_scrollOffsets[tab] + self->m_visibleCount) < self->m_listCounts[tab]) ? 1 : 0; // 0x004fa695
    if (self->m_scrollOffsets[tab] + self->m_visibleCount < self->m_listCounts[tab]) {
        uint32_t bltfx[25] = {0};                               // 0x004fa6b3 LEA EDI,[ESP+0x10] = DDBLTFX, sizeof 0x64
        bltfx[0] = 0x64;                                        // dwSize (0x004fa6b7)
        bltfx[1] = 4;                                           // dwDDFX = DDBLTFX_MIRRORUPDOWN (0x004fa6c0 [ESP+0x18] = +4 after PUSH EDI 0x004fa6bf)
        CSpriteSurface *down = self->m_scrollDownSprite;        // 0x004fa6c5
        typedef int(__stdcall *BltFn2)(void *, void *, void *, void *, uint32_t, void *);
        BltFn2 blt2 = *(BltFn2 *)(*(uintptr_t *)g_pBackBuffer_5fe230 + 0x14);
        blt2(g_pBackBuffer_5fe230, &self->m_scrollDownArrowRect[0], down->surface,
             &down->rcSrc, 0x1008800, bltfx);                   // 0x004fa6f0
    }
}
RE_REPLACE_SIG(0x004fa500, CEncyclopediaScreen_RenderUnitListBox, "screens", "83ec645355");

// ---------------------------------------------------------------------------
// 0x004fa700 __thiscall, RET 0.  No active tab: return.  Scroll arrows: when
// the flag is set AND the cursor is inside the arrow rect (inclusive >=/<=),
// swap that scroll sprite to sprites[20], cursor style 1, on a fresh press
// +-1 the offset + click cue, and one extra step while m_holdingClick.
// Then the row hit-test: only left of the arrow column (x < upRect[0],
// 0x004fa884) and inside the list box vertical range; font 10 starts the row
// walk one row height below m_listBox[1], m_hoveredUnitIndices[tab] walks from
// the scroll offset for at most m_visibleCount rows; the first row whose
// bottom (y after adding its height... precisely: cursor y < running y) wins:
// style 1, and on press select it (portrait load + refresh reset when the
// selection changed) + cue + refresh reset.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004fa700): (136k s432) the row-hover scan needs the font
// manager: SelectAndLoadFont 0x004ff140 at 0x004fa881 and the row height at MOVSX
// byte [[mgr+8]+0x21d] (0x004fa895/0x004fa8e1) on the NULL g_pFontManager_5b7e50
// (read_memory 2026-11-19, Q59 open). The click arms additionally reach
// SoundPlayChannel 0x005220f0 (0x004fa78e/0x004fa82a/0x004fa9aa on
// g_SoundMgr_5b78c8) and the inline Encyclopedia_LoadUnitPortrait:
// CSpriteSurface_ReleaseSurface 0x00503500 (0x004fa95c) + SpriteSheet_Load3
// 0x00502f80 (0x004fa98b). Only the tab == -1 guard (0x004fa705) returns first.
void __attribute__((thiscall)) CEncyclopediaScreen_HandleUnitListInput(CEncyclopediaScreen *self) {
    int tab = self->m_activeTab;
    if (tab == -1) return;                                      // 0x004fa70a
    if (self->m_canScrollUp &&
        g_CursorX_5b7874 >= self->m_scrollUpArrowRect[0] &&
        g_CursorX_5b7874 <= self->m_scrollUpArrowRect[2] &&
        g_CursorY_5b7878 >= self->m_scrollUpArrowRect[1] &&
        g_CursorY_5b7878 <= self->m_scrollUpArrowRect[3]) {      // 0x004fa71a..
        self->m_scrollUpSprite = &self->m_sprites[20];          // 0x004fa737
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);       // 0x004fa746
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {     // 0x004fa753
            self->m_scrollOffsets[tab]--;                       // 0x004fa75d
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);                 // 0x004fa766
        }
        if (self->m_holdingClick)                               // 0x004fa76e
            self->m_scrollOffsets[tab]--;                       // 0x004fa774
    }
    if (self->m_canScrollDown &&
        g_CursorX_5b7874 >= self->m_scrollDownArrowRect[0] &&
        g_CursorX_5b7874 <= self->m_scrollDownArrowRect[2] &&
        g_CursorY_5b7878 >= self->m_scrollDownArrowRect[1] &&
        g_CursorY_5b7878 <= self->m_scrollDownArrowRect[3]) {    // 0x004fa784..
        self->m_scrollDownSprite = &self->m_sprites[20];        // 0x004fa7a1
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);       // 0x004fa7b0
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {     // 0x004fa7bd
            self->m_scrollOffsets[tab]++;                       // 0x004fa7c7
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);                 // 0x004fa7d0
        }
        if (self->m_holdingClick)                               // 0x004fa7d8
            self->m_scrollOffsets[tab]++;                       // 0x004fa7de
    }
    if (g_CursorX_5b7874 >= self->m_scrollUpArrowRect[0])        // 0x004fa7e8
        return;                                                 // arrow column, not rows
    if (g_CursorY_5b7878 <= self->m_listBox[1] ||                // 0x004fa803
        g_CursorY_5b7878 >= self->m_listBox[3])                  // 0x004fa80f
        return;
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10);          // 0x004fa81a
    int y = self->m_listBox[1] +
        (int)(int8_t)*(uint8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d); // 0x004fa82c
    int hov = self->m_hoveredUnitIndices[tab] = self->m_scrollOffsets[tab]; // 0x004fa833
    while (hov - self->m_scrollOffsets[tab] < self->m_visibleCount) { // 0x004fa846
        if (hov == self->m_listCounts[tab])                     // 0x004fa8c6 ran off end
            return;
        if (g_CursorY_5b7878 < y) {                              // 0x004fa84c
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);   // 0x004fa85b
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) { // 0x004fa868
                if (self->m_selectedItems[tab] != hov) {        // 0x004fa931-3e CMP sel,hovered / JZ 0x004fa997
                    Encyclopedia_LoadUnitPortrait(self, tab, hov); // 0x004fa940-8b inline; the static helper reproduces it bit-for-bit (A934g claim REJECTED)
                    self->m_refreshTimer = 0;                   // 0x004fa990
                }
                self->m_selectedItems[tab] = hov;               // 0x004fa997-a0
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);             // 0x004fa9a4-aa
                self->m_refreshTimer = 0;                       // 0x004fa9af
            }
            return;
        }
        y += (int)(int8_t)*(uint8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
        hov++;                                                  // 0x004fa8c1
        self->m_hoveredUnitIndices[tab] = hov;                  // 0x004fa8c2
    }
}
RE_REPLACE_SIG(0x004fa700, CEncyclopediaScreen_HandleUnitListInput, "screens", "55568bf157");

// ---------------------------------------------------------------------------
// 0x004fa9c0 __thiscall, RET 0.  Reads +0x7c at entry (MOV EAX,[ECX+0x7c] =
// the "8b417c" signature).  No tab or selected==-1: return.  The selected
// record drives UnitDef_FormatStatLineByIndex(unit, statId, g_MissionFileNameBuf_5bbd60,
// fmt table kUnitStatFmtTable_557048) for each id in the 0xff-terminated 0x557150 table; a
// nonzero return draws label (0x556ff0[id]) at x 0x22e and the value buffer at
// 0x23a, y from 0x4d stepping by font-10 row height.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004fa9c0): (136k s432) g_unitStatOrder_557150 starts
// 00 01 02 03 04 06 07 08 09 0b 0c 0d 05 10 11 0f 0a 0e 12 13 ff (Ghidra read_memory
// 2026-11-19), so the sel != -1 arm always runs UnitDef_FormatStatLineByIndex
// 0x00477980 (0x004faa1b), two CFontManager_DrawTextLine 0x004ffc10 calls
// (0x004faa45/0x004faa65) and the SelectAndLoadFont 0x004ff140 at 0x004fa9f8 on the
// NULL g_pFontManager_5b7e50 (Q59 open); the y step is again MOVSX [[mgr+8]+0x21d]
// (0x004faa73). Only the tab/sel guards (0x004fa9c4-0x004fa9d5) return before a call.
void __attribute__((thiscall)) CEncyclopediaScreen_RenderUnitStatsTable(CEncyclopediaScreen *self) {
    int tab = self->m_activeTab;
    if (tab == -1) return;                                      // 0x004fa9cb
    int sel = self->m_selectedItems[tab];
    if (sel == -1) return;                                      // 0x004fa9da
    void *entry = self->m_unitEntries[tab * 127 + sel];         // 0x004fa9e0
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 10);          // 0x004fa9ea
    int y = 0x4d;
    const uint8_t *order = &g_unitStatOrder_557150;             // 0x00557150
    if (*order == 0xff) return;                                 // 0x004fa9fd
    do {
        int si = (int8_t)*order;                              // A972o (asm-checked 483):
            // 004faa0c MOVSX EDX,byte ptr [EDI] (the arg to UnitDef_FormatStatLineByIndex)
            // and 004faa24 MOVSX ECX,byte ptr [EDI] feeding
            // 004faa2e MOV EDX,[ECX*4+0x556ff0]: the order bytes are SIGNED in the
            // original, so a byte >= 0x80 would index the label table BELOW 0x556ff0.
            // The 0x00557150 table is read-only (all references are byte loads;
            // 0x0047c84b uses the same MOVSX) and holds 00..13 before its ff, so this is
            // asm fidelity, not a visible change with the shipped table.
        if (UnitDef_FormatStatLineByIndex(entry, si, g_MissionFileNameBuf_5bbd60,
                (const void *)kUnitStatFmtTable_557048) != 0) {               // 0x004faa1b ECX/EDX RET 8
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, (&g_unitStatLabelTable_556ff0)[si],
                                      g_pBackBuffer_5fe230, 0x22e, y, 8, 0); // 0x004faa44
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, g_MissionFileNameBuf_5bbd60,
                                      g_pBackBuffer_5fe230, 0x23a, y, 0, 0); // 0x004faa5f
            y += (int)(int8_t)*(uint8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
        }
        order++;                                                // 0x004faa89
    } while (*order != 0xff);                                   // 0x004faa7c
}
RE_REPLACE_SIG(0x004fa9c0, CEncyclopediaScreen_RenderUnitStatsTable, "screens", "8b417c5383");

// ---------------------------------------------------------------------------
// 0x004faa90 __thiscall, RET 0 (SUB ESP,0x100 - the sprintf buffer is the
// local block).  No tab: return.  No selection: font 0, sprintf "NO %s ARE
// CURRENTLY..." (kStrNoUnitsAvailable_56d4cc) with the category caption, wrapped text into the
// empty-notice RECT with flags 3.  With a selection: blit sprites[18] (the
// portrait), font 0 name line at 0xd7,0x50 (unitId 0x7b literal again), font 7
// and the description: ((char***)m_stringTable)[art map index][0] wrapped into
// m_descBox with flags 3.  DrawWrappedText takes its RECT by value (SUB ESP,0x10
// + block copy; RET 0x1c at 0x00500545).
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x004faa90): (136k s432) both arms drive the font manager:
// SelectAndLoadFont 0x004ff140 at 0x004faab5/0x004fab56/0x004fabaf and
// CFontManager_DrawWrappedTextBox 0x00500370 at 0x004fab0b/0x004fabf0 on the NULL
// g_pFontManager_5b7e50 (read_memory 2026-11-19, Q59 open). The empty arm also
// CRT_sprintf 0x00528320 (0x004faacf); the sprite arm DrawTextLine 0x004ffc10
// (0x004faba2), CSpriteSurface_BlitTransparentTo 0x00503550 (0x004fab26) and the
// unguarded string-table walk MOV EAX,[ESI+0x94]; MOV ECX,[EAX+EDI*4]
// (0x004fabd4-0x004fabe3, EDI = [unitId*2 + 0x56d2d0] at 0x004fab48).
void __attribute__((thiscall)) CEncyclopediaScreen_RenderUnitDescriptionAndSprite(CEncyclopediaScreen *self) {
    char buf[0x100];                                            // 0x004faa90 SUB ESP,0x100
    int tab = self->m_activeTab;
    if (tab == -1) return;                                      // 0x004faa9d
    int sel = self->m_selectedItems[tab];
    if (sel == -1) {                                            // 0x004faab3
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);       // 0x004faac8
        CRT_sprintf(buf, (const char *)kStrNoUnitsAvailable_56d4cc, (&g_encCategoryTitles_56d0b8)[tab]); // 0x004faadb
        CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, buf, g_pBackBuffer_5fe230,
                                     *(RECT *)&self->m_emptyNoticeBox[0], 3); // 0x004faae8
    } else {
        CSpriteSurface_BlitTransparentTo(&self->m_sprites[18], g_pBackBuffer_5fe230); // 0x004fab01
        void *entry = self->m_unitEntries[tab * 127 + sel];     // 0x004fab0a
        int16_t uid = *(int16_t *)((char *)entry + 0x48);       // 0x004fab11
        int16_t mapIdx = (&g_unitArtIdxMap_56d2d0)[uid];        // 0x004fab19
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);       // 0x004fab31
        CFontManager_DrawTextLine(g_pFontManager_5b7e50,
            (uid == 0x7b) ? (char *)kStrArmoredWall_56d4bc : *(char **)entry, // 0x004fab3c
            g_pBackBuffer_5fe230, 0xd7, 0x50, 1, 0);             // 0x004fab52
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);       // 0x004fab5c
        CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50,
            ((char ***)self->m_stringTable)[mapIdx][0],         // 0x004fab6f
            g_pBackBuffer_5fe230, *(RECT *)&self->m_descBox[0], 3); // 0x004fab85
    }
}
RE_REPLACE_SIG(0x004faa90, CEncyclopediaScreen_RenderUnitDescriptionAndSprite, "screens", "81ec000100");

// ---------------------------------------------------------------------------
// 0x004fac00 __thiscall(void* in ECX), RET 0: *(_BYTE*)(this+0x3c) = 0, RETURNS this
// (MOV EAX,ECX). A constructor: 0x00424f35 CALL / 0x00424f3a MOV [0x005b78d8],EAX stores
// the result as the 0x5b78d8 state block pointer (W11 session 5: the void version stored
// a stray EAX there).
// ---------------------------------------------------------------------------
void *__attribute__((thiscall)) ClearByteAtOffset3C(void *self) {
    *(uint8_t *)((char *)self + 0x3c) = 0;                      // 0x004fac00 C6 40 3C 00
    return self;                                                // EAX = ECX
}
RE_REPLACE_SIG(0x004fac00, ClearByteAtOffset3C, "screens", "8bc1c6403c");

// ===========================================================================
// I26 chunk 2 (session 73): the CChronicleScreen mission-script half.
// Every constant, offset and call convention below was read off
// decomp/strat_all.asm lines 325646-326246 this session; the address in a
// trailing comment is the instruction that supplied it.
// ===========================================================================

// 0x004fc0a0 thiscall(self in ECX) + (pageSurface, rec, pConsumed), RET 0xc.
// Record type 1: one embedded 16-bit image. The three fields are read as
// unaligned dwords (MOV ECX,[EAX] with EAX = rec+1/+5/+9), and *pConsumed is
// written after each field so the caller can walk the record even if a fatal
// error fires: 1, 5, 9, then +4 (13) once the image is in.
void __attribute__((thiscall)) CChronicleScreen_RenderPageEmbeddedImage(
        CChronicleScreen *self, void *pageSurface, const uint8_t *rec, int32_t *pConsumed)
{
    *pConsumed = 1;                                            // 0x004fc0bb
    int32_t imageId = *(const int32_t *)(rec + 1);             // 0x004fc0c5
    *pConsumed = 5;                                            // 0x004fc0ca
    int32_t x = *(const int32_t *)(rec + 5);                   // 0x004fc0d4
    *pConsumed = 9;                                            // 0x004fc0d6
    int32_t y = *(const int32_t *)(rec + 9);                   // 0x004fc0dc
    void *img = Load16BitImageFromArchive(imageId, g_chronicleImageArchive); // 0x004fc0e8 (ECX=id, EDX=archive)
    int32_t iw = *(const int32_t *)img;                        // 0x004fc0f6 image hdr: +0 w, +4 h, +0x10 bits
    int32_t ih = *(const int32_t *)((const uint8_t *)img + 4); // 0x004fc121
    if (iw + x > (int32_t)(int16_t)g_nScreenWidth_5b75e0) {            // 0x004fc0fa (MOVSX [0x005b75e0])
        CRT_sprintf(g_SoundErrBuf, (const char *)kStrImgExceedsWidth_56d5f0,
                    self->pageIdx, self->missionId);           // 0x004fc10f
        Explore_FatalErrorExit(g_SoundErrBuf);                 // 0x004fc11c (ECX = buffer)
    }
    if (y + ih > (int32_t)(int16_t)g_nScreenHeight_5b7834) {           // 0x004fc12f (MOVSX [0x005b7834])
        CRT_sprintf(g_SoundErrBuf, (const char *)kStrImgExceedsHeight_56d5b8,
                    self->pageIdx, self->missionId);           // 0x004fc144
        Explore_FatalErrorExit(g_SoundErrBuf);                 // 0x004fc151
    }

    // SurfDesc (DDSURFACEDESC v1, 0x6c): ONE definition in dx_raw.h (HC3).
    SurfDesc desc;
    desc.dwSize = 0x6c;                                        // 0x004fc168
    typedef int (__stdcall *GetDescFn)(void *, void *);
    typedef int (__stdcall *UnlockFn)(void *, void *);
    ((GetDescFn)(*(uintptr_t *)(*(uintptr_t *)pageSurface + 0x58)))(pageSurface, &desc);  // 0x004fc170
    uint8_t *dst = (uint8_t *)LockSurfaceAndGetBits(pageSurface);         // 0x004fc17a
    dst += (int32_t)desc.lPitch * y + 2 * x;                   // 0x004fc186/004fc18f
    const uint16_t *src = (const uint16_t *)((uint8_t *)img + 0x10);     // 0x004fc165
    for (int32_t r = 0; r < ih; ++r) {                         // 0x004fc194
        for (int32_t i = 0; i < iw; ++i)                       // 0x004fc19c
            ((uint16_t *)dst)[i] = src[i];
        src += iw;                                             // EDI walked in the inner loop
        // asm 0x004fc19c-ad walks EAX by 2 per pixel, then 0x004fc1b7 SUB EBX,2*iw and
        // 0x004fc1bc ADD EAX,EBX: net row advance = lPitch. The inner loop here is indexed
        // (dst not walked), so add the FULL pitch - "- 2*iw" sheared each row left.
        dst += (int32_t)desc.lPitch;                           // 0x004fc1bc (net)
    }
    ((UnlockFn)(*(uintptr_t *)(*(uintptr_t *)pageSurface + 0x80)))(pageSurface, nullptr); // 0x004fc1d3

    // obstacle box for the text-flow test: the image rect grown by 7 px
    bool listWasEmpty = (self->obstacles == nullptr);          // 0x004fc1e5 SETZ before the walk
    ChronicleObstacle *tail = nullptr;
    for (ChronicleObstacle *n = (ChronicleObstacle *)self->obstacles; n; n = n->next)
        tail = n;                                              // 0x004fc1f0-004fc1f7
    ChronicleObstacle *node = (ChronicleObstacle *)Mem_Alloc(0x18);   // 0x004fc1fb
    node->imageId = imageId;                                   // 0x004fc207 ([ESP+0x1c] saved at 0x004fc0d0)
    node->left = x - 7;                                        // 0x004fc20a
    node->right = iw + x + 7;                                  // 0x004fc213
    node->top = y - 7;                                         // 0x004fc21d
    node->next = nullptr;                                      // 0x004fc223
    node->bottom = ih + y + 7;                                 // 0x004fc22e
    if (tail) tail->next = node;                               // 0x004fc233
    if (listWasEmpty) self->obstacles = node;                  // 0x004fc242
    *pConsumed += 4;                                           // 0x004fc25d (9 -> 13)
    Mem_Free(img);                                           // 0x004fc270
    int32_t box[4] = { x, y, x + iw, y + ih };                 // 0x004fc24f-004fc26c ([ESP+0x20])
    BlendImageFeatherEdgesOntoSurface(pageSurface, self->sprites[0].surface,
            (const RECT *)box, 1.0f);                        // 0x004fc293 (ECX/EDX, RET 8)
}
// RE_SELFTEST_SKIP(0x004fc0a0): (136k s434) 0x004fc0e8 CALL 0x00500f40 with EDX = 0x005bc350 (MOV EDX,0x5bc350 at 0x004fc0df): that DAVE archive global is 0 at image start (Ghidra read_memory 0x005bc350, this session) and Load16BitImageFromArchive dereferences the archive object right away (Ghidra head 0x00500f40, this session: CDaveArchive_GetOrLoadChunkData then *(short*)(archive+0xb4)). The copy also needs the pageSurface vtable slots CALL [EDX+0x58]/[EDX+0x80] (0x004fc170/0x004fc1d3), LockSurfaceAndGetBits 0x00500b40 (0x004fc17a) and the obstacle Mem_Alloc/Mem_Free pair 0x004fc1fb/0x004fc270 (SmartHeap blocks the self-test cannot free).
RE_REPLACE_SIG(0x004fc0a0, CChronicleScreen_RenderPageEmbeddedImage, "screens", "81ec8c0000");

// 0x004fc2b0 thiscall(self in ECX) + (pageSurface, rec, pConsumed), RET 0xc.
// Record type 2: x, y, w, h (unaligned dwords) followed by a NUL-terminated
// text run; the text is laid out word by word. pConsumed counts every byte of
// the record the scanner has stepped over, including the trailing NUL.
void __attribute__((thiscall)) CChronicleScreen_RenderPageWrappedTextBlock(
        CChronicleScreen *self, void *pageSurface, const uint8_t *rec, int32_t *pConsumed)
{
    *pConsumed = 1;                                            // 0x004fc2c4
    int32_t x = *(const int32_t *)(rec + 1);                   // 0x004fc2ca
    *pConsumed = 5;                                            // 0x004fc2cf
    int32_t y = *(const int32_t *)(rec + 5);                   // 0x004fc2d7
    *pConsumed = 9;                                            // 0x004fc2dc
    int32_t w = *(const int32_t *)(rec + 9);                   // 0x004fc2e6
    *pConsumed = 0xd;                                          // 0x004fc2ed
    int32_t h = *(const int32_t *)(rec + 0xd);                 // 0x004fc2f3
    *pConsumed = 0x11;                                         // 0x004fc2fb
    const int32_t bounds[4] = { x, y, x + w, y + h };          // bounds[0..3] at [ESP+0x14]..[ESP+0x20] (slots E-0x10..E-0x4): 0x004fc310 [ESP+0x14], 0x004fc314 [ESP+0x20]
    int32_t curX = x, curY = y;                                // [ESP+0x2c]/[ESP+0x30] 0x004fc301/018
    const uint8_t *p = rec + 0x11;                             // 0x004fc30d
    void *fontObj = *(void **)((char *)g_pFontManager_5b7e50 + 8);     // 0x004fc31c
    const int32_t spaceW = (int32_t)(int8_t)*(const char *)((char *)fontObj + 0x21c); // 0x004fc321 MOVSX byte
    if (*p == ' ') {                                           // 0x004fc328
        do {                                                   // 0x004fc32d
            curX += spaceW; ++p; ++*pConsumed;
        } while (*p == ' ');
    }
    bool done = (*p == 0);                                     // 0x004fc340-004fc346
    while (!done) {                                            // 0x004fc348
        CChronicleScreen_RenderWordAroundImageBoxes(self, (const char *)p, &curX, &curY, bounds, pageSurface); // 0x004fc365
        if (*p != ' ') {                                       // 0x004fc36c
            while (*p != 0) {                                  // 0x004fc370
                ++p; ++*pConsumed;
                if (*p == ' ') break;
            }
        }
        if (*p == 0) {                                         // 0x004fc380
            done = true;
        } else if (*p == ' ') {
            do {                                               // 0x004fc38e
                ++p; ++*pConsumed; curX += spaceW;
            } while (*p == ' ');
            if (*p == 0) done = true;                          // 0x004fc39f
        }
    }
    ++*pConsumed;                                              // 0x004fc3aa (the text NUL)
}
RE_REPLACE_SIG(0x004fc2b0, CChronicleScreen_RenderPageWrappedTextBlock, "screens", "83ec145355");

// 0x004fc3c0 thiscall(self in ECX) + (word, pCurX, pCurY, bounds, pageSurface),
// RET 0x14. Copies one word (max 19 chars, fatal above that) and finds the
// next pen position that clears both the block bounds and every obstacle box.
void __attribute__((thiscall)) CChronicleScreen_RenderWordAroundImageBoxes(
        CChronicleScreen *self, const char *word, int32_t *pCurX, int32_t *pCurY,
        const int32_t *bounds, void *pageSurface)
{
    char buf[20];                                              // [ESP+0x24]
    const char *p = word;
    int32_t n = 0;
    char c = *p;                                               // 0x004fc3d1
    while (c != 0 && c != ' ') {                               // 0x004fc3d7
        buf[n++] = c; ++p;
        if (n == 20) {                                         // 0x004fc3e1
            buf[19] = 0;                                       // 0x004fc3ea
            CRT_sprintf(g_SoundErrBuf, (const char *)kStrStringTooLong_56d628, buf); // 0x004fc3fa
            Explore_FatalErrorExit(g_SoundErrBuf);             // 0x004fc407 (original falls through)
        }
        c = *p;                                                // 0x004fc40c
    }
    buf[n] = 0;                                                // 0x004fc416
    int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, buf);    // 0x004fc422
    void *fontObj = *(void **)((char *)g_pFontManager_5b7e50 + 8);     // 0x004fc436
    const int32_t lineHeight = (int32_t)(int16_t)*(const uint16_t *)((char *)fontObj + 0x12); // 0x004fc443

    int32_t penX = *pCurX, penY = *pCurY;                      // 0x004fc43d/004fc447
    int32_t nextX = penX, nextY = penY;                        // 0x004fc452/004fc456
    int32_t rightEdge = penX + textW;                          // 0x004fc44f EBX
    int32_t bottomEdge = penY + lineHeight;                     // 0x004fc44d ECX
    bool pageFull = false;                                     // [ESP+0x3c] 0x004fc431
    for (;;) {
        if (pageFull) break;                                   // 0x004fc460
        int8_t ok = 1;                                         // 0x004fc46a
        if (rightEdge > bounds[2]) {                           // 0x004fc46c
            nextX = bounds[0];                                 // 0x004fc475
            ok = 0;
            nextY = penY + lineHeight + 5;                     // 0x004fc47d
        }
        if (bottomEdge > bounds[3]) {                          // 0x004fc485
            ok = 0;
            pageFull = true;                                   // 0x004fc48c
        }
        // any of the word's four corners inside an obstacle box rejects it
        for (ChronicleObstacle *node = (ChronicleObstacle *)self->obstacles; node; ) { // 0x004fc49b
            if (ok != 1) break;                                // 0x004fc49f
            const int32_t L = node->left, R = node->right;
            const int32_t T = node->top, B = node->bottom;
            if (penX > L && penX < R && penY > T && penY < B) ok = 0;          // 0x004fc4a5
            if (rightEdge > L && rightEdge < R && penY > T && penY < B) ok = 0; // 0x004fc4ba
            if (rightEdge > L && rightEdge < R && bottomEdge > T && bottomEdge < B) ok = 0; // 0x004fc4cf
            if (penX > L && penX < R && bottomEdge > T && bottomEdge < B) ok = 0;           // 0x004fc4e4
            if (ok) node = node->next;                                          // 0x004fc506
            else { nextX = node->right; break; }                                // 0x004fc4fd
        }
        penX = nextX; penY = nextY;                            // 0x004fc50d-004fc523
        rightEdge = penX + textW;
        bottomEdge = penY + lineHeight;
        if (ok == 0) continue;                                 // 0x004fc527
        if (!pageFull) {                                       // 0x004fc533
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, buf, pageSurface,
                                      penX, penY, 0, 0);       // 0x004fc54b
        }
        break;
    }
    *pCurX = rightEdge;                                        // 0x004fc558
    *pCurY = penY;                                             // 0x004fc55a
}
RE_REPLACE_SIG(0x004fc3c0, CChronicleScreen_RenderWordAroundImageBoxes, "screens", "83ec285355");

// 0x004fbed0 thiscall(self in ECX) + pageSurface, RET 4. Rebuilds the current
// page into pageSurface: font 5, colour fill, then walk the mission-script
// records until the terminating 0 byte.
void __attribute__((thiscall)) CChronicleScreen_RenderPageContent(CChronicleScreen *self, void *pageSurface)
{
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);          // 0x004fbee1
    uint32_t bltFx[26];
    memset(bltFx, 0, sizeof(bltFx));
    bltFx[0] = 100;                                            // 0x004fbf0e DDBLTFX dwSize
    bltFx[20] = (uint32_t)g_word_5bd500;                       // 0x004fbf16 fill colour (MOV AX,[0x005bd500])
    typedef int (__stdcall *BltFn)(void *, void *, void *, void *, uint32_t, void *);
    ((BltFn)(*(uintptr_t *)(*(uintptr_t *)pageSurface + 0x14)))(pageSurface, g_pScreenRect_5b9e60,
        nullptr, g_pScreenRect_5b9e60, 0x01000400, bltFx);         // 0x004fbf1d (pSrcRect = the same rect)

    uint8_t *script = (uint8_t *)self->scriptBuf;
    // 0x004fbf20 EAX=[EBX+0x138] script; 0x004fbf26/28 ECX=missionId, EDX=pageIdx;
    // 0x004fbf2b MOV ECX,[script+4+4*missionId] = mission's page-table RELATIVE offset;
    // 0x004fbf2f LEA EDX,[ECX+4+4*pageIdx]; 0x004fbf33 MOV EBP,[script+EDX] = record offset;
    // 0x004fbf36 ADD EBP,script - TWO derefs, the src had them merged into one
    uint32_t missionOff = *(const uint32_t *)(script + 4 + 4 * self->missionId); // 0x004fbf2b
    uint8_t *rec = script + *(const uint32_t *)(script + missionOff
                                                + 4 + 4 * self->pageIdx); // 0x004fbf2b-004fbf36
    for (;;) {
        uint8_t type = *rec;                                   // 0x004fbf38
        if (type == 0) break;
        switch (type) {
        case 1: {                                              // 0x004fc00c
            int32_t consumed = 0;
            CChronicleScreen_RenderPageEmbeddedImage(self, pageSurface, rec, &consumed); // 0x004fc015
            rec += consumed;                                   // 0x004fc01a
            break;
        }
        case 2: {                                              // 0x004fbffc
            int32_t consumed = 0;
            CChronicleScreen_RenderPageWrappedTextBlock(self, pageSurface, rec, &consumed); // 0x004fc005
            rec += consumed;
            break;
        }
        case 3: {                                              // 0x004fbf7d voice-name record
            const char *name = (const char *)rec + 1;
            static const uint32_t kVoiceSearch[5] = { 0x0056d58c, 0x0056d584,
                0x0056d57c, 0x0056d574, 0 };                   // 0x004fbf8f-004fbfaf
            File_ResolveAssetPath(self->voiceName, name, kVoiceSearch, (const void *)g_ExtListBuf_5d49b8); // 0x004fbfb7
            size_t len1 = strlen(name) + 1;                    // 0x004fbfc3 SCASB/NOT (counts the NUL)
            if (len1 > 13) {                                   // 0x004fbfc7
                CRT_sprintf(g_SoundErrBuf, (const char *)kStrNarrationTooLong_56d550, name); // 0x004fbfdb
                Explore_FatalErrorExit(g_SoundErrBuf);         // 0x004fbfe8
            }
            rec += len1;                                       // 0x004fbff8
            break;
        }
        default:                                               // 0x004fbf5b unknown record type
            CRT_sprintf(g_SoundErrBuf, (const char *)kStrBadScrubCmdCode_56d59c, (int)type);
            Explore_FatalErrorExit(g_SoundErrBuf);             // 0x004fbf73
            break;
        }
    }

    while (self->obstacles) {                                  // 0x004fc033 fresh boxes next render
        ChronicleObstacle *node = (ChronicleObstacle *)self->obstacles;
        ChronicleObstacle *next = node->next;
        Mem_Free(node);
        self->obstacles = next;
    }
    if (self->voiceName[0] != 0) {                             // 0x004fc057
        uint32_t ms = SoundWavLength(g_SoundMgr_5b78c8, self->voiceName); // 0x004fc062
        // *0x2f8df18f/2^32 then /16384 with the sign fixup = ms / 2205 (0.2205 s units)
        int32_t hi = (int32_t)(((int64_t)(int32_t)ms * (int64_t)0x2f8df18f) >> 32); // 0x004fc06e
        int32_t scaled = (hi >> 14) + ((hi >> 31) & 1);        // 0x004fc070-004fc078
        self->f_b8 = g_float_180_0 / (float)scaled;            // 0x004fc082 FDIVR [0x0053da14]
    }
}
RE_REPLACE_SIG(0x004fbed0, CChronicleScreen_RenderPageContent, "screens", "83ec7c5355");

// DirectDraw vtable calls the chronicle code makes. The game pushes `this` as an
// extra argument and the callee pops it (COM stdcall), as in the encyclopedia
// block above: Blt/BltFast RET 0x18, Release RET 4, GetSurfaceDesc/Unlock RET 8.
typedef int (__stdcall *DdBltFn)(void *pThis, void *pDestRect, void *pSrcSurf,
                                 void *pSrcRect, uint32_t dwFX, void *pBltFx);
typedef int (__stdcall *DdBltFastFn)(void *pThis, int32_t x, int32_t y, void *pSrcSurf,
                                     const int32_t *pSrcRect, uint32_t flags);
typedef int (__stdcall *DdReleaseFn)(void *pThis);
#define DD_RELEASE(obj)   (*(DdReleaseFn *)(*(uintptr_t *)(obj) + 0x08))
#define DD_BLT(obj)       (*(DdBltFn *)(*(uintptr_t *)(obj) + 0x14))
#define DD_BLTFAST(obj)   (*(DdBltFastFn *)(*(uintptr_t *)(obj) + 0x1c))

// 0x004fadb0 __thiscall (self in ECX), RET 0, returns self.
CChronicleScreen *__attribute__((thiscall)) CChronicleScreen_Ctor(CChronicleScreen *self)
{
    static const int kSpriteIds[11] = { 0x15, 4, 6, 8, 2, 0xa, 0xc, 0x10, 0xe, 0x12, 0x14 }; // 0x004faea5-004faf61
    self->h128 = self->h12c = self->h130 = self->h134 = 0;   // 0x004fadbe-004fadd2
    for (int i = 0; i < 11; ++i)                             // 0x004fadd8-004fae48
        CSpriteSurface_Ctor(&self->sprites[i]);
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3);        // 0x004fae55
    self->surf144 = QuickSurfaceCreate((int32_t)(int16_t)g_nScreenWidth_5b75e0,
                                       (int32_t)(int16_t)g_nScreenHeight_5b7834); // 0x004fae68
    self->surf148 = QuickSurfaceCreate((int32_t)(int16_t)g_nScreenWidth_5b75e0,
                                       (int32_t)(int16_t)g_nScreenHeight_5b7834); // 0x004fae81
    self->surf14c = QuickSurfaceCreate((int32_t)(int16_t)g_nScreenWidth_5b75e0,
                                       (int32_t)(int16_t)g_nScreenHeight_5b7834); // 0x004fae9a
    for (int i = 0; i < 11; ++i)                             // 0x004faeaf-004faf69
        SpriteSheet_Load3(&self->sprites[i], kSpriteIds[i],
                          (uint32_t)(uintptr_t)g_chronicleArchive, 0);
    self->hitMask = Load8BitMaskImageFromArchive(0, g_chronicleArchive); // 0x004faf75
    self->scriptBuf = nullptr;                               // 0x004faf80
    self->obstacles = nullptr;                               // 0x004faf86
    self->p13c = nullptr;                                    // 0x004faf8c
    return self;                                             // 0x004faf92
}
RE_REPLACE_SIG(0x004fadb0, CChronicleScreen_Ctor, "screens", "5355568bf1");

// 0x004fafa0 __thiscall (self in ECX), RET 0.
void __attribute__((thiscall)) CChronicleScreen_Dtor(CChronicleScreen *self)
{
    if (self->hitMask) {                                     // 0x004fafad
        Mem_Free(self->hitMask);
        self->hitMask = nullptr;                             // 0x004fafbc
    }
    CSpriteSurface_ReleaseSurface(&self->sprites[0]);         // 0x004fafc6-ce
    // 0x004fafd3-0x004faff4: the three COM Release calls (vtable +8) are
    // UNCONDITIONAL - MOV EAX,[ESI+off]; PUSH EAX; MOV ECX,[EAX]; CALL [ECX+8],
    // no TEST/Jcc between them (A934h; earlier null-check guards were invented).
    DD_RELEASE(self->surf144)(self->surf144);                 // 0x004fafd3-dd
    DD_RELEASE(self->surf148)(self->surf148);                 // 0x004fafdf-e8
    DD_RELEASE(self->surf14c)(self->surf14c);                 // 0x004fafeb-f4
    for (int i = 1; i < 11; ++i)                             // 0x004fafff-004fb084
        CSpriteSurface_ReleaseSurface(&self->sprites[i]);
    if (self->scriptBuf) { Mem_Free(self->scriptBuf); self->scriptBuf = nullptr; } // 0x004fb094
    if (self->obstacles) { Mem_Free(self->obstacles); self->obstacles = nullptr; } // 0x004fb0b1
    if (self->p13c) { Mem_Free(self->p13c); self->p13c = nullptr; }                // 0x004fb0ce
    for (int i = 10; i >= 0; --i)                            // 0x004fb0e4-004fb138 reverse order
        CSpriteSurface_Dtor(&self->sprites[i]);
}
RE_REPLACE_SIG(0x004fafa0, CChronicleScreen_Dtor, "screens", "83ec205355");

// 0x004fb150 __thiscall (self in ECX), RET 0. The chronicle screen's frame step.
void __attribute__((thiscall)) CChronicleScreen_UpdateAndRender(CChronicleScreen *self)
{
    switch ((int8_t)self->state) {                           // 0x004fb155 MOVSX, JA = default
    case 1:                                                  // opening requested
        CChronicleScreen_InitMissionPage(self);              // 0x004fb16b
        return;
    case 2:                                                  // iris/shutter open animation
        if (CChronicleScreen_StepOpenTransition(self) == 0)  // 0x004fb176
            return;
        self->state = 3;                                     // 0x004fb183
        return;
    case 3: {
        void *bb = g_pBackBuffer_5fe230;                      // 0x005fe230
        if ((int32_t)(int8_t)self->b1c < (int32_t)g_nDrawPage_5b7bd4) { // 0x004fb19c
            CSpriteSurface_BlitTransparentTo(&self->sprites[0], bb);     // 0x004fb1a7
            ++self->b1c;                                     // 0x004fb1ac
        }
        if ((int32_t)(int8_t)self->b1e < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fb1bb
            DD_BLTFAST(bb)(bb, self->d_114, self->d_118,
                self->sprites[0].surface, &self->d_114, 0x10);// 0x004fb1dc BltFast
            ++self->b1e;                                     // 0x004fb1df
        }
        if ((int32_t)(int8_t)self->b1d < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fb1f6
            DD_BLTFAST(bb)(bb, self->d_f4, self->d_f8,
                self->surf144, &self->d_f4, 0x11);           // 0x004fb215
            DD_BLTFAST(bb)(bb, self->d_104, self->d_108,
                self->surf148, &self->d_104, 0x11);          // 0x004fb235 (no b1d++ here)
        }
        CChronicleScreen_AnimateShutterAndRenderOverlay(self, bb); // 0x004fb241
        if ((int32_t)(CRT_clock() - (int32_t)self->cueMs) >= 500) {   // 0x004fb252
            self->cueMs = (uint32_t)CRT_clock();             // 0x004fb25e
            if (self->pageIdx > 0) {                         // 0x004fb266
                CSpriteSurface_BlitTransparentTo(&self->sprites[2], bb); // 0x004fb275
                self->b1e = 0;                               // 0x004fb27a
            }
            if (self->pageIdx < (int32_t)self->pageCount - 1) { // 0x004fb286
                CSpriteSurface_BlitTransparentTo(&self->sprites[3], bb); // 0x004fb295
                self->b1e = 0;                               // 0x004fb29a
            }
        }
        // 8-bit hit mask (header 0x10 bytes, then rows of g_nScreenWidth_5b75e0 bytes)
        if ((int32_t)g_CursorX_5b7874 < (int32_t)(int16_t)g_nScreenWidth_5b75e0      // 0x004fb2ac
                && (int32_t)g_CursorY_5b7878 < (int32_t)(int16_t)g_nScreenHeight_5b7834) { // 0x004fb2bc
            if ((int32_t)g_CursorY_5b7878 > (int32_t)self->shutterTopOff) {  // 0x004fb2c7
                self->hoverId = *(const uint8_t *)((const char *)self->hitMask + 0x10
                    + ((int32_t)g_CursorY_5b7878 - (int32_t)self->shutterTopOff)
                      * (int32_t)(int16_t)g_nScreenWidth_5b75e0
                    + (int32_t)g_CursorX_5b7874);                            // 0x004fb2d6
            } else {
                self->hoverId = 0;                                          // 0x004fb2df
            }
            // 0x004fb2e2 MOV AL,[+0x24] / 0x004fb2e5 MOV CL,[+0x25] / 0x004fb2e8 CMP
            // only reached from the in-bounds path (JMP 0x004fb2e2 / fallthrough)
            if (self->hoverId != self->hoverPrev) {              // 0x004fb2ea JZ 0x004fb2f7
                self->b1e = 0;                                   // 0x004fb2ec
                self->hoverPrev = self->hoverId;                 // 0x004fb2ef
            }
        } else {
            // 0x004fb2ac/0x004fb2bc JGE 0x004fb2f4: out-of-bounds only zeroes
            // hoverId; hoverPrev is NOT updated and b1e is NOT reset
            self->hoverId = 0;                                              // 0x004fb2f4
        }
        CChronicleScreen_ProcessButtonsAndNavigation(self);  // 0x004fb2f9
        if (g_dword_574b28 != 0)                             // 0x004fb2fe debug modal gate
            CChronicleScreen_UpdateDebugMissionJumpModal(self); // 0x004fb30c (rebuilt below, I26 chunk 3)
        return;
    }
    case 4:                                                  // leaving: fade the buttons out
        if (self->exitTo == 0) {                             // 0x004fb31c
            *(int32_t *)((char *)g_pMenuBg_5bc4ac + 4) = 0;  // 0x004fb323
            ResetAllMainMenuButtons();                       // 0x004fb326
            RenderMainMenuScreen(g_pBackBuffer_5fe230);       // 0x004fb331
        }
        self->state = 0;                                     // 0x004fb336
        return;
    case 0:                                                  // gone: hand the screen back
        Tooltip_DestroyHover();                              // 0x004fb33d
        switch (self->exitTo) {
        case 0:                                              // 0x004fb386
            CMainMenuBackground_ResetState(g_pMenuBg_5bc4ac);// 0x004fb38c
            RenderMainMenuScreen(g_pBackBuffer_5fe230);       // 0x004fb397
            g_mainMenuSel_5bd504 = 0;                        // 0x004fb39c
            break;
        case 6:                                              // 0x004fb363 world map
            CTacticalMapScreen_LoadWorldMapBackground(g_pWorldTerrain_5bc1f8); // 0x004fb369
            *(uint8_t *)((char *)g_pWorldTerrain_5bc1f8 + 0x10) = 1; // 0x004fb374
            g_mainMenuSel_5bd504 = 6;                        // 0x004fb378
            break;
        case 8:                                              // 0x004fb355 encyclopedia
            OpenEncyclopediaScreen(1);                       // 0x004fb35a
            break;
        default:
            break;
        }
        return;
    default:
        return;
    }
}
RE_REPLACE_SIG(0x004fb150, CChronicleScreen_UpdateAndRender, "screens", "53568bf157");

// 0x004fb3c0 __thiscall (self in ECX), RET 0. Hover 1..15 select one of seven
// actions through the byte table at 0x004fb77c and the jump table at 0x004fb760
// (both read from the image this session): {0,1,2,3,4,6,6,6,6,6,6,6,6,6,5}.
void __attribute__((thiscall)) CChronicleScreen_ProcessButtonsAndNavigation(CChronicleScreen *self)
{
    static const uint8_t kSelector[15] = { 0, 1, 2, 3, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 5 };
    const int32_t vkeyE60E = g_byte_5ee60e, vkeyE506 = g_byte_5ee506, vkeyE1EE = g_byte_5ee1ee; // 0x004fb3c0-004fb3e6
    const bool keyGate = (vkeyE1EE != 0) && (vkeyE60E == 0 || vkeyE506 != 0);
    g_bCursorStyleTouched_5bb404 = 0;                                       // 0x004fb3d0
    if (keyGate) self->hoverId = 5;                          // 0x004fb3f5
    const void *tipText = nullptr;                           // EDI stays 0 for selector 5
    uint32_t idx = (uint32_t)((int32_t)(int8_t)self->hoverId - 1); // 0x004fb3f9 DEC/CMP 0xe
    if (idx > 0xe) goto tail_no_text;
    switch (kSelector[idx]) {
    case 0:                                                  // 0x004fb416 "start mission" hotspot
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x004fb41e
        CSpriteSurface_BlitTransparentTo(&self->sprites[1], g_pBackBuffer_5fe230); // 0x004fb430
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) { // 0x004fb43d
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);              // 0x004fb44d
            self->state = 4;                                 // 0x004fb458
            Sound_Stop(g_SoundMgr_5b78c8, &self->h128);         // 0x004fb463
            Sound_DestroyStream(g_SoundMgr_5b78c8, &self->h128);// 0x004fb46f
            self->voiceName[0] = 0;                          // 0x004fb474
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);// 0x004fb47e
            self->exitTo = 0;                                // 0x004fb483
        }
        tipText = (const void *)kStrReturnToMainMenu_56cfa4;                  // 0x004fb486
        break;
    case 1: {                                                // 0x004fb490 previous page
        if (self->pageIdx > 0) {                             // 0x004fb493
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);// 0x004fb4a1
            CSpriteSurface_BlitTransparentTo(&self->sprites[2], g_pBackBuffer_5fe230); // 0x004fb4b2
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0   // 0x004fb4bf
                    && self->shutterActive == 0) {           // 0x004fb4cb
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);          // 0x004fb4d4
                if (self->pageIdx > 0) {                     // 0x004fb4dc
                    Sound_Stop(g_SoundMgr_5b78c8, &self->h128); // 0x004fb4eb
                    Sound_DestroyStream(g_SoundMgr_5b78c8, &self->h128); // 0x004fb4f7
                    self->voiceName[0] = 0;                  // 0x004fb4ff
                    self->b23 = 5;                           // 0x004fb507
                    --self->pageIdx;                         // 0x004fb50b
                    CChronicleScreen_RenderPageContent(self, // 0x004fb518 the page slot
                        ((void **)&self->surf144)[(int8_t)self->b28]);
                    self->shutterActive = 1;                 // 0x004fb520
                    if ((int8_t)self->b28 == 0) { self->b28 = 1; self->b29 = 0; } // 0x004fb528
                    else { self->b28 = 0; self->b29 = 1; }   // 0x004fb539
                }
            }
        }
        tipText = (const void *)kStrBack_56c64c;                  // 0x004fb540
        break;
    }
    case 2: {                                                // 0x004fb54a next page
        if (self->pageIdx < (int32_t)self->pageCount - 1) {  // 0x004fb553
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);// 0x004fb561
            CSpriteSurface_BlitTransparentTo(&self->sprites[3], g_pBackBuffer_5fe230); // 0x004fb573
            if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0   // 0x004fb580
                    && self->shutterActive == 0) {           // 0x004fb58c
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);          // 0x004fb595
                if (self->pageIdx < (int32_t)self->pageCount - 1) { // 0x004fb5a3
                    Sound_Stop(g_SoundMgr_5b78c8, &self->h128); // 0x004fb5b2
                    Sound_DestroyStream(g_SoundMgr_5b78c8, &self->h128); // 0x004fb5be
                    self->voiceName[0] = 0;                  // 0x004fb5c6
                    ++self->pageIdx;                         // 0x004fb5d2
                    self->b23 = 5;                           // 0x004fb5ce
                    CChronicleScreen_RenderPageContent(self, // 0x004fb5df
                        ((void **)&self->surf144)[(int8_t)self->b28]);
                    self->shutterActive = 1;                 // 0x004fb5e7
                    if ((int8_t)self->b28 == 0) { self->b28 = 1; self->b29 = 0; } // 0x004fb5ef
                    else { self->b28 = 0; self->b29 = 1; }   // 0x004fb600
                }
            }
        }
        tipText = (const void *)kStrForward_56d508;                  // 0x004fb607
        break;
    }
    case 3:                                                  // 0x004fb611 to the world map
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x004fb619
        CSpriteSurface_BlitTransparentTo(&self->sprites[4], g_pBackBuffer_5fe230); // 0x004fb62b
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) { // 0x004fb638
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);              // 0x004fb64c
            Sound_Stop(g_SoundMgr_5b78c8, &self->h128);         // 0x004fb65e
            Sound_DestroyStream(g_SoundMgr_5b78c8, &self->h128);// 0x004fb66a
            self->voiceName[0] = 0;                          // 0x004fb66f
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);// 0x004fb679
            self->state = 4;                                 // 0x004fb67e
            self->exitTo = 6;                                // 0x004fb682
        }
        tipText = (const void *)kStrPlayGame_56d4fc;                  // 0x004fb689
        break;
    case 4:                                                  // 0x004fb693 to the encyclopedia
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);    // 0x004fb69b
        // The gate is RE-READ from the globals here (004fb6b1 CMP byte [0x005ee60e],BL /
        // 004fb6b9 CMP byte [0x005ee506],BL / 004fb6c1 CMP byte [0x005ee1ee],BL), in the
        // asm's read order: the FM_GetLeftPress call above can consume the key-event bytes.
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0
                || ((g_byte_5ee60e == 0 || g_byte_5ee506 != 0) && g_byte_5ee1ee != 0)) { // 0x004fb6a8
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);              // 0x004fb6dd
            Sound_Stop(g_SoundMgr_5b78c8, &self->h128);         // 0x004fb6ef
            Sound_DestroyStream(g_SoundMgr_5b78c8, &self->h128);// 0x004fb6fb
            self->voiceName[0] = 0;                          // 0x004fb700
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);// 0x004fb70a
            self->state = 4;                                 // 0x004fb70f
            self->exitTo = 8;                                // 0x004fb713
        }
        tipText = (const void *)kStrPlayGame_56d4fc;                  // 0x004fb71a
        break;
    case 5:                                                  // 0x004fb723 no hotspot
        break;
    default:                                                 // 0x004fb721 tip text cleared
        tipText = nullptr;
        break;
    }
tail_no_text:
    if (g_bCursorStyleTouched_5bb404 == 0)                                  // 0x004fb729
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);    // 0x004fb732
    if (Tooltip_UpdateHover((int32_t)(int8_t)self->hoverId,  // 0x004fb749
            FM_IsLeftDown(), (const char *)tipText, nullptr) != 0) {
        self->b1c = self->b1d = self->b1e = 0;               // 0x004fb752-004fb758
    }
}
// RE_SELFTEST_SKIP(0x004fb3c0): hover/press handler - arms call CursorGallery_SetCursorStyle
// 0x004e7030 and CSpriteSurface_BlitTransparentTo of screen sprites onto the live back
// buffer [0x005fe230]; click arms drive SoundPlayChannel 0x005220f0 + Sound_Stop/Destroy
// on the live sound manager; tail Tooltip_UpdateHover 0x004e90d0 needs tooltip state.
RE_REPLACE_SIG(0x004fb3c0, CChronicleScreen_ProcessButtonsAndNavigation, "screens", "a00ee65e00");

// 0x004fb790 __thiscall (self in ECX), RET 0: (re)load the mission's first page
// and prepare the opening animation.
void __attribute__((thiscall)) CChronicleScreen_InitMissionPage(CChronicleScreen *self)
{
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3);        // 0x004fb79f
    self->b20 = 0xff;                                        // 0x004fb7a6
    self->b28 = 1;                                           // 0x004fb7ac
    self->b29 = 0;                                           // 0x004fb7af
    self->state = 2;                                         // 0x004fb7b2
    self->b23 = 0;                                           // 0x004fb7b6
    self->shutterPos = 0x186;                                // 0x004fb7b9
    self->shutterDir = 0xe2;                                 // 0x004fb7c2 (-30 as int8)
    self->b21 = 1;                                           // 0x004fb7c6
    self->shutterActive = 0;                                 // 0x004fb7c9
    self->scriptBuf = nullptr;                               // 0x004fb7cc
    self->obstacles = nullptr;                               // 0x004fb7d2
    self->p13c = nullptr;                                    // 0x004fb7d8
    const uint8_t *mask = (const uint8_t *)self->hitMask;
    self->shutterTopOff = (int16_t)*(const int32_t *)(mask + 0xc); // 0x004fb7ea MOV CX,[EAX+0xc]
    self->d_104 = 0x14;                                      // 0x004fb7ee
    self->h128 = self->h12c = self->h130 = self->h134 = 0;   // 0x004fb7ff-004fb811
    self->voiceName[0] = 0;                                  // 0x004fb817
    self->sprites[5].rcDest.top = (int32_t)self->shutterPos; // 0x004fb821
    self->sprites[5].rcDest.bottom =
        self->sprites[5].height + (int32_t)self->shutterPos; // 0x004fb83b
    self->d_f8 = 0x1e;                                       // 0x004fb841
    self->d_f4 = 0x14;                                       // 0x004fb850
    self->d_fc = 0x26c;                                      // 0x004fb85a
    self->d_100 = self->d_108 = self->d_110 = 0x19a;         // 0x004fb860-004fb86c
    self->d_10c = 0x26c;                                     // 0x004fb878
    self->d_118 = *(const int32_t *)(mask + 0xc);            // 0x004fb881
    self->d_114 = *(const int32_t *)(mask + 8);              // 0x004fb88a
    self->d_11c = self->d_114 + *(const int32_t *)mask;      // 0x004fb891
    self->d_120 = *(const int32_t *)(mask + 4) + *(const int32_t *)(mask + 0xc); // 0x004fb89a
    self->missionId = (int32_t)(int16_t)g_wCurrentBiomeId;   // 0x004fb8a9
    self->pageIdx = 0;                                       // 0x004fb8ab
    CTextInputBuffer_Clear(g_pMouseState_5b9cd4);       // 0x004fb8b4
    *(uint8_t *)((char *)g_pMouseState_5b9cd4 + 4) = 0; // 0x004fb8be
    void *pageSurf = ((void **)&self->surf144)[(int8_t)self->b29]; // 0x004fb8cb
    if ((int32_t)(int8_t)self->b20 != self->missionId)       // 0x004fb8d4
        CChronicleScreen_LoadMissionScriptData(self);        // 0x004fb8d8
    CChronicleScreen_RenderPageContent(self, pageSurf);      // 0x004fb8e0
    for (ChronicleObstacle *n = (ChronicleObstacle *)self->obstacles; n; ) { // 0x004fb8ef
        ChronicleObstacle *next = n->next;
        Mem_Free(n);
        n = next;
    }
    self->obstacles = nullptr;                               // 0x004fb907
    void *stage = self->surf14c;                             // 0x004fb901
    self->b1c = self->b1d = self->b1e = 0;                   // 0x004fb90d-004fb913
    self->hoverPrev = 0;                                     // 0x004fb916
    self->b1f = 0;                                           // 0x004fb919
    self->b_b4 = 0;                                          // 0x004fb91c
    self->cueMs = 0;                                         // 0x004fb922
    // build the first frame into surf14c while the open animation runs
    if ((uint8_t)g_nDrawPage_5b7bd4 > 0) {                   // 0x004fb92a byte compare
        CSpriteSurface_BlitTransparentTo(&self->sprites[0], stage); // 0x004fb935
        ++self->b1c;                                         // 0x004fb93a
    }
    if ((int32_t)(int8_t)self->b1e < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fb94b
        DD_BLTFAST(stage)(stage, self->d_114, self->d_118,
            self->sprites[0].surface, &self->d_114, 0x10);   // 0x004fb965
        ++self->b1e;                                         // 0x004fb968
    }
    if ((int32_t)(int8_t)self->b1d < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fb97f
        DD_BLTFAST(stage)(stage, self->d_f4, self->d_f8,
            self->surf144, &self->d_f4, 0x11);               // 0x004fb99e
        DD_BLTFAST(stage)(stage, self->d_104, self->d_108,
            self->surf148, &self->d_104, 0x11);              // 0x004fb9be
    }
    CChronicleScreen_AnimateShutterAndRenderOverlay(self, stage); // 0x004fb9ca
    self->b1c = self->b1d = self->b1e = 0;                   // 0x004fb9cf-004fb9d5
    self->f_c4 = (float)(g_CursorX_5b7874 / 10);              // 0x004fb9f4 (/10 via 0x66666667)
    self->f_cc = (float)(((int32_t)(int16_t)g_nScreenWidth_5b75e0 - g_CursorX_5b7874) / 10); // 0x004fba20
    self->f_d4 = (float)(g_CursorY_5b7878 / 10);              // 0x004fba45
    self->f_dc = (float)(((int32_t)(int16_t)g_nScreenHeight_5b7834 - g_CursorY_5b7878) / 10); // 0x004fba6c
    self->f_c8 = (float)g_CursorX_5b7874 - self->f_c4;        // 0x004fba86
    self->f_d0 = (float)g_CursorX_5b7874 + self->f_cc;        // 0x004fba98
    self->f_d8 = (float)g_CursorY_5b7878 - self->f_d4;        // 0x004fbaaa
    self->f_e0 = (float)g_CursorY_5b7878 + self->f_dc;        // 0x004fbabf
    self->openTick = 0;                                      // 0x004fbab6
    if (g_pEncyclopediaScreen) {                             // 0x004fbaca the encyclopedia closes
        CEncyclopediaScreen *enc = (CEncyclopediaScreen *)g_pEncyclopediaScreen;
        if (enc) {
            CEncyclopediaScreen_Cleanup(enc);                // 0x004fbad6
            Mem_Free(enc);                                 // 0x004fbadc
        }
        g_pEncyclopediaScreen = nullptr;                     // 0x004fbae4
    }
}
RE_REPLACE_SIG(0x004fb790, CChronicleScreen_InitMissionPage, "screens", "515355568b");

// 0x004fc570 __thiscall (self in ECX), RET 0. The debug "Enter Mission Number"
// modal (g_dword_574b28 gate in UpdateAndRender case 3). Enter opens a 2-char
// text-input prompt; Enter again confirms: 1..24 jumps the chronicle to that
// mission (reloads the script when b20 differs) and rebuilds one frame like
// InitMissionPage, anything else is rejected with UI cue 1. Esc cancels (cue 0).
// While the prompt is active the modal box is re-centred and drawn every frame.
void __attribute__((thiscall)) CChronicleScreen_UpdateDebugMissionJumpModal(CChronicleScreen *self)
{
    uint8_t *inbuf = (uint8_t *)g_pMouseState_5b9cd4;
    if ((g_byte_5ee5cd == 0 || g_byte_5ee4c5 != 0) && g_byte_5ee1ad != 0) { // Enter edge 0x004fc570-0x004fc59f
        if (inbuf[4] == 0) {                                   // 0x004fc5ab CMP byte[ECX+4],BL
            // open the prompt: 0x004fc742-0x004fc765
            CTextInputBuffer_Clear(inbuf);                     // 0x004fc742 (ECX loaded at 0x004fc5a5)
            inbuf[4] = 1;                                      // 0x004fc74e MOV byte[EAX+4],1
            CTextInputBuffer_SetMaxLength(inbuf, 2);           // 0x004fc758
            SoundPlayChannel(g_SoundMgr_5b78c8, 0xb);              // 0x004fc765
        } else {
            int mission = CRT_atoi(*(const char **)(inbuf + 0x18)); // 0x004fc5b4-0x004fc5bf
            if (mission <= 0 || mission >= 25) {               // 0x004fc5c2 JLE, 0x004fc5ca JGE 0x19
                SoundPlayChannel(g_SoundMgr_5b78c8, 1);            // 0x004fc722 (reject cue)
                inbuf[4] = 0;                                  // 0x004fc734
                self->b1c = self->b1d = self->b1e = 0;         // 0x004fc737-0x004fc73d
            } else {
                // accepted 1..24: 0x004fc5d3-0x004fc720, same stores/frame build as InitMissionPage
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);            // 0x004fc5da
                inbuf[4] = 0;                                  // 0x004fc5e4
                g_wCurrentBiomeId = (int16_t)mission;          // 0x004fc5e7 MOV word [0x005bb400],DI
                const int8_t b20v = (int8_t)self->b20;         // 0x004fc5f2 MOVSX EDX,[ESI+0x20]
                void *pageSurf = ((void **)&self->surf144)[(int8_t)self->b29]; // 0x004fc5ee/0x004fc612
                self->missionId = mission;                     // 0x004fc5f6
                self->state = 2;                               // 0x004fc5f8
                self->b23 = 0;                                 // 0x004fc5fc
                self->shutterPos = 0x186;                      // 0x004fc5ff
                self->shutterDir = 0xe2;                       // 0x004fc608 (-30 as int8)
                self->shutterActive = 0;                       // 0x004fc60c
                self->pageIdx = 0;                             // 0x004fc60f
                if (b20v != mission)                           // 0x004fc619 CMP EDX,EDI; JZ 0x004fc624
                    CChronicleScreen_LoadMissionScriptData(self); // 0x004fc61f
                CChronicleScreen_RenderPageContent(self, pageSurf); // 0x004fc627 (PUSH EBP, RET 4)
                for (ChronicleObstacle *n = (ChronicleObstacle *)self->obstacles; n; ) { // 0x004fc62c-0x004fc646
                    ChronicleObstacle *next = n->next;
                    Mem_Free(n);
                    n = next;
                }
                self->obstacles = nullptr;                     // 0x004fc648
                self->b1c = self->b1d = self->b1e = self->b1f = 0; // 0x004fc64e-0x004fc657
                self->b_b4 = 0;                                // 0x004fc65a MOV [ESI+0xb4],EBX (the reply wrote f_b8/+0xb8 here: wrong, no +0xb8 store exists in this window)
                self->cueMs = 0;                               // 0x004fc660
                if ((uint8_t)g_nDrawPage_5b7bd4 > 0) {         // 0x004fc663-0x004fc670
                    CSpriteSurface_BlitTransparentTo(&self->sprites[0], g_pBackBuffer_5fe230); // 0x004fc679
                    ++self->b1c;                               // 0x004fc67e
                }
                if ((int32_t)(int8_t)self->b1e < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fc681-0x004fc68e
                    DD_BLTFAST(g_pBackBuffer_5fe230)(g_pBackBuffer_5fe230, self->d_114, self->d_118,
                        self->sprites[0].surface, &self->d_114, 0x10); // 0x004fc6ad
                    ++self->b1e;                               // 0x004fc6b0
                }
                if ((int32_t)(int8_t)self->b1d < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fc6b3-0x004fc6c7
                    DD_BLTFAST(g_pBackBuffer_5fe230)(g_pBackBuffer_5fe230, self->d_f4, self->d_f8,
                        self->surf144, &self->d_f4, 0x11);     // 0x004fc6e6
                    DD_BLTFAST(g_pBackBuffer_5fe230)(g_pBackBuffer_5fe230, self->d_104, self->d_108,
                        self->surf148, &self->d_104, 0x11);    // 0x004fc706
                }
                CChronicleScreen_AnimateShutterAndRenderOverlay(self, g_pBackBuffer_5fe230); // 0x004fc712
                self->b1c = self->b1d = self->b1e = 0;         // 0x004fc717-0x004fc71d
            }
        }
    }
    if (inbuf[4] != 0) {                                       // 0x004fc76a CMP byte[EDX+4],BL
        if ((g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0) { // Esc edge 0x004fc779-0x004fc79c
            SoundPlayChannel(g_SoundMgr_5b78c8, 0);                // 0x004fc7a5
            inbuf[4] = 0;                                      // 0x004fc7af
            self->b1c = self->b1d = self->b1e = 0;             // 0x004fc7b2-0x004fc7b8
            return;                                            // 0x004fc7bb-0x004fc7c2 (first epilogue)
        }
        // draw the centred prompt box over the backbuffer: 0x004fc7c3-0x004fc8ff
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);      // 0x004fc7cb
        const uint8_t *fontObj = *(const uint8_t **)((const uint8_t *)g_pFontManager_5b7e50 + 8);
        const int f21d = (int)(int8_t)*(const uint8_t *)(fontObj + 0x21d); // 0x004fc7f7
        const int f21e = (int)(int8_t)*(const uint8_t *)(fontObj + 0x21e); // 0x004fc7fe
        int promptW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, (const char *)kStrEnterMissionNumber_56d648) + 10; // 0x004fc7db (ADD EAX,0xa 0x004fc7e6)
        const int32_t w = (int32_t)(int16_t)g_nScreenWidth_5b75e0;     // 0x004fc7e9 MOVSX word
        const int32_t h = (int32_t)(int16_t)g_nScreenHeight_5b7834;    // 0x004fc809 MOVSX word
        RECT box;                                              // stack RECT, dwords 0x004fc814-0x004fc848 (left,top,right,bottom per Ghidra iStack_74/-70/-6c/-68)
        box.left = (w - promptW) >> 1;                         // 0x004fc7f3-0x004fc7f5 SUB/SAR
        box.right = promptW + box.left;                        // 0x004fc807 ADD EAX,ESI
        box.top = (h - (f21d + f21e) * 2) >> 1;                // 0x004fc805/0x004fc810-0x004fc818
        box.bottom = (f21d + f21e) * 2 + box.top;              // 0x004fc823
        uint32_t bltFx[26];
        memset(bltFx, 0, sizeof(bltFx));
        bltFx[0] = 100;                                        // 0x004fc840 DDBLTFX dwSize
        // bltFx[20] (fill colour) stays 0                      0x004fc848 MOV [ESP+0x7c],BL
        DD_BLT(g_pBackBuffer_5fe230)(g_pBackBuffer_5fe230, &box, nullptr, &box, 0x01000400, bltFx); // 0x004fc851 (pDestRect = pSrcRect = &box, pSrcSurf = 0)
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, (char *)kStrEnterMissionNumber_56d648, g_pBackBuffer_5fe230,
            w >> 1, box.top + f21e, 1, 0);                     // 0x004fc884 (x = MOVSX/SAR 0x004fc86b/0x004fc87b)
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, *(char **)(inbuf + 0x18), g_pBackBuffer_5fe230,
            w >> 1, box.top + f21e + f21d, 1, 0);              // 0x004fc8c6 (0x21e+0x21d added 0x004fc8a7-0x004fc8b0)
        const uint32_t colour16 = ConvertColor1555ToNative16Bit(0x3fb8); // 0x004fc8cd MOV ECX,0x3fb8 / 0x004fc8d2
        Draw16BitOutlineBox(g_pBackBuffer_5fe230, (uint16_t)colour16, box, 1); // 0x004fc8cb PUSH 1, 0x004fc8dc-0x004fc8f6 RECT copy, CALL RET 0x14
    }
}
// RE_SELFTEST_SKIP(0x004fc570): (136k s434) the no-Enter-edge path still ends at 0x004fc76a MOV EDX,[0x005b9cd4] + 0x004fc770 CMP byte [EDX+4],BL and g_pMouseState_5b9cd4 is 0 at image start (Ghidra read_memory 0x005b9cd4, this session) -> fault; every Enter arm calls SoundPlayChannel 0x005220f0 with ECX=[0x005b78c8]=0 (0x004fc5da accepted / 0x004fc72a reject / 0x004fc765 open / 0x004fc7a5 Esc), the accepted arm chains LoadMissionScriptData 0x004fbdc0 (VFS skip above; only off when self+0x20 == mission, 0x004fc619) plus RenderPageContent 0x004fbed0 (0x004fc627), and the prompt-box block runs SelectAndLoadFont/GetStringWidth/DrawTextLine on [0x005b7e50], a DD fill Blt CALL [ECX+0x14] (0x004fc851) and Draw16BitOutlineBox 0x00501a00 (0x004fc8ff).
RE_REPLACE_SIG(0x004fc570, CChronicleScreen_UpdateDebugMissionJumpModal, "screens", "a0cde55e00");

// 0x004fbaf0 __thiscall (self in ECX), RET 0, returns AL: 1 when the opening
// blit is finished (10 steps), 0 while it still moves.
int __attribute__((thiscall)) CChronicleScreen_StepOpenTransition(CChronicleScreen *self)
{
    const int32_t w = (int32_t)(int16_t)g_nScreenWidth_5b75e0, h = (int32_t)(int16_t)g_nScreenHeight_5b7834;
    // openRect = the inset box grown 1/10 of the screen per step, clamped
    self->openRect[0] = (int32_t)self->f_c8;                 // 0x004fbb07 (_ftol at 0x005283d0)
    if (self->openRect[0] < 0) self->openRect[0] = 0;        // 0x004fbb0b
    self->openRect[2] = (int32_t)self->f_d0;                 // 0x004fbb1c
    if (self->openRect[2] > w) self->openRect[2] = w;        // 0x004fbb2d
    self->openRect[1] = (int32_t)self->f_d8;                 // 0x004fbb40
    if (self->openRect[1] < 0) self->openRect[1] = 0;        // 0x004fbb48
    self->openRect[3] = (int32_t)self->f_e0;                 // 0x004fbb5d
    if (self->openRect[3] > h) self->openRect[3] = h;        // 0x004fbb6e
    if ((self->openTick += 1) >= 10) {                       // 0x004fbb74-004fbb80
        self->openRect[0] = 0;                               // 0x004fbb82
        self->openRect[2] = w;                               // 0x004fbb91
        self->openRect[1] = 0;                               // 0x004fbb97
        self->openRect[3] = h;                               // 0x004fbba8
        DD_BLT(g_pBackBuffer_5fe230)(g_pBackBuffer_5fe230,
            self->openRect, self->surf14c, g_pScreenRect_5b9e60, 0x01000000, nullptr); // 0x004fbbc8
        self->state = 3;                                     // 0x004fbbcb
        self->b1c = 0;                                       // 0x004fbbcf
        return 1;                                            // 0x004fbbd3
    }
    DD_BLT(g_pBackBuffer_5fe230)(g_pBackBuffer_5fe230,
        self->openRect, self->surf14c, g_pScreenRect_5b9e60, 0x01000000, nullptr); // 0x004fbbf4
    // all four updates read the values from before any of the stores (0x004fbbf7-004fbc4e)
    const float fc4 = self->f_c4, fc8 = self->f_c8, fcc = self->f_cc, fd0 = self->f_d0,
                fd4 = self->f_d4, fd8 = self->f_d8, fdc = self->f_dc, fe0 = self->f_e0;
    self->f_c8 = fc8 - fc4;
    self->f_d0 = fcc + fd0;
    self->f_d8 = fd8 - fd4;
    self->f_e0 = fdc + fe0;
    return 0;
}
RE_REPLACE_SIG(0x004fbaf0, CChronicleScreen_StepOpenTransition, "screens", "568bf157d9");

// 0x004fbc50 __thiscall (self in ECX) + dst surface, RET 4. Draws the shutter
// strip (sprites[5] normally, sprites[6] while it slides) plus the four overlay
// sprites[7..10].
void __attribute__((thiscall)) CChronicleScreen_AnimateShutterAndRenderOverlay(CChronicleScreen *self, void *dstSurface)
{
    CSpriteSurface &sh = self->sprites[5];                   // +0x27c
    if (self->shutterActive == 0) {                          // 0x004fbc5e
        if ((int32_t)(int8_t)self->b1c < (int32_t)(uint8_t)g_nDrawPage_5b7bd4)
            self->b1d = 0;                                   // 0x004fbc70
        if ((int32_t)(int8_t)self->b1d < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) { // 0x004fbc82
            DD_BLT(dstSurface)(dstSurface, &sh.rcDest,
                sh.surface, &sh.rcSrc, 0x1008000, nullptr);   // 0x004fbca7
            ++self->b1d;                                      // 0x004fbcaa
        }
    } else {
        DD_BLT(dstSurface)(dstSurface, &sh.rcDest,
            self->sprites[6].surface, &sh.rcSrc, 0x1008000, nullptr); // 0x004fbcd3
        self->shutterPos = (int16_t)(self->shutterPos + (int16_t)(int8_t)self->shutterDir); // 0x004fbcd6-004fbce4
        bool reversed = false;                                // BL
        if (self->shutterPos >= 0x186) { self->shutterPos = 0x186; reversed = true; } // 0x004fbceb
        if (self->shutterPos <= -15) { self->shutterPos = -15; reversed = true; }     // 0x004fbd02
        if (reversed) {                                       // 0x004fbd16
            self->shutterDir = (uint8_t)-(int8_t)self->shutterDir; // 0x004fbd18/004fbd1e NEG AL
            self->shutterActive = 0;                          // 0x004fbd1a
        }
        const int32_t p = (int32_t)self->shutterPos;
        if (p < 0) {                                          // 0x004fbd2b
            sh.rcDest.top = 0;                                // 0x004fbd32
            sh.rcSrc.top = -p;                                // 0x004fbd3e
        } else {
            sh.rcDest.top = p;                                // 0x004fbd49
            sh.rcSrc.top = 0;                                 // 0x004fbd4f
        }
        sh.rcDest.bottom = sh.height + p;                     // 0x004fbd6e
        self->b1d = 0;                                        // 0x004fbd5f
        self->b1c = 0;                                        // 0x004fbd63
        // SAR ECX,0x1 at 0x004fbd6a has NO CDQ/SUB fixup: it is a plain
        // arithmetic shift (floor), unlike C's truncating / 2 - they differ for
        // negative odd heights. ADD EAX,ECX 0x004fbd6c; the value is stored twice.
        self->d_100 = p + (sh.height >> 1);                   // 0x004fbd74
        self->d_108 = p + (sh.height >> 1);                   // 0x004fbd7a
    }
    for (int i = 7; i < 11; ++i)                              // 0x004fbdb0 the overlay strip
        CSpriteSurface_BlitTransparentTo(&self->sprites[i], dstSurface);
}
RE_REPLACE_SIG(0x004fbc50, CChronicleScreen_AnimateShutterAndRenderOverlay, "screens", "53568bf157");

// 0x004fbdc0 __thiscall (self in ECX), RET 0. Reads "chronicle\mission<n>.scr"-style
// script data for the current mission into self->scriptBuf.
void __attribute__((thiscall)) CChronicleScreen_LoadMissionScriptData(CChronicleScreen *self)
{
    static const void *const kSearchPaths[3] = { (const void *)ADDR_DIR0_559d00,
        (const void *)ADDR_DIR1_559cf8, nullptr };                  // 0x004fbdcb-004fbdd8
    char pathBuf[0x100];                                      // [ESP+0x10] of a 0x110-byte frame
    self->b20 = (uint8_t)self->missionId;                     // 0x004fbde5 MOV AL,[EDI]
    if (self->scriptBuf) Mem_Free(self->scriptBuf);         // 0x004fbdf3 (not nulled here)
    if (self->p13c) Mem_Free(self->p13c);                   // 0x004fbe06
    File_ResolveAssetPath(pathBuf, (const char *)kStrRdataScrubBin_56c938, kSearchPaths,
                          (const void *)g_ExtListBuf_5d49b8);          // 0x004fbe21
    // push order 0x004fbe2c/31/3a/3f: 0x279, 0x56d52c, "rb"(0x5414a4), EDX=pathBuf (last
    // push = first arg); ECX = this = [0x005eaec0] (0x004fbe26) -> (path, mode, fallback, flag)
    void *file = VFS_Open(g_pFileManager_5eaec0, pathBuf,
                                           (const char *)g_StrModeRb_5414a4, (const char *)kStrCareerCppSource_56d52c, 0x279); // 0x004fbe40
    if (!file)                                                // 0x004fbe49
        Explore_FatalErrorExit((const char *)kStrCantFindScrubBin_56d510);     // 0x004fbe50
    // CVirtualFile vtable: +0x0c GetPos, +0x10 Seek(offset,origin), +0x20 Read
    typedef int (__thiscall *SeekFn)(void *, int32_t, int32_t);          // RET 8 (0x004fbe5d)
    typedef int (__thiscall *GetPosFn)(void *);                          // RET 0 (0x004fbe64)
    typedef int (__thiscall *ReadFn)(void *, void *, int32_t, int32_t);  // RET 0xc (0x004fbe8b)
    ((SeekFn)(*(uintptr_t *)(*(uintptr_t *)file + 0x10)))(file, 0, 2);        // SEEK_END
    int32_t size = ((GetPosFn)(*(uintptr_t *)(*(uintptr_t *)file + 0x0c)))(file); // 0x004fbe67
    ((SeekFn)(*(uintptr_t *)(*(uintptr_t *)file + 0x10)))(file, 0, 0);        // SEEK_SET (0x004fbe71)
    self->scriptBuf = CRT_malloc((size_t)size);               // 0x004fbe7d
    int32_t rd = ((ReadFn)(*(uintptr_t *)(*(uintptr_t *)file + 0x20)))(file, self->scriptBuf, 1, size);
    CVirtualFile_NotifyReadCallbacks(file, rd);               // 0x004fbe92
    VFS_CloseFile(g_pFileManager_5eaec0, &file);   // 0x004fbea6
    const uint8_t *s = (const uint8_t *)self->scriptBuf;
    self->scriptHdr04 = *(const uint32_t *)s;                 // 0x004fbea6 [EDI+4]
    self->pageCount = *(const uint32_t *)(s + *(const uint32_t *)(s + 4 + 4 * self->missionId)); // 0x004fbebc
}
RE_REPLACE_SIG(0x004fbdc0, CChronicleScreen_LoadMissionScriptData, "screens", "81ec100100");

