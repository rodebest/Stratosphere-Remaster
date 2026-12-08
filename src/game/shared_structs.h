// Stratosphere rebuild - src/game/shared_structs.h
//
// Milestone H2 (TASKS.md, added 2026-11-11): structs that `check_dup_defs.py --list`
// reports under "A." with `same body` get ONE definition, here. Bodies were moved
// VERBATIM (field names, types, comments-as-metadata and static_asserts unchanged,
// #pragma pack kept where the original copies sat inside a pack(1) region) so the
// generated code is unchanged - gated by `python tools/scripts/dll_hash.py --compare`
// printing "identical" (session 185, 2026-11-13).
//
// Deliberate deviation from the H2 rule "a copy already in a header keeps that header":
// CFogTableManager lived in src/game/sky.h + a per-TU copy in explore_render.cpp, but
// explore_render.cpp must NOT include sky.h - sky.h #defines File_ResolveAssetPath
// (sky.h:402) and CFogTableManager_SetFogParametersIfChanged (sky.h:403) as RE_FUNC
// macros, and explore_render.cpp DEFINES those two as real functions (File_ResolveAssetPath
// at explore_render.cpp:527/631, CFogTableManager_SetFogParametersIfChanged at
// :2305/2318) -> the macros would expand at the definition sites. The definition moved
// here instead; sky.h now includes this header, so every previous sky.h consumer
// (fortress.cpp, d3dapp.cpp, world.cpp, options.cpp, renderqueue.cpp, terrain.cpp,
// sky.cpp, st_sky, st_terrain) still sees the struct.
#pragma once

#include <stdint.h>
#include <stddef.h> // offsetof in the asserts
#include <windows.h>  // H2 session 186: GUID/HINSTANCE/HWND/UINT for CNetConnectionWizard
#include <commctrl.h> // HIMAGELIST for CNetConnectionWizard (+0xE4)

// Forward declarations for pointer members of the structs below. Canonical full
// definitions: CDynArray - src/game/containers.h:28; SNetHandlerEntry -
// src/game/mpsetup.h:288; SSlabBlockArray - src/game/d3dapp.cpp (file-local,
// only pointed to). Tags verified struct-kind in this session (grep of src/).
struct CDynArray;
struct SNetHandlerEntry;
struct SSlabBlockArray;
struct CFortressComponent; // src/game/component.h:354 (struct tag verified session 186)
// The d3dapp.cpp name for SNetHandlerEntry (d3dapp.cpp:51 kept its identical
// typedef; the st_d3dapp.cpp TU previously had its own `CNetPacketHandlerEntry`
// struct, whose only use was this member - it is gone with the mirror).
typedef SNetHandlerEntry CNetPacketHandlerEntry;
// d3dapp.cpp:412 / st_d3dapp.cpp:81 typedef (both TUs kept their identical copy;
// redefining a typedef with the same type is legal C++).
typedef void (__fastcall *NetErrorCallbackFn)(const char *pszText, UINT uType);

// ---------------------------------------------------------------------------
// CBitStream - the bitstream object of the pair 0x0041e630 / 0x0041e970
// (0x0041e7c0 ctor, 0x0041e850 bit I/O, 0x0041e930 scalar deleting destructor).
// Moved from src/game/d3dapp.cpp (per-TU mirror in src/selftest/st_d3dapp.cpp).
// CBitStream is 0x1c B; the CBitStreamBuffer derived object is 0x24 B - exactly
// the SUB ESP,0x24 frame of 0x0041e630 (sig 83ec24..) and part of the SUB
// ESP,0x34 frame of 0x0041e970 (sig 83ec34..). Vtable constants seen at the call
// sites: 0x0053b734 (CBitStream), 0x0053b730/0x0053b738 (buffer views),
// 0x0053b72c (base view).
struct CBitStream {
    const void *vtable;           // +0x00
    uint8_t    *pBuffer;          // +0x04
    int32_t     nTotalBufferBits; // +0x08
    int32_t     nBitOffset;       // +0x0c
    int32_t     nMaxBits;         // +0x10
    int32_t     nBitLength;       // +0x14
    int32_t     nBitCursor;       // +0x18
};
static_assert(sizeof(CBitStream) == 0x1c, "sizeof(CBitStream)");
static_assert(offsetof(CBitStream, vtable) == 0x00, "CBitStream::vtable");
static_assert(offsetof(CBitStream, pBuffer) == 0x04, "CBitStream::pBuffer");
static_assert(offsetof(CBitStream, nTotalBufferBits) == 0x08, "CBitStream::nTotalBufferBits");
static_assert(offsetof(CBitStream, nBitOffset) == 0x0c, "CBitStream::nBitOffset");
static_assert(offsetof(CBitStream, nMaxBits) == 0x10, "CBitStream::nMaxBits");
static_assert(offsetof(CBitStream, nBitLength) == 0x14, "CBitStream::nBitLength");
static_assert(offsetof(CBitStream, nBitCursor) == 0x18, "CBitStream::nBitCursor");

