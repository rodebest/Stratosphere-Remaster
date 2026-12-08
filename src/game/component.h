// Shared header for the game-object classes (Milestone I5): CFortress, CFortressComponent,
// CComponentDef, CProjectileOrEffect, CCameraController, CEditorPlacedObject, CAttackTarget.
// One canonical definition per class; src/game/projectile.h used to hold its own partial
// copies of CFortress / CFortressComponent / CProjectile - they are gone, projectile.h now
// includes this file and only aliases `CProjectile` = CProjectileOrEffect.
//
// Offsets are asm-checked: each field comment names a site seen in decomp/strat_all.asm in
// the session that added it. The old "Milestone 102 batch" view (behaviours, 0x00445110..)
// and the M067 projectile view (0x00466590..0x00469e20) carry their earlier sessions' asm
// checks; everything merged in session 21 (2026-10-28) cites the function directly:
//  - CFortress: list walk + [EAX+0x1c14] clear 0x004adee0..; +0x1b34 store/clear 0x0042cde1,
//    0x0042d063, 0x0042d983/9a0; +0x3d8c/+0x3d90 in fortress lifecycle loops (0x0042d8e1/ef
//    next to the +0x1b34 use; ~60 sites); +0x20c read as yaw at 0x004adf07; save-record id
//    [EAX+0x28] via +0x110 owner at 0x004c318e..9d (OR -1 = no entity).
//  - CFortressComponent: +0x54c pointer deref +0xdc/+0x1bc in the aim add chain at
//    0x0046782d..45 (same slot component.h names `def`, +0xdc is its angleOffset); +0x5c4
//    FADD 0x00467845; CAttackTarget type stores 1/2/3 at +0x410 (0x004414d3, 0x00441639,
//    0x00441a94, 0x00444532 - matches the 0x4441f0/0x444230 target handlers).
//  - CProjectileOrEffect: save-record writer 0x004c3160 CProjectileOrEffect_SerializeToSaveRecord
//    (thiscall ECX=this, RET 0x4 - c20400 at 0x004c34f6, corrected from "RET 0xc" using
//    the full asm dump 0x004c3160-0x004c34f6, session 186): copies the 17-float block at
//    +0xa4 (+0x44), byte +0x10c, ptrs +0x110/+0x114/+0x118 (then [obj+0x28]), word +0x1c8;
//    full field list and the 16-bit arch-id quirk in src/game/savegame.cpp.
//  - CCameraController (size 0xFC): ctor 0x004addb0 (LEA EBP,[ESI+0xf0] sub-object init),
//    reset 0x004ade70 (field stores 0x08..0xec, heading history loop 0x004adef9..12),
//    set-target 0x004adfe0 ([ESI]/[ESI+4]), on-fortress-destroyed 0x004ae010 (RET 8);
//    sizeof 0xFC confirmed by the original's magic divide-by-252 at 0x004be9dc..05
//    (0x82082083 / SAR 7) over the camera array pair 0x005bde7c/0x005bde80.
//  - CEditorPlacedObject: FindObjectLinkingToThis 0x0044fd70: six layer lists at
//    0x0058ad74 + idx*0x50 walked through [obj+0x000], back-reference compare [obj+0x158].
//
// Watch out: the CEditorPlacedObject views in replies M105a/b/d (vPos +0x14, layer +0x150,
// label +0x17c, ...) are NOT confirmed - the 0x004c3xxx sites they were read from belong to
// the CProjectileOrEffect save-record writer, not the editor class. Only the offsets quoted
// above from 0x0044fd70 are named here.
//
// Note: the AI catalog (part_04) says CFortressComponent is 0x630 bytes, but the network
// param helpers 0x0041f580 / 0x0041f710 read [component + 0x69c], so the object is larger.
// CFortress is at least 0x6784 (hexFlags[32][32] at +0x5784); its full size is unknown.
#pragma once
#include "../core/re.h"
#include "mathtypes.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct CFortress;
struct CComponentDef;
struct CFortressComponent;
struct CProjectileOrEffect;
struct CDynArray;   // defined in src/game/containers.h (used by CFortress +0x1d80)
struct SSaveFortressRecord; // defined in src/game/savegame.h (chunk-2 record, 0x38cf)
struct ProjModelData;   // defined in src/game/projectile.h
struct ProjArchetype;   // defined in src/game/projectile.h

// CAttackTarget (0x14): the aim target stored in CProjectileOrEffect at +0x11C (target)
// and +0x130 (source), and in CFortressComponent at +0x410. type 1 = component,
// 2 = fortress-local position, 3 = world position (0x00444230 / 0x00468f21; component
// type stores 1/2/3 at +0x410 at 0x004414d3/0x00441639/0x00441a94 - session 21 asm).
struct CAttackTarget {
    int32_t type;                      // +0x00
    void *obj;                         // +0x04 component / fortress
    Vec3f pos;                         // +0x08
};
static_assert(sizeof(CAttackTarget) == 0x14, "CAttackTarget");

// One dword of a behaviour slot's 0x40-byte data block. Each behaviour type uses its own
// layout (documented next to the init function); words are floats or ints per behaviour.
union BehaviorWord {
    float f;
    int32_t i;
    uint32_t u;
};

#pragma pack(push, 1)
// Component power-grid conduit list, the object at CFortressComponent+0x544
// (loop at 0x004a6ac0..b02 reads +0x04 count / +0x08 array; 0x00472760 the same).
struct CComponentConduits {
    uint8_t             pad_00[4];     // 0x00
    int32_t             count;         // 0x04
    CFortressComponent **list;         // 0x08: `count` entries
};
static_assert(offsetof(CComponentConduits, count) == 0x04, "conduits count");
static_assert(offsetof(CComponentConduits, list) == 0x08, "conduits list");

#pragma pack(pop)
// Power grid manager, the object at CFortress+0x3d94 (CFortressComponent_
// RenderPowerGridConduits 0x00472760 asm THIS session: reads [+0x0c] and [+0x14] as
// float arrays indexed by CFortressComponent+0x1b0; digest:1359 same two offsets in
// CFortress_RenderPlacementPowerConduits 0x0043a690 - demand/+0x0C, supply/+0x14).
// Reply name PowerGridManager kept. Internal layout COMPLETED session 120 from the
// CFortressComponent_CtorFromSave 0x0043ec70 asm (destroy+rebuild chain
// 0x0043f4eb-0043f5d2: cap 0x40 at 0043f584, group array + FOUR 0x100-byte arrays
// each via CALL 0x00523420, object itself new(0x1c) 0043f56c, free order
// groups08/0C/10/14/18/object 0043f527-f569; per-group free = +0x08 items then the
// 0x0c CPtrSet header 0043f502-f50f).
// THE FOUR ARRAYS RENAMED session 148 from the CPowerGridManager_
// DistributePowerAndEnergy 0x00443610 asm read IN FULL this session: all five
// arrays are zeroed for group g at 00443636-00443679, then per group member
// +0x0C accumulates component powerGen56c (00443773-8e), +0x10 accumulates
// component maxBatteryDrain570 (00443793-004437a4), +0x14 accumulates
// GetPrimaryEnergyDemand(comp,1) (00443790-004437bc) and +0x18 accumulates
// GetSecondaryEnergyDemand(comp,1) (004437bf-004437d1). The old "demand/+0x0C,
// supply/+0x14" reading (from the render functions only) is therefore INVERTED;
// the render sites keep their local demand/supply names:
// CFortressComponent_RenderPowerGridConduits 0x00472760 (world.cpp:3030) and
// CFortress_RenderPlacementPowerConduits 0x0043a690 (fortress.cpp:11074).
struct CPtrSet;                      // defined in component.cpp (0x0c: capacity,
                                     // count, items); a power GROUP is one
struct PowerGridManager {
    int32_t  capacity00;               // 0x00: 0x40 in the 0x0043ec70 rebuild
    int32_t  groupCount04;             // 0x04: number of power GROUPS; CFortress_
                                       //   RenderPlacementPowerConduits 0x0043a6d5
                                       //   MOV EAX,[EAX+4] sizes the REP STOSD that
                                       //   clears its stack groupVisited window (s115 asm);
                                       //   the 0x0043ec70 rebuild stores 0 (0043f581);
                                       //   ++ per NEW group in BuildConnectedGroups
                                       //   0x004433c0 (INC [EBP+4] at 00443518, s148)
    void   **groups08;                 // 0x08: array of capacity group POINTERS; each
                                       //   group is a CPtrSet (fortress.cpp:10886 -
                                       //   free chain 0043f4f8-f525 frees items then header)
    float   *sumPowerGen0c;            // 0x0c: per group: sum of component powerGen56c
                                       //   (00443773-8e, s148); was demand0c
    float   *sumMaxBattery10;          // 0x10: per group: sum of component
                                       //   maxBatteryDrain570 (00443793-004437a4, s148);
                                       //   was arr10
    float   *sumMaxPriDemand14;        // 0x14: per group: sum of
                                       //   GetPrimaryEnergyDemand(comp,1) = the configured
                                       //   primaryRate55c (00443790-004437bc, s148);
                                       //   was supply14
    float   *sumMaxSecDemand18;        // 0x18: per group: sum of
                                       //   GetSecondaryEnergyDemand(comp,1) = secondaryRate564
                                       //   (004437bf-004437d1, s148); was arr18
};
static_assert(sizeof(PowerGridManager) == 0x1C, "grid mgr size (new 0x1c 0043f56c)");
static_assert(offsetof(PowerGridManager, capacity00) == 0x00, "grid cap");
static_assert(offsetof(PowerGridManager, groupCount04) == 0x04, "grid group count");
static_assert(offsetof(PowerGridManager, groups08) == 0x08, "grid groups");
static_assert(offsetof(PowerGridManager, sumPowerGen0c) == 0x0c, "grid sumPowerGen");
static_assert(offsetof(PowerGridManager, sumMaxBattery10) == 0x10, "grid sumMaxBattery");
static_assert(offsetof(PowerGridManager, sumMaxPriDemand14) == 0x14, "grid sumMaxPri");
static_assert(offsetof(PowerGridManager, sumMaxSecDemand18) == 0x18, "grid sumMaxSec");

// The damage-stat scaler heap block at CFortressComponent+0x620 (new(0x198) in the
// CFortressComponent_CtorFromSave chains, fortress.cpp:12495/13265 "CDamageStatScaler,
// 0x198 bytes" comments, cap 19 exactly saturated there; every stat registered through
// CDamageStatScaler_RegisterScalableStat 0x00443c30, updated by
// CDamageStatScaler_UpdateStatsForHealth 0x00443ce0 - both integrated I116/P101d
// session 148; the struct layout comes from the P101d offsets plus the fortress.cpp
// registration sites' field use):
struct CDamageStatScaler {
    int32_t m_nStatCount;              // +0x00 (max 19 registered)
    float  *m_apTargetStatPtrs[20];    // +0x04: the stat slots being scaled
    float  *m_apTargetInvStatPtrs[20]; // +0x54: their 1/value partners (NULL allowed)
    float   m_afHealthyVals[20];       // +0xA4
    float   m_afDamagedVals[20];       // +0xF4
    float   m_afInvSpanVals[20];       // +0x144: 1/|healthy - damaged|
    float   m_fInvMaxHealth;           // +0x194
};
static_assert(sizeof(CDamageStatScaler) == 0x198, "CDamageStatScaler size");
static_assert(offsetof(CDamageStatScaler, m_nStatCount) == 0x00, "m_nStatCount offset");
static_assert(offsetof(CDamageStatScaler, m_apTargetStatPtrs) == 0x04, "m_apTargetStatPtrs offset");
static_assert(offsetof(CDamageStatScaler, m_apTargetInvStatPtrs) == 0x54, "m_apTargetInvStatPtrs offset");
static_assert(offsetof(CDamageStatScaler, m_afHealthyVals) == 0xa4, "m_afHealthyVals offset");
static_assert(offsetof(CDamageStatScaler, m_afDamagedVals) == 0xf4, "m_afDamagedVals offset");
static_assert(offsetof(CDamageStatScaler, m_afInvSpanVals) == 0x144, "m_afInvSpanVals offset");
static_assert(offsetof(CDamageStatScaler, m_fInvMaxHealth) == 0x194, "m_fInvMaxHealth offset");

#pragma pack(push, 1)

// CFortress::queue530 entry (0x58 bytes; component.h keeps the block itself as raw
// bytes; field map pinned by the CFortress_SerializeToSaveRecord 0x004bed60 asm,
// session 175: loads 0x004bf37c..0x004bf437).
struct SRepairQueueItem {
    CComponentDef *compDef;            // +0x00: def pointer (index = (p-0x00576988)/0x268)
    uint32_t u04;                      // +0x04
    uint8_t b08;                       // +0x08
    uint8_t pad_09[0x0c - 0x09];
    uint32_t u0c;                      // +0x0c
    uint32_t u10;                      // +0x10
    // +0x14..+0x23: dword, byte, dword, byte - session 237 self-test differential
    // caught the old byte/dword/byte split (st_savegame 0x004bed60 FAIL at rec
    // +0x380). Serialize pairs (src [ESI+Y] -> dst [ECX+Y], ESI = entry+4):
    // MOV EDX,[ESI+0x10]/MOV [ECX+0x10] 0x004bf3ba/3bd (DWORD);
    // MOV AL,[ESI+0x14]/MOV [ECX+0x14] 0x004bf3c0/3c3 (BYTE);
    // MOV EDX,[ESI+0x18]/MOV [ECX+0x18] 0x004bf3c6/3c9 (DWORD);
    // MOV AL,[ESI+0x1c]/MOV [ECX+0x1c] 0x004bf3cc/3cf (BYTE).
    uint32_t u14;                      // +0x14
    uint8_t b18;                       // +0x18 (deserialize MOVSXs it into the
    uint8_t pad_19[0x1c - 0x19];       //   fort slot as a DWORD 0x004c0285/89)
    uint32_t u1c;                      // +0x1c (0x004bf3c6 / dword 0x004c028c)
    uint8_t b20;                       // +0x20 (0x004bf3cc / MOVSX-dword 0x004c029a)
    uint8_t pad_21[0x24 - 0x21];
    CFortressComponent *apComps[8];    // +0x24 (LEA EDX,[ESI+0x20] with ESI = entry+4)
    uint32_t au44[4];                  // +0x44 (LEA EAX,[ESI+0x40])
    void *node54;                      // +0x54: UI node; its dword +0x14 is saved as the
                                       //   record word (TEST 0x004bf42b, [EAX+0x14] 0x004bf42f)
};
static_assert(offsetof(SRepairQueueItem, apComps) == 0x24 &&
              offsetof(SRepairQueueItem, au44) == 0x44 &&
              offsetof(SRepairQueueItem, node54) == 0x54 &&
              sizeof(SRepairQueueItem) == 0x58, "SRepairQueueItem layout");

// I111 s111 (P097d): obstacle-avoidance angle interval. CFortress_UpdateObstacle-
// AvoidanceSteering 0x00437c30 puts 32 of them on the stack (SUB ESP,0x180, stride
// 0xC) and zeroes only +0x08 first; the scan callees 0x00437d00 / 0x00438250 /
// 0x004387d0 fill intervals, 0x00439260 consumes them (all four: LATER M097 chunks).
struct SAngleInterval {
    float fStartAngle;                 // +0x00
    float fSpanAngle;                  // +0x04: angular SPAN, end = normalize(start+span)
                                       //   (s114: the two consumers 0x004396c0/
                                       //   0x00439260 treat it as a span; component.h
                                       //   previously guessed "end angle" - wrong)
    int32_t nActive;                   // +0x08: nonzero = interval filled this pass
};
static_assert(sizeof(SAngleInterval) == 0x0c, "SAngleInterval size");

// CFortress_BuildSweptCollisionBox2D (0x00437a00) output record: the four oriented
// box corners in the ground plane (world Y is up, so the axes are X and Z), the
// segment midpoint, and the axis-aligned bounds. Offsets pinned by the differential
// self-test of 0x00437a00 (session 111: both sides fill the same buffer).
struct SSweptCollisionBox2D {
    float afCorners[4][2];             // +0x00..0x1f: [i][0]=X, [i][1]=Z
    float fCenterX;                    // +0x20
    float fCenterZ;                    // +0x24
    float fMinX;                       // +0x28
    float fMinZ;                       // +0x2c
    float fMaxX;                       // +0x30
    float fMaxZ;                       // +0x34
};
static_assert(sizeof(SSweptCollisionBox2D) == 0x38, "SSweptCollisionBox2D size");

// I111 s113 (P097g/P097h): terrain obstacle polygons of the chunk records in the
// dynamic array at 0x005b7538 (the same array world.cpp walks as WorldBlockerArray /
// g_TerrainChunkArray_5b7538 in CFortress_IsPointOccludedByTerrain; the record's
// +0x3c/+0x40/+0x44/+0x48/+0x54 layout verified by the 0x004387d0 differential).
// CFortress_CheckTerrainAvoidanceAndCollision 0x004387d0 classifies the polygon
// vertices against an intersection AABB (outcodes 0..8 into pVertCodes) and keeps
// the edges that straddle it in pCandidateEdges; CTerrainObstacle_ClipEdgesAgainstSweptBox
// 0x00438ea0 intersects those edges with the fortress's swept box and records the
// longest hit-point chord at +0x58..+0x64 AND in CFortress collSegWorld* (+0x4630).
struct STerrainPolygon {
    Vec3f *pVerts;                   // +0x00 vertex array, stride 0xC (y = ground alt)
    int32_t nVerts;                  // +0x04
    int32_t unk_08;                  // +0x08
    float radiusSq;                  // +0x0c: bounding circle sq radius, tested against
                                     //   the swept-box centre (0043894f FCOM chain)
    float minX;                      // +0x10..0x1c: axis-aligned bounds
    float minZ;
    float maxX;
    float maxZ;
    float centerX;                   // +0x20..0x24: bounding-circle centre
    float centerZ;
};
static_assert(sizeof(STerrainPolygon) == 0x28, "STerrainPolygon size");
static_assert(offsetof(STerrainPolygon, pVerts) == 0x00 &&
              offsetof(STerrainPolygon, radiusSq) == 0x0c &&
              offsetof(STerrainPolygon, minX) == 0x10 &&
              offsetof(STerrainPolygon, centerX) == 0x20, "STerrainPolygon fields");

struct CTerrainObstacle {
    uint8_t unk_00[0x3c];            // +0x00 chunk-record head (cf. world.cpp: +0x28
                                     //   collider, +0x30 owning placed object)
    STerrainPolygon *pPolygons;      // +0x3c polygon array, stride 0x28
    int32_t nPolygons;               // +0x40
    int32_t *pVertCodes;             // +0x44 scratch: per-vertex outcodes (0..8)
    int32_t *pCandidateEdges;        // +0x48 scratch: edge indices accepted by the
                                     //   9x9 table at 0x00558908
    uint8_t unk_4c[0x54 - 0x4c];
    int32_t nCandidateEdges;         // +0x54 scratch count, zeroed per polygon
    float chordX0;                   // +0x58..0x64: longest intersection chord, written
    float chordZ0;                   //   by CTerrainObstacle_ClipEdgesAgainstSweptBox
    float chordX1;                   //   0x00438ea0 (FSTP [ESI+0x58..] 0043920a-0x00439226)
    float chordZ1;
};
static_assert(sizeof(CTerrainObstacle) == 0x68, "CTerrainObstacle size");
static_assert(offsetof(CTerrainObstacle, pPolygons) == 0x3c &&
              offsetof(CTerrainObstacle, nPolygons) == 0x40 &&
              offsetof(CTerrainObstacle, pVertCodes) == 0x44 &&
              offsetof(CTerrainObstacle, pCandidateEdges) == 0x48 &&
              offsetof(CTerrainObstacle, nCandidateEdges) == 0x54 &&
              offsetof(CTerrainObstacle, chordX0) == 0x58 &&
              offsetof(CTerrainObstacle, chordZ1) == 0x64, "CTerrainObstacle fields");

// CFortress.terrainImpactSpans (+0x45b4) record: one per impacted edge, appended by
// CFortress_RecordImpactedPolygonEdge 0x004397f0 (called from 0x00438ea0), read by the
// wedge-carve loop of 0x004387d0 (edge-span walk 00438b6f-00438e79, s113 differential).
struct STerrainImpactSpan {
    STerrainPolygon *pPoly;          // +0x00
    int32_t nStartEdge;              // +0x04
    int32_t nEndEdge;                // +0x08
};
static_assert(sizeof(STerrainImpactSpan) == 0x0c, "STerrainImpactSpan size");
static_assert(offsetof(STerrainImpactSpan, pPoly) == 0x00 &&
              offsetof(STerrainImpactSpan, nStartEdge) == 0x04 &&
              offsetof(STerrainImpactSpan, nEndEdge) == 0x08, "STerrainImpactSpan fields");

// I111 s114 (P097j): the AI target-query context passed to
// CFortress_EvaluateTargetQuery 0x004398c0 (case table on CFortress.aiTargetType1bc4,
// which candidate field each case selects; P097j_prep, audit OK, self-tested).
struct CFortress;
struct SAITargetQueryContext {
    uint8_t pad_00[0xcc];
    CFortress **ppFortressSlots;     // 0x0cc: 4 fortress candidate slots
    uint8_t pad_d0[0x04];
    uint8_t **ppStructureSlots;      // 0x0d4: 4 structure candidate slots
    uint8_t pad_d8[0x20];
    CFortress *pSecondaryFortress;   // 0x0f8
    CFortress *pPrimaryFortress;     // 0x0fc (written back by the list-scan cases)
    uint8_t *pPrimaryStructure;      // 0x100: record pointer, world position at +0x14
    uint8_t *pSecondaryStructure;    // 0x104
    // (I112 s115: CFortress_FindClosestVisibleResourceDeposit 0x0043a310 case
    //  context store - MOV dword [EDX+0x110],EDI at 0043a388, EDX = this arg1)
    uint8_t pad_108[8];
    void *pClosestDeposit110;        // 0x110: nearest visible CResourceDeposit (cases 14-17)
};
static_assert(sizeof(SAITargetQueryContext) == 0x114, "SAITargetQueryContext size");
static_assert(offsetof(SAITargetQueryContext, ppFortressSlots) == 0xcc &&
              offsetof(SAITargetQueryContext, ppStructureSlots) == 0xd4 &&
              offsetof(SAITargetQueryContext, pSecondaryFortress) == 0xf8 &&
              offsetof(SAITargetQueryContext, pPrimaryFortress) == 0xfc &&
              offsetof(SAITargetQueryContext, pPrimaryStructure) == 0x100 &&
              offsetof(SAITargetQueryContext, pSecondaryStructure) == 0x104 &&
              offsetof(SAITargetQueryContext, pClosestDeposit110) == 0x110,
              "SAITargetQueryContext fields");

// Hex-tile list owned by a CFortressComponent (slots 0x53c / 0x540). Entry i:
// xFlags[i] low 6 bits = hex column, bit 0x40 = terrain-type entry (fort+0x4784 cell)
// instead of a component hex; yCoords[i] = hex row. Grid index = (x << 5) + y.
// Shape read in CFortressComponent_Dtor 0x0043f730 THIS session ([p+4] count,
// [p+8] xFlags, [p+0xc] yCoords, [p] ownsArrays free gate 0043fc19.. / 0043ff82).
struct SComponentTileList {
    int32_t  ownsArrays;               // 0x00: free xFlags+yCoords when != 0 (0043ff82/004402a8)
    int32_t  count;                    // 0x04: loop bound snapshot
    uint32_t *xFlags;                  // 0x08
    int32_t  *yCoords;                 // 0x0c
};
static_assert(offsetof(SComponentTileList, ownsArrays) == 0x00 &&
              offsetof(SComponentTileList, count) == 0x04 &&
              offsetof(SComponentTileList, xFlags) == 0x08 &&
              offsetof(SComponentTileList, yCoords) == 0x0c, "SComponentTileList");

