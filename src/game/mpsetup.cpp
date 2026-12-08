// I34 chunk 5 (session 116): M049_reply function 0x0050ff50
// CMultiplayerSetupScreen_Construct integrated into the MP-setup translation unit.
//
// Body re-read from decomp/strat_all.asm 351523..352194 (0x0050ff50..0x0051096a,
// RET 0x8 at 0x0051096a) in THIS session; the Ghidra decompile (fn.py 0x0050ff50,
// size=2589) and the AI audit were cross-checked instruction-by-instruction.
// The audit's four BEHAVIOUR fixes are all confirmed in the asm:
// - 0x00510677 MOV [EBX+0xffffe57c] with EBX=EBP+0x1c58 -> this+0x1d4
//   (m_apszDefaultTeamNames), not 0x11d4.
// - 0x00510680 MOV [EAX+0xfffff3b0] with EAX=EBP+0x1308 -> this+0x6b8
//   (m_aCurrentForts[i].unk_310), not 0xff4.
// - 0x0051068b..95: MOV EAX,[0x005ba2e8]; MOV EDX,[EAX+0xc] -> the +0xc field is a
//   POINTER to the 4 team-name strings (M106 STextStringTable::ppszDefaultTeamNames).
// - 0x005106f5/0x005106fb (after ADD EBX,0x4 at 0x005106d6) -> this+0x10c
//   (m_anFortSelectionType) and this+0x2db8 (m_abSlotKickedPending), not 0x1708/0x2db4
//   (the latter would have clobbered m_pKickedDpidArray).
// One correction the audit missed: the two net-buffer allocations at 0x00510231 and
// 0x00510245 CALL 0x005230f0 (CRT_malloc), NOT 0x00523420 (Mem_Alloc) which the
// reply used; the tracker alloc 0x005105ca and the team-name copy 0x005106bb ARE
// 0x00523420. Frees are 0x00523220 (Mem_Free) in both places - the original mixes
// allocators (font.cpp:2302 precedent).
//
// Struct: M106_reply.txt's CMultiplayerSetupScreen (digest: M049's own copies must
// be replaced by M106's; M106 passes all static_asserts). Sprite regions the ctor
// treats as 4-element stride-0x3c arrays whose M106 names disagree with the ctor's
// bases (0x1f00..0x298b block, 0x25cc, unk_1ca8) are accessed by raw offset through
// spr(); every offset used below was seen in this session's asm.
#include "../core/re.h"

#include <windows.h>
#include <ddraw.h>    // IDirectDrawSurface2 (m_pBriefingSurface)
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "sprite.h"   // CSpriteSurface
#include "strat.h"    // Mem_Alloc / Mem_Free
#include "vfs.h"      // CDaveArchive + CDaveArchive_OpenAndReadDirectory (font.cpp)
#include "containers.h" // CDynArray (dispatcher +0x00, work log 11.54)

#include "mpsetup.h"  // CMultiplayerSetupScreen + helper structs (moved from here in I54)
#include "scriptvm.h" // CScriptVM + rebuilt ctor/dtor/SetEntryPoint/ExecuteSlice (I39; I55 needs the fields)
#include "../data/globals.h"
#include "x87.h"   // M142e: x87_ftol mirrors CALL 0x005283d0


// ---------------------------------------------------------------------------
// Globals and externals (conventions from the call sites read in this session;
// names canonical per dialogs.cpp/menu.cpp/tacmap.cpp usage)
// ---------------------------------------------------------------------------

// static CDaveArchive object for this screen (MOV EDX,0x5b7cf8 at 0x005101e0,
// PUSH 0x5b7cf8 at every SpriteSheet_Load3, MOV ECX,0x5b7cf8 at 0x0051099d)
// asset base name (MOV EDX,0x56ea54 at 0x005101cc) and zero extensions buffer
// (PUSH 0x5d49b8 at 0x005101c0); search dirs written at 0x0051019c..ac (PUSH 0x3
// shifts ESP: array at ESP+0x24 = {0x559d00, 0x559cf8, NULL}) - a LOCAL array in
// Construct (127i-28): the original builds it in stack slots (MOV [ESP+0x28],
// 0x00559d00 at 0x0051019c MOV [ESP+0x28],0x559d00 (slot E-0x10c), [ESP+0x2c] 0x00559cf8 at 0x005101a4, [ESP+0x30] EDI=0
// at 0x005101ac MOV [ESP+0x30],EDI (slot E-0x104), LEA ECX,[ESP+0x24] 0x005101bc, PUSH ECX 0x005101c5), so the
// pointer argument is a stack address; a file-scope static changed the argument
// address CLASS only (diff_emulate 0x0050ff50 call #60: 'S' vs ('str','')),
// values identical.

#define CursorGallery_SetCursorStyle     RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030) // RET 4 (0x005101b0)
#define File_ResolveAssetPath            RE_FUNC(void (__attribute__((fastcall)) *)(char *out_path, const char *name, const void *search_paths, const void *extensions), 0x004d3f90) // RET 8 (0x005101db; M107 digest)
#define CNetWorldSync_GetPlayerNumberBySlot RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x0041ca30) // RET 4 (0x0041ca7d/0x0041ca86), -1 when slot inactive
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // PUSH size; ADD ESP,4 (0x00510229..38)
#define Load8BitMaskImageFromArchive     RE_FUNC(void *(__attribute__((fastcall)) *)(int, void *), 0x00500e80) // ECX=id EDX=archive (0x005105b3..bd); rebuilt in image_util.cpp
#define CDirtyRectTracker_Construct      RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004feb80) // RET 4, returns this (0x005105da)
#define CSpriteSurface_Ctor              RE_FUNC(CSpriteSurface *(__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502ef0) // RET 0, zeroes 0x3c
#define SpriteSheet_Load3                RE_FUNC(int (__attribute__((thiscall)) *)(CSpriteSurface *, int chunkId, uint32_t archive, int scaleFlag), 0x00502f80) // RET 0xc (PUSH flag; PUSH arch; PUSH chunk, 0x00502f80 call sites)
#define CSpriteSurface_BlitTransparentTo RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *, void *target), 0x00503550) // RET 4 (0x00503550 sites)
#define CFontManager_SelectAndLoadFont   RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, uint8_t), 0x004ff140) // RET 4 (0x00510832)
#define QuickSurfaceCreate               RE_FUNC(void *(__attribute__((fastcall)) *)(int w, int h), 0x00500bc0) // ECX=w EDX=h (0x0051091d/0x00510929, CALL 0x00510953)

// raw access to the sprite block (M106 field names disagree with the ctor's array
// strides there; see file header)
static inline CSpriteSurface *spr(CMultiplayerSetupScreen *s, int off) {
    return (CSpriteSurface *)((uint8_t *)s + off);
}

// ===========================================================================
// 0x0050ff50  CMultiplayerSetupScreen_Construct
// __thiscall ECX = 0-byte-initialized object (Mem_Alloc(0x2dc8) by the caller,
// e.g. 0x0050bfc4 in tacmap.cpp and 0x0041b227 per M085 digest), stack args:
//   param_1 = net slot index, -1 = single player / skirmish (0x005101f5 CMP EBX,-1)
//   param_2 = stored verbatim at this+0x2a8c (0x005101b5/0x005101c6)
// returns this in EAX (0x0051095f MOV EAX,EBP), RET 0x8 (0x0051096a).
// Clears the two fort-entry arrays and team strings, constructs 27 CSpriteSurfaces,
// opens the setup .DAV archive (0x005b7cf8) resolving 0x0056ea54, allocates the
// net-kick bookkeeping (CRT_malloc pair), loads all button/box/banner chunks
// (chunk ids 0,4..0x14, 0x17.. stepped by 2, 0x5f..0x6e, 0x6f..0x79), blits the
// single-player-only arrow glyphs, then lays out the briefing window rects
// (single player only) and creates the briefing quick surface.
// ===========================================================================
CMultiplayerSetupScreen *__attribute__((thiscall)) CMultiplayerSetupScreen_Construct(
    CMultiplayerSetupScreen *self, int32_t slotIdx, int32_t unkParam)
{
    // three dword + three first-bytes clear per fort entry (0x0050ff67..0x0050ffb8):
    // dwords at entry+0x308/0x30c/0x310, bytes at entry+0x04/0x104/0x204.
    for (int32_t i = 0; i < 4; i++) {
        SPlayerFortEntry *f = &self->m_aCurrentForts[i];
        f->unk_308 = 0; f->pNext = NULL; f->unk_310 = 0;
        f->szFortName[0] = 0; f->szClassName[0] = 0; f->szFilePath[0] = 0;
    }
    for (int32_t i = 0; i < 4; i++) {
        SPlayerFortEntry *f = &self->m_aDefaultForts[i];
        f->unk_308 = 0; f->pNext = NULL; f->unk_310 = 0;
        f->szFortName[0] = 0; f->szClassName[0] = 0; f->szFilePath[0] = 0;
    }
    for (int32_t i = 0; i < 4; i++)          // 0x0050ffc5
        self->m_aTeamStrings[i].pszCurrent = NULL;

    // CSpriteSurface_Ctor x27, order exactly as 0x0050ffd1..0x0051018d
    static const int16_t kSingleSprites[] = {
        0x1ca8, 0x1ce4, 0x1d20, 0x1d5c, 0x1d98, 0x1dd4, 0x1e10, 0x1e4c, 0x1e88, 0x1ec4,
    };
    for (unsigned k = 0; k < sizeof(kSingleSprites) / sizeof(kSingleSprites[0]); k++)
        CSpriteSurface_Ctor(spr(self, kSingleSprites[k]));
    static const int16_t kArraySprites[] = {   // four stride-0x3c each (0x0051003f..0x00510108)
        0x1f00, 0x1ff0, 0x20e0, 0x21d0, 0x22c0, 0x23b0,
    };
    for (unsigned k = 0; k < sizeof(kArraySprites) / sizeof(kArraySprites[0]); k++)
        for (int32_t i = 0; i < 4; i++)
            CSpriteSurface_Ctor(spr(self, kArraySprites[k]) + i);
    CSpriteSurface_Ctor(spr(self, 0x24a0));   // 0x005100cf
    static const int16_t kArraySprites2[] = { 0x24dc, 0x25cc };
    for (unsigned k = 0; k < sizeof(kArraySprites2) / sizeof(kArraySprites2[0]); k++)
        for (int32_t i = 0; i < 4; i++)
            CSpriteSurface_Ctor(spr(self, kArraySprites2[k]) + i);
    static const int16_t kBorderSprites[] = { 0x26bc, 0x26f8, 0x2734, 0x2770 };
    for (unsigned k = 0; k < sizeof(kBorderSprites) / sizeof(kBorderSprites[0]); k++)
        CSpriteSurface_Ctor(spr(self, kBorderSprites[k]));
    for (int32_t i = 0; i < 4; i++)           // 0x00510136..0x00510164
        CSpriteSurface_Ctor(spr(self, 0x27ac) + i);
    for (int32_t i = 0; i < 4; i++)
        CSpriteSurface_Ctor(spr(self, 0x289c) + i);
    CSpriteSurface_Ctor(spr(self, 0x298c));
    CSpriteSurface_Ctor(spr(self, 0x29c8));
    CSpriteSurface_Ctor(spr(self, 0x2a04));
    CSpriteSurface_Ctor(spr(self, 0x2a40));

    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3); // 0x00510192..b0
    self->m_nUnkParam2a8c = unkParam;         // 0x005101b5 MOV EAX,[ESP+0x138]; 0x005101c6
    self->m_bBandwidthWarningShown = 0;       // 0x005101d5

    char archivePath[256];                    // out buffer at ESP+0x30 (0x005101d1)
    const void *dirs[3] = { ADDR_DIR0_559d00, ADDR_DIR1_559cf8, 0 };  // 0x0051019c..ac
    File_ResolveAssetPath(archivePath, kStr_56ea54,
                          dirs, g_ExtListBuf_5d49b8); // 0x005101db
    CDaveArchive_OpenAndReadDirectory(archivePath, kSetupScreenArchive); // 0x005101e9

    if (slotIdx == -1) {                      // 0x005101f5
        self->m_nLocalPlayerSlot = 0;
        self->m_bIsSinglePlayer = 1;
        self->m_nDropdownSlotIndex = 0;
        self->m_pKickedDpidArray = NULL;
    } else {                                  // 0x00510213
        self->m_nLocalPlayerSlot =
            CNetWorldSync_GetPlayerNumberBySlot(g_NetSession_574644, slotIdx);
        self->m_bIsSinglePlayer = 0;
        self->m_nDropdownSlotIndex = (int8_t)slotIdx; // 0x0051022b MOV byte [EBP+0x1d1],BL
        // 6-dword header + 4-dword payload pair, BOTH with CRT_malloc 0x005230f0
        // (0x00510231/0x00510245; the reply's Mem_Alloc was the wrong allocator).
        uint32_t *pBuf = (uint32_t *)CRT_malloc(0x18);
        if (pBuf == NULL) {
            pBuf = NULL;
        } else {
            uint32_t *pSub = (uint32_t *)CRT_malloc(0x10);
            pBuf[0] = (uint32_t)(uintptr_t)pSub;   // 0x0051024f MOV [ESI],EAX
            if (pSub == NULL) {                    // 0x0051024d..51
                Mem_Free(pBuf);                  // 0x00510254
                pBuf = NULL;
            } else {                               // 0x00510260..82
                pBuf[1] = 0;
                pBuf[2] = 4;
                pBuf[3] = 4;
                pBuf[4] = 4;
                pBuf[5] = 1;
                pSub[0] = 0;
                pSub[1] = 0;
                pSub[2] = 0;
                pSub[3] = 0;
            }
        }
        self->m_pKickedDpidArray = pBuf;      // 0x00510285
    }

    // 14 fixed chunk loads, 0x00502f80 (thiscall ECX=surf; PUSH 0, arch, chunk)
    static const struct { int16_t off; int16_t chunk; } kFixedLoads[] = {
        { 0x1ca8, 0x00 }, { 0x1ce4, 0x04 }, { 0x1d20, 0x06 }, { 0x1d5c, 0x08 },
        { 0x1d98, 0x0a }, { 0x1dd4, 0x0c }, { 0x1e10, 0x0e }, { 0x1e4c, 0x10 },
        { 0x1e88, 0x12 }, { 0x1ec4, 0x14 },
        { 0x26bc, 0x73 }, { 0x26f8, 0x75 }, { 0x2734, 0x6f }, { 0x2770, 0x71 },
    };
    for (unsigned k = 0; k < sizeof(kFixedLoads) / sizeof(kFixedLoads[0]); k++)
        SpriteSheet_Load3(spr(self, kFixedLoads[k].off), kFixedLoads[k].chunk,
                          (uint32_t)(uintptr_t)kSetupScreenArchive, 0);

    // per-slot loop 0x0051039f..0x0051046f: chunkId 0x17 + i*0x12, stepped by 2,
    // in the order NameBox, FortClassBox, FortNameBox, 0x23b0-block, [0x24a0 when
    // i == m_nLocalPlayerSlot], 0x21d0-block, 0x22c0-block, TeamBox, 0x25cc-block.
    // The array base is m_asprFortClassBox (EBX); the first load is EBX-0xf0.
    for (int32_t i = 0, chunkId = 0x17; i < 4; i++) {
        CSpriteSurface *box = spr(self, 0x1ff0) + i;
        SpriteSheet_Load3(box - 4, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        SpriteSheet_Load3(box, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        SpriteSheet_Load3(box + 4, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        SpriteSheet_Load3(spr(self, 0x23b0) + i, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        if (i == self->m_nLocalPlayerSlot) {  // 0x005103f6 CMP EDI,EAX
            SpriteSheet_Load3(spr(self, 0x24a0), chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        }
        chunkId += 2;
        SpriteSheet_Load3(spr(self, 0x21d0) + i, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        SpriteSheet_Load3(spr(self, 0x22c0) + i, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        SpriteSheet_Load3(spr(self, 0x24dc) + i, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;
        SpriteSheet_Load3(spr(self, 0x25cc) + i, chunkId, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        chunkId += 2;                         // 0x00510465 (9th step; total +0x12/iter)
    }

    if (self->m_bIsSinglePlayer != 0) {       // 0x00510475
        SpriteSheet_Load3(spr(self, 0x29c8), 2, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        SpriteSheet_Load3(spr(self, 0x298c), 1, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        SpriteSheet_Load3(spr(self, 0x2a04), 0x77, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        SpriteSheet_Load3(spr(self, 0x2a40), 0x79, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
        // six blits onto the surface at 0x1ca8, order 29c8, 298c, 25cc[0..3]
        // (0x005104d5, 0x005104e3, 0x005104f1..0x00510534)
        CSpriteSurface_BlitTransparentTo(spr(self, 0x29c8), spr(self, 0x1ca8)->surface);
        CSpriteSurface_BlitTransparentTo(spr(self, 0x298c), spr(self, 0x1ca8)->surface);
        for (int32_t k = 0; k < 4; k++)
            CSpriteSurface_BlitTransparentTo(spr(self, 0x25cc) + k, spr(self, 0x1ca8)->surface);
    } else {                                  // 0x0051053b
        CSpriteSurface_BlitTransparentTo(spr(self, 0x25cc), spr(self, 0x1ca8)->surface);
    }

    for (int32_t i = 0, chunk = 0x5f; i < 4; i++, chunk += 2)  // 0x0051054f..
        SpriteSheet_Load3(spr(self, 0x27ac) + i, chunk, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);
    for (int32_t i = 0, chunk = 0x67; i < 4; i++, chunk += 2)
        SpriteSheet_Load3(spr(self, 0x289c) + i, chunk, (uint32_t)(uintptr_t)kSetupScreenArchive, 0);

    *(void **)((uint8_t *)self + 0x284) =     // M106 unk_0281 field; 0x005105bd
        Load8BitMaskImageFromArchive(0x15, (void *)kSetupScreenArchive);

    {   // dirty tracker, 0x005105c2..e3
        void *mem = Mem_Alloc(0x10);
        self->m_pDirtyRectTracker = (mem != NULL) ? CDirtyRectTracker_Construct(mem, 0x1e) : NULL;
    }

    CSpriteSurface_BlitTransparentTo(spr(self, 0x24a0), spr(self, 0x1ca8)->surface); // 0x005105e9

    self->m_uExitSubState = 1;                // 0x005105fb
    self->m_pHighlightSprite = NULL;          // 0x00510602
    self->m_pActiveDropdown = NULL;           // 0x00510608
    self->m_ppDropdownStrings = NULL;         // 0x0051060e
    self->m_bCursorBlinkVisible = 1;          // 0x00510614
    self->m_pBriefingSurface = NULL;          // 0x00510620
    self->m_nActivePlayerCount = 1;           // 0x00510626
    self->m_nObjectiveCount = 6;              // 0x0051063e
    self->m_nObjectiveIndex = 0;              // 0x00510645

    // per-slot init loop 0x0051066e..0x00510726 (the four audit-critical stores)
    const char **teamNames =              // value of STextStringTable::ppszDefaultTeamNames
        *(const char ***)((uint8_t *)g_pMenuTooltipStrings_5ba2e8 + 0x0c); // 0x0051068b..95
    for (int32_t i = 0; i < 4; i++) {
        self->m_apChatEdits[i] = NULL;        // 0x00510672 [EBX-0x10]
        self->m_apNameEdits[i] = NULL;        // 0x00510675 [EBX]
        self->m_apszDefaultTeamNames[i] = NULL; // 0x00510677 [EBX-0x1a84]
        self->m_apTeamEdits[i] = NULL;        // 0x0051067d [EBX+0x10]
        self->m_aCurrentForts[i].unk_310 = 0; // 0x00510680 (0x6b8+i*0x314)
        self->m_aDefaultForts[i].unk_310 = 0; // 0x00510686 (0x1308+i*0x314)
        self->m_aTeamStrings[i].pszSaved =
            (char *)(uintptr_t)i;             // 0x00510688 MOV [ESI+4],i (quirk)
        if (self->m_aTeamStrings[i].pszCurrent != NULL) { // 0x0051069e..ab
            Mem_Free(self->m_aTeamStrings[i].pszCurrent);
            self->m_aTeamStrings[i].pszCurrent = NULL;
        }
        const char *srcName = teamNames[i];   // 0x00510695
        size_t len = strlen(srcName) + 1;     // 0x005106b6 SCASB
        self->m_aTeamStrings[i].pszCurrent = (char *)Mem_Alloc(len); // 0x005106bb
        memcpy(self->m_aTeamStrings[i].pszCurrent, srcName, len); // 0x005106e2 MOVSD
        self->m_anFortSelectionType[i] = 0;   // 0x005106f5 (0x10c+i*4)
        self->m_abSlotKickedPending[i] = 0;   // 0x005106fb (0x2db8+i*4)
        self->m_abTeamLocked[i] = 0;          // 0x00510712 byte [i+EBP+0x1cb]
    }

    for (int32_t i = 0; i < 13; i++) {        // 0x00510737
        self->m_anValleyScrollOffset[i] = 0;
        self->m_anValleySelectedMission[i] = 0;
        self->m_anValleyMissionCount[i] = 0;
    }

    if (self->m_bIsSinglePlayer != 0) {       // 0x00510747..0x00510958
        self->m_nMissionListY = 99;                 // 0x00510755
        self->m_nMissionListX = 0x16c;              // 0x0051075f
        *(int32_t *)&self->unk_0320[0x00] = 0x267;  // 0x320 (0x00510769)
        *(int32_t *)&self->unk_0320[0x04] = 0x0df;  // 0x324 (0x00510778)
        *(int32_t *)&self->unk_0320[0x0c] = 0x104;  // 0x32c (0x00510773/782)
        *(int32_t *)&self->unk_0320[0x08] = self->m_nMissionListX;        // 0x328 (0x00510790)
        *(int32_t *)&self->unk_0320[0x10] = *(int32_t *)&self->unk_0320[0x00]; // 0x330 (0x0051079c)
        *(int32_t *)&self->unk_0320[0x14] = 0x154;  // 0x334 (0x005107a7)
        self->m_rcBriefingScreenDst.top = 0x104;    // 0x005107ad
        self->m_rcBriefingScreenDst.left =
            *(int32_t *)&self->unk_0320[0x08];      // 0x005107b9 (0x328)
        self->m_rcBriefingScreenDst.right =
            *(int32_t *)&self->unk_0320[0x10] - 0xf;// 0x005107c5 (0x330-0xf)
        self->m_rcBriefingScreenDst.bottom = 0x154; // 0x005107ce
        self->m_rcBriefingSurface.top = 0;          // 0x005107d6
        self->m_rcBriefingSurface.left = 0;         // 0x005107dc
        self->m_rcBriefingViewport.left = 0;        // 0x005107f0
        self->m_rcBriefingSurface.right =
            self->m_rcBriefingScreenDst.right - self->m_rcBriefingScreenDst.left; // 0x005107ee
        self->m_rcBriefingSurface.bottom = 300;     // 0x005107fc (0x12c)
        self->m_rcBriefingViewport.top = 0;         // 0x00510806
        self->m_rcBriefingViewport.right =
            self->m_rcBriefingSurface.right;        // 0x00510820
        self->m_rcBriefingViewport.bottom =
            self->m_rcBriefingScreenDst.bottom - self->m_rcBriefingScreenDst.top; // 0x0051081e

        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7); // PUSH 7 at 0x0051078e
        // glyph line height: signed byte at (font record = *(void**)(g+8)) + 0x21d,
        // loaded with MOVSX (0x00510850) and divided with CDQ/IDIV (0x00510857-8).
        void *fontRec = *(void **)((uint8_t *)g_pFontManager_5b7e50 + 8);
        int32_t fontH = (int32_t)(int8_t)*(char *)((uint8_t *)fontRec + 0x21d);
        self->m_bMissionCanScrollUp = 0;            // 0x0051085a
        self->m_nVisibleMissionRows =
            (*(int32_t *)&self->unk_0320[0x04] - self->m_nMissionListY) / fontH; // 0x324-0x31c
        self->m_nLastSelectedMission = -1;          // 0x00510870
        self->m_nLastValleyIndex = -1;              // 0x00510876
        self->m_bMissionCanScrollDown =
            (self->m_anValleyMissionCount[0] > self->m_nVisibleMissionRows) ? 1 : 0; // 0x0051087c

        int32_t padW = spr(self, 0x2a04)->height;   // [EBP+0x2a2c] 0x00510890
        int32_t padH = spr(self, 0x2a04)->width;    // [EBP+0x2a28] 0x005108a7

        self->m_rcMissionScrollUp.top = self->m_nMissionListY + 10;      // 0x33c
        self->m_rcMissionScrollUp.bottom = self->m_rcMissionScrollUp.top + padW; // 0x344
        self->m_rcMissionScrollDown.bottom = *(int32_t *)&self->unk_0320[0x04] - 10; // 0x364
        self->m_rcMissionScrollDown.top = self->m_rcMissionScrollDown.bottom - padW; // 0x35c
        self->m_rcMissionScrollUp.right = *(int32_t *)&self->unk_0320[0x00];   // 0x340
        self->m_rcMissionScrollDown.right = *(int32_t *)&self->unk_0320[0x00]; // 0x360
        self->m_rcBriefingScrollUp.left = self->m_rcBriefingScreenDst.right;   // 0x348
        self->m_rcBriefingScrollDown.left = self->m_rcBriefingScreenDst.right; // 0x368
        self->m_rcMissionScrollUp.left = *(int32_t *)&self->unk_0320[0x00] - padH; // 0x338
        self->m_rcMissionScrollDown.left = *(int32_t *)&self->unk_0320[0x00] - padH; // 0x358
        self->m_rcBriefingScrollDown.bottom = self->m_rcBriefingScreenDst.bottom; // 0x374
        self->m_rcBriefingScrollUp.top = self->m_rcBriefingScreenDst.top;    // 0x34c
        self->m_rcBriefingScrollUp.right = padH + self->m_rcBriefingScreenDst.right; // 0x350
        self->m_rcBriefingScrollDown.right = padH + self->m_rcBriefingScreenDst.right; // 0x370
        self->m_rcBriefingScrollDown.top = self->m_rcBriefingScreenDst.bottom - padW; // 0x36c
        self->m_rcBriefingScrollUp.bottom = self->m_rcBriefingScreenDst.top + padW;   // 0x354

        CSpriteSurface *arrow = spr(self, 0x2a04);  // 0x0051092f LEA EAX,[EBP+0x2a04]
        self->m_pMissionScrollUpSprite = arrow;     // 0x0051093b
        self->m_pMissionScrollDownSprite = arrow;   // 0x00510941
        self->m_pBriefingScrollUpSprite = arrow;    // 0x00510947
        self->m_pBriefingScrollDownSprite = arrow;  // 0x0051094d

        self->m_pBriefingSurface = (IDirectDrawSurface2 *)
            QuickSurfaceCreate(self->m_rcBriefingSurface.right,
                               self->m_rcBriefingSurface.bottom); // 0x00510953
    }

    return self;
}
RE_REPLACE_SIG(0x0050ff50, CMultiplayerSetupScreen_Construct, "mpsetup", "81ec200100");

// ---------------------------------------------------------------------------
// I34 chunk 12 (session 117): 0x00510970 CMultiplayerSetupScreen_Destruct.
// Macros whose conventions were checked at the call sites in 0x00510970's own asm
// this session (no ADD ESP after each CALL -> RET 0; ECX = object -> thiscall).
// ---------------------------------------------------------------------------
#define CSpriteSurface_Dtor            RE_FUNC(void (__attribute__((thiscall)) *)(CSpriteSurface *), 0x00502f30) // RET 0 (0x00510acc loop); dialogs.cpp:124 canonical
#define CDirtyRectTracker_Destruct     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fec50)           // RET 0 (0x005109cc); rebuilt in font.cpp:906
#define CMultiLineTextEdit_Dtor        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00404cb0)           // RET 0 (0x00510a22)
#define CSingleLineTextEdit_Dtor       RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405330)           // RET 0 (0x00510a3b/0x00510a54); dialogs.cpp:797 canonical
#define CMultiplayerDropdownMenu_Dtor  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00518940)           // RET 0 (0x005109ec)
#define FreePointerIfNonNull           RE_FUNC(void (__attribute__((thiscall)) *)(void **), 0x00508ce0)          // RET 0 (0x00510c97); rebuilt in menu.cpp:5392

// ===========================================================================
// 0x00510970  CMultiplayerSetupScreen_Destruct
// __thiscall ECX = self, RET 0 (0x00510ca6). Body re-read from
// decomp/strat_all.asm this session (0x00510970..0x00510ca6, size 823).
// Frees the CRT_malloc'd kick-DPID pair (0x2db4: [0] and the pair itself, both
// via Mem_Free 0x00523220 - original mixes allocators, ctor 0x00510231/45),
// the setup archive's loaded chunks (ECX=0x5b7cf8, 0x004fe570), the hit mask
// (0x284), tracker (0x1c98, dtor 0x004fec50) and dropdown (0x1c9c, dtor
// 0x00518940), then one 4-iteration loop (EDI = self+0x1c58 stepping 4):
// chat edits 0x1c48[i] (dtor 0x00404cb0), name edits 0x1c58[i] and team edits
// 0x1c68[i] (both 0x00405330), and m_ppDropdownStrings[i] (the asm's
// 0xffffe3a8-self LEA trick lands exactly on base+4i, 0x00510a6f..76), then the
// string array itself, the briefing surface Release (CALL [EDX+0x8], 0x00510abd),
// all 41 CSpriteSurfaces via 0x00502f30 in the exact asm order below, and the 4
// team-name strings via FreePointerIfNonNull 0x00508ce0 (0x00510c87 loop,
// ESI=0x1c98 SUB 8: &m_aTeamStrings[3..0].pszCurrent; leaves them dangling, as
// the original does).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_Destruct(CMultiplayerSetupScreen *self)
{
    void *pKick = self->m_pKickedDpidArray;   // 0x00510978 MOV ESI,[EBX+0x2db4]
    if (pKick) {
        if (*(void **)pKick)                  // 0x00510985 MOV EAX,[ESI]
            Mem_Free(*(void **)pKick);      // 0x0051098c CALL 0x00523220
        Mem_Free(pKick);                    // 0x00510995 CALL 0x00523220
    }

    // 0x0051099d MOV ECX,0x5b7cf8; CALL 0x004fe570 (rebuilt in font.cpp)
    CDaveArchive_FreeAllLoadedChunks(kSetupScreenArchive);

    if (*(void **)((uint8_t *)self + 0x284)) {          // 0x005109a7 (ctor 0x005105bd store)
        Mem_Free(*(void **)((uint8_t *)self + 0x284)); // 0x005109b2
        *(void **)((uint8_t *)self + 0x284) = NULL;      // 0x005109ba
    }

    if (self->m_pDirtyRectTracker) {                    // 0x005109c0
        CDirtyRectTracker_Destruct(self->m_pDirtyRectTracker); // 0x005109cc ECX
        Mem_Free(self->m_pDirtyRectTracker);          // 0x005109d2
        self->m_pDirtyRectTracker = NULL;               // 0x005109da
    }
    if (self->m_pActiveDropdown) {                      // 0x005109e0
        CMultiplayerDropdownMenu_Dtor(self->m_pActiveDropdown); // 0x005109ec ECX
        Mem_Free(self->m_pActiveDropdown);            // 0x005109f2
        self->m_pActiveDropdown = NULL;                 // 0x005109fa
    }

    for (int32_t i = 0; i < 4; i++) {   // 0x00510a05 EDI=self+0x1c58; 0x00510a8d ADD EDI,4; count 4
        if (self->m_apChatEdits[i]) {                   // [EDI-0x10] 0x00510a19
            CMultiLineTextEdit_Dtor(self->m_apChatEdits[i]);  // 0x00404cb0 ECX (0x00510a22)
            Mem_Free(self->m_apChatEdits[i]);         // 0x00510a28
            self->m_apChatEdits[i] = NULL;              // 0x00510a30
        }
        if (self->m_apNameEdits[i]) {                   // [EDI] 0x00510a33
            CSingleLineTextEdit_Dtor(self->m_apNameEdits[i]); // 0x00405330 ECX (0x00510a3b)
            Mem_Free(self->m_apNameEdits[i]);         // 0x00510a41
            self->m_apNameEdits[i] = NULL;              // 0x00510a49
        }
        if (self->m_apTeamEdits[i]) {                   // [EDI+0x10] 0x00510a4b
            CSingleLineTextEdit_Dtor(self->m_apTeamEdits[i]); // 0x00405330 ECX (0x00510a54)
            Mem_Free(self->m_apTeamEdits[i]);         // 0x00510a5a
            self->m_apTeamEdits[i] = NULL;              // 0x00510a62
        }
        // 0x00510a65: base=[self+0x25c]; ESI=(0xffffe3a8-self)+EDI+base = base+4i
        if (self->m_ppDropdownStrings && self->m_ppDropdownStrings[i]) {
            Mem_Free(self->m_ppDropdownStrings[i]);   // 0x00510a7f
            self->m_ppDropdownStrings[i] = NULL;        // 0x00510a87
        }
    }
    if (self->m_ppDropdownStrings) {                    // 0x00510a97
        Mem_Free(self->m_ppDropdownStrings);          // 0x00510aa2
        self->m_ppDropdownStrings = NULL;               // 0x00510aaa
    }

    if (self->m_pBriefingSurface) {                     // 0x00510ab0
        self->m_pBriefingSurface->Release();            // 0x00510abd CALL [EDX+0x8]
        self->m_pBriefingSurface = NULL;                // 0x00510ac0
    }

    // CSpriteSurface dtors (0x00502f30), exact asm order 0x00510ac6..0x00510c82:
    CSpriteSurface_Dtor(spr(self, 0x2a40));
    CSpriteSurface_Dtor(spr(self, 0x2a04));
    CSpriteSurface_Dtor(spr(self, 0x29c8));
    CSpriteSurface_Dtor(spr(self, 0x298c));
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x289c) + i); // 0x00510af2 loop
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x27ac) + i); // 0x00510b0a
    CSpriteSurface_Dtor(spr(self, 0x2770));
    CSpriteSurface_Dtor(spr(self, 0x2734));
    CSpriteSurface_Dtor(spr(self, 0x26f8));
    CSpriteSurface_Dtor(spr(self, 0x26bc));
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x25cc) + i); // 0x00510b4e
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x24dc) + i); // 0x00510b66
    CSpriteSurface_Dtor(spr(self, 0x24a0));
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x23b0) + i); // 0x00510b89 (from 0x24a0)
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x22c0) + i); // 0x00510ba1
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x21d0) + i); // 0x00510bb9
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x20e0) + i); // 0x00510bd1
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x1ff0) + i); // 0x00510be9
    for (int32_t i = 3; i >= 0; i--) CSpriteSurface_Dtor(spr(self, 0x1f00) + i); // 0x00510c01
    CSpriteSurface_Dtor(spr(self, 0x1ec4));
    CSpriteSurface_Dtor(spr(self, 0x1e88));
    CSpriteSurface_Dtor(spr(self, 0x1e4c));
    CSpriteSurface_Dtor(spr(self, 0x1e10));
    CSpriteSurface_Dtor(spr(self, 0x1dd4));
    CSpriteSurface_Dtor(spr(self, 0x1d98));
    CSpriteSurface_Dtor(spr(self, 0x1d5c));
    CSpriteSurface_Dtor(spr(self, 0x1d20));
    CSpriteSurface_Dtor(spr(self, 0x1ce4));
    CSpriteSurface_Dtor(spr(self, 0x1ca8));

    for (int32_t i = 3; i >= 0; i--)    // 0x00510c87: ESI=self+0x1c98, 4x SUB 8 -> pszCurrent fields
        FreePointerIfNonNull((void **)&self->m_aTeamStrings[i].pszCurrent);
}
RE_REPLACE_SIG(0x00510970, CMultiplayerSetupScreen_Destruct, "mpsetup", "83ec08538b");

// ---------------------------------------------------------------------------
// I34 chunk 13 (session 117): 0x00510cb0 CMultiplayerSetupScreen_UpdateAndRender.
// Macros: conventions taken from THIS function's call sites (asm 0x00510cb0..
// 0x00510e84 read this session; no ADD ESP after CALL -> RET 0; PUSH n + CALL
// + no ADD ESP -> callee RETs the pushed bytes). Tooltip/menu/frame names as in
// menu.cpp (I22) and dialogs.cpp; the tooltip, ResetState, RenderMainMenuScreen,
// ResetAllMainMenuButtons, FM_IsLeftDown and AddDirtyRect targets are already
// rebuilt there, we call through their original addresses.
// ---------------------------------------------------------------------------

