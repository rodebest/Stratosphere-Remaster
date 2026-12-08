// Savegame subsystem for Stratosphere: Conquest of the Skies (1998)
// Rebuilt from C:\strat\strat\asource\savegame.cpp
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "containers.h" // CDynArray (Milestone I1: shared container definitions)

#pragma pack(push, 1)
struct SavegameChunkHeader {
    float version;   // 0x3f851eb8 = 1.04f
    uint32_t id;     // Chunk type identifier
    uint32_t count;  // Element count
    uint32_t size;   // Element size in bytes
};

struct EmbeddedFileMeta {
    int16_t name_len;  // Length of filename string including null terminator
    int32_t file_size; // Size of embedded file contents in bytes
};
#pragma pack(pop)

static_assert(sizeof(SavegameChunkHeader) == 16, "SavegameChunkHeader must be exactly 16 bytes");
static_assert(sizeof(EmbeddedFileMeta) == 6, "EmbeddedFileMeta must be exactly 6 bytes");

// 0x004be140: Savegame_Save - writes all savegame chunks (version 1.04f, header, units, fortress, campaign, etc.)
uint8_t __thiscall Savegame_Save(void *this_ptr, const char *filename);

// 0x004be5e0: Savegame_Load - reads header and validates chunk structure
uint8_t __thiscall Savegame_Load(void *this_ptr, const char *filename);

// 0x004c6b50: Savegame_WriteEmbeddedFile - embeds external file (e.g. CFD/CFF0) as chunk 13 (0x0d)
uint8_t __stdcall Savegame_WriteEmbeddedFile(const char *filename, void *out_stream);

// 0x004c6cf0: Savegame_ExtractEmbeddedFile - extracts embedded chunk 13 file from save stream to disk
uint8_t __stdcall Savegame_ExtractEmbeddedFile(void *stream);

// 0x004c55e0: SavePointerFixupTable_ResolveAllPendingFixups - patches every deferred
// pointer field of the 5 fixup queues (g_SavePointerFixupTable_5bdef0) with the resolved entity address
void __cdecl SavePointerFixupTable_ResolveAllPendingFixups(void);

// CDynArray moved to src/game/containers.h (Milestone I1) - the fixup queues are
// CDynArrays of pointers to fixup records (4-byte elements).

// Fixup record (stored by pointer inside the fixup queues).
struct SSavePointerFixupEntry {
    int16_t  nTargetId;      // +0x00: index into the queue's lookup table
    int16_t  unk_02;         // +0x02
    void   **ppFieldToPatch; // +0x04: deferred pointer field to patch
};
static_assert(offsetof(SSavePointerFixupEntry, ppFieldToPatch) == 0x04,
              "SSavePointerFixupEntry layout mismatch");

// Pointer-fixup table (g_SavePointerFixupTable_5bdef0 -> object, 0x3c bytes): five CDynArray fixup
// queues with interleaved "owns elements" flags and five lookup tables.
struct CSavePointerFixupTable {
    CDynArray *pQueue0; int32_t bOwnsElements0;  // +0x00, +0x04
    CDynArray *pQueue1; int32_t bOwnsElements1;  // +0x08, +0x0c
    CDynArray *pQueue2; int32_t bOwnsElements2;  // +0x10, +0x14
    CDynArray *pQueue3; int32_t bOwnsElements3;  // +0x18, +0x1c
    CDynArray *pQueue4; int32_t bOwnsElements4;  // +0x20, +0x24
    void **pLookupTable0;                        // +0x28
    void **pLookupTable1;                        // +0x2c
    void **pLookupTable2;                        // +0x30
    void **pLookupTable3;                        // +0x34
    void **pLookupTable4;                        // +0x38
};
static_assert(offsetof(CSavePointerFixupTable, pQueue1) == 0x08,
              "CSavePointerFixupTable layout mismatch");
static_assert(offsetof(CSavePointerFixupTable, pLookupTable0) == 0x28,
              "CSavePointerFixupTable layout mismatch");
static_assert(offsetof(CSavePointerFixupTable, pLookupTable4) == 0x38,
              "CSavePointerFixupTable layout mismatch");

// UI window hierarchy save record (chunk 9, 0xed bytes per window).
#pragma pack(push, 1)
struct SUIWindowSaveRecord {
    uint8_t  nWindowSubtype;   // +0x00
    int16_t  nWindowId;        // +0x01
    int16_t  nParentId;        // +0x03
    int16_t  nNextSiblingId;   // +0x05
    int16_t  nFirstChildId;    // +0x07
    int16_t  nLink10Id;        // +0x09
    uint32_t unk_0b;           // +0x0b
    uint32_t unk_0f;           // +0x0f
    uint8_t  unk_13[5];        // +0x13..+0x17 (copied to window +0x18..+0x1c)
    uint8_t  unk_18[10];       // +0x18..+0x21 (copied to window +0x2c..+0x35)
    char     szName[20];       // +0x22
    char     szText[128];      // +0x36
    uint32_t unk_b6;           // +0xb6
    int16_t  nX;               // +0xba
    int16_t  nY;               // +0xbc
    int16_t  nWidth;           // +0xbe
    int16_t  nHeight;          // +0xc0
    int8_t   nFontIndex;       // +0xc2
    int8_t   unk_c3;           // +0xc3
    uint32_t unk_c4[4];        // +0xc4
    int16_t  unk_d4;           // +0xd4
    uint8_t  unk_d6[0x17];     // +0xd6
};
#pragma pack(pop)
static_assert(sizeof(SUIWindowSaveRecord) == 0xed, "SUIWindowSaveRecord must be 0xed bytes");