// ---------------------------------------------------------------------------
// CFogTableManager - the global fog-state object at 0x005be600. Offsets from the
// loads/stores in 0x004d5200 ([EBP]=fogMode, +0x14 isHardwareFog, +0x24 fogEnd)
// and 0x004d5460/0x004d56a0 (exec-buffer pair at +0x34/+0x38, written to 0).
// +0x04..+0x30 and the 96-entry table at +0x40 named when CFogTableManager_
// SetFogParametersIfChanged/RebuildFogTable/InitDeviceFogCaps (0x004d4e30/
// 0x004d4e70/0x004d4fe0) landed in I45 chunk P062b (session 230, 2026-11-02,
// differential self-tested). The dwords at 0x005be62c/+0x2c and
// 0x005be630/+0x30 are ProjectShadowVerticesToTerrain's g_ShadowDistBase /
// g_ShadowDistScale (004d200e, explore_render.cpp), and g_ShadowRamp
// 0x005be640 == this object's +0x40 fog colour table (96 grey-ARGB dwords).
// Moved from src/game/sky.h (per-TU copy in explore_render.cpp); see the header
// note above why it does not stay in sky.h.
struct CFogTableManager {
    int32_t fogMode;                     // +0x00 (0 none, 1 ?, 2 fog-on paths)
    int32_t init_caps_p3_zero;           // +0x04 (InitDeviceFogCaps: param_3 == 0)
    int32_t unk_08;                      // +0x08 (copy of hw_fog_param4)
    int32_t hw_fog_param4;               // +0x0c (InitDeviceFogCaps param_4)
    int32_t hw_table_fog;                // +0x10 (dpcTriCaps.dwRasterCaps bit 8)
    int32_t isHardwareFog;               // +0x14 (copy of hw_table_fog; sky.cpp name)
    int32_t hw_vertex_fog;               // +0x18 (dpcTriCaps.dwRasterCaps bit 7)
    int32_t table_fog_ok;                // +0x1c (mode 2 and +0x10 == 0 and +0x18 == 0)
    int32_t vertex_fog_flag;             // +0x20 (set when bit 7 is present)
    float fogEnd;                        // +0x24
    float fogStart;                      // +0x28
    float start_sq;                      // +0x2c (fogStart * fogStart; g_ShadowDistBase)
    float range_term;                    // +0x30 (K/(end^2-start^2), K=[0x0053d348]; g_ShadowDistScale)
    void *execBufEnable;                 // +0x34 IDirect3DExecuteBuffer* (software fog on)
    void *execBufDisable;                // +0x38 IDirect3DExecuteBuffer* (software fog off)
    uint32_t unk_3c;                     // +0x3c
    uint32_t table[96];                  // +0x40 grey-ARGB fog lookup (0x004d4e70; g_ShadowRamp)
};
static_assert(offsetof(CFogTableManager, fogMode) == 0x00, "CFogTableManager::fogMode");
static_assert(offsetof(CFogTableManager, init_caps_p3_zero) == 0x04, "CFogTableManager::init_caps_p3_zero");
static_assert(offsetof(CFogTableManager, unk_08) == 0x08, "CFogTableManager::unk_08");
static_assert(offsetof(CFogTableManager, hw_fog_param4) == 0x0c, "CFogTableManager::hw_fog_param4");
static_assert(offsetof(CFogTableManager, hw_table_fog) == 0x10, "CFogTableManager::hw_table_fog");
static_assert(offsetof(CFogTableManager, isHardwareFog) == 0x14, "CFogTableManager::isHardwareFog");
static_assert(offsetof(CFogTableManager, hw_vertex_fog) == 0x18, "CFogTableManager::hw_vertex_fog");
static_assert(offsetof(CFogTableManager, table_fog_ok) == 0x1c, "CFogTableManager::table_fog_ok");
static_assert(offsetof(CFogTableManager, vertex_fog_flag) == 0x20, "CFogTableManager::vertex_fog_flag");
static_assert(offsetof(CFogTableManager, fogEnd) == 0x24, "CFogTableManager::fogEnd");
static_assert(offsetof(CFogTableManager, fogStart) == 0x28, "CFogTableManager::fogStart");
static_assert(offsetof(CFogTableManager, start_sq) == 0x2c, "CFogTableManager::start_sq");
static_assert(offsetof(CFogTableManager, range_term) == 0x30, "CFogTableManager::range_term");
static_assert(offsetof(CFogTableManager, execBufEnable) == 0x34, "CFogTableManager::execBufEnable");
static_assert(offsetof(CFogTableManager, execBufDisable) == 0x38, "CFogTableManager::execBufDisable");
static_assert(offsetof(CFogTableManager, table) == 0x40, "CFogTableManager::table");
// no sizeof() claim: only the range 0x00..0x1c0 was seen touched by rebuilt code

// ---------------------------------------------------------------------------
// CMaterialAssetRe - material list node (0x14), head g_pMaterialAssetList_5bdd78.
// Moved from src/game/explore.cpp; identical per-TU copies were in
// explore_render.cpp and world.cpp (globals.h:35 forward-declares the tag).
// Layout matches src/game/texture_asset.cpp:18-21 (material {name, dword/dword,
// material, next}); node insert 004a7993/004a79a3 (explore.cpp).
struct CMaterialAssetRe {             // 0x14; material node
    char      *name;                  // +0x00 heap string
    uint32_t   unk04;                 // +0x04
    uint32_t   hMaterial;             // +0x08 D3DMATERIALHANDLE (GetHandle out)
    void      *pD3DMaterial;          // +0x0c IDirect3DMaterial* (CreateMaterial out)
    CMaterialAssetRe *next;           // +0x10
};
static_assert(sizeof(CMaterialAssetRe) == 0x14, "CMaterialAssetRe");
static_assert(offsetof(CMaterialAssetRe, name) == 0x00, "CMaterialAssetRe::name");
static_assert(offsetof(CMaterialAssetRe, next) == 0x10, "CMaterialAssetRe::next");

// ---------------------------------------------------------------------------
// CNetChatManager - chat manager (0xAC bytes), M113 (I62 chunk 3). Init 0x00403f40 /
// FormatAndDisplayChat 0x00403f70 take it in ECX. Field names from the P113e reply;
// only +0xA0..+0xA8 are written by Init (asm-checked at 0x00403f40: MOV EAX,ECX /
// XOR ECX,ECX / MOV [EAX+0xa0],ECX / MOV imm [EAX+0xa4]).
// Moved from src/game/net_sync.cpp (per-TU mirror in src/selftest/st_net_sync.cpp).
struct CNetChatManager {
    char    chatBuffer[160];  // +0x00..+0x9F
    int32_t bIsTyping;        // +0xA0
    int32_t bEnabled;         // +0xA4
    int32_t nTargetMode;      // +0xA8
};
static_assert(sizeof(CNetChatManager) == 0xAC, "CNetChatManager size");
static_assert(offsetof(CNetChatManager, bIsTyping) == 0xA0, "CNetChatManager::bIsTyping");
static_assert(offsetof(CNetChatManager, bEnabled) == 0xA4, "CNetChatManager::bEnabled");
static_assert(offsetof(CNetChatManager, nTargetMode) == 0xA8, "CNetChatManager::nTargetMode");