#define FM_IsLeftDown                     RE_FUNC(int (__cdecl *)(void), 0x004e1730)                     // dialogs.cpp:788; rebuilt fastmouse.cpp
#define Tooltip_DestroyHover              RE_FUNC(void (__cdecl *)(void), 0x004e90a0)                    // menu.cpp:2516 cdecl RET 0 (0x00510e5f)
#define Tooltip_UpdateHover               RE_FUNC(int (__attribute__((fastcall)) *)(int32_t itemId, int32_t forceHide, const char *text, const void *bounds), 0x004e90d0) // menu.cpp:2531 RET 8 (0x00510da3: ECX=itemId, EDX=down, PUSH mask, PUSH 0)
#define CMainMenuBackground_ResetState    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00508fb0) // RET 0 (0x00510e7d); rebuilt menu.cpp:5447
#define RenderMainMenuScreen              RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00509350) // RET 0 (0x00510e88/0x00510e52); rebuilt menu.cpp:5795
#define ResetAllMainMenuButtons           RE_FUNC(void (__cdecl *)(void), 0x00509f80)                    // bare CALL (0x00510e47); rebuilt menu.cpp:6169
#define CDirtyRectTracker_AddDirtyRect    RE_FUNC(void (__attribute__((thiscall)) *)(void *, RECT *, uint8_t, const void *), 0x004fed10) // RET 0xc (0x00510dfa PUSH x3, no adjust); rebuilt font.cpp:960
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)  // // 0x00510fda PUSH 4; ADD ESP,0x10
// CMultiplayerLobbySavedState_SaveFromScreen 0x00518f50 RE_FUNC macro dropped in
// I55 chunk 3/6: rebuilt below in this TU; the 0x00510e6b site is a direct call.
#define CNetWorldSyncManager_SetCallbacks RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *, void *, void *), 0x0041c990) // RET 0x10 (0x00510ead, 4x PUSH NULL)
#define CNetPlayerTable_FindSlotByDPID    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const void *), 0x00406310) // ECX=pNetMgr+4, arg=&pNetMgr[0x2c], RET 4 (0x00510ed8)
#define NetOpcodeTable_Initialize         RE_FUNC(void (__cdecl *)(void), 0x00407520)                    // bare CALL (0x00510f71)
#define CNetPacketDispatcher_DestroyAllHandlers     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004133d0) // RET 0 (0x00510fc6)
#define CNetPacketDispatcher_InstantiateAllHandlers RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00413360) // RET 0 (0x00510fe4)
// M127d-4: comparator 0x00407850 rebuilt in d3dapp.cpp, called by name (no hook:
// check_hooks.py rule (a); the raw-literal sites at 0x00510fd1/0x005179f0 now pass this).
int __cdecl CNetHandlerEntry_Compare(const void *a, const void *b);
#define CNetPacketDispatcher_BinarySearchHandlerByOpcode RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00410fb0) // RET 4 (0x00511036)
// NOTE the audit and the reply both pass pNetMgr as 'this' here: the asm instead
// calls with ECX = [handler+8] (or NULL when the lookup found nothing, the JZ at
// 0x0051103d/branch at 0x00511044) and pNetMgr + pkt as the two stack args
// (0x0051104c..54: PUSH pkt, PUSH *manager, CALL 0x0040b220 with no adjust -> RET 8).
#define CNetLobbySync_SendSetting_37      RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, const void *), 0x0040b220) // RET 8 (0x00511054)
// sibling screen methods (all thiscall ECX=self; RET 0 unless noted)
#define CMultiplayerSetupScreen_InitializeControlsAndPlayers      RE_FUNC(void (__attribute__((thiscall)) *)(CMultiplayerSetupScreen *), 0x005110a0) // 0x00510cd8
#define CMultiplayerSetupScreen_StepOpenTransition                RE_FUNC(uint8_t (__attribute__((thiscall)) *)(CMultiplayerSetupScreen *), 0x00511970) // 0x00510cee TEST AL,AL - ONLY AL: the 1998 epilogues write AL alone (0x00511a64 MOV AL,0x1 after CALL 0x004e7030, 0x00511ac9 XOR AL,AL after the Blt CALL [ECX+0x14]) and leave the upper EAX as callee residue (M144-13: an int return here would test bits 8..31 too)
// InitNetworkSyncAndCallbacks 0x005177a0 / TickNetworkLobbySync 0x00517a80 macros
// dropped in I55: rebuilt below in this TU, the call sites are direct calls now.
#define CMultiplayerSetupScreen_HitTestMaskAtCursor               RE_FUNC(void (__attribute__((thiscall)) *)(CMultiplayerSetupScreen *), 0x00511bf0) // 0x00510d3a
#define CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners  RE_FUNC(void (__attribute__((thiscall)) *)(CMultiplayerSetupScreen *), 0x00511af0) // 0x00510d41

// ===========================================================================
// 0x00510cb0  CMultiplayerSetupScreen_UpdateAndRender
// __thiscall ECX = self, RET 0 (0x00511084). Master state machine over the byte
// at this+0x1bc (MOVSX, switch table 0x00511088, states > 4 return; body
// re-read from decomp/strat_all.asm this session, 0x00510cb0..0x00511084,
// size 981). The audit's two BEHAVIOUR fixes are CONFIRMED in the asm: the slot
// is [pNetMgr+0x30] (0x00510ec1, read before ADD ESI,0x4; the DPID field is
// pNetMgr+0x2c at 0x00510ecb, stored at 0x00510edf/[reloaded 0x00510f15]) and
// the 12-byte packet starts at ESP+0x1c (0x0051104c) with payload bytes at
// ESP+0x20..0x27 = pkt[4..11] (0x00510f26..0x00510f6a; pkt[0..3] is never
// written by the original - it copies the whole 12 bytes back out of its frame
// at 0x00511059..70). One further correction beyond the audit (see the macro
// comment above): CNetLobbySync_SendSetting_37's 'this' is [handler+8], not the
// manager object. g_mainMenuSel_5bd504 = 0 runs on EVERY state-0 path (all the
// J* to 0x00511073), not on the other states (they jump to 0x0051107d).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_UpdateAndRender(CMultiplayerSetupScreen *self)
{
    switch ((int8_t)self->m_uExitSubState) {      // 0x00510cb8 MOVSX + CMP 4 / JA -> ret
    case 0: {
        Tooltip_DestroyHover();                   // 0x00510e5f CALL 0x004e90a0
        CMultiplayerLobbySavedState_SaveFromScreen((CMultiplayerLobbySavedState *)g_pLobbySavedState_5b7e44, self); // 0x00510e64..6b
        self->m_uExitSubState = 1;                // 0x00510e70
        CMainMenuBackground_ResetState(g_pMenuBg_5bc4ac); // 0x00510e77
        RenderMainMenuScreen(g_pBackBufferSurf2_5fe230);    // 0x00510e82

        if (self->m_bIsSinglePlayer == 0) {       // 0x00510e8d MOV AL,[EBX+0x1d0]; JNZ -> 0x00511073
            if (g_NetSession_574644 != NULL) {  // 0x00510e9b
                CNetWorldSyncManager_SetCallbacks(g_NetSession_574644, NULL, NULL, NULL, NULL); // 0x00510ea9..ad
                if (g_NetSession_574644 != NULL) {    // 0x00510eb2 (global re-read)
                    uint8_t *pNetMgr = (uint8_t *)*(void **)g_NetSession_574644; // 0x00510ebf
                    int32_t slot = *(int32_t *)(pNetMgr + 0x30);      // 0x00510ec1 (before ADD ESI,4)
                    if (slot < 0) {                                  // 0x00510ec9 JGE
                        if (*(int32_t *)(pNetMgr + 0x2c) != 0) {      // 0x00510ecb (ESI=pNetMgr+4: +0x28)
                            slot = CNetPlayerTable_FindSlotByDPID(pNetMgr + 4, pNetMgr + 0x2c); // 0x00510ed8
                            *(int32_t *)(pNetMgr + 0x30) = slot;      // 0x00510edf ([ESI+0x2c])
                            if (slot >= 0) {                          // 0x00510ee2 JL
                                uint32_t mask = g_PeerSlotClearMask_5423b8[slot]; // 0x00510ee4
                                g_5745b4 &= mask;                 // 0x00510eeb..0f0f
                                g_5745b8 &= mask;
                                g_5745bc &= mask;
                            }
                        }
                        slot = *(int32_t *)(pNetMgr + 0x30);          // 0x00510f15
                    }

                    if (slot == 0) {              // 0x00510f1a JNZ -> 0x00511073
                        // 12-byte host-settings packet; the original leaves pkt[0..3]
                        // unwritten (frame residue) and copies all 12 bytes back out.
                        uint8_t pkt[12];
                        pkt[4]  = (uint8_t)self->m_nValleyIndex;                  // 0x00510f20/26 [EBX+0x34]
                        pkt[5]  = (uint8_t)self->m_anValleySelectedMission[self->m_nValleyIndex]; // 0x00510f2d/37 [EBX+EDX*4+0xa8]
                        pkt[6]  = (uint8_t)self->m_nGameMode;                     // 0x00510f2a/4a [EBX+0x2c]
                        pkt[7]  = (uint8_t)self->m_nObjectiveIndex;               // 0x00510f34/54 [EBX+0x38]
                        pkt[8]  = (uint8_t)self->m_nResourceLevel;                // 0x00510f3b/41 [EBX+0xdc]
                        pkt[9]  = (uint8_t)self->m_nSkillLevel;                   // 0x00510f4e/60 [EBX+0xe0]
                        pkt[10] = (uint8_t)self->m_nRegeneration;                 // 0x00510f58/66 [EBX+0xe4]
                        pkt[11] = 2;                                            // 0x00510f6a

                        if (g_bNetOpcodeTableInit_573d38 == 0)                        // 0x00510f45/64 CMP EAX,EDI
                            NetOpcodeTable_Initialize();              // 0x00510f71
                        int32_t opcode = g_abyWireOpcodeTable_573d3c[0x37];          // 0x00510f76..86 (AND 0xff at 0x0051102f)

                        void *pDisp = *(void **)(*(uint8_t **)g_NetSession_574644 + 0x8c); // 0x00510f7b..8a
                        if (pDisp != NULL) {                          // 0x00510f90
                            if (*(int32_t *)((uint8_t *)pDisp + 0x0c) != 0) { // 0x00510f98
                                uint32_t *pTable = *(uint32_t **)pDisp;        // 0x00510fa1
                                uint32_t base = (pTable != NULL) ? pTable[0] : 0; // 0x00510fa3..ad
                                uint32_t count = (pTable != NULL) ? pTable[1] : 0; // 0x00510fad..bb
                                *(uint32_t *)((uint8_t *)pDisp + 4) = base;    // 0x00510faf
                                *(uint32_t *)((uint8_t *)pDisp + 8) = count;   // 0x00510fbd
                                *(int32_t *)((uint8_t *)pDisp + 0x10) = 0;     // 0x00510fc0
                                *(int32_t *)((uint8_t *)pDisp + 0x14) = 0;     // 0x00510fc3
                                CNetPacketDispatcher_DestroyAllHandlers(pDisp); // 0x00510fc6
                                CRT_qsort((void *)(uintptr_t)base, count, 0x0c, // 0x00510fd1..e2
                                          CNetHandlerEntry_Compare);
                                CNetPacketDispatcher_InstantiateAllHandlers(pDisp); // 0x00510fe4
                                int32_t hCount = *(int32_t *)((uint8_t *)pDisp + 8); // 0x00510fe9
                                if (hCount > 0) {                                   // 0x00510fee JLE
                                    uint8_t *pEntry = (uint8_t *)(uintptr_t)(*(uint32_t *)((uint8_t *)pDisp + 4)) + 8; // 0x00510ff2/5
                                    for (int32_t h = 0; h < hCount; h++) {          // 0x00511022/24
                                        uint8_t *pHandler = *(uint8_t **)pEntry;     // 0x00510ff8
                                        if (*(int32_t *)(pHandler + 8) != 0) *(int32_t *)((uint8_t *)pDisp + 0x10) = 1;  // 0x00510ffa..ff
                                        if (*(int32_t *)(pHandler + 0x0c) != 0) *(int32_t *)((uint8_t *)pDisp + 0x14) = 1; // 0x00511006..0d
                                        if (*(int32_t *)((uint8_t *)pDisp + 0x10) != 0 && *(int32_t *)((uint8_t *)pDisp + 0x14) != 0) break; // 0x00511014..1c
                                        pEntry += 0x0c;                              // 0x0051101f
                                    }
                                }
                                *(int32_t *)((uint8_t *)pDisp + 0x0c) = 0;           // 0x00511026
                            }
                            void *pHandler = CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, opcode & 0xff); // 0x00511029..36
                            void *pSub = (pHandler != NULL) ? *(void **)((uint8_t *)pHandler + 8) : NULL; // 0x0051103b..44
                            CNetLobbySync_SendSetting_37(pSub, *(void **)g_NetSession_574644, pkt); // 0x00511046..54
                        } else {
                            CNetLobbySync_SendSetting_37(NULL, *(void **)g_NetSession_574644, pkt); // 0x00511044 JZ path
                        }

                        // 0x00511059..70: copy the 12 pkt bytes (frame dwords ESP+0x1c/
                        // 0x20/0x24, AFTER the send call) into this+0x2a94.
                        *(uint32_t *)&self->m_abLastHostSettings[0] = *(uint32_t *)&pkt[0];
                        *(uint32_t *)&self->m_abLastHostSettings[4] = *(uint32_t *)&pkt[4];
                        *(uint32_t *)&self->m_abLastHostSettings[8] = *(uint32_t *)&pkt[8];
                    }
                }
            }
        }
        g_mainMenuSel_5bd504 = 0;                 // 0x00511073 (every state-0 path)
        break;
    }

    case 1:
        CMultiplayerSetupScreen_InitializeControlsAndPlayers(self); // 0x00510cd8
        self->m_uExitSubState = 2;                // 0x00510cdd
        break;

    case 2:
        if (CMultiplayerSetupScreen_StepOpenTransition(self)) { // 0x00510cee TEST AL,AL; JZ -> return
            self->m_uExitSubState = 3;            // 0x00510d01
            if (self->m_bIsSinglePlayer == 0)     // 0x00510d08 JNZ -> return
                CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks(self); // 0x00510d12
        }
        break;

    case 3: {
        if (self->m_bIsSinglePlayer == 0)         // 0x00510d1f..27
            CMultiplayerSetupScreen_TickNetworkLobbySync(self, 0); // 0x00510d2c PUSH ESI(0)
        CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors(self);  // 0x00510d33
        CMultiplayerSetupScreen_HitTestMaskAtCursor(self);          // 0x00510d3a
        CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners(self); // 0x00510d41

        int32_t itemId = 0;                       // 0x00510cc5 MOV [ESP+0x10],0 ([ESP+0x14] stays frame residue)
        const char *tipText = NULL;               // written first thing by 0x00511cb0 (0x00511cd7)
        if (g_pModalDialog_5b9a18 == NULL)        // 0x00510d46
            CMultiplayerSetupScreen_HandleMouseAndKeyboardInput(self, &tipText, &itemId); // 0x00510d5a (&[ESP+0x14] first)

        CMultiplayerSetupScreen_RenderPlayerSlotsAndFortInfo(self); // 0x00510d61
        CMultiplayerSetupScreen_RenderGameSettingsAndButtons(self); // 0x00510d68
        CMultiplayerSetupScreen_RenderTextEditCursorBlink(self);    // 0x00510d6f

        if (self->m_bIsSinglePlayer != 0)         // 0x00510d74..7c
            CMultiplayerSetupScreen_RenderMissionListAndBriefingPreview(self); // 0x00510d80

        int32_t down = FM_IsLeftDown();           // 0x00510d85 ECX=0x5b9cdc CALL 0x004e1730
        // 0x00510d97..a0 NEG/SBB/AND: text = (itemId != 0) ? tipTextPtr : NULL
        const char *text = (itemId != 0) ? tipText : NULL;
        if (Tooltip_UpdateHover(itemId, down, text, NULL) != 0) // 0x00510da3 fastcall (ECX,EDX,PUSH,PUSH)
            self->m_nNeedsRefresh = 0;            // 0x00510dac MOV [EBX+4],0

        CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth(self); // 0x00510db1

        if (self->m_pActiveDropdown != NULL) {    // 0x00510db6 JZ -> return
            uint8_t *pDrop = (uint8_t *)self->m_pActiveDropdown;
            g_pBackBufferSurf2_5fe230->BltFast(  // 0x00510dc4..dd CALL [EDX+0x1c]
                *(int32_t *)(pDrop + 0x30), *(int32_t *)(pDrop + 0x34),
                *(IDirectDrawSurface2 **)(pDrop + 0x40),
                (RECT *)(pDrop + 0x20), 0x11);    // DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY (0x00510dcd PUSH 0x11)
            CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker,
                                           (RECT *)(pDrop + 0x30), g_nBlitPage_5bc4d4, NULL); // 0x00510de2..fa
        }
        break;
    }

    case 4:
        for (int32_t i = 0; i < 4; i++) {         // 0x00510e07 EDI=self+0x1c48, count 4
            if (self->m_apChatEdits[i] != NULL) {
                CMultiLineTextEdit_Dtor(self->m_apChatEdits[i]);  // 0x00510e1a CALL 0x00404cb0
                Mem_Free(self->m_apChatEdits[i]);               // 0x00510e20
                self->m_apChatEdits[i] = NULL;                    // 0x00510e28
            }
        }
        self->m_uExitSubState = 0;                // 0x00510e34
        *(int32_t *)(g_pMenuBg_5bc4ac + 0x4) = 0; // 0x00510e3b/40
        ResetAllMainMenuButtons();                // 0x00510e47 CALL 0x00509f80
        RenderMainMenuScreen(g_pBackBufferSurf2_5fe230); // 0x00510e4c/52
        break;
    }
}
RE_REPLACE_SIG(0x00510cb0, CMultiplayerSetupScreen_UpdateAndRender, "mpsetup", "83ec18538b");

// ---------------------------------------------------------------------------
// externals used only by 0x005110a0 (conventions verified at the call sites
// quoted in the function header below; dialogs.cpp has the canonical text-edit
// names, image_util.cpp the CRT thunks, M086_reply the NetWizard pair)
// ---------------------------------------------------------------------------
#define CMultiLineTextEdit_Ctor      RE_FUNC(CMultiLineTextEdit *(__attribute__((thiscall)) *)(void *mem, int fontIdx, const RECT *rect), 0x00404b90) // RET 8 (0x00511203; the ctor's return value is what gets stored, 0x0051120c)
#define CMultiLineTextEdit_SetFocus  RE_FUNC(void (__attribute__((thiscall)) *)(CMultiLineTextEdit *), 0x00404d10) // RET 0 (0x005116b0)
#define CSingleLineTextEdit_Ctor     RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem, int fontIdx, const RECT *rect, int maxLen, const char *initialText), 0x00405240) // RET 0x10 (dialogs.cpp:796 name; 0x005112f3)
#define CSingleLineTextEdit_SetText  RE_FUNC(void (__attribute__((thiscall)) *)(void *, const char *), 0x004058a0) // RET 4 (dialogs.cpp:800 name; 0x0051140d)
#define CMultiplayerLobbySavedState_RestoreToScreen RE_FUNC(void (__attribute__((thiscall)) *)(void *savedState, CMultiplayerSetupScreen *), 0x00519120) // RET 4 (0x00511652; pairs with SaveFromScreen 0x00518f50)
#define CNetTransport_UnlockSessionViaDummyGroup    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0040fc80) // RET 0, ECX = [pNetMgr+0x00] (0x00511660/65)
// LoadValleyMissionScript 0x00516690 / InitMissionSlotsAndDefaultForts 0x00516790 /
// ResetPlayerSlotToDefault 0x00517430 macros dropped in I55: rebuilt below.
#define CNetWorldSyncManager_FindSlotByPlayerNumber RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pNetWorldSyncManager, int32_t playerNumber), 0x0041c9b0) // RET 4 (0x0051183b; locks via [0x0060058c] at 0x0041c9db), -1 when absent
#define NetConfig_LoadPlayerNameFromRegistry RE_FUNC(void (__attribute__((fastcall)) *)(char *outBuf /*ECX*/, uint32_t size /*EDX*/), 0x0041cac0) // RET 0 (0x00511726; reg "My name", else GetUserNameA, else "Player" - decomp at 0x0041cac0)
#define RemoveDirectoryRecursive     RE_FUNC(int32_t (__attribute__((fastcall)) *)(const char *path), 0x00501ec0) // ECX=path, AL=1/0 (image_util.cpp:918 rebuild)
#define ShowOkModalDialog            RE_FUNC(void (__attribute__((fastcall)) *)(const char *msg, int fontIdx, const void *callback), 0x004fd390) // RET 4 (dialogs.cpp:466 rebuild; 0x0051192b: ECX=msg EDX=fontIdx cb PUSHed)
#define CRT_mkdir crt_mkdir  // M124i bridge (was RE_FUNC at 0x0052a0b0)  // // PUSH str; ADD ESP,4 (0x005118e5; image_util.cpp:754 name)
#define CRT_unlink crt_remove  // M124i bridge (was RE_FUNC at 0x005287b0)  // // 0x005118f7 (image_util.cpp:757 name)

// .idata slots called directly by the DPID-to-slot scan (0x0051179f CALL
// [0x0060058c]; 0x005117c5 and 0x00511963 CALL [0x00600618]).  Verified this
// session by dereferencing the slots: [0x0060058c] -> 0x00600810 (ordinal 0x58,
// "EnterCriticalSection"), [0x00600618] -> 0x006007f8 (ordinal 0x18f,
// "LeaveCriticalSection").  One arg, no ADD ESP at the sites -> stdcall.
// M128-fix-1 (standalone): the slots are .idata in the 1998 image but .text in
// build/strat_re.exe, so the exe build calls the real kernel32 APIs through cast
// wrappers (call sites pass byte-offset pointers like (char *)pSession + 0x34, hence
// the void* parameter; #else is byte-identical to the proxy code before this fix).
#ifdef STRAT_STANDALONE
static inline void EnterCriticalSection_iat(void *cs) { EnterCriticalSection((LPCRITICAL_SECTION)cs); }
static inline void LeaveCriticalSection_iat(void *cs) { LeaveCriticalSection((LPCRITICAL_SECTION)cs); }
#define IAT_EnterCriticalSection     EnterCriticalSection_iat
#define IAT_LeaveCriticalSection     LeaveCriticalSection_iat
#else
typedef void (__attribute__((stdcall)) *ReCriticalSectionFn)(void *);
#define IAT_EnterCriticalSection     (*(ReCriticalSectionFn *)(uintptr_t)0x0060058c)
#define IAT_LeaveCriticalSection     (*(ReCriticalSectionFn *)(uintptr_t)0x00600618)
#endif


// 0x00519320: MOV EAX,[0x005b7cec]; MOV dword [EAX+4],0; RET - Ok-dialog callback
// that clears one flag; bytes read this session.
// 128-fix-8b: 0x00518150 (LAB_, pack asm read this session): MOV EAX,[g_pObj_5b7cec];
// TEST; JZ 0x00518160; MOV byte [EAX+0x1bc],4; RET - the "You have been kicked"
// Ok-dialog callback (site 0x00517c1f). Both Ok-dialog callbacks are invoked through
// the dialogs.cpp ModalCallback shape (fastcall ECX = code, RET 0); the originals
// read no register argument.
#ifdef STRAT_STANDALONE
static void __attribute__((fastcall)) OkModalCallback_00519320(uint32_t uCode) {
    (void)uCode;
    *(uint32_t *)(g_pObj_5b7cec + 0x04) = 0;      // 0x00519325: NO NULL guard in the
}                                                 // original (faults when no mp screen)
static void __attribute__((fastcall)) KickedModalCallback_00518150(uint32_t uCode) {
    (void)uCode;
    if (g_pObj_5b7cec != NULL)                    // 0x00518157 JZ 0x00518160
        *(uint8_t *)(g_pObj_5b7cec + 0x1bc) = 4;  // m_uExitSubState (0x00518159)
}
#define kOkModalCallback_519320      ((const void *)&OkModalCallback_00519320)
#else
#define kOkModalCallback_519320      RE_FUNC(const void *, 0x00519320)
#endif

// The UpdateAndRender chunk declared a RE_FUNC call macro for this VA (its
// only caller, 0x00510cd8); undefine it before the replacement definition.
#undef CMultiplayerSetupScreen_InitializeControlsAndPlayers

// ===========================================================================
// 0x005110a0  CMultiplayerSetupScreen_InitializeControlsAndPlayers
// __thiscall ECX = screen, RET 0 (epilogues 0x00511930 and 0x0051195a; prologue
// SUB ESP,0x54 + PUSH EBX/EBP/ESI/EDI). Only caller 0x00510cd8 in
// UpdateAndRender (state 1 of the open transition).
// Zeros m_nNeedsRefresh/0x1cf/0x2c/0x34 and the dwords 0xdc..0xe8, lays out the
// (mouse,screen)-step transition floats 0x260..0x27c, then allocates + ctor-
// fills the four chat edits (0x40 each), four name edits ("P1: ".."P4: ") and
// four team edits ("Team: " + names from *(STextStringTable+0x0c)), sets the
// team-banner rects 0x298 and the FortNameBox-derived dirty rects 0x2d8,
// restores the saved lobby state (twice, when m_nUnkParam2a8c == 0), loads the
// "single"/"multi" valley script, copies default->current forts (4*0x314),
// reads the player name from the registry, sets own slot occupied/ready, and
// (multiplayer) resolves DPID->slot under the table CS at pNetMgr+0x34,
// bandwidth-checks pNetMgr+0xfc, and marks absent slots "Waiting...."/reset.
// Ends with the "CFD" directory check; the 'cannot remove' modal RETURNS.
// The reply + audit STEP 3 are verified against the asm, with two deviations:
//  - the DPID lookup is NOT a call to CNetPlayerTable_FindSlotByDPID: it is an
//    inline EnterCriticalSection(pTbl+0x34)/linear scan of [pTbl+0xc] (0x20-byte
//    entries, key [pTbl+0x2c])/LeaveCriticalSection (0x0051179b..0x005117d0);
//  - slot fields: +0x30 = current slot read BEFORE ADD EDI,0x4 (audit fix),
//    +0x24 zeroed pre-Unlock (0x00511662), +0x2c = DPID, +0xfc = bandwidth kbps.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_InitializeControlsAndPlayers(
    CMultiplayerSetupScreen *self)
{
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 3); // 0x005110a8..b1
    self->m_nNeedsRefresh = 0;                    // 0x005110bd
    self->m_nActiveTextEditId = 0;                // 0x005110c0 MOV byte [EBP+0x1cf],BL
    self->m_nGameMode = 0;                        // 0x005110c6
    self->m_nValleyIndex = 0;                     // 0x005110c9
    self->m_nResourceLevel = 0;                   // 0x005110cc..0x005110de: four
    self->m_nSkillLevel = 0;                      // dwords 0xdc,0xe0,0xe4,0xe8
    self->m_nRegeneration = 0;
    self->m_nLastCursorBlinkTime = 0;

    int32_t mouseX = g_CursorX_5b7874;        // 0x005110e4
    int32_t mouseY = g_CursorY_5b7878;        // 0x00511157
    // /10 by IMUL 0x66666667 + SAR 2 + sign-fix: integer division toward zero
    self->m_fStepX_260  = (float)(mouseX / 10);                       // 0x00511125
    self->m_fStepX2_268 = (float)(((int32_t)g_nScreenWidth_5b75e0 - mouseX) / 10);   // 0x00511151
    self->m_fStepY_270  = (float)(mouseY / 10);                       // 0x00511176
    self->m_fStepY2_278 = (float)(((int32_t)g_nScreenHeight_5b7834 - mouseY) / 10);  // 0x0051119d
    self->m_fCurX1_264  = (float)mouseX - self->m_fStepX_260;         // 0x005111a3..af
    self->m_fCurX2_26c  = (float)mouseX + self->m_fStepX2_268;        // 0x005111b5..c1
    self->m_fCurY1_274  = (float)mouseY - self->m_fStepY_270;         // 0x005111c7..d3
    self->m_fCurY2_27c  = (float)mouseY + self->m_fStepY2_278;        // 0x005111d9..e5
    self->unk_00 = 0;                             // 0x005111eb MOV [EBP],EBX

    static const RECT krcChat[4] = {  // stack RECT at ESP+0x18..0x24, ctor arg ESP+0x14
        { 0x168, 0x4a, 0x266, 0x7c },   // (after the alloc-arg PUSH is popped; 0x005110f3..1d)
        { 0x168, 0x93, 0x266, 0xc7 },   // 0x00511214/1c
        { 0x168, 0xde, 0x266, 0x112 },  // 0x0051124a/52
        { 0x168, 0x129, 0x266, 0x15d }, // 0x00511280/88
    };
    // 0x005111ee..0x005112b5: unrolled x4; the store is the ctor return value,
    // NULL when Mem_Alloc failed.
    for (int32_t i = 0; i < 4; i++) {
        void *p = Mem_Alloc(0x40);
        CMultiLineTextEdit *e = NULL;
        if (p != NULL) e = CMultiLineTextEdit_Ctor(p, 7, &krcChat[i]);
        self->m_apChatEdits[i] = e;
    }

    static const RECT krcName[4] = { { 0x29, 0x51, 0xa0, 0x61 }, { 0x29, 0x9d, 0xa0, 0xad },
                                     { 0x29, 0xe7, 0xa0, 0xf7 }, { 0x29, 0x132, 0xa0, 0x142 } };
    static const char *const kNameInit[4] = {   // 0x005112e3/0x00511321/0x0051135e/0x0051139b
        kStr_56ec6c,               // "P1: "
        kStr_56ec64,               // "P2: "
        kStr_56ec5c,               // "P3: "
        kStr_56ec54,               // "P4: "
    };
    for (int32_t i = 0; i < 4; i++) {           // 0x005112b3..0x005113b6
        void *p = Mem_Alloc(0x3c);
        void *e = NULL;
        if (p != NULL) e = CSingleLineTextEdit_Ctor(p, 7, &krcName[i], 0x14, kNameInit[i]);
        self->m_apNameEdits[i] = (CSingleLineTextEdit *)e;
    }

    static const RECT krcTeam[4] = { { 0xad, 0x51, 0x12b, 0x61 }, { 0xad, 0x9d, 0x12b, 0xad },
                                     { 0xad, 0xe7, 0x12b, 0xf7 }, { 0xad, 0x132, 0x12b, 0x142 } };
    const char **teamNames =                    // 0x005113ff..408: ECX=table, EDX=[ECX+0xc],
        *(const char ***)((uint8_t *)g_pMenuTooltipStrings_5ba2e8 + 0x0c); // then [EDX+i*4]
    for (int32_t i = 0; i < 4; i++) {           // 0x005113bc..0x005114fd
        void *p = Mem_Alloc(0x3c);
        void *e = NULL;
        if (p != NULL) e = CSingleLineTextEdit_Ctor(p, 7, &krcTeam[i], 0x14, kStrTeamDefault_56ec4c);
        self->m_apTeamEdits[i] = (CSingleLineTextEdit *)e;
        CSingleLineTextEdit_SetText(e, teamNames[i]); // called with e=NULL too (0x0051140b ECX=EAX)
    }

    self->m_arcTeamBanner[0].left = 0x136; self->m_arcTeamBanner[0].top = 0x50;   // 0x0051150c..22
    self->m_arcTeamBanner[0].right = 0x146; self->m_arcTeamBanner[0].bottom = 0x73;
    self->m_arcTeamBanner[1].left = 0x136; self->m_arcTeamBanner[1].top = 0x9b;   // 0x0051152c..42
    self->m_arcTeamBanner[1].right = 0x146; self->m_arcTeamBanner[1].bottom = 0xbe;
    self->m_arcTeamBanner[2].left = 0x136; self->m_arcTeamBanner[2].top = 0xe6;   // 0x0051154c..68
    self->m_arcTeamBanner[2].right = 0x146; self->m_arcTeamBanner[2].bottom = 0x109;
    self->m_arcTeamBanner[3].left = 0x136; self->m_arcTeamBanner[3].top = 0x132;  // 0x00511572..0x0051160b
    self->m_arcTeamBanner[3].right = 0x146; self->m_arcTeamBanner[3].bottom = 0x155;

    // 0x00511552..0x0051163f: dirty rects from m_asprFortNameBox (0x20e0):
    // right = rcDest.right (+0x0c), bottom = height (+0x28) + top.
    static const int32_t kSlotTops[4] = { 0x64, 0xaf, 0xfa, 0x145 }; // 0x00511615/0x0051161f/0x00511629/0x00511639
    for (int32_t i = 0; i < 4; i++) {
        self->m_arcPlayerSlotDirty[i].left   = 13;                   // 0x00511598/15aa/15b0/15b6
        self->m_arcPlayerSlotDirty[i].top    = kSlotTops[i];
        self->m_arcPlayerSlotDirty[i].right  = self->m_asprFortNameBox[i].rcDest.right;
        self->m_arcPlayerSlotDirty[i].bottom = self->m_asprFortNameBox[i].height + kSlotTops[i];
    }

    if (self->m_nUnkParam2a8c == 0) {                    // 0x005115eb..0x00511603
        CMultiplayerLobbySavedState_RestoreToScreen(g_pLobbySavedState_5b7e44, self); // 0x0051164b..52
        if (g_NetSession_574644 != NULL) {     // 0x00511657..5e
            uint8_t *pNetMgr = (uint8_t *)g_NetSession_574644; // 0x00511657 EAX=[0x574644] DIRECTLY
                                                                // (A977k: reply had one deref too many)
            *(int32_t *)(pNetMgr + 0x24) = 0;            // 0x00511662
            CNetTransport_UnlockSessionViaDummyGroup((void *)(uintptr_t)*(uint32_t *)pNetMgr); // 0x00511660/65 ECX=[pNetMgr]
        }
    }

    if (self->m_bIsSinglePlayer != 0) {                  // 0x0051166a
        CMultiplayerSetupScreen_LoadValleyMissionScript(self, kStrSingle_54a114, self->m_nValleyIndex); // 0x00511674..7f
        CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(self, 0); // 0x00511684..87
    } else {                                             // 0x0051168e
        CMultiplayerSetupScreen_LoadValleyMissionScript(self, kStrMulti_54a10c, self->m_nValleyIndex); // 0x0051168e..99
        CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(self, 0); // 0x0051169e..a1
        CMultiLineTextEdit_SetFocus(self->m_apChatEdits[self->m_nLocalPlayerSlot]); // 0x005116a6..b0
    }

    // 0x005116b5..0x005116d5: 4 MOVSD loops, 0xc5 dwords from 0xff8+i*0x314 to
    // 0x3a8+i*0x314 - a plain 0xc50-byte block copy.
    memcpy(self->m_aCurrentForts, self->m_aDefaultForts, sizeof(self->m_aCurrentForts));

    if (self->m_nUnkParam2a8c == 0) {                    // 0x005116d7
        CMultiplayerLobbySavedState_RestoreToScreen(g_pLobbySavedState_5b7e44, self); // 0x005116df..e6
        for (int32_t i = 0; i < 4; i++) {                // 0x005116eb..0x0051171b
            CSingleLineTextEdit_SetText(self->m_apTeamEdits[i],
                self->m_aTeamStrings[self->m_anTeamIndex[i]].pszCurrent); // [ESI-0x1c5c]=+0xc+i*4
            self->m_anLastSlotState[i] = self->m_anSlotState[i]; // +0xfc/+0xec (audit fix #3)
        }
    }

    char nameBuf[64];                                    // original buffer ESP+0x24, size 0x3f
    NetConfig_LoadPlayerNameFromRegistry(nameBuf, 0x3f); // 0x0051171d..26
    CSingleLineTextEdit_SetText(self->m_apNameEdits[self->m_nLocalPlayerSlot], nameBuf); // 0x0051172b..3a

    // 0x0051173f..0x00511762
    if (self->m_nLocalPlayerSlot == 0 || self->m_bIsSinglePlayer != 0)
        self->m_abSlotOccupied[self->m_nLocalPlayerSlot] = 1;
    else
        self->m_abSlotOccupied[self->m_nLocalPlayerSlot] = 0;
    self->m_abSlotReady[self->m_nLocalPlayerSlot] = 1;   // 0x00511765

    if (self->m_bIsSinglePlayer == 0 && g_NetSession_574644 != NULL) { // 0x0051176d..82
        uint8_t *pTbl = *(uint8_t **)g_NetSession_574644; // 0x00511788 MOV EDI,[EAX]
        int32_t slot = *(int32_t *)(pTbl + 0x30);        // 0x0051178a (audit fix #4: +0x30)
        if (slot < 0) {                                  // 0x00511792 JGE 0x00511806
            if (*(int32_t *)(pTbl + 0x2c) != 0) {        // 0x00511794
                // inline DPID->slot scan (NOT a call to CNetPlayerTable_FindSlotByDPID):
                IAT_EnterCriticalSection(pTbl + 0x34);   // 0x0051179b LEA EBX,[EDI+0x30] (EDI=pTbl+4)
                int32_t found = -1;                      // 0x005117a8..0x005117cb (0x20-byte
                int32_t n = *(int32_t *)(pTbl + 0x14);   // entries at [pTbl+0xc], key [pTbl+0x2c])
                uint32_t dpid = *(uint32_t *)(pTbl + 0x2c);
                if (n > 0) {
                    const uint8_t *ent = *(const uint8_t **)(pTbl + 0x0c);
                    for (int32_t k = 0; k < n; k++, ent += 0x20)
                        if (*(const uint32_t *)ent == dpid) { found = k; break; }
                }
                IAT_LeaveCriticalSection(pTbl + 0x34);   // 0x00511963 (found) / 0x005117c5 (miss)
                slot = found;
                *(int32_t *)(pTbl + 0x30) = slot;        // 0x005117d0 [EDI+0x2c]
                if (slot >= 0) {                         // 0x005117d3 JL
                    uint32_t mask = g_PeerSlotClearMask_5423b8[slot]; // 0x005117d5
                    g_5745b4 &= mask;                // 0x005117dc..0x00511800
                    g_5745b8 &= mask;
                    g_5745bc &= mask;
                }
            }
        }
        if (*(int32_t *)(pTbl + 0x30) == 0) {            // 0x00511806..09
            uint32_t bw = *(uint32_t *)(pTbl + 0xfc);    // 0x00511815
            if (bw == 0) bw = 0x1312d0;                  // 0x0051181f
            else bw = (bw * 100) >> 3;                   // 0x00511826..0x0051182f LEA/LEA/SHL/SHR
            if (bw <= 0x4e20) {                          // 0x00511832
                if (CNetWorldSyncManager_FindSlotByPlayerNumber(g_NetSession_574644, 2) < 0)
                    self->m_anSlotState[2] = 1;          // 0x00511844 [EBP+0xf4] = m_anSlotState+8 (mpsetup.h:627 +0xec)
                if (CNetWorldSyncManager_FindSlotByPlayerNumber(g_NetSession_574644, 3) < 0)
                    self->m_anSlotState[3] = 1;          // 0x0051185f [EBP+0xf8] = m_anSlotState+12
            }
        }
        for (int32_t i = 0; i < 4; i++) {                // 0x00511869..0x005118de
            if (i == self->m_nLocalPlayerSlot) continue;
            if (self->m_anSlotState[i] == 0) {           // 0x00511878 (audit fix #5: +0xec+i*4)
                CSingleLineTextEdit_SetText(self->m_apNameEdits[i], kStrWaiting_56ec40); // 0x00511882..89
                if (i == 0 || self->m_bIsSinglePlayer != 0)
                    self->m_abSlotOccupied[i] = 1;       // 0x005118a6
                else
                    self->m_abSlotOccupied[i] = 0;       // 0x0051189c
                self->m_nNeedsRefresh = 0;               // 0x005118ae
            }
            if (CNetWorldSyncManager_FindSlotByPlayerNumber(g_NetSession_574644, i) < 0)
                CMultiplayerSetupScreen_ResetPlayerSlotToDefault(self, i); // 0x005118c5..c8
            else
                self->m_abSlotReady[i] = 0;              // 0x005118cf
        }
    }

    // "CFD" directory verification (audit fix #6: the string at 0x00545564 is
    // "CFD", verified by memory read this session, NOT "netuser").
    if (CRT_mkdir(kStrCfd_545564) == -1) {               // 0x005118e0..ed
        CRT_unlink(kStrCfd_545564);                     // 0x005118f2 (unlink a FILE by
        if (CRT_mkdir(kStrCfd_545564) == -1) {          // this name, then retry mkdir)
            // Review 1126 CHECK 0x005110a0: 1998 tests the BYTE only (0051191b `84c0
            // TEST AL,AL`); the callee's failure RET 0x0050200b `32 c0 XOR AL,AL` leaves
            // EAX = 0xFFFFFF00 when _rmdir returned -1 (objdump of original/strat.exe
            // this session) - a full-width compare would treat that as non-zero.
            // The rebuild returns a clean 0/1, so mask the test exactly like the asm.
            if ((uint8_t)RemoveDirectoryRecursive(kStrCfd_545564) == 0) { // 0x00511916/91b
                ShowOkModalDialog(kStrCannotRemove_56ec20, 0, kOkModalCallback_519320); // 0x0051191f..2b
                return;                                 // epilogue 0x00511930
            }
            if (CRT_mkdir(kStrCfd_545564) != 0)         // 0x00511938..0x00511947
                ShowOkModalDialog(kStrCannotMake_56ec04, 0, kOkModalCallback_519320); // 0x00511949..55
        }
    }
}
// RE_SELFTEST_SKIP(0x005110a0): screen init - unconditionally Strat_Alloc + the text-edit
// ctors, loads valley mission scripts through the VFS, drives the live net manager
// [0x00574644], and its CFD-directory tail does CRT_mkdir/unlink/RemoveDirectoryRecursive.
RE_REPLACE_SIG(0x005110a0, CMultiplayerSetupScreen_InitializeControlsAndPlayers, "mpsetup", "83ec545355");