// UI window (0xf8 bytes, packed). Chunk 9 serializes these trees; +0x00 vtable,
// +0x08 next sibling, +0x0c first child.
#pragma pack(push, 1)
struct CUIWindow {
    void   *pVtable;         // +0x00
    CUIWindow *pParent;      // +0x04
    CUIWindow *pNextSibling; // +0x08
    CUIWindow *pFirstChild;  // +0x0c
    CUIWindow *pLink10;      // +0x10
    int32_t nWindowId;       // +0x14
    uint8_t  unk_18[8];      // +0x18
    uint32_t unk_20;         // +0x20
    uint32_t unk_24;         // +0x24
    uint32_t unk_28;         // +0x28
    uint8_t  unk_2c[10];     // +0x2c
    char     szName[20];     // +0x36
    char     szText[128];    // +0x4a
    uint8_t  unk_ca[2];      // +0xca
    uint32_t unk_cc;         // +0xcc
    int16_t  nX;             // +0xd0
    int16_t  nY;             // +0xd2
    int16_t  nWidth;         // +0xd4
    int16_t  nHeight;        // +0xd6
    void    *pFont;          // +0xd8
    int32_t  nFontIndex;     // +0xdc
    int32_t  unk_e0;         // +0xe0
    uint32_t unk_e4[4];      // +0xe4
    int32_t  unk_f4;         // +0xf4
};
#pragma pack(pop)
static_assert(sizeof(CUIWindow) == 0xf8, "CUIWindow must be 0xf8 bytes");

// Savegame manager (0x74 bytes, packed): level/mission/biome ids at +0x00..,
// chunk-9 UI window count at +0x54.
#pragma pack(push, 1)
struct CSaveGameManager {
    int8_t  nLevelId0;         // +0x00
    int8_t  nMissionId;        // +0x01
    int8_t  nBiomeId;          // +0x02
    int8_t  nGameMode3;        // +0x03
    int8_t  nGameType;         // +0x04
    int8_t  bIsMultiplayer;    // +0x05
    int8_t  bIsSingleSkirmish; // +0x06
    // --- +0x07..+0x43: rest of the 0x44-byte chunk-1 header, written in place by
    //     CSaveGameManager_WriteHeaderChunk 0x004be8b0 (asm session 174); the first
    //     0x44 bytes of this object ARE the on-disk header ---
    uint8_t uHdrFortressCount07;  // +0x07: byte copy of fortressCount0x44 (0x004be924)
    int16_t wHdrComponentCount08; // +0x08: low word of componentCount0x48 (0x004be92a)
    int16_t wHdrProjectileCount0a;// +0x0a: low word of projectileCount0x4c (0x004be946)
    int16_t wHdrWorldObjCount0c;  // +0x0c: low word of worldObjCount0x50 (0x004be937)
    int16_t wHdrUiNodeCount0e;    // +0x0e: low word of nUIWindowCount (0x004be93f)
    int16_t wHdrUiRootId10[6];    // +0x10..0x1b: copy of wUiRootId58[0..5] (0x004be94e..004be982)
    int16_t wHdrObjId1c[8];       // +0x1c..0x27: copy of wObjId64[0..7] (0x004be98b-004be990)
    int16_t wHdrSlotState2c[8];   // +0x2c..0x37: (int16)(int8) g_abSlotStates_5b6ea8[i],
                                  //   MOVSX DX,byte [ECX+0x5b6ea7] 0x004be996
    int16_t wHdrHudIndex3c;       // +0x3c: WORD load [0x005b6f58] (0x004be9a7-a9)
    uint32_t nHdrElapsedMs3e;     // +0x3e: clock pause gate 0x005bd960 ? 0x005bd964 :
                                  //   timeGetTime([0x006007b0]) - 0x005bd968 (0x004be9b1-cd)
    uint8_t bHdrCameraIdx42;      // +0x42: ORIGINAL DOUBLE BUG: ((int)(cam0x5bde80 -
                                  //   base0x5bde7c) / 0xFC) treated as unsigned / 0xFC
                                  //   again (0x004be9d0..004bea08, digest 1.3)
    int8_t  nFogMode43;           // +0x43: header byte copied to g_FogMode_00566d18 by
                                  //   CSaveGameManager_ValidateAndApplyHeader 0x004be5bb
    // --- +0x44..+0x73: runtime counters/ids, filled every save by
    //     CSaveGameManager_AssignSequentialSaveIds 0x004bea40 (asm session 174) ---
    uint32_t fortressCount0x44;   // +0x44: store [EBP+0x44] 0x004bec4e
    uint32_t componentCount0x48;  // +0x48: store 0x004bec51
    uint32_t projectileCount0x4c; // +0x4c: store 0x004bec4a
    uint32_t worldObjCount0x50;   // +0x50: store 0x004bec54
    int32_t nUIWindowCount;       // +0x54: store 0x004bec57
    int16_t wUiRootId58[6];       // +0x58..0x63: root ? (int16)root->nWindowId : -1 for
                                  //   g_pUIWindowRoot0..5 (0x004beba8..004bec11)
    int16_t wObjId64[8];          // +0x64..0x73: special placed objects 0x005b6f28[0..7]:
                                  //   obj ? (int16)obj->saveId164 : -1 (0x004bec1d-2e)
};
#pragma pack(pop)
static_assert(offsetof(CSaveGameManager, wHdrSlotState2c) == 0x2c,
              "CSaveGameManager wHdrSlotState2c");