// A floatstone deposit record (target list 2 entries at CFortress +0x1cb8). Its world
// position is the float triple at +0x14: CFortressComponent_UpdateWeaponTargetingAnd-
// Fire 0x00441290 reads [resourceTarget18c + 0x14..0x1c] as the aim target position
// (I115 s145); same +0x14 note as SAITargetQueryContext::pPrimaryStructure. Internal
// layout beyond that not reversed.
struct CFloatstoneDeposit {
    uint8_t pad_00[0x14];
    float   pos[3];                    // 0x14..0x1f world position
};
static_assert(offsetof(CFloatstoneDeposit, pos) == 0x14, "CFloatstoneDeposit pos");

struct CFortressComponent {
    Vec3f localPos;                    // 0x000: fortress-local placement (was CProjectile.h view
                                       // "+0x000 (0x46888b)"; M054 reads X@0x00, Z@0x08, yaw@0x10)
    uint8_t pad_00c[0x10 - 0xc];
    float localYaw10;                  // 0x010: placement yaw; script property 0xcb getter
                                       // FLD [ESI+0x10] (0x004b8a2d, session 158)
    uint8_t pad_014[0x48 - 0x14];
    float localMatrix[16];             // 0x048: component-local 4x4 transform
    float *parentMatrix;               // 0x088: parent (fortress) 4x4 transform
    uint8_t pad_08c[0xd8 - 0x8c];
    uint8_t *model;                    // 0x0d8: model hierarchy; float scale at +0x0a (unaligned)
    float animChannel[0x10];           // 0x0dc: sub-object animation channels (index from slot data)
    uint8_t pad_11c[0x120 - 0x11c];
    void *obj120;                      // 0x120: owned sub-object; CFortressComponent_Dtor
                                       // 0x0043f730 calls its scalar deleting destructor
                                       // vtable[0](obj, 1) then zeroes the slot
                                       // (0044038a-0044039a, asm THIS session)
    uint8_t pad_124[0x134 - 0x124];
    void *buf134;                      // 0x134: heap buffer, freed UNCONDITIONALLY at the
                                       // dtor tail (0044039a-a4; CRT free accepts NULL)
    uint8_t pad_138[0x13c - 0x138];
    void *buf13c;                      // 0x13c: heap buffer, freed at the dtor tail (004403b0-bf)
    uint8_t pad_140[0x144 - 0x140];
    void *obj_144;                     // 0x144: companion object; the hotkey handler clears bits
                                       // 0x40/0x80 of byte [obj_144+0x20] on group deselect and
                                       // sets 0x80 on select (0x004e6571..0x004e65b0, session 49 asm)
    uint8_t pad_148[0x14c - 0x148];
    int32_t saveId14c;                 // 0x14c: save-record id, assigned sequentially by
                                       // CSaveGameManager_AssignSequentialSaveIds 0x004bea98
                                       // (I42 asm session 174)
    int32_t i150;                      // 0x150/0x154: zeroed for every component of
    int32_t i154;                      // pCurFortress by script property 0xff
                                       // (0x004b51b0 loop 0x004b6ef0.., session 157)
    uint8_t pad_158[0x15c - 0x158];
    uint32_t selectionFlags;           // 0x15c: bit 0 = selected (debug draw)
    CFortressComponent *targetQueue[8];// 0x160: queued targets, 0x17c = last slot
    int32_t i180;                      // 0x180: script property 0xd2 and the 0x84 fortress
                                       // loop store the i1be4 value here (session 157)
    int32_t gunnerSkill;               // 0x184: index into PROJ_SKILL_DECOY table 0x0054aa78
                                       // (decoy shot, old projectile.h view 0x00469..)
    CFortressComponent *autoTarget188; // 0x188: auto-acquired target COMPONENT; set from the
                                       //   fortress target list by CFortressComponent_Acquire-
                                       //   AutoTarget 0x00442bf0, used by CFortressComponent_
                                       //   UpdateWeaponTargetingAndFire 0x00441290 and cleared
                                       //   at 0x00442915 (I115 s145). 0x00441290 also writes
                                       //   the last fire-RESULT mode 0..5 to +0x184 (004428a6
                                       //   MOV [ESI+0x184],3 - same slot as gunnerSkill above).
    CFloatstoneDeposit *resourceTarget18c; // 0x18c: floatstone-deposit target, picked by
                                       //   0x00442bf0 from fortress +0x1cb8 entries (mode 8);
                                       //   0x00441290 aims at its +0x14 position (I115 s145)
    int32_t i190;                      // 0x190: cleared alongside i180 (script properties
                                       // 0x84/0xd2 of 0x004b51b0, session 157)
    int32_t i194;                      // 0x194: int script property 0xd4 of 0x004b51b0 (s.157)
    int32_t powered198;                // 0x198: nonzero = component is powered
                                       // (weapon tally 0x004a4ea5, 0x004a4e40). 0x00441290
                                       // also writes 1 on "manual aim inside the firing arc"
                                       // (same slot, one of the stories re-used; s145)
    int32_t weapon19c;                 // 0x19c: nonzero = component is a weapon
                                       // (weapon tally 0x004a4e90, 0x004a4e40). 0x00441290
                                       // writes 1 when it just manual-aimed (0044147a/s145)
    int32_t autoAimClearLoS1a0;        // 0x1a0: 1 = last auto-aim pass had a clear line of
                                       //   fire through allies (set at 0x0044283e after
                                       //   Fortress_IsLineOfFireClearOfAllies != 0, s145)
    int32_t autoAimed1a4;              // 0x1a4: 1 = an auto/area aim pass ran this tick
                                       //   (0x004427c3 MOV [ESI+0x1a4],EDI=1 before the arc
                                       //   gate, s145)
    int32_t powerTimer1a8;             // 0x1a8: power-conduit timer; zeroed per frame at
                                       // 0x004a6a59, set to 1 when conduits drawn (0x004727xx
                                       // tail store [ECX+0x1a8]=1); gates the pulse walk
    uint32_t pulseState1ac;            // 0x1ac: selection pulse (reply M050 "powerPulseState"):
                                       // 5 on select, 0x004a6061/0x004a61de (0x004a5d00 cases
                                       // 9/10), but first EVERY component of the fortress gets
                                       // 0 here (loops 0x004a6041..5f / 0x004a61be..dc, gated
                                       // by def subType3e & 7 == 2); the consumer is not
                                       // reversed yet
    int32_t powerGridIdx1b0;           // 0x1b0: index into the grid manager's demand/supply
                                       // arrays (0x00472784/0x00472790/0x00472799)
    uint32_t behaviorTick[8];          // 0x1b4: per-slot tick callback VA (0 = slot idle)
    BehaviorWord *slotData;            // 0x1d4: data block of the slot being initialised/ticked
    uint8_t slotBlock[8][0x40];        // 0x1d8: slot data blocks (slotData points into these)
    int32_t curSlot;                   // 0x3d8: index of the slot slotData belongs to
    int32_t unk3dc;                    // 0x3dc: Alt+7 instakill cheat stores 1 in 3dc/3e0/3e4
    int32_t unk3e0;                    // 0x3e0
    int32_t unk3e4;                    // 0x3e4
    int32_t flag3e8;                   // 0x3e8: zeroed with 3dc/3e0/3e4 by
                                       //   CFortress_UpgradeFloatstone 0x00435d69 (I110 ch2,
                                       //   asm-checked); meaning not reversed yet
    int32_t unk3ec;                    // 0x3ec: cheat stores 0 (0x004e67b0..0x004e67cc, session 49)
    CFortress *fortress;               // 0x3f0: parent fortress
    CFortress *ownerFortress;          // 0x3f4: copied into spawned effects (+0x110)
    uint8_t pad_3f8;                   // last attacker player slot: SellOrStrip copies
                                       //   comp+0x3f9 -> 0x3f8 on the 30000 ms timeout
                                       //   (0x0042e112) and fort+0x12c -> 0x3f8
                                       //   (0x0042e18a); Shutdown stores b12c too
                                       //   (fortress.cpp:657, s549/s550 asm)
    uint8_t ownerPlayer;               // 0x3f9: copied into spawned effects (+0x10c)
    uint8_t pad_3fa[0x3fc - 0x3fa];
    uint32_t lastHitTime3fc;           // 0x3fc: ms stamp; SellOrStrip tests
                                       //   (lastHitTime3fc + 0x7530) < now unsigned
                                       //   (ADD/CMP/JNC 0x0042e102-112, s550);
                                       //   serialized to save record +0x1b (0x004c246f)
    uint8_t pad_400[0x410 - 0x400];
    CAttackTarget target;              // 0x410: this component's aim target; type stores 1/2/3
                                       // at 0x004414d3/0x00441639/0x00441a94, handlers
                                       // 0x004441f0..0x00444300 clear/nominate it
    CAttackTarget altTarget424;        // 0x424: SECOND aim target ("second CAttackTarget in
                                       // pad_424": savegame.cpp:2901/2980/3183 read/write it;
                                       // the destroy-notify handlers 0x00444dd0/0x00444eb0/
                                       // 0x00445090 downgrade it alongside target +0x410, s150)
    uint32_t stateFlags;               // 0x438: bit 0 = behaviour active; bit 0x02 gates the
                                       // range-ring hover test, bit 0x08 = cursor inside the
                                       // weapon ring (set/cleared by 0x004a4870)
    int32_t i43c;                      // 0x43c: != 0 forces secondary-bar colour 3 in
                                       // CUiComponentNode_UpdateState 0x004844b0 (I87 chunk 6,
                                       // tested with i150 at 00484865-71)
    uint8_t pad_440[0x444 - 0x440];
    int32_t unk444;                    // 0x444: Alt+7 instakill cheat stores 1 (0x004e67cc)
    uint32_t firstDamagedMs448;        // 0x448: first-damage timestamp; CFortressComponent_
                                       //   ApplyDamage 0x00442e30 fills it when 0 (MOV EAX,[ESI+
                                       //   0x448]; TEST; JNZ 00442ed8-e0, store 00442efe; value =
                                       //   g_ClockPauseCount_5bd960 ? [0x005bd964] :
                                       //   CALL [0x006007b0] - [0x005bd968], I115 s146)
    int32_t aimMatrixValid;            // 0x44c: matAim/matWorld below are up to date
    float matLocal[16];                // 0x450
    float matWorld[16];                // 0x490: matLocal * parent
    float matScreen[16];               // 0x4d0: matWorld * view-projection (0x5b7598)
    int32_t screenPos[3];              // 0x510: projected centre (x, y, z)
    int32_t screenPosValid;            // 0x51c
    uint32_t specialFlags;             // 0x520: bit 1 set/cleared by the consumer behaviour
    uint16_t stepCounter;              // 0x524
    uint8_t pad_526[0x528 - 0x526];
    float bonusPower528;               // 0x528: damage*0.9f stored by CFortressComponent_
                                       //   ApplyDamage 0x00442e30 when def+0x48 == 0x30
                                       //   (FSTP [ESI+0x528] at 00442f3b, I115 s146)
    float f52c;                        // 0x52c..0x538: float script properties 0xd9..0xdc
    float f530;                        // (CScriptVM_SetPropertyFloat 0x004b51b0 s.157;
    float f534;                        // consumers not reversed yet)
    float f538;
    SComponentTileList *tiles53c;      // 0x53c: occupied-hex tile list; the dtor 0x0043f730
                                       //   snapshots [tiles53c+4] as its loop bound at
                                       //   0x0043f857/859 BEFORE the stats block, clears the
                                       //   hexGrid/hexHeights/hexFlags cells from it, and frees
                                       //   it at 0x0044029e.. (all asm THIS session)
    SComponentTileList *tiles540;      // 0x540: influence-area tile list; when != 0 the dtor
                                       //   calls CFortressInfluenceGrid_RemoveUnitInfluence
                                       //   (ECX = fortress+0x1d80, 0x0043ff6c-73) then frees it
    CComponentConduits *conduits544;   // 0x544: power-grid conduits (0x004a6ac0/0x004a6acf,
                                       // 0x00472760); NULL-dereferenced without guard;
                                       // the dtor 0x0043f730 ALSO walks it as the adjacent-
                                       // component set (bounds [p+4], re-read per iteration,
                                       // NULL past the fresh count, 0043fdd9-05 / 0043ff2e-5a)
                                       // and frees list+object at 0x004400cd-0e9
    CPtrSet *powerGroup548;            // 0x548: the power GROUP (CPtrSet) this component
                                       //   belongs to; stored by CPowerGridManager_
                                       //   BuildConnectedGroups 0x004433c0 (004434e0 MOV
                                       //   [ESI+0x548],EDI) and FloodFillGroupDFS
                                       //   0x00443580 (asm THIS session, s148); read by
                                       //   no rebuilt code yet. Was pad_548 (the object
                                       //   FOUND AT +0x548 is described by the CompPtrVec
                                       //   comment in projectile.cpp:3009 - different slot).
    CComponentDef *def;                // 0x54c
    float curHealth550;                // 0x550: component health; CFortressComponent_ApplyDamage
                                       // 0x00442e30 returns FLD [ESI+0x550] (0x00442f9b), and
                                       // script properties 0x6e/0xcc of CScriptVM_SetProperty-
                                       // Float 0x004b51b0 compute the damage delta from it
                                       // (ApplyDamage site 0x004b56b8, session 157)
    float unk554;                      // 0x554: threshold partner of shotEnergy in the
                                       // fire-selected gate (0x004e5733, hotkey Space):
                                       // used when def+0x1b4 !(> 0.0); script properties 0x6f/0xcd
                                       // set the charge (0x558) to this * frac (session 157)
    float energy;                      // 0x558
    float primaryRate55c;              // 0x55c: max primary recharge rate; FLD [ECX+0x55c]
                                       // is the whole 0x00440710 bMaxRate answer, and
                                       // primaryRate55c - primaryAlloc560 is its
                                       // rateRemaining (00440774/0044077a, asm s142)
    float primaryAlloc560;             // 0x560: primary demand allocated for this tick;
                                       // summed into energy (+0x558) and cleared every tick
                                       // by CFortressComponent_UpdateTick 0x00440850
    float secondaryRate564;            // 0x564: same pair for the secondary channel
                                       // (0x004407b0: 004407b8/00440814/0044081a)
    float secondaryAlloc568;           // 0x568: summed FIRST into the projected charge
                                       // (FLD [ECX+0x568]; FADD [ECX+0x558] 004407d5/db)
    float powerGen56c;                 // 0x56c: base power this component generates:
                                       //   FLD [ESI+0x56c] in CPowerGridManager_
                                       //   DistributePowerAndEnergy 0x00443610 (004436d0,
                                       //   scaled by k_f..._53bed4 when component+0x520
                                       //   bit 1 is set; + bonusPower528 otherwise) and
                                       //   summed into PowerGridManager sumPowerGen0c[g]
                                       //   (00443773-8e); asm THIS session, s148
    float maxBatteryDrain570;          // 0x570: battery discharge cap: 00443720-49
                                       //   FLD energy(0x558); FCOMP [ESI+0x570]; TEST
                                       //   AH,0x41 -> take 0x570 ONLY when energy is
                                       //   ORDERED-greater than it, otherwise energy
                                       //   (NaN -> energy); summed into sumMaxBattery10[g]
                                       //   (00443793-004437a4); asm THIS session, s148
    uint8_t pad_574[0x578 - 0x574];
    float energySum578;                // 0x578: added to energy (+0x558) and clamped to
                                       // def+0xf0 as the secondary-bar current value in
                                       // CUiComponentNode_UpdateState 0x004844b0 (I87 ch6)
    float abilityDrain;                // 0x57c: energy drained per tick by the consumer behaviour
    uint8_t pad_580[0x58c - 0x580];
    float unk58c;                      // 0x58c: second fire gate (590 >= 58c) and the
                                       // subtrahend of the fire remainder (0x004e58b5..)
    float unk590;                      // 0x590: keeps the float remainder of (590 - 58c) after firing
    uint8_t pad_594[0x598 - 0x594];
    float shotEnergy;                  // 0x598
    float aimSlewRate59c;              // 0x59c: per-tick ceiling of the change of a turret
                                       // animation channel: Component_AimTurretAtTarget 0x00440f60
                                       // FCOMP [ESI+0x59c] at 004411c8 (|desired-chan| against it)
                                       // and FMUL [ESI+0x59c] at 00441207 (sign * rate) (I115 s143)
    float pad_5a0[2];                  // 0x5a0..0x5a7
    float arcTolerance5a8;             // 0x5a8: firing-arc tolerance; the six arc gates in
                                       //   CFortressComponent_UpdateWeaponTargetingAndFire
                                       //   0x00441290 compare the Component_AimTurretAtTarget
                                       //   return against it (FCOM/FCOMP + TEST AH,0x41,
                                       //   0x00441469/0x004415d4/0x004419d3/0x00441bfe/
                                       //   0x004425e8/0x004427b2, s145)
    float aimError5ac;                 // 0x5ac: last aim error in radians, or 0.0f in the
                                       //   rayGroundY != 0 manual branch (0x004415da stores
                                       //   the immediate there, s145)
    float pad_5b0;                     // 0x5b0..0x5b3
    float minRange5b4;                 // 0x5b4: weapon min range (FLD 0x004a48cf, * def rangeScale_e0)
    float maxRange5b8;                 // 0x5b8: weapon max range; 0x004443d0 returns it, times
                                       // 1.2 when the owning fortress flags2e0 bit 0x100000 is set
    float accuracy5bc;                 // 0x5bc: weapon accuracy percent 0..100: FLD at 0044466f/
                                       //   004447e7/0044497e, FMUL 0.01f -> ratio; clamp min 1.0f
                                       //   (or 0.2f with fortress flags2e0 bit 0x80000) and
                                       //   1.0f-ratio -> global 0x005acc00 (P101f s149, asm read)
    int32_t powerPriority5c0;          // 0x5c0: power-allocation PRIORITY: compared against
                                       //   10..0 by CPowerGridManager_DistributePowerAndEnergy
                                       //   0x00443610 (CMP [ECX+0x5c0],EBP at 00443ae1/
                                       //   00443b3f/00443bb2, asm THIS session s148); also
                                       //   int script property 0xd1 of 0x004b51b0 (s.157)
    float placementAngle;              // 0x5c4: base of the hover ring angle (+0x1bc/+0xdc, +0x20c)
    uint32_t placement5c8;             // 0x5c8: placement facing in the LOW byte + 3 upper
                                       // bytes; FortFile_InitFromFortress reads the byte
                                       // (MOV DL,[ECX+0x5c8] -> FortUnitRecord+0x90,
                                       // 0x0042aa96/0x0042aaa0, session 543);
                                       // CFortressComponent_Dtor 0x0043f730 copies the whole
                                       // DWORD to a repair-queue entry +0x08
                                       // (MOV ECX,[ESI+0x5c8] / MOV [...+0x538] 0x0043f99d/9a3,
                                       // asm THIS session)
    int32_t gridX;                     // 0x5cc
    int32_t gridZ;                     // 0x5d0
    int32_t i5d4;                      // 0x5d4: script property 0xd5 getter FILD [ESI+0x5d4]
                                       // (0x004b8b1b, session 158)
    float outputRate5d8;               // 0x5d8: per-component output rate; 0x00429680 adds it to
                                       //   the fortress aggregate for the category chosen by
                                       //   def->subType3e >> 3 (I105 s542, self-tested)
    uint8_t pad_5dc[0x5e0 - 0x5dc];
    int32_t absorbing5e0;              // 0x5e0: =1 when this localized-shield projector absorbed
                                       //   a hit (MOV [EAX+0x5e0],1 at 0x0049dce1/0x0049dd5f inside
                                       //   Fortress_AbsorbHitWithShieldProjectors 0x0049dbf0, I94 ch3)
    int32_t hitFlag5e4;                // 0x5e4: the raycast's CShieldComponent::hitFlag5e4 (0049c69a
                                       //   clears, 0049c6de sets for a hit entry); != 0 = hit by this
                                       //   shot: CMP [EAX+0x5e4],EDX at 0x0049dc7e/0x0049dcd9/
                                       //   0x0049dd57; net_sync.cpp 0x00406f70 also reads sub+0x5e4
    float shieldCapMult5e8;            // 0x5e8: capacity multiplier; FLD 0x0049dc86 + FMUL
                                       //   energy(0x558) 0x0049dc8c = summed capacity (80-bit)
    uint8_t pad_5ec[0x5f4 - 0x5ec];
    float barScale5f4;                 // 0x5f4: HP bar scale: level = 12 * curHealth550 *
                                       // this + 0.5 in CUiComponentNode_UpdateState
                                       // 0x004844b0 (I87 chunk 6)
    float barScale5f8;                 // 0x5f8: secondary-bar scale (12 * cur * this + 0.5)
    uint8_t pad_5fc[0x620 - 0x5fc];
    void *buf620;                      // 0x620: heap buffer, freed when != 0 by
                                       // CFortressComponent_Dtor 0x0043f730 (004400ec-fc,
                                       // asm THIS session)
    int32_t isAuthority;               // 0x624: this machine simulates the component; also
                                       //   the "live destroy" gate of CFortressComponent_Dtor
                                       //   0x0043f730 (net notify 0043f792, debris 0043faa5,
                                       //   surface effect 0043fcc7, destroy-hex 0043fe15,
                                       //   splash 00440132 - asm THIS session)
    uint32_t netId628;                 // 0x628: net id (CFortressComponent_BindRemoteNetworkId
                                       // 0x0041e390 stores it, 0x0041eba0 reads it); the dtor
                                       // 0x0043f730 removes the [0x00574644]->idHash node keyed
                                       // by it and queues the node on idPool.freeHead
                                       // (004402ea-00440381, asm THIS session);
                                       // 0x62c..0x69b unreversed
    uint8_t pad_62c[0x69c - 0x62c];
    struct CNetComponentParam *pNetParams; // 0x69c: 8 CNetComponentParam records (0x88 B,
                                       // stride 0x11) allocated by CFortressComponent_
                                       // AllocNetParamArray 0x0041f510 (Mem_Alloc 0x00523420)
                                       // when the sync manager [0x00574644] is live, else
                                       // NULL; read by 0x0041f580 / 0x0041f710 / 0x0041f8d0
};

