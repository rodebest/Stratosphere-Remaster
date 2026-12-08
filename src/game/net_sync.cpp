// Stratosphere rebuild - M112: CNetWorldSyncManager net entity proxies / delayed packets.
// Chunk 1/11 (I61): Ehvec array destructor 0x004011a0, manager Ctor 0x004011e0,
// Dtor 0x00401350, FlushInitialSpawns 0x00401420, CreateEntityProxy 0x00401600,
// HandleIncomingPacket 0x00401700. Prepared by AI Studio (P112a/P112b), landed with the
// repo's canonical container member names from src/game/containers.h.
// Chunk 2/11 (I61): CNetDelayedEvent_CopyPayloadByOpcode 0x00401930,
// CNetWorldSyncManager_SendSpawnPacket_1C 0x00401c70, NetOpcode_GetWireByte 0x00401d60,
// DoublyLinkedList_UnlinkNode 0x00401d80, CFreeListPool_Grow_0x114 0x00401dd0
// (prepared by AI Studio P112c_prep).
// Chunk 3/11 (I61): CFreeListPool_Grow_0x134 0x00401f30, CNetEntityProxy_Ctor 0x00402230,
// CNetEntityProxy_BindEntity 0x004022b0, CNetEntityProxy_SendOpcode_1D 0x004022d0,
// CNetEntityProxy_ResetCoalesceState 0x004023e0, CNetEntityProxy_SendTileFlag_1F
// 0x00402400, CNetEntityProxy_FlushCoalesceBuffer 0x004024a0 (P112d_prep).
// Chunk 4/11 (I61, LAST): CNetEntityProxy_AppendCoalescedPair_1E 0x00402500,
// SendOpcode_20 0x004025b0, SendSpawnSubObject_21 0x00402690,
// WriteHeaderIdAndSeq 0x004027c0, SendSubObjectAction_22 0x004027f0,
// SendSubObjectState_23 0x004028f0, SendTargetedWeaponPacket 0x004029f0
// (P112e_prep / P112f_prep).
// I62 chunk 1/? (M113, P113a_prep / P113b_prep): CNetEntityProxy_SendUnsequencedEffect_28
// 0x00402ab0, SendSequencedEffect_30 0x00402b60, SendDestroySubObject_31 0x00402c70,
// SendPeerAction_29 0x00402d60, SendPeerBuildTile_2A 0x00402df0,
// SendEntityDisconnect_2B 0x00402ea0, CNetEntityProxy_QueueOrExecutePacket 0x00402f80.
//
// NOTE: mpsetup.h's CNetWorldSyncManager field hypotheses (+0x00 pSession, +0x24
// bSessionLocked) CONFLICT with the M112 layout used here (+0x00 bSpawnsFlushed,
// +0x24 eventGrowCount, +0x2c/+0x30 event list head/tail). All bodies below address the
// object through raw byte offsets, so the conflict cannot corrupt this code; the owning
// milestone merge must resolve which layout is right (see RE_NOTES session 310).
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h> // I64 chunk 2: fmodl/fmodf in CGameEntity_InterpolateNetTransform
#include "../core/re.h"
#include "x87.h"
#include "component.h" // CFortressComponent (SendSpawnSubObject_21 / _22 / _23 params)
#include "containers.h"
#include "mpsetup.h"
#include "shared_structs.h" // H2 (session 185): CNetChatManager, NetCommandNode, NetSlabVector, CNetCommandQueue
#include "../data/globals.h"

// SNetDelayedEvent (0x114): mpsetup.h (one definition, work log 11.61).

// 0x20-byte parameter block for CFortress_InitFromSpawn (0x0042cf50): the same shape
// FlushInitialSpawns/HandleIncomingPacket build on the stack. Field semantics belong to
// the fortress milestone; names stay neutral (RE_NOTES session 310 flag: menu.cpp's
// CFortress_InitFromSpawn declares these args "float,int").
struct SpawnParams {
    const char *name;       // +0x00
    uint32_t field_04;      // +0x04
    uint32_t field_08;      // +0x08
    uint32_t field_0C;      // +0x0C
    uint32_t field_10;      // +0x10
    uint32_t field_14;      // +0x14
    uint8_t field_18;       // +0x18
    uint8_t pad_19[3];      // +0x19..+0x1B
    const char *subname;    // +0x1C
};
static_assert(sizeof(SpawnParams) == 0x20, "SpawnParams size");
static_assert(offsetof(SpawnParams, field_18) == 0x18, "SpawnParams::field_18");
static_assert(offsetof(SpawnParams, subname) == 0x1C, "SpawnParams::subname");

struct CGameEntity; // opaque: layout owned by a later milestone

// CNetEntityProxy (0x134): mpsetup.h (one definition, work log 11.61).

// CNetSessionGlobal (net session facade behind [0x00574644]): ONE definition in
// src/game/shared_structs.h (H2, session 186; layout notes and the +0x50 refutation
// live there).

// Hash table embedded in the session facade: CHashTable_FindValueByKey is called with
// ECX = facade + 0x38 and reads the header at ECX+0x0C/0x10/0x14 (exe bytes at 0x004035f0:
// 56 8b 74 24 08 85 f6 74 34 8b 41 14 85 c0 74 06 = PUSH ESI; MOV ESI,[ESP+8]; TEST; JZ;
// MOV EAX,[ECX+0x14]; TEST; JZ), i.e. the header sits at facade + 0x44 - which is what the
// P113d handlers pass to CHashTable_GetBucketIndex/FindNodeByKey directly. The node and
// header structs are containers.h's canonical SHashNode/CHashTable (nBuckets/ppBuckets/
// mask; containers.h:115 already lists M113's bucketCount/hashMask as the reply naming).

// globals (0x00573d38/0x00573d3c were the Ghidra address-placeholders in the mpsetup.cpp
// reply and g_bNetOpcodeTableInit_573d3c/g_abyWireOpcodeTable_573d3c in the scriptvm.cpp
// reply - naming flag for the merge; canonical names g_bNetOpcodeTableInit_573d38/
// g_abyWireOpcodeTable_573d3c per globals.h:2094-2095; 0x00574cc0 is g_FortressFreeList
// in globals.h, the M112 reply called it
// g_FortressManager - same VA, canonical name kept).
#ifndef g_FortressFreeList
#endif

// callees
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)
// DoublyLinkedList_UnlinkNode 0x00401d80, CNetDelayedEvent_CopyPayloadByOpcode 0x00401930
// and CFreeListPool_Grow_0x114 0x00401dd0 were RE_FUNC call-macros in chunk 1; they are
// rebuilt (and called by name as plain functions) further down in this file - forward
// declarations for the chunk-1 call sites:
void __thiscall CNetDelayedEvent_CopyPayloadByOpcode(SNetDelayedEvent *this_ptr, uint32_t wireOpcode, const void *pPacket);
void __thiscall DoublyLinkedList_UnlinkNode(SDoublyLinkedList *this_ptr, SNetDelayedEvent *pNode);
int __thiscall CFreeListPool_Grow_0x114(CFreeListPool *this_ptr, int count);
// The same applies to the chunk-3 hooks whose RE_FUNC macros CreateEntityProxy used in
// chunk 1 (0x00401f30, 0x00402230, 0x004022b0) - forward declarations, definitions below:
int __thiscall CFreeListPool_Grow_0x134(CFreeListPool *this_ptr, int count);
CNetEntityProxy *__thiscall CNetEntityProxy_Ctor(CNetEntityProxy *this_ptr);
void __thiscall CNetEntityProxy_BindEntity(CNetEntityProxy *this_ptr, CGameEntity *pEntity);
// 0x004027c0 is hooked further down in this file; call it by name (chunk-1 convention),
// forward declaration for the earlier call sites in 0x00402690/0x004027f0/0x004028f0:
void __thiscall CNetEntityProxy_WriteHeaderIdAndSeq(CNetEntityProxy *this_ptr, void *pHeader, int bZeroSeq);
// 0x00402f80 is hooked further down in this file (I62/M113 chunk); call it by name
// (chunk-1 convention), forward declaration for the M112 call sites at 0x0040157b,
// 0x0040169f and 0x004018a7:
int __thiscall CNetEntityProxy_QueueOrExecutePacket(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket);
#define NetOpcodeTable_Initialize               RE_FUNC(void (__cdecl *)(void), 0x00407520)
#define CFortress_InitFromSpawn                 RE_FUNC(void (__thiscall *)(void *, const void *, uint32_t, const void *), 0x0042cf50)
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)
// wire_opcode arg is uint32_t (not the byte read from the map): 0x0040ef30 pushes the
// slot after MOV CL,[map+0x3b] only (0x0040ef51..61), so the high 24 bits of its
// 4th arg ride through (I66 chunk 3/4, Argon-audited quirk). All other call sites
// pass a byte value - the pushed 4-byte slot is identical.
#define CNetTransport_SendPacketByPeerMask      RE_FUNC(int (__thiscall *)(void *, const void *, uint32_t, const void *, uint32_t, int, int), 0x00414650)
// ECX = transport ([[0x00574644]]), EDX = &proxy->coalesceObjectId (0x0040231d..25,
// 0x004024d6..f5; MinGW i386 fastcall = ECX/EDX, the V090 ABI precedent RE_NOTES)
#define NetSend_CoalescedPairs_1E               RE_FUNC(int (__attribute__((fastcall)) *)(void *, void *), 0x004081d0)

// peer fan-out mask (asm-checked: read at 0x00401d22, 0x0040239a and 0x00402461)
// Per-peer mask slots, 16-byte stride (0x004029f0: MOV ECX,[EDX+0x5422c0] with
// EDX = (uNetObjectId >> shift) << 4, asm-checked this session at 0x00402a81/84; only
// the first dword of each slot is read there, the rest of the slot is not touched).
// No canonical name in globals.h - naming flag in RE_NOTES session 313.
// I62 chunk 4 (P113f_prep): per-player-slot "keep" mask table, 8 dwords at 0x005423b8
// (0x00404510 MOV EAX,[ECX*4+0x005423b8], raw exe bytes read via Ghidra read_memory
// THIS session; no canonical name in globals.h). 0x005745b4 / 0x005745bc are the two
// peer-mask globals next to g_5745b8 (0x005745b8, already defined above)
// that NetPeerMask_MaskOutPlayerSlot 0x00404510 clears a slot bit out of.
typedef uint32_t SlotMaskArray[8];
// I62/M113 callees (asm-checked this session at the CNetEntityProxy_QueueOrExecutePacket
// call sites 0x00402f99/0x00402fb9/0x00403045: two dwords pushed with no ADD ESP for
// 0x004030e0, thiscall with 0 stack args for 0x00403c20, one pushed arg with no ADD ESP
// for 0x00403bd0 - the callee cleans in all three). Names as in the AI index
// part_01_of_16.md:321/329/331; not yet rebuilt.
// 0x004030e0 was the RE_FUNC macro above; it is rebuilt further down in this file
// (I62 chunk 2), so it became a forward declaration (chunk-1 convention):
int __thiscall CNetEntityProxy_ExecutePacket(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket);
// CFreeListPool_Alloc_0x114 0x00403c20 and DoublyLinkedList_PushFront 0x00403bd0 were the
// RE_FUNC macros here in chunk 1; they are rebuilt further down in this file (I62 chunk 3,
// P113e_prep), so they become forward declarations with the identical names/signatures:
SNetDelayedEvent *__thiscall CFreeListPool_Alloc_0x114(CFreeListPool *this_ptr);
void __thiscall DoublyLinkedList_PushFront(SDoublyLinkedList *this_ptr, SNetDelayedEvent *pNode);

// ---- I62 chunk 2 (P113c/P113d, M113 ExecutePacket + handlers) ----

// callees (VAs read at the in-body CALL sites of the M113 reply; names from the AI
// index part_01_of_16.md until asm-checked):
#define CFortress_AddOrFortifyHex               RE_FUNC(void (__thiscall *)(void *, const void *, uint32_t, int), 0x0042daf0)
#define CFortress_ClearHexToEmpty               RE_FUNC(void (__thiscall *)(void *, const void *, int), 0x0042f4d0)
#define CFortress_UpdateHexAndNeighborsTopology RE_FUNC(void (__thiscall *)(void *, const void *), 0x00435660)
#define CFortress_RebuildFortressGeometryIfDirty RE_FUNC(void (__thiscall *)(void *, int, int), 0x00430bd0)
#define CFortressComponent_BindRemoteNetworkId  RE_FUNC(void (__thiscall *)(void *, uint32_t), 0x0041e390)
#define CFortressComponent_ResetControlState    RE_FUNC(void (__thiscall *)(void *), 0x0041ecf0)
#define CFortressComponent_Ctor                 RE_FUNC(void *(__thiscall *)(void *, void *, void *, const void *, int, const void *, int, int), 0x0043dce0)
#define CFortressComponent_Dtor                 RE_FUNC(void (__thiscall *)(void *), 0x0043f730)
#define Proj_SpawnEffect                        RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, const void *, void *, int32_t), 0x00466e50)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
// P113d handlers:
// CHashTable_FindNodeByKey 0x00403b90 and CHashTable_GetBucketIndex 0x00403c00 were the
// RE_FUNC macros here in chunk 2; they are rebuilt further down in this file (I62 chunk 3,
// P113e_prep), so they become forward declarations with the identical names/signatures
// (both thiscall, one stack arg, RET 4 - bytes 8b 41 08 / 8b 51 08 at the VAs read via
// read_memory this session):
SHashNode *__thiscall CHashTable_FindNodeByKey(CHashTable *this_ptr, uint32_t key);
uint32_t __thiscall CHashTable_GetBucketIndex(CHashTable *this_ptr, uint32_t key);
#define SWeaponImpactParams_ClearOffset8        RE_FUNC(void (__thiscall *)(void *), 0x00405950)
#define CProjectileOrEffect_InitLocalEffect     RE_FUNC(void (__attribute__((fastcall)) *)(void *, uint32_t, const void *, void *, int), 0x0041aa60)
#define Proj_DeactivateAndReturnToPool          RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00466590)
#define Proj_Destroy                            RE_FUNC(void (__thiscall *)(void *), 0x00466620)
// H1 (2026-11-13): renamed from CFortress_ApplySplashDamageAtHex to the rebuilt
// name (ApplySplashDamageAtHex, RE_REPLACE_SIG'd at world.cpp:23065).
#define ApplySplashDamageAtHex                  RE_FUNC(void (__thiscall *)(void *, const void *, uint32_t, void *), 0x0049ca70)
#define ApplyDirectDamageAtHex                  RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, float, void *), 0x0049ccb0)
// M138b: 3rd param unified to float - the rebuild at world.cpp:22768 takes `float damage` and
// the original pushes the RAW damage dword (0049cde6 CALL 0x0049ce00 from ApplyDirectDamageAtHex
// 0x0049ccb0, arg2 = the float slot; RET 0xc unchanged). Resolves the HC3 type conflict.
#define CFortress_ResolveHexOrComponentDamage   RE_FUNC(void (__thiscall *)(void *, const void *, float, void *), 0x0049ce00)
#define CFortress_SelectHighestPriorityRepairBlueprint RE_FUNC(void (__thiscall *)(void *), 0x00429d20)
#define CFortress_AddHarvestedResource          RE_FUNC(void (__thiscall *)(void *, uint32_t, uint32_t), 0x0043c9a0)
#define FastMath_RandomMod                      RE_FUNC(int (__attribute__((fastcall)) *)(int), 0x004adab0)
// Functions rebuilt further down in this file (I62 chunk 2): forward declarations so the
// ExecutePacket dispatcher can call them by name (chunk-1 convention):
void *__thiscall CHashTable_FindValueByKey(void *this_ptr, uint32_t key);
int __thiscall CNetEntityProxy_HandleWeaponImpact_24_25_26(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket);
int __thiscall CNetEntityProxy_HandleDestroySubObject_31(CNetEntityProxy *this_ptr, const void *pPacket);
int __thiscall CNetEntityProxy_HandlePeerAction_29(CNetEntityProxy *this_ptr, const void *pPacket);
int __thiscall CNetEntityProxy_HandlePeerBuildTile_2A(CNetEntityProxy *this_ptr, const void *pPacket);
void __thiscall SWeaponImpactParams_Clear(void *pParams);

// ---- I62 chunk 3 (P113e_prep: containers tail + M113 chat manager) ----
// CNetChatManager (chat manager, 0xAC bytes): ONE definition in
// src/game/shared_structs.h (H2, session 185). Init 0x00403f40 /
// FormatAndDisplayChat 0x00403f70 take it in ECX; the global that owns the instance
// is not read in this chunk (the 0x00404210 caller lands in a later M113 chunk).
// Field names from the P113e reply; only +0xA0..+0xA8 are written by Init
// (asm-checked at 0x00403f40: MOV EAX,ECX / XOR ECX,ECX / MOV [EAX+0xa0],ECX /
// MOV imm [EAX+0xa4]).

// callees of CNetChatManager_FormatAndDisplayChat 0x00403f70 (all CALL sites read in the
// asm of 0x00403f70 THIS session: 0x00403f7e/0x00403fa4/0x00403fba/0x00403fd0/0x004041a6/
// 0x004041e5). Names: CScriptVM_PrintMessageToLog and CNetWorldSync_GetPlayerNumberBySlot
// are the repo's canonical names (scriptvm.cpp:821+/mpsetup.cpp:66); Cheat_
// DecodeAndExecuteString is the AI-index name for 0x0047f3e0 (hypothesis until that
// function itself is asm-checked; the call SHAPE here is asm-checked: CALL 0x00403f7e
// loads ECX = the msg arg from [ESP+0xc] with no ADD ESP after = one-register arg, RET 0).
#define Cheat_DecodeAndExecuteString RE_FUNC(const char *(__attribute__((fastcall)) *)(const char *), 0x0047f3e0)
#define CScriptVM_PrintMessageToLog  RE_FUNC(void (__thiscall *)(void *, const char *, int32_t), 0x004b9ff0)
#define CNetWorldSync_GetPlayerNumberBySlot RE_FUNC(int32_t (__thiscall *)(void *, int32_t), 0x0041ca30)
// globals at the VAs the 0x00403f70 asm loads (0x00403f97/0x004041af: [0x005bdeac] the
// mission CScriptVM = the console log the chat prints to; 0x004041c0: [0x005bc4a8] the
// per-player stats object whose +0x28 array carries the chat colors). Canonical names from
// src/data/globals.h:1111/1042 (net_sync.cpp does not include globals.h; NAMING flag for
// the merge - the P113e reply called them g_pConsoleHUD / g_pPlayerRoster).
#ifndef g_MissionScriptVM_5bdeac
#endif
#ifndef g_GameStats_5bc4a8
#endif
// chat message decoration strings (.rdata; bytes read via read_memory this session:
// 0x0054128c = ": ", 0x00541290 = ">: " (P113e's "> " comment was wrong), 0x00541294 = "\n")

// 0x004011a0: MSVC ehvec element-destructor loop (named MSVC_VectorDestructElements in
// scenevis.cpp and Ehvec_Dtor in unit_texture3.cpp - Ehvec_Dtor kept as this hook's name;
// naming flag in RE_NOTES). __stdcall(void *ptr, size_t size, int count,
// void (__thiscall *dtor)(void *elem)), RET 0x10. Destructs elements back-to-front.
void __stdcall Ehvec_Dtor(void *ptr, size_t size, int count, void (__thiscall *dtor)(void *))
{
    // 0x004011a0: one past the end; 0x004011b5: DEC EAX / JS skip when count - 1 < 0
    uint8_t *esi = (uint8_t *)ptr + (uint32_t)count * (uint32_t)size;
    int eax = count - 1;
    if (eax >= 0) {
        // 0x004011b8..0x004011cb: loop EDI = count down to 0, esi -= size, CALL dtor (ECX=esi)
        uint32_t edi = (uint32_t)(eax + 1);
        do {
            esi -= size;
            dtor(esi);
            --edi;
        } while (edi != 0);
    }
    // 0x004011cc..0x004011ce: RET 0x10
}
RE_REPLACE_SIG(0x004011a0, Ehvec_Dtor, "src/game/net_sync.cpp", "8b44240c53");

// 0x004011e0: __thiscall(CNetWorldSyncManager *this_ptr), RET 0. Constructs the manager:
// entity node pool (+0x08/+0x0c/+0x10), hash buckets (+0x14/+0x18/+0x1c), delayed-event
// node pool (+0x20/+0x24/+0x28), event list (+0x2c/+0x30), bSpawnsFlushed (+0x00) and
// spawn CDynArray (+0x04, elem size 0x75).
CNetWorldSyncManager *__thiscall CNetWorldSyncManager_Ctor(CNetWorldSyncManager *this_ptr)
{
    uint8_t *self = (uint8_t *)this_ptr;

    // 0x004011e6..0x00401204: +0x0c entityGrowCount = 0x10, +0x08 pEntityFreeList = 0,
    // then the slab-array CDynArray object (alloc 0x18)
    *(int32_t *)(self + 0x0c) = 0x10;             // +0x0c entityGrowCount
    *(void **)(self + 0x08) = nullptr;            // +0x08 pEntityFreeList
    CDynArray *pEntitySlabs = (CDynArray *)CRT_malloc(0x18);
    if (!pEntitySlabs) {
        // 0x00401202..0x00401204
        pEntitySlabs = nullptr;
    } else {
        // 0x00401206..0x00401238: first block pointer array (0x20 = 8 dwords) + header
        void *pBuf = CRT_malloc(0x20);
        pEntitySlabs->pData = pBuf;
        if (!pBuf) {
            Mem_Free(pEntitySlabs);
            pEntitySlabs = nullptr;
        } else {
            pEntitySlabs->nCount = 0;
            pEntitySlabs->nElemSize = 4;
            pEntitySlabs->nCapacity = 8;
            pEntitySlabs->nGrowBy = 4;
            pEntitySlabs->bZeroInit = 0;
        }
    }

    // 0x0040123b..0x0040125c: +0x10 pEntitySlabArray, +0x14 entityHashBucketCount = 0x20,
    // +0x18 buckets = CRT_malloc(0x80), then UNCONDITIONAL REP STOSD zeroing of 0x20 dwords
    // (0x0040125c: faults on a NULL bucket array - matches asm, no invented NULL guard)
    int32_t ebx = 0x20;
    *(CDynArray **)(self + 0x10) = pEntitySlabs;  // +0x10 pEntitySlabArray
    *(int32_t *)(self + 0x14) = ebx;              // +0x14 entityHashBucketCount
    uint32_t *ppBuckets = (uint32_t *)CRT_malloc((size_t)(ebx * 4));
    *(void ***)(self + 0x18) = (void **)ppBuckets; // +0x18 ppEntityHashBuckets
    for (int32_t i = 0; i < ebx; ++i) {           // 0x0040125c REP STOSD
        ppBuckets[i] = 0;
    }

    // 0x0040125e..0x00401279: power-of-two test -> +0x1c entityHashMask = count-1 or 0
    do {
        ebx >>= 1;
    } while ((ebx & 1) == 0);
    if (ebx == 1) {
        *(uint32_t *)(self + 0x1c) = (uint32_t)(*(int32_t *)(self + 0x14) - 1); // +0x1c
    } else {
        *(uint32_t *)(self + 0x1c) = 0;                                          // +0x1c
    }

    // 0x0040127a..0x004012ca: event pool +0x20/+0x24 and its slab CDynArray (same shape)
    *(int32_t *)(self + 0x24) = 0x10;             // +0x24 eventGrowCount
    *(void **)(self + 0x20) = nullptr;            // +0x20 pEventFreeList
    CDynArray *pEventSlabs = (CDynArray *)CRT_malloc(0x18);
    if (!pEventSlabs) {
        pEventSlabs = nullptr;
    } else {
        void *pBuf = CRT_malloc(0x20);
        pEventSlabs->pData = pBuf;
        if (!pBuf) {
            Mem_Free(pEventSlabs);
            pEventSlabs = nullptr;
        } else {
            pEventSlabs->nCount = 0;
            pEventSlabs->nElemSize = 4;
            pEventSlabs->nCapacity = 8;
            pEventSlabs->nGrowBy = 4;
            pEventSlabs->bZeroInit = 0;
        }
    }

    // 0x004012cd..0x004012f4: +0x28 pEventSlabArray, empty event list +0x2c/+0x30,
    // +0x00 bSpawnsFlushed = 0, spawn CDynArray header
    *(CDynArray **)(self + 0x28) = pEventSlabs;   // +0x28 pEventSlabArray
    *(void **)(self + 0x30) = nullptr;            // +0x30 pEventListTail
    *(void **)(self + 0x2c) = nullptr;            // +0x2c pEventListHead
    *(int32_t *)(self + 0x00) = 0;                // +0x00 bSpawnsFlushed
    CDynArray *pSpawns = (CDynArray *)CRT_malloc(0x18);
    if (!pSpawns) {
        *(CDynArray **)(self + 0x04) = nullptr;   // +0x04 pSpawnArray
        return this_ptr;
    }

    // 0x004012f5..0x00401341: spawn element buffer 8 x 0x75, header, store +0x04
    void *pSpawnBuf = CRT_malloc(0x3a8);
    pSpawns->pData = pSpawnBuf;
    if (!pSpawnBuf) {
        Mem_Free(pSpawns);
        *(CDynArray **)(self + 0x04) = nullptr;   // +0x04 pSpawnArray
        return this_ptr;
    }
    pSpawns->nCount = 0;
    pSpawns->nElemSize = 0x75;
    pSpawns->nCapacity = 8;
    pSpawns->nGrowBy = 4;
    pSpawns->bZeroInit = 0;
    *(CDynArray **)(self + 0x04) = pSpawns;       // +0x04 pSpawnArray
    return this_ptr;
}
RE_REPLACE_SIG(0x004011e0, CNetWorldSyncManager_Ctor, "src/game/net_sync.cpp", "535556578b");

// 0x00401350: __thiscall(CNetWorldSyncManager *this_ptr), RET 0. Releases spawn array,
// event pool slabs + array, buckets, entity pool slabs + array.
void __thiscall CNetWorldSyncManager_Dtor(CNetWorldSyncManager *this_ptr)
{
    uint8_t *self = (uint8_t *)this_ptr;

    // 0x00401355..0x00401371: free pSpawnArray (+0x04) data then header
    CDynArray *pSpawnArray = *(CDynArray **)(self + 0x04); // +0x04 pSpawnArray
    if (pSpawnArray) {
        if (pSpawnArray->pData) {
            Mem_Free(pSpawnArray->pData);
        }
        Mem_Free(pSpawnArray);
    }

    // 0x00401374..0x0040139d: free every block recorded in the event pool slab array (+0x28)
    CDynArray *pEventSlabs = *(CDynArray **)(self + 0x28); // +0x28 pEventSlabArray
    int eventSlabCount = pEventSlabs ? pEventSlabs->nCount : 0;
    void **pEventSlabData = pEventSlabs ? (void **)pEventSlabs->pData : nullptr;
    if (eventSlabCount > 0) {
        void **esi = pEventSlabData;
        int edi = eventSlabCount;
        do {
            Mem_Free(*esi);
            ++esi;
            --edi;
        } while (edi != 0);
    }

    // 0x0040139f..0x004013bb: re-read +0x28, free its block array then the header
    pEventSlabs = *(CDynArray **)(self + 0x28);            // re-read 0x0040139f
    if (pEventSlabs) {
        if (pEventSlabs->pData) {
            Mem_Free(pEventSlabs->pData);
        }
        Mem_Free(pEventSlabs);
    }

    // 0x004013be..0x004013c6: UNCONDITIONAL CALL 0x00523220 on +0x18 buckets (no invented
    // NULL guard; matches the fortfile.cpp:142 precedent for this callee)
    Mem_Free(*(void **)(self + 0x18));                     // +0x18 ppEntityHashBuckets

    // 0x004013c7..0x004013f3: free every block recorded in the entity pool slab array (+0x10)
    CDynArray *pEntitySlabs = *(CDynArray **)(self + 0x10); // +0x10 pEntitySlabArray
    int entitySlabCount = pEntitySlabs ? pEntitySlabs->nCount : 0;
    void **pEntitySlabData = pEntitySlabs ? (void **)pEntitySlabs->pData : nullptr;
    if (entitySlabCount > 0) {
        void **esi = pEntitySlabData;
        int edi = entitySlabCount;
        do {
            Mem_Free(*esi);
            ++esi;
            --edi;
        } while (edi != 0);
    }

    // 0x004013f5..0x00401417: re-read +0x10, free its block array then the header
    pEntitySlabs = *(CDynArray **)(self + 0x10);            // re-read 0x004013f5
    if (pEntitySlabs) {
        if (pEntitySlabs->pData) {
            Mem_Free(pEntitySlabs->pData);
        }
        Mem_Free(pEntitySlabs);
    }
    // 0x00401418: RET 0
}
RE_REPLACE_SIG(0x00401350, CNetWorldSyncManager_Dtor, "src/game/net_sync.cpp", "538bd95657");

// 0x00401420: __thiscall(CNetWorldSyncManager *this_ptr), RET 0. First call creates every
// queued spawn fortress (CFortress_InitFromSpawn 0x0042cf50, ECX = [0x00574cc0]), clears
// the spawn array, then replays every buffered delayed event onto its entity proxy.
void __thiscall CNetWorldSyncManager_FlushInitialSpawns(CNetWorldSyncManager *this_ptr)
{
    uint8_t *self = (uint8_t *)this_ptr;

    // 0x0040142a..0x0040143b: return if +0x00 != 0, else set it to 1
    if (*(int32_t *)(self + 0x00) != 0) {                 // +0x00 bSpawnsFlushed
        return;
    }
    CDynArray *pSpawns = *(CDynArray **)(self + 0x04);    // +0x04 pSpawnArray
    *(int32_t *)(self + 0x00) = 1;                        // +0x00 bSpawnsFlushed

    // 0x00401439..0x00401456: guard is count > 0 only (asm 0x00401454), no invented
    // pRecord != NULL check inside the loop
    int count = pSpawns ? pSpawns->nCount : 0;
    uint8_t *esi = pSpawns ? (uint8_t *)pSpawns->pData : nullptr;

    if (count > 0) {
        // 0x00401458..0x004014c9: per spawn record (stride 0x75) build the 0x20-byte
        // InitFromSpawn parameter block and call 0x0042cf50 when [0x00574cc0] != NULL
        void *edx = g_FortressFreeList;
        esi += 0x50;
        int ebp = count;
        do {
            uint32_t stackParams[8];
            stackParams[0] = (uint32_t)(uintptr_t)(esi - 0x50); // record base
            stackParams[1] = *(uint32_t *)(esi + 0x00);
            stackParams[2] = *(uint32_t *)(esi + 0x04);
            stackParams[3] = *(uint32_t *)(esi + 0x08);
            stackParams[4] = *(uint32_t *)(esi + 0x0c);
            stackParams[5] = *(uint32_t *)(esi + 0x10);
            uint8_t cl = *(uint8_t *)(esi + 0x14);
            stackParams[6] = 0;                             // byte field only; top 3 bytes
            *(uint8_t *)&stackParams[6] = cl;               // are stack residue in the orig
            stackParams[7] = (uint32_t)(uintptr_t)(esi - 0x20);

            if (edx != nullptr) {
                uint32_t ownerId = *(uint32_t *)(esi + 0x15);
                void *posPtr = esi + 0x19;
                CFortress_InitFromSpawn(edx, stackParams, ownerId, posPtr);
                edx = g_FortressFreeList;                   // re-read after the call (asm)
            }
            esi += 0x75;
            --ebp;
        } while (ebp != 0);
    }

    // 0x004014cb..0x004014f7: clear the spawn array (zero tail iff bZeroInit), count = 0
    pSpawns = *(CDynArray **)(self + 0x04);                // +0x04 pSpawnArray
    if (pSpawns) {
        if (pSpawns->bZeroInit != 0) {
            memset(pSpawns->pData, 0, (size_t)(pSpawns->nCount * pSpawns->nElemSize));
        }
        pSpawns->nCount = 0;
    }

    // 0x004014f9..0x00401514: hash iterator {bucket index, node} on the CRT heap
    struct HashIter {
        int32_t bucketIndex;
        CNetEntityProxy *pProxy;
    };
    HashIter *edi = (HashIter *)CRT_malloc(0x08);
    if (edi) {
        edi->bucketIndex = -1;
        edi->pProxy = nullptr;
    }

    // 0x00401516..0x00401545: advance to the first proxy. No 'if (edi)' guard: asm
    // 0x00401516 dereferences [edi+4] unconditionally (iterator is always allocated).
    if (edi->pProxy) {
        edi->pProxy = edi->pProxy->pNextInHashBucket;
    }
    if (!edi->pProxy) {
        while (edi->bucketIndex < *(int32_t *)(self + 0x14) - 1) { // +0x14 bucket count
            int32_t nextIdx = edi->bucketIndex + 1;
            edi->bucketIndex = nextIdx;
            CNetEntityProxy **ppBuckets = *(CNetEntityProxy ***)(self + 0x18); // +0x18
            CNetEntityProxy *p = ppBuckets[nextIdx];
            edi->pProxy = p;
            if (p) {
                break;
            }
        }
    }

    // 0x00401547..0x004015dc: for each proxy, replay+free every delayed event (+0x2c list)
    // whose +0x0C net id equals the proxy's
    CNetEntityProxy *ebp = edi->pProxy;
    if (ebp) {
        SDoublyLinkedList *pEventList = (SDoublyLinkedList *)(self + 0x2c); // +0x2c/+0x30
        do {
            SNetDelayedEvent *pEvent = (SNetDelayedEvent *)pEventList->pHead;
            while (pEvent) {
                if (pEvent->uNetObjectId != ebp->uNetObjectId) {
                    pEvent = pEvent->pNext;
                } else {
                    // 0x00401574..0x0040159e
                    CNetEntityProxy_QueueOrExecutePacket(ebp, pEvent->opcode,
                                                              &pEvent->uNetObjectId);
                    SNetDelayedEvent *pUnlinked = pEvent;
                    pEvent = pEvent->pNext;
                    DoublyLinkedList_UnlinkNode(pEventList, pUnlinked);
                    if (pUnlinked) {                       // 0x0040158e TEST guard in asm
                        pUnlinked->pNext = *(SNetDelayedEvent **)(self + 0x20); // +0x20
                        *(SNetDelayedEvent **)(self + 0x20) = pUnlinked;        // +0x20
                    }
                }
            }

            // 0x004015a6..0x004015d7: iterator advance (same inlined block as above)
            if (edi->pProxy) {
                edi->pProxy = edi->pProxy->pNextInHashBucket;
            }
            if (!edi->pProxy) {
                while (edi->bucketIndex < *(int32_t *)(self + 0x14) - 1) { // +0x14
                    int32_t nextIdx = edi->bucketIndex + 1;
                    edi->bucketIndex = nextIdx;
                    CNetEntityProxy **ppBuckets = *(CNetEntityProxy ***)(self + 0x18); // +0x18
                    CNetEntityProxy *p = ppBuckets[nextIdx];
                    edi->pProxy = p;
                    if (p) {
                        break;
                    }
                }
            }
            ebp = edi->pProxy;
        } while (ebp != nullptr);
    }

    // 0x004015e2..0x004015f2: free the iterator, RET 0
    Mem_Free(edi);
}
RE_REPLACE_SIG(0x00401420, CNetWorldSyncManager_FlushInitialSpawns, "src/game/net_sync.cpp", "83ec28538b");

// 0x00401600: __thiscall(CNetWorldSyncManager *this_ptr, CGameEntity *pEntity), RET 4.
// Takes a proxy from the entity pool (+0x08 freelist, grow via 0x00401f30), constructs it
// (0x00402230), binds the entity (0x004022b0), inserts it into its hash bucket (+0x18),
// then replays and frees every buffered delayed event for the new proxy's net id.
CNetEntityProxy *__thiscall CNetWorldSyncManager_CreateEntityProxy(CNetWorldSyncManager *this_ptr, CGameEntity *pEntity)
{
    // 0x00401606..0x00401631: pop from the entity freelist (+0x08) or grow the pool
    CNetEntityProxy *pProxy = *(CNetEntityProxy **)((uint8_t *)this_ptr + 0x08); // +0x08
    if (!pProxy) {
        int32_t growCount = *(int32_t *)((uint8_t *)this_ptr + 0x0c);            // +0x0c
        if (growCount != 0 &&
            CFreeListPool_Grow_0x134((CFreeListPool *)((uint8_t *)this_ptr + 0x08), growCount)) {
            pProxy = *(CNetEntityProxy **)((uint8_t *)this_ptr + 0x08);
        }
    }
    if (pProxy) {
        // free node's first dword is the next free node
        *(CNetEntityProxy **)((uint8_t *)this_ptr + 0x08) = (CNetEntityProxy *)pProxy->pEntity;
        // 0x00401639..0x00401640: construct proxy
        CNetEntityProxy_Ctor(pProxy);
    }
    // 0x00401642..0x00401644
    if (!pProxy) {
        return nullptr;
    }

    // 0x0040164a..0x00401651: bind entity to proxy
    CNetEntityProxy_BindEntity(pProxy, pEntity);

    // 0x00401656..0x00401669: bucket = id & mask, or id % count when mask == 0
    uint32_t hashMask = *(uint32_t *)((uint8_t *)this_ptr + 0x1c);               // +0x1c
    uint32_t bucketIdx;
    if (hashMask != 0) {
        bucketIdx = pProxy->uNetObjectId & hashMask;
    } else {
        bucketIdx = pProxy->uNetObjectId % *(uint32_t *)((uint8_t *)this_ptr + 0x14); // +0x14
    }

    // 0x0040166b..0x0040167d: insert at head of the bucket chain
    CNetEntityProxy **ppBuckets = *(CNetEntityProxy ***)((uint8_t *)this_ptr + 0x18); // +0x18
    pProxy->pNextInHashBucket = ppBuckets[bucketIdx];
    ppBuckets[bucketIdx] = pProxy;

    // 0x00401680..0x004016e9: replay + inline-unlink matching delayed events (+0x2c/+0x30).
    // The unlink is inlined here (unlike FlushInitialSpawns' CALL 0x00401d80); the freelist
    // push is guarded by TEST at 0x004016db.
    SNetDelayedEvent *pEvent = *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x2c); // +0x2c
    while (pEvent) {
        if (pEvent->uNetObjectId == pProxy->uNetObjectId) {
            // 0x00401698..0x0040169f
            CNetEntityProxy_QueueOrExecutePacket(pProxy, pEvent->opcode,
                                                      &pEvent->uNetObjectId);
            SNetDelayedEvent *pCur = pEvent;
            pEvent = pEvent->pNext;

            // 0x004016a8..0x004016c1: unlink from head side
            if (pCur->pPrev) {
                pCur->pPrev->pNext = pCur->pNext;
            } else {
                SNetDelayedEvent *pNext = pCur->pNext;
                *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x2c) = pNext;      // +0x2c
                if (pNext) {
                    pNext->pPrev = nullptr;
                }
            }

            // 0x004016c1..0x004016db: unlink from tail side
            if (pCur->pNext) {
                pCur->pNext->pPrev = pCur->pPrev;
            } else {
                SNetDelayedEvent *pPrev = pCur->pPrev;
                *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x30) = pPrev;      // +0x30
                if (pPrev) {
                    pPrev->pNext = nullptr;
                }
            }

            // 0x004016db..0x004016e4: return the node to the event freelist (+0x20)
            if (pCur) {
                pCur->pNext = *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x20); // +0x20
                *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x20) = pCur;        // +0x20
            }
        } else {
            // 0x00401694..0x00401696
            pEvent = pEvent->pNext;
        }
    }

    // 0x004016eb..0x004016f1: RET 4
    return pProxy;
}
RE_REPLACE_SIG(0x00401600, CNetWorldSyncManager_CreateEntityProxy, "src/game/net_sync.cpp", "535556578b");

// 0x00401700: __thiscall(CNetWorldSyncManager *this_ptr, uint32_t wireOpcode,
// const void *pPacket), RET 8. Dispatches one wire packet: spawn opcodes execute (post-
// flush) or queue into pSpawnArray (pre-flush); other opcodes execute on the entity's
// proxy when known+flushed, else copy into a delayed event node and append to +0x2c list.
int __thiscall CNetWorldSyncManager_HandleIncomingPacket(CNetWorldSyncManager *this_ptr, uint32_t wireOpcode, const void *pPacket)
{
    // 0x00401703..0x00401716: lazy opcode table init (gate [0x00573d38], call 0x00407520)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040171b..0x0040172c: spawn opcode = byte [0x1c] of the wire table at [0x00573d3c]
    const uint8_t *pData = (const uint8_t *)pPacket;
    if (wireOpcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1c]) {
        // 0x00401732..0x00401735: +0x00 bSpawnsFlushed decides execute-now vs queue
        if (*(int32_t *)((uint8_t *)this_ptr + 0x00) != 0) {
            // 0x00401737..0x00401781: build the 0x20-byte InitFromSpawn parameter block
            uint32_t stackParams[8];
            memset(stackParams, 0, sizeof(stackParams));
            stackParams[0] = (uint32_t)(uintptr_t)pData;
            stackParams[1] = *(const uint32_t *)(pData + 0x50);
            stackParams[2] = *(const uint32_t *)(pData + 0x54);
            stackParams[3] = *(const uint32_t *)(pData + 0x58);
            stackParams[4] = *(const uint32_t *)(pData + 0x5c);
            stackParams[5] = *(const uint32_t *)(pData + 0x60);
            *(uint8_t *)&stackParams[6] = *(pData + 0x64);
            stackParams[7] = (uint32_t)(uintptr_t)(pData + 0x30);
            void *pFortMgr = g_FortressFreeList;

            // 0x0040177f..0x004017b1: NULL target -> return 0, else init + return 1
            if (!pFortMgr) {
                return 0;
            }
            CFortress_InitFromSpawn(pFortMgr, stackParams,
                                    *(const uint32_t *)(pData + 0x65), pData + 0x69);
            return 1;
        }

        // 0x004017b4..0x00401858: append the record to pSpawnArray (+0x04) - the
        // CDynArray grow/insert machinery is inlined (0x004017c9..0x00401855):
        // realloc via 0x005231c0, zero tail iff bZeroInit, in-place shift via 0x00527ee0.
        CDynArray *pArray = *(CDynArray **)((uint8_t *)this_ptr + 0x04);
        if (pArray) {
            int insertIdx = pArray->nCount;
            if (insertIdx == pArray->nCapacity) {
                // 0x004017c9..0x00401816
                int elemSize = pArray->nElemSize;
                int oldBytes = elemSize * pArray->nCapacity;
                int newBytes = (pArray->nCapacity + pArray->nGrowBy) * elemSize;
                void *pNewData = CRT_realloc(pArray->pData, (size_t)newBytes);
                if (!pNewData) {
                    goto check_hash; // realloc failed: fall through to the proxy path
                }
                pArray->pData = pNewData;
                pArray->nCapacity += pArray->nGrowBy;
                if (pArray->bZeroInit) {
                    memset((uint8_t *)pNewData + oldBytes, 0, (size_t)(newBytes - oldBytes));
                }
            }
            // 0x00401818..0x00401855: insert at nCount; shift only when count > insertIdx
            int elemSize = pArray->nElemSize;
            uint8_t *pDst = (uint8_t *)pArray->pData + insertIdx * elemSize;
            int moveCount = pArray->nCount - insertIdx;
            if (moveCount > 0) {
                CRT_memmove(pDst + elemSize, pDst, (size_t)(moveCount * elemSize));
            }
            memcpy(pDst, pData, (size_t)elemSize);
            pArray->nCount++;
        }
    }

check_hash:
    // 0x00401868..0x00401896: find the proxy whose id == [pPacket+0x00] in the hash (+0x18)
    uint32_t targetNetId = *(const uint32_t *)pData;
    uint32_t hashMask = *(uint32_t *)((uint8_t *)this_ptr + 0x1c);               // +0x1c
    uint32_t bucketIdx;
    if (hashMask != 0) {
        bucketIdx = targetNetId & hashMask;
    } else {
        bucketIdx = targetNetId % *(uint32_t *)((uint8_t *)this_ptr + 0x14);     // +0x14
    }

    CNetEntityProxy **ppBuckets = *(CNetEntityProxy ***)((uint8_t *)this_ptr + 0x18); // +0x18
    CNetEntityProxy *pProxy = ppBuckets[bucketIdx];
    while (pProxy) {
        if (pProxy->uNetObjectId == targetNetId) {
            break;
        }
        pProxy = pProxy->pNextInHashBucket;
    }

    // 0x00401898..0x004018b3: known proxy and spawns already flushed -> execute now
    if (pProxy && *(int32_t *)((uint8_t *)this_ptr + 0x00) != 0) {
        return CNetEntityProxy_QueueOrExecutePacket(pProxy, wireOpcode, pData);
    }

    // 0x004018b6..0x004018ea: else take an event node from the freelist (+0x20, grow via
    // 0x00401dd0 when empty); out of nodes -> return 0
    SNetDelayedEvent *pEvent = *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x20); // +0x20
    if (!pEvent) {
        int32_t growCount = *(int32_t *)((uint8_t *)this_ptr + 0x24);             // +0x24
        if (growCount != 0 &&
            CFreeListPool_Grow_0x114((CFreeListPool *)((uint8_t *)this_ptr + 0x20), growCount)) {
            pEvent = *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x20);
        }
    }
    if (!pEvent) {
        return 0;
    }
    *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x20) = pEvent->pNext;           // pop

    // 0x004018ed..0x004018f5: copy the packet payload into the node (length by opcode)
    CNetDelayedEvent_CopyPayloadByOpcode(pEvent, wireOpcode, pData);

    // 0x004018fa..0x00401920: append the node at the tail of the event list (+0x2c/+0x30)
    pEvent->pNext = nullptr;
    SNetDelayedEvent *pTail = *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x30); // +0x30
    pEvent->pPrev = pTail;
    if (pTail) {
        pTail->pNext = pEvent;
    }
    *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x30) = pEvent;                  // +0x30
    if (!*(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x2c)) {                    // +0x2c
        *(SNetDelayedEvent **)((uint8_t *)this_ptr + 0x2c) = pEvent;
    }
    // 0x00401921..0x0040192e: RET 8
    return 1;
}
RE_REPLACE_SIG(0x00401700, CNetWorldSyncManager_HandleIncomingPacket, "src/game/net_sync.cpp", "83ec24a138");

// ---------------------------------------------------------------------------
// chunk 2 (P112c_prep)

// 0x00401930: __thiscall(SNetDelayedEvent *this_ptr, uint32_t wireOpcode,
// const void *pPacket), RET 8. Copies the per-opcode payload into the node at +0x0C
// (payload area 0x108 bytes); opcode-specific sizes; unknown wire opcode -> no copy.
void __thiscall CNetDelayedEvent_CopyPayloadByOpcode(SNetDelayedEvent *this_ptr, uint32_t wireOpcode, const void *pPacket)
{
    // 0x00401930..0x00401944: store opcode, lazy table init
    this_ptr->opcode = wireOpcode;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    const uint8_t *src = (const uint8_t *)pPacket;
    uint8_t *dst = (uint8_t *)&this_ptr->uNetObjectId;

    // 0x00401949..0x0040196b: opcode 0x1D -> 20 bytes
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1D]) {
        memcpy(dst, src, 20);
        return;
    }
    // 0x0040196e..0x0040199f: opcode 0x1E -> 261 bytes (0x41 dwords + 1 byte)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1E]) {
        memcpy(dst, src, 261);
        return;
    }
    // 0x004019a2..0x004019d1: opcode 0x1F -> 20 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1F]) {
        memcpy(dst, src, 20);
        return;
    }
    // 0x004019d4..0x00401a05: opcode 0x20 -> 8 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x20]) {
        *(uint32_t *)(dst + 0x00) = *(const uint32_t *)(src + 0x00);
        *(uint32_t *)(dst + 0x04) = *(const uint32_t *)(src + 0x04);
        return;
    }
    // 0x00401a08..0x00401a26: opcode 0x21 -> 30 bytes (shares the 0x00401b07 copy tail)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x21]) {
        memcpy(dst, src, 30);
        return;
    }
    // 0x00401a2c..0x00401a64: opcode 0x22 -> 12 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x22]) {
        *(uint32_t *)(dst + 0x00) = *(const uint32_t *)(src + 0x00);
        *(uint32_t *)(dst + 0x04) = *(const uint32_t *)(src + 0x04);
        *(uint32_t *)(dst + 0x08) = *(const uint32_t *)(src + 0x08);
        return;
    }
    // 0x00401a67..0x00401aa5: opcode 0x23 -> 13 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x23]) {
        *(uint32_t *)(dst + 0x00) = *(const uint32_t *)(src + 0x00);
        *(uint32_t *)(dst + 0x04) = *(const uint32_t *)(src + 0x04);
        *(uint32_t *)(dst + 0x08) = *(const uint32_t *)(src + 0x08);
        *(uint8_t *)(dst + 0x0C) = *(const uint8_t *)(src + 0x0C);
        return;
    }
    // 0x00401aa8..0x00401b19: opcodes 0x24, 0x25, 0x26 -> 30 bytes each
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x24]) {
        memcpy(dst, src, 30);
        return;
    }
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x25]) {
        memcpy(dst, src, 30);
        return;
    }
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x26]) {
        memcpy(dst, src, 30);
        return;
    }
    // 0x00401b1c..0x00401b4d: opcode 0x28 -> 25 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x28]) {
        memcpy(dst, src, 25);
        return;
    }
    // 0x00401b50..0x00401b81: opcode 0x30 -> 25 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x30]) {
        memcpy(dst, src, 25);
        return;
    }
    // 0x00401b84..0x00401bbc: opcode 0x31 -> 12 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x31]) {
        *(uint32_t *)(dst + 0x00) = *(const uint32_t *)(src + 0x00);
        *(uint32_t *)(dst + 0x04) = *(const uint32_t *)(src + 0x04);
        *(uint32_t *)(dst + 0x08) = *(const uint32_t *)(src + 0x08);
        return;
    }
    // 0x00401bbf..0x00401bfd: opcode 0x29 -> 16 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x29]) {
        *(uint32_t *)(dst + 0x00) = *(const uint32_t *)(src + 0x00);
        *(uint32_t *)(dst + 0x04) = *(const uint32_t *)(src + 0x04);
        *(uint32_t *)(dst + 0x08) = *(const uint32_t *)(src + 0x08);
        *(uint32_t *)(dst + 0x0C) = *(const uint32_t *)(src + 0x0C);
        return;
    }
    // 0x00401c00..0x00401c30: opcode 0x2A -> 24 bytes
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x2A]) {
        memcpy(dst, src, 24);
        return;
    }
    // 0x00401c33..0x00401c64: opcode 0x2B -> 8 bytes; NO match -> NO copy
    // (0x00401c51 JNZ 0x00401c62 jumps straight to the epilogue: the prep/reply's
    // trailing 30-byte fallback copy is NOT in the asm - audit FIXED tag confirmed)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (this_ptr->opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x2B]) {
        *(uint32_t *)(dst + 0x00) = *(const uint32_t *)(src + 0x00);
        *(uint32_t *)(dst + 0x04) = *(const uint32_t *)(src + 0x04);
    }
    // 0x00401c62..0x00401c64: RET 8
}
RE_REPLACE_SIG(0x00401930, CNetDelayedEvent_CopyPayloadByOpcode, "src/game/net_sync.cpp", "8b44240456");

// 0x00401c70: __stdcall(void *pTransport, const SpawnParams *params,
// uint32_t netObjectId, const void *pos), RET 0x10. NOT TESTABLE (live transport):
// builds the 0x75-byte opcode-0x1C spawn record and broadcasts it via 0x00414650.
// ASM-CHECKED IN FULL THIS SESSION (address comments below). F2/A906a: the epilogue
// 0x00401d50..55 (POP EDI; POP ESI; ADD ESP,0x7c; RET 0x10) preserves EAX from the
// CALL 0x00414650 at 0x00401d4b, so the original RETURNS the transport status; the
// rebuild now returns it explicitly.
int __stdcall CNetWorldSyncManager_SendSpawnPacket_1C(void *pTransport, const SpawnParams *params, uint32_t netObjectId, const void *pos)
{
    uint32_t peerMask;
    uint8_t buf[0x75];

    // 0x00401c7c..0x00401c93: name 0x2F bytes + forced NUL
    CRT_strncpy((char *)buf, params->name, 0x2F);
    buf[0x2F] = 0;

    // 0x00401c8b..0x00401cbc: subname 0x1F bytes + NUL, or 0x20-byte clear
    if (params->subname) {
        CRT_strncpy((char *)(buf + 0x30), params->subname, 0x1F);
        buf[0x4F] = 0;
    } else {
        memset(buf + 0x30, 0, 0x20);
    }

    // 0x00401cbe..0x00401d17: the fixed tail fields (0x65/0x69/0x6D/0x71 unaligned on
    // purpose: the record is a 0x75-byte BYTE-array element, not aligned dwords)
    *(uint32_t *)(buf + 0x50) = params->field_04;
    *(uint32_t *)(buf + 0x54) = params->field_08;
    *(uint32_t *)(buf + 0x58) = params->field_0C;
    *(uint32_t *)(buf + 0x5C) = params->field_10;
    *(uint32_t *)(buf + 0x60) = params->field_14 & 0xFEFFFFFFu;
    *(uint8_t *)(buf + 0x64) = params->field_18;
    *(uint32_t *)(buf + 0x65) = netObjectId;

    const uint32_t *posDwords = (const uint32_t *)pos;
    *(uint32_t *)(buf + 0x69) = posDwords[0];
    *(uint32_t *)(buf + 0x6D) = posDwords[1];
    uint32_t posZ = posDwords[2];
    int initFlag = g_bNetOpcodeTableInit_573d38;
    *(uint32_t *)(buf + 0x71) = posZ;

    // 0x00401d15..0x00401d55: lazy init, read [0x005745b8], CALL 0x00414650 (ECX =
    // pTransport); opcode byte = wire table [0x1C]
    if (!initFlag) {
        NetOpcodeTable_Initialize();
    }
    peerMask = g_5745b8;
    // 0x00401d4b CALL 0x00414650; its status is the return value (0x00401d55 RET 0x10)
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x1C], buf, 0x75, 1, 0);
}
RE_REPLACE_SIG(0x00401c70, CNetWorldSyncManager_SendSpawnPacket_1C, "src/game/net_sync.cpp", "83ec7c568b");

// 0x00401d60: __stdcall(int logicalOpcode), RET 4. Logical opcode -> wire byte, with
// the same lazy table-init gate (0x00401d60: MOV EAX,[0x00573d38]; TEST; JNZ skip CALL).
uint8_t __stdcall NetOpcode_GetWireByte(int logicalOpcode)
{
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    return g_abyWireOpcodeTable_573d3c[logicalOpcode];
    // 0x00401d7c: RET 4
}
RE_REPLACE_SIG(0x00401d60, NetOpcode_GetWireByte, "src/game/net_sync.cpp", "a1383d5700");

// 0x00401d80: __thiscall(SDoublyLinkedList *this_ptr, SNetDelayedEvent *pNode), RET 4.
// Unlinks one node; fixes the head side when pPrev == NULL, the tail side when
// pNext == NULL. Same two-half shape as the inline unlink in CreateEntityProxy.
void __thiscall DoublyLinkedList_UnlinkNode(SDoublyLinkedList *this_ptr, SNetDelayedEvent *pNode)
{
    // 0x00401d80..0x00401da0: head side
    SNetDelayedEvent *prev = pNode->pPrev;
    if (prev) {
        prev->pNext = pNode->pNext;
    } else {
        SNetDelayedEvent *next = pNode->pNext;
        this_ptr->pHead = next;
        if (next) {
            next->pPrev = NULL;
        }
    }

    // 0x00401da1..0x00401dbf: tail side
    SNetDelayedEvent *next = pNode->pNext;
    prev = pNode->pPrev;
    if (next) {
        next->pPrev = prev;
        return;
    }
    this_ptr->pTail = prev;
    if (prev) {
        prev->pNext = NULL;
    }
    // 0x00401dcf: RET 4
}
RE_REPLACE_SIG(0x00401d80, DoublyLinkedList_UnlinkNode, "src/game/net_sync.cpp", "8b44240456");

// 0x00401dd0: __thiscall(CFreeListPool *this_ptr, int count), RET 4. NOT TESTABLE (CRT
// heap): allocates one slab of count 0x114-byte delayed-event nodes, records the slab in
// the pool's pBlockArray CDynArray, and chains the nodes onto pFreeHead.
// ASM-CHECKED IN FULL THIS SESSION (address comments below).
int __thiscall CFreeListPool_Grow_0x114(CFreeListPool *this_ptr, int count)
{
    // 0x00401de1..0x00401df0: size = count * 0x114 via LEA/SHL/SUB/LEA/SHL, CRT_malloc
    void *slab = CRT_malloc((size_t)(count * 0x114));
    if (!slab) {
        // 0x00401dfb..0x00401dfd
        return 0;
    }

    // 0x00401e03..0x00401e15: pBlockArray NULL -> return 0 (CMP EBP,EAX: the slab pointer
    // is still kept; only the array object is tested)
    CDynArray *arr = this_ptr->pBlockArray;
    if (!arr) {
        return 0;
    }

    // 0x00401e1c..0x00401e67: CDynArray grow at the tail (realloc via 0x005231c0,
    // capacity += nGrowBy, zero the new tail iff bZeroInit)
    int32_t insertIdx = arr->nCount;
    int32_t cap = arr->nCapacity;
    if (insertIdx == cap) {
        int32_t newBytes = (cap + arr->nGrowBy) * arr->nElemSize;
        int32_t oldBytes = cap * arr->nElemSize;
        void *newData = CRT_realloc(arr->pData, (size_t)newBytes);
        if (!newData) {
            return 0;
        }
        int32_t newCap = arr->nCapacity + arr->nGrowBy;
        int32_t zeroInit = arr->bZeroInit;
        arr->pData = newData;
        arr->nCapacity = newCap;
        if (zeroInit) {
            memset((uint8_t *)newData + oldBytes, 0, (size_t)(newBytes - oldBytes));
        }
    }

    // 0x00401e69..0x00401eb2: insert the slab pointer at insertIdx (shift tail via
    // 0x00527ee0 when any), then nCount++
    int32_t elemSize = arr->nElemSize;
    uint8_t *slotPtr = (uint8_t *)arr->pData + insertIdx * elemSize;
    int32_t tailCount = arr->nCount - insertIdx;
    if (tailCount > 0) {
        CRT_memmove(slotPtr + elemSize, slotPtr, (size_t)(tailCount * elemSize));
    }
    memcpy(slotPtr, &slab, (size_t)arr->nElemSize);
    arr->nCount++;

    // 0x00401eb3..0x00401eee: count > 0 - chain every node (0x00401ec4 loop: node[i]
    // .pNext = node[i+1] INCLUDING the last one, whose pNext temporarily holds
    // slab+count*0x114), FIRST = slab (EDI set at 0x00401ec8), LAST = the node at
    // i == count-1 (EBX set at 0x00401ece), then 0x00401ee5: LAST->pNext = old
    // pFreeHead, 0x00401ee7: pFreeHead = FIRST. Final memory equals chaining only to
    // count-1 nodes.
    if (count > 0) {
        SNetDelayedEvent *cur = (SNetDelayedEvent *)slab;
        for (int32_t i = 0; i < count - 1; ++i) {
            cur->pNext = (SNetDelayedEvent *)((uint8_t *)cur + 0x114);
            cur = (SNetDelayedEvent *)((uint8_t *)cur + 0x114);
        }
        cur->pNext = (SNetDelayedEvent *)this_ptr->pFreeHead;
        this_ptr->pFreeHead = slab;
        return 1;
    }
    // 0x00401ef8..0x00401f16 (JLE at 0x00401eb7): the ORIGINAL uses the count VALUE as
    // a node pointer: EBX = EDI = count, MOV ECX,[this]; MOV [EBX],ECX; MOV [this],EDI.
    // With count == 0 that is a write to address 0 (crash); with count < 0 a wild write.
    // Reproduced faithfully (the caller at 0x004018b9/0x004018ca tests growCount != 0
    // first, and the Ctor stores 0x10, so it never runs in practice).
    SNetDelayedEvent *bogus = (SNetDelayedEvent *)(intptr_t)count;
    bogus->pNext = (SNetDelayedEvent *)this_ptr->pFreeHead;
    this_ptr->pFreeHead = bogus;
    return 1;
    // 0x00401eee / 0x00401f0a: MOV EAX,1; RET 4
}
RE_REPLACE_SIG(0x00401dd0, CFreeListPool_Grow_0x114, "src/game/net_sync.cpp", "83ec085355");

// ---------------------------------------------------------------------------
// chunk 3 (P112d_prep)

// 0x00401f30: __thiscall(CFreeListPool *this_ptr, int count), RET 4. NOT TESTABLE (CRT
// heap): exact twin of CFreeListPool_Grow_0x114 with node size 0x134 (net entity
// proxies): allocates one slab of count 0x134-byte nodes, records the slab pointer in
// the pool's pBlockArray CDynArray at index nCount, and chains the nodes onto pFreeHead.
// ASM-CHECKED IN FULL THIS SESSION (address comments below).
int __thiscall CFreeListPool_Grow_0x134(CFreeListPool *this_ptr, int count)
{
    // 0x00401f3d..0x00401f53: size = count * 0x134 (LEA/SHL chain), CRT_malloc; the slab
    // lands in a stack local ([ESP+0x10] after the four register pushes), 'this' in
    // [ESP+0x14] - neither is stored into the pool before the tests below
    void *slab = CRT_malloc((size_t)(count * 0x134));
    if (!slab) {
        // 0x00401f5a..0x00401f5c -> 0x00402077: XOR EAX,EAX; RET 4
        return 0;
    }

    // 0x00401f62..0x00401f67: pBlockArray NULL -> return 0 (the slab leaks; as in 0x114)
    CDynArray *arr = this_ptr->pBlockArray;
    if (!arr) {
        return 0;
    }

    // 0x00401f6d..0x00401f75: grow the slab-array only when nCount == nCapacity
    int32_t insertIdx = arr->nCount;
    int32_t cap = arr->nCapacity;
    if (insertIdx == cap) {
        // 0x00401f77..0x00401f97: newBytes=(nCapacity+nGrowBy)*nElemSize,
        // oldBytes=nCapacity*nElemSize, realloc via 0x005231c0; failure -> return 0
        // (arr->pData left untouched - the old array and the slab both leak)
        int32_t newBytes = (cap + arr->nGrowBy) * arr->nElemSize;
        int32_t oldBytes = cap * arr->nElemSize;
        void *newData = CRT_realloc(arr->pData, (size_t)newBytes);
        if (!newData) {
            return 0;
        }
        // 0x00401f9d..0x00401faf: nGrowBy/nCapacity/bZeroInit re-read AFTER the realloc;
        // pData and nCapacity are stored, then the new tail is zeroed iff bZeroInit
        int32_t newCap = arr->nCapacity + arr->nGrowBy;
        int32_t zeroInit = arr->bZeroInit;
        arr->pData = newData;
        arr->nCapacity = newCap;
        if (zeroInit) {
            memset((uint8_t *)newData + oldBytes, 0, (size_t)(newBytes - oldBytes));
        }
    }

    // 0x00401fc7..0x00401fe5: insert at insertIdx: shift the existing tail up via
    // 0x00527ee0 only when nCount - insertIdx > 0 (JLE guard 0x00401fda)
    int32_t elemSize = arr->nElemSize;
    uint8_t *slotPtr = (uint8_t *)arr->pData + insertIdx * elemSize;
    int32_t tailCount = arr->nCount - insertIdx;
    if (tailCount > 0) {
        CRT_memmove(slotPtr + elemSize, slotPtr, (size_t)(tailCount * elemSize));
    }
    // 0x00401fed..0x00402004: REP MOVSD/MOVSB copies nElemSize bytes from &slab (the
    // array element IS the raw block pointer); 0x00402006..0x0040200e: nCount++
    memcpy(slotPtr, &slab, (size_t)arr->nElemSize);
    arr->nCount++;

    // 0x00402011..0x0040204c: count > 0. The loop at 0x00402022 writes node+0x134 into
    // the first dword of EVERY node (0x0040202e/0x00402035 - the last node temporarily
    // holds a past-the-slab pointer), FIRST = slab (EDI set 0x00402026), LAST = node
    // i == count-1 (EBX set 0x0040202c); 0x00402043: LAST->first = old pFreeHead
    // (overwrites the temp value), 0x00402045: pFreeHead = FIRST. Final memory equals
    // chaining only to count-1 nodes, exactly as in 0x00401dd0.
    if (count > 0) {
        uint8_t *cur = (uint8_t *)slab;
        for (int32_t i = 0; i < count - 1; ++i) {
            *(uint8_t **)(cur + 0x00) = cur + 0x134;
            cur += 0x134;
        }
        *(void **)cur = this_ptr->pFreeHead;
        this_ptr->pFreeHead = slab;
        return 1;
    }
    // 0x00402056..0x00402074 (JLE at 0x00402015): the ORIGINAL uses the count VALUE as
    // a node pointer: EBX = EDI = [ESP+0x1c] = count, MOV ECX,[this]; MOV [EBX],ECX;
    // MOV [this],EDI. With count == 0 a write to address 0; count < 0 a wild write
    // (same genuine bug as 0x00401dd0). Reproduced faithfully; the caller at 0x0040161c
    // tests growCount != 0 first (and the Ctor stores 0x10), so it never runs.
    void *bogus = (void *)(intptr_t)count;
    *(void **)bogus = this_ptr->pFreeHead;
    this_ptr->pFreeHead = bogus;
    return 1;
    // 0x00402047 / 0x00402068: MOV EAX,1; RET 4
}
RE_REPLACE_SIG(0x00401f30, CFreeListPool_Grow_0x134, "src/game/net_sync.cpp", "83ec088b44");

// 0x00402230: __thiscall(CNetEntityProxy *this_ptr), RET 0. NOT TESTABLE (CRT heap):
// starts the proxy's OWN 0x114-byte delayed-event node pool (+0x10/+0x14/+0x18, same
// CDynArray shape as the manager Ctor's) and zeroes +0x00/+0x04/+0x0c/+0x1c/+0x20/
// +0x12c. +0x08 pNetTransport and the +0x24..+0x128 coalesce area are NOT touched.
// ASM-CHECKED IN FULL THIS SESSION (address comments below).
CNetEntityProxy *__thiscall CNetEntityProxy_Ctor(CNetEntityProxy *this_ptr)
{
    // 0x00402239..0x00402240: +0x14 growCount = 0x10, +0x10 pFreeList = NULL (EBX)
    this_ptr->delayedPacketGrowCount = 0x10;
    this_ptr->pDelayedPacketFreeList = nullptr;

    // 0x00402237/0x00402243: slab-array header via CRT_malloc(0x18)
    CDynArray *pSlabs = (CDynArray *)CRT_malloc(sizeof(CDynArray));
    if (!pSlabs) {
        // 0x0040224d..0x00402253: header NULL -> store 0, the buffer block is skipped
        pSlabs = nullptr;
    } else {
        // 0x00402255..0x0040225c: first block-pointer array CRT_malloc(0x20)
        void *pBuf = CRT_malloc(0x20);
        pSlabs->pData = pBuf;          // 0x00402261: stored BEFORE the NULL test
        if (!pBuf) {
            Mem_Free(pSlabs);          // 0x00402265..0x0040226b, then store 0
            pSlabs = nullptr;
        } else {
            pSlabs->nCount = 0;        // 0x00402277
            pSlabs->nElemSize = 4;     // 0x0040227a
            pSlabs->nCapacity = 8;     // 0x0040227d
            pSlabs->nGrowBy = 4;       // 0x00402284
            pSlabs->bZeroInit = 0;     // 0x00402287
        }
    }

    // 0x0040228a..0x0040229b: store order as in asm (tail before head)
    this_ptr->pDelayedPacketSlabArray = pSlabs;  // +0x18
    this_ptr->pDelayedPacketListTail = nullptr;  // +0x20
    this_ptr->pDelayedPacketListHead = nullptr;  // +0x1c
    this_ptr->pEntity = nullptr;                 // +0x00
    this_ptr->uNetObjectId = 0;                  // +0x04
    this_ptr->nSequenceNum = 0;                  // +0x0c
    this_ptr->bCoalesceActive = 0;               // +0x12c
    // 0x004022a1: MOV EAX,EDI; POP EDI/ESI/EBX; RET
    return this_ptr;
}
RE_REPLACE_SIG(0x00402230, CNetEntityProxy_Ctor, "src/game/net_sync.cpp", "5356578bf9");

// 0x004022b0: __thiscall(CNetEntityProxy *this_ptr, CGameEntity *pEntity), RET 4.
// Stores pEntity at +0x00 FIRST (image bytes read this session: 8b 44 24 04 / 85 c0 /
// 89 01 / 74 09), then when non-NULL copies the entity's net object id at +0x470c
// (8b 80 0c 47 00 00) into +0x04.
void __thiscall CNetEntityProxy_BindEntity(CNetEntityProxy *this_ptr, CGameEntity *pEntity)
{
    this_ptr->pEntity = pEntity;
    if (pEntity) {
        this_ptr->uNetObjectId = *(const uint32_t *)((const uint8_t *)pEntity + 0x470c);
    }
    // 0x004022c3: RET 4
}
RE_REPLACE_SIG(0x004022b0, CNetEntityProxy_BindEntity, "src/game/net_sync.cpp", "8b44240485");

// 0x004022d0: __thiscall(CNetEntityProxy *this_ptr, const void *pCoords, uint32_t val),
// RET 8. Logical opcode 0x1D (20-byte {id,seq,x,y,val} packet): when the coalesce buffer
// is active it is re-armed by flushing the pending pairs through NetSend_CoalescedPairs_1E
// (0x004081d0) first; then the packet goes out via CNetTransport_SendPacketByPeerMask.
int __thiscall CNetEntityProxy_SendOpcode_1D(CNetEntityProxy *this_ptr, const void *pCoords, uint32_t val)
{
    // 0x004022d7..0x004022e6 (bytes 8b 46 08 / 85 c0 / 75 0c / b8 01): no transport -> 1
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x004022e9..0x00402347: coalesce buffer armed: clear +0x12c, flush the pending
    // pairs when coalesceCount != 0, and re-arm +0x12c on success
    if (this_ptr->bCoalesceActive != 0) {
        uint8_t count = this_ptr->coalesceCount;  // 0x004022f3 (before the clear)
        this_ptr->bCoalesceActive = 0;            // 0x004022f6
        int res;
        if (count == 0) {
            res = 1;                              // 0x00402304
        } else {
            this_ptr->coalesceObjectId = this_ptr->uNetObjectId; // 0x0040230b..11
            this_ptr->nSequenceNum++;                            // 0x00402313..17
            this_ptr->coalesceSeq = this_ptr->nSequenceNum;      // 0x0040231a
            // 0x0040231d..25: ECX = [[0x00574644]] (transport),
            // EDX = LEA [self+0x24] (fastcall ECX/EDX)
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                            &this_ptr->coalesceObjectId);
        }
        if (!res) {
            return 0;                             // 0x0040232c JZ 0x004023ca
        }
        this_ptr->bCoalesceActive = 1;            // 0x00402335
        if (this_ptr->pNetTransport) {            // 0x00402332: [self+8] RE-READ
            this_ptr->coalesceCount = 0;          // 0x00402343
        }
    }

    // 0x00402357..0x0040238b: packet = { id, ++seq, coords[0], coords[1], val }
    // (seq [self+0xc]+1 stored back at 0x00402357..62, packet[0]=id 0x00402365,
    // packet[1]=seq 0x00402387, packet[2/3] = pCoords dwords 0x00402369/6e ->
    // 0x00402374/8b, packet[4] = val as a FULL dword 0x00402370 -> 0x0040237e)
    uint32_t packet[5];
    uint32_t seq = this_ptr->nSequenceNum + 1;
    this_ptr->nSequenceNum = seq;
    packet[0] = this_ptr->uNetObjectId;
    packet[1] = seq;
    packet[2] = ((const uint32_t *)pCoords)[0];
    packet[3] = ((const uint32_t *)pCoords)[1];
    packet[4] = val;

    // 0x00402378/8f: transport = [[0x00574644]] (loaded BEFORE the lazy-init gate at
    // 0x00402382..95); wire byte table read AFTER it (0x004023a5/0x004023b0 [tbl+0x1d])
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    uint32_t peerMask = g_5745b8;   // 0x0040239a
    return CNetTransport_SendPacketByPeerMask(
        pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x1D], packet, 0x14, 1, 0);
    // epilogue RET 0x8 (0x00402354; the 0x00414650 call tail beyond 0x004023bb not
    // re-read - same 6-push/ECX=transport/RET 0x18 ABI verified for 0x00401c70)
}
RE_REPLACE_SIG(0x004022d0, CNetEntityProxy_SendOpcode_1D, "src/game/net_sync.cpp", "83ec14568b");

// 0x004023e0: __thiscall(CNetEntityProxy *this_ptr), RET 0. Arms the coalesce buffer:
// +0x12c = 1; coalesceCount (byte +0x2c) = 0 only when a transport is set.
// Image bytes: 8b 51 08 (EDX=[self+8] read FIRST) / b8 01 00 00 00 / 85 d2 /
// 89 81 2c 01 00 00 ([self+0x12c]=EAX=1) - TEST is on the EARLIER [self+8] load.
int __thiscall CNetEntityProxy_ResetCoalesceState(CNetEntityProxy *this_ptr)
{
    void *pTransport = this_ptr->pNetTransport;
    this_ptr->bCoalesceActive = 1;
    if (pTransport) {
        this_ptr->coalesceCount = 0;
    }
    // 0x004023f6: RET 0. EAX is never reloaded after b8 01 00 00 00 (0x004023e5), so the
    // function always "returns" 1; the caller at 0x004026f3 TESTs EAX, so model it int.
    return 1;
}
RE_REPLACE_SIG(0x004023e0, CNetEntityProxy_ResetCoalesceState, "src/game/net_sync.cpp", "8b5108b801");

// 0x00402400: __thiscall(CNetEntityProxy *this_ptr, const void *param1, uint32_t param2,
// uint8_t param3), RET 0xc. Logical opcode 0x1F: 20-byte packet {id, ++seq, param1[0],
// param1[1], {param2 byte, param3 byte}} - the TOP TWO BYTES of packet[4] are stack
// residue in the original (0x00402449/52 store only the two bytes into [ESP+0x14]);
// the uint32_t packet[5] here is equally uninitialized, so the same residue is sent.
int __thiscall CNetEntityProxy_SendTileFlag_1F(CNetEntityProxy *this_ptr, const void *param1, uint32_t param2, uint8_t param3)
{
    // 0x00402400..0x00402412: no transport -> return 1 (RET 0xc at 0x00402412)
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402415..0x00402452: packet build (id 0x0040241c, ++seq 0x0040241b/2d,
    // param1 dwords 0x0040242a/31 -> 0x00402437/3f, param2 byte 0x00402433->0x00402449,
    // param3 byte 0x0040243b->0x00402452)
    uint32_t packet[5];
    uint32_t seq = this_ptr->nSequenceNum + 1;
    this_ptr->nSequenceNum = seq;
    packet[0] = this_ptr->uNetObjectId;
    packet[1] = seq;
    packet[2] = ((const uint32_t *)param1)[0];
    packet[3] = ((const uint32_t *)param1)[1];
    *(uint8_t *)&packet[4] = (uint8_t)param2;
    *((uint8_t *)&packet[4] + 1) = param3;

    // 0x00402443/56: transport = [[0x00574644]] (before the lazy gate 0x0040244d..5c);
    // wire byte [tbl+0x1f] at 0x00402466/72; peerMask [0x005745b8] 0x00402461;
    // CALL 0x00414650 with ECX = transport at 0x00402484
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(
        pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x1F], packet, 0x14, 1, 0);
    // 0x0040248b..0x0040248f: POP ESI; ADD ESP,0x14; RET 0xc
}
RE_REPLACE_SIG(0x00402400, CNetEntityProxy_SendTileFlag_1F, "src/game/net_sync.cpp", "8b410883ec");

// 0x004024a0: __thiscall(CNetEntityProxy *this_ptr, int flag), RET 4. Flushes the
// coalesce buffer through NetSend_CoalescedPairs_1E: +0x12c cleared FIRST (before the
// transport test, 0x004024a6); returns 1 when there is no transport or when
// flag == 0 and coalesceCount == 0; flag != 0 marks the flush final via
// OR coalesceCount, 0x80 (0x004024e9).
int __thiscall CNetEntityProxy_FlushCoalesceBuffer(CNetEntityProxy *this_ptr, int flag)
{
    // 0x004024a0..0x004024b8: EAX = [self+8]; +0x12c = 0; no transport -> 1
    void *pTransport = this_ptr->pNetTransport;
    this_ptr->bCoalesceActive = 0;
    if (!pTransport) {
        return 1;
    }
    // 0x004024bb..0x004024d0: proceed iff flag != 0 OR coalesceCount != 0
    if (!flag && this_ptr->coalesceCount == 0) {
        return 1;
    }

    // 0x004024d3..0x004024e7: coalesceObjectId = id (EDX = LEA [self+0x24] at
    // 0x004024d6), ++seq, coalesceSeq = new seq; flag != 0 -> OR byte [self+0x2c], 0x80
    this_ptr->coalesceObjectId = this_ptr->uNetObjectId;
    this_ptr->nSequenceNum++;
    this_ptr->coalesceSeq = this_ptr->nSequenceNum;
    if (flag) {
        this_ptr->coalesceCount |= 0x80;
    }
    // 0x004024ed..0x004024f5: ECX = [[0x00574644]], EDX = &coalesceObjectId; the EAX
    // result is returned; RET 4 (0x004024fb)
    return NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                     &this_ptr->coalesceObjectId);
}
RE_REPLACE_SIG(0x004024a0, CNetEntityProxy_FlushCoalesceBuffer, "src/game/net_sync.cpp", "8b41085685");

// 0x00402500: __thiscall(CNetEntityProxy *this_ptr, const uint8_t *pPair), RET 4.
// Logical opcode 0x1E coalescing: appends the pair {pPair[0], pPair[4]} at
// coalescePairs[count*2 .. count*2+1] and increments coalesceCount. When the count
// reaches 0x7E the buffer is full: flush it through NetSend_CoalescedPairs_1E (header
// coalesceObjectId/++nSequenceNum written inline, 0x00402542..5f), then re-arm
// bCoalesceActive = 1 and clear coalesceCount (both only when pNetTransport != NULL,
// read AFTER the flush, 0x00402574/7b). Any other path returns 1; a failed flush
// returns 0. Self-tested (count is kept < 0x7E in the test, so 0x004081d0 is not
// reached); the flush-tail body was already seen in the session-312 asm slice
// (head 0x00402500..: pair stores at +0x2d, CMP 0x7e at 0x00402537).
int __thiscall CNetEntityProxy_AppendCoalescedPair_1E(CNetEntityProxy *this_ptr, const uint8_t *pPair)
{
    // 0x00402503..0x00402508: no transport -> 1
    if (this_ptr->pNetTransport) {
        // 0x0040250e..0x00402537: append pair byte, coalesceCount++ (byte), CMP 0x7E
        uint8_t idx = this_ptr->coalesceCount;
        this_ptr->coalescePairs[idx * 2] = pPair[0];
        idx = this_ptr->coalesceCount;
        this_ptr->coalescePairs[idx * 2 + 1] = pPair[4];
        uint8_t nextIdx = this_ptr->coalesceCount + 1;
        this_ptr->coalesceCount = nextIdx;
        if (nextIdx == 0x7E) {
            // 0x00402539..0x00402570: +0x12c = 0 BEFORE the re-test of [self+8];
            // no transport -> res = 1, else write header + call 0x004081d0
            void *pTrans = this_ptr->pNetTransport;
            this_ptr->bCoalesceActive = 0;
            int res;
            if (!pTrans) {
                res = 1;
            } else {
                this_ptr->coalesceObjectId = this_ptr->uNetObjectId;
                uint32_t seq = this_ptr->nSequenceNum + 1;
                this_ptr->nSequenceNum = seq;
                this_ptr->coalesceSeq = seq;
                res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                                &this_ptr->coalesceObjectId);
            }
            if (!res) {
                return 0;
            }
            // 0x00402574..0x00402595: re-read [self+8]; +0x12c = 1; count = 0 iff
            // the re-read transport is non-NULL
            void *pTransAfter = this_ptr->pNetTransport;
            this_ptr->bCoalesceActive = 1;
            if (pTransAfter) {
                this_ptr->coalesceCount = 0;
                return 1;
            }
        }
    }
    // 0x00402598..0x0040259e
    return 1;
}
RE_REPLACE_SIG(0x00402500, CNetEntityProxy_AppendCoalescedPair_1E, "src/game/net_sync.cpp", "568bf18b46");

// 0x004025b0: __thiscall(CNetEntityProxy *this_ptr), RET 0. Logical opcode 0x20:
// flushes an active coalesce buffer (0x004081d0, EDX = LEA [self+0x24], 0x004025fb..03),
// failure -> 0 (0x00402608 JZ -> 0x00402687 XOR EAX), success re-arms +0x12c = 1 and
// clears coalesceCount only if [self+8] re-reads non-NULL (0x0040260c..1d); then an
// 8-byte packet {uNetObjectId, ++nSequenceNum} (0x0040262f..44) and the send through
// CNetTransport_SendPacketByPeerMask (ECX = [[0x00574644]] read at 0x0040263d/48 BEFORE
// the lazy opcode gate 0x0040264a..58; wire byte [tbl+0x20] 0x0040266f). ASM-CHECKED IN
// FULL this session (session 313); NOT self-testable (needs a live transport).
int __thiscall CNetEntityProxy_SendOpcode_20(CNetEntityProxy *this_ptr)
{
    // 0x004025b6..0x004025c6: no transport -> 1
    if (!this_ptr->pNetTransport) {
        return 1;
    }
    // 0x004025c7..0x00402603: +0x12c != 0 -> +0x12c = 0 (count byte read FIRST,
    // 0x004025d1/ce); count == 0 -> res = 1, else header + 0x004081d0
    if (this_ptr->bCoalesceActive != 0) {
        uint8_t count = this_ptr->coalesceCount;
        this_ptr->bCoalesceActive = 0;
        int res;
        if (count == 0) {
            res = 1;
        } else {
            this_ptr->coalesceObjectId = this_ptr->uNetObjectId;
            uint32_t seq = this_ptr->nSequenceNum + 1;
            this_ptr->nSequenceNum = seq;
            this_ptr->coalesceSeq = seq;
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                            &this_ptr->coalesceObjectId);
        }
        // 0x00402608..0x0040261f (failure -> 0 via 0x00402687)
        if (!res) {
            return 0;
        }
        void *pTrans = this_ptr->pNetTransport;
        this_ptr->bCoalesceActive = 1;
        if (pTrans) {
            this_ptr->coalesceCount = 0;
        }
    }

    // 0x0040262f..0x00402648: packet[0] = id (ECX = seq+1 written back to +0x0c at
    // 0x00402635/3a); transport = [[0x00574644]] read here, before the lazy gate
    uint32_t packet[2];
    uint32_t seq = this_ptr->nSequenceNum + 1;
    packet[0] = this_ptr->uNetObjectId;
    this_ptr->nSequenceNum = seq;
    packet[1] = seq;
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    // 0x0040264a..0x00402658: lazy opcode-table init
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    // 0x00402658..0x0040267d: peerMask [0x005745b8], wire [tbl+0x20], CALL 0x00414650
    uint32_t peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x20];
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, wireOp, packet, 8, 1, 0);
    // 0x00402682..0x00402686: POP ESI; ADD ESP,0xc; RET (return EAX)
}
RE_REPLACE_SIG(0x004025b0, CNetEntityProxy_SendOpcode_20, "src/game/net_sync.cpp", "83ec0c568b");

// 0x00402690: __thiscall(CNetEntityProxy *this_ptr, CFortressComponent *pComp,
// const void *pCoords, uint16_t subId, CFortressComponent *pOwnerComp,
// uint16_t compType), RET 0x14. Logical opcode 0x21 (spawn sub-object):
// flush an active coalesce buffer with the WriteHeaderIdAndSeq helper (0x004026d0..d5
// PUSH 0/bZeroSeq, CALL 0x004027c0 with EDX = LEA [self+0x24]) + 0x004081d0, then
// ResetCoalesceState 0x004023e0 (0x004026ec, EAX tested 0x004026f3 - unlike 0x004025b0
// there is NO inline re-arm, the helper does it); either failure -> 0 (0x004026f7 XOR).
// 0x1E-byte packet at 0x0040270c..74: {id F+8, ++seq F+c, pComp[+0x3f4] ? owner+0x470c : 0
// F+10, pComp+0x628 F+14, coords[0/1] F+18/1c, WORD subId F+20, WORD pOwnerComp+0x48
// F+22, WORD compType F+24}. Wire [tbl+0x21]. ASM-CHECKED IN FULL this session;
// the upper 3 bytes of the pushed wire-op arg are the table pointer here (0x00402799/
// 0x004027a4) vs the peerMask in 0x004025b0 (0x0040265d/6f) -> 0x00414650 reads only
// byte 0 of that arg (RE_NOTES 313). NOT self-testable (live transport).
int __thiscall CNetEntityProxy_SendSpawnSubObject_21(
    CNetEntityProxy *this_ptr,
    CFortressComponent *pComp,
    const void *pCoords,
    uint16_t subId,
    CFortressComponent *pOwnerComp,
    uint16_t compType)
{
    // 0x00402697..0x004026a8: no transport -> 1
    if (!this_ptr->pNetTransport) {
        return 1;
    }
    // 0x004026ab..0x004026f3: +0x12c != 0 -> +0x12c = 0 (count byte read FIRST at
    // 0x004026b5/6b8); count == 0 -> res = 1, else WriteHeaderIdAndSeq(&+0x24, 0) +
    // NetSend_CoalescedPairs_1E; then ResetCoalesceState (skipped iff res == 0,
    // JZ at 0x004026ea); either EAX == 0 -> 0
    if (this_ptr->bCoalesceActive != 0) {
        uint8_t count = this_ptr->coalesceCount;
        this_ptr->bCoalesceActive = 0;
        int res;
        if (count == 0) {
            res = 1;
        } else {
            CNetEntityProxy_WriteHeaderIdAndSeq(this_ptr, &this_ptr->coalesceObjectId, 0);
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                            &this_ptr->coalesceObjectId);
        }
        if (!res || !CNetEntityProxy_ResetCoalesceState(this_ptr)) {
            return 0;
        }
    }

    // 0x0040270c..0x0040277e: packet build (seq = [ESI+0xc]+1 written back 0x0040271a/bb)
    uint8_t packet[0x1E];
    *(uint32_t *)(packet + 0x00) = this_ptr->uNetObjectId;
    uint32_t seq = this_ptr->nSequenceNum + 1;
    this_ptr->nSequenceNum = seq;
    *(uint32_t *)(packet + 0x04) = seq;

    void *pOwnerEntity = *(void **)((uint8_t *)pComp + 0x3F4); // pComp+0x3f4, 0x0040271e
    *(uint32_t *)(packet + 0x08) = pOwnerEntity ? *(uint32_t *)((uint8_t *)pOwnerEntity + 0x470C) : 0; // 0x0040272e/36
    *(uint32_t *)(packet + 0x0C) = *(uint32_t *)((uint8_t *)pComp + 0x628); // pComp+0x628, 0x00402738
    *(uint32_t *)(packet + 0x10) = ((const uint32_t *)pCoords)[0]; // 0x0040274a
    *(uint32_t *)(packet + 0x14) = ((const uint32_t *)pCoords)[1]; // 0x0040274c
    *(uint16_t *)(packet + 0x18) = subId;                          // 0x0040274f/5c
    *(uint16_t *)(packet + 0x1A) = *(uint16_t *)((uint8_t *)pOwnerComp + 0x48); // 0x00402758/6a/7e
    *(uint16_t *)(packet + 0x1C) = compType;                       // 0x00402761/74

    // 0x0040276e..0x00402789: transport = [[0x00574644]] BEFORE the lazy gate
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    // 0x0040278e..0x004027b2: peerMask [0x005745b8], wire [tbl+0x21], CALL 0x00414650
    uint32_t peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x21];
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, wireOp, packet, 0x1E, 1, 0);
    // 0x004027b7..0x004027bc: POP EDI; POP ESI; ADD ESP,0x20; RET 0x14
}
RE_REPLACE_SIG(0x00402690, CNetEntityProxy_SendSpawnSubObject_21, "src/game/net_sync.cpp", "83ec20568b");

// 0x004027f0: __thiscall(CNetEntityProxy *this_ptr, CFortressComponent *pComp), RET 4.
// Logical opcode 0x22 (sub-object action): same flush preamble as 0x004025b0 (count byte
// read FIRST, +0x12c=0, header+0x004081d0 via the 0x004027c0 CALL at 0x00402835, failure
// -> 0 at 0x004028df, re-arm +0x12c=1 and clear count on re-read [self+8] != 0 at
// 0x00402850..61). 0x0C-byte packet {id, ++seq, pComp+0x628} (0x00402876..0x0040289f,
// NO pComp NULL guard); transport [[0x00574644]] read at 0x00402890/9a before the lazy
// gate; wire [tbl+0x22] (CL over table-ptr EAX - arg byte 0 only, see session-313 note).
// ASM-CHECKED IN FULL this session; NOT self-testable (live transport).
int __thiscall CNetEntityProxy_SendSubObjectAction_22(CNetEntityProxy *this_ptr, CFortressComponent *pComp)
{
    // 0x004027f7..0x00402808: no transport -> 1
    if (!this_ptr->pNetTransport) {
        return 1;
    }
    // 0x0040280b..0x00402843: flush active coalesce buffer
    if (this_ptr->bCoalesceActive != 0) {
        uint8_t count = this_ptr->coalesceCount;
        this_ptr->bCoalesceActive = 0;
        int res;
        if (count == 0) {
            res = 1;
        } else {
            CNetEntityProxy_WriteHeaderIdAndSeq(this_ptr, &this_ptr->coalesceObjectId, 0);
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                            &this_ptr->coalesceObjectId);
        }
        if (!res) {
            return 0;
        }
        // 0x00402850..0x00402861
        void *pTrans = this_ptr->pNetTransport;
        this_ptr->bCoalesceActive = 1;
        if (pTrans) {
            this_ptr->coalesceCount = 0;
        }
    }

    // 0x00402876..0x0040289f: packet {id, ++seq, [pComp+0x628]}
    uint32_t packet[3];
    packet[0] = this_ptr->uNetObjectId;
    uint32_t seq = this_ptr->nSequenceNum + 1;
    this_ptr->nSequenceNum = seq;
    packet[2] = *(uint32_t *)((uint8_t *)pComp + 0x628); // 0x00402888
    packet[1] = seq;

    // 0x00402890/9a: transport before the lazy gate; 0x004028ae..0x004028d2: send
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    uint32_t peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x22];
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, wireOp, packet, 0x0C, 1, 0);
    // 0x004028d7..0x004028dc: POP EDI; POP ESI; ADD ESP,0xc; RET 4
}
RE_REPLACE_SIG(0x004027f0, CNetEntityProxy_SendSubObjectAction_22, "src/game/net_sync.cpp", "83ec0c568b");

// 0x004028f0: __thiscall(CNetEntityProxy *this_ptr, CFortressComponent *pComp), RET 4.
// Logical opcode 0x23 (sub-object state): flush preamble identical to 0x004027f0
// (0x0040290b..43, failure -> 0 at 0x004029e9, re-arm 0x00402950..61).
// 0x0D-byte packet {id, ++seq, pComp+0x628, BYTE pComp+0xCC} (0x00402976..9f, NO pComp
// NULL guard); transport [[0x00574644]] read at 0x00402996/ad before the lazy gate;
// wire [tbl+0x23] (0x004029ce). ASM-CHECKED IN FULL this session; NOT self-testable.
int __thiscall CNetEntityProxy_SendSubObjectState_23(CNetEntityProxy *this_ptr, CFortressComponent *pComp)
{
    // 0x004028f7..0x00402908: no transport -> 1
    if (!this_ptr->pNetTransport) {
        return 1;
    }
    // 0x0040290b..0x00402943: flush active coalesce buffer
    if (this_ptr->bCoalesceActive != 0) {
        uint8_t count = this_ptr->coalesceCount;
        this_ptr->bCoalesceActive = 0;
        int res;
        if (count == 0) {
            res = 1;
        } else {
            CNetEntityProxy_WriteHeaderIdAndSeq(this_ptr, &this_ptr->coalesceObjectId, 0);
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport,
                                            &this_ptr->coalesceObjectId);
        }
        if (!res) {
            return 0;
        }
        // 0x00402950..0x00402961
        void *pTrans = this_ptr->pNetTransport;
        this_ptr->bCoalesceActive = 1;
        if (pTrans) {
            this_ptr->coalesceCount = 0;
        }
    }

    // 0x00402976..0x004029a9: packet {id, ++seq, [pComp+0x628], byte [pComp+0xCC]}
    uint8_t packet[0x0D];
    *(uint32_t *)(packet + 0x00) = this_ptr->uNetObjectId;
    uint32_t seq = this_ptr->nSequenceNum + 1;
    this_ptr->nSequenceNum = seq;
    uint32_t compNetId = *(uint32_t *)((uint8_t *)pComp + 0x628); // 0x00402988
    uint8_t compState = *(uint8_t *)((uint8_t *)pComp + 0xCC);    // 0x0040298e
    *(uint8_t *)(packet + 0x0C) = compState;   // 0x0040299c (byte store before dwords)
    *(uint32_t *)(packet + 0x04) = seq;        // 0x004029a5
    *(uint32_t *)(packet + 0x08) = compNetId;  // 0x004029a9

    // 0x00402996/ad: transport before the lazy gate; 0x004029b8..0x004029dc: send
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    uint32_t peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x23];
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, wireOp, packet, 0x0D, 1, 0);
    // 0x004029e1..0x004029e6: POP EDI; POP ESI; ADD ESP,0x10; RET 4
}
RE_REPLACE_SIG(0x004028f0, CNetEntityProxy_SendSubObjectState_23, "src/game/net_sync.cpp", "83ec10568b");

// 0x004029f0: __thiscall(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pCoords,
// uint32_t param3, CProjectileOrEffect *pProj), RET 0x10. Targeted-weapon packet,
// UNSEQUENCED (packet+0x04 = 0, 0x00402a10, nSequenceNum untouched). 0x1E-byte packet:
// {id, 0, coords[0/1], param3, pProj+0x218, BYTE [pProj+0x144], BYTE pProj+0x10C,
// (pProj+0x110 ? [owner+0x470c] : 0) at +0x1A (unaligned dword store 0x00402a61/67)}.
// Peer mask from the 16-byte-slot table 0x005422c0 at slot (id >> CL) << 4 with shift
// [transport+0x50] (0x00402a7a/7c: MOV EAX,[EAX]; MOV ECX,[EAX+0x50]; 0x00402a7f..84,
// NO index mask - x86 SHR uses CL implicitly mod 32). The wire/opcode arg is the RAW
// opcode parameter (0x00402a92 = the arg slot), not a wire-table byte. No register
// pushes; RET 0x10. ASM-CHECKED IN FULL this session; NOT self-testable (live transport).
int __thiscall CNetEntityProxy_SendTargetedWeaponPacket(
    CNetEntityProxy *this_ptr,
    uint32_t opcode,
    const void *pCoords,
    uint32_t param3,
    CProjectileOrEffect *pProj)
{
    // 0x004029f0..0x00402a02: no transport -> 1
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402a05..0x00402a67: packet build (id from [self+4] at 0x00402a09, kept in
    // EDX for the 0x00402a7f shift; pCoords arg at 0x00402a05)
    uint8_t packet[30];
    uint32_t netObjId = this_ptr->uNetObjectId;
    *(uint32_t *)(packet + 0x00) = netObjId;
    *(uint32_t *)(packet + 0x04) = 0;                            // 0x00402a10 unsequenced
    *(uint32_t *)(packet + 0x08) = ((const uint32_t *)pCoords)[0]; // 0x00402a18
    *(uint32_t *)(packet + 0x0C) = ((const uint32_t *)pCoords)[1]; // 0x00402a1a
    *(uint32_t *)(packet + 0x10) = param3;                       // 0x00402a21/2d
    *(uint32_t *)(packet + 0x14) = *(uint32_t *)((uint8_t *)pProj + 0x218); // 0x00402a31
    *(uint8_t *)(packet + 0x18) = **(uint8_t **)((uint8_t *)pProj + 0x144);  // 0x00402a3b/41, NO NULL guard
    *(uint8_t *)(packet + 0x19) = *(uint8_t *)((uint8_t *)pProj + 0x10C);    // 0x00402a47
    void *pOwner = *(void **)((uint8_t *)pProj + 0x110);                     // 0x00402a4d
    if (pOwner) {
        *(uint32_t *)(packet + 0x1A) = *(uint32_t *)((uint8_t *)pOwner + 0x470C); // 0x00402a5b
    } else {
        *(uint32_t *)(packet + 0x1A) = 0;                                        // 0x00402a67
    }

    // 0x00402a6f..0x00402a8e: transport, shift [transport+0x50], slot (id >> shift) << 4
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    uint32_t shift = *(uint32_t *)((uint8_t *)pTransport + 0x50);
    uint32_t peerIndex = netObjId >> (shift & 0x1F); // C: & 0x1F = the x86 SHR behaviour
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[peerIndex << 2]; // 16-byte stride (<<2 dwords)

    // 0x00402a92..0x00402a9f: CALL 0x00414650 with the RAW opcode arg (no wire table).
    // 00402a92 MOV ECX,[ESP+0x30] (the full 32-bit arg1 slot) + 00402a9b PUSH ECX:
    // no 8-bit truncation (F5/A957h, second check A757h).
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, opcode, packet, 0x1E, 1, 0);
    // 0x00402aa4..0x00402aa7: ADD ESP,0x20; RET 0x10
}
RE_REPLACE_SIG(0x004029f0, CNetEntityProxy_SendTargetedWeaponPacket, "src/game/net_sync.cpp", "8b410883ec");

// 0x004027c0: __thiscall(CNetEntityProxy *this_ptr, void *pHeader, int bZeroSeq), RET 8.
// Writes the 8-byte packet header at pHeader: {uNetObjectId, bZeroSeq ? 0 : ++nSequenceNum}.
// bZeroSeq != 0 leaves nSequenceNum untouched (the "unsequenced" packets use it, e.g. the
// 0x004029f0 weapon packet writes its seq 0 inline though - this helper is used by the
// 0x21/0x22/0x23 flush sites). Self-tested.
void __thiscall CNetEntityProxy_WriteHeaderIdAndSeq(CNetEntityProxy *this_ptr, void *pHeader, int bZeroSeq)
{
    // 0x004027c0..0x004027e7
    *(uint32_t *)pHeader = this_ptr->uNetObjectId;
    if (bZeroSeq) {
        *((uint32_t *)pHeader + 1) = 0;
    } else {
        uint32_t seq = this_ptr->nSequenceNum + 1;
        this_ptr->nSequenceNum = seq;
        *((uint32_t *)pHeader + 1) = seq;
    }
}
RE_REPLACE_SIG(0x004027c0, CNetEntityProxy_WriteHeaderIdAndSeq, "src/game/net_sync.cpp", "8b4424048b");

// I62 chunk (M113, P113a): the 0x28/0x29/0x2A/0x2B/0x30/0x31 proxy senders. Bodies below
// are ASM-CHECKED IN FULL this session (fnctx.py, one function per call); every one ends
// in CNetTransport_SendPacketByPeerMask (0x00414650, 6-push shape confirmed at
// 0x00402b23..0x00402b46) with the transport read from [[0x00574644]] and CACHED before
// the NetOpcodeTable_Initialize call (0x00402af6/0x00402b09: ESI = pTransport survives the
// CALL, the global is not re-read after it).

// 0x00402ab0: __thiscall(CNetEntityProxy *this_ptr, uint32_t param1, uint8_t param2,
// const void *param3), RET 0xC. UNSEQUENCED 0x28 effect packet, 0x19 bytes:
// {uNetObjectId, 0 (0x00402ae3), param1, param3[0], param3[1], param3[2], BYTE param2}.
// Per-peer mask (NOT the broadcast mask): 0x00402b18 MOV ECX,[ESI+0x50] = transport+0x50
// shift, 0x00402b21 SHR, 0x00402b32 SHL 4, 0x00402b35 MOV EAX,[EAX+0x5422c0] - no index
// mask. Callers: 0x0046b7ac (SpawnHexSurfaceEffect), 0x0046c78f. NOT self-testable (live
// transport). projectile.cpp:1370 already RE_FUNCs this VA under this exact name.
int __thiscall CNetEntityProxy_SendUnsequencedEffect_28(CNetEntityProxy *this_ptr, uint32_t param1, uint8_t param2, const void *param3)
{
    // 0x00402ab0..0x00402ac2
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402ac5..0x00402aff
    uint8_t packet[0x19];
    *(uint32_t *)(packet + 0x00) = this_ptr->uNetObjectId;
    *(uint32_t *)(packet + 0x04) = 0;
    *(uint32_t *)(packet + 0x08) = param1;
    *(uint32_t *)(packet + 0x0C) = ((const uint32_t *)param3)[0];
    *(uint32_t *)(packet + 0x10) = ((const uint32_t *)param3)[1];
    *(uint32_t *)(packet + 0x14) = ((const uint32_t *)param3)[2];
    *(uint8_t *)(packet + 0x18) = param2;

    // 0x00402af6..0x00402b14
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x00402b18..0x00402b4f
    uint32_t shift = *(uint32_t *)((uint8_t *)pTransport + 0x50);
    uint32_t peerIndex = this_ptr->uNetObjectId >> (shift & 0x1F); // & 0x1F = x86 SHR behaviour
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[peerIndex << 2];   // 16-byte stride (<<2 dwords)
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x28],
                                              packet, 0x19, 1, 0);
}
RE_REPLACE_SIG(0x00402ab0, CNetEntityProxy_SendUnsequencedEffect_28, "src/game/net_sync.cpp", "8b410883ec");

// 0x00402b60: __thiscall(CNetEntityProxy *this_ptr, uint32_t param1, uint8_t param2,
// const void *param3), RET 0xC. SEQUENCED 0x30 effect packet, 0x19 bytes:
// {uNetObjectId, ++nSequenceNum, param1, param3[0], param3[1], param3[2], BYTE param2}
// (packet base = ESP+0x04 at 0x00402c47 LEA ECX,[ESP+0xc] after two pushes). Flushes the
// coalesce buffer first: +0x12c cleared at 0x00402b86 BEFORE the count test, re-armed to
// 1 at 0x00402bc5 only when 0x004081d0 returned non-zero, coalesceCount zeroed at
// 0x00402bd3 only when pNetTransport is still non-NULL (0x00402bc2 re-read). res == 0 ->
// return 0 (0x00402c69 XOR EAX,EAX + the shared 0x00402bdc TEST). Broadcast mask
// [0x005745b8] here, transport re-read from the global per path (0x00402bad and
// 0x00402c11/28). Caller: 0x00466ef0 (Proj_SpawnEffect). NOT self-testable (live transport).
// projectile.h:153 already RE_FUNCs this VA under this exact name.
int __thiscall CNetEntityProxy_SendSequencedEffect_30(CNetEntityProxy *this_ptr, uint32_t param1, uint8_t param2, const void *param3)
{
    // 0x00402b60..0x00402b76
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402b79..0x00402bd7
    if (this_ptr->bCoalesceActive != 0) {
        this_ptr->bCoalesceActive = 0;
        int res;
        if (this_ptr->coalesceCount == 0) {
            res = 1;
        } else {
            this_ptr->coalesceObjectId = this_ptr->uNetObjectId;
            this_ptr->nSequenceNum++;
            this_ptr->coalesceSeq = this_ptr->nSequenceNum;
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, &this_ptr->coalesceObjectId);
        }
        if (!res) {
            return 0;
        }
        this_ptr->bCoalesceActive = 1;
        if (this_ptr->pNetTransport) {
            this_ptr->coalesceCount = 0;
        }
    }

    // 0x00402bd7..0x00402be4: EAX = 1, TEST/JNZ -> the send always runs from here
    // 0x00402be7..0x00402c28
    uint8_t packet[0x19];
    *(uint32_t *)(packet + 0x00) = this_ptr->uNetObjectId;
    *(uint32_t *)(packet + 0x04) = ++this_ptr->nSequenceNum;
    *(uint32_t *)(packet + 0x08) = param1;
    *(uint32_t *)(packet + 0x0C) = ((const uint32_t *)param3)[0];
    *(uint32_t *)(packet + 0x10) = ((const uint32_t *)param3)[1];
    *(uint32_t *)(packet + 0x14) = ((const uint32_t *)param3)[2];
    *(uint8_t *)(packet + 0x18) = param2;

    // 0x00402c11..0x00402c31: transport read and cached BEFORE the init call
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x00402c38..0x00402c66
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x30],
                                              packet, 0x19, 1, 0);
}
RE_REPLACE_SIG(0x00402b60, CNetEntityProxy_SendSequencedEffect_30, "src/game/net_sync.cpp", "83ec1c568b");

// 0x00402c70: __thiscall(CNetEntityProxy *this_ptr, uint32_t subNetId), RET 0x4.
// SEQUENCED 0x31 destroy-sub-object packet, 0x0C bytes: {uNetObjectId, ++nSequenceNum,
// subNetId} (packet base = ESP+0x04, 0x00402d3b LEA EDX,[ESP+0xc] after two pushes).
// Same coalesce flush preamble as 0x00402b60 (+0x12c cleared 0x00402c96 before the count
// test, re-armed 0x00402cd5 on success, count zeroed 0x00402ce3 only if pNetTransport is
// still non-NULL; res == 0 -> 0x00402d59 XOR EAX,EAX -> return 0). Broadcast mask
// [0x005745b8]; transport read from the global at 0x00402d07/1e and cached across the
// 0x00407520 call. Caller: 0x00419fbe (Effect_UnregisterAndBroadcastDestroy, projectile.h:152 RE_FUNC alias
// Proj_NetUnregister). NOT self-testable.
int __thiscall CNetEntityProxy_SendDestroySubObject_31(CNetEntityProxy *this_ptr, uint32_t subNetId)
{
    // 0x00402c70..0x00402c86
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402c89..0x00402ce7 (identical to the 0x00402b60 flush block)
    if (this_ptr->bCoalesceActive != 0) {
        this_ptr->bCoalesceActive = 0;
        int res;
        if (this_ptr->coalesceCount == 0) {
            res = 1;
        } else {
            this_ptr->coalesceObjectId = this_ptr->uNetObjectId;
            this_ptr->nSequenceNum++;
            this_ptr->coalesceSeq = this_ptr->nSequenceNum;
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, &this_ptr->coalesceObjectId);
        }
        if (!res) {
            return 0;
        }
        this_ptr->bCoalesceActive = 1;
        if (this_ptr->pNetTransport) {
            this_ptr->coalesceCount = 0;
        }
    }

    // 0x00402ce7..0x00402cf4: EAX = 1, TEST/JNZ -> the send always runs
    // 0x00402cf7..0x00402d1a
    uint32_t packet[3];
    packet[0] = this_ptr->uNetObjectId;
    packet[1] = ++this_ptr->nSequenceNum;
    packet[2] = subNetId;

    // 0x00402d07..0x00402d24: transport cached before the init call
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x00402d29..0x00402d56
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x31],
                                              packet, 0x0C, 1, 0);
}
RE_REPLACE_SIG(0x00402c70, CNetEntityProxy_SendDestroySubObject_31, "src/game/net_sync.cpp", "83ec0c568b");

// 0x00402d60: __thiscall(CNetEntityProxy *this_ptr, uint32_t param1, uint32_t param2),
// RET 0x8. UNSEQUENCED 0x29 peer-action packet, 0x10 bytes: {uNetObjectId, 0 (0x00402d8f),
// param1 (0x00402d80), param2 (0x00402d97)} (packet base = ESP after the SUB, id at
// [ESP+0x4] after PUSH ESI; &packet = 0x00402dca LEA EAX,[ESP+0x10] after three pushes).
// Per-peer mask like 0x00402ab0: shift [ESI+0x50] (transport cached at 0x00402d9b across
// the 0x00407520 call), id re-read from the stack at 0x00402dac, SHR/SHL 4, NO index mask.
// Callers: 0x0046d736, 0x0046d8f3, 0x0046de0d (fortress harvest/action sites;
// projectile.cpp already RE_FUNCs this VA under this name as (proxy, kind, value)).
// SELF-TESTED in st_net_sync.cpp (136a chunk 3).
int __thiscall CNetEntityProxy_SendPeerAction_29(CNetEntityProxy *this_ptr, uint32_t param1, uint32_t param2)
{
    // 0x00402d60..0x00402d72
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402d75..0x00402d97
    uint32_t packet[4];
    packet[0] = this_ptr->uNetObjectId;
    packet[1] = 0;
    packet[2] = param1;
    packet[3] = param2;

    // 0x00402d84..0x00402da7: transport cached before the init call
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x00402db0..0x00402dde
    uint32_t shift = *(uint32_t *)((uint8_t *)pTransport + 0x50);
    uint32_t peerIndex = this_ptr->uNetObjectId >> (shift & 0x1F);
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[peerIndex << 2];
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x29],
                                              packet, 0x10, 1, 0);
}
RE_REPLACE_SIG(0x00402d60, CNetEntityProxy_SendPeerAction_29, "src/game/net_sync.cpp", "8b410883ec");

// 0x00402df0: __thiscall(CNetEntityProxy *this_ptr, CGameEntity *pTargetEntity,
// const int32_t *pCoords, int32_t compType), RET 0xC. UNSEQUENCED 0x2A peer-build-tile
// packet, 0x18 bytes: {uNetObjectId, 0 (0x00402e1f), pTargetEntity[+0x470c] (0x00402e11),
// pCoords[0], pCoords[1], compType (0x00402e38 -> [ESP+0x18])}. Per-peer mask as in
// 0x00402ab0/_29 (shift [ESI+0x50] with ESI = transport cached at 0x00402e42 across the
// 0x00407520 call, id re-read at 0x00402e53, SHR / SHL 4 / no index mask).
// Callers: 0x0046cb86 and 0x0046ccba, both in ExecuteSpecialPayload (0x0046c840);
// projectile.cpp:2014 already RE_FUNCs this VA under this exact name. SELF-TESTED in
// st_net_sync.cpp (136a chunk 3; the +0x470C read at 0x00402e11 has NO NULL guard -
// the test passes a real entity buffer).
int __thiscall CNetEntityProxy_SendPeerBuildTile_2A(CNetEntityProxy *this_ptr, CGameEntity *pTargetEntity, const int32_t *pCoords, int32_t compType)
{
    // 0x00402df0..0x00402e02
    if (!this_ptr->pNetTransport) {
        return 1;
    }

    // 0x00402e05..0x00402e3e
    uint32_t packet[6];
    packet[0] = this_ptr->uNetObjectId;
    packet[1] = 0;
    packet[2] = *(const uint32_t *)((const uint8_t *)pTargetEntity + 0x470c); // entity netObjectId
    packet[3] = pCoords[0];
    packet[4] = pCoords[1];
    packet[5] = (uint32_t)compType;

    // 0x00402e38..0x00402e4e: transport cached before the init call
    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x00402e57..0x00402e85
    uint32_t shift = *(uint32_t *)((uint8_t *)pTransport + 0x50);
    uint32_t peerIndex = this_ptr->uNetObjectId >> (shift & 0x1F);
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[peerIndex << 2];
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x2A],
                                              packet, 0x18, 1, 0);
}
RE_REPLACE_SIG(0x00402df0, CNetEntityProxy_SendPeerBuildTile_2A, "src/game/net_sync.cpp", "8b410883ec");

// 0x00402ea0: __thiscall(CNetEntityProxy *this_ptr), RET 0 (c3 at 0x00402f1b/0x00402f73)
// but EAX is live: 0 on the flush-failure path (00402f74 XOR EAX,EAX) and the
// 0x00414650 result right after the RET at 00402f73 (F5/A957h) - returns int.
// SEQUENCED 0x2B entity-disconnect packet, 0x08 bytes: {uNetObjectId, ++nSequenceNum}
// (packet base = ESP+0x08 after PUSH ESI, 0x00402f54 LEA ECX,[ESP+0x10] after two pushes).
// Flush preamble differs from 0x00402b60/_31: the pNetTransport test comes FIRST
// (0x00402eb0, transport == NULL -> res = 1 without flushing), then the coalesceCount
// test; +0x12c cleared at 0x00402eb3 before both. On flush failure (0x00402f74 XOR EAX,EAX
// -> the 0x00402f13 TEST/JZ) the function returns 0 WITHOUT sending the packet; the success
// path RETs at 00402f73 with the CALL 0x00414650 result in EAX (F5/A957h; caller 0x0040641e,
// CGameEntity_TermNetReplication, ignores EAX). Broadcast mask; transport cached at 0x00402f35 across the
// 0x00407520 call. The 0x00402f0e..0x00402f15 MOV EAX,1/TEST/JZ is an original compiler
// artifact (always true). SELF-TESTED in st_net_sync.cpp (136a chunk 3; PLAIN RET,
// and [0x00574644] is dereferenced on EVERY arm - no early transport guard).
int __thiscall CNetEntityProxy_SendEntityDisconnect_2B(CNetEntityProxy *this_ptr)
{
    // 0x00402ea6..0x00402f0e
    if (this_ptr->bCoalesceActive != 0) {
        int res;
        this_ptr->bCoalesceActive = 0;
        if (!this_ptr->pNetTransport) {
            res = 1;
        } else if (this_ptr->coalesceCount == 0) {
            res = 1;
        } else {
            this_ptr->coalesceObjectId = this_ptr->uNetObjectId;
            this_ptr->nSequenceNum++;
            this_ptr->coalesceSeq = this_ptr->nSequenceNum;
            res = NetSend_CoalescedPairs_1E(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, &this_ptr->coalesceObjectId);
        }
        if (!res) {
            return 0; // 0x00402f74 XOR EAX,EAX: no disconnect packet is sent
        }
        this_ptr->bCoalesceActive = 1;
        if (this_ptr->pNetTransport) {
            this_ptr->coalesceCount = 0;
        }
    }

    // 0x00402f1c..0x00402f40: transport cached before the init call
    uint32_t packet[2];
    packet[0] = this_ptr->uNetObjectId;
    packet[1] = ++this_ptr->nSequenceNum;

    void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }

    // 0x00402f45..0x00402f6a
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x2B],
                                              packet, 0x08, 1, 0);
}
RE_REPLACE_SIG(0x00402ea0, CNetEntityProxy_SendEntityDisconnect_2B, "src/game/net_sync.cpp", "83ec0c568b");

// 0x00402f80: __thiscall(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket),
// RET 0x8 (P113b_prep; ASM-CHECKED IN FULL this session - the whole body 0x00402f80..
// 0x004030dd was read with fnctx.py). Sequence gate for every incoming entity packet:
//   * packet[+0x04] (seq) == 0            -> execute now (0x00402f93..0x00402fa7)
//   * seq == nSequenceNum + 1            -> execute now, then drain queued head nodes whose
//                                            seq became consecutive (0x0040307e..0x004030d2)
//   * otherwise                          -> queue the node in nSequenceNum order
// The node comes from the proxy's OWN pool at +0x10 (0x00402fb6 LEA ECX,[ESI+0x10] / CALL
// 0x00403c20); alloc failure returns 1 (0x00402fc0 JZ 0x004030d4), the packet is copied in
// by CNetDelayedEvent_CopyPayloadByOpcode (0x00402fc8..0x00402fd0, landed above), and
// ECX = ESI+0x1c at 0x00402fd8 is the {head,tail} facade for the list walks.
// Ordering: empty list or node < head -> head insert (0x00403056); else walk while
// node->seq > curr->seq (0x00402fe9..0x00402ff2, UNSIGNED JC/JNC at 0x00402fe7/0x00402fec);
// hit NULL -> append at tail (0x00402ff8), hit a node -> insert before it (0x00403024) or,
// when that node has no pPrev, DoublyLinkedList_PushFront (0x00403044..0x00403045).
// Drain unlink is the UnlinkNode pattern INLINED (0x004030ac..0x004030bc: head re-read,
// head+0 stored BEFORE the NULL test), and 0x004030bf/0x004030c1 store 0 into the OLD
// head's pNext unconditionally (original latent NULL write when that re-read head is 0).
int __thiscall CNetEntityProxy_QueueOrExecutePacket(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket)
{
    // 0x00402f88..0x00402f91: EBX = pPacket, EAX = pPacket[1] = seq, ESI = this
    uint32_t pktSeq = *((const uint32_t *)pPacket + 1);

    // 0x00402f8c..0x00402fa7: unsequenced packet executes immediately
    if (pktSeq == 0) {
        CNetEntityProxy_ExecutePacket(this_ptr, opcode, pPacket); // 0x00402f97..0x00402f99
        return 1;
    }

    // 0x00402faa..0x00402fb0 + 0x0040307e..0x004030d4: the next expected sequence
    if (pktSeq == this_ptr->nSequenceNum + 1) {
        CNetEntityProxy_ExecutePacket(this_ptr, opcode, pPacket); // 0x00403082..0x00403086

        SNetDelayedEvent *pQueued = this_ptr->pDelayedPacketListHead; // 0x0040308b
        while (pQueued != NULL && pQueued->nSequenceNum == this_ptr->nSequenceNum + 1) {
            // 0x0040309d..0x004030a7: payload starts at node+0x0C (the packet header)
            CNetEntityProxy_ExecutePacket(this_ptr, pQueued->opcode, &pQueued->uNetObjectId);

            // 0x004030ac..0x004030bc: unlink the current head (inlined UnlinkNode)
            SNetDelayedEvent *pHead = this_ptr->pDelayedPacketListHead;
            if (pHead != NULL) {
                SNetDelayedEvent *pNext = pHead->pNext;
                this_ptr->pDelayedPacketListHead = pNext; // stored before the NULL test
                if (pNext != NULL) {
                    pNext->pPrev = NULL;
                }
            }
            // 0x004030bf..0x004030ca: clear the OLD head's pNext unconditionally, then push
            // the executed node onto the proxy's own free list at +0x10
            pHead->pNext = NULL;
            if (pQueued != NULL) {
                pQueued->pNext = this_ptr->pDelayedPacketFreeList;
                this_ptr->pDelayedPacketFreeList = pQueued;
            }

            pQueued = this_ptr->pDelayedPacketListHead; // 0x004030cd
        }
        return 1; // 0x004030d4..0x004030dd
    }

    // 0x00402fb6..0x00402fd0: allocate a node from the proxy's own 0x114-byte pool
    SNetDelayedEvent *pNode = CFreeListPool_Alloc_0x114((CFreeListPool *)((uint8_t *)this_ptr + 0x10));
    if (pNode == NULL) {
        return 1; // 0x00402fc0 JZ 0x004030d4
    }
    CNetDelayedEvent_CopyPayloadByOpcode(pNode, opcode, pPacket);

    // 0x00402fd5..0x00402fe7: empty list, or the node precedes the head -> insert at head
    SNetDelayedEvent *pCurr = this_ptr->pDelayedPacketListHead;
    if (pCurr == NULL || pNode->nSequenceNum < pCurr->nSequenceNum) { // 0x00402fe5/fe7 CMP/JC (unsigned)
        // 0x00403056..0x0040307b (ECX = this+0x1c: [ECX] = head, [ECX+4] = tail)
        if (this_ptr->pDelayedPacketListHead != NULL) {
            this_ptr->pDelayedPacketListHead->pPrev = pNode;
        }
        pNode->pNext = this_ptr->pDelayedPacketListHead;
        pNode->pPrev = NULL;
        SNetDelayedEvent *pTail = this_ptr->pDelayedPacketListTail;
        this_ptr->pDelayedPacketListHead = pNode;
        if (pTail == NULL) {
            this_ptr->pDelayedPacketListTail = pNode;
        }
        return 1;
    }

    // 0x00402fe9..0x00402ff2: walk until curr->seq >= node->seq (0x00402fe9/0x00402fec CMP/JNC), or NULL
    do {
        if (pCurr->nSequenceNum >= pNode->nSequenceNum) {
            break;
        }
        pCurr = pCurr->pNext;
    } while (pCurr != NULL);

    // 0x00402ff4..0x00402ff6: pCurr != NULL -> insert before it (0x00403024), else append
    if (pCurr != NULL) {
        SNetDelayedEvent *pPrev = pCurr->pPrev;
        if (pPrev == NULL) {
            // 0x00403044..0x00403045: the head itself has no pPrev -> PushFront helper
            DoublyLinkedList_PushFront((SDoublyLinkedList *)&this_ptr->pDelayedPacketListHead, pNode);
            return 1;
        }
        // 0x0040302b..0x00403036
        pPrev->pNext = pNode;
        pNode->pPrev = pCurr->pPrev; // re-read at 0x0040302d
        pCurr->pPrev = pNode;
        pNode->pNext = pCurr;
        return 1;
    }

    // 0x00402ff8..0x00403021: append at the tail
    pNode->pNext = NULL;
    pNode->pPrev = this_ptr->pDelayedPacketListTail;
    if (this_ptr->pDelayedPacketListTail != NULL) {
        this_ptr->pDelayedPacketListTail->pNext = pNode;
    }
    SNetDelayedEvent *pHead2 = this_ptr->pDelayedPacketListHead;
    this_ptr->pDelayedPacketListTail = pNode;
    if (pHead2 == NULL) {
        this_ptr->pDelayedPacketListHead = pNode;
    }
    return 1;
}
RE_REPLACE_SIG(0x00402f80, CNetEntityProxy_QueueOrExecutePacket, "src/game/net_sync.cpp", "538b5c240c");

// 0x004030e0: __thiscall(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket),
// RET 8. Executes one delayed/in-order net packet on the local entity: bumps nSequenceNum
// when packet+0x04 != 0, returns pPacket when pEntity == NULL, then dispatches on the wire
// byte of logical opcodes 0x1D..0x31 (0x1D..0x30 via the g_abyWireOpcodeTable_573d3c gate, 0x31/
// 0x29/0x2A/0x2B via NetOpcode_GetWireByte). I62 chunk 2 (P113c_prep): audit fixes applied -
// 0x21/0x28/0x30 blueprint/effect stride (0x268 = 77*8 at the 0x004032ac..0x004032b5 LEA
// chain) and NO pModel NULL guard (0x00403507 CMP byte [ECX+0x1],0x3d derefs directly).
// Self-tested (300 cases): buffer-only paths; the 0x21 heap path and the fortress/effect
// callees are not entered.
int __thiscall CNetEntityProxy_ExecutePacket(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket)
{
    const uint8_t *pData = (const uint8_t *)pPacket;

    // 0x004030ec..0x004030f3: ++nSequenceNum iff packet+0x04 != 0
    if (*(const uint32_t *)(pData + 0x04) != 0) {
        this_ptr->nSequenceNum++;
    }

    // 0x004030f6..0x004030f9 / 0x004035d7: pEntity NULL -> return pPacket in EAX
    if (!this_ptr->pEntity) {
        return (int)(uintptr_t)pPacket;
    }

    // 0x004030ff..0x0040313e: logical 0x1D: add/fortify one hex
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1D]) {
        CFortress_AddOrFortifyHex(this_ptr->pEntity, pData + 0x08, *(const uint32_t *)(pData + 0x10), 1);
        return 1;
    }

    // 0x0040313f..0x004031a7: logical 0x1E: clear up to 127 hexes, then update topology
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1E]) {
        int32_t count = (int32_t)(pData[0x08] & 0x7F);
        if (count > 0) {
            const int8_t *pPairs = (const int8_t *)(pData + 0x0A);
            do {
                int32_t coords[2];
                coords[0] = (int32_t)pPairs[-1];
                coords[1] = (int32_t)pPairs[0];
                CFortress_ClearHexToEmpty(this_ptr->pEntity, coords, 1);
                CFortress_UpdateHexAndNeighborsTopology(this_ptr->pEntity, coords);
                pPairs += 2;
                count--;
            } while (count != 0);
            return 1;
        }
        return 1;
    }

    // 0x004031a8..0x0040322a: logical 0x1F: set/clear hex flag bit 0x00100000
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x1F]) {
        if (pData[0x10] != 1) {
            return 0;
        }
        uint8_t setBit = pData[0x11];
        int32_t y = *(const int32_t *)(pData + 0x08);
        int32_t x = *(const int32_t *)(pData + 0x0C);
        uint32_t *pFlag = (uint32_t *)((uint8_t *)this_ptr->pEntity + 0x5784 + (x + (y << 5)) * 4);
        if (setBit != 0) {
            *pFlag |= 0x00100000u;
        } else {
            *pFlag &= 0xFFEFFFFFu;
        }
        return 1;
    }

    // 0x0040322b..0x0040325f: logical 0x20: rebuild fortress geometry
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x20]) {
        CFortress_RebuildFortressGeometryIfDirty(this_ptr->pEntity, 1, 1);
        return 1;
    }

    // 0x00403260..0x004032fa: logical 0x21: construct a remote fortress component
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x21]) {
        void *pOwnerComp = CHashTable_FindValueByKey((uint8_t *)g_NetSession_574644 + 0x38, *(const uint32_t *)(pData + 0x08));
        void *mem = Mem_Alloc(0x6A0);
        void *pComp = NULL;
        if (mem) {
            int32_t compType = (int32_t)*(const int16_t *)(pData + 0x1C);
            int32_t compIdx = (int32_t)*(const int16_t *)(pData + 0x1A);
            int32_t subId = (int32_t)*(const int16_t *)(pData + 0x18);
            // 0x004032ac..0x004032b5: LEA chain = compIdx * 77 * 8 = compIdx * 0x268
            const void *blueprint = g_unitRecordBlock_576988 + compIdx * 0x268;
            pComp = CFortressComponent_Ctor(mem, this_ptr->pEntity, pOwnerComp, pData + 0x10, subId, blueprint, compType, 0);
        }
        if (!pComp) {
            return 0;
        }
        CFortressComponent_BindRemoteNetworkId(pComp, *(const uint32_t *)(pData + 0x0C));
        return 1;
    }

    // 0x004032fb..0x00403349: logical 0x22: reset a component's control state
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x22]) {
        void *pComp = CHashTable_FindValueByKey((uint8_t *)g_NetSession_574644 + 0x38, *(const uint32_t *)(pData + 0x08));
        if (!pComp) {
            return 0;
        }
        CFortressComponent_ResetControlState(pComp);
        return 1;
    }

    // 0x0040334a..0x004033a1: logical 0x23: state byte +0xCC (+0xCD = old +0xCC)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x23]) {
        void *pComp = CHashTable_FindValueByKey((uint8_t *)g_NetSession_574644 + 0x38, *(const uint32_t *)(pData + 0x08));
        if (!pComp) {
            return 1;
        }
        *(uint8_t *)((uint8_t *)pComp + 0xCD) = *(uint8_t *)((uint8_t *)pComp + 0xCC);
        *(uint8_t *)((uint8_t *)pComp + 0xCC) = pData[0x0C];
        return 1;
    }

    // 0x004033a2..0x0040342d: logical 0x24/0x25/0x26: weapon impact (three separate
    // table lookups in the original; all three land in the same handler)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x24]) {
        return CNetEntityProxy_HandleWeaponImpact_24_25_26(this_ptr, opcode, pPacket);
    }
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x25]) {
        return CNetEntityProxy_HandleWeaponImpact_24_25_26(this_ptr, opcode, pPacket);
    }
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x26]) {
        return CNetEntityProxy_HandleWeaponImpact_24_25_26(this_ptr, opcode, pPacket);
    }

    // 0x0040342e..0x004034ad: logical 0x28: spawn effect, then flag component +0x1C0
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x28]) {
        void *pEntity = this_ptr->pEntity;
        void *pTarget = *(void **)((uint8_t *)pEntity + 0xE4);
        if (!pTarget) {
            return 0;
        }
        const void *tmpl = (const uint8_t *)PROJ_ARCHETYPES + (int32_t)(int8_t)pData[0x18] * 0x9C; // byte view (D11)
        Proj_SpawnEffect(pTarget, tmpl, pData + 0x0C, pEntity, 0);
        void *pComp = CHashTable_FindValueByKey((uint8_t *)g_NetSession_574644 + 0x38, *(const uint32_t *)(pData + 0x08));
        if (pComp) {
            *(uint32_t *)((uint8_t *)pComp + 0x1C0) = 1;
        }
        return 1;
    }

    // 0x004034ae..0x0040352e: logical 0x30: spawn attached effect; scale +0xA8 when the
    // spawned model name starts "?=" (0x00403507: CMP byte [ECX+0x1],0x3d, NO NULL check)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x30]) {
        void *pEntity = this_ptr->pEntity;
        void *pTarget = *(void **)((uint8_t *)pEntity + 0xE4);
        if (!pTarget) {
            return 0;
        }
        const void *tmpl = (const uint8_t *)PROJ_ARCHETYPES + (int32_t)(int8_t)pData[0x18] * 0x9C; // byte view (D11)
        Proj_SpawnEffect(pTarget, tmpl, pData + 0x0C, pEntity, (int32_t)*(const uint32_t *)(pData + 0x08));
        const char *pModel = *(const char **)((uint8_t *)pTarget + 0x144);
        if (pModel[1] == '=') {
            *(float *)((uint8_t *)pTarget + 0xA8) =
                *(const float *)((const uint8_t *)this_ptr->pEntity + 0x1C18) * g_fNetEffectScale_577930;
        }
        return 1;
    }

    // 0x0040352f..0x004035cb: logical 0x31/0x29/0x2A/0x2B via NetOpcode_GetWireByte
    if (opcode == (uint32_t)NetOpcode_GetWireByte(0x31)) {
        return CNetEntityProxy_HandleDestroySubObject_31(this_ptr, pPacket);
    }
    if (opcode == (uint32_t)NetOpcode_GetWireByte(0x29)) {
        return CNetEntityProxy_HandlePeerAction_29(this_ptr, pPacket);
    }
    if (opcode == (uint32_t)NetOpcode_GetWireByte(0x2A)) {
        return CNetEntityProxy_HandlePeerBuildTile_2A(this_ptr, pPacket);
    }
    if (opcode == (uint32_t)NetOpcode_GetWireByte(0x2B)) {
        *(uint32_t *)((uint8_t *)this_ptr->pEntity + 0x1F4) = 1;
        return 1;
    }

    // 0x004035cc..0x004035d6: unhandled opcode
    return 0;
}
RE_REPLACE_SIG(0x004030e0, CNetEntityProxy_ExecutePacket, "src/game/net_sync.cpp", "83ec085356");

// 0x004035f0: __thiscall(void *this_ptr = session facade + 0x38, uint32_t key), RET 4.
// Finds the value of `key` in the hash table embedded at this+0x0C {bucketCount,
// ppBuckets, hashMask}. key == 0 -> NULL (0x004035f5 TEST ESI,ESI / JZ 0x0040362a).
// Bucket index = key & hashMask when hashMask != 0 (0x004035f9 MOV EAX,[ECX+0x14]; TEST;
// JNZ), else key % bucketCount. Self-tested (500 cases).
void *__thiscall CHashTable_FindValueByKey(void *this_ptr, uint32_t key)
{
    if (key == 0) {
        return NULL;
    }

    CHashTable *pTable = (CHashTable *)((uint8_t *)this_ptr + 0x0C);
    uint32_t bucketIdx;
    if (pTable->mask != 0) {
        bucketIdx = key & pTable->mask;
    } else {
        bucketIdx = key % pTable->nBuckets;
    }

    // 0x0040360d..0x0040362a: walk the bucket chain
    SHashNode *pNode = pTable->ppBuckets[bucketIdx];
    if (!pNode) {
        return NULL;
    }
    do {
        if (pNode->key == key) {
            break;
        }
        pNode = pNode->pNext;
    } while (pNode);

    if (!pNode) {
        return NULL;
    }
    return pNode->value;
}
RE_REPLACE_SIG(0x004035f0, CHashTable_FindValueByKey, "src/game/net_sync.cpp", "568b742408");

// 0x00403640: __thiscall(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket),
// RET 8. Weapon impact for logical opcodes 0x24/0x25/0x26 (called from ExecutePacket):
// finds the hit component (packet+0x14) in the session hash table, builds a 0x230-byte
// local projectile/impact object on the stack (19 individual stores at 0x004036b8..0x00403746,
// NOT a bulk memset - P113d fix), inits it via CProjectileOrEffect_InitLocalEffect
// (fastcall ECX=object, EDX=packet[0x18]), applies the damage handler matching the opcode,
// then Proj_Destroy(ECX=object). NOT TESTABLE (live fortress/projectile state) -> asm-checked.
int __thiscall CNetEntityProxy_HandleWeaponImpact_24_25_26(CNetEntityProxy *this_ptr, uint32_t opcode, const void *pPacket)
{
    const uint8_t *pData = (const uint8_t *)pPacket;
    uint32_t compNetId = *(const uint32_t *)(pData + 0x14);
    void *pComp = NULL;
    if (compNetId != 0) {
        // 0x00403669..0x00403694: inline lookup in the hash table at facade + 0x44
        CHashTable *pTable = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44);
        uint32_t bIdx = CHashTable_GetBucketIndex(pTable, compNetId);
        SHashNode *pNode = pTable->ppBuckets[bIdx];
        while (pNode != NULL) {
            if (pNode->key == compNetId) {
                break;
            }
            pNode = pNode->pNext;
        }
        if (pNode != NULL) {
            pComp = pNode->value;
        }
    }

    // 0x00403698..0x00403752: local impact object (SUB ESP,0x230 at 0x00403640)
    uint8_t localImpact[0x230];
    *(uint32_t *)(localImpact + 0x0C) = 0;  // 0x0040369c: [ESP+0x20]
    *(uint32_t *)(localImpact + 0x08) = 0;  // 0x004036a0
    *(uint32_t *)(localImpact + 0x04) = 0;  // 0x004036a4
    *(uint32_t *)(localImpact + 0x00) = 0;  // 0x004036a8
    SWeaponImpactParams_Clear(localImpact + 0x10); // 0x004036ac: ECX = ESP+0x24
    *(uint32_t *)(localImpact + 0xA0) = 0;          // 0x004036b8: [ESP+0xb4]
    *(uint32_t *)(localImpact + 0xE8) = 0;          // 0x004036bf: [ESP+0xfc]
    *(uint32_t *)(localImpact + 0xF0) = 0;          // 0x004036c6: [ESP+0x104]
    *(uint32_t *)(localImpact + 0xF4) = 0;          // 0x004036d1: [ESP+0x108]
    *(uint32_t *)(localImpact + 0xEC) = 0;          // 0x004036dc: [ESP+0x100]
    *(uint32_t *)(localImpact + 0xF8) = 0xFFFFFFFF; // 0x004036e7: [ESP+0x10c]
    *(uint32_t *)(localImpact + 0xFC) = 0;          // 0x004036f2: [ESP+0x110]
    *(uint32_t *)(localImpact + 0x100) = 0;         // 0x004036f9: [ESP+0x114]
    *(uint32_t *)(localImpact + 0x104) = 0;         // 0x00403700: [ESP+0x118]
    *(uint32_t *)(localImpact + 0x108) = 0;         // 0x00403707: [ESP+0x11c]
    *(uint32_t *)(localImpact + 0x1E0) = 0;         // 0x0040370e: [ESP+0x1f4]
    *(uint32_t *)(localImpact + 0x1E4) = 0;         // 0x00403715: [ESP+0x1f8]
    *(uint32_t *)(localImpact + 0x1E8) = 0;         // 0x0040371c: [ESP+0x1fc]
    *(uint32_t *)(localImpact + 0x1F8) = 0;         // 0x00403723: [ESP+0x20c]
    *(uint32_t *)(localImpact + 0x1FC) = 0;         // 0x0040372a: [ESP+0x210]
    *(uint32_t *)(localImpact + 0x200) = 0;         // 0x00403731: [ESP+0x214]
    *(uint32_t *)(localImpact + 0x208) = 0;         // 0x00403738: [ESP+0x21c]
    *(uint32_t *)(localImpact + 0x20C) = 0;         // 0x0040373f: [ESP+0x220]
    *(uint32_t *)(localImpact + 0x210) = 0;         // 0x00403746: [ESP+0x224]
    SWeaponImpactParams_ClearOffset8(localImpact + 0x21C); // 0x0040374d: ECX = ESP+0x230

    // 0x00403752..0x00403760: hit component goes "active"
    if (pComp != NULL) {
        *(uint32_t *)((uint8_t *)pComp + 0x1C0) = 1;
    }

    // 0x00403760..0x00403781: owner component lookup (packet+0x1A u16 -> dword)
    uint32_t ownerNetId = *(const uint32_t *)(pData + 0x1A);
    void *pOwnerComp = NULL;
    if (ownerNetId != 0) {
        SHashNode *pOwnerNode = CHashTable_FindNodeByKey((CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44), ownerNetId);
        if (pOwnerNode != NULL) {
            pOwnerComp = pOwnerNode->value;
        }
    }

    // 0x00403781..0x00403790: fastcall ECX = object base, EDX = packet[0x18] byte
    CProjectileOrEffect_InitLocalEffect(localImpact, *(const uint8_t *)(pData + 0x18), pData + 0x19, pOwnerComp, 0);

    // 0x00403795..0x0040382f: the opcode picks the damage handler (three separate
    // lazy-gated lookups at 0x00403795 / 0x004037ce / 0x00403800)
    if (!g_bNetOpcodeTableInit_573d38) {
        NetOpcodeTable_Initialize();
    }
    if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x24]) {
        float dmg24;                                  // packet+0x10 = the RAW damage dword
        memcpy(&dmg24, pData + 0x10, 4);              // same dword copy as the 0x25 arm below
        CFortress_ResolveHexOrComponentDamage(this_ptr->pEntity, pData + 0x08, dmg24, localImpact);
    } else {
        if (!g_bNetOpcodeTableInit_573d38) {
            NetOpcodeTable_Initialize();
        }
        if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x25]) {
            float dmg;
            memcpy(&dmg, pData + 0x10, 4);
            ApplyDirectDamageAtHex(this_ptr->pEntity, pData + 0x08, dmg, localImpact);
        } else {
            if (!g_bNetOpcodeTableInit_573d38) {
                NetOpcodeTable_Initialize();
            }
            if (opcode == (uint32_t)g_abyWireOpcodeTable_573d3c[0x26]) {
                ApplySplashDamageAtHex(this_ptr->pEntity, pData + 0x08, *(const uint32_t *)(pData + 0x10), localImpact);
            }
        }
    }

    // 0x0040382f..0x00403847: Proj_Destroy(ECX=object); always return 1
    Proj_Destroy(localImpact);
    return 1;
}
RE_REPLACE_SIG(0x00403640, CNetEntityProxy_HandleWeaponImpact_24_25_26, "src/game/net_sync.cpp", "81ec300200");

// 0x00403850: __thiscall(void *pParams), RET 0. Clears one part of the 0x00403640 impact
// object: +0x40 zero, +0x84/+0x85 zero (MOV byte [ECX+0x84],AL with EAX zeroed by
// 33 c0 at 0x00403850), +0x88/+0x8c zero, +0x94..+0xd7 (17 dwords) zero. Self-tested.
void __thiscall SWeaponImpactParams_Clear(void *pParams)
{
    uint8_t *p = (uint8_t *)pParams;
    *(uint32_t *)(p + 0x40) = 0; // 0x00403855: MOV [ECX+0x40],EAX
    *(uint8_t *)(p + 0x84) = 0;  // 0x0040385b: MOV [ECX+0x84],AL
    *(uint8_t *)(p + 0x85) = 0;  // 0x00403862: MOV [ECX+0x85],AL
    *(uint32_t *)(p + 0x88) = 0; // +0x88
    *(uint32_t *)(p + 0x8C) = 0; // +0x8c
    memset(p + 0x94, 0, 0x11 * sizeof(uint32_t)); // +0x94..+0xd7
}
RE_REPLACE_SIG(0x00403850, SWeaponImpactParams_Clear, "src/game/net_sync.cpp", "33c0578941");

// 0x00403880: __thiscall(CNetEntityProxy *this_ptr, const void *pPacket), RET 4. Logical
// opcode 0x31: destroy a remote sub-object. Looks the sub id (packet+0x08) up in the hash
// table at facade + 0x44 (exe at 0x00403880: 8b 44 24 04 / 56 / 8b 48 08 / 85 c9 / 74 38 =
// id = packet[+8]; TEST; JZ -> return 0); on hit, if comp+0x50 != NULL return the pool to
// CProjectileOrEffect_DeactivateAndReturnToPool(comp, 1), else flag comp+0x1C0 = 1.
// Returns 1 iff the component was found. Self-tested (comp+0x50 kept NULL).
int __thiscall CNetEntityProxy_HandleDestroySubObject_31(CNetEntityProxy *this_ptr, const void *pPacket)
{
    (void)this_ptr;
    uint32_t subNetId = *(const uint32_t *)((const uint8_t *)pPacket + 0x08);
    void *pComp = NULL;
    if (subNetId != 0) {
        CHashTable *pTable = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44);
        uint32_t bIdx;
        if (pTable->mask != 0) {
            bIdx = subNetId & pTable->mask;
        } else {
            bIdx = subNetId % pTable->nBuckets;
        }
        SHashNode *pNode = pTable->ppBuckets[bIdx];
        while (pNode != NULL) {
            if (pNode->key == subNetId) {
                break;
            }
            pNode = pNode->pNext;
        }
        if (pNode != NULL) {
            pComp = pNode->value;
        }
    }

    // 0x004038c6..0x004038f7
    if (pComp != NULL) {
        if (*(void **)((uint8_t *)pComp + 0x50) != NULL) {
            Proj_DeactivateAndReturnToPool(pComp, 1);
            return 1;
        }
        *(uint32_t *)((uint8_t *)pComp + 0x1C0) = 1;
        return 1;
    }
    return 0;
}
RE_REPLACE_SIG(0x00403880, CNetEntityProxy_HandleDestroySubObject_31, "src/game/net_sync.cpp", "8b44240456");

// 0x00403900: __thiscall(CNetEntityProxy *this_ptr, const void *pPacket), RET 4. Logical
// opcode 0x29: peer action. Asm (0x00403900: 8b 44 24 04 / 8b 09 = ECX = this->pEntity,
// 8b 50 0c / 8b 40 08 / 52 50 = push packet[3], packet[2] / CALL 0x0043c9a0): forward the
// two dwords at packet+0x08/+0x0C to CFortress_AddHarvestedResource(this->pEntity, ...).
// NOT TESTABLE (live CFortress) -> asm-checked.
int __thiscall CNetEntityProxy_HandlePeerAction_29(CNetEntityProxy *this_ptr, const void *pPacket)
{
    const uint32_t *p = (const uint32_t *)pPacket;
    CFortress_AddHarvestedResource(this_ptr->pEntity, p[2], p[3]);
    return 1;
}
RE_REPLACE_SIG(0x00403900, CNetEntityProxy_HandlePeerAction_29, "src/game/net_sync.cpp", "8b4424048b");

// 0x00403920: __thiscall(CNetEntityProxy *this_ptr, const void *pPacket), RET 4. Logical
// opcode 0x2A: a peer built a tile. compIdx = packet+0x14 (0x00403926: MOV EAX,[EBX+0x14];
// CMP -> 0x19 first, P113d fix). compIdx == 0x19 = repair an existing component: skip when
// the hex flag bit 0x10000 at entity+0x5784+tileIdx*4 is clear, when the occupant's sub
// (comp+0x3F0) back-pointer +0xBC already points at it (already being repaired by this
// peer?), else mark comp flags +0x3DC/0x3E0/0x3E4/0x3EC, destroy+free it and rebuild a
// fresh 0x6A0-byte component (blueprint stride 0x268 = 77*8, 0x00403a1f..0x00403a28);
// other compIdx: only build on a free hex. Both paths end in
// CFortress_SelectHighestPriorityRepairBlueprint. Mem_Alloc/Mem_Free = 0x00523420/
// 0x00523220. NOT TESTABLE (live heap + CFortress) -> asm-checked.
int __thiscall CNetEntityProxy_HandlePeerBuildTile_2A(CNetEntityProxy *this_ptr, const void *pPacket)
{
    const uint8_t *p = (const uint8_t *)pPacket;
    int compIdx = *(const int32_t *)(p + 0x14);

    if (compIdx == 0x19) {
        // 0x0040393b..0x0040395e: repair path
        void *pEntity = this_ptr->pEntity;
        int32_t y = *(const int32_t *)(p + 0x0C);
        int32_t x = *(const int32_t *)(p + 0x10);
        int32_t tileIdx = (y << 5) + x;
        if ((*(uint32_t *)((uint8_t *)pEntity + tileIdx * 4 + 0x5784) & 0x10000) == 0) {
            return 1;
        }

        uint32_t builderNetId = *(const uint32_t *)(p + 0x08);
        void *pBuilder = NULL;
        if (builderNetId != 0) {
            CHashTable *pTable = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44);
            uint32_t bIdx = (pTable->mask != 0) ? (builderNetId & pTable->mask) : (builderNetId % pTable->nBuckets);
            SHashNode *pNode = pTable->ppBuckets[bIdx];
            while (pNode != NULL) {
                if (pNode->key == builderNetId) {
                    break;
                }
                pNode = pNode->pNext;
            }
            if (pNode != NULL) {
                pBuilder = pNode->value;
            }
        }
        if (pBuilder == NULL) {
            return 1;
        }

        // 0x004039af..0x00403a62: destroy the old occupant, then rebuild
        void *pExisting = *(void **)((uint8_t *)pEntity + tileIdx * 4 + 0x2D88);
        if (pExisting != NULL) {
            void *pSub = *(void **)((uint8_t *)pExisting + 0x3F0);
            if (pExisting == *(void **)((uint8_t *)pSub + 0xBC)) {
                return 1;
            }
            *(uint32_t *)((uint8_t *)pExisting + 0x3E0) = 0;
            *(uint32_t *)((uint8_t *)pExisting + 0x3EC) = 0;
            *(uint32_t *)((uint8_t *)pExisting + 0x3DC) = 1;
            *(uint32_t *)((uint8_t *)pExisting + 0x3E4) = 1;
            CFortressComponent_Dtor(pExisting);
            Mem_Free(pExisting);

            void *mem = Mem_Alloc(0x6A0);
            if (mem != NULL) {
                const void *blueprint = g_unitRecordBlock_576988 + compIdx * 0x268;
                int randSub = FastMath_RandomMod(6);
                CFortressComponent_Ctor(mem, pEntity, pBuilder, p + 0x0C, randSub, blueprint, 1, 0);
            }
            CFortress_SelectHighestPriorityRepairBlueprint(pEntity);
            return 1;
        }

        // 0x00403a65..0x00403ac2: no occupant after all
        void *mem = Mem_Alloc(0x6A0);
        if (mem != NULL) {
            const void *blueprint = g_unitRecordBlock_576988 + compIdx * 0x268;
            int randSub = FastMath_RandomMod(6);
            CFortressComponent_Ctor(mem, pEntity, pBuilder, p + 0x0C, randSub, blueprint, 1, 0);
        }
        CFortress_SelectHighestPriorityRepairBlueprint(pEntity);
        return 1;
    }

    // 0x00403ac5..0x00403b8c: build on a free hex
    void *pEntity = this_ptr->pEntity;
    int32_t y = *(const int32_t *)(p + 0x0C);
    int32_t x = *(const int32_t *)(p + 0x10);
    int32_t tileIdx = (y << 5) + x;
    if ((*(uint32_t *)((uint8_t *)pEntity + tileIdx * 4 + 0x5784) & 0x10000) == 0) {
        return 1;
    }
    if (*(void **)((uint8_t *)pEntity + tileIdx * 4 + 0x2D88) != NULL) {
        return 1;
    }

    uint32_t builderNetId = *(const uint32_t *)(p + 0x08);
    void *pBuilder = NULL;
    if (builderNetId != 0) {
        CHashTable *pTable = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44);
        uint32_t bIdx = (pTable->mask != 0) ? (builderNetId & pTable->mask) : (builderNetId % pTable->nBuckets);
        SHashNode *pNode = pTable->ppBuckets[bIdx];
        while (pNode != NULL) {
            if (pNode->key == builderNetId) {
                break;
            }
            pNode = pNode->pNext;
        }
        if (pNode != NULL) {
            pBuilder = pNode->value;
        }
    }
    if (pBuilder == NULL) {
        return 1;
    }

    void *mem = Mem_Alloc(0x6A0);
    if (mem != NULL) {
        const void *blueprint = g_unitRecordBlock_576988 + compIdx * 0x268;
        CFortressComponent_Ctor(mem, pEntity, pBuilder, p + 0x0C, 0, blueprint, 1, 0);
    }
    CFortress_SelectHighestPriorityRepairBlueprint(pEntity);
    return 1;
}
RE_REPLACE_SIG(0x00403920, CNetEntityProxy_HandlePeerBuildTile_2A, "src/game/net_sync.cpp", "83ec08538b");

// ==================== I62 chunk 3 (P113e_prep: containers tail + chat) ====================

// 0x00403b90: __thiscall(CHashTable *, uint32_t key), RET 4. Bucket index with the same
// mask/divisor rule as CHashTable_FindValueByKey 0x004035f0; then walk the chain and
// return the node whose key matches (NULL if none). Entry bytes (read_memory this
// session): 8b 41 08 (MOV EAX,[ECX+8] = mask) 56 (PUSH ESI) 8b 74 24 08 (key).
SHashNode *__thiscall CHashTable_FindNodeByKey(CHashTable *this_ptr, uint32_t key)
{
    uint32_t bIdx = (this_ptr->mask != 0) ? (key & this_ptr->mask)
                                          : (key % this_ptr->nBuckets);
    SHashNode *pNode = this_ptr->ppBuckets[bIdx];
    while (pNode != NULL) {
        if (pNode->key == key) {
            break;
        }
        pNode = pNode->pNext;
    }
    return pNode;
}
RE_REPLACE_SIG(0x00403b90, CHashTable_FindNodeByKey, "src/game/net_sync.cpp", "8b4108568b");

// 0x00403bd0: __thiscall(SDoublyLinkedList *, SNetDelayedEvent *pNode), RET 4 (callee
// cleans the one pushed arg - proven at the 0x00403044 call site in chunk 1, no ADD ESP).
// Intrusive push-front: old head gets pPrev = pNode; pNode becomes head; empty list also
// sets the tail. Entry bytes: 8b 11 (MOV EDX,[ECX]) 8b 44 24 04 (pNode) 85 d2 74 03 89 42 04.
void __thiscall DoublyLinkedList_PushFront(SDoublyLinkedList *this_ptr, SNetDelayedEvent *pNode)
{
    if (this_ptr->pHead != NULL) {
        ((SNetDelayedEvent *)this_ptr->pHead)->pPrev = pNode;
    }
    pNode->pPrev = NULL;
    pNode->pNext = (SNetDelayedEvent *)this_ptr->pHead;
    this_ptr->pHead = pNode;
    if (this_ptr->pTail == NULL) {
        this_ptr->pTail = pNode;
    }
}
RE_REPLACE_SIG(0x00403bd0, DoublyLinkedList_PushFront, "src/game/net_sync.cpp", "8b118b4424");

// 0x00403c00: __thiscall(CHashTable *, uint32_t key), RET 4 (RET 4 bytes c2 04 00 visible
// in the read_memory dump this session). mask != 0 -> key & mask; else key % nBuckets.
uint32_t __thiscall CHashTable_GetBucketIndex(CHashTable *this_ptr, uint32_t key)
{
    if (this_ptr->mask != 0) {
        return key & this_ptr->mask;
    }
    return key % this_ptr->nBuckets;
}
RE_REPLACE_SIG(0x00403c00, CHashTable_GetBucketIndex, "src/game/net_sync.cpp", "8b51088b44");

// 0x00403c20: __thiscall(CFreeListPool *), RET 0. Pop the free list; when empty, grow the
// pool exactly like CFreeListPool_Grow_0x114 0x00401dd0 (the whole routine is INLINE here,
// not a CALL - P113e's invented Grow call refuted against the Ghidra decompile read this
// session), then pop the freshly threaded head. SELF-TESTED in st_net_sync.cpp
// (136a chunk 3; SmartHeap self-initializes in the selftest process - 354 precedent);
// checked against the asm/decompile this session:
//  0x00403c2d: CMP dword [ESI],0 fast-list test, pop at 0x00403c2f..30
//  0x00403c36: growCount (pool+0x04) == 0 -> return NULL (TEST + JZ; negatives proceed)
//  0x00403c45..0x00403c58: slab = CRT_malloc(growCount * 0x114) (LEA chain, CALL 0x005230f0)
//  pBlockArray NULL -> return NULL, slab leaks (same quirk as Grow_0x114 0x00401e03)
//  CDynArray grow/insert identical to Grow_0x114 0x00401e1c..0x00401eb2
//  0x00403d17..0x00403d88: count > 0 threads nodes 0..count-2 (LAST->pNext = old free
//    head), count < 0 is the ORIGINAL count-as-node-pointer bug (0x00401ef8 twin); both
//    paths then fall into the unconditional pop at 0x00403d89..0x00403d96 and RETURN the
//    node (for count < 0 that is the bogus (void *)count pointer - dead in practice, the
//    Ctor stores growCount = 0x10 and a negative malloc(0x114 * n) fails anyway).
SNetDelayedEvent *__thiscall CFreeListPool_Alloc_0x114(CFreeListPool *this_ptr)
{
    if (this_ptr->pFreeHead != NULL) {
        SNetDelayedEvent *pNode = (SNetDelayedEvent *)this_ptr->pFreeHead;
        this_ptr->pFreeHead = pNode->pNext;
        return pNode;
    }

    int32_t growCount = this_ptr->nBlockCount;
    if (growCount == 0) {
        return NULL;
    }
    void *slab = CRT_malloc((size_t)(growCount * 0x114));
    if (!slab) {
        return NULL;
    }
    CDynArray *arr = this_ptr->pBlockArray;
    if (!arr) {
        return NULL;
    }

    // 0x00403c73..0x00403ccd: CDynArray grow at the tail (realloc via 0x005231c0,
    // capacity += nGrowBy, zero the new tail iff bZeroInit) - verbatim Grow_0x114 shape.
    int32_t insertIdx = arr->nCount;
    int32_t cap = arr->nCapacity;
    if (insertIdx == cap) {
        int32_t newBytes = (cap + arr->nGrowBy) * arr->nElemSize;
        int32_t oldBytes = cap * arr->nElemSize;
        void *newData = CRT_realloc(arr->pData, (size_t)newBytes);
        if (!newData) {
            return NULL;
        }
        int32_t newCap = arr->nCapacity + arr->nGrowBy;
        int32_t zeroInit = arr->bZeroInit;
        arr->pData = newData;
        arr->nCapacity = newCap;
        if (zeroInit) {
            memset((uint8_t *)newData + oldBytes, 0, (size_t)(newBytes - oldBytes));
        }
    }

    // 0x00403ccd..0x00403d14: insert the slab pointer at insertIdx (shift tail via
    // 0x00527ee0 when any), then nCount++
    int32_t elemSize = arr->nElemSize;
    uint8_t *slotPtr = (uint8_t *)arr->pData + insertIdx * elemSize;
    int32_t tailCount = arr->nCount - insertIdx;
    if (tailCount > 0) {
        CRT_memmove(slotPtr + elemSize, slotPtr, (size_t)(tailCount * elemSize));
    }
    memcpy(slotPtr, &slab, (size_t)arr->nElemSize);
    arr->nCount++;

    // 0x00403d17..0x00403d88: thread the slab nodes and re-link (0x00403d3b: MOV [EAX],ECX
    // is the loop storing next into EVERY node; LAST (i == growCount-1) gets the old free
    // head - NULL here, we only arrive with an empty list - then head = slab).
    if (growCount > 0) {
        SNetDelayedEvent *cur = (SNetDelayedEvent *)slab;
        for (int32_t i = 0; i < growCount - 1; ++i) {
            cur->pNext = (SNetDelayedEvent *)((uint8_t *)cur + 0x114);
            cur = (SNetDelayedEvent *)((uint8_t *)cur + 0x114);
        }
        cur->pNext = (SNetDelayedEvent *)this_ptr->pFreeHead;
        this_ptr->pFreeHead = slab;
    } else {
        // 0x00403d5d..0x00403d70: ORIGINAL bug - the growCount VALUE is used as a node
        // pointer (MOV ECX,[this]; MOV [growCount],ECX; MOV [this],growCount). Faithful:
        // a wild write; unreachable in practice (see the header comment).
        SNetDelayedEvent *bogus = (SNetDelayedEvent *)(intptr_t)growCount;
        bogus->pNext = (SNetDelayedEvent *)this_ptr->pFreeHead;
        this_ptr->pFreeHead = bogus;
    }

    // 0x00403d89..0x00403d96: unconditional pop of the (new) head - that is the node
    // handed to the caller; RET 0.
    SNetDelayedEvent *pNode = (SNetDelayedEvent *)this_ptr->pFreeHead;
    this_ptr->pFreeHead = pNode->pNext;
    return pNode;
}
RE_REPLACE_SIG(0x00403c20, CFreeListPool_Alloc_0x114, "src/game/net_sync.cpp", "83ec0c5355");

// 0x00403f40: __thiscall(CNetChatManager *), RET 0. EAX = this (MOV EAX,ECX at
// 0x00403f40). Entry bytes 8b c1 33 c9 89 88 a0 00 00 00 / c7 80 a4 ... (read_memory).
CNetChatManager *__thiscall CNetChatManager_Init(CNetChatManager *this_ptr)
{
    this_ptr->bIsTyping = 0;   // 0x00403f45: MOV [EAX+0xa0],ECX with ECX = 0
    this_ptr->bEnabled = 1;    // 0x00403f4b: MOV imm32 [EAX+0xa4]
    this_ptr->nTargetMode = 0; // 0x00403f55: MOV [EAX+0xa8],0
    return this_ptr;
}
RE_REPLACE_SIG(0x00403f40, CNetChatManager_Init, "src/game/net_sync.cpp", "8bc133c989");

// 0x00403f60: bare RET (Ghidra function size = 1; exe bytes at the VA read this session:
// c3 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 - the pad to the next entry 0x00403f70
// is 0x90 NOPs; all 82 xrefs in strat_all.asm target 0x00403f60 exactly, none lands in
// the pad - xref.py this session, W7 rule (b)). font.cpp:1166 calls it with ECX = an
// HRESULT for logging; the 5-byte JMP only consumes NOP pad.
void __cdecl NullSub_00403f60(void)
{
}
RE_REPLACE_SIG(0x00403f60, NullSub_00403f60, "src/game/net_sync.cpp", "c390909090");

// 0x00404200: bare RET + 0x90 pad (same situation as 0x00403f60: exe bytes read this
// session c3 90 x 15, next entry 0x00404210; 40 xrefs all target the entry exactly,
// xref.py this session). Called as cdecl varargs debug printf (scriptvm.cpp:21 /
// vfs.cpp:1205; ADD ESP,0xc at their sites - caller cleans).
void __cdecl NullSub_DebugLogStub(const char *fmt, ...)
{
    (void)fmt;
}
RE_REPLACE_SIG(0x00404200, NullSub_DebugLogStub, "src/game/net_sync.cpp", "c390909090");

// 0x00403f70: __thiscall(CNetChatManager *, int playerSlot, int targetMode, const char
// *msg), RET 0xc (0x004041f9 c2 0c 00). NOT TESTABLE (EnterCriticalSection/LeaveCritical
// Section imports [0x0060058c]/[0x00600618] + the CScriptVM log and cheat-decode callees)
// - checked against the FULL asm of 0x00403f70 read THIS session (fnctx.py slice above):
//  0x00403f7e: CALL 0x0047f3e0 with ECX = msg ([ESP+0xc]); EAX -> ESI = decoded string
//  0x00403f95: JGE (playerSlot >= 0) -> LAB_00403fea; system path first (color 4 print
//    of the decoded string when [0x005bdeac] != 0, then the two NullSub_DebugLogStub
//    calls (transport, decoded) and (transport, "\n" at 0x00541294) only when
//    [[0x00574644]]-chain non-NULL (0x00403fb6 MOV EAX,[EAX] = transport), then return 1)
//  0x00403fea: targetMode ([ESP+0x118]) in {3,4,5,6} -> "<" + name + ">: " + decoded at
//    ESP+0x10 (MOV byte [ESP+0x10],0x3c at 0x00404024); else 0x004040dd: name + ": " +
//    decoded. Both: no [0x005bdeac] -> return 1 (0x00404011/0x004040e5 JZ); no session ->
//    print decoded with color 5 (LAB_004041e2) and return 1; else name read under
//    EnterCriticalSection(transport + 0x34) (LEA EBX,[ESI+0x30] with ESI = transport+4)
//    from *(char **)(transport + 0x0C) + playerSlot * 0x20 + 4 (0x00404038..0x00404064
//    SCASB/MOVSD/MOVSB = memcpy(name, strlen+1)), LeaveCriticalSection at 0x00404066.
//  0x004041a5: slotNum = session ? CNetWorldSync_GetPlayerNumberBySlot(session, slot)
//    (CALL 0x0041ca30, ECX live from 0x004040c8/0x00404197) : raw slot (0x004040d6/
//    0x004041a1 MOV EAX,EBP); color = -1 when < 0 (0x004041b5 OR EAX,-1), else signed
//    byte of [[0x005bc4a8] + 0x28] at slotNum * 0xB4 + 0x55 (LEA *5 / *9 then *4 at
//    0x004041c6..0x004041cc, MOVSX byte at 0x004041d5); print via 0x004b9ff0 with ECX =
//    [0x005bdeac] re-read at 0x004041af/0x004041cf. Always EAX = 1, RET 0xc.
int __thiscall CNetChatManager_FormatAndDisplayChat(CNetChatManager *this_ptr, int playerSlot, int targetMode, const char *msg)
{
    (void)this_ptr; // ECX is only forwarded as the msg-register arg of 0x0047f3e0
    // 0x00403f7e: decoded = Cheat_DecodeAndExecuteString(msg)
    const char *decoded = Cheat_DecodeAndExecuteString(msg);

    if (playerSlot < 0) {
        // 0x00403f97..0x00403fa4: system message -> print the decoded string, color 4
        if (g_MissionScriptVM_5bdeac != NULL) {
            CScriptVM_PrintMessageToLog(g_MissionScriptVM_5bdeac, decoded, 4);
        }
        // 0x00403fa9..0x00403fb0: no session facade -> return 1
        if (g_NetSession_574644 == NULL) {
            return 1;
        }
        // 0x00403fb6..0x00403fd5: transport = [session]; two debug stubs (cdecl, ADD
        // ESP,8 at 0x00403fc5/0x00403fd5), then return 1
        void *pTransport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
        NullSub_DebugLogStub((const char *)pTransport, decoded);
        NullSub_DebugLogStub((const char *)pTransport, kStrChatNewline_541294);
        return 1;
    }

    char formatted[256]; // 0x00403f74: SUB ESP,0x100

    if (targetMode == 3 || targetMode == 4 || targetMode == 5 || targetMode == 6) {
        if (g_MissionScriptVM_5bdeac == NULL) {
            return 1;
        }
        if (g_NetSession_574644 == NULL) {
            // LAB_004041e2: PUSH 5 / PUSH decoded / CALL 0x004b9ff0
            CScriptVM_PrintMessageToLog(g_MissionScriptVM_5bdeac, decoded, 5);
            return 1;
        }
        // 0x00404024: formatted[0] = '<'; name copied to formatted+1 under the lock
        formatted[0] = '<';
        uint8_t *pTransport = (uint8_t *)((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
        EnterCriticalSection((LPCRITICAL_SECTION)(pTransport + 0x34));
        const char *pName = *(const char **)(pTransport + 0x0C) + playerSlot * 0x20 + 4;
        memcpy(formatted + 1, pName, strlen(pName) + 1);
        LeaveCriticalSection((LPCRITICAL_SECTION)(pTransport + 0x34));
        // 0x0040406c..0x004040c6: append 0x00541290 (">: "), then the decoded string
        strcat(formatted, kStrChatAngleColon_541290);
        strcat(formatted, decoded);
    } else {
        // 0x004040dd: public chat "name: msg"
        if (g_MissionScriptVM_5bdeac == NULL) {
            return 1;
        }
        if (g_NetSession_574644 == NULL) {
            CScriptVM_PrintMessageToLog(g_MissionScriptVM_5bdeac, decoded, 5);
            return 1;
        }
        uint8_t *pTransport = (uint8_t *)((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
        EnterCriticalSection((LPCRITICAL_SECTION)(pTransport + 0x34));
        const char *pName = *(const char **)(pTransport + 0x0C) + playerSlot * 0x20 + 4;
        memcpy(formatted, pName, strlen(pName) + 1);
        LeaveCriticalSection((LPCRITICAL_SECTION)(pTransport + 0x34));
        // 0x0040413b..0x00404195: append 0x0054128c (": "), then the decoded string
        strcat(formatted, kStrChatColon_54128c);
        strcat(formatted, decoded);
    }

    // 0x004040c8..0x004040d8 / 0x00404197..0x004041a6: player number from the session
    int slotNum = playerSlot;
    if (g_NetSession_574644 != NULL) {
        slotNum = CNetWorldSync_GetPlayerNumberBySlot(g_NetSession_574644, playerSlot);
    }
    // 0x004041ab..0x004041e0: chat color: -1 unknown slot, else the SIGNED byte of the
    // per-player stats array [[0x005bc4a8] + 0x28] at slotNum * 0xB4 + 0x55
    int32_t colorCode;
    if (slotNum < 0) {
        colorCode = -1;
    } else {
        const uint8_t *pStats = *(const uint8_t **)((const uint8_t *)g_GameStats_5bc4a8 + 0x28);
        colorCode = (int32_t)(int8_t)pStats[slotNum * 0xB4 + 0x55];
    }
    // 0x004041e5: CALL 0x004b9ff0 (ECX = [0x005bdeac]); 0x004041ea: MOV EAX,1; RET 0xc
    CScriptVM_PrintMessageToLog(g_MissionScriptVM_5bdeac, formatted, colorCode);
    return 1;
}
RE_REPLACE_SIG(0x00403f70, CNetChatManager_FormatAndDisplayChat, "src/game/net_sync.cpp", "8b4c240c81");

// ---- I62 chunk 4 (P113f_prep: peer-mask slot clear + chat character input) ----

// 0x00404510: __attribute__((fastcall)) (int slot) [ECX = slot], RET 0. Clears one
// player slot out of the three fan-out peer masks by ANDing the per-slot "keep" mask
// g_PeerSlotClearMask_5423b8[slot] into each. Raw exe bytes read via Ghidra read_memory THIS
// session: 0x00404510 MOV EAX,[ECX*4+0x005423b8]; load-AND-store for [0x005745b4]
// (0x00404517..0x00404524), [0x005745b8] (0x00404525..0x00404532) and [0x005745bc]
// (0x00404533..0x00404541); RET at 0x00404542, then 0x90 pad up to 0x00404550. The
// original does NO bounds check on slot (it indexes the 8-dword table raw) - kept.
void __attribute__((fastcall)) NetPeerMask_MaskOutPlayerSlot(int slot)
{
    const uint32_t keep = g_PeerSlotClearMask_5423b8[slot]; // 0x00404510
    g_5745b4 &= keep;                         // 0x00404517..0x00404524
    g_5745b8 &= keep;                    // 0x00404525..0x00404532
    g_5745bc &= keep;                         // 0x00404533..0x00404541
}
RE_REPLACE_SIG(0x00404510, NetPeerMask_MaskOutPlayerSlot, "src/game/net_sync.cpp", "8b048db823");

// 0x00404550: __thiscall(CNetChatManager *, int ch, int lParam), RET 8. Appends one
// printable character to the chat input line. Raw exe bytes read via Ghidra read_memory
// THIS session (0x00404550..0x0040459e):
// 0x00404552 MOV EAX,[EDX+0xa4] (bEnabled); if 0: XOR EAX,EAX; RET 8 at 0x0040455c.
// 0x00404561 MOV EAX,[EDX+0xa0] (bIsTyping); PUSH EDI at 0x00404568; if 0: JE past the
// append. 0x0040456d..0x00404578 inline strlen (OR ECX,-1 / REPNE SCASB / NOT ECX /
// DEC ECX, result in ECX); 0x00404579 CMP ECX,0x9F + 0x0040457f JGE = SIGNED skip when
// len >= 0x9F. 0x00404581 MOV EAX,[ESP+8] = ch (after the PUSH EDI); 0x00404585 CMP
// EAX,0x20 / JL skip (signed), 0x0040458a CMP EAX,0x7E / JE skip; 0x0040458f MOV
// [ECX+EDX],AL stores the LOW BYTE of ch, then NUL at +1 (0x00404592..0x00404596).
// Return value 0x00404597 MOV EAX,[EDX+0xa0] = bIsTyping (even on the skip paths);
// POP EDI at 0x0040459d; RET 8 at 0x0040459e. lParam is never read.
int __thiscall CNetChatManager_OnChar(CNetChatManager *this_ptr, int ch, int lParam)
{
    (void)lParam;
    if (this_ptr->bEnabled == 0) {   // 0x00404552..0x0040455e
        return 0;
    }
    if (this_ptr->bIsTyping != 0) {  // 0x00404561..0x0040456b
        int32_t len = (int32_t)strlen(this_ptr->chatBuffer); // 0x0040456d..0x00404578
        if (len < 0x9F && ch >= 0x20 && ch != 0x7E) {        // 0x00404579..0x0040458d
            this_ptr->chatBuffer[len] = (char)ch;            // 0x0040458f
            this_ptr->chatBuffer[len + 1] = '\0';            // 0x00404592
        }
    }
    return this_ptr->bIsTyping;      // 0x00404597
}
RE_REPLACE_SIG(0x00404550, CNetChatManager_OnChar, "src/game/net_sync.cpp", "8bd18b82a4");

// ---- I62 chunk 5 (M113_reply 0x00404210: chat keyboard input; LAST M113 function) ----
// camera.cpp's 5-byte WRAP of this VA (Hook_Chat_HandleKeyDown / g_origChatKeyDown) and
// its namespace block were DELETED with this commit; its two behaviour branches
// (single-player Enter/Tab swallow + Alt+Tab drop) and its "[chat] state" re_log are
// merged 1:1 into CNetChatManager_OnKeyDown below, so in-game behaviour is unchanged.

// globals the 0x00404210 asm reads (0x00404444 isMp byte, 0x00404451 +0x16, 0x0040445e
// cutscene dword, 0x00404470 +1, 0x00404480 +1). Canonical names from src/data/
// globals.h:946/884/896/997/1025 (net_sync.cpp does not include globals.h; the reply's
// names g_bIsMultiplayer / g_pPlayerContext / g_bCutsceneActive / g_pUIContext /
// g_pSinglePlayerContext were dropped for them). g_pFileDialog types as a pointer, and
// the asm tests its whole dword against 0 (0x0040445e CMP [0x005b7a80],EBX).
#ifndef g_bMultiplayerMode_5b8868
#endif
#ifndef g_pGameModeState_5b78d0
#endif
#ifndef g_pFileDialog
#endif
#ifndef g_pScreen5bbe64
#endif
#ifndef g_pWorldTerrain_5bc1f8
#endif

// CNetChatManager_BuildRecipientPeerMask 0x00404720 (M113_reply name kept; NOT in this
// batch, Ghidra C read this session shows it builds the recipient fan-out mask from the
// 0x005422c4 peer-slot dwords into *param_2 and ANDs g_PeerSlotClearMask_5423b8[*0x004960] -
// the key stack slot doubles as the mask variable). Call sites in the 0x00404210 asm
// THIS session (0x00404270/0x004042a5/0x004043f1/0x00404426/0x004044aa/0x004044db):
// LEA &key-slot, PUSH &key / PUSH mode, MOV ECX=this, CALL, no ADD ESP -> RET 8.
#define CNetChatManager_BuildRecipientPeerMask \
    RE_FUNC(int (__thiscall *)(CNetChatManager *, int32_t nTargetMode, int32_t *pKeySlot), 0x00404720)

// 0x004089c0 (name hypothesis "NetSend_ChatPacket_09" per M113_reply; NOT in this batch;
// Ghidra C read this session: strncpy(buf, chatBuffer, 0xA0), forces chatBuffer[0x9F]=0,
// lazy-gates NetOpcodeTable_Initialize, then tail-forwards EDX to
// CNetTransport_SendPacketByPeerMask 0x00414650 as its first (&mask) stack arg - the
// wire opcode is table[9]). Call site 0x004042b2..0x004042c5 asm THIS session: PUSH
// chatBuffer / PUSH mode / MOV ECX,[session] (transport) / LEA EDX,&key-slot / CALL, no
// ADD ESP -> RET 8. ECX+EDX+2 stack args with callee pop are not a C prototype ->
// naked stub (explore.cpp:1686 pattern; EAX passes through from 0x00414650).
__attribute__((naked)) static int NetSend_ChatPacket_09(
    void *transport, int32_t *pMaskSlot, int32_t nTargetMode, const char *pChatBuffer)
{
    (void)transport; (void)pMaskSlot; (void)nTargetMode; (void)pChatBuffer;
    // entry stack: [ESP]=ret, +4=transport, +8=pMaskSlot, +12=mode, +16=chatBuffer
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function: GCC loaded the target into a
    // register the body then overwrote (the two "movl %esp" lines), so the call
    // went to argument data. Load the generated pointer by symbol instead: nm
    // build/strat_re.exe "R _strat_re_callee_0x004089c0" (net_opcodes.cpp hook).
    // No operands -> basic asm, single % like the proxy body below.
    __asm__ volatile(
        "pushl 16(%esp)\n\t"            // chatBuffer = entry +16 (0x004042bd PUSH ESI)
        "pushl 16(%esp)\n\t"            // mode: entry +12 = +16 after the first push (0x004042be PUSH ECX)
        "movl 12(%esp), %ecx\n\t"      // transport = entry +4 = +12 after both pushes (0x004042bf MOV ECX,[EAX])
        "movl 16(%esp), %edx\n\t"      // &key/mask slot = entry +8 = +16 (0x004042c1 LEA EDX,[ESP+0x1c])
        "movl _strat_re_callee_0x004089c0, %eax\n\t"
        "call *%eax\n\t"               // RET 8 pops the two pushes
        "ret\n\t");
#else
    __asm__ volatile(
        "pushl 16(%esp)\n\t"            // chatBuffer = entry +16 (0x004042bd PUSH ESI)
        "pushl 16(%esp)\n\t"            // mode: entry +12 = +16 after the first push (0x004042be PUSH ECX)
        "movl 12(%esp), %ecx\n\t"      // transport = entry +4 = +12 after both pushes (0x004042bf MOV ECX,[EAX])
        "movl 16(%esp), %edx\n\t"      // &key/mask slot = entry +8 = +16 (0x004042c1 LEA EDX,[ESP+0x1c])
        "movl $0x004089c0, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"           // RET 8 pops the two pushes
        "ret\n\t");
#endif
}

// 0x00404210 original body (asm decomp/strat_all.asm 0x00404210..0x00404502 read IN
// FULL THIS session via fnctx.py): __thiscall(CNetChatManager *ECX, int key [ESP+0x14],
// int lParam [ESP+0x18] NEVER READ), RET 8 (0x00404282 etc.). EBX=0 constant except in
// the mask block; ESI=this. The caller is 0x004e3936 (direct WM path).
// - 0x00404218: bEnabled (+0xA4) == 0 -> return 0 (0x004044f0).
// - bIsTyping (+0xA0) and the [0x00574644] session pointer pick the path; the session is
//   read once at 0x0040422c and its cached value drives both branch tests (0x00404237 /
//   0x004043c9), while 0x00404494/0x004042b8/0x004042d2 RE-READ the global later.
// - not typing + session + VK_TAB(9): open chat (0x004043e4/0x004043ee stores BEFORE the
//   first mask call), then cycle nTargetMode (+0xA8) 0..6 wrapping at 7 (0x004043fe..:
//   INC / CMP 7 / store 0) until BuildRecipientPeerMask != 0; always return 1.
// - not typing + VK_RETURN(0xd) gate chain (0x0040443b..0x00404485): isMp byte
//   [0x005b8868] (AL kept in register across to 0x00404477): mp && !g_pGameModeState_5b78d0
//   [+0x16] -> 0; g_pFileDialog != 0 -> 0; g_pScreen5bbe64[+1] != 0 -> 0; !mp &&
//   g_pWorldTerrain_5bc1f8[+1] != 0 -> 0. Open chat; no session (global re-read 0x00404494)
//   -> return 1; else mask cycle as above.
// - typing + no session (0x00404368): VK_RETURN prints with slot 0 mode 2 if the buffer is
//   non-empty (0x00404372..: PUSH ESI/PUSH 2/PUSH EBX=0 -> CNetChatManager_FormatAndDisplay
//   Chat(self, 0, 2, buffer) RET 0xc), then closes typing -> 1; VK_BACK(8)/VK_LEFT(0x25) do
//   the inline strlen (0x00404344.. / 0x004043a5..) and store AL=0 at len-1 iff len > 0;
//   every other key -> 1 (0x00404399).
// - typing + session (from 0x00404237): VK_TAB mode-cycle -> 1; VK_BACK/VK_LEFT trim (the
//   0x00404344 duplicate of the 0x004043a5 code) -> 1; other keys -> 1; VK_RETURN:
//   empty buffer or mask-build 0 or send 0 -> close typing -> 1 (0x0040437d); on send != 0
//   the EBP = transport+4 peer-list block (0x004042d8..0x00404334): iff [t+0x30] < 0
//   (JGE) && [t+0x2C] != 0: lock t+0x34 ([0x0060058c]/[0x00600618] imports), scan
//   *(int**)(t+0x0C) at stride 0x20 for count [t+0x14] comparing [t+0x28] against
//   entry+0, store found (or -1) at t+0x30, NetPeerMask_MaskOutPlayerSlot(found) iff
//   >= 0 (0x00404321 CALL 0x00404510, this file's rebuild), then ALWAYS
//   FormatAndDisplayChat(self, re-read [t+0x30], nTargetMode, buffer) (0x00404328..);
//   finally close typing -> 1.
// The mask-block loop's found path leaves the loop at 0x004044f9 (LEAVE, ECX=EDI,
// JMP 0x0040431a); the not-found path stores -1 via OR ECX,-1 at 0x00404317 - both
// reach the single store 0x0040431c and the JL 0x0040431f guard. 0x00404720 writes 0
// into the key slot (its mask OUT variable), so the entry wrapper logs a pre-body copy.
__attribute__((noinline)) static int CNetChatManager_OnKeyDown_Body(
    CNetChatManager *self, int key, int lParam)
{
    (void)lParam;                                    // [ESP+0x18] never read
    if (self->bEnabled == 0) {                       // 0x00404218 CMP / JZ 0x004044f0
        return 0;
    }
    CNetSessionGlobal *session = (CNetSessionGlobal *)g_NetSession_574644; // D11 view (0x0040422c MOV EAX,[0x00574644])
    if (self->bIsTyping == 0) {                      // 0x0040422a CMP / JZ 0x004043c9
        // ---- not typing (0x004043c9) ----
        if (session != NULL && key == 9) {           // 0x004043c9 CMP session / 0x004043d1 CMP 9
            self->bIsTyping = 1;                     // 0x004043e4 (stores BEFORE the call)
            self->chatBuffer[0] = '\0';              // 0x004043ee
            if (CNetChatManager_BuildRecipientPeerMask(self, self->nTargetMode, &key) != 0)
                return 1;                            // 0x004043f8 JNZ 0x004044e4
            for (;;) {                               // 0x004043fe..0x0040442d
                int32_t mode = self->nTargetMode + 1;
                self->nTargetMode = mode;
                if (mode == 7) {                     // 0x0040440d CMP / 0x00404412 store 0
                    self->nTargetMode = 0;
                }
                if (CNetChatManager_BuildRecipientPeerMask(self, self->nTargetMode, &key) != 0)
                    break;
            }
            return 1;                                // 0x0040442f
        }
        if (key != 0x0d) {                           // 0x0040443b CMP 0xd / JNZ 0x004044f0
            return 0;
        }
        uint8_t isMp = g_bMultiplayerMode_5b8868;    // 0x00404444 (AL kept to 0x00404477)
        if (isMp != 0 && g_pGameModeState_5b78d0[0x16] == 0) {  // 0x0040444b..0x00404458
            return 0;
        }
        if (g_pFileDialog != NULL) {                 // 0x0040445e CMP [0x005b7a80],EBX / JNZ
            return 0;
        }
        if (*(uint8_t *)((char *)g_pScreen5bbe64 + 1) != 0) {  // 0x0040446a..0x00404475
            return 0;
        }
        if (isMp == 0 && *(uint8_t *)((char *)g_pWorldTerrain_5bc1f8 + 1) != 0) {
            return 0;                                // 0x00404477..0x00404485
        }
        self->bIsTyping = 1;                         // 0x00404487
        self->chatBuffer[0] = '\0';                  // 0x00404491
        if (g_NetSession_574644 == NULL) {                 // 0x00404494 GLOBAL RE-READ / JZ 0x004044e4
            return 1;
        }
        if (CNetChatManager_BuildRecipientPeerMask(self, self->nTargetMode, &key) != 0)
            return 1;                                // 0x004044b1 JNZ 0x004044e4
        for (;;) {                                   // 0x004044b3..0x004044e2
            int32_t mode = self->nTargetMode + 1;
            self->nTargetMode = mode;
            if (mode == 7) {
                self->nTargetMode = 0;
            }
            if (CNetChatManager_BuildRecipientPeerMask(self, self->nTargetMode, &key) != 0)
                break;
        }
        return 1;                                    // 0x004044e4
    }
    if (session == NULL) {                           // 0x00404237 CMP cached / JZ 0x00404368
        // ---- typing, no session (0x00404368) ----
        if (key == 0x0d) {                           // 0x00404368 / JNZ 0x0040438f
            if (self->chatBuffer[0] != '\0') {       // 0x0040436d / JZ 0x0040437d
                CNetChatManager_FormatAndDisplayChat(self, 0, 2, self->chatBuffer);
            }
            self->bIsTyping = 0;                     // 0x0040437d (EBX was 0)
            return 1;
        }
        if (key != 8 && key != 0x25) {               // 0x0040438f..0x00404397
            return 1;                                // 0x00404399
        }
        {                                            // 0x004043a5..0x004043c6 inline strlen
            int32_t len = (int32_t)strlen(self->chatBuffer);
            if (len > 0) {                           // 0x004043b3 JLE 0x004044e4
                self->chatBuffer[len - 1] = '\0';    // 0x004043b9 MOV [ECX+ESI-1],AL (AL=0)
            }
        }
        return 1;                                    // 0x004043bd
    }
    // ---- typing + session (multiplayer, 0x00404243..) ----
    if (key == 9) {                                  // 0x00404243 / JNZ 0x00404285
        for (;;) {                                   // 0x00404248..0x00404277
            int32_t mode = self->nTargetMode + 1;
            self->nTargetMode = mode;
            if (mode == 7) {
                self->nTargetMode = 0;
            }
            if (CNetChatManager_BuildRecipientPeerMask(self, self->nTargetMode, &key) != 0)
                break;
        }
        return 1;                                    // 0x00404279
    }
    if (key == 0x0d) {                               // 0x00404285 / JNZ 0x00404336
        if (self->chatBuffer[0] != '\0') {           // 0x0040428e / JZ 0x0040437d
            if (CNetChatManager_BuildRecipientPeerMask(self, self->nTargetMode, &key) != 0) {
                // 0x004042b8..0x004042c5: global RE-READ, transport = [session]
                void *transport = ((CNetSessionGlobal *)g_NetSession_574644)->pTransport;
                if (NetSend_ChatPacket_09(transport, &key, self->nTargetMode,
                                          self->chatBuffer) != 0) {
                    // 0x004042d2..0x004042da: second RE-READ, EBP = transport + 4
                    uint8_t *pl = (uint8_t *)((CNetSessionGlobal *)g_NetSession_574644)->pTransport + 4;
                    if ((int32_t)*(uint32_t *)(pl + 0x2c) < 0            // transport+0x30
                        && *(uint32_t *)(pl + 0x28) != 0) {              // transport+0x2C
                        CRITICAL_SECTION *cs = (CRITICAL_SECTION *)(pl + 0x30); // t+0x34
                        EnterCriticalSection(cs);            // 0x004042eb CALL [0x0060058c]
                        int32_t found = -1;
                        int32_t count = *(int32_t *)(pl + 0x10);         // 0x004042f1
                        if (count > 0) {                                 // 0x004042f6..f8
                            const int32_t *slots = *(const int32_t **)(pl + 0x8); // 0x004042fd
                            int32_t want = *(int32_t *)(pl + 0x28);      // 0x004042fa
                            for (int32_t i = 0; i < count; ++i) {        // 0x00404300..0e
                                if (want == slots[(size_t)i * 8]) {      // stride 0x20
                                    found = i;
                                    break;                               // 0x00404302 JZ 0x004044f9
                                }
                            }
                        }
                        LeaveCriticalSection(cs);            // 0x004044f9 / 0x00404311
                        *(int32_t *)(pl + 0x2c) = found;     // 0x0040431c
                        if (found >= 0) {                    // 0x0040431f JL 0x00404326
                            NetPeerMask_MaskOutPlayerSlot(found); // 0x00404321 CALL 0x00404510
                        }
                    }
                    // 0x00404328..0x00404334: mode, RE-READ [pl+0x2c], buffer
                    CNetChatManager_FormatAndDisplayChat(
                        self, *(int32_t *)(pl + 0x2c), self->nTargetMode, self->chatBuffer);
                }
            }
        }
        self->bIsTyping = 0;                         // 0x0040437d
        return 1;
    }
    // 0x00404336..0x0040435c: VK_BACK / VK_LEFT -> inline strlen-trim (0x00404344 is the
    // byte-for-byte duplicate of 0x004043a5); every other key also returns 1.
    if (key == 8 || key == 0x25) {
        int32_t len = (int32_t)strlen(self->chatBuffer);
        if (len > 0) {                               // 0x00404352 JLE 0x004044e4
            self->chatBuffer[len - 1] = '\0';        // 0x00404358
        }
    }
    return 1;                                        // 0x0040435c / 0x004044e4
}

// Entry wrapper = the original body plus the camera.cpp fix branches (read BEFORE this
// body ran as RE_WRAP prologue in camera.cpp until this commit; kept 1:1):
// Alt+Tab is dropped defensively (GetAsyncKeyState - the ORIGINAL never calls it, so holding
// Alt during a differential self-test run desyncs the two sides).
// PT9: the single-player Enter/Tab drop (959e4c61 "single-player chat trap") is REMOVED. In
// the original, Enter in a single-player mission opens a VISIBLE chat line (green box above
// the HUD), the next Enter sends it through CNetChatManager_FormatAndDisplayChat, and that is
// the only way to type the 30 cheat words (Cheat_DecodeAndExecuteString 0x0047f3e0). With the
// drop, Enter did nothing and the typed letters ran as hotkeys (M = briefing). Tab never
// opened chat without a session (0x004043d1 needs one), so dropping it changed nothing.
// A957k/A757k (F5 chunk 2, session 126) re-confirmed the wrapper additions against the asm
// (body re-read IN FULL this session): the ORIGINAL has no Enter/Tab single-player swallow
// (0x0040443b..0x00404487 sets bIsTyping=1 and 0x004044e4 returns 1), never calls
// GetAsyncKeyState, and has no logging. The Alt+Tab drop and the log stay (row
// "intentional" in docs/audit_fixes.md); the swallow was removed in PT9 (above).
int __thiscall CNetChatManager_OnKeyDown(CNetChatManager *this_ptr, int key, int lParam)
{
    if (key == 9 && (GetAsyncKeyState(0x12) & 0x8000)) {   // VK_TAB + VK_MENU
        return 0;
    }
    int32_t oldTyping = this_ptr->bIsTyping;
    // the body passes &key to 0x00404720, which zeroes its OWN key copy (mask OUT var);
    // with noinline + by-value the log below still shows the incoming key, like the old
    // camera.cpp wrapper did with its own copy.
    int res = CNetChatManager_OnKeyDown_Body(this_ptr, key, lParam);
    if (this_ptr->bIsTyping != oldTyping) {
        re_log("[chat] state %d -> %d (key=0x%x mp=%u net=%p)", oldTyping,
               this_ptr->bIsTyping, key, (unsigned)g_bMultiplayerMode_5b8868,
               (void *)g_NetSession_574644);
    }
    return res;
}
RE_REPLACE_SIG(0x00404210, CNetChatManager_OnKeyDown, "src/game/net_sync.cpp", "5355568bf1");

// ============================================================================
// ---- I64 chunk 1 (M115 net session / entity replication, P115a_prep) ----
// CNetSessionDesc string ownership 0x00405c50..0x00405d60. The struct lives in
// mpsetup.h now (promoted from net_chat.cpp this chunk; Init 0x00405b50 / CopyCtor
// 0x00405b70 stay in net_chat.cpp, I63). ASM read IN FULL this session
// (decomp/strat_all.asm lines 6887..7141): all four take ECX = this; the three with a
// stack arg RET 0x4 (c2 04 00 at 0x00405ce0/5ced, 0x00405d50/5d, 0x00405e2c/42),
// FreeStrings RET 0 (0x00405c74). Heap calls: free = CALL 0x00523220 (repo Mem_Free),
// malloc = CALL 0x005230f0 (repo CRT_malloc), both cdecl with ADD ESP,0x4 at the site.
// SELF-TESTED in st_net_sync.cpp (136a chunk 4) with the chunk-1 heap idiom
// (st.ignore(0x0056f920,0x400), stp_zalloc/stp_free0, heap contents via
// st.ret_bytes, pointer fields normalized). Every malloc result is stored
// into the field UNCONDITIONALLY before the NULL test
// (0x00405cb9 / 0x00405d29 / 0x00405da0 / 0x00405dfc) - keep that quirk.
// 0x00405c50: __thiscall(void), RET 0. Frees the +0x30 / +0x34 heap strings; does NOT
// clear them (0x00405c53..58 / 0x00405c63..68 - dangling pointers by design).
void __thiscall CNetSessionDesc_FreeStrings(CNetSessionDesc *thisPtr)
{
    if (thisPtr->lpszSessionNameA != NULL)        // 0x00405c53..58
        Mem_Free(thisPtr->lpszSessionNameA);      // CALL 0x00523220 / ADD ESP,0x4
    if (thisPtr->lpszPasswordA != NULL)           // 0x00405c63..68
        Mem_Free(thisPtr->lpszPasswordA);
}
RE_REPLACE_SIG(0x00405c50, CNetSessionDesc_FreeStrings, "src/game/net_sync.cpp", "568bf18b46");

// 0x00405c80: __thiscall(const char *name), RET 4. Free +0x30 (0x00405c85..92), then
// name NULL (TEST/JZ 0x00405c9b) or strlen==0 (0x00405ca9, SCASB chain) -> +0x30 = 0
// (0x00405ce3). Else CRT_malloc(strlen+1) (0x00405cab..b2), store result even if NULL
// (0x00405cb9), and on success copy strlen+1 bytes incl. NUL (REP MOVSD/MOVSB
// 0x00405cbe..cd; malloc failure skips only the copy, +0x30 stays NULL).
void __thiscall CNetSessionDesc_SetSessionName(CNetSessionDesc *thisPtr, const char *name)
{
    if (thisPtr->lpszSessionNameA != NULL)        // 0x00405c85..8a
        Mem_Free(thisPtr->lpszSessionNameA);      // 0x00405c8c..92

    size_t len = (name != NULL) ? strlen(name) : 0; // 0x00405c99..a8 (SCASB NOT DEC)
    if (len == 0) {                               // 0x00405c9b / 0x00405ca9 JZ
        thisPtr->lpszSessionNameA = NULL;         // 0x00405ce3
        return;
    }
    char *dup = (char *)CRT_malloc(len + 1);      // 0x00405cab..b2
    thisPtr->lpszSessionNameA = dup;              // 0x00405cb9 EVEN WHEN dup == NULL
    if (dup != NULL)                              // 0x00405cbc JZ -> 0x00405cea RET
        memcpy(dup, name, len + 1);               // 0x00405cbe..cd (strlen+1, NUL incl.)
}
RE_REPLACE_SIG(0x00405c80, CNetSessionDesc_SetSessionName, "src/game/net_sync.cpp", "53568bf157");

// 0x00405cf0: __thiscall(const char *password), RET 4. Byte-for-byte the same shape as
// CNetSessionDesc_SetSessionName on +0x34 (free 0x00405cf5..02, NULL/empty -> 0 at
// 0x00405d53, CRT_malloc 0x00405d1b..24, unconditional store 0x00405d29, copy
// 0x00405d2e..4b).
void __thiscall CNetSessionDesc_SetPassword(CNetSessionDesc *thisPtr, const char *password)
{
    if (thisPtr->lpszPasswordA != NULL)           // 0x00405cf5..fa
        Mem_Free(thisPtr->lpszPasswordA);         // 0x00405cfc..02

    size_t len = (password != NULL) ? strlen(password) : 0; // 0x00405d09..18
    if (len == 0) {                               // 0x00405d0b / 0x00405d19 JZ
        thisPtr->lpszPasswordA = NULL;            // 0x00405d53
        return;
    }
    char *dup = (char *)CRT_malloc(len + 1);      // 0x00405d1b..24
    thisPtr->lpszPasswordA = dup;                 // 0x00405d29 EVEN WHEN dup == NULL
    if (dup != NULL)                              // 0x00405d2c JZ -> 0x00405d5a RET
        memcpy(dup, password, len + 1);           // 0x00405d2e..4b (NUL incl.)
}
RE_REPLACE_SIG(0x00405cf0, CNetSessionDesc_SetPassword, "src/game/net_sync.cpp", "53568bf157");

// 0x00405d60: __thiscall(const CNetSessionDesc *other), RET 4, size 229 (ends
// 0x00405e42). operator= : REP MOVSD of 0x14 dwords = 0x50 bytes (0x00405d6a..75; +0x50
// NOT covered, it is copied separately at the end of every path), both strings reset to
// 0 (0x00405d77..7a), deep-copy of other->+0x30 (0x00405d7d..dc4, store-unconditional
// 0x00405da0), then the original tests [EBX+0x34] for a free at 0x00405dc9..dd4 - but
// it was just zeroed at 0x00405d7a, so that CALL 0x00523220 is DEAD CODE (reproduced,
// never taken). other->+0x34 is loaded at 0x00405dcc BEFORE that dead free. Deep-copy
// block 0x00405de0..e20; the copy path stores +0x50 at 0x00405e22..25 and returns
// (MOV EAX,EBX at 0x00405e1b); NULL/empty/malloc-failure land at 0x00405e2f (+0x34=0,
// redundant) or 0x00405e36, then +0x50 = other->+0x50 and return this.
CNetSessionDesc *__thiscall CNetSessionDesc_Assign(CNetSessionDesc *thisPtr,
                                                   const CNetSessionDesc *other)
{
    memcpy(thisPtr, other, 0x50);                 // 0x00405d6a..75 (ECX=0x14 MOVSD)
    thisPtr->lpszSessionNameA = NULL;             // 0x00405d77
    thisPtr->lpszPasswordA = NULL;                // 0x00405d7a

    const char *name = other->lpszSessionNameA;   // 0x00405d7d
    if (name != NULL) {                           // 0x00405d80 JZ -> 0x00405dc6 (=0 again)
        size_t len = strlen(name);                // 0x00405d84..8f
        if (len != 0) {                           // 0x00405d90 JZ -> 0x00405dc6
            char *dup = (char *)CRT_malloc(len + 1); // 0x00405d92..9b
            thisPtr->lpszSessionNameA = dup;      // 0x00405da0 EVEN WHEN dup == NULL
            if (dup != NULL)                      // 0x00405da3 JZ -> 0x00405dc9
                memcpy(dup, name, len + 1);       // 0x00405da5..dc2 (NUL incl.)
        }
    }

    if (thisPtr->lpszPasswordA != NULL)           // 0x00405dc9..d1: always 0 (0x00405d7a)
        Mem_Free(thisPtr->lpszPasswordA);         // 0x00405dd3..d4 DEAD CODE, kept verbatim

    const char *pass = other->lpszPasswordA;      // 0x00405dcc (load BEFORE the dead free)
    if (pass != NULL) {                           // 0x00405dde JZ -> 0x00405e2f
        size_t len2 = strlen(pass);               // 0x00405de0..eb
        if (len2 != 0) {                          // 0x00405dec JZ -> 0x00405e2f
            char *dup = (char *)CRT_malloc(len2 + 1); // 0x00405dee..df7
            thisPtr->lpszPasswordA = dup;         // 0x00405dfc EVEN WHEN dup == NULL
            if (dup != NULL) {                    // 0x00405dff JZ -> 0x00405e36
                memcpy(dup, pass, len2 + 1);      // 0x00405e01..e20 (NUL incl.)
                thisPtr->dwReserved = other->dwReserved; // 0x00405e22..25
                return thisPtr;                   // 0x00405e1b MOV EAX,EBX; RET 0x4
            }
        }
    }
    // 0x00405e2f re-stores +0x34 = 0 (redundant: it is 0 here on both branches; the
    // dup==NULL branch jumps straight to 0x00405e36, where +0x34 is already NULL).
    thisPtr->dwReserved = other->dwReserved;      // 0x00405e36..3b
    return thisPtr;                               // 0x00405e3e MOV EAX,EBX
}
RE_REPLACE_SIG(0x00405d60, CNetSessionDesc_Assign, "src/game/net_sync.cpp", "53558b6c24");

// ---- I64 chunk 1 part 2 (P115b_prep: entity net replication 0x00406190..0x00406450) ----
// ASM read IN FULL this session (decomp/strat_all.asm lines 7260..7385, 7432..7657):
//  - Init 0x00406190: thiscall(float, ptr), RET 0x8. The facade [0x00574644] +0x00 is
//    mpsetup.h's CNetSession (nLocalPlayerSlot +0x30, dpidLocalPlayer +0x2c and
//    pNetIdCounters +0x4c all match this asm; the M112 "pTransport" name covers the
//    SAME object - naming flag for the merge). Entity tail +0x4700 named for the first
//    time here (see CGameEntityNetTail); +0x4704 intRate is __ftol 0x005283d0 at
//    0x004061a2 (component.h:1333 "MSVC __ftol ... truncating"; the plain C cast
//    matches, entities.cpp:650 precedent). Time: [0x005bd960]==0 -> timeGetTime
//    (CALL [0x006007b0]) - [0x005bd968], else [0x005bd964] (0x00406255..71). Timer
//    sub-object at +0x4710 -> 0x00405980 (camera.cpp:18 shape: thiscall, (int,DWORD),
//    RET 8). Hash insert: pool at facade+0x38 via 0x004158f0 (containers.h:73 "0x0c
//    nodes" variant, canonical macro name from entities.cpp:1055), header at facade+0x44
//    = containers.h CHashTable (nBuckets/ppBuckets/mask) - mpsetup.h:139-144 pinning.
//    Register 0x0041d6c0: ECX = facade, one PUSHed arg, RET 4 (POP EBX at 0x004062f8);
//    its name is still the P115b/AI-index hypothesis; the call shape is asm-checked.
//  - Term 0x00406370: thiscall, RET 0. GEMINI-AUDIT FIX CONFIRMED against asm: the mask
//    for the first bucket lookup is [EAX+0x4c] with EAX = [0x00574644] directly
//    (0x00406395) = facade+0x4c = the hash header mask, NOT a field of the session.
//    Node push-back: node->key := pool->pFreeHead, pool->pFreeHead := node
//    (0x00406408..0c; key doubles as the free-next, mpsetup.h:142-144).
//    isLocal!=0 -> SendEntityDisconnect_2B with ECX = proxy and NO null guard
//    (0x00406418-1e; this file's own rebuild).
//  - GetNetSpawnIds 0x00406450: thiscall(ptr), RET 4. isLocal==0 or no session ->
//    return 1 WITHOUT touching pOutIds (0x00406450..65, 0x00406520). Inline player
//    scan (does NOT call 0x00406310) and inline 3-global peer-mask AND (does NOT call
//    0x00404510) - both reproduced inline per the asm. pOutIds[1] reads the counter
//    WITHOUT incrementing it (0x00406517..1a, vs Init's ++ at 0x00406250..53).
// NOT TESTABLE (need a live session/pool), checked against the asm instead.
// CNetPlayerTable_FindSlotByDPID 0x00406310 IS self-tested (st_net_sync.cpp).

// CGameEntity's net-replication tail at +0x4700 (M115 names these offsets; the full
// entity layout stays with the entities milestone - CGameEntity is opaque in this
// file). Every offset below is a store/load seen in the asm of 0x00406190/0x00406370/
// 0x00406450 THIS session.
struct CGameEntityNetTail {
    uint32_t isLocal;           // +0x4700 (1 = this process owns the entity)
    float updateRate;           // +0x4704 (raw dword store 0x0040619c)
    int32_t intRate;            // +0x4708 (__ftol of updateRate, 0x004061a2)
    uint32_t netObjectId;       // +0x470c
    uint8_t rateTimer[0x0c];    // +0x4710 (0x00405980/0x00405950 sub-object)
    uint32_t cached_02a8;       // +0x471c (copy of entity+0x2a8, 0x0040627f/8b)
    uint32_t cached_02b4;       // +0x4720 (copy of entity+0x2b4, 0x00406285/91)
    uint32_t zero4724;          // +0x4724 (zeroed at 0x00406297)
    CNetEntityProxy *pNetProxy; // +0x4728
    uint32_t nextSubObjectId;   // +0x472c (pSpawnIds[1] at 0x004061ef)
    uint32_t spawnId2_4730;     // +0x4730 (pSpawnIds[2] at 0x004061f8)
    uint8_t interp4734[0x4c];   // +0x4734 (transform/interp history; untouched here)
    uint32_t lastSeq4780;       // +0x4780 (zeroed at 0x004062ff)
};
static_assert(sizeof(CGameEntityNetTail) == 0x84, "CGameEntityNetTail size");
static_assert(offsetof(CGameEntityNetTail, netObjectId) == 0x0c, "CGameEntityNetTail::netObjectId");
static_assert(offsetof(CGameEntityNetTail, rateTimer) == 0x10, "CGameEntityNetTail::rateTimer");
static_assert(offsetof(CGameEntityNetTail, pNetProxy) == 0x28, "CGameEntityNetTail::pNetProxy");
static_assert(offsetof(CGameEntityNetTail, lastSeq4780) == 0x80, "CGameEntityNetTail::lastSeq4780");

// timeGetTime via the IAT slot (cursor.h:178 imp_timeGetTime; the exe calls
// [0x006007b0] at 0x00406265; savegame.cpp:119/2600 precedent for this local form)
typedef DWORD (__stdcall *RE_TimeGetTimeFn)(void);
#define imp_timeGetTime timeGetTime
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
// clock globals (globals.h:1077-1079; net_sync.cpp does not include globals.h)
#ifndef g_ClockPauseCount_5bd960
#endif
#ifndef g_ClockPausedAt_5bd964
#endif
#ifndef g_ClockBaseTick_5bd968
#endif

// callees
#define CNetRateTimer_InitWithJitter \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pTimer, int idx, uint32_t tick), 0x00405980) // camera.cpp:18 (RET 8 at 0x004059a6); CALL site 0x00406274-7a pushes tick,1
#define CFreeListPool_Alloc_0x0C_HashNode \
    RE_FUNC(SHashNode *(__attribute__((thiscall)) *)(CFreeListPool *), 0x004158f0) // canonical name entities.cpp:1055; ECX = facade+0x38 at 0x004062ad-0x004062b2, no stack args
#define CNetWorldSyncManager_RegisterReplicatedEntity \
    RE_FUNC(CNetEntityProxy *(__attribute__((thiscall)) *)(void *pFacade, CGameEntity *pEntity), 0x0041d6c0) // call shape asm-checked (ECX=[0x00574644], PUSH entity at 0x004062f2, RET 4 via POP EBX 0x004062f8); the NAME is the AI-index hypothesis until 0x0041d6c0 itself is checked

// forward declarations for the cross-references below (chunk-1 convention)
void __thiscall CGameEntity_InitNetReplication(CGameEntity *thisPtr, float updateRate, const uint32_t *pSpawnIds);
int __thiscall CNetPlayerTable_FindSlotByDPID(void *pPlayerTable, const uint32_t *pDpid);

// 0x00406190: __thiscall(float updateRate, const uint32_t *pSpawnIds), RET 0x8.
void __thiscall CGameEntity_InitNetReplication(CGameEntity *thisPtr, float updateRate,
                                               const uint32_t *pSpawnIds)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);

    net->updateRate = updateRate;                       // 0x0040619c
    net->intRate = x87_ftol(updateRate);                // 0x00406195/0x004061a2 FLD + __ftol

    if (g_NetSession_574644 == NULL) {                        // 0x004061ad..b6
        net->isLocal = 1;                               // 0x004061b8
        net->pNetProxy = NULL;                          // 0x004061c2
        return;                                         // RET 0x8 at 0x004061ca
    }

    net->isLocal = (pSpawnIds == NULL) ? 1 : 0;         // SETZ 0x004061d1..dc
    if (pSpawnIds != NULL) {                            // remote-spawn ids (0x004061e4..f8)
        net->netObjectId = pSpawnIds[0];
        net->nextSubObjectId = pSpawnIds[1];
        net->spawnId2_4730 = pSpawnIds[2];
    } else {
        CNetSession *session = (CNetSession *)((CNetSessionGlobal *)g_NetSession_574644)->pTransport; // [[0x00574644]] 0x00406209
        if (session->nLocalPlayerSlot < 0 && session->dpidLocalPlayer != 0) { // 0x0040620b..1d
            int slot = CNetPlayerTable_FindSlotByDPID(
                (char *)session + 4, &session->dpidLocalPlayer);        // 0x0040620e/21f-22 CALL 0x00406310
            session->nLocalPlayerSlot = slot;                           // 0x00406229
            if (slot >= 0)                                              // 0x0040622c JL
                NetPeerMask_MaskOutPlayerSlot(slot);                    // 0x00406230 CALL 0x00404510
        }
        net->netObjectId = session->pNetIdCounters[session->nLocalPlayerSlot]++; // 0x00406235..53
        uint32_t curTime;                                               // 0x00406255..6b
        if (g_ClockPauseCount_5bd960 == 0)
            curTime = imp_timeGetTime() - g_ClockBaseTick_5bd968;       // CALL [0x006007b0]
        else
            curTime = g_ClockPausedAt_5bd964;                           // 0x0040625e
        CNetRateTimer_InitWithJitter(&net->rateTimer[0], 1, curTime);   // LEA ECX,[this+0x4710] 0x00406274
        net->cached_02a8 = *(uint32_t *)((char *)thisPtr + 0x2a8);      // 0x0040627f/8b
        net->cached_02b4 = *(uint32_t *)((char *)thisPtr + 0x2b4);      // 0x00406285/91
        net->zero4724 = 0;                                              // 0x00406297
    }

    if (((CNetSessionGlobal *)g_NetSession_574644)->pTransport != NULL) {            // CMP [EDI],0 at 0x004062a3
        uint32_t objId = net->netObjectId;              // 0x004062a7
        CFreeListPool *pool = (CFreeListPool *)((char *)g_NetSession_574644 + 0x38); // ADD EDI,0x38
        CHashTable *tbl = (CHashTable *)((char *)g_NetSession_574644 + 0x44); // +0x44 nBuckets / +0x48 buckets / +0x4c mask
        SHashNode *node = CFreeListPool_Alloc_0x0C_HashNode(pool);              // 0x004062b2
        if (node != NULL) {                             // 0x004062b9..bb JZ -> 0x004062ec
            node->key = objId;                          // 0x004062bd
            node->value = thisPtr;                      // 0x004062bf
            uint32_t bucket = (tbl->mask != 0)          // 0x004062c2..d6
                            ? (objId & tbl->mask)
                            : (objId % tbl->nBuckets);
            node->pNext = tbl->ppBuckets[bucket];       // 0x004062e3
            tbl->ppBuckets[bucket] = node;              // 0x004062e9
        }
    }

    net->pNetProxy = CNetWorldSyncManager_RegisterReplicatedEntity(g_NetSession_574644, thisPtr); // 0x004062ec..f9
    net->lastSeq4780 = 0;                               // 0x004062ff
    net->pNetProxy->pNetTransport = 0;                  // MOV [EAX+0x8],0 at 0x00406306 - NO null
}                                                       // guard: faithful, NULL proxy crashes here too
// I64 chunk 4 (session 328): the 7c0ff20 landing defined this body but omitted its hook
// line. Sig "8b44240455" = the first 5 bytes read from the asm THIS session
// (00406190 8b442404 MOV EAX,[ESP+4]; 00406194 55 PUSH EBP).
RE_REPLACE_SIG(0x00406190, CGameEntity_InitNetReplication, "src/game/net_sync.cpp", "8b44240455");

// 0x00406310: __thiscall(const uint32_t *pDpid), RET 0x4. ECX = session + 4 = the player
// table view (mpsetup.h:98; CALL sites 0x00406222 / 0x00406578 push &dpidLocalPlayer =
// table+0x28 and set ECX = LEA session,4). Table fields in CNetSession terms: count =
// table+0x10 (nMaxPlayers), entries = table+0x08 (pPlayers, stride 0x20 =
// SNetPlayerTableEntry), lock = table+0x30 (csLock). SELF-TESTED (st_net_sync.cpp):
// found / not-found / count<=0 branches on random tables.
int __thiscall CNetPlayerTable_FindSlotByDPID(void *pPlayerTable, const uint32_t *pDpid)
{
    CNetSession *session = (CNetSession *)((char *)pPlayerTable - 4);
    EnterCriticalSection(&session->csLock);             // CALL [0x0060058c]
    int n = session->nMaxPlayers;
    if (n > 0) {
        uint32_t want = *pDpid;
        const SNetPlayerTableEntry *players = session->pPlayers;
        for (int i = 0; i < n; ++i) {                   // stride 0x20
            if (players[i].dpid == want) {
                LeaveCriticalSection(&session->csLock);
                return i;
            }
        }
    }
    LeaveCriticalSection(&session->csLock);
    return -1;
}
RE_REPLACE_SIG(0x00406310, CNetPlayerTable_FindSlotByDPID, "src/game/net_sync.cpp", "5356578bf9");

// 0x00406370: __thiscall(void), RET 0 (c3 at 0x00406442). Unlinks the entity's hash node
// and returns it to the facade+0x38 pool, then disconnect + unbind the proxy.
void __thiscall CGameEntity_TermNetReplication(CGameEntity *thisPtr)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);

    if (g_NetSession_574644 == NULL)                          // 0x00406378/7d
        return;
    if (((CNetSessionGlobal *)g_NetSession_574644)->pTransport != NULL) {            // CMP [EAX],0 at 0x00406383
        uint32_t objId = net->netObjectId;              // 0x0040638c
        CFreeListPool *pool = (CFreeListPool *)((char *)g_NetSession_574644 + 0x38); // LEA EDI,0x38
        CHashTable *tbl = (CHashTable *)((char *)g_NetSession_574644 + 0x44);
        // audit fix CONFIRMED: mask = [facade+0x4c] (MOV EAX,[EAX+0x4c] 0x00406395)
        uint32_t bucket = (tbl->mask != 0)              // 0x00406398..a9
                        ? (objId & tbl->mask)
                        : (objId % tbl->nBuckets);
        SHashNode *node = tbl->ppBuckets[bucket];       // 0x004063ac
        while (node != NULL && node->key != objId)      // 0x004063b3..bc chain walk
            node = node->pNext;
        if (node != NULL) {                             // 0x004063be..c0 JZ -> 0x0040640e
            uint32_t key = node->key;                   // 0x004063c5 (re-read, same value)
            uint32_t delBucket = (tbl->mask != 0)       // 0x004063c2..d8 SECOND mask branch
                               ? (key & tbl->mask)      //   (the original recomputes it
                                : (key % tbl->nBuckets);//    from the found node's key)
            SHashNode **ppSlot = &tbl->ppBuckets[delBucket]; // LEA EDX 0x004063dd
            SHashNode *search = *ppSlot;                // 0x004063e0
            SHashNode *prev = NULL;                     // XOR ESI,ESI 0x004063db
            while (search != NULL && search->key != key) { // 0x004063e6..f1
                prev = search;
                search = search->pNext;
            }
            if (search != NULL) {                       // 0x004063f3..f5
                if (prev != NULL)                       // 0x004063f7/39
                    prev->pNext = search->pNext;        // 0x004063fb..fe
                else
                    *ppSlot = search->pNext;            // 0x00406403..06
            }
            // push back on the pool free list (0x00406408..0c); node->key is the free-next
            node->key = (uint32_t)(uintptr_t)pool->pFreeHead;
            pool->pFreeHead = node;
        }
    }

    if (net->isLocal != 0)                              // 0x0040640e..16
        CNetEntityProxy_SendEntityDisconnect_2B(net->pNetProxy); // 0x0040641e (no null guard - faithful)

    if (net->pNetProxy != NULL) {                       // 0x00406423..2b
        CNetEntityProxy_BindEntity(net->pNetProxy, NULL);          // 0x0040642f PUSH 0
        net->pNetProxy = NULL;                          // 0x00406434
    }
}
RE_REPLACE_SIG(0x00406370, CGameEntity_TermNetReplication, "src/game/net_sync.cpp", "a144465700");

// 0x00406450: __thiscall(uint32_t *pOutIds), RET 0x4. Fills the 3-dword spawn id block
// {netObjectId, counter, 0}; returns 1 on every path. The player-slot resolution and the
// 3-global peer-mask AND are INLINED in the original (no CALL 0x00406310 / 0x00404510) -
// kept inline, matching 0x004064a1..02.
int __thiscall CGameEntity_GetNetSpawnIds(CGameEntity *thisPtr, uint32_t *pOutIds)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);

    if (net->isLocal == 0 || g_NetSession_574644 == NULL)     // 0x00406450..65
        return 1;                                       // pOutIds untouched (0x00406520)

    pOutIds[0] = 0; pOutIds[1] = 0; pOutIds[2] = 0;     // 0x00406477..7c
    pOutIds[0] = net->netObjectId;                      // 0x0040647f..85

    CNetSession *session = (CNetSession *)((CNetSessionGlobal *)g_NetSession_574644)->pTransport; // 0x00406488..90 (EDI = session+4)
    if (session->nLocalPlayerSlot < 0 && session->dpidLocalPlayer != 0) { // 0x00406493..9f
        EnterCriticalSection(&session->csLock);         // LEA EBX,[EDI+0x30]; CALL [0x0060058c]
        uint32_t dpid = session->dpidLocalPlayer;       // 0x004064b4
        const SNetPlayerTableEntry *players = session->pPlayers; // 0x004064b7
        int slot = -1;
        for (int i = 0; i < session->nMaxPlayers; ++i) { // TEST/JLE 0x004064b2, JL 0x004064c4
            if (players[i].dpid == dpid) {              // CMP/JZ 0x004064bc (JZ -> 0x00406528 leave)
                slot = i;
                break;
            }
        }
        LeaveCriticalSection(&session->csLock);         // 0x004064c6 / 0x00406529
        session->nLocalPlayerSlot = slot;               // 0x004064d2
        if (slot >= 0) {                                // 0x004064d5 JL -> 0x00406508
            const uint32_t keep = g_PeerSlotClearMask_5423b8[slot]; // MOV EAX,[ESI*4+0x005423b8]
            g_5745b4 &= keep;                  // 0x004064de..f6
            g_5745b8 &= keep;             // 0x004064e4..fc ([0x005745b8])
            g_5745bc &= keep;                  // 0x004064ea..02
        }
    }

    pOutIds[1] = session->pNetIdCounters[session->nLocalPlayerSlot]; // 0x00406508..1a, NO ++
    return 1;                                           // 0x00406520 MOV EAX,1; RET 0x4
}
RE_REPLACE_SIG(0x00406450, CGameEntity_GetNetSpawnIds, "src/game/net_sync.cpp", "8b81004700");

// ---- I64 chunk 2 (P115c_prep: spawn broadcast + net transform interpolation,
// 0x00406540..0x00406890) ----
// ASM read IN FULL this session (decomp/strat_all.asm lines 7610..7672, 7673..7703,
// 7704..7846) for 0x00406540/0x00406600/0x00406660; 0x00406890 is the pack's FAST
// PATH (Argon whole-asm audit OK). 0x00406600 is SELF-TESTED in st_net_sync.cpp
// (136a chunk 4); the other three are NOT TESTABLE (live session / transport).
//   - BroadcastSpawn 0x00406540: thiscall(const SpawnParams*, void* posBuf), RET 8.
//     CALL 0x00406310 (table = session+4, dpid ptr at table+0x28 - 0x00406575..78),
//     inline 3-global peer-mask AND (0x00406584..af, no CALL 0x00404510), counter read
//     at pNetIdCounters[slot] WITHOUT ++ (0x004065c8) stored at posBuf+0x08 (0x004065cb).
//     Send call 0x004065ea pushes 4 dwords (0x65c6, 0x65c7 overwritten by FSTP at
//     0x65df, 0x65e2, 0x65e9): session, param1, raw bits of updateRate (+0x4704),
//     posBuf - exactly the shape of this file's own __stdcall rebuild
//     CNetWorldSyncManager_SendSpawnPacket_1C (4 args, RET 0x10, "0x00401d5a..0x00401d5f").
//     Naming flag: its 3rd arg is called netObjectId in that rebuild but carries the
//     updateRate float bits at THIS call site. ECX = [facade+0x84] set at 0x004065e3;
//     the rebuild never reads ECX (0x00414650's ECX = arg1 there), so the __stdcall
//     call matches the original behaviour.
//   - ResetNetUpdateTimers 0x00406600: thiscall(int32 currentTime), RET 4 (C2 04 00 at
//     0x00406650). lastSeq4780 := 0 (0x00406619); CALL 0x004059f0 ECX = this+0x4710
//     (0x00406612..23, PUSH arg BEFORE the zeroing store); sub list head +0xd4, per-sub
//     flag +0x214 and timer +0x21c (0x00406632..43); list step ESI = [ESI] (0x00406648).
//   - InterpolateNetTransform 0x00406660: thiscall(float alpha), RET 4 (0x00406884).
//     CALL 0x00406890 first (0x00406667); raw entity dword +0x1c34 != 0 -> exit
//     (0x0040666c). Gemini audit fix CONFIRMED at 0x00406685: IMUL EAX,[ESP+0x14] =
//     [0x005bd958] * (alpha raw bits) + [0x005bd938] (globals.h canonical
//     g_ClockAdjust_5bd958 / g_GameMs). historyCount = tail+0x5c (0x0040668e).
//     count==1: pos +0x1fc/+0x200 and yaw +0x20c := x1/y1/yaw1 (0x004066a1..bf).
//     count>1 and history[+0x34] == 0 (0x004066cd): deltaX/Y = x1-x0 / y1-y0
//     (0x004066db..709), shortest-arc yaw delta via CALL 0x0052840a fmod with
//     twoPi = FADD ST0,ST0 of pi const [0x0053b090] (0x0040670f..75e; the wrap-add
//     uses -2.0f [0x0053b0a8] with FSUBR/FSUBP = "m += twoPi", constants read via
//     Ghidra this session), then history[+0x44]=wrapped delta, [+0x34]=1, [+0x48]=(float)time0,
//     [+0x38]=1/((float)time1-(float)time0) (FDIVR 1.0f const [0x0053b0ac] 0x004067a6).
//     t = ((float)(uint)curTime - history[+0x2c] - history[+0x48]) * history[+0x38]
//     (FILD with ZEROED high dword at 0x004067c0..dc = zero-extend, so use uint32
//     curTime); pos = delta*t + start (0x004067e6..06); yaw = wrap(fmod(deltaYaw*t +
//     yaw0, twoPi)) (0x0040680c..79).
//   - ProcessQueuedTransformUpdates 0x00406890: FAST PATH (audit OK); callee RET n for
//     its externals read from the exe THIS session: 0x00406a90 C2 04 00 (RET 4),
//     0x00406ad0 C2 14 00 (RET 0x14), 0x00406b80 C2 04 00 (RET 4), 0x004070f0 C2 04 00
//     (RET 4; bucket chain walks node+0x1c, header {nBuckets +0, buckets +4, mask +8}),
//     0x0041ab00 C2 04 00 (pool push, containers.h NetFreeListPool note line 86).

// CNetTransformHistory, TransformQueueNode (with its pack(1) pair) and
// TransformQueueHead: ONE definition each in src/game/shared_structs.h
// (H2, session 186; layout corroboration notes live there).

typedef TransformQueueNode SNetTransformNode;
typedef TransformQueueHead SNetTransformQueue;
typedef TransformQueueHead STransformQueueHeader;

// clock globals (canonical names globals.h:1068/1073; net_sync.cpp does not include
// globals.h - same #ifndef pattern as the P115b clock trio above)
#ifndef g_GameMs
#endif
#ifndef g_ClockAdjust_5bd958
#endif

// callees (RET n each, THIS session: tail bytes C2 04 00 / C2 14 00 read with Ghidra
// read_memory at the function ends, or canonical names already asm-checked in repo)
#ifndef CNetRateTimer_ResetWithJitter
#define CNetRateTimer_ResetWithJitter \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pTimer, int32_t currentTime), 0x004059f0) // RET 4 (net_chat.cpp:1023/0x00405a08, asm-checked IN FULL there; hook installed there - call address = our rebuild)
#endif
// 0x00406a90/0x00406ad0/0x00406b80 were the RE_FUNC macros here in chunk 2; they are
// rebuilt further down in this file (I64 chunk 4, P115d_prep), so they become forward
// declarations with the identical names/signatures (chunk-1 convention). RET n kept
// from chunk 2 (0x00406a90 RET 4 at 0x00406ac2, 0x00406ad0 RET 0x14 at 0x00406b7b,
// 0x00406b80 RET 4 at 0x00406c7c).
void __thiscall CNetTransformBST_FreeSubtreeToPool(void *pClientObj, TransformQueueNode *pNode);
void __thiscall CNetTransformHistory_PushSample(CNetTransformHistory *this_ptr, float x, float y,
                                                float z, uint32_t sequence, uint32_t localTime);
void __thiscall CGameEntity_TraverseTransformBSTInOrder(CGameEntity *this_ptr, TransformQueueNode *pRoot);
// 0x004070f0 was the RE_FUNC call-macro here in chunk 2; it is rebuilt in I64 chunk 5
// (P115e_prep) below, so it becomes a forward declaration (chunk-1 convention).
// RET 4 (C2 04 00 at 0x0040711f); header at ECX = clientObj+0x1c.
TransformQueueHead *__thiscall CHashTable_FindTransformQueueByNetId(void *pHash0x1c, uint32_t netObjectId);
#define CFreeListPool_ReturnNode \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFreeListPool *pPool, void *pNode), 0x0041ab00) // RET 4; *node = pool->freeHead; pool->freeHead = node (fn.py decomp THIS session; containers.h:86)
#ifndef CFortress_RefreshActiveStateFlags
#define CFortress_RefreshActiveStateFlags \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pFortress), 0x00433550) // canonical name explore.cpp:1227 (thiscall, RET 0)
#endif

int __thiscall CGameEntity_ProcessQueuedTransformUpdates(CGameEntity *thisPtr);

// 0x00406540: __thiscall(const SpawnParams *pParams, void *pPosBuf), RET 0x8.
// Local player owns it (isLocal at +0x4700) and a session exists: resolve
// nLocalPlayerSlot (CALL 0x00406310), mask the slot out of the three peer masks,
// write the current per-slot netId counter (NO ++) at pPosBuf+0x08 and broadcast the
// opcode-0x1C spawn packet. Returns 1 with nothing touched otherwise (0x004065f4..fb);
// the success path returns 0x00401c70's EAX = CNetTransport_SendPacketByPeerMask's
// status (0x004065ea CALL; POP EDI; POP ESI; RET 0x8 at 0x004065ef..f1 never touch EAX).
int __thiscall CGameEntity_BroadcastSpawn(CGameEntity *thisPtr, const SpawnParams *pParams, void *pPosBuf)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);

    if (net->isLocal == 0 || g_NetSession_574644 == NULL)     // 0x00406544..59
        return 1;                                       // 0x004065f4..fb
    CNetSession *session = (CNetSession *)((CNetSessionGlobal *)g_NetSession_574644)->pTransport; // 0x0040655f

    if (session->nLocalPlayerSlot < 0 && session->dpidLocalPlayer != 0) { // 0x00406561..73
        int slot = CNetPlayerTable_FindSlotByDPID(
            (char *)session + 4, &session->dpidLocalPlayer);            // 0x00406575..78
        session->nLocalPlayerSlot = slot;                               // 0x0040657f
        if (slot >= 0) {                                                // 0x00406582 JL
            const uint32_t keep = g_PeerSlotClearMask_5423b8[slot];          // 0x00406584
            g_5745b4 &= keep;                                  // 0x0040658b..99
            g_5745b8 &= keep;                             // 0x00406591..a9
            g_5745bc &= keep;                                  // 0x0040659f..af
        }
    }
    // 0x004065ba: slot re-read AFTER resolution; counter read has NO ++ (0x004065c8,
    // like GetNetSpawnIds) - but this one stores it at posBuf+0x08 (0x004065cb).
    *(uint32_t *)((char *)pPosBuf + 0x08) =
        session->pNetIdCounters[session->nLocalPlayerSlot];             // 0x004065b5..cb

    // 0x004065ce..ea: ECX = [facade+0x84] (ignored by the rebuild, see header comment);
    // 4 stack dwords session, pParams, updateRate raw bits (FLD [EDI+0x4704] /
    // FSTP [ESP] at 0x004065d3/df), pPosBuf.
    // F2/A906a row 1: the old "fall off the end, EAX comes through" was UB in a
    // non-void function (GCC -O2 may omit the ret/epilogue). The asm is explicit:
    // 0x004065ea CALL 0x00401c70; POP EDI; POP ESI; RET 0x8 -> return its status.
    return CNetWorldSyncManager_SendSpawnPacket_1C(
        (void *)session, pParams, *(uint32_t *)&net->updateRate, pPosBuf);
}
RE_REPLACE_SIG(0x00406540, CGameEntity_BroadcastSpawn, "src/game/net_sync.cpp", "56578bf98b");

// 0x00406600: __thiscall(int32 currentTime), RET 0x4. Restart this entity's update
// timer (and each attached sub-object's, if flagged) with fresh jitter.
void __thiscall CGameEntity_ResetNetUpdateTimers(CGameEntity *thisPtr, int32_t currentTime)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);

    if (net->isLocal == 0)                              // 0x00406604..0c
        return;
    CNetRateTimer_ResetWithJitter(&net->rateTimer[0], currentTime);     // LEA 0x4710, PUSH 0x00406618
    net->lastSeq4780 = 0;                               // 0x00406619 (MOV after the PUSH)
    for (char *sub = *(char **)((char *)thisPtr + 0xd4); sub != NULL;    // 0x00406628
         sub = *(char **)sub) {                         // 0x00406648 (list head at +0x00)
        if (*(uint32_t *)(sub + 0x214) != 0)            // 0x00406632..3a
            CNetRateTimer_ResetWithJitter(sub + 0x21c, currentTime);    // 0x0040663c..43
    }
}
RE_REPLACE_SIG(0x00406600, CGameEntity_ResetNetUpdateTimers, "src/game/net_sync.cpp", "568bf1578b");

// 0x00406660: __thiscall(float alpha), RET 0x4. Apply queued transform updates, then
// linearly interpolate X/Y and shortest-arc yaw at (clock-adjust * alpha-bits + game
// ms). NOTE 0x00406685: the float argument is multiplied AS AN INTEGER (IMUL reads
// [ESP+0x14] raw bits - no ftol; Gemini audit fix confirmed against asm).
void __thiscall CGameEntity_InterpolateNetTransform(CGameEntity *thisPtr, float alpha)
{
    CGameEntity_ProcessQueuedTransformUpdates(thisPtr);              // 0x00406667

    if (*(uint32_t *)((char *)thisPtr + 0x1c34) != 0)                // 0x0040666c
        return;
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);
    CNetTransformHistory *h = (CNetTransformHistory *)&net->interp4734[0];

    uint32_t alphaBits;                                              // 0x00406685 IMUL
    memcpy(&alphaBits, &alpha, sizeof(alphaBits));
    uint32_t curTime = (uint32_t)g_ClockAdjust_5bd958 * alphaBits + (uint32_t)g_GameMs;

    if (h->historyCount == 0)                                        // 0x00406696
        return;
    if (h->historyCount == 1) {                                      // 0x0040669c
        *(float *)((char *)thisPtr + 0x1fc) = h->x1;                 // 0x004066a1..a7
        *(float *)((char *)thisPtr + 0x200) = h->y1;                 // 0x004066ad..b3
        *(float *)((char *)thisPtr + 0x20c) = h->yaw1;               // 0x004066b9..bf
        return;
    }

    // 0x0053b090 = pi float const (exe .rdata); 0x0053b0a8 = -2.0f; 0x0053b0ac = 1.0f.
    // twoPi comes from FADD ST0,ST0 (0x00406715/0x00406818) = exactly pi + pi.
    const float kPi_53b090 = *k_f_53b090;
    const float kNegTwo_53b0a8 = -2.0f;
    const float kOne_53b0ac = 1.0f;

    if (h->interpInit == 0) {                                        // 0x004066cd
        volatile float dxInit = h->x1 - h->x0;                       // 0x004066db..703 FSTP +0x4770
        volatile float dyInit = h->y1 - h->y0;                       // 0x004066e1..709 FSTP +0x4774
        h->deltaX = dxInit;
        h->deltaY = dyInit;
        // 0x004066f5..75e: shortest arc for the yaw delta. diffYaw stays 80-bit into
        // _CIfmod (0x0052840a), FST spills mF32 while keeping 80-bit m for the >= pi test.
        long double diffYaw = (long double)h->yaw1 - h->yaw0;        // 0x004066f5..fb
        long double twoPi80 = (long double)kPi_53b090 + kPi_53b090;  // 0x0040670f..15
        volatile float twoPiF32 = (float)twoPi80;                    // 0x00406717 FST [ESP+0x8]
        // The guard is NOT a C99 shortcut: the 1998 _CIfmod (0x0052840a -> __cintrindisp2
        // 0x0052bf20 -> __trandisp2 0x0052c1f7) FXAM-class-dispatches its two FPU operands and
        // reaches FPREM (0x00528414) only when BOTH are normal. A ZERO dividend (either sign)
        // with a normal divisor jumps to 0x0052c294 = `FSTP ST0 / FSTP ST0 / FLDZ`, so the
        // result is +0.0 and the dividend's sign is discarded; the same leg is rebuilt in
        // src/core/crt_compat.cpp:2176-2179. The host fmodl here (math.h, net_sync.cpp:33)
        // keeps -0.0, so `== 0.0L ? 0.0L` is what reproduces 0x0052c294. Proven differentially:
        // deleting it makes the 0x00406660 self-test arm st.index%8==6 fail at ent+0x477b
        // (original 00, rebuilt 80) - M144-14, review rows t3_s0662 X87_FMOD_NEG_ZERO.
        long double m = (diffYaw == 0.0L) ? 0.0L : fmodl(diffYaw, twoPi80); // 0x0040671b _CIfmod
        volatile float mF32 = (float)m;                              // 0x00406720 FST [ESP+0x14]
        float mWrapped = mF32;
        if (!x87_c0(m, kPi_53b090)) {                                // 0x00406724..33 (80-bit m >= pi)
            mWrapped = mF32 - twoPiF32;                              // 0x00406735
        } else if (x87_c0(mF32, -(long double)kPi_53b090)) {         // 0x0040673b..4c (32-bit mF32 < -pi)
            mWrapped = (float)((long double)mF32
                       - (long double)kPi_53b090 * kNegTwo_53b0a8);  // 0x0040674e..5a
        }
        // 0x00406762..b4: FILD qword (zero-extended uint32 -> exact 80-bit integer) for
        // t0 and t1; FDIVR 1.0f / (t1 - t0) in 80-bit before storing interpStartTime / invDeltaTime.
        long double t0 = (long double)(uint64_t)(uint32_t)h->time0;  // 0x0040677a
        long double t1 = (long double)(uint64_t)(uint32_t)h->time1;  // 0x0040678e
        volatile float dYawInit = mWrapped;
        volatile float t0Init = (float)t0;
        volatile float invDtInit = (float)((long double)kOne_53b0ac / (t1 - t0));
        h->interpInit = 1;                                           // 0x00406792
        h->deltaYaw = dYawInit;                                      // 0x004067a0 FSTP
        h->interpStartTime = t0Init;                                 // 0x004067ae FSTP
        h->invDeltaTime = invDtInit;                                 // 0x004067b4 FSTP
    }

    // 0x004067ba..e2: FILD qword (exact uint32 -> 80-bit), 80-bit subs and mul before FSTP t
    volatile float deltaX = h->deltaX;                               // 0x004067ba FLD [ESI+0x4770]
    volatile float startT = h->interpStartTime;                      // 0x004067d6 FSUB [ESI+0x477c]
    volatile float invDt = h->invDeltaTime;                          // 0x004067dc FMUL [ESI+0x476c]
    volatile float t = (float)((((long double)(uint64_t)(uint32_t)curTime - h->clockOffsetAvg)
                                 - startT) * invDt);
    *(float *)((char *)thisPtr + 0x1fc) = (float)((long double)deltaX * t + h->x0); // 0x004067e6..f0
    volatile float deltaY = h->deltaY;                               // 0x004067f6 FLD [ESI+0x4774]
    *(float *)((char *)thisPtr + 0x200) = (float)((long double)deltaY * t + h->y0); // 0x004067f6..806

    // 0x0040680c..879: yaw = wrap(deltaYaw * t + yaw0) into [-pi, pi]. arg0 stays 80-bit,
    // twoPi spilled to float via [ESP+0x8], _CIfmod returns 80-bit newYaw used in both FCOMs.
    volatile float deltaYaw = h->deltaYaw;                           // 0x0040680c FLD [ESI+0x4778]
    long double rawYaw = (long double)deltaYaw * t + h->yaw0;        // 0x0040680c..26
    volatile float twoPiYawF32 = (float)((long double)kPi_53b090 + kPi_53b090); // 0x00406812..22
    // Same 0x0052c294 `FLDZ` leg as the init site above (guard = the zero-dividend class),
    // proven by the 0x00406660 self-test arm st.index%8==7 (rawYaw -0.0 -> ent+0x20c +0.0).
    long double newYaw = (rawYaw == 0.0L) ? 0.0L : fmodl(rawYaw, twoPiYawF32); // 0x00406830 _CIfmod
    float outYaw;
    if (!x87_c0(newYaw, kPi_53b090))                                 // 0x00406835..40 (80-bit newYaw >= pi)
        outYaw = (float)(newYaw - twoPiYawF32);                      // 0x00406842
    else if (x87_c0(newYaw, -(long double)kPi_53b090))               // 0x00406854..69 (80-bit newYaw < -pi)
        outYaw = (float)(newYaw - (long double)kPi_53b090 * kNegTwo_53b0a8); // 0x0040686b..77
    else
        outYaw = (float)newYaw;
    *(float *)((char *)thisPtr + 0x20c) = outYaw;                    // 0x00406846/879
}
RE_REPLACE_SIG(0x00406660, CGameEntity_InterpolateNetTransform, "src/game/net_sync.cpp", "83ec085657");

// 0x00406890: __thiscall(void), RET 0x4. Drain this entity's received-transform BST
// queue: push fresh samples into the +0x4734 history, copy the newest sample's
// velocity/flags into the entity, then free all processed nodes back to the pool.
// FAST PATH (Argon whole-asm audit OK) - call shapes of the externals above were
// re-checked this session from exe tail bytes, but the body itself was NOT re-read.
int __thiscall CGameEntity_ProcessQueuedTransformUpdates(CGameEntity *thisPtr)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)thisPtr + 0x4700);

    void *clientObj = *(void **)((char *)g_NetSession_574644 + 0x04);      // 0x00406898..a2
    TransformQueueHead *qHead =
        CHashTable_FindTransformQueueByNetId((char *)clientObj + 0x1c, net->netObjectId); // 0x004068a4..ac
    if (qHead == NULL)
        return 0;
    if (qHead->flag14 != 0)                                          // 0x004068bd
        return 0;
    qHead->curNode18 = qHead->head4;                                 // 0x004068c6..cd

    int processed = 0;
    while (qHead->curNode18 != NULL) {                               // 0x004068e2
        TransformQueueNode *node = qHead->curNode18;
        qHead->curNode18 = node->next78;
        qHead->field8 = *(uint32_t *)((char *)*(void **)clientObj + 0x24); // 0x00406903..0f

        if ((node->nextFreeOrFlags4 & 0xFF00) == 0) {                // 0x00406918: byte +0x01
            if (node->left70 != NULL)
                CGameEntity_TraverseTransformBSTInOrder(thisPtr, node->left70);   // 0x00406923..2f
            if (node->sequence4 >= net->lastSeq4780)
                CNetTransformHistory_PushSample(
                    (CNetTransformHistory *)&net->interp4734[0],
                    node->x, node->y, node->z, node->sequence4, node->localTime8); // 0x00406932..58
            if (node->right74 != NULL)
                CGameEntity_TraverseTransformBSTInOrder(thisPtr, node->right74);  // 0x0040695b..67

            TransformQueueNode *last = node;                         // 0x0040696a..7a
            while (last->right74 != NULL)
                last = last->right74;
            if (last->sequence4 < net->lastSeq4780)
                break;                                               // 0x0040697c..87

            net->lastSeq4780 = last->sequence4;                      // 0x0040698d
            *(uint32_t *)((char *)thisPtr + 0x23c) = last->val1a;    // 0x00406999
            *(uint32_t *)((char *)thisPtr + 0x240) = last->val1e;    // 0x004069a5
            *(uint32_t *)((char *)thisPtr + 0x224) = last->val22;    // 0x004069b1
            *(uint32_t *)((char *)thisPtr + 0x228) = last->val26;    // 0x004069bd
            *(uint32_t *)((char *)thisPtr + 0x244) = last->val2a;    // 0x004069c9
            *(uint32_t *)((char *)thisPtr + 0x42c) = last->val32;    // 0x004069d5
            *(uint32_t *)((char *)thisPtr + 0x430) = last->val36;    // 0x004069e1
            *(uint32_t *)((char *)thisPtr + 0x220) = last->val2e;    // 0x004069ed

            uint8_t b = last->val3a;                                 // 0x004069f9..07
            *(uint32_t *)((char *)thisPtr + 0x2e0) =
                (b & 0x1f) | (*(uint32_t *)((char *)thisPtr + 0x2e0) & ~0x1f);
            *(uint32_t *)((char *)thisPtr + 0x10) =
                (*(uint32_t *)((char *)thisPtr + 0x10) & ~0x7u) | (b >> 5);
            CFortress_RefreshActiveStateFlags(thisPtr);              // 0x00406a1b (canonical explore.cpp:1227)
        }
        processed++;
    }

    // 0x00406a22..62: free every queued node (subtrees first) to the pool at
    // clientObj+0x10.
    TransformQueueNode *freeList = qHead->head4;
    while (freeList != NULL) {
        TransformQueueNode *nextFree = freeList->next78;
        if (freeList->left70 != NULL)
            CNetTransformBST_FreeSubtreeToPool(clientObj, freeList->left70);
        if (freeList->right74 != NULL)
            CNetTransformBST_FreeSubtreeToPool(clientObj, freeList->right74);
        CFreeListPool_ReturnNode((CFreeListPool *)((char *)clientObj + 0x10), freeList);
        freeList = nextFree;
    }

    qHead->head4 = NULL;                                             // 0x00406a64..7b
    qHead->flag14 = 0;
    return (processed > 0) ? 1 : 0;
}
RE_REPLACE_SIG(0x00406890, CGameEntity_ProcessQueuedTransformUpdates, "src/game/net_sync.cpp", "83ec085355");

// ---- I64 chunk 4 (P115d_prep: transform-BST helpers + LOD transform broadcast +
// received state packet, 0x00406a90..0x00406ea0) ----
// 0x00406a90 / 0x00406ad0 / 0x00406b80 / 0x00406ea0 are the pack's FAST PATH (Argon
// whole-asm audit OK): the P115d bodies are used as-is, adapted to this file's named
// structs and raw offsets - their bodies were NOT re-read against the asm here. The
// facts this adaptation needed that the reply does not show were read from the exe this
// session: RET n of 0x0040c7a0 (0x4; the CALL site 0x00406e8f PUSHes 1 dword with no
// ADD ESP after), 0x00430e00 (0x8) and 0x00431470 (0x8); and the float const at
// [0x0053b0b0] = -1.0f (Ghidra read_memory: bf 80 00 00) - the FSUB [0x0053b0b0] at
// 0x00406b52 in the FAST-PATH body of 0x00406ad0 therefore INCREMENTS clockOffsetCount
// by 1.0 (asm stack sequence 0x00406b33..72 decoded: n = count+1;
// avg = (localTime-seq - avg)/n + avg, both ticks FILDed as 64-bit signed =
// zero-extended uint32; count stored at +0x30 FIRST (0x00406b6c), then avg (+0x2c)).
// 0x00406c80 is NOT TESTABLE and NOT under the FAST PATH: asm read IN FULL this
// session (decomp/strat_all.asm lines 8230..8390) - it CONFIRMS the Gemini audit fix
// of the P115d body (packet +0x25=+0x224 (0x00406e25->0x00406e35), +0x29=+0x228,
// +0x2d=+0x244, +0x31=+0x220 (0x00406e4d->0x00406e60), +0x35=+0x42c, +0x39=+0x430;
// packet base = ESP+0x1c at 0x00406e6a) which the P115d STEP 2 body still had wrong.

// Observer slot state: +0x573c30 per-slot "active" dwords, +0x573c40 the stride-8
// x/y dword pairs (x at +0x573c40, y at +0x573c44 for slot 0; loop EBX 0x00406d1a/
// 0x00406dc1 walks 0x573c44 -> 0x573c64, reading [EBX-4]/[EBX]). Canonical names
// net_chat.cpp:1046/1047 (different TU - macros repeated with the same names).
// [0x00573c2c] gates the broadcast: MOV EDX,[0x00573c2c]; TEST/JNZ 0x00406e94 at
// 0x00406c9a/0x00406caa (skip when != 0). No repo name for it yet (naming flag).
#ifndef g_TickInFrame
#endif

// callees (see the header note for where the RET n were read THIS session;
// 0x0040c7a0's fastcall ECX=transport/EDX=&peerMask shape was already asm-verified in
// M085, RE_NOTES:17052). CFortress_EvaluateRammingCollisionZone /
// CFortress_ApplyRammingCollisionDamage keep the M115 reply's names (hypothesis until
// their own fortress milestone; RET 0x8 each = thiscall with 2 stack dwords).
#define NetSend_TransformUpdate_08 \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *pTransport, const uint32_t *pPeerMask, const void *pPacket), 0x0040c7a0)
#define CFortress_EvaluateRammingCollisionZone \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pEntity, int mode, int param2), 0x00430e00)
#define CFortress_ApplyRammingCollisionDamage \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pEntity, int mode, int flags), 0x00431470)

// 0x00406a90: __thiscall(TransformQueueNode *pNode), RET 0x4. ECX = clientObj
// ([[facade+0x04]]); post-order (left, right, self) return of a whole BST subtree to
// the node pool at clientObj+0x10. FAST PATH (audit OK).
void __thiscall CNetTransformBST_FreeSubtreeToPool(void *pClientObj, TransformQueueNode *pNode)
{
    if (pNode->left70 != NULL)                                  // 0x00406a98..a0
        CNetTransformBST_FreeSubtreeToPool(pClientObj, pNode->left70);
    if (pNode->right74 != NULL)                                 // 0x00406aa5..af
        CNetTransformBST_FreeSubtreeToPool(pClientObj, pNode->right74);
    if (pNode != NULL) {                                        // 0x00406ab4..bd
        NetFreeListPool *pool = (NetFreeListPool *)((char *)pClientObj + 0x10);
        pNode->nextFreeOrFlags4 = (uint32_t)(uintptr_t)pool->freeHead;
        pool->freeHead = pNode;
    }
}
RE_REPLACE_SIG(0x00406a90, CNetTransformBST_FreeSubtreeToPool, "src/game/net_sync.cpp", "568b742408");

// 0x00406ad0: __thiscall(float x, float y, float yaw/z, uint32_t sequence,
// uint32_t localTime), RET 0x14. Shifts the newest sample into the oldest slot
// (5-dword REP MOVSD +0x14..+0x24 -> +0x00..+0x10, 0x00406aea..f6) when there is
// room or the new sequence is ahead, then updates the running clock-offset average.
// FAST PATH (audit OK); FPU block 0x00406b33..72 decoded against asm THIS session
// (see the header note: count += 1.0 via FSUB of the -1.0f const, stored before avg).
void __thiscall CNetTransformHistory_PushSample(CNetTransformHistory *this_ptr, float x, float y,
                                                float z, uint32_t sequence, uint32_t localTime)
{
    int count = this_ptr->historyCount;
    if (count < 2 || this_ptr->time1 < sequence) {
        memcpy(this_ptr, (char *)this_ptr + 0x14, 5 * sizeof(uint32_t)); // REP MOVSD 0x00406aea..f6
        this_ptr->x1 = x;                                                // 0x00406af8..0x00406b1c
        this_ptr->y1 = y;
        this_ptr->yaw1 = z;
        this_ptr->time1 = sequence;
        this_ptr->localTime1 = localTime;
        this_ptr->historyCount = ++count;
        this_ptr->interpInit = 0;
    }

    if (this_ptr->historyCount <= 1 || this_ptr->localTime0 != this_ptr->localTime1) { // 0x00406b23..31
        const float kNegOne_53b0b0 = *k_f_53b0b0;            // = -1.0f
        float n = this_ptr->clockOffsetCount - kNegOne_53b0b0;                         // FSUB 0x00406b52 = count + 1.0
        this_ptr->clockOffsetCount = n;                                                // FSTP +0x30 at 0x00406b6c
        double diff = (double)localTime - (double)sequence;                            // FILD qwords 0x00406b3f/4b (uint32, high dword 0)
        this_ptr->clockOffsetAvg = (float)(((diff - (double)this_ptr->clockOffsetAvg) / (double)n)
                                           + (double)this_ptr->clockOffsetAvg);        // FSUBP/FDIV/FADD, FSTP +0x2c 0x00406b6f
    }
}
RE_REPLACE_SIG(0x00406ad0, CNetTransformHistory_PushSample, "src/game/net_sync.cpp", "83ec088bc1");

// 0x00406b80: __thiscall(TransformQueueNode *pRoot), RET 0x4. In-order walk of the
// received-transform BST feeding samples into the entity's +0x4734 history (the same
// shift + clock-offset-average block as 0x00406ad0, inlined). FAST PATH (audit OK).
void __thiscall CGameEntity_TraverseTransformBSTInOrder(CGameEntity *this_ptr, TransformQueueNode *pRoot)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)this_ptr + 0x4700);
    CNetTransformHistory *h = (CNetTransformHistory *)&net->interp4734[0];

    TransformQueueNode *cur = pRoot;
    while (cur != NULL) {
        if (cur->left70 != NULL)                                            // 0x00406b91..9b
            CGameEntity_TraverseTransformBSTInOrder(this_ptr, cur->left70);

        uint32_t sequence = cur->sequence4;
        if (sequence >= net->lastSeq4780) {                                 // 0x00406ba0..af
            uint32_t localTime = cur->localTime8;
            int count = h->historyCount;
            float x = cur->x, y = cur->y, z = cur->z;                       // unaligned FLDs +0x0e/0x12/0x16

            if (count < 2 || h->time1 < sequence) {                         // 0x00406bd1..d9
                memcpy(&h->x0, &h->x1, 5 * sizeof(uint32_t));               // REP MOVSD 0x00406bdb..e7
                h->x1 = x;                                                  // 0x00406be9..0x00406c07
                h->y1 = y;
                h->yaw1 = z;
                h->time1 = sequence;
                h->localTime1 = localTime;
                h->historyCount = ++count;
                h->interpInit = 0;
            }

            if (h->historyCount <= 1 || h->localTime0 != h->localTime1) {   // 0x00406c16..24
                const float kNegOne_53b0b0 = *k_f_53b0b0; // = -1.0f
                float n = h->clockOffsetCount - kNegOne_53b0b0;             // FSUB 0x00406c45 = count + 1.0
                h->clockOffsetCount = n;                                    // FSTP +0x30
                double diff = (double)localTime - (double)sequence;
                h->clockOffsetAvg = (float)(((diff - (double)h->clockOffsetAvg) / (double)n)
                                            + (double)h->clockOffsetAvg);   // FSTP +0x2c 0x00406c62
            }
        }

        cur = cur->right74;                                                 // 0x00406c69..6e tail loop
    }
}
RE_REPLACE_SIG(0x00406b80, CGameEntity_TraverseTransformBSTInOrder, "src/game/net_sync.cpp", "83ec18538b");

// 0x00406c80: __thiscall(void), RET 0. Distance-LOD transform broadcast (opcode 0x08):
// curTime = clockAdjust*tickInFrame + gameMs ([0x005bd958]*[0x00574cd0]+[0x005bd938] at
// 0x00406c86..98), rate-timer catch-up, the +0x4714 counter / +0x4724 rateScale pair,
// then per active observer slot a squared-distance LOD tier pick from the un-named
// 0x00541320..0x0054134f table ([tableCol + rateScale*0x10], asm 0x00406d6d/86/9d/ae;
// cfg d0/d1/d2 at pRateConfig+0x08/0x0c/0x10, 0x00406d5c/75/8e) OR-ed through the
// un-named per-tier peer-mask table at 0x005422b8 (0x00406db6). A non-zero rateScale
// gates the far tier (0x00406da5 JZ skips the slot). Build the packet (base ESP+0x1c,
// LEA 0x00406e6a) and send via 0x0040c7a0 (ECX = [[0x00574644]], EDX = &peerMask at
// ESP+0x10 shifted to ESP+0x14 by the PUSH EDX at 0x00406e8a). ASM IN FULL this
// session (lines 8230..8390); naming flags in RE_NOTES session 328.
// SELF-TESTED (136b s358): gate/timer/counter arms and the distance-chain arm
// (thresholds -1, rateScale 0 -> 0x00406da5 continue, peerMask stays 0). With
// the game tables every active slot + rateScale >= 1 gives a NONZERO mask, so
// the ring/base lookups and the 0x0040c7a0 -> 0x00414650 send tail (live
// packet heap + DirectPlay fan-out) are not covered by any self-test.
void __thiscall CGameEntity_BroadcastTransformUpdateByDistanceLOD(CGameEntity *this_ptr)
{
    CGameEntityNetTail *net = (CGameEntityNetTail *)((char *)this_ptr + 0x4700);

    uint32_t curTime = (uint32_t)g_ClockAdjust_5bd958 * (uint32_t)g_TickInFrame + (uint32_t)g_GameMs;

    if (g_NetSendSuppressed_573c2c != 0)       // 0x00406c9a..aa
        return;

    uint32_t nextTime = *(uint32_t *)((char *)this_ptr + 0x4710);
    if (curTime < nextTime)                             // 0x00406cb0..b8
        return;

    uint32_t *cfg = *(uint32_t **)((char *)this_ptr + 0x4718); // rate config: interval +0, rollover +4, d0/d1/d2 floats +8/+c/+10
    uint32_t interval = cfg[0];                         // 0x00406cc4
    if (curTime + interval < nextTime) {                // 0x00406cc6..cb (unsigned, DIV at 0x00406cdb)
        nextTime = ((curTime - nextTime) / interval + 1) * interval + nextTime;
    } else {
        nextTime += interval;                           // 0x00406ccd
    }
    *(uint32_t *)((char *)this_ptr + 0x4710) = nextTime;

    uint32_t rateScale = net->zero4724;                 // [this+0x4724] 0x00406cef
    uint32_t counter = *(uint32_t *)((char *)this_ptr + 0x4714); // 0x00406ce9
    counter--;                                          // DEC/JNZ 0x00406cf5..fc
    if (counter == 0) {
        rateScale = 1;                                  // 0x00406d04
        counter = cfg[1];                               // cfg+0x04, 0x00406d09
    }
    *(uint32_t *)((char *)this_ptr + 0x4714) = counter;

    uint32_t peerMask = 0;                              // XOR EDX,EDX 0x00406d12
    for (int slot = 0; slot < 4; ++slot) {              // ESI += 4, EBX += 8, CMP 0x00406dc7
        if (((const uint32_t *)&g_RemotePlayerActive_573c30)[slot] == 0)     // 0x00406d1f..27 (array view, D11)
            continue;
        long double dx = (long double)*(const float *)((const char *)this_ptr + 0x1fc)
                       - ((const float *)&g_RemotePlayerPos_573c40)[slot * 2 + 0];   // 0x00406d33..39
        long double dy = (long double)*(const float *)((const char *)this_ptr + 0x200)
                       - ((const float *)&g_RemotePlayerPos_573c40)[slot * 2 + 1];   // 0x00406d2d..3e
        volatile float dxF32 = (float)dx;               // 0x00406d48 FST [ESP+0x14]
        long double distSq = dx * (long double)dxF32 + dy * dy; // 0x00406d4c..58

        int rateTier;
        if (x87_c0(distSq, ((const float *)cfg)[2])) {  // FCOM cfg+0x08 0x00406d5c
            // D11: 16-byte ring-tier tables, read as int32[idx] from the table base;
            // globals.h names are the contents lvalue, so the base is &name (0x0054132c..
            // 0x00541320, g_Ring0/1/2/BaseTable; 00406d6d/86/9d/ae, g_PlayerBitMaskTable 00406db4)
            rateTier = ((const int32_t *)(uintptr_t)&g_Ring0Table_54132c)[(uintptr_t)rateScale * 4];
        } else if (x87_c0(distSq, ((const float *)cfg)[3])) { // cfg+0x0c 0x00406d75
            rateTier = ((const int32_t *)(uintptr_t)&g_Ring1Table_541328)[(uintptr_t)rateScale * 4];
        } else if (x87_c0(distSq, ((const float *)cfg)[4])) { // cfg+0x10 0x00406d8e
            rateTier = ((const int32_t *)(uintptr_t)&g_Ring2Table_541324)[(uintptr_t)rateScale * 4];
        } else {
            if (rateScale == 0)                         // 0x00406da5..a7
                continue;
            rateTier = ((const int32_t *)(uintptr_t)&g_RingBaseTable_541320)[(uintptr_t)rateScale * 4];
        }
        peerMask |= ((const uint32_t *)(uintptr_t)&g_PlayerBitMaskTable_5422b8)[(uintptr_t)rateTier + (uintptr_t)slot * 4];
    }

    if (peerMask == 0)                                  // 0x00406dd3..d5
        return;

    uint8_t packet[0x3e];                               // ESP+0x1c .. ESP+0x59 inclusive (0x00406e6a)
    *(uint32_t *)(packet + 0x00) = curTime;             // 0x00406de5
    packet[0x0c] = 0;                                   // 0x00406e70/7e
    packet[0x0d] = 0;
    // F2/A906a row 3: 0x00406e83 MOV byte ptr [ESP + 0x2c],0x2d (packet base ESP+0x1c
    // -> packet[0x10]). The old code never wrote it: NetSend_TransformUpdate_08
    // (0x0040c7a0) reads pPacket[0x10] for the payload length (0x0040c7aa MOV AL,
    // [EBP+0x10]; 0x0040c7b6 ADD ESI,0x11) so it sent stack garbage as the size.
    packet[0x10] = 0x2d;
    *(uint32_t *)(packet + 0x08) = net->netObjectId;    // 0x00406ddf/ef
    *(float  *)(packet + 0x11) = *(float  *)((char *)this_ptr + 0x1fc); // unaligned stores 0x00406de9..0x00406e03
    *(float  *)(packet + 0x15) = *(float  *)((char *)this_ptr + 0x200);
    *(float  *)(packet + 0x19) = *(float  *)((char *)this_ptr + 0x20c);
    *(uint32_t *)(packet + 0x1d) = *(uint32_t *)((char *)this_ptr + 0x23c); // 0x00406e07..17
    *(uint32_t *)(packet + 0x21) = *(uint32_t *)((char *)this_ptr + 0x240);
    *(uint32_t *)(packet + 0x25) = *(uint32_t *)((char *)this_ptr + 0x224); // audit fix = asm 0x00406e25->0x00406e35
    *(uint32_t *)(packet + 0x29) = *(uint32_t *)((char *)this_ptr + 0x228); // 0x00406e2f->0x00406e3f
    *(uint32_t *)(packet + 0x2d) = *(uint32_t *)((char *)this_ptr + 0x244); // 0x00406e1b->0x00406e2b
    *(uint32_t *)(packet + 0x31) = *(uint32_t *)((char *)this_ptr + 0x220); // 0x00406e4d->0x00406e60
    *(uint32_t *)(packet + 0x35) = *(uint32_t *)((char *)this_ptr + 0x42c); // 0x00406e39->0x00406e49
    *(uint32_t *)(packet + 0x39) = *(uint32_t *)((char *)this_ptr + 0x430); // 0x00406e43->0x00406e53
    // F2/A906a row 4: 0x00406e57 MOV AL,byte ptr [ECX + 0x14]; 0x00406e64 SHL AL,0x5 -
    // the old dword +0x10 >>16 took byte +0x12, the wrong field byte.
    packet[0x3d] = (uint8_t)(((uint8_t)(*(const uint8_t *)((char *)this_ptr + 0x14)) << 5)
                             | ((*(const uint8_t *)((char *)this_ptr + 0x2e0)) & 0x1f));      // 0x00406e5a..6e/75

    NetSend_TransformUpdate_08(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, &peerMask, packet); // 0x00406e79..8f; void, RET 0 (0x00406e98 c3)
}
RE_REPLACE_SIG(0x00406c80, CGameEntity_BroadcastTransformUpdateByDistanceLOD, "src/game/net_sync.cpp", "81ec800000");

// 0x00406ea0: __thiscall(const uint8_t *pPacket), RET 0x4. Apply a received
// ramming-zone state packet: hash-lookup on packet+4 (the found node is UNUSED by the
// original, 0x00406ea9..0x00406edf), store the 4 zone dwords packet+9..+21,
// EvaluateRammingCollisionZone(this, 2, 1) at 0x00406f0d, zone damage + the two
// clamp-to-1 writes (0x00406f12..35), ApplyRammingCollisionDamage(this, 2, packet[8])
// at 0x00406f43, then unk148/unk150 := 0x96 and return 1. FAST PATH (audit OK - the
// hash loop and the missing pTransport/facade null guards are exactly as P115d wrote
// them; not re-read here).
int __thiscall CGameEntity_ApplyReceivedStatePacket(CGameEntity *this_ptr, const uint8_t *pPacket)
{
    uint32_t entityId = *(const uint32_t *)(pPacket + 4);       // 0x00406ea9..af
    if (entityId != 0) {
        CHashTable *tbl = (CHashTable *)((char *)g_NetSession_574644 + 0x44); // facade +0x44/48/4c (same layout as Init/Term above)
        uint32_t bucket = (tbl->mask != 0) ? (entityId & tbl->mask) : (entityId % tbl->nBuckets);
        SHashNode *node = tbl->ppBuckets[bucket];               // 0x00406ed3
        while (node != NULL && node->key != entityId)           // 0x00406ed6..df chain walk
            node = node->pNext;
        (void)node;                                             // result unused in the original
    }

    *(uint32_t *)((char *)this_ptr + 0x4640) = *(const uint32_t *)(pPacket + 9);  // 0x00406edf..0x00406f02
    *(uint32_t *)((char *)this_ptr + 0x4644) = *(const uint32_t *)(pPacket + 13);
    *(uint32_t *)((char *)this_ptr + 0x4648) = *(const uint32_t *)(pPacket + 17);
    *(uint32_t *)((char *)this_ptr + 0x464c) = *(const uint32_t *)(pPacket + 21);

    CFortress_EvaluateRammingCollisionZone(this_ptr, 2, 1);     // 0x00406f08..0d

    *(uint32_t *)((char *)this_ptr + 0x4670) = *(const uint32_t *)(pPacket + 25); // 0x00406f12..
    if (*(uint32_t *)((char *)this_ptr + 0x4658) == 0)
        *(uint32_t *)((char *)this_ptr + 0x4658) = 1;
    if (*(uint32_t *)((char *)this_ptr + 0x4670) == 0)
        *(uint32_t *)((char *)this_ptr + 0x4670) = 1;

    CFortress_ApplyRammingCollisionDamage(this_ptr, 2, pPacket[8]);              // 0x00406f3b..43

    *(uint32_t *)((char *)this_ptr + 0x148) = 0x96;             // 0x00406f48..5a
    *(uint32_t *)((char *)this_ptr + 0x150) = 0x96;
    return 1;
}
RE_REPLACE_SIG(0x00406ea0, CGameEntity_ApplyReceivedStatePacket, "src/game/net_sync.cpp", "5356578b7c");

// ---- I64 chunk 5 (P115e_prep: sub-object send trio + subId alloc + keep-alive timer,
// 0x00406f70..0x00407410; LAST M115 chunk, completes I64) ----
// 0x00407040/0x00407080/0x004070c0/0x004070f0/0x004072d0/0x00407320/0x00407410 are the
// pack's FAST PATH (Argon whole-asm audit OK): the P115e bodies are used as-is, adapted
// to this file's named structs (mpsetup.h CNetSession, containers.h CHashTable) and raw
// entity offsets - their bodies were NOT re-read against the asm here (only the RET/sig
// first bytes visible in the Grep dump lines 8529/8544/8559/8569/8663/8685/8773).
// 0x00406f70 is NOT TESTABLE and NOT under the FAST PATH: asm read IN FULL this session
// (decomp/strat_all.asm lines 8462..8543). It CONFIRMS the Gemini audit fix of the
// Section-A body: thiscall ECX/EDX + 4 stack args (RET 0x10 at 0x0040703b); the boolean
// guard reads the 4th stack arg (param5, "targetEntity") at 0x00406fa0 (pre-PUSH
// [ESP+0x130]), while the entity whose +0x218 dword and +0x10c byte are read is the 3rd
// stack arg (param4, "arg3") re-read at 0x00406fac after PUSH ESI; +0x10c is read
// UNCONDITIONALLY (0x00406fcc, no JZ on the path). Packet base = ESP+0 after SUB
// ESP,0x11c (netObjectId dword at [ESP1+0], LEA EDX,[ESP+0xc] at 0x00407027 after 3
// PUSHes): +0x00 netObjectId, +0x04/+0x08 the two pPeerMask dwords (0x00406f81..91),
// +0x0c/+0x10 stack args param2/param3 (0x00406f8a..a8), +0x14 = param4's +0x218 or 0
// (0x00406fb8/c0/c8), +0x18 = param4's byte +0x10c (0x00406fd6), +0x19 count byte = 0
// (0x00406fda), entries at +0x1a + count*4 (MOV [ESP+EBX*4+0x26] at 0x0040700e), count
// INC is 8-bit (0x00407012..18, wraps at 256; writes beyond the 0x11c buffer are
// unbounded in the ORIGINAL - no cap, faithful here). Loop 0x00406fc2..1f:
// ESI=[ECX+0x3d8c] count, skip whole loop when <= 0 (JLE 0x00407021), sub object ptr
// [ECX+0x3d90]+i*4 (a redundant inner i<count guard at 0x00406fe5 always falls through,
// so no NULL guard in C), active flag dword [sub+0x5e4], id dword [sub+0x628]. Send:
// ECX = [[0x00574644]] (transport), EDX = &packet, CALL 0x00409070 at 0x0040702d
// (fastcall ECX/EDX, no stack args - the V090 precedent at line 163).

// The 0x34-byte net keep-alive timer object (ECX of 0x004072d0/0x00407320/0x00407410)
// is CNetKeepAliveTimer in mpsetup.h (one definition, work log 11.57). Old names here:
// lastPacketTime = lastHostTime, unk24..unk30 = lastHeard[0..3].

// callees (names/addresses from the M115 reply; 0x00409070's CALL site CONFIRMED in the
// 0x00406f70 asm this session; the others are FAST-PATH reply hypotheses until their own
// milestone; fastcall = ECX/EDX per the V090 precedent, thiscall RET n from the reply)
#define NetSend_ActiveSubObjects_10 \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *pTransport, const void *pPacket), 0x00409070) // CALL site 0x0040702d asm THIS session
#define NetSend_EnergyTransfer_11 \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *pTransport, const void *pPacket), 0x00409270)
#define NetSend_VelocityImpulse_12 \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *pTransport, const void *pPacket), 0x004093a0)
#define NetSend_HostKeepAliveBroadcast_01 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pSession), 0x0040c0a0)
#define NetSend_ClientKeepAlivePing_01 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pSession), 0x0040c060)

// 0x00406f70: __fastcall(CGameEntity *this, const uint32_t *pPeerMask, uint32_t arg1,
// uint32_t arg2, CGameEntity *pSub, uint32_t subValid), RET 0x10. NOT TESTABLE (live
// session + 0x00409070 send). ASM IN FULL this session - see the section header for the
// packet offsets and the param4/param5 split.
void __attribute__((fastcall)) CGameEntity_SendActiveSubObjectsList_10(
        CGameEntity *this_ptr, const uint32_t *pPeerMask, uint32_t arg1, uint32_t arg2,
        CGameEntity *pSub, uint32_t subValid)
{
    uint8_t packet[0x11c];                               // ESP+0 base (0x00406f70)
    *(uint32_t *)(packet + 0x00) = *(uint32_t *)((char *)this_ptr + 0x470c); // 0x00406f76
    *(uint32_t *)(packet + 0x04) = pPeerMask[0];         // 0x00406f81..86
    *(uint32_t *)(packet + 0x08) = pPeerMask[1];         // 0x00406f83..91
    *(uint32_t *)(packet + 0x0c) = arg1;                 // 0x00406f8a..9c
    *(uint32_t *)(packet + 0x10) = arg2;                 // 0x00406f95..a8

    // 0x00406fa0..c8: subValid (param5) only guards the read of pSub (param4) +0x218
    *(uint32_t *)(packet + 0x14) = (subValid != 0)
        ? *(uint32_t *)((char *)pSub + 0x218) : 0u;
    // 0x00406fcc/d6: byte +0x10c of pSub read UNCONDITIONALLY
    packet[0x18] = *(uint8_t *)((char *)pSub + 0x10c);
    packet[0x19] = 0;                                    // 0x00406fda count byte

    int32_t count = *(int32_t *)((char *)this_ptr + 0x3d8c); // ESI 0x00406fc2
    CGameEntity **subs = *(CGameEntity ***)((char *)this_ptr + 0x3d90);
    for (int32_t i = 0; i < count; ++i) {                // JLE 0x00406fdf, JL 0x0040701f
        CGameEntity *sub = subs[i];                      // no NULL guard (0x00406ff4 AVs)
        if (*(uint32_t *)((char *)sub + 0x5e4) != 0) {   // 0x00406ff4..fc
            uint8_t idx = packet[0x19];                  // AND 0xff 0x00407008
            *(uint32_t *)(packet + 0x1a + (uint32_t)idx * 4) =
                *(uint32_t *)((char *)sub + 0x628);      // 0x00407002..0e
            packet[0x19] = (uint8_t)(idx + 1);           // INC AL 8-bit 0x00407012..18
        }
    }

    NetSend_ActiveSubObjects_10(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, packet); // 0x00407021..2d
}
RE_REPLACE_SIG(0x00406f70, CGameEntity_SendActiveSubObjectsList_10, "src/game/net_sync.cpp", "81ec1c0100");

// 0x00407040: __fastcall(CGameEntity *this, CGameEntity *pSub, uint32_t amount), RET 0x4.
// Opcode-0x11 energy transfer: packet = {this+0x470c, amount, pSub+0x218}. SELF-TESTED
// (136b s358: 0x00409270 mask pinned to 0 via the 0x005422c0 peer slot).
// FAST PATH (audit OK).
void __attribute__((fastcall)) CGameEntity_SendEnergyTransfer_11(
        CGameEntity *this_ptr, CGameEntity *pSub, uint32_t amount)
{
    uint32_t packet[3];                                  // SUB ESP,0xc 0x00407040
    packet[0] = *(uint32_t *)((char *)this_ptr + 0x470c);
    packet[1] = amount;
    packet[2] = *(uint32_t *)((char *)pSub + 0x218);
    NetSend_EnergyTransfer_11(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, packet);
}
RE_REPLACE_SIG(0x00407040, CGameEntity_SendEnergyTransfer_11, "src/game/net_sync.cpp", "83ec0c8b81");

// 0x00407080: __thiscall(uint32_t param1, uint32_t param2), RET 0x8. Opcode-0x12 velocity
// impulse: packet = {this+0x470c, param1, param2} (projectile.cpp passes the pair as
// float vx/vz per its own RE_FUNC at projectile.h:2015). SELF-TESTED (136b s358:
// 0x004093a0 mask pinned to 0 via the 0x005422c0 peer slot). FAST PATH (audit OK).
void __thiscall CGameEntity_SendVelocityImpulse_12(CGameEntity *this_ptr, uint32_t param1, uint32_t param2)
{
    uint32_t packet[3];                                  // SUB ESP,0xc 0x00407080
    packet[0] = *(uint32_t *)((char *)this_ptr + 0x470c);
    packet[1] = param1;
    packet[2] = param2;
    NetSend_VelocityImpulse_12(((CNetSessionGlobal *)g_NetSession_574644)->pTransport, packet);
}
RE_REPLACE_SIG(0x00407080, CGameEntity_SendVelocityImpulse_12, "src/game/net_sync.cpp", "83ec0c8b81");

// 0x004070c0: __thiscall(uint32_t *pOutNetId), RET 0x4. *pOut = this+0x472c; ++.
// SELF-TESTED (st_net_sync.cpp). FAST PATH (audit OK); projectile.h:152's AllocSubIdFn
// RE_FUNC call sites keep the same convention and now reach this rebuild via the hook.
int __thiscall CGameEntity_AllocateSubObjectNetId(CGameEntity *this_ptr, uint32_t *pOutNetId)
{
    uint32_t *p = (uint32_t *)((char *)this_ptr + 0x472c);
    *pOutNetId = *p;
    (*p)++;
    return 1;
}
RE_REPLACE_SIG(0x004070c0, CGameEntity_AllocateSubObjectNetId, "src/game/net_sync.cpp", "8b5424048b");

// 0x004070f0: __thiscall(uint32_t netObjectId), RET 0x4. Hash lookup of the per-entity
// transform queue head in the client object's header at +0x1c ({nBuckets +0, ppBuckets
// +4, mask +8} - containers.h CHashTable), chain walk at head+0x1c. SELF-TESTED.
// FAST PATH (audit OK; the RET 4 and header shape were already chunk-2 facts).
TransformQueueHead *__thiscall CHashTable_FindTransformQueueByNetId(void *this_ptr, uint32_t netObjectId)
{
    CHashTable *tbl = (CHashTable *)this_ptr;
    uint32_t bucket = (tbl->mask != 0) ? (netObjectId & tbl->mask)
                                       : (netObjectId % tbl->nBuckets);
    TransformQueueHead *cur = (TransformQueueHead *)tbl->ppBuckets[bucket];
    while (cur != NULL && cur->netObjectId != netObjectId)
        cur = cur->next1c;
    return cur;
}
RE_REPLACE_SIG(0x004070f0, CHashTable_FindTransformQueueByNetId, "src/game/net_sync.cpp", "8b4108568b");

// 0x004072d0: __thiscall(uint32_t param_1), RET 0x4. Defaults: 60/60 counters, 60000 ms
// timeouts, 1000 ms ping intervals, rest zeroed. SELF-TESTED. FAST PATH (audit OK).
void __thiscall CNetKeepAliveTimer_Init(CNetKeepAliveTimer *this_ptr, uint32_t param_1)
{
    this_ptr->param0 = param_1;
    this_ptr->counter4 = 60;
    this_ptr->counter8 = 60;
    this_ptr->timeoutHost = 60000;
    this_ptr->timeoutClient = 60000;
    this_ptr->pingIntervalHost = 1000;
    this_ptr->pingIntervalClient = 1000;
    this_ptr->nextPingTime = 0;
    this_ptr->lastHostTime = 0;
    this_ptr->lastHeard[0] = 0;
    this_ptr->lastHeard[1] = 0;
    this_ptr->lastHeard[2] = 0;
    this_ptr->lastHeard[3] = 0;
}
RE_REPLACE_SIG(0x004072d0, CNetKeepAliveTimer_Init, "src/game/net_sync.cpp", "8bc1ba60ea");

// 0x00407320: __thiscall(CNetSession *pSession), RET 0x4. timeGetTime (imp_timeGetTime
// IAT 0x006007b0, this file's canonical name) gate on +0x1c; resolve nLocalPlayerSlot
// from dpidLocalPlayer under the session CRITICAL_SECTION (mpsetup.h CNetSession layout:
// pPlayers +0x0c stride 0x20, nMaxPlayers +0x14, dpid +0x2c, slot +0x30, cs +0x34),
// mask the slot out of the three peer masks, then broadcast (slot 0) or ping (else).
// SELF-TESTED (136b s358): timeGetTime pinned on both IAT slots, a real CRITICAL_SECTION
// in the st.buf session, the two keep-alive masks zeroed (0x0040c0a1 reads g_5745bc,
// 0x0040c061 reads [0x005422c4]) -> 0x00414650 returns at 0x0041465a before any
// DirectPlay work. FAST PATH
// (audit OK - the P115e STEP 2 body, adapted to the named CNetSession fields and the
// existing g_pfnTimeGetTime IAT macro (imp_timeGetTime) / peer-mask globals of this file).
int __thiscall CNetKeepAliveTimer_Update(CNetKeepAliveTimer *this_ptr, CNetSession *session)
{
    uint32_t now = imp_timeGetTime();
    if (now < this_ptr->nextPingTime)                    // 0x0040732b..36
        return 1;

    int32_t localSlot = session->nLocalPlayerSlot;
    if (localSlot < 0) {
        if (session->dpidLocalPlayer != 0) {             // 0x00407347
            EnterCriticalSection(&session->csLock);      // session+0x34
            int32_t slot = -1;
            for (int32_t i = 0; i < session->nMaxPlayers; ++i) {
                if (session->pPlayers[i].dpid == session->dpidLocalPlayer) {
                    slot = i;
                    break;
                }
            }
            LeaveCriticalSection(&session->csLock);
            session->nLocalPlayerSlot = slot;
            if (slot >= 0) {                             // 0x00407386 (same trio as 0x00406540)
                const uint32_t keep = g_PeerSlotClearMask_5423b8[slot]; // [0x005423b8+slot*4]
                g_5745b4 &= keep;
                g_5745b8 &= keep;
                g_5745bc &= keep;
            }
        }
        localSlot = session->nLocalPlayerSlot;
    }

    if (localSlot == 0) {                                // 0x004073bc
        NetSend_HostKeepAliveBroadcast_01(session);
        this_ptr->nextPingTime = imp_timeGetTime() + this_ptr->pingIntervalHost;
    } else {
        NetSend_ClientKeepAlivePing_01(session);
        this_ptr->nextPingTime = imp_timeGetTime() + this_ptr->pingIntervalClient;
    }
    return 1;
}
RE_REPLACE_SIG(0x00407320, CNetKeepAliveTimer_Update, "src/game/net_sync.cpp", "558be9ff15");

// 0x00407410: __thiscall(void), RET 0. Host alive = lastHostTime + timeoutHost is not
// older than timeGetTime() (unsigned comparison; the 0x005423b8 trio of Update is
// unrelated). SELF-TESTED (st_net_sync.cpp, values pinned far from the clock boundary).
// FAST PATH (audit OK).
int __thiscall CNetKeepAliveTimer_IsHostAlive(CNetKeepAliveTimer *this_ptr)
{
    uint32_t now = imp_timeGetTime();
    return (this_ptr->lastHostTime + this_ptr->timeoutHost >= now) ? 1 : 0;
}
RE_REPLACE_SIG(0x00407410, CNetKeepAliveTimer_IsHostAlive, "src/game/net_sync.cpp", "568bf1ff15");

// ============================================================================
// I66 chunk 1/4 (M118 containers / net sync, parts a-c; P118a/P118b/P118c_prep,
// FAST PATH - Argon audited all 8 whole bodies against the asm in A118a/b/c and
// found nothing). 0x0040c9a0 CFreeListPool_Alloc_0x7C_Raw, 0x0040cea0 NetSendOp40
// and 0x0040cee0 NetSendOp41 (last two names already canonical as RE_FUNC macros
// in entities.cpp:557/558), 0x0040d270 Net_SendFullPlayerTable_07,
// 0x0040d320 Net_SendPlayerNameChange_06, 0x0040d3a0 Net_SendPlayerSlotFlags_05,
// 0x0040d620 NetSend_BroadcastOpcode_0C, 0x0040d670 NetSend_ResetOpcode_0C.
// All 8 are NOT self-testable: they allocate on the CRT heap and/or call the live
// CNetTransport 0x00414650 (st_net_opcodes.cpp precedent). Beyond the Argon audit,
// 0x0040c9a0 and 0x0040cee0 were additionally read IN FULL against
// decomp/strat_all.asm this session (all three exits of the first one pinned at
// 0x0040cb02 / 0x0040caf8 / 0x0040cad6), and the [0x005422c4] accesses of the
// other four were pinned by asm grep (0040cef6 MOV ECX,[EDX+0x5422c4],
// 0040d326/0040d3a6 MOV EAX,[0x005422c4] - dword +4 of the mask-slot table
// g_pPeerMaskSlots_5422c0, net_sync.cpp:170-174). 5-byte RE_REPLACE_SIGs per the
// check_hooks rule (prep had 6/7-byte sigs for 0x0040d270/d320/d3a0).
// ============================================================================

// One entry of the 0x7C-stride pool's block array (CFreeListPool_Alloc_0x7C_Raw
// stores exactly this 0x0C record at 0x0040ca72..ca86 from its stack frame).
struct SSlabRecord {
    void            *pMemory;   // +0x00 raw block (count nodes of 0x7c bytes)
    CFreeListPool   *pPool;     // +0x04 owning pool
    int32_t          count;     // +0x08 nodes carved from the block
};
static_assert(sizeof(SSlabRecord) == 0x0C, "SSlabRecord size");

// 0x0040c9a0: __thiscall(CFreeListPool *this_ptr) -> void *, bare RET. The pool's
// node stride is 0x7c. FAST PATH (read IN FULL vs asm this session).
void *__thiscall CFreeListPool_Alloc_0x7C_Raw(CFreeListPool *this_ptr)
{
    // 0x0040c9ad..b0 + 0x0040cb02..0f: non-empty free list -> pop head
    if (this_ptr->pFreeHead != NULL) {
        void *node = this_ptr->pFreeHead;
        this_ptr->pFreeHead = *(void **)node;
        return node;
    }

    // 0x0040c9b6..bf: MOV EAX,[ESI+0x4]; TEST; JZ -> XOR EAX,EAX RET at 0x0040caf8
    int32_t count = this_ptr->nBlockCount;
    if (count == 0) {
        return NULL;
    }

    // 0x0040c9c5..de: malloc((count * 32 - count) * 4 = count * 0x7c); NULL -> NULL
    void *slabMem = CRT_malloc((size_t)(count * 0x7c));
    if (slabMem == NULL) {
        return NULL;
    }

    // 0x0040c9e4..e9: NULL block array -> NULL
    CDynArray *arr = this_ptr->pBlockArray;
    if (arr == NULL) {
        return NULL;
    }

    // 0x0040c9ef..f7: insert at nCount; grow only when nCount == nCapacity
    int32_t insertIdx = arr->nCount;
    if (insertIdx == arr->nCapacity) {
        // 0x0040c9f9..0040ca19: realloc(pData, (nCapacity + nGrowBy) * nElemSize);
        // NULL -> NULL (0x0040ca17..19 JZ 0x0040caf8, pData NOT yet stored)
        int32_t elemSize = arr->nElemSize;
        int32_t newBytes = (arr->nGrowBy + arr->nCapacity) * elemSize;
        int32_t oldBytes = elemSize * arr->nCapacity;
        void *newData = CRT_realloc(arr->pData, (size_t)newBytes);
        if (newData == NULL) {
            return NULL;
        }
        arr->pData = newData;                            // 0x0040ca2c MOV [EBX],EDX
        arr->nCapacity = arr->nCapacity + arr->nGrowBy;  // 0x0040ca2e
        if (arr->bZeroInit != 0) {
            // 0x0040ca33..47: zero newBytes-oldBytes bytes (REP STOSD, then STOSB)
            uint32_t diff = (uint32_t)(newBytes - oldBytes);
            uint32_t *dst32 = (uint32_t *)((uint8_t *)newData + oldBytes);
            uint32_t dwords = diff >> 2;
            while (dwords--) {
                *dst32++ = 0;
            }
            uint32_t rem = diff & 3;
            uint8_t *dst8 = (uint8_t *)dst32;
            while (rem--) {
                *dst8++ = 0;
            }
        }
    }

    // 0x0040ca49..6c: destPtr = pData + insertIdx * nElemSize; move [nCount -
    // insertIdx] elements up (always 0 here: insertIdx was taken from nCount and
    // nCount is not touched by the grow; kept exactly as the original has it)
    int32_t elemSize = arr->nElemSize;
    uint8_t *destPtr = (uint8_t *)arr->pData + insertIdx * elemSize;
    int32_t moveCount = arr->nCount - insertIdx;
    if (moveCount > 0) {
        CRT_memmove(destPtr + elemSize, destPtr, (size_t)(moveCount * elemSize));
    }

    // 0x0040ca6f..90: REP MOVSD/MOVSB copy nElemSize bytes of the stack record
    // {slabMem,[ESP+0x14]=this_ptr,[ESP+0x18]=count} into destPtr, then INC nCount
    SSlabRecord rec;
    rec.pMemory = slabMem;
    rec.pPool = this_ptr;
    rec.count = count;
    uint32_t copySize = (uint32_t)arr->nElemSize;
    uint32_t *d32 = (uint32_t *)destPtr;
    const uint32_t *s32 = (const uint32_t *)&rec;
    uint32_t dwords = copySize >> 2;
    while (dwords--) {
        *d32++ = *s32++;
    }
    uint32_t rem = copySize & 3;
    uint8_t *d8 = (uint8_t *)d32;
    const uint8_t *s8 = (const uint8_t *)s32;
    while (rem--) {
        *d8++ = *s8++;
    }
    arr->nCount = arr->nCount + 1;

    // 0x0040ca93..97: idx = 0; TEST count; JLE 0x0040cad6. Only count < 0 reaches
    // that block (count == 0 returned NULL at 0x0040c9bf): the original then uses
    // the value "count" itself as the address of a one-node chain. Unreachable with
    // a sane pool; translated literally so behaviour cannot diverge.
    if (count < 0) {
        void *bogus = (void *)(uintptr_t)count;
        *(void **)bogus = this_ptr->pFreeHead;    // 0x0040cae6 MOV [EBX],ECX
        this_ptr->pFreeHead = bogus;              // 0x0040cae8 MOV [EAX],EDI
        void *res = this_ptr->pFreeHead;          // 0x0040caea..ee: chain round-trip
        this_ptr->pFreeHead = *(void **)res;      // leaves the old head restored
        return res;
    }

    // 0x0040ca99..b8: carve the block into a 0x7c-stride singly-linked chain.
    // EDI/EBX start as the value `count` (0x0040ca99/9d) and are replaced at
    // idx == 0 / idx == count-1; with count > 0 both always get replaced.
    void *firstNode = (void *)(uintptr_t)count;
    void *lastNode = (void *)(uintptr_t)count;
    int32_t idx = 0;
    int32_t lastIdx = count - 1;
    uint8_t *cur = (uint8_t *)slabMem;
    do {
        if (idx == 0) {
            firstNode = cur;                      // 0x0040caa4..aa
        }
        if (idx == lastIdx) {
            lastNode = cur;                       // 0x0040caaa..ae
        }
        uint8_t *next = cur + 0x7c;
        idx++;
        *(void **)cur = next;                     // 0x0040cab0..b4 LEA/MOV [EAX]
        cur = next;
    } while (idx < count);                        // 0x0040cab6..ba

    // 0x0040cabc..d5: splice the chain in front of the (empty) free list, then pop
    // and return its head.
    *(void **)lastNode = this_ptr->pFreeHead;
    this_ptr->pFreeHead = firstNode;
    void *res = this_ptr->pFreeHead;
    this_ptr->pFreeHead = *(void **)res;
    return res;
}
RE_REPLACE_SIG(0x0040c9a0, CFreeListPool_Alloc_0x7C_Raw, "src/game/net_sync.cpp", "83ec0c5355");

// 0x0040cea0: __attribute__((fastcall))(void *pTransport /*ECX*/, const void
// *pPayload /*EDX: the 21-byte (0x15) record at the call sites, entities.cpp:557/
// 578), bare RET. Broadcasts wire opcode map[0x40] to g_5745b8 with
// reliable=1, extra=0. FAST PATH.
void __attribute__((fastcall)) NetSendOp40(void *pTransport, const void *pPayload)
{
    // 0x0040cea1..b0: PUSH ECX (frame slot for ECX), lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    // 0x0040ceb5..dd: peerMask = [0x005745b8], wire byte = [0x00573d3c + 0x40],
    // size 0x15, CALL 0x00414650
    uint32_t peerMask = g_5745b8;
    CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x40],
                                       pPayload, 0x15, 1, 0);
}
RE_REPLACE_SIG(0x0040cea0, NetSendOp40, "src/game/net_sync.cpp", "51a1383d57");

// 0x0040cee0: __attribute__((fastcall))(void *pTransport /*ECX = the transport,
// also the ECX of 0x00414650 at 0x0040cf4d*/, const uint32_t *pNetId /*EDX =
// &netId*/, const void *pEntity /*[ESP+0x08]*/, const uint32_t *pVec3
// /*[ESP+0x0C]*/), RET 8 (0x0040cf58). Sends the 20-byte {netId, pos[3],
// entity+0x1bc} record to the ONE peer owning the netId. FAST PATH; body read
// IN FULL vs asm this session.
int __attribute__((fastcall)) NetSendOp41(void *pTransport, const uint32_t *pNetId,
                                           const void *pEntity, const uint32_t *pVec3)
{
    // 0x0040cee3..f6: peerIdx = netId >> [transport+0x50] (SHR EDX,CL; the per-peer
    // shift dword at transport +0x50, see the CNetSessionGlobal note at :105-108);
    // SHL EDX,4 then MOV ECX,[EDX+0x5422c4] = dword +4 of mask slot peerIdx of the
    // 0x5422c0 table (g_pPeerMaskSlots_5422c0, net_sync.cpp:170).
    uint32_t targetId = *pNetId;
    uint32_t shift = *(const uint32_t *)((uint8_t *)pTransport + 0x50);
    uint32_t peerIdx = targetId >> (uint8_t)shift;
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[(peerIdx << 2) + 1];

    // 0x0040ceec/0cf06/11/25/29: the 5-dword payload built on the original stack
    // (LEA EDX,[ESP+0x10] at 0x0040cf3d -> {netId, pos, entity+0x1bc}); the entity
    // dword is read at [EAX+0x1bc] (0x0040cf15).
    uint32_t payload[5];
    payload[0] = targetId;
    payload[1] = pVec3[0];
    payload[2] = pVec3[1];
    payload[3] = pVec3[2];
    payload[4] = *(const uint32_t *)((const uint8_t *)pEntity + 0x1bc);

    // 0x0040cf1b..2f: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040cf34..4f: wire byte [tbl+0x41], size 0x14, reliable=1, extra=0,
    // ECX = pTransport (MOV ECX,ESI 0x0040cf4d). A957o: the epilogue 0x0040cf54..58
    // (POP ESI; ADD ESP,0x18; RET 0x8) preserves the EAX from CALL 0x00414650, so the
    // function RETURNS the transport status.
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x41],
                                              payload, 0x14, 1, 0);
}
RE_REPLACE_SIG(0x0040cee0, NetSendOp41, "src/game/net_sync.cpp", "83ec188b02");

// The player-table sync object these three sends use as ECX; only these sequence
// dwords are addressed (full table +0x10, name change +0x34, slot flags +0x38,
// per P118b/Argon audit). Local view - the owning object's layout belongs to the
// rest of I66.
struct CNetPlayerSyncSeq {
    uint8_t  unk_00[0x10];
    uint32_t fullTableSeq;   // +0x10
    uint8_t  unk_14[0x20];
    uint32_t nameChangeSeq;  // +0x34
    uint32_t slotFlagsSeq;   // +0x38
};
static_assert(sizeof(CNetPlayerSyncSeq) == 0x3c, "CNetPlayerSyncSeq size");
static_assert(offsetof(CNetPlayerSyncSeq, fullTableSeq) == 0x10, "fullTableSeq");
static_assert(offsetof(CNetPlayerSyncSeq, nameChangeSeq) == 0x34, "nameChangeSeq");
static_assert(offsetof(CNetPlayerSyncSeq, slotFlagsSeq) == 0x38, "slotFlagsSeq");

#pragma pack(push, 1)
struct SNetPacket_Op07_Header {  // full player table: 0x08 header + count * 32 B
    uint32_t seq;         // +0x00
    uint16_t count;       // +0x04
    uint16_t flags;       // +0x06
};
static_assert(sizeof(SNetPacket_Op07_Header) == 0x08, "Op07 header size");

struct SNetPacket_Op06 {         // player name change, 0x19 bytes
    uint32_t seq;         // +0x00
    uint8_t  slotIndex;   // +0x04
    char     szName[19];  // +0x05
    char     nullTerm;    // +0x18
};
static_assert(sizeof(SNetPacket_Op06) == 0x19, "Op06 size");
static_assert(offsetof(SNetPacket_Op06, szName) == 0x05, "Op06 szName");

struct SNetPacket_Op05 {         // player slot flags pair, 0x0d bytes
    uint32_t seq;         // +0x00
    uint8_t  slotIndex;   // +0x04
    uint32_t flagsA;      // +0x05
    uint32_t flagsB;      // +0x09
};
static_assert(sizeof(SNetPacket_Op05) == 0x0d, "Op05 size");
static_assert(offsetof(SNetPacket_Op05, flagsA) == 0x05, "Op05 flagsA");
#pragma pack(pop)

// 0x0040d270: __thiscall(CNetPlayerSyncSeq *this_ptr, void *pTransport, const void
// *pSlots, uint32_t count, uint32_t flags), RET 0x10. Heap-allocates the whole
// packet, broadcasts wire map[0x07], frees it; returns the transport result, 0 on
// malloc failure. FAST PATH (P118b).
uint32_t __thiscall Net_SendFullPlayerTable_07(CNetPlayerSyncSeq *this_ptr,
                                               void *pTransport, const void *pSlots,
                                               uint32_t count, uint32_t flags)
{
    // 0x0040d270..95: malloc((count << 5) + 8); NULL -> return 0
    uint32_t copyBytes = count << 5;
    uint32_t totalBytes = copyBytes + 8;
    SNetPacket_Op07_Header *pkt = (SNetPacket_Op07_Header *)CRT_malloc(totalBytes);
    if (pkt == NULL) {
        return 0;
    }

    // 0x0040d296..bd: ++seq at +0x10; header {seq, count w, flags w}
    uint32_t seq = this_ptr->fullTableSeq + 1;
    this_ptr->fullTableSeq = seq;
    pkt->seq = seq;
    pkt->count = (uint16_t)count;
    pkt->flags = (uint16_t)flags;

    // 0x0040d2be..c9: REP MOVSD + REP MOVSB of count*32 bytes at pkt + 8
    uint32_t *dst32 = (uint32_t *)((uint8_t *)pkt + 8);
    const uint32_t *src32 = (const uint32_t *)pSlots;
    uint32_t dwords = copyBytes >> 2;
    while (dwords--) {
        *dst32++ = *src32++;
    }
    uint32_t rem = copyBytes & 3;
    uint8_t *dst8 = (uint8_t *)dst32;
    const uint8_t *src8 = (const uint8_t *)src32;
    while (rem--) {
        *dst8++ = *src8++;
    }

    // 0x0040d2ca..d7: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040d2d8..0f: broadcast wire map[0x07], size totalBytes, reliable=1,
    // extra=0; then free the packet (0x00523220) and return the transport result.
    uint32_t peerMask = g_5745b8;
    uint32_t res = CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                                      g_abyWireOpcodeTable_573d3c[0x07],
                                                      pkt, totalBytes, 1, 0);
    Mem_Free(pkt);
    return res;
}
RE_REPLACE_SIG(0x0040d270, Net_SendFullPlayerTable_07, "src/game/net_sync.cpp", "5355568b74");

// 0x0040d320: __thiscall(CNetPlayerSyncSeq *this_ptr, void *pTransport, uint8_t
// slotIndex, const char *szName), RET 0xc. Sends the 25-byte name-change record
// on wire map[0x06] to the single mask dword at [0x005422c4] (mask-slot table +4;
// MOV EAX,[0x005422c4] read at 0x0040d326 THIS session). FAST PATH (P118b).
int __thiscall Net_SendPlayerNameChange_06(CNetPlayerSyncSeq *this_ptr,
                                            void *pTransport, uint8_t slotIndex,
                                            const char *szName)
{
    // 0x0040d320..60: ++seq at +0x34; stack packet {seq, slot, 19 name bytes, NUL};
    // strncpy(dst, szName, 0x13) through 0x00528220, then the explicit terminator.
    uint32_t seq = this_ptr->nameChangeSeq + 1;
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[1];
    this_ptr->nameChangeSeq = seq;

    SNetPacket_Op06 pkt;
    pkt.seq = seq;
    pkt.slotIndex = slotIndex;
    CRT_strncpy(pkt.szName, szName, 0x13);
    pkt.nullTerm = 0;

    // 0x0040d352..67: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040d368..8e: wire map[0x06], size 0x19, reliable=1, extra=0. FAST PATH.
    // A957o: the epilogue 0x0040d38b..8e (ADD ESP,0x20; RET 0xc) preserves the EAX
    // from CALL 0x00414650 at 0x0040d386 - the function RETURNS the transport status.
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x06],
                                              &pkt, 0x19, 1, 0);
}
RE_REPLACE_SIG(0x0040d320, Net_SendPlayerNameChange_06, "src/game/net_sync.cpp", "83ec208b51");

// 0x0040d3a0: __thiscall(CNetPlayerSyncSeq *this_ptr, void *pTransport, uint8_t
// slotIndex, const uint32_t *pFlagsPair), RET 0xc. 13-byte slot-flags record on
// wire map[0x05], same single-peer mask [0x005422c4] (MOV EAX,[0x005422c4] read
// at 0x0040d3a6 THIS session). FAST PATH (P118b).
int __thiscall Net_SendPlayerSlotFlags_05(CNetPlayerSyncSeq *this_ptr,
                                           void *pTransport, uint8_t slotIndex,
                                           const uint32_t *pFlagsPair)
{
    // 0x0040d3a0..d8: ++seq at +0x38; stack packet {seq, slot, dword pair}
    uint32_t seq = this_ptr->slotFlagsSeq + 1;
    uint32_t peerMask = g_pPeerMaskSlots_5422c0[1];
    this_ptr->slotFlagsSeq = seq;

    SNetPacket_Op05 pkt;
    pkt.seq = seq;
    pkt.slotIndex = slotIndex;
    pkt.flagsA = pFlagsPair[0];
    pkt.flagsB = pFlagsPair[1];

    // 0x0040d3cb..df: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040d3e0..405: wire map[0x05], size 0x0d, reliable=1, extra=0. FAST PATH.
    // A957o: the epilogue 0x0040d402..405 (ADD ESP,0x14; RET 0xc) preserves the EAX
    // from CALL 0x00414650 at 0x0040d3fd - the function RETURNS the transport status.
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x05],
                                              &pkt, 0x0d, 1, 0);
}
RE_REPLACE_SIG(0x0040d3a0, Net_SendPlayerSlotFlags_05, "src/game/net_sync.cpp", "83ec148b51");

// 0x0040d620: __attribute__((fastcall))(void *pTransport /*ECX*/, uint8_t byte0
// /*EDX: 8A 44 24 08 at 0x0040d620 loads the SECOND byte from the stack arg
// first), RET 4. Broadcasts a 2-byte record on wire map[0x0c]. FAST PATH (P118b).
// G0192/A9xx: the epilogue 0x0040d668..6a (POP ESI; POP ECX; RET 0x4) preserves the
// EAX from CALL 0x00414650 at 0x0040d663, and the original caller at 0x0041d9e0
// tests it - the function RETURNS the transport status.
int __attribute__((fastcall)) NetSend_BroadcastOpcode_0C(void *pTransport,
                                                          uint8_t byte0, uint32_t byte1)
{
    // 0x0040d620..3d: stack payload {DL, low byte of the stack arg} + lazy gate
    uint8_t payload[2];
    payload[1] = (uint8_t)byte1;
    payload[0] = byte0;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040d63e..6a: broadcast wire map[0x0c], size 2, reliable=1, extra=0;
    // return the transport status (EAX preserved by 0x0040d668..6a RET 0x4).
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x0c],
                                              payload, 2, 1, 0);
}
RE_REPLACE_SIG(0x0040d620, NetSend_BroadcastOpcode_0C, "src/game/net_sync.cpp", "518a442408");

// 0x0040d670: __attribute__((fastcall))(void *pTransport /*ECX*/, uint8_t byte1
// /*EDX*/), bare RET. The fixed-first-byte variant: broadcasts {0xFF, DL} on wire
// map[0x0c] (battle start/reset). FAST PATH (P118c; source string of the prep's
// RE_REPLACE_SIG was "net_sync.cpp" - normalized to the full path here).
// G0192/A9xx (asm re-read THIS session): the epilogue 0x0040d6b7..bb (POP ESI;
// ADD ESP,0x8; RET) preserves the EAX from CALL 0x00414650 at 0x0040d6b2, and the
// original caller at 0x0041dabe tests it (TEST EAX,EAX 0x0041dac3; JZ 0x0041db9f)
// - the function RETURNS the transport status.
int __attribute__((fastcall)) NetSend_ResetOpcode_0C(void *pTransport, uint8_t byte1)
{
    // 0x0040d670..82: frame + stack payload {0xFF, DL}
    uint8_t payload[2];
    payload[0] = 0xff;
    payload[1] = byte1;

    // 0x0040d673..88: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040d68d..b2: broadcast wire map[0x0c], size 2, reliable=1, extra=0;
    // return the transport status (EAX preserved by 0x0040d6b7..bb RET).
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask, g_abyWireOpcodeTable_573d3c[0x0c],
                                              payload, 2, 1, 0);
}
RE_REPLACE_SIG(0x0040d670, NetSend_ResetOpcode_0C, "src/game/net_sync.cpp", "83ec08a138");

// ===========================================================================
// I66 chunk 2/4 (M118 containers / net sync part b; P118d_prep / P118e_prep,
// Argon audit A118b1 - FAST PATH "audit OK", bodies not re-read; the two
// self-testable ones (0x0040dde0, 0x0040e020) are gated by RE_SELFTEST).
// Reuses the canonical macros at the top of this file (g_bNetOpcodeTableInit_573d38
// line 129, g_abyWireOpcodeTable_573d3c 130, Mem_Free = CALL 0x00523220 137,
// NetOpcodeTable_Initialize 159, CNetTransport_SendPacketByPeerMask 162,
// g_5745b8 168) - the prep's "g_NetWireOpcodeMap" / "Mem_Free"
// spellings are NOT introduced. NetSend_CommandPacket_36 and
// CNetCommandQueue_PopFront keep the names scriptvm.cpp:4552 / :854 already use as
// RE_FUNC macros; those call sites keep working through the JMP (NetSendOp40/41
// precedent).
// ---------------------------------------------------------------------------

// One 6-byte stat/effect broadcast record (0x0040d970 family): two flag bytes
// (DL = player/team id, stack byte) + one dword value (P118d).
#pragma pack(push, 1)
struct NetOpcode6Packet {
    uint8_t  b0;     // +0x00 (DL)
    uint8_t  b1;     // +0x01 (stack byte)
    uint32_t value;  // +0x02
};
static_assert(sizeof(NetOpcode6Packet) == 0x6, "NetOpcode6Packet size");
static_assert(offsetof(NetOpcode6Packet, b1) == 0x1, "NetOpcode6Packet::b1");
static_assert(offsetof(NetOpcode6Packet, value) == 0x2, "NetOpcode6Packet::value");

// NetCommandNode, NetSlabVector, CNetCommandQueue (M118 command queue, P118d/P118e;
// node 0x18 B, queue 0x28 B, vtables derived 0x0053b4d0 / base 0x0053b120 stored by
// 0x0040dde0): ONE definition each in src/game/shared_structs.h (H2, session 185;
// the #pragma pack(push,1) pair moved there with them).
#pragma pack(pop)

// Raw-pool grow for the 0x18-byte command nodes; first arg is the freeList FIELD
// address (queue + 0x1c), same shape as the chunk-1 0x7C pools (P118e audit).
// I66 chunk 3/4: this VA is now rebuilt in this file (P118f, self-test NOT possible:
// CRT heap) - the RE_FUNC became a forward declaration (chunk-1 convention); the
// call site in CNetCommandQueue_SendAndEnqueue_36 keeps the same thiscall ABI.
int __attribute__((thiscall)) Net_PoolGrow18(NetFreeListPool *pool, int32_t count);

// 0x0040d970: __attribute__((fastcall))(void *pTransport /*ECX*/, uint32_t b0
// /*EDX*/, uint32_t b1, uint32_t value), RET 8. Broadcasts one 6-byte reliable
// record on wire map[0x3c] (stats.cpp:1211+ already calls this by VA). FAST PATH
// (P118d; callers/stats.cpp verified there).
int __attribute__((fastcall)) NetSend_BroadcastOpcode_3C(void *pTransport, uint32_t b0,
                                                         uint32_t b1, uint32_t value)
{
    // 0x0040d970..91: pack the 6-byte payload, then the lazy opcode-table gate
    NetOpcode6Packet pkt;
    pkt.b1 = (uint8_t)b1;
    pkt.b0 = (uint8_t)b0;
    pkt.value = value;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();   // 0x0040d993
    }

    // 0x0040d998..c5: broadcast peerMask [0x005745b8], wire map[0x3c], size 6,
    // reliable=1, extra=0.
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                              g_abyWireOpcodeTable_573d3c[0x3c], &pkt, 6, 1, 0);
}
RE_REPLACE_SIG(0x0040d970, NetSend_BroadcastOpcode_3C, "src/game/net_sync.cpp", "83ec088a44");

// 0x0040d9d0: same shape as 0x0040d970, wire map[0x3d] (0x0040d9d0..0x0040da25).
// FAST PATH (P118d).
int __attribute__((fastcall)) NetSend_BroadcastOpcode_3D(void *pTransport, uint32_t b0,
                                                         uint32_t b1, uint32_t value)
{
    NetOpcode6Packet pkt;
    pkt.b1 = (uint8_t)b1;
    pkt.b0 = (uint8_t)b0;
    pkt.value = value;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();   // 0x0040d9f3
    }
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                              g_abyWireOpcodeTable_573d3c[0x3d], &pkt, 6, 1, 0);
}
RE_REPLACE_SIG(0x0040d9d0, NetSend_BroadcastOpcode_3D, "src/game/net_sync.cpp", "83ec088a44");

// 0x0040dae0: same shape, wire map[0x3e] (team variant; 0x0040dae0..0x0040db35).
// FAST PATH (P118d).
int __attribute__((fastcall)) NetSend_BroadcastOpcode_3E(void *pTransport, uint32_t b0,
                                                         uint32_t b1, uint32_t value)
{
    NetOpcode6Packet pkt;
    pkt.b1 = (uint8_t)b1;
    pkt.b0 = (uint8_t)b0;
    pkt.value = value;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();   // 0x0040db03
    }
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                              g_abyWireOpcodeTable_573d3c[0x3e], &pkt, 6, 1, 0);
}
RE_REPLACE_SIG(0x0040dae0, NetSend_BroadcastOpcode_3E, "src/game/net_sync.cpp", "83ec088a44");

// 0x0040db40: same shape, wire map[0x3f] (team variant; 0x0040db40..0x0040db95).
// FAST PATH (P118d).
int __attribute__((fastcall)) NetSend_BroadcastOpcode_3F(void *pTransport, uint32_t b0,
                                                         uint32_t b1, uint32_t value)
{
    NetOpcode6Packet pkt;
    pkt.b1 = (uint8_t)b1;
    pkt.b0 = (uint8_t)b0;
    pkt.value = value;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();   // 0x0040db63
    }
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                              g_abyWireOpcodeTable_573d3c[0x3f], &pkt, 6, 1, 0);
}
RE_REPLACE_SIG(0x0040db40, NetSend_BroadcastOpcode_3F, "src/game/net_sync.cpp", "83ec088a44");

// 0x0040dde0: __attribute__((thiscall))(CNetCommandQueue *self /*ECX*/, uint32_t
// flags), RET 4. Deleting destructor variant: returns every active node to the
// freeList, frees each slab block, the slab pointer array and the slab vector,
// sets the base vtable and frees self when flags bit 0 is set. SELF-TESTED (see
// st_net_sync.cpp). FAST PATH (P118d) + gate.
CNetCommandQueue *__attribute__((thiscall)) CNetCommandQueue_VectorDeletingDtor(
        CNetCommandQueue *self, uint32_t flags)
{
    // 0x0040dde5..10: derived vtable, then drain head +0x10 onto freeList +0x1c
    self->vtable = g_p_53b4d0;
    NetCommandNode *node = self->head;
    while (node != NULL) {
        self->head = node->next;
        if (node != NULL) {
            *(NetCommandNode **)node = self->freeList;
            self->freeList = node;
        }
        self->count--;
        node = self->head;
    }

    // 0x0040de12..3b: free every allocated slab block (CALL 0x00523220)
    NetSlabVector *slabs = self->slabs;
    int32_t slabCount = (slabs != NULL) ? slabs->count : 0;
    void **blockPtr = (slabs != NULL) ? slabs->blocks : NULL;
    if (slabCount > 0) {
        do {
            Mem_Free(*blockPtr);
            blockPtr++;
            slabCount--;
        } while (slabCount != 0);
    }

    // 0x0040de3d..59: free the slab pointer array and the slab vector header
    NetSlabVector *slabsToFree = self->slabs;
    if (slabsToFree != NULL) {
        if (slabsToFree->blocks != NULL) {
            Mem_Free(slabsToFree->blocks);
        }
        Mem_Free(slabsToFree);
    }

    // 0x0040de5c..78: base vtable; free self when the deleting flag is set
    self->vtable = g_p_53b120;
    if ((flags & 1) != 0) {
        Mem_Free(self);
    }
    return self;
}
RE_REPLACE_SIG(0x0040dde0, CNetCommandQueue_VectorDeletingDtor, "src/game/net_sync.cpp", "53568bf157");

// 0x0040df10: __attribute__((fastcall))(void *pTransport /*ECX*/, uint32_t
// *pPeerMask /*EDX*/, const void *pCmdData, stack), RET 4. Sends one 0x14-byte
// reliable command record on wire map[0x36] to the peer mask (scriptvm.cpp:4552
// RE_FUNC call site keeps working through the JMP). FAST PATH (P118d).
int __attribute__((fastcall)) NetSend_CommandPacket_36(void *pTransport,
                                                       uint32_t *pPeerMask,
                                                       const void *pCmdData)
{
    // 0x0040df10..1f: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    // 0x0040df24..43: wire map[0x36], size 0x14, reliable=1, extra=0
    return CNetTransport_SendPacketByPeerMask(pTransport, pPeerMask,
                                              g_abyWireOpcodeTable_573d3c[0x36], pCmdData, 0x14, 1, 0);
}
RE_REPLACE_SIG(0x0040df10, NetSend_CommandPacket_36, "src/game/net_sync.cpp", "a1383d5700");

// 0x0040df50: __attribute__((thiscall))(CNetCommandQueue *self /*ECX*/,
// void *pTransport, const uint32_t *pCmdData, int bEnqueueLocally), RET 0xc.
// Broadcasts the command (same wire map[0x36] send as 0x0040df10 but with the
// global broadcast mask) and, when the send succeeded and bEnqueueLocally != 0,
// appends a copy as the newest queue node (pool pop / Net_PoolGrow18).
// SELF-TESTED (st_net_sync.cpp 136b chunk 5: mask-0 send + st.buf pop +
// heap-grow arm). FAST PATH (P118e).
int __attribute__((thiscall)) CNetCommandQueue_SendAndEnqueue_36(CNetCommandQueue *self,
        void *pTransport, const uint32_t *pCmdData, int bEnqueueLocally)
{
    // 0040df51..60: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0040df65..9c: broadcast wire map[0x36], size 0x14, reliable=1
    uint32_t peerMask = g_5745b8;
    int result = CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                                    g_abyWireOpcodeTable_573d3c[0x36],
                                                    pCmdData, 0x14, 1, 0);
    if (result == 0 || bEnqueueLocally == 0) {
        return result;
    }

    // 0040df9e..c3: pop a node from freeList +0x1c, growing via 0x0040e0f0
    // (ECX = the freeList field itself) when the list is empty
    NetCommandNode *node;
    if (self->freeList == NULL &&
        (self->growCount == 0 || Net_PoolGrow18((NetFreeListPool *)&self->freeList, self->growCount) == 0)) {
        node = NULL;
    } else {
        node = self->freeList;
        self->freeList = *(NetCommandNode **)node;
    }

    // 0040dfc5..db: copy the 5 payload dwords; node NULL on pool failure
    if (node != NULL) {
        for (int i = 0; i < 5; ++i) {
            node->data[i] = pCmdData[i];
        }
        node->next = NULL;
    } else {
        node = NULL;
    }

    // 0040dfdd..ff8: empty queue: head = tail = node
    if (self->head == NULL) {
        self->tail = node;
        self->head = node;
        self->count++;
        return result;
    }

    // 0040dffb..000e: tail append
    self->tail->next = node;
    self->tail = node;
    self->count++;
    return result;
}
// prep gave "51a1383d5700" (6 bytes) - cut to the first 5 (repo 5-byte sig rule).
RE_REPLACE_SIG(0x0040df50, CNetCommandQueue_SendAndEnqueue_36, "src/game/net_sync.cpp", "51a1383d57");

// 0x0040e020: __attribute__((thiscall))(CNetCommandQueue *self /*ECX*/,
// uint32_t *pOutCmdData), RET 4. Pops the front command into pOutCmdData (stack
// copy BEFORE the node is linked onto freeList, so an aliased pOut is fine) and
// returns 1; 0 when the queue is empty. scriptvm.cpp:854 RE_FUNC call site keeps
// working through the JMP. SELF-TESTED (st_net_sync.cpp). FAST PATH (P118e) + gate.
int __attribute__((thiscall)) CNetCommandQueue_PopFront(CNetCommandQueue *self,
                                                        uint32_t *pOutCmdData)
{
    // 0040e025..31: empty queue -> 0
    if (self->head == NULL) {
        return 0;
    }

    // 0040e034..42: unlink front
    NetCommandNode *node = self->head;
    self->head = node->next;

    // 0040e045..4c: 5 dwords through a stack temp first
    uint32_t temp[5];
    for (int i = 0; i < 5; ++i) {
        temp[i] = node->data[i];
    }

    // 0040e04e..55: return the node to freeList +0x1c
    if (node != NULL) {
        *(NetCommandNode **)node = self->freeList;
        self->freeList = node;
    }

    // 0040e058..78: --count, then the payload lands in pOut
    self->count--;
    for (int i = 0; i < 5; ++i) {
        pOutCmdData[i] = temp[i];
    }
    return 1;
}
RE_REPLACE_SIG(0x0040e020, CNetCommandQueue_PopFront, "src/game/net_sync.cpp", "8bd183ec14");

// ============================================================================
// I66 chunk 3/4 (M118 containers / net sync part c; P118f/P118g/P118h_prep of the
// M118c_reply.txt split, Argon audit OK - FAST PATH: bodies not re-read, the reply
// code is landed adapted to the repo canonicals). 8 functions:
//   0x0040e080 CNetCommandQueue_PeekFront (name already canonical: scriptvm.cpp:852
//   RE_FUNC), 0x0040e0b0 CNetCommandQueue_Clear, 0x0040e0f0 Net_PoolGrow18 (the
//   chunk-2 RE_FUNC above became the real body below), 0x0040e830
//   NetSend_SpatialAudioOrEffectInRadius_0F (msound.cpp:2150 inline-asm CALL keeps
//   working through the JMP; globals.h:634 pins the EDX = raw index caller shape),
//   0x0040eb70 NetSend_BroadcastPing_0B, 0x0040ebc0 NetSend_DirectDPIDPing_0B,
//   0x0040ee30 CNetSyncBarrier_SendLocalReady_3B and 0x0040ef30
//   CNetSyncBarrier_SendAllReady_3B (both names already canonical as
//   mpsetup.cpp:4051/4052 RE_FUNC macros; mpsetup's 4th-arg spelling
//   "pOutBatchId" for ef30 is wrong - the value's high bits feed wire_opcode,
//   RE_NOTES session 345 naming flag).
// Adapted to repo canonicals: mpsetup.h CNetSession / SNetPlayerTableEntry replace
// the prep's CNetTransport / NetPeerEntry (same offsets: pPlayers +0x0c,
// nMaxPlayers +0x14, dpidLocalPlayer +0x2c, nLocalPlayerSlot +0x30, csLock +0x34 -
// already used at net_sync.cpp:3682-3787); containers.h NetFreeListPool + CDynArray
// replace the prep's NetFreeListPool/NetDynArray copies (containers.h:85-94 names
// M118c as a contributor). Reused without duplicates: g_bNetOpcodeTableInit_573d38,
// g_abyWireOpcodeTable_573d3c, g_5745b8, g_5745b4/5745bc,
// g_PeerSlotClearMask_5423b8, g_pPeerMaskSlots_5422c0 (slot mask = dword +4 of each
// 0x10-stride slot), g_RemotePlayerActive_573c30, g_RemotePlayerPos_573c40,
// NetOpcodeTable_Initialize, CRT_malloc/realloc/memmove, Mem_Free. NEW macros:
// CNetTransport_SendPacketToDPID (0x00415010), SoundGetChannelMaxDist RE_FUNC
// mirror of the msound.cpp:2568 rebuilt fn (0x00522790), g_SoundMgr_5b78c8 (0x005b78c8,
// canonical per tacmap.cpp:70 / dialogs.cpp:93). The prep's g_imp_Enter/Leave-
// CriticalSection import slots are the plain win32 calls - this file's idiom
// (net_sync.cpp:3685 etc.). 5-byte RE_REPLACE_SIGs (prep had 7/8-byte sigs for
// e830 / eb70 / ee30). SELF-TESTED: e080, e0b0 (st_net_sync.cpp). NOT self-testable
// per STEP 1: e0f0 (CRT heap), e830 (sound system + heap + live transport),
// eb70 / ebc0 / ee30 / ef30 (live CNetSession: CRITICAL_SECTION + heap opcode table
// + 0x00414650 / 0x00415010).
// ============================================================================

// The 0x3B sync-barrier handler object (ECX of 0x0040ee30 / 0x0040ef30 /
// 0x0040ef80 / 0x0040efa0, "pHandler3B" in mpsetup.cpp) is CNetSyncBarrier in
// mpsetup.h (work log 11.59; this file's unk_20 / unk_24 are bLastNotReady /
// bAllReadySeen there).

// One 0x0F spatial-sound broadcast record (0x0040e830): cue id + world position.
#pragma pack(push, 1)
struct SNetPacket_Op0F {
    uint16_t cueId;  // +0x00 (low 16 bits of the fastcall EDX dword)
    float    x;      // +0x02
    float    y;      // +0x06
    float    z;      // +0x0a
};
#pragma pack(pop)
static_assert(sizeof(SNetPacket_Op0F) == 0x0e, "SNetPacket_Op0F size");

#define CNetTransport_SendPacketToDPID RE_FUNC(int (__thiscall *)(void *, uint32_t, uint32_t, const void *, uint32_t, int, int), 0x00415010)
#define SoundGetChannelMaxDist         RE_FUNC(float (__thiscall *)(void *, int), 0x00522790)

// 0x0040e080: __attribute__((thiscall))(CNetCommandQueue *self /*ECX*/,
// uint32_t *pOutCmdData), RET 4. Copies the front node's 5 payload dwords WITHOUT
// popping (unlike 0x0040e020); 0 when the queue is empty. scriptvm.cpp:852 RE_FUNC
// call site keeps working through the JMP. SELF-TESTED. FAST PATH (P118f).
int __attribute__((thiscall)) CNetCommandQueue_PeekFront(CNetCommandQueue *self,
                                                         uint32_t *pOutCmdData)
{
    // 0x0040e080..8b: MOV ESI,[ECX+0x10]; TEST
    NetCommandNode *front = self->head;
    if (front == NULL) {
        return 0;
    }
    // 0x0040e08e..a1: 5 dwords copied, return 1
    for (int i = 0; i < 5; ++i) {
        pOutCmdData[i] = front->data[i];
    }
    return 1;
}
RE_REPLACE_SIG(0x0040e080, CNetCommandQueue_PeekFront, "src/game/net_sync.cpp", "568b711085");

// 0x0040e0b0: __attribute__((thiscall))(CNetCommandQueue *self /*ECX*/), RET 0.
// Pops every active node back onto freeList +0x1c (--count per node) until the
// queue is empty; the freeList/growCount/slabs pool state itself is untouched.
// SELF-TESTED. FAST PATH (P118f).
int __attribute__((thiscall)) CNetCommandQueue_Clear(CNetCommandQueue *self)
{
    // 0x0040e0b0..d7: loop MOV EAX,[ECX+0x10]; TEST; JZ exit; unlink head, link
    // the node onto freeList +0x1c, --count
    for (;;) {
        NetCommandNode *node = self->head;
        if (node == NULL) {
            break;
        }
        self->head = node->next;
        if (node != NULL) {
            *(NetCommandNode **)node = self->freeList;
            self->freeList = node;
        }
        self->count--;
    }
    return 1;
}
RE_REPLACE_SIG(0x0040e0b0, CNetCommandQueue_Clear, "src/game/net_sync.cpp", "8b411085c0");

// 0x0040e0f0: __attribute__((thiscall))(NetFreeListPool *pool /*ECX = queue + 0x1c*/,
// int32_t count), RET 4. Grows the queue's node pool: CRT_malloc a count*0x18 slab,
// record it in the pool's block CDynArray (realloc-grow when full), then chain the
// count nodes (stride 0x18) onto pool->freeHead. SELF-TESTED (st_net_sync.cpp
// 136b chunk 5, reusing the 136a grow-pool fixture); the pool/array fields are
// containers.h's canonical NetFreeListPool/CDynArray. FAST PATH (P118f).
int __attribute__((thiscall)) Net_PoolGrow18(NetFreeListPool *pool, int32_t count)
{
    // the 0x08 record the original stages in its frame (0x0040e0f0..16 region)
    struct { void *pSlab; NetFreeListPool *pPool; } rec;

    // 0x0040e0f0..116: rec.pPool = ECX; slab = malloc(count * 0x18); NULL -> 0
    rec.pPool = pool;
    rec.pSlab = CRT_malloc((size_t)(count * 0x18));
    if (rec.pSlab == NULL) {
        return 0;
    }

    // 0x0040e11c..121: blockArray +0x08 NULL -> 0 (slab leaked, original quirk)
    CDynArray *arr = pool->blockArray;
    if (arr == NULL) {
        return 0;
    }

    // 0x0040e127..17f: CDynArray grow when nCount == nCapacity
    int32_t idx = arr->nCount;
    int32_t cap = arr->nCapacity;
    int32_t elemSize = arr->nElemSize;
    if (idx == cap) {
        int32_t newBytes = (arr->nGrowBy + cap) * elemSize;
        int32_t oldBytes = elemSize * cap;
        void *newData = CRT_realloc(arr->pData, (size_t)newBytes);
        if (newData == NULL) {
            return 0;
        }
        arr->pData = newData;
        arr->nCapacity = cap + arr->nGrowBy;
        if (arr->bZeroInit != 0) {
            memset((uint8_t *)newData + oldBytes, 0, (size_t)(newBytes - oldBytes));
        }
    }

    // 0x0040e181..1c8: insert the {slab, pool} record at idx (the command-queue
    // pool's array holds raw slab pointers, elemSize 4: the 0x0040dde0 dtor frees
    // every *blocks entry directly - chunk 2)
    uint8_t *dst = (uint8_t *)arr->pData + idx * elemSize;
    int32_t tailElems = arr->nCount - idx;
    if (tailElems > 0) {
        CRT_memmove(dst + elemSize, dst, (size_t)(tailElems * elemSize));
    }
    memcpy(dst, &rec, (size_t)elemSize);
    arr->nCount++;

    // 0x0040e1cb..22b: chain the nodes; last node -> old freeHead
    if (count > 0) {
        // 0x0040e1d1..20a: stride 0x18 carve loop (first/last node pinned by the
        // original's two CMP blocks)
        uint8_t *cur = (uint8_t *)rec.pSlab;
        void *firstNode = NULL;
        void *lastNode = NULL;
        int32_t lastIdx = count - 1;
        for (int32_t i = 0; i < count; ++i) {
            if (i == 0) {
                firstNode = cur;
            }
            if (i == lastIdx) {
                lastNode = cur;
            }
            uint8_t *next = cur + 0x18;
            *(void **)cur = next;
            cur = next;
        }
        *(void **)lastNode = pool->freeHead;
        pool->freeHead = firstNode;
        return 1;
    } else {
        // 0x0040e20d..22b: count<0 quirk, same shape as the chunk-1 0x0040cad6
        // block: the count VALUE is used as a node address (MOV [EBX],ECX with
        // EBX = count).
        void *node = (void *)(uintptr_t)count;
        *(void **)node = pool->freeHead;
        pool->freeHead = node;
        return 1;
    }
}
RE_REPLACE_SIG(0x0040e0f0, Net_PoolGrow18, "src/game/net_sync.cpp", "83ec088b44");

// 0x0040e830: __attribute__((fastcall))(void *pTransport /*ECX*/, uint32_t cueId
// /*EDX, low word used*/, float x, float y, float z, int reliable), RET 0x10.
// Builds the 0x0e {cueId,x,y,z} record, derives the max distance from the sound
// bank (CALL 0x00522790 with ECX = g_SoundMgr_5b78c8 at 0x0040e864), ORs the peer-mask
// slots of the 4 observer slots within that radius, and sends on wire map[0x0f].
// SELF-TESTED (st_net_sync.cpp: mgr fixture per st_msound.cpp:31, peer-mask
// slots 0x005422c4+i*0x10 pinned 0 -> peerMask 0 -> return 1; the in-range
// SEND tail needs a live transport and is not covered). FAST PATH (P118g).
int __attribute__((fastcall)) NetSend_SpatialAudioOrEffectInRadius_0F(void *pTransport,
        uint32_t cueId, float x, float y, float z, int reliable)
{
    // 0x0040e830..64: pack the record; maxDist = SoundGetChannelMaxDist(mgr, (WORD)EDX)
    uint16_t cue = (uint16_t)cueId;
    SNetPacket_Op0F pkt;
    pkt.x = x;
    pkt.y = y;
    pkt.z = z;
    long double maxDist = (long double)SoundGetChannelMaxDist(g_SoundMgr_5b78c8, (int)cue);
    // 0x0040e869..72: FLD ST0; FMULP
    long double maxDistSq = maxDist * maxDist;

    // 0x0040e872..c6: loop 4 slots: active check, squared radius test (the
    // original's x87 form: dx kept 80-bit, FST-rounded once to float and reused
    // as one factor; unordered-inclusive gate FCOMP/TEST AH,0x41/JZ)
    const float *slotPos = (const float *)&g_RemotePlayerPos_573c40; // array view, D11
    uint32_t peerMask = 0;
    for (int i = 0; i < 4; ++i) {
        if (((const uint32_t *)&g_RemotePlayerActive_573c30)[i] != 0) { // array view, D11
            long double dyFull = (long double)pkt.y - (long double)slotPos[i * 2 + 1];
            long double dxFull = (long double)pkt.x - (long double)slotPos[i * 2 + 0];
            // 0040e898 FST [ESP+0x28] rounds dx to 32 bits, 0040e8a0 FMUL re-reads
            // that slot; volatile forces the store+reload under
            // -fexcess-precision=fast (F5/A957d, second check A757d).
            volatile float dxF32 = (float)dxFull;
            long double distSq = dxFull * (long double)dxF32 + dyFull * dyFull;
            if (!(distSq > maxDistSq)) {
                // per-slot mask: dword +4 of the 0x10-byte slot at 0x005422c0
                peerMask |= g_pPeerMaskSlots_5422c0[i * 4 + 1];
            }
        }
    }

    // 0x0040e8c8..de: nobody in range -> 1 without sending
    if (peerMask == 0) {
        return 1;
    }

    // 0x0040e8e1..f3: cueId into the record; lazy opcode-table gate
    pkt.cueId = cue;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040e8f4..91f: wire map[0x0f], size 0x0e, reliable as given, extra 0
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                              g_abyWireOpcodeTable_573d3c[0x0f], &pkt, 0x0e,
                                              reliable, 0);
}
// prep gave "83ec148b442418" (7 bytes) - cut to the first 5 (repo 5-byte sig rule).
RE_REPLACE_SIG(0x0040e830, NetSend_SpatialAudioOrEffectInRadius_0F, "src/game/net_sync.cpp", "83ec148b44");

// 0x0040eb70: __attribute__((fastcall))(void *pTransport /*ECX*/, uint32_t payload
// /*EDX*/), RET 0. Broadcasts one 4-byte ping dword on wire map[0x0b] to
// g_5745b8, always reliable. SELF-TESTED (st_net_sync.cpp, mask-0 recipe).
// FAST PATH (P118g).
int __attribute__((fastcall)) NetSend_BroadcastPing_0B(void *pTransport, uint32_t payloadVal)
{
    // 0x0040eb70..87: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    // 0x0040eb88..b6: peerMask [0x005745b8], wire map[0x0b], size 4, reliable 1
    uint32_t peerMask = g_5745b8;
    return CNetTransport_SendPacketByPeerMask(pTransport, &peerMask,
                                              g_abyWireOpcodeTable_573d3c[0x0b], &payloadVal,
                                              4, 1, 0);
}
// prep gave "83ec08a1383d5700" (8 bytes) - cut to the first 5 (repo 5-byte sig rule).
RE_REPLACE_SIG(0x0040eb70, NetSend_BroadcastPing_0B, "src/game/net_sync.cpp", "83ec08a138");

// 0x0040ebc0: __attribute__((fastcall))(void *pTransport /*ECX*/, uint32_t dpid
// /*EDX*/, uint32_t payloadVal), RET 4. One 4-byte ping dword direct to a DPID on
// wire map[0x0b], always reliable. EDX is a POINTER to the dpid dword: 0x00415010
// DEREFERENCES it (0041502f MOV EAX,[ESP+0x24]; 00415033 MOV EDX,[EAX]) before the
// player-table compare. SELF-TESTED (st_net_sync.cpp: found slot with the
// 0x005422c4+idx*0x10 mask pinned 0 returns 1 without DirectPlay). FAST PATH (P118g).
int __attribute__((fastcall)) NetSend_DirectDPIDPing_0B(void *pTransport, uint32_t dpid,
                                                        uint32_t payloadVal)
{
    // 0x0040ebc0..db: lazy opcode-table gate. 127i-19: 0x0040ebc9 loads EAX = [0x00573d38]
    // and 0x0040ebf0 PUSHes the WHOLE EAX as the opcode arg of 0x00415010 - only AL is
    // overwritten at 0x0040ebea (MOV AL,[EDX+0xb]), so bits 8..31 are the [0x00573d38]
    // dword's high bytes. The harness call log proved it: orig arg2 = 0x10042ED0 vs new 0
    // (repro 0040ebc0.json, EAX ret 1 vs 0 in 19/200). On the lazy-init path the EAX at the
    // PUSH is the residue of 0x00407520, whose last EAX write before its RET 0x0040761e is
    // MOV EAX,[0x00573d3c] at 0x004075f7 (asm read in full this session) - the wire-table
    // pointer itself. Mirror both.
    uint32_t eax = g_bNetOpcodeTableInit_573d38;               // 0x0040ebc9
    if (eax == 0) {
        NetOpcodeTable_Initialize();                           // 0x0040ebd7
        eax = (uint32_t)g_abyWireOpcodeTable_573d3c;           // 0x004075f7 residue in EAX
    }
    // 0x0040ebdc..fb: CALL 0x00415010 (DPID variant), wire map[0x0b], size 4, reliable 1
    return CNetTransport_SendPacketToDPID(pTransport, dpid,
                                          (eax & 0xFFFFFF00u) | g_abyWireOpcodeTable_573d3c[0x0b],
                                          &payloadVal, 4, 1, 0);
}
RE_REPLACE_SIG(0x0040ebc0, NetSend_DirectDPIDPing_0B, "src/game/net_sync.cpp", "8b44240456");

// 0x0040ee30: __attribute__((thiscall))(CNetSyncBarrier *pHandler3B /*ECX*/,
// CNetSession *session, uint32_t readyFlag), RET 8. mpsetup.cpp:4051 RE_FUNC call
// sites keep working through the JMP. If the session's local slot is not resolved
// yet (<0 with dpidLocalPlayer != 0), scan pPlayers (stride 0x20) under csLock +0x34
// and mask the local slot out of g_5745b4 / g_5745b8 /
// g_5745bc via g_PeerSlotClearMask_5423b8[slot] (the exact trio already rebuilt
// at 0x00406540, net_sync.cpp:3783-3787). Then broadcast the 2-byte record
// {(uint8_t)slot, (uint8_t)readyFlag} on wire map[0x3b] (reliable) and, when the
// send succeeded, set playerReady[slot] on the barrier. SELF-TESTED
// (st_net_sync.cpp: fake session + InitializeCriticalSection + player table;
// no heap is reached). FAST PATH (P118g).
int __attribute__((thiscall)) CNetSyncBarrier_SendLocalReady_3B(CNetSyncBarrier *pHandler3B,
        CNetSession *session, uint32_t readyFlag)
{
    // 0x0040ee3a..eb2: resolve nLocalPlayerSlot (JGE 0040ee40 && [t+0x2C] != 0)
    if (session->nLocalPlayerSlot < 0 && session->dpidLocalPlayer != 0) {
        EnterCriticalSection(&session->csLock);     // CALL [0x0060058c] 0x0040ee4c
        int32_t slot = -1;
        if (session->nMaxPlayers > 0) {
            uint32_t want = session->dpidLocalPlayer;
            const SNetPlayerTableEntry *players = session->pPlayers;
            for (int32_t i = 0; i < session->nMaxPlayers; ++i) {   // stride 0x20
                if (players[i].dpid == want) {
                    slot = i;
                    break;                                          // leave at match
                }
            }
        }
        LeaveCriticalSection(&session->csLock);     // 0x0040ee61 / 0x0040ee71
        session->nLocalPlayerSlot = slot;           // 0x0040ee7b
        if (slot >= 0) {                            // 0x0040ee81 JL exit
            const uint32_t keep = g_PeerSlotClearMask_5423b8[slot]; // [0x005423b8+slot*4]
            g_5745b4 &= keep;
            g_5745b8 &= keep;
            g_5745bc &= keep;
        }
    }

    // 0x0040eeb3..d0: 2-byte record + lazy opcode-table gate
    uint8_t pkt[2];
    pkt[0] = (uint8_t)session->nLocalPlayerSlot;
    pkt[1] = (uint8_t)readyFlag;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040eed0..f02: broadcast peerMask [0x005745b8], wire map[0x3b], size 2,
    // reliable 1; failed send -> 0
    uint32_t peerMask = g_5745b8;
    int res = CNetTransport_SendPacketByPeerMask(session, &peerMask,
                                                 g_abyWireOpcodeTable_573d3c[0x3b], pkt, 2,
                                                 1, 0);
    if (res == 0) {
        return 0;
    }

    // 0x0040ef05..1b: MOVSX of pkt[0] -> barrier playerReady[slot] = 1 (slot may be
    // -1 when unresolved: original quirk, writes unk_0c of the handler)
    pHandler3B->playerReady[(int8_t)pkt[0]] = 1;
    return 1;
}
// prep gave "535556578b7c2414" (8 bytes) - cut to the first 5 (repo 5-byte sig rule).
RE_REPLACE_SIG(0x0040ee30, CNetSyncBarrier_SendLocalReady_3B, "src/game/net_sync.cpp", "535556578b");

// 0x0040ef30: __attribute__((thiscall))(CNetSyncBarrier *pHandler3B /*ECX, unused*/,
// CNetSession *session, uint32_t bAllReady, uint32_t flags), RET 0xc. Broadcasts
// the 2-byte record {0xff, (uint8_t)bAllReady} on wire map[0x3b] (reliable): the
// "everyone" variant of 0x0040ee30, no ready-flag bookkeeping on the barrier.
// QUIRK (P118h STEP 4): the wire_opcode stack slot is built with MOV ECX,[ESP+0x10]
// then MOV CL,[map+0x3b] (0x0040ef51..61), so the HIGH 24 bits of `flags` ride
// through into the pushed slot; `flags` is additionally the send's last argument.
// mpsetup.cpp:4052 names that arg "pOutBatchId" - it is a value (and the CALLers
// pass &uOutBatchId / NULL; through the JMP this stays byte-identical).
// SELF-TESTED (st_net_sync.cpp, mask-0 recipe). FAST PATH (P118h).
int __attribute__((thiscall)) CNetSyncBarrier_SendAllReady_3B(CNetSyncBarrier *pHandler3B,
        CNetSession *session, uint32_t bAllReady, uint32_t flags)
{
    (void)pHandler3B;

    // 0x0040ef30..3a: pkt = {0xff, (uint8_t)bAllReady}
    uint8_t pkt[2];
    pkt[0] = 0xff;
    pkt[1] = (uint8_t)bAllReady;

    // 0x0040ef3e..47: lazy opcode-table gate
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    // 0x0040ef4c..75: wire slot = (flags & ~0xff) | map[0x3b]; broadcast
    // [0x005745b8], size 2, reliable 1, last arg = flags
    uint32_t peerMask = g_5745b8;
    uint32_t wireOpcode = (flags & ~0xffu) | (uint32_t)g_abyWireOpcodeTable_573d3c[0x3b];
    return CNetTransport_SendPacketByPeerMask(session, &peerMask, wireOpcode, pkt, 2,
                                              1, flags);
}
RE_REPLACE_SIG(0x0040ef30, CNetSyncBarrier_SendAllReady_3B, "src/game/net_sync.cpp", "518a44240c");

// ============================================================================
// I66 chunk 4/4 (LAST, M118d via P118i_prep): 1 function.
// Name already canonical: mpsetup.cpp:2787 RE_FUNC #define
// CNetSyncBarrier_ResetReadyFlags, caller mpsetup.cpp:2949 keeps working through
// the JMP (that comment notes ECX may be 0 there: the original has no guard, it
// writes [ECX+0x10] unconditionally, same here).
// FAST PATH (A118d audit OK): body from P118i, reused the chunk-3/4 struct
// CNetSyncBarrier (now in mpsetup.h: playerReady/bLastNotReady/bAllReadySeen, NOT the prep's ready_flags
// spelling). SELF-TESTED.
// ============================================================================

// 0x0040ef80: __attribute__((thiscall))(CNetSyncBarrier *pHandler3B /*ECX*/), RET 0.
// 0x0040ef80..8d: LEA EDX,[ECX+0x10]; XOR EAX,EAX; MOV [EDX+0/4/8/0xc],EAX - the four
// per-slot ready flags; 0x0040ef90..96: MOV [ECX+0x20],EAX; MOV [ECX+0x24],EAX; RET.
void __attribute__((thiscall)) CNetSyncBarrier_ResetReadyFlags(CNetSyncBarrier *pHandler3B)
{
    pHandler3B->playerReady[0] = 0;
    pHandler3B->playerReady[1] = 0;
    pHandler3B->playerReady[2] = 0;
    pHandler3B->playerReady[3] = 0;
    pHandler3B->bLastNotReady = 0;   // was unk_20 (work log 11.59)
    pHandler3B->bAllReadySeen = 0;   // was unk_24
}
RE_REPLACE_SIG(0x0040ef80, CNetSyncBarrier_ResetReadyFlags, "src/game/net_sync.cpp", "8d511033c0");

// ============================================================================
// Milestone I120: Integrate M117 containers / network sync / chat / DirectPlay
// transport (20 fns) into src/game/net_sync.cpp.
// - M117a: 8 fns (0x0040adf0..0x0040bbc0)
// - M117b: 8 fns (0x0040be30..0x0040c7a0)
// - M117c: 4 fns (0x0040c810..0x0040c990)
// ============================================================================

// ---- M117 Constants & Globals ----

#ifndef CDynArray_InsertAt
#define CDynArray_InsertAt \
    RE_FUNC(int (__attribute__((fastcall)) *)(CDynArray *pArray, const void *pElem, int atIndex), 0x00409c40)
#endif

// ---- M117a Structs ----
#pragma pack(push, 1)
struct NetPlayerStringPacket39 {
    uint32_t seq;       // +0x00
    uint8_t  slot;      // +0x04
    char     str[259];  // +0x05 (up to 0x108 total local buffer size in 0x0040adf0)
};
#pragma pack(pop)
static_assert(offsetof(NetPlayerStringPacket39, seq) == 0x00, "NetPlayerStringPacket39::seq offset");
static_assert(offsetof(NetPlayerStringPacket39, slot) == 0x04, "NetPlayerStringPacket39::slot offset");
static_assert(offsetof(NetPlayerStringPacket39, str) == 0x05, "NetPlayerStringPacket39::str offset");

struct CNetPlayerStateSync {
    void    *vtable;            // +0x00
    uint32_t unk_04;            // +0x04
    uint32_t unk_08;            // +0x08
    uint32_t unk_0c;            // +0x0C
    uint32_t localSeq;          // +0x10
    uint32_t unk_14[4];         // +0x14
    uint32_t ackedSeq[4];       // +0x24
    uint32_t receivedSeq[4];    // +0x34
    char     playerStrings[4][256]; // +0x44
};
static_assert(offsetof(CNetPlayerStateSync, localSeq) == 0x10, "CNetPlayerStateSync::localSeq offset");
static_assert(offsetof(CNetPlayerStateSync, ackedSeq) == 0x24, "CNetPlayerStateSync::ackedSeq offset");
static_assert(offsetof(CNetPlayerStateSync, receivedSeq) == 0x34, "CNetPlayerStateSync::receivedSeq offset");
static_assert(offsetof(CNetPlayerStateSync, playerStrings) == 0x44, "CNetPlayerStateSync::playerStrings offset");

#pragma pack(push, 1)
struct NetLobbySettingPacket37 {
    uint32_t seq;       // +0x00
    uint8_t  data[7];   // +0x04
    uint8_t  reliable;  // +0x0B
};
static_assert(offsetof(NetLobbySettingPacket37, seq) == 0x00, "NetLobbySettingPacket37::seq offset");
static_assert(offsetof(NetLobbySettingPacket37, reliable) == 0x0B, "NetLobbySettingPacket37::reliable offset");
static_assert(sizeof(NetLobbySettingPacket37) == 0x0C, "NetLobbySettingPacket37 size");

struct NetLobbySlotPacket38 {
    uint32_t seq;        // +0x00
    uint8_t  slot;       // +0x04
    uint8_t  data[125];  // +0x05
};
static_assert(offsetof(NetLobbySlotPacket38, seq) == 0x00, "NetLobbySlotPacket38::seq offset");
static_assert(offsetof(NetLobbySlotPacket38, slot) == 0x04, "NetLobbySlotPacket38::slot offset");
static_assert(sizeof(NetLobbySlotPacket38) == 0x82, "NetLobbySlotPacket38 size");
#pragma pack(pop)

struct CNetLobbySync {
    void     *vtable;              // +0x00 (0x0053b310)
    uint32_t  unk_04;              // +0x04
    uint32_t  unk_08;              // +0x08
    uint32_t  unk_0c;              // +0x0C
    uint32_t  localSettingSeq;     // +0x10
    uint32_t  ackedSettingSeq;     // +0x14
    uint32_t  receivedSettingSeq;  // +0x18
    uint32_t  settingData[3];      // +0x1C
    uint32_t  localSlotSeq;        // +0x28
    uint32_t  slotPeerId[4];       // +0x2C
    uint32_t  ackedSlotSeq[4];     // +0x3C
    uint32_t  receivedSlotSeq[4];  // +0x4C
    uint8_t   slotData[4][0x82];   // +0x5C
};
static_assert(offsetof(CNetLobbySync, localSettingSeq) == 0x10, "CNetLobbySync::localSettingSeq offset");
static_assert(offsetof(CNetLobbySync, ackedSettingSeq) == 0x14, "CNetLobbySync::ackedSettingSeq offset");
static_assert(offsetof(CNetLobbySync, receivedSettingSeq) == 0x18, "CNetLobbySync::receivedSettingSeq offset");
static_assert(offsetof(CNetLobbySync, settingData) == 0x1C, "CNetLobbySync::settingData offset");
static_assert(offsetof(CNetLobbySync, localSlotSeq) == 0x28, "CNetLobbySync::localSlotSeq offset");
static_assert(offsetof(CNetLobbySync, slotPeerId) == 0x2C, "CNetLobbySync::slotPeerId offset");
static_assert(offsetof(CNetLobbySync, ackedSlotSeq) == 0x3C, "CNetLobbySync::ackedSlotSeq offset");
static_assert(offsetof(CNetLobbySync, receivedSlotSeq) == 0x4C, "CNetLobbySync::receivedSlotSeq offset");
static_assert(offsetof(CNetLobbySync, slotData) == 0x5C, "CNetLobbySync::slotData offset");
static_assert(sizeof(CNetLobbySync) == 0x264, "CNetLobbySync size");

struct CNetHandler_0053b350 {
    void             *vtable;       // +0x00 (0x0053b350, base 0x0053b120)
    uint32_t          unk_04;       // +0x04
    uint32_t          unk_08;       // +0x08
    uint32_t          unk_0c;       // +0x0C
    CDynArray        *pArray;       // +0x10
    uint32_t          nextTickTime; // +0x14
};
static_assert(offsetof(CNetHandler_0053b350, vtable) == 0x00, "CNetHandler_0053b350::vtable offset");
static_assert(offsetof(CNetHandler_0053b350, pArray) == 0x10, "CNetHandler_0053b350::pArray offset");
static_assert(offsetof(CNetHandler_0053b350, nextTickTime) == 0x14, "CNetHandler_0053b350::nextTickTime offset");
static_assert(sizeof(CNetHandler_0053b350) == 0x18, "CNetHandler_0053b350 size");

// ---- Undefine Existing RE_FUNC Macros ----
#undef NetSend_PlayerSlotState_0D
#undef CNetPlayerStateSync_SendPlayerString_39
#undef CNetPlayerStateSync_PopUpdatedPlayerString
#undef CNetLobbySync_SendSetting_37
#undef CNetLobbySync_SendSlotData_38
#undef CNetLobbySync_PopUpdatedSetting_37
#undef CNetLobbySync_PopUpdatedSlotData_38
#undef CNetHandler_0053b350_VectorDeletingDtor
#undef NetSendOp0D
#undef NetSend_BroadcastOpcode_45
#undef NetSend_ClientKeepAlivePing_01
#undef NetSend_HostKeepAliveBroadcast_01
#undef NetSend_PeerOpcode_3A
#undef NetSend_TransformUpdate_08
#undef CNetTransformPacket_CopyFromWire
#undef CNetTransformBST_InsertNodeByTimestamp
#undef CNetTransformList_FindBySubIndex
#undef CFreeListPool_Alloc_0x20_ZeroOffset10
#undef CFreeListPool_Alloc_0x7C_TransformNode
#undef CHashTable_InsertTransformQueue
#undef CNetTransformNode_InitBSTLinks

// ============================================================================
// Part A: M117a functions (0x0040adf0..0x0040bbc0)
// ============================================================================

// 0x0040adf0: __thiscall(void *transport, uint8_t slot, const char *str), RET 0xc.
// Broadcasts unreliable sequenced player string via opcode 0x39.
// Note: caller passes EDX in some call sites but 0040adf6 overwrites EDX immediately;
// canonical ABI is thiscall RET 0xc.
void __attribute__((thiscall)) CNetPlayerStateSync_SendPlayerString_39(
    CNetPlayerStateSync *thisPtr, void *transport, uint8_t slot, const char *str)
{
    uint32_t peerMask;
    NetPlayerStringPacket39 pkt;

    uint32_t seq = thisPtr->localSeq + 1;
    thisPtr->localSeq = seq;
    pkt.seq = seq;
    pkt.slot = slot;

    size_t copyLen = strlen(str) + 1;
    memcpy(pkt.str, str, copyLen);

    uint32_t payloadSize = (uint32_t)strlen(pkt.str) + 6;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x39];
    CNetTransport_SendPacketByPeerMask(transport, &peerMask, wireOp, &pkt, payloadSize, 0, 0);
}
RE_REPLACE_SIG(0x0040adf0, CNetPlayerStateSync_SendPlayerString_39, "src/game/net_sync.cpp", "81ec0c0100");

// 0x0040aea0: __thiscall(int slot, char *outStr), RET 0x8. Copies player string for slot out if a sequence number is present.
int __attribute__((thiscall)) CNetPlayerStateSync_PopUpdatedPlayerString(CNetPlayerStateSync *thisPtr, int slot, char *outStr)
{
    if (thisPtr->receivedSeq[slot] == 0) {
        return 0;
    }

    const char *src = thisPtr->playerStrings[slot];
    size_t copyLen = strlen(src) + 1;
    memcpy(outStr, src, copyLen);

    thisPtr->ackedSeq[slot] = thisPtr->receivedSeq[slot];
    return 1;
}
RE_REPLACE_SIG(0x0040aea0, CNetPlayerStateSync_PopUpdatedPlayerString, "src/game/net_sync.cpp", "538b5c2408");

// 0x0040b220: __thiscall(void *transport, NetLobbySettingPacket37 *pkt), RET 0x8. Broadcasts 12-byte lobby setting packet via opcode 0x37.
void __attribute__((thiscall)) CNetLobbySync_SendSetting_37(CNetLobbySync *thisPtr, void *transport, NetLobbySettingPacket37 *pkt)
{
    uint32_t seq = thisPtr->localSettingSeq + 1;
    thisPtr->localSettingSeq = seq;
    pkt->seq = seq;

    if (pkt->reliable == 0) {
        if (g_bNetOpcodeTableInit_573d38 == 0) {
            NetOpcodeTable_Initialize();
        }
        uint32_t peerMask = g_5745b8;
        uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x37];
        CNetTransport_SendPacketByPeerMask(transport, &peerMask, wireOp, pkt, 0x0c, 0, 0);
    } else {
        if (g_bNetOpcodeTableInit_573d38 == 0) {
            NetOpcodeTable_Initialize();
        }
        uint32_t peerMask = g_5745b8;
        uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x37];
        CNetTransport_SendPacketByPeerMask(transport, &peerMask, wireOp, pkt, 0x0c, 1, 0);
    }
}
RE_REPLACE_SIG(0x0040b220, CNetLobbySync_SendSetting_37, "src/game/net_sync.cpp", "8b5110568b");

// 0x0040b2b0: __thiscall(void *transport, uint8_t slot, NetLobbySlotPacket38 *pkt), RET 0xc. Broadcasts 130-byte slot config packet via opcode 0x38.
void __attribute__((thiscall)) CNetLobbySync_SendSlotData_38(CNetLobbySync *thisPtr, void *transport, uint8_t slot, NetLobbySlotPacket38 *pkt)
{
    uint32_t seq = thisPtr->localSlotSeq + 1;
    thisPtr->localSlotSeq = seq;
    pkt->seq = seq;
    pkt->slot = slot;

    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    uint32_t peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x38];
    CNetTransport_SendPacketByPeerMask(transport, &peerMask, wireOp, pkt, 0x82, 0, 0);
}
RE_REPLACE_SIG(0x0040b2b0, CNetLobbySync_SendSlotData_38, "src/game/net_sync.cpp", "8b51288a44");

// 0x0040b310: __thiscall(uint32_t *outSetting), RET 0x4. Copies received 12-byte lobby setting out if present.
int __attribute__((thiscall)) CNetLobbySync_PopUpdatedSetting_37(CNetLobbySync *thisPtr, uint32_t *outSetting)
{
    if (thisPtr->receivedSettingSeq == 0) {
        return 0;
    }

    outSetting[0] = thisPtr->settingData[0];
    outSetting[1] = thisPtr->settingData[1];
    outSetting[2] = thisPtr->settingData[2];
    thisPtr->ackedSettingSeq = thisPtr->receivedSettingSeq;
    return 1;
}
RE_REPLACE_SIG(0x0040b310, CNetLobbySync_PopUpdatedSetting_37, "src/game/net_sync.cpp", "8b411885c0");

// 0x0040b350: __thiscall(int slot, void *outSlotData), RET 0x8. Copies received 130-byte slot config out if present.
int __attribute__((thiscall)) CNetLobbySync_PopUpdatedSlotData_38(CNetLobbySync *thisPtr, int slot, void *outSlotData)
{
    if (thisPtr->receivedSlotSeq[slot] == 0) {
        return 0;
    }

    memcpy(outSlotData, thisPtr->slotData[slot], 0x82);
    thisPtr->ackedSlotSeq[slot] = thisPtr->receivedSlotSeq[slot];
    return 1;
}
RE_REPLACE_SIG(0x0040b350, CNetLobbySync_PopUpdatedSlotData_38, "src/game/net_sync.cpp", "8b5424048b");

// 0x0040b7a0: __thiscall(uint32_t flags), RET 0x4. Scalar/vector deleting destructor for CNetHandler_0053b350.
CNetHandler_0053b350 * __attribute__((thiscall)) CNetHandler_0053b350_VectorDeletingDtor(CNetHandler_0053b350 *thisPtr, uint32_t flags)
{
    CDynArray *pArr = thisPtr->pArray;
    thisPtr->vtable = reinterpret_cast<void *>(0x0053b350);
    if (pArr != NULL) {
        if (pArr->pData != NULL) {
            Mem_Free(pArr->pData);
        }
        Mem_Free(pArr);
    }
    thisPtr->vtable = reinterpret_cast<void *>(0x0053b120);
    if ((flags & 1) != 0) {
        Mem_Free(thisPtr);
    }
    return thisPtr;
}
RE_REPLACE_SIG(0x0040b7a0, CNetHandler_0053b350_VectorDeletingDtor, "src/game/net_sync.cpp", "568bf1578b");

// 0x0040bbc0: __fastcall(void *transport, const void *payload), RET 0. Broadcasts 12-byte reliable jumpgate state packet via opcode 0x0D.
void __fastcall NetSendOp0D(void *transport, const void *payload)
{
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    uint32_t peerMask = g_5745b8;
    uint8_t wireOp = g_abyWireOpcodeTable_573d3c[0x0d];
    CNetTransport_SendPacketByPeerMask(transport, &peerMask, wireOp, payload, 0x0c, 1, 0);
}
RE_REPLACE_SIG(0x0040bbc0, NetSendOp0D, "src/game/net_sync.cpp", "51a1383d57");

// ============================================================================
// Part B: M117b functions (0x0040be30..0x0040c7a0)
// ============================================================================

// 0x0040be30: __fastcall(void *this_ptr, const void *payload), RET 0. Broadcasts a 13-byte reliable packet via logical opcode 0x45.
void __fastcall NetSend_BroadcastOpcode_45(void *this_ptr, const void *payload)
{
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    uint32_t peer_mask = g_5745b8;
    uint8_t wire_opcode = g_abyWireOpcodeTable_573d3c[0x45];
    CNetTransport_SendPacketByPeerMask(this_ptr, &peer_mask, wire_opcode, payload, 0x0D, 1, 0);
}
RE_REPLACE_SIG(0x0040be30, NetSend_BroadcastOpcode_45, "src/game/net_sync.cpp", "51a1383d57");

// 0x0040c060: __thiscall(void *this_ptr), RET 0. Sends a 1-byte unreliable keep-alive ping to host via logical opcode 0x01.
void __attribute__((thiscall)) NetSend_ClientKeepAlivePing_01(void *this_ptr)
{
    uint32_t peer_mask = kNetSlotPeerMasks_5422c4[0]; // contents of the slot-0 mask (old g_HostPeerMask, D11)
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    uint8_t wire_opcode = g_abyWireOpcodeTable_573d3c[0x01];
    CNetTransport_SendPacketByPeerMask(this_ptr, &peer_mask, wire_opcode, &g_ClientPingPayload, 1, 0, 0);
}
RE_REPLACE_SIG(0x0040c060, NetSend_ClientKeepAlivePing_01, "src/game/net_sync.cpp", "51a1c42254");

// 0x0040c0a0: __thiscall(void *this_ptr), RET 0. Broadcasts a 1-byte unreliable keep-alive ping from host via logical opcode 0x01.
void __attribute__((thiscall)) NetSend_HostKeepAliveBroadcast_01(void *this_ptr)
{
    uint32_t peer_mask = g_5745bc;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    uint8_t wire_opcode = g_abyWireOpcodeTable_573d3c[0x01];
    CNetTransport_SendPacketByPeerMask(this_ptr, &peer_mask, wire_opcode, &g_HostPingPayload, 1, 0, 0);
}
RE_REPLACE_SIG(0x0040c0a0, NetSend_HostKeepAliveBroadcast_01, "src/game/net_sync.cpp", "51a1bc4557");

// 0x0040c2c0: __fastcall(void *this_ptr, uint32_t player_idx), RET 0. Sends a 4-byte reliable packet containing player_idx to that peer via logical opcode 0x3A.
void __fastcall NetSend_PeerOpcode_3A(void *this_ptr, uint32_t player_idx)
{
    uint32_t payload = player_idx;
    uint32_t peer_mask = (kNetSlotPeerMasks_5422c4)[player_idx * 4];
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    uint8_t wire_opcode = g_abyWireOpcodeTable_573d3c[0x3A];
    CNetTransport_SendPacketByPeerMask(this_ptr, &peer_mask, wire_opcode, &payload, 4, 1, 0);
}
RE_REPLACE_SIG(0x0040c2c0, NetSend_PeerOpcode_3A, "src/game/net_sync.cpp", "83ec088954");

// 0x0040c6d0: __thiscall(TransformQueueNode *this_ptr, const uint8_t *src), RET 0x4. Copies 14-byte transform header and variable payload into node.
void __attribute__((thiscall)) CNetTransformPacket_CopyFromWire(TransformQueueNode *this_ptr, const uint8_t *src)
{
    uint8_t *dst = (uint8_t *)this_ptr;
    dst[0] = src[0];
    dst[1] = src[1];
    *(uint16_t *)(dst + 2) = *(const uint16_t *)(src + 2);
    this_ptr->sequence4 = *(const uint32_t *)(src + 4);
    this_ptr->localTime8 = *(const uint32_t *)(src + 8);
    uint16_t payload_size = *(const uint16_t *)(src + 0x0C);
    this_ptr->pad0c = payload_size;

    const uint32_t *src32 = (const uint32_t *)(src + 0x0E);
    uint32_t *dst32 = (uint32_t *)(dst + 0x0E);
    for (uint32_t dwords = (uint32_t)payload_size >> 2; dwords != 0; --dwords) {
        *dst32++ = *src32++;
    }
    const uint8_t *src8 = (const uint8_t *)src32;
    uint8_t *dst8 = (uint8_t *)dst32;
    for (uint32_t bytes = (uint32_t)payload_size & 3; bytes != 0; --bytes) {
        *dst8++ = *src8++;
    }
}
RE_REPLACE_SIG(0x0040c6d0, CNetTransformPacket_CopyFromWire, "src/game/net_sync.cpp", "8b5424048b");

// 0x0040c720: __fastcall(TransformQueueNode **ppRoot, TransformQueueNode *pNode), RET 0. Inserts transform node into BST ordered by unsigned timestamp (+0x04).
void __fastcall CNetTransformBST_InsertNodeByTimestamp(TransformQueueNode **ppRoot, TransformQueueNode *pNode)
{
    TransformQueueNode *cur = *ppRoot;
    if (cur == nullptr) {
        *ppRoot = pNode;
        return;
    }
    uint32_t ts = pNode->sequence4;
    if (ts < cur->sequence4) {
        while (cur->left70 != nullptr) {
            cur = cur->left70;
            if (ts >= cur->sequence4) {
                break;
            }
        }
    }
    if (ts > cur->sequence4) {
        while (cur->right74 != nullptr) {
            cur = cur->right74;
            if (ts <= cur->sequence4) {
                break;
            }
        }
    }
    if (ts < cur->sequence4) {
        cur->left70 = pNode;
    } else {
        cur->right74 = pNode;
    }
}
RE_REPLACE_SIG(0x0040c720, CNetTransformBST_InsertNodeByTimestamp, "src/game/net_sync.cpp", "8b015685c0");

// 0x0040c770: __thiscall(void *this_ptr, TransformQueueHead *pQueue, uint32_t uSubIndex), RET 0x8. Finds node in linked list (+0x78) matching uSubIndex (+0x01).
TransformQueueNode * __attribute__((thiscall)) CNetTransformList_FindBySubIndex(void *this_ptr, TransformQueueHead *pQueue, uint32_t uSubIndex)
{
    (void)this_ptr;
    TransformQueueNode *cur = pQueue->head4;
    while (cur != nullptr) {
        if (uSubIndex == (uint32_t)(((const uint8_t *)cur)[1])) {
            return cur;
        }
        cur = cur->next78;
    }
    return nullptr;
}
RE_REPLACE_SIG(0x0040c770, CNetTransformList_FindBySubIndex, "src/game/net_sync.cpp", "8b4424048b");

// 0x0040c7a0: __fastcall(void *this_ptr, const uint32_t *pPeerMask, const uint8_t *pPacket), RET 0x4. Sends unreliable entity transform update via logical opcode 0x08.
void __fastcall NetSend_TransformUpdate_08(void *this_ptr, const uint32_t *pPeerMask, const uint8_t *pPacket)
{
    uint32_t packet_len = (uint32_t)pPacket[0x10] + 0x11;
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }
    uint8_t wire_opcode = g_abyWireOpcodeTable_573d3c[0x08];
    CNetTransport_SendPacketByPeerMask(this_ptr, pPeerMask, wire_opcode, pPacket, packet_len, 0, 0);
}
RE_REPLACE_SIG(0x0040c7a0, NetSend_TransformUpdate_08, "src/game/net_sync.cpp", "53558b6c24");

// ============================================================================
// Part C: M117c functions (0x0040c810..0x0040c990)
// ============================================================================

// 0x0040c810: __thiscall(CFreeListPool *this_ptr), RET 0. Allocates a 0x20-byte node from the free-list pool and zeroes offsets +0x10 and +0x14.
TransformQueueHead * __attribute__((thiscall)) CFreeListPool_Alloc_0x20_ZeroOffset10(CFreeListPool *this_ptr)
{
    if (this_ptr->pFreeHead == nullptr) {
        int32_t count = this_ptr->nBlockCount;
        if (count == 0) {
            return nullptr;
        }
        void *block = CRT_malloc((size_t)(count << 5));
        if (block == nullptr) {
            return nullptr;
        }
        if (!CDynArray_InsertAt(this_ptr->pBlockArray, &block, -1)) {
            return nullptr;
        }
        uint8_t *cur = (uint8_t *)block;
        uint8_t *first = (uint8_t *)block;
        uint8_t *last = (uint8_t *)block;
        for (int32_t i = 0; i < count; ++i) {
            if (i == 0) {
                first = cur;
            }
            if (i == count - 1) {
                last = cur;
            }
            uint8_t *next = cur + 0x20;
            *(uint8_t **)cur = next;
            cur = next;
        }
        *(void **)last = this_ptr->pFreeHead;
        this_ptr->pFreeHead = first;
    }

    TransformQueueHead *node = (TransformQueueHead *)this_ptr->pFreeHead;
    this_ptr->pFreeHead = *(void **)node;
    if (node == nullptr) {
        return nullptr;
    }
    node->unk10 = 0;
    node->flag14 = 0;
    return node;
}
RE_REPLACE_SIG(0x0040c810, CFreeListPool_Alloc_0x20_ZeroOffset10, "src/game/net_sync.cpp", "5153558be9");

// 0x0040c8b0: __thiscall(CFreeListPool *this_ptr), RET 0. Allocates a 0x7C-byte SNetTransformNode from the free-list pool and zeroes offsets +0x74 and +0x70.
TransformQueueNode * __attribute__((thiscall)) CFreeListPool_Alloc_0x7C_TransformNode(CFreeListPool *this_ptr)
{
    if (this_ptr->pFreeHead == nullptr) {
        int32_t count = this_ptr->nBlockCount;
        if (count == 0) {
            return nullptr;
        }
        void *block = CRT_malloc((size_t)(((count << 5) - count) << 2));
        if (block == nullptr) {
            return nullptr;
        }
        if (!CDynArray_InsertAt(this_ptr->pBlockArray, &block, -1)) {
            return nullptr;
        }
        uint8_t *cur = (uint8_t *)block;
        uint8_t *first = (uint8_t *)block;
        uint8_t *last = (uint8_t *)block;
        for (int32_t i = 0; i < count; ++i) {
            if (i == 0) {
                first = cur;
            }
            if (i == count - 1) {
                last = cur;
            }
            uint8_t *next = cur + 0x7c;
            *(uint8_t **)cur = next;
            cur = next;
        }
        *(void **)last = this_ptr->pFreeHead;
        this_ptr->pFreeHead = first;
    }

    TransformQueueNode *node = (TransformQueueNode *)this_ptr->pFreeHead;
    this_ptr->pFreeHead = *(void **)node;
    if (node == nullptr) {
        return nullptr;
    }
    node->right74 = nullptr;
    node->left70 = nullptr;
    return node;
}
RE_REPLACE_SIG(0x0040c8b0, CFreeListPool_Alloc_0x7C_TransformNode, "src/game/net_sync.cpp", "5153558be9");

// 0x0040c950: __thiscall(CHashTable *this_ptr, TransformQueueHead *node), RET 0x4.
// Inserts a 0x20-byte transform queue header into the hash table bucket list (next pointer at +0x1C).
int __attribute__((thiscall)) CHashTable_InsertTransformQueue(CHashTable *this_ptr, TransformQueueHead *node)
{
    uint32_t mask = this_ptr->mask;
    uint32_t key = node->netObjectId;
    uint32_t idx;
    if (mask != 0) {
        idx = key & mask;
    } else {
        idx = key % this_ptr->nBuckets;
    }
    node->next1c = (TransformQueueHead *)this_ptr->ppBuckets[idx];
    this_ptr->ppBuckets[idx] = (SHashNode *)node;
    return 1;
}
RE_REPLACE_SIG(0x0040c950, CHashTable_InsertTransformQueue, "src/game/net_sync.cpp", "8b5108568b");

// 0x0040c990: __thiscall(TransformQueueNode *this_ptr), RET 0. Zeroes BST child pointers (+0x74 and +0x70) and returns this.
TransformQueueNode * __attribute__((thiscall)) CNetTransformNode_InitBSTLinks(TransformQueueNode *this_ptr)
{
    this_ptr->right74 = nullptr;
    this_ptr->left70 = nullptr;
    return this_ptr;
}
RE_REPLACE_SIG(0x0040c990, CNetTransformNode_InitBSTLinks, "src/game/net_sync.cpp", "8bc133c989");