// ---------------------------------------------------------------------------
// externals for 0x00511970/0x00511af0/0x00511bf0 (this chunk)
        // rect of both Blts (PUSH 0x5b9e60 at 0x00511a3e and 0x00511a7d)
// The UpdateAndRender chunk declared RE_FUNC call macros for these VAs
// (lines above); undefine them before the replacement definitions.
#undef CMultiplayerSetupScreen_StepOpenTransition

// ===========================================================================
// 0x00511970  CMultiplayerSetupScreen_StepOpenTransition
// __thiscall ECX = screen, RET 0, returns AL (0x00510cee TEST AL,AL in
// UpdateAndRender; epilogues 0x00511a64..68 and 0x00511ac9..e0). 10-frame
// iris-OPEN transition (the state-1 counterpart of InitializeControls-
// AndPlayers' opening): the four float edges are truncated with __ftol
// 0x005283d0 (0x0051197a etc.) and clamped into m_rcTransition: left/top min
// 0 (0x00511989/0x005119c6 JGE), right/bottom max = (int16 MOVSX) screen
// width/height (0x005119a2/0x005119e3).  The step dword +0x00 is incremented
// BEFORE the test (0x005119f4..f9 MOV/INC/MOV; 0x005119fb CMP EAX,0xa JL
// -> normal branch), so the >= 10 finish happens on the 10th call.
// Finish branch 0x00511a00: RECT = full screen, one surface Blt (vtable
// +0x14, CALL [EDX+0x14] at 0x00511a46; dest &m_rcTransition, src
// spr(self,0x1ca8)->surface 0x00511a31, src RECT 0x005b9e60, DDBLT_WAIT
// 0x01000000, clip NULL), m_uExitSubState = 3 (0x00511a49), m_nNeedsRefresh
// = 0, CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0) (0x00511a57
// MOV ECX,[0x005b78dc]; PUSH 0; CALL 0x004e7030), return 1.
// Normal branch 0x00511a69: same Blt with the clamped RECT, then the edges
// move OUTWARD by their steps (x87 stack juggling 0x00511a88..ad9):
// 0x264-=0x260, 0x26c+=0x268, 0x274-=0x270, 0x27c+=0x278, return 0.
// ===========================================================================
uint8_t __attribute__((thiscall)) CMultiplayerSetupScreen_StepOpenTransition(
    CMultiplayerSetupScreen *self)
{
    RECT *rc = &self->m_rcTransition;               // 0x0051197f LEA EDI,[ESI+0x288]
    int32_t l = x87_ftol((long double)self->m_fCurX1_264);        // 0x00511974 FLD; 0x0051197a CALL __ftol
    rc->left = l;                                   // 0x00511987 MOV [EDI],EAX
    if (l < 0) rc->left = 0;                        // 0x00511989 TEST/JGE, 0x0051198b
    int32_t r = (int32_t)self->m_fCurX2_26c;        // 0x00511991/0x00511997
    rc->right = r;                                  // 0x0051199c MOV [ESI+0x290],EAX
    int32_t scrW = (int32_t)g_nScreenWidth_5b75e0;  // 0x005119a2 MOVSX
    if (r > scrW) rc->right = scrW;                 // 0x005119a9 CMP/JLE, 0x005119ad
    int32_t t = (int32_t)self->m_fCurY1_274;        // 0x005119b3/0x005119b9
    rc->top = t;                                    // 0x005119c0 MOV [ESI+0x28c],EAX
    if (t < 0) rc->top = 0;                         // 0x005119be TEST/JGE, 0x005119c8
    int32_t b = (int32_t)self->m_fCurY2_27c;        // 0x005119d2/0x005119d8
    rc->bottom = b;                                 // 0x005119dd MOV [ESI+0x294],EAX
    int32_t scrH = (int32_t)g_nScreenHeight_5b7834; // 0x005119e3 MOVSX
    if (b > scrH) rc->bottom = scrH;                // 0x005119ea CMP/JLE, 0x005119ee

    self->unk_00++;                                 // 0x005119f4..f9 (INC before test)
    if (self->unk_00 >= 10) {                       // 0x005119fb CMP EAX,0xa; JL 0x00511a69
        rc->left = 0;                               // 0x00511a00
        rc->right = (int32_t)g_nScreenWidth_5b75e0; // 0x00511a08..0f
        rc->top = 0;                                // 0x00511a15
        rc->bottom = (int32_t)g_nScreenHeight_5b7834; // 0x00511a1f..26
        g_pBackBufferSurf2_5fe230->Blt(rc,        // 0x00511a2c..46 CALL [EDX+0x14]
            (IDirectDrawSurface2 *)spr(self, 0x1ca8)->surface,  // 0x00511a31 MOV ECX,[ESI+0x1ca8]
            g_pScreenRect_5b9e60, DDBLT_WAIT, NULL);
        self->m_uExitSubState = 3;                  // 0x00511a49 MOV byte [ESI+0x1bc],3
        self->m_nNeedsRefresh = 0;                  // 0x00511a50
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0); // 0x00511a57..5f
        return 1;                                   // 0x00511a64 MOV AL,1
    }
    g_pBackBufferSurf2_5fe230->Blt(rc,            // 0x00511a69..85 CALL [ECX+0x14]
        (IDirectDrawSurface2 *)spr(self, 0x1ca8)->surface,  // 0x00511a69 MOV EDX,[ESI+0x1ca8]
        g_pScreenRect_5b9e60, DDBLT_WAIT, NULL);
    self->m_fCurX1_264 -= self->m_fStepX_260;       // 0x00511aa2 FSUB; 0x00511ac2 FSTP
    self->m_fCurX2_26c += self->m_fStepX2_268;      // 0x00511aaa FADD; 0x00511acb FSTP
    self->m_fCurY1_274 -= self->m_fStepY_270;       // 0x00511ab2 FSUB; 0x00511ad3 FSTP
    self->m_fCurY2_27c += self->m_fStepY2_278;      // 0x00511aba FADD; 0x00511ad9 FSTP
    return 0;                                       // 0x00511ac9 XOR AL,AL
}
RE_REPLACE_SIG(0x00511970, CMultiplayerSetupScreen_StepOpenTransition, "mpsetup", "568bf157d9");

#define CDirtyRectTracker_RestoreDirtyRectsFromSurface RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *surface, uint8_t page), 0x004fee80) // RET 8 (menu.cpp:5107, screens.cpp:526); this site 0x00511b12 PUSH page(EAX from MOV AL [0x5bc4d4]), PUSH surf [EDI+0x1ca8], ECX=[EDI+0x1c98]
#undef CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners

// ===========================================================================
// 0x00511af0  CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners
// __thiscall ECX = screen, RET 0 (SUB ESP,8 / PUSH EBX,EBP,ESI,EDI ... POP x4,
// ADD ESP,8, RET at 0x00511be1..e8). State-2 render: restore the dirty rects
// from the setup snapshot surface (spr(self,0x1ca8)->surface) through the
// tracker at +0x1c98 (CALL 0x004fee80 at 0x00511b12), then if
// m_nNeedsRefresh < (uint8)[0x005b7bd4] (0x00511b17..24 XOR EDX/MOV DL/CMP/JL)
// OR a modal dialog is up ([0x005b9a18] != 0, 0x00511b26..2d), blit the whole
// snapshot (0x00503550 thiscall RET 4 at 0x00511b37). m_nNeedsRefresh++
// (0x00511b3c..48). Then a 4-iteration loop (EBP counter in [ESP+0x10]):
//  - slot panel i: original blit only when NOT single player, i != 0
//    (0x00511b62/68 TESTs) and m_abSlotOccupied[i] (0x00511b6a [EBP+EDI+0x1c3]),
//    sprite self+0x22c0 stepped 0x3c (0x00511b3f/0x00511bca), target back
//    buffer (0x00511b7c CALL 0x00503550).
//  - banner: condition is m_anSlotState[i] (READ AT self+0xec+i*4: EBX =
//    self+0xc at 0x00511b55, MOV [EBX+0xe0] at 0x00511b81; the reply's
//    +0xe0 base was WRONG - audit fix, asm-verified here) == 2 or == 0.
//    team = m_anTeamIndex[i] ([EBX] at 0x00511b90); banner sprite =
//    self+0x27ac + team*0x3c (0x00511b92..a5 LEA *3,*5,*4 then +0x27c0 for
//    rcSrc = the +0x14 RECT); dest x/y from m_arcTeamBanner[i] (self+0x298,
//    step 0x10, read at 0x00511bb7/0x00511bb3). Flag pushed is 0x10 =
//    DDBLTFAST_WAIT ONLY (0x00511b98) - no SRCCOLORKEY (audit fix, the
//    colour key is baked into the banner surfaces by the Load).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners(
    CMultiplayerSetupScreen *self)
{
    CDirtyRectTracker_RestoreDirtyRectsFromSurface(self->m_pDirtyRectTracker,   // 0x00511b0c ECX
        spr(self, 0x1ca8)->surface,                                             // 0x00511aff MOV ECX,[EDI+0x1ca8]
        g_nBlitPage_5bc4d4);                                                  // 0x00511af3 MOV AL,[0x5bc4d4]

    if (self->m_nNeedsRefresh < (int32_t)g_nDrawPage_5b7bd4 ||                  // 0x00511b17..24
        g_pModalDialog_5b9a18 != NULL) {                                        // 0x00511b26..2d
        CSpriteSurface_BlitTransparentTo(spr(self, 0x1ca8),                     // 0x00511b2f..37
                                         g_pBackBufferSurf2_5fe230);
    }
    self->m_nNeedsRefresh++;                                                    // 0x00511b3c..48

    CSpriteSurface *slotPanel = spr(self, 0x22c0);          // 0x00511b3f, +0x3c/iter (0x00511bca)
    for (int32_t i = 0; i < 4; i++) {                       // 0x00511bd0 CMP EBP,4 / JL 0x00511b5c
        if (self->m_bIsSinglePlayer == 0 && i != 0 &&       // 0x00511b5c..68
            self->m_abSlotOccupied[i] != 0) {               // 0x00511b6a MOV AL,[EBP+EDI+0x1c3]
            CSpriteSurface_BlitTransparentTo(slotPanel + i, // 0x00511b7c (ECX = [ESP+0x14])
                                             g_pBackBufferSurf2_5fe230); // 0x00511b75
        }
        if (self->m_anSlotState[i] == 2 ||                  // 0x00511b81 MOV EAX,[EBX+0xe0],
            self->m_anSlotState[i] == 0) {                  // EBX = self+0xc+4i -> self+0xec+4i
            int32_t team = self->m_anTeamIndex[i];          // 0x00511b90 MOV EAX,[EBX]
            CSpriteSurface *banner = spr(self, 0x27ac) + team; // 0x00511b9a..a5 self+team*0x3c+0x27ac
            const RECT *bdst = &self->m_arcTeamBanner[i];   // 0x00511b4f LEA [EDI+0x298], +0x10/iter
            g_pBackBufferSurf2_5fe230->BltFast(bdst->left, bdst->top,   // 0x00511bb7/0x00511bb3
                (IDirectDrawSurface2 *)banner->surface,     // 0x00511bab MOV [EAX+0x27ac]
                &banner->rcSrc, 0x10);                      // 0x00511ba5 +0x27c0; PUSH 0x10 at 0x00511b98
        }
    }
}
RE_REPLACE_SIG(0x00511af0, CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners, "mpsetup", "83ec08a0d4");

#undef CMultiplayerSetupScreen_HitTestMaskAtCursor

// ===========================================================================
// 0x00511bf0  CMultiplayerSetupScreen_HitTestMaskAtCursor
// __thiscall ECX = screen, RET 0 (PUSH ESI/EDI, four RETs 0x00511c3c/c66/c9a/
// ca4, no stack args). m_uPrevHitZone = m_uHitZone (0x00511bf0..f7); the
// cursor centre globals are read up front (EDX=0x005b7874, EAX=0x005b7878).
// Single player only (0x00511bfd TEST [ECX+0x1d0]): inside the mission-list
// viewport RECT (+0x318/+0x31c < x/y < +0x320/+0x324, laid out by the ctor
// at 0x00510755..78) -> m_uHitZone = 0x26 and return (0x00511c33); else
// inside the second (briefing) viewport RECT (+0x328/0x32c < x/y < +0x330/
// 0x334) -> 0x27 and return (0x00511c5d). Then the hit-mask sample (no null
// check on +0x284): inside the screen (0 <= x < MOVSX[0x5b75e0], same for y)
// -> m_uHitZone = byte at mask + 0x10 + y*screenW + x (0x00511c85 IMUL;
// ADD [ECX+0x284]; MOV DL,[EAX+EDX+0x10]), else 0 (0x00511c9c). The byte
// table header is the 16 bytes +0x00..+0x0f of the mask buffer.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_HitTestMaskAtCursor(
    CMultiplayerSetupScreen *self)
{
    int32_t x = g_CursorX_5b7874;                   // 0x00511c03 MOV EDX,[0x5b7874]
    int32_t y = g_CursorY_5b7878;                   // 0x00511c0c MOV EAX,[0x5b7878]

    self->m_uPrevHitZone = self->m_uHitZone;            // 0x00511bf0..f7

    if (self->m_bIsSinglePlayer != 0) {                 // 0x00511bfd/0x00511c11 JZ 0x00511c67
        if (x > self->m_nMissionListX &&                // 0x00511c13 JLE
            x < *(int32_t *)&self->unk_0320[0x00] &&    // +0x320 0x00511c1b JGE
            y > self->m_nMissionListY &&                // +0x31c 0x00511c23 JLE
            y < *(int32_t *)&self->unk_0320[0x04]) {    // +0x324 0x00511c2b JGE
            self->m_uHitZone = 0x26;                    // 0x00511c33
            return;
        }
        if (x > *(int32_t *)&self->unk_0320[0x08] &&    // +0x328 0x00511c3d JLE
            x < *(int32_t *)&self->unk_0320[0x10] &&    // +0x330 0x00511c45 JGE
            y > *(int32_t *)&self->unk_0320[0x0c] &&    // +0x32c 0x00511c4d JLE
            y < *(int32_t *)&self->unk_0320[0x14]) {    // +0x334 0x00511c55 JGE
            self->m_uHitZone = 0x27;                    // 0x00511c5d
            return;
        }
    }

    int32_t scrW = (int32_t)g_nScreenWidth_5b75e0;      // 0x00511c67 MOVSX
    int32_t scrH = (int32_t)g_nScreenHeight_5b7834;     // 0x00511c72 MOVSX
    if (x < scrW && y < scrH && x >= 0 && y >= 0) {     // 0x00511c6e..83 (JGE/JGE/JL/JL)
        self->m_uHitZone = self->m_pHitMask_284[0x10 + y * scrW + x]; // 0x00511c85..92
        return;
    }
    self->m_uHitZone = 0;                               // 0x00511c9c
}
RE_REPLACE_SIG(0x00511bf0, CMultiplayerSetupScreen_HitTestMaskAtCursor, "mpsetup", "8a81800200");

// ===========================================================================
// I54 (M106_reply.txt, MP setup screen 1/6). Every body below was re-read against
// decomp/strat_all.asm in the integrating session; the comment blocks cite the
// instructions the C follows. Callee conventions: RET n of each callee read with
// asm.py / fnctx.py, caller pushes matched (no ADD ESP after thiscall/fastcall).
// ===========================================================================
#define CMultiLineTextEdit_Render     RE_FUNC(void (__attribute__((thiscall)) *)(CMultiLineTextEdit *, IDirectDrawSurface2 *), 0x00404d70)  // RET 4 (PUSH bb at 0x00513fbe)
#define CSingleLineTextEdit_Render    RE_FUNC(void (__attribute__((thiscall)) *)(void *, IDirectDrawSurface2 *), 0x00405410)                // RET 4 (0x0051402b)
#define CSingleLineTextEdit_SetFont   RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x004058e0)                              // RET 4: [ECX+4] = arg (0x004058e4)
#define CFontManager_DrawTextLine     RE_FUNC(void (__attribute__((thiscall)) *)(void *, const char *, IDirectDrawSurface2 *, int32_t x, int32_t y, int32_t align, int32_t maxW), 0x004ffc10) // RET 0x18; rebuilt font.cpp:1229
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // ADD ESP,0xc at 0x00514142
#define CRT_clock crt_clock  // M124i bridge (was RE_FUNC at 0x0052a020)  // // bare CALL (0x00514b56)
#define CNetPlayerTable_ResolveLocalPlayerSlot RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *table), 0x00404960)                        // ECX = session+4, plain RET (0x004049e0)
#define NetPeerMask_MaskOutPlayerSlot RE_FUNC(void (__attribute__((fastcall)) *)(int32_t slot), 0x00404510)                                   // ECX = slot, plain RET (0x00514def)
#define NetSend_PeerOpcode_3A         RE_FUNC(void (__attribute__((fastcall)) *)(CNetSession *, int32_t netSlot), 0x0040c2c0)                 // ECX = session, EDX = slot, plain RET (0x00514c20..24)
#define CDynArray_InsertAt            RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *arr, const void *elem, int32_t at), 0x00409c40)    // RET 4 (PUSH -1 at 0x00514c85); renderqueue.cpp:46
// CScriptVM_dtor 0x004b1020 macro dropped in I55: declared by scriptvm.h now.
#define FM_GetLeftPress               RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1760)    // RET 0xc, ECX = 0x005b9cdc; menu_widgets.h:515
#define SoundPlayChannel              RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)                                // RET 4; rebuilt msound.cpp:2350


static inline STextStringTable *MpStrings() { return (STextStringTable *)g_pMenuTooltipStrings_5ba2e8; }
static inline CNetWorldSyncManager *MpNetMgr() { return (CNetWorldSyncManager *)g_NetSession_574644; }
static inline int32_t MpFontLineHeight() {   // MOVSX byte [[0x005b7e50]+0x8]+0x21d (0x00515094/0x005154f5)
    return (int32_t)*(int8_t *)(*(uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
}
static inline int32_t MpHiFont(CMultiplayerSetupScreen *self, const void *spr) {  // PUSH 0x15 / PUSH 0x7 on m_pHighlightSprite
    return (const void *)self->m_pHighlightSprite == spr ? 0x15 : 7;
}
// IDirectDrawSurface2::Blt = vtable +0x14 (CALL [EDX+0x14] at 0x0051511a), stdcall
static inline HRESULT MpSurfBlt(IDirectDrawSurface2 *dst, RECT *dstRc, void *src, RECT *srcRc, DWORD flags, DDBLTFX *fx) {
    typedef HRESULT (__stdcall *BltFn)(IDirectDrawSurface2 *, RECT *, void *, RECT *, DWORD, DDBLTFX *);
    return ((BltFn)(*(void ***)dst)[0x14 / 4])(dst, dstRc, src, srcRc, flags, fx);
}
// Inline teardown of the mission script globals, emitted twice in the original
// (0x00514f27..0x00514f90 and 0x0051553e..0x005155aa, identical): VM dtor + free
// when non-NULL, then free bytecode / string table / object names / object list
// unconditionally (Mem_Free(NULL) as the original) and zero each slot.
static void MpDestroyMissionScriptGlobals(void) {
    void *vm = g_MissionScriptVM_5bdeac;
    if (vm != NULL) {
        CScriptVM_dtor((CScriptVM *)vm);   // declared by scriptvm.h since I55 include
        Mem_Free(vm);
    }
    g_MissionScriptVM_5bdeac = NULL;
    Mem_Free(g_5bded8); g_5bded8 = NULL;
    Mem_Free(g_5bdebc); g_5bdebc = NULL;
    Mem_Free(g_5bdeb8); g_5bdeb8 = NULL;
    Mem_Free(g_5bded4); g_5bded4 = NULL;
}

// ===========================================================================
// 0x00513f60  CMultiplayerSetupScreen_RenderPlayerSlotsAndFortInfo
// thiscall, plain RET (0x0051448e), frame SUB ESP,0x68 (char buf[100] at ESP+0x14).
// Loop 1 (0x00513f81..0x005140be, EDI = &m_apTeamEdits[i], EBX = &m_asprNameBox[i]):
//   slot not closed (m_anSlotState[i] != 1, [EDI-0x1b7c]): dirty chat rect (+0x28),
//   font 7, chat Render; dirty team rect (+0x24), team font 0x15/7 on
//   m_asprTeamBox[i] (EBX+0x5dc); single player && i != 0 && team == team[0]:
//   SetText "Wingman", Render, SetText(team0 text) (0x00514016..0x0051403c), else
//   Render; then dirty m_arcPlayerSlotDirty[i] ([ESP+0x10] += 0x10).
//   Always: dirty name rect, name font 0x15/7 on m_asprNameBox[i], name Render.
// Loop 2 unrolled x4 (0x005140c4..0x00514487, y = 0x67/0xb2/0xfd/0x148): slot not
//   closed: font on m_asprFortNameBox[s]; fort type 2 -> "Fort: Random Fort" at
//   (0x90,y); else sprintf("Fort: %s", fort.szFortName) at (0x90,y,0x80, box
//   width-10), then font on m_asprFortClassBox[s] and fort-class string
//   (table+0x34)[fort.nFortClass] at (0x10,y).
// Reply matched the asm; no fix.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderPlayerSlotsAndFortInfo(CMultiplayerSetupScreen *self)
{
    char buf[100];
    for (int32_t i = 0; i < 4; i++) {
        if (self->m_anSlotState[i] != 1) {                                       // 0x00513f81
            CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_apChatEdits[i]->rcDirty, g_nBlitPage_5bc4d4, 0);
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);
            CMultiLineTextEdit_Render(self->m_apChatEdits[i], g_pBackBufferSurf2_5fe230);
            CSingleLineTextEdit *team = self->m_apTeamEdits[i];
            CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &team->rcDirty, g_nBlitPage_5bc4d4, 0);
            CSingleLineTextEdit_SetFont(team, MpHiFont(self, &self->m_asprTeamBox[i]));
            if (self->m_bIsSinglePlayer != 0 && i != 0 && self->m_anTeamIndex[i] == self->m_anTeamIndex[0]) {
                CSingleLineTextEdit_SetText(team, kStrWingman_56edd0);           // 0x0051401d
                CSingleLineTextEdit_Render(team, g_pBackBufferSurf2_5fe230);
                CSingleLineTextEdit_SetText(team, self->m_apTeamEdits[0]->pszText); // 0x0051403c
            } else {
                CSingleLineTextEdit_Render(team, g_pBackBufferSurf2_5fe230);    // 0x0051404c
            }
            CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_arcPlayerSlotDirty[i], g_nBlitPage_5bc4d4, 0);
        }
        CSingleLineTextEdit *name = self->m_apNameEdits[i];                     // 0x00514069
        CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &name->rcDirty, g_nBlitPage_5bc4d4, 0);
        CSingleLineTextEdit_SetFont(name, MpHiFont(self, &self->m_asprNameBox[i]));
        CSingleLineTextEdit_Render(name, g_pBackBufferSurf2_5fe230);
    }

    static const int32_t kSlotY[4] = { 0x67, 0xb2, 0xfd, 0x148 };
    for (int32_t s = 0; s < 4; s++) {
        if (self->m_anSlotState[s] == 1)                                         // 0x005140cf / 0x005141b3 / ...
            continue;
        SPlayerFortEntry *fort = &self->m_aCurrentForts[s];
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_asprFortNameBox[s]));
        if (self->m_anFortSelectionType[s] == 2) {                               // 0x005140fd
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStrFortRandom_56edbc, g_pBackBufferSurf2_5fe230, 0x90, kSlotY[s], 0, 0);
            continue;
        }
        CRT_sprintf(buf, kStrFortFmt_56edb0, fort->szFortName);                  // 0x00514131
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, buf, g_pBackBufferSurf2_5fe230, 0x90, kSlotY[s], 0x80,
                                  self->m_asprFortNameBox[s].width - 10);         // 0x00514145 SUB EAX,0xa
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_asprFortClassBox[s]));
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, MpStrings()->ppszFortClasses[fort->nFortClass],
                                  g_pBackBufferSurf2_5fe230, 0x10, kSlotY[s], 0, 0); // 0x005141a1
    }
}
RE_REPLACE_SIG(0x00513f60, CMultiplayerSetupScreen_RenderPlayerSlotsAndFortInfo, "mpsetup", "83ec685355");

// ===========================================================================
// 0x00514490  CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors
// thiscall, plain RET (0x005145d4). Multiplayer only (byte +0x1d0 != 0 -> return,
// 0x0051449f). Per slot (EBX = &m_anTeamIndex[slot], [ESP+0x10] = &m_aTeamStrings[slot]):
// inline strcmp of the team edit text ([EBX+0x1c5c] = m_apTeamEdits[slot]->+0x18)
// against m_aTeamStrings[t].pszCurrent for t < m_nTeamCount (+0x1b8, re-read per
// step 0x0051452d); the first equal t that is NOT the slot itself (CMP [ESP+0x14],EDI
// at 0x0051451f) becomes m_anTeamIndex[slot]. No match: Mem_Free the slot's own
// string when non-NULL and NULL it, Mem_Alloc(strlen+1) (0x00514578), copy with
// the NUL (REP MOVSD/MOVSB), m_anTeamIndex[slot] = slot (0x005145ab).
// Fix vs reply: sig trimmed to 5 bytes (reply gave 9).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors(CMultiplayerSetupScreen *self)
{
    if (self->m_bIsSinglePlayer != 0)
        return;
    for (int32_t slot = 0; slot < 4; slot++) {
        const char *text = self->m_apTeamEdits[slot]->pszText;                   // 0x005144e4
        int32_t matched = 0;
        for (int32_t t = 0; t < self->m_nTeamCount; t++) {
            if (strcmp(text, self->m_aTeamStrings[t].pszCurrent) == 0 && t != slot) {
                self->m_anTeamIndex[slot] = t;                                   // 0x0051453b
                matched = 1;
                break;
            }
        }
        if (matched)
            continue;
        if (self->m_aTeamStrings[slot].pszCurrent != NULL) {                     // 0x00514555
            Mem_Free(self->m_aTeamStrings[slot].pszCurrent);
            self->m_aTeamStrings[slot].pszCurrent = NULL;
        }
        size_t len = strlen(text) + 1;
        char *copy = (char *)Mem_Alloc(len);                                   // 0x00514578
        self->m_aTeamStrings[slot].pszCurrent = copy;
        memcpy(copy, text, len);
        self->m_anTeamIndex[slot] = slot;                                        // 0x005145ab
    }
}
RE_REPLACE_SIG(0x00514490, CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors, "mpsetup", "83ec188a81");

// ===========================================================================
// 0x005145e0  CMultiplayerSetupScreen_RenderGameSettingsAndButtons
// thiscall, plain RET (0x005149dd), char buf[0x34] at ESP+4.
// Dirty rects (rcDest of the sprites, +4) in asm order: mission 0x1d9c, valley
// 0x1ec8, briefing 0x1ce8, objective 0x1dd8, resources 0x1e50, skill 0x1e8c,
// regen 0x1e14 (0x005145ee..0x0051469b).
// Goal line (0x005146a0): multiplayer && missions in valley && mode 0/1 ->
//   "Goal: %s" with table +0x18 (mode 0) / +0x1c (mode 1) [m_nObjectiveIndex] at (0xe6,0x18b).
// Mission line (0x00514758): no missions -> "No Missions Available" at (0x3d,0x1a2);
//   else "Mission: %s" of m_apszMissionTitles[selected[valley]], clipped to mission
//   button width-10 (0x005147bb..0x005147ca).
// Font 7 (0x005147f3) then valley font; "Valley: %s" (table+0x14) at (0x3d,0x18b).
// Briefing font; "Goto Briefing" at (0x3d,0x1b9) when there are missions.
// Resources (no single-player test! 0x005148aa): missions && mode 0/1 -> table+0x24
//   [+0xdc] at (0x1a9,0x18b). Single player && missions (0x00514914): regen table
//   +0x2c [+0xe4] at (0x1a9,0x1b9), skill table +0x28 [+0xe0] at (0x1a9,0x1a2).
// Reply matched the asm; no fix.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderGameSettingsAndButtons(CMultiplayerSetupScreen *self)
{
    char buf[0x34];
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprMissionBtn.rcDest, g_nBlitPage_5bc4d4, 0);
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprValleyBtn.rcDest, g_nBlitPage_5bc4d4, 0);
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprBriefingBtn.rcDest, g_nBlitPage_5bc4d4, 0);
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprObjectiveBtn.rcDest, g_nBlitPage_5bc4d4, 0);
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprResourcesBtn.rcDest, g_nBlitPage_5bc4d4, 0);
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprSkillBtn.rcDest, g_nBlitPage_5bc4d4, 0);
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_sprRegenBtn.rcDest, g_nBlitPage_5bc4d4, 0);

    if (self->m_bIsSinglePlayer == 0 && self->m_anValleyMissionCount[self->m_nValleyIndex] != 0 &&
        (self->m_nGameMode == 0 || self->m_nGameMode == 1)) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprObjectiveBtn));
        STextStringTable *tab = MpStrings();
        const char *goal = self->m_nGameMode == 0 ? tab->ppszObjectivesMode0[self->m_nObjectiveIndex]
                                                  : tab->ppszObjectivesMode1[self->m_nObjectiveIndex];
        CRT_sprintf(buf, kStrGoalFmt_56ee18, goal);                              // 0x0051472b
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, buf, g_pBackBufferSurf2_5fe230, 0xe6, 0x18b, 0, 0);
    }

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprMissionBtn));
    if (self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) {
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStrNoMissions_56ee00, g_pBackBufferSurf2_5fe230, 0x3d, 0x1a2, 0, 0);
    } else {
        int32_t sel = self->m_anValleySelectedMission[self->m_nValleyIndex];    // 0x0051479d
        CRT_sprintf(buf, kStrMissionFmt_56edf4, self->m_apszMissionTitles[sel]);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, buf, g_pBackBufferSurf2_5fe230, 0x3d, 0x1a2, 0x80,
                                  self->m_sprMissionBtn.width - 10);
    }

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);                    // 0x005147f3
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprValleyBtn));
    CRT_sprintf(buf, kStrValleyFmt_56ede8, MpStrings()->ppszValleyNames[self->m_nValleyIndex]);
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, buf, g_pBackBufferSurf2_5fe230, 0x3d, 0x18b, 0, 0);

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprBriefingBtn));
    if (self->m_anValleyMissionCount[self->m_nValleyIndex] != 0)                 // 0x00514884
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, kStrGotoBriefing_56edd8, g_pBackBufferSurf2_5fe230, 0x3d, 0x1b9, 0, 0);

    if (self->m_anValleyMissionCount[self->m_nValleyIndex] != 0 &&
        (self->m_nGameMode == 0 || self->m_nGameMode == 1)) {                    // 0x005148aa
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprResourcesBtn));
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, MpStrings()->ppszResourceLevels[self->m_nResourceLevel],
                                  g_pBackBufferSurf2_5fe230, 0x1a9, 0x18b, 0, 0);
    }

    if (self->m_bIsSinglePlayer != 0 && self->m_anValleyMissionCount[self->m_nValleyIndex] != 0) { // 0x00514914
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprRegenBtn));
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, MpStrings()->ppszRegeneration[self->m_nRegeneration],
                                  g_pBackBufferSurf2_5fe230, 0x1a9, 0x1b9, 0, 0);
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_sprSkillBtn));
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, MpStrings()->ppszSkillLevels[self->m_nSkillLevel],
                                  g_pBackBufferSurf2_5fe230, 0x1a9, 0x1a2, 0, 0);
    }
}
RE_REPLACE_SIG(0x005145e0, CMultiplayerSetupScreen_RenderGameSettingsAndButtons, "mpsetup", "a0d4c45b00");

// ===========================================================================
// 0x005149e0  CMultiplayerSetupScreen_RenderTextEditCursorBlink
// thiscall, plain RET (0x00514b82). When m_bCursorBlinkVisible (+0x1c2): font 7,
// then switch on (int8) m_nActiveTextEditId (+0x1cf) through the 5-entry table at
// 0x00514b84 (DEC EAX; CMP 4; JA default):
//   1: font on m_asprNameBox[local slot] (+0x1f00 + slot*0x3c), cursor of
//      m_apNameEdits[local slot] (+0x10/+0x14);
//   2..5: font on m_asprTeamBox[id-2] (0x24dc/0x2518/0x2554/0x2590), cursor of
//      m_apTeamEdits[id-2] (0x1c68..0x1c74);
//   default: single player -> nothing; else cursor of m_apChatEdits[local slot]
//      (+0x1c/+0x20, 0x00514b30..3a).
//   "_" (0x00557a44) drawn at the cursor, align 0 maxW 0.
// Always: clock() - last (+0xe8) >= 500 (JL at 0x00514b66) -> last = clock()
// (second CALL), toggle the visible byte.
// Reply matched the asm; sig trimmed to 5 bytes (reply gave 9).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderTextEditCursorBlink(CMultiplayerSetupScreen *self)
{
    if (self->m_bCursorBlinkVisible != 0) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);               // 0x005149f9
        int32_t x = 0, y = 0;
        int draw = 1;
        int32_t id = (int32_t)self->m_nActiveTextEditId;                         // MOVSX 0x005149fe
        if (id == 1) {
            int32_t slot = self->m_nLocalPlayerSlot;
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_asprNameBox[slot]));
            x = self->m_apNameEdits[slot]->nCursorX;
            y = self->m_apNameEdits[slot]->nCursorY;
        } else if (id >= 2 && id <= 5) {
            int32_t t = id - 2;
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, MpHiFont(self, &self->m_asprTeamBox[t]));
            x = self->m_apTeamEdits[t]->nCursorX;
            y = self->m_apTeamEdits[t]->nCursorY;
        } else if (self->m_bIsSinglePlayer != 0) {                               // 0x00514b1f
            draw = 0;
        } else {
            CMultiLineTextEdit *chat = self->m_apChatEdits[self->m_nLocalPlayerSlot];
            x = chat->nCursorX;
            y = chat->nCursorY;
        }
        if (draw)
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, (const char *)kStrUnderscore_557a44,
                                      g_pBackBufferSurf2_5fe230, x, y, 0, 0);  // 0x00514b51
    }
    if (CRT_clock() - self->m_nLastCursorBlinkTime >= 500) {                     // 0x00514b56..66
        self->m_nLastCursorBlinkTime = CRT_clock();
        self->m_bCursorBlinkVisible ^= 1;
    }
}
RE_REPLACE_SIG(0x005149e0, CMultiplayerSetupScreen_RenderTextEditCursorBlink, "mpsetup", "568bf18a86");

// ===========================================================================
// 0x00514ba0  CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth
// thiscall, plain RET (0x00514f02). m_nActivePlayerCount = 0 (0x00514bb1); per
// slot (EDI = &m_apNameEdits[slot]) when m_anSlotState != m_anLastSlotState:
//  state 0 (0x00514eaa): name "Waiting...", slot != 0 -> m_abSlotOccupied = 0.
//  state 1 (0x00514dbd): with a net manager: resolve the session's local slot when
//    still < 0 and its dpid != 0 via CNetPlayerTable_FindSlotByDPID (ECX = session+4,
//    PUSH &session+0x2c) + NetPeerMask_MaskOutPlayerSlot; host (local slot 0):
//    kick the peer holding player number `slot` (FindSlotByPlayerNumber, then
//    NetSend_PeerOpcode_3A fastcall, m_abSlotKickedPending[slot] = 1 at [EDI+0x1160],
//    dpid read under the session lock and appended to m_pKickedDpidArray when non-0,
//    CDynArray_InsertAt(arr, &dpid, -1)). Then ResetPlayerSlotToDefault(slot), name
//    "Closed", occupied = 1.
//  state 2 (0x00514bea): host test via CNetPlayerTable_ResolveLocalPlayerSlot
//    (session+4) == 0, same kick; ResetPlayerSlotToDefault; single player -> name
//    "Computer"; occupied = 1; m_nNeedsRefresh = 0; then (net manager && warning
//    not shown) resolve the local slot INLINE (lock, linear dpid search over
//    nMaxPlayers, unlock, store, AND the three peer masks with 0x005423b8[slot])
//    and, host only, bandwidth = session+0xfc ? (bw*100)>>3 (unsigned) : 0x1312d0;
//    <= 20000 (signed JG at 0x00514d97) -> OK dialog + m_bBandwidthWarningShown = 1.
//  states 0 and 1 also clear m_nNeedsRefresh (+0x04, 0x00514ec2); other states do
//    nothing beyond the copy below.
// Then last = state, count++ unless closed (0x00514ec9..0x00514ee0).
// The dpid local exists only when netSlot != -1 (0x00514c3f); it never is -1 here
// (JL guard above) but the test is kept. Reply matched the asm; no fix.
// ===========================================================================
static void MpKickPeerHoldingPlayer(CMultiplayerSetupScreen *self, int32_t slot)
{
    int32_t netSlot = CNetWorldSyncManager_FindSlotByPlayerNumber(MpNetMgr(), slot); // PUSH EBP; CALL 0x0041c9b0
    if (netSlot < 0)
        return;
    NetSend_PeerOpcode_3A(MpNetMgr()->pSession, netSlot);                        // 0x00514c24
    self->m_abSlotKickedPending[slot] = 1;                                       // [EDI+0x1160]
    CNetSession *s = MpNetMgr()->pSession;
    uint32_t dpid = 0;
    int has;
    if (netSlot == -1) {
        has = 0;
    } else {
        IAT_EnterCriticalSection(&s->csLock);
        dpid = s->pPlayers[netSlot].dpid;
        IAT_LeaveCriticalSection(&s->csLock);
        has = dpid != 0;
    }
    if (has)
        CDynArray_InsertAt(self->m_pKickedDpidArray, &dpid, -1);                 // 0x00514c8b
}