// The player/AI fortress. List at g_FortressList (0x00574c80) walked through +0x000
// (e.g. 0x004adee0..f3). Merged from the behaviour view (milestone 102) and the projectile
// view (M067); the old second definition in projectile.h and its per-batch names
// (flags014/fort3f0-style) are replaced by these.
struct CFortress {
    CFortress *next;                   // 0x000: list 0x00574c80 (also 0x00467020 walks)
    CFortress **ppSelfSlot04;          // 0x04: back-link: previous node, or the head-slot address
                                       //   while head (unlink writes [this] directly, 0x0042d6a4-ab);
                                       //   ctor sets == ppFreeListHead0c (MOV [EBX+0x4],EDX 0x0042cb43,
                                       //   CFortress_Construct asm THIS session 548)
    CFortress **ppActiveListHead08;    // 0x08: ACTIVE-list head slot; ctor arg1 = &g_Fortress-
                                       //   ActiveList (MOV [EBX+0x8],EAX 0x0042cb2c); INSERT target
                                       //   of InitFromSpawn/LoadFromSaveStream (MOV EAX,[ESI+8];
                                       //   MOV ECX,[EAX]; MOV [ESI],ECX; MOV [EAX],ESI 0x0042d6bb-c2,
                                       //   back-link [ESI+4]=EAX 0x0042d6c6-cb, asm s549)
    CFortress **ppFreeListHead0c;      // 0x0c: FREE-list head slot; ctor arg2 = &g_FortressFreeList
                                       //   (0x0042cb2f/33 caller 0x004abb0a, explore.cpp:4873);
                                       //   CFortress_Shutdown pushes onto *([ESI+0xc]) 0x0042dad2-daee
    uint32_t flags10;                  // 0x010: bit 0x40000000 = mouse click action in progress:
                                       // OR'd on LDown for action types 0x12..0x16 (0x004a6389..93,
                                       // 0x004a5d00 cases 18-22), AND ~0x40000000 on EVERY left-up
                                       // (0x004a5d2c); each write followed by the original
                                       // CFortress_RefreshActiveStateFlags 0x00433550 (thiscall, RET 0)
    uint32_t flags;                    // 0x014: 0x800000 periodic-effect gate (0x00449..behaviour);
                                       // 0x200 = moving (0x004694a8); 0x4000 = camera-controllable
                                       // fortress (MOV EAX,[ECX+0x14]; TEST AH,0x40 at 0x004ae283/89)
    void *hud18;                       // 0x018: fortress HUD bracket object; dword [hud18+0x20]
                                       // bit 0x80 set when the CORE component is selected
                                       // (0x004a5f5d..7a, 0x004a5d00 case 9/10); other users not
                                       // reversed yet
    void *hud1c;                       // 0x01c: second HUD/bracket node (serialize stores its
                                       //   dword +0x14 as a WORD id, else -1: TEST 0x004bed8c,
                                       //   MOV EAX,[EAX+0x14] 0x004bed90; store 0x004bed98);
                                       //   CUiBuildListRootNode slot 0 stores itself into
                                       //   fort+0x1c (MOV [ECX+0x1c],EBP 00483adb) - same slot
    void *buildNode20;                 // 0x020: CUiBuildListRootNode with slot != 0 stores
                                       //   itself here (MOV [ECX+0x20],EBP 00483ad6); the
                                       //   dtor 0x00483db0 clears +0x1c/+0x20 by m_nListSlot
    int32_t fortIndex24;               // 0x024: passed as the "index %d" argument of the
                                       //   hex debug log (MOV EAX,[ESI+0x24] 0x0042db4f /
                                       //   0x0042dc30 in CFortress_AddOrFortifyHex, s550);
                                       //   other users not reversed
    int32_t entityId28;                // 0x028: entity id in save records; read via a holder's
                                       // +0x110 at 0x004c318e..9d, "none" = -1
    float matrix[16];                  // 0x02c: world matrix; attached projectiles point +0x50 here
    float xform6c[16];                 // 0x06c..0x0ac: 4x4 product written by Fortress_BuildWorld-
                                       //   Transform 0x00431660: Mat4_MulAffine(matrix+0x2c, the view
                                       //   matrix at 0x00558e08, out = this+0x6c) - the Ghidra C of
                                       //   0x00431660 shows Mat4_MulAffine(param_1 + 0x6c) (session
                                       //   555). Fortress_RenderRockMeshAndShadow 0x00431710 passes
                                       //   &xform6c to SetTransform(WORLD) and reads the translation
                                       //   column floats at +0x9c/+0xa4 for its fog LUT index
                                       //   (P095f_prep claim; asm-checked later THIS chunk).
    uint8_t byteAC;                    // 0x0ac: byte copied into the save record +0x10c
                                       //   (MOV DL,[EBP+0xac] 0x004bf1cc; 0x004bf1d2)
    uint8_t pad_0ad[0xb0 - 0xad];
    int32_t fieldB0;                   // 0x0b0: set -1 by CFortress_InitFromSpawn and
                                       //   CFortress_LoadFromSaveStream (MOV [ESI+0xb0],0xffffffff
                                       //   0x0042d807, asm s549); other users not reversed
    void *rockMaterial0b4;               // 0x0b4: rock-surface material asset; Fortress_RenderRockMeshAndShadow
                                       //   0x00431710 stores CMaterialAsset_FindByName 0x004d43c0's result
                                       //   (MOV [ESI+0xb4],EAX 0x0043195c) and SetLightState reads its +0x08
                                       //   handle unguarded (MOV EDX,[ESI+0xb4]; MOV EDX,[EDX+8] 0x0043199d-a8)
    uint32_t rockTexHandle0b8;           // 0x0b8: rock texture surface handle; stored from the
                                       //   asset->+8->+8 chain (MOV [ESI+0xb8],EAX 0x00431985) or 0
                                       //   (0x0043198d); pushed as SetRenderState(1,..) arg 0x004319c8
    CFortressComponent *coreComponent; // 0x0bc: core component; the delete-mode cursor test
                                       // compares the hex-grid cell against it (0x004a5ca7, I36)
    float baseRadius_c0;               // 0x0c0: build-boundary base radius float; boundaryRadius_c4
                                       //   points here (LEA EDI,[ESI+0xc0] 0x0042d700); Init/Load
                                       //   store 0x41f0f5c3 here (MOV dword [EDI],... 0x0042d74e,
                                       //   asm s549)
    float *boundaryRadius_c4;          // 0x0c4: pointer; its FIRST float is the build-boundary
                                       // base radius, ring radius = *[c4] + [0x005b6d70]
                                       // (00472eb9/ebf-eb and 00473004/300f-11 in the
                                       // CFortress_RenderBuildBoundaryAndHeadingArrow body;
                                       // the setter is not seen yet, I82 s407)
    uint32_t fieldC8;                  // 0x0c8: zeroed with baseRadius_c0 (MOV [EBP],0 0x0042d754,
                                       //   EBP = &+0xc8 from 0x0042d706; Init/Load, asm s549)
    uint32_t *pFieldCc;                // 0x0cc: points at fieldC8 (LEA EBP,[ESI+0xc8] + MOV
                                       //   [ESI+0xcc],EBP 0x0042d706/717, asm s549)
    void *managedEffectArray0d0;       // 0xd0: CDynArrayPtrOwner* (containers.h) over the 100-slot
                                       //   effect array; built by CFortress_Construct 0x0042cc29 and
                                       //   freed by CFortress_Destruct (asm THIS session 548);
                                       //   void* here, fortress.cpp casts on use
    CProjectileOrEffect *projList0d4;  // 0x0d4: fortress-local projectile/effect chain; walked
                                       // +0x1c8 save-id assign 0x004beaa4..004beabb (I42 s174);
                                       // &+0xd4 and &+0xe4 are Proj_Ctor 0x00466430's list-head
                                       // args (LEA ECX,[EBX+0xd4]/[EBX+0xe4] 0x0042ccbd/c4)
    uint8_t pad_0d8[0xe4 - 0xd8];      // d8..e0 chain dwords cleared with +0xd4 by ctor/dtor
    CProjectileOrEffect *proj0e4;      // 0x0e4: pending shield-dome / attached-effect chain head
                                       //   (Proj_Ctor 0x0042ccbd LEA ECX,[EBX+0xe4]; read 0x00431c76
                                       //   when flags2e0 bit 0x8 is set and proj1b0 == NULL,
                                       //   Fortress_UpdateComponentsAndPowerDistribution I109)
    uint8_t pad_0e8[0xf4 - 0xe8];      // e8..f0 chain dwords cleared with +0xd4
    float rayGroundX;                  // 0x0f4: cursor ray unprojected to the ground plane,
    float rayGroundY;                  // 0x0f8:   world coords (read 0x004a45d2/4634/468a,
    float rayGroundZ;                  // 0x0fc:   session 127; set by the camera unproject)
    float localRayX;                   // 0x100: rayGround in the viewed fortress' local frame
    float localRayY;                   // 0x104:   (rot by heading, minus posY 0x294)
    float localRayZ;                   // 0x108
    float pickLocalX;                  // 0x10c: final pick pos in the hovered fortress' local
    float pickLocalY;                  // 0x110:   frame (0x004a46b8..0x004a4807 session 127)
    float pickLocalZ;                  // 0x114
    int32_t axialHexCol;               // 0x118: axial hex of localRay (written by 0x004a6ea0,
    int32_t axialHexRow;               // 0x11c:   ECX = 0x100 slot, EDX = 0x118 slot)
    int32_t pickHexCol;                // 0x120: axial hex of pickLocal
    int32_t pickHexRow;                // 0x124
    CFortress *hoverFortress;          // 0x128: fortress under the cursor ray (self if none,
                                       //   0x004a4580/476d)
    int8_t b12c;                       // 0x12c: script property 0xba writes (int8)(trunc(val))
                                       // (CScriptVM_SetPropertyFloat 0x004b51b0, session 157)
    int8_t ownerId;                    // 0x12d: player id (0x00466.. spawn copies it to +0x10c)
    uint8_t pad_12e[0x130 - 0x12e];
    uint32_t field130;                 // 0x130: dword copied into the save record +0x0b
                                       //   (MOV ECX,[EBP+0x130] 0x004bedae; 0x004bedb4)
    int32_t pickResult134;             // 0x134: last pick result (0x004a4c00 return stored
                                       //   0x004a46aa/0x004a4709/0x004a4722/0x004a485c)
    int32_t rayHitValid138;            // 0x138: cursor-ray valid gate (TEST 0x004a45e9)
    // +0x13c..+0x16c: build-task block written by CFortress_SerializeToSaveRecord 0x004bed60
    // (asm session 175); the guard is i14c != 0 (TEST 0x004bee71, JZ 0x004beed6) and the
    // whole block is skipped when it is 0.
    uint8_t byte13c;                   // 0x13c: byte -> record +0x0f (0x004bee3e)
    uint8_t pad_13d[0x140 - 0x13d];
    uint32_t field140;                 // 0x140: -> record +0x10 (0x004bee47)
    uint32_t field144;                 // 0x144: -> record +0x14 (0x004bee50)
    int32_t field148;                  // 0x148: FILD/FSTP = (float) conversion -> record
                                       //   +0x18 float (0x004bee59-5f)
    int32_t buildActive14c;            // 0x14c: build-task pending flag; also byte-copied to
                                       //   record +0x1c (MOV DL 0x004bee62)
    uint8_t byte150;                   // 0x150: byte -> record +0x1d (0x004bee75)
    uint8_t pad_151[0x154 - 0x151];
    uint32_t field154;                 // 0x154: -> record +0x1e (0x004bee7e)
    uint32_t field158;                 // 0x158: -> record +0x22 (0x004bee87)
    uint8_t byte15c;                   // 0x15c: byte -> record +0x26 (0x004bee90)
    uint8_t pad_15d[0x160 - 0x15d];
    CComponentDef *buildDef160;        // 0x160: def during a build task; record +0x27 stores
                                       //   its index (p-0x00576988)/0x268 signed, -1 when
                                       //   NULL (SUB 0x004beea3, IMUL 0x3531dec1/SAR 7 0x004beeb1)
    uint8_t byte164;                   // 0x164: byte -> record +0x29 (0x004beecd, AFTER 168)
    uint8_t pad_165[0x168 - 0x165];
    uint8_t byte168;                   // 0x168: byte -> record +0x2a (0x004beec4)
    uint8_t pad_169[0x16c - 0x169];
    uint32_t field16c;                 // 0x16c/0x170: first two of nine dwords low-WORD'd
                                       //   into record +0x2b..+0x3c (loop 0x004beee4-f1;
                                       //   0x174 = i174, 0x178..0x18c = field178[0..5])
    uint32_t field170;
    int32_t i174;                      // 0x174: script property 0x97 stores int32 (0x004b51b0
                                       // session 157); consumer not reversed yet
    uint32_t field178[6];              // 0x178..0x190: remaining six low-WORD sources of the
                                       //   nine-word record block +0x2b (loop 0x004beee4)
    uint32_t field190;                 // 0x190: -> record +0x3d (0x004beef3)
    uint32_t field194;                 // 0x194: -> record +0x41 (0x004beefc)
    int32_t unk198;                    // 0x198: zeroed by CFortress_Construct 0x0042cdcc (THIS session)
    int32_t deathStage19c;             // 0x19c: fortress death stage (0..2), written as
                                       //   a DWORD by CFortress_StartDeathSequence 0x0043be70
                                       //   (MOV dword [ESI+0x19c],0) and read by the death
                                       //   updater 0x0043bf80 (s117 asm); save record +0x45
                                       //   copies only the BYTE (MOV DL 0x004bef05)
    int32_t deathTimer1a0;             // 0x1a0: death-sequence countdown (MOV dwords at
                                       //   0x0043bf36-4f); record +0x46 WORD load (0x004bef0e)
    int32_t deathRandSeed1a4;          // 0x1a4: Crt_Rand() stored at 0x0043bf56; -> record +0x48
    int32_t deathFloatstoneTier1a8;    // 0x1a8: (MOVSX def+0x48)-8 of the core at death time
                                       //   (0x0043bf68-6f); record +0x4c copies the BYTE
    CProjectileOrEffect *proj1ac;      // 0x1ac: projectile pointer; saveId1c8 (WORD, -1 when
                                       //   NULL) -> record +0x4d (0x004bedb7-004bedcc)
    CProjectileOrEffect *proj1b0;      // 0x1b0: same -> record +0x4f (0x004bedd0-004bede5)
    CProjectileOrEffect *guided[8];    // 0x1b4: guided projectiles in flight (0x00467020 add/remove);
                                       //   save writes WORD id per entry with NO cap at 8: loop
                                       //   bound re-read [EBP+0x1d4] every iteration and may
                                       //   overwrite record +0x61 (loop 0x004bedfe-004bee21)
    int32_t guidedCount;               // 0x1d4: also byte-copied to record +0x61 (0x004bee23-29)
    uint8_t radarVis1d8;                   // 0x1d8: radar/LOS visibility of the fortress itself;
                                           //   byte MOV [EAX+0x1d8],AL after CALL 0x00482cc0
                                           //   (0x0048251a/6ac/272e/8da/295c in 0x004824b0)
    uint8_t guidedRadarVis[0x1e4 - 0x1d9]; // 0x1d9..0x1e3: one visibility byte per guided[i]
                                           //   (MOV [EBP+ECX+0x1d9],AL 0x00482590/27aa/29d6)
    float closestRadarX1e4;                // 0x1e4: closest visible radar point X
    float closestRadarZ1e8;                // 0x1e8:   ... Z (0x004825e2/e8, 0x00482800/06,
                                           //   0x00482a2c/32); stack garbage if no point passed
    uint32_t field1ec;                 // 0x1ec: -> record +0x62 (0x004bee2c); 0x004824b0 also
                                       //   reuses it as the LAST-KNOWN radar X float (raw dword
                                       //   copy of posX 004826ee-f4 / 0x0048291c-22)
    uint32_t field1f0;                 // 0x1f0: -> record +0x66 (0x004bee35); last-known radar Z
                                       //   float (004826fa-2700 / 0x00482928-2e)
    int32_t i1f4;                      // 0x1f4: script property 0xaa stores int32 (0x004b51b0
                                       // session 157)
    int32_t field1f8;                  // 0x1f8: zeroed right before every 0x0042d870 fortress
                                       // shutdown walk (savegame.cpp 0x004c6800 hot reload;
                                       // Mission_Restart 0x004e4946) - value/meaning unknown
    float posX;                        // 0x1fc
    float posZ;                        // 0x200
    float prevPosX204;                 // 0x204: mirror written WITH posX by script property
                                       // 0x5d (0x004b51b0 store 0x004b54d1, session 157)
    float prevPosZ208;                 // 0x208: property 0x5f mirror (store 0x004b550e)
    float heading;                     // 0x20c: yaw radians (camera copies it at 0x004adf07)
    float prevHeading210;              // 0x210: property 0x5b mirror of heading (0x004b54cb)
    int32_t propulsionDirty214;        // 0x214: written by CFortress_InitFromSpawn (s549; value
                                       //   pinned in that body's check); RECOMPUTE gate: CFortress_
                                       //   ProcessControlInputs 0x00432d10 calls the propulsion calc
                                       //   0x00433000 when != 0 OR on sub-step 0, then clears it
                                       //   (CMP 0x00432d22 / MOV 0x00432d41, asm s103)
    float f218;                        // 0x218: spawn/sink scale factor: stepped by f21c and clamped
                                       //   to 0.0f/1.0f by CFortress_UpdateSpawnAndSinkScale 0x00433580
                                       //   (asm s104); the "scale != 1.0f" tests in fortress.cpp
                                       //   (0x0043160d/0x004315c0 arms) read it.
                                       //   Also script property 0xac float (0x004b51b0 s.157)
    float f21c;                        // 0x21c: spawn/sink scale STEP per tick (FLD/FSUB-FADD pair at
                                       //   0x00433589-0x004335f8, asm s104); also script property 0xad float
    float f220;                        // 0x220 (0x004693c0)
    float tiltPitch224;                // 0x224: impact tilt pitch. CFortress_ApplyImpactTiltImpulse
                                       // 0x0049d980 adds damp*gridOffsetDir and clamps |delta| to
                                       // pi*[0x0053cf08]; CFortress_DampImpactTilt 0x0049db60 damps
                                       // the delta toward tiltTargetPitch22c by *0.9 ([0x0053cf18])
                                       // each sim step (asm-checked session 492)
    float tiltRoll228;                 // 0x228: impact tilt roll (same pair of functions)
    float tiltTargetPitch22c;          // 0x22c: pitch target the delta is measured against
    float tiltTargetRoll230;           // 0x230: roll target
    uint32_t field234[2];              // 0x234/0x238: zeroed by CFortress_InitFromSpawn (s549)
    float velX23c;                     // 0x23c: script velocity X; property 0x60 stores
                                       // cos(heading - pi*0.5)*val (0x004b5553/562 s.157)
    float velZ240;                     // 0x240: property 0x60 second store cos(heading)*val
                                       // (0x004b5575/584)
    float f244;                        // 0x244 turn rate (0x004693c0); the angular velocity
                                       //   integrated by CFortress_IntegratePhysicsStep 0x00433660
                                       //   (damping gate 0x00433735, += angAccel24c at 0x004337bc,
                                       //   asm+replay s105)
    float linAccel248;                 // 0x248: linear-accel scratch of CFortress_IntegratePhysics-
                                       //   Step 0x00433660: seeded from passiveFwdAccel260
                                       //   (0x004337c2-0x004337c9), thrust/boost/reverse adds from
                                       //   scriptAccelCmd2b4 bits 0/2 + flags2e0 0x400000
                                       //   (0x00433998-0x004339dd), zeroed by the max-speed gates
                                       //   (0x00433a7e), FADD into the forward speed (0x00433ad2)
                                       //   (asm+symbolic replay THIS session; was pad)
    float angAccel24c;                 // 0x24c: angular-accel scratch of 0x00433660: seeded from
                                       //   extAngAccel258 (0x00433689-0x0043368f), scriptVelCmd2a8
                                       //   bit0 subtracts / bit1 adds angAccel254
                                       //   (0x00433695-0x004336c3), zeroed by the maxAngVel274
                                       //   gates (0x0043372f); feeds heading (0x0043378b) and
                                       //   f244 (0x004337a8) (asm THIS session; was pad)
    float f250;                        // 0x250 (0x004693c0): signed forward speed: sqrt of the
                                       //   new velocity (0x00433bbc/0x00433bdc), sign flipped when
                                       //   |heading - velAngle| > pi/2 (0x00433c55-0x00433c5d);
                                       //   zeroed by the 0x00433660 freeze path (0x00433f85)
    float angAccel254;                 // 0x254: angular acceleration base: FLD [ESI+0x254]
                                       // FMUL [+0x1b54] at 0x004bce36-3c (steering turn
                                       // command, session 168); consumer of the script
                                       // speed/accel properties (not reversed yet)
    float extAngAccel258;              // 0x258: external angular acceleration added every
                                       // sim step of CFortress_PredictAngularVelocityError
                                       // (0x004bcf30 block; session 168)
    float accelRate25c;                // 0x25c: FMUL of the script speed threshold in
                                       //   opcode 0x81 (0x004b369a, session 151)
    float passiveFwdAccel260;          // 0x260: passive forward accel; FSTP [ESI+0x260] of the
                                       //   propulsion calc 0x00433000 (asm/self-tested s103)
    float decelRate264;                // 0x264: same, decelerating branch (0x004b36d1)
    float brakeDecel268;               // 0x268: brake deceleration; FSTP [ESI+0x268] 0x00433000
                                       //   (asm s103); zeroed by CFortress_InitFromSpawn (s549)
    float boostMult26c;                // 0x26c: boost-thrust multiplier; FSTP [ESI+0x26c]
                                       //   0x00433000 (asm s103)
    float angDamp270;                  // 0x270: angular velocity damping factor per sim
                                       // step of CFortress_PredictAngularVelocityError
                                       // (0x004bcf30 block; session 168)
    float maxAngVel274;                // 0x274: max |turn rate| clamp: FCOM [ESI+0x274]
                                       // at 0x004bce74 (session 168)
    float maxFwdSpeed278;              // 0x278 max forward speed, 0x27c max boost speed,
    float maxBoostSpeed27c;            //   0x280/0x284 linear drag forward/side: all four FSTP'd
    float dragFwd280;                  //   by the propulsion calc 0x00433000 (asm s103; 0x278 is
    float dragSide284;                 //   also FCOM'd by the steering clamp 0x004bce74, s168);
                                       //   all four zeroed by CFortress_InitFromSpawn (s549)
    uint8_t pad_288[0x294 - 0x288];
    float posY;                        // 0x294
    float maxStructureHeight298;       // 0x298: zeroed by CFortress_InitFromSpawn (s549);
                                       //   float max over influence-entry fValues and
                                       //   existing-hex heights (CFortress_UpdateMaxStructureHeight
                                       //   0x00435c00, I110 ch2 - the differential shows the
                                       //   original keeps the FLOAT bit pattern here, not a dword)
    float f29c;                        // 0x29c: 10000.0f there (CFortress_InitFromSpawn, s549)
    int32_t team;                      // 0x2a0
    int32_t buildActive2a4;            // 0x2a4: ToggleBuildMode 0x004b00e4 writes 1 on entering
                                       // build mode, 0x004b0116 writes 0 on leaving (I38 chunk 3)
    int32_t scriptVelCmd2a8;           // 0x2a8: copied from scriptVelCmd1b70 when a fortress
                                       // script VM leaves ExecuteSlice (0x004b3a63/69, session
                                       // 151) - only when bGlobalVM == 0 and pOwnerFortress != 0
    uint32_t turnThrustBits2ac;        // 0x2ac turn / 0x2b0 passive-turn THRUST (FLOAT bits: FMUL
    uint32_t passiveTurnThrustBits2b0; //   [ECX+0x2ac], FLD [ECX+0x2b0] in 0x00433000 asm s103).
                                       //   Kept uint32: the save serializer copies these dwords
                                       //   1:1 (savegame.cpp i2ac/i2b0). Save block +0x110..+0x13b
                                       //   starts here: the 0x2ac..0x2e3 bytes map 1:1 onto
                                       //   record +0x110; byte stores at 2b4/2b8/2cc/2d0 are
                                       //   single-byte reads (MOV AL/CL/DL 0x004bf214-0x004bf26e)
    int32_t scriptAccelCmd2b4;         // 0x2b4: copied from scriptAccelCmdSel1b6c at the same
                                       // exit (0x004b3a75/7b); consumer not reversed yet;
                                       // byte-copied to the save record +0x118 (0x004bf214)
    uint8_t byte2b8;                   // 0x2b8: byte -> record +0x119 (0x004bf220)
    uint8_t pad_2b9[0x2bc - 0x2b9];
    uint32_t fwdThrustBits2bc;         // 0x2bc forward, 0x2c0 brake, 0x2c4 boost, 0x2c8 passive
    uint32_t brakeThrustBits2c0;       //   forward THRUST (FLOAT bits): FMUL/FLD/FSTP and the
    uint32_t boostThrustBits2c4;       //   FCOMP gate at 0x00433000 (asm s103); kept uint32 for
    uint32_t passiveFwdThrustBits2c8;  //   the 1:1 save copy. Save block -> record +0x11a..+0x129
    uint8_t byte2cc;                   // 0x2cc: byte -> record +0x12a (0x004bf25c)
    uint8_t pad_2cd[0x2d0 - 0x2cd];
    uint8_t byte2d0;                   // 0x2d0: byte -> record +0x12b (0x004bf268)
    uint8_t pad_2d1[0x2d4 - 0x2d1];
    uint32_t field2d4;                 // 0x2d4/0x2d8/0x2dc -> record +0x12c..+0x13b
    uint32_t field2d8;
    uint32_t field2dc;
    uint32_t flags2e0;                 // 0x2e0: 0x100000 long-range ammo, 0x80000 decoy-proof;
                                       // 0x800 set/cleared by script property 0x85; the SET
                                       // edge plays cue 0x9a and stamps timer310/314
                                       // (0x004b59c3..004b5ac7, session 157)
    uint32_t field2e4;                 // 0x2e4: zeroed by Init 0x0042d.../Load 0x0042d7c0 (s549);
                                       //   NOT serialized (gap 0x004bf298 -> 004bf2a4)
    uint32_t field2e8;                 // 0x2e8: -> record +0x13c (0x004bf2a4)
    uint8_t teamColor2ec;              // 0x2ec: ctor stores 6 (MOV byte [EBX+0x2ec],0x6 0x0042cdd2, THIS session)
    char name2ed[0x21];                // 0x2ed: 0x21 bytes -> record +0x140 (byte loop
                                       //   0x004bf2b2-0x004bf2c4)
    uint8_t pad_30e[0x310 - 0x30e];
    int32_t timer310;                  // 0x310: script timer ms; property 0x85 stores
                                       // paused-clock/timeGetTime, 0x86 stores
                                       // (now - val + 10000) (0x004b5a67/0x004b5b0a s.157)
    int32_t timer314;                  // 0x314: second timer, only property 0x85 (0x004b5a7c)
    uint32_t field318;                 // 0x318: -> record +0x2e2 (written AFTER 0x310/0x314
                                       //   which go to record +0x161/+0x165: 0x004bf2c6-0x004bf2ea)
    uint32_t field31c[32];             // 0x31c..0x39b: 0x20 dwords -> record +0x169 (loop
                                       //   0x004befab); zeroed by CFortress_InitFromSpawn (s549)
    uint32_t field39c[32];             // 0x39c..0x41b: second 0x20-dword block -> record +0x1e9
    uint32_t field41c[4];              // 0x41c..0x428 -> record +0x269..+0x278 contiguous
                                       //   (0x004befbf-0x004befef); f42c/f430 next -> +0x279/+0x27d
    float f42c;                        // 0x42c (0x004693c0)
    float f430;                        // 0x430 (0x004693c0)
    float histPos434[16];              // 0x434..+0x473: 16 dwords -> record +0x281 (loop
                                       //   0x004bf027-0x004bf04a). Read as 8 (x,z) pairs with
                                       //   8-byte stride at 0x0049c245/0x0049c24c
                                       //   (MOV [EBP+ECX*8+0x434]/+0x438): fortress position
                                       //   history for the weapon-ray hex grid (I93 s488).
    float histYaw474[8];               // 0x474..+0x493: 8 more dwords -> record +0x2c1
                                       //   (same loop, [ESI]). FLD [EBP+ECX*4+0x474] at
                                       //   0x0049c23e: yaw history, same 8-slot ring.
    int32_t histRingIdx494;            // 0x494: position/yaw-history ring index. DWORD slot:
                                       //   index reads 0x00432b21/b41/b54, INC + wrap-at-8 writes
                                       //   0x00432b54-00432b68 (CFortress_UpdateTick, asm s103);
                                       //   MOV ECX,[EBP+0x494] 0x0049c231. The save writer reads
                                       //   it as a BYTE -> record +0x2e1 (0x004bf04c).
    uint8_t byte498;                   // 0x498: byte -> record +0x2e6 (0x004bf2f0)
    uint8_t pad_499[0x49c - 0x499];
    float powerOut49c;                 // 0x049c..+0x4d8: first 16 of the 30 dwords that
    float mpRecharge4a0;               //   MOVSD 0x004bf307 copies to record +0x2e7
    float mpOut4a4;                    //   (sum4dc..sum500 below carry the rest to 0x514).
    float thrust4a8;                   //   Names from CFortress_RecalculateAggregateStats
    float turnThrust4ac;               //   0x00429680 (I105 s542, self-tested): per-category
    float stat4b0;                     //   sums of component outputRate5d8 chosen by
    float weaponOut4b4;                //   def subType3e>>3, ratios, effective accel.
    float weaponAvg4b8;
    float mpRatio4bc;
    float powerRatio4c0;
    float mpRechargeRatio4c4;
    float stat4c8;
    float effAccel4cc;
    float effTurnAccel4d0;
    float capFloatstone4d4;
    float capPower4d8;                 //   (0x4dc sum4dc = the manpower-cap denominator)
    float sum4dc;                      // 0x4dc: script property 0x6f getter guard: FLD
                                       // [EDI+0x4dc]; FCOMP [0x0053d104] -> 0 when zero,
                                       // else [EDI+0x500]/[EDI+0x4dc] (0x004b7cdc-f9, s.158)
    float totalOre4e0;                 // 0x04e0..0x4f4: 0x00429680 sums def cost10/cost14/
    float totalEnergy4e4;              //   cost18 over owned components; +0x4ec..0x4f4 are the
    float totalCrystal4e8;             //   extra bonuses read by CFortress_UpdateMassAndSpeed-
    float extraOre4ec;                 //   Multipliers 0x00429b00 (I105 s542, self-tested)
    float extraEnergy4f0;
    float extraCrystal4f4;
    float sum4f8;                      // 0x4f8: script property 0x6e getter guard: 0 when
                                       // zero, else [EDI+0x4fc]/[EDI+0x4f8] (0x004b7caf-cc)
    float sum4fc;                      // 0x4fc: 0x6e numerator (FLD [EDI+0x4fc])
    float sum500;                      // 0x500: 0x6f numerator (FLD [EDI+0x500])
    float weightScore504;              // 0x0504..0x513: 0x00429b00 writes the resource-weight
    int32_t ownedCount508;             //   score; 0x00429680 counts ownerFortress==this comps
    float minWeaponStat50c;            //   (ownedCount508) and tracks min comp minRange5b4 /
    float maxWeaponPower510;           //   max weapon power score (I105 s542, self-tested)
    int32_t i514;                      // 0x514: script property 0x87 stores int32 (0x004b51b0
                                       // session 157)
    uint8_t byte518;                   // 0x518: byte -> record +0x360 (0x004bf315)
    uint8_t pad_519[0x51c - 0x519];
    uint32_t field51c;                 // 0x51c: ORIGINAL COPY-PASTE BUG (digest 1.3): the
                                       //   WORD at this address is read TWICE and stored to
                                       //   record +0x361 AND +0x363; fort +0x520 is NEVER
                                       //   serialized (0x004bf321-0x004bf336)
    int32_t dmgFortCount520;           // 0x520: not serialized by 0x004bed60; paired with
                                       //   field51c by CFortress_TickAutoRebuildAndTileRepair
                                       //   0x00429f70 / CFortress_ClearRepairBlueprints
                                       //   0x0042a2f0 (I105 s542)
    uint8_t byte524;                   // 0x524: byte -> record +0x365 (0x004bf33d)
    uint8_t pad_525[0x528 - 0x525];
    int32_t queueCount528;             // 0x528: build-queue entry count; script property
                                       // 0x64 getter loops queue530 in steps of 0x58 and
                                       // calls 0x00429f10 per entry (0x004b7bcc-0x004b7c0d,
                                       // session 158)
    uint32_t lastTileDamage52c;        // 0x52c: one dword between count and entries; timestamp
                                       //   gate (+12000 ms) in CFortress_TickAutoRebuildAnd-
                                       //   TileRepair 0x00429f70 (I105 s542)
    uint8_t queue530[0x1b30 - 0x530];  // 0x530: build-queue entries, 0x58 bytes each; the
                                       // dword at entry+0x00 is the component type index
                                       // (PUSH [EBP+EDI+0x530] 0x004b7be6-ed, session 158)
    int32_t selectedCount1b30;         // 0x1b30: components with (selectionFlags & 3) != 0
                                       // on the ACTIVE fortress, recounted every frame at
                                       // 0x004a691a (zero) / 0x004a6951..58 (increment)
    void *regBlock1b34;                // 0x1b34: script-VM register block (stored 0x0042cde1,
                                       // 0x0042d063, 0x0042d741; read/cleared 0x0042d983/9a0)
    float scriptF1b38;                 // 0x1b38..0x1b58: float script properties 0x40..0x48
    float scriptF1b3c;                 // (CScriptVM_SetPropertyFloat 0x004b51b0, session 157;
    float scriptF1b40;                 // reply M054 leaves them unnamed). CONSUMERS
                                       // FOUND (session 167): 0x004bc2d0 obstacle-avoidance
                                       // saves, zeroes and restores 1b38/1b3c/1b44 and
                                       // writes 1b40 = 50.0f around CALL 0x004bd320
                                       // (0x004bcd70-dd7,004bcda6)
    float scriptF1b44;                 // CONSUMER FOUND (session 166): the heading offset
                                       // added to Atan2 in the AI maneuver fns
                                       // (FADD [ESI+0x1b44] 0x004bbf4c / 0x004bc17f)
    float scriptF1b48;                 // turn-error tolerance of both AI maneuver fns
                                       // (FCOMP [ESI+0x1b48] 0x004bbf79 / 0x004bc283)
    float scriptF1b4c;
    float scriptF1b50;
    float scriptF1b54;
    float scriptF1b58;
    float scriptTurnLimit1b5c;         // 0x1b5c: turn-error tolerance in script opcode 0x81:
                                       // FCOMP [EDI+0x1b5c] after |AngleDelta(heading,1b84)|
                                       // (0x004b363b, session 151)
    int32_t scriptDirty1b60;           // 0x1b60: zeroed by the script VM when a named
                                       // fortress/world/projectile register is written
                                       // (SetFortressRegister reg 2 at 0x004b3ebd and reg
                                       // 0x18 at 0x004b3f9b; session 150 asm). ALSO the
                                       // chosen waypoint POINTER of the AI obstacle fn:
                                       // cleared 0x004bc34c, stored 0x004bcd56, tested
                                       // 0x004bcd60 (session 167)
    int32_t scriptDirty1b64;           // 0x1b64: same sites (0x004b3ec9, 0x004b3fa7). ALSO
                                       // the waypoint recalc timer of 0x004bc2d0: DEC
                                       // 0x004bc2f7, reset to 0x3c/[+0x1b68] or 8 at
                                       // 0x004bc303-1d, zeroed after a successful steer
                                       // 0x004bcdd1 (session 167)
    int32_t scriptAccelTime1b68;       // 0x1b68: script opcode 0x5d wake delay (0x004b2d43) and
                                       // the FILD factor of the accel/decel threshold in 0x81
                                       // (0x004b3694 for +0x25c, 0x004b36cb for +0x264);
                                       // also the IDIV divisor of the waypoint recalc
                                       // timer (0x004bc313, session 167)
    int32_t scriptAccelCmdSel1b6c;     // 0x1b6c: 0 none (0x004b3641/60), 1 accelerate
                                       // (0x004b36b5), 2 decelerate (0x004b36ec) in opcode 0x81
    int32_t scriptVelCmd1b70;          // 0x1b70: copied to +0x2a8 at the VM slice exit
                                       // (0x004b3a63); written outside the VM (not reversed)
    int32_t scriptManeuverGate1b74;    // 0x1b74: opcode 0x81 leaves without touching +0x1b6c
                                       // when this is 0 (0x004b3620 / 0x004b3654)
    int32_t scriptManeuverMode1b78;    // 0x1b78: != 0 selects the steering-recompute path in
                                       // opcode 0x81 (CALL 0x004bce30 at 0x004b3608)
    int32_t scriptManeuverResult1b7c;  // 0x1b7c: return value of the AI maneuver calls
                                       //   (0/1 from 0x004bbe80/0x004bc0f0). NUMERIC
                                       //   READ IS SIGNED: script property 0x4b does
                                       //   FILD dword [EDI+0x1b7c] (0x004b7a3c, session
                                       //   453 differential FAIL); setter property 0x4b
                                       //   stores the __ftol int (0x004b5315 region).
                                       // (opcodes 0x7d-0x80, 0x004b354b / 0x004b35d9)
    float scriptTargetVel1b80;         // 0x1b80: desired speed in opcode 0x81 (0x004b3666/72)
    float scriptTargetHeading1b84;     // 0x1b84: 2nd AngleDelta arg (0x004b360d) in opcode 0x81
    float scriptF1b88;                 // 0x1b88..0x1ba4: float script properties 0x61..0x68
    float scriptF1b8c;                 // (0x004b51b0, session 157)
    float scriptF1b90;
    float scriptF1b94;
    float scriptF1b98;
    float scriptF1b9c;
    float scriptF1ba0;
    float scriptF1ba4;
    int32_t scriptI1ba8;               // 0x1ba8..0x1bb0: int script properties 0x69..0x6b
    int32_t scriptI1bac;               //   (FILD [EDI+0x1ba8]/[+0x1bac]/[+0x1bb0] getters
    int32_t scriptI1bb0;               //   0x004b7c5f/6f/7f, session 158)
    float scriptF1bb4;                 // 0x1bb4/0x1bb8: float properties 0x6c/0x6d
    float scriptF1bb8;
    int32_t i1bbc;                     // 0x1bbc: int property 0x71
    float f1bc0;                       // 0x1bc0: float property 0x72
    int32_t aiTargetType1bc4;          // 0x1bc4: int property 0x73 (reply "m_nAITargetQueryType")
    int32_t i1bc8;                     // 0x1bc8: int property 0x74
    int32_t avoidTerrain1bcc;          // 0x1bcc: int property 0x81; AI obstacle avoidance TERRAIN
                                       //   toggle (PUSH [ESI+0x1bcc] 0x00432f78 -> CFortress_UpdateObstacleAvoidanceSteering,
                                       //   and CMP gate 0x00432f62, asm s103)
    int32_t avoidFortresses1bd0;       // 0x1bd0: property 0x82; fortress-avoidance toggle
                                       //   (CMP 0x00432f58 + PUSH 0x00432f7f, asm s103)
    int32_t avoidHazards1bd4;          // 0x1bd4: property 0x83; hazard-avoidance toggle
                                       //   (PUSH [ESI+0x1bd4] 0x00432f72, asm s103)
    int32_t avoidanceActive1bd8;       // 0x1bd8: obstacle avoidance currently ACTIVE; cleared
                                       //   whenever the 0x00437c30 call is skipped (MOV
                                       //   [ESI+0x1bd8],0 at 0x00432f36 / 0x00432f6a, asm s103);
    uint32_t field1bdc[2];             // 0x1bdc/0x1be0: zeroed by CFortress_InitFromSpawn
    int32_t i1be4;                     // 0x1be4: int property 0x84; the same value is stored
                                       // to every component +0x180 there (0x004b5877.., s.157)
    float scriptAiPoint1be8[3];        // 0x1be8: point operand of opcode 0x80
                                       // (LEA EDX,[ECX+0x1be8] 0x004b35c1); float properties
                                       // 0x54/0x55/0x56 write [0]/[1]/[2] and clear
                                       // scriptDirty1b60/1b64 (0x004b541d.., session 157)
    uint32_t scriptAiHeading1bf4;      // 0x1bf4: heading operand of opcode 0x80 (0x004b35ba);
                                       // float property 0x57 stores the BITS here (0x004b5453)
    float f1bf8;                       // 0x1bf8: float property 0x52 (0x004b51b0 s.157)
    float f1bfc;                       // 0x1bfc: float property 0x53
    int32_t field1c00;                 // 0x1c00: written by SetWorldObjectRegister reg 0x17
                                       // (0x004b4176, session 150); consumer unknown yet
    uint32_t scriptRevealMask1c04;     // 0x1c04: per-object-bit mask written by script
                                       // opcodes 0x79 (OR bit, 0x004b347a-82), 0x7a (= -1,
                                       // 0x004b34a0), 0x7b (AND NOT, 0x004b34ed-f1) and
                                       // 0x7c (= 0, 0x004b350f); the bit index comes from
                                       // the placed object's +0x178 (0x004b346d)
    int32_t weaponCount1c08;           // 0x1c08: total weapons among components3d90,
                                       //   recounted every frame with power status at
                                       //   0x004a4e63..b8 (Explore_UpdatePlayerInputAndCursor)
    int32_t poweredWeaponCount1c0c;    // 0x1c0c: subset of weaponCount1c08 with powered198 != 0
    float attract;                     // 0x1c10: mine attraction strength (0x004679fa)
    int32_t field1c14;                 // 0x1c14: per-fortress state flag cleared for every
                                       // fortress by camera reset (0x004adee9)
    float radius;                      // 0x1c18 (0x00469.. nearest-fortress search; 0x00494b80
                                       //   maxRadius = g_fWorldColParam_5899f8*radius+radius)
    float f1c1c;                       // 0x1c1c: radius-derived float; Load stores 0x43a07ae2
                                       //   (MOV [ESI+0x1c1c],... 0x0042d775), Init derives it from
                                       //   (radius-k)*k2 (s549)
    float f1c20;                       // 0x1c20: Load stores 0x42207ae2 (0x0042d76b); Init
                                       //   computes it (clamped radius; see CFortress_InitFromSpawn
                                       //   in fortress.cpp, constants pinned there, s549)
    float boundingRadiusSq_1c24;       // 0x1c24: hull-PAIR bounding gate - Fortress_TestHull-
                                       //   PairCollision 0x0049a1a0 compares the 80-bit
                                       //   dist(dx^2+dz^2) against this float for EACH
                                       //   fortress (FCOM [ESI+0x1c24] 0049a1db, FCOMP
                                       //   [EDI+0x1c24] 0049a1e8); reject only when dist2 >=
                                       //   BOTH ordered. Reply's "m_boundingRadiusSq" reading;
                                       //   the reply's m_mass(1c18)/m_restitution(1c28) names
                                       //   NOT adopted (1c18 is used as a RADIUS by 0x00494b80
                                       //   maxRadius, 1c28 is component.h's record field1c28).
    uint32_t field1c28;                // 0x1c28/0x1c2c/0x1c30/0x1c34 -> record
                                       //   +0x1643..+0x1652 (0x004bf4c6-0x004bf4f0)
    uint32_t field1c2c;
    uint32_t normMassBits1c30;         // 0x1c30: normalised mass (FLOAT bits): FMUL/FLD
                                       //   [ECX+0x1c30] of the propulsion calc 0x00433000 (s103);
                                       //   uint32 view - the save serializer copies it 1:1
    int32_t controlsLocked1c34;        // 0x1c34: CFortress_ProcessControlInputs gate: zeroes both
                                       //   control-bit dwords and RETURNS when != 0 (0x00432d47,
                                       //   asm s103)
    CFortress *primaryFortress;        // 0x1c38: fortress the compass behaviour points at;
                                       //   ALSO target-list-1 entry 0: serialize walks 8
                                       //   pointers from +0x1c38 (LEA-20 loop 0x004bf517,
                                       //   entry id byte -> record +0x1653)
    uint8_t pad_1c3c[0x1c58 - 0x1c3c]; // +0x1c3c..+0x1c57: target-list-1 entries 1..7
    uint32_t auTargetFortData1_1c58[8];// 0x1c58 dwords -> record +0x165b (LEA 0x004bf511)
    void *apTargetFortList2_1c78[8];   // 0x1c78: ids (target->entityId28 BYTE, else -1)
                                       //   -> record +0x167b; entry test 0x004bf55d
    uint32_t auTargetFortData2_1c98[8];// 0x1c98 dwords -> record +0x1683 (LEA 0x004bf557)
    void *apTargetObjList1_1cb8[8];    // 0x1cb8: CEditorPlacedObject*; -> saveId164 WORD
                                       //   read 0x004bf5ae, else -1 -> record +0x16a3
    uint32_t auTargetObjData1_1cd8[8]; // 0x1cd8 dwords -> record +0x16b3 (LEA 0x004bf59b)
    void *apTargetObjList2_1cf8[8];    // 0x1cf8: same -> record +0x16d3 (loop 0x004bf5f1)
    uint32_t auTargetObjData2_1d18[8]; // 0x1d18 dwords -> record +0x16e3 (LEA 0x004bf5e5)
    int32_t targetFortCount1d38;       // 0x1d38/0x1d3c/0x1d40/0x1d44: byte stores to record
                                       //   +0x1703..+0x1706 AND MOVSX'd loop bounds
                                       //   (0x004bf4f6, 0x004bf53c, 0x004bf582, 0x004bf5cc)
    int32_t targetFortCount1d3c;
    int32_t targetObjCount1d40;
    int32_t targetObjCount1d44;
    uint32_t field1d48;                // 0x1d48: byte -> record +0x1707 (0x004bf616)
    uint32_t field1d4c;                // 0x1d4c/0x1d50 -> record +0x1708/+0x170c; the asm
                                       //   stores +0x170c (1d50) FIRST (0x004bf627)
    uint32_t field1d50;
    uint32_t field1d54;                // 0x1d54/0x1d58 -> record +0x1710/+0x1714; 1d58
                                       //   stored first (0x004bf63f before 0x004bf64b)
    uint32_t field1d58;
    uint32_t sensorScanMs1d5c;         // 0x1d5c: SENSOR-SCAN interval ms (Init stores 0x200,
                                       //   s549; DIV/IMUL reschedule math in CFortress_UpdateTick
                                       //   0x00432ae8-00432b0d, asm s103). The 0x1d60/0x1d64
    uint32_t nextSensorScanMs1d60;     //   dwords below: 0x1d60 = next scan TIME, compared against
                                       //   g_GameMs + PROJ_TICK_MS[g_TickInFrame] at 0x00432ae0-e8
                                       //   (asm s103). All three -> record +0x1718/+0x171c/+0x1720;
                                       //   CFortress_WriteSaveChunks pre-zeroes them at
                                       //   0x004bec92-9e before this serialize
    uint32_t field1d64;
    float f1d68;                       // 0x1d68: Alt+8 cheat adds 5000.0 to 1d68/1d6c/1d70
    float f1d6c;                       // 0x1d6c   (0x004e681a..0x004e6861, session 49 asm)
    float floatstone;                  // 0x1d70
    float techLevel_1d74;              // 0x1d74: FLD maxTech arg at 0x004afd30 (unit category
                                       // cycling, 0x004afd10 this session)
    int8_t race_1d78;                  // 0x1d78: loaded at 0x004afd43, MOVSX'd at 0x004afd85 into
                                       // index [0x0054632c + race] race-tech mask (0x004afd90 TEST)
    uint8_t byte1d79;                  // 0x1d79: byte -> record +0x1735 (0x004bf6b7)
    uint8_t pad_1d7a[0x1d7c - 0x1d7a];
    uint32_t flags1d7c;                // 0x1d7c: cheat super-flags; 0x08 = 100000-damage shots;
                                       //   dword -> record +0x1736 (0x004bf6c3)
    CDynArray *influenceGridArray1d80; // 0x1d80: CDynArray_Create(4,8,8,0) (PUSH 0/8 at 0x0042cb39/41 +
                                       //   ECX=4,EDX=8, CALL 0x0040f900 0x0042cb92; store 0x0042cb97,
                                       //   asm THIS session); 8 sub-arrays of 4-byte influence cells
    int32_t ownsInfluenceElements1d84; // 0x1d84: 1 from the ctor (MOV [EBX+0x1d84],1 0x0042cbaa);
                                       //   dtor frees every sub-array when nonzero (0x0042ceb6..)
    void *localizedShields1d88[32][32]; // 0x1d88: [i][j] per-hex shield-projector slot objects;
                                       //   MOV ECX,[EBP+ECX*4+0x1d88] 0x0049c658. A non-NULL
                                       //   slot derefs once: [[slot]] = list {entries@0,
                                       //   count@+4} (0x0049c667-0x0049c678); entries are
                                       //   {component@0, float minCoverageHeight@+4} stride 8
                                       //   (0x0049c68a/0x0049c698/0x0049c6e9) (I93 s488).
    int32_t hexGrid[32][32];           // 0x2d88: [i][j], 0 = empty hex (0x00468dc8); ends 0x3d88.
                                       //   Compared with the ignored component pointer at
                                       //   0x0049c7de (cell == component the shot ignores -> no
                                       //   terrain hit).
                                       // With hexFlags4784 bit 0x10000 set the cell holds a
                                       // component pointer (0x004a4cf5, pick 0x004a4c00)
    uint8_t pad_3d88[0x3d8c - 0x3d88];
    int32_t componentCount;            // 0x3d8c: component/weapon array count (0x0042d8e1,
                                       // 0x00408f3a..46, ~60 sites)
    CFortressComponent **components3d90; // 0x3d90: `componentCount` entries (0x0042d8ef,
                                       // 0x00408f4e; SetComponentRegister reg 0x17 loops it -
                                       // docs/rebuild_replies_digest.md line 87)
    PowerGridManager *powerGridMgr3d94; // 0x3d94: power grid (NULL-checked at 0x00472780);
                                       // per-node demand/supply float arrays at its +0x0c/
                                       // +0x14, indexed by CFortressComponent+0x1b0
    int32_t hullVertsCount;            // 0x3d98: boundary polygon vertex count; loop bound at
                                       //   0x0049a4e0/0049a51f (CFortress_TransformBoundary-
                                       //   ToWorld asm THIS session); guard TEST EAX,EAX / JLE
    float *pHullLocalVerts;            // 0x3d9c: hullVertsCount pairs (x,z) stride 8, local space
                                       //   (FLD [EAX+EDX*8]/[+4] 0049a427/42d)
    float *pHullWorldVerts;            // 0x3da0: same count in WORLD space (FSTP [ECX+EDX*8]/
                                       //   [ECX+4] 0049a43f/49e), rebuilt each time the fortress
                                       //   moves (flag +0x4680)
    void *rockMeshVerts3da4;           // 0x3da4: SRockMeshVertex (0x20/vertex) buffer of the
                                       //   floating-rock island; free+new(cap<<5) at 0x0042ff83-
                                       //   ffb4, capacity [+0x3dac] = count+0x100 (I108 s552);
                                       //   zeroed by CFortress_Construct 0x0042cdff (s548)
    int32_t rockMeshVertCount3da8;     // 0x3da8: vertex count; reset 0x0042fced, ++ 0x0042fd7d...
    int32_t rockMeshVertCap3dac;       // 0x3dac: allocated capacity = count+0x100 (0x0042ffc6)
    void *rockMeshNormals3db0;         // 0x3db0: 3 floats per vertex (new(count*12) 0x0042ffd2-
                                       //   fff6); filled by CFortress_ComputeRockMeshVertexNormals (hook fortress.cpp:2891);
                                       //   zeroed by CFortress_Construct 0x0042ce05 (s548)
    int32_t rockMeshTriCount3db4;      // 0x3db4: triangle counter; reset 0x0042fcf3, +1 per tri
    int32_t rockMeshBaseTri3db8;       // 0x3db8: base tri count copy (MOV [ESI+0x3db8] 0x00430032)
    uint16_t *rockMeshIndices3dbc;     // 0x3dbc: index buffer, 3 u16 per triangle
                                       //   (free/new 0x0042fffc-3002c); zeroed 0x0042ce0b (s548)
    float boundsMinX;                  // 0x3dc0: world AABB of the transformed hull; written
    float boundsMinZ;                  // 0x3dc4:   0x0049a39b-3b2 (init 50000.0f, 0x47435000)
    float boundsMaxX;                  // 0x3dc8:   and -50000.0f (0xc7435000) at 0049a3a7-3b2;
    float boundsMaxZ;                  // 0x3dcc:   mins/maxes updated per vertex 0049a44b-4d7
    float bounds_3dd0[4];              // 0x3dd0..0x3ddc: hull AABB pair written next to
                                       //   boundsMinX..boundsMaxZ (3dc0): Init stores -r,-r,+r,+r
                                       //   over these four floats (MOV [ESI+0x3dd4/3dd0/3ddc/3dd8]
                                       //   FILD chain; s549 check)
    int32_t hullActiveEdges[500];      // 0x3de0: edge indices accepted by the 9x9 clip table
                                       //   0x00558ba8 (edge loops 0049a534.. / 0049a61e.. /
                                       //   0049a708.. THIS session)
    int32_t hullEdgeCount;             // 0x45b0: fill count (0x3de0 + 500*4 = 0x45b0), zeroed
                                       //   at 0049a503, read e.g. 0046ddc4 (projectile.cpp)
    STerrainImpactSpan terrainImpactSpans[10]; // 0x45b4..0x462c: impacted polygon edge
                                       //   spans (STerrainImpactSpan above); I111 s113
                                       //   (0x004387d0 wedge loop + 0x004397f0 appends)
    int32_t nTerrainImpactSpans;       // 0x462c: count, cleared at the entry of
                                       //   CFortress_CheckTerrainAvoidanceAndCollision 0x004387d0
    float collSegWorldX0;              // 0x4630: chord ENDPOINTS of the terrain collision:
    float collSegWorldZ0;              // 0x4634:   the farthest pair of recorded hit points.
    float collSegWorldX1;              // 0x4638:   Written by CFortress_ComputeTerrainCollision-
    float collSegWorldZ1;              // 0x463c:   Normal 0x00494910 (FSTP [EAX+0x4630..0x463c]
                                       //   004949c7/49d7/49df/49e7, Ghidra disasm session 480);
                                       //   the local-space pair 0x4640..0x464c is written by
                                       //   0x00494b80 (later I92 chunk) -> still padding here
    float collSegLocalX0;              // 0x4640: chord endpoints in FORTRESS-LOCAL space:
    float collSegLocalZ0;              // 0x4644:   (collSegWorld - pos) rotated by -heading.
    float collSegLocalX1;              // 0x4648:   Written by CFortress_ResolveTerrainCollision-
    float collSegLocalZ1;              // 0x464c:   Damage 0x00494b80: TRUE arm (chord cross >= 0)
                                       //   stores point 0 -> 00494c20/4c4e, point 1 ->
                                       //   00494cb1/4cdf; ELSE arm (cross < 0 OR NaN, JNZ on
                                       //   TEST AH,0x41 at 00494bbd) swaps: point 0 ->
                                       //   00494d47/4d75, point 1 -> 00494dd8/4e06. Read by
                                       //   CFortress_EvaluateRammingCollisionZone 0x00430e9a-
                                       //   00430f01 (hex-grid cell computation).
    float collNormalX;                 // 0x4650: outward collision normal (unit length, or
    float collNormalZ;                 // 0x4654:   degenerate (0,1)); 004949ef/fb, the flip
                                       //   arm 00494a6d/00494a79, the normalize writes
                                       //   00494ac2/d0, the centre fallback 00494b16/00494b20
                                       //   and 00494b5c/00494b68
    int32_t impactedHP4658;            // 0x4658: 0x00494b80: damage NUMERATOR (FILD 004950a2),
                                       //   forced to 1 when 0 (00495074-7e); CFortress_Evaluate-
                                       //   RammingCollisionZone 0x0043111f-35 recomputes it as
                                       //   [0x465c]+[0x4660]+[0x4664] (hit tally)
    int32_t ramUnitHP465c;             // 0x465c: ram hit tally; zeroed 0x00430e72, summed into
                                       //   impactedHP4658 at 0x0043111f-35 (I109 s553);
    int32_t ramEmptyHexHP4660;         // 0x4660: zeroed 0x00430e6c (bucket story per M095a,
    int32_t ramOccupiedHexHP4664;      // 0x4664: zeroed 0x00430e66   provisional)
    int32_t ramEmptyHexCount4668;      // 0x4668: zeroed 0x00430e7e
    int32_t ramOccupiedHexCount466c;   // 0x466c: zeroed 0x00430e78; 0x4674 pad,
                                       //   0x4678 = 1.0f (0x00430e84)
    int32_t ramDamage4670;             // 0x4670: raw ram damage = (int)(dvMag*[0x005899f0])
                                       //   (00495063-6e), forced 1 when 0 (00495088-92), then
                                       //   = (int)(dmgScale*value)+1 (004950db-0f0), cleared by
                                       //   cheat flag [0x1d7c]&1 (004950f6-f8); CMP 0x190 at
                                       //   00495116 picks sound cue 0x17 vs 0x10; the divisor
                                       //   (denominator) of the 0x4658 scale (FILD 0049509c)
    int32_t rebuildFlag4674;           // 0x4674: mesh-rebuild guard: 1 around
                                       //   CFortress_Rebuild3DMeshAndPerimeter 0x00430c40, 0 after
                                       //   (MOV [ESI+0x4674],1/0 0x0042d813/0x0042d82e Load, s549)
    float ramSpike4678;                // 0x4678: ram-damage spike multiplier. Written 1.0f by
                                       //   CFortress_EvaluateRammingCollisionZone 0x00430e84;
                                       //   read as FLOAT (FMUL [reg+0x4678]) at 0x0049bc38 and
                                       //   0x0049bc5b (0x0049af90 damage = speed*spike*[0x005899d8])
    void *shadowRenderer467c;          // 0x467c: D3D shadow-renderer object; NULL from the ctor
                                       //   (MOV [EBX+0x467c],0 0x0042cded), torn down + freed by
                                       //   CFortress_Destruct (asm THIS session 548)
    int32_t hullTransformed4680;       // 0x4680: hull world transform/AABB valid; 1 = valid.
                                       //   Cleared 00494745?, set in CFortress_TransformBoundary-
                                       //   ToWorld 0049a407 (before the vertex loop, even for 0
                                       //   verts); tested 0048ff56-60 -> CALL 0048ff64 (asm THIS
                                       //   session); st_world.cpp:5188 already uses +0x4680
    SSweptCollisionBox2D sweptBox2_4684; // 0x4684..0x46bb: per-frame swept collision box;
                                       //   CFortress_CheckTerrainAvoidanceAndCollision
                                       //   0x004387d0 passes it as the out arg of
                                       //   CFortress_BuildSweptCollisionBox2D 0x00437a00
                                       //   (s113 differential)
    uint8_t pad_46bc[0x46f4 - 0x46bc];
    float fActionCost46f4;             // 0x46f4: action-cost triplet written/cleared by
    float fActionCost46f8;             // 0x46f8   CFortress_ValidateHexAction 0x00434660
    float fActionCost46fc;             // 0x46fc   (Ghidra-decomp THIS session, I110 s106);
                                       //   compared against f1d68 (46f4), floatstone/0x1d70
                                       //   (46f8) and f1d6c (46fc) - pairing per the asm.
    int32_t isActive;                  // 0x4700: gates effect spawn (component.cpp 0x0044d.. view);
                                       //   also the gate of Physics_CheckAllFortressesAgainst-
                                       //   Terrain 0x00494790 (004947a3)
    float f4704;                       // 0x4704: script property 0xaf getter FLD [EDI+0x4704]
                                       // (0x004b875f, session 158)
    uint8_t pad_4708[0x470c - 0x4708];
    uint32_t netId470c;                // 0x470c: net entity id; player slot = netId470c >> shift
                                       // with shift = dword [[0x00574644]+0]+0x50 (asm-checked
                                       // 0x004a4495..a8 / 0x004a452b..38, disconnect purge 0x004a4470)
    uint8_t pad_4710[0xc];             // 0x4710..0x4717: netId470c gap, unnamed
    uint32_t prevTurnCmd471c;          // 0x471c: PREV copy of scriptVelCmd2a8 (written 0x00432fde,
                                       //   compared 0x00432fb2, asm s103)
    uint32_t prevThrustCmd4720;        // 0x4720: prev copy of scriptAccelCmd2b4 (0x00432ff0/fc2)
    int32_t ctrlCmdChanged4724;        // 0x4724: 1 when either control dword changed vs the prev
                                       //   pair (net-sync gate; MOV 0x00432fcc/0x00432fd4, s103)
    void *netProxy;                    // 0x4728: CNetEntityProxy (SendSequencedEffect_30 receiver)
    int32_t nextSubId;                 // 0x472c (0x004070c0 AllocateSubObjectNetId)
    int32_t subIdLimit;                // 0x4730 (compare at 0x00466f50 region)
    uint32_t zeroBlock4734[14];        // 0x4734..0x476b: REP STOSD 10 + 4 MOV 0 at 0x0042cbd4-cbf5
                                       //   (CFortress_Construct, asm THIS session)
    uint8_t pad_476c[0x4784 - 0x476c];
    int32_t hexFlags4784[32][32];      // 0x4784: second grid; cell = terrain type index into the
                                       // int16 geo-word table 0x00546358 (geo & 0x200 gate,
                                       // & 0x4000 polygon-side test, bits 0..2 / 3..5 hex corner
                                       // sub-indices; 0x004a4d0e..1d/0x004a4d86, pick 0x004a4c00)
    uint32_t hexFlags[32][32];         // 0x5784: [i][j], 0x10000 = hex exists (0x00468d5f);
                                       // with 0x10000 set, hexGrid[32][32] cell = component ptr;
                                       // the 1024 dwords serialize to record +0x173a
                                       // (nested 32x32 loop 0x004bf6db-0x004bf6ee)
    float hexHeights6784[32][32];      // 0x6784: [i][j] hex top height; FLD
                                       //   [EBP+ECX*4+0x6784] and FCOMP the ray height at
                                       //   0x0049c7c0-0x0049c7d0 / 0x0049c901-0x0049c911
                                       //   (C0 = height < curZ or NaN -> no hit) (I93 s488).
    int32_t unk7784;                   // 0x7784: last dword of the 0x7788 object; zeroed by
                                       //   CFortress_Construct 0x0042cde7 (asm THIS session 548)
};
// Death-sequence block, offsets pinned by 0x0043be70/0x0043bf80 asm (s117).
static_assert(offsetof(CFortress, deathStage19c) == 0x19c &&
              offsetof(CFortress, deathTimer1a0) == 0x1a0 &&
              offsetof(CFortress, deathRandSeed1a4) == 0x1a4 &&
              offsetof(CFortress, deathFloatstoneTier1a8) == 0x1a8, "fort death block");