static_assert(offsetof(CSaveGameManager, wHdrHudIndex3c) == 0x3c,
              "CSaveGameManager wHdrHudIndex3c");
static_assert(offsetof(CSaveGameManager, nHdrElapsedMs3e) == 0x3e,
              "CSaveGameManager nHdrElapsedMs3e");
static_assert(offsetof(CSaveGameManager, bHdrCameraIdx42) == 0x42,
              "CSaveGameManager bHdrCameraIdx42");
static_assert(offsetof(CSaveGameManager, fortressCount0x44) == 0x44,
              "CSaveGameManager fortressCount0x44");
static_assert(offsetof(CSaveGameManager, nUIWindowCount) == 0x54,
              "CSaveGameManager layout mismatch");
static_assert(offsetof(CSaveGameManager, wUiRootId58) == 0x58, "CSaveGameManager wUiRootId58");
static_assert(offsetof(CSaveGameManager, wObjId64) == 0x64, "CSaveGameManager wObjId64");
static_assert(sizeof(CSaveGameManager) == 0x74, "CSaveGameManager must be 0x74 bytes");

// Special world objects (8 dwords at 0x005b6f28..0x005b6f47) whose save ids go into
// wObjId64/header+0x1c; loop bound CMP EAX,0x5b6f48 at 0x004bec37.
// (typedef-array form like g_apUIFonts above; CEditorPlacedObject is defined in
// component.h, forward-declared here for this typedef)
struct CEditorPlacedObject;
typedef CEditorPlacedObject *SpecialPlacedObjArray8[8];

// Font pointer table indexed by a window's nFontIndex (fontIndex * 4); world.cpp
// uses the same table as the CLIP table. Three slots: UiTree_InitAll writes
// [0x005b6e98]/[0x005b6e9c]/[0x005b6ea0] (0x00488d93-a7), and 0x005b6ea4 is a
// separate float (FSTP at 0x0047f54c). Was [1], which made GCC report the
// stores to slots 1 and 2 as out of bounds (review 2026-11-09, 3.2).
typedef void *UIFontPtrArray[3];

// D7 (2026-11-03): every global #define of this header now lives in
// src/data/globals.h (one name per address). Same-name moves: g_apSpecialPlacedObjs_
// 5b6f28, g_apUIFonts, CUIWindow_VTABLE, g_pUIWindowRoot1..5, g_nGameMode3,
// g_pLoadingProgressBar, g_hMusicStream, g_wCurrentBiomeId, g_pSaveGameManager,
// g_szCurrentSaveFilename. Canonical names that REPLACE old ones:
// root 0 (0x005b6f5c) -> g_uiBuildTree2; g_bSaveFileValid ->
// g_SkipInitialScriptSlice_574b3c; g_nCurrentLevelId0 -> g_WorldId_544e94;
// g_nCurrentMissionId -> g_MissionNumber_574b30; g_nGameType -> g_nGameType_5b9a1c;
// g_bIsMultiplayer -> g_IsMultiplayer_574b38; g_bIsSingleSkirmish ->
// g_IsSinglePlayerCustom_574b34; g_szMissionScriptName -> g_MissionFileNameBuf_5bbd60;
// g_bMusicEnabled -> g_MusicVolumeIdx_5ef06c; g_pActiveWeatherSystem ->
// g_ActiveWeatherSystem_5e0a44 (typed CWeatherParticleSystem *); g_pWorldTerrain ->
// g_pWorldTerrain_5bc1f8; g_abSlotStates_5b6ea8 / g_wHudIndex_5b6f58 ->
// g_abSlotStates_5b6ea8 (int8_t *) / g_nHudScriptIndex_5b6f58 (int32_t per asm).
// g_pSaveGameManager is now the plain void * view - cast at the typed use sites.

// Normalized fog-of-war span set returned by 0x00504270 (chunk 12 payload)
#pragma pack(push, 1)
struct SFogOfWarSerializedSpans {
    void    *pSpanData;  // +0x00
    uint32_t unk_04;     // +0x04
    uint32_t unk_08;     // +0x08
    int32_t  nSpanCount; // +0x0c
};
#pragma pack(pop)
static_assert(sizeof(SFogOfWarSerializedSpans) == 0x10,
              "SFogOfWarSerializedSpans must be 0x10 bytes");