void __attribute__((thiscall)) CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth(CMultiplayerSetupScreen *self)
{
    self->m_nActivePlayerCount = 0;
    for (int32_t slot = 0; slot < 4; slot++) {
        int32_t st = self->m_anSlotState[slot];
        if (st != self->m_anLastSlotState[slot]) {
            if (st == 0) {
                CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrWaitingDots3_56ee24);
                if (slot != 0)
                    self->m_abSlotOccupied[slot] = 0;                            // 0x00514eba
                self->m_nNeedsRefresh = 0;
            } else if (st == 1) {
                if (MpNetMgr() != NULL) {
                    CNetSession *s = MpNetMgr()->pSession;
                    if (s->nLocalPlayerSlot < 0 && s->dpidLocalPlayer != 0) {   // 0x00514dd2..de
                        int32_t r = CNetPlayerTable_FindSlotByDPID((uint8_t *)s + 4, &s->dpidLocalPlayer);
                        s->nLocalPlayerSlot = r;
                        if (r >= 0)
                            NetPeerMask_MaskOutPlayerSlot(r);                    // 0x00514df1
                    }
                    if (s->nLocalPlayerSlot == 0)
                        MpKickPeerHoldingPlayer(self, slot);
                }
                CMultiplayerSetupScreen_ResetPlayerSlotToDefault(self, slot);   // 0x00514e8f
                CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrClosed_56ee30);
                self->m_abSlotOccupied[slot] = 1;
                self->m_nNeedsRefresh = 0;
            } else if (st == 2) {
                if (MpNetMgr() != NULL &&
                    CNetPlayerTable_ResolveLocalPlayerSlot((uint8_t *)MpNetMgr()->pSession + 4) == 0)
                    MpKickPeerHoldingPlayer(self, slot);
                CMultiplayerSetupScreen_ResetPlayerSlotToDefault(self, slot);   // 0x00514c97
                if (self->m_bIsSinglePlayer != 0)
                    CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrComputer_56ee78);
                self->m_abSlotOccupied[slot] = 1;                                // 0x00514cb2
                self->m_nNeedsRefresh = 0;
                if (MpNetMgr() != NULL && self->m_bBandwidthWarningShown == 0) {
                    CNetSession *s = MpNetMgr()->pSession;
                    if (s->nLocalPlayerSlot < 0 && s->dpidLocalPlayer != 0) {   // 0x00514ce4..ed
                        IAT_EnterCriticalSection(&s->csLock);
                        int32_t found = -1;
                        for (int32_t i = 0; i < s->nMaxPlayers; i++) {
                            if (s->dpidLocalPlayer == s->pPlayers[i].dpid) { found = i; break; }
                        }
                        IAT_LeaveCriticalSection(&s->csLock);                    // 0x00514d19 / 0x00514f04
                        s->nLocalPlayerSlot = found;
                        if (found >= 0) {
                            uint32_t m = g_PeerSlotClearMask_5423b8[found];
                            g_5745b4 &= m;
                            g_5745b8 &= m;
                            g_5745bc &= m;
                        }
                    }
                    if (s->nLocalPlayerSlot == 0) {                              // 0x00514d62
                        int32_t raw = MpNetMgr()->pSession->nBandwidth;
                        int32_t bps = raw == 0 ? 0x1312d0 : (int32_t)(((uint32_t)raw * 100u) >> 3);
                        if (bps <= 20000) {                                      // 0x00514d92 JG
                            ShowOkModalDialog(kStrBandwidthWarn_56ee38, 0, kOkModalCallback_519320);
                            self->m_bBandwidthWarningShown = 1;
                        }
                    }
                }
            }
        }
        self->m_anLastSlotState[slot] = self->m_anSlotState[slot];               // 0x00514ec9
        if (self->m_anSlotState[slot] != 1)
            self->m_nActivePlayerCount++;
    }
}
RE_REPLACE_SIG(0x00514ba0, CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth, "mpsetup", "83ec105355");

// ===========================================================================
// 0x00514f10  CMultiplayerSetupScreen_RenderMissionListAndBriefingPreview
// thiscall, plain RET (0x00515307), DDBLTFX at ESP+0x10 (only dwSize = 0x64 and
// dwDDFX = 4 written, 0x0051513c/0x00515141; the rest is stack garbage as here).
// Valley changed (+0x34 != +0x30): tear down the mission script globals, reload
// "single"/"multi" mission script for the valley (0x00516690 RET 8), init slots
// for the valley's selected mission (0x00516790 RET 4).
// Mission list: dirty +0x29cc, font 5, valley title (table+0x44) at (0x1ea,0x49,1,0);
// rows idx = scroll .. min(count, scroll+rows) at (+0x318, y), font 8 on the selected
// row else 7, y += font line height (MOVSX [[fm+8]+0x21d]); the valley index is
// re-read after each row (0x0051509e). Down possible = count > rows && scroll+rows <
// count; up = scroll > 0. Arrows blitted with Blt (vtable+0x14) from the arrow sprite
// rcSrc: up 0x1008000 no fx, down 0x1008800 + fx (mirror).
// Selected title (font 5) at (0x1ea,0xee,1,0) when count > 0 (signed JLE 0x00515169).
// Briefing: re-format (0x005157d0) when mission or valley changed, Blt the briefing
// surface (+0x1ca0) viewport +0x398 to +0x388; on change reset both briefing arrow
// sprites to normal and the viewport to top 0 / bottom = dst height; scroll flags from
// viewport bottom < +0x128 and top > 0; arrows as above (+0x348 / +0x368).
// Finally last valley/mission = current and the WORD m_anMissionIds[sel] -> 0x005bb400.
// Reply matched the asm; no fix.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderMissionListAndBriefingPreview(CMultiplayerSetupScreen *self)
{
    DDBLTFX fx;
    if (self->m_nValleyIndex != self->m_nLastValleyIndex) {                      // 0x00514f1f
        MpDestroyMissionScriptGlobals();
        CMultiplayerSetupScreen_LoadValleyMissionScript(self, self->m_bIsSinglePlayer != 0 ? kStrSingle_54a114 : kStrMulti_54a10c,
                                                        self->m_nValleyIndex);
        CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(self, self->m_anValleySelectedMission[self->m_nValleyIndex]);
    }
    CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_rcMissionListDirty, g_nBlitPage_5bc4d4, 0);
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, MpStrings()->ppszValleyTitles[self->m_nValleyIndex],
                              g_pBackBufferSurf2_5fe230, 0x1ea, 0x49, 1, 0);   // 0x00515021

    int32_t v = self->m_nValleyIndex;
    int32_t y = self->m_nMissionListY;
    for (int32_t idx = self->m_anValleyScrollOffset[v]; idx < self->m_anValleyMissionCount[v]; idx++) {
        if (idx >= self->m_anValleyScrollOffset[v] + self->m_nVisibleMissionRows)  // 0x00515048..54
            break;
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, idx == self->m_anValleySelectedMission[v] ? 8 : 7);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_apszMissionTitles[idx], g_pBackBufferSurf2_5fe230,
                                  self->m_nMissionListX, y, 0, 0);
        y += MpFontLineHeight();
        v = self->m_nValleyIndex;                                                // 0x0051509e
    }

    v = self->m_nValleyIndex;                                                    // 0x005150ac
    int32_t cnt = self->m_anValleyMissionCount[v];
    self->m_bMissionCanScrollDown = (cnt > self->m_nVisibleMissionRows &&
                                     self->m_anValleyScrollOffset[v] + self->m_nVisibleMissionRows < cnt) ? 1 : 0;
    self->m_bMissionCanScrollUp = self->m_anValleyScrollOffset[v] > 0 ? 1 : 0;
    if (self->m_bMissionCanScrollUp != 0) {
        CSpriteSurface *a = self->m_pMissionScrollUpSprite;
        MpSurfBlt(g_pBackBufferSurf2_5fe230, &self->m_rcMissionScrollUp, a->surface, &a->rcSrc, 0x1008000, NULL);
    }
    if (self->m_bMissionCanScrollDown != 0) {
        CSpriteSurface *a = self->m_pMissionScrollDownSprite;
        fx.dwSize = 0x64;
        fx.dwDDFX = 4;
        MpSurfBlt(g_pBackBufferSurf2_5fe230, &self->m_rcMissionScrollDown, a->surface, &a->rcSrc, 0x1008800, &fx);
    }
    if (self->m_anValleyMissionCount[self->m_nValleyIndex] > 0) {                // 0x00515165
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50,
                                  self->m_apszMissionTitles[self->m_anValleySelectedMission[self->m_nValleyIndex]],
                                  g_pBackBufferSurf2_5fe230, 0x1ea, 0xee, 1, 0);
    }
    v = self->m_nValleyIndex;
    if (self->m_nLastSelectedMission != self->m_anValleySelectedMission[v] || self->m_nLastValleyIndex != v)
        CMultiplayerSetupScreen_FormatMissionBriefingSurface(self);              // 0x005151c2
    MpSurfBlt(g_pBackBufferSurf2_5fe230, &self->m_rcBriefingScreenDst, self->m_pBriefingSurface,
              &self->m_rcBriefingViewport, 0x1008000, NULL);                     // 0x005151ea
    v = self->m_nValleyIndex;
    if (self->m_nLastSelectedMission != self->m_anValleySelectedMission[v] || self->m_nLastValleyIndex != v) {
        self->m_pBriefingScrollUpSprite = &self->m_sprScrollArrowNormal;          // 0x00515210
        self->m_pBriefingScrollDownSprite = &self->m_sprScrollArrowNormal;
        self->m_rcBriefingViewport.top = 0;
        self->m_rcBriefingViewport.bottom = self->m_rcBriefingScreenDst.bottom - self->m_rcBriefingScreenDst.top;
    }
    self->m_bBriefingCanScrollDown = self->m_rcBriefingViewport.bottom < self->m_nBriefingTextHeight ? 1 : 0;
    self->m_bBriefingCanScrollUp = self->m_rcBriefingViewport.top > 0 ? 1 : 0;
    if (self->m_bBriefingCanScrollUp != 0) {
        CSpriteSurface *a = self->m_pBriefingScrollUpSprite;
        MpSurfBlt(g_pBackBufferSurf2_5fe230, &self->m_rcBriefingScrollUp, a->surface, &a->rcSrc, 0x1008000, NULL);
    }
    if (self->m_bBriefingCanScrollDown != 0) {
        CSpriteSurface *a = self->m_pBriefingScrollDownSprite;
        fx.dwSize = 0x64;
        fx.dwDDFX = 4;
        MpSurfBlt(g_pBackBufferSurf2_5fe230, &self->m_rcBriefingScrollDown, a->surface, &a->rcSrc, 0x1008800, &fx);
    }
    v = self->m_nValleyIndex;                                                    // 0x005152d8
    self->m_nLastValleyIndex = v;
    self->m_nLastSelectedMission = self->m_anValleySelectedMission[v];
    g_wCurrentBiomeId = (uint16_t)self->m_anMissionIds[self->m_anValleySelectedMission[v]]; // MOV [0x5bb400],AX
}
RE_REPLACE_SIG(0x00514f10, CMultiplayerSetupScreen_RenderMissionListAndBriefingPreview, "mpsetup", "83ec645355");

// ===========================================================================
// 0x00515310  CMultiplayerSetupScreen_HandleMissionListScrollAndSelect
// thiscall, plain RET (0x0051562f). Mouse = 0x005b7874/78, button state =
// FM_GetLeftPress(0x005b9cdc, 0, 0, 0) (byte [0x005ee710] & 1).
// Up arrow (when m_bMissionCanScrollUp): sprite = normal; mouse strictly inside
//   +0x338 rect -> sprite = hover; no press and not held >500 ms (+0x1bd) -> return;
//   press -> UI sound 0; scroll[valley]--; scroll+rows < count -> down sprite =
//   normal; return (both paths, 0x005153e1/0x005153f2).
// Down arrow (m_bMissionCanScrollDown, rect +0x358): same with scroll[valley]++ and
//   then the up sprite = normal under `LEA EDX,[ESI+0x40]; TEST EDX,EDX; JBE`
//   (0x00515495..0x005154a5): the ADDRESS of the scroll array is tested, so it is
//   always taken (digest STEP 4); kept as an unconditional store.
// Otherwise on a press: font 7, rows from scroll while idx < count and idx <
//   scroll+rows (count and end snapshotted at 0x005154f1/0x0051550c); the first row
//   whose bottom (list y + (k+1)*line height) is below the mouse y (JL 0x00515522) is
//   picked: when it is not the selected mission of the valley captured at 0x005154e1,
//   tear down the script globals, reload "single" (always single here) for the
//   current valley, init slots for idx, and copy team strings
//   m_aTeamStrings[m_anTeamIndex[s]].pszCurrent into the 4 team edits; then
//   selected[current valley] = idx.
// Reply matched the asm (the 0x005154a1 quirk it already kept); sig trimmed to 5 bytes.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_HandleMissionListScrollAndSelect(CMultiplayerSetupScreen *self)
{
    void *mouse = &g_pMouseHookMgr_5b9cdc;
    if (self->m_bMissionCanScrollUp != 0) {
        self->m_pMissionScrollUpSprite = &self->m_sprScrollArrowNormal;         // 0x00515331
        RECT *r = &self->m_rcMissionScrollUp;
        if (g_CursorX_5b7874 > r->left && g_CursorX_5b7874 < r->right &&
            g_CursorY_5b7878 > r->top && g_CursorY_5b7878 < r->bottom) {
            self->m_pMissionScrollUpSprite = &self->m_sprScrollArrowHover;      // 0x00515380
            if (!FM_GetLeftPress(mouse, 0, 0, 0) && self->m_bMouseHeldOver500ms == 0)
                return;
            if (FM_GetLeftPress(mouse, 0, 0, 0))
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);             // 0x005153b9
            self->m_anValleyScrollOffset[self->m_nValleyIndex]--;
            int32_t v = self->m_nValleyIndex;
            if (self->m_anValleyScrollOffset[v] + self->m_nVisibleMissionRows < self->m_anValleyMissionCount[v])
                self->m_pMissionScrollDownSprite = &self->m_sprScrollArrowNormal; // 0x005153e7
            return;
        }
    }
    if (self->m_bMissionCanScrollDown != 0) {
        self->m_pMissionScrollDownSprite = &self->m_sprScrollArrowNormal;       // 0x0051540d
        RECT *r = &self->m_rcMissionScrollDown;
        if (g_CursorX_5b7874 > r->left && g_CursorX_5b7874 < r->right &&
            g_CursorY_5b7878 > r->top && g_CursorY_5b7878 < r->bottom) {
            self->m_pMissionScrollDownSprite = &self->m_sprScrollArrowHover;    // 0x00515454
            if (!FM_GetLeftPress(mouse, 0, 0, 0) && self->m_bMouseHeldOver500ms == 0)
                return;
            if (FM_GetLeftPress(mouse, 0, 0, 0))
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);             // 0x0051548d
            self->m_anValleyScrollOffset[self->m_nValleyIndex]++;
            self->m_pMissionScrollUpSprite = &self->m_sprScrollArrowNormal;     // 0x005154ab (address test, always)
            return;
        }
    }
    if (!FM_GetLeftPress(mouse, 0, 0, 0))                                        // 0x005154c2
        return;
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);
    int32_t valley = self->m_nValleyIndex;                                       // EBP 0x005154e1
    int32_t lineH = MpFontLineHeight();
    int32_t bottom = self->m_nMissionListY + lineH;
    int32_t idx = self->m_anValleyScrollOffset[valley];
    int32_t cnt = self->m_anValleyMissionCount[valley];
    if (idx >= cnt)
        return;
    int32_t end = idx + self->m_nVisibleMissionRows;                             // [ESP+0x10]
    for (;;) {
        if (idx >= end)
            return;
        if (g_CursorY_5b7878 < bottom)                                       // 0x0051551c JL
            break;
        bottom += lineH;
        idx++;
        if (idx >= cnt)
            return;
    }
    if (self->m_anValleySelectedMission[valley] != idx) {                        // 0x00515531
        MpDestroyMissionScriptGlobals();
        CMultiplayerSetupScreen_LoadValleyMissionScript(self, kStrSingle_54a114, self->m_nValleyIndex);
        CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(self, idx);
        for (int32_t s = 0; s < 4; s++)                                          // 0x005155c8..0x0051561b
            CSingleLineTextEdit_SetText(self->m_apTeamEdits[s], self->m_aTeamStrings[self->m_anTeamIndex[s]].pszCurrent);
    }
    self->m_anValleySelectedMission[self->m_nValleyIndex] = idx;                 // 0x00515623
}
RE_REPLACE_SIG(0x00515310, CMultiplayerSetupScreen_HandleMissionListScrollAndSelect, "mpsetup", "515355568b");

// ===========================================================================
// I54 chunk 2: 0x00511cb0 CMultiplayerSetupScreen_HandleMouseAndKeyboardInput
// ===========================================================================
#define CSingleLineTextEdit_SetFocus  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405380)   // plain RET; dialogs.cpp:767
// OpenFortSelectionDropdown 0x005171d0 macro dropped in I55: rebuilt below.
// CMultiplayerSetupScreen_ValidateAndLaunchGame 0x005158b0 RE_FUNC macro dropped
// in I55 (0x005158b0 rebuilt below); call sites 0x00513564/0x00517d8e are direct.
#define CTacticalMapScreen_LoadWorldMapBackground RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0050cae0) // ECX = [0x005bc1f8], plain CALL (0x005134ea); rebuilt tacmap.cpp:1014


// Key gates of this screen: (held == 0 || repeat != 0) && pressed (0x00511cf8..0x00511d1c
// and 0x00511d46..0x00511d6a, again at 0x00513d87).
static inline int MpKeyGateA() {   // 0x005ee5db / 0x005ee4d3 / 0x005ee1bb
    return (g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0;
}
static inline int MpKeyGateB() {   // 0x005ee5cd / 0x005ee4c5 / 0x005ee1ad
    return (g_byte_5ee5cd == 0 || g_byte_5ee4c5 != 0) && g_byte_5ee1ad != 0;
}
static inline int MpPressed() { return FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0); }
static inline void MpUiSound(int32_t cue) { SoundPlayChannel(g_SoundMgr_5b78c8, cue); }
static inline void MpLockedDialog(const char *msg) { ShowOkModalDialog(msg, 0, kOkModalCallback_519320); }

// Inline in every team dropdown opener (zone 3 / 9 / 0x22 bodies): m_ppDropdownStrings =
// Mem_Alloc(0x10), then a Mem_Alloc(strlen+1) copy of each m_aTeamStrings[i].pszCurrent.
// The old array is NOT freed here (the dropdown close frees it, I55).
static void MpAllocTeamDropdownStrings(CMultiplayerSetupScreen *self)
{
    self->m_ppDropdownStrings = (char **)Mem_Alloc(0x10);
    for (int32_t i = 0; i < 4; i++) {
        const char *src = self->m_aTeamStrings[i].pszCurrent;
        size_t len = strlen(src) + 1;
        self->m_ppDropdownStrings[i] = (char *)Mem_Alloc(len);
        memcpy(self->m_ppDropdownStrings[i], src, len);
    }
}
// PUSH 0x44; CALL 0x00523420; NULL -> store NULL, else construct (the opener pattern)
static CMultiplayerDropdownMenu *MpNewDropdown(char **items, int32_t count, int32_t x, int32_t y, int32_t *target)
{
    CMultiplayerDropdownMenu *m = (CMultiplayerDropdownMenu *)Mem_Alloc(0x44);
    if (m == NULL)
        return NULL;
    return CMultiplayerDropdownMenu_Construct(m, items, count, x, y, target);
}

// ===========================================================================
// 0x00511cb0  CMultiplayerSetupScreen_HandleMouseAndKeyboardInput
// thiscall(self, const char **pTooltip, int32_t *pZoneId), RET 8 (0x00513ea7); the
// caller 0x00510d5a pushes &zone then &tooltip. Prologue: byte 0x005bb404 = 0,
// highlight = NULL, held-flag +0x1bd = 0, *pTooltip = "" (0x00574bf8), *pZone = 0.
// Open dropdown (+0x1c9c): hovered = UpdateMouseHover; key gate A -> UI sound 0,
//   hovered index = count-1, close; key gate B -> sound 0, close; else a press with
//   hovered 0xff -> sound 1, else a press -> sound 0, close; all exit through the
//   cursor tail 0x00513e8c.
// No dropdown: a press stamps clock() into +0x120 and resets the active edit id
//   (+0x1cf) to 6 (single player) / 0; button down for > 500 ms (JLE 0x00511e17) sets
//   +0x1bd. Then switch on the hit zone byte +0x280 (table 0x00513eac, 0x28 entries;
//   0/1 and > 0x27 go straight to the common tail 0x00513d47):
//   2..5    slot 0 name / team / fort class / fort name   6, 0xc, 0x12, 0x18  chat x4
//   7, 0xd, 0x13  ready box slots 1..3                      8, 0xe, 0x14  player type
//   9, 0xf, 0x15  team   0xa, 0x10, 0x16 fort class        0xb, 0x11, 0x17 fort name
//   0x19 valley 0x1a objective 0x1b mission 0x1c briefing 0x1d return 0x1e play game
//   0x1f resources 0x20 skill 0x21 regen 0x22..0x25 team color banner slot 0..3
//   0x26 mission list (cursor style 1 + 0x00515310) 0x27 briefing text (0x00515630).
//   The per-slot blocks are separate copies in the asm (one per slot, compared
//   instruction by instruction in this session: they differ only in the slot
//   offsets/immediates), folded here into one body per kind. "return" below = the
//   JNZ 0x00513ea2 exits that skip the cursor tail (single player in zones 3, 8,
//   9, 0xf, 0x15, 0x22..0x25).
// Common tail 0x00513d47: highlight -> BlitTransparentTo(back buffer), cursor style
//   1, dirty rect = highlight rcDest; key gate B -> edit id 6 (SP) or 0 + chat
//   SetFocus; a press -> SetFocus of the active edit (switch 0x00513f4c: 1 name of
//   the local slot, 2..5 team edits, default chat when multiplayer); *pZone =
//   hit zone + 10000 when the edit id is 6 or 0, else 0. Cursor tail: byte
//   0x005bb404 == 0 -> cursor style 0.
// Reply bugs: none in behaviour; the reply's grouped cases were checked against
// every per-slot copy. Quirks kept: the ready-box toggle is XOR with the slot
// NUMBER (XOR byte,1/2/3 at zones 7/0xd/0x13), the player-type opener tests single
// player after it already returned for it (dead +0x40 table arm), Play Game plays
// cue 0 when 0x005158b0 returns non-zero else cue 1.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_HandleMouseAndKeyboardInput(CMultiplayerSetupScreen *self,
                                                                                   const char **pTooltip, int32_t *pZoneId)
{
    g_bCursorStyleTouched_5bb404 = 0;                                            // 0x00511cbf
    self->m_pHighlightSprite = NULL;
    self->m_bMouseHeldOver500ms = 0;
    *pTooltip = (const char *)0x00574bf8;                                       // "" (ADDR_EmptyStr)
    *pZoneId = 0;

    if (self->m_pActiveDropdown != NULL) {                                      // 0x00511ce9
        uint8_t hovered = CMultiplayerDropdownMenu_UpdateMouseHover(self->m_pActiveDropdown);
        if (MpKeyGateA()) {
            MpUiSound(0);
            self->m_pActiveDropdown->m_nHoveredIndex = self->m_pActiveDropdown->m_nItemCount - 1; // 0x00511d33..37
            CMultiplayerSetupScreen_CloseActiveDropdownMenu(self);
        } else if (MpKeyGateB()) {
            MpUiSound(0);                                                        // 0x00511d8d (PUSH 0 at 0x00511d6c)
            CMultiplayerSetupScreen_CloseActiveDropdownMenu(self);
        } else if (MpPressed()) {
            if (hovered == 0xff) {
                MpUiSound(1);                                                    // 0x00511da4
            } else {
                MpUiSound(0);
                CMultiplayerSetupScreen_CloseActiveDropdownMenu(self);
            }
        }
        goto cursor_tail;
    }

    if (MpPressed()) {                                                           // 0x00511dc1
        self->m_nLastMouseClickTime = CRT_clock();
        self->m_nActiveTextEditId = self->m_bIsSinglePlayer != 0 ? 6 : 0;
    }
    if (FM_IsLeftDown() && CRT_clock() - self->m_nLastMouseClickTime > 500)     // 0x00511df9..17
        self->m_bMouseHeldOver500ms = 1;

    {
        const int32_t zone = self->m_uHitZone;                                   // MOVZX 0x00511e21
        const int32_t local = self->m_nLocalPlayerSlot;
        STextStringTable *tab = MpStrings();
        switch (zone) {
        case 0x02:                                                               // 0x00511e37 slot 0 name
            if (local != 0) break;
            if (MpPressed()) {
                MpUiSound(0);
                CSingleLineTextEdit_SetFocus(self->m_apNameEdits[0]);
                self->m_nActiveTextEditId = 1;
            }
            self->m_pHighlightSprite = &self->m_asprNameBox[0];
            *pTooltip = kStrTipName_56eda8;
            break;

        case 0x03: case 0x09: case 0x0f: case 0x15: {                           // team: 0x00511e8c / 0x005123b1 / ...
            const int32_t slot = zone == 3 ? 0 : (zone - 3) / 6;
            if (self->m_bIsSinglePlayer != 0) return;                            // JNZ 0x00513ea2
            if (slot == 0 ? local != 0
                          : !(local == slot || (local == 0 && self->m_anSlotState[slot] == 2))) break;
            if (self->m_abTeamLocked[slot] != 0) {
                if (MpPressed()) MpLockedDialog(kStrSlotLocked_56ed7c);
                break;
            }
            if (MpPressed()) {
                if (slot != 0 && self->m_abSlotOccupied[slot] != 0 && self->m_bIsSinglePlayer == 0) {
                    MpLockedDialog(kStrReadyLocked_56ecf0);                      // slots 1..3 only
                } else {
                    MpUiSound(0);
                    if (self->m_nGameMode == 0 || self->m_nGameMode == 1) {
                        self->m_nActiveTextEditId = (int8_t)(slot + 2);          // MOV byte [+0x1cf],2..5
                    } else {
                        MpAllocTeamDropdownStrings(self);
                        CSpriteSurface *box = &self->m_asprTeamBox[slot];
                        self->m_pActiveDropdown = MpNewDropdown(self->m_ppDropdownStrings, self->m_nTeamCount,
                                                                box->rcDest.left, box->rcDest.top,
                                                                &self->m_anTeamIndex[slot]);
                    }
                }
            }
            self->m_pHighlightSprite = &self->m_asprTeamBox[slot];
            *pTooltip = kStrTipTeam_56ed74;
            break;
        }

        case 0x04: case 0x0a: case 0x10: case 0x16:                              // fort class
        case 0x05: case 0x0b: case 0x11: case 0x17: {                            // fort name
            const int isName = zone == 5 || zone == 0x0b || zone == 0x11 || zone == 0x17;
            const int32_t slot = (zone - (isName ? 5 : 4)) / 6;
            if (slot == 0 ? local != 0
                          : !(local == slot || (local == 0 && self->m_anSlotState[slot] == 2))) break;
            if (self->m_abTeamLocked[slot] != 0) {
                if (MpPressed()) MpLockedDialog(kStrSlotLocked_56ed7c);
                break;
            }
            CSpriteSurface *box = isName ? &self->m_asprFortNameBox[slot] : &self->m_asprFortClassBox[slot];
            if (MpPressed()) {
                if (slot != 0 && self->m_abSlotOccupied[slot] != 0 && self->m_bIsSinglePlayer == 0) {
                    MpLockedDialog(kStrReadyLocked_56ecf0);
                } else {
                    MpUiSound(0);
                    CMultiplayerSetupScreen_OpenFortSelectionDropdown(self, slot, &box->rcDest); // PUSH rect; PUSH slot
                }
            }
            self->m_pHighlightSprite = box;
            *pTooltip = isName ? kStrTipFortress_56ed58 : kStrTipFortClass_56ed64;
            break;
        }

        case 0x06: case 0x0c: case 0x12: case 0x18: {                           // chat lines (sound only)
            const int32_t slot = zone / 6 - 1;
            if (local == slot && self->m_bIsSinglePlayer == 0 && MpPressed())
                MpUiSound(0);
            break;
        }

        case 0x07: case 0x0d: case 0x13: {                                       // ready box 0x00512131 / ...
            const int32_t slot = (zone - 1) / 6;
            if (self->m_bIsSinglePlayer != 0) break;
            if (!(local == slot || local == 0)) break;
            if (local == 0 && self->m_anSlotState[slot] == 0 && MpNetMgr() != NULL &&
                CNetWorldSyncManager_FindSlotByPlayerNumber(MpNetMgr(), slot) >= 0) break; // peer present: host cannot tick
            if (MpPressed()) {
                if (local == 0 && MpNetMgr() != NULL &&
                    CNetWorldSyncManager_FindSlotByPlayerNumber(MpNetMgr(), slot) < 0) {
                    if (self->m_anSlotState[slot] == 0) {
                        if (self->m_abSlotOccupied[slot] == 0) {
                            MpUiSound(0);                                        // PUSH EAX (= 0)
                            self->m_abSlotOccupied[slot] = 1;
                            self->m_anSlotState[slot] = 1;                       // MOV [+0xf0],EBX (1)
                        }
                    } else if (self->m_anSlotState[slot] == 1) {
                        MpUiSound(0);
                        self->m_abSlotOccupied[slot] = 0;
                        self->m_anSlotState[slot] = 0;
                    }
                } else if (self->m_abSlotOccupied[slot] == 0 && self->m_aCurrentForts[slot].nFortClass == 6) {
                    MpLockedDialog(kStrNoFortress_56ed38);                       // CMP [+0x6bc],ESI (6)
                } else {
                    MpUiSound(0);
                    self->m_abSlotOccupied[slot] ^= (uint8_t)slot;               // XOR byte,1/2/3 (quirk)
                }
            }
            self->m_pHighlightSprite = self->m_abSlotOccupied[slot] != 0 ? &self->m_asprReady[slot - 1]
                                                                         : &self->m_asprNotReady[slot - 1];
            *pTooltip = kStrTipReady_56ed30;
            break;
        }

        case 0x08: case 0x0e: case 0x14: {                                       // player type / name 0x0051226b
            const int32_t slot = (zone - 2) / 6;
            if (self->m_bIsSinglePlayer != 0) return;                            // JNZ 0x00513ea2
            if (local == 0) {
                if (self->m_abTeamLocked[slot] != 0) {                           // JNZ 0x00513b86
                    if (MpPressed()) MpLockedDialog(kStrSlotLocked_56ed7c);
                    break;
                }
                *pTooltip = kStrTipPlayerType_56ed24;
                self->m_pHighlightSprite = &self->m_asprNameBox[slot];
                if (MpPressed()) {
                    MpUiSound(0);
                    static const int32_t kTypeY[4] = { 0, 0xa9, 0xf4, 0x13f };
                    char **types = (char **)(self->m_bIsSinglePlayer != 0 ? tab->ppszSpSlotTypes : tab->ppszMpSlotTypes);
                    self->m_pActiveDropdown = MpNewDropdown(types, 2, 0x24, kTypeY[slot], &self->m_anSlotState[slot]);
                }
            }
            if (local != slot) break;                                            // CMP [EBP+0x8],slot
            if (MpPressed()) {
                if (self->m_abSlotOccupied[slot] != 0 && self->m_bIsSinglePlayer == 0) {
                    MpLockedDialog(kStrReadyLocked_56ecf0);
                } else {
                    MpUiSound(0);
                    CSingleLineTextEdit_SetFocus(self->m_apNameEdits[slot]);
                    self->m_nActiveTextEditId = 1;
                }
            }
            self->m_pHighlightSprite = &self->m_asprNameBox[slot];
            *pTooltip = kStrTipName_56eda8;
            break;
        }

        case 0x19:                                                               // valley 0x00513410
            if (local != 0) break;
            if (MpPressed()) {
                MpUiSound(0);
                self->m_pActiveDropdown = MpNewDropdown((char **)tab->ppszValleyNames, 0xc, 0x39, 0x186, &self->m_nValleyIndex);
            }
            self->m_pHighlightSprite = &self->m_sprValleyBtn;
            *pTooltip = kStrTipValley_56ecd4;
            break;

        case 0x1a:                                                               // objective 0x00513338
            if (local != 0 || self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) break;
            if (!(self->m_nGameMode == 0 || self->m_nGameMode == 1)) break;
            if (MpPressed()) {
                MpUiSound(0);
                char **objs = (char **)(self->m_nGameMode == 0 ? tab->ppszObjectivesMode0 : tab->ppszObjectivesMode1);
                self->m_pActiveDropdown = MpNewDropdown(objs, self->m_nObjectiveCount, 0xe2, 0x186, &self->m_nObjectiveIndex);
            }
            self->m_pHighlightSprite = &self->m_sprObjectiveBtn;
            *pTooltip = kStrTipObjective_56ecdc;
            break;

        case 0x1b: {                                                             // mission 0x005132a9
            if (local != 0 || self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) break;
            if (MpPressed()) {
                MpUiSound(0);
                CMultiplayerDropdownMenu *m = (CMultiplayerDropdownMenu *)Mem_Alloc(0x44);
                if (m != NULL) {
                    int32_t v = self->m_nValleyIndex;                            // re-read after the alloc
                    m = CMultiplayerDropdownMenu_Construct(m, (char **)self->m_apszMissionTitles,
                                                           self->m_anValleyMissionCount[v], 0x38, 0x19d,
                                                           &self->m_anValleySelectedMission[v]);
                }
                self->m_pActiveDropdown = m;
            }
            self->m_pHighlightSprite = &self->m_sprMissionBtn;
            *pTooltip = kStrTipMission_56ece8;
            break;
        }

        case 0x1c:                                                               // briefing 0x00513489
            if (self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) break;
            self->m_pHighlightSprite = &self->m_sprBriefingBtn;
            if (MpPressed()) {
                MpUiSound(0);
                int32_t sel = self->m_anValleySelectedMission[self->m_nValleyIndex];
                g_mainMenuSel_5bd504 = 6;                                        // MOV [0x5bd504],ESI
                g_wCurrentBiomeId = (uint16_t)self->m_anMissionIds[sel];
                CTacticalMapScreen_LoadWorldMapBackground(g_pWorldTerrain_5bc1f8);
                *((uint8_t *)g_pWorldTerrain_5bc1f8 + 0x10) = 0x0b;             // 0x005134f5
            }
            *pTooltip = kStrTipBriefing_56ecc0;
            break;

        case 0x1d:                                                               // return 0x00513504
            self->m_pHighlightSprite = &self->m_sprReturnBtn;
            if (MpPressed()) {
                MpUiSound(0);
                self->m_uExitSubState = 4;
            }
            *pTooltip = kStrTipReturn_56eca8;
            break;

        case 0x1e:                                                               // play game 0x00513543
            if (local != 0) break;
            if (MpPressed())
                MpUiSound(CMultiplayerSetupScreen_ValidateAndLaunchGame(self) != 0 ? 0 : 1);
            self->m_pHighlightSprite = &self->m_sprPlayGameBtn;
            *pTooltip = kStrPlayGame_56d4fc;
            break;

        case 0x1f:                                                               // resources 0x00513594
            if (local != 0 || self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) break;
            if (!(self->m_bIsSinglePlayer != 0 || self->m_nGameMode == 0 || self->m_nGameMode == 1)) break;
            if (MpPressed()) {
                MpUiSound(0);
                self->m_pActiveDropdown = MpNewDropdown((char **)tab->ppszResourceLevels, 3, 0x1a4, 0x186, &self->m_nResourceLevel);
            }
            self->m_pHighlightSprite = &self->m_sprResourcesBtn;
            *pTooltip = kStrTipResources_56ec9c;
            break;

        case 0x20:                                                               // skill 0x0051363b
            if (self->m_bIsSinglePlayer == 0 || self->m_anValleyMissionCount[self->m_nValleyIndex] == 0 || local != 0) break;
            if (MpPressed()) {
                MpUiSound(0);
                self->m_pActiveDropdown = MpNewDropdown((char **)tab->ppszSkillLevels, 3, 0x1a4, 0x19d, &self->m_nSkillLevel);
            }
            self->m_pHighlightSprite = &self->m_sprSkillBtn;
            *pTooltip = kStrTipSkill_56ec90;
            break;

        case 0x21:                                                               // regen 0x005136d7
            if (self->m_bIsSinglePlayer == 0 || self->m_anValleyMissionCount[self->m_nValleyIndex] == 0 || local != 0) break;
            if (MpPressed()) {
                MpUiSound(0);
                self->m_nRegeneration ^= 1;                                      // XOR [+0xe4],EBX
            }
            self->m_pHighlightSprite = &self->m_sprRegenBtn;
            *pTooltip = kStrTipRegen_56ec80;
            break;

        case 0x22: case 0x23: case 0x24: case 0x25: {                           // team colour 0x0051373d / ...
            const int32_t slot = zone - 0x22;
            if (self->m_bIsSinglePlayer != 0) return;                            // JNZ 0x00513ea2
            if (self->m_abTeamLocked[slot] != 0) {                               // -> 0x00513b86
                if (MpPressed()) MpLockedDialog(kStrSlotLocked_56ed7c);
                break;
            }
            if (slot == 0 ? local != 0
                          : !(local == slot || (local == 0 && self->m_anSlotState[slot] == 2))) break;
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
            CSpriteSurface *ban = &self->m_asprTeamColorBanner[self->m_anTeamIndex[slot]];
            {   // IDirectDrawSurface2::BltFast = vtable +0x1c (CALL [EDX+0x1c]), trans flag 0x10
                typedef HRESULT (__stdcall *BltFastFn)(IDirectDrawSurface2 *, DWORD, DWORD, void *, RECT *, DWORD);
                IDirectDrawSurface2 *bb = g_pBackBufferSurf2_5fe230;
                ((BltFastFn)(*(void ***)bb)[0x1c / 4])(bb, (DWORD)self->m_arcTeamBanner[slot].left,
                                                       (DWORD)self->m_arcTeamBanner[slot].top,
                                                       ban->surface, &ban->rcSrc, 0x10);
            }
            if (MpPressed()) {
                if (slot != 0 && self->m_abSlotOccupied[slot] != 0 && self->m_bIsSinglePlayer == 0) {
                    MpLockedDialog(kStrReadyLocked_56ecf0);                      // 0x00513c40, no tooltip
                    break;
                }
                MpUiSound(0);
                MpAllocTeamDropdownStrings(self);
                RECT *r = &self->m_arcTeamBanner[slot];
                self->m_pActiveDropdown = MpNewDropdown(self->m_ppDropdownStrings, self->m_nTeamCount,
                                                        r->right + 3, r->top - 3, &self->m_anTeamIndex[slot]);
            }
            *pTooltip = kStrTipTeamColor_56ec74;                                 // 0x00513d23
            break;
        }

        case 0x26:                                                               // mission list 0x00513d2b
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
            CMultiplayerSetupScreen_HandleMissionListScrollAndSelect(self);
            break;

        case 0x27:                                                               // briefing text 0x00513d40
            CMultiplayerSetupScreen_HandleBriefingTextScroll(self);
            break;

        default:
            break;
        }
    }

    // common tail 0x00513d47
    if (self->m_pHighlightSprite != NULL) {
        CSpriteSurface_BlitTransparentTo(self->m_pHighlightSprite, g_pBackBufferSurf2_5fe230);
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
        CDirtyRectTracker_AddDirtyRect(self->m_pDirtyRectTracker, &self->m_pHighlightSprite->rcDest, g_nBlitPage_5bc4d4, 0);
    }
    if (MpKeyGateB()) {                                                          // 0x00513d87
        if (self->m_bIsSinglePlayer != 0) {
            self->m_nActiveTextEditId = 6;
        } else {
            self->m_nActiveTextEditId = 0;
            CMultiLineTextEdit_SetFocus(self->m_apChatEdits[self->m_nLocalPlayerSlot]); // 0x00513dd3
        }
    }
    if (MpPressed()) {                                                           // 0x00513de3
        int32_t id = (int32_t)self->m_nActiveTextEditId;                         // MOVSX
        if (id == 1)
            CSingleLineTextEdit_SetFocus(self->m_apNameEdits[self->m_nLocalPlayerSlot]);
        else if (id >= 2 && id <= 5)
            CSingleLineTextEdit_SetFocus(self->m_apTeamEdits[id - 2]);
        else if (self->m_bIsSinglePlayer == 0)
            CMultiLineTextEdit_SetFocus(self->m_apChatEdits[self->m_nLocalPlayerSlot]); // 0x00513e59
    }
    if (self->m_nActiveTextEditId == 6 || self->m_nActiveTextEditId == 0)        // 0x00513e5e
        *pZoneId = (int32_t)self->m_uHitZone + 10000;
    else
        *pZoneId = 0;

cursor_tail:                                                                     // 0x00513e8c
    if (g_bCursorStyleTouched_5bb404 == 0)
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);
}
RE_REPLACE_SIG(0x00511cb0, CMultiplayerSetupScreen_HandleMouseAndKeyboardInput, "mpsetup", "518b44240c");