static_assert(offsetof(CFortress, fActionCost46f4) == 0x46f4 &&
              offsetof(CFortress, fActionCost46f8) == 0x46f8 &&
              offsetof(CFortress, fActionCost46fc) == 0x46fc, "fort action costs");
static_assert(offsetof(CFortress, ppSelfSlot04) == 0x04 &&
              offsetof(CFortress, ppActiveListHead08) == 0x08 &&
              offsetof(CFortress, xform6c) == 0x6c &&
              offsetof(CFortress, byteAC) == 0xac &&
              offsetof(CFortress, ppFreeListHead0c) == 0x0c &&
              offsetof(CFortress, managedEffectArray0d0) == 0xd0 &&
              offsetof(CFortress, projList0d4) == 0xd4 &&
              offsetof(CFortress, unk198) == 0x198 &&
              offsetof(CFortress, teamColor2ec) == 0x2ec &&
              offsetof(CFortress, name2ed) == 0x2ed &&
              offsetof(CFortress, regBlock1b34) == 0x1b34 &&
              offsetof(CFortress, influenceGridArray1d80) == 0x1d80 &&
              offsetof(CFortress, ownsInfluenceElements1d84) == 0x1d84 &&
              offsetof(CFortress, localizedShields1d88) == 0x1d88 &&
              offsetof(CFortress, rockMeshVerts3da4) == 0x3da4 &&
              offsetof(CFortress, rockMeshVertCount3da8) == 0x3da8 &&
              offsetof(CFortress, rockMeshVertCap3dac) == 0x3dac &&
              offsetof(CFortress, rockMeshNormals3db0) == 0x3db0 &&
              offsetof(CFortress, rockMeshTriCount3db4) == 0x3db4 &&
              offsetof(CFortress, rockMeshBaseTri3db8) == 0x3db8 &&
              offsetof(CFortress, rockMeshIndices3dbc) == 0x3dbc &&
              offsetof(CFortress, ramUnitHP465c) == 0x465c &&
              offsetof(CFortress, ramOccupiedHexCount466c) == 0x466c &&
              offsetof(CFortress, shadowRenderer467c) == 0x467c &&
              offsetof(CFortress, zeroBlock4734) == 0x4734 &&
              offsetof(CFortress, unk7784) == 0x7784 &&
              sizeof(CFortress) == 0x7788, "CFortress ctor/dtor fields (I108 s548)");