// ---------------------------------------------------------------------------
// M118 command queue (I66 chunk 2, P118d/P118e): intrusive free-list nodes of
// 0x18 bytes, an active singly-linked list at +0x10/+0x14, +0x1c freeList /
// +0x20 growCount the same raw-pool pair as chunk 1's CFreeListPool_Alloc_0x7C_Raw
// (0x0040e0f0 is the grow for this 0x18-byte node size), and +0x24 a slab vector
// over the blocks the grow allocated. Vtables: derived 0x0053b4d0, base 0x0053b120
// (0x0040dde0 stores both). Owning-object layout beyond this view comes with M118d.
// Moved from src/game/net_sync.cpp (inside its #pragma pack(push,1) region there;
// per-TU mirrors in src/selftest/st_net_sync.cpp used the same pack(1) pair, which
// moves here with the structs).
#pragma pack(push, 1)
struct NetCommandNode {
    uint32_t        data[5];  // +0x00 the 0x14-byte command payload
    NetCommandNode *next;     // +0x14 (+0x00 doubles as the free-list link)
};
static_assert(sizeof(NetCommandNode) == 0x18, "NetCommandNode size");
static_assert(offsetof(NetCommandNode, next) == 0x14, "NetCommandNode::next");

struct NetSlabVector {
    void   **blocks;   // +0x00
    int32_t  count;    // +0x04
    int32_t  unk_08;   // +0x08
    int32_t  capacity; // +0x0c
    int32_t  growStep; // +0x10
    int32_t  unk_14;   // +0x14
};
static_assert(sizeof(NetSlabVector) == 0x18, "NetSlabVector size");
static_assert(offsetof(NetSlabVector, count) == 0x4, "NetSlabVector::count");

struct CNetCommandQueue {
    void            *vtable;   // +0x00
    uint32_t         unk_04;   // +0x04
    uint32_t         unk_08;   // +0x08
    uint32_t         unk_0c;   // +0x0c
    NetCommandNode  *head;     // +0x10
    NetCommandNode  *tail;     // +0x14
    int32_t          count;    // +0x18
    NetCommandNode  *freeList; // +0x1c
    int32_t          growCount;// +0x20
    NetSlabVector   *slabs;    // +0x24
};
static_assert(sizeof(CNetCommandQueue) == 0x28, "CNetCommandQueue size");
static_assert(offsetof(CNetCommandQueue, head) == 0x10, "CNetCommandQueue::head");
static_assert(offsetof(CNetCommandQueue, tail) == 0x14, "CNetCommandQueue::tail");
static_assert(offsetof(CNetCommandQueue, count) == 0x18, "CNetCommandQueue::count");
static_assert(offsetof(CNetCommandQueue, freeList) == 0x1c, "CNetCommandQueue::freeList");
static_assert(offsetof(CNetCommandQueue, growCount) == 0x20, "CNetCommandQueue::growCount");
static_assert(offsetof(CNetCommandQueue, slabs) == 0x24, "CNetCommandQueue::slabs");
#pragma pack(pop)

// ---------------------------------------------------------------------------
// CNetSessionGlobal - net session facade behind [0x00574644]. ASM-checked (M112)
// at 0x0040231d/8f, 0x00402378/8f, 0x00402443/56, 0x004024ed/f3: the M112 send
// functions use the +0x00 dword ([[0x00574644]]) as the transport for 0x00414650
// / the ECX of 0x004081d0.
// Naming flag for the merge: globals.h:635 has g_NetSession_574644 (void*),
// mpsetup.cpp:50 g_pNetWorldSyncManager_574644.
// REFUTED (I62/M113): the P112d_prep "+0x50 playerShift on this facade" guess is
// wrong. The per-peer shift is a dword of the TRANSPORT object - MOV ECX,[ESI+0x50]
// with ESI = [[0x00574644]] at 0x00402b18 (0x00402ab0), 0x00402db0 (0x00402d60),
// 0x00402e57 (0x00402df0) and 0x00402a84 (0x004029f0, M112). Nothing in net_sync.cpp
// reads facade +0x50.
// Moved from src/game/net_sync.cpp (per-TU mirror in src/selftest/st_net_sync.cpp).
struct CNetSessionGlobal {
    void *pTransport;     // +0x00 = [[0x00574644]] (the transport object)
    uint8_t pad_04[0x4C];
    uint32_t field_50;    // +0x50: NOT the peer shift (that is at transport+0x50)
};
static_assert(sizeof(CNetSessionGlobal) == 0x54, "CNetSessionGlobal size");
static_assert(offsetof(CNetSessionGlobal, pTransport) == 0x00, "CNetSessionGlobal::pTransport");

// ---------------------------------------------------------------------------
// CNetTransformHistory - the 0x4c-byte transform/interpolation history at entity
// +0x4734 (CGameEntityNetTail field interp4734). Offsets corroborated (M115) by
// the CGameEntity_TraverseTransformBSTInOrder (0x00406b80) /
// CNetTransformHistory_PushSample (0x00406ad0) decomp in decomp/strat_all.asm
// (shift of 5 sample dwords +0x14..0x24 -> +0x00..0x10) and by the loads/stores
// in the asm of
// 0x00406660.
// Moved from src/game/net_sync.cpp (per-TU mirror in src/selftest/st_net_sync.cpp).
struct CNetTransformHistory {
    float    x0;              // +0x00 (0x4734)
    float    y0;              // +0x04 (0x4738)
    float    yaw0;            // +0x08 (0x473c)
    uint32_t time0;           // +0x0c (0x4740)
    uint32_t localTime0;      // +0x10 (0x4744)
    float    x1;              // +0x14 (0x4748)
    float    y1;              // +0x18 (0x474c)
    float    yaw1;            // +0x1c (0x4750)
    uint32_t time1;           // +0x20 (0x4754)
    uint32_t localTime1;      // +0x24 (0x4758)
    int32_t  historyCount;    // +0x28 (0x475c)
    float    clockOffsetAvg;  // +0x2c (0x4760)
    float    clockOffsetCount;// +0x30 (0x4764)
    int32_t  interpInit;      // +0x34 (0x4768)
    float    invDeltaTime;    // +0x38 (0x476c)
    float    deltaX;          // +0x3c (0x4770)
    float    deltaY;          // +0x40 (0x4774)
    float    deltaYaw;        // +0x44 (0x4778)
    float    interpStartTime; // +0x48 (0x477c)
};
static_assert(sizeof(CNetTransformHistory) == 0x4c, "CNetTransformHistory size");
static_assert(offsetof(CNetTransformHistory, historyCount) == 0x28, "historyCount");
static_assert(offsetof(CNetTransformHistory, interpInit) == 0x34, "interpInit");
static_assert(offsetof(CNetTransformHistory, invDeltaTime) == 0x38, "invDeltaTime");
static_assert(offsetof(CNetTransformHistory, interpStartTime) == 0x48, "interpStartTime");