// ===========================================================================
// I55 (M107_reply.txt, MP setup 2/6). Bodies re-read against decomp/strat_all.asm
// in the integrating session, as for I54 above.
// ===========================================================================
#define CMultiLineTextEdit_Clear      RE_FUNC(void (__attribute__((thiscall)) *)(CMultiLineTextEdit *), 0x00405200)   // plain RET (0x00518698)
#define CFontManager_DrawWrappedTextBox RE_FUNC(void (__attribute__((thiscall)) *)(void *, const char *text, void *surface, RECT bounds, int flags), 0x00500370) // RECT by value, RET 0x1c (0x0051582a SUB ESP,0x10 copy); rebuilt font.cpp:1955
#define ConvertColor1555ToNative16Bit RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint32_t), 0x00500d80)  // ECX = 0x3e0 (0x005157d7); dialogs.cpp:772
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)  // // ADD ESP,0xc after each (0x00518435)
#define CFileDialogScreen_Construct   RE_FUNC(void *(__attribute__((thiscall)) *)(void *, void *entry, const char *ext, int, int), 0x00504ed0) // RET 0x10; rebuilt dialogs.cpp:1067

static inline CMultiplayerSetupScreen *MpScreen() { return (CMultiplayerSetupScreen *)g_pObj_5b7cec; } // [0x005b7cec]

// ===========================================================================
// 0x00515630  CMultiplayerSetupScreen_HandleBriefingTextScroll
// thiscall, plain RET (0x00515706/0x005157c5). Briefing up arrow (+0x1bf, rect +0x348):
// sprite +0x2a80 = normal; mouse strictly inside -> hover, cursor style 1; button not
// down (0x004e1730) -> return; press -> UI sound 0; viewport top/bottom (+0x39c/+0x3a4)
// both -1; bottom < text height (+0x128, JGE 0x005156f8) -> down sprite = normal;
// return. Down arrow (+0x1c1, rect +0x368, sprite +0x2a88): same with +1 and the up
// sprite reset when the new top > 0 (JLE 0x005157bb). Reply matched; sig trimmed to 5.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_HandleBriefingTextScroll(CMultiplayerSetupScreen *self)
{
    if (self->m_bBriefingCanScrollUp != 0) {
        self->m_pBriefingScrollUpSprite = &self->m_sprScrollArrowNormal;        // 0x0051564e
        RECT *r = &self->m_rcBriefingScrollUp;
        if (g_CursorX_5b7874 > r->left && g_CursorX_5b7874 < r->right &&
            g_CursorY_5b7878 > r->top && g_CursorY_5b7878 < r->bottom) {
            self->m_pBriefingScrollUpSprite = &self->m_sprScrollArrowHover;
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);           // 0x0051569c
            if (!FM_IsLeftDown())
                return;
            if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0))
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_rcBriefingViewport.top--;
            self->m_rcBriefingViewport.bottom--;
            if (self->m_rcBriefingViewport.bottom < self->m_nBriefingTextHeight)
                self->m_pBriefingScrollDownSprite = &self->m_sprScrollArrowNormal; // 0x005156fe
            return;
        }
    }
    if (self->m_bBriefingCanScrollDown != 0) {
        self->m_pBriefingScrollDownSprite = &self->m_sprScrollArrowNormal;      // 0x00515721
        RECT *r = &self->m_rcBriefingScrollDown;
        if (g_CursorX_5b7874 > r->left && g_CursorX_5b7874 < r->right &&
            g_CursorY_5b7878 > r->top && g_CursorY_5b7878 < r->bottom) {
            self->m_pBriefingScrollDownSprite = &self->m_sprScrollArrowHover;
            CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
            if (!FM_IsLeftDown())
                return;
            if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0))
                SoundPlayChannel(g_SoundMgr_5b78c8, 0);
            self->m_rcBriefingViewport.top++;
            self->m_rcBriefingViewport.bottom++;
            if (self->m_rcBriefingViewport.top > 0)
                self->m_pBriefingScrollUpSprite = &self->m_sprScrollArrowNormal; // 0x005157bd
        }
    }
}
RE_REPLACE_SIG(0x00515630, CMultiplayerSetupScreen_HandleBriefingTextScroll, "mpsetup", "568bf1578a");

// ===========================================================================
// 0x005157d0  CMultiplayerSetupScreen_FormatMissionBriefingSurface
// thiscall, plain RET (0x00515896/0x005158a8). DDBLTFX at ESP+8: dwSize 0x64, dwFillColor
// = ConvertColor1555ToNative16Bit(0x3e0) & 0xffff; colour-fill Blt (vtable+0x14, flags
// 0x1000400) of the briefing surface +0x1ca0 over rect +0x378. Missions in the valley
// (signed JLE 0x0051581c): id = m_anMissionIds[selected], record = 0x0056d670 + id*0x18
// (LEA *3, SHL 3), text = [0x005b7e3c][rec.table][rec.string + 4]; DrawWrappedTextBox
// (font manager, text, surface, rect +0x378 BY VALUE, 0); text height +0x128 = [fm +
// 0x3314]. No missions: +0x128 = rect top (+0x37c). Reply matched; sig trimmed to 5.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_FormatMissionBriefingSurface(CMultiplayerSetupScreen *self)
{
    DDBLTFX fx;
    fx.dwSize = 0x64;
    fx.dwFillColor = ConvertColor1555ToNative16Bit(0x3e0) & 0xffff;              // 0x005157e9
    MpSurfBlt(self->m_pBriefingSurface, &self->m_rcBriefingSurface, NULL, NULL, 0x1000400, &fx);
    int32_t v = self->m_nValleyIndex;
    if (self->m_anValleyMissionCount[v] > 0) {
        int32_t id = self->m_anMissionIds[self->m_anValleySelectedMission[v]];
        const int32_t *rec = (const int32_t *)LEVEL_TBL_56d670 + id * 6; // int32 rec[6] (local #define type, D11)
        const char *text = g_missionTextTable_5b7e3c[rec[0]][rec[1] + 4];     // 0x00515869 ADD ECX,4
        CFontManager_DrawWrappedTextBox(g_pFontManager_5b7e50, text, self->m_pBriefingSurface,
                                        self->m_rcBriefingSurface, 0);           // 0x00515879
        self->m_nBriefingTextHeight = *(int32_t *)((uint8_t *)g_pFontManager_5b7e50 + 0x3314);
        return;
    }
    self->m_nBriefingTextHeight = self->m_rcBriefingSurface.top;                  // 0x00515897
}
RE_REPLACE_SIG(0x005157d0, CMultiplayerSetupScreen_FormatMissionBriefingSurface, "mpsetup", "83ec64568b");

// ===========================================================================
// 0x005183e0  CMultiplayerSetupScreen_PackPlayerSlotNetState
// thiscall(slot, SNetLobbyPlayerSlotPacket *out), RET 8 (0x005184a0). Zeroes 0x82 bytes
// (REP STOSD x0x20 + STOSW), then +5 state byte, +6 occupied, +7 ready, strncpy name
// (0x13) and team text (0x1f), +0x3c team index byte, +0x3d fort type byte, +0x3e fort
// class dword, strncpy class name (fort+0x204, 0x1f) and fort name (fort+0x104, 0x1f).
// Reply matched; sig trimmed to 5.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_PackPlayerSlotNetState(CMultiplayerSetupScreen *self, int32_t slot,
                                                                              SNetLobbyPlayerSlotPacket *out)
{
    memset(out, 0, sizeof(SNetLobbyPlayerSlotPacket));
    out->uSlotState = (uint8_t)self->m_anSlotState[slot];
    out->uSlotOccupied = self->m_abSlotOccupied[slot];
    out->uSlotReady = self->m_abSlotReady[slot];
    CRT_strncpy(out->szPlayerName, self->m_apNameEdits[slot]->pszText, 0x13);
    CRT_strncpy(out->szTeamName, self->m_apTeamEdits[slot]->pszText, 0x1f);
    out->uTeamIndex = (uint8_t)self->m_anTeamIndex[slot];
    out->nFortSelectType = (int8_t)self->m_anFortSelectionType[slot];
    out->nFortClass = self->m_aCurrentForts[slot].nFortClass;                    // 0x00518475
    CRT_strncpy(out->szClassName, self->m_aCurrentForts[slot].szClassName, 0x1f);
    CRT_strncpy(out->szFortName, self->m_aCurrentForts[slot].szFortName, 0x1f);
}
RE_REPLACE_SIG(0x005183e0, CMultiplayerSetupScreen_PackPlayerSlotNetState, "mpsetup", "53568b7424");

// ===========================================================================
// 0x005184b0  CMultiplayerSetupScreen_UnpackHostSettingsNetState
// thiscall(const uint8_t *pkt), RET 4 (0x005185a3). Bytes (zero-extended) pkt[4] valley,
// [5] selected mission of the NEW valley, [6] game mode, [7] objective, [8] resources,
// [9] skill, [10] regen. Valley changed -> script teardown, reload "multi" (always),
// init slots for the valley's selected mission. Reply matched.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_UnpackHostSettingsNetState(CMultiplayerSetupScreen *self, const uint8_t *pkt)
{
    int32_t old = self->m_nValleyIndex;
    self->m_nValleyIndex = pkt[4];
    self->m_anValleySelectedMission[pkt[4]] = pkt[5];                            // 0x005184c8
    self->m_nGameMode = pkt[6];
    self->m_nObjectiveIndex = pkt[7];
    self->m_nResourceLevel = pkt[8];
    self->m_nSkillLevel = pkt[9];
    self->m_nRegeneration = pkt[10];
    if (old != self->m_nValleyIndex) {                                           // 0x00518505
        MpDestroyMissionScriptGlobals();
        CMultiplayerSetupScreen_LoadValleyMissionScript(self, kStrMulti_54a10c, self->m_nValleyIndex);
        CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(self, self->m_anValleySelectedMission[self->m_nValleyIndex]);
    }
}
RE_REPLACE_SIG(0x005184b0, CMultiplayerSetupScreen_UnpackHostSettingsNetState, "mpsetup", "8b44240456");

// ===========================================================================
// 0x005185b0  CMultiplayerSetupScreen_UnpackPlayerSlotNetState
// thiscall(slot, const SNetLobbyPlayerSlotPacket *pkt), RET 8 (0x0051867a). state =
// pkt+5; occupied = pkt+6 for slot != 0 in multiplayer, else 1 (0x005185e3); ready =
// pkt+7; SetText name (pkt+8) and team (pkt+0x1c); team index = pkt+0x3c (zero-ext),
// fort type = MOVSX pkt+0x3d, fort class = pkt+0x3e, strncpy class / fort name 0xff;
// m_nNeedsRefresh = 0. Reply matched.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_UnpackPlayerSlotNetState(CMultiplayerSetupScreen *self, int32_t slot,
                                                                                const SNetLobbyPlayerSlotPacket *pkt)
{
    self->m_anSlotState[slot] = pkt->uSlotState;
    if (slot != 0 && self->m_bIsSinglePlayer == 0)
        self->m_abSlotOccupied[slot] = pkt->uSlotOccupied;
    else
        self->m_abSlotOccupied[slot] = 1;
    self->m_abSlotReady[slot] = pkt->uSlotReady;
    CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], pkt->szPlayerName);
    CSingleLineTextEdit_SetText(self->m_apTeamEdits[slot], pkt->szTeamName);
    self->m_anTeamIndex[slot] = pkt->uTeamIndex;
    self->m_anFortSelectionType[slot] = pkt->nFortSelectType;
    self->m_aCurrentForts[slot].nFortClass = pkt->nFortClass;
    CRT_strncpy(self->m_aCurrentForts[slot].szClassName, pkt->szClassName, 0xff);
    CRT_strncpy(self->m_aCurrentForts[slot].szFortName, pkt->szFortName, 0xff);
    self->m_nNeedsRefresh = 0;                                                   // 0x00518670
}
RE_REPLACE_SIG(0x005185b0, CMultiplayerSetupScreen_UnpackPlayerSlotNetState, "mpsetup", "538b5c240c");

// ===========================================================================
// 0x00518680  CMultiplayerSetupScreen_UnpackPlayerChatTextNetState
// thiscall(slot, const char *data), RET 8. Clear the chat edit (0x00405200), then per
// line < nLineCount (+0x0c, re-read through the screen each step 0x0051871e): an empty
// remainder stores NULL into the line POINTER slot ppszLines[line] (MOV [EAX+EBP*4],0 at
// 0x005186c0 - the pointer, not the text); else len = chars up to the first 0x01 or NUL,
// REP MOVSD/MOVSB copy, line[len] = 0 (through a re-read of the edit), and only when the
// stop char was 0x01 advance past it and count the line - at a NUL the cursor stays,
// so the remaining lines repeat the last segment. Caret line (+0x14) = count-1 or 0.
// Reply bug fixed: it also wrote '\0' into the line text before NULLing the pointer.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_UnpackPlayerChatTextNetState(CMultiplayerSetupScreen *self, int32_t slot,
                                                                                    const char *data)
{
    CMultiLineTextEdit_Clear(self->m_apChatEdits[slot]);
    CMultiLineTextEdit *chat = self->m_apChatEdits[slot];
    int32_t lines = 0;
    const char *p = data;
    for (int32_t line = 0; line < chat->nLineCount; line++) {
        if (*p == 0) {
            chat->ppszLines[line] = NULL;                                        // 0x005186c0
        } else {
            uint32_t len = 0;
            char c = *p;
            while (c != 1) {                                                     // 0x005186cb
                c = p[len + 1];
                len++;
                if (c == 0)
                    break;
            }
            memcpy(chat->ppszLines[line], p, len);
            self->m_apChatEdits[slot]->ppszLines[line][len] = 0;                 // 0x00518706
            if (p[len] != 0) {
                p += len + 1;
                lines++;
            }
        }
        chat = self->m_apChatEdits[slot];
    }
    self->m_apChatEdits[slot]->nCaretLine = lines > 0 ? lines - 1 : 0;
}
RE_REPLACE_SIG(0x00518680, CMultiplayerSetupScreen_UnpackPlayerChatTextNetState, "mpsetup", "83ec08538b");

// ===========================================================================
// 0x00518760  CMultiplayerSetupScreen_CloseActiveDropdownMenu
// thiscall, plain RET (0x00518853). Open dropdown: Destruct (0x00518940) + Mem_Free +
// NULL. Team indices >= team count (signed JL 0x0051879d) -> 0; team edits re-texted
// from m_aTeamStrings[index]; m_ppDropdownStrings: free the 4 non-NULL strings (NULL
// each), then the array. Reply matched.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_CloseActiveDropdownMenu(CMultiplayerSetupScreen *self)
{
    CMultiplayerDropdownMenu *m = self->m_pActiveDropdown;
    if (m != NULL) {
        CMultiplayerDropdownMenu_Destruct(m);
        Mem_Free(m);
        self->m_pActiveDropdown = NULL;
    }
    for (int32_t i = 0; i < 4; i++)
        if (self->m_anTeamIndex[i] >= self->m_nTeamCount)
            self->m_anTeamIndex[i] = 0;
    for (int32_t i = 0; i < 4; i++)
        CSingleLineTextEdit_SetText(self->m_apTeamEdits[i], self->m_aTeamStrings[self->m_anTeamIndex[i]].pszCurrent);
    if (self->m_ppDropdownStrings != NULL) {
        for (int32_t i = 0; i < 4; i++) {
            if (self->m_ppDropdownStrings[i] != NULL) {
                Mem_Free(self->m_ppDropdownStrings[i]);
                self->m_ppDropdownStrings[i] = NULL;
            }
        }
        if (self->m_ppDropdownStrings != NULL) {
            Mem_Free(self->m_ppDropdownStrings);
            self->m_ppDropdownStrings = NULL;
        }
    }
}
RE_REPLACE_SIG(0x00518760, CMultiplayerSetupScreen_CloseActiveDropdownMenu, "mpsetup", "5356578bf9");

// ===========================================================================
// 0x00518860  CMultiplayerDropdownMenu_Construct
// thiscall(items, count, x, y, int *target), returns this, RET 0x14 (0x00518934).
// item count +0x08 = count + 1 (the extra "Cancel" row), target +0x10, initial +0x14 =
// *target clamped to 0 (JGE 0x0051887e) / count (count+1 - 1), hovered +0x18 = initial;
// item array = Mem_Alloc(4*n), each item a Mem_Alloc(strlen+1) copy (last = "Cancel"
// 0x0056e7c4); then CreateAndRenderSurface(x, y). Reply matched.
// ===========================================================================
CMultiplayerDropdownMenu *__attribute__((thiscall)) CMultiplayerDropdownMenu_Construct(CMultiplayerDropdownMenu *self, char **items,
                                                                                    int32_t count, int32_t x, int32_t y, int32_t *target)
{
    int32_t n = count + 1;
    self->m_nItemCount = n;
    self->m_pTargetValue = target;
    self->m_nInitialIndex = *target;
    if (*target < 0)
        self->m_nInitialIndex = 0;
    else if (*target >= n)
        self->m_nInitialIndex = n - 1;
    self->m_nHoveredIndex = self->m_nInitialIndex;
    self->m_ppItems = (char **)Mem_Alloc((size_t)n * 4);                       // 0x00518899
    for (int32_t i = 0; i < self->m_nItemCount; i++) {
        const char *src = i == self->m_nItemCount - 1 ? kStrCancel_56e7c4 : items[i];
        size_t len = strlen(src) + 1;
        self->m_ppItems[i] = (char *)Mem_Alloc(len);
        memcpy(self->m_ppItems[i], src, len);
    }
    CMultiplayerDropdownMenu_CreateAndRenderSurface(self, x, y);                 // 0x00518929
    return self;
}
RE_REPLACE_SIG(0x00518860, CMultiplayerDropdownMenu_Construct, "mpsetup", "8b44240853");

// ===========================================================================
// 0x00518940  CMultiplayerDropdownMenu_Destruct
// thiscall, plain RET (0x00518bb7). A real item (hovered < count-1, signed JGE) commits
// *target = hovered, then on the screen [0x005b7cec]:
//  - target == &m_anFortSelectionType[m_nDropdownSlotIndex (MOVSX +0x1d1)]: 0 -> copy
//    the default fort entry over the current one (0xc5 dwords), 1 -> fort file dialog
//    Mem_Alloc(0x530) + CFileDialogScreen_Construct(&current fort, "for", 0, 0xb) into
//    [0x005b7a80] (NULL on alloc failure), 2 -> class 7 and empty path/name bytes.
//  - target == &m_nValleyIndex or &selected[valley], hovered != initial: script
//    teardown, reload "single"/"multi" by the SP byte, init slots.
//  - single player and target == &m_anSlotState[1..3]: 0 -> 2 (closed -> computer),
//    1 stays 1.
// Always frees the item strings and the array (NULLing each). Reply matched.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerDropdownMenu_Destruct(CMultiplayerDropdownMenu *self)
{
    if (self->m_nHoveredIndex < self->m_nItemCount - 1) {
        *self->m_pTargetValue = self->m_nHoveredIndex;                           // 0x0051895a
        CMultiplayerSetupScreen *scr = MpScreen();
        int32_t ds = (int32_t)scr->m_nDropdownSlotIndex;
        if (self->m_pTargetValue == &scr->m_anFortSelectionType[ds]) {
            if (self->m_nHoveredIndex == 0) {
                scr->m_aCurrentForts[ds] = scr->m_aDefaultForts[ds];             // 0x00518a5d REP MOVSD 0xc5
            } else if (self->m_nHoveredIndex == 1) {
                void *mem = Mem_Alloc(0x530);
                if (mem != NULL) {
                    CMultiplayerSetupScreen *s2 = MpScreen();
                    g_pFileDialog = CFileDialogScreen_Construct(mem, &s2->m_aCurrentForts[(int32_t)s2->m_nDropdownSlotIndex],
                                                                kStrForExt_56c678, 0, 0xb);
                } else {
                    g_pFileDialog = NULL;                                        // 0x00518a33
                }
            } else if (self->m_nHoveredIndex == 2) {
                MpScreen()->m_aCurrentForts[(int32_t)MpScreen()->m_nDropdownSlotIndex].nFortClass = 7;
                MpScreen()->m_aCurrentForts[(int32_t)MpScreen()->m_nDropdownSlotIndex].szFilePath[0] = 0;
                MpScreen()->m_aCurrentForts[(int32_t)MpScreen()->m_nDropdownSlotIndex].szFortName[0] = 0;
            }
        } else if ((self->m_pTargetValue == &scr->m_nValleyIndex ||
                    self->m_pTargetValue == &scr->m_anValleySelectedMission[scr->m_nValleyIndex]) &&
                   self->m_nInitialIndex != self->m_nHoveredIndex) {             // 0x00518a7c
            MpDestroyMissionScriptGlobals();
            CMultiplayerSetupScreen *s2 = MpScreen();
            CMultiplayerSetupScreen_LoadValleyMissionScript(s2, s2->m_bIsSinglePlayer != 0 ? kStrSingle_54a114 : kStrMulti_54a10c,
                                                            s2->m_nValleyIndex);
            s2 = MpScreen();
            CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(s2, s2->m_anValleySelectedMission[s2->m_nValleyIndex]);
        }
        scr = MpScreen();                                                        // 0x00518b37
        if (scr->m_bIsSinglePlayer != 0) {
            for (int32_t s = 1; s < 4; s++) {
                if (self->m_pTargetValue == &scr->m_anSlotState[s]) {
                    if (*self->m_pTargetValue == 0)
                        *self->m_pTargetValue = 2;                               // 0x00518b68
                    else if (*self->m_pTargetValue == 1)
                        *self->m_pTargetValue = 1;
                    break;
                }
            }
        }
    }
    for (int32_t i = 0; i < self->m_nItemCount; i++) {
        if (self->m_ppItems[i] != NULL) {
            Mem_Free(self->m_ppItems[i]);
            self->m_ppItems[i] = NULL;
        }
    }
    if (self->m_ppItems != NULL) {
        Mem_Free(self->m_ppItems);
        self->m_ppItems = NULL;
    }
}
RE_REPLACE_SIG(0x00518940, CMultiplayerDropdownMenu_Destruct, "mpsetup", "53558be933");

// ===========================================================================
// 0x00518bc0  CMultiplayerDropdownMenu_CreateAndRenderSurface
// thiscall(x, y), RET 8 (0x00518dd2). Font 7; line height +0x1c = MOVSX [[fm+8]+0x21d];
// H = lineH*count + 0x14, W = screen m_sprDropdownBorderT.width (+0x2758); surface +0x40
// = QuickSurfaceCreate(W, H); local rect {0,0,W,H}. y < 0 -> 0, y+H > screen height
// (MOVSX [0x005b7834]) -> top = height-H; x likewise with [0x005b75e0]; right/bottom =
// left/top + W/H. Fill (dwSize 0x64, dwFillColor 2, flags 0x1000400) over the local
// rect; BltFast (vtable+0x1c, 0x10): top border at (0,0), bottom at (0, H - B.height),
// left at (0, T.height) and right at (W - R.width, T.height) both clipped by a stack
// rect {0, 0, own width, H - B.height - T.height}; items at (6, 10 + i*lineH), font 8 on
// the hovered row else 7. Reply matched.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerDropdownMenu_CreateAndRenderSurface(CMultiplayerDropdownMenu *self, int32_t x, int32_t y)
{
    typedef HRESULT (__stdcall *BltFastFn)(IDirectDrawSurface2 *, DWORD, DWORD, void *, RECT *, DWORD);
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);
    int32_t lineH = MpFontLineHeight();
    self->m_nLineHeight = lineH;
    int32_t h = lineH * self->m_nItemCount + 0x14;
    int32_t w = MpScreen()->m_sprDropdownBorderT.width;                          // [+0x2758]
    IDirectDrawSurface2 *surf = (IDirectDrawSurface2 *)QuickSurfaceCreate(w, h);
    self->m_pSurface = surf;
    self->m_rcLocal.top = 0;
    self->m_rcLocal.left = 0;
    self->m_rcLocal.right = w;
    self->m_rcLocal.bottom = h;
    if (y < 0) y = 0;
    self->m_rcScreen.top = y + h > (int32_t)g_nScreenHeight_5b7834 ? (int32_t)g_nScreenHeight_5b7834 - h : y;
    if (x < 0) x = 0;
    self->m_rcScreen.left = x + w > (int32_t)g_nScreenWidth_5b75e0 ? (int32_t)g_nScreenWidth_5b75e0 - w : x;
    self->m_rcScreen.right = self->m_rcScreen.left + w;
    self->m_rcScreen.bottom = self->m_rcScreen.top + h;
    DDBLTFX fx;
    fx.dwSize = 0x64;
    fx.dwFillColor = 2;
    MpSurfBlt(surf, &self->m_rcLocal, NULL, NULL, 0x1000400, &fx);               // 0x00518cb1
    CMultiplayerSetupScreen *scr = MpScreen();
    ((BltFastFn)(*(void ***)self->m_pSurface)[0x1c / 4])(self->m_pSurface, 0, 0, scr->m_sprDropdownBorderT.surface,
                                                         &scr->m_sprDropdownBorderT.rcSrc, 0x10);
    scr = MpScreen();
    ((BltFastFn)(*(void ***)self->m_pSurface)[0x1c / 4])(self->m_pSurface, 0, (DWORD)(h - scr->m_sprDropdownBorderB.height),
                                                         scr->m_sprDropdownBorderB.surface, &scr->m_sprDropdownBorderB.rcSrc, 0x10);
    scr = MpScreen();
    RECT side;
    side.left = 0;
    side.top = 0;
    side.right = scr->m_sprDropdownBorderL.width;                                // [+0x26e0]
    side.bottom = h - scr->m_sprDropdownBorderB.height - scr->m_sprDropdownBorderT.height;
    ((BltFastFn)(*(void ***)self->m_pSurface)[0x1c / 4])(self->m_pSurface, 0, (DWORD)scr->m_sprDropdownBorderT.height,
                                                         scr->m_sprDropdownBorderL.surface, &side, 0x10);
    scr = MpScreen();
    side.right = scr->m_sprDropdownBorderR.width;                                // [+0x271c]
    ((BltFastFn)(*(void ***)self->m_pSurface)[0x1c / 4])(self->m_pSurface, (DWORD)(w - scr->m_sprDropdownBorderR.width),
                                                         (DWORD)scr->m_sprDropdownBorderT.height,
                                                         scr->m_sprDropdownBorderR.surface, &side, 0x10);
    int32_t ty = 10;
    for (int32_t i = 0; i < self->m_nItemCount; i++) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, i == self->m_nHoveredIndex ? 8 : 7);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_ppItems[i], self->m_pSurface, 6, ty, 0, 0);
        ty += self->m_nLineHeight;
    }
}
RE_REPLACE_SIG(0x00518bc0, CMultiplayerDropdownMenu_CreateAndRenderSurface, "mpsetup", "83ec745355");

// ===========================================================================
// 0x00518de0  CMultiplayerDropdownMenu_UpdateMouseHover
// thiscall, plain RET, returns AL. Mouse outside the screen rect (+0x30..+0x3c,
// inclusive edges: JL/JG) -> 0xff. Else cursor style 1; rows from top+10 while row
// top <= bottom-10: mouse y in [row, row+lineH) picks the row, stop after count rows.
// A changed row redraws the old one in font 7 and the new one in font 8 at
// (6, idx*lineH + 10) and stores it; returns the (low byte of the) hovered index.
// Reply matched.
// ===========================================================================
uint8_t __attribute__((thiscall)) CMultiplayerDropdownMenu_UpdateMouseHover(CMultiplayerDropdownMenu *self)
{
    if (g_CursorX_5b7874 < self->m_rcScreen.left || g_CursorX_5b7874 > self->m_rcScreen.right ||
        g_CursorY_5b7878 < self->m_rcScreen.top || g_CursorY_5b7878 > self->m_rcScreen.bottom)
        return 0xff;                                                             // 0x00518edb OR AL,0xff
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);
    int32_t row = self->m_rcScreen.top + 10;
    int32_t maxB = self->m_rcScreen.bottom - 10;
    int32_t old = self->m_nHoveredIndex;
    int32_t hov = old;
    int32_t idx = 0;
    while (row <= maxB) {
        if (g_CursorY_5b7878 >= row && g_CursorY_5b7878 < row + self->m_nLineHeight) {
            hov = idx;                                                           // 0x00518e60
            break;
        }
        idx++;
        if (idx == self->m_nItemCount)
            break;
        row += self->m_nLineHeight;
    }
    if (hov != old) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 7);
        int32_t o = self->m_nHoveredIndex;
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_ppItems[o], self->m_pSurface, 6,
                                  self->m_nLineHeight * o + 10, 0, 0);
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 8);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->m_ppItems[hov], self->m_pSurface, 6,
                                  hov * self->m_nLineHeight + 10, 0, 0);
        self->m_nHoveredIndex = hov;
    }
    return (uint8_t)self->m_nHoveredIndex;
}
RE_REPLACE_SIG(0x00518de0, CMultiplayerDropdownMenu_UpdateMouseHover, "mpsetup", "a174785b00");

// ===========================================================================
// 0x00518ee0  CMultiplayerLobbySavedState_Clear
// thiscall, plain RET (0x00518f4a), RETURNS this: 0x00518ee0 MOV EAX,ECX and EAX is never
// touched again; the only caller stores it, 0x00424f13 CALL / 0x00424f18 MOV [0x005b7e44],EAX
// (W11 session 5: the void version left a stray EAX in the saved-state pointer, so
// Single Mission launch wrote 0x1a78 bytes into someone else's heap block). For both 4-entry fort arrays (+0x1d8, +0xe28): the
// +0x308/+0x30c/+0x310 dwords and the first bytes of class name/fort name/path zeroed
// (EDX = entry+0x308, -0x104/-0x204/-0x304); valid byte +0x1d5 = 0. Reply matched; sig
// trimmed to 5 bytes (reply gave 9).
// ===========================================================================
CMultiplayerLobbySavedState *__attribute__((thiscall)) CMultiplayerLobbySavedState_Clear(CMultiplayerLobbySavedState *self)
{
    for (int32_t i = 0; i < 4; i++) {
        SPlayerFortEntry *f = &self->m_aCurrentForts[i];
        f->pNext = NULL; f->unk_308 = 0; f->unk_310 = 0;
        f->szClassName[0] = 0; f->szFortName[0] = 0; f->szFilePath[0] = 0;
    }
    for (int32_t i = 0; i < 4; i++) {
        SPlayerFortEntry *f = &self->m_aDefaultForts[i];
        f->pNext = NULL; f->unk_308 = 0; f->unk_310 = 0;
        f->szClassName[0] = 0; f->szFortName[0] = 0; f->szFilePath[0] = 0;
    }
    self->m_bIsValid = 0;                                                        // 0x00518f42
    return self;                                                                 // EAX = ECX since 0x00518ee0
}
RE_REPLACE_SIG(0x00518ee0, CMultiplayerLobbySavedState_Clear, "mpsetup", "8bc15356be");

// ===========================================================================
// I55 chunk 2/6 (session 281): M107 0x00516500..0x00517a80, prepared by AI Studio
// P107c..P107h and audited by Gemini (the 0x00516790 fort-header class-byte fix
// headerV12[0x11]/headerOld[0x18] is included). All eight are NOT TESTABLE
// (file manager / script VM / DirectPlay lobby / heap), each body re-checked
// against decomp/strat_all.asm in this session.
// ===========================================================================
// file streams (names per globals.h comments + fortfile.cpp; vfs.h g_pFileManager
// is the typed CFileManager singleton view of g_pFileManager_5eaec0)
#define VFS_Open       RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open; 4 stack args; CALL at 0x00516539 (no caller ADD ESP)
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)  // RET 4 (explore.cpp:2212); rebuilt in vfs.cpp
#define VFS_NotifyRead RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de290)  // ECX=stream EDX=bytes (0x005165b0)
#define VFS_NotifyWrite RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de2c0) // ECX=stream EDX=bytes (0x00516650)

// mission-script globals (existing globals.h views; g_WorldId_544e94 / g_ActiveAIScriptDirBuf
// are the valley/world index and script-path buffer the MP setup also drives)
#define g_pScriptVM_5bdeac              g_MissionScriptVM_5bdeac   // CScriptVM * (globals.h:1111)
#define g_apszValleyScriptPaths_566f18  ((const char *const *)(uintptr_t)0x00566f18) // array AT 0x566f18 (MOV EDI,[EBP*4+0x566f18] 0x0051669a), not a pointer stored there; 13 valley script paths (MOV EAX,[0x566f1c+idx*4] region at 0x005166ba)
#define Explore_FatalErrorExit          RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x004ad770) // ECX = message (explore.cpp:3319)
#define Mission_LoadMissionScriptFile   RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba480) // ECX = script name (scriptvm.cpp:4629)
#define ScanDirectoryAndBuildSortedFileList RE_FUNC(SPlayerFortEntry *(__attribute__((fastcall)) *)(const char *dirPath, const char *ext, int32_t *outCount), 0x004f3090) // RET 4 (dialogs.cpp:796)
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // component.cpp:70 canonical

// packet dispatcher (P107g; offsets from 0x0051788e..0x00517a45 read this session):
// SNetHandlerEntry and CNetPacketDispatcher are in mpsetup.h (one definition, work
// log 11.54). +0x00 is the CDynArray of records: its +0x00 data pointer (MOV ECX,[EAX]
// 0x005179be -> [ESI+0x04]) and +0x04 count (MOV EAX,[EAX+0x4] 0x005179c7 -> [ESI+0x08]).