// ============================================================================
// Chunk-2 fortress save record (0x38cf bytes), allocated by
// CFortress_WriteSaveChunks 0x004bec70 and filled by
// CFortress_SerializeToSaveRecord 0x004bed60 (asm read fully, session 175).
// Packed: almost every field sits at an odd/unaligned offset in the original
// (the asm stores dwords at e.g. +0x001, +0x00b, +0x1643). Interior names
// carry the CFortress source offset they map to.
#pragma pack(push, 1)
// LAYOUT CORRECTED session 176 (was off by 4 before awCompIds in session 175): the
// serialize loop stores with ECX = rec + 0x36f + 0x48*i at [ECX-4..ECX+0x1c]
// (MOV word [ECX-4],DX def index 0x004bf3a0) and the deserialize loop reads the
// same absolute offsets ([EAX-4] 0x004c023d, EAX = rec + 0x36f + 0x48*i), so the
// entry BASE is the def WORD at record 0x36b + 0x48*i:
// 0x36f(ECX) = base + 4 (u04), ids at ECX+0x1e = base+0x22, au34 ECX+0x30 =
// base+0x34, node ECX+0x40 = base+0x44.
struct SSaveRepairQueueItem {         // one record entry, 0x48 bytes (fortress entry 0x58)
    int16_t  wDefIdx;                 // +0x00: (compDef - 0x00576988)/0x268 signed, -1 if NULL
                                      //        ([ECX-4] 0x004bf3a0 / [EAX-4] 0x004c023d)
    uint8_t  pad_02[2];
    uint32_t u04;                     // +0x04: dword copy (0x004bf3a4 / 0x004c0261)
    uint8_t  b08;                     // +0x08: byte copy (0x004bf3a8 / MOVSX load 0x004c0268)
    uint8_t  pad_09[3];
    uint32_t u0c;                     // +0x0c (0x004bf3ae / 0x004c026f)
    uint32_t u10;                     // +0x10 (0x004bf3b4 / 0x004c0275)
    // +0x14..+0x21: dword, byte(+0x18, deserialize MOVSX-writes the fort slot as
    // a DWORD 0x004c0285/89), dword, byte(+0x20, MOVSX-dword 0x004c029a/9e).
    // Session 237 (st_savegame 0x004bed60 FAIL at rec+0x380) corrected the old
    // byte@0x14/dword@0x18/byte@0x1c model: serialize stores [ECX+0x10] DWORD
    // (0x004bf3bd), [ECX+0x14] BYTE (0x004bf3c3), [ECX+0x18] DWORD (0x004bf3c9),
    // [ECX+0x1c] BYTE (0x004bf3cf) with ECX = entry+4 (base rec+0x36b).
    uint32_t u14;                     // +0x14 (0x004bf3ba / dword 0x004c027b)
    uint8_t  b18;                     // +0x18: byte copy (0x004bf3c0 / MOVSX 0x004c0285)
    uint8_t  pad_19[3];
    uint32_t u1c;                     // +0x1c (0x004bf3c6 / dword 0x004c028c)
    uint8_t  b20;                     // +0x20: byte copy (0x004bf3cc / MOVSX 0x004c029a)
    uint8_t  pad_21[1];
    int16_t  awCompIds[8];            // +0x22: component saveId14c words, -1 when NULL
                                      //        (ECX+0x1e 0x004bf3d5 / EAX+0x1e 0x004c02a1)
    uint8_t  pad_32[2];
    uint32_t au34[4];                 // +0x34: entry au44[4] dwords (ECX+0x30 / base+0x34)
    int16_t  wUiNodeId;               // +0x44: node54's dword +0x14 as WORD, -1 when NULL
    uint8_t  pad_46[2];
};
static_assert(offsetof(SSaveRepairQueueItem, u04) == 0x04 &&
              offsetof(SSaveRepairQueueItem, awCompIds) == 0x22 &&
              offsetof(SSaveRepairQueueItem, au34) == 0x34 &&
              offsetof(SSaveRepairQueueItem, wUiNodeId) == 0x44 &&
              sizeof(SSaveRepairQueueItem) == 0x48, "SSaveRepairQueueItem layout");