// ---------------------------------------------------------------------------
// TransformQueueNode - received-transform node (0x7c bytes): queued transform
// sample + BST links. Layout corroborated (M115):
// CNetTransformBST_FreeSubtreeToPool (0x00406a90) recurses on +0x70/+0x74,
// CGameEntity_TraverseTransformBSTInOrder (0x00406b80) walks +0x74 and reads
// +0x04/+0x08/+0x0e/+0x12/+0x16, CHashTable_FindTransformQueueByNetId
// (0x004070f0) chains heads at +0x1c.
// The float fields are deliberately unaligned (0x0e/0x12/0x16) - the exe does
// unaligned FLDs there (Ghidra decomp of
// CGameEntity_TraverseTransformBSTInOrder reads them as u32 slots 0x0e+). The
// #pragma pack(push,1)/pack(pop) pair of the net_sync.cpp copy
// (and of the st_net_sync.cpp mirror) moves here with the struct.
// Moved from src/game/net_sync.cpp.
#pragma pack(push, 1)
struct TransformQueueNode {
    uint32_t            nextFreeOrFlags4;  // +0x00 (free-list next; byte +0x01 is flag1)
    uint32_t            sequence4;         // +0x04
    uint32_t            localTime8;        // +0x08
    uint16_t            pad0c;             // +0x0c
    float               x;                 // +0x0e
    float               y;                 // +0x12
    float               z;                 // +0x16
    uint32_t            val1a;             // +0x1a (velocity x? - entity +0x23c)
    uint32_t            val1e;             // +0x1e (entity +0x240)
    uint32_t            val22;             // +0x22 (entity +0x224)
    uint32_t            val26;             // +0x26 (entity +0x228)
    uint32_t            val2a;             // +0x2a (entity +0x244)
    uint32_t            val2e;             // +0x2e (entity +0x220)
    uint32_t            val32;             // +0x32 (entity +0x42c)
    uint32_t            val36;             // +0x36 (entity +0x430)
    uint8_t             val3a;             // +0x3a (entity +0x2e0 mask 0x1f, +0x10 >>5)
    uint8_t             pad3b[0x35];       // +0x3b..0x6f
    TransformQueueNode *left70;            // +0x70
    TransformQueueNode *right74;           // +0x74
    TransformQueueNode *next78;            // +0x78 (queue order)
};
#pragma pack(pop)
static_assert(sizeof(TransformQueueNode) == 0x7c, "TransformQueueNode size");
static_assert(offsetof(TransformQueueNode, nextFreeOrFlags4) == 0x00, "nextFreeOrFlags4");
static_assert(offsetof(TransformQueueNode, sequence4) == 0x04, "sequence4");
static_assert(offsetof(TransformQueueNode, x) == 0x0e, "x");
static_assert(offsetof(TransformQueueNode, left70) == 0x70, "left70");
static_assert(offsetof(TransformQueueNode, next78) == 0x78, "next78");

// ---------------------------------------------------------------------------
// TransformQueueHead - per-entity transform queue head, kept in the 0x1c-byte
// hash table of the client object ((facade+0x04)+0x1c;
// CHashTable_FindTransformQueueByNetId (0x004070f0) decomp:
// header {nBuckets +0, ppBuckets +4, mask +8}, chain walk at node+0x1c).
// Moved from src/game/net_sync.cpp (per-TU mirror in src/selftest/st_net_sync.cpp).
struct TransformQueueHead {
    uint32_t          netObjectId;  // +0x00
    TransformQueueNode *head4;      // +0x04
    uint32_t          field8;       // +0x08 (set from (client+0)*0x24 per node)
    uint32_t          unk0c;        // +0x0c
    uint32_t          unk10;        // +0x10
    uint32_t          flag14;       // +0x14 (1 = skip / in use)
    TransformQueueNode *curNode18;  // +0x18
    TransformQueueHead *next1c;     // +0x1c
};
static_assert(sizeof(TransformQueueHead) == 0x20, "TransformQueueHead size");
static_assert(offsetof(TransformQueueHead, flag14) == 0x14, "flag14");
static_assert(offsetof(TransformQueueHead, curNode18) == 0x18, "curNode18");
static_assert(offsetof(TransformQueueHead, next1c) == 0x1c, "next1c");

// ---------------------------------------------------------------------------
// DirectPlay / net-lobby group (H2 session 186): moved VERBATIM from
// src/game/d3dapp.cpp (per-TU mirrors without the static_asserts in
// src/selftest/st_d3dapp.cpp). DPGameSessionList / CNetProviderFactory /
// DPProviderRecord / CNetConnectionWizard / CNetLobbyStateMachine /
// SNetPacketNode (its pack(1) pair moves with it) / CNetMessageQueueEntry /
// CNetMessageQueueMap / CNetComponentParam (pack(1) pair) / D3DAppDeviceDesc.

// DPGameSessionList - session-list wrapper over a CDynArray of CNetSessionDesc*.
struct DPGameSessionList {
    CDynArray *pArray; // +0x00
    int bOwnsElements; // +0x04
};
static_assert(sizeof(DPGameSessionList) == 0x08, "DPGameSessionList size");
static_assert(offsetof(DPGameSessionList, pArray) == 0x00, "DPGameSessionList::pArray");
static_assert(offsetof(DPGameSessionList, bOwnsElements) == 0x04, "DPGameSessionList::bOwnsElements");