static_assert(offsetof(CFortress, fieldB0) == 0x0b0 &&
              offsetof(CFortress, baseRadius_c0) == 0x0c0 &&
              offsetof(CFortress, fieldC8) == 0x0c8 &&
              offsetof(CFortress, pFieldCc) == 0x0cc &&
              offsetof(CFortress, propulsionDirty214) == 0x214 &&
              offsetof(CFortress, field234) == 0x234 &&
              offsetof(CFortress, linAccel248) == 0x248 &&
              offsetof(CFortress, angAccel24c) == 0x24c &&
              offsetof(CFortress, brakeDecel268) == 0x268 &&
              offsetof(CFortress, maxFwdSpeed278) == 0x278 &&
              offsetof(CFortress, maxStructureHeight298) == 0x298 &&
              offsetof(CFortress, f29c) == 0x29c &&
              offsetof(CFortress, field2e4) == 0x2e4 &&
              offsetof(CFortress, field31c) == 0x31c &&
              offsetof(CFortress, field39c) == 0x39c &&
              offsetof(CFortress, avoidanceActive1bd8) == 0x1bd8 &&
              offsetof(CFortress, f1c1c) == 0x1c1c &&
              offsetof(CFortress, f1c20) == 0x1c20 &&
              offsetof(CFortress, bounds_3dd0) == 0x3dd0 &&
              offsetof(CFortress, rebuildFlag4674) == 0x4674 &&
              offsetof(CFortress, prevTurnCmd471c) == 0x471c &&
              offsetof(CFortress, ctrlCmdChanged4724) == 0x4724,
              "CFortress Init/Load/Shutdown fields (I108 s549; 471c pair s103)");

// Shield-projector component, the object stored at localizedShields list entry +0
// (0x0049c698 MOV ECX,[EDX]). Only the four offsets below have asm evidence; full
// size unknown. Field semantics from the raycast (0x0049c69a..0x0049c6de, I93 s488):
// a component is "hit" when active5dc != 0 and the shot's penetration (+0x1b8) is
// >= minH5ec (skip on C0: < or NaN) and NOT strictly above maxH5f0 (skip only on
// strict >); hitFlag5e4 is cleared for every entry examined and set for a hit one.
struct CShieldComponent {
    uint8_t pad00[0x5dc];
    int32_t active5dc;                 // 0x5dc
    int32_t pad5e0[1];                 // 0x5e0
    int32_t hitFlag5e4;                // 0x5e4
    int32_t pad5e8[1];                 // 0x5e8: no asm evidence this session
    float minH5ec;                     // 0x5ec
    float maxH5f0;                     // 0x5f0
};
static_assert(offsetof(CShieldComponent, active5dc) == 0x5dc, "shield 5dc");
static_assert(offsetof(CShieldComponent, hitFlag5e4) == 0x5e4, "shield 5e4");
static_assert(offsetof(CShieldComponent, minH5ec) == 0x5ec, "shield 5ec");
static_assert(offsetof(CShieldComponent, maxH5f0) == 0x5f0, "shield 5f0");
// Hull clip functions DEFINED in src/game/world.cpp (I93, M081 hull collision).
// The 0x0049a6d0 caller in projectile.cpp used a file-local RE_FUNC macro until
// this chunk took over the definition; the prototype keeps that call direct.
void __attribute__((thiscall)) Fortress_ClipHullEdgesToAABB(
    CFortress *fort, float xmin, float zmin, float xmax, float zmax);   // 0x0049a6d0, RET 0x10
void __attribute__((thiscall)) ClipQuadEdgesToAABB(
    CFortress *fort, float xmin, float zmin, float xmax, float zmax,
    const float *quad);                                           // 0x0049a5f0, RET 0x14;
                                       // quad = &SSweptCollisionBox2D.afCorners[0][0]
                                       // (caller 0x004387d0, I111 s113)
int __attribute__((thiscall)) Fortress_IntersectSegmentWithHull(
    CFortress *fort, float ax, float az, float bx, float bz,
    int32_t *hexOut, float *pointOut);                        // 0x0049ab70, RET 0x18
// 0x0049c1d0: DEFINED in src/game/world.cpp (I93 chunk 4); the projectile.cpp RE_FUNC
// macro for it is deleted by this chunk so the call at 0x0046d816 binds direct.
uint32_t __attribute__((thiscall)) Fortress_RaycastHexGridAndShields(
    CFortress *fort, CProjectileOrEffect *proj, int32_t *hexOut,
    uint32_t checkShields);                                   // RET 0xc
// 0x0049dbf0: DEFINED in src/game/world.cpp (I94 chunk 3); the world.cpp RE_FUNC macro
// is deleted there so the calls at 0049c74a/0049c789 (in the body above) bind direct.
// thiscall + (hex[2], damage, curZ, proj, hitOut), RET 0x14; returns the remaining
// damage in ST0 (the original FLDs its f32 damage slot, 0049de4b).
long double __attribute__((thiscall)) Fortress_AbsorbHitWithShieldProjectors(
    CFortress *fort, const int32_t *hexOut, float damage, float curZ,
    CProjectileOrEffect *proj, uint32_t *hitOut);
// 0x0049de60: DEFINED in src/game/world.cpp (I94 chunk 3); the world.cpp RE_FUNC macro
// is deleted there so the call at 0049c4d7 binds direct. thiscall + (raw damage bits
// from proj+0x1bc, proj, out), RET 0xc; the ONLY return channel is *absorbedOut
// (pre-set 4, never written again) - the caller reads its local back at 0049c4dc.
void __attribute__((thiscall)) Fortress_AbsorbDamageWithDomeShields(
    CFortress *fort, uint32_t damageBits, CProjectileOrEffect *proj,
    uint32_t *absorbedOut);
// 0x0049e130: DEFINED in src/game/world.cpp (I94 chunk 3); the world.cpp RE_FUNC macro
// is deleted there so the call at 0049c4ba binds direct (projectile.cpp:3806 keeps its
// own macro, unchanged). thiscall + (proj), RET 4; clamps proj->pos (0x16c..0x174) to
// the dome-sphere ray intersection (topmost hit).
void __attribute__((thiscall)) Fortress_ClampProjectileHitToDomeShield(
    CFortress *fort, CProjectileOrEffect *proj);
// Offsets of the fields added by the CFortress_SerializeToSaveRecord 0x004bed60 asm read
// (session 175); every address cited in the comments above comes from that dump.
static_assert(offsetof(CFortress, byteAC) == 0xac &&
              offsetof(CFortress, field130) == 0x130 &&
              offsetof(CFortress, byte13c) == 0x13c &&
              offsetof(CFortress, buildActive14c) == 0x14c &&
              offsetof(CFortress, buildDef160) == 0x160 &&
              offsetof(CFortress, field16c) == 0x16c &&
              offsetof(CFortress, i174) == 0x174 &&
              offsetof(CFortress, field178) == 0x178 &&
              offsetof(CFortress, proj1ac) == 0x1ac &&
              offsetof(CFortress, guided) == 0x1b4, "CFortress serialize fields A");
static_assert(offsetof(CFortress, guidedCount) == 0x1d4 &&
              offsetof(CFortress, field1ec) == 0x1ec &&
              offsetof(CFortress, field1f0) == 0x1f0 &&
              offsetof(CFortress, i1f4) == 0x1f4 &&
              offsetof(CFortress, field1f8) == 0x1f8, "CFortress serialize fields B");
static_assert(offsetof(CFortress, turnThrustBits2ac) == 0x2ac &&
              offsetof(CFortress, scriptAccelCmd2b4) == 0x2b4 &&
              offsetof(CFortress, byte2b8) == 0x2b8 &&
              offsetof(CFortress, fwdThrustBits2bc) == 0x2bc &&
              offsetof(CFortress, field2dc) == 0x2dc &&
              offsetof(CFortress, flags2e0) == 0x2e0 &&
              offsetof(CFortress, field2e8) == 0x2e8 &&
              offsetof(CFortress, name2ed) == 0x2ed &&
              offsetof(CFortress, timer310) == 0x310, "CFortress serialize fields C");