#define CNetSyncBarrier_ResetReadyFlags   RE_FUNC(void (__attribute__((thiscall)) *)(void *handler), 0x0040ef80) // ECX = 0x3B handler (0x00517a63, plain RET caller)
#define CNetPacketDispatcher_RebuildAndSortHandlerTable RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *), 0x00410660) // 0x0051789f (no caller adjust)
#define CNetPacketDispatcher_DestroyHandlerAt           RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t index), 0x00411060) // 0x005179e0
#define CNetWorldSyncManager_ResetWorldState            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0041cba0) // ECX = manager, no stack args (0x00517977)
#define CNetWorldSyncManager_PumpNetwork                RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0041cef0) // ECX = manager (0x00517b55)
#define CNetWorldSyncManager_ShutdownAndDestroyGlobal   RE_FUNC(void (__attribute__((fastcall)) *)(void **ppManager, int32_t flag), 0x0041ce00) // ECX = ADDRESS of [0x00574644], EDX = 0 (0x00517c26..2b)
#define CNetPacketDispatcher_FindHandlerObjectByOpcode  RE_FUNC(void *(__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t wireOpcode), 0x00412c80) // RET 4-ish (0x00517c00, no caller adjust)
#define CNetPlayerTable_SetPlayerName                   RE_FUNC(void (__attribute__((thiscall)) *)(void *table, int32_t slot, const char *name), 0x00412ad0) // ECX = session+4 (0x00517ef9/efc)
#define CNetLobbySync_SendSlotData_38                   RE_FUNC(void (__attribute__((thiscall)) *)(void *handler37, void *session, int32_t slot, const void *pkt), 0x0040b2b0) // 3 stack args (0x00517ea8..aa)
#define CNetLobbySync_PopUpdatedSlotData_38             RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *handler37, int32_t slot, void *out), 0x0040b350) // 0x00517e17
#define CNetPlayerStateSync_SendPlayerString_39         RE_FUNC(void (__attribute__((fastcall)) *)(void *handler39, void *edxSession, void *session, int32_t slot, const char *text), 0x0040adf0) // ECX = h39 EDX = session + 3 stack (0x00518012..1a)
#define CNetPlayerStateSync_PopUpdatedPlayerString      RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *handler39, int32_t slot, char *out256), 0x0040aea0) // 0x00517e4a
#define CNetLobbySync_PopUpdatedSetting_37              RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *handler37, void *out12), 0x0040b310) // RET 4 (0x00517d44)
#define CNetTransport_LockSessionViaDummyGroup          RE_FUNC(void (__attribute__((thiscall)) *)(void *session), 0x0040fc00) // ECX = [manager] (0x00518106), plain RET
typedef DWORD (__stdcall *FnTimeGetTime)(void);   // M126a: DWORD = mingw timeapi.h timeGetTime return
#define g_pfnTimeGetTime_6007b0                         timeGetTime // CALL [0x006007b0] at 0x00517c3d/0x00518128
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call

// the dispatcher rebuild inlined at 0x005179ab..0x00517a45 (only the 0x3B lookup in
// 0x005177a0 uses the inline form; the 0x37/0x39 lookups call 0x00410660 instead)
static void RebuildPacketDispatcherInline(CNetPacketDispatcher *pDisp)
{
    if (pDisp->bNeedsRebuild == 0)
        return;
    CDynArray *pSrc = pDisp->pArray;                                     // 0x005179b4
    pDisp->pSortedTable = (pSrc != NULL) ? (SNetHandlerEntry *)pSrc->pData : NULL; // 0x005179c2
    pDisp->nSortedCount = (pSrc != NULL) ? pSrc->nCount : 0;             // 0x005179d2
    pDisp->bHasPreSendHooks = 0;                                         // 0x005179d5
    pDisp->bHasPostSendHooks = 0;                                        // 0x005179d8
    for (int32_t i = 0; i < pDisp->nSortedCount; ++i)                    // count re-read per test 0x005179e5
        CNetPacketDispatcher_DestroyHandlerAt(pDisp, i);                 // 0x005179e0
    CRT_qsort((void *)pDisp->pSortedTable, (uint32_t)pDisp->nSortedCount, 0x0c, // 0x005179f0..fc
              CNetHandlerEntry_Compare);
    CNetPacketDispatcher_InstantiateAllHandlers(pDisp);                  // 0x00517a06
    int32_t n = pDisp->nSortedCount;                                     // MOV EDX,[ESI+0x8] 0x00517a0b
    for (int32_t i = 0; i < n; ++i) {
        uint8_t *pObj = (uint8_t *)pDisp->pSortedTable[i].pHandlerObj;   // 0x00517a1f
        if (*(int32_t *)(pObj + 0x08) != 0)
            pDisp->bHasPreSendHooks = 1;                                 // 0x00517a26
        if (*(int32_t *)(pObj + 0x0c) != 0)
            pDisp->bHasPostSendHooks = 1;                                // 0x00517a30
        if (pDisp->bHasPreSendHooks != 0 && pDisp->bHasPostSendHooks != 0)
            break;                                                       // 0x00517a33..3b
    }
    pDisp->bNeedsRebuild = 0;                                            // 0x00517a45
}

// ===========================================================================
// 0x005177a0  CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks
// __thiscall(this), plain RET (0x00517a6d/0x00517a7c); body read in full (dump
// 360834..361092). Resolves the local player slot when < 0 via
// CNetPlayerTable_FindSlotByDPID(ECX = session+4, &session+0x2c) storing at
// +0x30 and NetPeerMask_MaskOutPlayerSlot (0x005177ba..d5); when the slot is 0
// registers the lobby callbacks with CNetWorldSyncManager_SetCallbacks
// (screen, 0x00517530 join, 0x005175a0 leave, 0x00517740 server-down at
// 0x005177f9), clears m_abSlotKickedPending[0..3] and seeds m_abLastHostSettings
// +0x2a98..+0x2a9f with valley/mission/mode/objective/resource/skill/regen bytes
// (0x00517818..67). Then three handler lookups (opcode table init at
// g_bNetOpcodeTableInit_573d38/0x00573d3c, dispatcher = [[0x574644]->pSession+0x8c, rebuild via
// 0x00410660 when +0x0c set, binary search 0x00410fb0, entry+0x08 = handler):
// wire 0x37 (lobby sync, seq counters zeroed at handler+0x3c..0x47/+0x4c..0x57
// 0x00517916..27), wire 0x39 (player-string, counters at handler+0x24..0x2f/
// +0x34..0x3f 0x00517929..3a) - both stored even when NULL, the zeroing then
// faults (ORIGINAL behaviour kept). Packs the 4 slot packets into
// m_abLastSlotPackets (stride 0x82, direct call of the rebuilt
// CMultiplayerSetupScreen_PackPlayerSlotNetState at 0x00517948), zeroes
// m_uNextPeriodicSyncTick/m_szLastSentChat[0]/the two chat ticks (0x00517959..6b),
// CNetWorldSyncManager_ResetWorldState (0x00517977), and for wire 0x3B runs the
// inline rebuild (0x005179ab..0x00517a45) then CNetSyncBarrier_ResetReadyFlags
// on the handler - ECX = 0 when the dispatcher or entry is NULL (0x00517a6e..72,
// ORIGINAL NULL call kept).
// ===========================================================================
#ifdef STRAT_STANDALONE
// ===========================================================================
// 128-fix-8b: the three lobby callbacks registered at 0x005177f3..f9 (PUSH 0x517740,
// 0x5175a0, 0x517530, then PUSH self -> CNetWorldSyncManager_SetCallbacks stores
// self,+0x54,+0x58,+0x5c). LAB_ labels, not functions.tsv entries: check_hooks.py
// rule (a) forbids a hook, so these are standalone-only bodies wired by pointer at
// the SetCallbacks site below (asm dumps 00517530..00517796 read this session).
// The manager calls them ECX = stored self and EDX = a value; cb1/cb2 additionally
// carry ONE stack argument (both RET 0x4; cb3 has none, RET 0 at 0x00517796) ->
// GCC fastcall models ECX/EDX + callee-popped stack args exactly.
#define CNetWorldSyncManager_SetPlayerSlotField0 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, uint32_t), 0x0041ca90) // RET 8 (asm 0x0041caaa/0x0041caaf seen this session), 2 stack args. The two lobby-callback sites pass the roles INVERTED (verified 0x0051756d/6e and 0x005175d0/d2 this session): at 0x0051756f arg1 = EDX value (PUSH ESI i first, PUSH EBP value last), at 0x005175d3 arg1 = nSlot (PUSH -0x1 first, PUSH EDI last); keep each site's positional order.
#define kStrLeftTheGame_56efcc       ((const char *)(uintptr_t)0x0056efcc) // " has left the game." (Ghidra read this session)
#define kStrServerLost_56efe0        ((const char *)(uintptr_t)0x0056efe0) // "Server connection lost." (Ghidra read this session)

// 0x00517530 (cb1): for the FIRST slot i whose m_anSlotState[i] == 0 (array at
// +0xec, 0x0051753a) and for which no net player exists (FindSlotByPlayerNumber
// < 0), forward the EDX value to CNetWorldSyncManager_SetPlayerSlotField0, reset
// the slot to default, clear m_abSlotKickedPending[i] (+0x2db8, 0x0051757c) and
// return 1; return 0 when no slot qualifies (0x0051755e).
// Asm label: a bare extern "C" fastcall gets decorated `@Name@12` by MinGW-GCC, so
// diff_emulate's `_<name>_<8hex>` pairing symbol would never exist (a `static` body
// is C++-mangled likewise). The label forces the plain `_..._00517530` symbol.
extern "C" int32_t __attribute__((fastcall)) LobbyCb_ReseedVacantSlot_00517530(
    CMultiplayerSetupScreen *, uint32_t, int32_t) asm("_LobbyCb_ReseedVacantSlot_00517530");
extern "C" int32_t __attribute__((fastcall)) LobbyCb_ReseedVacantSlot_00517530(
    CMultiplayerSetupScreen *self, uint32_t uFieldValue, int32_t nStackArgUnused)
{
    (void)nStackArgUnused;                        // caller PUSHes it, RET 0x4 pops it
    for (int32_t i = 0; i < 4; i++) {             // 0x00517555..5c
        if (self->m_anSlotState[i] != 0)
            continue;                             // 0x00517543 JNZ
        if (CNetWorldSyncManager_FindSlotByPlayerNumber(g_NetSession_574644, i) >= 0)
            continue;                             // 0x00517551/53 JL 0x00517567
        CNetWorldSyncManager_SetPlayerSlotField0(g_NetSession_574644, uFieldValue, i); // 0x0051756f (PUSH ESI i, PUSH EBP value: leftmost = value; A977p)
        CMultiplayerSetupScreen_ResetPlayerSlotToDefault(self, i);                    // 0x00517577
        self->m_abSlotKickedPending[i] = 0;       // 0x0051757c [EBX+ESI*4+0x2db8]
        return 1;                                 // 0x00517587
    }
    return 0;                                     // 0x0051755e XOR EAX
}

// 0x005175a0 (cb2): the player of net slot EDI left. Resolve the player number
// (0x0041ca30; < 0 -> return 1), reset that slot to default (0x00517430), write
// field 0 = -1 (0x0041ca90), read the slot's DPID under the CNetPlayerTable CS
// ([0x0060058c]/[0x00600618], entry stride 0x20 at pSlots + slot*0x20; 0 when
// slot == -1) and take that DPID out of m_pKickedDpidArray (a CDynArray). When the
// array is EMPTY show "<stack-arg name> has left the game." as Ok modal; when it is
// non-empty the ORIGINAL compares ONLY the first element and never advances ECX:
// no match is an infinite spin (hang) - kept, never "fixed".
static int32_t __attribute__((fastcall)) LobbyCb_PlayerLeft_005175a0(
    CMultiplayerSetupScreen *self, int32_t nSlot, const char *szPlayerName)
{
    int32_t nPlayer = CNetWorldSync_GetPlayerNumberBySlot(g_NetSession_574644, nSlot); // 0x005175b5
    if (nPlayer < 0)
        return 1;                                        // 0x005175bc JL 0x00517728
    CMultiplayerSetupScreen_ResetPlayerSlotToDefault(self, nPlayer); // 0x005175c5 (PUSH EAX = nPlayer)
    CNetWorldSyncManager_SetPlayerSlotField0(g_NetSession_574644, nSlot, (uint32_t)-1); // 0x005175d3 PUSH -0x1

    CNetPlayerTable *pTable = (CNetPlayerTable *)((uint8_t *)MpNetMgr()->pSession + 4); // 0x005175d8/dd
    uint32_t uDpid;
    if (nSlot == -1) {                                   // 0x005175e2 CMP EDI,-1
        uDpid = 0;                                       // 0x005175e7 XOR EBX,EBX
    } else {
        IAT_EnterCriticalSection(&pTable->cs);           // 0x005175ef [0x0060058c], &table+0x30
        uDpid = *(const uint32_t *)((const uint8_t *)pTable->pSlots
                  + (uint32_t)nSlot * 0x20);             // 0x005175f5..01 (PUSH EBX + store
        IAT_LeaveCriticalSection(&pTable->cs);           //   scratch [ESP+0x14], reload 0x0051760b)
    }
    if (nSlot == 0)
        return 1;                                        // 0x00517611 JZ 0x00517728

    CDynArray *pKick = (CDynArray *)self->m_pKickedDpidArray; // 0x00517617 [EBP+0x2db4]
    int32_t nIdx = -1;                                   // 0x00517632 OR EDX,0xffffffff
    if (pKick != NULL && pKick->nCount > 0) {            // 0x00517635 TEST EAX / JLE 0x00517645
        // 0x00517639..43: CMP [ECX],EBX with ECX NEVER advanced: mismatch = original
        // spins forever (a 1998 hang). volatile keeps the reload; behaviour kept.
        volatile const uint32_t *pFirst = (volatile const uint32_t *)pKick->pData;
        while (nIdx < 0) {
            if (*pFirst == uDpid)
                nIdx = 0;
        }
    }
    if (nIdx < 0) {                                      // 0x00517645/47 JL 0x005176c2
        char szBuf[0x104];                               // ONE buffer: [ESP+0x14] before the
        size_t nName = strlen(szPlayerName) + 1;         //   PUSH cb (0x005176ce) = [ESP+0x18]
        memcpy(szBuf, szPlayerName, nName);              //   after (0x005176e3): ORIGINAL copy
        size_t nUsed = strlen(szBuf);                    // SCASB 0x0051770c
        memcpy(szBuf + nUsed, kStrLeftTheGame_56efcc,   // 0x005176f5..1d: append the suffix
               strlen(kStrLeftTheGame_56efcc) + 1);      //   over the name's NUL
        ShowOkModalDialog(szBuf, 0, kOkModalCallback_519320); // ECX=buf EDX=0 PUSH 0x519320
        return 1;                                        // 0x00517728..37
    }
    if (pKick == NULL)                                   // 0x00517649/4b (unreachable: nIdx
        return 1;                                        //   set only when pKick != NULL)
    if (nIdx >= pKick->nCount)
        return 1;                                        // 0x00517654/56 JGE 0x00517728
    uint8_t *pData = (uint8_t *)pKick->pData;
    int32_t nMove = pKick->nCount - nIdx - 1;            // 0x00517666..6a
    if (nMove > 0)
        crt_memmove(pData + nIdx * pKick->nElemSize,    // 0x00517678 CALL 0x00527ee0
                    pData + (nIdx + 1) * pKick->nElemSize,
                    (size_t)nMove * pKick->nElemSize);
    pKick->nCount--;                                     // 0x00517689
    if (pKick->bZeroInit == 0)
        return 1;                                        // 0x0051768c..8e JZ 0x00517728
    memset((uint8_t *)pKick->pData + (size_t)pKick->nCount * pKick->nElemSize, 0,
           (size_t)pKick->nElemSize);                    // 0x00517694..ad REP STOSD/STOSB
    return 1;                                            // 0x005176b0 (all paths return 1)
}

// 0x00517740 (cb3): copy the fixed "Server connection lost." string at 0x0056efe0
// into a 0x100 stack buffer (0x00517748 LEA EDX,[ESP] + SCASB/MOVSD/MOVSB), show the
// Ok modal with kOkModalCallback_519320, set m_uExitSubState = 4 (0x00517781) and
// return 1 (RET 0: no stack argument; the incoming EDX is never read).
static int32_t __attribute__((fastcall)) LobbyCb_ServerConnectionLost_00517740(
    CMultiplayerSetupScreen *self)
{
    char szBuf[0x100];
    size_t n = strlen(kStrServerLost_56efe0) + 1;       // 0x00517759 SCASB
    memcpy(szBuf, kStrServerLost_56efe0, n);            // 0x0051776f..76
    ShowOkModalDialog(szBuf, 0, kOkModalCallback_519320); // 0x0051777c CALL 0x004fd390
    self->m_uExitSubState = 4;                          // 0x00517781 MOV byte [EBX+0x1bc],4
    return 1;                                           // 0x00517788, RET 0
}
#endif // STRAT_STANDALONE
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks(
    CMultiplayerSetupScreen *self)
{
    CNetSession *pSession = MpNetMgr()->pSession;                        // 0x005177a1..ad
    if (pSession->nLocalPlayerSlot < 0) {                                // 0x005177b4 JGE
        if (pSession->dpidLocalPlayer != 0) {
            int32_t resolved = CNetPlayerTable_FindSlotByDPID(
                (uint8_t *)pSession + 4, &pSession->dpidLocalPlayer);    // 0x005177c7
            pSession->nLocalPlayerSlot = resolved;                       // 0x005177cc
            if (resolved >= 0)
                NetPeerMask_MaskOutPlayerSlot(resolved);                 // 0x005177d5
        }
    }
    if (pSession->nLocalPlayerSlot == 0) {                               // 0x005177da
#ifdef STRAT_STANDALONE
        CNetWorldSyncManager_SetCallbacks(MpNetMgr(), self,
            (void *)&LobbyCb_ReseedVacantSlot_00517530, (void *)&LobbyCb_PlayerLeft_005175a0,
            (void *)&LobbyCb_ServerConnectionLost_00517740); // 0x005177f9 (VAs -> these bodies)
#else
        CNetWorldSyncManager_SetCallbacks(MpNetMgr(), self,
            RE_FUNC(void *, 0x00517530), RE_FUNC(void *, 0x005175a0), RE_FUNC(void *, 0x00517740)); // 0x005177f9
#endif
        self->m_abSlotKickedPending[0] = 0; self->m_abSlotKickedPending[1] = 0; // 0x00517800..12
        self->m_abSlotKickedPending[2] = 0; self->m_abSlotKickedPending[3] = 0;
        self->m_abLastHostSettings[4]  = (uint8_t)self->m_nValleyIndex;   // 0x00517818
        self->m_abLastHostSettings[5]  = (uint8_t)self->m_anValleySelectedMission[self->m_nValleyIndex]; // 0x00517821
        self->m_abLastHostSettings[6]  = (uint8_t)self->m_nGameMode;      // 0x00517831
        self->m_abLastHostSettings[7]  = (uint8_t)self->m_nObjectiveIndex; // 0x0051783a
        self->m_abLastHostSettings[8]  = (uint8_t)self->m_nResourceLevel;  // 0x00517843
        self->m_abLastHostSettings[9]  = (uint8_t)self->m_nSkillLevel;     // 0x0051784f
        self->m_abLastHostSettings[10] = (uint8_t)self->m_nRegeneration;   // 0x0051785b
        self->m_abLastHostSettings[11] = 0;                                // 0x00517867
    }

    // wire opcode 0x37 -> lobby-sync handler
    if (g_bNetOpcodeTableInit_573d38 == 0)
        NetOpcodeTable_Initialize();                                     // 0x00517875
    int32_t wire37 = g_abyWireOpcodeTable_573d3c[0x37];
    CNetPacketDispatcher *pDisp = (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // +0x8c 0x0051788e
    uint8_t *pHandler37 = NULL;                                          // EBP
    if (pDisp != NULL) {
        if (pDisp->bNeedsRebuild != 0)
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);      // 0x0051789f
        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, wire37); // 0x005178b1
        if (pEntry != NULL)
            pHandler37 = (uint8_t *)pEntry->pHandlerObj;
    }
    // wire opcode 0x39 -> player-string handler
    if (g_bNetOpcodeTableInit_573d38 == 0)
        NetOpcodeTable_Initialize();                                     // 0x005178c9
    int32_t wire39 = g_abyWireOpcodeTable_573d3c[0x39];
    pDisp = (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // 0x005178e3
    uint8_t *pHandler39 = NULL;                                          // EDX
    if (pDisp != NULL) {
        if (pDisp->bNeedsRebuild != 0)
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);      // 0x005178f4
        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, wire39); // 0x00517906
        if (pEntry != NULL)
            pHandler39 = (uint8_t *)pEntry->pHandlerObj;
    }

    // zero the send/recv sequence counters of both handlers (0x00517916..3a);
    // fault on a NULL handler exactly like the original (no gate in the asm)
    for (int32_t i = 0; i < 4; ++i) {
        *(int32_t *)(pHandler37 + 0x3c + i * 4 + 0x10) = 0;
        *(int32_t *)(pHandler37 + 0x3c + i * 4) = 0;
    }
    for (int32_t i = 0; i < 4; ++i) {
        *(int32_t *)(pHandler39 + 0x24 + i * 4 + 0x10) = 0;
        *(int32_t *)(pHandler39 + 0x24 + i * 4) = 0;
    }

    for (int32_t slot = 0; slot < 4; ++slot)                             // 0x00517944
        CMultiplayerSetupScreen_PackPlayerSlotNetState(self, slot,
            (SNetLobbyPlayerSlotPacket *)self->m_abLastSlotPackets[slot]);
    self->m_uNextPeriodicSyncTick = 0;                                   // 0x00517959
    self->m_szLastSentChat[0] = '\0';                                    // 0x0051795f
    self->m_uNextFastChatSyncTick = 0;                                   // 0x00517965
    self->m_uNextSlowChatSyncTick = 0;                                   // 0x0051796b

    CNetWorldSyncManager_ResetWorldState(MpNetMgr());                    // 0x00517977

    // wire opcode 0x3B -> sync barrier, with the inline dispatcher rebuild
    if (g_bNetOpcodeTableInit_573d38 == 0)
        NetOpcodeTable_Initialize();                                     // 0x00517984
    int32_t wire3B = g_abyWireOpcodeTable_573d3c[0x3b];
    pDisp = (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // 0x0051799d
    void *pHandler3B = NULL;
    if (pDisp != NULL) {
        RebuildPacketDispatcherInline(pDisp);                            // 0x005179ab..
        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, wire3B); // 0x00517a55
        if (pEntry != NULL)
            pHandler3B = pEntry->pHandlerObj;
    }
    CNetSyncBarrier_ResetReadyFlags(pHandler3B);                         // 0x00517a63/72 (ECX may be 0)
}
RE_REPLACE_SIG(0x005177a0, CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks, "mpsetup", "51a1444657");

// ===========================================================================
// 0x00517a80  CMultiplayerSetupScreen_TickNetworkLobbySync
// __thiscall(this, int32_t bSkipKickCheck), RET 0x4 (0x00517c3a/0x00518143). Read
// in full this session (dump 361095..361776; LAB_00518150 - the kicked-dialog
// callback writing [g_pObj_5b7cec]+0x1bc = 4 - is an internal label, next dump
// function is CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady 0x00518170).
// Returns when [[0x574644]] is NULL (0x00517a95). Resolves handlers for wire 0x37
// and 0x39 (opcode init, dispatcher +0x8c, 0x00410660 rebuild gate, 0x00410fb0
// search; locals never NULL-checked further); PumpNetwork (0x00517b55); when
// this+0x8 < 0 resolves the session slot and refills it through
// GetPlayerNumberBySlot (0x00517b5a..9e).
// Kick check (0x00517ba1, bSkipKickCheck == 0 and manager set and
// CNetPlayerTable_ResolveLocalPlayerSlot(session+4) != 0): wire 0x3A handler via
// FindHandlerObjectByOpcode (NULL dispatcher -> NULL handler, then the
// [handler+0x10] read faults - ORIGINAL behaviour kept), test-and-clear the
// kicked flag at handler+0x10; set: ShowOkModalDialog(0x56effc, 0, callback
// LAB_00518150), then CNetWorldSyncManager_ShutdownAndDestroyGlobal(&manager, 0)
// with ECX = the ADDRESS 0x00574644 (0x00517c26) and return.
// curTick = g_pfnTimeGetTime_6007b0() (unsigned bPeriodicDue =
// m_uNextPeriodicSyncTick < curTick, CMP/SBB/NEG 0x00517c43..5f); resolves the
// session local slot again (0x00517c56..88) into localNetSlot.
// Host (localNetSlot == 0, 0x00517c97): builds the 12-byte settings packet
// bytes 4..11 (valley/mission/mode/objective/resource/skill/regen/0) and sends
// CNetLobbySync_SendSetting_37(h37, session, pkt) when periodic or memcmp(pkt+4,
// m_abLastHostSettings+4, 8) != 0 (CMPSB 0x00517ce1), then copies the packet into
// m_abLastHostSettings (3 dwords 0x00517d1f..2c). Client: sends only if the 37
// handler's counters differ (+0x14 vs +0x18, 0x00517d31), PopUpdatedSetting_37
// (0x0040b310) non-zero -> UnpackHostSettingsNetState (direct 0x005184b0), then
// host byte pkt[11] MOVSX: 1 -> ValidateAndLaunchGame, cue 0 on success
// (0x00517d8c..9e); 2 -> cue 0 then m_uExitSubState = 4 (0x00517d77..83); all
// gated by manager != 0 && this+0x8 != 0 && cmd != 0 (0x00517d64..6f).
// Slot loop (0x00517dd3): local slot or (host and no peer on this slot) ->
// Pack (direct 0x005183e0) + send CNetLobbySync_SendSlotData_38(h37, session,
// slot, pkt) when periodic or memcmp(pkt+6, saved+6, 0x7c) != 0 (0x00517e81);
// for own slot also re-registers the name via CNetPlayerTable_SetPlayerName when
// packed szPlayerName differs from saved+8 (0x00517eb6..fc), then stores the
// whole 0x82-byte packet into m_abLastSlotPackets[slot] (MOVSD x0x20+MOVSW,
// 0x00517f01). Own slot also builds a chat line join (m_apChatEdits[+0x1c48]
// lines joined with 0x0056eff8 separators) and sends CNetPlayerStateSync_
// SendPlayerString_39 (fastcall ECX = h39, EDX = session, stack session/slot/
// text) when cur > slow-tick, or cur > fast-tick and text != m_szLastSentChat;
// updates fast tick +0x21 / slow tick +0x3e8 only when cur already passed them
// (0x00518049..78). Remote slots (kicked-pending skipped, 0x00517df4): pop slot
// updates when h37[+0x3c+4s] != h37[+0x4c+4s] (0x00517e01) ->
// UnpackPlayerSlotNetState, and chat when h39[+0x24+4s] != h39[+0x34+4s]
// (0x00517e30) -> UnpackPlayerChatTextNetState.
// Host tail (0x005180bb): if every slot is (state 0 and no peer) set
// manager+0x24 = 1 and CNetTransport_LockSessionViaDummyGroup(session), else 0 +
// Unlock (0x005180f8..11b). Finally when periodic: m_uNextPeriodicSyncTick =
// g_pfnTimeGetTime_6007b0() + 1000 (a SECOND call, 0x00518128).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_TickNetworkLobbySync(
    CMultiplayerSetupScreen *self, int32_t bSkipKickCheck)
{
    if (MpNetMgr() == NULL)
        return;                                                          // 0x00517a95

    if (g_bNetOpcodeTableInit_573d38 == 0)
        NetOpcodeTable_Initialize();                                     // 0x00517aa3
    CNetPacketDispatcher *pDisp =
        (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // +0x8c 0x00517abc
    void *pHandler37 = NULL;
    if (pDisp != NULL) {
        if (pDisp->bNeedsRebuild != 0)
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);      // 0x00517acd
        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, g_abyWireOpcodeTable_573d3c[0x37]); // 0x00517ade
        if (pEntry != NULL)
            pHandler37 = pEntry->pHandlerObj;
    }
    if (g_bNetOpcodeTableInit_573d38 == 0)
        NetOpcodeTable_Initialize();                                     // 0x00517afc
    pDisp = (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // 0x00517b16
    void *pHandler39 = NULL;
    if (pDisp != NULL) {
        if (pDisp->bNeedsRebuild != 0)
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);      // 0x00517b27
        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, g_abyWireOpcodeTable_573d3c[0x39]); // 0x00517b39
        if (pEntry != NULL)
            pHandler39 = pEntry->pHandlerObj;
    }

    CNetWorldSyncManager_PumpNetwork(MpNetMgr());                        // 0x00517b55

    if (self->m_nLocalPlayerSlot < 0) {                                  // 0x00517b5a
        CNetSession *pSession = MpNetMgr()->pSession;
        if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) {
            int32_t resolved = CNetPlayerTable_FindSlotByDPID(
                (uint8_t *)pSession + 4, &pSession->dpidLocalPlayer);    // 0x00517b7c
            pSession->nLocalPlayerSlot = resolved;
            if (resolved >= 0)
                NetPeerMask_MaskOutPlayerSlot(resolved);                 // 0x00517b8a
        }
        self->m_nLocalPlayerSlot = CNetWorldSync_GetPlayerNumberBySlot(
            MpNetMgr(), pSession->nLocalPlayerSlot);                     // 0x00517b99
    }

    if (bSkipKickCheck == 0 && MpNetMgr() != NULL &&
        CNetPlayerTable_ResolveLocalPlayerSlot((uint8_t *)MpNetMgr()->pSession + 4) != 0) { // 0x00517ba1..c7
        if (g_bNetOpcodeTableInit_573d38 == 0)
            NetOpcodeTable_Initialize();                                 // 0x00517bd1
        pDisp = (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // 0x00517beb
        // NULL dispatcher -> NULL handler: the [+0x10] read faults (ORIGINAL kept)
        void *pHandler3A = (pDisp != NULL)
            ? CNetPacketDispatcher_FindHandlerObjectByOpcode(pDisp, g_abyWireOpcodeTable_573d3c[0x3a]) // 0x00517c00
            : NULL;
        int32_t bKicked = *(int32_t *)((uint8_t *)pHandler3A + 0x10);    // 0x00517c09
        *(int32_t *)((uint8_t *)pHandler3A + 0x10) = 0;                  // 0x00517c0c
        if (bKicked != 0) {
#ifdef STRAT_STANDALONE
            ShowOkModalDialog(kStr_56effc, 0, (const void *)&KickedModalCallback_00518150); // LAB_00518150
#else
            ShowOkModalDialog(kStr_56effc, 0, RE_FUNC(const void *, 0x00518150)); // LAB_00518150
#endif
            CNetWorldSyncManager_ShutdownAndDestroyGlobal(
                (void **)&g_NetSession_574644, 0);             // ECX = &global 0x00517c26 (void* view, D11)
            return;                                                      // 0x00517c30
        }
    }

    uint32_t curTick = g_pfnTimeGetTime_6007b0();                        // 0x00517c3d
    int32_t bPeriodicDue = (self->m_uNextPeriodicSyncTick < curTick) ? 1 : 0; // CMP/SBB/NEG

    CNetSession *pSession = MpNetMgr()->pSession;                        // 0x00517c56
    if (pSession->nLocalPlayerSlot < 0 && pSession->dpidLocalPlayer != 0) {
        int32_t resolved = CNetPlayerTable_FindSlotByDPID(
            (uint8_t *)pSession + 4, &pSession->dpidLocalPlayer);        // 0x00517c75
        pSession->nLocalPlayerSlot = resolved;
        if (resolved >= 0)
            NetPeerMask_MaskOutPlayerSlot(resolved);                     // 0x00517c83
    }
    int32_t localNetSlot = pSession->nLocalPlayerSlot;                   // 0x00517c88

    uint8_t pkt37[12];                                                   // ESP+0x24
    if (localNetSlot == 0) {
        pkt37[4]  = (uint8_t)self->m_nValleyIndex;                       // 0x00517c97..cd
        pkt37[5]  = (uint8_t)self->m_anValleySelectedMission[self->m_nValleyIndex]; // 0x00517ca4
        pkt37[6]  = (uint8_t)self->m_nGameMode;                          // 0x00517ca1..b8
        pkt37[7]  = (uint8_t)self->m_nObjectiveIndex;                    // 0x00517cab..cb2
        pkt37[8]  = (uint8_t)self->m_nResourceLevel;                     // 0x00517cb2..cce
        pkt37[9]  = (uint8_t)self->m_nSkillLevel;                        // 0x00517cbc..cd2
        pkt37[10] = (uint8_t)self->m_nRegeneration;                      // 0x00517cc6..cd6
        pkt37[11] = 0;                                                   // 0x00517cda
        if (bPeriodicDue != 0 || memcmp(&pkt37[4], &self->m_abLastHostSettings[4], 8) != 0) { // CMPSB 0x00517cf2
            CNetLobbySync_SendSetting_37(pHandler37, pSession, pkt37);   // 0x00517d0c
            memcpy(self->m_abLastHostSettings, pkt37, 12);               // 0x00517d1f..2c
        }
    } else {
        if (*(int32_t *)((uint8_t *)pHandler37 + 0x14) !=               // 0x00517d35..3d
                *(int32_t *)((uint8_t *)pHandler37 + 0x18) &&
            CNetLobbySync_PopUpdatedSetting_37(pHandler37, pkt37) != 0) { // 0x00517d44
            CMultiplayerSetupScreen_UnpackHostSettingsNetState(self, pkt37); // direct 0x005184b0
            int32_t hostCmd = (int32_t)(int8_t)pkt37[11];                // MOVSX 0x00517d5f
            if (MpNetMgr() != NULL && self->m_nLocalPlayerSlot != 0 && hostCmd != 0) { // 0x00517d64..6f
                if (hostCmd == 1) {
                    if (CMultiplayerSetupScreen_ValidateAndLaunchGame(self)) // 0x00517d8e
                        MpUiSound(0);                                    // 0x00517d97..9e
                } else if (hostCmd == 2) {
                    MpUiSound(0);                                        // 0x00517d77..7e
                    self->m_uExitSubState = 4;                           // 0x00517d83
                }
            }
        }
    }

    for (int32_t slot = 0; slot < 4; ++slot) {                           // loop 0x00517dd3
        if (slot == self->m_nLocalPlayerSlot ||
            (localNetSlot == 0 &&
             CNetWorldSyncManager_FindSlotByPlayerNumber(MpNetMgr(), slot) < 0)) {
            SNetLobbyPlayerSlotPacket slotPkt;
            CMultiplayerSetupScreen_PackPlayerSlotNetState(self, slot, &slotPkt); // direct 0x005183e0
            uint8_t *pSaved = self->m_abLastSlotPackets[slot];
            if (bPeriodicDue != 0 ||
                memcmp((const uint8_t *)&slotPkt + 6, pSaved + 6, 0x7c) != 0) { // 0x00517e81..95
                CNetLobbySync_SendSlotData_38(pHandler37, pSession, slot, &slotPkt); // 0x00517eaa
                if (slot == self->m_nLocalPlayerSlot) {                  // 0x00517eb2
                    if (strcmp(slotPkt.szPlayerName, (const char *)(pSaved + 8)) != 0) // 0x00517ebe
                        CNetPlayerTable_SetPlayerName(
                            (uint8_t *)MpNetMgr()->pSession + 4,          // 0x00517ef9
                            self->m_nLocalPlayerSlot, slotPkt.szPlayerName); // 0x00517efc
                }
                memcpy(pSaved, &slotPkt, sizeof(SNetLobbyPlayerSlotPacket)); // 0x00517f01..13
            }

            if (slot == self->m_nLocalPlayerSlot) {                       // 0x00517f15
                char szChatBuf[256];
                szChatBuf[0] = '\0';                                      // 0x00517f20
                CMultiLineTextEdit *pChatEdit = self->m_apChatEdits[self->m_nLocalPlayerSlot]; // +0x1c48
                for (int32_t line = 0; line < pChatEdit->nLineCount; ++line) { // 0x00517f31..a7
                    strcat(szChatBuf, pChatEdit->ppszLines[line]);        // +0x24
                    strcat(szChatBuf, kStr_56eff8);          // separator 0x00517f71
                }
                bool bSendChat = false;
                if (curTick > self->m_uNextSlowChatSyncTick)              // JA 0x00517fb9
                    bSendChat = true;
                else if (curTick > self->m_uNextFastChatSyncTick &&       // JBE 0x00517fc1
                         strcmp(szChatBuf, self->m_szLastSentChat) != 0)  // 0x00517fd4
                    bSendChat = true;
                if (bSendChat) {
                    CNetPlayerStateSync_SendPlayerString_39(
                        pHandler39, pSession, pSession,
                        self->m_nLocalPlayerSlot, szChatBuf);             // 0x0051801a
                    strcpy(self->m_szLastSentChat, szChatBuf);            // 0x0051801f..47
                    if (curTick > self->m_uNextFastChatSyncTick)          // 0x00518053
                        self->m_uNextFastChatSyncTick = curTick + 0x21;   // +33
                    if (curTick > self->m_uNextSlowChatSyncTick)          // 0x0051806c
                        self->m_uNextSlowChatSyncTick = curTick + 1000;   // +0x3e8
                }
            }
        } else if (self->m_abSlotKickedPending[slot] == 0) {              // 0x00517df4
            int32_t *pSeq37 = (int32_t *)((uint8_t *)pHandler37 + 0x4c);
            if (pSeq37[slot - 4] != pSeq37[slot]) {                       // 0x00517e01..08
                SNetLobbyPlayerSlotPacket remotePkt;
                if (CNetLobbySync_PopUpdatedSlotData_38(pHandler37, slot, &remotePkt) != 0) { // 0x00517e17
                    CMultiplayerSetupScreen_UnpackPlayerSlotNetState(self, slot, &remotePkt); // direct 0x005185b0
                }
            }
            int32_t *pSeq39 = (int32_t *)((uint8_t *)pHandler39 + 0x24);
            if (pSeq39[slot] != pSeq39[slot + 4]) {                       // 0x00517e30..37
                char szRemoteChat[256];
                if (CNetPlayerStateSync_PopUpdatedPlayerString(pHandler39, slot, szRemoteChat) != 0) { // 0x00517e4a
                    CMultiplayerSetupScreen_UnpackPlayerChatTextNetState(  // direct 0x00518680
                        self, slot, szRemoteChat);
                }
            }
        }
    }

    if (localNetSlot == 0) {                                             // 0x005180bb
        int32_t bAllFull = 1;
        for (int32_t slot = 0; slot < 4 && bAllFull; ++slot) {            // 0x005180d0
            if (self->m_anSlotState[slot] == 0 &&
                CNetWorldSyncManager_FindSlotByPlayerNumber(MpNetMgr(), slot) < 0)
                bAllFull = 0;                                            // 0x005180e9
        }
        if (bAllFull) {
            MpNetMgr()->bSessionLocked = 1;                              // 0x005180ff
            CNetTransport_LockSessionViaDummyGroup(MpNetMgr()->pSession); // 0x00518106
        } else {
            MpNetMgr()->bSessionLocked = 0;                              // 0x00518114
            CNetTransport_UnlockSessionViaDummyGroup(MpNetMgr()->pSession); // 0x0051811b
        }
    }

    if (bPeriodicDue != 0)                                               // 0x00518120
        self->m_uNextPeriodicSyncTick = g_pfnTimeGetTime_6007b0() + 1000; // second call 0x00518128
}
RE_REPLACE_SIG(0x00517a80, CMultiplayerSetupScreen_TickNetworkLobbySync, "mpsetup", "a144465700");