// CNetProviderFactory - the DirectPlay lobby/factory object (m_pDPlay = IDirectPlay8*).
struct CNetProviderFactory {
    void *vtable;                              // +0x00
    void *m_pDPlay;                            // +0x04
    uint32_t m_unk08;                          // +0x08
    CNetPacketHandlerEntry *m_pCustomHandlers; // +0x0c
    int m_nCustomHandlers;                     // +0x10
};
static_assert(sizeof(CNetProviderFactory) == 0x14, "CNetProviderFactory size");
static_assert(offsetof(CNetProviderFactory, vtable) == 0x00, "CNetProviderFactory::vtable");
static_assert(offsetof(CNetProviderFactory, m_pDPlay) == 0x04, "CNetProviderFactory::m_pDPlay");
static_assert(offsetof(CNetProviderFactory, m_unk08) == 0x08, "CNetProviderFactory::m_unk08");
static_assert(offsetof(CNetProviderFactory, m_pCustomHandlers) == 0x0c, "CNetProviderFactory::m_pCustomHandlers");
static_assert(offsetof(CNetProviderFactory, m_nCustomHandlers) == 0x10, "CNetProviderFactory::m_nCustomHandlers");

// DPProviderRecord - one enumerated DirectPlay provider (GUID + name).
struct DPProviderRecord {
    GUID guid;         // +0x00
    char szName[64];   // +0x10
};
static_assert(sizeof(DPProviderRecord) == 0x50, "DPProviderRecord size");
static_assert(offsetof(DPProviderRecord, guid) == 0x00, "DPProviderRecord guid offset");
static_assert(offsetof(DPProviderRecord, szName) == 0x10, "DPProviderRecord szName offset");

// CNetConnectionWizard - the join/create-session wizard object (0x1f8).
struct CNetConnectionWizard {
    void *vtable;                           // +0x00
    CNetProviderFactory *m_pLobby;          // +0x04
    void *m_pResultSession;                 // +0x08
    GUID m_guidApplication;                 // +0x0C
    int m_bJoinOnly;                        // +0x1C
    int m_nMaxPlayers;                      // +0x20
    char m_szPlayerName[64];                // +0x24
    uint32_t m_dwSessionFlags;              // +0x64
    void *m_pRegKey;                        // +0x68
    NetErrorCallbackFn m_pfnErrorCallback;  // +0x6C
    CDynArray *m_pProviderArray;            // +0x70
    DPProviderRecord m_selectedProvider;    // +0x74
    int m_bIsIPXorTCP;                      // +0xC4
    int m_bCancelRequested;                 // +0xC8
    DPGameSessionList *m_pSessionList;      // +0xCC
    DPGameSessionList *m_pNewSessionList;   // +0xD0
    int m_bEnumComplete;                    // +0xD4
    int m_bEnumInProgress;                  // +0xD8
    HINSTANCE m_hInstance;                  // +0xDC
    HWND *m_ppTreeView;                     // +0xE0
    HIMAGELIST *m_ppImageList;              // +0xE4
    int m_iOpenGameIcon;                    // +0xE8
    int m_iClosedGameIcon;                  // +0xEC
    int m_iPlayerIcon;                      // +0xF0
    int m_nSavedSelectionIndex;             // +0xF4
    char m_szSavedItemText[128];            // +0xF8
    char m_szSavedParentText[128];          // +0x178
};
static_assert(sizeof(CNetConnectionWizard) == 0x1f8, "CNetConnectionWizard size");
static_assert(offsetof(CNetConnectionWizard, vtable) == 0x00, "vtable offset");
static_assert(offsetof(CNetConnectionWizard, m_pLobby) == 0x04, "m_pLobby offset");
static_assert(offsetof(CNetConnectionWizard, m_pResultSession) == 0x08, "m_pResultSession offset");
static_assert(offsetof(CNetConnectionWizard, m_guidApplication) == 0x0c, "m_guidApplication offset");
static_assert(offsetof(CNetConnectionWizard, m_bJoinOnly) == 0x1c, "m_bJoinOnly offset");
static_assert(offsetof(CNetConnectionWizard, m_nMaxPlayers) == 0x20, "m_nMaxPlayers offset");
static_assert(offsetof(CNetConnectionWizard, m_szPlayerName) == 0x24, "m_szPlayerName offset");
static_assert(offsetof(CNetConnectionWizard, m_dwSessionFlags) == 0x64, "m_dwSessionFlags offset");
static_assert(offsetof(CNetConnectionWizard, m_pRegKey) == 0x68, "m_pRegKey offset");
static_assert(offsetof(CNetConnectionWizard, m_pfnErrorCallback) == 0x6c, "m_pfnErrorCallback offset");
static_assert(offsetof(CNetConnectionWizard, m_pProviderArray) == 0x70, "m_pProviderArray offset");
static_assert(offsetof(CNetConnectionWizard, m_selectedProvider) == 0x74, "m_selectedProvider offset");
static_assert(offsetof(CNetConnectionWizard, m_bIsIPXorTCP) == 0xc4, "m_bIsIPXorTCP offset");
static_assert(offsetof(CNetConnectionWizard, m_bCancelRequested) == 0xc8, "m_bCancelRequested offset");
static_assert(offsetof(CNetConnectionWizard, m_pSessionList) == 0xcc, "m_pSessionList offset");
static_assert(offsetof(CNetConnectionWizard, m_pNewSessionList) == 0xd0, "m_pNewSessionList offset");
static_assert(offsetof(CNetConnectionWizard, m_bEnumComplete) == 0xd4, "m_bEnumComplete offset");
static_assert(offsetof(CNetConnectionWizard, m_bEnumInProgress) == 0xd8, "m_bEnumInProgress offset");
static_assert(offsetof(CNetConnectionWizard, m_hInstance) == 0xdc, "m_hInstance offset");
static_assert(offsetof(CNetConnectionWizard, m_ppTreeView) == 0xe0, "m_ppTreeView offset");
static_assert(offsetof(CNetConnectionWizard, m_ppImageList) == 0xe4, "m_ppImageList offset");

// CNetLobbyStateMachine - lobby state byte + pending-wizard flag.
struct CNetLobbyStateMachine {
    uint8_t uState;             // +0x00
    uint8_t pad_01[3];          // +0x01
    int32_t bPendingWizard;     // +0x04
};
static_assert(sizeof(CNetLobbyStateMachine) == 8, "CNetLobbyStateMachine size");
static_assert(offsetof(CNetLobbyStateMachine, uState) == 0x00, "CNetLobbyStateMachine::uState offset");