static_assert(offsetof(CFortress, field318) == 0x318 &&
              offsetof(CFortress, field41c) == 0x41c &&
              offsetof(CFortress, f430) == 0x430 &&
              offsetof(CFortress, histRingIdx494) == 0x494 &&
              offsetof(CFortress, byte498) == 0x498 &&
              offsetof(CFortress, i514) == 0x514 &&
              offsetof(CFortress, byte518) == 0x518 &&
              offsetof(CFortress, field51c) == 0x51c &&
              offsetof(CFortress, byte524) == 0x524 &&
              offsetof(CFortress, queueCount528) == 0x528, "CFortress serialize fields D");
static_assert(offsetof(CFortress, queue530) == 0x530 &&
              offsetof(CFortress, selectedCount1b30) == 0x1b30 &&
              offsetof(CFortress, regBlock1b34) == 0x1b34 &&
              offsetof(CFortress, scriptF1b38) == 0x1b38 &&
              offsetof(CFortress, field1c00) == 0x1c00 &&
              offsetof(CFortress, field1c28) == 0x1c28 &&
              offsetof(CFortress, normMassBits1c30) == 0x1c30 &&
              offsetof(CFortress, controlsLocked1c34) == 0x1c34, "CFortress serialize fields E");
static_assert(offsetof(CFortress, powerOut49c) == 0x49c &&
              offsetof(CFortress, capPower4d8) == 0x4d8 &&
              offsetof(CFortress, totalOre4e0) == 0x4e0 &&
              offsetof(CFortress, extraCrystal4f4) == 0x4f4 &&
              offsetof(CFortress, weightScore504) == 0x504 &&
              offsetof(CFortress, maxWeaponPower510) == 0x510 &&
              offsetof(CFortress, dmgFortCount520) == 0x520 &&
              offsetof(CFortress, lastTileDamage52c) == 0x52c, "CFortress fortress-stats block");
static_assert(offsetof(CFortress, primaryFortress) == 0x1c38 &&
              offsetof(CFortress, auTargetFortData1_1c58) == 0x1c58 &&
              offsetof(CFortress, apTargetFortList2_1c78) == 0x1c78 &&
              offsetof(CFortress, auTargetFortData2_1c98) == 0x1c98 &&
              offsetof(CFortress, apTargetObjList1_1cb8) == 0x1cb8 &&
              offsetof(CFortress, auTargetObjData1_1cd8) == 0x1cd8 &&
              offsetof(CFortress, apTargetObjList2_1cf8) == 0x1cf8 &&
              offsetof(CFortress, auTargetObjData2_1d18) == 0x1d18, "CFortress target lists");
static_assert(offsetof(CFortress, targetFortCount1d38) == 0x1d38 &&
              offsetof(CFortress, targetFortCount1d3c) == 0x1d3c &&
              offsetof(CFortress, targetObjCount1d40) == 0x1d40 &&
              offsetof(CFortress, targetObjCount1d44) == 0x1d44 &&
              offsetof(CFortress, field1d48) == 0x1d48 &&
              offsetof(CFortress, sensorScanMs1d5c) == 0x1d5c &&
              offsetof(CFortress, field1d64) == 0x1d64 &&
              offsetof(CFortress, f1d68) == 0x1d68 &&
              offsetof(CFortress, byte1d79) == 0x1d79 &&
              offsetof(CFortress, flags1d7c) == 0x1d7c, "CFortress serialize tail fields");
static_assert(offsetof(CFortress, collSegLocalX0) == 0x4640 &&
              offsetof(CFortress, collSegLocalZ0) == 0x4644 &&
              offsetof(CFortress, collSegLocalX1) == 0x4648 &&
              offsetof(CFortress, collSegLocalZ1) == 0x464c &&
              offsetof(CFortress, impactedHP4658) == 0x4658 &&
              offsetof(CFortress, ramDamage4670) == 0x4670 &&
              offsetof(CFortress, ramSpike4678) == 0x4678, "CFortress ram collision fields");

struct CComponentDef {
    char *pszName0;                    // 0x000: type name POINTER; CScriptVM_GetStringRegister
                                       // reg 0x15 returns [[comp->def + 0x54c] + 0x00]
                                       // (MOV EAX,[ECX+0x54c]; MOV EAX,[EAX] 0x004b5074/7a,
                                       // I40 session 156; M054_reply name m_pszName)
    char *pszName4;                    // 0x004: low-res type name; the component-node
                                       // insert picks it when [[0x005b6e10]]+0 == 0x140
                                       // (CMP dword [EDX],0x140; MOV EAX,[EAX+4]
                                       // 00483199-a4, M075 chunk 3; pszName0 otherwise,
                                       // 004831aa)
    char *name8;                       // 0x08: 3rd type-name string; FortFile_InitFromFortress
                                       // strncpy(record+0x95, [def+0x08], 8) (MOV EDX,[ECX+0x8]
                                       // 0x0042aadd / CALL 0x00528220 0x0042aae3, session 543)
    float fSize0c;                     // 0x0c: def size; the death-sound cue of script
                                       // properties 0x6e/0xcc picks 2/1/0 from
                                       // fSize0c <= 3.0f / <= 6.0f ([def+0xc] FCOMP
                                       // [0x0053d108/0x0053d10c], session 157)
    float cost10;                      // 0x10..0x1c: the three resource costs; script
    float cost14;                      //   property 0xd8 getter sums them (FLD [def+0x18];
    float cost18;                      //   FADD [+0x14]; FADD [+0x10], 0x004b8b5f-6b, s.158)
    float fDebrisOre1c;                // 0x1c..0x24: floatstone debris amounts burst when the
    float fDebrisEnergy20;             //   component dies (live path): CFortressComponent_Dtor
    float fDebrisCrystal24;            //   0x0043f730 calls 0x0046b120 with ECX 0x10000 /
                                       //   0x20000 / 0x40000 and EDX 0 / 1 / 2, amount = these
                                       //   floats, skipped when 0.0 or NaN (0043fabf-cc and
                                       //   0043fba3-0043fc06, asm THIS session)
    float maxHealth28;                 // 0x28: def max health; the damage delta of script
                                       // properties 0x6e/0xcc is curHealth550 -
                                       // maxHealth28 * frac (0x004b51b0, session 157)
    uint8_t pad_02c[0x34 - 0x2c];
    int16_t footprintIdx34;            // 0x034: hex-footprint table index; MOVSX word [def+0x34]
                                       //   then [idx*2+0x00576740] start-offset table (world.cpp
                                       //   004735e3/f8); CFortress_ValidateRepairBlueprints
                                       //   0x00429bf0 uses the same chain (I105 s542)
    uint8_t pad_036[0x3d - 0x36];
    uint8_t exclusionMask3d;           // 0x03d: build-exclusion bitmask; AND with the race
                                       // tech mask byte [0x0054632c + (fortress+0x1d78)] must
                                       // be 0 for the def to be buildable (MOV CL,[EAX+0x54632c];
                                       // TEST AL,CL 00483b7f-90 in CUiBuildListRootNode_ctor,
                                       // same pairing as camera.cpp:1416 e[-2])
    uint8_t subType3e;                 // 0x03e: (v & 7) == 2 selects the component whose
                                       // selection starts the pulse (0x004a601e..2d/0x004a619b,
                                       // 0x004a5d00 cases 9/10; reply M050 "m_subType3e")
    uint8_t buildable3f;               // 0x03f: def is in the build list when != 0 (MOV AL,
                                       // [ESI+2] byte at def+0x3f; TEST AL,AL JZ skip
                                       // 00483b72-77, CUiBuildListRootNode_ctor)
    uint8_t pad_040[0x44 - 0x40];
    float fBuildDelay44;               // 0x044: build/rebuild delay; CFortress_ProcessPending-
                                       //   BuildActions 0x004377f2-00437800 FLD [[comp+0x54c]
                                       //   +0x44], FMUL [0x0053bd34] (0.5f), CALL 0x005283d0
                                       //   (__ftol) -> the +0x150 unit-action cooldown after
                                       //   a repair rebuild when fort+0x514 != 0 (asm s111)
    int16_t voiceCue48;                // 0x048: voice-cue id offset; +0xB1 gives the
                                       // "incoming/attack" alert cue (MOV CX,word;
                                       // ADD CX,0xb1; PUSH ECX at 00482e68-71 and
                                       // 004830a0-a8 - the PUSH keeps the register's
                                       // stale HIGH half, reproduced at the call
                                       // sites, M075 chunk 3)
    uint8_t pad_04a[0x58 - 0x4a];
    float damageScale58;               // 0x058: damage scale; CFortress_ApplyDamageToHexRecursive
                                       // 0x0049d3c0 computes def*0x58 * (float)damage *
                                       // [0x005899dc] (damageType 2) / [0x005899f4] (type 3)
                                       // before CFortressComponent_ApplyDamage (asm-checked session 492)
    float armorMults5c[4];             // 0x5c..0x68: damage multipliers per weapon type.
                                       // CFortress_ResolveHexOrComponentDamage 0x0049ce00 FLDs
                                       // [comp->def+0x60]/0x64/0x68/0x5c chosen by MOVSX byte
                                       // [archetype+0x10] via jump table 0x0049d3a8 (asm-checked
                                       // session 490); default arm [def+0x5c] also for other types.
    float ramBonus6c;                  // 0x06c: FLD [def+0x6c] at 0x004311f1 with ECX = [comp+0x54c]
                                       //   (0x004311eb) inside CFortress_MarkRammingHexRecursive
                                       //   0x00431190; story "ramming spike bonus" per M095a
                                       //   (I109 s553), provisional
    float radius;                      // 0x070: screen-size scale for the bounding box
    float centre[3];                   // 0x074
    float cornerOffset[4][3];          // 0x080: one half-extent per hex footprint entry
    uint32_t cornerMask[4];            // 0x0b0: which of the 8 +/- corners exist (0 = none)
    uint8_t pad_0c0[0xdc - 0xc0];
    float angleOffset;                 // 0x0dc
    float rangeScale_e0;               // 0x0e0: multiplies component +0x5b4/+0x5b8 weapon ranges
                                       // (0x004a48d5/0x004a48eb, range-ring hover 0x004a4870)
    uint32_t flags0e4;                 // 0x0e4: bits 0xc00000 must BOTH be set before the
                                       // component may fire (0x004e5755 fire-selected gate)
    uint16_t speechIdE8;               // 0x0e8: click speech/audio cue id; the id pushed to
                                       // SoundSetChannelPos (0x005223c0) is
                                       // (def & 0xffff0000) | this word (MOV AX at
                                       // 0x004a5f3f/0x004a6136/0x004a62b3, 0x004a5d00), so the
                                       // high half carries the def-pointer bits
    uint8_t pad_0ea[0xf0 - 0xea];
    float energyFactorF0;              // 0x0f0: right multiplicand of the component
                                       // energy cap: FLD [def+0xfc]; FMUL [def+0xf0] in
                                       // CFortress_ClampAllComponentEnergyToMax
                                       // 0x004bdf69-6f (session 173)
    uint8_t pad_0f4[0xfc - 0xf4];
    float energyFactorFC;              // 0x0fc: left operand (loaded first) of that cap
    float cap100;                      // 0x100 and 0x110 (0x0c bytes apart): 0x00429680 sums
    uint8_t pad_104[0x110 - 0x104];    //   them into the fortress totalPowerCap /
    float cap110;                      //   totalFloatstoneCap (I105 s542, self-tested;
                                       //   story labels provisional)
    uint8_t pad_114[0x140 - 0x114];
    int8_t slotDesc[6][2];             // 0x140: [behaviour type, sub type] per slot (type 0 = none)
    float slotParams[6][4];            // 0x14c: 4 params per slot (ends 0x1ac)
    uint8_t pad_1ac[0x1b4 - 0x1ac];
    float energyGate1b4;               // 0x1b4: compared > 0.0f to pick the fire threshold
                                       // (shotEnergy +0x598 when greater, component +0x554
                                       // otherwise; 0x004e576f..83 with 0x0053d764 = 0.0f)
    uint8_t pad_1b8[0x1bc - 0x1b8];
    float aimParam1bc;                 // 0x1bc: third addend of the turret aim angle, read via
                                       // component->def at 0x00467839..3f (def layout continues)
    uint8_t pad_1c0[0x1c8 - 0x1c0];
    float arcMin1c8;                   // 0x1c8: weapon arc: <= 0.0f selects the arcMin/arcMax
                                       // pairing in the hover-arc test (0x004a4b21/0x004a4b3b)
    uint8_t pad_1cc[0x1d0 - 0x1cc];    // 0x1cc: gap (reply M050 unk_1cc)
    float arcMax1d0;                   // 0x1d0: arc pair partner of arcMin1c8 (0x004a4b40/0x004a4b58)
    uint8_t pad_1d4[0x1d8 - 0x1d4];    // 0x1d4: gap (reply M050 unk_1d4)
    float arcRange1d8;                 // 0x1d8: arc spread; >= 3.14f ([0x0053cfbc]) = omnidirec-
                                       // tional, the hover-arc angle test is skipped (0x004a4b0a)
    uint8_t pad_1dc[0x1fc - 0x1dc];
    float fStat1fc;                    // 0x1fc: weapon power score factor at 0x00429680:
                                       //   GetEffectiveMaxRange(comp) * fStat1fc * rangeScale_e0
                                       //   (I105 s542)
    float maxRangeMul200;              // 0x200: third factor of the component max weapon range:
                                       // ClampTargetPoint 0x00440c00 does FLD [EAX+0x200] /
                                       // FMULP ST2 (00440ca0..a6) then FMUL [EAX+0xe0] (00440cae).
                                       // Not read by Component_AimTurretAtTarget 0x00440f60
                                       // (that one only divides the MIN range by 4.0f, 00440f80)
    uint8_t pad_204a[0x20c - 0x204];
    uint32_t losDistFactor20c;         // 0x20c: fDistFactor arg of Fortress_IsLineOfFire-
                                       //   ClearOfAllies 0x004325a0 (PUSHED at 0x004427ee,
                                       //   I115 s145)
    uint32_t losAngleFactor210;        // 0x210: fAngleFactor arg of that call (0x004427ed,
                                       //   s145)
    uint8_t pad_210[0x214 - 0x210 - 4];
    uint8_t fireData214[0x11];         // 0x214..0x224: per-def fire data block, its ADDRESS is
                                       // arg3 of the 0x00546a88 fire handler (0x004e5896)
    int8_t arcGroundFlag225;           // 0x225: 0 + cursor rayGroundY == 0 -> range-ring hover
                                       // returns 0 (0x004a490a)
    int8_t fireFnIndex;                // 0x226: index into the fire-handler table 0x00546a88
                                       // (0 = cannot be fired by the Space hotkey, 0x004e587a)
    int8_t fireFnArg;                  // 0x227: sign-extended arg2 of that handler (0x004e5892)
    int8_t projType228;                // 0x228: MOVSX'd projectile archetype index
                                       //   (g_projArchetypes_5acc70 + idx*0x9C, lead-time
                                       //   math at 0x00441870/0x00441ef5, I115 s145)
    uint8_t pad_229[0x22e - 0x229];
    int8_t destroyCbIdx22e;            // 0x22e: index into the component-destroy callback
                                       //   table 0x00546738: CFortressComponent_Dtor 0x0043f730
                                       //   MOVSX + CALL [idx*4+0x00546738] (thiscall ECX = comp,
                                       //   no stack args) when != 0 (004402ce-004402e3, asm
                                       //   THIS session)
};
static_assert(offsetof(CComponentDef, fDebrisOre1c) == 0x1c &&
              offsetof(CComponentDef, fDebrisEnergy20) == 0x20 &&
              offsetof(CComponentDef, fDebrisCrystal24) == 0x24 &&
              offsetof(CComponentDef, destroyCbIdx22e) == 0x22e, "CComponentDef dtor fields");
static_assert(offsetof(CComponentDef, footprintIdx34) == 0x34 &&
              offsetof(CComponentDef, cap110) == 0x110 &&
              offsetof(CComponentDef, fStat1fc) == 0x1fc, "CComponentDef I105 s542 fields");
static_assert(offsetof(CComponentDef, fBuildDelay44) == 0x44, "CComponentDef build delay");
static_assert(offsetof(CComponentDef, losDistFactor20c) == 0x20c &&
              offsetof(CComponentDef, losAngleFactor210) == 0x210 &&
              offsetof(CComponentDef, projType228) == 0x228, "CComponentDef I115 s145 fields");
static_assert(offsetof(CComponentDef, ramBonus6c) == 0x6c, "CComponentDef ramBonus6c I109 s553");

// CProjectileOrEffect - projectiles, resource chunks and visual effects, 0x22C bytes.
// Canonical name of the class the old projectile.h called `CProjectile` (projectile.h now
// typedefs it). Lists: active 0x005acc40 / free 0x005acc50 (combat), 0x005acbd8 / 0x005acbe8
// (effects). +0x04 "prev" may point AT the list head variable itself (the head works as a
// pseudo node because `next` is at +0x00). Layout asm-checked in the M067 batch
// (0x00466590..0x00469e20); the save-record writer 0x004c3160 (thiscall, RET 0x4: c20400 at 0x004c34f6) re-checks
// in session 21: word +0x1c8 -> record, 17-float block from +0xa4, byte +0x10c, and the
// id words at [+0x110 -> obj+0x28] / [+0x114 -> obj+0x28] (M056 named +0x1c8 the save id).
struct CProjectileOrEffect {
    CProjectileOrEffect *next;         // +0x000
    CProjectileOrEffect *prev;         // +0x004
    CProjectileOrEffect **activeHead;  // +0x008
    CProjectileOrEffect **freeHead;    // +0x00C
    float matrix[16];                  // +0x010 world matrix (embedded model instance starts here)
    float *parentMatrix;               // +0x050 &fortress->matrix while attached, else 0
    uint8_t unk_054[0x4c];
    ProjModelData *model;              // +0x0A0 model descriptor (struct lives in projectile.h)
    float anim[17];                    // +0x0A4 animation channels (block copied at 0x004c3171)
    void *subObj;                      // +0x0E8 owned object, deleted through vtable slot 0
    uint8_t unk_0ec[0x10];
    void *buf0fc;                      // +0x0FC heap block
    uint8_t unk_100[4];
    void *buf104;                      // +0x104 heap block
    uint8_t unk_108[4];
    int8_t ownerId;                    // +0x10C player id, 0xFF = none, |0x10 = world entity
    uint8_t unk_10d[3];
    CFortress *ownerFort;              // +0x110
    CFortress *sourceFort;             // +0x114
    CFortress *attachedFort;           // +0x118
    CAttackTarget target;              // +0x11C
    CAttackTarget source;              // +0x130
    ProjArchetype *arch;               // +0x144 archetype (table 0x005acc70; struct in projectile.h)
    uint32_t collisionFlags;           // +0x148
    int32_t hexRow14c;                 // +0x14c: attached-hex row, written by Fortress_SpawnAttachedHexEffect
    int32_t hexCol150;                 // +0x150: attached-hex col (FILD read-back 0046e082; matched by 0046e1e7)
    Vec3f vel;                         // +0x154
    Vec3f prevPos;                     // +0x160
    Vec3f pos;                         // +0x16C (M054: m_fPosX_16c/Y/Z_170/Z_174)
    float prevVelY;                    // +0x178
    float gravity;                     // +0x17C
    int32_t i180;                      // +0x180 set to 15 on spawn
    int32_t i184;                      // +0x184
    float animStep;                    // +0x188
    float animMin;                     // +0x18C
    float animMax;                     // +0x190
    float animEnd;                     // +0x194
    int32_t animLoops;                 // +0x198
    int32_t age;                       // +0x19C ticks
    int32_t maxAge;                    // +0x1A0 ticks
    float expireAge;                   // +0x1A4 0 = unused
    int32_t matrixInit;                // +0x1A8
    float accX;                        // +0x1AC mine attraction accumulator / roller start velocity
    float accZ;                        // +0x1B0
    uint8_t unk_1b4[8];
    float damage;                      // +0x1BC
    int32_t pendingDestroy;            // +0x1C0
    uint8_t unk_1c4[4];
    int32_t saveId1c8;                 // +0x1C8 save-record id. The four assign stores in
                                       //   CSaveGameManager_AssignSequentialSaveIds 0x004bea40
                                       //   are full DWORD writes (MOV [EAX+0x1c8],EDI at
                                       //   0x004beaae/004beaca/004beae0/004beaf6, session 439)
                                       //   so the id also zeroes +0x1CA/0x1CB; every reader
                                       //   only takes the WORD copy (0x004c316a etc).
    int32_t cruiseStage;               // +0x1CC
    float cruiseTimer;                 // +0x1D0 ticks until the next re-aim
    Vec3f terrCheckPos;                // +0x1D4
    uint32_t terrCheckMs;              // +0x1E0
    int32_t terrCheckNext;             // +0x1E4
    int32_t terrCheckShift;            // +0x1E8
    Vec3f fortCheckPos;                // +0x1EC
    uint32_t fortCheckMs;              // +0x1F8
    int32_t fortCheckNext;             // +0x1FC
    int32_t fortCheckShift;            // +0x200
    int32_t spawnTick;                 // +0x204
    uint32_t mineCheckMs;              // +0x208
    int32_t mineCheckNext;             // +0x20C
    int32_t mineCheckShift;            // +0x210
    int32_t isLocal;                   // +0x214 simulated here (not a network ghost)
    int32_t netId;                     // +0x218 (M050 called this m_owner; same slot)
    uint8_t unk_21c[0x10];
};