// ===========================================================================
// 0x00516500  CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF
// __thiscall(this, int32_t playerSlot), RET 0x4 (0x00516574/0x0051663e/0x0051667e).
// Opens this->m_aCurrentForts[slot].szFilePath (LEA EBX,[ECX+EDX*4+0x3ac] at
// 0x0051652b) via VFS_Open("rb" 0x5414a4, "C:\\strat\\strat\\rsource\\MultPlay.cpp"
// 0x56ef3c, line 0x9dc), Seek-end/Tell/Seek-0 (vtable +0x10/+0x0c/+0x10 at
// 0x0051657f/86/93), Mem_Alloc(size) + Read(+0x20) + VFS_NotifyRead, VFS_CloseFile,
// sprintf(0x56ee84 "CFD\\CFF%d"?, slot) into a 256-byte stack buffer, reopens for
// writing ("wb" 0x5414cc, line 0x9ea), Write(+0x2c) + VFS_NotifyWrite, close, free.
// Open failures print 0x56e5d4 with the path through g_SoundErrBuf +
// ShowOkModalDialog(kOkModalCallback_519320) and return 0; success returns 1 (AL).
// ===========================================================================
uint8_t __attribute__((thiscall)) CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF(
    CMultiplayerSetupScreen *self, int32_t playerSlot)
{
    char szDestPath[256];                                     // ESP+0x14 area (0x005165ca/0x005165e2)
    const char *pszSrcPath = self->m_aCurrentForts[playerSlot].szFilePath; // 0x0051652b EBX

    CVirtualFile *pIn = (CVirtualFile *)VFS_Open(g_pFileManager, pszSrcPath, g_StrModeRb_5414a4,
                                     kStr_56ef3c, 0x9dc);   // 0x00516539
    if (pIn == NULL) {
        CRT_sprintf(g_SoundErrBuf, g_FmtCannotOpen, pszSrcPath); // 0x0051654f
        ShowOkModalDialog(g_SoundErrBuf, 0, kOkModalCallback_519320);     // 0x00516563
        return 0;                                             // XOR AL,AL 0x0051656a
    }

    pIn->vtable->Seek(pIn, 0, 2);                             // 0x0051657f CALL [EAX+0x10]
    int32_t fileSize = pIn->vtable->Tell(pIn);                // 0x00516586 CALL [EDX+0x0c]
    pIn->vtable->Seek(pIn, 0, 0);                             // 0x00516593
    void *pBuf = Mem_Alloc((size_t)fileSize);               // 0x00516597
    VFS_NotifyRead(pIn, pIn->vtable->Read(pIn, pBuf, 1, fileSize)); // 0x005165a9/0x005165b0

    void *pInSlot = pIn;                                      // MOV [ESP+0x14],ESI 0x005165c4
    VFS_CloseFile(g_pFileManager, &pInSlot);                  // 0x005165c4

    CRT_sprintf(szDestPath, kStrCffNameFmt_56ee84, playerSlot);         // 0x005165d4
    CVirtualFile *pOut = (CVirtualFile *)VFS_Open(g_pFileManager, szDestPath, g_StrModeWb_5414cc,
                                      kStr_56ef3c, 0x9ea);    // 0x005165f6
    if (pOut == NULL) {
        CRT_sprintf(g_SoundErrBuf, g_FmtCannotOpen, szDestPath); // 0x00516610
        ShowOkModalDialog(g_SoundErrBuf, 0, kOkModalCallback_519320);     // 0x00516624
        Mem_Free(pBuf);                                   // 0x0051662a
        return 0;
    }

    VFS_NotifyWrite(pOut, pOut->vtable->Write(pOut, pBuf, 1, fileSize)); // 0x00516649/0x00516650
    void *pOutSlot = pOut;                                  // MOV [ESP+0x14],ESI 0x00516660
    VFS_CloseFile(g_pFileManager, &pOutSlot);               // 0x00516664
    Mem_Free(pBuf);                                       // 0x0051666a
    return 1;                                               // MOV AL,1 0x00516672
}
RE_REPLACE_SIG(0x00516500, CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF, "mpsetup", "81ec080100");

// ===========================================================================
// 0x00516690  CMultiplayerSetupScreen_LoadValleyMissionScript
// __thiscall(this, const char *pszScriptName, int32_t valleyIndex), RET 0x8
// (0x0051678c). Sets g_WorldId_544e94 = valleyIndex (0x005166a6), copies
// g_apszValleyScriptPaths_566f18[valleyIndex] into g_ActiveAIScriptDirBuf
// (strlen+MOVSD/MOVSB at 0x0051669a..0x005166c5), calls Mission_LoadMissionScriptFile
// 0x004ba480 (ECX = script name, 0x005166c7..cb), then Mem_Alloc(0x1284) +
// CScriptVM_ctor(NULL) -> g_MissionScriptVM_5bdeac (store 0x005166f2 BEFORE the
// SetEntryPoint(0) that runs even on a NULL ctor result - faithful, the original
// faults too), ExecuteSlice. pRegsF(+0xec) holds the mission title strings,
// pRegsA(+0xb4) the float mission ids: fills m_apszMissionTitles[0..n-1] (+0x1e4,
// EDI+0xb4 at 0x0051673d) and m_anMissionIds (+0x130, (int)float via _ftol
// helper 0x005283d0 at 0x00516751), count capped at 30 with a fatal exit
// (0x00516725 ECX=0x56ef60 "too many missions" -> 0x004ad770), then stores the
// count into m_anValleyMissionCount[valleyIndex] (+0x74) and terminates both
// lists (NULL / -1) at index count.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_LoadValleyMissionScript(
    CMultiplayerSetupScreen *self, const char *pszScriptName, int32_t valleyIndex)
{
    g_WorldId_544e94 = valleyIndex;                                    // 0x005166a6
    strcpy(g_ActiveAIScriptDirBuf, g_apszValleyScriptPaths_566f18[valleyIndex]); // 0x0051669a..c5

    Mission_LoadMissionScriptFile(pszScriptName);         // 0x005166cb

    CScriptVM *pVM = (CScriptVM *)Mem_Alloc(sizeof(CScriptVM));      // PUSH 0x1284 0x005166d0
    if (pVM != NULL)
        pVM = CScriptVM_ctor(pVM, NULL);                               // 0x005166e5 (PUSH 0)
    g_MissionScriptVM_5bdeac = pVM;                                    // 0x005166f2
    CScriptVM_SetEntryPoint(pVM, 0);                                   // 0x005166f7 (ECX = ctor result, may be NULL)
    CScriptVM_ExecuteSlice((CScriptVM *)g_MissionScriptVM_5bdeac);     // 0x00516702

    const char **ppTitles = (const char **)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsF; // +0xec 0x0051670f
    int32_t count = 0;                                                 // ESI
    if (ppTitles[0] != NULL) {                                         // 0x00516715
        for (;;) {
            if (count >= 30)                                           // CMP ESI,0x1e JL 0x00516723
                Explore_FatalErrorExit(kStr_56ef60);            // 0x00516725/2a ECX=msg
            ppTitles = (const char **)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsF; // 0x0051672f..3a
            self->m_apszMissionTitles[count] = ppTitles[count];        // 0x0051673d
            float *pFl = (float *)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsA;     // +0xb4 0x00516743..48
            self->m_anMissionIds[count] = x87_ftol((long double)pFl[count]);         // FLD + _ftol 0x005283d0
            count++;                                                   // 0x0051675e
            ppTitles = (const char **)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsF; // 0x00516758..62
            if (ppTitles[count] == NULL)
                break;                                                 // 0x00516768
        }
    }
    self->m_anValleyMissionCount[valleyIndex] = count;                 // 0x0051676e
    self->m_apszMissionTitles[count] = NULL;                           // 0x00516772
    self->m_anMissionIds[count] = -1;                                  // 0x0051677d
}
RE_REPLACE_SIG(0x00516690, CMultiplayerSetupScreen_LoadValleyMissionScript, "mpsetup", "53558b6c24");

// free-if-set then Mem_Alloc(strlen+1)+copy, the inline pattern of 0x005168e7..940
// (and 0x00516df0.., 0x00516e4e.., 0x00516eac/0x00516f0a, 0x00516fbb/0x00516fb1):
// the allocation size = SCASB count INCLUDING the NUL (OR ECX,-1 / NOT ECX).
static void ReplaceHeapString(char **ppTarget, const char *pszSrc)
{
    if (*ppTarget != NULL) {
        Mem_Free(*ppTarget);                       // 0x00523220
        *ppTarget = NULL;
    }
    size_t len = strlen(pszSrc) + 1;
    char *pCopy = (char *)Mem_Alloc(len);          // 0x00523420
    *ppTarget = pCopy;                               // stored even if NULL (0x0051691d)
    memcpy(pCopy, pszSrc, len);
}

// ===========================================================================
// 0x00516790  CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts
// __thiscall(this, int32_t missionIndex), RET 0x4 (0x005171c0). Whole body read in
// full this session (dump 359506..360282); it implements every claim of the P107d
// reply and the Gemini fort-header fix:
// gate m_anValleyMissionCount[m_nValleyIndex] (0x0051679e); empty-valley branch
// (0x005167ab..0x00516946): settings 0, teamCount 4, per-slot "Closed"/"Waiting..."
// states, default fort class 6 + ppszMiscLabels[1] name + ppszDefaultTeamNames,
// teamStrings[slot] = pszText of the team edit (+0x18 read at 0x005168e7).
// Script branch (0x0051694b..): SetEntryPoint(missionIndex+1)+ExecuteSlice; float
// regs 0..3 -> resource/skill/regen/gamemode for SP or host (0x0051696a gate);
// per slot File_ResolveAssetPath(szFilePath, pRegsF[slot],
// g_FortSearchPathTable_566e00 + m_nValleyIndex*12, g_FortExtList_566ea8)
// (fastcall ECX=out EDX=name at 0x00516a1b), open "rb" line 0xa49, version float
// (elemSize 4 count 1, 0x00516a8e) FCOMP 0x0053dbbc (0x00516aa2): v1.2 -> Read
// 0x36-byte header (class byte = +0x11, 0x00516aea MOVSX [ESP+0x31]); else Read
// 0x98-byte header and MOV CL,[ESP+0x70] = headerOld+0x18 into [ESP+0x31]
// (0x00516ae2..e6 - the audited fix); class 0..4 -> strcpy szClassName from
// [[0x005b7cf0]+0x18][class] else clear; VFS_CloseFile; slot state "Computer"/
// "Waiting..."; failure path "Closed" (slot!=0) / slot0 reset + name 6/labels[1]
// (0x00516bf3..c9d). Then unk_310=0 (0x00516ca1), team from float reg 4+slot via
// MOVSX AL (0x00516cc0), -1 locks team+occupies (0x00516cd2..da). Labels:
// gamemode 2..3 -> Defend/Attack sets with misc[5..7] and the 0x00516ea2
// fallthrough overwriting teamStrings[0..1] with 0x56ef9c/0x56ef94, teamCount 2
// (0x00516f5e); else SP: misc[5] for slot 0 and the ORIGINAL BUG loop at
// 0x00517013 (3 iterations write m_apszDefaultTeamNames[it] but always
// teamEdits[0] +0x1c68 and teamStrings[0] +0x1c78); MP: loop from 0x005170b4
// over all 4 slots with ppszDefaultTeamNames; teamCount 4 (0x00517175). Tail:
// copy default->current fort where m_anFortSelectionType==0 (0x00517190, 0xc5
// MOVSD), m_nNeedsRefresh=0 (0x005171b0).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(
    CMultiplayerSetupScreen *self, int32_t missionIndex)
{
    if (self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) {          // 0x0051679e
        self->m_nResourceLevel = 0; self->m_nSkillLevel = 0;
        self->m_nRegeneration = 0; self->m_nGameMode = 0;                   // 0x005167ab..bd
        self->m_nTeamCount = 4;                                             // 0x005167c0
        for (int32_t slot = 0; slot < 4; ++slot) {
            if (self->m_bIsSinglePlayer != 0 && slot != 0) {                // 0x005167d0..dc
                self->m_anLastSlotState[slot] = 1;                          // 0x005167e8
                self->m_anSlotState[slot] = 1;                              // 0x005167ef
                CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrClosed_56ee30);
                self->m_abSlotOccupied[slot] = 1;                           // 0x00516802
                self->m_abTeamLocked[slot] = 1;                             // 0x0051680a
            } else {
                self->m_anSlotState[slot] = 0;                              // 0x00516814
                if (self->m_anLastSlotState[slot] != 0)
                    CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrWaitingDots3_56ee24);
                self->m_abSlotOccupied[slot] = (slot == 0) ? 1 : 0;         // 0x00516837..44
                self->m_anLastSlotState[slot] = 0;                          // 0x0051684c
            }
            SPlayerFortEntry *pDefFort = &self->m_aDefaultForts[slot];
            pDefFort->nFortClass = 6;                                       // 0x00516862
            strcpy(pDefFort->szFortName, MpStrings()->ppszMiscLabels[1]);   // 0x00516877 [EAX+0x3c]+4
            pDefFort->szFilePath[0] = '\0';                                 // 0x005168a0
            self->m_anTeamIndex[slot] = slot;                               // 0x005168a7
            self->m_apszDefaultTeamNames[slot] = MpStrings()->ppszDefaultTeamNames[slot];
            CSingleLineTextEdit_SetText(self->m_apTeamEdits[slot], MpStrings()->ppszDefaultTeamNames[slot]);
            ReplaceHeapString(&self->m_aTeamStrings[slot].pszCurrent,
                              self->m_apTeamEdits[slot]->pszText);          // ESI = [ECX+0x18] 0x005168e7
        }
    } else {
        CScriptVM *pVM = (CScriptVM *)g_MissionScriptVM_5bdeac;
        CScriptVM_SetEntryPoint(pVM, missionIndex + 1);                     // INC ECX 0x00516952
        pVM = (CScriptVM *)g_MissionScriptVM_5bdeac;                        // 0x0051695f
        CScriptVM_ExecuteSlice(pVM);
        if (self->m_bIsSinglePlayer != 0 || self->m_nLocalPlayerSlot == 0) {  // 0x0051696a..77
            float *pFl = (float *)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsA; // +0xb4
            self->m_nResourceLevel = x87_ftol((long double)pFl[0]);                       // _ftol 0x005283d0
            pFl = (float *)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsA;
            self->m_nSkillLevel = x87_ftol((long double)pFl[1]);
            pFl = (float *)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsA;
            self->m_nRegeneration = (int32_t)pFl[2];
            pFl = (float *)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsA;
            self->m_nGameMode = (int32_t)pFl[3];
        }

        for (int32_t slot = 0; slot < 4; ++slot) {                          // loop 0x005169de
            SPlayerFortEntry *pDefFort = &self->m_aDefaultForts[slot];
            const char **pStrReg = (const char **)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsF; // 0x00516a0a
            // File_ResolveAssetPath(out ECX, name EDX, search paths, extensions) 0x005169ec..1b
            File_ResolveAssetPath(pDefFort->szFilePath, pStrReg[slot],
                                  (const char *const *)((const char *const *)g_FortSearchPathTable_566e00)
                                      + self->m_nValleyIndex * 3,
                                  g_FortExtList_566ea8);
            CVirtualFile *pFile = (CVirtualFile *)VFS_Open(g_pFileManager, pDefFort->szFilePath,
                                               g_StrModeRb_5414a4,     // "rb"
                                               kStr_56ef3c, 0xa49); // 0x00516a36
            if (pFile != NULL) {
                strcpy(pDefFort->szFortName,                                 // 0x00516a49..83
                       pStrReg[slot]);
                float fVersion = 0.0f;                                       // FLD [ESP+0x1c] 0x00516a9e
                VFS_NotifyRead(pFile, pFile->vtable->Read(pFile, &fVersion, 4, 1)); // 0x00516a8e/99
                uint8_t headerV12[0x36];                                     // ESP_base+0x20
                uint8_t headerOld[0x98];                                     // ESP_base+0x58
                int32_t fortClass;
                if (fVersion == g_fFortFileVersion1_2) {                     // FCOMP 0x0053dbbc 0x00516aa2
                    VFS_NotifyRead(pFile, pFile->vtable->Read(pFile, headerV12, 0x36, 1)); // 0x00516abc
                    fortClass = (int32_t)(int8_t)headerV12[0x11];            // MOVSX [ESP+0x31] 0x00516aea
                } else {
                    VFS_NotifyRead(pFile, pFile->vtable->Read(pFile, headerOld, 0x98, 1)); // 0x00516ad6
                    // 0x00516ae2 MOV CL,[ESP+0x70] = headerOld[0x18], 0x00516ae6 store to
                    // [ESP+0x31] = headerV12[0x11]; the MOVSX then reads [ESP+0x31] either way.
                    headerV12[0x11] = headerOld[0x18];
                    fortClass = (int32_t)(int8_t)headerV12[0x11];
                }
                pDefFort->nFortClass = fortClass;                            // 0x00516af5
                if (fortClass >= 0 && fortClass <= 4) {                      // 0x00516afb..afd
                    // MOV EDX,[0x5b7cf0] / MOV ECX,[EDX+0x18]: the object's +0x18 holds
                    // the char* class-name array
                    const char **ppszClassName = (const char **)(uintptr_t)
                        *(void **)((uint8_t *)g_ScrubStringTable0 + 0x18); // 0x00516b02..b08
                    strcpy(pDefFort->szClassName, ppszClassName[fortClass]); // 0x00516b0b..
                } else {
                    pDefFort->szClassName[0] = '\0';                         // 0x00516b3b
                }
                void *pFileSlot = pFile;                                     // MOV [ESP+0x18] 0x00516b46
                VFS_CloseFile(g_pFileManager, &pFileSlot);                   // 0x00516b51

                if (self->m_bIsSinglePlayer != 0 && slot != 0) {             // 0x00516b56..62
                    self->m_anLastSlotState[slot] = 2;                       // 0x00516b6e
                    self->m_anSlotState[slot] = 2;                           // 0x00516b75
                    CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrComputer_56ee78);
                    self->m_abSlotOccupied[slot] = 1;                        // 0x00516b88
                } else if (self->m_anSlotState[slot] != 1) {                 // CMP..1 JZ 0x00516b9d
                    self->m_anSlotState[slot] = 0;                           // 0x00516ba5
                    if (self->m_anLastSlotState[slot] != 0)
                        CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrWaitingDots3_56ee24);
                    self->m_abSlotOccupied[slot] = (slot == 0) ? 1 : 0;      // 0x00516bc8..df
                    self->m_anLastSlotState[slot] = 0;                       // 0x00516bd3/be7
                }
            } else {
                if (slot != 0) {                                             // 0x00516bf3
                    self->m_anLastSlotState[slot] = 1;                       // 0x00516c01
                    self->m_anSlotState[slot] = 1;                           // 0x00516c08
                    CSingleLineTextEdit_SetText(self->m_apNameEdits[slot], kStrClosed_56ee30);
                    pDefFort->szFilePath[0] = '\0';                          // MOV [ESI],0 0x00516c1b
                    self->m_abSlotOccupied[slot] = 1;                        // 0x00516c1e
                } else {
                    self->m_anSlotState[0] = 0;                              // 0x00516c28
                    if (self->m_anLastSlotState[0] != 0)
                        CSingleLineTextEdit_SetText(self->m_apNameEdits[0], kStrWaitingDots3_56ee24);
                    self->m_aDefaultForts[0].szFilePath[0] = '\0';           // 0x00516c4c
                    self->m_abSlotOccupied[0] = 1;                           // 0x00516c53
                    self->m_anLastSlotState[0] = 0;                          // 0x00516c5a
                }
                pDefFort->nFortClass = 6;                                    // 0x00516c64
                strcpy(pDefFort->szFortName, MpStrings()->ppszMiscLabels[1]); // 0x00516c77..
            }

            pDefFort->unk_310 = 0;                                           // [EDI+0x1308] 0x00516ca1
            float *pFl = (float *)((CScriptVM *)g_MissionScriptVM_5bdeac)->pRegsA;
            int32_t teamVal = (int32_t)(int8_t)(int32_t)pFl[4 + slot];       // FLD reg 4+slot, MOVSX AL 0x00516cc0
            self->m_anTeamIndex[slot] = teamVal;                             // 0x00516cc3
            self->m_anDefaultTeamIndex[slot] = teamVal;                      // 0x00516cc7
            if (self->m_anTeamIndex[slot] == -1) {
                self->m_abTeamLocked[slot] = 1;                              // 0x00516cd2
                self->m_abSlotOccupied[slot] = 1;                            // 0x00516cda
            } else {
                self->m_abTeamLocked[slot] = 0;                              // 0x00516ce4
            }
        }

        if (self->m_nGameMode != 0 && self->m_nGameMode != 1) {              // 0x00516cf6..d06
            const char *pszSlot0Team = (self->m_bIsSinglePlayer != 0)
                ? MpStrings()->ppszMiscLabels[5]                             // +0x14 0x00516d1e
                : kStr_56ef9c;                                  // "Defend" 0x00516d35
            self->m_apszDefaultTeamNames[0] = pszSlot0Team;
            CSingleLineTextEdit_SetText(self->m_apTeamEdits[0], pszSlot0Team); // ECX=+0x1c68 0x00516d44
            for (int32_t it = 1; it < 4; ++it) {                             // ESI=+0x1d8 loop 0x00516d5a
                const char *pszTeam;
                if (self->m_anTeamIndex[it] == self->m_anTeamIndex[0]) {     // 0x00516d5a..63
                    pszTeam = (self->m_bIsSinglePlayer != 0)
                        ? MpStrings()->ppszMiscLabels[6]                     // +0x18 0x00516d7a
                        : kStr_56ef9c;                          // 0x00516d8e
                } else {
                    pszTeam = (self->m_bIsSinglePlayer != 0)
                        ? MpStrings()->ppszMiscLabels[7]                     // +0x1c 0x00516da8
                        : kStr_56ef94;                          // "Attack" 0x00516dbc
                }
                self->m_apszDefaultTeamNames[it] = pszTeam;
                CSingleLineTextEdit_SetText(self->m_apTeamEdits[it], pszTeam); // [ESI+0x1a94] 0x00516dc7
            }
            if (self->m_bIsSinglePlayer != 0) {                              // 0x00516de0
                ReplaceHeapString(&self->m_aTeamStrings[0].pszCurrent, kStr_54251c);
                ReplaceHeapString(&self->m_aTeamStrings[1].pszCurrent, kStr_56ef8c);
            }
            // fallthrough 0x00516ea2: both strings replaced again, SP copies included
            ReplaceHeapString(&self->m_aTeamStrings[0].pszCurrent, kStr_56ef9c);
            ReplaceHeapString(&self->m_aTeamStrings[1].pszCurrent, kStr_56ef94);
            self->m_nTeamCount = 2;                                          // 0x00516f5e
        } else {
            if (self->m_bIsSinglePlayer != 0) {
                const char *pszPlayerLabel = MpStrings()->ppszMiscLabels[5]; // 0x00516f84
                self->m_apszDefaultTeamNames[0] = pszPlayerLabel;
                CSingleLineTextEdit_SetText(self->m_apTeamEdits[0], pszPlayerLabel); // ECX=+0x1c68
                ReplaceHeapString(&self->m_aTeamStrings[0].pszCurrent, pszPlayerLabel); // [EBP+0x1c78]
                // ORIGINAL BUG loop 0x00517013: 3 iterations; only m_apszDefaultTeamNames
                // advances (EBX = +0x1d8 +4*it); the edit (0x0051702a) and the heap string
                // (0x0051703f) always hit index 0.
                for (int32_t it = 1; it < 4; ++it) {
                    const char *pszEnemyLabel = MpStrings()->ppszMiscLabels[7]; // +0x1c
                    self->m_apszDefaultTeamNames[it] = pszEnemyLabel;
                    CSingleLineTextEdit_SetText(self->m_apTeamEdits[0], pszEnemyLabel);
                    ReplaceHeapString(&self->m_aTeamStrings[0].pszCurrent, pszEnemyLabel);
                }
            } else {
                for (int32_t slot = 0; slot < 4; ++slot) {                   // loop 0x005170b4..16f
                    const char *pszDefTeam = MpStrings()->ppszDefaultTeamNames[slot];
                    self->m_apszDefaultTeamNames[slot] = pszDefTeam;         // [EAX-0x1a94] 0x005170de
                    CSingleLineTextEdit_SetText(self->m_apTeamEdits[slot], pszDefTeam);
                    ReplaceHeapString(&self->m_aTeamStrings[slot].pszCurrent, pszDefTeam);
                }
            }
            self->m_nTeamCount = 4;                                          // 0x00517175
        }
    }

    for (int32_t slot = 0; slot < 4; ++slot) {                               // 0x00517190
        if (self->m_anFortSelectionType[slot] == 0)
            self->m_aCurrentForts[slot] = self->m_aDefaultForts[slot];       // 0xc5 MOVSD
    }
    self->m_nNeedsRefresh = 0;                                               // 0x005171b0
}
RE_REPLACE_SIG(0x00516790, CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts, "mpsetup", "81ece00000");

// ===========================================================================
// 0x005171d0  CMultiplayerSetupScreen_OpenFortSelectionDropdown
// __thiscall(this, int32_t playerSlot, const RECT-like *pRectPos), RET 0x8
// (0x00517359/0x00517368). Allocates the 4-string pointer array (PUSH 0x10;
// CALL 0x00523420, 0x005171d6) into m_ppDropdownStrings (+0x25c) and copies the
// four menu items as fresh heap strings (unrolled strcpy at 0x005171fd..0x00517318):
// m_aDefaultForts[playerSlot].szFortName (LEA ESI,[EBP+slot*788+0x10fc] at
// 0x005171f7 - DEFAULTS, not the current array), "DEFAULT" 0x0056efb0,
// "RANDOM FORT" 0x0056efa4 and 0x00574bf8; then m_nDropdownSlotIndex (+0x1d1,
// MOV byte BL at 0x0051731a) = slot, Mem_Alloc(0x44) (0x00517320) for the menu
// object and a direct call to the already-rebuilt CMultiplayerDropdownMenu_Construct
// (0x00518860 called at 0x0051734a) with (items, 3, pRectPos[0], pRectPos[4],
// &m_anFortSelectionType[slot]) (PUSH order target/y/x/3/items at 0x00517333..47);
// result -> m_pActiveDropdown (+0x1c9c), NULL when the 0x44 alloc fails.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_OpenFortSelectionDropdown(
    CMultiplayerSetupScreen *self, int32_t playerSlot, const RECT *pRectPos)
{
    const int32_t *pCoords = (const int32_t *)pRectPos;   // [0]=x [1]=y (0x0051733b/338)
    self->m_ppDropdownStrings = (char **)Mem_Alloc(0x10);            // 0x005171d8
    const char * const items[4] = {
        self->m_aDefaultForts[playerSlot].szFortName,                  // 0x005171f7
        kStr_56efb0,                                      // 0x0051723f
        kStr_56efa4,                                      // 0x00517288
        ADDR_EmptyStr,                                      // 0x005172d1
    };
    for (int32_t i = 0; i < 4; ++i) {                                  // 0x00517208..0x005172f1
        size_t len = strlen(items[i]) + 1;
        char *pCopy = (char *)Mem_Alloc(len);
        self->m_ppDropdownStrings[i] = pCopy;
        memcpy(pCopy, items[i], len);
    }
    self->m_nDropdownSlotIndex = (int8_t)playerSlot;                   // 0x0051731a
    CMultiplayerDropdownMenu *pMenu =
        (CMultiplayerDropdownMenu *)Mem_Alloc(sizeof(CMultiplayerDropdownMenu)); // PUSH 0x44 0x00517305
    if (pMenu == NULL) {
        self->m_pActiveDropdown = NULL;                                // 0x0051735e
        return;
    }
    self->m_pActiveDropdown = CMultiplayerDropdownMenu_Construct(      // 0x0051734a (rebuilt above)
        pMenu, self->m_ppDropdownStrings, 3, pCoords[0], pCoords[1],
        &self->m_anFortSelectionType[playerSlot]);
}
RE_REPLACE_SIG(0x005171d0, CMultiplayerSetupScreen_OpenFortSelectionDropdown, "mpsetup", "535556578b");

// ===========================================================================
// 0x005158b0  CMultiplayerSetupScreen_ValidateAndLaunchGame
// __thiscall ECX = self; entry 83 ec 44 / 53 / 55 / 8b e9; EVERY exit POP EDI/
// ESI/EBP/EBX + ADD ESP,0x44 + plain RET with AL = 0/1 (never RET n). Dump read
// IN FULL this session (0x005158b0..0x005164cf, 3103 bytes; the 0x44-byte frame
// keeps this in [ESP+0x14], the slot counter in [ESP+0x18] and the two walked
// pointers slotState (+0xec, step 4) and fort entry (+0x3a8, step 0x314) in
// [ESP+0x10]/[ESP+0x1c]; the bAllSameTeam flag is SETNZ from m_nActivePlayerCount
// != 1 at 0x005158e3..f4). Rejects (ShowOkModalDialog ECX=msg EDX=0, PUSH
// 0x00519320, then AL=0): no mission for the valley (0x005158c4..d4, string
// 0x0056ef1c), an MP slot whose ready flag is clear while m_anSlotState[slot] ==
// 0 (0x005159dd..ef, 0x0056ef00), an MP slot that is not occupied (0x005159f5..
// fe, 0x0056eee0), a slot with nFortClass == 6 and m_anSlotState[slot] in {0,2}
// (0x00515a04..16 -> sprintf(0x0056eeb4 "%d", slot) into [ESP+0x34] at
// 0x00515a7b..9d), and "all fortresses on the same team" (0x00515aac..d8,
// 0x0056ee90) for MP when every slot's team equals m_anTeamIndex[0].
// The two MP blocks run only when m_bIsSinglePlayer == 0 and [0x00574644] != 0
// (0x00515939..4e); they first run the inlined local-slot resolve
// (0x00515954..9d) and then gate on session+0x30 == 0 (0x005159d2..d7 JNZ).
// Then the game-stats screen is rebuilt: destructor 0x00519560 + Mem_Free
// 0x00523220 on the old [0x005bc4a8] (0x00515ad9..f5), Mem_Alloc(0x74) +
// constructor 0x005194d0 (0x00515afb..b14, NULL result stored as NULL). The
// objective target is a switch on m_nObjectiveIndex: game mode 0 (0x00515b25..
// 92, jump table at 0x005164d0) 1->2, 2->5, 3->10, 4->20, 5->50, default 1;
// mode 1 (0x00515b4c..92, table 0x005164e8) 0->5, 1->10, 2->15, 3->20, 4->30,
// 5->45, default 1; any other mode leaves 0 (0x00515b9c). Stored as one byte
// each into [[0x005bc4a8]+0x28] (per-player stats, stride 0xb4): objective
// +0x56, m_nResourceLevel +0x57, m_nSkillLevel +0x58, m_nRegeneration +0x59
// (0x00515ba0..e3); then m_anMissionIds[m_anValleySelectedMission[m_nValleyIndex]]
// is written as a WORD into g_wCurrentBiomeId (0x00515be6..fa).
// Per team t (0x00515c02..6c, [[0x005bc4a8]+0x34] stride 0x4c): nGoalTarget
// +0x38 = -1, nMemberCount +0x24 = 0, anMemberSlots +0x28..+0x34 = 0, and
// strcpy szTeamName +0x10 from m_apTeamEdits[t]->pszText.
// Per slot (0x00515c8a..e25): a random custom fort is picked first when
// m_anFortSelectionType[slot] == 2 (0x00515c8a..a1, direct call of the rebuilt
// 0x00517370); m_anSlotState[slot] == 0 copies m_apNameEdits[slot]->pszText to
// szPlayerName +0x5d, nTeamIndex +0x55 = (int8_t)m_anTeamIndex[slot], bIsHuman
// +0x5a = 1 (0x00515caf..cfb); == 2 copies m_aCurrentForts[slot].szFortName
// (this+0x4ac) and clears bIsHuman (0x00515cfd..d42); otherwise szPlayerName and
// szFortFile +0x71 get an empty string, nTeamIndex = -1 and bIsHuman = 0
// (0x00515d76..9f). Both non-empty states then write nGoalTarget =
// (m_nGameMode == 0 ? objectiveTarget : 0) for team m_anTeamIndex[slot]
// (0x00515d47..74). uReadyFlag +0x91 = 0 always (0x00515da4), and a slot whose
// stored nTeamIndex MOVSXes to != -1 is appended to that team's anMemberSlots at
// its own nMemberCount, which is then incremented (0x00515db4..df7).
// SP path (m_bIsSinglePlayer != 0, 0x00515e2b..37): per slot the fort file name
// is "CFD\CFF%d" from sprintf into g_SoundErrBuf after
// CopyPlayerFortFileToTempCFF when m_anSlotState[slot] is 0 or 2 (0x00515e5a..ea,
// failure -> return 0 at 0x005163be), else the slot's own
// m_aCurrentForts[slot].szFilePath (this+0x3ac), copied into szFortFile (0x00515ead..
// ec); then g_nGameType_5b9a1c = 2, g_IsSinglePlayerCustom_574b34 = 1,
// g_IsMultiplayer_574b38 = 0 (0x00515ef6..14).
// MP path (0x00515f19..): CopyPlayerFortFileToTempCFF for the local slot, or for
// every slot with m_anSlotState == 2 when m_nLocalPlayerSlot == 0
// (0x00515f1f..31), then the four fixed names "CFD\CFF3/2/1/0" at 0x00566680/
// 0x0056668c/0x00566698/0x005666a4 into szFortFile slots 3..0 (0x00515f54..0051600d).
// Then, when [0x00574644] != 0 (0x0051600f..16): bSessionLocked (mgr+0x24) = 1
// and CNetTransport_LockSessionViaDummyGroup (0x0051601c..25), one more inline
// resolve, and SetCallbacks with four NULLs when session+0x30 == 0
// (0x005160bd..ce); on the HOST (session+0x30 == 0, 0x0051613b..40) a 12-byte
// settings packet is built in [ESP+0x28] - only bytes 4..11 (valley, selected
// mission, mode, objective, resource, skill, regen, and a launch command byte 1
// at +11); bytes 0..3 are NEVER written by the original, they keep whatever the
// frame held (0x0051614a..92, verified byte by byte) - and is sent through the
// wire 0x37 handler after NetOpcodeTable_Initialize when g_bNetOpcodeTableInit_573d38 == 0 and
// the dispatcher [[0x574644]->pSession+0x8c] rebuild + binary search
// (0x0051616f..a7); a NULL dispatcher or missing entry sends with ECX = 0
// (0x005161b8 -> 0x005162a7 -> 0x005162b7, NULL faults kept). The packet's three
// dwords are then stored into m_abLastHostSettings (+0x2a94, 0x005162bc..d7).
// Next CNetPlayerTable_SetPlayerName(ECX = session+4) with the local name
// (0x00516372..8e), then TransferFortFilesAndWaitForReady; on failure
// bSessionLocked = 0 + UnlockSessionViaDummyGroup and AL = 0 (0x005163a7..3b9),
// and on success one more resolve + SetCallbacks(NULL x4) when host
// (0x005163c8..1646a). MP sets g_nGameType_5b9a1c = 3,
// g_IsSinglePlayerCustom_574b34 = 0, g_IsMultiplayer_574b38 = 1 (0x0051646f..83).
// Both paths end with SaveFromScreen (ECX = [0x005b7e44], 0x0051648d..98),
// NetConfig_SavePlayerNameToRegistry (ECX = the local slot's edit text,
// 0x0051649d..aa) and g_mainMenuSel_5bd504 = 5 (0x005164b2), AL = 1.
// ===========================================================================
// 0x0041cb50 fastcall ECX = name, plain RET (0x005164aa, no caller adjust).
#define NetConfig_SavePlayerNameToRegistry RE_FUNC(void (__attribute__((fastcall)) *)(const char *pszName), 0x0041cb50)
// CGameStatsScreen alloc/free pair (dialogs.cpp:804/805 names):
#define CGameStatsScreen_Constructor RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x005194d0) // RET 0, EAX = object
#define CGameStatsScreen_Destructor  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00519560)   // RET 0

// The inline local-slot resolve of 0x005158b0 (0x00515956..9d, 0x0051602a..b8,
// 0x005160e0..136, 0x005162ed..1636c): store -1 when the DPID table has no match,
// then AND the three slot masks with g_PeerSlotClearMask_5423b8[slot]. Same effect as
// CNetPlayerTable_FindSlotByDPID + NetPeerMask_MaskOutPlayerSlot of 0x005177a0,
// but the original inlines the scan here, so the scan is inlined too.
static void MpResolveLocalSlotAndMask(CNetSession *pSession)
{
    if (pSession->nLocalPlayerSlot >= 0)                       // 0x0051595c JGE
        return;
    if (pSession->dpidLocalPlayer == 0)                        // 0x00515963 JZ
        return;
    IAT_EnterCriticalSection((char *)pSession + 0x34);         // 0x0051596b CALL [0x0060058c]
    int32_t found = -1;                                        // EDI
    int32_t n = pSession->nMaxPlayers;                         // 0x00515971
    if (n > 0) {
        const SNetPlayerTableEntry *pEntry = pSession->pPlayers; // 0x0051597d
        for (int32_t i = 0; i < n; ++i, pEntry = (const SNetPlayerTableEntry *)((const uint8_t *)pEntry + 0x20))
            if (pEntry->dpid == pSession->dpidLocalPlayer) {    // 0x00515980
                found = i;
                break;                                          // 0x005164c3 -> 0x0051599a
            }
    }
    IAT_LeaveCriticalSection((char *)pSession + 0x34);          // 0x00515991 (0x005164c4 on match)
    pSession->nLocalPlayerSlot = found;                        // 0x0051599c
    if (found >= 0) {                                           // 0x0051599f JL
        uint32_t mask = g_PeerSlotClearMask_5423b8[found];             // 0x005159a1
        g_5745b4 &= mask;                                   // 0x005159c0..cc
        g_5745b8 &= mask;
        g_5745bc &= mask;
    }
}