// SNetPacketNode - received packet node (0x7c), the pack(1) pair of the
// d3dapp.cpp copy moves here with it.
#pragma pack(push, 1)
struct SNetPacketNode {
    uint8_t uType;              // +0x00
    uint8_t uSubType;           // +0x01
    uint16_t uTemplateId;       // +0x02
    uint8_t unk_04[4];          // +0x04
    uint32_t uTimestamp;        // +0x08
    uint8_t unk_0c[2];          // +0x0c
    uint8_t payload[0x62];      // +0x0e
    SNetPacketNode *pLeft;      // +0x70
    SNetPacketNode *pRight;     // +0x74
    SNetPacketNode *pNext;      // +0x78
};
#pragma pack(pop)
static_assert(sizeof(SNetPacketNode) == 0x7c, "SNetPacketNode size");
static_assert(offsetof(SNetPacketNode, pLeft) == 0x70, "SNetPacketNode::pLeft");
static_assert(offsetof(SNetPacketNode, pRight) == 0x74, "SNetPacketNode::pRight");
static_assert(offsetof(SNetPacketNode, pNext) == 0x78, "SNetPacketNode::pNext");

// CNetMessageQueueEntry - one per-peer receive queue (bucket-chained).
struct CNetMessageQueueEntry {
    uint32_t uKey;                      // +0x00
    SNetPacketNode *pHead;              // +0x04
    uint32_t uLastReceiveTick;          // +0x08
    uint32_t unk_0c;                    // +0x0c
    uint32_t bHandled;                  // +0x10
    uint32_t bLocked;                   // +0x14
    SNetPacketNode *pReadCursor;        // +0x18
    CNetMessageQueueEntry *pNextBucket; // +0x1c
};
static_assert(sizeof(CNetMessageQueueEntry) == 0x20, "CNetMessageQueueEntry size");
static_assert(offsetof(CNetMessageQueueEntry, uKey) == 0x00, "CNetMessageQueueEntry::uKey");
static_assert(offsetof(CNetMessageQueueEntry, pHead) == 0x04, "CNetMessageQueueEntry::pHead");
static_assert(offsetof(CNetMessageQueueEntry, uLastReceiveTick) == 0x08, "CNetMessageQueueEntry::uLastReceiveTick");
static_assert(offsetof(CNetMessageQueueEntry, pNextBucket) == 0x1c, "CNetMessageQueueEntry::pNextBucket");

// CNetMessageQueueMap - the hash table of per-peer queues, slab-pooled entries
// and packets (SSlabBlockArray of d3dapp.cpp, pointed to only).
struct CNetMessageQueueMap {
    void *pOwner;                           // +0x00
    CNetMessageQueueEntry *pFreeEntryHead;  // +0x04
    uint32_t uEntryBlockCap;                // +0x08
    SSlabBlockArray *pEntrySlabs;           // +0x0c
    void *pFreePacketHead;                  // +0x10
    uint32_t uPacketBlockCap;               // +0x14
    SSlabBlockArray *pPacketSlabs;          // +0x18
    uint32_t uBucketCount;                  // +0x1c
    CNetMessageQueueEntry **ppBuckets;      // +0x20
    uint32_t uBucketMask;                   // +0x24
};
static_assert(sizeof(CNetMessageQueueMap) == 0x28, "CNetMessageQueueMap size");
static_assert(offsetof(CNetMessageQueueMap, pOwner) == 0x00, "CNetMessageQueueMap::pOwner");
static_assert(offsetof(CNetMessageQueueMap, pFreeEntryHead) == 0x04, "CNetMessageQueueMap::pFreeEntryHead");
static_assert(offsetof(CNetMessageQueueMap, uEntryBlockCap) == 0x08, "CNetMessageQueueMap::uEntryBlockCap");
static_assert(offsetof(CNetMessageQueueMap, pEntrySlabs) == 0x0c, "CNetMessageQueueMap::pEntrySlabs");
static_assert(offsetof(CNetMessageQueueMap, pFreePacketHead) == 0x10, "CNetMessageQueueMap::pFreePacketHead");
static_assert(offsetof(CNetMessageQueueMap, uPacketBlockCap) == 0x14, "CNetMessageQueueMap::uPacketBlockCap");
static_assert(offsetof(CNetMessageQueueMap, pPacketSlabs) == 0x18, "CNetMessageQueueMap::pPacketSlabs");
static_assert(offsetof(CNetMessageQueueMap, uBucketCount) == 0x1c, "CNetMessageQueueMap::uBucketCount");
static_assert(offsetof(CNetMessageQueueMap, ppBuckets) == 0x20, "CNetMessageQueueMap::ppBuckets");
static_assert(offsetof(CNetMessageQueueMap, uBucketMask) == 0x24, "CNetMessageQueueMap::uBucketMask");

// CNetComponentParam - the component network-parameter record (0x11 B) the
// pair codecs 0x0041f2c0/0x0041f2e0 read and write. uConfig indexes
// g_NetParamBitTable; the union members are what the codecs touch;
// nType/bDirty names come from the reply (unverified beyond use).
// pack(1) pair of the d3dapp.cpp copy moves here with it.
#pragma pack(push, 1)
struct CNetComponentParam {
    int32_t nType;            // +0x00
    uint32_t uConfig;         // +0x04: g_NetParamBitTable index (codecs use 0..7)
    uint8_t bDirty;           // +0x08
    union {
        float fVal0;
        uint32_t uVal0;
        uint8_t bVal0[4];
    };                        // +0x09
    union {
        float fVal1;
        uint32_t uVal1;
        uint8_t bVal1[4];
    };                        // +0x0D
};
#pragma pack(pop)
static_assert(sizeof(CNetComponentParam) == 0x11, "CNetComponentParam size");
static_assert(offsetof(CNetComponentParam, uConfig) == 0x04, "CNetComponentParam::uConfig");
static_assert(offsetof(CNetComponentParam, fVal0) == 0x09, "CNetComponentParam::fVal0");
static_assert(offsetof(CNetComponentParam, fVal1) == 0x0D, "CNetComponentParam::fVal1");