struct SSaveFortressRecord {
    uint8_t  bEntityId;               // +0x000: byte of CFortress::entityId28 (0x004bed6b)
    uint32_t flags10;                 // +0x001 (0x004bed70)
    int16_t  wHud18Id;                // +0x005: hud18 dword +0x14 as WORD, -1 when NULL
                                      //        (TEST 0x004bed79; MOV EAX,[EAX+0x14] 004bed7d)
    int16_t  wHud1cId;                // +0x007 (0x004bed89-0x004bed98)
    uint8_t  b12c;                    // +0x009 (0x004beda2)
    uint8_t  bOwnerId;                // +0x00a: ownerId (0x004beda5)
    uint32_t i130;                    // +0x00b (0x004bedae)
    uint8_t  b13c;                    // +0x00f (0x004bee3e)
    uint32_t i140;                    // +0x010 (0x004bee47)
    uint32_t i144;                    // +0x014 (0x004bee50)
    float    f148;                    // +0x018: (float)(int32) fort +0x148, FILD/FSTP
                                      //        (0x004bee59-0x004bee5f)
    uint8_t  bBuildActive14c;         // +0x01c (byte store 0x004bee62; guard reads the full
                                      //        dword: TEST 0x004bee71, JZ 0x004beed6 - the
                                      //        +0x01d..+0x02a block below is skipped when 0)
    uint8_t  b150;                    // +0x01d (0x004bee75)
    uint32_t i154;                    // +0x01e (0x004bee7e)
    uint32_t i158;                    // +0x022 (0x004bee87)
    uint8_t  b15c;                    // +0x026 (0x004bee90)
    int16_t  wBuildDefIdx;            // +0x027: buildDef160 (p-0x00576988)/0x268, -1 if NULL
                                      //        (SUB 0x004beea3; IMUL 0x3531dec1 + SAR 7
                                      //        signed magic 0x004beeaa-0x004beeb9)
    uint8_t  b164;                    // +0x029 (written AFTER b168: 0x004beec4 then 004beecd)
    uint8_t  b168;                    // +0x02a
    int16_t  aw16c[9];                // +0x02b: low WORDs of fort dwords 0x16c,0x170,0x174
                                      //        (i174),0x178..0x18c (loop 0x004beee4-0x004beef1)
    uint32_t i190;                    // +0x03d (0x004beef3)
    uint32_t i194;                    // +0x041 (0x004beefc)
    uint8_t  b19c;                    // +0x045 (0x004bef05)
    int16_t  w1a0;                    // +0x046: WORD load of fort +0x1a0 (0x004bef0e)
    uint32_t i1a4;                    // +0x048 (0x004bef19)
    uint8_t  b1a8;                    // +0x04c (0x004bef22)
    int16_t  wProj1acId;              // +0x04d: proj1ac saveId1c8 WORD, -1 when NULL
                                      //        (0x004bedb7-0x004bedcc)
    int16_t  wProj1b0Id;              // +0x04f (0x004bedd0-0x004bede5)
    int16_t  awGuidedIds[8];          // +0x051: guided[0..7] saveId1c8 WORD / -1. ORIGINAL
                                      //        OVERFLOW BUG: loop bound is re-read fort
                                      //        +0x1d4 every iteration with NO cap at 8; a
                                      //        count > 8 overwrites +0x061 and beyond
                                      //        (loop 0x004bedfe-0x004bee21)
    uint8_t  bGuidedCount;            // +0x061: byte of guidedCount (0x004bee23-0x004bee29)
    uint32_t i1ec;                    // +0x062 (0x004bee2c)
    uint32_t i1f0;                    // +0x066 (0x004bee35)
    uint8_t  b1f4;                    // +0x06a (0x004bef2b)
    uint8_t  b1f8;                    // +0x06b (0x004bef34)
    float    posX;                    // +0x06c (0x004bef3d)
    float    posZ;                    // +0x070 (0x004bef46)
    float    prevPosX204;             // +0x074 (0x004bef4f)
    float    prevPosZ208;             // +0x078 (0x004bef58)
    float    heading;                 // +0x07c (0x004bef61)
    float    prevHeading210;          // +0x080 (0x004bef6a)
    float    f218;                    // +0x084 (0x004bef76)
    float    f21c;                    // +0x088 (0x004bef82)
    float    f220;                    // +0x08c (0x004bef8e)
    uint32_t block224[31];            // +0x090: fort dwords 0x224..0x29c copied 1:1 in
                                      //        order (0x004bf058-0x004bf1c6; includes
                                      //        velX23c/velZ240/f244/f250/angAccel254/
                                      //        extAngAccel258/accelRate25c/decelRate264/
                                      //        angDamp270/maxAngVel274/posY294)
    uint8_t  bAC;                     // +0x10c (0x004bf1cc)
    uint8_t  bTeam;                   // +0x10d: BYTE of team (0x004bf1d8)
    uint8_t  b2a4;                    // +0x10e: byte of buildActive2a4 (0x004bf1e4)
    uint8_t  b2a8;                    // +0x10f: byte of scriptVelCmd2a8 (0x004bf1f0)
    uint32_t i2ac;                    // +0x110: fort 0x2ac..0x2e3 maps onto +0x110..+0x13b
    uint32_t i2b0;                    // +0x114  with single-byte gaps at 2b4/2b8/2cc/2d0
    uint8_t  b2b4;                    // +0x118: byte of scriptAccelCmd2b4 (0x004bf214)
    uint8_t  b2b8;                    // +0x119 (0x004bf220)
    uint32_t i2bc;                    // +0x11a
    uint32_t i2c0;                    // +0x11e
    uint32_t i2c4;                    // +0x122
    uint32_t i2c8;                    // +0x126
    uint8_t  b2cc;                    // +0x12a (0x004bf25c)
    uint8_t  b2d0;                    // +0x12b (0x004bf268)
    uint32_t i2d4;                    // +0x12c
    uint32_t i2d8;                    // +0x130
    uint32_t i2dc;                    // +0x134
    uint32_t flags2e0;                // +0x138 (0x004bf298)
    uint32_t i2e8;                    // +0x13c: fort +0x2e4 is NOT serialized
                                      //        (gap 0x004bf29e -> 0x004bf2a4)
    char     name2ed[0x21];           // +0x140 (byte loop 0x004bf2b2-0x004bf2c4)
    uint32_t timer310;                // +0x161 (0x004bf2c6)
    uint32_t timer314;                // +0x165 (0x004bf2d8)
    uint32_t au31c[32];               // +0x169: fort 0x31c..0x39b (0x004bef9a-0x004befbd
    uint32_t au39c[32];               // +0x1e9: fort 0x39c..0x41b, same loop -> one copy)
    uint32_t i41c;                    // +0x269
    uint32_t i420;                    // +0x26d
    uint32_t i424;                    // +0x271
    uint32_t i428;                    // +0x275
    uint32_t i42c;                    // +0x279: fort f42c float bits (0x004beff5)
    uint32_t i430;                    // +0x27d: fort f430 (0x004bf001)
    uint32_t au434[16];               // +0x281: fort 0x434..0x473 (pair loop 0x004bf027)
    uint32_t au474[8];                // +0x2c1: fort 0x474..0x493 (same loop, [ESI])
    uint8_t  b494;                    // +0x2e1 (0x004bf04c)
    uint32_t i318;                    // +0x2e2: fort +0x318 stored HERE, after timer314,
                                      //        not after them (0x004bf2e4)
    uint8_t  b498;                    // +0x2e6 (0x004bf2f0)
    uint32_t au49c[30];               // +0x2e7: fort 0x49c..0x513 (REP MOVSD 0x004bf307)
    uint8_t  b514;                    // +0x35f (0x004bf309)
    uint8_t  b518;                    // +0x360 (0x004bf315)
    int16_t  w51c;                    // +0x361 (WORD load 0x004bf321)
    int16_t  w520;                    // +0x363: ORIGINAL COPY-PASTE BUG (digest 1.3): the
                                      //        asm re-reads fort +0x51c here (0x004bf32f
                                      //        MOV AX,[EBP+0x51c] -> store 0x004bf336);
                                      //        fort +0x520 is NEVER serialized. The
                                      //        deserialize 0x004bf710 mirrors this.
    uint8_t  b524;                    // +0x365 (0x004bf33d)
    uint8_t  bQueueCount;             // +0x366: byte of queueCount528 (0x004bf355); loop
                                      //        bound = MOVSX of this byte, snapshotted
                                      //        (0x004bf361, stored [ESP+0x10], DEC/JNZ)
    uint32_t i52c;                    // +0x367 (written BEFORE bQueueCount: 0x004bf349)
    SSaveRepairQueueItem queue[64];   // +0x36b: 64 entries, base = def WORD at +0x36b (the
                                      //        serialize loop base is ECX = +0x36f and
                                      //        stores the def at [ECX-4]: 0x004bf3a0;
                                      //        session 176 correction). The tail stores at
                                      //        +0x156b (byte 0x004bf45c) and +0x156c (REP
                                      //        MOVSD 0x32 0x004bf46d) run AFTER the loop
                                      //        and sit immediately after the 64 entries:
                                      //        0x36b + 64*0x48 = 0x156b.
    uint8_t  pad_tail[0x1634 - 0x156b];
    int32_t  aiWorldObjId;            // +0x1634: field1c00 obj's saveId164 as DWORD (full
                                      //        32-bit, not WORD), -1 when NULL
                                      //        (MOV EAX,[EAX+0x164] 0x004bf479; 0x004bf484)
    uint32_t u1c04;                   // +0x1638 (0x004bf48a)
    uint8_t  b1c08;                   // +0x163c (0x004bf496)
    uint8_t  b1c0c;                   // +0x163d (0x004bf4a2)
    uint32_t attract1c10;             // +0x163e: fort attract float bits (0x004bf4ae)
    uint8_t  b1c14;                   // +0x1642 (0x004bf4ba)
    uint32_t i1c28;                   // +0x1643
    uint32_t i1c2c;                   // +0x1647
    uint32_t i1c30;                   // +0x164b
    uint32_t i1c34;                   // +0x164f (0x004bf4ea)
    int8_t   anTargetFortIds1[8];     // +0x1653: list1 entry -> target->entityId28 BYTE,
                                      //        -1 when NULL (MOV [ECX+0x28] 0x004bf51e;
                                      //        byte store 0x004bf526)
    uint32_t auTargetFortData1[8];    // +0x165b: fort auTargetFortData1_1c58 (0x004bf52f)
    int8_t   anTargetFortIds2[8];     // +0x167b (loop 0x004bf55d; count = MOVSX b1d3c
    uint32_t auTargetFortData2[8];    // +0x1683  snapshot, DEC/JNZ 0x004bf57e)
    int16_t  awTargetObjIds1[8];      // +0x16a3: obj saveId164 WORD, -1 (MOV ESI,[ESI+0x164]
    uint32_t auTargetObjData1[8];     // +0x16b3  0x004bf5ae; loop 0x004bf5a7, EDI snapshot)
    int16_t  awTargetObjIds2[8];      // +0x16d3 (loop 0x004bf5f1)
    uint32_t auTargetObjData2[8];     // +0x16e3
    uint8_t  bCount1d38;              // +0x1703 (0x004bf4f6; MOVSX loop bound 0x004bf4ff)
    uint8_t  bCount1d3c;              // +0x1704 (0x004bf53c)
    uint8_t  bCount1d40;              // +0x1705 (0x004bf582; store between TEST and JLE)
    uint8_t  bCount1d44;              // +0x1706 (0x004bf5cc)
    uint8_t  b1d48;                   // +0x1707 (0x004bf616)
    uint32_t i1d4c;                   // +0x1708
    uint32_t i1d50;                   // +0x170c (written FIRST of the pair: 0x004bf627)
    uint32_t i1d54;                   // +0x1710 (0x004bf64b)
    uint32_t i1d58;                   // +0x1714 (written BEFORE i1d54: 0x004bf63f)
    uint32_t i1d5c;                   // +0x1718 \ the three dwords CFortress_WriteSaveChunks
    uint32_t i1d60;                   // +0x171c / pre-zeroed at 0x004bec92-9e before the
    uint32_t i1d64;                   // +0x1720 / call (always overwritten by serialize)
    uint32_t i1d68;                   // +0x1724
    uint32_t i1d6c;                   // +0x1728
    uint32_t i1d70;                   // +0x172c
    uint32_t i1d74;                   // +0x1730
    uint8_t  b1d78;                   // +0x1734 (0x004bf6ab)
    uint8_t  b1d79;                   // +0x1735 (0x004bf6b7)
    uint32_t flags1d7c;               // +0x1736 (0x004bf6c3)
    uint32_t grid5784[32][32];        // +0x173a: fort hexFlags[32][32] at +0x5784, 1024
                                      //        dwords (nested loop 0x004bf6db-0x004bf6ee;
                                      //        NOTE the other grid hexGrid@+0x2d88 is NOT
                                      //        serialized)
    uint8_t  aiScript[0x1195];        // +0x273a: filled by CScriptVM_SerializeAIScriptTo-
                                      //        Record 0x004c0d40 (ECX = fort regBlock1b34,
                                      //        arg = rec+0x273a via ADD EBX,0x273a;PUSH,
                                      //        RET 4: 0x004bf6f0-0x004bf6fd)
};
#pragma pack(pop)
static_assert(offsetof(SSaveFortressRecord, wHud18Id) == 0x005 &&
              offsetof(SSaveFortressRecord, f148) == 0x018 &&
              offsetof(SSaveFortressRecord, aw16c) == 0x02b &&
              offsetof(SSaveFortressRecord, wProj1acId) == 0x04d &&
              offsetof(SSaveFortressRecord, awGuidedIds) == 0x051 &&
              offsetof(SSaveFortressRecord, bGuidedCount) == 0x061 &&
              offsetof(SSaveFortressRecord, block224) == 0x090,
              "SSaveFortressRecord A");