uint8_t __attribute__((thiscall)) CMultiplayerSetupScreen_ValidateAndLaunchGame(
    CMultiplayerSetupScreen *self)
{
    if (self->m_anValleyMissionCount[self->m_nValleyIndex] == 0) {  // 0x005158bd..c6
        MpLockedDialog(kStrNoMissionSelected_56ef1c);               // 0x005158c8..d4
        return 0;                                                   // 0x005158d9
    }

    int32_t bAllSameTeam = (self->m_nActivePlayerCount != 1) ? 1 : 0; // SETNZ 0x005158eb..f4
    int32_t objectiveTarget = 0;                                   // [ESP+0x10], 0 at 0x00515b9c
    char szErrBuf[32];                                             // [ESP+0x34]

    for (int32_t slot = 0; slot < 4; ++slot) {                     // 0x00515a18..3d
        int32_t state = self->m_anSlotState[slot];                 // 0x00515915..19
        if ((state == 2 || state == 0) &&                          // 0x0051591b..22
            self->m_anTeamIndex[slot] != self->m_anTeamIndex[0]) { // 0x00515924..2f
            bAllSameTeam = 0;                                      // 0x00515931
        }
        if (self->m_bIsSinglePlayer == 0) {                        // 0x00515939..41
            CNetWorldSyncManager *pMgr = (CNetWorldSyncManager *)g_NetSession_574644; // 0x00515947
            if (pMgr != NULL) {                                    // 0x0051594c..4e
                MpResolveLocalSlotAndMask(pMgr->pSession);         // 0x00515954..9d
                if (pMgr->pSession->nLocalPlayerSlot == 0) {       // 0x005159d2..d7
                    if (self->m_anSlotState[slot] == 0 &&          // 0x005159dd
                        self->m_abSlotReady[slot] == 0) {          // 0x005159e6..ef
                        MpLockedDialog(kStrNotAllPlayersPresent_56ef00); // 0x00515a45..51
                        return 0;
                    }
                    if (self->m_abSlotOccupied[slot] == 0) {       // 0x005159f5..fe
                        MpLockedDialog(kStr_56eee0);  // "All ready boxes are not checked" 0x00515a60..6c
                        return 0;
                    }
                }
            }
        }
        if (self->m_aCurrentForts[slot].nFortClass == 6 &&         // 0x00515a04..07
            (state == 2 || state == 0)) {                          // 0x00515a0d..16
            CRT_sprintf(szErrBuf, kStrNoFortForPlayer_56eeb4, slot); // 0x00515a7b..8f
            MpLockedDialog(szErrBuf);                              // 0x00515a92..9d
            return 0;
        }
    }

    if (self->m_bIsSinglePlayer == 0 && bAllSameTeam != 0) {       // 0x00515aac..bc
        MpLockedDialog(kStrAllFortressesSameTeam_56ee90);          // 0x00515abe..ca
        return 0;
    }

    if (g_GameStats_5bc4a8 != NULL) {                              // 0x00515ad9..e3
        CGameStatsScreen_Destructor(g_GameStats_5bc4a8);           // 0x00515ae7
        Mem_Free(g_GameStats_5bc4a8);                            // 0x00515aed
        g_GameStats_5bc4a8 = NULL;                                 // 0x00515af5
    }
    void *pNew = Mem_Alloc(0x74);                                // 0x00515afb..05
    g_GameStats_5bc4a8 = (pNew != NULL) ? CGameStatsScreen_Constructor(pNew) : NULL; // 0x00515b05..14
    uint8_t *pStats = (uint8_t *)g_GameStats_5bc4a8;               // 0x00515ba0 reads it unguarded (NULL faults)
    uint8_t *pPlayers = *(uint8_t **)(pStats + 0x28);              // per-player stats, stride 0xb4
    uint8_t *pTeams = *(uint8_t **)(pStats + 0x34);                // per-team stats, stride 0x4c

    if (self->m_nGameMode == 0) {                                  // 0x00515b19..23
        switch (self->m_nObjectiveIndex) {                         // 0x00515b25..2c
        case 1:  objectiveTarget = 2;  break;                      // 0x00515b33
        case 2:  objectiveTarget = 5;  break;                      // 0x00515b5a (MOV [ESP+0x10],EDX; EDX = 5)
        case 3:  objectiveTarget = 10; break;                      // 0x00515b60
        case 4:  objectiveTarget = 20; break;                      // 0x00515b74
        case 5:  objectiveTarget = 50; break;                      // 0x00515b3d
        default: objectiveTarget = 1;  break;                      // 0x00515b92
        }
    } else if (self->m_nGameMode == 1) {                           // 0x00515b47..4a
        switch (self->m_nObjectiveIndex) {                         // 0x00515b4c..53
        case 0:  objectiveTarget = 5;  break;                      // 0x00515b5a
        case 1:  objectiveTarget = 10; break;                      // 0x00515b60
        case 2:  objectiveTarget = 15; break;                      // 0x00515b6a
        case 3:  objectiveTarget = 20; break;                      // 0x00515b74
        case 4:  objectiveTarget = 30; break;                      // 0x00515b7e
        case 5:  objectiveTarget = 45; break;                      // 0x00515b88
        default: objectiveTarget = 1;  break;                      // 0x00515b92
        }
    }
    pPlayers[0 * 0xb4 + 0x56] = (uint8_t)objectiveTarget;          // 0x00515ba7..ad
    pPlayers[0 * 0xb4 + 0x57] = (uint8_t)self->m_nResourceLevel;   // 0x00515bb6..bf
    pPlayers[0 * 0xb4 + 0x58] = (uint8_t)self->m_nSkillLevel;      // 0x00515bc8..d1
    pPlayers[0 * 0xb4 + 0x59] = (uint8_t)self->m_nRegeneration;    // 0x00515bda..e3
    g_wCurrentBiomeId = (int16_t)self->m_anMissionIds[
        self->m_anValleySelectedMission[self->m_nValleyIndex]];    // 0x00515be6..fa (16-bit store)

    for (int32_t team = 0; team < 4; ++team) {                     // 0x00515c02..6c
        *(int32_t *)(pTeams + team * 0x4c + 0x38) = -1;            // 0x00515c0b..11
        *(int32_t *)(pTeams + team * 0x4c + 0x24) = 0;             // 0x00515c15..1d
        for (int32_t k = 0; k < 4; ++k)                            // 0x00515c21..38
            *(int32_t *)(pTeams + team * 0x4c + 0x28 + k * 4) = 0;
        strcpy((char *)(pTeams + team * 0x4c + 0x10), self->m_apTeamEdits[team]->pszText); // 0x00515c3b..6a
    }

    for (int32_t slot = 0; slot < 4; ++slot) {                     // 0x00515c8a..e25
        if (self->m_anFortSelectionType[slot] == 2)                // 0x00515c8a..91
            CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer(self, slot); // 0x00515c9c
        uint8_t *pP = pPlayers + slot * 0xb4;                      // EDX/EBP walk 0x00515cbd
        int32_t state = self->m_anSlotState[slot];                 // 0x00515ca7..af
        if (state == 0) {                                          // 0x00515caf
            strcpy((char *)(pP + 0x5d), self->m_apNameEdits[slot]->pszText); // 0x00515cb1..dc
            pP[0x55] = (uint8_t)self->m_anTeamIndex[slot];         // 0x00515ce4..e9
            pP[0x5a] = 1;                                          // 0x00515cf6
        } else if (state == 2) {                                   // 0x00515d00
            strcpy((char *)(pP + 0x5d), self->m_aCurrentForts[slot].szFortName); // 0x00515d05..28
            pP[0x55] = (uint8_t)self->m_anTeamIndex[slot];         // 0x00515d30..35
            pP[0x5a] = 0;                                          // 0x00515d42
        } else {
            pP[0x5d] = 0;                                          // 0x00515d76
            pP[0x71] = 0;                                          // 0x00515d83
            pP[0x55] = (uint8_t)-1;                                // 0x00515d91
            pP[0x5a] = 0;                                          // 0x00515d9f
        }
        if (state == 0 || state == 2) {                            // 0x00515cfb / 0x00515d47 both reach it
            *(int32_t *)(pTeams + self->m_anTeamIndex[slot] * 0x4c + 0x38) =
                (self->m_nGameMode == 0) ? objectiveTarget : 0;    // 0x00515d47..74
        }
        pP[0x91] = 0;                                              // 0x00515dac
        int32_t assignedTeam = (int32_t)(int8_t)pP[0x55];          // MOVSX 0x00515dbd
        if (assignedTeam != -1) {                                  // 0x00515dc2
            int32_t cnt = *(int32_t *)(pTeams + assignedTeam * 0x4c + 0x24); // 0x00515dd9
            *(int32_t *)(pTeams + assignedTeam * 0x4c + 0x28 + cnt * 4) = slot; // 0x00515de3
            *(int32_t *)(pTeams + assignedTeam * 0x4c + 0x24) = cnt + 1;      // 0x00515df4..f7
        }
    }

    if (self->m_bIsSinglePlayer != 0) {                            // 0x00515e2b..37
        for (int32_t slot = 0; slot < 4; ++slot) {                 // 0x00515e5a..ef0
            const char *pszFort;
            int32_t state = self->m_anSlotState[slot];             // 0x00515e5e..67
            if (state == 2 || state == 0) {
                if (CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF(self, slot) == 0) // 0x00515e7b..82
                    return 0;                                      // 0x005163be..c7
                CRT_sprintf(g_SoundErrBuf, kStrCffNameFmt_56ee84, slot); // 0x00515e88..98
                pszFort = g_SoundErrBuf;                // 0x00515ea1
            } else {
                pszFort = self->m_aCurrentForts[slot].szFilePath;  // 0x00515e6c (this+0x3ac)
            }
            strcpy((char *)(pPlayers + slot * 0xb4 + 0x71), pszFort); // 0x00515ead..ec
        }
        g_nGameType_5b9a1c = 2;                                    // 0x00515ef6
        g_IsSinglePlayerCustom_574b34 = 1;                         // 0x00515f00
        g_IsMultiplayer_574b38 = 0;                                // 0x00515f0a
    } else {
        for (int32_t slot = 0; slot < 4; ++slot) {                 // 0x00515f1f..52
            if (slot == self->m_nLocalPlayerSlot ||                // 0x00515f23..28
                (self->m_anSlotState[slot] == 2 &&
                 self->m_nLocalPlayerSlot == 0)) {                 // 0x00515f2a..31
                if (CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF(self, slot) == 0) // 0x00515f38..3f
                    return 0;                                      // 0x005163be..c7
            }
        }
        // stores run slot 0..3 (EDX +0x71, +0x125, +0x1d9, +0x28d); the string
        // constants sit DESCENDING 0x005666a4 "CFD\\CFF0" .. 0x00566680 "CFD\\CFF3":
        strcpy((char *)(pPlayers + 0 * 0xb4 + 0x71), kStrCffSlot0_5666a4); // 0x00515f54..7c
        strcpy((char *)(pPlayers + 1 * 0xb4 + 0x71), kStrCffSlot1_566698); // 0x00515f7e..a6
        strcpy((char *)(pPlayers + 2 * 0xb4 + 0x71), kStrCffSlot2_56668c); // 0x00515fb5..de (ADD EDX,0x1d9)
        strcpy((char *)(pPlayers + 3 * 0xb4 + 0x71), kStrCffSlot3_566680); // 0x00515fe6..0051600d (ADD EDX,0x28d)

        CNetWorldSyncManager *pMgr = (CNetWorldSyncManager *)g_NetSession_574644; // 0x0051600f
        if (pMgr != NULL) {                                        // 0x00516014..16
            pMgr->bSessionLocked = 1;                              // 0x0051601e
            CNetTransport_LockSessionViaDummyGroup(pMgr->pSession); // 0x00516025
            pMgr = (CNetWorldSyncManager *)g_NetSession_574644; // re-read 0x0051602a
            MpResolveLocalSlotAndMask(pMgr->pSession);             // 0x0051602f..b8
            if (pMgr->pSession->nLocalPlayerSlot == 0)             // 0x005160bd..c2
                CNetWorldSyncManager_SetCallbacks(pMgr, NULL, NULL, NULL, NULL); // 0x005160cc..ce
            pMgr = (CNetWorldSyncManager *)g_NetSession_574644; // re-read 0x005160d3
            if (pMgr != NULL) {                                    // 0x005160d8..da
                MpResolveLocalSlotAndMask(pMgr->pSession);         // 0x005160e0..136
                if (pMgr->pSession->nLocalPlayerSlot == 0) {       // 0x0051613b..40
                    uint8_t pkt[12];                               // [ESP+0x28]; bytes 0..3 are
                                                                   // never written (0x0051614a..92)
                    pkt[4]  = (uint8_t)self->m_nValleyIndex;       // 0x0051614a..50
                    pkt[5]  = (uint8_t)self->m_anValleySelectedMission[self->m_nValleyIndex]; // 0x00516157..61
                    pkt[6]  = (uint8_t)self->m_nGameMode;          // 0x00516154..74
                    pkt[7]  = (uint8_t)self->m_nObjectiveIndex;    // 0x0051615e..7e
                    pkt[8]  = (uint8_t)self->m_nResourceLevel;     // 0x00516165..8a
                    pkt[9]  = (uint8_t)self->m_nSkillLevel;        // 0x00516178..8e
                    pkt[10] = (uint8_t)self->m_nRegeneration;      // 0x00516182..92
                    pkt[11] = 1;                                   // 0x00516192
                    if (g_bNetOpcodeTableInit_573d38 == 0)                         // 0x0051616f..97
                        NetOpcodeTable_Initialize();               // 0x00516199
                    int32_t wire37 = g_abyWireOpcodeTable_573d3c[0x37];           // 0x0051619e..ab
                    CNetPacketDispatcher *pDisp =
                        (CNetPacketDispatcher *)pMgr->pSession->pPacketDispatcher; // +0x8c 0x005161ae
                    void *pHandler37 = NULL;                       // 0x005162a7
                    if (pDisp != NULL) {                           // 0x005161b6..b8
                        RebuildPacketDispatcherInline(pDisp);      // 0x005161be..63 inline form
                        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
                            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, wire37); // 0x0051626a..9c
                        if (pEntry != NULL)
                            pHandler37 = pEntry->pHandlerObj;      // entry+0x08 0x005162a2
                    }
                    CNetLobbySync_SendSetting_37(pHandler37,       // 0x005162b7 (ECX = 0 when no handler)
                        ((CNetWorldSyncManager *)g_NetSession_574644)->pSession, pkt); // 0x005162a9..b6
                    memcpy(self->m_abLastHostSettings, pkt, 12);   // 0x005162bc..d7 (three DWORD stores)
                }
            }
        }
        pMgr = (CNetWorldSyncManager *)g_NetSession_574644; // re-read 0x005162e0
        if (pMgr != NULL) {                                        // 0x005162e5..e7
            MpResolveLocalSlotAndMask(pMgr->pSession);             // 0x005162ed..1636c
            int32_t netSlot = pMgr->pSession->nLocalPlayerSlot;    // 0x00516375
            CNetPlayerTable_SetPlayerName((char *)pMgr->pSession + 4, netSlot, // 0x0051638b..8e
                self->m_apNameEdits[self->m_nLocalPlayerSlot]->pszText);      // 0x00516372..84
            pMgr = (CNetWorldSyncManager *)g_NetSession_574644;     // re-read 0x00516393
            if (pMgr != NULL) {                                    // 0x00516398..9a
                if (CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady(self) == 0) { // 0x005163a0..a7
                    pMgr->bSessionLocked = 0;                      // 0x005163b2
                    CNetTransport_UnlockSessionViaDummyGroup(pMgr->pSession); // 0x005163b9
                    return 0;                                      // 0x005163be..c7
                }
                pMgr = (CNetWorldSyncManager *)g_NetSession_574644;  // re-read 0x005163a9
                if (pMgr != NULL) {                                // 0x005163c8..ca
                    MpResolveLocalSlotAndMask(pMgr->pSession);     // 0x005163d0..1644f
                    if (pMgr->pSession->nLocalPlayerSlot == 0)     // 0x00516455..5a
                        CNetWorldSyncManager_SetCallbacks(pMgr, NULL, NULL, NULL, NULL); // 0x0051645c..6a
                }
            }
        }
        g_nGameType_5b9a1c = 3;                                    // 0x0051646f
        g_IsSinglePlayerCustom_574b34 = 0;                         // 0x00516479
        g_IsMultiplayer_574b38 = 1;                                // 0x00516483
    }

    CMultiplayerLobbySavedState_SaveFromScreen(
        (CMultiplayerLobbySavedState *)g_pLobbySavedState_5b7e44, self); // 0x0051648d..98
    NetConfig_SavePlayerNameToRegistry(
        self->m_apNameEdits[self->m_nLocalPlayerSlot]->pszText);   // 0x0051649d..aa
    g_mainMenuSel_5bd504 = 5;                                      // 0x005164b2
    return 1;                                                      // 0x005164bc
}
RE_REPLACE_SIG(0x005158b0, CMultiplayerSetupScreen_ValidateAndLaunchGame, "mpsetup", "83ec445355");

// ===========================================================================
// 0x00517370  CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer
// __thiscall(this, int32_t playerSlot), RET 0x4 (0x005173fc/0x00517424).
// ScanDirectoryAndBuildSortedFileList(dir 0x0056efbc, ext 0x005678c0, &total)
// (0x00517385, fastcall ECX/EDX + stack out-count RET 4, dialogs.cpp:2054).
// EDX = totalCount (0 when total <= 0, kept for the fallback), EDI = validCount
// (entries with nFortClass != -2 dropped at 0x0051739a..a7, following pNext
// +0x30c). When any valid entry exists: idx = Crt_Rand() % validCount (CDQ/IDIV
// 0x005173ad..b3), skip leading -2 entries (0x005173b5..c3), then walk
// `while (count < idx) { if valid ++count; p = p->pNext; }` (0x005173cb..d9) and
// MOVSD.REP 0xc5 dwords into m_aCurrentForts[playerSlot] (+0x3a8 at 0x005173ef).
// Fallback (validCount == 0, 0x005173ff): copies with slot index = EDX = the RAW
// totalCount (structurally an out-of-array write when more than 3 files exist -
// ORIGINAL BUG kept): m_aCurrentForts[total] = m_aDefaultForts[total]
// (LEA +0x3a8 / +0xff8 off this+total*0x314).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer(
    CMultiplayerSetupScreen *self, int32_t playerSlot)
{
    int32_t totalCount = 0;
    SPlayerFortEntry *pList = ScanDirectoryAndBuildSortedFileList(
        kStr_56efbc, kStrExtFor_5678c0, &totalCount);      // 0x00517385
    int32_t fallbackIdx = 0;                                                  // EDX
    int32_t validCount = totalCount;                                          // EDI
    if (totalCount > 0) {                                                     // JLE 0x00517398
        fallbackIdx = totalCount;                                             // MOV EDX,ECX 0x00517398
        SPlayerFortEntry *p = pList;
        for (int32_t i = totalCount; i != 0; --i) {
            if (p->nFortClass == -2)
                --validCount;                                                 // 0x0051739f
            p = p->pNext;                                                     // +0x30c
        }
    }
    if (validCount > 0) {                                                     // 0x005173ab
        int32_t idx = Crt_Rand() % validCount;                                // 0x005173ad..b3
        while (pList->nFortClass == -2)                                       // 0x005173b5..c3
            pList = pList->pNext;
        int32_t curValid = 0;
        while (curValid < idx) {                                              // 0x005173cb..d9
            if (pList->nFortClass != -2)
                ++curValid;
            pList = pList->pNext;
        }
        self->m_aCurrentForts[playerSlot] = *pList;                           // 0xc5 MOVSD 0x005173ef/f6
        return;
    }
    // ORIGINAL BUG kept: the index is the file totalCount, not a player slot.
    self->m_aCurrentForts[fallbackIdx] = self->m_aDefaultForts[fallbackIdx];  // 0x005173ff..1e
}
RE_REPLACE_SIG(0x00517370, CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer, "mpsetup", "5153568bd9");

// ===========================================================================
// 0x00517430  CMultiplayerSetupScreen_ResetPlayerSlotToDefault
// __thiscall(this, int32_t playerSlot), RET 0x4 (0x0051752c). Body read in full
// (dump 360512..360585): occupied = (slot != 0 && !m_bIsSinglePlayer) ? 0 : 1
// (0x00517437..52); m_abSlotReady[slot] = 0 (0x0051745a +0x1c7); non-host MP name
// = kStrWaitingDots3_56ee24 (0x00517462..7c); team edit <- m_apszDefaultTeamNames[slot]
// (0x00517481..90); teamStrings[slot].pszCurrent replaced by a heap copy of the
// team edit's pszText (+0x18 read at 0x005174a5, free 0x00523220 / alloc
// strlen+1 0x00523420 / MOVSD+MOVSB - the ReplaceHeapString pattern);
// m_aCurrentForts[slot] = m_aDefaultForts[slot] (0xc5 MOVSD 0x0051750f..1b);
// m_anLastSlotState[slot] = -1 (0x0051751e +0xfc). Used by the join callback
// 0x00517530 at 0x00517577 and the leave callback 0x005175a0 at 0x005175c5.
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerSetupScreen_ResetPlayerSlotToDefault(
    CMultiplayerSetupScreen *self, int32_t playerSlot)
{
    if (playerSlot != 0 && self->m_bIsSinglePlayer == 0)
        self->m_abSlotOccupied[playerSlot] = 0;                           // 0x00517448
    else
        self->m_abSlotOccupied[playerSlot] = 1;                           // 0x00517452

    self->m_abSlotReady[playerSlot] = 0;                                  // 0x0051745a

    if (self->m_bIsSinglePlayer == 0 && playerSlot != 0)                  // 0x00517462..6e
        CSingleLineTextEdit_SetText(self->m_apNameEdits[playerSlot], kStrWaitingDots3_56ee24);

    CSingleLineTextEdit_SetText(self->m_apTeamEdits[playerSlot],
                                self->m_apszDefaultTeamNames[playerSlot]); // 0x00517481..90

    ReplaceHeapString(&self->m_aTeamStrings[playerSlot].pszCurrent,
                      self->m_apTeamEdits[playerSlot]->pszText);          // ESI=[ECX+0x18] 0x005174a5

    self->m_aCurrentForts[playerSlot] = self->m_aDefaultForts[playerSlot]; // 0xc5 MOVSD 0x0051751b
    self->m_anLastSlotState[playerSlot] = -1;                             // 0x0051751e
}
RE_REPLACE_SIG(0x00517430, CMultiplayerSetupScreen_ResetPlayerSlotToDefault, "mpsetup", "53558b6c24");

// ===========================================================================
// I55 chunk 3/6 (session 282): M107 0x00518170 + 0x00518f50, prepared by AI
// Studio (P107i_prep / P107n_prep). The 0x00518ee0 CMultiplayerLobbySavedState_
// Clear body of P107n is a duplicate of the one already landed in chunk 1/6
// (same sig "8bc15356be") and was NOT re-added; only its self-test is new.
// ===========================================================================
// sync-barrier / transport callees of 0x00518170 (call sites in the body; none
// of the original callers ADD ESP, so each callee pops its own stack args)
#define CNetWorldSyncManager_SendFileBlocking      RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetWorldSyncManager *mgr, const uint32_t *pPeerMask, const char *pszFile, int32_t flag), 0x0041d080) // 00518221..28 (ECX = [0x574644], PUSH &mask/file/0, no adjust)
#define CNetSyncBarrier_SendLocalReady_3B          RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *handler3B, CNetSession *session, int32_t flag), 0x0040ee30) // RET 8 (0051824d..54; failure path 005183c9..d0)
#define CNetSyncBarrier_SendAllReady_3B            RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *handler3B, CNetSession *session, int32_t bAllReady, uint32_t *pOutBatchId), 0x0040ef30) // RET 0xc (005182ed..f7; timeout cancel 00518363..6c)
#define CNetSyncBarrier_AreAllActivePlayersReady   RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *handler3B, CNetSession *session), 0x0040efa0) // RET 4 (005182a8..ad, 005182d0..d3)
#define CNetTransport_CountPendingReliablePackets  RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetSession *session, uint32_t batchId), 0x00415230) // RET 4 (s.369: body 00415250 c2 04 00; sites 0051831c/0051834b PUSH one dword each, no caller ADD ESP; ECX = [[0x574644]])
#define CNetWorldSyncManager_EnablePacketLogger    RE_FUNC(void (__attribute__((thiscall)) *)(CNetWorldSyncManager *mgr), 0x0041cf00) // bare CALL ECX = [0x574644] (005183ac..b2)

// ===========================================================================
// 0x00518170  CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady
// __thiscall ECX = self; entry 83 ec 08 / a1 44; EVERY exit POP EDI/ESI/EBP/EBX
// + ADD ESP,8 + RET with EAX = 0/1 (plain RET, never RET n). Body read IN FULL
// from decomp/strat_all.asm this session (0x00518170..0x005183de, 623 bytes).
// Returns 0 when the net manager [0x00574644] is NULL (0x0051817e). Initialises
// the opcode table when g_bNetOpcodeTableInit_573d38 == 0 (0x00518199) and resolves the wire
// 0x3B sync-barrier handler: g_abyWireOpcodeTable_573d3c[0x3b] (005181a9), dispatcher
// [mgr->pSession+0x8c], rebuild gate +0x0c via 0x00410660, binary search
// 0x00410fb0, handler = entry+0x08 (0x005181b2..e4) - NULL handler faults on
// the +0x20/+0x24 reads and ECX=NULL barrier calls below, ORIGINAL kept (same
// pattern as 0x005177a0). Slot loop 0x005181f0..45 (EDI = slot, ESI += 0xb4
// while < 0x2d0): transfers a slot's fort file when slot ==
// m_nLocalPlayerSlot ([self+8], 005181f7) OR (m_anSlotState[slot] == 2 AND
// m_nLocalPlayerSlot == 0) (005181fb..02); the name is an inline string of the
// per-player stats array [[0x005bc4a8]+0x28] + 0x71 + slot*0xb4 (LEA 0051821c,
// stride 0xb4 = loop ESI), g_GameStats read unguarded; SendFileBlocking at
// 00518228 with &stackCopyOf(g_5745b8) as peer mask (0051820f/00518218);
// failure -> SendLocalReady(0) at 0x005183c4 and return 0. Then
// SendLocalReady(1) (0x00518254, fail -> 0). Resolves session+0x30 when < 0
// via CNetPlayerTable_FindSlotByDPID(ECX = session+4, &+0x2c) (0x00518284) and
// NetPeerMask_MaskOutPlayerSlot (0x00518292). HOST (slot == 0, 0x0051829c):
// wait-pump while !AreAllActivePlayersReady and handler+0x20 == 0
// (0x005182a2..da); SendAllReady((handler+0x20 == 0) SETZ 005182f0,
// &batchId-in-the-previous-ESP+0x10-slot) (0x005182f7, fail -> 0); counts
// pending reliable packets for that batch (0x00518325) and pumps until the
// count hits 0 or timeGetTime() >= t0 + 30000 (CALL [0x006007b0] through one
// EBX load 0x00518308, unsigned JNC 0x00518332); on timeout cancel with
// SendAllReady(0, NULL) (0x0051836c) and return 0. CLIENT (slot != 0,
// 0x0051837b): wait-pump until handler+0x24 != 0, return 0 when +0x20 set
// (0x00518382..99). Shared tail (0x0051839b): handler+0x20 != 0 -> return 0;
// else EnablePacketLogger (0x005183ac) and return 1.
// ===========================================================================
int32_t __attribute__((thiscall)) CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady(
    CMultiplayerSetupScreen *self)
{
    if (MpNetMgr() == NULL)                                              // 0x0051817e..8f
        return 0;
    if (g_bNetOpcodeTableInit_573d38 == 0)                                               // 0x00518190..99
        NetOpcodeTable_Initialize();
    int32_t wire3b = g_abyWireOpcodeTable_573d3c[0x3b];                                 // MOV CL,[map+0x3b] 0x005181a9
    CNetPacketDispatcher *pDisp =
        (CNetPacketDispatcher *)MpNetMgr()->pSession->pPacketDispatcher; // +0x8c 0x005181b2
    uint8_t *pHandler3B = NULL;                                          // EBP
    if (pDisp != NULL) {
        if (pDisp->bNeedsRebuild != 0)
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);      // 0x005181c5
        SNetHandlerEntry *pEntry = (SNetHandlerEntry *)
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, wire3b); // 0x005181d6
        if (pEntry != NULL)
            pHandler3B = (uint8_t *)pEntry->pHandlerObj;                 // entry+0x08 0x005181df
    }

    for (int32_t slot = 0; slot < 4; ++slot) {                           // ESI += 0xb4 < 0x2d0 0x00518235..45
        if (slot == self->m_nLocalPlayerSlot ||                           // 0x005181f4..f9
            (self->m_anSlotState[slot] == 2 && self->m_nLocalPlayerSlot == 0)) { // 0x005181fb..02
            uint32_t peerMask = g_5745b8;                            // 0x00518204..0f
            const uint8_t *pStats = (const uint8_t *)g_GameStats_5bc4a8; // 0x00518209 (NULL faults, as original)
            const char *pszFortFile =
                (const char *)*(const uint8_t *const *)(pStats + 0x28) + 0x71 + slot * 0xb4; // LEA 0051821c
            if (CNetWorldSyncManager_SendFileBlocking(MpNetMgr(), &peerMask, pszFortFile, 0) == 0) { // 0x00518228
                CNetSyncBarrier_SendLocalReady_3B(pHandler3B, MpNetMgr()->pSession, 0); // 0x005183c4..d0
                return 0;                                                // 0x005183d5..de
            }
        }
    }

    if (CNetSyncBarrier_SendLocalReady_3B(pHandler3B, MpNetMgr()->pSession, 1) == 0) // 0x00518247..59
        return 0;                                                        // 0x0051825d..64

    CNetSession *pSession = MpNetMgr()->pSession;                        // 0x00518265..6d (ESI = session+4)
    if (pSession->nLocalPlayerSlot < 0) {                                // 0x00518270..75 JGE
        if (pSession->dpidLocalPlayer != 0) {                            // 0x00518277..7f
            int32_t resolved = CNetPlayerTable_FindSlotByDPID(
                (uint8_t *)pSession + 4, &pSession->dpidLocalPlayer);    // 0x00518281..84
            pSession->nLocalPlayerSlot = resolved;                       // 0x0051828b
            if (resolved >= 0)
                NetPeerMask_MaskOutPlayerSlot(resolved);                 // 0x0051828e..92
        }
    }
    if (pSession->nLocalPlayerSlot == 0) {                               // JNZ -> client 0x0051829c
        while (!CNetSyncBarrier_AreAllActivePlayersReady(pHandler3B, MpNetMgr()->pSession) &&
               *(int32_t *)(pHandler3B + 0x20) == 0) {                   // 0x005182a2..bb
            CNetWorldSyncManager_PumpNetwork(MpNetMgr());                // 0x005182c3
        }
        // batchId lands in the same frame slot [ESP+0x10] the wire byte and
        // the peer mask used; bAllReady = (handler+0x20 == 0) via SETZ 005182f0
        uint32_t uOutBatchId = 0;
        int32_t bAllReady = (*(int32_t *)(pHandler3B + 0x20) == 0) ? 1 : 0; // 0x005182dc..f0
        if (CNetSyncBarrier_SendAllReady_3B(pHandler3B, MpNetMgr()->pSession, bAllReady, &uOutBatchId) == 0) // 0x005182f7
            return 0;                                                    // 0x00518300..07
        FnTimeGetTime pfnTimeGetTime = g_pfnTimeGetTime_6007b0;          // one EBX load 0x00518308
        uint32_t deadline = pfnTimeGetTime() + 30000;                    // ADD 0x7530 0x0051831f
        int32_t pending = CNetTransport_CountPendingReliablePackets(MpNetMgr()->pSession, uOutBatchId); // 0x00518325
        if (pending != 0) {
            while (pfnTimeGetTime() < deadline) {                        // unsigned JNC 0x00518330..34
                CNetWorldSyncManager_PumpNetwork(MpNetMgr());            // 0x0051833c
                pending = CNetTransport_CountPendingReliablePackets(MpNetMgr()->pSession, uOutBatchId); // 0x0051834e
                if (pending == 0)
                    break;                                               // 0x00518357
            }
            if (pending != 0) {                                          // 0x00518359..5b
                CNetSyncBarrier_SendAllReady_3B(pHandler3B, MpNetMgr()->pSession, 0, NULL); // timeout cancel 0x0051836c
                return 0;                                                // 0x00518371..7a
            }
        }
    } else {
        // client: wait for handler+0x24 (all-ready received); +0x20 set = failure
        while (*(int32_t *)(pHandler3B + 0x24) == 0) {                   // 0x0051837b..80
            if (*(int32_t *)(pHandler3B + 0x20) != 0)
                return 0;                                                // 0x00518382..87 -> 0x005183a2
            CNetWorldSyncManager_PumpNetwork(MpNetMgr());                // 0x0051838f
        }
    }

    if (*(int32_t *)(pHandler3B + 0x20) != 0)                            // 0x0051839b..a0
        return 0;                                                        // 0x005183a2..ab
    CNetWorldSyncManager_EnablePacketLogger(MpNetMgr());                 // 0x005183ac..b2
    return 1;                                                            // MOV EAX,1 0x005183b7
}
RE_REPLACE_SIG(0x00518170, CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady, "mpsetup", "83ec08a144");

// ===========================================================================
// 0x00518f50  CMultiplayerLobbySavedState_SaveFromScreen
// __thiscall ECX = saved state = [0x005b7e44], stack arg = the screen, RET 4
// (callers 0x00510e6b/0x00516498 PUSH self with no adjust). Field-by-field
// copy (no calls, callees 0): m_bIsValid (+0x1d5) = 1 (0x00518f59); the 13
// valley scroll/selected/count entries screen+0x40/+0xa8/+0x74 ->
// saved+0x1c/+0x50/+0x84 in one 3-store loop (0x00518f66..8c); then 4 slot
// groups (0x00518fc6..005190bc): teamIndex +0x0c -> +0x00, slotState +0xec ->
// +0xc4, fortSelectionType +0x10c -> +0xd4; strcpy (strlen+1 byte loops) of
// the name edit's pszText (m_apNameEdits[i]+0x18, [screen+0x1c58+4i]) ->
// m_aszPlayerNames[i] (20-byte dst, dst overflow on >19-char names as the
// original), team edit ([screen+0x1c68+4i]+0x18) -> m_aszTeamEditNames[i],
// m_aTeamStrings[i].pszCurrent ([screen+0x1c78+8i], NULL faults, kept) ->
// m_aszTeamStrings[i]; and the two 0xc5-MOVSD fort records screen
// +0x3a8/+0xff8 -> saved +0x1d8/+0xe28 (0x00519071..00519094); scalar tail
// objective +0x38 -> +0x18, gameMode +0x2c -> +0x10, valley +0x34 -> +0x14,
// resource/skill/regen +0xdc/+0xe0/+0xe4 -> +0xb8/+0xbc/+0xc0 and
// isSinglePlayer +0x1d0 -> +0x1d4 (0x005190cc..00519109, inside the last loop
// iteration - the same stores). P107n body; offsets cross-checked against
// mpsetup.h static_asserts and the Ghidra C of 0x00518f50 this session;
// differential self-tested (st_mpsetup.cpp, 300 random buffers).
// ===========================================================================
void __attribute__((thiscall)) CMultiplayerLobbySavedState_SaveFromScreen(
    CMultiplayerLobbySavedState *self, const CMultiplayerSetupScreen *screen)
{
    self->m_bIsValid = 1;                                                // 0x00518f5f
    for (int32_t i = 0; i < 13; ++i) {                                   // 0x00518f66..8c
        self->m_anValleyScrollOffset[i]    = screen->m_anValleyScrollOffset[i];
        self->m_anValleySelectedMission[i] = screen->m_anValleySelectedMission[i];
        self->m_anValleyMissionCount[i]    = screen->m_anValleyMissionCount[i];
    }
    for (int32_t i = 0; i < 4; ++i) {
        self->m_anTeamIndex[i]         = screen->m_anTeamIndex[i];       // 0x00518fc6..
        self->m_anSlotState[i]         = screen->m_anSlotState[i];
        self->m_anFortSelectionType[i] = screen->m_anFortSelectionType[i];
        strcpy(self->m_aszPlayerNames[i], screen->m_apNameEdits[i]->pszText);      // [ESI+0x6db*4]+0x18
        strcpy(self->m_aszTeamEditNames[i], screen->m_apTeamEdits[i]->pszText);    // [ESI+0x6df*4]+0x18
        strcpy(self->m_aszTeamStrings[i], screen->m_aTeamStrings[i].pszCurrent);   // 0x0051903c..
        self->m_aCurrentForts[i] = screen->m_aCurrentForts[i];           // 0xc5 MOVSD 0x00519071
        self->m_aDefaultForts[i] = screen->m_aDefaultForts[i];           // 0x00519084
    }
    self->m_nObjectiveIndex = screen->m_nObjectiveIndex;                 // 0x005190cc..00519109
    self->m_nGameMode       = screen->m_nGameMode;
    self->m_nValleyIndex    = screen->m_nValleyIndex;
    self->m_nResourceLevel  = screen->m_nResourceLevel;
    self->m_nSkillLevel     = screen->m_nSkillLevel;
    self->m_nRegeneration   = screen->m_nRegeneration;
    self->m_bIsSinglePlayer = screen->m_bIsSinglePlayer;
}
RE_REPLACE_SIG(0x00518f50, CMultiplayerLobbySavedState_SaveFromScreen, "mpsetup", "83ec188b54");