// D3DAppDeviceDesc - the 0xCC-byte D3DDEVICEDESC block stored at
// D3DAppDriverInfo +0x60 (REP MOVSD 0x33 dwords @0x0042362c/0x00423642).
// Offsets pinned by the 0x00423590 asm read (decomp/strat_all.asm lines
// 47276..47525 region; RET 0x18 @0x004235b1/0x004236eb): dcmColorModel +0x08
// (MOV EAX,[ESI+0x8] @0x00423598), dwTriTextureCaps +0x84 (MOV EDX,[EBX+0xe4]
// @0x00423681), dwDeviceRenderBitDepth +0x9C (AND EAX,[EBX+0xfc] @0x004236ad),
// dwDeviceZBufferBitDepth +0xA0 (MOV EDI,[EBX+0x100] @0x00423687).
struct D3DAppDeviceDesc {
    uint32_t dwSize;                   // +0x00
    uint32_t dwFlags;                  // +0x04
    uint32_t dcmColorModel;            // +0x08
    uint32_t dwDevCaps;                // +0x0C
    uint32_t dtcTransformCaps[2];      // +0x10
    int32_t  bClipping;                // +0x18
    uint32_t dlcLightingCaps[4];       // +0x1C
    uint32_t dpcLineCaps[14];          // +0x2C
    uint32_t dwTriSize;                // +0x64
    uint32_t dwTriMiscCaps;            // +0x68
    uint32_t dwTriRasterCaps;          // +0x6C
    uint32_t dwTriZCmpCaps;            // +0x70
    uint32_t dwTriSrcBlendCaps;        // +0x74
    uint32_t dwTriDestBlendCaps;       // +0x78
    uint32_t dwTriAlphaCmpCaps;        // +0x7C
    uint32_t dwTriShadeCaps;           // +0x80
    uint32_t dwTriTextureCaps;         // +0x84
    uint32_t dwTriTextureFilterCaps;   // +0x88
    uint32_t dwTriTextureBlendCaps;    // +0x8C
    uint32_t dwTriTextureAddressCaps;  // +0x90
    uint32_t dwTriStippleWidth;        // +0x94
    uint32_t dwTriStippleHeight;       // +0x98
    uint32_t dwDeviceRenderBitDepth;   // +0x9C
    uint32_t dwDeviceZBufferBitDepth;  // +0xA0
    uint32_t dwMaxBufferSize;          // +0xA4
    uint32_t dwMaxVertexCount;         // +0xA8
    uint32_t dwReserved[8];            // +0xAC
};
static_assert(sizeof(D3DAppDeviceDesc) == 0xCC, "D3DAppDeviceDesc size");
static_assert(offsetof(D3DAppDeviceDesc, dwSize) == 0x00, "dwSize off");
static_assert(offsetof(D3DAppDeviceDesc, dcmColorModel) == 0x08, "dcmColorModel off");
static_assert(offsetof(D3DAppDeviceDesc, dwTriSrcBlendCaps) == 0x74, "srcBlend off");
static_assert(offsetof(D3DAppDeviceDesc, dwTriShadeCaps) == 0x80, "shadeCaps off");
static_assert(offsetof(D3DAppDeviceDesc, dwTriTextureCaps) == 0x84, "texCaps off");
static_assert(offsetof(D3DAppDeviceDesc, dwTriTextureBlendCaps) == 0x8C, "texBlend off");
static_assert(offsetof(D3DAppDeviceDesc, dwDeviceRenderBitDepth) == 0x9C, "renderBpp off");
static_assert(offsetof(D3DAppDeviceDesc, dwDeviceZBufferBitDepth) == 0xA0, "zBpp off");

// ---------------------------------------------------------------------------
// Assets, surfaces, containers and gameplay records (H2 session 186).

// CTextureAssetRe - texture list node (head next to g_pMaterialAssetList_5bdd78's
// sibling; layout matches src/game/texture_asset.cpp:18-21 - texture
// {name, dword, entryArray, next}). Node insert 004a79a3 (explore.cpp).
// Moved from src/game/explore.cpp (identical copy incl. these asserts in
// explore_render.cpp: "do not diverge").
struct CTextureAssetRe {              // 0x10; texture asset object
    char      *name;                  // +0x00 heap string (owned)
    uint32_t   unk04;                 // +0x04
    void      *entryArray;            // +0x08 12-byte entries {surf, texture, handle}
    CTextureAssetRe *next;            // +0x0c
};
static_assert(sizeof(CTextureAssetRe) == 0x10, "CTextureAssetRe");
static_assert(offsetof(CTextureAssetRe, name) == 0x00, "CTextureAssetRe::name");
static_assert(offsetof(CTextureAssetRe, next) == 0x0c, "CTextureAssetRe::next");

// StratSfcDesc - the 0x6c surface-description block the game's own COM wrapper
// vtable uses (not DDSURFACEDESC-calling code): +0x08 is the HEIGHT bound and
// +0x0c the WIDTH bound (0x004ffe72/0x004ffe85 and 0x0050017c/0x00500187).
// DrawVerticalTextCentered writes the block size 0x6c at desc+0x00 (0x005000df)
// while DrawTextLine writes 0x6c at desc+0x10 (0x004ffc46); that asymmetry is
// original and is kept (RE_NOTES "I28 c2"). Neither function zeroes the rest.
// +0x24 is the pixel pointer the Lock wrappers return (0x00500b76, 0x00500bb0);
// +0x68 is the caps word written as 0x840 by both surface-creating sites
// (0x00500be9 and 0x004ff808/0x004ff977). The font.cpp copy pinned the fields
// at 0x005000df/0x00500b51/0x00500be1/0x00500bf4/0x00500bf8/0x00500be9, the
// sprite.cpp copy at 0x00503397/0x0050339f/0x005033b2/0x0050337f/0x00503493/
// 0x005033a7. Moved from src/game/font.cpp (typedef form) + src/game/sprite.cpp.
typedef struct StratSfcDesc {
    uint32_t size00;                       // +0x00 (0x6c @0x005000df, 0x00500b51)
    uint32_t flags04;                      // +0x04 (7 @0x00500be1)
    uint32_t height;                       // +0x08 (bounds @0x004ffe72; set @0x00500bf8)
    uint32_t width;                        // +0x0c (bounds @0x004ffe85; set @0x00500bf4)
    uint32_t size10;                       // +0x10 (never written here; 0x004ffc46 writes desc+0x00)
    uint32_t gap14[(0x24 - 0x14) / 4];     // +0x14..0x23 (never read in this file)
    uint32_t lpSurface;                    // +0x24 (returned @0x00500b76/0x00500bb0)
    uint32_t gap28[(0x68 - 0x28) / 4];     // +0x28..0x67
    uint32_t caps68;                       // +0x68 (0x840 @0x00500be9)
} StratSfcDesc;
static_assert(sizeof(StratSfcDesc) == 0x6c, "StratSfcDesc");