// CCameraController, 0xFC bytes (size proven by the original divide-by-0xFC of the camera
// array byte span at 0x004be9dc..05, magic 0x82082083/SAR 7, over 0x005bde7c/0x005bde80).
// Four up to four players (field +0xd8 per reply M052, unverified here). Field evidence
// from session 21: ctor 0x004addb0, reset 0x004ade70, set-target 0x004adfe0 (thiscall,
// RET 8: stores arg1 at +0x00 and, if arg2 != 0, also at +0x04), OnFortressDestroyed
// 0x004ae010 (thiscall, RET 8). Names are ours / reply M052's; slots only proven to exist
// are marked by their store site.
struct CCameraController {
    CFortress *targetFortress;         // +0x000: viewed fortress (0x004adfeb)
    CFortress *homeFortress;           // +0x004: own fortress, set when arg2 != 0 (0x004adff1)
    float yawOffset;                   // +0x008: zeroed by ctor/reset (0x004ade9b)
    float distance;                    // +0x00c: boom distance, default 150.0f (0x004addf0)
    float pitch;                       // +0x010: ctor FSTP from two .rdata constants (0x004ade0f)
    int32_t field14;                   // +0x014: cleared by reset (0x004adec8)
    int32_t field18;                   // +0x018: cleared by reset (0x004adecb)
    float presetPitch1c;               // +0x01c: preset from 0x00589a50/58 (0x004ade1f, mode
                                       // byte 0x005b8868 selects the pair)
    float preset20;                    // +0x020: from 0x00589a60
    float preset24;                    // +0x024: from 0x00589a54/5c
    float preset28;                    // +0x028: from 0x00589a64
    int32_t field2c;                   // +0x02c: reset to 1 (0x004ade86)
    int32_t buildSubMode30;            // +0x030: cleared by reset (0x004adea7)
    int32_t field34;                   // +0x034: cleared by reset (0x004ade9e)
    int32_t mode38;                    // +0x038: mode 0..4 = game/build/delete/inspect/repair
                                       // semantics per replies M050/M052; cleared by 0x004ade89
    int32_t field3c;                   // +0x03c: reset to 1 (0x004ade8c)
    int32_t field40;                   // +0x040: cleared by reset (0x004ade83)
    uint32_t field44;                  // +0x044: zeroed by ctor (0x004ade00)
    uint32_t inputHoldFlags48;         // +0x048: cleared by ctor/reset (0x004ade03)
    uint32_t inputActiveFlags4c;       // +0x04c: cleared by ctor/reset (0x004ade06)
    float headingHistory[4];           // +0x050: 4 dwords copied from fortress->heading +0x20c
                                       // (loop 0x004adef9..12)
    int32_t headingHistoryIdx;         // +0x060: cleared at 0x004adf12
    float lookAtX_64;                  // +0x064: = targetWorldX_90 store at 0x004b0510; FADD
                                       // operand for eyeX at 0x004b057f (ComputeEyeAndLookAt I38)
    float lookAtY_68;                  // +0x068: = 0x00589a84 default weather-cam Y at
                                       // 0x004b0513-19; FADD [ESI+0x68] eyeY at 0x004b0574
    float lookAtZ_6c;                  // +0x06c: = targetWorldZ_94 at 0x004b051c; FSUBR
                                       // operand for eyeZ at 0x004b0597
    float eyeX_70;                     // +0x070: FADD at 0x004afcd3 (Unproject X result, 0x004af9c0)
    float eyeY_74;                     // +0x074: FSUB [ESI+0x74] at 0x004afcc4 (planeY - eyeY)
    float eyeZ_78;                     // +0x078: FADD at 0x004afcdf (Unproject Z result)
    float eulerPitch_7c;               // +0x07c: MOV [ESI+0x7c] args of FastMath_Cos at
                                       // 0x004afa9c/004afab5 (euler pitch, reply m_vEulerAngles[0])
    float eulerYaw_80;                 // +0x080: FLD [ESI+0x80] at 0x004afa59 (euler yaw, [1])
    uint8_t pad_084[4];                // +0x084: roll per reply M052, no asm read this session
    float effectiveDistance_88;        // +0x088: FADD operand for the boom fullDist at
                                       // 0x004b01ae/01f1/0370/0400/049f (AdjustPitch I38)
    float effectivePitch_8c;           // +0x08c: FLD at 0x004b01b7; stored at 0x004b04a6
                                       // (AdjustPitchForTerrainCollision, I38)
    float targetWorldX_90;             // +0x090: FST/MOV store at 0x004af7cf (combat-zoom
                                       // framing target X = targetFortress->posX)
    float targetWorldZ_94;             // +0x094: store at 0x004af7db (same, Z = target posZ)
    int32_t field98;                   // +0x098: cleared by reset (0x004ade95)
    int32_t field9c;                   // +0x09c: cleared by reset (0x004adeaa)
    int32_t footprintIndex_a0;         // +0x0a0: footprint-editor cursor index into the byte
                                       // pairs at 0x00548678 (clamped + edited by keys 1-7 /
                                       // numpad, camera mode 3, 0x004e5d90..)
    int32_t buildSlotIds[7];           // +0xa4: reset loop 0x004adf1b..35 writes 0x7d ("empty")
                                       // to 0x0a4..0x0b8 (6 slots) while calling 0x004afd10;
                                       // ctor REP STOSD zeroes 0x0a4..0x0bf (7 dwords) - [7]
                                       // because activeBuildSlot indexes this array at
                                       // 0x004a5ac8/0x004a5afa (I36 chunk 8)
    int32_t activeBuildSlot;           // +0xc0: ctor 1; reset 0 per iteration then 1 (0x004adde2)
    int32_t buildRotationDir;          // +0xc4: cleared by reset (0x004ade8f)
    int32_t fieldc8;                   // +0xc8: cleared by reset (0x004adea1); 0x004af6f0
                                       // writes 2 = framing-enemy, 1 = returning
    float combatZoomDist_cc;           // +0xcc: FSTP at 0x004af7f7 = maxDist*[0x00589a14]+[0x00589a18]
    int32_t fieldd0;                   // +0xd0: reset to 1 (0x004ade7d)
    int32_t fieldd4;                   // +0xd4: reset to 1 (0x004aded4; ctor 1 at 0x004ade4c)
    uint8_t pad_0d8[4];
    int32_t fielddc;                   // +0xdc: reset to 1 (0x004adeb0)
    int32_t fielde0;                   // +0xe0: cleared by reset (0x004adeb6)
    int32_t fielde4;                   // +0xe4: cleared by reset (0x004adebc)
    int32_t avoidPlayer_e8;            // +0xe8: player obstacle-avoidance toggle: gates the
                                       //   CFortress_UpdateObstacleAvoidanceSteering(1,1,1) in CFortress_ProcessControl-
                                       //   Inputs 0x00432f2e (asm s103); toggled with sound cues
                                       //   0xa7/0xa8 in menu.cpp:849; cleared by reset (0x004adec2)
    int32_t fieldec;                   // +0xec: cleared by reset (0x004adeda)
    // +0xf0..0xfb is the sub-object window initialised/closed via 0x00405950 /
    // 0x00405980 with ECX = this+0xf0 (0x004addb6, 0x004ade5a); it ends the object at
    // 0xfc. Named dword views (all reads/writes at these slots seen in
    // CCameraController_UpdateAndApplyMatrices 0x004ae220 asm, I76 session):
    // +0xf0 = next net-interest send time (DWORD, timeGetTime compare 0x004af567,
    // rescheduled 0x004af580 / 0x004af594); +0xf4 = full-update countdown (DEC/test
    // 0x004af5a8..af, reload from cfg+0x04 at 0x004af5bc); +0xf8 = pointer to a
    // 5-dword net-interest config ([+0x00] resend interval ms read 0x004af575,
    // [+0x04] full-update period, [+0x08]/[+0x0c]/[+0x10] squared-distance tiers
    // compared 0x004af609/22/3b).
    uint32_t netNextSendMs_f0;
    int32_t  netFullUpdateTick_f4;
    void    *netInterestCfg_f8;
};

// CEditorPlacedObject: world-editor placed object. Six layer lists at 0x0058ad74 + layer*0x50
// (index table read at 0x0044fdbf/0x0044fddb), objects singly linked through +0x000;
// +0x158 is a "links to this object" back-reference compared at 0x0044fd90
// (FindObjectLinkingToThis, called from SetWorldObjectRegister regs 0x19/0x1a 0x004b4060).
// M053/M056/M105 reply views disagree about the rest (pos +0x14, saveId +0x164, label +0x17c
// for M105a/b; those 0x004c3xxx sites proved to be the projectile save writer) - the interior
// stays padding until a later milestone names it from asm.
// Template record a placed object points to at +0x1d0. Fields are the ones the
// Mission_Restart reset walk (0x004e497a..0x004e4a3b) copies back into the object
// (float at +0x04, sign-extended byte at +0x08, four dwords from +0x0c).
struct CEditorObjectTemplate {
    uint8_t pad_00[4];
    float f04;                         // 0x04: copied to object +0x16c AND +0x170
    int8_t b08;                        // 0x08: MOVSX-ed to object +0x174
    uint8_t pad_09[3];
    uint32_t dw0c[4];                  // 0x0c..0x18: copied to object +0x19c..+0x1a8
};

struct CEditorPlacedObject {
    union {
        CEditorPlacedObject *next;         // +0x000: layer list link (walked at 0x0044fd98)
        CEditorPlacedObject *m_pNext;
    };
    void *prev004;                     // 0x004: back link: 0x0044fc70 unlinks with
                                       //   [prev]=next / [next+4]=prev (0x0044fd1e..0x0044fd32)
    void *activeHead008;               // 0x008: address of the owning active-list head;
                                       //   0x0044f3b0 links the object there (0x0044f3d0..dc)
    void *freeHead00c;                 // 0x00c: address of the owning free-list head; 0x0044fc70
                                       //   pushes the object there (0x0044fd35..0x0044fd41)
    void *uiNode010;                   // 0x010: back-pointer to this object's
                                       //   CUiWorldObjectNode (src/game/world.cpp);
                                       //   stored by CUiWorldObjectNode_ctor
                                       //   0x00484d80 (MOV [EAX+0x10],ESI 00484da5)
    union {
        struct {
            float posWorldX14;         // 0x14..0x1c: world position - the x/y/z operands of
            float posWorldY18;         //   script opcode 0x84 (0x004b37a7 / 0x004b37a4 /
            float posWorldZ1c;         //   0x004b3794, session 151) and the point operand of
                                       //   opcode 0x7e (ADD EDX,0x14 at 0x004b357b)
        };
        float m_vPos[3];
    };
    union {
        struct {
            float rot20;               // 0x020: first Euler angle; the 12-byte rotation
                                       //   group 0x020..0x2c is copied wholesale by
                                       //   EditorObject_CopyPropertyToSelectedObjects mode 3
                                       //   (LEA 0x00459fdb, three MOV dwords 0x00459fe3-ff0)
            float yaw24;               // 0x024: placement yaw; script property 0xbe getter
                                       // FLD [ESI+0x24] (0x004b88fb, session 158)
            float rot28;               // 0x028: third Euler angle. The LOS blockers in
                                       //   WorldEditor_RenderCursorNearestWaypoints read the
                                       //   SAME slot as a collision-object pointer (0x0045b71e)
        };
        float m_vRot[3];
    };
    union {
        float scale2c[3];              // 0x02c..0x37: scale; copied in mode 2 (0x00459fc5-7d2)
                                       //   and fed as the scale argument at 0x0045a00a
        float m_vScale[3];
    };
    union {
        int32_t drawPos38[2];          // 0x038/0x03c: 2D draw x/z (MOV [EAX+0x38]/[+0x3c] at
                                       //   0x0045b8e3/0x0045b8e7, pushed to the draw fns)
        struct {
            int32_t m_nScreenX;
            int32_t m_nScreenY;
        };
    };
    union {
        uint8_t pad_040[4];
        int32_t screenZ40;             // 0x040: projected screen Z (0x00454f6e, 0x004577cb)
        int32_t m_nScreenZ;
    };
    union {
        uint32_t team44;               // 0x044: team (dword copy in mode 0, 0x00459f9b/9f9e)
        int32_t m_nColorIndex;
    };
    union {
        uint32_t flags48;              // 0x048: bit0 = selected/active in the editor commands
        uint32_t m_uEditorFlags;
    };
    union {
        uint8_t pad_04c[4];
        int32_t onScreen4c;            // 0x04c: 1 if screenZ > 0 (0x00454c50, 0x004577b8)
        int32_t m_bIsOnScreen;
    };
    union {
        uint8_t mat50[0x40];           // 0x050..0x8f: world matrix; the out argument of
                                       //   Euler_NonUniformScaleZXY at 0x0045a00e and read
                                       //   by CEditorPlacedObject_RebuildWorldCollisionAndTerrain
                                       //   (LEA EDX,[ESI+0x50] at 0x0044f621)
        struct {
            float m_modelMatrix[12];
            float m_matTranslationX;
            float m_matTranslationY;
            float m_matTranslationZ;
            float m_matTranslationW;
        };
    };
    int32_t field090;                  // 0x090: zeroed by the 0x004e4940 reset
    uint8_t pad_094[0xd4 - 0x94];
    uint8_t flag0d4;                   // 0x0d4: zeroed by the 0x004e4940 reset
    uint8_t flag0d5;                   // 0x0d5: zeroed by the 0x004e4940 reset
    uint8_t pad_0d6[2];
    int32_t field0d8;                  // 0x0d8: zeroed by the 0x004e4940 reset
    int32_t field0dc;                  // 0x0dc: zeroed by the 0x004e4940 reset
    union {
        uint32_t dw0e0;                // 0x0e0: xf column-3 x (translation x); copied by
        void *m_pModelData;
    };
    uint32_t clear0e4[0x11];           // 0x0e4..0x127: 17 dwords zeroed by the 0x004e4940
                                       // reset (REP STOSD)
    void *subObj128;                   // 0x128: owned object deleted through vtable slot 0
                                       //   with arg 1 (0x0044fcca..0x0044fce0, 0x00459975)
    uint32_t dw12c[3];                 // 0x12c..0x137: zeroed in the 0x00459150 template
    int32_t i138;                      // 0x138: -1 in the 0x00459150 template (0x004591f7)
    void *heap13c;                     // 0x13c: freed (0x00523220) by the template dtor 0x00459991
    uint32_t dw140[2];                 // 0x140/0x144: zeroed in the template
    void *heap148;                     // 0x148: freed by the template dtor 0x0045999e
    int32_t pendingDelete14c;          // 0x14c: set to 1 by 0x00457a80 (move), purged by 0x00457fb0
    union {
        int32_t value150;               // 0x150: compared between selected objects by
                                       //   EditorObject_LinkSelectedSameTypeObjects (0x00459e5e
                                       //   family) and read by CEditorPlacedObject_RebuildWorld-
                                       //   CollisionAndTerrain (early-out for 1/3/5 at 0x0044f5ba);
                                       //   the M105 replies call it "layer"
        int32_t m_nLayerIndex;
    };
    union {
        int32_t record154;                 // 0x154: index into the 28-byte records at 0x0058b194
        int32_t m_nModelTypeIndex;
    };
    union {
        CEditorPlacedObject *linkedObject; // +0x158: object this one links to (0x0044fd90)
        CEditorPlacedObject *m_pLinkedObject;
    };
    CEditorPlacedObject *clone15c;     // 0x15c: copy made by 0x00457a80/0x00457c80 (link remap)
    int32_t fileIndex160;              // 0x160: record index in the .lyr file (0x00458d75 writer,
                                       //   0x00459504 loader, link resolve 0x00459548)
    int32_t saveId164;                 // 0x164: save-record id; assigned by
                                       // CSaveGameManager_AssignSequentialSaveIds 0x004beb1b,
                                       // read again at 0x004bec23 for the header copy (s174)
    uint32_t value168;                 // 0x168: table value re-read by the 0x004e4940 reset
    float f16c;                        // 0x16c: = template->f04
    float f170;                        // 0x170: = template->f04
    int32_t i174;                      // 0x174: = (int32_t)template->b08
    uint32_t revealBitIdx178;          // 0x178: bit index used by script opcodes 0x79/0x7b:
                                       // MOV EAX,[EAX+0x178]; MOV ECX,[EAX*4+0x00558ef8]
                                       // (0x004b346d / 0x004b34da, session 151)
    union {
        struct {
            char szName17c[0x20];                  // 0x17c..0x19c: object name string.
            uint32_t dw19c[4];                 // 0x19c..0x1a8: = template->dw0c[0..3]
        };
        char m_szName[0x30];
    };
    union {
        void *collision1ac;                // 0x1ac: collision object (deleted via vtable slot 0,
                                           //   0x0044f5aa..0x0044f5c0)
        void *m_pWorldCollisionObj;
    };
    uint32_t custom1b0[8];             // 0x1b0..0x1cf: copied to/from the .lyr record +0x54
                                       //   (0x00458f0f..0x00458f2d, 0x004594b5..0x004594d4)
    CEditorObjectTemplate *template1d0;// 0x1d0: template record (read every 0x004e4940 reset)
};
#pragma pack(pop)

static_assert(offsetof(CFortressComponent, localPos) == 0x00, "localPos");
static_assert(offsetof(CFortressComponent, localMatrix) == 0x48, "localMatrix");
static_assert(offsetof(CFortressComponent, parentMatrix) == 0x88, "parentMatrix");
static_assert(offsetof(CFortressComponent, model) == 0xd8, "model");
static_assert(offsetof(CFortressComponent, animChannel) == 0xdc, "animChannel");
static_assert(offsetof(CFortressComponent, selectionFlags) == 0x15c, "selectionFlags");
static_assert(offsetof(CFortressComponent, targetQueue) == 0x160, "targetQueue");
static_assert(offsetof(CFortressComponent, gunnerSkill) == 0x184, "gunnerSkill");
static_assert(offsetof(CFortressComponent, powerTimer1a8) == 0x1a8, "powerTimer1a8");
static_assert(offsetof(CFortressComponent, pulseState1ac) == 0x1ac, "pulseState1ac");
static_assert(offsetof(CFortressComponent, behaviorTick) == 0x1b4, "behaviorTick");
static_assert(offsetof(CFortressComponent, slotData) == 0x1d4, "slotData");
static_assert(offsetof(CFortressComponent, slotBlock) == 0x1d8, "slotBlock");
static_assert(offsetof(CFortressComponent, curSlot) == 0x3d8, "curSlot");
static_assert(offsetof(CFortressComponent, fortress) == 0x3f0, "fortress");
static_assert(offsetof(CFortressComponent, placement5c8) == 0x5c8, "placement5c8");
static_assert(offsetof(CFortressComponent, obj120) == 0x120 &&
              offsetof(CFortressComponent, buf134) == 0x134 &&
              offsetof(CFortressComponent, buf13c) == 0x13c &&
              offsetof(CFortressComponent, tiles53c) == 0x53c &&
              offsetof(CFortressComponent, tiles540) == 0x540 &&
              offsetof(CFortressComponent, buf620) == 0x620 &&
              offsetof(CFortressComponent, netId628) == 0x628, "CFortressComponent dtor fields");