static_assert(offsetof(SSaveFortressRecord, bAC) == 0x10c &&
              offsetof(SSaveFortressRecord, i2ac) == 0x110 &&
              offsetof(SSaveFortressRecord, i2dc) == 0x134 &&
              offsetof(SSaveFortressRecord, i2e8) == 0x13c &&
              offsetof(SSaveFortressRecord, name2ed) == 0x140 &&
              offsetof(SSaveFortressRecord, timer310) == 0x161 &&
              offsetof(SSaveFortressRecord, au31c) == 0x169 &&
              offsetof(SSaveFortressRecord, au39c) == 0x1e9 &&
              offsetof(SSaveFortressRecord, i41c) == 0x269 &&
              offsetof(SSaveFortressRecord, au434) == 0x281 &&
              offsetof(SSaveFortressRecord, au474) == 0x2c1,
              "SSaveFortressRecord B");
static_assert(offsetof(SSaveFortressRecord, i318) == 0x2e2 &&
              offsetof(SSaveFortressRecord, au49c) == 0x2e7 &&
              offsetof(SSaveFortressRecord, w51c) == 0x361 &&
              offsetof(SSaveFortressRecord, w520) == 0x363 &&
              offsetof(SSaveFortressRecord, bQueueCount) == 0x366 &&
              offsetof(SSaveFortressRecord, i52c) == 0x367 &&
              offsetof(SSaveFortressRecord, queue) == 0x36b,
              "SSaveFortressRecord C");