// D3DExecuteBufferDescRaw - D3D5 IDirect3DExecuteBuffer argument block as used
// by Modelmgr_ReadFixedVertices (0x004cfa50): base [ESP+0x18] zeroed 5 dwords,
// dwSize=0x14 stored at the base @0x004cfb9b; lpData (base+0x10) read back
// @0x004cfbb9 (+0x28 after the two pushes of the Lock call). In scenevis.h this
// sat inside a #pragma pack(push,1) region (:21/:470); all members are 4-byte
// types, so the layout is the same natural or packed (assert 0x14 both ways).
// Field names are the D3D5 SDK names, "Raw" suffix to avoid SDK header clashes.
// Moved from src/game/modelmgr.h + src/game/scenevis.h.
struct D3DExecuteBufferDescRaw {
    uint32_t dwSize;       // +0x00 (0x14 @0x004cfb9b)
    uint32_t dwFlags;      // +0x04
    uint32_t dwCaps;       // +0x08
    uint32_t dwBufferSize; // +0x0c
    void    *lpData;       // +0x10 (read @0x004cfbb9; Lock writes it)
};
static_assert(offsetof(D3DExecuteBufferDescRaw, lpData) == 0x10, "D3DExecuteBufferDescRaw::lpData");
static_assert(sizeof(D3DExecuteBufferDescRaw) == 0x14, "D3DExecuteBufferDescRaw size (0x14 store @0x004cfb9b)");

// CPtrSet - fixed-capacity pointer set (component.cpp view: capacity 0x64 = 100
// slots per 00440406, items array new(0x190) at 004403f9/00440413; the
// fortress.cpp view saw capacity 0x40 from its CTor call).
// Moved from src/game/component.cpp (copies in fortress.cpp and st_component.cpp).
struct CPtrSet {
    int32_t capacity;   // +0x00: MOV [ESP+0x28],0x64 (00440406) = 100 item slots
    int32_t count;      // +0x04: MOV [ESP+0x2c],0 (E-0x8) at 004403fe
    void  **items;      // +0x08: new(0x190) = 100 * 4 bytes (004403f9/00440413)
};
static_assert(sizeof(CPtrSet) == 0x0c, "CPtrSet size");
static_assert(offsetof(CPtrSet, capacity) == 0x00, "CPtrSet::capacity");
static_assert(offsetof(CPtrSet, count) == 0x04, "CPtrSet::count");
static_assert(offsetof(CPtrSet, items) == 0x08, "CPtrSet::items");

// SInfluenceEntry - one fortress influence list entry (stride 8 in the
// CDynArray of an SInfluenceListNode; pUnit CMP 0x004350c5, fValue FCOMP
// 0x004350cc / 0x00435009). Moved from src/game/fortress.cpp (mirror in
// src/selftest/st_fortress.cpp).
struct SInfluenceEntry {
    CFortressComponent *pUnit;   // +0x00 (CMP dword 0x004350c5)
    float fValue;                // +0x04 (FCOMP 0x004350cc / 0x00435009)
};
static_assert(sizeof(SInfluenceEntry) == 0x08, "SInfluenceEntry size");

// SInfluenceListNode - fortress hex influence-list node (operator new(0x10)
// at 0x00434eb3 / 0x00434f9b; +0x08/+0x0C verified from 0x004352e0 asm).
// Moved from src/game/fortress.cpp and src/selftest/st_fortress.cpp (HC3).
struct SInfluenceListNode {
    CDynArray *pEntries;             // +0x00 entries array, stride 8 (0x00434ec7, 0x00435024)
    int32_t nRefCount;               // +0x04 shared-cell refcount (DEC 0x00434eb5 / CMP 0x00434f35 / INC 0x0043511c)
    SInfluenceListNode *pMergedInto; // +0x08 merge target: zeroed per node 0x0043534d,
                                     //   set on duplicate lists 0x0043549a, read 0x004354e5/0x00435548
    int32_t bMarkedForDelete;        // +0x0C 1 = entries empty (0x0043535d) or merged away (0x00435493),
                                     //   0 written at 0x00435362; gates loops 2-4
};
static_assert(sizeof(SInfluenceListNode) == 0x10, "SInfluenceListNode size");

// ImgNode - 0x1c-byte image chain node (layout image_dispatch.cpp:24-33;
// width/height, 24-bit palette, 8-bit pixels, doubly-linked next/prev).
// Moved from src/game/renderqueue.cpp and src/game/unit_texture3.cpp (HC3).
struct ImgNode {
    int      width;    // +0x00
    int      height;   // +0x04
    int      unused08; // +0x08
    uint8_t *palette;  // +0x0c  24-bit RGB (768 bytes)
    uint8_t *pixels;   // +0x10  8-bit indices
    ImgNode *next;     // +0x14
    ImgNode *prev;     // +0x18
};
static_assert(sizeof(ImgNode) == 0x1c, "ImgNode size");

// SBeamSlot - one beam record of the 64 x 0x20 array at 0x005b1248 (the array
// ends at 0x005b1a48, just before the cursor globals at 0x005b1a4c).
// Moved from src/game/projectile.cpp (mirror in src/selftest/st_projectile.cpp).
struct SBeamSlot {
    int32_t elapsed;    // +0x00
    int32_t duration;   // +0x04; 0 = free slot
    int32_t pos[3];     // +0x08 start position, raw dwords
    int32_t target[3];  // +0x14 end position, raw dwords
};
static_assert(sizeof(SBeamSlot) == 0x20, "SBeamSlot size");
static_assert(offsetof(SBeamSlot, duration) == 0x04, "SBeamSlot::duration");
static_assert(offsetof(SBeamSlot, pos) == 0x08, "SBeamSlot::pos");
static_assert(offsetof(SBeamSlot, target) == 0x14, "SBeamSlot::target");