static_assert(offsetof(CFortressComponent, ownerFortress) == 0x3f4, "ownerFortress");
static_assert(offsetof(CFortressComponent, ownerPlayer) == 0x3f9, "ownerPlayer");
static_assert(offsetof(CFortressComponent, target) == 0x410, "comp target");
static_assert(offsetof(CFortressComponent, altTarget424) == 0x424, "comp altTarget");
static_assert(offsetof(CFortressComponent, stateFlags) == 0x438, "stateFlags");
static_assert(offsetof(CFortressComponent, aimMatrixValid) == 0x44c, "aimMatrixValid");
static_assert(offsetof(CFortressComponent, matLocal) == 0x450, "matLocal");
static_assert(offsetof(CFortressComponent, matWorld) == 0x490, "matWorld");
static_assert(offsetof(CFortressComponent, matScreen) == 0x4d0, "matScreen");
static_assert(offsetof(CFortressComponent, screenPos) == 0x510, "screenPos");
static_assert(offsetof(CFortressComponent, screenPosValid) == 0x51c, "screenPosValid");
static_assert(offsetof(CFortressComponent, specialFlags) == 0x520, "specialFlags");
static_assert(offsetof(CFortressComponent, stepCounter) == 0x524, "stepCounter");
static_assert(offsetof(CFortressComponent, conduits544) == 0x544, "conduits544");
static_assert(offsetof(CFortressComponent, powerGroup548) == 0x548, "comp powerGroup548");
static_assert(offsetof(CFortressComponent, powerGen56c) == 0x56c, "comp powerGen56c");
static_assert(offsetof(CFortressComponent, maxBatteryDrain570) == 0x570, "comp maxBattery570");
static_assert(offsetof(CFortressComponent, def) == 0x54c, "def");
static_assert(offsetof(CFortressComponent, energy) == 0x558, "energy");
static_assert(offsetof(CFortressComponent, abilityDrain) == 0x57c, "abilityDrain");
static_assert(offsetof(CFortressComponent, shotEnergy) == 0x598, "shotEnergy");
static_assert(offsetof(CFortressComponent, accuracy5bc) == 0x5bc, "accuracy5bc");
static_assert(offsetof(CFortressComponent, placementAngle) == 0x5c4, "placementAngle");
static_assert(offsetof(CFortressComponent, gridX) == 0x5cc, "gridX");
static_assert(offsetof(CFortressComponent, gridZ) == 0x5d0, "gridZ");
static_assert(offsetof(CFortressComponent, isAuthority) == 0x624, "isAuthority");
static_assert(offsetof(CFortressComponent, pNetParams) == 0x69c, "comp pNetParams");
static_assert(offsetof(CFortressComponent, i150) == 0x150, "comp i150");
static_assert(offsetof(CFortressComponent, i154) == 0x154, "comp i154");
static_assert(offsetof(CFortressComponent, i180) == 0x180, "comp i180");
static_assert(offsetof(CFortressComponent, i190) == 0x190, "comp i190");
static_assert(offsetof(CFortressComponent, i194) == 0x194, "comp i194");
static_assert(offsetof(CFortressComponent, curHealth550) == 0x550, "comp health");
static_assert(offsetof(CFortressComponent, firstDamagedMs448) == 0x448, "comp 448");
static_assert(offsetof(CFortressComponent, bonusPower528) == 0x528, "comp 528");
static_assert(offsetof(CFortressComponent, f52c) == 0x52c, "comp f52c");
static_assert(offsetof(CFortressComponent, f538) == 0x538, "comp f538");
static_assert(offsetof(CFortressComponent, powerPriority5c0) == 0x5c0, "comp powerPriority5c0");
static_assert(offsetof(CComponentDef, name8) == 0x08, "def name8");
static_assert(offsetof(CComponentDef, fSize0c) == 0x0c, "def size");
static_assert(offsetof(CComponentDef, armorMults5c) == 0x5c, "def armor mults");
static_assert(offsetof(CComponentDef, damageScale58) == 0x58, "def damage scale");
static_assert(offsetof(CComponentDef, cost10) == 0x10, "def cost10");
static_assert(offsetof(CComponentDef, cost14) == 0x14, "def cost14");
static_assert(offsetof(CComponentDef, cost18) == 0x18, "def cost18");
static_assert(offsetof(CFortressComponent, localYaw10) == 0x10, "comp yaw10");
static_assert(offsetof(CFortressComponent, i5d4) == 0x5d4, "comp 5d4");
static_assert(offsetof(CEditorPlacedObject, yaw24) == 0x24, "eo yaw24");
static_assert(offsetof(CComponentDef, maxHealth28) == 0x28, "def maxHealth");
static_assert(offsetof(CComponentDef, energyFactorF0) == 0xf0, "def energyF0");
static_assert(offsetof(CComponentDef, energyFactorFC) == 0xfc, "def energyFC");
static_assert(offsetof(CFortress, next) == 0x000, "fort next");
static_assert(offsetof(CFortress, flags10) == 0x10, "fort flags10");
static_assert(offsetof(CFortress, flags) == 0x14, "fort flags");
static_assert(offsetof(CFortress, hud18) == 0x18, "fort hud18");
static_assert(offsetof(CFortress, fortIndex24) == 0x24, "fort fortIndex24");
static_assert(offsetof(CFortress, entityId28) == 0x28, "fort entityId28");
static_assert(offsetof(CFortressComponent, pad_3f8) == 0x3f8, "comp 3f8");
static_assert(offsetof(CFortressComponent, lastHitTime3fc) == 0x3fc, "comp 3fc");
static_assert(offsetof(CFortress, projList0d4) == 0xd4, "fort projList0d4");
static_assert(offsetof(CFortress, boundaryRadius_c4) == 0xc4, "fort boundaryRadius");
static_assert(offsetof(CFortressComponent, saveId14c) == 0x14c, "comp saveId14c");
static_assert(offsetof(CFortressComponent, powerGridIdx1b0) == 0x1b0, "comp gridIdx");
static_assert(offsetof(CEditorPlacedObject, saveId164) == 0x164, "obj saveId164");
static_assert(offsetof(CFortress, matrix) == 0x2c, "fort matrix");
static_assert(offsetof(CFortress, ownerId) == 0x12d, "fort ownerId");
static_assert(offsetof(CFortress, guided) == 0x1b4, "fort guided");
static_assert(offsetof(CFortress, guidedCount) == 0x1d4, "fort guidedCount");
static_assert(offsetof(CFortress, posX) == 0x1fc, "fort posX");
static_assert(offsetof(CFortress, posZ) == 0x200, "fort posZ");
static_assert(offsetof(CFortress, heading) == 0x20c, "fort heading");
static_assert(offsetof(CFortress, tiltPitch224) == 0x224, "fort tilt pitch");
static_assert(offsetof(CFortress, tiltRoll228) == 0x228, "fort tilt roll");
static_assert(offsetof(CFortress, tiltTargetPitch22c) == 0x22c, "fort tilt target pitch");
static_assert(offsetof(CFortress, tiltTargetRoll230) == 0x230, "fort tilt target roll");
static_assert(offsetof(CFortress, f220) == 0x220, "fort f220");
static_assert(offsetof(CFortress, f244) == 0x244, "fort f244");
static_assert(offsetof(CFortress, f250) == 0x250, "fort f250");
static_assert(offsetof(CFortress, posY) == 0x294, "fort posY");
static_assert(offsetof(CFortress, team) == 0x2a0, "fort team");
static_assert(offsetof(CFortress, buildActive2a4) == 0x2a4, "fort buildActive2a4");
static_assert(offsetof(CFortress, flags2e0) == 0x2e0, "fort flags2e0");
static_assert(offsetof(CFortress, f42c) == 0x42c, "fort f42c");
static_assert(offsetof(CFortress, f430) == 0x430, "fort f430");
static_assert(offsetof(CFortress, attract) == 0x1c10, "fort attract");
static_assert(offsetof(CFortress, field1c14) == 0x1c14, "fort field1c14");
static_assert(offsetof(CFortress, radius) == 0x1c18, "fort radius");
static_assert(offsetof(CFortress, boundingRadiusSq_1c24) == 0x1c24, "fort 1c24");
static_assert(offsetof(CFortress, primaryFortress) == 0x1c38, "fort primary");
static_assert(offsetof(CFortress, floatstone) == 0x1d70, "fort floatstone");
static_assert(offsetof(CFortress, techLevel_1d74) == 0x1d74, "fort 1d74");
static_assert(offsetof(CFortress, race_1d78) == 0x1d78, "fort 1d78");
static_assert(offsetof(CFortress, flags1d7c) == 0x1d7c, "fort flags1d7c");
static_assert(offsetof(CFortress, selectedCount1b30) == 0x1b30, "fort selcount");
static_assert(offsetof(CFortress, regBlock1b34) == 0x1b34, "fort regBlock");
static_assert(offsetof(CFortress, scriptDirty1b60) == 0x1b60, "fort 1b60");
static_assert(offsetof(CFortress, scriptDirty1b64) == 0x1b64, "fort 1b64");
static_assert(offsetof(CFortress, field1c00) == 0x1c00, "fort 1c00");
static_assert(offsetof(CFortress, scriptVelCmd2a8) == 0x2a8, "fort 2a8");
static_assert(offsetof(CFortress, scriptAccelCmd2b4) == 0x2b4, "fort 2b4");
static_assert(offsetof(CFortress, scriptTurnLimit1b5c) == 0x1b5c, "fort 1b5c");
static_assert(offsetof(CFortress, b12c) == 0x12c, "fort b12c");
static_assert(offsetof(CFortress, i174) == 0x174, "fort i174");
static_assert(offsetof(CFortress, i1f4) == 0x1f4, "fort i1f4");
static_assert(offsetof(CFortress, prevPosX204) == 0x204, "fort prevPosX");
static_assert(offsetof(CFortress, prevPosZ208) == 0x208, "fort prevPosZ");
static_assert(offsetof(CFortress, prevHeading210) == 0x210, "fort prevHeading");
static_assert(offsetof(CFortress, f218) == 0x218, "fort f218");
static_assert(offsetof(CFortress, velX23c) == 0x23c, "fort velX");
static_assert(offsetof(CFortress, velZ240) == 0x240, "fort velZ");
static_assert(offsetof(CFortress, timer310) == 0x310, "fort timer310");
static_assert(offsetof(CFortress, timer314) == 0x314, "fort timer314");
static_assert(offsetof(CFortress, i514) == 0x514, "fort i514");
static_assert(offsetof(CFortress, scriptF1b38) == 0x1b38, "fort 1b38");
static_assert(offsetof(CFortress, scriptF1b58) == 0x1b58, "fort 1b58");
static_assert(offsetof(CFortress, scriptF1b88) == 0x1b88, "fort 1b88");
static_assert(offsetof(CFortress, scriptI1ba8) == 0x1ba8, "fort 1ba8");
static_assert(offsetof(CFortress, scriptI1bac) == 0x1bac, "fort 1bac");
static_assert(offsetof(CFortress, scriptI1bb0) == 0x1bb0, "fort 1bb0");
static_assert(offsetof(CFortress, sum4dc) == 0x4dc, "fort 4dc");
static_assert(offsetof(CFortress, sum4f8) == 0x4f8, "fort 4f8");
static_assert(offsetof(CFortress, sum4fc) == 0x4fc, "fort 4fc");
static_assert(offsetof(CFortress, sum500) == 0x500, "fort 500");
static_assert(offsetof(CFortress, f4704) == 0x4704, "fort 4704");
static_assert(offsetof(CFortress, queueCount528) == 0x528, "fort 528");
static_assert(offsetof(CFortress, queue530) == 0x530, "fort 530");
static_assert(offsetof(CFortress, scriptF1ba4) == 0x1ba4, "fort 1ba4");
static_assert(offsetof(CFortress, aiTargetType1bc4) == 0x1bc4, "fort 1bc4");
static_assert(offsetof(CFortress, i1be4) == 0x1be4, "fort 1be4");
static_assert(offsetof(CFortress, f1bf8) == 0x1bf8, "fort 1bf8");
static_assert(offsetof(CFortress, componentCount) == 0x3d8c, "fort compcount");
static_assert(offsetof(CFortress, isActive) == 0x4700, "fort isActive");
static_assert(offsetof(CFortress, collSegWorldX0) == 0x4630, "fort 4630");
static_assert(offsetof(CFortress, collSegWorldZ1) == 0x463c, "fort 463c");
static_assert(offsetof(CFortress, collNormalX) == 0x4650, "fort 4650");
static_assert(offsetof(CFortress, collNormalZ) == 0x4654, "fort 4654");
static_assert(offsetof(CFortress, scriptAccelTime1b68) == 0x1b68, "fort 1b68");
static_assert(offsetof(CFortress, scriptAccelCmdSel1b6c) == 0x1b6c, "fort 1b6c");
static_assert(offsetof(CFortress, scriptManeuverGate1b74) == 0x1b74, "fort 1b74");
static_assert(offsetof(CFortress, scriptManeuverResult1b7c) == 0x1b7c, "fort 1b7c");
static_assert(offsetof(CFortress, scriptTargetVel1b80) == 0x1b80, "fort 1b80");
static_assert(offsetof(CFortress, scriptTargetHeading1b84) == 0x1b84, "fort 1b84");
static_assert(offsetof(CFortress, scriptAiPoint1be8) == 0x1be8, "fort 1be8");
static_assert(offsetof(CFortress, scriptAiHeading1bf4) == 0x1bf4, "fort 1bf4");
static_assert(offsetof(CFortress, scriptRevealMask1c04) == 0x1c04, "fort 1c04");
static_assert(offsetof(CFortress, accelRate25c) == 0x25c, "fort 25c");
static_assert(offsetof(CFortress, decelRate264) == 0x264, "fort 264");
static_assert(offsetof(CFortress, angAccel254) == 0x254, "fort 254");
static_assert(offsetof(CFortress, extAngAccel258) == 0x258, "fort 258");
static_assert(offsetof(CFortress, angDamp270) == 0x270, "fort 270");
static_assert(offsetof(CFortress, maxAngVel274) == 0x274, "fort 274");
static_assert(offsetof(CEditorPlacedObject, posWorldX14) == 0x14, "obj pos");
static_assert(offsetof(CEditorPlacedObject, posWorldZ1c) == 0x1c, "obj posZ");
static_assert(offsetof(CEditorPlacedObject, revealBitIdx178) == 0x178, "obj 178");
static_assert(offsetof(CEditorPlacedObject, szName17c) == 0x17c, "obj 17c");
static_assert(offsetof(CFortress, hexGrid) == 0x2d88, "fort hexGrid");
static_assert(offsetof(CFortress, componentCount) == 0x3d8c, "fort count");
static_assert(offsetof(CFortress, components3d90) == 0x3d90, "fort comps");
static_assert(offsetof(CFortress, isActive) == 0x4700, "fort active");
static_assert(offsetof(CFortress, netProxy) == 0x4728, "fort netProxy");
static_assert(offsetof(CFortress, nextSubId) == 0x472c, "fort nextSubId");
static_assert(offsetof(CFortress, subIdLimit) == 0x4730, "fort subIdLimit");
static_assert(offsetof(CFortress, hexFlags) == 0x5784, "fort hexFlags");
static_assert(offsetof(CFortress, hexFlags4784) == 0x4784, "fort hexFlags4784");
static_assert(offsetof(CFortress, hexHeights6784) == 0x6784, "fort hexHeights");
static_assert(offsetof(CFortress, localizedShields1d88) == 0x1d88, "fort localizedShields");
static_assert(offsetof(CFortress, histPos434) == 0x434 &&
              offsetof(CFortress, histYaw474) == 0x474 &&
              offsetof(CFortress, histRingIdx494) == 0x494, "fort history ring");
static_assert(offsetof(CFortress, hullVertsCount) == 0x3d98, "fort hull count");
static_assert(offsetof(CFortress, pHullLocalVerts) == 0x3d9c, "fort hull local");
static_assert(offsetof(CFortress, pHullWorldVerts) == 0x3da0, "fort hull world");
static_assert(offsetof(CFortress, boundsMinX) == 0x3dc0, "fort bounds min");
static_assert(offsetof(CFortress, boundsMaxZ) == 0x3dcc, "fort bounds max");
static_assert(offsetof(CFortress, hullActiveEdges) == 0x3de0, "fort hull edges");
static_assert(offsetof(CFortress, hullEdgeCount) == 0x45b0, "fort hull edge count");
static_assert(offsetof(CFortress, hullTransformed4680) == 0x4680, "fort hull valid");
static_assert(offsetof(CFortress, terrainImpactSpans) == 0x45b4 &&
              offsetof(CFortress, nTerrainImpactSpans) == 0x462c, "fort impact spans");
static_assert(offsetof(CFortress, sweptBox2_4684) == 0x4684, "fort swept box2");
static_assert(offsetof(CComponentDef, subType3e) == 0x3e, "def subType3e");
static_assert(offsetof(CComponentDef, radius) == 0x70, "def radius");
static_assert(offsetof(CComponentDef, speechIdE8) == 0xe8, "def speechIdE8");
static_assert(offsetof(CComponentDef, centre) == 0x74, "def centre");
static_assert(offsetof(CComponentDef, cornerOffset) == 0x80, "def cornerOffset");
static_assert(offsetof(CComponentDef, cornerMask) == 0xb0, "def cornerMask");
static_assert(offsetof(CComponentDef, angleOffset) == 0xdc, "def angleOffset");
static_assert(offsetof(CComponentDef, slotDesc) == 0x140, "def slotDesc");
static_assert(offsetof(CComponentDef, slotParams) == 0x14c, "def slotParams");
static_assert(offsetof(CComponentDef, aimParam1bc) == 0x1bc, "def aimParam1bc");
static_assert(offsetof(CComponentDef, rangeScale_e0) == 0xe0, "def rangeScale_e0");
static_assert(offsetof(CComponentDef, arcMin1c8) == 0x1c8 &&
              offsetof(CComponentDef, arcMax1d0) == 0x1d0 &&
              offsetof(CComponentDef, arcRange1d8) == 0x1d8, "def arc fields");
static_assert(offsetof(CComponentDef, maxRangeMul200) == 0x200, "def maxRangeMul200 I115 s143");
// The SzProbe<> trick (session 143) printed these sizes in an error and broke every TU that
// includes this header; kept as plain asserts of THIS header's sizes (they are what the
// self-test buffers in src/selftest/st_component.cpp are built from, not a claim measured
// against the original binary).
static_assert(sizeof(CFortressComponent) == 1696, "comp size as declared here");
static_assert(sizeof(CComponentDef) == 559, "def size as declared here");
static_assert(sizeof(CFortress) == 30600, "fort size as declared here");
static_assert(offsetof(CFortressComponent, aimSlewRate59c) == 0x59c, "comp aimSlewRate59c I115 s143");
static_assert(offsetof(CComponentDef, arcGroundFlag225) == 0x225 &&
              offsetof(CComponentDef, fireFnIndex) == 0x226, "def 225/226");
static_assert(offsetof(CFortressComponent, minRange5b4) == 0x5b4 &&
              offsetof(CFortressComponent, maxRange5b8) == 0x5b8, "comp range fields");
static_assert(offsetof(CFortressComponent, powered198) == 0x198 &&
              offsetof(CFortressComponent, weapon19c) == 0x19c, "comp power/weapon fields");
static_assert(offsetof(CFortress, weaponCount1c08) == 0x1c08 &&
              offsetof(CFortress, poweredWeaponCount1c0c) == 0x1c0c, "fort weapon tallies");

// CProjectileOrEffect: the M067-batch asserts carried over from the old projectile.h, plus
// the session-21 save-writer checks.
static_assert(sizeof(CProjectileOrEffect) == 0x22c, "CProjectileOrEffect");
static_assert(offsetof(CProjectileOrEffect, parentMatrix) == 0x50 && offsetof(CProjectileOrEffect, model) == 0xa0, "proj 1");
static_assert(offsetof(CProjectileOrEffect, anim) == 0xa4 && offsetof(CProjectileOrEffect, subObj) == 0xe8, "proj 2");
static_assert(offsetof(CProjectileOrEffect, buf0fc) == 0xfc && offsetof(CProjectileOrEffect, buf104) == 0x104, "proj 3");
static_assert(offsetof(CProjectileOrEffect, ownerId) == 0x10c && offsetof(CProjectileOrEffect, target) == 0x11c, "proj 4");
static_assert(offsetof(CProjectileOrEffect, source) == 0x130 && offsetof(CProjectileOrEffect, arch) == 0x144, "proj 5");
static_assert(offsetof(CProjectileOrEffect, vel) == 0x154 && offsetof(CProjectileOrEffect, pos) == 0x16c, "proj 6");
static_assert(offsetof(CProjectileOrEffect, gravity) == 0x17c && offsetof(CProjectileOrEffect, animStep) == 0x188, "proj 7");
static_assert(offsetof(CProjectileOrEffect, age) == 0x19c && offsetof(CProjectileOrEffect, matrixInit) == 0x1a8, "proj 8");
static_assert(offsetof(CProjectileOrEffect, damage) == 0x1bc && offsetof(CProjectileOrEffect, saveId1c8) == 0x1c8, "proj 9");
static_assert(offsetof(CProjectileOrEffect, cruiseStage) == 0x1cc, "proj 9b");
static_assert(offsetof(CProjectileOrEffect, terrCheckPos) == 0x1d4 && offsetof(CProjectileOrEffect, fortCheckPos) == 0x1ec, "proj 10");
static_assert(offsetof(CProjectileOrEffect, spawnTick) == 0x204 && offsetof(CProjectileOrEffect, mineCheckShift) == 0x210, "proj 11");
static_assert(offsetof(CProjectileOrEffect, isLocal) == 0x214 && offsetof(CProjectileOrEffect, netId) == 0x218, "proj 12");

static_assert(sizeof(CCameraController) == 0xfc, "CCameraController size (0x004be9dc divide-by-0xFC)");
static_assert(offsetof(CCameraController, targetFortress) == 0x00, "cam 0");
static_assert(offsetof(CCameraController, homeFortress) == 0x04, "cam 4");
static_assert(offsetof(CCameraController, yawOffset) == 0x08, "cam 8");
static_assert(offsetof(CCameraController, distance) == 0x0c, "cam c");
static_assert(offsetof(CCameraController, pitch) == 0x10, "cam 10");
static_assert(offsetof(CCameraController, headingHistory) == 0x50, "cam 50");
static_assert(offsetof(CCameraController, headingHistoryIdx) == 0x60, "cam 60");
static_assert(offsetof(CCameraController, targetWorldX_90) == 0x90, "cam 90");
static_assert(offsetof(CCameraController, targetWorldZ_94) == 0x94, "cam 94");
static_assert(offsetof(CCameraController, combatZoomDist_cc) == 0xcc, "cam cc");
static_assert(offsetof(CCameraController, buildSlotIds) == 0xa4, "cam a4");
static_assert(offsetof(CCameraController, activeBuildSlot) == 0xc0, "cam c0");
static_assert(offsetof(CCameraController, netNextSendMs_f0) == 0xf0, "cam f0");
static_assert(offsetof(CCameraController, eyeX_70) == 0x70, "cam 70");
static_assert(offsetof(CCameraController, eyeY_74) == 0x74, "cam 74");
static_assert(offsetof(CCameraController, eyeZ_78) == 0x78, "cam 78");
static_assert(offsetof(CCameraController, eulerPitch_7c) == 0x7c, "cam 7c");
static_assert(offsetof(CCameraController, eulerYaw_80) == 0x80, "cam 80");
static_assert(offsetof(CCameraController, lookAtX_64) == 0x64, "cam 64");
static_assert(offsetof(CCameraController, lookAtY_68) == 0x68, "cam 68");
static_assert(offsetof(CCameraController, lookAtZ_6c) == 0x6c, "cam 6c");
static_assert(offsetof(CCameraController, effectiveDistance_88) == 0x88, "cam 88");
static_assert(offsetof(CCameraController, effectivePitch_8c) == 0x8c, "cam 8c");

static_assert(offsetof(CEditorPlacedObject, next) == 0x000, "editor next");
static_assert(offsetof(CEditorPlacedObject, linkedObject) == 0x158, "editor linked (+0x158, 0x0044fd90)");
// Fields named in session 48 (M035 part 1: 0x004e4940 reset walk, 0x004e4c80 fire/hex/footprint
// blocks; every offset below seen as a load/store in decomp/strat_all.asm that session).
static_assert(offsetof(CFortress, field1f8) == 0x1f8, "fort 1f8");
static_assert(offsetof(CFortressComponent, unk554) == 0x554, "comp 554");
static_assert(offsetof(CFortressComponent, unk58c) == 0x58c, "comp 58c");
static_assert(offsetof(CFortressComponent, unk590) == 0x590, "comp 590");
static_assert(offsetof(CFortressComponent, i43c) == 0x43c, "comp 43c");
static_assert(offsetof(CFortressComponent, energySum578) == 0x578, "comp 578");
static_assert(offsetof(CFortressComponent, barScale5f4) == 0x5f4, "comp 5f4");
static_assert(offsetof(CFortressComponent, barScale5f8) == 0x5f8, "comp 5f8");
static_assert(offsetof(CFortressComponent, absorbing5e0) == 0x5e0, "comp 5e0");
static_assert(offsetof(CFortressComponent, hitFlag5e4) == 0x5e4, "comp 5e4");
static_assert(offsetof(CFortressComponent, shieldCapMult5e8) == 0x5e8, "comp 5e8");
static_assert(offsetof(CComponentDef, flags0e4) == 0x0e4, "def 0e4");
static_assert(offsetof(CComponentDef, energyGate1b4) == 0x1b4, "def 1b4");
static_assert(offsetof(CComponentDef, fireData214) == 0x214, "def 214");
static_assert(offsetof(CComponentDef, fireFnIndex) == 0x226, "def 226");
static_assert(offsetof(CComponentDef, fireFnArg) == 0x227, "def 227");
static_assert(offsetof(CCameraController, footprintIndex_a0) == 0x0a0, "cam a0");
static_assert(offsetof(CEditorObjectTemplate, f04) == 0x04, "tpl 04");
static_assert(offsetof(CEditorObjectTemplate, b08) == 0x08, "tpl 08");
static_assert(offsetof(CEditorObjectTemplate, dw0c) == 0x0c, "tpl 0c");
static_assert(offsetof(CEditorPlacedObject, field090) == 0x090, "eo 090");
static_assert(offsetof(CEditorPlacedObject, flag0d4) == 0x0d4, "eo 0d4");
static_assert(offsetof(CEditorPlacedObject, flag0d5) == 0x0d5, "eo 0d5");
static_assert(offsetof(CEditorPlacedObject, field0d8) == 0x0d8, "eo 0d8");
static_assert(offsetof(CEditorPlacedObject, field0dc) == 0x0dc, "eo 0dc");
static_assert(offsetof(CEditorPlacedObject, clear0e4) == 0x0e4, "eo 0e4");
static_assert(offsetof(CEditorPlacedObject, record154) == 0x154, "eo 154");
static_assert(offsetof(CEditorPlacedObject, rot20) == 0x020, "eo rot20");
static_assert(offsetof(CEditorPlacedObject, rot28) == 0x028, "eo rot28");
static_assert(offsetof(CEditorPlacedObject, scale2c) == 0x02c, "eo scale2c");
static_assert(offsetof(CEditorPlacedObject, drawPos38) == 0x038, "eo drawPos38");
static_assert(offsetof(CEditorPlacedObject, team44) == 0x044, "eo team44");
static_assert(offsetof(CEditorPlacedObject, flags48) == 0x048, "eo flags48");
static_assert(offsetof(CEditorPlacedObject, mat50) == 0x050, "eo mat50");
static_assert(offsetof(CEditorPlacedObject, dw0e0) == 0x0e0, "eo dw0e0");
static_assert(offsetof(CEditorPlacedObject, value150) == 0x150, "eo value150");
static_assert(offsetof(CEditorPlacedObject, value168) == 0x168, "eo 168");
static_assert(offsetof(CEditorPlacedObject, f16c) == 0x16c, "eo 16c");
static_assert(offsetof(CEditorPlacedObject, f170) == 0x170, "eo 170");
static_assert(offsetof(CEditorPlacedObject, i174) == 0x174, "eo 174");
static_assert(offsetof(CEditorPlacedObject, dw19c) == 0x19c, "eo 19c");
static_assert(offsetof(CEditorPlacedObject, template1d0) == 0x1d0, "eo 1d0");

// ---------------------------------------------------------------------------------------
// Pure helpers (no game state), shared by component.cpp and tests/unit_tests.cpp.
// ---------------------------------------------------------------------------------------

// MSVC __ftol (0x005283d0): truncating x87 FISTP to a 64-bit integer, low dword returned.
// (int)(long long) reproduces that, including the out-of-int-range results.
static inline int32_t Comp_Ftol(long double v)
{
    return (int32_t)(long long)v;
}

// Sensor class used by the sensor-driven behaviours (jump tables 0x0044a47c / 0x0044a4d8 /
// 0x0044a854, all three identical): 0 = sensor value is unused, 1 = unused too but a
// different net encoding, 2 = evaluate the sensor (0x0044dee0). Indices above 22 also give 2.
static inline int Comp_SensorClass(int32_t sensor)
{
    if ((uint32_t)sensor > 22)
        return 2;
    switch (sensor) {
    case 7: case 8:
        return 2;
    case 5: case 6: case 11: case 12: case 13: case 14: case 21: case 22:
        return 1;
    default:
        return 0;
    }
}

// 0x00445110 body: remove `item` from an 8-entry queue, shifting the tail down and clearing
// the last entry. The index does not advance after a removal (the shifted-in entry is
// re-checked), so removing NULL from a queue whose tail is NULL never terminates - kept.
static inline void Comp_QueueRemove(void **q, void *item)
{
    int i = 0;
    while (i < 8) {
        if (q[i] == item) {
            if (i < 7) {
                for (int n = 7 - i, k = i; n != 0; --n, ++k)
                    q[k] = q[k + 1];
            }
            q[7] = 0;
        } else {
            ++i;
        }
    }
}

// 0x00445160 body: push `item` at the front, dropping entry 7.
static inline void Comp_QueuePushFront(void **q, void *item)
{
    for (int k = 7; k != 0; --k)
        q[k] = q[k - 1];
    q[0] = item;
}

// 0x00445230 tail: grow a screen rect {x0, y0, x1, y1} to at least 14x14 px around its
// centre (the odd pixel goes to the bottom/right) and return min(height, width).
static inline int Comp_EnforceMinBox(int32_t *rect)
{
    int h = rect[3] - rect[1];
    if (h < 14) {
        int a = (14 - h) >> 1;
        int b = (14 - h) - a;
        rect[1] = rect[1] - a;
        rect[3] = rect[3] + b;
        h = rect[3] - rect[1];
    }
    int w = rect[2] - rect[0];
    if (w < 14) {
        int a = (14 - w) >> 1;
        int b = (14 - w) - a;
        rect[0] = rect[0] - a;
        rect[2] = rect[2] + b;
        w = rect[2] - rect[0];
    }
    return (h >= w) ? w : h;
}

// 0x0044b5b0: wrap a sweep fraction into [0, 1] the way the original does: subtract 1.0
// while > 1.0, then add 1.0 (subtract -1.0) while !(x >= 0.0). A NaN never leaves the second
// loop (kept, as in the original).
static inline float Comp_WrapUnit(float x)
{
    while (x > 1.0f)
        x = x - 1.0f;
    while (!(x >= 0.0f))
        x = x - (-1.0f);
    return x;
}