static_assert(offsetof(SSaveFortressRecord, aiWorldObjId) == 0x1634 &&
              offsetof(SSaveFortressRecord, anTargetFortIds1) == 0x1653 &&
              offsetof(SSaveFortressRecord, auTargetFortData1) == 0x165b &&
              offsetof(SSaveFortressRecord, anTargetFortIds2) == 0x167b &&
              offsetof(SSaveFortressRecord, awTargetObjIds1) == 0x16a3 &&
              offsetof(SSaveFortressRecord, awTargetObjIds2) == 0x16d3 &&
              offsetof(SSaveFortressRecord, bCount1d38) == 0x1703,
              "SSaveFortressRecord D");
static_assert(offsetof(SSaveFortressRecord, grid5784) == 0x173a &&
              offsetof(SSaveFortressRecord, aiScript) == 0x273a &&
              sizeof(SSaveFortressRecord) == 0x38cf,
              "SSaveFortressRecord must be exactly 0x38cf bytes");
// queue[64] ends at +0x156a; the tail stores at +0x156b (byte) / +0x156c (MOVSD 0x32)
// sit immediately behind the entries - assert that adjacency the bodies rely on:
static_assert(0x36b + 64 * 0x48 == 0x156b && 0x36b + 64 * 0x48 + 1 == 0x156c,
              "SSaveFortressRecord queue tail adjacency");

// 0x004c5830: SavePointerFixupTable_Ctor - allocates the 5 fixup queues and the 5
// resolved-value tables (capacities arg1..arg5, zero-filled); returns this.
CSavePointerFixupTable *__thiscall SavePointerFixupTable_Ctor(
    CSavePointerFixupTable *this_ptr, int tbl0_count, int tbl1_count, int tbl2_count,
    int tbl3_count, int tbl4_count);

// 0x004c5f50: CUIWindow_WriteWindowTreeRecursive - serializes a UI window subtree
// into 0xed-byte records (node->vtable[+4]) and writes them to the save stream
uint8_t __thiscall CUIWindow_WriteWindowTreeRecursive(CUIWindow *this_ptr, void *pRecordBuf,
                                                      void *pFile);

// 0x004c5fb0: CUIWindow_DeserializeBaseFromSaveRecord - fills a window from a
// chunk-9 record: base vtable, lookup-table-4 registration, link fixups, scalars
CUIWindow *__thiscall CUIWindow_DeserializeBaseFromSaveRecord(CUIWindow *this_ptr,
                                                              const SUIWindowSaveRecord *pRec);

// 0x004c6310: CUIWindow_SerializeBaseToSaveRecord - the inverse: fills a 0xed-byte
// chunk-9 record from a window (ids of parent/sibling/child/link, scalars, text)
void __thiscall CUIWindow_SerializeBaseToSaveRecord(CUIWindow *this_ptr,
                                                    SUIWindowSaveRecord *pRec);

// 0x004c6640: CUIWindowType6_SerializeToSaveRecord - subtype 6 record override:
// base serializer + record subtype byte 6 (the other subtype overrides live at
// 0x004c6490..0x004c675f, rebuilt in M142l-7: CUIWindowType1-5/7-12 below)
void __thiscall CUIWindowType6_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);

// 0x004c6490,0x004c64e0,0x004c6520,0x004c65b0,0x004c6600 and
// 0x004c6660,0x004c6690,0x004c66c0,0x004c66f0,0x004c6720,0x004c6750:
// CUIWindowType1-5/7-12 record overrides (M142l-7). Same shape: base serializer,
// subtype byte, then the record tail +0xd6..+0xec from derived fields; each
// subtype's exact field map is in the body comments in savegame.cpp.
void __thiscall CUIWindowType1_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType2_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType3_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType4_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType5_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType7_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType8_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType9_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType10_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                      SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType11_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                      SUIWindowSaveRecord *pRec);
void __thiscall CUIWindowType12_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                      SUIWindowSaveRecord *pRec);

// 0x004c6780: SaveGame_CheckSaveFileValid - copies the filename into
// g_szCurrentSaveFilename, validates it through a scratch manager and stores the
// result in g_bSaveFileValid; returns the same flag
uint8_t __fastcall SaveGame_CheckSaveFileValid(const char *filename);

// 0x004c6800: SaveGame_LoadGameAndSwitchLevelIfNeeded - loads the save into a
// scratch manager; if the saved level/mission/biome/mode bytes match the live
// globals the mission world is hot-reloaded, otherwise the globals are
// overwritten and the whole game world is shut down and re-initialized
uint8_t __fastcall SaveGame_LoadGameAndSwitchLevelIfNeeded(const char *filename);

// 0x004c6e30: CSaveGameManager_WriteCustomFortressFiles - embeds the custom
// fortress files into the save stream (CFD_CFF0..3 by string constant for game
// type 2, else the savegame\sdr1967* strings matching the selected fort name)
uint8_t __thiscall CSaveGameManager_WriteCustomFortressFiles(CSaveGameManager *this_ptr,
                                                             void *pFile);  // AL = ok

// 0x004c6f30: CSaveGameManager_WriteTerrainModificationChunk - writes chunk 12:
// header {1.04f, id 12, count 1, size 0xc + 8*nSpanCount}, the 0xc-byte payload
// {unk_04, unk_08, nSpanCount} and the span data; returns the success flag
uint8_t __thiscall CSaveGameManager_WriteTerrainModificationChunk(CSaveGameManager *this_ptr,
                                                                  void *pFile);

// 0x004c5cb0: CSaveGameManager_WriteUIWindowHierarchyChunk - writes savegame chunk 9
// (header + the 6 UI window tree roots and their subtrees); returns success flag
uint8_t __thiscall CSaveGameManager_WriteUIWindowHierarchyChunk(CSaveGameManager *this_ptr,
                                                                void *pFile);
