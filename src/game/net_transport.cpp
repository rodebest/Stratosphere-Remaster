// Stratosphere rebuild - M119: CNetTransport (the DirectPlay session object) core.
// I67 chunk 1/2 (8 of 25 fns): barrier gate 0x0040efa0, broadcast-0A sender
// 0x0040f260, CNetTransport_Ctor 0x0040f450, CDynArray_Create 0x0040f900,
// CNetBandwidthStats_Clear 0x0040f990, CNetTransport_ScalarDeletingDtor 0x0040f9d0,
// CNetTransport_Dtor 0x0040f9f0, CDynArray_Destroy 0x0040fbd0.
// Prepared by AI Studio (P119a/P119b/P119c_prep), Argon audit OK; the NOT-TESTABLE
// fns were checked against decomp/strat_all.asm this session; 0x0040f990 SELF-TESTED.
//
// NAMING FLAG for the header merge (RE_NOTES session 348): the 0x454-byte object the
// ctor builds here is the same object mpsetup.h calls CNetSession - every pinned
// offset agrees (pPlayers +0x0c = playerTable.pSlots, nMaxPlayers +0x14,
// dpidLocalPlayer +0x2c, nLocalPlayerSlot +0x30, csLock +0x34 = playerTable.cs,
// pNetIdCounters +0x4c = quantTable, pPacketDispatcher +0x8c). mpsetup.h also pins
// nBandwidth at +0xfc, which the M119 view places inside dpCapsUnreliable (+0xe8,
// 0x28 bytes) - that conflict must be resolved by the owning merge; this file keeps
// the M119 layout file-local so no other TU can break on it.
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../core/re.h"
#include "x87.h"
#include "containers.h"
#include "mpsetup.h" // CNetSession, SNetPlayerTableEntry, CNetSessionDesc
#include "cursor.h"  // imp_timeGetTime (IAT 0x006007b0), CRT_beginthread 0x005287c0 (ThreadProcFn)
#include "../data/globals.h"

// globals (0x00573d38/0x00573d3c: net_sync.cpp:129-130 names kept; 0x005745b8 is the
// peer-fan-out mask, net_sync.cpp:172 g_5745b8 - net_opcodes.cpp calls
// the same VA g_5745b8, naming flag RE_NOTES session 313).

// callees already rebuilt in this repo (call sites keep working through their JMPs):
//   NetOpcodeTable_Initialize 0x00407520 (net_opcodes.cpp:186)
//   CNetSessionDesc_Init      0x00405b50 (net_chat.cpp:1083)
//   CNetSessionDesc_FreeStrings 0x00405c50, NullSub_00403f60 (net_sync.cpp)
#define NetOpcodeTable_Initialize   RE_FUNC(void (__cdecl *)(void), 0x00407520)
// not yet rebuilt (RE_FUNC only):
#define CNetSessionDesc_Init        RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *), 0x00405b50)
#define CNetSessionDesc_FreeStrings RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *), 0x00405c50)
#define CNetKeepAliveTimer_Init     RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint32_t), 0x004072d0)
#define CNetPacketDispatcher_Ctor   RE_FUNC(CNetPacketDispatcher *(__attribute__((thiscall)) *)(void *), 0x004077e0)
#define CDynArray_InsertAt          RE_FUNC(int (__attribute__((fastcall)) *)(CDynArray *, const void *, int), 0x00409c40)
#define CFreeListPool_Alloc         RE_FUNC(void *(__attribute__((thiscall)) *)(CFreeListPool *), 0x004120c0)
#define CHashTable_Init             RE_FUNC(void (__attribute__((thiscall)) *)(CHashTable *, int), 0x00412160)
#define CNetPlayerTable_Ctor        RE_FUNC(void *(__attribute__((thiscall)) *)(CNetPlayerTable *, void *, int, int), 0x00412960)
#define CNetPlayerTable_Dtor        RE_FUNC(void (__attribute__((thiscall)) *)(CNetPlayerTable *), 0x004129d0)
// player-table helpers (Ctor 0x00412999/9c1, RegisterCallbacks 0x00412a32,
// SetPlayerName 0x00412b0b - all thiscall, callee pops, no ADD ESP at the
// sites; decomp/strat_all.asm read this session, s.360). The three
// 0x00413460/0x004135c0/0x00413900 helpers are rebuilt in I69 chunk 2 BELOW;
// these call sites keep the VA/JMP macro and reach the rebuilt body through
// the installed patch (s.357 pattern; canonical names per the one-name rule).
#define CNetPlayerTable_ReallocateAndCopySlots RE_FUNC(void (__attribute__((thiscall)) *)(CNetPlayerTable *, const SNetPlayerTableEntry *, int32_t, uint32_t), 0x00413460)
#define CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks RE_FUNC(void (__attribute__((thiscall)) *)(CNetPlayerTable *, const SNetPlayerTableEntry *, int32_t, uint32_t), 0x004135c0)
#define CNetPlayerTable_BroadcastNameAndSyncDPlay RE_FUNC(void (__attribute__((thiscall)) *)(CNetPlayerTable *, int32_t), 0x00413900)
#define CQuantizationTable_Init     RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x00420220)
#define CQuantizationTable_Free     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00420280)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // fortfile.cpp:73
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)  // // PUSH 3, ADD ESP,0xc at 0x00412af8/b00
// wire_opcode arg uint32_t, not the byte: the repo idiom of net_sync.cpp:162 (a MOV
// CL,[map+..] only pushes the pre-stale EDX high bits through; all sites here push a
// byte value, the 4-byte slot is identical).
#define CNetTransport_SendPacketByPeerMask RE_FUNC(int (__attribute__((thiscall)) *)(void *, const void *, uint32_t, const void *, uint32_t, int, int), 0x00414650)

// The 0x3B sync-barrier handler object (ECX of 0x0040ee30/0040ef30/0040ef80/0040efa0,
// "pHandler3B" in mpsetup.cpp) is CNetSyncBarrier in mpsetup.h (work log 11.59). This
// file called +0x20 nPendingCount; it is a flag, bLastNotReady: the receive handler
// 0x0040ede0 stores (ready byte == 0) there for every 0x3B message.

// 0x0040efa0: __attribute__((thiscall))(CNetSyncBarrier *ECX, CNetSession *session),
// RET 4. 1 when every slot 0..3 whose player-table entry has a non-zero dpid is also
// marked ready, and the pending count is 0. ASM-checked this session (0x0040efa0..08):
// per slot the session CS-lock (+0x34, CALL [0x0060058c]/[0x00600618]) wraps only the
// one dpid read at pPlayers[i] (stride 0x20). The CMP EBX,-1 branch at 0x0040efaf is
// dead (EBX 0..3) but kept faithfully. mpsetup.cpp:4053 RE_FUNC call sites (0x005182a8
// ..ad, 0x005182d0..d3) keep working through the JMP.
int __attribute__((thiscall)) CNetSyncBarrier_AreAllActivePlayersReady(CNetSyncBarrier *self,
                                                                       CNetSession *session)
{
    for (int i = 0; i < 4; i++) {
        int bActive;
        if (i == -1) {                                   // 0x0040efaf CMP EBX,-1 (dead)
            bActive = 1;                                 // 0x0040efb4 MOV EAX,1
        } else {
            EnterCriticalSection(&session->csLock);      // 0x0040efbb LEA ESI,[EBP+0x34]
            uint32_t dpid = session->pPlayers[i].dpid;   // 0x0040efc5..ce [EBP+0xc], SHL 5
            LeaveCriticalSection(&session->csLock);      // 0x0040efd1 CALL [0x00600618]
            bActive = (dpid != 0) ? 1 : 0;               // 0x0040efdd..df TEST/SETNZ
        }
        if (bActive && self->playerReady[i] == 0) {      // 0x0040efe2..ec
            return 0;                                    // 0x0040f006 XOR EAX,RET 4
        }
    }
    return (self->bLastNotReady == 0) ? 1 : 0;           // 0x0040eff4..fb
}
RE_REPLACE_SIG(0x0040efa0, CNetSyncBarrier_AreAllActivePlayersReady, "src/game/net_transport.cpp", "5153558b6c");

// 0x0040f260: __attribute__((thiscall))(CNetSession *transport /*EDI*/, void *pData),
// RET 4. Broadcasts a fixed 0x10-byte payload with logical opcode 0x0A to the all-peers
// mask, reliable=1, extra=0. ASM-checked this session (0x0040f260..9e): lazy table-init
// gate 0x0040f261..6d, mask copy 0x0040f272/7d (stack slot at ESP+4, LEA at
// 0x0040f28f), wire byte [map+0x0a] 0x0040f285 pushed as the EDX dword 0x0040f293
// (stale-high-bits quirk, repo idiom net_sync.cpp:162).
int __attribute__((thiscall)) NetSend_BroadcastOpcode_0A(CNetSession *transport, void *pData)
{
    if (g_bNetOpcodeTableInit_573d38 == 0)                // 0x0040f261..6b
        NetOpcodeTable_Initialize();                     // 0x0040f26d
    uint32_t peerMask = g_5745b8;          // 0x0040f272
    uint8_t wire = g_abyWireOpcodeTable_573d3c[0x0a];             // 0x0040f277/85
    return CNetTransport_SendPacketByPeerMask(transport, &peerMask, wire, pData, 0x10, 1, 0); // 0x0040f288..97
}
RE_REPLACE_SIG(0x0040f260, NetSend_BroadcastOpcode_0A, "src/game/net_transport.cpp", "51a1383d57");

// ===========================================================================
// Chunk 1b (P119b/P119c): the transport object itself plus the generic
// CDynArray_Create/Destroy pair. Containers come from containers.h (CDynArray
// nGrowBy, CFreeListPool pFreeHead/nBlockCount/pBlockArray, CHashTable/
// SHashNode); handler-entry and dispatcher field names follow mpsetup.cpp:
// 2763-2785 (P107g view SNetHandlerEntry / pSortedTable / nCount /
// bNeedsRebuild) with the +0x00 CDynArray* view of net_opcodes.cpp:203 (the
// rebuilt 0x004077e0 Ctor stores a CDynArray of 12-byte entries there).
// IDirectPlay3A_Re / SNetDPCaps / SNetDPName are NEW (no DP COM type existed
// in the repo). Vtable slot order cross-checked against the asm THIS session:
// AddRef [EDX+0x4] at 0x0040f747, Release [ECX+8] at 0x0040fa44,
// DestroyGroup [EDX+0x20] at 0x0040fa34. NAMING FLAGS (RE_NOTES s.348):
// transport +0x4c quantTable == mpsetup.h pNetIdCounters (same slot,
// CQuantizationTable_Init(4) fills it); mpsetup.h nBandwidth +0xfc sits
// inside this view's dpCapsUnreliable(+0xe8,0x28).dwLatency - the owning
// header merge must pick one.
// ===========================================================================

#include "net_transport.h" // CNetTransport and the types it embeds (work log 11.56)

// handler vtable: slot 0 = scalar deleting destructor (thiscall, flags pushed,
// RET 4 - CALL [EAX]+PUSH 1 at 0x0040f801); slots 1-3 are the packet hooks.
struct CNetPacketHandlerVtbl {
    void    (__attribute__((thiscall)) *ScalarDeletingDtor)(void *pThis, uint32_t flags); // +0x00
    uint32_t(__attribute__((thiscall)) *HandlePacket)(void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint32_t dwOpcode, void *pBody); // +0x04
    void    (__attribute__((thiscall)) *Update)(void *pThis, void *pTransport); // +0x08
    void    (__attribute__((thiscall)) *PreSendHook)(void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint32_t dwOpcode, void *pBody); // +0x0c
    void    (__attribute__((thiscall)) *PostSendHook)(void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint32_t dwOpcode, void *pBody); // +0x10 (invoked by 0x00413ea0/0x00413f40, I69 chunk 2)
};
struct CNetPacketHandler {
    CNetPacketHandlerVtbl *vtable; // +0x00
    int32_t                bHasUpdate;      // +0x04
    int32_t                bHasPreSendHook; // +0x08
    int32_t                bHasOtherHook;   // +0x0c
};
typedef CNetPacketHandler *(*NetHandlerFactoryFn)(void);

// SNetHandlerEntry (12-byte dispatcher record) and CNetPacketDispatcher: mpsetup.h
// (one definition, work log 11.54).

#define NullSub_00403f60          RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00403f60) // ECX arg (font.cpp:834 fastcall(const char*) - same slot)

// ---------------------------------------------------------------------------
// M128-fix-4b (session 311): the three packet-handler factories of the
// CNetTransport ctor (0x0040f450), rebuilt for the standalone exe (127d /
// fix-9a pattern). All three are LAB_ sub-blocks - no entry in functions.tsv,
// so check_hooks.py rule (a) forbids RE_REPLACE - and 128-fix-4 had turned
// their table entries into RE_FUNC name lookups. Asm read THIS session from
// the pack dump of each body, complete to its RET:
//   0x00407ba0 00407ba0..bbf / fail 00407bc0..c2
//   0x00407e20 00407e20..0e3f / fail 00407e40..42
//   0x00408a50 00408a50..0a6f / fail 00408a70..72
// Shape (identical apart from the vtable VA): PUSH 0x10; CALL 0x00523420
// (Mem_Alloc = crt_operator_new, this file line 59); XOR ECX,ECX; ADD ESP,4;
// CMP EAX,ECX; JZ fail; MOV [EAX+4],[EAX+8],[EAX+0xc] = ECX;
// MOV [EAX],<vtable>; RET. fail: XOR EAX,EAX; RET. No ctor call, no NULL-deref
// path: a failed allocation returns NULL (the callers store it as-is at
// 0x00410731 / 0x0041101e).
// The object is CNetPacketHandler (0x10, above). The stored vtable VAs are the
// .rdata fptr tables already mirrored in src/data/rdata.c: fptr_0053b108
// (0x0053b108), fptr_0053b148, fptr_0053b210. Which opcode gets which factory
// is from the ASM-checked ctor body above: 0x00407e20 -> entries 0/1/2
// (0x03/0x05/0x31), 0x00408a50 -> entry 3 (0x484b), 0x00407ba0 -> entries 7/8
// (wire opcodes g_abyWireOpcodeTable_573d3c[0x04]/[0x03]). The AI map
// (part_01_of_16.md:575-576) calls 0x03/0x04 the reliable-packet ACK handlers;
// unverified, so the names below keep the address suffix (no earlier session
// named these VAs - grep of src/ and the AI index shows only addresses).
// Under STRAT_STANDALONE the entry table takes &Fn; the proxy build keeps the
// byte-identical RE_FUNC address.
#ifdef STRAT_STANDALONE
// 128-fix-8a (session 317): the receive-pump worker started at 0x0040ff7a
// (full body far below, after the NetOpcode_GetWireByte macro it calls).
// F9a session 543: extern "C" so the exe symbol is `_NetWorkerThread_00413c20` -
// diff_emulate's name-pairing (diff_emulate.py:538) cannot read the C++ mangled
// `_Z24...Pv`, and the gate for this VA must be runnable.
extern "C" void __cdecl NetWorkerThread_00413c20(void *arg);
static CNetPacketHandler *NetHandlerFactory_00407ba0(void)
{
    CNetPacketHandler *p = (CNetPacketHandler *)Mem_Alloc(0x10);   // 0x00407ba0 PUSH 0x10 / 0x00407ba2 CALL
    if (p == NULL) return NULL;                                    // 0x00407bac-07bc0
    p->bHasUpdate = 0;                                             // 0x00407bb0 MOV [EAX+4],ECX
    p->bHasPreSendHook = 0;                                        // 0x00407bb3
    p->bHasOtherHook = 0;                                          // 0x00407bb6
    p->vtable = (CNetPacketHandlerVtbl *)(uintptr_t)0x0053b108;    // 0x00407bb9
    return p;
}
static CNetPacketHandler *NetHandlerFactory_00407e20(void)
{
    CNetPacketHandler *p = (CNetPacketHandler *)Mem_Alloc(0x10);   // 0x00407e20 / CALL 0x00523420
    if (p == NULL) return NULL;                                    // 0x00407e2c-0e40
    p->bHasUpdate = 0;                                             // 0x00407e30
    p->bHasPreSendHook = 0;                                        // 0x00407e33
    p->bHasOtherHook = 0;                                          // 0x00407e36
    p->vtable = (CNetPacketHandlerVtbl *)(uintptr_t)0x0053b148;    // 0x00407e39
    return p;
}
static CNetPacketHandler *NetHandlerFactory_00408a50(void)
{
    CNetPacketHandler *p = (CNetPacketHandler *)Mem_Alloc(0x10);   // 0x00408a50 / CALL 0x00523420
    if (p == NULL) return NULL;                                    // 0x00408a5c-0a70
    p->bHasUpdate = 0;                                             // 0x00408a60
    p->bHasPreSendHook = 0;                                        // 0x00408a63
    p->bHasOtherHook = 0;                                          // 0x00408a66
    p->vtable = (CNetPacketHandlerVtbl *)(uintptr_t)0x0053b210;    // 0x00408a69
    return p;
}
// 128-fix-8a (session 317): the other two factories of the same ctor table
// (asm read THIS session: 0x0040c010 complete to RET from the pack dump;
// 0x0040d100 pack head + asm.py tail to 0x0040d141).
// 0x0040c010 (0040c010..0e2f / fail 0x0040c030..32): identical 0x10-byte
// CNetPacketHandler shape, vtable 0x0053b3a0 (fptr_0053b3a0 in src/data/rdata.c);
// used by ctor entry 9 (wire map [0x01], 0x0040f71a).
static CNetPacketHandler *NetHandlerFactory_0040c010(void)
{
    CNetPacketHandler *p = (CNetPacketHandler *)Mem_Alloc(0x10);   // 0x0040c010 PUSH 0x10 / CALL 0x00523420
    if (p == NULL) return NULL;                                    // 0x0040c01c-0c030
    p->bHasUpdate = 0;                                             // 0x0040c020
    p->bHasPreSendHook = 0;                                        // 0x0040c023
    p->bHasOtherHook = 0;                                          // 0x0040c026
    p->vtable = (CNetPacketHandlerVtbl *)(uintptr_t)0x0053b3a0;    // 0x0040c029
    return p;
}
// 0x0040d100 (0040d100..0d13d / fail 0x0040d13e..141): PUSH ESI; PUSH 0x3c; CALL
// 0x00523420; ...; POP ESI; RET. A 0x3c-byte DERIVED handler object: the first
// 0x10 bytes are the CNetPacketHandler header (0x0040d111..117 zero +4/+8/+c,
// 0x0040d11a [EAX]=vtable 0x0053b440 = fptr_0053b440), and every remaining dword
// +0x10..+0x38 is zero too (0x0040d120 +0x10, the unrolled loop 0x0040d12b..134
// +0x14..+0x33, 0x0040d136/39 +0x34/+0x38). Used by ctor entries 4/5/6 (wire map
// [7]/[6]/[5]) at 0x0040f65f/80/9e. Returned as CNetPacketHandler*: the entry
// table stores the factory as void* and the ctor stores the result in the same
// pHandlerObj slot; the extra 0x2c bytes live behind the base header.
static CNetPacketHandler *NetHandlerFactory_0040d100(void)
{
    CNetPacketHandler *p = (CNetPacketHandler *)Mem_Alloc(0x3c);   // 0x0040d101 PUSH 0x3c / 0x0040d103 CALL
    if (p == NULL) return NULL;                                    // 0x0040d10d-0d13e (POP ESI too)
    uint32_t *q = (uint32_t *)p;
    q[1] = 0; q[2] = 0; q[3] = 0;                                  // 0x0040d111..117 (+4/+8/+c)
    q[0] = 0x0053b440;                                             // 0x0040d11a (vtable)
    for (int i = 4; i <= 0x38 / 4; i++)                            // 0x0040d120 (+0x10),
        q[i] = 0;                                                  // loop 0x0040d12b..134 (+0x14..0x33),
                                                                   // 0x0040d136/39 (+0x34/+0x38)
    return p;
}
static CNetPacketHandler *AllocZeroNetHandler(size_t sz, uint32_t vt)
{
    void *p = Mem_Alloc(sz);
    if (p == NULL) return NULL;
    memset(p, 0, sz);
    *(uint32_t *)p = vt;
    return (CNetPacketHandler *)p;
}
#define DEF_TRIVIAL_NET_FACTORY(va, sz, vt) \
    static CNetPacketHandler *NetHandlerFactory_##va(void) { return AllocZeroNetHandler((sz), (vt)); }
DEF_TRIVIAL_NET_FACTORY(00408180, 0x10, 0x0053b170u)
DEF_TRIVIAL_NET_FACTORY(004083c0, 0x10, 0x0053b198u)
DEF_TRIVIAL_NET_FACTORY(004086b0, 0x10, 0x0053b1c0u)
DEF_TRIVIAL_NET_FACTORY(00408930, 0x10, 0x0053b1e8u)
DEF_TRIVIAL_NET_FACTORY(00408dd0, 0x10, 0x0053b240u)
DEF_TRIVIAL_NET_FACTORY(004090d0, 0x10, 0x0053b258u)
DEF_TRIVIAL_NET_FACTORY(004092c0, 0x10, 0x0053b270u)
DEF_TRIVIAL_NET_FACTORY(0040a960, 0x10, 0x0053b2c0u)
DEF_TRIVIAL_NET_FACTORY(0040ad00, 0x444, 0x0053b2e8u)
DEF_TRIVIAL_NET_FACTORY(0040b0a0, 0x264, 0x0053b310u)
DEF_TRIVIAL_NET_FACTORY(0040bda0, 0x10, 0x0053b378u)
DEF_TRIVIAL_NET_FACTORY(0040c280, 0x14, 0x0053b3c8u)
DEF_TRIVIAL_NET_FACTORY(0040ccb0, 0x10, 0x0053b418u)
DEF_TRIVIAL_NET_FACTORY(0040d5b0, 0x10, 0x0053b468u)
DEF_TRIVIAL_NET_FACTORY(0040d860, 0x10, 0x0053b490u)
DEF_TRIVIAL_NET_FACTORY(0040d890, 0x10, 0x0053b4a8u)
DEF_TRIVIAL_NET_FACTORY(0040e3e0, 0x10, 0x0053b4f8u)
DEF_TRIVIAL_NET_FACTORY(0040e7d0, 0x10, 0x0053b538u)
DEF_TRIVIAL_NET_FACTORY(0040ead0, 0x10, 0x0053b560u)
DEF_TRIVIAL_NET_FACTORY(0040eda0, 0x28, 0x0053b588u)
DEF_TRIVIAL_NET_FACTORY(0040f1b0, 0x10, 0x0053b5b0u)
#undef DEF_TRIVIAL_NET_FACTORY
static CNetPacketHandler *NetHandlerFactory_0040c4b0(void)
{
    CNetPacketHandler *p = AllocZeroNetHandler(0x10, 0x0053b3f0u);
    if (p != NULL) p->bHasOtherHook = 1;
    return p;
}
CDynArray *__attribute__((fastcall)) CDynArray_Create(int32_t nElemSize, int32_t nCapacity,
                                                       int32_t nGrowBy, int32_t bZeroInit);
static CNetPacketHandler *NetHandlerFactory_00409590(void)
{
    CNetPacketHandler *p = AllocZeroNetHandler(0x14, 0x0053b298u);
    if (p == NULL) return NULL;
    p->bHasUpdate = 1;
    ((uint32_t *)p)[4] = (uint32_t)(uintptr_t)CDynArray_Create(0x78, 8, 1, 1);
    return p;
}
static CNetPacketHandler *NetHandlerFactory_0040b6d0(void)
{
    CNetPacketHandler *p = AllocZeroNetHandler(0x18, 0x0053b350u);
    if (p == NULL) return NULL;
    p->bHasUpdate = 1;
    ((uint32_t *)p)[4] = (uint32_t)(uintptr_t)CDynArray_Create(0x0c, 0x20, 8, 1);
    return p;
}
static CNetPacketHandler *NetHandlerFactory_0040dd40(void)
{
    CNetPacketHandler *p = AllocZeroNetHandler(0x28, 0x0053b4d0u);
    if (p == NULL) return NULL;
    ((uint32_t *)p)[8] = 0x10;
    ((uint32_t *)p)[9] = (uint32_t)(uintptr_t)CDynArray_Create(4, 8, 4, 0);
    return p;
}
extern "C" void Strat_InitNetHandlerTable(void)
{
    static const struct { uint32_t va; void *fn; } kTable[51] = {
        { 0x0057464cu, (void *)&NetHandlerFactory_0040c4b0 },
        { 0x00574658u, (void *)&NetHandlerFactory_00408930 },
        { 0x00574664u, (void *)&NetHandlerFactory_0040f1b0 },
        { 0x00574670u, (void *)&NetHandlerFactory_0040ead0 },
        { 0x0057467cu, (void *)&NetHandlerFactory_0040d5b0 },
        { 0x00574688u, (void *)&NetHandlerFactory_0040b6d0 },
        { 0x00574694u, (void *)&NetHandlerFactory_004083c0 },
        { 0x005746a0u, (void *)&NetHandlerFactory_0040e7d0 },
        { 0x005746acu, (void *)&NetHandlerFactory_00408dd0 },
        { 0x005746b8u, (void *)&NetHandlerFactory_004090d0 },
        { 0x005746c4u, (void *)&NetHandlerFactory_004092c0 },
        { 0x005746d0u, (void *)&NetHandlerFactory_004086b0 },
        { 0x005746dcu, (void *)&NetHandlerFactory_00408180 },
        { 0x005746e8u, (void *)&NetHandlerFactory_00408180 },
        { 0x005746f4u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574700u, (void *)&NetHandlerFactory_00408180 },
        { 0x0057470cu, (void *)&NetHandlerFactory_00408180 },
        { 0x00574718u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574724u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574730u, (void *)&NetHandlerFactory_00408180 },
        { 0x0057473cu, (void *)&NetHandlerFactory_00408180 },
        { 0x00574748u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574754u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574760u, (void *)&NetHandlerFactory_00408180 },
        { 0x0057476cu, (void *)&NetHandlerFactory_00408180 },
        { 0x00574778u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574784u, (void *)&NetHandlerFactory_00408180 },
        { 0x00574790u, (void *)&NetHandlerFactory_00408180 },
        { 0x0057479cu, (void *)&NetHandlerFactory_00408180 },
        { 0x005747a8u, (void *)&NetHandlerFactory_00408180 },
        { 0x005747b4u, (void *)&NetHandlerFactory_00409590 },
        { 0x005747c0u, (void *)&NetHandlerFactory_00409590 },
        { 0x005747ccu, (void *)&NetHandlerFactory_00409590 },
        { 0x005747d8u, (void *)&NetHandlerFactory_00409590 },
        { 0x005747e4u, (void *)&NetHandlerFactory_0040dd40 },
        { 0x005747f0u, (void *)&NetHandlerFactory_0040b0a0 },
        { 0x005747fcu, (void *)&NetHandlerFactory_0040b0a0 },
        { 0x00574808u, (void *)&NetHandlerFactory_0040ad00 },
        { 0x00574814u, (void *)&NetHandlerFactory_0040c280 },
        { 0x00574820u, (void *)&NetHandlerFactory_0040eda0 },
        { 0x0057482cu, (void *)&NetHandlerFactory_0040d860 },
        { 0x00574838u, (void *)&NetHandlerFactory_0040d860 },
        { 0x00574844u, (void *)&NetHandlerFactory_0040d890 },
        { 0x00574850u, (void *)&NetHandlerFactory_0040d890 },
        { 0x0057485cu, (void *)&NetHandlerFactory_0040ccb0 },
        { 0x00574868u, (void *)&NetHandlerFactory_0040ccb0 },
        { 0x00574874u, (void *)&NetHandlerFactory_0040ccb0 },
        { 0x00574880u, (void *)&NetHandlerFactory_0040a960 },
        { 0x0057488cu, (void *)&NetHandlerFactory_0040a960 },
        { 0x00574898u, (void *)&NetHandlerFactory_0040bda0 },
        { 0x005748a4u, (void *)&NetHandlerFactory_0040e3e0 },
    };
    for (int i = 0; i < 51; i++) {
        *(void **)(uintptr_t)kTable[i].va = kTable[i].fn;
    }
}
#define kNetHandlerFactory_00407ba0 ((void *)&NetHandlerFactory_00407ba0)
#define kNetHandlerFactory_00407e20 ((void *)&NetHandlerFactory_00407e20)
#define kNetHandlerFactory_00408a50 ((void *)&NetHandlerFactory_00408a50)
#define kNetHandlerFactory_0040c010 ((void *)&NetHandlerFactory_0040c010)
#define kNetHandlerFactory_0040d100 ((void *)&NetHandlerFactory_0040d100)
#else
#define kNetHandlerFactory_00407ba0 RE_FUNC(void *, 0x00407ba0)
#define kNetHandlerFactory_00407e20 RE_FUNC(void *, 0x00407e20)
#define kNetHandlerFactory_00408a50 RE_FUNC(void *, 0x00408a50)
#define kNetHandlerFactory_0040c010 RE_FUNC(void *, 0x0040c010)
#define kNetHandlerFactory_0040d100 RE_FUNC(void *, 0x0040d100)
#endif

// same-TU definitions, chunk-1 convention forward declarations (net_sync.cpp:144):
CDynArray *__attribute__((fastcall)) CDynArray_Create(int32_t nElemSize, int32_t nCapacity,
                                                      int32_t nGrowBy, int32_t bZeroInit);
void __attribute__((thiscall)) CDynArray_Destroy(CDynArray *self);
void __attribute__((thiscall)) CNetBandwidthStats_Clear(CNetBandwidthStats *self);
void __attribute__((thiscall)) CNetTransport_Dtor(CNetTransport *self);
typedef void (__attribute__((thiscall)) *HandlerScalarDeletingDtorFn)(void *, uint32_t);

// 0x0040f450: __attribute__((thiscall))(CNetTransport *ECX, IDirectPlay3A_Re *pDP,
// CNetPacketDispatcher *pDispatcher, uint32_t dwKeepAliveParam), RET 0xc. Master
// transport constructor. ASM-checked IN FULL this session (0x0040f450..f8ee): every
// sub-object call below with its push order, the 10 stack-built handler entries
// (0x0040f5d8..f735, literal factories 0x00407e20/0x00408a50/0x0040d100/0x00407ba0/
// 0x0040c010, entries[3].uWireOpcode = 0x484b at 0x0040f62a, the six lazy gate CALLs
// 0x00407520 before map[7/6/5/4/3/1]), AddRef [EDX+0x4] with pDP non-NULL gate, the
// Mem_Alloc(0x18)+Ctor dispatcher fallback, the pSortedTable / delete-old-handler /
// replace-or-CDynArray_InsertAt(-1) registration loop (0x0040f777..f8a1) and the CS/
// receiver tail fields. Quirks kept: CNetBandwidthStats_Clear is called TWICE
// (0x0040f4a0/4a7); bNeedsRebuild is stored through EAX without a NULL check even
// when the dispatcher is NULL (0x0040f785 MOV [EAX+0xc],1); an InsertAt failure
// BREAKS the whole registration loop (0x0040f888 JZ 0x0040f8a7).
CNetTransport *__attribute__((thiscall)) CNetTransport_Ctor(CNetTransport *self,
                                                            IDirectPlay3A_Re *pDP,
                                                            CNetPacketDispatcher *pDispatcher,
                                                            uint32_t dwKeepAliveParam)
{
    // 0x0040f460..493: sub-objects (callee-pops verified: no ADD ESP after any)
    CNetPlayerTable_Ctor(&self->playerTable, pDP, 4, -1);      // 0x0040f460..68
    CQuantizationTable_Init(&self->quantTable, 4);             // 0x0040f46d..72
    CNetKeepAliveTimer_Init(&self->keepAliveTimer, dwKeepAliveParam); // 0x0040f47e..82
    self->dwKeepAliveParam = dwKeepAliveParam;                 // 0x0040f48d
    CNetSessionDesc_Init(&self->sessionDesc);                  // 0x0040f487..93

    // 0x0040f498..4c3: bandwidth stats (clear twice - original quirk)
    CNetBandwidthStats_Clear(&self->bandwidthStats);           // 0x0040f4a0
    CNetBandwidthStats_Clear(&self->bandwidthStats);           // 0x0040f4a7
    self->bandwidthStats.dwNextUpdateTick = 0;                 // 0x0040f4b4
    self->bandwidthStats.dwLastUpdateTick = 0;
    self->bandwidthStats.nBytesPerSec = 0;
    self->bandwidthStats.dwAccumBytes = 0;                     // 0x0040f4bd (+0x70)
    self->bandwidthStats.dwAccumTimeMs = 0;                    // 0x0040f4c0 (+0x6c)
    self->bandwidthStats.unk_80 = 0;

    // 0x0040f4c9..500: unreliable send node pool (0x18-byte nodes, 0x10/block)
    self->freeListUnreliableNodes.nBlockCount = 0x10;          // 0x0040f4d5
    self->freeListUnreliableNodes.pFreeHead = NULL;            // 0x0040f4db
    self->freeListUnreliableNodes.pBlockArray = CDynArray_Create(4, 8, 4, 0); // 0x0040f4e1
    for (int i = 0; i < 3; i++) {                              // 0x0040f4f7..00
        self->unreliableQueues[i].pTail = NULL;
        self->unreliableQueues[i].pHead = NULL;
    }

    // 0x0040f502..52c: reliable retry pool + queue
    self->freeListReliableNodes.nBlockCount = 0x10;            // 0x0040f50f
    self->freeListReliableNodes.pFreeHead = NULL;              // 0x0040f515
    self->freeListReliableNodes.pBlockArray = CDynArray_Create(4, 8, 4, 0); // 0x0040f51b
    self->reliableRetryQueue.pTail = NULL;                     // 0x0040f526
    self->reliableRetryQueue.pHead = NULL;                     // 0x0040f52c

    // 0x0040f532..543: coalesce send buffers
    for (int i = 0; i < 5; i++)
        self->coalesceBuffers[i].pBuffer = NULL;

    // 0x0040f545..59f: packet heap - 0x20-node blocks, one 512 KiB raw buffer,
    // the first block starts free-listed with the whole buffer.
    self->packetHeap.freeListNodes.nBlockCount = 0x20;         // 0x0040f558
    self->packetHeap.freeListNodes.pFreeHead = NULL;           // 0x0040f55f
    self->packetHeap.freeListNodes.pBlockArray = CDynArray_Create(4, 8, 4, 0); // 0x0040f561
    self->packetHeap.pRawBuffer = (uint8_t *)CRT_malloc(0x80000); // 0x0040f566..78
    SNetPacketHeapNode *pInit = (SNetPacketHeapNode *)
        CFreeListPool_Alloc(&self->packetHeap.freeListNodes);  // 0x0040f57e (0x004120c0)
    pInit->nSize = 0x80000;                                    // 0x0040f589
    pInit->pData = self->packetHeap.pRawBuffer;                // 0x0040f590
    pInit->pNext = NULL;                                       // 0x0040f592
    pInit->pPrev = NULL;                                       // 0x0040f595
    self->packetHeap.pFreeBlocksHead = pInit;                  // 0x0040f599
    self->packetHeap.pUsedBlocksHead = NULL;                   // 0x0040f59f

    // 0x0040f5a5..5e7: duplicate-seq-id filter (hash header at +0x440, buckets
    // via CHashTable_Init(0x100), purge interval 120000 ms)
    self->seqIdHashTable.freeListNodes.nBlockCount = 0x10;     // 0x0040f5b1
    self->seqIdHashTable.freeListNodes.pFreeHead = NULL;       // 0x0040f5b7
    self->seqIdHashTable.freeListNodes.pBlockArray = CDynArray_Create(4, 8, 4, 0); // 0x0040f5bd
    CHashTable_Init(&self->seqIdHashTable.hash, 0x100);        // 0x0040f5cd (ECX=+0x440)
    self->seqIdHashTable.dwPurgeInterval = 120000;             // 0x0040f5dd (0x1d4c0)
    self->seqIdHashTable.dwNextPurgeTick = 0;                  // 0x0040f5e7

    self->vtable = g_p_53b5d8;                         // 0x0040f5ed

    // 0x0040f5f3..f725: ten initial handler registrations (logical opcodes;
    // the wire map is consulted for the six dynamic ones after each lazy gate)
    SNetHandlerEntry entries[10];
    entries[0].uWireOpcode = 0x03;   entries[0].pfnFactory = kNetHandlerFactory_00407e20; entries[0].pHandlerObj = NULL;
    entries[1].uWireOpcode = 0x05;   entries[1].pfnFactory = kNetHandlerFactory_00407e20; entries[1].pHandlerObj = NULL;
    entries[2].uWireOpcode = 0x31;   entries[2].pfnFactory = kNetHandlerFactory_00407e20; entries[2].pHandlerObj = NULL;
    entries[3].uWireOpcode = 0x484b; entries[3].pfnFactory = kNetHandlerFactory_00408a50; entries[3].pHandlerObj = NULL; // 0x0040f62a

    if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x0040f63e/40
    entries[4].uWireOpcode = g_abyWireOpcodeTable_573d3c[0x07];         // 0x0040f651
    entries[4].pfnFactory = kNetHandlerFactory_0040d100;               // 0x0040f65f
    entries[4].pHandlerObj = NULL;
    if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x0040f667/69
    entries[5].uWireOpcode = g_abyWireOpcodeTable_573d3c[0x06];         // 0x0040f67d
    entries[5].pfnFactory = kNetHandlerFactory_0040d100;               // 0x0040f680
    entries[5].pHandlerObj = NULL;
    if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x0040f68c/8e
    entries[6].uWireOpcode = g_abyWireOpcodeTable_573d3c[0x05];         // 0x0040f69b
    entries[6].pfnFactory = kNetHandlerFactory_0040d100;               // 0x0040f69e
    entries[6].pHandlerObj = NULL;
    if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x0040f6b1/b3
    entries[7].uWireOpcode = g_abyWireOpcodeTable_573d3c[0x04];         // 0x0040f6c4
    entries[7].pfnFactory = kNetHandlerFactory_00407ba0;               // 0x0040f6d2
    entries[7].pHandlerObj = NULL;
    if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x0040f6da/dc
    entries[8].uWireOpcode = g_abyWireOpcodeTable_573d3c[0x03];         // 0x0040f6f0
    entries[8].pfnFactory = kNetHandlerFactory_00407ba0;               // 0x0040f6f3
    entries[8].pHandlerObj = NULL;
    if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x0040f708/0a
    entries[9].uWireOpcode = g_abyWireOpcodeTable_573d3c[0x01];         // 0x0040f717
    entries[9].pfnFactory = kNetHandlerFactory_0040c010;               // 0x0040f71a
    entries[9].pHandlerObj = NULL;

    // 0x0040f72c..747: DirectPlay AddRef (stdcall slot +0x04), store +0x88
    self->pDirectPlay3 = pDP;
    if (pDP != NULL)
        pDP->lpVtbl->AddRef(pDP);

    self->dpidDummyGroup = 0;                                  // 0x0040f751
    self->playerTable.pOwner = self;                           // 0x0040f759 MOV [EBX+8],EBX

    // 0x0040f757..77b: dispatcher fallback - Mem_Alloc(0x18) + 0x004077e0 Ctor
    if (pDispatcher == NULL) {
        void *mem = Mem_Alloc(0x18);                           // 0x0040f75e..60
        pDispatcher = (mem != NULL) ? (CNetPacketDispatcher *)CNetPacketDispatcher_Ctor(mem)
                                    : NULL;                    // 0x0040f76c..6e
    }
    self->pPacketDispatcher = pDispatcher;                     // 0x0040f77b
    pDispatcher->bNeedsRebuild = 1;                            // 0x0040f785 (no NULL check - original)

    // 0x0040f78c..8a1: registration loop over the 10 entries
    for (int i = 0; i < 10; i++) {
        CDynArray *arr = pDispatcher->pArray;
        int nCount = (arr != NULL) ? arr->nCount : 0;          // 0x0040f79c..a5
        SNetHandlerEntry *table = (arr != NULL) ? (SNetHandlerEntry *)arr->pData : NULL; // 0x0040f7a7..b1

        int foundIdx = -1;                                     // 0x0040f7d0 path
        for (int j = 0; j < nCount; j++) {                     // 0x0040f7bd..cb
            if (table[j].uWireOpcode == entries[i].uWireOpcode) {
                foundIdx = j;
                break;                                         // 0x0040f8f1
            }
        }

        if (foundIdx >= 0) {
            pDispatcher->pSortedTable = table;                 // 0x0040f7e6..ec
            if (table != NULL && table[foundIdx].pHandlerObj != NULL) { // 0x0040f7e6..fd
                void *pOld = table[foundIdx].pHandlerObj;
                // 0x0040f7ff..803: MOV EAX,[ECX] then CALL [EAX] with PUSH 1 - the
                // object's vtable slot 0 (scalar deleting dtor), double dereference
                // like the same pattern at 0x004163e0 (below, line ~6479).
                HandlerScalarDeletingDtorFn dtorFn =
                    **(HandlerScalarDeletingDtorFn **)pOld;
                dtorFn(pOld, 1);
                pDispatcher->pSortedTable[foundIdx].pHandlerObj = NULL; // 0x0040f805..0c
                pDispatcher->nSortedCount =                     // 0x0040f810..21
                    (pDispatcher->pArray != NULL) ? pDispatcher->pArray->nCount : 0;
                for (int k = 0; k < pDispatcher->nSortedCount; k++) { // 0x0040f828..48
                    if (pDispatcher->pSortedTable[k].pfnFactory ==
                        pDispatcher->pSortedTable[foundIdx].pfnFactory)
                        pDispatcher->pSortedTable[k].pHandlerObj = NULL;
                }
            }
            // 0x0040f84e..877: replace the slot, copying pArray->nElemSize bytes
            if (pDispatcher->pArray != NULL && foundIdx < pDispatcher->pArray->nCount) {
                CDynArray *a = pDispatcher->pArray;
                memcpy((uint8_t *)a->pData + (size_t)foundIdx * (size_t)a->nElemSize,
                       &entries[i], (size_t)a->nElemSize);
            }
        } else {
            if (!CDynArray_InsertAt(arr, &entries[i], -1))     // 0x0040f881
                break;                                         // 0x0040f888 JZ 0x0040f8a7
        }
    }

    // 0x0040f8a7..8dd: receiver fields + csRecvQueue init (IAT [0x00600588])
    self->hRecvEvent = NULL;
    self->hWorkerThread = (uintptr_t)-1;                       // 0x0040f8b4
    InitializeCriticalSection(&self->csRecvQueue);             // 0x0040f8b3..be
    self->unk_21c = 0;
    self->pRecvRingBufferStart = NULL;
    self->nRecvQueuedPackets = 0;
    self->nRecvQueuedBytes = 0;
    self->nUpdateRecursionGuard = 0;
    return self;                                               // 0x0040f8e4 MOV EAX,EBX; RET 0xc
}
RE_REPLACE_SIG(0x0040f450, CNetTransport_Ctor, "src/game/net_transport.cpp", "8b44240481");

// 0x0040f900: __attribute__((fastcall))(int nElemSize ECX, int nCapacity EDX,
// int nGrowBy, int bZeroInit), RET 8. Header {0x18 via CRT_malloc} + element
// buffer {nCapacity*nElemSize via CRT_malloc}; header store pData BEFORE the
// NULL test (0x0040f937), buffer-failure frees the header and returns NULL
// (0x0040f93b), STOSD/STOSB zero-fill iff bZeroInit (0x0040f971..81). Canonical
// name/ABI from scenevis.cpp:684 (RET 8 verified against the RET bytes 0x0040f98a).
CDynArray *__attribute__((fastcall)) CDynArray_Create(int32_t nElemSize, int32_t nCapacity,
                                                      int32_t nGrowBy, int32_t bZeroInit)
{
    CDynArray *arr = (CDynArray *)CRT_malloc(0x18);            // 0x0040f909..16
    if (arr == NULL)
        return NULL;                                           // 0x0040f91d..22
    int totalBytes = nCapacity * nElemSize;                    // 0x0040f925..27 IMUL
    void *data = CRT_malloc((size_t)totalBytes);               // 0x0040f92b..32
    arr->pData = data;                                         // 0x0040f937
    if (data == NULL) {
        Mem_Free(arr);                                         // 0x0040f93c
        return NULL;                                           // 0x0040f944..4b
    }
    arr->nElemSize = nElemSize;                                // 0x0040f956 (scratch slot)
    arr->nCount = 0;                                           // 0x0040f95f
    arr->nCapacity = nCapacity;                                // 0x0040f966 (EDX)
    arr->nGrowBy = nGrowBy;                                    // 0x0040f969 (stack arg 3)
    arr->bZeroInit = bZeroInit;                                // 0x0040f96c (stack arg 4)
    if (bZeroInit != 0)                                        // 0x0040f96f
        memset(data, 0, (size_t)totalBytes);                   // 0x0040f971..81
    return arr;                                                // 0x0040f983
}
RE_REPLACE_SIG(0x0040f900, CDynArray_Create, "src/game/net_transport.cpp", "5153555657");

// 0x0040f990: __attribute__((thiscall))(CNetBandwidthStats *ECX), bare RET.
// Zeroes the 19 DWORDs +0x00..+0x48 in the original shuffled order, leaves
// +0x4c..+0x80 alone (asm 0x0040f990..ca read this session; the write order is
// cosmetic - every one is [ECX+off] with EAX=0). SELF-TESTED (st_net_transport.cpp).
void __attribute__((thiscall)) CNetBandwidthStats_Clear(CNetBandwidthStats *self)
{
    self->unk_04 = 0;              self->nPacketsSent = 0;    // 0x0040f992/95
    self->unk_0c = 0;              self->nBytesSentThisFrame = 0; // 0x0040f997/9a
    self->unk_1c = 0;              self->unk_18 = 0;          // 0x0040f99d/a0
    self->unk_14 = 0;              self->unk_10 = 0;          // 0x0040f9a3/a6
    self->unk_28 = 0;              self->unk_24 = 0;          // 0x0040f9a9/ac
    self->unk_20 = 0;                                          // 0x0040f9af
    self->unk_30 = 0;              self->unk_2c = 0;          // 0x0040f9b2/b5
    self->unk_34 = 0;              self->unk_38 = 0;          // 0x0040f9b8/bb
    self->unk_40 = 0;              self->unk_3c = 0;          // 0x0040f9be/c1
    self->unk_44 = 0;              self->unk_48 = 0;          // 0x0040f9c4/c7
}
RE_REPLACE_SIG(0x0040f990, CNetBandwidthStats_Clear, "src/game/net_transport.cpp", "33c0894104");

// 0x0040f9d0: __attribute__((thiscall))(CNetTransport *ECX, uint32_t flags), RET 4.
// Scalar deleting destructor: Dtor body, then Mem_Free(self) iff flags&1
// (TEST byte [ESP+8],1 at 0x0040f9d8); returns self (0x0040f9e8 MOV EAX,ESI).
// ASM-checked this session (0x0040f9d0..eb).
CNetTransport *__attribute__((thiscall)) CNetTransport_ScalarDeletingDtor(CNetTransport *self,
                                                                         uint32_t flags)
{
    CNetTransport_Dtor(self);                                  // 0x0040f9d3 (ECX=ESI=self)
    if ((flags & 1) != 0)
        Mem_Free(self);                                        // 0x0040f9df..e5
    return self;
}
RE_REPLACE_SIG(0x0040f9d0, CNetTransport_ScalarDeletingDtor, "src/game/net_transport.cpp", "568bf1e818");

// 0x0040f9f0: __attribute__((thiscall))(CNetTransport *ECX), bare RET. Transport
// destructor. ASM-checked IN FULL this session (0x0040f9f0..0040fbc3): base vtable
// 0x0053b5d8, NullSub_00403f60(ECX=self), worker-thread exit signal + SetEvent
// ([0x00600580]) gated on hWorkerThread != -1, DestroyGroup [DP vtbl +0x20] iff
// dpidDummyGroup, Release [+0x08], CloseHandle ([0x00600584]) of hRecvEvent,
// then the free chains: hash buckets + seq pool blocks + CDynArray_Destroy call,
// packet-heap buffer + blocks + CDynArray_Destroy call, 5 coalesce buffers
// REVERSE order (0x2ec..0x26c, 0x0040faf3 loop), reliable blocks + INLINE array
// destroy (0x0040fb33..52), unreliable blocks + inline destroy (0x0040fb83..a2),
// and the three sub-object dtors sessionDesc(+0x94)/quantTable(+0x4c)/
// playerTable(+0x04). The seq/packet pools free their blocks through
// 0x0040fbd0 (called), the reliable/unreliable pools inline the same shape -
// both kept faithful.
void __attribute__((thiscall)) CNetTransport_Dtor(CNetTransport *self)
{
    self->vtable = g_p_53b5d8;                         // 0x0040f9f5
    NullSub_00403f60(self);                                    // 0x0040f9fb

    if (self->hWorkerThread != (uintptr_t)-1) {                // 0x0040fa00
        self->bWorkerThreadExitRequested = 1;                  // 0x0040fa0f
        SetEvent(self->hRecvEvent);                            // 0x0040fa1a [0x00600580]
    }

    if (self->dpidDummyGroup != 0) {                           // 0x0040fa20
        self->pDirectPlay3->lpVtbl->DestroyGroup(self->pDirectPlay3,
                                                 self->dpidDummyGroup); // 0x0040fa34 [EDX+0x20]
    }
    if (self->pDirectPlay3 != NULL)
        self->pDirectPlay3->lpVtbl->Release(self->pDirectPlay3); // 0x0040fa44 [ECX+0x08]
    if (self->hRecvEvent != NULL)
        CloseHandle(self->hRecvEvent);                         // 0x0040fa52 [0x00600584]

    Mem_Free(self->seqIdHashTable.hash.ppBuckets);             // 0x0040fa58 (+0x444)
    CDynArray *arr = self->seqIdHashTable.freeListNodes.pBlockArray; // +0x43c
    int n = (arr != NULL) ? arr->nCount : 0;                   // 0x0040fa6d..76
    void **pp = (arr != NULL) ? (void **)arr->pData : NULL;    // 0x0040fa78..7c
    for (int i = 0; i < n; i++)                                // 0x0040fa84..93
        Mem_Free(pp[i]);
    CDynArray_Destroy(self->seqIdHashTable.freeListNodes.pBlockArray); // 0x0040fa9b

    Mem_Free(self->packetHeap.pRawBuffer);                     // 0x0040faa0 (+0x30c)
    arr = self->packetHeap.freeListNodes.pBlockArray;          // +0x318
    n = (arr != NULL) ? arr->nCount : 0;
    pp = (arr != NULL) ? (void **)arr->pData : NULL;
    for (int i = 0; i < n; i++)                                // 0x0040facc..db
        Mem_Free(pp[i]);
    CDynArray_Destroy(self->packetHeap.freeListNodes.pBlockArray); // 0x0040fae3

    for (int i = 4; i >= 0; i--)                               // 0x0040faee..03
        Mem_Free(self->coalesceBuffers[i].pBuffer);

    arr = self->freeListReliableNodes.pBlockArray;             // +0x25c
    n = (arr != NULL) ? arr->nCount : 0;
    pp = (arr != NULL) ? (void **)arr->pData : NULL;
    for (int i = 0; i < n; i++)                                // 0x0040fb22..31
        Mem_Free(pp[i]);
    if (self->freeListReliableNodes.pBlockArray != NULL) {     // 0x0040fb39 (inline destroy)
        if (self->freeListReliableNodes.pBlockArray->pData != NULL)
            Mem_Free(self->freeListReliableNodes.pBlockArray->pData);
        Mem_Free(self->freeListReliableNodes.pBlockArray);
    }

    arr = self->freeListUnreliableNodes.pBlockArray;           // +0x238
    n = (arr != NULL) ? arr->nCount : 0;
    pp = (arr != NULL) ? (void **)arr->pData : NULL;
    for (int i = 0; i < n; i++)                                // 0x0040fb72..81
        Mem_Free(pp[i]);
    if (self->freeListUnreliableNodes.pBlockArray != NULL) {   // 0x0040fb89 (inline destroy)
        if (self->freeListUnreliableNodes.pBlockArray->pData != NULL)
            Mem_Free(self->freeListUnreliableNodes.pBlockArray->pData);
        Mem_Free(self->freeListUnreliableNodes.pBlockArray);
    }

    CNetSessionDesc_FreeStrings(&self->sessionDesc);           // 0x0040fba5..ab
    CQuantizationTable_Free(&self->quantTable);                // 0x0040fbb0..b3
    CNetPlayerTable_Dtor(&self->playerTable);                  // 0x0040fbb8..bb
}
RE_REPLACE_SIG(0x0040f9f0, CNetTransport_Dtor, "src/game/net_transport.cpp", "538bd95657");

// 0x0040fbd0: __attribute__((thiscall))(CDynArray *ECX), bare RET. Frees the
// element buffer (if non-NULL) then the header; NULL self is a no-op
// (0x0040fbd3 TEST). Canonical name/ABI from scenevis.cpp:685.
void __attribute__((thiscall)) CDynArray_Destroy(CDynArray *self)
{
    if (self != NULL) {
        if (self->pData != NULL)
            Mem_Free(self->pData);                             // 0x0040fbdd..e3
        Mem_Free(self);                                        // 0x0040fbe6..ec
    }
}
RE_REPLACE_SIG(0x0040fbd0, CDynArray_Destroy, "src/game/net_transport.cpp", "568bf185f6");

// ===========================================================================
// P119d/P119e chunk (session 349). Canonical names = the mpsetup.cpp RE_FUNC
// macros at 2800/739 (call sites 0x00511660/65, 0x00518106 keep working through
// the JMP). Bodies below: 0x0040fc00/0x0040fc80 are SELF-TESTED since 136c chunk
// 1 (session 363) via mock DP vtables in st_net_transport.cpp (CreateGroup stub
// checks the pushed 6 args, DestroyGroup the 2); the rest stay NOT-TESTABLE,
// checked against decomp/strat_all.asm in session 349 (audit OK, per chunk 4).
// ===========================================================================

// 0x0040fc00: __thiscall(CNetTransport *ECX), RET 0. Host-only session-join
// lock: creates a dummy DP group named "locked" (string 0x005416a0, read this
// session). ASM-checked: +0x138==0 -> return 1 (0x0040fc09); +0x1cc!=0 ->
// return 1 (0x0040fc24); stack SNetDPName {0x10,0,0x005416a0,0x005416a0};
// CALL [vtable+0x14] CreateGroup(pDP, &[ECX+0x1cc], &name, NULL, 0, 0) at
// 0x0040fc64; return hr==0 (XOR/TEST/SETZ 0x0040fc67..6c).
int __attribute__((thiscall)) CNetTransport_LockSessionViaDummyGroup(CNetTransport *self)
{
    // 0x0040fc00/0x0040fc18: only the host, and only once
    if (self->bIsHost == 0 || self->dpidDummyGroup != 0) {
        return 1;
    }

    // 0x0040fc32..57: SNetDPName on the stack, short == long == "locked"
    SNetDPName groupName;
    groupName.dwSize = 0x10;                       // 0x0040fc4f MOV [ESP+0x10],0x10
    groupName.dwFlags = 0;                         // 0x0040fc57
    groupName.lpszShortNameA = kStr_5416a0; // "locked" (0x0040fc39)
    groupName.lpszLongNameA = kStr_5416a0;  // (0x0040fc3d)

    // 0x0040fc64: CALL [ECX+0x14] (IDirectPlay CreateGroup)
    IDirectPlay3A_Re *pDP = self->pDirectPlay3;
    HRESULT hr = pDP->lpVtbl->CreateGroup(pDP, &self->dpidDummyGroup, &groupName,
                                          NULL, 0, 0);
    // 0x0040fc67..6c: SETZ -> 1 iff DP_OK
    return (hr == 0) ? 1 : 0;
}
RE_REPLACE_SIG(0x0040fc00, CNetTransport_LockSessionViaDummyGroup, "src/game/net_transport.cpp", "8b81380100");

// 0x0040fc80: __thiscall(CNetTransport *ECX), RET 0. Opposite of the lock:
// DESTROYs the "locked" dummy group. ASM-checked: gate +0x138!=0 && +0x1cc!=0
// (0x0040fc89/95), CALL [EDX+0x20] DestroyGroup(pDP, dpidDummyGroup) at
// 0x0040fca1, store 0 to +0x1cc at 0x0040fca4, always returns 1 (0x0040fcae).
int __attribute__((thiscall)) CNetTransport_UnlockSessionViaDummyGroup(CNetTransport *self)
{
    if (self->bIsHost != 0 && self->dpidDummyGroup != 0) {
        IDirectPlay3A_Re *pDP = self->pDirectPlay3;
        // 0x0040fca1: CALL [EDX+0x20] (IDirectPlay DestroyGroup)
        pDP->lpVtbl->DestroyGroup(pDP, self->dpidDummyGroup);
        self->dpidDummyGroup = 0; // 0x0040fca4
    }
    return 1;
}
RE_REPLACE_SIG(0x0040fc80, CNetTransport_UnlockSessionViaDummyGroup, "src/game/net_transport.cpp", "568bf18b86");

// ---- callees used by the P119d/P119e bodies (not rebuilt yet) ----
#define CNetSessionDesc_Assign          RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *, const CNetSessionDesc *), 0x00405d60) // RET 4; already hooked in net_sync.cpp:3529 (canonical name), call goes through its JMP
#define NullSub_DebugLogStub            RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200) // bare RET + pad no-op; hooked in net_sync.cpp:2932. Callers below pass (const char *)self as 1st stack arg matching 0x0040fd95/0x0040fda7 (PUSH fmt, PUSH ESI, CALL 0x00404200, ADD ESP,0xc)
#define CNetPlayerTable_SetLocalPlayerDPID RE_FUNC(void (__attribute__((thiscall)) *)(CNetPlayerTable *, uint32_t *), 0x00412a40) // 0x0040ff3b, no caller cleanup -> RET 4
#define CNetPlayerTable_AddPlayer       RE_FUNC(int (__attribute__((thiscall)) *)(CNetPlayerTable *, uint32_t *, char *), 0x00412f40) // 0x0040ff52 (PUSH name, PUSH &dpid), RET 8
#define CNetTransport_InitSendBuffersAndRateLimits RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *), 0x004141e0) // 0x0040ff59
// forward: the 0x0040fcc0 Open below calls the 0x0040fea0 worker-spawner defined above
int __attribute__((thiscall)) CNetTransport_CreateLocalPlayerAndStartWorker(CNetTransport *self,
                                                                            char *lpszShortName, char *lpszLongName);

// 0x0040fea0: __thiscall(CNetTransport *ECX, char *shortName, char *longName),
// RET 0x8 (0x0040ff02/ff2e/ff98). ASM-checked this session: CreateEventA(NULL,
// FALSE, FALSE, NULL) via IAT [0x0060057c] at 0x0040fee4 iff +0x1f4==0, fail ->
// 0; stack SNetDPName {0x10,0,short,long}; CALL [EDX+0x18] CreatePlayer(pDP,
// &dpidLocal, &name, hRecvEvent, NULL, 0, 0) at 0x0040ff1f, fail -> 0;
// 0x00412a40(table=self+4, &dpidLocal); host-only 0x00412f40(table, &dpidLocal,
// short) (gate +0x138 at 0x0040ff40); 0x004141e0(self); +0x200=0 and +0x1fc=0
// (0x0040ff66/70) BEFORE _beginthread(0x00413c20, 0, self) 0x005287c0 at
// 0x0040ff7a; store result to +0x1f8, return !=-1 (CMP -1/SETNZ 0x0040ff84/90).
int __attribute__((thiscall)) CNetTransport_CreateLocalPlayerAndStartWorker(CNetTransport *self,
                                                                            char *lpszShortName, char *lpszLongName)
{
    // 0x0040fea3..bd + 0x0040feca..d6: stack SNetDPName zeroed then filled
    SNetDPName playerName;
    playerName.dwSize = 0x10;              // 0x0040feca MOV [ESP+0xc],0x10
    playerName.dwFlags = 0;
    playerName.lpszShortNameA = lpszShortName; // 0x0040fed2 MOV EBP arg
    playerName.lpszLongNameA = lpszLongName;   // 0x0040fed6 MOV ECX arg

    // 0x0040fec1..ea: create the DP receive event once (4 PUSH 0 + CALL
    // [0x0060057c] = CreateEventA(NULL, FALSE, FALSE, NULL))
    if (self->hRecvEvent == NULL) {
        self->hRecvEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    }
    if (self->hRecvEvent == NULL) {
        return 0; // 0x0040fef8
    }

    // 0x0040ff05..1f: CreatePlayer; dpidLocal is a local (LEA [ESP+0x1c]), NOT
    // transport+0x2c yet - 0x00412a40 stores it there.
    uint32_t dpidLocal = 0;
    IDirectPlay3A_Re *pDP = self->pDirectPlay3;
    HRESULT hr = pDP->lpVtbl->CreatePlayer(pDP, &dpidLocal, &playerName,
                                           self->hRecvEvent, NULL, 0, 0);
    if (hr != 0) {
        return 0; // 0x0040ff22
    }

    // 0x0040ff3b: CNetPlayerTable_SetLocalPlayerDPID(self+4, &dpidLocal)
    CNetPlayerTable_SetLocalPlayerDPID(&self->playerTable, &dpidLocal);
    // 0x0040ff40..52: host only: AddPlayer(table, &dpidLocal, shortName)
    if (self->bIsHost != 0) {
        CNetPlayerTable_AddPlayer(&self->playerTable, &dpidLocal, lpszShortName);
    }

    // 0x0040ff57: send buffers/rate limits; then exit flag + running flag = 0
    // (0x0040ff66/+0x1fc 0x0040ff70) before spawning the worker.
    CNetTransport_InitSendBuffersAndRateLimits(self);
    self->bWorkerThreadExitRequested = 0;
    self->bWorkerThreadRunning = 0;
    // 0x0040ff5e..7a: _beginthread(worker 0x00413c20, 0 stack, self)
#ifdef STRAT_STANDALONE
    self->hWorkerThread = CRT_beginthread(NetWorkerThread_00413c20, 0, self);
#else
    self->hWorkerThread = CRT_beginthread(RE_FUNC(ThreadProcFn, 0x00413c20), 0, self);
#endif
    // 0x0040ff84..90: 1 iff hWorkerThread != -1
    return (self->hWorkerThread != (uintptr_t)-1) ? 1 : 0;
}
RE_REPLACE_SIG(0x0040fea0, CNetTransport_CreateLocalPlayerAndStartWorker, "src/game/net_transport.cpp", "83ec1033c0");

// 0x0040ffa0: __thiscall(CNetTransport *ECX), RET 0. ASM-checked this session:
// +0x88==NULL -> return 1 (0x0040ffa9/ad); ECX=[ESI+0x2c] (playerTable
// dpidLocalPlayer) != 0 -> CALL [EDX+0x24] DestroyPlayer at 0x0040ffbf; then
// RE-READ +0x88 (0x0040ffc2) and CALL [EAX+0x10] Close at 0x0040ffcb; return
// hr==0 via NEG/SBB/INC (0x0040ffce..d3).
int __attribute__((thiscall)) CNetTransport_CloseDirectPlaySession(CNetTransport *self)
{
    IDirectPlay3A_Re *pDP = self->pDirectPlay3; // 0x0040ffa3
    if (pDP == NULL) {
        return 1; // 0x0040ffad
    }

    if (self->playerTable.dpidLocalPlayer != 0) { // 0x0040ffb4..b7 ([ESI+0x2c])
        // 0x0040ffbf: CALL [EDX+0x24] (IDirectPlay DestroyPlayer)
        pDP->lpVtbl->DestroyPlayer(pDP, self->playerTable.dpidLocalPlayer);
    }

    // 0x0040ffc2: reload [ESI+0x88] (matches original; no cached pDP reuse),
    // then 0x0040ffcb CALL [EAX+0x10] Close - exactly ONE call
    HRESULT hr = self->pDirectPlay3->lpVtbl->Close(self->pDirectPlay3);
    return (hr == 0) ? 1 : 0; // 0x0040ffce..d3 NEG/SBB/INC
}
RE_REPLACE_SIG(0x0040ffa0, CNetTransport_CloseDirectPlaySession, "src/game/net_transport.cpp", "568bf18b86");

// 0x0040fcc0: __thiscall(CNetTransport *ECX, const CNetSessionDesc *desc,
// int bIsHost, char *shortName, char *longName), RET 0x10. ASM-checked IN FULL
// this session (0x0040fcc0..fe9c): Assign 0x00405d60 ECX=&[ESI+0x94] (0x0040fcc9);
// Open [ECX+0x60] flags = SETNZ(bIsHost)+1 = host 2 / join 1 (0x0040fce7..f3,
// fail -> 0); REP STOSD 10 dwords + dwSize=0x28 + GetCaps [ECX+0x38] flags 0
// into +0xe8 (0x0040fcfd..0fd20) then flags 1 into +0x110 (0x0040fd68..84);
// nMaxPacketSize(+0x13c) = dwMaxBufferSize(+0xf0) ? : 0x400, capped 0x4b0
// (0x0040fd23..4e); +0x140 = -1 (0x0040fd5f), +0x144 = -5 (0x0040fd92);
// 9 debug no-op logs via 0x00404200 reading +0xec bits 4/2/1 -> strings
// 0x00541778/0x00541774 and +0xf0/f4/f8/fc/0x100 (baud x100>>3 at
// 0x0040fe52..5b: LEA x5 x5, SHL 2, SHR 3 == *100u>>3); bIsHost stored to
// +0x138 at 0x0040fe8c AFTER the logs; tail CALL 0x0040fea0 (0x0040fe94).
int __attribute__((thiscall)) CNetTransport_OpenDirectPlaySession(CNetTransport *self,
        const CNetSessionDesc *pSessionDesc, int bIsHost,
        char *lpszShortName, char *lpszLongName)
{
    // 0x0040fcc9: sessionDesc = *pSessionDesc (Assign RET 4, no caller cleanup)
    CNetSessionDesc_Assign(&self->sessionDesc, pSessionDesc);

    // 0x0040fce1..f3: Open(flags): host -> 2, join -> 1 (SETNZ+INC)
    IDirectPlay3A_Re *pDP = self->pDirectPlay3;
    uint32_t dwOpenFlags = (bIsHost != 0) ? 2u : 1u;
    HRESULT hr = pDP->lpVtbl->Open(pDP, &self->sessionDesc, dwOpenFlags);
    if (hr != 0) {
        return 0; // 0x0040fcf5
    }

    // 0x0040fcfd..20: zero +0xe8 (STOSD 10), dwSize=0x28, GetCaps flags 0
    memset(&self->dpCapsUnreliable, 0, sizeof(SNetDPCaps));
    self->dpCapsUnreliable.dwSize = sizeof(SNetDPCaps); // 0x0040fd14 MOV [EDX],0x28
    pDP->lpVtbl->GetCaps(pDP, &self->dpCapsUnreliable, 0);

    // 0x0040fd23..3f: 0x400 default if dwMaxBufferSize(+0xf0)==0; 0x0040fd3f..4e: cap 0x4b0
    self->nMaxPacketSize = (self->dpCapsUnreliable.dwMaxBufferSize == 0)
                               ? 0x400 : (int32_t)self->dpCapsUnreliable.dwMaxBufferSize;
    if (self->nMaxPacketSize > 0x4b0) {
        self->nMaxPacketSize = 0x4b0;
    }
    self->nMaxUnreliablePayload = self->nMaxPacketSize - 1; // 0x0040fd5f/62

    // 0x0040fd68..84: zero +0x110, dwSize=0x28, GetCaps flags 1 (guaranteed)
    memset(&self->dpCapsReliable, 0, sizeof(SNetDPCaps));
    self->dpCapsReliable.dwSize = sizeof(SNetDPCaps);
    pDP->lpVtbl->GetCaps(pDP, &self->dpCapsReliable, 1);
    self->nMaxReliablePayload = self->nMaxPacketSize - 5; // 0x0040fd87/92/96

    // 0x0040fd8d..fe7a: the 9 debug lines (no-op stub 0x00404200, transport as
    // 1st pushed arg; strings: 0x541778 "yes" / 0x541774 "no" style pairs)
    uint32_t dwFlags = self->dpCapsUnreliable.dwFlags; // +0xec
    NullSub_DebugLogStub((const char *)self, kStr_54177c);
    NullSub_DebugLogStub((const char *)self, kStr_54175c,
        (dwFlags & 0x04) ? kStr_541778 : kStr_541774);
    NullSub_DebugLogStub((const char *)self, kStr_541744,
        (dwFlags & 0x02) ? kStr_541778 : kStr_541774);
    NullSub_DebugLogStub((const char *)self, kStr_54172c,
        (dwFlags & 0x01) ? kStr_541778 : kStr_541774);
    NullSub_DebugLogStub((const char *)self, kStr_541714, self->dpCapsUnreliable.dwMaxBufferSize);
    NullSub_DebugLogStub((const char *)self, kStr_5416fc, self->dpCapsUnreliable.dwMaxQueueSize);
    NullSub_DebugLogStub((const char *)self, kStr_5416e4, self->dpCapsUnreliable.dwMaxPlayers);
    // 0x0040fe52..5b: x*25<<2>>3 == x*100u >> 3
    NullSub_DebugLogStub((const char *)self, kStr_5416c0, (self->dpCapsUnreliable.dwHundredBaud * 100u) >> 3);
    NullSub_DebugLogStub((const char *)self, kStr_5416a8, self->dpCapsUnreliable.dwLatency);

    // 0x0040fe8c: store bIsHost only NOW (after the caps logs), then the tail
    // CALL 0x0040fea0 with the two name args.
    self->bIsHost = bIsHost;
    return CNetTransport_CreateLocalPlayerAndStartWorker(self, lpszShortName, lpszLongName);
}
RE_REPLACE_SIG(0x0040fcc0, CNetTransport_OpenDirectPlaySession, "src/game/net_transport.cpp", "8b44240453");

// ---- callees of 0x0040ffe0 (all M119 later chunks; RET n seen at THIS call
// site, no caller ADD ESP anywhere in 0x00410016..01e9 -> callee pops) ----
#define CNetPacketDispatcher_RebuildAndSortHandlerTable RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *), 0x00410660) // canonical mpsetup.cpp:2788; CALL 0x0041006c/0x004100e9
#define CNetPacketDispatcher_DispatchSinglePacket  RE_FUNC(uint32_t (__attribute__((thiscall)) *)(CNetPacketDispatcher *, CNetTransport *, uint32_t *, uint32_t *, uint8_t *), 0x004103e0) // RET 0x10 (CALL 0x004100bf)
#define CNetPacketDispatcher_DispatchCoalescedBundle RE_FUNC(uint32_t (__attribute__((thiscall)) *)(CNetPacketDispatcher *, CNetTransport *, uint32_t *, uint32_t *, uint8_t *), 0x004104d0) // RET 0x10 (CALL 0x004100b1)
#define CNetTransport_RemoveAndFreeUnreliableNode  RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *, SNetQueueList *, SNetUnreliableQueueNode *), 0x004107d0) // RET 8 (CALL 0x00410137)
#define CNetTransport_PurgeExpiredUnreliableQueues RE_FUNC(int (__attribute__((thiscall)) *)(CNetTransport *, int), 0x00410940) // RET 4 (CALL 0x00410146/14f)
#define CNetTransport_FlushUnreliableSendQueue     RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *, int), 0x00410b00) // RET 4 (CALL 0x004101a8/1b1/1ba)
#define CNetTransport_FlushReliableRetryQueue      RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *), 0x00411120) // CALL 0x0041019f
#define CNetTransport_CoalesceOrSendUnreliable     RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetTransport *, int32_t, void *, int32_t), 0x00411740) // RET 0xc (no caller cleanup after CALL 0x00411480, s.361)
#define DoublyLinkedList_UnlinkNode                RE_FUNC(void (__attribute__((thiscall)) *)(SNetQueueList *, void *), 0x00401d80) // RET 4 (0x00401dae C2 04 00, asm seen THIS session; canonical, rebuilt in net_sync.cpp:1089 - call goes through its JMP)
#define CFreeListPool_ReturnNode                   RE_FUNC(void (__attribute__((thiscall)) *)(CFreeListPool *, void *), 0x0041ab00) // RET 4 (no caller ADD ESP after CALL 0x00411198/0x00411351, s.361)
#define CNetTransport_FlushCoalescedSendBuffers    RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *, int), 0x004114c0) // RET 4 (CALL 0x004101c3)
#define CNetTransport_FlushPendingAckBatchesAllPlayers RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *), 0x00411d80) // CALL 0x00410198
#define CNetTransport_PurgeExpiredReceivedSeqIds   RE_FUNC(void (__attribute__((thiscall)) *)(CNetSeqIdHashTable *, uint32_t), 0x00410290) // RET 4 (CALL 0x0041015d, ECX=self+0x434)
#define CNetKeepAliveTimer_Update                  RE_FUNC(void (__attribute__((thiscall)) *)(void *, CNetTransport *), 0x00407320) // RET 4; canonical net_sync.cpp:4666 (hooked); CALL 0x004101cc ECX=self+0x54
void __attribute__((thiscall)) CNetBandwidthStats_UpdateRollingAverage(CNetBandwidthStats *self,
                                                                       uint32_t dwNowTick, uint32_t dwUpdateIntervalMs);

// receive-ring record header: the worker writes the DP sender pair, the
// dispatcher reads dpidFrom at +0x00 as the "grouped/broadcast" flag and the
// payload starts at +0x08 (0x00410071 CMP [EDI],0 / LEA EBX,[EDI+8]).
struct SNetRecvRingEntry {
    uint32_t dpidFrom; // +0x00
    uint32_t dpidTo;   // +0x04
};
static_assert(sizeof(SNetRecvRingEntry) == 0x08, "SNetRecvRingEntry size");

// 0x0040ffe0: __thiscall(CNetTransport *ECX), RET 0. The per-frame pump.
// ASM-checked IN FULL this session (0x0040ffe0..01e9): guard +0x1dc>0 -> 0,
// else ++ (0x0040ffe6..ff9); EnterCS via IAT [0x0060058c] on +0x204
// (0x00410010); ring pop: u16 entry size at head-2 (0x00410036 MOV AX,
// [EAX-2] + AND 0xffff), head-=size, bytes-=size (0x00410041), --packets
// (0x00410043) when +0x1ec>0, else null entry ends the loop (0x00410058);
// dispatcher rebuild gate 0x00410660 (0x0041006c); opcode = [payload] if
// [entry+0]==0 (dword, 0x00410076) else (u8)payload[0]&0x7f (0x00410080/82);
// lazy NetOpcodeTable_Initialize (0x00410091); map[2] branch -> 0x004104d0 /
// 0x004103e0 (0x004100b1/bf, args ECX=disp, +transport, &from, &to, payload;
// RET 0x10), counter++ both branches (INC [ESP+0x10] 0x004100b6/c4 = frame
// slot; return reload MOV EAX,[ESP+0x8] 0x004101e0 = same slot); LeaveCS via
// [0x00600618] (0x004100d4); rebuild gate again + handler Update loop
// (0x004100f9..116: stride 0xc, [entry+8] handler, gate [h+4], CALL [vtbl+8]
// with PUSH ESI transport); now = CALL [0x006007b0] (0x00410118..1e);
// unreliableQueues[2] (+0x24c) node pop while node && node->dwExpireTick<=now
// (0x0041012e CMP/JA) via 0x004107d0 (0x00410137, re-reads head 0x0041013c);
// purges (self,2) then (self,1) (0x00410146/14f); seq-id purge +0x434 with a
// FRESH now (0x00410154..5d); CNetBandwidthStats_UpdateRollingAverage(+0x148,
// fresh now, 0x14) (0x00410162..6d, RET 8); rate gate
// nBytesPerSec(+0x19c)<=nMaxBytesPerSec(+0x1d4) && fresh-now>=+0x1d8
// (JA/JC 0x00410180/18a) then +0x1d8=0 and the six flushes in order
// 0x411d80, 0x411120, 0x410b00 3/2/1, 0x4114c0 0; keepalive 0x00407320
// ECX=+0x54 (0x004101cc); guard-- (0x004101d8).
int __attribute__((thiscall)) CNetTransport_UpdateAndDispatchQueues(CNetTransport *self)
{
    // 0x0040ffe6: re-entrancy guard
    if (self->nUpdateRecursionGuard > 0) {
        return 0;
    }
    self->nUpdateRecursionGuard = self->nUpdateRecursionGuard + 1; // 0x0040fff7

    int nDispatched = 0;
    EnterCriticalSection(&self->csRecvQueue); // 0x00410010 IAT [0x0060058c]

    // 0x00410016: pop entries from the tail of the receive ring (head moves DOWN)
    while (true) {
        SNetRecvRingEntry *pEntry;
        if (self->nRecvQueuedPackets <= 0) {
            pEntry = NULL; // 0x00410020 XOR EDI,EDI
        } else {
            // 0x00410036: u16 entry size just BEFORE the head pointer
            uint16_t wSize = *(const uint16_t *)((uint8_t *)self->pRecvRingBufferHead - 2);
            pEntry = (SNetRecvRingEntry *)((uint8_t *)self->pRecvRingBufferHead - wSize);
            self->pRecvRingBufferHead = pEntry;   // 0x00410044
            self->nRecvQueuedBytes -= wSize;      // 0x0041004a
            self->nRecvQueuedPackets -= 1;        // 0x00410050
        }
        if (pEntry == NULL) {
            break; // 0x00410058
        }

        CNetPacketDispatcher *pDisp = self->pPacketDispatcher; // 0x0041005a
        uint8_t *pPayload = (uint8_t *)pEntry + 0x08;          // 0x00410060 EBX=EDI+8
        if (pDisp->bNeedsRebuild != 0) {
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp); // 0x0041006c
        }

        // 0x00410071..84: dpidFrom==0 -> dword opcode at payload, else (u8)&0x7f
        uint32_t dwOpcode = (pEntry->dpidFrom == 0)
                                ? *(const uint32_t *)pPayload
                                : (uint32_t)(pPayload[0] & 0x7fu);

        // 0x00410088: lazy opcode-table init
        if (g_bNetOpcodeTableInit_573d38 == 0) {
            NetOpcodeTable_Initialize();
        }

        // 0x004100a0: wire map[2] == coalesced bundle opcode
        if (dwOpcode == g_abyWireOpcodeTable_573d3c[2]) {
            CNetPacketDispatcher_DispatchCoalescedBundle(pDisp, self,
                &pEntry->dpidFrom, &pEntry->dpidTo, pPayload); // 0x004100b1
        } else {
            CNetPacketDispatcher_DispatchSinglePacket(pDisp, self,
                &pEntry->dpidFrom, &pEntry->dpidTo, pPayload); // 0x004100bf
        }
        nDispatched++; // 0x004100b6/c4
    }

    LeaveCriticalSection(&self->csRecvQueue); // 0x004100d4 IAT [0x00600618]

    // 0x004100da..116: handler Update pass (rebuild gate first)
    CNetPacketDispatcher *pDisp = self->pPacketDispatcher;
    if (pDisp->bNeedsRebuild != 0) {
        CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp); // 0x004100e9
    }
    for (int i = 0; i < pDisp->nSortedCount; ++i) {
        CNetPacketHandler *pHandler = (CNetPacketHandler *)pDisp->pSortedTable[i].pHandlerObj;
        if (pHandler->bHasUpdate != 0) {
            pHandler->vtable->Update(pHandler, self); // 0x0041010a CALL [EDX+8]
        }
    }

    // 0x00410118: now = timeGetTime via IAT [0x006007b0]
    uint32_t now = imp_timeGetTime();

    // 0x00410120..140: drop expired nodes at the HEAD of unreliableQueues[2]
    SNetQueueList *pQueue3 = &self->unreliableQueues[2]; // +0x24c
    SNetUnreliableQueueNode *pNode = pQueue3->pHead;
    while (pNode != NULL && pNode->dwExpireTick <= now) { // 0x0041012e CMP/JA
        CNetTransport_RemoveAndFreeUnreliableNode(self, pQueue3, pNode); // 0x00410137
        pNode = pQueue3->pHead; // 0x0041013c re-read head
    }

    CNetTransport_PurgeExpiredUnreliableQueues(self, 2); // 0x00410146
    CNetTransport_PurgeExpiredUnreliableQueues(self, 1); // 0x0041014f

    // 0x00410154..15d: fresh now, purge the received-seq-id duplicate filter
    CNetTransport_PurgeExpiredReceivedSeqIds(&self->seqIdHashTable, imp_timeGetTime());

    // 0x00410162..16d: fresh now, rolling bandwidth average (20 ms window)
    CNetBandwidthStats_UpdateRollingAverage(&self->bandwidthStats, imp_timeGetTime(), 0x14);

    // 0x00410172..18a: rate gate (each comparison skips the flush block, JA/JC)
    if (self->bandwidthStats.nBytesPerSec <= self->nMaxBytesPerSec &&
        imp_timeGetTime() >= self->dwSendBackoffUntilTick) {
        self->dwSendBackoffUntilTick = 0; // 0x0041018e
        CNetTransport_FlushPendingAckBatchesAllPlayers(self); // 0x00410198
        CNetTransport_FlushReliableRetryQueue(self);          // 0x0041019f
        CNetTransport_FlushUnreliableSendQueue(self, 3);      // 0x004101a8
        CNetTransport_FlushUnreliableSendQueue(self, 2);      // 0x004101b1
        CNetTransport_FlushUnreliableSendQueue(self, 1);      // 0x004101ba
        CNetTransport_FlushCoalescedSendBuffers(self, 0);     // 0x004101c3
    }

    // 0x004101cc: keep-alive timer tick (hooked in net_sync.cpp)
    CNetKeepAliveTimer_Update(&self->keepAliveTimer, self);

    self->nUpdateRecursionGuard = self->nUpdateRecursionGuard - 1; // 0x004101d8
    return nDispatched; // 0x004101e0
}
RE_REPLACE_SIG(0x0040ffe0, CNetTransport_UpdateAndDispatchQueues, "src/game/net_transport.cpp", "83ec08568b");

// 0x004101f0: __attribute__((thiscall))(CNetBandwidthStats *ECX, uint32_t now,
// uint32_t intervalMs), RET 8 (0x0041016d CALL with no caller cleanup).
// FAST PATH (Argon audit OK) + SELF-TEST GATE: early return iff
// now < +0x4c dwNextUpdateTick; else +0x70 dwAccumBytes += +0x08
// nBytesSentThisFrame, +0x6c dwAccumTimeMs += now - +0x50 dwLastUpdateTick,
// nBytesPerSec(+0x54) = accumBytes*1000/accumTime (DIV, same zero-div AV as
// the original), window reset of +0x6c/+0x70 once accumTime >= 1000
// (0x00410232 CMP 0x3e8/JC), 19 counter DWORDs +0x00..+0x48 zeroed, then
// +0x50=now, +0x4c=now+interval.
void __attribute__((thiscall)) CNetBandwidthStats_UpdateRollingAverage(CNetBandwidthStats *self,
                                                                       uint32_t dwNowTick, uint32_t dwUpdateIntervalMs)
{
    // 0x004101f4/01f8: JC-return when now < +0x4c
    if (dwNowTick < self->dwNextUpdateTick) {
        return;
    }

    // 0x00410200..20e: +0x70 += +0x08 (this frame's bytes)
    uint32_t totalBytes = self->dwAccumBytes + self->nBytesSentThisFrame;
    self->dwAccumBytes = totalBytes;

    // 0x00410216..228: +0x6c += (now - +0x50)
    uint32_t elapsedMs = self->dwAccumTimeMs + (dwNowTick - self->dwLastUpdateTick);
    self->dwAccumTimeMs = elapsedMs;

    // 0x00410213..22d: (accumBytes * 1000u) / accumTime -> +0x54 (u32 DIV:
    // a zero accumTime faults in the original too; the self-test avoids it)
    self->nBytesPerSec = (totalBytes * 1000u) / elapsedMs;

    // 0x00410232..23d: window >= 1000 ms -> restart it (EAX is 0 here: it
    // holds nBytesPerSec only when < 1000, the original reloads XOR)
    if (elapsedMs >= 1000u) {
        self->dwAccumBytes = 0;
        self->dwAccumTimeMs = 0;
    }

    // 0x00410240..275: the 19 per-frame counters at +0x00..+0x48 (same set as
    // CNetBandwidthStats_Clear, same scrambled store order as the asm)
    self->unk_04 = 0;
    self->nPacketsSent = 0;
    self->unk_0c = 0;
    self->nBytesSentThisFrame = 0;
    self->unk_1c = 0;
    self->unk_18 = 0;
    self->unk_14 = 0;
    self->unk_10 = 0;
    self->unk_28 = 0;
    self->unk_24 = 0;
    self->unk_20 = 0;
    self->unk_30 = 0;
    self->unk_2c = 0;
    self->unk_34 = 0;
    self->unk_38 = 0;
    self->unk_40 = 0;
    self->unk_3c = 0;
    self->unk_44 = 0;
    self->unk_48 = 0;

    // 0x00410278..285: window bookkeeping +0x50 = now, +0x4c = now + interval
    self->dwLastUpdateTick = dwNowTick;
    self->dwNextUpdateTick = dwNowTick + dwUpdateIntervalMs;
}
RE_REPLACE_SIG(0x004101f0, CNetBandwidthStats_UpdateRollingAverage, "src/game/net_transport.cpp", "8b414c578b");

// ===========================================================================
// Chunk 3 (P119f/g/h/i): the seq-id duplicate-filter purge, the two dispatch
// paths (single packet / coalesced bundle 0x02), the handler-table rebuild,
// the unreliable-queue node removal and the packet-heap block free paths.
// The NOT-TESTABLE fns (0x00410290/03e0/04d0/0660/0940) were checked against
// decomp/strat_all.asm this session; 0x004107d0/0860/0a20 are FAST PATH behind
// their RE_SELFTEST gates.
// The 6 RE_FUNC macros at 0x00410660/03e0/04d0/07d0/0940/0290 (lines 993-1002)
// collide with the same-name bodies below: the pump 0x0040ffe0 already
// expanded its call sites textually ABOVE, so undef'ing here leaves it calling
// through the original VAs (JMPs to these bodies).
// ===========================================================================
#undef CNetPacketDispatcher_RebuildAndSortHandlerTable
#undef CNetPacketDispatcher_DispatchSinglePacket
#undef CNetPacketDispatcher_DispatchCoalescedBundle
#undef CNetTransport_RemoveAndFreeUnreliableNode
#undef CNetTransport_PurgeExpiredUnreliableQueues
#undef CNetTransport_PurgeExpiredReceivedSeqIds

// callees not rebuilt yet (RE_FUNC only), RET n pinned at THIS session's sites:
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)  // // mpsetup.cpp:528 idiom; ADD ESP,0x10 at 0x0041071c
// M127d-4: opcode comparator 0x00407850 rebuilt in d3dapp.cpp, called by name (no hook:
// check_hooks.py rule (a), see that file's comment). Replaces the old raw-literal sites.
int __cdecl CNetHandlerEntry_Compare(const void *a, const void *b);
#define CNetTransport_CheckDuplicateAndQueueAck RE_FUNC(int (__attribute__((thiscall)) *)(CNetTransport *, uint32_t, uint32_t), 0x00415260) // RET 8 (0x004103f9 / 0x00410504 CALL, no caller cleanup)
#define Net_MsgEntryScalarDtor RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint8_t), 0x00419cb0) // RET 4 (PUSH 0 + CALL 0x004109d4)

// same-TU definitions, chunk-1 convention forward declarations:
void __attribute__((thiscall)) CNetPacketHeap_FreeBlockByHeaderPtr(CNetPacketHeap *self, SNetPacketHeapNode **ppBlockNode);
void __attribute__((thiscall)) CNetPacketHeap_FreeBlockByPayloadPtr(CNetPacketHeap *self, void *pPayload);

// the 8-byte hash sweep cursor that 0x00410290 mallocs (iterator {bucket index,
// current node}; node = containers.h SHashNode {key, value = expire tick,
// pNext} - the ctor's CHashTable_Init 0x00412160 allocates nodes of 0x0c).
struct SHashTableIterator {
    int32_t   nBucketIndex;    // +0x00
    SHashNode *pCurrentNode;   // +0x04
};
static_assert(sizeof(SHashTableIterator) == 0x08, "SHashTableIterator size");

// 0x00410290: __attribute__((thiscall))(CNetSeqIdHashTable *ECX, uint32_t now),
// RET 4 (CALL 0x0041015d). ASM-checked IN FULL this session (0x00410290..03d0):
// now < +0x1c dwNextPurgeTick -> straight RET 4 (0x0041029b JC 0x004103ce skips
// even the +0x1c update); CRT_malloc(8) iterator (0x004102a6), malloc failure
// still reaches the +0x1c update (0x004102b2 JZ 0x004103bf); sweep of every
// SHashNode in hash buckets +0x0c nBuckets / +0x10 ppBuckets; per node
// `now >= node+4 value` records pToRemove (0x00410319, ONE slot, no unlink yet);
// unlink looks the bucket up AGAIN from key & (+0x14 mask) else key %
// (+0x0c nBuckets) (u32 DIV at 0x00410369: nBuckets==0 faults, same here),
// scans for the first node with an equal key (0x0041037a), unlinks it (prev
// +0x08 or bucket head) and recycles it onto the node pool: node[0] =
// freeList +0x00 head, head = node (0x004103a0..ac). QUIRK kept: when the
// bucket lookup finds nothing (empty bucket 0x00410378 or no key match
// 0x00410389) the pToRemove slot is NOT cleared (the clear 0x004103a2 is on
// the unlink-success path only), so the stale pToRemove is retried every
// iteration. Mem_Free(0x00523220) of the iterator at 0x004103b6; finally
// +0x1c = now + [ESI+0x18] dwPurgeInterval (0x004103bf..c8).
void __attribute__((thiscall)) CNetTransport_PurgeExpiredReceivedSeqIds(CNetSeqIdHashTable *self,
                                                                        uint32_t dwNowTick)
{
    // 0x00410298/29b: early out BEFORE touching anything (also skips +0x1c)
    if (dwNowTick < self->dwNextPurgeTick) {
        return;                                          // 0x004103ce POP ESI/ECX, RET 4
    }

    // 0x004102a4..ab: CRT_malloc(8); on failure jump straight to +0x1c (0x004102b2)
    SHashTableIterator *pIter = (SHashTableIterator *)CRT_malloc(sizeof(SHashTableIterator));
    if (pIter != NULL) {
        // 0x004102ba/bc: start before bucket 0, no node yet
        pIter->nBucketIndex = -1;
        pIter->pCurrentNode = NULL;

        // 0x004102cd..cf: the single "advance node" prologue is dead here
        // (pCurrentNode was just cleared); the original tests it anyway.
        if (pIter->pCurrentNode != NULL) {
            pIter->pCurrentNode = pIter->pCurrentNode->pNext; // 0x004102d4/7
        }
        // 0x004102da..f9: walk to the first non-empty bucket (CMP signed 0x004102e7)
        while (pIter->pCurrentNode == NULL &&
               pIter->nBucketIndex < (int32_t)self->hash.nBuckets - 1) {
            pIter->nBucketIndex++;
            pIter->pCurrentNode = self->hash.ppBuckets[pIter->nBucketIndex];
        }

        SHashNode *pCur = pIter->pCurrentNode;           // 0x004102fb MOV EBP
        SHashNode *pToRemove = NULL;                     // 0x004102fe [ESP+0x10]=0

        // 0x0041030e..3b0: the sweep
        while (pCur != NULL) {
            if (dwNowTick >= (uint32_t)(uintptr_t)pCur->value) { // 0x00410312..17
                pToRemove = pCur;                        // 0x00410319
            }
            // 0x0041031d..49: iterator next (node chain, then empty buckets)
            if (pIter->pCurrentNode != NULL) {
                pIter->pCurrentNode = pIter->pCurrentNode->pNext;
            }
            while (pIter->pCurrentNode == NULL &&
                   pIter->nBucketIndex < (int32_t)self->hash.nBuckets - 1) {
                pIter->nBucketIndex++;
                pIter->pCurrentNode = self->hash.ppBuckets[pIter->nBucketIndex];
            }
            pCur = pIter->pCurrentNode;                  // 0x0041034f

            if (pToRemove != NULL) {
                // 0x00410356..69: re-find the bucket from the key: mask, else
                // u32 remainder of key / nBuckets (DIV faults on nBuckets 0)
                uint32_t key = pToRemove->key;
                uint32_t bucketIdx;
                if (self->hash.mask != 0) {              // 0x0041035b TEST [ESI+0x14]
                    bucketIdx = key & self->hash.mask;   // 0x00410361 AND
                } else {
                    bucketIdx = key % self->hash.nBuckets; // 0x00410369 DIV [ESI+0xc]
                }
                // 0x0041036c..78: walk the chain looking for this key
                SHashNode **ppBucket = &self->hash.ppBuckets[bucketIdx];
                SHashNode *pScan = *ppBucket;
                SHashNode *pPrev = NULL;                 // 0x0041036f XOR EDI,EDI
                while (pScan != NULL && pScan->key != key) { // 0x0041037a..85
                    pPrev = pScan;
                    pScan = pScan->pNext;
                }
                if (pScan != NULL) {                     // 0x00410387..89
                    if (pPrev != NULL) {                 // 0x0041038b..95
                        pPrev->pNext = pScan->pNext;
                    } else {
                        *ppBucket = pScan->pNext;        // 0x00410397/9a
                    }
                    // 0x0041039c..ac: recycle onto the node pool (first field
                    // key becomes the next pointer); clear pToRemove ONLY here
                    *(void **)pToRemove = self->freeListNodes.pFreeHead;
                    self->freeListNodes.pFreeHead = pToRemove;
                    pToRemove = NULL;
                }
                // else: stale pToRemove stays (0x00410378/89 JZ 0x004103ae)
            }
        }
        // 0x004103b6..bc: free the iterator
        Mem_Free(pIter);
    }

    // 0x004103bf..c8: next sweep after the purge interval
    self->dwNextPurgeTick = self->dwPurgeInterval + dwNowTick;
}
RE_REPLACE_SIG(0x00410290, CNetTransport_PurgeExpiredReceivedSeqIds, "src/game/net_transport.cpp", "518b442408");

// 0x004103e0: __attribute__((thiscall))(CNetPacketDispatcher *ECX,
// CNetTransport *, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacket),
// RET 0x10 (0x004100bf CALL). ASM-checked IN FULL this session
// (0x004103e0..04cb): reliable bit = (u8)[pPacket]>>7 gated on dpidFrom != 0
// (0x004103ee..ff); reliable -> CheckDuplicateAndQueueAck(transport, dpid,
// dword[pPacket+1]) at 0x00410413 (PUSH seqId, PUSH dpid, ECX=transport,
// RET 8 -> arg order (dpid, seqId)); bProceed == 0 -> return 1 (0x0041041c).
// Body/opcode recomputed from a FRESH dpidFrom read (0x00410428, also saved to
// the [ESP+0x20] slot): pBody = reliable ? +5 : (dpid ? +1 : +0)
// (0x00410441/48/4c); opcode = dpid ? ((u8)[pPacket]&0x7f) : dword[pPacket]
// (loopback raw frame, 0x00410453). Binary search 0x00410463..89: EDX =
// nSortedCount-1, JS -> not-found; SAR (low+high)/2 (signed), stride 0xc via
// LEA/LEA, JNC -> high = mid-1, JC -> low = mid+1, JGE loop (do-while
// high >= low, exactly like mpsetup 0x0041046e). FOUND entry address kept in
// EAX (0x004104c1..c8: LEA [EBX+3*idx*4]) - QUIRK: a found pointer of 0
// (NULL table) falls into the not-found SETZ at 0x00410491. Not found ->
// SETZ(dpidFrom == 0) (0x00410495/97): loopback unknown opcode is NOT an
// error. Found -> CALL [handler+0x4] HandlePacket(ECX=pHandlerObj, transport,
// pDpidFrom, pDpidTo, opcode, pBody) push order 0x004104a8..b7, handler callee
// pops its 5 stack args (no ADD ESP before the dispatcher's POPx/RET 0x10).
uint32_t __attribute__((thiscall)) CNetPacketDispatcher_DispatchSinglePacket(
        CNetPacketDispatcher *self, CNetTransport *pTransport,
        uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData)
{
    // 0x004103ee..408: reliable flag from the first header byte
    uint32_t dpid0 = *pDpidFrom;                        // 0x004103ee MOV ECX,[EDI]
    uint32_t isReliable = (dpid0 == 0) ? 0u : (uint32_t)(pPacketData[0] >> 7); // 0x004103f8..fc

    // 0x004103ff..413: unreliable passes; reliable must survive the dup check
    int bProceed = (isReliable == 0) ? 1
                 : CNetTransport_CheckDuplicateAndQueueAck(pTransport, dpid0,
                                                           *(uint32_t *)(pPacketData + 1));
    if (bProceed == 0) {
        return 1;                                       // 0x0041041c MOV EAX,1
    }

    // 0x00410428..42c: FRESH dpid read, saved for the tail SETZ
    uint32_t dpidFrom = *pDpidFrom;
    isReliable = (dpidFrom == 0) ? 0u : (uint32_t)(pPacketData[0] >> 7); // 0x0041042c..43a
    // 0x0041043d..44c: body offset
    uint8_t *pBody = (isReliable != 0) ? (pPacketData + 5)
               : ((dpidFrom != 0) ? (pPacketData + 1) : pPacketData);
    // 0x0041044f..5d: opcode (loopback frame carries a full dword opcode)
    uint32_t dwOpcode = (dpidFrom == 0) ? *(uint32_t *)pPacketData
                                        : (uint32_t)(pPacketData[0] & 0x7fu);

    // 0x00410463..8b: binary search over the sorted handler table
    int low = 0;                                        // 0x00410466 XOR ESI,ESI
    int high = self->nSortedCount - 1;                  // 0x00410463/68
    SNetHandlerEntry *pFound = NULL;
    if (high >= 0) {                                    // 0x00410469 JS
        SNetHandlerEntry *pEntries = self->pSortedTable; // 0x0041046b
        do {
            int mid = (high + low) >> 1;                // 0x0041046e/71 SAR
            uint32_t midOp = pEntries[mid].uWireOpcode; // 0x00410473/76 stride 0xc
            if (midOp == dwOpcode) {
                pFound = &pEntries[mid];                // 0x004104c1..c8
                break;
            }
            if (midOp < dwOpcode) {                     // 0x0041047d JNC -> >= branch
                low = mid + 1;                          // 0x0041047f
            } else {
                high = mid - 1;                         // 0x00410484
            }
        } while (high >= low);                          // 0x00410487/89 JGE
    }

    // 0x0041048f..97: no handler: loopback (dpidFrom == 0) returns 1, else 0
    if (pFound == NULL) {
        return (dpidFrom == 0) ? 1u : 0u;               // SETZ AL
    }

    // 0x004104a1..ba: vtable slot +0x04 HandlePacket (callee pops 5 stack args)
    void *pHandler = pFound->pHandlerObj;
    return ((CNetPacketHandler *)pHandler)->vtable->HandlePacket(
        pHandler, pTransport, pDpidFrom, pDpidTo, dwOpcode, pBody);
}
RE_REPLACE_SIG(0x004103e0, CNetPacketDispatcher_DispatchSinglePacket, "src/game/net_transport.cpp", "5355568b74");

// 0x004104d0: __attribute__((thiscall))(CNetPacketDispatcher *ECX,
// CNetTransport *, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pBundle),
// RET 0x10 (0x004100b1 CALL, wire opcode map[0x02] branch of the pump).
// ASM-checked IN FULL this session (0x004104d0..0655): bundle reliable gate
// 0x004104da..515 (CheckDuplicateAndQueueAck(transport, dpid,
// dword[+1]) RET 8), bProceed == 0 -> return 1 (0x0041051e). Result register
// ESI starts at 1 (0x004104e3) and is returned at 0x0041063b EVEN when the
// loop never ran. Header: int16 count at [pBundle+1] (0x0041052d CMP word,
// JLE skips), first sub-entry pointer at pBundle+3 (0x00410532). Per
// sub-packet: pSub = pSubEntry+2 (0x00410547); dup check again with a FRESH
// dpid read (0x0041054a/566); dup -> result = 1 (0x00410578, the previous
// sub-packet's result is OVERWRITTEN) and jump straight to the advance. Body/
// opcode/offsets identical to 0x004103e0 (0x00410582..5b7, dpid re-read and
// saved at [ESP+0x10]). Binary search identical to 0x004103e0 including the
// 0x004105f1 XOR-EAX / found-pointer-0 quirk and SETZ(dpid == 0) at
// 0x004105f7. Handler call 0x00410605..10: ECX = entry+8 handler, args
// (transport, pDpidFrom(EBX re-read 0x004105e9/651), pDpidTo, opcode, pBody),
// callee pops; result = EAX (0x00410613). Advance 0x00410615..35: pSubEntry +=
// (int16)[pSubEntry] (MOVSX), subIdx++ re-reading the count each iteration,
// JL. QUIRK: EBX (pDpidFrom) is the binary search's scratch table register
// inside the loop and is restored from [ESP+0x28] on both exits.
uint32_t __attribute__((thiscall)) CNetPacketDispatcher_DispatchCoalescedBundle(
        CNetPacketDispatcher *self, CNetTransport *pTransport,
        uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData)
{
    uint32_t result = 1;                                // 0x004104e3 MOV ESI,1

    // 0x004104da..515: the bundle frame itself is dup-checked when reliable
    uint32_t dpid0 = *pDpidFrom;                        // 0x004104da
    uint32_t isReliable = (dpid0 == 0) ? 0u : (uint32_t)(pPacketData[0] >> 7); // 0x004104ee..f6
    int bProceed = (isReliable == 0) ? 1
                 : CNetTransport_CheckDuplicateAndQueueAck(pTransport, dpid0,
                                                           *(uint32_t *)(pPacketData + 1));
    if (bProceed == 0) {
        return 1;                                       // 0x0041051e
    }

    // 0x0041052d..41: signed int16 count at +1, first entry at +3
    uint8_t *pSubEntry = pPacketData + 3;
    int subIdx = 0;
    if ((int16_t)*(uint16_t *)(pPacketData + 1) > 0) {
        do {
            // 0x00410547..56f: sub-packet header + dup check (fresh dpid read)
            uint8_t *pSubPacket = pSubEntry + 2;
            uint32_t dpidNow = *pDpidFrom;              // 0x0041054a
            uint32_t subReliable = (dpidNow == 0) ? 0u : (uint32_t)(pSubPacket[0] >> 7);
            int bSubProceed = (subReliable == 0) ? 1
                              : CNetTransport_CheckDuplicateAndQueueAck(
                                    pTransport, dpidNow, *(uint32_t *)(pSubPacket + 1));

            if (bSubProceed == 0) {
                // 0x00410578..7d: duplicate sub-packet -> result 1, advance
                result = 1;
            } else {
                // 0x00410582..5b7: FRESH dpid, body offset, opcode
                uint32_t dpidFrom = *pDpidFrom;
                isReliable = (dpidFrom == 0) ? 0u : (uint32_t)(pSubPacket[0] >> 7);
                uint8_t *pBody = (isReliable != 0) ? (pSubPacket + 5)
                           : ((dpidFrom != 0) ? (pSubPacket + 1) : pSubPacket);
                uint32_t dwOpcode = (dpidFrom == 0) ? *(uint32_t *)pSubPacket
                                                    : (uint32_t)(pSubPacket[0] & 0x7fu);

                // 0x004105bd..5e7: same binary search as 0x004103e0
                int low = 0;
                int high = self->nSortedCount - 1;
                SNetHandlerEntry *pFound = NULL;
                if (high >= 0) {
                    SNetHandlerEntry *pEntries = self->pSortedTable;
                    do {
                        int mid = (high + low) >> 1;
                        uint32_t midOp = pEntries[mid].uWireOpcode;
                        if (midOp == dwOpcode) {
                            pFound = &pEntries[mid];
                            break;
                        }
                        if (midOp < dwOpcode) {
                            low = mid + 1;
                        } else {
                            high = mid - 1;
                        }
                    } while (high >= low);
                }

                // 0x004105f1..613: no handler -> SETZ(dpid == 0); else dispatch
                if (pFound == NULL) {
                    result = (dpidFrom == 0) ? 1u : 0u;
                } else {
                    void *pHandler = pFound->pHandlerObj;
                    result = ((CNetPacketHandler *)pHandler)->vtable->HandlePacket(
                        pHandler, pTransport, pDpidFrom, pDpidTo, dwOpcode, pBody);
                }
            }
            // 0x00410615..35: advance by the (int16) sub-entry size, count re-read
            pSubEntry += (int16_t)*(uint16_t *)pSubEntry;
            subIdx++;
        } while (subIdx < (int16_t)*(uint16_t *)(pPacketData + 1));
    }
    return result;                                      // 0x0041063b MOV EAX,ESI
}
RE_REPLACE_SIG(0x004104d0, CNetPacketDispatcher_DispatchCoalescedBundle, "src/game/net_transport.cpp", "83ec10538b");

// 0x00410660: __attribute__((thiscall))(CNetPacketDispatcher *ECX), bare RET
// (0x004107c3). Canonical name mpsetup.cpp:2788; the pump gates on +0x0c
// (CALL 0x0041006c/0x004100e9). ASM-checked IN FULL this session
// (0x00410660..07c3): +0x04/+0x08 are REFRESHED from the CDynArray header at
// every step (0x00410669/696/6be re-read [ESI]), so a registration that grew
// the array mid-sweep is picked up; +0x10/+0x14 cleared first (0x00410688/8b).
// Destroy pass 0x00410694..703: per entry, if +0x08 handler != NULL, CALL
// [handler+0x00] scalar deleting dtor with PUSH 1 (0x004106b3/5, RET 4), clear
// +0x08, then re-read nCount and NULL +0x08 in EVERY entry whose +0x04 factory
// matches (shared factory instances must not be freed twice, 0x004106d6..f0).
// i- and j-loop bounds both re-read the FRESH +0x08 (0x004106cf/6f6).
// qsort(+0x04, +0x08, 0xc, 0x00407850) at 0x00410705..19 (PUSH order
// cmp,0xc,n,base; ADD ESP,0x10 - cdecl 4 args like mpsetup.cpp:528).
// Instantiate pass 0x0041072a..77c: entry with +0x08 == 0 -> CALL [entry+4]
// factory (no args, cdecl), store result, then SHARE it with every later
// entry j >= i+1 with the same +0x04 factory (0x0041074e..6c; EBX starts 1 and
// increments with the i loop, so j really begins at i+1). A factory returning
// NULL stores 0 and the next i repeats.
// Hook-flag scan 0x0041077e..bb: handler +0x08 != 0 -> +0x10 = 1; handler
// +0x0c != 0 -> +0x14 = 1; break only when BOTH set (0x004107a9..b1). QUIRK:
// no NULL guard on the handler pointer - a NULL factory result AVs here, in
// the original exactly the same way. Finally +0x0c bNeedsRebuild = 0.
void __attribute__((thiscall)) CNetPacketDispatcher_RebuildAndSortHandlerTable(CNetPacketDispatcher *self)
{
    // 0x00410669..8b: table/count view of the registration array + both flags
    CDynArray *pArr = self->pArray;
    self->pSortedTable     = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData    : NULL;
    self->nSortedCount     = (pArr != NULL) ? pArr->nCount                       : 0;
    self->bHasPreSendHooks = 0;
    self->bHasPostSendHooks = 0;

    // 0x0041068e..703: destroy pass (bounds re-read from +0x08 every iteration)
    for (int i = 0; i < self->nSortedCount; ++i) {
        // 0x00410696..a7: refresh the table view (may have moved)
        pArr = self->pArray;
        self->pSortedTable = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData : NULL;
        if (self->pSortedTable != NULL && self->pSortedTable[i].pHandlerObj != NULL) {
            void *pHandler = self->pSortedTable[i].pHandlerObj;
            // 0x004106b1..b5: scalar deleting destructor, flags = 1
            ((CNetPacketHandler *)pHandler)->vtable->ScalarDeletingDtor(pHandler, 1);
            self->pSortedTable[i].pHandlerObj = NULL;     // 0x004106ba
            // 0x004106be..cf: fresh count, then clear all shared instances
            self->nSortedCount = (self->pArray != NULL) ? self->pArray->nCount : 0;
            for (int j = 0; j < self->nSortedCount; ++j) {
                if (self->pSortedTable[j].pfnFactory == self->pSortedTable[i].pfnFactory) {
                    self->pSortedTable[j].pHandlerObj = NULL; // 0x004106e3
                }
            }
        }
    }

    // 0x00410705..19: sort by uWireOpcode with the shared comparator 0x00407850
    // (M127d-4: rebuilt C function in d3dapp.cpp, called by name)
    CRT_qsort(self->pSortedTable, (size_t)self->nSortedCount, sizeof(SNetHandlerEntry),
              CNetHandlerEntry_Compare);

    // 0x0041071f..77c: instantiate + share identical factories
    for (int i = 0; i < self->nSortedCount; ++i) {
        if (self->pSortedTable[i].pHandlerObj == NULL) {
            self->pSortedTable[i].pHandlerObj =
                (void *)((NetHandlerFactoryFn)self->pSortedTable[i].pfnFactory)();
            for (int j = i + 1; j < self->nSortedCount; ++j) {  // EBX starts at 1
                if (self->pSortedTable[j].pfnFactory == self->pSortedTable[i].pfnFactory) {
                    self->pSortedTable[j].pHandlerObj = self->pSortedTable[i].pHandlerObj;
                }
            }
        }
    }

    // 0x0041077e..bb: hook flags (NO NULL guard - the original AVs on a NULL
    // handler too); break once both flags are set
    for (int i = 0; i < self->nSortedCount; ++i) {
        CNetPacketHandler *pHandler = (CNetPacketHandler *)self->pSortedTable[i].pHandlerObj;
        if (pHandler->bHasPreSendHook != 0) self->bHasPreSendHooks = 1;  // 0x0041078f/94
        if (pHandler->bHasOtherHook != 0)   self->bHasPostSendHooks = 1; // 0x0041079b/a2
        if (self->bHasPreSendHooks != 0 && self->bHasPostSendHooks != 0)
            break;                                        // 0x004107a9..b1
    }
    self->bNeedsRebuild = 0;                              // 0x004107bb
}
RE_REPLACE_SIG(0x00410660, CNetPacketDispatcher_RebuildAndSortHandlerTable, "src/game/net_transport.cpp", "515355568b");

// 0x00410940: __attribute__((thiscall))(CNetTransport *ECX, int nPriority),
// RET 4 (0x00410146/14f CALL with priorities 2 and 1). ASM-checked IN FULL
// this session (0x00410940..0a0f): timeGetTime via CALL [0x006007b0] (fresh
// now, 0x00410951), queue = [EDI + EBX*8 + 0x234] = unreliableQueues
// (nPriority-1) with EBX = nPriority itself (0x00410957; index 1..3 -> +0x23c
// ..+0x24c); loop while head != NULL and (u32)node+0x10 expire <= now (JA
// exit 0x00410973). Unlink matches 0x004107d0's shape inlined (prev +0x00 /
// queue +0x00, next +0x00 / queue +0x04, 0x00410979..b2). Packet: node+0x14
// non-NULL -> DEC WORD [refcount +2] (0x004109bb), RE-READ node+0x14, signed
// CMP word vs BP, free iff <= 0 (JG skip 0x004109c6) via
// CNetPacketHeap_FreeBlockByPayloadPtr(ECX = self+0x30c, payload = header ptr)
// CALL 0x00410a20 at 0x004109cf. Then node non-NULL gate (0x004109d4, always
// true): CALL 0x00419cb0 CNetMessageQueueEntry_ScalarDeletingDtor(PUSH 0 ->
// RET 4, dtor only, node memory belongs to the pool) and recycle the node
// onto freeListUnreliableNodes +0x230 (0x004109e0..e8). Counter in
// [ESP+0x18], head RE-READ from the queue slot at 0x004109f2 (the purge is
// head-driven; nodes are never chained again), return RET 4.
int __attribute__((thiscall)) CNetTransport_PurgeExpiredUnreliableQueues(CNetTransport *self,
                                                                         int nPriority)
{
    int nPurged = 0;                                    // 0x00410949/4d
    uint32_t now = imp_timeGetTime();                   // 0x00410951 CALL [0x006007b0]
    SNetQueueList *pQueue = &self->unreliableQueues[nPriority - 1]; // 0x00410957 EBX*8+0x234
    SNetUnreliableQueueNode *pNode = pQueue->pHead;

    // 0x00410962..73: head-driven, unsigned expire comparison
    while (pNode != NULL && pNode->dwExpireTick <= now) {
        // 0x00410979..93: unlink prev / queue head
        if (pNode->pPrev != NULL) {
            pNode->pPrev->pNext = pNode->pNext;
        } else {
            pQueue->pHead = pNode->pNext;
            if (pQueue->pHead != NULL) {
                pQueue->pHead->pPrev = NULL;
            }
        }
        // 0x00410996..b2: unlink next / queue tail
        if (pNode->pNext != NULL) {
            pNode->pNext->pPrev = pNode->pPrev;
        } else {
            pQueue->pTail = pNode->pPrev;
            if (pQueue->pTail != NULL) {
                pQueue->pTail->pNext = NULL;
            }
        }
        // 0x004109b4..cf: refcount-- on the packet header, free at <= 0
        if (pNode->pPacketBlock != NULL) {
            pNode->pPacketBlock->nRefCount--;           // 0x004109bb DEC word [+2]
            if (pNode->pPacketBlock->nRefCount <= 0) {  // 0x004109c2..c6 (signed)
                CNetPacketHeap_FreeBlockByPayloadPtr(&self->packetHeap,
                                                     pNode->pPacketBlock); // 0x004109cf
            }
        }
        // 0x004109d4..e8: queue-entry dtor (flags 0) + node to its pool
        Net_MsgEntryScalarDtor(pNode, 0); // 0x004109d8/9db
        *(void **)pNode = self->freeListUnreliableNodes.pFreeHead; // 0x004109e0/6
        self->freeListUnreliableNodes.pFreeHead = pNode;           // 0x004109e8

        nPurged++;                                      // 0x004109f9
        pNode = pQueue->pHead;                          // 0x004109f2 RE-READ head
    }
    return nPurged;                                     // 0x00410a06, RET 4
}
RE_REPLACE_SIG(0x00410940, CNetTransport_PurgeExpiredUnreliableQueues, "src/game/net_transport.cpp", "51538b5c24");

// 0x004107d0: __attribute__((thiscall))(CNetTransport *ECX, SNetQueueList
// *pQueue, SNetUnreliableQueueNode *pNode), RET 8 (0x00410137 CALL).
// FAST PATH (Argon audit OK) + self-test gate (P119h STEP 3). Same inlined
// unlink as 0x00410940 above; the packet release here goes through
// FreeBlockByHeaderPtr (0x00410860) with the node-pointer SLOT at header-4
// (prep P119h, range 0x00410816..0x00410839), the entry dtor is NOT called,
// and the node always goes back to freeListUnreliableNodes +0x230.
void __attribute__((thiscall)) CNetTransport_RemoveAndFreeUnreliableNode(CNetTransport *self,
                                                                         SNetQueueList *pQueue,
                                                                         SNetUnreliableQueueNode *pNode)
{
    // unlink prev / queue head
    if (pNode->pPrev != NULL) {
        pNode->pPrev->pNext = pNode->pNext;
    } else {
        pQueue->pHead = pNode->pNext;
        if (pQueue->pHead != NULL) {
            pQueue->pHead->pPrev = NULL;
        }
    }
    // unlink next / queue tail
    if (pNode->pNext != NULL) {
        pNode->pNext->pPrev = pNode->pPrev;
    } else {
        pQueue->pTail = pNode->pPrev;
        if (pQueue->pTail != NULL) {
            pQueue->pTail->pNext = NULL;
        }
    }
    // 0x00410816..39: refcount-- and free at <= 0 via the header-4 slot
    if (pNode->pPacketBlock != NULL) {
        pNode->pPacketBlock->nRefCount--;
        SNetPacketHeader *pHdr = pNode->pPacketBlock;
        if (pHdr->nRefCount <= 0) {
            CNetPacketHeap_FreeBlockByHeaderPtr(&self->packetHeap,
                (SNetPacketHeapNode **)((uint8_t *)pHdr - 4));
        }
    }
    // node back to its pool (first field becomes the next pointer)
    *(void **)pNode = self->freeListUnreliableNodes.pFreeHead;
    self->freeListUnreliableNodes.pFreeHead = pNode;
}
RE_REPLACE_SIG(0x004107d0, CNetTransport_RemoveAndFreeUnreliableNode, "src/game/net_transport.cpp", "568b74240c");

// 0x00410860: __attribute__((thiscall))(CNetPacketHeap *ECX,
// SNetPacketHeapNode **ppBlockNode), RET 4. FAST PATH (Argon audit OK) +
// self-test gate (P119h STEP 3). ppBlockNode points at the node-pointer SLOT
// stored 4 bytes below the packet header; the block node is unlinked from the
// USED list and merged/inserted into the ADDRESS-SORTED free list:
// touching-after (node start == free node end) grows that node, touching-
// before (node end == free start) moves the free node's start down, node
// entirely below inserts before it, else walk on; running off the list ends
// in the original's odd "reset free head to this node, links NULL" tail
// (0x004108d1..: kept verbatim by the audit). The node descriptor itself goes
// to freeListNodes +0x04 only on the coalesce path.
void __attribute__((thiscall)) CNetPacketHeap_FreeBlockByHeaderPtr(CNetPacketHeap *self,
                                                                   SNetPacketHeapNode **ppBlockNode)
{
    SNetPacketHeapNode *pFreeCur = self->pFreeBlocksHead;
    SNetPacketHeapNode *pNode = *ppBlockNode;

    // unlink from the used list (no tail pointer on that list)
    if (pNode->pPrev != NULL) {
        pNode->pPrev->pNext = pNode->pNext;
    } else {
        self->pUsedBlocksHead = pNode->pNext;
    }
    if (pNode->pNext != NULL) {
        pNode->pNext->pPrev = pNode->pPrev;
    }

    // empty free list: node becomes the only free block
    if (pFreeCur == NULL) {
        self->pFreeBlocksHead = pNode;
        pNode->pNext = NULL;
        pNode->pPrev = NULL;
        return;
    }

    // walk the sorted free list
    while (true) {
        uint8_t *curStart = pFreeCur->pData;
        uint8_t *curEnd = curStart + pFreeCur->nSize;
        uint8_t *nodeStart = pNode->pData;
        if (nodeStart == curEnd) {
            break;                                      // coalesce after cur
        }
        uint8_t *nodeEnd = nodeStart + pNode->nSize;
        if (nodeEnd == curStart) {
            pFreeCur->pData = pNode->pData;             // coalesce before cur
            break;
        }
        if (nodeEnd < curStart) {                       // insert before cur
            pNode->pNext = pFreeCur;
            pNode->pPrev = pFreeCur->pPrev;
            if (pFreeCur->pPrev != NULL) {
                pFreeCur->pPrev->pNext = pNode;
                pFreeCur->pPrev = pNode;
                return;
            }
            self->pFreeBlocksHead = pNode;
            pFreeCur->pPrev = pNode;
            return;
        }
        if (pFreeCur->pNext == NULL) {                  // link at the tail
            pFreeCur->pNext = pNode;
            pNode->pPrev = pFreeCur;
            pNode->pNext = NULL;
        }
        pFreeCur = pFreeCur->pNext;
        if (pFreeCur == NULL) {                         // walk fell off the list
            self->pFreeBlocksHead = pNode;
            pNode->pNext = NULL;
            pNode->pPrev = NULL;
            return;
        }
    }

    // coalesce: sizes add up, the cur node keeps the (unchanged) start;
    // descriptor to the heap-node pool (freeListNodes +0x04 = +0x00 pFreeHead)
    pFreeCur->nSize += pNode->nSize;
    *(void **)pNode = self->freeListNodes.pFreeHead;
    self->freeListNodes.pFreeHead = pNode;
}
RE_REPLACE_SIG(0x00410860, CNetPacketHeap_FreeBlockByHeaderPtr, "src/game/net_transport.cpp", "8b4424048b");

// 0x00410a20: __attribute__((thiscall))(CNetPacketHeap *ECX, void *pPayload),
// RET 4 (0x004109cf CALL, also via the pump paths). FAST PATH (Argon audit
// OK) + self-test gate (P119i STEP 3). NULL payload returns; the block node
// is read from the slot at pPayload - 4; everything else is the same walk as
// CNetPacketHeap_FreeBlockByHeaderPtr above (0x00410a32.. af4).
void __attribute__((thiscall)) CNetPacketHeap_FreeBlockByPayloadPtr(CNetPacketHeap *self,
                                                                    void *pPayload)
{
    if (pPayload == NULL) {                             // 0x00410a38..3c CMP/JZ
        return;
    }
    SNetPacketHeapNode *pNode = *(SNetPacketHeapNode **)((uint8_t *)pPayload - 4); // 0x00410a32
    SNetPacketHeapNode *pFreeCur = self->pFreeBlocksHead; // 0x00410a35

    // unlink from the used list
    if (pNode->pPrev != NULL) {
        pNode->pPrev->pNext = pNode->pNext;
    } else {
        self->pUsedBlocksHead = pNode->pNext;
    }
    if (pNode->pNext != NULL) {
        pNode->pNext->pPrev = pNode->pPrev;
    }

    // empty free list
    if (pFreeCur == NULL) {
        self->pFreeBlocksHead = pNode;
        pNode->pNext = NULL;
        pNode->pPrev = NULL;
        return;
    }

    // walk the sorted free list (identical to 0x00410860's 0x00410a62..8d)
    while (true) {
        uint8_t *curStart = pFreeCur->pData;
        uint8_t *curEnd = curStart + pFreeCur->nSize;
        uint8_t *nodeStart = pNode->pData;
        if (nodeStart == curEnd) {
            break;
        }
        uint8_t *nodeEnd = nodeStart + pNode->nSize;
        if (nodeEnd == curStart) {
            pFreeCur->pData = pNode->pData;
            break;
        }
        if (nodeEnd < curStart) {
            pNode->pNext = pFreeCur;
            pNode->pPrev = pFreeCur->pPrev;
            if (pFreeCur->pPrev != NULL) {
                pFreeCur->pPrev->pNext = pNode;
                pFreeCur->pPrev = pNode;
                return;
            }
            self->pFreeBlocksHead = pNode;
            pFreeCur->pPrev = pNode;
            return;
        }
        if (pFreeCur->pNext == NULL) {
            pFreeCur->pNext = pNode;
            pNode->pPrev = pFreeCur;
            pNode->pNext = NULL;
        }
        pFreeCur = pFreeCur->pNext;
        if (pFreeCur == NULL) {
            self->pFreeBlocksHead = pNode;
            pNode->pNext = NULL;
            pNode->pPrev = NULL;
            return;
        }
    }

    // coalesce + descriptor to the node pool (0x00410aa3..af4)
    pFreeCur->nSize += pNode->nSize;
    *(void **)pNode = self->freeListNodes.pFreeHead;
    self->freeListNodes.pFreeHead = pNode;
}
RE_REPLACE_SIG(0x00410a20, CNetPacketHeap_FreeBlockByPayloadPtr, "src/game/net_transport.cpp", "8b44240453");

// ===========================================================================
// P119j/P119k chunk (session 351): the last two M119 functions,
// 0x00410b00 and 0x00410da0.
// The 0x0040ffe0 pump body above calls 0x00410b00 through the RE_FUNC macro at
// line 998; undefine that name here so the definition below is the real one
// (the pump sites are textually above and keep the macro -> JMP into this body,
// same trick as the chunk-3 header).
// ===========================================================================
#undef CNetTransport_FlushUnreliableSendQueue

// ---- callees of this chunk; RET n read from the original bodies in the
// disassembly THIS session (0x004110e0 RET 0x8 at 0x004110ee/0x004110fd,
// 0x00411100 RET 0x8 at 0x0041110a/0x00411118: BOTH take two stack args and do
// not read ECX, hence __stdcall; 0x00411000 RET 0x4 at 0x0041105c and
// 0x00411060 RET 0x4 at 0x004110d2: thiscall ECX = dispatcher + index) ----
#define CNetPacketDispatcher_BinarySearchHandlerByOpcode RE_FUNC(SNetHandlerEntry *(__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t wireOpcode), 0x00410fb0) // RET 4; NULL when not found (mpsetup.cpp:536, callers JZ at 0x0051103b/0x00511044)
#define CNetPacketDispatcher_InstantiateHandlerAt        RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t index), 0x00411000) // RET 4; ECX=dispatcher (MOV ESI,ECX 0x00411007), factory CALL [entry+4] + share to same-factory entries
#define CNetPacketDispatcher_DestroyHandlerAt            RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *, int32_t index), 0x00411060) // RET 4; canonical mpsetup.cpp:2789; refreshes +0x04/+0x08 from the CDynArray (0x00411068/0x004110a0), CALL [handler]+PUSH 1
#define NetPacket_ExtractOpcode                          RE_FUNC(uint32_t (__stdcall *)(uint32_t dpidFrom, const uint8_t *pPacket), 0x004110e0) // dpidFrom ? pPacket[0]&0x7f : *(uint32_t*)pPacket
#define NetPacket_IsReliableFlagSet                      RE_FUNC(uint32_t (__stdcall *)(uint32_t dpidFrom, const uint8_t *pPacket), 0x00411100) // dpidFrom ? pPacket[0]>>7 : 0
#define CNetPlayerTable_ResolveLocalPlayerSlot           RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetPlayerTable *), 0x00404960) // canonical net_chat.cpp:234 (hooked; call goes through its JMP), bare RET
#define CNetPlayerTable_FindSlotByDPID                   RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetPlayerTable *, const uint32_t *), 0x00406310) // RET 4; canonical net_sync.cpp:3704 (hooked)
#define CNetPlayerTable_RemovePlayerByDPID               RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetPlayerTable *, const uint32_t *), 0x00413120) // M120 range, not rebuilt
#define CNetTransport_DirectPlaySendRaw                  RE_FUNC(int32_t (__attribute__((thiscall)) *)(CNetTransport *, uint32_t dpidTo, void *pData, int32_t nSize, uint32_t dwFlags), 0x00411b60) // M119 later range, not rebuilt
#define SCoalesceSendBuffer_AppendPacket                 RE_FUNC(int32_t (__attribute__((thiscall)) *)(SCoalesceSendBuffer *, void *pData, int32_t nSize), 0x00411fe0) // M119 later range, not rebuilt

// 0x00410da0: __attribute__((thiscall))(CNetPacketDispatcher *ECX, CNetTransport
// *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData),
// RET 0x10. When the handler table is dirty it is rebuilt in place (destroy all
// -> sort -> instantiate all, the same sequence as RebuildAndSortHandlerTable
// 0x00410660), then every handler whose PreSendHook (vtable slot +0x0c) exists
// is notified for this outgoing packet: one pass for a plain packet, one pass
// per sub-packet for a coalesced bundle (wire opcode = map[2]).
// FAST PATH (Argon audit found nothing) behind the RE_SELFTEST gate in
// src/selftest/st_net_transport.cpp.
void __attribute__((thiscall)) CNetPacketDispatcher_InvokePreSendHooks(
    CNetPacketDispatcher *self, CNetTransport *pTransport,
    uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData)
{
    // 0x00410da9: dirty gate +0x0c
    if (self->bNeedsRebuild != 0) {
        // +0x04/+0x08 refreshed from the CDynArray (as 0x00410660 does)
        CDynArray *pArr = self->pArray;
        self->pSortedTable   = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData : NULL;
        self->nSortedCount   = (pArr != NULL) ? pArr->nCount : 0;
        self->bHasPreSendHooks  = 0;
        self->bHasPostSendHooks = 0;

        for (int32_t i = 0; i < self->nSortedCount; ++i) {
            CNetPacketDispatcher_DestroyHandlerAt(self, i);   // 0x00410dd9
        }
        // 0x00410de9: the shared opcode comparator 0x00407850 (M127d-4: rebuilt in
        // d3dapp.cpp, called by name)
        CRT_qsort(self->pSortedTable, (size_t)self->nSortedCount,
                  sizeof(SNetHandlerEntry),
                  CNetHandlerEntry_Compare);
        for (int32_t i = 0; i < self->nSortedCount; ++i) {
            CNetPacketDispatcher_InstantiateHandlerAt(self, i); // 0x00410e09
        }
        // 0x00410e19: handler+0x08 -> dispatcher +0x10, handler+0x0c -> +0x14,
        // break when both set. NO NULL guard on the handler object (a NULL
        // handler faults here in the original too, mpsetup.cpp:4066 note).
        for (int32_t i = 0; i < self->nSortedCount; ++i) {
            CNetPacketHandler *pHandler = (CNetPacketHandler *)self->pSortedTable[i].pHandlerObj;
            if (pHandler->bHasPreSendHook != 0) self->bHasPreSendHooks  = 1;
            if (pHandler->bHasOtherHook   != 0) self->bHasPostSendHooks = 1;
            if (self->bHasPreSendHooks != 0 && self->bHasPostSendHooks != 0) break;
        }
        self->bNeedsRebuild = 0;                              // 0x00410e5b
    }

    if (self->bHasPreSendHooks == 0) {                        // 0x00410e62
        return;
    }

    // 0x00410e6d: opcode of this packet (server frames carry a dword opcode,
    // player frames the low 7 bits of byte 0) - both helpers are the original
    // 0x004110e0/0x00411100.
    uint32_t dpidFrom = *pDpidFrom;
    uint32_t dwOpcode = NetPacket_ExtractOpcode(dpidFrom, pPacketData);

    // lazy wire-opcode table (gate 0x00573d38 -> CALL 0x00407520)
    if (g_bNetOpcodeTableInit_573d38 == 0) {
        NetOpcodeTable_Initialize();
    }

    if (dwOpcode == g_abyWireOpcodeTable_573d3c[2]) {
        // 0x00410ea9: coalesced bundle. SIGNED int16 count at [pkt+1], first
        // entry at pkt+3, sub-packet = entry+2, entry += (int16)[entry]; the
        // count is RE-READ at every loop test (0x00410f26.., same as 0x004104d0).
        uint8_t *pSubEntry = pPacketData + 3;
        int32_t i = 0;
        if (*(int16_t *)(pPacketData + 1) > 0) {              // 0x00410ecb
            do {
                uint8_t *pSubPacket = pSubEntry + 2;
                // M144-18: the 1998 loop RELOADS *pDpidFrom from memory for EVERY
                // sub-packet - 0x00410ecf `8b13 MOV EDX,[EBX]` (pushed to 0x00411100
                // at 0x00410ed7), 0x00410ee6 `8b03 MOV EAX,[EBX]` (the TEST/JZ that
                // picks body = sub+1 vs sub) and 0x00410ef1 `8b03 MOV EAX,[EBX]`
                // (pushed to 0x004110e0 at 0x00410ef4). EBX = pDpidFrom, and the
                // PREVIOUS iteration's PreSendHook got that same non-const pointer
                // (PUSH EBX at 0x00410f21, CALL [EDX+0xc] at 0x00410f23), so it may
                // change the value between sub-packets. The outer dpidFrom (read
                // once before the loop, 0x00410e..) stays for this packet's opcode.
                uint32_t nReliable = NetPacket_IsReliableFlagSet(*pDpidFrom, pSubPacket);
                uint32_t dpidSub = *pDpidFrom;              // 0x00410ee6 reload
                void *pBody = (nReliable != 0) ? (void *)(pSubPacket + 5)
                        : ((dpidSub != 0) ? (void *)(pSubPacket + 1)
                                          : (void *)pSubPacket);
                uint32_t subOpcode = NetPacket_ExtractOpcode(*pDpidFrom, pSubPacket); // 0x00410ef1
                SNetHandlerEntry *pFound =
                    CNetPacketDispatcher_BinarySearchHandlerByOpcode(self, (int32_t)subOpcode);
                if (pFound != NULL) {
                    CNetPacketHandler *pHandler = (CNetPacketHandler *)pFound->pHandlerObj;
                    if (pHandler->bHasPreSendHook != 0) {
                        pHandler->vtable->PreSendHook(pHandler, pTransport, pDpidFrom,
                                                      pDpidTo, subOpcode, pBody);
                    }
                }
                pSubEntry += *(int16_t *)pSubEntry;
                ++i;
            } while (i < *(int16_t *)(pPacketData + 1));
        }
    } else {
        // 0x00410f50: single packet: reliable ? body = pkt+5 : (from ? pkt+1 : pkt)
        uint32_t nReliable = NetPacket_IsReliableFlagSet(dpidFrom, pPacketData);
        void *pBody = (nReliable != 0) ? (void *)(pPacketData + 5)
                : ((dpidFrom != 0) ? (void *)(pPacketData + 1)
                                   : (void *)pPacketData);
        SNetHandlerEntry *pFound =
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(self, (int32_t)dwOpcode);
        if (pFound != NULL) {
            CNetPacketHandler *pHandler = (CNetPacketHandler *)pFound->pHandlerObj;
            if (pHandler->bHasPreSendHook != 0) {
                pHandler->vtable->PreSendHook(pHandler, pTransport, pDpidFrom,
                                              pDpidTo, dwOpcode, pBody);
            }
        }
    }
}
RE_REPLACE_SIG(0x00410da0, CNetPacketDispatcher_InvokePreSendHooks, "src/game/net_transport.cpp", "515355568b");

// 0x00410b00: __attribute__((thiscall))(CNetTransport *ECX, int nPriority),
// RET 0x4 (0x00410d99). Sends everything queued in unreliableQueues[nPriority-1]
// (queue head read as [ESI + nPriority*8 + 0x234], 1-based, 0x00410b0b) and
// recycles the nodes the send path accepts. NOT TESTABLE (IDirectPlay3A
// Send/GetPlayerCaps plus the live packet heap), so this body was checked
// instruction by instruction against decomp/strat_all.asm THIS session
// (0x00410b00..0x00410d99, 668 bytes); the address comments are that asm.
void __attribute__((thiscall)) CNetTransport_FlushUnreliableSendQueue(
    CNetTransport *self, int nPriority)
{
    SNetQueueList *pQueue = &self->unreliableQueues[nPriority - 1]; // 0x00410b0b
    SNetUnreliableQueueNode *pNode = pQueue->pHead;
    if (pNode == NULL) {
        return;                                       // 0x00410b18 JZ 0x00410d94
    }

    do {
        SNetPacketHeader *pPkt = pNode->pPacketBlock; // 0x00410b26 MOV EAX,[EBX+0x14]
        int32_t bRemoveNode;

        if (pPkt == NULL) {
            bRemoveNode = 1;                          // 0x00410b2d (empty block: drop)
        } else if (pNode->bIsDirectDPID != 0) {        // 0x00410b37 JZ -> 0x00410c60
            uint32_t dpidTo = pNode->dwTarget;                       // 0x00410b42
            uint32_t dpidFrom = self->playerTable.dpidLocalPlayer;   // 0x00410b45 [ESI+0x2c]
            int32_t nSize = pPkt->nSize;                             // 0x00410b48 MOVSX word [EAX]
            uint8_t *pPayload = (uint8_t *)pPkt + 4;                 // 0x00410b5b LEA EDI,[EAX+4]

            // 0x00410b4f/0x00410b62: pre-send hooks only when a dispatcher exists.
            // The call at 0x00410b64..70 pushes (transport, &dpidFrom, &dpidTo,
            // payload) - the &-slots are ESP-relative AFTER the first PUSH, which
            // is why 0x00410b69 reads [ESP+0x1c] for the dpidFrom slot.
            if (self->pPacketDispatcher != NULL) {
                CNetPacketDispatcher_InvokePreSendHooks(self->pPacketDispatcher, self,
                                                        &dpidFrom, &dpidTo, pPayload);
            }

            // 0x00410b75..8f: IDirectPlay3A::Send (vtable slot +0x68), flags 4.
            // dpidTo/dpidFrom come from the slots, size and payload in EBP/EDI.
            HRESULT hr = self->pDirectPlay3->lpVtbl->Send(self->pDirectPlay3, dpidFrom,
                                                          dpidTo, 4, pPayload,
                                                          (uint32_t)nSize);
            if (hr < 0) {   // 0x00410b91..95: TEST EDI,EDI + JZ/JGE skip both >= 0
                SNetDPCaps caps;
                caps.dwSize = sizeof(SNetDPCaps);      // 0x00410ba8 MOV [ESP+0x28],0x28
                HRESULT hrCaps = self->pDirectPlay3->lpVtbl->GetPlayerCaps(
                    self->pDirectPlay3, dpidTo, &caps, 0);   // 0x00410bb4 CALL [ECX+0x4c]
                if (hrCaps != 0) {                     // 0x00410bb7..b9 JZ skips it all
                    // 0x00410bc5: CALL 0x00406310 (hooked net_sync.cpp:3704)
                    int32_t nSlot = CNetPlayerTable_FindSlotByDPID(&self->playerTable, &dpidTo);
                    // 0x00410bce JZ -> remove; 0x00410bd7 JNZ (local slot != 0) ->
                    // keep; 0x00410bdd JL (nSlot < 0) -> keep
                    if (nSlot == 0 ||
                        (CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable) == 0 &&
                         nSlot >= 0)) {
                        CNetPlayerTable_RemovePlayerByDPID(&self->playerTable, &dpidTo); // 0x00410be6
                    }
                }
            }

            // 0x00410bef..fd: DPERR_BUSY 0x8877010e, else SIGNED CMP against the
            // threshold at +0x1d0 (JL skips) -> 20 ms send backoff at +0x1d8.
            if (hr == (HRESULT)0x8877010e || hr >= (HRESULT)self->nSendQueueBackoffThreshold) {
                self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14;  // 0x00410bff..08
            }

            if (hr < 0) {                              // 0x00410c0e..10 JGE -> success
                // E_INVALIDARG 0x80070057 / 0x88770096 drop the node, other
                // failures keep it for another pass (0x00410c12..2a)
                bRemoveNode = (hr == (HRESULT)0x80070057 || hr == (HRESULT)0x88770096);
            } else {
                self->bandwidthStats.nPacketsSent++;                // 0x00410c31..44 (+0x148)
                self->bandwidthStats.nBytesSentThisFrame += (uint32_t)nSize; // +0x150
                self->bandwidthStats.unk_80 = (uint32_t)hr;         // 0x00410c50 (+0x1c8)
                bRemoveNode = 1;
            }
        } else {
            // 0x00410c60: target is a PLAYER SLOT index, -1 = every peer
            int32_t nSize = pPkt->nSize;               // 0x00410c60 MOVSX word [EAX]
            int32_t nTarget = (int32_t)pNode->dwTarget; // 0x00410c63
            uint8_t *pPayload = (uint8_t *)pPkt + 4;   // 0x00410c66 LEA EDX,[EAX+4]

            if (self->bCoalesceEnabled != 0) {         // 0x00410c69..75
                // 0x00410c77 CMP EDI,-1: broadcast goes to coalesceBuffers[0]
                // (+0x26c), a slot index to coalesceBuffers[1 + index]
                // (0x00410c90 LEA ECX,[EDI+ESI+0x28c], index*0x20)
                SCoalesceSendBuffer *pBuf = (nTarget == -1) ? &self->coalesceBuffers[0]
                                                            : &self->coalesceBuffers[1 + nTarget];
                bRemoveNode = SCoalesceSendBuffer_AppendPacket(pBuf, pPayload, nSize); // RET 8
            } else {
                uint32_t dpidTarget;
                int32_t bActive;
                if (nTarget == -1) {                   // 0x00410c9e..a1
                    dpidTarget = 0;                    // 0x00410ca3 XOR EDI,EDI
                    bActive = 1;
                } else {
                    // 0x00410cac..d2: read the slot DPID under the player-table CS
                    // (IAT [0x0060058c]/[0x00600618], EBX = self+0x34 = table.cs),
                    // pSlots at self+0x0c, stride 0x20, dpid = first dword
                    EnterCriticalSection(&self->playerTable.cs);
                    dpidTarget = self->playerTable.pSlots[nTarget].dpid;
                    LeaveCriticalSection(&self->playerTable.cs);
                    bActive = (dpidTarget != 0) ? 1 : 0;     // 0x00410cd0..d2 SETNZ
                }
                // 0x00410cd5..e7: an inactive target is dropped (0x00410cd9), else
                // the raw DP send (ECX = transport, RET 0x10: no caller ADD ESP).
                bRemoveNode = (bActive == 0)
                            ? 1
                            : CNetTransport_DirectPlaySendRaw(self, dpidTarget, pPayload,
                                                              nSize, 4);
            }
        }

        // 0x00410cec..f6: advance the loop pointer FIRST, keep the node in EDI,
        // then unlink/recycle only when EAX != 0 (0x00410cf6 JZ 0x00410d8a).
        SNetUnreliableQueueNode *pCur = pNode;
        pNode = pNode->pNext;

        if (bRemoveNode == 0) {
            continue;
        }

        // 0x00410cfc..d47: doubly-linked unlink; the head/tail stores address
        // [ESI + nPriority*8 + 0x234] / +0x238 (the same 1-based queue)
        if (pCur->pPrev != NULL) {
            pCur->pPrev->pNext = pCur->pNext;          // 0x00410d03..05
        } else {
            pQueue->pHead = pCur->pNext;               // 0x00410d11
            if (pCur->pNext != NULL) {
                pCur->pNext->pPrev = NULL;             // 0x00410d1a
            }
        }
        if (pCur->pNext != NULL) {
            pCur->pNext->pPrev = pCur->pPrev;          // 0x00410d27..2a
        } else {
            pQueue->pTail = pCur->pPrev;               // 0x00410d38
            if (pCur->pPrev != NULL) {
                pCur->pPrev->pNext = NULL;             // 0x00410d41
            }
        }

        // 0x00410d47..6a: DEC the WORD refcount, RE-READ the header pointer
        // (0x00410d52) and free the block at header-4 once it drops to <= 0
        // (SIGNED CMP at 0x00410d55, ECX = &packetHeap = self+0x30c). The TEST at
        // 0x00410d5c sits AFTER the compare that already dereferenced it, so it
        // cannot change behaviour here.
        if (pCur->pPacketBlock != NULL) {
            pCur->pPacketBlock->nRefCount--;
            SNetPacketHeader *pHdr = pCur->pPacketBlock;
            if (pHdr != NULL && pHdr->nRefCount <= 0) {
                CNetPacketHeap_FreeBlockByHeaderPtr(
                    &self->packetHeap,
                    (SNetPacketHeapNode **)((uint8_t *)pHdr - 4));
            }
        }

        // 0x00410d6f..84: entry dtor (PUSH 0, RET 4 - the pool owns the memory),
        // then the node itself goes back on the freeListUnreliableNodes +0x230
        // head. The TEST EDI,EDI at 0x00410d6f is dead (EDI is the loop node).
        if (pCur != NULL) {
            Net_MsgEntryScalarDtor(pCur, 0);
            *(void **)pCur = self->freeListUnreliableNodes.pFreeHead;
            self->freeListUnreliableNodes.pFreeHead = pCur;
        }
    } while (pNode != NULL);                           // 0x00410d8a
}
RE_REPLACE_SIG(0x00410b00, CNetTransport_FlushUnreliableSendQueue, "src/game/net_transport.cpp", "83ec388b44");

// ===========================================================================
// I68 P120a chunk (session 357): the six prepared M120 functions
// 0x00410fb0 / 0x00411000 / 0x00411060 / 0x004110e0 / 0x00411100 / 0x004114c0.
// FAST PATH (Argon audit found nothing) for 0x00410fb0/0x004110e0/0x00411100:
// they carry RE_SELFTEST gates in src/selftest/st_net_transport.cpp. The other
// three are NOT TESTABLE (factory/vtable calls; IDirectPlay3A/network state)
// and their bodies below were checked against decomp/strat_all.asm THIS
// session - 0x00411000 (95 B, RET 4 at 0x0041105c), 0x00411060 (117 B, RET 4
// at 0x004110d2) and 0x004114c0 (632 B, RET 4 at 0x00411735) in full; the
// address comments are that asm.
// ===========================================================================
#undef CNetTransport_FlushCoalescedSendBuffers      // the RE_FUNC macro defined above;
                                                    // the 0x0040ffe0 pump call site (004101c3)
                                                    // is textually above and keeps the macro
#undef CNetPacketDispatcher_BinarySearchHandlerByOpcode
#undef CNetPacketDispatcher_InstantiateHandlerAt
#undef CNetPacketDispatcher_DestroyHandlerAt
#undef NetPacket_ExtractOpcode                      // the small-callee macros above were used
#undef NetPacket_IsReliableFlagSet                 // by InvokePreSendHooks through the VAs

// 0x00412040: thiscall(ECX = SCoalesceSendBuffer *, uint32_t dwNow), RET 4.
// Not rebuilt; the three call sites 0x00411529/0x00411705/0x00411717 push ONE
// arg and never ADD ESP (asm THIS session), and digest:1581 notes Reset stores
// the 0x21 deadline at 0x00412063.
#define SCoalesceSendBuffer_Reset RE_FUNC(void (__attribute__((thiscall)) *)(SCoalesceSendBuffer *, uint32_t), 0x00412040)

// 0x004110e0: __stdcall(uint32_t dpidFrom, const uint8_t *pPacket), RET 8 at
// 0x004110ee/0x004110fd (entry 8b442404/85c0 = MOV EAX,[ESP+4]; TEST EAX,EAX,
// re-read by the self-test; macro note in the callee block above). Player frames
// (dpidFrom != 0) carry the 7-bit opcode in the low byte of the payload; the
// server frame (dpidFrom == 0) carries a full dword opcode at [pkt].
uint32_t __stdcall NetPacket_ExtractOpcode(uint32_t dpidFrom, const uint8_t *pPacket)
{
    if (dpidFrom == 0) return *(const uint32_t *)pPacket;
    return (uint32_t)(pPacket[0] & 0x7f);
}
RE_REPLACE_SIG(0x004110e0, NetPacket_ExtractOpcode, "src/game/net_transport.cpp", "8b44240485");

// 0x00411100: __stdcall, same entry bytes, RET 8 at 0x0041110a/0x00411118: the
// reliable bit (bit 7 of byte 0) exists only in player frames.
uint32_t __stdcall NetPacket_IsReliableFlagSet(uint32_t dpidFrom, const uint8_t *pPacket)
{
    if (dpidFrom == 0) return 0;
    return (uint32_t)pPacket[0] >> 7;
}
RE_REPLACE_SIG(0x00411100, NetPacket_IsReliableFlagSet, "src/game/net_transport.cpp", "8b44240485");

// 0x00410fb0: thiscall(CNetPacketDispatcher *ECX, int32_t wireOpcode), RET 4.
// Binary search over pSortedTable[0..nSortedCount) sorted by uWireOpcode
// (unsigned key compares; mpsetup.cpp:536 callers JZ at 0x0051103b/0x00511044).
// FAST PATH + RE_SELFTEST gate.
SNetHandlerEntry *__attribute__((thiscall)) CNetPacketDispatcher_BinarySearchHandlerByOpcode(
    CNetPacketDispatcher *self, int32_t wireOpcode)
{
    int32_t lo = 0;
    int32_t hi = self->nSortedCount - 1;
    if (hi < 0) return NULL;
    do {
        int32_t mid = (hi + lo) >> 1;
        uint32_t key = self->pSortedTable[mid].uWireOpcode;
        if (key == (uint32_t)wireOpcode) return &self->pSortedTable[mid];
        if (key < (uint32_t)wireOpcode) lo = mid + 1;
        else hi = mid - 1;
    } while (hi >= lo);
    return NULL;
}
RE_REPLACE_SIG(0x00410fb0, CNetPacketDispatcher_BinarySearchHandlerByOpcode, "src/game/net_transport.cpp", "8b51085356");

// 0x00411000: thiscall(ECX = dispatcher, int32_t index at [ESP+8]), RET 4.
// Lazily runs entry[index].pfnFactory once (original CALL [e+4] with ECX=0 from
// the TEST at 0x00411014..17 - the factories are plain no-arg allocators) and
// shares the created object with every entry AFTER index that has the same
// factory (opcode duplicates point at one handler). ASM-checked IN FULL this
// session (0x00411000..0059): table reloaded at 0x0041101e before the store;
// entries[index] re-read every iteration (0x0041103d/0x00411045); the share
// loop is a do-while with the tail CMP EDX,[ESI+8]/JL at 0x00411054..56.
void __attribute__((thiscall)) CNetPacketDispatcher_InstantiateHandlerAt(
    CNetPacketDispatcher *self, int32_t index)
{
    SNetHandlerEntry *e = &self->pSortedTable[index];     // 0x00411009..14
    if (e->pHandlerObj != NULL) return;                   // 0x00411017..19
    CNetPacketHandler *pNew = ((NetHandlerFactoryFn)e->pfnFactory)(); // 0x0041101b
    self->pSortedTable[index].pHandlerObj = pNew;         // 0x0041101e/24 (table reloaded)
    int32_t j = index + 1;                                // 0x00411021
    if (j >= self->nSortedCount) return;                  // 0x00411028..2d
    for (; j < self->nSortedCount; ++j) {                 // 0x00411036..56
        if (self->pSortedTable[j].pfnFactory == self->pSortedTable[index].pfnFactory)
            self->pSortedTable[j].pHandlerObj = self->pSortedTable[index].pHandlerObj;
    }
}
RE_REPLACE_SIG(0x00411000, CNetPacketDispatcher_InstantiateHandlerAt, "src/game/net_transport.cpp", "538b5c2408");

// 0x00411060: thiscall(ECX = dispatcher, int32_t index at [ESP+0x14]), RET 4.
// Refreshes +0x04/+0x08 from the CDynArray (0x00411068..76: [pArray+0]=data,
// 0x004110a0: [pArray+4]=count), then if entry[index] holds a handler runs the
// scalar deleting destructor (vtable slot +0x00, PUSH 1, CALL [vt] with
// ECX = handler; RET 4 - no ADD ESP at 0x00411093), clears it (table RELOADED
// at 0x00411093), refreshes the count again and NULLs the handler of every
// entry sharing this entry's factory (0x004110b2..cc). ASM-checked IN FULL
// this session (0x00411060..00d2); canonical name mpsetup.cpp:2789.
void __attribute__((thiscall)) CNetPacketDispatcher_DestroyHandlerAt(
    CNetPacketDispatcher *self, int32_t index)
{
    CDynArray *pArr = self->pArray;                       // 0x00411068
    self->pSortedTable = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData : NULL; // 0x00411072
    if (self->pSortedTable == NULL) return;               // 0x00411079
    SNetHandlerEntry *e = &self->pSortedTable[index];     // 0x0041107b..85
    if (e->pHandlerObj == NULL) return;                   // 0x00411089
    CNetPacketHandler *pHandler = (CNetPacketHandler *)e->pHandlerObj;
    pHandler->vtable->ScalarDeletingDtor(pHandler, 1);    // 0x0041108d..91
    self->pSortedTable[index].pHandlerObj = NULL;         // 0x00411093..96 (table reloaded)
    pArr = self->pArray;                                  // 0x0041109a
    self->nSortedCount = (pArr != NULL) ? pArr->nCount : 0; // 0x004110a0..ab
    if (self->nSortedCount <= 0) return;                  // 0x004110ae
    for (int32_t j = 0; j < self->nSortedCount; ++j) {    // 0x004110b2..cc
        if (self->pSortedTable[j].pfnFactory == self->pSortedTable[index].pfnFactory)
            self->pSortedTable[j].pHandlerObj = NULL;
    }
}
RE_REPLACE_SIG(0x00411060, CNetPacketDispatcher_DestroyHandlerAt, "src/game/net_transport.cpp", "5355568bf1");

#undef CNetTransport_FlushReliableRetryQueue          // macro above (call sites keep VA/JMP)

// 0x00411120: __thiscall(CNetTransport *ECX), RET 0 (ADD ESP,0x64 + RET at
// 0x004114b1). Flushes the reliableRetryQueue (+0x260): every node whose
// dwNextRetryTick (+0x10) is <= the timeGetTime taken ONCE at entry
// (0x00411129, slot [ESP+0x1c]; unsigned CMP/JA at 0x00411145..4a exits the
// whole walk, not just this node). NOT TESTABLE (IDirectPlay3A Send /
// GetPlayerCaps + live pools), so the whole body was checked instruction by
// instruction against decomp/strat_all.asm THIS session (0x00411120..0x004114b1,
// 914 bytes); every address comment is that asm. One ORIGINAL quirk kept
// verbatim, (2) below.
//  (1) NOT a quirk (review 2.4 follow-up, 11.37; stackdepth.py + a second read):
//      on the bUseGuaranteedSend +0x220 path with target = SLOT index != -1 the
//      resolved players[slot].dpid (0x004111d3..da, SHL 5 = stride 0x20) is
//      stored by MOV [ESP+0x18],EDI at 0x004111dd while the PUSH EBX of
//      0x004111d6 (the LeaveCriticalSection argument) is still on the stack, so
//      that is slot E-0x60 = the dpidTo slot, the same one the -1 path
//      (0x004111bf [ESP+0x14]) and the direct-DPID path (0x004111f3) write
//      and that 0x0041121a reads as [ESP+0x14].
//      0x0041120a MOV [ESP+0x18],ECX runs after the call popped that push:
//      slot E-0x5c = dpidFrom (local DPID). An earlier reading
//      missed the push, called dpidTo "stale" and sent to DPID 0 (all players).
//  (2) on that same guaranteed path a send failure that is not >= 0 and not one
//      of the two drop codes jumps to the loop bottom (0x00411310..12 TEST EAX
//      / JZ 0x004114a2) WITHOUT unlinking and WITHOUT advancing the node: the
//      loop re-tests the same unchanged node against the same cached now and
//      re-sends it forever. The non-guaranteed path instead always advances
//      (MOV EBP,[EBP] at 0x0041149f).
void __attribute__((thiscall)) CNetTransport_FlushReliableRetryQueue(CNetTransport *self)
{
    uint32_t dwNow = imp_timeGetTime();                        // 0x00411129
    SNetRetryQueueNode *pNode =
        (SNetRetryQueueNode *)self->reliableRetryQueue.pHead;  // 0x0041112f
    if (pNode == NULL) {
        return;                                                // 0x00411139/3b
    }

    // Loop bottom LAB_004114a2: TEST EBP,EBP / JNZ 0x00411141 - every path (the
    // `continue`s below) re-tests the advanced node for NULL before the next round.
    // PT12: this was `for (;;)`, so the round after the LAST node read NULL+0x10
    // (host CRASH addr=00000010 when a 2nd player joined over TCP/IP).
    while (pNode != NULL) {                                    // LAB_00411141 / 0x004114a2
        if (pNode->dwNextRetryTick > dwNow) {                  // 0x00411145..4a (unsigned)
            return;
        }

        SNetPacketHeader *pPkt = pNode->pPacketBlock;          // 0x00411150
        if (pPkt == NULL) {
            // 0x00411157..19d: advance, unlink (ECX = &reliableRetryQueue.pHead,
            // PUSH node, RET 4), then the original RE-READS [node+0x14] after
            // the unlink call (0x00411168) - dead here (it was NULL before), kept
            // structurally - and always ends at ReturnNode (+0x254 pool).
            SNetRetryQueueNode *pDead = pNode;
            pNode = pNode->pNext;                              // 0x00411159
            DoublyLinkedList_UnlinkNode(&self->reliableRetryQueue, pDead); // 0x00411163
            if (pDead->pPacketBlock != NULL) {                 // 0x0041116d (dead per asm)
                pDead->pPacketBlock->nRefCount--;              // 0x00411173 DEC word [EAX+2]
                if (pDead->pPacketBlock->nRefCount <= 0) {     // 0x0041117a..7f JG -> skip free
                    CNetPacketHeap_FreeBlockByPayloadPtr(&self->packetHeap,
                                                         pDead->pPacketBlock); // 0x0041118c (header ptr)
                    CFreeListPool_ReturnNode(&self->freeListReliableNodes, pDead); // 0x00411198
                    continue;                                  // 0x0041119d
                }
            }
            CFreeListPool_ReturnNode(&self->freeListReliableNodes, pDead); // LAB_0041134a
            continue;                                          // 0x00411356
        }

        if (self->bUseGuaranteedSend == 0) {                   // 0x004111a2..aa JZ 0x0041135b
            // ---- NON-guaranteed: keep the node, reschedule on accepted send ----
            int32_t nSendResult;
            if (pNode->bIsDirectDPID == 0) {
                // 0x00411472..80: CNetTransport_CoalesceOrSendUnreliable(self,
                // slot, header+4, MOVSX header size), RET 0xc.
                nSendResult = CNetTransport_CoalesceOrSendUnreliable(
                    self, pNode->nTarget, (uint8_t *)pPkt + 4, pPkt->nSize);
            } else {
                // 0x00411366..1470: direct-DPID raw send, flags 1; inline ladder
                // shape-identical to the guaranteed one (stack slots differ, the
                // dpidTo working copy written straight from [node+0x0c] at
                // 0x0041137e MOV [ESP+0x10],EDX (slot E-0x64); size stashed at [ESP+0x20] (slot E-0x54) 0x0041137a).
                uint32_t dpidTo = (uint32_t)pNode->nTarget;              // 0x0041136f/7e
                uint32_t dpidFrom = self->playerTable.dpidLocalPlayer;   // 0x00411375/82
                int32_t nSize = pPkt->nSize;                             // 0x00411366 MOVSX
                uint8_t *pPayload = (uint8_t *)pPkt + 4;                 // 0x00411372
                if (self->pPacketDispatcher != NULL) {                   // 0x00411378..86
                    CNetPacketDispatcher_InvokePreSendHooks(self->pPacketDispatcher, self,
                                                            &dpidFrom, &dpidTo, pPayload);
                }
                HRESULT hr = self->pDirectPlay3->lpVtbl->Send(self->pDirectPlay3, dpidFrom,
                                                              dpidTo, 1, pPayload,
                                                              (uint32_t)nSize);  // 0x004113b0 [ECX+0x68]
                if (hr != 0 && hr < 0) {                        // 0x004113b5..b9 TEST/JZ/JGE
                    SNetDPCaps caps;
                    caps.dwSize = sizeof(SNetDPCaps);           // 0x004113cc MOV [ESP+0x54],0x28
                    if (self->pDirectPlay3->lpVtbl->GetPlayerCaps(self->pDirectPlay3,
                            dpidTo, &caps, 0) != 0) {           // 0x004113d8 [ECX+0x4c]
                        int32_t nSlot = CNetPlayerTable_FindSlotByDPID(&self->playerTable,
                                                                       &dpidTo); // 0x004113e7
                        if (nSlot == 0 ||
                            (CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable) == 0 &&
                             nSlot >= 0)) {                     // 0x004113ee..1400
                            CNetPlayerTable_RemovePlayerByDPID(&self->playerTable,
                                                               &dpidTo); // 0x0041140a
                        }
                    }
                }
                if (hr == (HRESULT)0x8877010e ||
                    hr >= (HRESULT)self->nSendQueueBackoffThreshold) { // 0x0041140f..1d (SIGNED)
                    self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14; // 0x0041141f..28
                }
                if (hr < 0) {                                   // 0x0041142e..
                    nSendResult = (hr == (HRESULT)0x80070057 ||
                                   hr == (HRESULT)0x88770096) ? 1 : 0; // 0x00411432..44
                } else {
                    self->bandwidthStats.nPacketsSent++;        // 0x00411446 (+0x148)
                    self->bandwidthStats.nBytesSentThisFrame += (uint32_t)nSize; // +0x150 (EDX slot)
                    self->bandwidthStats.unk_80 = (uint32_t)hr; // +0x1c8
                    nSendResult = 1;                            // 0x0041146b
                }
            }
            if (nSendResult != 0) {                             // 0x00411485 TEST EAX / JZ
                // 0x00411489 CALL [0x006007b0], 0x0041148f ADD EAX,[ESI+0x22c],
                // 0x00411495 MOV [EBP+0x10]: the fresh time reschedules THIS node
                // only. The loop cutoff slot E-0x58 (dwNow) is written once at
                // 0x00411135 and re-read at 0x00411141 every round - never refreshed.
                pNode->dwNextRetryTick = imp_timeGetTime() + (uint32_t)self->nRetryIntervalMs; // 0x00411489/8f/95
                pNode->nRetryCount++;                           // 0x00411498..9c ([EBP+0x1c])
            }
            pNode = pNode->pNext;                               // 0x0041149f
            continue;
        }

        // ---- guaranteed: one send, then unlink + recycle ----
        uint32_t dpidTo;       // slot E-0x60; written on all three paths below
        int32_t bHasTarget;
        if (pNode->bIsDirectDPID == 0) {                        // 0x004111b0..b5
            int32_t nSlot = pNode->nTarget;                     // 0x004111b7
            if (nSlot == -1) {                                  // 0x004111ba/75
                dpidTo = 0;                                     // 0x004111bf
                bHasTarget = 1;                                 // 0x004111f7 MOV EAX,1
            } else {
                EnterCriticalSection(&self->playerTable.cs);    // 0x004111cc [0x0060058c]
                uint32_t dpid = self->playerTable.pSlots[nSlot].dpid; // 0x004111d3..da
                LeaveCriticalSection(&self->playerTable.cs);    // 0x004111e1 [0x00600618]
                dpidTo = dpid;                                  // 0x004111dd (one push in flight)
                bHasTarget = (dpid != 0) ? 1 : 0;               // 0x004111e7..eb SETNZ
            }
        } else {
            dpidTo = (uint32_t)pNode->nTarget;                  // 0x004111f0..f3
            bHasTarget = 1;                                     // 0x004111f7
        }

        if (bHasTarget != 0) {                                  // 0x004111fc..fe JZ 0x00411318
            int32_t nSize = pPkt->nSize;                        // 0x00411214 MOVSX
            uint8_t *pPayload = (uint8_t *)pPkt + 4;            // 0x00411217
            uint32_t dpidFrom = self->playerTable.dpidLocalPlayer; // 0x00411207/0a
            if (self->pPacketDispatcher != NULL) {              // 0x0041120e/1e..24
                CNetPacketDispatcher_InvokePreSendHooks(self->pPacketDispatcher, self,
                                                        &dpidFrom, &dpidTo, pPayload);
            }
            HRESULT hr = self->pDirectPlay3->lpVtbl->Send(self->pDirectPlay3, dpidFrom,
                                                          dpidTo, 1, pPayload,
                                                          (uint32_t)nSize);  // 0x0041124e
            if (hr != 0 && hr < 0) {                            // 0x00411253..57
                SNetDPCaps caps;
                caps.dwSize = sizeof(SNetDPCaps);               // 0x0041126a
                if (self->pDirectPlay3->lpVtbl->GetPlayerCaps(self->pDirectPlay3,
                        dpidTo, &caps, 0) != 0) {               // 0x00411276
                    int32_t nSlot = CNetPlayerTable_FindSlotByDPID(&self->playerTable,
                                                                   &dpidTo); // 0x00411285
                    if (nSlot == 0 ||
                        (CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable) == 0 &&
                         nSlot >= 0)) {                         // 0x0041128a..a4
                        CNetPlayerTable_RemovePlayerByDPID(&self->playerTable,
                                                           &dpidTo); // 0x004112ae
                    }
                }
            }
            if (hr == (HRESULT)0x8877010e ||
                hr >= (HRESULT)self->nSendQueueBackoffThreshold) { // 0x004112b3..c1 (SIGNED JL skip)
                self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14; // 0x004112c3..cc
            }
            int32_t bSendDone;
            if (hr < 0) {                                       // 0x004112d2..
                bSendDone = (hr == (HRESULT)0x80070057 ||
                             hr == (HRESULT)0x88770096);        // 0x004112d6..e8
            } else {
                self->bandwidthStats.nPacketsSent++;            // 0x004112ea (+0x148)
                self->bandwidthStats.nBytesSentThisFrame += (uint32_t)nSize; // +0x150 (EDI=nSize)
                self->bandwidthStats.unk_80 = (uint32_t)hr;     // +0x1c8
                bSendDone = 1;                                  // 0x0041130b
            }
            if (bSendDone == 0) {
                continue;  // quirk (2): 0x00411312 JZ 0x004114a2 with EBP NOT
                           // advanced -> the original re-sends THIS node forever
            }
        }

        // LAB_0x00411318: success / drop / no-target -> unlink, refcount-- and
        // free the block at <= 0 (header ptr into FreeBlockByPayloadPtr), node
        // back to the +0x254 pool.
        SNetRetryQueueNode *pDead = pNode;
        pNode = pNode->pNext;                                   // 0x0041131a
        DoublyLinkedList_UnlinkNode(&self->reliableRetryQueue, pDead); // 0x00411324
        if (pDead->pPacketBlock != NULL) {                      // 0x0041132c (always true here)
            pDead->pPacketBlock->nRefCount--;                   // 0x00411330
            if (pDead->pPacketBlock->nRefCount <= 0) {          // 0x0041133c JG
                CNetPacketHeap_FreeBlockByPayloadPtr(&self->packetHeap,
                                                     pDead->pPacketBlock); // 0x00411345
            }
        }
        CFreeListPool_ReturnNode(&self->freeListReliableNodes, pDead); // 0x00411351
        // 0x00411356 JMP 0x004114a2 -> loop on with the already-advanced node
    }
}
RE_REPLACE_SIG(0x00411120, CNetTransport_FlushReliableRetryQueue, "Net", "83ec645355");

// 0x004114c0: thiscall(CNetTransport *ECX, int nForce at [ESP+0x44]), RET 4
// (0x00411735). Flushes coalesceBuffers[0] (the all-peers/broadcast bundle,
// "index -1" in the caller's naming - the dead CMP EDI,-1 tests at 0x00411556/
// 0x004115ac never fire here) and coalesceBuffers[1..4] (one per player slot
// 0..3). A buffer flushes when its signed bundle count word [pBundleHdr+1] > 0
// AND (force != 0 OR nOffset >= nFlushThreshold OR now >= dwDeadlineTick,
// unsigned JC at 0x00411501/004115a3). NOT TESTABLE: IDirectPlay3A Send/
// GetPlayerCaps, the player-table CS and the live dispatcher; body checked
// against decomp/strat_all.asm 0x004114c0..0x00411735 (632 bytes) THIS session,
// instruction by instruction. Quirks kept: timeGetTime re-read at every loop
// iteration (0x00411579) and again for the backoff (0x004116a2); buffer 0's
// SUCCESS does NOT call Reset - the fields are reset inline at 0x00411530..4d
// (hdr count=0, nOffset=3, nRemaining=nCapacity-3, nPendingFails=0, deadline=
// now+0x21); buffer 0's failure path only resets past 0x10 fails (0x00411521);
// the per-player error ladder is byte-identical to CNetTransport_FlushUnreliableSendQueue
// 0x00410b91..2a (hooked CALLs to the rebuilt 0x00410da0 via its name; the
// original site 0x004115f7/0x00411611 loads ECX=[ESI+0x8c]=dispatcher and
// pushes (transport,&from,&to,data), RET 0x10).
void __attribute__((thiscall)) CNetTransport_FlushCoalescedSendBuffers(
    CNetTransport *self, int nForce)
{
    if (self->bCoalesceEnabled == 0) return;              // 0x004114c9..cf
    uint32_t now = imp_timeGetTime();                     // 0x004114dd [0x006007b0]

    SCoalesceSendBuffer *b0 = &self->coalesceBuffers[0];  // 0x004114d7 LEA EDI,[ESI+0x26c]
    if (*(int16_t *)(b0->pBundleHdr + 1) > 0 &&           // 0x004114e5..ec
        (nForce != 0 || b0->nOffset >= b0->nFlushThreshold ||
         now >= b0->dwDeadlineTick)) {                    // 0x004114ee..01
        int32_t bSent = CNetTransport_DirectPlaySendRaw(self, 0, b0->pBuffer,
                                                        b0->nOffset, 4); // 0x00411503..0f (ECX=self, RET 0x10)
        if (bSent == 0) {                                 // 0x00411514 TEST/JNZ 0x00411530
            if (++b0->nPendingFails > 0x10)               // 0x00411518..24
                SCoalesceSendBuffer_Reset(b0, now);       // 0x00411526..29
        } else {
            // 0x00411530..4d: inline reset on success (NO Reset call):
            *(int16_t *)(b0->pBundleHdr + 1) = 0;
            b0->nOffset = 3;
            b0->nRemaining = (int32_t)b0->nCapacity - 3;
            b0->nPendingFails = 0;
            b0->dwDeadlineTick = now + 0x21;
        }
    }

    for (int32_t k = 0; k < 4; ++k) {                     // 0x00411550..1556, tail 0x0041171c..28
        SCoalesceSendBuffer *pBuf = &self->coalesceBuffers[k + 1]; // 0x00411567..73 (0x28c = 0x26c+0x20)
        uint32_t t = imp_timeGetTime();                   // 0x00411579 (re-read per iteration)
        if (*(int16_t *)(pBuf->pBundleHdr + 1) <= 0) continue; // 0x0041157f..8b
        if (!(nForce != 0 || pBuf->nOffset >= pBuf->nFlushThreshold ||
              t >= pBuf->dwDeadlineTick))                 // 0x00411591..a6
            continue;
        // 0x004115ba..d2: read pSlots[k].dpid under the player-table CS
        // (LEA EBX,[ESI+0x34], IAT [0x0060058c]/[0x00600618], pSlots=[ESI+0xc],
        // stride 0x20, dpid = first dword).
        EnterCriticalSection(&self->playerTable.cs);
        uint32_t dpidTo = self->playerTable.pSlots[k].dpid;
        LeaveCriticalSection(&self->playerTable.cs);
        if (dpidTo == 0) {                                // 0x004115df..e1
            SCoalesceSendBuffer_Reset(pBuf, t);           // 0x00411710..17
            continue;
        }
        uint32_t dpidFrom = self->playerTable.dpidLocalPlayer; // 0x004115eb [ESI+0x2c]
        uint32_t nSize = (uint32_t)pBuf->nOffset;         // 0x004115ee [buf+0xc]
        uint8_t *pData = (uint8_t *)pBuf->pBuffer;        // 0x004115f5 [buf]
        if (self->pPacketDispatcher != NULL) {            // 0x004115f7..0x00411603
            CNetPacketDispatcher_InvokePreSendHooks(self->pPacketDispatcher, self,
                                                    &dpidFrom, &dpidTo, pData); // 0x00411611
        }
        // 0x00411616..2d: IDirectPlay3A::Send (vtable +0x68), flags 4; the
        // possibly rewritten dpidFrom/dpidTo are re-read from their slots.
        HRESULT hr = self->pDirectPlay3->lpVtbl->Send(self->pDirectPlay3, dpidFrom,
                                                      dpidTo, 4, pData, nSize);
        if (hr < 0) {                                     // 0x00411630..36 (JZ/JGE skip both >= 0)
            SNetDPCaps caps;
            caps.dwSize = sizeof(SNetDPCaps);             // 0x00411649 MOV [ESP+0x30],0x28
            if (self->pDirectPlay3->lpVtbl->GetPlayerCaps(self->pDirectPlay3,
                                                          dpidTo, &caps, 0) != 0) { // 0x00411655 [ECX+0x4c]
                // 0x0041165c..84: same ladder as 0x00410bc5..dd (session 351):
                // nSlot==0 removes; ResolveLocalPlayerSlot!=0 keeps; nSlot<0 keeps.
                int32_t nSlot = CNetPlayerTable_FindSlotByDPID(&self->playerTable, &dpidTo);
                if (nSlot == 0 ||
                    (CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable) == 0 &&
                     nSlot >= 0)) {
                    CNetPlayerTable_RemovePlayerByDPID(&self->playerTable, &dpidTo); // 0x0041168d
                }
            }
        }
        // 0x00411692..ab: DPERR_BUSY 0x8877010e, else SIGNED CMP against the
        // threshold at +0x1d0 (JL skips) -> 20 ms send backoff at +0x1d8.
        if (hr == (HRESULT)0x8877010e || hr >= (HRESULT)self->nSendQueueBackoffThreshold) {
            self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14;
        }
        // 0x004116b1..ea: E_INVALIDARG 0x80070057 / 0x88770096 count as "drop
        // the buffer"; >= 0 also bumps the bandwidth stats (0x004116c9..e4:
        // nPacketsSent, nBytesSentThisFrame += nSize, +0x1c8 = hr).
        int32_t bOk;
        if (hr < 0) {
            bOk = (hr == (HRESULT)0x80070057 || hr == (HRESULT)0x88770096);
        } else {
            self->bandwidthStats.nPacketsSent++;
            self->bandwidthStats.nBytesSentThisFrame += nSize;
            self->bandwidthStats.unk_80 = (uint32_t)hr;
            bOk = 1;
        }
        // 0x004116ef..17: reset when ok, else bump the fail counter and reset
        // once it passes 0x10.
        if (bOk) {
            SCoalesceSendBuffer_Reset(pBuf, t);           // 0x0041170c..17
        } else if (++pBuf->nPendingFails > 0x10) {        // 0x004116f3..03
            SCoalesceSendBuffer_Reset(pBuf, t);           // 0x00411705..17
        }
    }
}
RE_REPLACE_SIG(0x004114c0, CNetTransport_FlushCoalescedSendBuffers, "src/game/net_transport.cpp", "83ec405556");

// ===========================================================================
// I68 P120b chunk (session 358): the post-send hook walkers 0x004119c0 /
// 0x00411a60 and the raw DirectPlay send 0x00411b60. The two walkers are
// FAST PATH (Argon audited them against the whole asm, found nothing) behind
// new RE_SELFTEST gates in src/selftest/st_net_transport.cpp. 0x00411b60 is
// NOT TESTABLE (IDirectPlay3A::Send / GetPlayerCaps): its body was read IN
// FULL against decomp/strat_all.asm THIS session; every address quoted below
// comes from that read (0x00411b60..0x00411d65, size 529, RET 0x10 at
// 0x00411d2e/0x00411d62; callers 0x00410ce7 / 0x0041150f / 0x00411e78 do no
// ADD ESP).
// ===========================================================================

// 0x004119c0: thiscall(CNetPacketDispatcher *ECX, CNetTransport *pTransport,
// uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData), RET 0x10.
// Its call site in 0x00411b60 (PUSH EBX = the data pointer at 0x00411bc0 for
// both branches, then 0x00411bd0..d5 / 0x00411be4..e9) passes the same four
// arguments as CNetPacketDispatcher_InvokePreSendHooks 0x00410da0 is called
// with: (transport, &localDpid-slot, &dpidTo-arg-slot, data).
// The original INLINES the two opcode helpers and the binary search
// (P120b STEP 1: 0x00411a03..0x00411a2b holds no CALL); the rebuilt body calls
// the landed originals 0x004110e0/0x00411100/0x00410fb0 by name, the same
// choice InvokePreSendHooks makes in this file. Handler gate = handler +0x08,
// hook = vtable slot +0x0c (prep inst[2] / vt[3]; the very slots InvokePre-
// SendHooks uses, so the post-send pass reuses the +0x08 capability flag).
void __attribute__((thiscall)) CNetPacketDispatcher_InvokePostSendHookSingle(
    CNetPacketDispatcher *self, CNetTransport *pTransport,
    uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData)
{
    uint32_t dpidFrom = *pDpidFrom;
    uint32_t nReliable = NetPacket_IsReliableFlagSet(dpidFrom, pPacketData);
    void *pBody = (nReliable != 0) ? (void *)(pPacketData + 5)
            : ((dpidFrom != 0) ? (void *)(pPacketData + 1)
                               : (void *)pPacketData);
    uint32_t dwOpcode = NetPacket_ExtractOpcode(dpidFrom, pPacketData);
    SNetHandlerEntry *pFound =
        CNetPacketDispatcher_BinarySearchHandlerByOpcode(self, (int32_t)dwOpcode);
    if (pFound != NULL) {
        CNetPacketHandler *pHandler = (CNetPacketHandler *)pFound->pHandlerObj;
        if (pHandler->bHasPreSendHook != 0) {
            pHandler->vtable->PreSendHook(pHandler, pTransport, pDpidFrom,
                                          pDpidTo, dwOpcode, pBody);
        }
    }
}
RE_REPLACE_SIG(0x004119c0, CNetPacketDispatcher_InvokePostSendHookSingle, "src/game/net_transport.cpp", "8b44240853");

// 0x00411a60: same signature and convention as 0x004119c0 (RET 0x10), walking
// one coalesced bundle: first sub-entry at data+3, SIGNED int16 sub-packet
// count at data+1, sub-packet body = sub-entry+2, step += (int16)[sub-entry]
// (prep STEP 1 cites 0x00411a66..0x00411b3d). BOTH *pDpidFrom (0x00411a91/98
// MOV ECX,[ESP+0x24] (E+0x8) at 0x00411a91; count: 0x00411b21 [ESP+0x2c], 0x00411b28 MOVSX EDX,
// word [arg4+1] before CMP ECX,EDX / JNL 0x00411a8d) are RE-READ every
// iteration: the PreSendHook at 0x00411b1a receives the pDpidFrom and pBody
// pointers and may change them (F5 A958g, asm re-read session 127). The entry
// test 0x00411a76/82 CMP word [data+1],0 / JLE skips the whole loop.
void __attribute__((thiscall)) CNetPacketDispatcher_InvokePostSendHookBundle(
    CNetPacketDispatcher *self, CNetTransport *pTransport,
    uint32_t *pDpidFrom, uint32_t *pDpidTo, uint8_t *pPacketData)
{
    uint8_t *pSubEntry = pPacketData + 3;

    for (int32_t i = 0; i < (int32_t)*(const int16_t *)(pPacketData + 1); ++i) {
        uint32_t dpidFrom = *pDpidFrom;   // 0x00411a91/98 (re-read after the hook)
        uint8_t *pSubPacket = pSubEntry + 2;
        uint32_t nReliable = NetPacket_IsReliableFlagSet(dpidFrom, pSubPacket);
        void *pBody = (nReliable != 0) ? (void *)(pSubPacket + 5)
                : ((dpidFrom != 0) ? (void *)(pSubPacket + 1)
                                   : (void *)pSubPacket);
        uint32_t subOpcode = NetPacket_ExtractOpcode(dpidFrom, pSubPacket);
        SNetHandlerEntry *pFound =
            CNetPacketDispatcher_BinarySearchHandlerByOpcode(self, (int32_t)subOpcode);
        if (pFound != NULL) {
            CNetPacketHandler *pHandler = (CNetPacketHandler *)pFound->pHandlerObj;
            if (pHandler->bHasPreSendHook != 0) {
                pHandler->vtable->PreSendHook(pHandler, pTransport, pDpidFrom,
                                              pDpidTo, subOpcode, pBody);
            }
        }
        pSubEntry += *(const int16_t *)pSubEntry;   // 0x00411b1d..3d
    }
}
RE_REPLACE_SIG(0x00411a60, CNetPacketDispatcher_InvokePostSendHookBundle, "src/game/net_transport.cpp", "83ec0c538b");

#undef CNetTransport_CoalesceOrSendUnreliable           // macro at the 0x0040ffe0 callee block

// 0x00411740: __thiscall(CNetTransport *ECX, int32_t nPlayerSlot [ESP+0x40],
// void *pData [ESP+0x44], int32_t nDataSize [ESP+0x48]), RET 0xc (c2 0c 00 at
// 0x00411785/0x004117cf/0x00411973/0x004119a7). Appends to a coalesce buffer
// when +0x268 is on, else sends ONE unreliable packet (flags 4) after the
// post-send hook pass. NOT TESTABLE (IDirectPlay3A Send/GetPlayerCaps), body
// verified instruction by instruction against decomp/strat_all.asm THIS session
// (0x00411740..0x004119bf, 640 bytes); address comments are that asm. The
// slot-target search below (0x004118e2..0x00411913) is the INLINED variant
// (not the 0x00406310 call the two ladders in 0x00411120 use).
int __attribute__((thiscall)) CNetTransport_CoalesceOrSendUnreliable(
    CNetTransport *self, int32_t nPlayerSlot, void *pData, int32_t nDataSize)
{
    if (self->bCoalesceEnabled != 0) {                       // 0x00411749..51
        SCoalesceSendBuffer *pBuf = (nPlayerSlot == -1)      // 0x00411757
            ? &self->coalesceBuffers[0]                      // 0x0041175c (+0x26c)
            : &self->coalesceBuffers[1 + nPlayerSlot];       // 0x00411764..67 (slot*0x20+0x28c)
        int32_t nEntrySize = nDataSize + 2;                  // 0x00411775 LEA EDX,[ECX+2]
        if (nEntrySize > pBuf->nRemaining) {                 // 0x00411778..7a SIGNED JLE fits
            return 0;
        }
        (*(uint16_t *)((uint8_t *)pBuf->pBundleHdr + 1))++;  // 0x0041178b INC word [hdr+1]
        *(uint16_t *)((uint8_t *)pBuf->pBuffer + pBuf->nOffset)
            = (uint16_t)nEntrySize;                          // 0x00411794 MOV word [ESI+EDI],DX
        memcpy((uint8_t *)pBuf->pBuffer + pBuf->nOffset + 2, pData, (size_t)nDataSize);
                                                             // 0x004117a7..b1 MOVSD x n/4 + MOVSB
        pBuf->nOffset += nEntrySize;                         // 0x004117b3..bd
        pBuf->nRemaining -= nEntrySize;                      // 0x004117b6..c0
        return 1;
    }

    uint32_t dpidTo;
    int32_t bHasTarget;
    if (nPlayerSlot == -1) {                                 // 0x004117d6
        dpidTo = 0;                                          // 0x004117db
        bHasTarget = 1;                                      // 0x004117dd
    } else {
        EnterCriticalSection(&self->playerTable.cs);         // 0x004117e8 [0x0060058c]
        dpidTo = self->playerTable.pSlots[nPlayerSlot].dpid; // 0x004117ee..f5 (SHL 5, stride 0x20)
        LeaveCriticalSection(&self->playerTable.cs);         // 0x004117f8 [0x00600618]
        bHasTarget = (dpidTo != 0) ? 1 : 0;                  // 0x004117fe..02 SETNZ
    }
    if (bHasTarget == 0) {
        return 1;      // 0x00411807 JZ 0x0041199b: dead target = "sent" (s.358 quirk family)
    }

    uint32_t dpidFrom = self->playerTable.dpidLocalPlayer;   // 0x0041180d/20 slot [ESP+0x10]
    CNetPacketDispatcher *pDisp = self->pPacketDispatcher;   // 0x00411818
    if (pDisp != NULL) {                                     // 0x0041181e..24
        if (pDisp->bNeedsRebuild != 0) {                     // 0x00411826 [EDI+0x0c]
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp); // 0x0041182f (landed, VA/JMP)
        }
        // NAMING FLAG (RE_NOTES s.313/358): the gate at +0x10 is the pre-send
        // handler count (bHasPreSendHooks) even though this is the POST-send
        // pass; kept as named.
        if (pDisp->bHasPreSendHooks != 0) {                  // 0x00411834 [EDI+0x10]
            if (g_bNetOpcodeTableInit_573d38 == 0) {          // 0x0041183b [0x00573d38]
                NetOpcodeTable_Initialize();                 // 0x00411844
            }
            uint8_t bBundleOpcode = g_abyWireOpcodeTable_573d3c[2];   // 0x00411849/55 [0x00573d3c]
            // The original spills the byte into the pData arg slot (0x0041185a
            // MOV byte [ESP+0x44-ish],AL) and re-reads it AND 0xff at
            // 0x00411863..68 - same value; ECX = dispatcher is also loaded for
            // 0x004110e0, whose landed stdcall body never reads ECX (s.357).
            uint32_t dwOpcode = NetPacket_ExtractOpcode(dpidFrom, (const uint8_t *)pData);
            if (dwOpcode == (uint32_t)bBundleOpcode) {       // 0x0041186e..70
                CNetPacketDispatcher_InvokePostSendHookBundle(pDisp, self, &dpidFrom,
                                                              &dpidTo, (uint8_t *)pData); // 0x0041187f RET 0x10
            } else {
                CNetPacketDispatcher_InvokePostSendHookSingle(pDisp, self, &dpidFrom,
                                                              &dpidTo, (uint8_t *)pData); // 0x00411893 RET 0x10
            }
        }
    }

    HRESULT hr = self->pDirectPlay3->lpVtbl->Send(self->pDirectPlay3, dpidFrom,
                                                  dpidTo, 4, pData, (uint32_t)nDataSize);
                                                             // 0x004118b3 CALL [ECX+0x68], flags 4
    if (hr != 0 && hr < 0) {                                 // 0x004118b8..bc TEST/JZ/JGE
        SNetDPCaps caps;
        caps.dwSize = sizeof(SNetDPCaps);                    // 0x004118cf (only dword set)
        if (self->pDirectPlay3->lpVtbl->GetPlayerCaps(self->pDirectPlay3,
                dpidTo, &caps, 0) != 0) {                    // 0x004118db [ECX+0x4c]
            // 0x004118e2..0x00411913: INLINED slot search under the player-table
            // CS. nMaxPlayers read ONCE (0x004118ec [ESI+0x14]), SIGNED skip when
            // <= 0 (JLE 0x0041190c); scan stride 0x20 from [ESI+0x0c] comparing the
            // FIRST dword (entry dpid); HIT leaves the CS at 0x004119aa right
            // before joining the decision; run-off leaves FIRST (0x0041190c..0d)
            // then OR EDI,0xffffffff -> nSlot = -1.
            EnterCriticalSection(&self->playerTable.cs);     // 0x004118e6
            int32_t nMax = self->playerTable.nMaxPlayers;    // 0x004118ec
            int32_t nSlot = 0;                               // 0x004118ef XOR EDI
            int32_t bFound = 0;
            if (nMax > 0) {                                  // 0x004118f1..f3
                const SNetPlayerTableEntry *pEntry = self->playerTable.pSlots; // 0x004118f5
                while (nSlot < nMax) {                       // 0x00411908..0a
                    if (dpidTo == pEntry->dpid) { bFound = 1; break; } // 0x004118fc..fe JZ hit
                    ++nSlot;                                 // 0x00411904
                    ++pEntry;                                // 0x00411905 ADD EAX,0x20
                }
            }
            LeaveCriticalSection(&self->playerTable.cs);     // 0x0041190c/aa (both paths)
            if (!bFound) {
                nSlot = -1;                                  // 0x00411913 OR EDI,-1
            }
            // 0x00411916..28: remove iff nSlot == 0, or local slot resolves to 0
            // AND nSlot >= 0 (JNZ/JL skip).
            if (nSlot == 0 ||
                (CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable) == 0 &&
                 nSlot >= 0)) {
                CNetPlayerTable_RemovePlayerByDPID(&self->playerTable, &dpidTo); // 0x00411932 RET 4
            }
        }
    }

    if (hr == (HRESULT)0x8877010e ||
        hr >= (HRESULT)self->nSendQueueBackoffThreshold) {   // 0x00411937..45 SIGNED JL skip
        self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14; // 0x00411947..50
    }

    if (hr < 0) {                                            // 0x00411956..58
        if (hr != (HRESULT)0x80070057 && hr != (HRESULT)0x88770096) {
            return 0;                                        // 0x0041196a..73 RET 0xc
        }
    } else {
        self->bandwidthStats.nPacketsSent++;                 // 0x00411976 (+0x148)
        self->bandwidthStats.nBytesSentThisFrame += (uint32_t)nDataSize;
                                                             // 0x00411989 raw arg slot, no MOVSX
        self->bandwidthStats.unk_80 = (uint32_t)hr;          // 0x00411995 (+0x1c8)
    }
    return 1;                                                // 0x0041199b..a7
}
RE_REPLACE_SIG(0x00411740, CNetTransport_CoalesceOrSendUnreliable, "Net", "83ec2c5355");

// 0x00411ca6..d1: the per-slot keep-mask table and the two masks that have no
// name in this file yet (same VAs mpsetup.cpp:514 / net_opcodes.cpp:42-43).
// NAMING FLAG (RE_NOTES s.313): 0x005745b8 is g_5745b8 at the
// top of this file (net_opcodes.cpp names the same VA g_5745b8);
// the AND below writes it, so the merge must keep ONE name for that VA.

// the RE_FUNC macro at line 1926 has to go before the definition (s.357 pattern)
#undef CNetTransport_DirectPlaySendRaw

// 0x00411b60: __attribute__((thiscall))(CNetTransport *ECX, uint32_t dpidTo,
// void *pData, int32_t nSize, uint32_t dwFlags), RET 0x10 (0x00411d2e and
// 0x00411d62; the callers 0x00410ce7 / 0x0041150f / 0x00411e78 do no ADD ESP).
// ASM READ IN FULL THIS SESSION (0x00411b60..0x00411d65, size 529): frame
// SUB ESP,0x2c + PUSH EBX/EBP/ESI/EDI (0x00411b60..6a) => stable ESP = entry-
// 0x3c, EBX = the data arg read at [ESP+0x40] before the EDI push (0x00411b66),
// args (dpidTo, pData, nSize, dwFlags) = [ESP+0x44]/[ESP+0x40]/[ESP+0x48]/
// [ESP+0x4c] from that stable ESP. Steps: dispatcher gate + rebuild (0x00411b6d
// ..87), post-send hooks (0x00411b8c..e9, see the two walkers above), the
// IDirectPlay3A::Send push block (0x00411bee..0c), the failure ladder
// (0x00411c11..e9), the backoff gate (0x00411cf2..d0b) and the result/error
// translation with the statistics (0x00411d11..62). Quirks kept: the ladder
// needs hr != 0 AND hr < 0 (the explicit JZ at 0x00411c17, 0x00411c1d JGE);
// only caps.dwSize is initialised (0x00411c34, the other dwords stay stack
// garbage); the slot search is INLINED (no call to 0x00406310) and leaves the
// critical section through 0x00411d65 on a hit; the resolved local slot is
// stored before its < 0 test (0x00411c9f..a4); nSize for the statistics is
// re-read from the argument slot at 0x00411d37.
int32_t __attribute__((thiscall)) CNetTransport_DirectPlaySendRaw(
    CNetTransport *self, uint32_t dpidTo, void *pData, int32_t nSize, uint32_t dwFlags)
{
    // 0x00411b73 MOV EAX,[EDI+0x2c] / 0x00411b78 MOV [ESP+0x10],EAX: the hook
    // walkers get a POINTER to this local as pDpidFrom (LEA [ESP+0x14] at
    // 0x00411bcc / 0x00411be0, ESP = entry-0x40 after the PUSH EBX of 0x00411bc0).
    uint32_t dpidFrom = self->playerTable.dpidLocalPlayer;

    CNetPacketDispatcher *pDisp = self->pPacketDispatcher;        // 0x00411b6d
    if (pDisp != NULL) {                                          // 0x00411b76/7c
        if (pDisp->bNeedsRebuild != 0) {                          // 0x00411b7e..83
            CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp); // 0x00411b85/87 ECX=pDisp
        }
        // 0x00411b8c..91: the gate is dispatcher +0x10, the bHasPreSendHooks
        // count - the post-send walkers are entered on it, not on +0x14.
        if (pDisp->bHasPreSendHooks != 0) {
            // 0x00411b93..ba5: server frames carry a dword opcode, player frames
            // the low 7 bits of byte 0 (XOR ECX/MOV CL + AND 0xffffff7f).
            uint32_t dwOpcode = (dpidFrom != 0)
                              ? (uint32_t)(*(const uint8_t *)pData) & 0x7fu
                              : *(const uint32_t *)pData;
            if (g_bNetOpcodeTableInit_573d38 == 0) {               // 0x00411bab..bb2
                NetOpcodeTable_Initialize();                      // 0x00411bb4
            }
            // 0x00411bb9..bc4: byte map[2] = the coalesce-bundle wire opcode.
            if (dwOpcode == (uint32_t)g_abyWireOpcodeTable_573d3c[2]) {
                CNetPacketDispatcher_InvokePostSendHookBundle(
                    pDisp, self, &dpidFrom, &dpidTo, (uint8_t *)pData);  // 0x00411bc8..d5
            } else {
                CNetPacketDispatcher_InvokePostSendHookSingle(
                    pDisp, self, &dpidFrom, &dpidTo, (uint8_t *)pData);  // 0x00411bdc..e9
            }
        }
    }

    // 0x00411bee..0c: IDirectPlay3A::Send (vtable +0x68), pushes nSize, then
    // dwFlags, then dpidTo, then the dpidFrom local and the object pointer.
    HRESULT hr = self->pDirectPlay3->lpVtbl->Send(self->pDirectPlay3, dpidFrom,
                                                  dpidTo, dwFlags, pData,
                                                  (uint32_t)nSize);
    if (hr < 0) {                        // 0x00411c11..1d (TEST/JZ/JGE: hr != 0
                                         // is tested separately, implied by < 0)
        SNetDPCaps caps;
        caps.dwSize = sizeof(SNetDPCaps);   // 0x00411c34 MOV [ESP+0x1c],0x28
        if (self->pDirectPlay3->lpVtbl->GetPlayerCaps(
                self->pDirectPlay3, dpidTo, &caps, 0) != 0) {   // 0x00411c40..45
            // 0x00411c4b..7f: EBX = &playerTable (LEA [EDI+4]), CS at +0x30,
            // nMaxPlayers at +0x10, pSlots at +8, stride 0x20, key = dpidTo
            // read from its argument slot (0x00411c64). A hit leaves the CS
            // through 0x00411d65; a fall-through leaves -1 (0x00411c7f OR).
            int32_t nSlot = -1;
            EnterCriticalSection(&self->playerTable.cs);        // 0x00411c51/52
            if (self->playerTable.nMaxPlayers > 0) {            // 0x00411c58..5f
                for (int32_t i = 0; i < self->playerTable.nMaxPlayers; ++i) {
                    if (self->playerTable.pSlots[i].dpid == dpidTo) {   // 0x00411c68/6a
                        nSlot = i;
                        LeaveCriticalSection(&self->playerTable.cs);  // 0x00411d65..6c
                        goto lane_slot;
                    }
                }
            }
            LeaveCriticalSection(&self->playerTable.cs);        // 0x00411c78/79
            nSlot = -1;
        lane_slot:
            // 0x00411c82..e9: remove iff nSlot == 0, else resolve a negative
            // local slot lazily and remove only when that local slot is 0 and
            // nSlot >= 0.
            // 0x00411c82: TEST ESI,ESI / JZ -> remove; the sibling test below
            // reproduces the JNZ/JL skips, so bRemove = (nSlot == 0) ||
            // (nLocal == 0 && nSlot >= 0).
            if (nSlot != 0) {
                int32_t nLocal = self->playerTable.nLocalPlayerSlot;    // 0x00411c86 +0x30
                if (nLocal < 0) {                               // 0x00411c8b JGE skip
                    if (self->playerTable.dpidLocalPlayer != 0) {   // 0x00411c8d..95
                        int32_t found = CNetPlayerTable_FindSlotByDPID(
                            &self->playerTable,
                            &self->playerTable.dpidLocalPlayer);      // 0x00411c97..9a
                        self->playerTable.nLocalPlayerSlot = found;   // 0x00411ca1 (even if < 0)
                        if (found >= 0) {                           // 0x00411ca4 JL skip
                            uint32_t mask = g_PeerSlotClearMask_5423b8[found];  // 0x00411ca6
                            g_5745b4 &= mask;            // 0x00411cad..cb
                            g_5745b8 &= mask;         // 0x00411cb3..cc
                            g_5745bc &= mask;            // 0x00411cb9..d1
                        }
                    }
                    nLocal = self->playerTable.nLocalPlayerSlot;  // 0x00411cd7 re-read
                }
                if (nLocal != 0) goto lane_backoff;   // 0x00411cdc JNZ
                if (nSlot < 0) goto lane_backoff;     // 0x00411cde..e0 JL
            }
            CNetPlayerTable_RemovePlayerByDPID(&self->playerTable, &dpidTo); // 0x00411ce2..e9
        }
    }

lane_backoff:
    // 0x00411cf2..d0b: DPERR_BUSY 0x8877010e, or SIGNED CMP against the
    // threshold at +0x1d0 (JL skips) -> 20 ms send backoff at +0x1d8.
    if (hr == (HRESULT)0x8877010e || hr >= (HRESULT)self->nSendQueueBackoffThreshold) {
        self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14;   // 0x00411d02..0b
    }

    if (hr < 0) {                               // 0x00411d11..13 JGE -> stats
        // 0x00411d15..23: E_INVALIDARG 0x80070057 / 0x88770096 report success
        // (the packet is dropped), any other failure returns 0 (0x00411d25).
        if (hr == (HRESULT)0x80070057 || hr == (HRESULT)0x88770096) {
            return 1;
        }
        return 0;
    }

    // 0x00411d31..50: count +0x148, bytes +0x150 (nSize re-read from its arg
    // slot at 0x00411d37) and the DP result at +0x1c8, then 1 (0x00411d56..62).
    self->bandwidthStats.nPacketsSent++;                  // +0x148
    self->bandwidthStats.nBytesSentThisFrame += (uint32_t)nSize;  // +0x150
    self->bandwidthStats.unk_80 = (uint32_t)hr;           // +0x1c8
    return 1;
}
RE_REPLACE_SIG(0x00411b60, CNetTransport_DirectPlaySendRaw, "src/game/net_transport.cpp", "83ec2c5355");

// ===========================================================================
// I68 chunk 3 (P120c, prepared by AI Studio): the ack-record flush
// 0x00411d80, the locked DPID getter 0x00411f80, the coalesce-buffer pair
// 0x00411fe0/0x00412040, the per-slot queue purge 0x00412070 and the
// free-list pool alloc 0x004120c0.
// 0x00411fe0/0x00412040: FAST PATH (Argon audit OK) + RE_SELFTEST gates in
//   src/selftest/st_net_transport.cpp (300 cases each).
// 0x00411d80 (506 B), 0x00411f80 (81 B), 0x00412070 (69 B) and 0x004120c0
//   (148 B) are NOT self-testable (DirectPlay send + CRITICAL_SECTION /
//   critsec / live queue structures through 0x00414480/0x00414570 / CRT heap
//   0x005230f0 + CDynArray_InsertAt): all four bodies were read IN FULL
//   against decomp/strat_all.asm THIS session and are ASM-CHECKED.
// ===========================================================================

// the RE_FUNC macros of these VAs have to go before the same-name definitions
// (s.357/358 pattern; the ctor site 0x00411d80/0x004120c0 keeps the VA/JMP).
#undef CFreeListPool_Alloc                             // macro at line 44
#undef CNetTransport_FlushPendingAckBatchesAllPlayers  // macro at line 1018
#undef SCoalesceSendBuffer_AppendPacket                // macro at line 1927
#undef SCoalesceSendBuffer_Reset                       // macro at line 2227

// queue purge callees (not rebuilt): thiscall ECX=transport, ONE stack arg
// (the key pair), RET 4 - 0x00414480 reached at 0x00412087..90 and
// 0x00414570 at 0x00412095..a8, no ADD ESP at either site (asm this session).
#define CNetTransport_RemoveUnreliablePacketsForTarget RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *, const uint32_t *pKey), 0x00414480)
#define CNetTransport_RemoveReliablePacketsForTarget   RE_FUNC(void (__attribute__((thiscall)) *)(CNetTransport *, const uint32_t *pKey), 0x00414570)

// 0x00411fe0: __attribute__((thiscall))(SCoalesceSendBuffer *ECX, void *pData,
// int32_t nSize), RET 8. Appends a length-prefixed sub-packet to a coalesce
// buffer; 0 when (nSize+2) > nRemaining (SIGNED - the same guard in the copy
// this file INLINED at 0x00411ed5..edf, read in the 0x00411d80 body this
// session). FAST PATH (Argon audit OK) + self-tested 300.
int32_t __attribute__((thiscall)) SCoalesceSendBuffer_AppendPacket(
    SCoalesceSendBuffer *self, void *pData, int32_t nSize)
{
    int32_t nNeed = nSize + 2;
    if (nNeed > self->nRemaining) {
        return 0;
    }
    // bundle header packet count: SIGNED word at [pBundleHdr+1]++, then the
    // sub-packet length word (nSize+2, counting its own 2 bytes) at
    // pBuffer+nOffset and the payload at +2 (0x00411ee3..f0e inline shape:
    // INC word [hdr+1], MOV word [data+offset], REP MOVSD/MOVSB of nSize).
    *(int16_t *)(self->pBundleHdr + 1) =
        (int16_t)(*(const int16_t *)(self->pBundleHdr + 1) + 1);
    *(int16_t *)((uint8_t *)self->pBuffer + self->nOffset) = (int16_t)nNeed;
    memcpy((uint8_t *)self->pBuffer + self->nOffset + 2, pData, (size_t)nSize);
    self->nOffset += nNeed;
    self->nRemaining -= nNeed;
    return 1;
}
RE_REPLACE_SIG(0x00411fe0, SCoalesceSendBuffer_AppendPacket, "src/game/net_transport.cpp", "8bc1568b4c");

// 0x00412040: __attribute__((thiscall))(SCoalesceSendBuffer *ECX, uint32_t
// dwNow), RET 4 (call sites 0x00411529/0x00411705/0x00411717 - pinned in
// session 357). Clears the bundle-header count word, resets the write offset
// to the 3-byte header, recomputes nRemaining from nCapacity, clears
// nPendingFails and sets the flush deadline to now+0x21 (33 ms) - the same
// six stores the 0x004114c0 SUCCESS path performs INLINE at 0x00411530..4d
// (asm session 357). FAST PATH (Argon audit OK) + self-tested 300.
void __attribute__((thiscall)) SCoalesceSendBuffer_Reset(
    SCoalesceSendBuffer *self, uint32_t dwNow)
{
    *(int16_t *)(self->pBundleHdr + 1) = 0;
    self->nPendingFails = 0;
    self->nRemaining = (int32_t)self->nCapacity - 3;
    self->nOffset = 3;
    self->dwDeadlineTick = dwNow + 0x21;
}
RE_REPLACE_SIG(0x00412040, SCoalesceSendBuffer_Reset, "src/game/net_transport.cpp", "8b510433c0");

// 0x00411f80: __attribute__((thiscall))(CNetPlayerTable *ECX, int32_t idx,
// uint32_t *pOut), RET 0x8. ASM READ IN FULL THIS SESSION (0x00411f80..fce,
// 81 B, RET at 0x00411f9e/0x00411fce): idx == -1 -> *pOut = 0 and 1
// (0x00411f88..9e); else the dpid read is wrapped by the table CS (+0x30 =
// transport+0x34, IATs [0x0060058c]/[0x00600618]), slots at +8 stride 0x20
// (0x00411fa1..fba), and the RESULT re-reads *pOut after LeaveCriticalSection
// (0x00411fc2..ca). NO bounds check on idx (kept). Callers: the multi-ack
// path below (0x00411f30) and 0x00414df0 (0x00414ec8).
int32_t __attribute__((thiscall)) CNetPlayerTable_GetPlayerDPIDSafe(
    CNetPlayerTable *self, int32_t idx, uint32_t *pOut)
{
    if (idx == -1) {
        *pOut = 0;
        return 1;
    }
    EnterCriticalSection(&self->cs);            // 0x00411fa1..a6
    *pOut = self->pSlots[idx].dpid;             // 0x00411fac..ba
    LeaveCriticalSection(&self->cs);            // 0x00411fbc
    return *pOut != 0;                          // 0x00411fc2: *pOut RE-READ
}
RE_REPLACE_SIG(0x00411f80, CNetPlayerTable_GetPlayerDPIDSafe, "src/game/net_transport.cpp", "53568b7424");

// 0x00412070: __attribute__((thiscall))(CNetTransport *ECX, int32_t slot),
// RET 4. ASM READ IN FULL THIS SESSION (0x00412070..b2, 69 B): slot < 0 ->
// bare exit (0x0041207b..7d JL); else a 2-dword key on the stack at ESP+8
// with the ORIGINAL's write order kept per call: key[1]=slot BEFORE the
// PUSH (0x00412083) and key[0]=0 AFTER it (0x00412088 - the same slot seen
// through the shifted ESP; repeated at 0x00412099/0x004120a0 for the second
// callee). First callee gets ECX=self implicitly (set at 0x00412079), the
// second explicitly (MOV ECX,ESI at 0x0041209e). Only caller in the dump:
// 0x00407ef6 (M116 range).
void __attribute__((thiscall)) CNetTransport_PurgeQueuesForPlayerSlot(
    CNetTransport *self, int32_t slot)
{
    if (slot < 0) {                             // 0x0041207b..7d
        return;
    }
    uint32_t key[2];
    key[1] = (uint32_t)slot;                    // 0x00412083
    key[0] = 0;                                 // 0x00412088 (after the PUSH)
    CNetTransport_RemoveUnreliablePacketsForTarget(self, key);  // 0x00412087..90 (VA/JMP macro, #undef at the definition)
    key[1] = (uint32_t)slot;                    // 0x00412099
    key[0] = 0;                                 // 0x004120a0
    CNetTransport_RemoveReliablePacketsForTarget(self, key);    // 0x00412095..a8 (VA/JMP macro, #undef at the definition)
}
RE_REPLACE_SIG(0x00412070, CNetTransport_PurgeQueuesForPlayerSlot, "src/game/net_transport.cpp", "83ec085657");

// 0x004120c0: __attribute__((thiscall))(CFreeListPool *ECX), bare RET
// (148 B, RET at 0x0041213d/0x00412145/0x00412153). ASM READ IN FULL THIS
// SESSION: pops the +0x00 free list (0x00412146..53); else carves
// nBlockCount*0x10 bytes with CRT_malloc 0x005230f0 (cdecl ADD ESP,4 at
// 0x004120df), inserts the BLOCK POINTER into pBlockArray via
// CDynArray_InsertAt 0x00409c40 (ECX=array, EDX=&block, PUSH -1,
// 0x004120ea..f8; on failure the block leaks and the call returns NULL),
// threads the 0x10-byte nodes in a signed i<count loop (0x0041210e..27;
// first/last default to the block start 0x00412100/04, and a NEGATIVE
// nBlockCount skips the loop entirely - 0x0041210c JLE). QUIRK kept: the
// head is stored as `first`, then IMMEDIATELY re-stored as *first, i.e.
// the pool head ends up = first+0x10 (0x00412130..35), while EAX still
// returns `first` itself (MOV EAX,EDI at 0x0041212c) - the first node is
// handed out AND unlinked in one step.
void *__attribute__((thiscall)) CFreeListPool_Alloc(CFreeListPool *self)
{
    if (self->pFreeHead != NULL) {                     // 0x004120c7/0x00412146
        void *pNode = self->pFreeHead;
        self->pFreeHead = *(void **)pNode;
        return pNode;
    }
    int32_t cnt = self->nBlockCount;                   // 0x004120cd..d2
    if (cnt == 0) {
        return NULL;
    }
    void *pBlock = CRT_malloc((size_t)cnt << 4);       // 0x004120d4..e8
    if (pBlock == NULL) {
        return NULL;
    }
    if (CDynArray_InsertAt(self->pBlockArray, &pBlock, -1) == 0) {  // 0x004120ea..fa
        return NULL;
    }
    uint8_t *pFirst = (uint8_t *)pBlock;               // EDI, 0x00412100
    uint8_t *pLast  = (uint8_t *)pBlock;               // EBX, 0x00412104
    uint8_t *pCur   = (uint8_t *)pBlock;
    for (int32_t i = 0; i < cnt; ++i) {                // signed (0x00412123 JL)
        if (i == 0) pFirst = pCur;                     // 0x0041210e..12
        if (i == cnt - 1) pLast = pCur;                // 0x00412114..1b
        *(void **)pCur = pCur + 0x10;                  // 0x0041211d..21
        pCur += 0x10;
    }
    *(void **)pLast = self->pFreeHead;                 // 0x00412129..2e (NULL here)
    self->pFreeHead = pFirst;                          // 0x00412130
    self->pFreeHead = *(void **)pFirst;                // 0x00412133..35 QUIRK
    return pFirst;
}
RE_REPLACE_SIG(0x004120c0, CFreeListPool_Alloc, "src/game/net_transport.cpp", "5153558be9");

// 0x00411d80: __attribute__((thiscall))(CNetTransport *ECX), bare RET
// (506 B, RET at 0x00411f79; only caller 0x00410198 in the already-rebuilt
// CNetTransport_UpdateAndDispatchQueues). ASM READ IN FULL THIS SESSION:
// loop bound = [self+0x14] (playerTable.nMaxPlayers, 0x00411d89..96 JLE
// exit), counter EBP survives the inline-Append EBP clobber through its
// stack slot (0x00411f07 reload; C keeps idx in a variable). Per idx the
// record pointer is self+idx*0x43 with count word at +0x325 and seq dword
// at +0x327 (ackRecords[idx] {bOpcode +0, nAckCount +1, abSeq +3}).
// count == 0 skip (0x00411dba); count == 1 (0x00411dc0): lazy opcode-table
// gate 0x00411dca..d3, 5-byte pkt = wire map[3] + the seq DWORD (0x00411dd8
// ..f7) - sent directly through 0x00411b60 with flags 4 when coalesce is
// OFF (0x00411e30..78: idx == -1 dead branch still SENDS with dpid 0,
// 0x00411e35..37 + JNZ at 0x00411e61; else a CS-wrapped inline pSlots[idx]
// .dpid read at 0x00411e3e..5e - NOT a call to 0x00411f80, dpid == 0 ->
// result 1 with no send at 0x00411e65), or AppendPacket into
// coalesceBuffers[idx+1] ([0] for the dead -1, 0x00411dfd..e29). count > 1
// (0x00411e97..): MOVSX'd signed count, nLen = count*4+3 (0x00411e97..9f),
// the WHOLE record from its start sent as one sub-packet (ESI computed at
// 0x00411eb7 through the 0xc*0x43 = 0x324 factoring): coalesce OFF calls
// CNetPlayerTable_GetPlayerDPIDSafe (0x00411f27..30, ECX=self+4; FALSE ->
// result 1 at 0x00411f39, else 0x00411b60 with the fetched dpid at
// 0x00411f40..4b); coalesce ON INLINES the AppendPacket body
// (0x00411ebc..f25, identical guard/copy math - landed as the by-name call).
// Result != 0 clears the count word (0x00411e7d..89 / 0x00411f50..58).
void __attribute__((thiscall)) CNetTransport_FlushPendingAckBatchesAllPlayers(
    CNetTransport *self)
{
    int32_t n = self->playerTable.nMaxPlayers;         // 0x00411d89 [self+0x14]
    for (int32_t idx = 0; idx < n; ++idx) {            // 0x00411d96 / 0x00411f6c JL
        SNetAckRecord *rec = &self->ackRecords[idx];
        int16_t nAcks = rec->nAckCount;                // 0x00411db0..b7
        if (nAcks == 0) {                              // 0x00411dba
            continue;
        }
        int32_t bSent;
        if (nAcks == 1) {                              // 0x00411dc0
            if (g_bNetOpcodeTableInit_573d38 == 0) {    // 0x00411dca..d1 lazy gate
                NetOpcodeTable_Initialize();           // 0x00411dd3
            }
            uint8_t pkt[5];
            pkt[0] = g_abyWireOpcodeTable_573d3c[3];            // 0x00411dd8..e2 map[3]
            memcpy(pkt + 1, rec->abSeq, 4);            // 0x00411de5..f7 seq DWORD
            if (self->bCoalesceEnabled == 0) {         // 0x00411def..fb
                uint32_t dpid = 0;
                int32_t bHasDpid;
                if (idx == -1) {                       // 0x00411e30..3c DEAD
                    bHasDpid = 1;                      // dpid stays 0 - the
                } else {                               // send still happens
                    EnterCriticalSection(&self->playerTable.cs);   // 0x00411e3e..42
                    dpid = self->playerTable.pSlots[idx].dpid;     // 0x00411e48..51
                    LeaveCriticalSection(&self->playerTable.cs);   // 0x00411e50..54
                    bHasDpid = (dpid != 0);            // 0x00411e5a..5e SETNZ
                }
                if (bHasDpid == 0) {
                    bSent = 1;                         // 0x00411e65
                } else {
                    bSent = CNetTransport_DirectPlaySendRaw(self, dpid, pkt, 5, 4);
                    // 0x00411e6c..78 (PUSH 4/5/&pkt/dpid)
                }
            } else {
                SCoalesceSendBuffer *pBuf =
                    (idx == -1) ? &self->coalesceBuffers[0]      // 0x00411dfd..e0f
                                : &self->coalesceBuffers[idx + 1]; // 0x00411e16..e29
                bSent = SCoalesceSendBuffer_AppendPacket(pBuf, pkt, 5);
            }
        } else {
            uint32_t nLen = (uint32_t)(nAcks * 4 + 3); // 0x00411e97..9f MOVSX/LEA
            if (self->bCoalesceEnabled == 0) {         // 0x00411eaf..eba
                uint32_t dpid = 0;
                if (CNetPlayerTable_GetPlayerDPIDSafe(&self->playerTable, idx,
                                                      &dpid) == 0) {
                    bSent = 1;                         // 0x00411f39
                } else {
                    bSent = CNetTransport_DirectPlaySendRaw(
                        self, dpid, rec, (int32_t)nLen, 4);   // 0x00411f40..4b
                }
            } else {
                SCoalesceSendBuffer *pBuf =
                    (idx == -1) ? &self->coalesceBuffers[0]      // 0x00411ebc..ec7
                                : &self->coalesceBuffers[idx + 1]; // 0x00411ec9..ece
                // 0x00411ed5..f25 inline AppendPacket (same guard/copy math,
                // REP MOVSD/MOVSB) - landed as the by-name call.
                bSent = SCoalesceSendBuffer_AppendPacket(pBuf, rec, (int32_t)nLen);
            }
        }
        if (bSent != 0) {                              // 0x00411e7d / 0x00411f50
            rec->nAckCount = 0;                        // 0x00411e89 / 0x00411f58
        }
    }
}
RE_REPLACE_SIG(0x00411d80, CNetTransport_FlushPendingAckBatchesAllPlayers, "src/game/net_transport.cpp", "83ec18538b");

// ===========================================================================
// Chunk 4 (P120d/P120e, session 360): CHashTable_Init, CNetTransport_Join-
// Session, DPlay_ErrorToString and the CNetPlayerTable Ctor / Dtor /
// RegisterCallbacks / SetLocalPlayerDPID / SetPlayerName set. FAST PATH
// (Argon audit OK, STEP 2 issues none). The two self-testable fns
// (0x00412540, 0x00412a40) run as st_net_transport.cpp gates; the six NOT
// TESTABLE bodies were read IN FULL in decomp/strat_all.asm THIS session
// (ranges cited per function). P120d/P120e preamble structs NOT copied -
// landed on the file's existing CNetPlayerTable / containers.h CHashTable /
// mpsetup.h SNetPlayerTableEntry (field names refined above).
// Sig trims to the 5-byte rule: 0x00412370 8b44240c8b (orig 8b44240c8b542408),
// 0x00412540 81f9100104 (orig 81f910010480 = CMP ECX,0x80040110), 0x00412960
// and 0x004129d0 both 568bf1578d (orig 568bf1578d4630 / 568bf1578d7e30 - the
// two fns really do share their first 5 bytes, PUSH ESI/MOV ESI,ECX/PUSH
// EDI/LEA,verified at asm lines for 0x00412960 and 0x004129d0).
// ===========================================================================

// 0x00412160: thiscall(self, bucketCount), RET 4. ASM READ IN FULL THIS
// SESSION (0x00412160..c2): nBuckets stored at +0x00 BEFORE the malloc
// (0x00412172 MOV [EBP],EBX); ESI = count*4 (0x00412169 LEA ESI,[EBX*4]);
// CRT_malloc 0x005230f0 (0x00412175, ADD ESP,4); buckets = EAX (0x00412185);
// zero-fill ESI bytes (STOSD/STOSB 0x0041218b..95); power test: TEST BL,1
// skips the loop for odd counts (0x00412192), else SAR EBX,1 / TEST BL,1
// loop (0x00412199..9e - count 0 spins forever, KEPT); mask = nBuckets-1 iff
// the odd part is 1 (0x004121a0..a9), else +0x08 = 0 (0x004121b6); returns
// self both paths. NOT TESTABLE (CRT_malloc).
#undef CHashTable_Init
CHashTable *__attribute__((thiscall)) CHashTable_Init(CHashTable *self, uint32_t bucketCount)
{
    int32_t b = (int32_t)bucketCount;
    self->nBuckets = bucketCount;                        // 0x00412172
    uint32_t nBytes = bucketCount * 4;                   // 0x00412169
    self->ppBuckets = (SHashNode **)CRT_malloc(nBytes);  // 0x00412175 / 0x00412185
    memset(self->ppBuckets, 0, nBytes);                  // 0x0041217a..95
    if ((b & 1) == 0) {                                  // 0x00412192
        do {
            b >>= 1;                                     // 0x00412199 SAR EBX,1
        } while ((b & 1) == 0);                          // 0x0041219b..9e
    }
    if (b == 1) {                                        // 0x004121a0
        self->mask = self->nBuckets - 1;                 // 0x004121a5..a9
    } else {
        self->mask = 0;                                  // 0x004121b6
    }
    return self;                                         // 0x004121ac / 0x004121bd
}
RE_REPLACE_SIG(0x00412160, CHashTable_Init, "src/game/net_transport.cpp", "538b5c2408");

// 0x00412370: thiscall(transport, pSessionDesc, lpszShortName, lpszLongName),
// RET 0xc. ASM 0x00412370..86 THIS session: EAX=[ESP+0xc] (arg3), EDX=
// [ESP+8] (arg2), PUSH EAX; then EAX=[ESP+8] (= arg1 after the push);
// PUSH EDX, PUSH 0, PUSH EAX -> stack order (arg1, 0, arg2, arg3); tail
// CALL 0x0040fcc0 with ECX untouched (thiscall this = transport). The 0 is
// Open's bIsHost: JoinSession == OpenDirectPlaySession(self, desc, 0,
// short, long). 0x0040fcc0 is rebuilt in this file (line 973+), called by
// name (the original CALL through the VA keeps landing on it anyway).
// TESTABLE per 136c chunk 4 (session 366): the RE_SELFTEST at the chunk-4
// block of st_net_transport.cpp arms the callee's Open-fail return (mock DP
// vtable slot +0x60 on g_dpVtbl5260, hr != 0 -> 0x0040fcf1 JNZ path); the
// join-success path still ends in the 0x0040fea0 worker thread and stays
// uncovered (that is why 0x0040fcc0 itself is skipped).
int32_t __attribute__((thiscall)) CNetTransport_JoinSession(CNetTransport *self,
        const CNetSessionDesc *pSessionDesc, char *lpszShortName, char *lpszLongName)
{
    return CNetTransport_OpenDirectPlaySession(self, pSessionDesc, 0,
                                               lpszShortName, lpszLongName);
}
RE_REPLACE_SIG(0x00412370, CNetTransport_JoinSession, "src/game/net_transport.cpp", "8b44240c8b");

// 0x00412540: fastcall(ECX = hr), plain RET. Maps DirectPlay HRESULTs to
// constant .rdata message strings; 0 and 0x88770118 -> NULL, unknown codes
// -> the generic string 0x00541860. FAST PATH (P120d STEP 3 gate, Argon
// audit OK): 300 random/known HRESULTs, returned pointer compared.
const char *__attribute__((fastcall)) DPlay_ErrorToString(uint32_t hr)
{
    switch (hr) {
    case 0x80004005u: return kStr_542078;
    case 0x80004002u: return kStr_542058;
    case 0x80004001u: return kStr_542020;
    case 0x80040110u: return kStr_541f9c;
    case 0x80070057u: return kStr_541f14;
    case 0x8007000eu: return kStr_541f58;
    case 0x88770005u: return kStr_541ef0;
    case 0x8877000au: return kStr_541eb4;
    case 0x88770014u: return kStr_541e5c;
    case 0x8877001eu: return kStr_541e14;
    case 0x88770028u: return kStr_541de8;
    case 0x88770032u: return kStr_541dc8;
    case 0x8877003cu: return kStr_541da8;
    case 0x88770046u: return kStr_541d84;
    case 0x88770050u: return kStr_541c9c;
    case 0x8877005au: return kStr_541c68;
    case 0x88770078u: return kStr_541c38;
    case 0x88770082u: return kStr_541c0c;
    case 0x88770096u: return kStr_541bc0;
    case 0x887700a0u: return kStr_541b60;
    case 0x887700aau: return kStr_541b38;
    case 0x887700beu: return kStr_541b10;
    case 0x887700c8u: return kStr_541ab8;
    case 0x887700d2u: return kStr_541a8c;
    case 0x887700dcu: return kStr_541a5c;
    case 0x887700e6u: return kStr_541a08;
    case 0x887700f0u: return kStr_5419cc;
    case 0x887700fau: return kStr_541994;
    case 0x8877010eu: return kStr_54196c;
    case 0x88770118u: return NULL;
    case 0x8877012cu: return kStr_541938;
    case 0x88770136u: return kStr_541908;
    case 0x887703e8u: return kStr_5418e0;
    case 0x887703f2u: return kStr_5418c0;
    case 0x887703fcu: return kStr_541894;
    case 0x88770406u: return kStr_541870;
    case 0x8877041au: return kStr_5417ac;
    case 0x8877042eu: return kStr_5417d4;
    case 0u: return NULL;
    default: return kStr_541860;
    }
}
RE_REPLACE_SIG(0x00412540, DPlay_ErrorToString, "src/game/net_transport.cpp", "81f9100104");

// 0x00412960: thiscall(table, pDP, nSlotsInit, nRequestedMax), RET 0xc.
// ASM READ IN FULL THIS SESSION (0x00412960..9ca): InitializeCriticalSection
// (&table+0x30) via IAT [0x00600588] (0x00412964..68); +0x00 = arg1
// (0x0041297d MOV [ESI],ECX - the transport ctor 0x0040f460..68 pushes the
// pDP it just created, repo line ~506 passes pDP, 4, -1); +0x04 = 0
// (0x00412983, the transport writes its own back-pointer later at
// 0x0040f759); +0x14 = arg3 (0x00412986); +0x28 = 0 (0x00412989); +0x2c =
// -1 (0x0041298c); +0x08 = 0 (0x00412993); +0x10 = 0 (0x00412996);
// Net_PlayerTable_Realloc(table, 0, arg2, 0) (PUSH EDI/EAX/EDI, MOV ECX,
// ESI, CALL 0x00413460 at 0x00412999 - the two extra PUSH EDI at 0x0041299e/
// 9f belong to SyncMasks' args, pushed BEFORE the mask stores); mask
// globals 0x005745b4/b8/bc = 0 (0x004129a0..ac); cb[0..3] = 0
// (0x004129b5..be); Net_PlayerTable_SyncMasks(table, 0, 0, 0) (CALL
// 0x004135c0 at 0x004129c1); returns table (0x004129c6). TESTABLE per 136c
// chunk 4 (session 366) with arg2 pinned 0: 0x00413460's CMP at 0x0041348f
// then skips the free/malloc entirely (no heap at all); any other arg2 stores
// a fresh heap pointer at +0x08 (the 0x0040f450 blocker) and is uncovered.
#undef CNetPlayerTable_Ctor
CNetPlayerTable *__attribute__((thiscall)) CNetPlayerTable_Ctor(CNetPlayerTable *self,
        void *pDP, uint32_t nSlotsInit, int32_t nRequestedMax)
{
    InitializeCriticalSection(&self->cs);                // 0x00412964..68
    self->pDirectPlay = pDP;                             // 0x0041297d
    self->pOwner = NULL;                                 // 0x00412983
    self->nSlotFieldDefault = nRequestedMax;                 // 0x00412986
    self->dpidLocalPlayer = 0;                           // 0x00412989
    self->nLocalPlayerSlot = -1;                         // 0x0041298c
    self->pSlots = NULL;                                 // 0x00412993
    self->nMaxPlayers = 0;                               // 0x00412996
    CNetPlayerTable_ReallocateAndCopySlots(self, 0, nSlotsInit, 0);     // 0x0041297c..99
    g_5745b4 = 0;                             // 0x004129a0
    g_5745b8 = 0;                          // 0x004129a6 (0x005745b8, s.313 alias)
    g_5745bc = 0;                             // 0x004129ac
    self->pCbCtx = NULL;                                 // 0x004129b5
    self->pfnJoin = NULL;                                // 0x004129b8
    self->pfnLeave = NULL;                               // 0x004129bb
    self->pfnSessionLost = NULL;                         // 0x004129be
    CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks(self, 0, 0, 0);            // 0x004129c1
    return self;                                         // 0x004129c6
}
RE_REPLACE_SIG(0x00412960, CNetPlayerTable_Ctor, "src/game/net_transport.cpp", "568bf1578d");

// 0x004129d0: thiscall(table), plain RET. ASM 0x004129d0..a02 THIS session:
// Enter(&+0x30) via [0x0060058c] (0x004129d7/8); Mem_Free(pSlots) (PUSH
// [ESI+8], CALL 0x00523220, ADD ESP,4 at 0x004129de..e7); pSlots = 0 and
// +0x10 = 0 (0x004129ec/ef); Leave [0x00600618] (0x004129f3);
// DeleteCriticalSection [0x00600578] (0x004129fa). NOT TESTABLE (heap free
// + CS teardown). P120d STEP 4 note applied: callee 0x00523220 = repo
// Mem_Free (the PREP's Section A "Mem_Free" name is the same VA).
#undef CNetPlayerTable_Dtor
void __attribute__((thiscall)) CNetPlayerTable_Dtor(CNetPlayerTable *self)
{
    EnterCriticalSection(&self->cs);                     // 0x004129d4..d8
    Mem_Free(self->pSlots);                              // 0x004129de..e7
    self->pSlots = NULL;                                 // 0x004129ec
    self->nMaxPlayers = 0;                               // 0x004129ef
    LeaveCriticalSection(&self->cs);                     // 0x004129f2..f3
    DeleteCriticalSection(&self->cs);                    // 0x004129f9..fa
}
RE_REPLACE_SIG(0x004129d0, CNetPlayerTable_Dtor, "src/game/net_transport.cpp", "568bf1578d");

// 0x00412a10: thiscall(table, cb0, cb1, cb2, cb3), RET 0x10. ASM
// 0x00412a10..37 THIS session: stores +0x18/+0x1c (0x00412a18/1f), loads
// interleave with the 3 PUSH 0 for SyncMasks, stores +0x20/+0x24
// (0x00412a2c/2f), CALL 0x004135c0 with ECX = table kept from entry -
// SyncMasks(table, 0, 0, 0). TESTABLE per 136c chunk 4 (session 366): the
// gate arms zero-dpid slots, where SyncMasks' walk takes 0x004135f6 JZ for
// every slot (no mask read, no callback), and compares the four stores.
void __attribute__((thiscall)) CNetPlayerTable_RegisterCallbacks(CNetPlayerTable *self,
        void *cb0, void *cb1, void *cb2, void *cb3)
{
    self->pCbCtx = cb0;                                  // 0x00412a18
    self->pfnJoin = (PFN_PlayerSlotCb)cb1;               // 0x00412a1f
    self->pfnLeave = (PFN_PlayerSlotCb)cb2;              // 0x00412a2c
    self->pfnSessionLost = (PFN_SessionLostCb)cb3;       // 0x00412a2f
    CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks(self, 0, 0, 0);            // 0x00412a26..32
}
RE_REPLACE_SIG(0x00412a10, CNetPlayerTable_RegisterCallbacks, "src/game/net_transport.cpp", "8b4424048b");

// 0x00412a40: thiscall(table, pDPID), RET 4. ASM READ IN FULL THIS SESSION
// (0x00412a40..ac3): dpid = *pDPID stored at +0x28 (0x00412a46/4e); early
// out iff +0x2c >= 0 (TEST/JGE 0x00412a51/53) OR the STORED dpid == 0
// (0x00412a55/57); search 0x00412a63..7c: bound [EDI+0x10] SIGNED (JLE
// skip), ESI = 0, compare [EDI+0x28] against pSlots[i].dpid stride 0x20,
// hit JZ -> 0x00412ac6 Leave then JMP back with ESI = i (0x00412acd); miss
// 0x00412a7e Leave THEN OR ESI,0xffffffff (0x00412a85 - after the Leave);
// +0x2c = idx either way, including -1 (0x00412a8a), JL exit; hit ANDs
// g_PeerSlotClearMask_5423b8[idx] into 0x005745b4/b8/bc (0x00412a8f..ba).
// SELF-TESTED (st_net_transport.cpp, static-init CS: memset + LockCount -1).
#undef CNetPlayerTable_SetLocalPlayerDPID
void __attribute__((thiscall)) CNetPlayerTable_SetLocalPlayerDPID(CNetPlayerTable *self,
        const uint32_t *pDPID)
{
    uint32_t dpid = *pDPID;                              // 0x00412a46
    self->dpidLocalPlayer = dpid;                        // 0x00412a4e
    if (self->nLocalPlayerSlot >= 0 || dpid == 0) {      // 0x00412a51..57
        return;
    }
    EnterCriticalSection(&self->cs);                     // 0x00412a59..5d
    int32_t idx = -1;                                    // 0x00412a66 / 0x00412a85
    for (int32_t i = 0; i < self->nMaxPlayers; ++i) {    // 0x00412a63..7c
        if (self->dpidLocalPlayer == self->pSlots[i].dpid) {
            idx = i;
            break;                                       // 0x00412a74 -> 0x00412ac6
        }
    }
    LeaveCriticalSection(&self->cs);                     // 0x00412a7e (miss) / 0x00412ac7 (hit)
    self->nLocalPlayerSlot = idx;                        // 0x00412a8a (even -1)
    if (idx >= 0) {                                      // 0x00412a8d
        uint32_t m = g_PeerSlotClearMask_5423b8[idx];           // 0x00412a8f
        g_5745b4 &= m;                        // 0x00412a96..ae
        g_5745b8 &= m;                     // 0x00412a9c..b4
        g_5745bc &= m;                        // 0x00412aa2..ba
    }
}
RE_REPLACE_SIG(0x00412a40, CNetPlayerTable_SetLocalPlayerDPID, "src/game/net_transport.cpp", "8b44240453");

// 0x00412ad0: thiscall(table, nSlot, pName), RET 8. ASM 0x00412ad0..b20
// THIS session: Enter (0x00412ad6..da); EBP = slot arg [ESP+0x14], name arg
// [ESP+0x18]; EDI = slot<<5 (0x00412aeb/f0 SHL 5); CRT_strncpy(&pSlots[slot]
// +4 (= name field, 0x00412af3 LEA EDX,[ECX+EDI+4]), pName, 0x13) CALL
// 0x00528220 ADD ESP,0xc (0x00412af8/b00); name[0x13] = 0 (0x00412b06 MOV
// byte [EAX+EDI+0x17],0); Net_PlayerTable_BroadcastName(table, slot) (CALL
// 0x00413900 at 0x00412b0b, ECX = table); Leave (0x00412b10..11); returns
// 1 (0x00412b1a). NO slot bounds check (validated by the caller 0x00412b30,
// which CMPs +0x10) - kept. TESTABLE per 136c chunk 4 (session 366): with
// transport +0x8c pPacketDispatcher NULL both send branches of 0x00413900
// skip (0x0041393f / 0x0041399f) and nSlot != nLocalPlayerSlot keeps the DP
// SetPlayerName block at 0x00413a06 out - see the 0x00412ad0 gate.
int32_t __attribute__((thiscall)) CNetPlayerTable_SetPlayerName(CNetPlayerTable *self,
        int32_t nSlot, const char *pName)
{
    EnterCriticalSection(&self->cs);                     // 0x00412ad6..da
    SNetPlayerTableEntry *pSlot = &self->pSlots[nSlot];  // 0x00412ae4 / 0x00412aed..f0
    CRT_strncpy(pSlot->name, pName, 0x13);               // 0x00412af0..fc
    pSlot->name[0x13] = 0;                               // 0x00412b06
    CNetPlayerTable_BroadcastNameAndSyncDPlay(self, nSlot);          // 0x00412b03..0b
    LeaveCriticalSection(&self->cs);                     // 0x00412b10..11
    return 1;                                            // 0x00412b1a
}
RE_REPLACE_SIG(0x00412ad0, CNetPlayerTable_SetPlayerName, "src/game/net_transport.cpp", "5355568bf1");

// =========================================================================
// I69 chunk 1 (8 of 25 M121 fns, P121a/P121b/P121c_prep): player-table
// field setters / join-leave / dispatcher helper, 0x00412b30..0x00413360.
// FAST PATH (Argon audit of the whole asm, no issues; AI audit "OK" rows):
// the five self-testable fns (0x00412c80, 0x00412f40, 0x00413120, 0x004131f0,
// 0x00413360) are gated by st_net_transport.cpp; the three NOT TESTABLE fns
// (0x00412b30, 0x00412da0, 0x00413210 - they reach the live dispatcher and
// Net_SendFullPlayerTable_07/Net_SendPlayerSlotFlags_05, i.e. DirectPlay)
// were checked against decomp/strat_all.asm THIS session (see per-body notes).
// =========================================================================

// callees used by this chunk (net_sync.cpp rebuilt bodies called by VA; the
// installed JMPs make the call land in the rebuilt body):
#define Net_SendFullPlayerTable_07 RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *pSeq, void *pTransport, const void *pSlots, uint32_t nCount, uint32_t dwFlags), 0x0040d270) // net_sync.cpp:4946, RET 0x10
#define Net_SendPlayerSlotFlags_05 RE_FUNC(void (__attribute__((thiscall)) *)(void *pSeq, void *pTransport, uint8_t nSlot, const uint32_t *pFlagsPair), 0x0040d3a0) // net_sync.cpp:5030, RET 0xc
#define CNetPacketDispatcher_DestroyAllHandlers RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *), 0x004133d0) // mpsetup.cpp:534 same name; bare RET (0x00510fc6)

// per-slot peer-bit triplets, 16-byte stride at 0x005422bc (dwords +0x00/+0x04
// /+0x08 OR'ed into the three mask globals; +0x0c unmodelled). Same table the
// net_sync.cpp:178 g_pPeerMaskSlots_5422c0 view walks (that view is based at
// the entry's +0x04 dword, [peerIndex << 2]); bytes read via Ghidra this
// session.
#define kPeerBits_5422bc ((const uint32_t (*)[4])(uintptr_t)0x005422bc)

// 0x00412c80 is defined below; forward declaration for 0x00412b30/0x00412da0
CNetPacketHandler *__attribute__((thiscall)) CNetPacketDispatcher_FindHandlerObjectByOpcode(
        CNetPacketDispatcher *self, uint32_t wireOpcode);

// 0x00412b30: thiscall(table, nSlot, nField, dwValue), RET 0xc. Bounds-checks
// the slot against +0x10, stores dwValue into the slot's flag pair dword
// (+0x18 + nField*4), then syncs: host (nLocalPlayerSlot == 0) broadcasts the
// full table on wire map[7] via 0x0040d270 when +0x0c > 1; a non-host slot
// sends the slot's flag pair on wire map[5] via 0x0040d3a0. Handler lookup
// goes through the dispatcher at pOwner+0x8c (0x00412c80 by-name on the host
// path, RebuildAndSort + BinarySearch 0x00410fb0 on the client path).
// NOT TESTABLE (dispatcher + DirectPlay senders). ASM-CHECKED IN FULL THIS
// SESSION (0x00412b30..0x00412c75, RET 0xc at 0x00412c69/0x00412c72) against
// this body: store at 0x00412b65, host gate [ESI+0x2c]==0 0x00412b69, the
// [ESI+0xc] vs 1 gate 0x00412b70, map[7] push + CALL 0x00412c80 0x00412ba2/
// bac, SendFull pushes 0x00412bcb..d4, client 0x00410660/0x00410fb0 +
// SendSlotFlags 0x00412c4d, Leave at 0x00412c53/5a.
int32_t __attribute__((thiscall)) CNetPlayerTable_SetPlayerSlotField(CNetPlayerTable *self,
        int32_t nSlot, int32_t nField, uint32_t dwValue)
{
    if (nSlot < 0 || nSlot >= self->nMaxPlayers) {       // 0x00412b37..45
        return 0;                                        // 0x00412c6f
    }
    EnterCriticalSection(&self->cs);                     // 0x00412b4b..55
    ((uint32_t *)self->pSlots[nSlot].aSlotField)[nField] = dwValue; // 0x00412b57..65

    if (self->nLocalPlayerSlot == 0) {                   // host: own slot is 0
        if (self->nPlayers > 1) {                        // 0x00412b70 [ESI+0x0c]
            if (g_bNetOpcodeTableInit_573d38 == 0) {      // 0x00412b7a
                NetOpcodeTable_Initialize();
            }
            CNetPacketHandler *pHandler = NULL;
            CNetPacketDispatcher *pDisp = self->pOwner->pPacketDispatcher; // 0x00412b8e
            if (pDisp != NULL) {                         // 0x00412b94
                pHandler = CNetPacketDispatcher_FindHandlerObjectByOpcode(
                    pDisp, (uint32_t)g_abyWireOpcodeTable_573d3c[7]);
            }
            if (pHandler != NULL) {                      // 0x00412bbf
                EnterCriticalSection(&self->cs);
                Net_SendFullPlayerTable_07(pHandler, self->pOwner, self->pSlots,
                                           (uint32_t)self->nMaxPlayers,
                                           (uint32_t)self->nPlayers);
                LeaveCriticalSection(&self->cs);         // 0x00412c52
            }
        }
    } else {
        if (g_bNetOpcodeTableInit_573d38 == 0) {          // 0x00412bdb
            NetOpcodeTable_Initialize();
        }
        CNetPacketHandler *pHandler = NULL;
        CNetPacketDispatcher *pDisp = self->pOwner->pPacketDispatcher; // 0x00412bf2
        if (pDisp != NULL) {
            if (pDisp->bNeedsRebuild != 0) {             // 0x00412bf6..ff
                CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);
            }
            SNetHandlerEntry *node =                     // 0x00412c07..23
                CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp,
                    (int32_t)g_abyWireOpcodeTable_573d3c[5]);
            if (node != NULL) {
                pHandler = (CNetPacketHandler *)node->pHandlerObj;
            }
        }
        if (pHandler != NULL) {                          // 0x00412c32
            EnterCriticalSection(&self->cs);
            Net_SendPlayerSlotFlags_05(pHandler, self->pOwner, (uint8_t)nSlot,
                                       (const uint32_t *)self->pSlots[nSlot].aSlotField);
            LeaveCriticalSection(&self->cs);             // 0x00412c52
        }
    }
    LeaveCriticalSection(&self->cs);                     // 0x00412c59
    return 1;
}
RE_REPLACE_SIG(0x00412b30, CNetPlayerTable_SetPlayerSlotField, "src/game/net_transport.cpp", "538b5c2408");

// 0x00412c80: thiscall(disp, wireOpcode), RET 4. When bNeedsRebuild, refreshes
// +0x04/+0x08 from the registration CDynArray, clears +0x10/+0x14, destroys
// every handler through 0x00411060, qsorts by opcode (comparator 0x00407850),
// instantiates through 0x00411000 and rescans the hook flags - the same pass
// shape RebuildAndSortHandlerTable 0x00410660 walks, with per-entry helper
// CALLs instead of inline loops. Then binary-searches pSortedTable and
// returns the entry's handler object (NULL when absent).
// SELF-TESTED (st gate exercises the clean-search path; the rebuild path is
// the P121a-restored original inline loop, not a re-invented helper).
CNetPacketHandler *__attribute__((thiscall)) CNetPacketDispatcher_FindHandlerObjectByOpcode(
        CNetPacketDispatcher *self, uint32_t wireOpcode)
{
    if (self->bNeedsRebuild != 0) {                      // 0x00412c85
        CDynArray *pArr = self->pArray;                  // 0x00412c90..ca5
        self->pSortedTable = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData    : NULL;
        self->nSortedCount = (pArr != NULL) ? pArr->nCount                       : 0;
        self->bHasPreSendHooks  = 0;
        self->bHasPostSendHooks = 0;

        for (int32_t i = 0; i < self->nSortedCount; ++i) // 0x00412cbf..cf
            CNetPacketDispatcher_DestroyHandlerAt(self, i);

        CRT_qsort(self->pSortedTable, (size_t)self->nSortedCount,
                  sizeof(SNetHandlerEntry),             // 0x00412cd1..e8
                  CNetHandlerEntry_Compare);            // M127d-4: rebuilt in d3dapp.cpp

        for (int32_t i = 0; i < self->nSortedCount; ++i) // 0x00412ceb..ff
            CNetPacketDispatcher_InstantiateHandlerAt(self, i);

        for (int32_t i = 0; i < self->nSortedCount; ++i) { // 0x00412d01..3f
            CNetPacketHandler *pHandler = (CNetPacketHandler *)self->pSortedTable[i].pHandlerObj;
            if (pHandler->bHasPreSendHook != 0) self->bHasPreSendHooks = 1;
            if (pHandler->bHasOtherHook != 0)   self->bHasPostSendHooks = 1;
            if (self->bHasPreSendHooks != 0 && self->bHasPostSendHooks != 0)
                break;
        }
        self->bNeedsRebuild = 0;                         // 0x00412d41
    }

    SNetHandlerEntry *pHit = NULL;                       // 0x00412d48..72
    int32_t lo = 0;
    int32_t hi = self->nSortedCount - 1;
    while (hi >= lo) {
        int32_t mid = (hi + lo) >> 1;
        uint32_t k = self->pSortedTable[mid].uWireOpcode;
        if (k == wireOpcode) { pHit = &self->pSortedTable[mid]; break; }
        if (k < wireOpcode) lo = mid + 1; else hi = mid - 1;
    }
    return (pHit != NULL) ? (CNetPacketHandler *)pHit->pHandlerObj : NULL; // 0x00412d76..86
}
RE_REPLACE_SIG(0x00412c80, CNetPacketDispatcher_FindHandlerObjectByOpcode, "src/game/net_transport.cpp", "53568bf157");

// 0x00412da0: thiscall(table, nSlot, pPair), RET 8. Same sync ladder as
// 0x00412b30, but stores BOTH flag pair dwords (+0x18/+0x1c from pPair) in
// one critical-section trip. NOT TESTABLE (dispatcher + senders).
// ASM-CHECKED IN FULL THIS SESSION (0x00412da0..0x00412f34, RET 0x8 at
// 0x00412e7e/0x00412f12/0x00412f2a/0x00412f34) against this body: two-dword
// pair-copy loop 0x00412dd9..e8 (EDX=2, ECX=slot<<5 + 0x18), same host gate
// and ladder as 0x00412b30; client path keeps slot<<5 in EDI (0x00412ee9
// fields LEA) and re-pushes the raw slot from the stack at 0x00412ef1.
int32_t __attribute__((thiscall)) CNetPlayerTable_SetPlayerSlotBothFields(CNetPlayerTable *self,
        int32_t nSlot, const uint32_t *pPair)
{
    if (nSlot < 0 || nSlot >= self->nMaxPlayers) {       // 0x00412dab..b6
        return 0;
    }
    EnterCriticalSection(&self->cs);                     // 0x00412dbc..c4
    uint32_t *pFlags = (uint32_t *)self->pSlots[nSlot].aSlotField; // 0x00412dca..e8
    pFlags[0] = pPair[0];
    pFlags[1] = pPair[1];

    int32_t nResult = 1;                                 // 0x00412f15
    if (self->nLocalPlayerSlot == 0) {                   // 0x00412dea host
        if (self->nPlayers > 1) {                        // 0x00412df5
            if (g_bNetOpcodeTableInit_573d38 == 0) {      // 0x00412dff..e08
                NetOpcodeTable_Initialize();
            }
            CNetPacketHandler *pHandler = NULL;
            CNetPacketDispatcher *pDisp = self->pOwner->pPacketDispatcher;
            if (pDisp != NULL) {
                pHandler = CNetPacketDispatcher_FindHandlerObjectByOpcode(
                    pDisp, (uint32_t)g_abyWireOpcodeTable_573d3c[7]);
            }
            if (pHandler != NULL) {                      // 0x00412e44
                EnterCriticalSection(&self->cs);
                Net_SendFullPlayerTable_07(pHandler, self->pOwner, self->pSlots,
                                           (uint32_t)self->nMaxPlayers,
                                           (uint32_t)self->nPlayers);
                LeaveCriticalSection(&self->cs);         // 0x00412e66
                LeaveCriticalSection(&self->cs);
                return 1;                                // 0x00412e79
            }
        }
    } else {
        if (g_bNetOpcodeTableInit_573d38 == 0) {          // 0x00412e81..8a
            NetOpcodeTable_Initialize();
        }
        CNetPacketHandler *pHandler = NULL;
        CNetPacketDispatcher *pDisp = self->pOwner->pPacketDispatcher;
        if (pDisp != NULL) {
            if (pDisp->bNeedsRebuild != 0) {             // 0x00412ea9..b2
                CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);
            }
            SNetHandlerEntry *node =                     // 0x00412eb7..c3
                CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp,
                    (int32_t)g_abyWireOpcodeTable_573d3c[5]);
            if (node != NULL) pHandler = (CNetPacketHandler *)node->pHandlerObj;
        }
        if (pHandler != NULL) {                          // 0x00412ed7
            EnterCriticalSection(&self->cs);
            Net_SendPlayerSlotFlags_05(pHandler, self->pOwner, (uint8_t)nSlot,
                                       (const uint32_t *)self->pSlots[nSlot].aSlotField);
            LeaveCriticalSection(&self->cs);             // 0x00412efa
            LeaveCriticalSection(&self->cs);
            return 1;                                    // 0x00412f0d
        }
    }
    LeaveCriticalSection(&self->cs);                     // 0x00412f15..1a
    return nResult;
}
RE_REPLACE_SIG(0x00412da0, CNetPlayerTable_SetPlayerSlotBothFields, "src/game/net_transport.cpp", "5153555657");

// 0x00412f40: thiscall(table, pDpid, pName), RET 8. Takes the first empty slot
// (dpid == 0) under the CS, stores the DPID, strcpy's the name at slot+4 and
// bumps the occupied count at +0x0c; when the local slot was still unresolved
// (+0x2c < 0 and +0x28 != 0) it re-runs the SetLocalPlayerDPID search INLINE
// (0x00412fe7..0x00413057 - the original does not call 0x00412a40); then the
// new slot's peer bits are cleared (own slot, kNetSlotMask AND) or set
// (peer, 0x005422bc triplet OR), and the join callback (+0x1c, ECX = slot)
// fires when non-NULL. Returns 0 only when no slot is free.
// SELF-TESTED (st gate; the join callback stays NULL there, the leave-callback
// shape is pinned by the 0x00413120 gate).
#undef CNetPlayerTable_AddPlayer                         // RE_FUNC macro at line 923 (s.357 pattern)
int32_t __attribute__((thiscall)) CNetPlayerTable_AddPlayer(CNetPlayerTable *self,
        const uint32_t *pDpid, const char *pName)
{
    EnterCriticalSection(&self->cs);                     // 0x00412f48..51

    int32_t nFree = -1;                                  // 0x00412f57..82
    for (int32_t i = 0; i < self->nMaxPlayers; ++i) {
        if (self->pSlots[i].dpid == 0) { nFree = i; break; }
    }
    if (nFree < 0) {
        LeaveCriticalSection(&self->cs);                 // 0x00412f88..8f
        return 0;
    }

    SNetPlayerTableEntry *pSlot = &self->pSlots[nFree];  // 0x00412f9b..d0
    pSlot->dpid = *pDpid;
    strcpy(pSlot->name, pName);
    self->nPlayers += 1;

    if (self->nLocalPlayerSlot < 0 && self->dpidLocalPlayer != 0) { // 0x00412fd5..e5
        EnterCriticalSection(&self->cs);                 // 0x00412fe7..ec
        int32_t nIdx = -1;                               // 0x00412fed..0x0041300f
        for (int32_t k = 0; k < self->nMaxPlayers; ++k) {
            if (self->dpidLocalPlayer == self->pSlots[k].dpid) { nIdx = k; break; }
        }
        LeaveCriticalSection(&self->cs);                 // 0x00413011 / 0x00413109
        self->nLocalPlayerSlot = nIdx;
        if (nIdx >= 0) {                                 // AND kNetSlotMask
            uint32_t m = g_PeerSlotClearMask_5423b8[nIdx];
            g_5745b4 &= m;
            g_5745b8 &= m;
            g_5745bc &= m;
        }
    }

    if (pSlot->dpid != 0) {                              // 0x0041305e..61
        if (nFree == self->nLocalPlayerSlot) {           // 0x0041306e..9d own
            uint32_t m = g_PeerSlotClearMask_5423b8[nFree];
            g_5745b4 &= m;
            g_5745b8 &= m;
            g_5745bc &= m;
        } else {                                         // peer OR
            g_5745b4 |= kPeerBits_5422bc[nFree][0];
            g_5745b8 |= kPeerBits_5422bc[nFree][1];
            g_5745bc |= kPeerBits_5422bc[nFree][2];
        }
        if (self->pfnJoin != NULL) {                     // 0x004130e0..f1
            self->pfnJoin(nFree, pSlot, pSlot->name, 0, self->pCbCtx);
        }
    }

    LeaveCriticalSection(&self->cs);                     // 0x004130f3..06
    return 1;
}
RE_REPLACE_SIG(0x00412f40, CNetPlayerTable_AddPlayer, "src/game/net_transport.cpp", "83ec08538b");

// 0x00413120: thiscall(table, pDpid), RET 4. Finds the slot whose dpid ==
// *pDpid (loop bound +0x10, signed); on a hit with a non-zero dpid it clears
// the slot's mask bits (skipped when it is the local slot, +0x2c), fires the
// leave callback (+0x20, ECX = slot) and zeroes the dpid, DECREments the
// occupied count at +0x0c (0x004131bc DEC [ESI+0x0c] - evidence for the
// nPlayers name; seen in the 0x00412b30/0x00413210 asm this session),
// Leaves and returns 1. Not found: Leave, return 0 (0x004131e0/0x00413154).
// SELF-TESTED (st gate exercises the leave-callback shape: ECX = slot,
// stack (pName, 0, pCtx), callback increments the ctx counter buffer).
#undef CNetPlayerTable_RemovePlayerByDPID                // RE_FUNC macro at line 2000 (s.357 pattern)
int32_t __attribute__((thiscall)) CNetPlayerTable_RemovePlayerByDPID(CNetPlayerTable *self,
        const uint32_t *pDpid)
{
    EnterCriticalSection(&self->cs);                     // 0x00413126 LEA EBP,[ESI+0x30]
    if (self->nMaxPlayers >= 1) {                        // 0x00413130 TEST/JLE
        uint32_t dwTarget = *pDpid;                      // 0x00413144
        for (int32_t i = 0; i < self->nMaxPlayers; ++i) {
            SNetPlayerTableEntry *pSlot = &self->pSlots[i];
            if (pSlot->dpid == dwTarget) {
                if (pSlot->dpid != 0) {                  // 0x00413169 TEST/JZ
                    if (i != self->nLocalPlayerSlot) {   // 0x00413173 CMP/JZ
                        uint32_t m = g_PeerSlotClearMask_5423b8[i]; // 0x00413178
                        g_5745b4 &= m;
                        g_5745b8 &= m;
                        g_5745bc &= m;
                    }
                    if (self->pfnLeave != NULL) {        // 0x004131a9 MOV EAX,[ESI+0x20]
                        self->pfnLeave(i, pSlot, pSlot->name, 0, self->pCbCtx);
                    }
                }
                pSlot->dpid = 0;                         // 0x004131bc
                self->nPlayers -= 1;                     // 0x004131bc DEC [ESI+0x0c]
                LeaveCriticalSection(&self->cs);
                return 1;
            }
        }
    }
    LeaveCriticalSection(&self->cs);                     // 0x004131e0 / 0x00413154
    return 0;
}
RE_REPLACE_SIG(0x00413120, CNetPlayerTable_RemovePlayerByDPID, "src/game/net_transport.cpp", "5355568bf1");

// 0x004131f0: thiscall(table), bare RET, always returns 1. Fires the
// session-lost callback at +0x24 with ECX = the callback context at +0x18
// (0x004131f7 MOV ECX,[ECX+0x18]; CALL EAX), when set.
// SELF-TESTED (st gate: cb non-NULL / NULL, counter buffer in st.buf compared).
int32_t __attribute__((thiscall)) CNetPlayerTable_NotifySessionLost(CNetPlayerTable *self)
{
    if (self->pfnSessionLost != NULL) {                  // 0x004131f2 TEST/JZ
        self->pfnSessionLost(self->pCbCtx);              // 0x004131f7
    }
    return 1;                                            // 0x004131fc MOV EAX,1
}
RE_REPLACE_SIG(0x004131f0, CNetPlayerTable_NotifySessionLost, "src/game/net_transport.cpp", "8b412485c0");

// 0x00413210: thiscall(table), bare RET. When more than one player is
// occupied (+0x0c at 0x0041321c, CMP vs 1): lazy opcode table, wire map[7],
// dispatcher at pOwner+0x8c; when bNeedsRebuild it runs the FULL rebuild pass
// INLINE (0x00413262..0x004132fb) - refresh +0x04/+0x08 from the CDynArray,
// clear +0x10/+0x14, DestroyAllHandlers 0x004133d0 (NOT the per-entry loop of
// 0x00412c80), qsort with comparator 0x00407850, InstantiateAllHandlers
// 0x00413360 (this chunk), then the hook-flag rescan - and clears
// bNeedsRebuild. BinarySearch 0x00410fb0 picks the map[7] handler; when found
// the CS is taken and Net_SendFullPlayerTable_07 0x0040d270 runs under it.
// Returns that call's result, or 1 (0x00413216 seed) when the ladder exits
// early. NOT TESTABLE (dispatcher rebuild + DirectPlay sender). ASM-CHECKED
// IN FULL THIS SESSION (0x00413210..0x00413353, bare RET at 0x00413353)
// against this body: nPlayers>1 gate 0x0041321c/0x00413220 (NO host test -
// digest M121 watchlist holds), inline rebuild 0x00413262..0x004132f5 with
// CALL 0x004133d0 (0x0041328f), qsort pushes 0x407850/0xc/count/base
// (0x0041329a..a8), CALL 0x00413360 (0x004132ad), flag rescan handler+0x08
// ->+0x10 / handler+0x0c ->+0x14 (0x004132c3/0x004132d2), bNeedsRebuild=0
// 0x004132f5; send result stored to the [ESP+0xc] result slot at
// 0x0041333f, seed 1 written there at 0x00413222.
void __attribute__((thiscall)) CNetPacketDispatcher_InstantiateAllHandlers(CNetPacketDispatcher *self);

int32_t __attribute__((thiscall)) CNetPlayerTable_BroadcastFullTableIfHost(CNetPlayerTable *self)
{
    int32_t nResult = 1;                                 // 0x00413216 MOV EAX,1
    if (self->nPlayers > 1) {                            // 0x0041321c CMP/JLE
        if (g_bNetOpcodeTableInit_573d38 == 0) {          // 0x0041322c..3a
            NetOpcodeTable_Initialize();
        }
        CNetTransport *tr = self->pOwner;                // 0x00413242 MOV EAX,[EBP+4]
        CNetPacketDispatcher *pDisp = tr->pPacketDispatcher; // 0x00413249 [EAX+0x8c]
        CNetPacketHandler *pHandler = NULL;
        if (pDisp != NULL) {
            if (pDisp->bNeedsRebuild != 0) {             // 0x00413257
                CDynArray *pArr = pDisp->pArray;         // 0x00413262 MOV EAX,[ESI]
                pDisp->pSortedTable = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData : NULL;
                pDisp->nSortedCount = (pArr != NULL) ? pArr->nCount : 0;
                pDisp->bHasPreSendHooks  = 0;
                pDisp->bHasPostSendHooks = 0;
                CNetPacketDispatcher_DestroyAllHandlers(pDisp); // 0x0041328f
                CRT_qsort(pDisp->pSortedTable, (size_t)pDisp->nSortedCount,
                          sizeof(SNetHandlerEntry),      // 0x00413294 PUSH 0xc/0x407850
                          CNetHandlerEntry_Compare);     // M127d-4: rebuilt in d3dapp.cpp
                CNetPacketDispatcher_InstantiateAllHandlers(pDisp); // 0x004132ab
                for (int32_t i = 0; i < pDisp->nSortedCount; ++i) { // 0x004132b2..f5
                    CNetPacketHandler *h = (CNetPacketHandler *)pDisp->pSortedTable[i].pHandlerObj;
                    if (h->bHasPreSendHook != 0) pDisp->bHasPreSendHooks = 1;
                    if (h->bHasOtherHook != 0)   pDisp->bHasPostSendHooks = 1;
                    if (pDisp->bHasPreSendHooks != 0 && pDisp->bHasPostSendHooks != 0)
                        break;
                }
                pDisp->bNeedsRebuild = 0;                // (flag clear in the pass tail)
            }
            SNetHandlerEntry *node =                     // 0x004132fc
                CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp,
                    (int32_t)g_abyWireOpcodeTable_573d3c[7]);
            if (node != NULL) pHandler = (CNetPacketHandler *)node->pHandlerObj;
        }
        if (pHandler != NULL) {                          // 0x00413319 TEST/JZ
            EnterCriticalSection(&self->cs);             // 0x0041331d LEA ESI,[EBP+0x30]
            nResult = (int32_t)Net_SendFullPlayerTable_07(pHandler, tr, self->pSlots,
                                                          (uint32_t)self->nMaxPlayers,
                                                          (uint32_t)self->nPlayers); // 0x00413327..39
            LeaveCriticalSection(&self->cs);             // 0x00413343
        }
    }
    return nResult;                                      // 0x00413349..
}
RE_REPLACE_SIG(0x00413210, CNetPlayerTable_BroadcastFullTableIfHost, "src/game/net_transport.cpp", "83ec08558b");

// 0x00413360: thiscall(disp), bare RET. For every entry with pHandlerObj ==
// NULL (bound +0x08 > 0 checked once at 0x00413363): CALL [entry+0x04] with
// ECX = 0 and no stack args, store the result, then SHARE it with every later
// entry that has the same factory (0x00413396..b4) - the RebuildAndSort
// instantiate pass lifted into its own function, same quirk: a factory
// returning NULL stores 0 and the next i repeats.
// SELF-TESTED (st gate: two factories, shared-handler stores compared in the
// entries buffer).
void __attribute__((thiscall)) CNetPacketDispatcher_InstantiateAllHandlers(CNetPacketDispatcher *self)
{
    if (self->nSortedCount <= 0) return;                 // 0x00413363 TEST/JLE
    for (int32_t i = 0; i < self->nSortedCount; ++i) {
        if (self->pSortedTable[i].pHandlerObj == NULL) { // 0x00413379 TEST/JNZ
            void *pCreated = ((void *(__attribute__((thiscall)) *)(void *))
                              self->pSortedTable[i].pfnFactory)(NULL); // 0x00413380 ECX=0
            self->pSortedTable[i].pHandlerObj = pCreated;
            for (int32_t j = i + 1; j < self->nSortedCount; ++j) { // 0x00413396..b4
                if (self->pSortedTable[j].pfnFactory == self->pSortedTable[i].pfnFactory)
                    self->pSortedTable[j].pHandlerObj = pCreated;
            }
        }
    }
}
RE_REPLACE_SIG(0x00413360, CNetPacketDispatcher_InstantiateAllHandlers, "src/game/net_transport.cpp", "568bf18b46");

// =========================================================================
// I69 chunk 2 (15 of 25 M121 fns, P121d/P121e/P121f/P121g_prep): dispatcher
// handler teardown + ack-hook dispatch, player-table realloc + peer-mask
// diff, name broadcast, transport send-buffer init. FAST PATH (Argon audit
// of the whole asm, no issues; AI audit "OK" rows): 0x004135c0, 0x00413ea0
// and 0x00413f40 are gated in st_net_transport.cpp; the four NOT TESTABLE
// fns (0x004133d0 destroys handlers through the virtual deleting dtor on the
// CRT heap; 0x00413460 Mem_Free/CRT_malloc + IAT critical sections;
// 0x00413900 IDirectPlay3 SetPlayerName; 0x004141e0 CRT_malloc +
// timeGetTime + heap pointers in the compared object) were checked against
// decomp/strat_all.asm THIS session - per-body notes below each function.
// The macro handles for 0x00413460/0x004135c0/0x00413900 at the top of this
// file keep the earlier call sites on the VA/JMP (s.357 pattern); each
// definition below #undefs its own macro first.
// =========================================================================

// 0x0040d320 sender rebuilt in net_sync.cpp:5024 (thiscall (pSeq, pTransport,
// slot, name), RET 0xc pinned at net_sync.cpp:4996).
#define Net_SendPlayerNameChange_06 RE_FUNC(void (__attribute__((thiscall)) *)(void *pSeq, void *pTransport, uint8_t nSlot, const char *pName), 0x0040d320)

// 0x004133d0: __thiscall(self), bare RET. Destroys every instantiated handler
// (vtbl[0] scalar deleting dtor, flag 1) and clears all entries sharing that
// factory. Refreshes pSortedTable/nSortedCount from the CDynArray at +0x00 on
// every pass (the array can be rebuilt underneath).
// NOT TESTABLE (virtual dtor frees game objects on the CRT heap).
#undef CNetPacketDispatcher_DestroyAllHandlers
void __attribute__((thiscall)) CNetPacketDispatcher_DestroyAllHandlers(CNetPacketDispatcher *self)
{
    if (self->nSortedCount <= 0) return;                      // 0x004133db TEST/JLE
    int32_t i = 0;
    do {
        CDynArray *pArr = self->pArray;                       // 0x004133e4 re-read
        self->pSortedTable = (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData : NULL;
        if (self->pSortedTable != NULL) {
            CNetPacketHandler *pHandler =
                (CNetPacketHandler *)self->pSortedTable[i].pHandlerObj; // 0x004133f7
            if (pHandler != NULL) {
                pHandler->vtable->ScalarDeletingDtor(pHandler, 1);      // 0x004133ff..03 vtbl[0](1)
                self->pSortedTable[i].pHandlerObj = NULL;
                pArr = self->pArray;                          // 0x0041340c re-read
                self->nSortedCount = (pArr != NULL) ? pArr->nCount : 0;
                for (int32_t j = 0; j < self->nSortedCount; j++) {      // 0x00413419..3e
                    if (self->pSortedTable[j].pfnFactory == self->pSortedTable[i].pfnFactory)
                        self->pSortedTable[j].pHandlerObj = NULL;
                }
            }
        }
        i++;                                                  // 0x00413440
    } while (i < self->nSortedCount);
}
RE_REPLACE_SIG(0x004133d0, CNetPacketDispatcher_DestroyAllHandlers, "src/game/net_transport.cpp", "5153568bf1");

// 0x00413460: __thiscall(table, pSrcSlots, nNewSlotCount, nNewPlayerCount),
// RET 0xc (P121; return value 1 - the Ctor call site at 0x00412999 ignores it).
// Diff-announces the incoming table through 0x004135c0 while the slots still
// hold the OLD contents, then reallocates the slot array on a count change
// (Mem_Free + CRT_malloc(nMaxPlayers<<5); NULL malloc result forces
// nMaxPlayers back to 0), copies src (or fills fresh slots: dpid 0, name[0] 0,
// flag pair +0x18/+0x1c = nRequestedMax, the Ctor arg3 fill pattern), resolves
// nLocalPlayerSlot from dpidLocalPlayer under a nested CS when still -1, and
// on a hit ANDs g_PeerSlotClearMask_5423b8[idx] into the three mask globals.
// NOT TESTABLE (heap + IAT critical sections + 0x004135c0 callee).
#undef CNetPlayerTable_ReallocateAndCopySlots
int32_t __attribute__((thiscall)) CNetPlayerTable_ReallocateAndCopySlots(
        CNetPlayerTable *self, const SNetPlayerTableEntry *pSrc,
        int32_t nNewSlotCount, uint32_t nNewPlayerCount)
{
    CRITICAL_SECTION *pCS = &self->cs;
    EnterCriticalSection(pCS);                                // 0x00413467..6f
    if (pSrc != NULL) {                                       // 0x00413481
        CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks(self, pSrc, nNewSlotCount, nNewPlayerCount);
    }
    if (self->nMaxPlayers != nNewSlotCount) {                 // 0x0041348f
        self->nMaxPlayers = nNewSlotCount;
        Mem_Free(self->pSlots);
        self->pSlots = (SNetPlayerTableEntry *)CRT_malloc((size_t)(self->nMaxPlayers << 5));
        if (self->pSlots == NULL) self->nMaxPlayers = 0;      // 0x004134b7
    }
    self->nPlayers = (int32_t)nNewPlayerCount;                // 0x004134bc
    if (pSrc != NULL) {                                       // 0x004134c1
        memcpy(self->pSlots, pSrc, (size_t)(self->nMaxPlayers << 5));
    } else {
        for (int32_t i = 0; i < self->nMaxPlayers; i++) {
            SNetPlayerTableEntry *pEnt = &self->pSlots[i];
            pEnt->dpid = 0;
            pEnt->name[0] = 0;
            uint32_t *pPair = (uint32_t *)pEnt->aSlotField;
            pPair[0] = (uint32_t)self->nSlotFieldDefault;         // +0x18
            pPair[1] = (uint32_t)self->nSlotFieldDefault;         // +0x1c
        }
    }
    if (self->nLocalPlayerSlot < 0 && self->dpidLocalPlayer != 0) {  // 0x0041351b..2d
        EnterCriticalSection(pCS);                            // 0x00413533 nested
        int32_t idx = -1;
        for (int32_t k = 0; k < self->nMaxPlayers; k++) {
            if (self->dpidLocalPlayer == self->pSlots[k].dpid) { idx = k; break; }
        }
        LeaveCriticalSection(pCS);                            // 0x00413556 / 0x004135b8
        self->nLocalPlayerSlot = idx;
        if (idx >= 0) {                                       // 0x00413562..8e
            uint32_t m = g_PeerSlotClearMask_5423b8[idx];
            g_5745b4 &= m;
            g_5745b8 &= m;
            g_5745bc &= m;
        }
    }
    LeaveCriticalSection(pCS);                                // 0x00413594 / 0x004135a8
    return 1;
}
RE_REPLACE_SIG(0x00413460, CNetPlayerTable_ReallocateAndCopySlots, "src/game/net_transport.cpp", "5153558be9");

// per-slot peer-mask helpers: clear = AND g_PeerSlotClearMask_5423b8[slot] (that
// slot's bits zeroed) into all three mask globals, set = OR the 0x005422bc
// triplet. Same globals/tables used inline by AddPlayer 0x00412f40 above.
static void Peer_ClearSlotBits(int32_t nSlot)
{
    uint32_t m = g_PeerSlotClearMask_5423b8[nSlot];            // 0x004135fd/0x6e8/0x76f/0x807/0x852
    g_5745b4 &= m;
    g_5745b8 &= m;
    g_5745bc &= m;
}
static void Peer_SetSlotBits(int32_t nSlot)             // 0x00413626/0x716/0x880
{
    g_5745b4 |= kPeerBits_5422bc[nSlot][0];
    g_5745b8 |= kPeerBits_5422bc[nSlot][1];
    g_5745bc |= kPeerBits_5422bc[nSlot][2];
}

// 0x004135c0: __thiscall(table, pNewSlots, nNewCount, nNewPlayerCount),
// RET 0xc (the 4th stack arg is the new player count; P121 names it unused -
// the body below never reads it, matching the asm). Diff-announces the
// table: with pNewSlots == NULL every occupied slot is announced as a join
// (flag 0); otherwise each index compares old/new (dpid + inlined strcmp on
// the name) and fires leave (flag 1/0) / join (flag 1/0) callbacks with
// ECX = slot index, updating the peer masks per slot (own local slot bits
// always CLEARED even on join). nLocalPlayerSlot == -1 never matches, so
// -1 slots always take the peer branch.
// FAST PATH (Argon audit OK) + st_net_transport.cpp gate (TESTABLE: with the
// callback pointers NULL the body only touches the table/slot buffers and
// the three compared mask globals).
#undef CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks
void __attribute__((thiscall)) CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks(
        CNetPlayerTable *self, const SNetPlayerTableEntry *pNewSlots,
        int32_t nNewCount, uint32_t nNewPlayerCount)
{
    (void)nNewPlayerCount;

    if (pNewSlots == NULL) {                            // 0x004135cd TEST EDI,EDI
        for (int32_t i = 0; i < self->nMaxPlayers; i++) {   // 0x004135d5 [ESI+0x10]
            SNetPlayerTableEntry *pOld = &self->pSlots[i];
            if (pOld->dpid == 0) continue;              // 0x004135f3
            if (i == self->nLocalPlayerSlot) {          // 0x004135f8
                Peer_ClearSlotBits(i);
            } else {
                Peer_SetSlotBits(i);
            }
            if (self->pfnJoin != NULL)                  // 0x00413656
                self->pfnJoin(i, pOld, pOld->name, 0, self->pCbCtx);
        }
        return;
    }

    int32_t nLimit = (nNewCount <= self->nMaxPlayers) ? self->nMaxPlayers : nNewCount; // 0x00413692
    for (int32_t i = 0; i < nLimit; i++) {              // 0x004136ab
        const SNetPlayerTableEntry *pNew = &pNewSlots[i];
        if (i < self->nMaxPlayers) {                    // 0x004136d5
            SNetPlayerTableEntry *pOld = &self->pSlots[i];
            if (i < nNewCount) {                        // 0x00413756
                if (pOld->dpid == pNew->dpid && strcmp(pOld->name, pNew->name) == 0)
                    continue;                           // 0x004137ba/c4
                if (pOld->dpid != 0) {                  // 0x004137fd
                    if (i != self->nLocalPlayerSlot)    // 0x00413802
                        Peer_ClearSlotBits(i);
                    if (self->pfnLeave != NULL)         // 0x00413833
                        self->pfnLeave(i, pOld, pOld->name, 1, self->pCbCtx);
                }
                if (pNew->dpid != 0) {                  // 0x00413848
                    if (i == self->nLocalPlayerSlot)    // 0x0041384d
                        Peer_ClearSlotBits(i);
                    else
                        Peer_SetSlotBits(i);
                    if (self->pfnJoin != NULL)          // 0x004138ae
                        self->pfnJoin(i, pNew, pNew->name, 1, self->pCbCtx);
                }
            } else {                                    // 0x00413762
                if (pOld->dpid != 0) {
                    if (i != self->nLocalPlayerSlot)    // 0x0041376a
                        Peer_ClearSlotBits(i);
                    if (self->pfnLeave != NULL)         // 0x0041379b
                        self->pfnLeave(i, pOld, pOld->name, 0, self->pCbCtx);
                }
            }
        } else {                                        // 0x004136da
            if (pNew->dpid != 0) {
                if (i == self->nLocalPlayerSlot)        // 0x004136e3
                    Peer_ClearSlotBits(i);
                else
                    Peer_SetSlotBits(i);
                if (self->pfnJoin != NULL)              // 0x00413740
                    self->pfnJoin(i, pNew, pNew->name, 0, self->pCbCtx);
            }
        }
    }
}
RE_REPLACE_SIG(0x004135c0, CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks, "src/game/net_transport.cpp", "83ec105355");

// Shared record decoder for the two ack/post-send hook dispatchers below
// (0x00413ea0/0x00413f40). Key/payload split mirrors the asm of 0x00413ea0
// (0x00413ea7..0x00413ee3): *pFlag2 selects the encoding - flag 0: the key
// is the 4-byte value at p4, payload = p4; flag != 0: the key is the low 7
// bits of p4[0] and the payload starts after that byte, unless bit 7 is set,
// where the payload starts 5 bytes in (the original's extension form). Then
// a binary search over the sorted handler table (0x00413ee3..0x00413f09)
// and, when the hit handler's +0x0c flag (bHasOtherHook) is non-zero, the
// post-send hook vtbl[4] is invoked with (arg1, pFlag2, arg3, key, payload).
// No NULL test on the handler object before +0x0c (the original none either).
static void AckHook_Dispatch(CNetPacketDispatcher *self, uint32_t dwArg1,
                             const int32_t *pFlag2, uint32_t *pArg3,
                             const uint8_t *p4)
{
    int32_t nFlag2 = *pFlag2;
    uint32_t bit7 = 0;
    if (nFlag2 != 0) bit7 = (uint32_t)(*p4) >> 7;
    const uint8_t *pPayload;
    if (bit7 == 0) {
        pPayload = p4;
        if (nFlag2 != 0) pPayload = p4 + 1;
    } else {
        pPayload = p4 + 5;
    }
    uint32_t key;
    if (nFlag2 == 0) memcpy(&key, p4, 4);
    else key = (uint32_t)(*p4) & 0x7fu;

    SNetHandlerEntry *pHit = NULL;
    int32_t lo = 0, hi = self->nSortedCount - 1;
    while (hi >= lo) {
        int32_t mid = (hi + lo) >> 1;
        uint32_t k = self->pSortedTable[mid].uWireOpcode;
        if (k == key) { pHit = &self->pSortedTable[mid]; break; }
        if (k < key) lo = mid + 1; else hi = mid - 1;
    }
    if (pHit != NULL) {
        CNetPacketHandler *pHandler = (CNetPacketHandler *)pHit->pHandlerObj;
        if (pHandler->bHasOtherHook != 0) {             // +0x0c (0x00413f0d..31)
            pHandler->vtable->PostSendHook(
                pHandler, (void *)(uintptr_t)dwArg1, (uint32_t *)pFlag2,
                pArg3, key, (void *)pPayload);
        }
    }
}

// 0x00413ea0: __thiscall(dispatcher, arg1, pFlag2, arg3, p4), RET 0x10.
// Single-record form. FAST PATH (Argon audit OK) + st gate.
void __attribute__((thiscall)) CNetPacketDispatcher_InvokeAckHookSingle(
        CNetPacketDispatcher *self, uint32_t dwArg1, const int32_t *pFlag2,
        uint32_t *pArg3, const uint8_t *p4)
{
    AckHook_Dispatch(self, dwArg1, pFlag2, pArg3, p4);
}
RE_REPLACE_SIG(0x00413ea0, CNetPacketDispatcher_InvokeAckHookSingle, "src/game/net_transport.cpp", "8b44240853");

// 0x00413f40: __thiscall(dispatcher, arg1, pFlag2, arg3, pBundle), RET 0x10.
// Bundle form: SIGNED word record count at pBundle+1, first record at
// pBundle+3; each record starts with its SIGNED word length (advance at
// 0x00414005..0c) and its payload for AckHook_Dispatch is record+2
// (0x00413f75). A negative count runs zero iterations. FAST PATH + st gate.
void __attribute__((thiscall)) CNetPacketDispatcher_InvokeAckHookBundle(
        CNetPacketDispatcher *self, uint32_t dwArg1, const int32_t *pFlag2,
        uint32_t *pArg3, const uint8_t *pBundle)
{
    const uint8_t *pCur = pBundle + 3;
    for (int32_t i = 0; i < (int32_t)*(const int16_t *)(pBundle + 1); i++) {
        AckHook_Dispatch(self, dwArg1, pFlag2, pArg3, pCur + 2);
        pCur += *(const int16_t *)pCur;                 // 0x00414005..0c
    }
}
RE_REPLACE_SIG(0x00413f40, CNetPacketDispatcher_InvokeAckHookBundle, "src/game/net_transport.cpp", "83ec0c538b");

// 0x00413900: __thiscall(table, nSlot), RET 4 (ADD ESP,0x10 + RET 0x4 at
// 0x00413a70/73, asm read THIS session). Gated in 136d (session 367) with a
// mock DP object (SetPlayerName vtbl +0x78) and dispatcher-NULL arms; the
// two sender arms (0x0040d270/0x0040d320) stay uncovered. Checked against
// Ghidra C THIS session: host iff [ESI+0x2c] == 0; host needs nPlayers(+0x0c)
// > 1 (0x00413914), then map[7] -> FindHandlerObjectByOpcode only when
// pOwner+0x8c non-NULL, send Net_SendFullPlayerTable_07 ECX=handler +
// (transport, pSlots, nMaxPlayers+0x10, nPlayers) under CS; client path:
// map[6], bNeedsRebuild(+0x0c) gate -> RebuildAndSort 0x00410660,
// BinarySearch 0x00410fb0 -> entry+0x08, Net_SendPlayerNameChange_06 ECX=
// handler + (transport, slot, pSlots[slot]+0x04) under CS (0x004139ae/0x00413
// 9bc). Then iff nSlot == nLocalPlayerSlot (0x00413a06): CS, stack DPNAME
// {0x10, 0, name, name} (0x00413a18..3c), CALL [dpVtbl+0x78] SetPlayerName
// (dp, pSlots[slot].dpid, &dn, 2) 0x00413a48; TEST EAX/JZ 0x00413a4b-4d ->
// on hr != 0 retry SAME dn block with flags 0 and a re-read dpid (0x00413a4f.
// .62), Leave 0x00413a66. The "goto LAB_00413a06" early paths of both
// branches skip the send-CS entirely (Ghidra C).
#undef CNetPlayerTable_BroadcastNameAndSyncDPlay
void __attribute__((thiscall)) CNetPlayerTable_BroadcastNameAndSyncDPlay(
        CNetPlayerTable *self, int32_t nSlot)
{
    CRITICAL_SECTION *pCS = &self->cs;
    CNetTransport *pTransport = self->pOwner;                    // +0x04
    if (self->nLocalPlayerSlot == 0) {                           // host
        if (self->nPlayers > 1) {                                // 0x00413914
            if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize();
            CNetPacketHandler *pHandler = NULL;
            if (pTransport->pPacketDispatcher != NULL) {         // 0x0041393f
                pHandler = CNetPacketDispatcher_FindHandlerObjectByOpcode(
                    pTransport->pPacketDispatcher, g_abyWireOpcodeTable_573d3c[7]);
            }
            if (pHandler != NULL) {                              // 0x0041395b
                EnterCriticalSection(pCS);
                Net_SendFullPlayerTable_07(pHandler, pTransport, self->pSlots,
                                           self->nMaxPlayers, self->nPlayers);
                LeaveCriticalSection(pCS);
            }
        }
    } else {                                                     // client
        if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize();
        CNetPacketHandler *pHandler = NULL;
        CNetPacketDispatcher *pDisp = pTransport->pPacketDispatcher;
        if (pDisp != NULL) {                                     // 0x0041399f
            if (pDisp->bNeedsRebuild != 0)                       // 0x004139ae
                CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp);
            SNetHandlerEntry *pEntry = CNetPacketDispatcher_BinarySearchHandlerByOpcode(
                pDisp, g_abyWireOpcodeTable_573d3c[6]);                   // 0x004139bc
            if (pEntry != NULL) pHandler = (CNetPacketHandler *)pEntry->pHandlerObj;
        }
        if (pHandler != NULL) {                                  // 0x004139d8
            EnterCriticalSection(pCS);
            Net_SendPlayerNameChange_06(pHandler, pTransport, (uint8_t)nSlot,
                                        self->pSlots[nSlot].name);
            LeaveCriticalSection(pCS);
        }
    }
    if (nSlot == self->nLocalPlayerSlot) {                       // 0x00413a06
        EnterCriticalSection(pCS);                               // 0x00413a0f
        SNetDPName dn;
        dn.dwSize = 0x10;                                        // 0x00413a18
        dn.dwFlags = 0;                                          // 0x00413a23
        dn.lpszShortNameA = self->pSlots[nSlot].name;            // 0x00413a38
        dn.lpszLongNameA = self->pSlots[nSlot].name;             // 0x00413a3c
        IDirectPlay3A_Re *pDP = (IDirectPlay3A_Re *)self->pDirectPlay;
        if (pDP->lpVtbl->SetPlayerName(pDP, self->pSlots[nSlot].dpid, &dn, 2) != 0) { // 0x00413a48
            pDP->lpVtbl->SetPlayerName(pDP, self->pSlots[nSlot].dpid, &dn, 0);        // 0x00413a62
        }
        LeaveCriticalSection(pCS);                               // 0x00413a66
    }
}
RE_REPLACE_SIG(0x00413900, CNetPlayerTable_BroadcastNameAndSyncDPlay, "src/game/net_transport.cpp", "83ec105355");

// 0x0053b644 float constant = 0.85 (Ghidra bytes 9a 99 59 3f read THIS session):
// the coalesce flush threshold is 85 % of capacity.

// 0x004141e0: __thiscall(transport), bare RET (ADD ESP,8 + RET 0x004143b5/8).
// Called from the transport Ctor (macro at the top of this file, site
// 0x0040ff59). NOT TESTABLE (CRT_malloc + timeGetTime + heap pointers land in
// the compared buffers). ASM-CHECKED IN FULL THIS session (0x004141e0..43b8):
// +0x220 = 0; +0x224 = [EDI+0xec] & 1 (dwCapsFlags bit0); [EDI+0x100]
// (=dpCapsUnreliable.dwLatency) != 0 -> +0x228 = x*3, +0x22c = x*4, else
// 200/250 (0x00414202..2e). Coalesce loop 5x (counter [ESP+0x10], ESI walks
// at ENTRY+4 so [ESI-4]=pBuffer and [ESI]=pBundleHdr - the header view is the
// SAME block, explains 0x00414279/80): fresh timeGetTime FIRST (0x0041424c),
// nSize = (nMaxPacketSize*80)/100 signed (IMUL magic 0x51eb851f + SAR 5),
// nCapacity=nSize, CRT_malloc, pBuffer (always), then iff non-NULL:
// pBundleHdr, opcode-table gate, buf[0] = map[2], word [buf+1] = 0 (bundle
// header count), nOffset 3, nRemaining size-3, nPendingFails 0, deadline
// t+0x21, nFlushThreshold = ftol((float)nSize * 0.85f) (FILD 0x004142b2,
// FMUL 0x004142c6, CALL 0x005283d0 = CRT _ftol). Then bCoalesceEnabled = 1
// (0x004142e6), 4x ack records (gate + map[4] byte + count word 0, stride
// 0x43 from ESI = +0x325, 0x004142f0..1e), nMaxAckBundles +0x430 =
// (nMaxPacketSize-3)>>2 clamp 0x10 (0x00414320..37), nSendQueueBackoffThreshold
// +0x1d0 = 0x66 else UNSIGNED dwMaxQueueSize(+0xf4)*80/100 (MUL, 0x00414341..67),
// dwSendBackoffUntilTick = 0 (0x0041439c) and nMaxBytesPerSec +0x1d4 =
// signed((r*80)/100) with r = 1250000 else UNSIGNED dwHundredBaud(+0xfc)*100>>3
// (two LEA x5 + SHL 0x2 + SHR 3, 0x0041436d..ab; bytes c1e002 SHL EAX,0x2 at
// 00414384 re-read THIS session - the shared x80 block's SHL 0x4 (c1e104) is at
// 00414392 AFTER the second LEA x5 at 0041438a). NOTE: the P121g PREP body had
// r as (cfg*100)>>3, and an earlier fix here used *25<<4>>3 = x400 (MUL magic
// chain misread as one block) - both WRONG for this slot; the earlier x400 scale
// reproduces the diff_emulate mismatch dword 0024a7c0 exactly (N=0x1000ea98,
// scratch/probe.py), the x100 chain reproduces the original's fec17bdc.
#undef CNetTransport_InitSendBuffersAndRateLimits
void __attribute__((thiscall)) CNetTransport_InitSendBuffersAndRateLimits(CNetTransport *self)
{
    self->bUseGuaranteedSend = 0;                           // 0x004141ef
    self->nCapsFlagsBit0 = self->dpCapsUnreliable.dwFlags & 1; // 0x004141e9..fc

    int32_t nLatency = self->dpCapsUnreliable.dwLatency;    // +0x100, 0x00414202
    if (nLatency == 0) {
        self->nLatencyScaled228 = 200;                      // 0x00414224
        self->nRetryIntervalMs = 250;                       // 0x0041422e
    } else {
        self->nLatencyScaled228 = nLatency * 3;             // 0x0041420c
        self->nRetryIntervalMs = nLatency * 4;              // 0x0041420f
    }

    for (int32_t k = 0; k < 5; k++) {                       // 0x00414244
        SCoalesceSendBuffer *e = &self->coalesceBuffers[k];
        uint32_t dwNow = imp_timeGetTime();                 // 0x00414238/4c (FIRST)
        int32_t nSize = (self->nMaxPacketSize * 80) / 100;  // 0x00414250..6d (signed)
        e->nCapacity = nSize;                               // 0x0041426e
        uint8_t *pBuf = (uint8_t *)CRT_malloc((size_t)nSize); // 0x00414271
        e->pBuffer = pBuf;                                  // 0x00414279 [ESI-4]
        if (pBuf != NULL) {                                 // 0x0041427e
            e->pBundleHdr = pBuf;                           // 0x00414280 [ESI]
            if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // 0x00414282
            pBuf[0] = g_abyWireOpcodeTable_573d3c[2];                // 0x0041429b/9e
            *(uint16_t *)(pBuf + 1) = 0;                    // 0x004142a4
            e->nOffset = 3;                                 // 0x004142b6
            e->nRemaining = nSize - 3;                      // 0x004142bd
            e->nPendingFails = 0;                           // 0x004142c0
            e->dwDeadlineTick = dwNow + 0x21;               // 0x004142c3
            // 0x004142b2 FILD [ESP+0x14] (nSize exact to 80-bit), 0x004142c6 FMUL
            // dword [0x0053b644], 0x004142cc CALL 0x005283d0 (_ftol): the product
            // stays at 80-bit extended precision, no FSTP float rounding -> long double.
            e->nFlushThreshold = x87_ftol((long double)nSize * (long double)kCoalesceFlushRatio_53b644); // 0x004142b2/c6/cc
        }
    }

    self->bCoalesceEnabled = 1;                             // 0x004142e6
    for (int32_t k = 0; k < 4; k++) {                       // 0x004142f6 (ESI from +0x325)
        if (g_bNetOpcodeTableInit_573d38 == 0) NetOpcodeTable_Initialize(); // per record, 0x004142fb
        self->ackRecords[k].bOpcode = g_abyWireOpcodeTable_573d3c[4]; // 0x00414312/15
        self->ackRecords[k].nAckCount = 0;                  // 0x00414318 (word)
    }

    uint32_t nBundles = (uint32_t)(self->nMaxPacketSize - 3) >> 2; // 0x00414320..29
    self->nMaxAckBundles = (int32_t)nBundles;               // 0x0041432c (+0x430)
    if (self->nMaxAckBundles > 0x10)
        self->nMaxAckBundles = 0x10;                        // 0x00414335/37

    int32_t nCfgQ = self->dpCapsUnreliable.dwMaxQueueSize;  // +0xf4, 0x00414341
    if (nCfgQ == 0) {
        self->nSendQueueBackoffThreshold = 0x66;            // 0x0041434b
    } else {
        self->nSendQueueBackoffThreshold =
            (int32_t)(((uint32_t)nCfgQ * 80u) / 100u);      // 0x00414357..67 (unsigned MUL)
    }

    int32_t nBaud = self->dpCapsUnreliable.dwHundredBaud;   // +0xfc, 0x0041436d
    uint32_t r;
    if (nBaud == 0) r = 0x1312d0u;                          // 1250000, 0x00414377
    else r = (((uint32_t)nBaud * 25u) << 2) >> 3;           // 0x0041437e..87 (x*100>>3; SHL 0x2 at 00414384)
    self->dwSendBackoffUntilTick = 0;                       // 0x0041439c
    self->nMaxBytesPerSec = (uint32_t)((int32_t)(r * 80u) / 100); // 0x0041438a..ab (signed)
}
RE_REPLACE_SIG(0x004141e0, CNetTransport_InitSendBuffersAndRateLimits, "src/game/net_transport.cpp", "83ec085355");

// ===========================================================================
// I69 chunk 4 (P121h/P121i, prepared by AI Studio): the queue purge pair
// 0x004143c0/0x00414480/0x00414570, the packet-heap block alloc 0x004148e0,
// the per-slot seq-id allocator 0x004149a0 and the two enqueue functions
// 0x00414a40/0x00414b20. FAST PATH (Argon whole-asm audit found nothing);
// RE_SELFTEST gates in src/selftest/st_net_transport.cpp for all except
// 0x00414a40 (timeGetTime lands in the compared node buffer).
// ===========================================================================

// pool alloc/grow variants of containers.h CFreeListPool (grow-variant list in
// containers.h:70-76; 0x00415780 carves 0x10-node blocks = the packet-heap
// descriptor pool, 0x0040e0f0/0x00415a60 are the unreliable/reliable node
// pools at transport +0x230/+0x254). thiscall ECX = pool.
#define Net_PoolAlloc16 RE_FUNC(void *(__attribute__((thiscall)) *)(CFreeListPool *), 0x00415780)
#define Net_PoolGrow18  RE_FUNC(void *(__attribute__((thiscall)) *)(CFreeListPool *, int32_t), 0x0040e0f0) // RET 4
#define Net_PoolGrow20  RE_FUNC(void *(__attribute__((thiscall)) *)(CFreeListPool *, int32_t), 0x00415a60) // RET 4

// per-slot AND-clear masks (Ghidra read_memory 0x005423b8 THIS session:
// 0xfffffffc, 0xfffffff3, 0xffffffcf, 0xffffff3f, 0xfffffcff, ... - slot i
// clears its own bit group in the three g_5745b4/b8/bc globals):
// applied by CNetTransport_AllocateNextReliableSeqId 0x004149a0 below (P121i
// PREP cite 0x004149e9, FAST PATH).

// doubly-linked queue unlink shared by the three purge bodies (0x004143ea /
// 0x004144d0 / 0x004145c3 shape per P121h; both node types share the
// pNext/pPrev pair at +0x00/+0x04).
static void Queue_Unlink(SNetQueueList *pQ, void *pNodeAny)
{
    SNetUnreliableQueueNode *pNode = (SNetUnreliableQueueNode *)pNodeAny;
    if (pNode->pPrev != NULL) {
        pNode->pPrev->pNext = pNode->pNext;
    } else {
        pQ->pHead = pNode->pNext;
        if (pNode->pNext != NULL) {
            pNode->pNext->pPrev = NULL;
        }
    }
    if (pNode->pNext != NULL) {
        pNode->pNext->pPrev = pNode->pPrev;
    } else {
        pQ->pTail = pNode->pPrev;
        if (pNode->pPrev != NULL) {
            pNode->pPrev->pNext = NULL;
        }
    }
}

// shared release: DEC the refcount word at pkt+2 (SNetPacketHeader.nRefCount)
// and hand the block to the heap free-list routine (0x0041441d / 0x00414503 /
// 0x004145fc per P121h; the callee 0x00410860 is rebuilt above in this file).
static void Transport_ReleasePacketRef(CNetTransport *self, void *pNodeAny)
{
    SNetPacketHeader *pHdr = ((SNetUnreliableQueueNode *)pNodeAny)->pPacketBlock; // +0x14
    if (pHdr == NULL) {
        return;
    }
    int16_t nNew = (int16_t)(pHdr->nRefCount - 1);
    pHdr->nRefCount = nNew;
    if (nNew <= 0) {
        CNetPacketHeap_FreeBlockByHeaderPtr(&self->packetHeap,
                                            (SNetPacketHeapNode **)((uint8_t *)pHdr - 4));
    }
}

// node back to the front of its pool (repo idiom, cf. 0x004107d0 above)
static void Pool_PushNode(CFreeListPool *pPool, void *pNode)
{
    *(void **)pNode = pPool->pFreeHead;
    pPool->pFreeHead = pNode;
}

// 0x004143c0: thiscall ECX=transport, bare RET, returns 1. Unlinks every node
// of the three unreliable queues (priorities 1..3), releases each packet
// reference and pushes the node back onto the +0x230 pool.
// FAST PATH (P121h) + self-tested (st_net_transport.cpp).
int32_t __attribute__((thiscall)) CNetTransport_ClearAllUnreliableQueues(CNetTransport *self)
{
    for (int32_t q = 0; q < 3; q++) {
        SNetQueueList *pQ = &self->unreliableQueues[q];
        SNetUnreliableQueueNode *pNode = pQ->pHead;
        while (pNode != NULL) {
            SNetUnreliableQueueNode *pNext = pNode->pNext;
            Queue_Unlink(pQ, pNode);
            Transport_ReleasePacketRef(self, pNode);
            Pool_PushNode(&self->freeListUnreliableNodes, pNode);
            pNode = pNext;
        }
    }
    return 1;
}
RE_REPLACE_SIG(0x004143c0, CNetTransport_ClearAllUnreliableQueues, "src/game/net_transport.cpp", "83ec085355");

// 0x00414480: thiscall ECX=transport, stack {pKey pair}, RET 4 (macro site at
// the 0x00412070 purge: no ADD ESP). Removes unreliable queue nodes whose
// (+0x08,+0x0c) equal the two dwords at pKey. The original quirk kept bit for
// bit: the candidate starts as pKey ITSELF (ESI loaded from [ESP+0x18], only
// cleared after a removal), so when the first queued node does not match, the
// argument gets unlinked and recycled; pKey is RE-READ every iteration (0x004144aa)
// because it can point into a node the walk just modified.
// FAST PATH (P121h) + self-tested.
#undef CNetTransport_RemoveUnreliablePacketsForTarget // VA/JMP macro at the 0x00412070 purge site (s.357)
void __attribute__((thiscall)) CNetTransport_RemoveUnreliablePacketsForTarget(CNetTransport *self,
                                                                              const uint32_t *pKey)
{
    SNetUnreliableQueueNode *pCand = (SNetUnreliableQueueNode *)pKey; // 0x0041448x candidate = arg
    for (int32_t q = 0; q < 3; q++) {
        SNetQueueList *pQ = &self->unreliableQueues[q];
        SNetUnreliableQueueNode *pNode = pQ->pHead;
        while (pNode != NULL) {
            if (pKey[0] == (uint32_t)pNode->bIsDirectDPID && pKey[1] == pNode->dwTarget) {
                pCand = pNode; // 0x004144aa: key re-read every iteration
            }
            SNetUnreliableQueueNode *pNext = pNode->pNext;
            if (pCand != NULL) {
                Queue_Unlink(pQ, pCand);
                Transport_ReleasePacketRef(self, pCand);
                Pool_PushNode(&self->freeListUnreliableNodes, pCand);
                pCand = NULL;
            }
            pNode = pNext;
        }
    }
}
RE_REPLACE_SIG(0x00414480, CNetTransport_RemoveUnreliablePacketsForTarget, "src/game/net_transport.cpp", "83ec085355");

// 0x00414570: thiscall ECX=transport, stack {pKey pair}, RET 4 (macro site at
// the 0x00412070 purge). Same walk over the reliable retry queue only; the
// candidate starts NULL here (NO arg-as-candidate quirk per P121h).
// FAST PATH (P121h) + self-tested.
#undef CNetTransport_RemoveReliablePacketsForTarget // VA/JMP macro at the 0x00412070 purge site (s.357)
void __attribute__((thiscall)) CNetTransport_RemoveReliablePacketsForTarget(CNetTransport *self,
                                                                            const uint32_t *pKey)
{
    SNetRetryQueueNode *pCand = NULL;
    SNetRetryQueueNode *pNode = (SNetRetryQueueNode *)self->reliableRetryQueue.pHead;
    while (pNode != NULL) {
        if (pKey[0] == (uint32_t)pNode->bIsDirectDPID && pKey[1] == (uint32_t)pNode->nTarget) {
            pCand = pNode;
        }
        SNetRetryQueueNode *pNext = pNode->pNext;
        if (pCand != NULL) {
            Queue_Unlink(&self->reliableRetryQueue, pCand);
            Transport_ReleasePacketRef(self, pCand);
            Pool_PushNode(&self->freeListReliableNodes, pCand);
            pCand = NULL;
        }
        pNode = pNext;
    }
}
RE_REPLACE_SIG(0x00414570, CNetTransport_RemoveReliablePacketsForTarget, "src/game/net_transport.cpp", "53558bd956");

// ==== chunk M121b (the last 3 fns of I69): 0x00414650, 0x00414bf0, 0x00414df0 ====
// The peer mask is 2 bits per player slot; these two tables split it out. Bytes read
// in Ghidra THIS session: 0x005423f8 = 16 dwords 0x00000003, 0x0000000c, 0x00000030,
// 0x000000c0, 0x00000300, ... (0x005423fc..0x00542434 continue the pattern) and
// 0x00542438 = the 16 byte shifts 0x00, 0x02, 0x04 ... 0x1e, so
// (priMask[i] & peerMask) >> priShift[i] = slot i's priority 0..3 (0 = not addressed).
// NAMING FLAG: net_opcodes.cpp:636 names the same VA 0x005423f8 g_NetPeerBitTable and
// reads it as a popcount table (0x0040999f..ad); one VA, two views.
// the 4th member of the slot-mask family (0x005745b4/b8/bc are defined at the
// 0x004114c0 block above); compared against *peerMask at 0x00414770..a4.

// forward: these are rebuilt further down in this same TU (0x004148e0/49a0/4a40/4b20
// landed s.365/366, 0x00414bf0/4df0 land in this chunk). The original sites are
// CALL rel32 to those VAs (0x004146b1, 0x00414696, 0x004147ca/7e6, 0x0041485a/72 and
// 0x00414d4e); by-name calls to a callee rebuilt in the same TU are this file's idiom
// (cf. CNetPacketHeap_FreeBlockByHeaderPtr called by name from the 0x00414a40 body).
uint8_t *__attribute__((thiscall)) CNetPacketHeap_AllocBlock(CNetPacketHeap *self, uint32_t size);
uint32_t __attribute__((thiscall)) CNetTransport_AllocateNextReliableSeqId(CNetTransport *self);
SNetUnreliableQueueNode *__attribute__((thiscall)) CNetTransport_EnqueueUnreliablePacketNode(
    CNetTransport *self, int32_t nPrio, const uint32_t *pPair, uint8_t *pPacket);
SNetRetryQueueNode *__attribute__((thiscall)) CNetTransport_EnqueueReliablePacketNode(
    CNetTransport *self, const uint32_t *pPair, uint32_t seq, uint8_t *pPacket);
void __attribute__((thiscall)) CNetTransport_ServiceSendQueuesAndTimeouts(CNetTransport *self);
void __attribute__((thiscall)) CNetTransport_FlushPendingAckBatchForPlayer(CNetTransport *self,
                                                                          int32_t nPlayerSlot);

// 0x00414650: __attribute__((thiscall))(CNetTransport *ECX, const uint32_t *pPeerMask,
// uint8_t bOpcode, const uint8_t *pData, uint32_t nSize, int32_t bReliable,
// uint32_t *pOutSeqId), RET 0x18 (0x0041474f/806/8b1/8d2). ASM READ IN FULL THIS
// SESSION (0x00414650..0x004148d2, 645 bytes) - the reply (M121b_reply.txt) matches;
// the digest's "SKIPPED" row (docs/rebuild_replies_digest.md:243) was a not-rebuilt
// judgement, not a watchlist item: the reply's STEP 1 table marks it REBUILT/high and
// every claim below is from the asm read here.
//   *peerMask == 0 -> straight to the MOV EAX,1 tail (0x0041465a..63 JZ 0x004148a5).
//   reliable (arg5 != 0, 0x00414669): the Ghidra artifact (&stack0x00000000 == 0x28) is
//   the dead LEA ECX,[ESP+0x10]; TEST ECX,ECX at 0x00414673..79 - only
//   `CMP [EBX+0x220],EBP / JZ` decides: bUseGuaranteedSend != 0 -> noSeq = 1 and header
//   5 (0x00414683/88); else header 9 (0x00414691) and CALL 0x004149a0 (site 0x00414696),
//   result into the seqId slot [ESP+0x10] (0x0041469b). That slot is NEVER written on
//   the unreliable path (0x004146fb) nor on the noSeq path, so `*pOutSeqId = seqId`
//   (0x00414752..5e, gated on the arg being non-NULL) hands the caller an UNINITIALISED
//   dword there - QUIRK: the original value is undefined, this build stores 0 (the
//   callers in net_sync/net_opcodes pass 0 for the arg in every site read so far).
//   alloc: ECX = EBX+0x30c (packetHeap) with the heap address also kept in a local slot
//   [ESP+0x14] (0x004146a3/ad, reused at 0x004147f3 and 0x00414891 - the original's way
//   of re-passing ECX), size = header+nSize (0x004146ad) or nSize+5 (0x00414709).
//   Header stores (payload = pkt + header, wire length word = total-4):
//     reliable+seq  : word[pkt+2] = 0 (0x004146c2), word[pkt] = header+nSize-4
//                     (0x004146be/ca), dword[pkt+5] = seqId (0x004146eb),
//                     byte[pkt+4] = opcode | 0x80 (0x004146e8/ee)
//     reliable noSeq: byte[pkt+4] = opcode plain (0x004146d9), no seqId written
//     unreliable    : word[pkt] = nSize+1 (0x0041471a/1d), word[pkt+2] = 0 (0x00414726),
//                     byte[pkt+4] = opcode (0x0041472a), payload at pkt+5
//   copy = rep movsd + rep movsb of nSize (0x00414730..3c); nSize 0 copies nothing.
//   alloc NULL -> 0x0041473e MOV EBP,EAX; CMP/JZ -> return 0 (0x00414746..4f).
//   broadcast gate [EBX+0x224] != 0 (0x00414760) and *peerMask equal to one of
//   0x005745b0/b4/b8/bc -> priority 0/1/2/3 (0x00414770..a6); no match -> JNZ
//   0x00414809 (per-player loop). The pair arg = {0, -1} (0x004147be/c6, 0x004147da/e2);
//   CALL 0x00414b20 (site 0x004147ca) or 0x00414a40 with the RAW 0..3 priority (site
//   0x004147e6) -> unreliableQueues[nPrio-1], so priority 0 lands on +0x234, inside the
//   freeListUnreliableNodes pool (the same raw index the landed 0x00414a40 uses; kept).
//   Node NULL -> CALL 0x00410a20 (ECX = heap slot, PUSH pkt) site 0x004147f8, return 0.
//   per-player loop: bound [EBX+0x14] = playerTable.nMaxPlayers, copied into the dead
//   opcode arg slot [ESP+0x40] at 0x0041480e (JLE skip); per slot the 2-bit priority
//   above, 0 -> continue; CALL 0x00404960 with ECX = EBX+4 (0x0041482f..32) and continue
//   when i == the local slot; pair {0, i} (0x00414849/56 reliable, 0x0041486a/6e
//   unreliable); result into a 4-dword stack array at [ESP+0x28] (0x00414877..7d) -
//   LATENT ORIGINAL BUG: with more than 4 slots the array spills into the return-address
//   slot (stable [ESP+0x38] = entry+0x00); this build keeps the array at 4 entries and
//   does not reproduce the spill (both are UB; the queue/return behaviour only differs
//   for a 5th+ addressed slot that also fails or succeeds).
//   Enqueue NULL -> cleanup at 0x004148b4..c7: for k = i-1..0 write ONLY dword[node+0x14]
//   = 0 (no unlink, no free: the packet blocks leak and the nodes stay linked), then
//   return 0; the packet that failed to queue is NOT freed here, unlike the broadcast
//   path. Loop end: word[pkt+2] == 0 -> CALL 0x00410860 with pkt-4 (0x0041488a..99);
//   then CALL 0x00414bf0 (site 0x004148a0) and return 1.
// NOT self-testable: it always reaches 0x00414a40 (fresh timeGetTime into the compared
// node deadline) or 0x00414bf0; read against the asm instead (see above).
#undef CNetTransport_SendPacketByPeerMask  // VA/JMP RE_FUNC macro at line 66 (s.357)
int __attribute__((thiscall)) CNetTransport_SendPacketByPeerMask(
    CNetTransport *self, const uint32_t *pPeerMask, uint8_t bOpcode, const uint8_t *pData,
    uint32_t nSize, int32_t bReliable, uint32_t *pOutSeqId)
{
    if (pPeerMask[0] == 0) {                          // 0x0041465a..63
        return 1;                                     // 0x004148a5
    }

    uint32_t seqId = 0;       // [ESP+0x10]: unwritten in the original on the unreliable
                              // and bUseGuaranteedSend paths (0x0041475a read) -> 0 here
    uint32_t nHeader = 0;     // EDI
    int32_t bNoSeqId = 0;     // EBP until 0x0041473e
    uint8_t *pPacket = NULL;  // EAX/EBP

    if (bReliable != 0) {                             // 0x00414669 CMP [ESP+0x4c]
        // 0x00414673..79: dead "LEA ECX,[ESP+0x10]; TEST ECX,ECX" (Ghidra's
        // &stack0x00000000 == 0x28); only the +0x220 test decides.
        if (self->bUseGuaranteedSend != 0) {          // 0x0041467b
            bNoSeqId = 1;                             // 0x00414683
            nHeader = 5;                              // 0x00414688
        } else {
            nHeader = 9;                              // 0x00414691
            seqId = CNetTransport_AllocateNextReliableSeqId(self); // 0x00414696
        }
        pPacket = CNetPacketHeap_AllocBlock(&self->packetHeap, nHeader + nSize); // 0x004146ad/6b1
        if (pPacket != NULL) {
            *(int16_t *)(pPacket + 2) = 0;            // 0x004146c2
            *(int16_t *)pPacket = (int16_t)(nHeader + nSize - 4); // 0x004146be/cа
            if (bNoSeqId != 0) {                      // 0x004146c8 JZ 0x004146e0
                pPacket[4] = bOpcode;                 // 0x004146d9
            } else {
                *(uint32_t *)(pPacket + 5) = seqId;   // 0x004146eb
                pPacket[4] = (uint8_t)(bOpcode | 0x80); // 0x004146e8/ee
            }
            memcpy(pPacket + nHeader, pData, nSize);  // 0x00414730..3c
        }
    } else {
        pPacket = CNetPacketHeap_AllocBlock(&self->packetHeap, nSize + 5); // 0x00414709/0d
        if (pPacket != NULL) {
            *(int16_t *)pPacket = (int16_t)(nSize + 1); // 0x0041471a/1d
            *(int16_t *)(pPacket + 2) = 0;             // 0x00414726
            pPacket[4] = bOpcode;                     // 0x0041472a
            memcpy(pPacket + 5, pData, nSize);         // 0x00414730..3c
        }
    }

    if (pPacket == NULL) {                            // 0x00414742 CMP EBP,EDI
        return 0;                                     // 0x00414746..4f
    }

    if (pOutSeqId != NULL) {                          // 0x00414752..58
        *pOutSeqId = seqId;                           // 0x0041475e
    }

    if (self->nCapsFlagsBit0 != 0) {                  // 0x00414760 [EBX+0x224]
        uint32_t m = pPeerMask[0];                    // 0x00414776
        uint32_t nPrio = 0;
        int32_t bMatched = 1;
        if (m == g_dwSlotMask_5745b0) {          nPrio = 0; } // 0x00414778..7e
        else if (m == g_5745b4) {     nPrio = 1; } // 0x00414780..8d
        else if (m == g_5745b8) {     nPrio = 2; } // 0x0041478f..9c
        else if (m == g_5745bc) {     nPrio = 3; } // 0x0041479e..a6
        else { bMatched = 0; }                        // 0x004147a4 JNZ 0x00414809
        if (bMatched) {
            uint32_t pair[2];
            pair[0] = 0;                              // 0x004147c6 / 0x004147e2
            pair[1] = (uint32_t)-1;                   // 0x004147be / 0x004147da
            SNetUnreliableQueueNode *pNode;
            if (bReliable == 0) {
                pNode = CNetTransport_EnqueueUnreliablePacketNode(self, (int32_t)nPrio,
                                                                  pair, pPacket); // 0x004147e6
            } else {
                pNode = (SNetUnreliableQueueNode *)
                    CNetTransport_EnqueueReliablePacketNode(self, pair, seqId, pPacket); // 0x004147ca
            }
            if (pNode == NULL) {                      // 0x004147ed
                CNetPacketHeap_FreeBlockByPayloadPtr(&self->packetHeap, pPacket); // 0x004147f8
                return 0;                             // 0x004147fd..06
            }
            CNetTransport_ServiceSendQueuesAndTimeouts(self); // 0x004148a0 (shared tail)
            return 1;                                 // 0x004148a5
        }
    }

    // per-player fan-out; also the target of the "mask is not a broadcast mask" JNZ
    // 0x00414877..7d stores into the array at [ESP+0x28] (4 dwords only: see the
    // LATENT ORIGINAL BUG note above). Entries of skipped slots are never written, and
    // the failure cleanup dereferences them anyway - the original does the same.
    SNetUnreliableQueueNode *pQueued[4];
    int32_t nMax = self->playerTable.nMaxPlayers;     // 0x00414809 [EBX+0x14]
    for (int32_t i = 0; i < nMax; i++) {              // 0x00414812 JLE, 0x00414885..88
        uint32_t nPrio = (kNetPeerPriMask_5423f8[i] & pPeerMask[0])
                         >> (kNetPeerPriShift_542438[i] & 0x1f); // 0x00414818..29 (SHR CL)
        if (nPrio == 0) {                             // 0x0041482b/2d
            continue;
        }
        if (i == CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable)) { // 0x00414832..39
            continue;                                 // 0x00414881
        }
        uint32_t pair[2];
        pair[0] = 0;                                  // 0x00414849 / 0x0041486e
        pair[1] = (uint32_t)i;                        // 0x00414856 / 0x0041486a
        SNetUnreliableQueueNode *pNode;
        if (bReliable == 0) {                         // 0x00414841 CMP [ESP+0x4c]
            pNode = CNetTransport_EnqueueUnreliablePacketNode(self, (int32_t)nPrio,
                                                              pair, pPacket); // 0x00414872
        } else {
            pNode = (SNetUnreliableQueueNode *)
                CNetTransport_EnqueueReliablePacketNode(self, pair, seqId, pPacket); // 0x0041485a
        }
        pQueued[i] = pNode;                           // 0x0041487d
        if (pNode == NULL) {                          // 0x0041487f JZ 0x004148b4
            for (int32_t k = i - 1; k >= 0; k--) {    // 0x004148ba..c7 (walks down to 0)
                pQueued[k]->pPacketBlock = NULL;      // QUIRK: dword[+0x14] = 0 only,
            }                                         // no unlink, no free
            return 0;                                 // 0x004148c9..d2
        }
    }

    if (*(const int16_t *)(pPacket + 2) == 0) {       // 0x0041488a
        CNetPacketHeap_FreeBlockByHeaderPtr(&self->packetHeap,
                                            (SNetPacketHeapNode **)(pPacket - 4)); // 0x00414899
    }
    CNetTransport_ServiceSendQueuesAndTimeouts(self); // 0x004148a0
    return 1;                                         // 0x004148a5
}
RE_REPLACE_SIG(0x00414650, CNetTransport_SendPacketByPeerMask, "src/game/net_transport.cpp", "8b44240483");

// 0x004148e0: thiscall ECX=CNetPacketHeap, stack {size}, RET 4. First-fit
// alloc from the address-sorted free list: the found block is cut to need =
// size+4 (remainder stays on the free list, shrunk and advanced) or fully
// consumed (unlink + 0x00419cb0 dtor with flag 0 - no free, Ghidra body read
// THIS session - + push back onto the heap-node pool). The new block's node-
// pointer slot (block start = payload-4) gets the descriptor; the descriptor
// goes onto the used list head. Returns payload (d->pData+4) or NULL.
// FAST PATH (P121h) + self-tested.
uint8_t *__attribute__((thiscall)) CNetPacketHeap_AllocBlock(CNetPacketHeap *self, uint32_t size)
{
    uint32_t need = size + 4;
    SNetPacketHeapNode *b = self->pFreeBlocksHead;
    while (b != NULL && b->nSize < need) {
        b = b->pNext;
    }
    if (b == NULL) {
        return NULL;
    }
    SNetPacketHeapNode *d = (SNetPacketHeapNode *)Net_PoolAlloc16(&self->freeListNodes);
    if (d == NULL) {
        return NULL;
    }
    d->pData = b->pData;
    d->nSize = need;
    *(SNetPacketHeapNode **)d->pData = d;         // node-pointer slot below the header
    if (b->nSize > need) {
        b->nSize -= need;
        b->pData += need;
    } else {
        if (b->pPrev != NULL) {
            b->pPrev->pNext = b->pNext;
        } else {
            self->pFreeBlocksHead = b->pNext;
        }
        if (b->pNext != NULL) {
            b->pNext->pPrev = b->pPrev;
        }
        Net_MsgEntryScalarDtor(b, 0);   // 0x00419cb0: flag 0 -> no free
        Pool_PushNode(&self->freeListNodes, b);
    }
    d->pPrev = NULL;
    d->pNext = self->pUsedBlocksHead;
    if (self->pUsedBlocksHead != NULL) {
        self->pUsedBlocksHead->pPrev = d;
    }
    self->pUsedBlocksHead = d;
    return d->pData + 4;
}
RE_REPLACE_SIG(0x004148e0, CNetPacketHeap_AllocBlock, "src/game/net_transport.cpp", "8b44240453");

// 0x004149a0: thiscall ECX=transport, bare RET. Resolves the local player slot
// under the player-table CS when nLocalPlayerSlot < 0 and the local DPID is
// set (0x004149b3..d8), clears the slot's bit group from the three
// g_5745b4/b8/bc globals via g_PeerSlotClearMask_5423b8 (0x004149e9),
// then returns AND increments the per-slot counter at the +0x4c array
// (transport quantTable slot == mpsetup.h pNetIdCounters, NAMING FLAG s.348).
// FAST PATH (P121i) + self-tested.
uint32_t __attribute__((thiscall)) CNetTransport_AllocateNextReliableSeqId(CNetTransport *self)
{
    CNetPlayerTable *pT = &self->playerTable;
    if (pT->nLocalPlayerSlot < 0 && pT->dpidLocalPlayer != 0) {
        EnterCriticalSection(&pT->cs);            // 0x004149b3 IAT [0x0060058c]
        int32_t idx = -1;
        for (int32_t i = 0; i < pT->nMaxPlayers; i++) {   // scan bound = +0x14 (P121i m_peerCount)
            if (pT->dpidLocalPlayer == pT->pSlots[i].dpid) {
                idx = i;
                break;
            }
        }
        LeaveCriticalSection(&pT->cs);            // 0x004149d8 [0x00600618]
        pT->nLocalPlayerSlot = idx;
        if (idx >= 0) {
            uint32_t mask = g_PeerSlotClearMask_5423b8[idx];
            g_5745b4 &= mask;
            g_5745b8 &= mask;
            g_5745bc &= mask;
        }
    }
    uint32_t *pNetIdCounters = *(uint32_t **)&self->quantTable[0]; // +0x4c (mpsetup.h:109)
    uint32_t old = pNetIdCounters[pT->nLocalPlayerSlot];           // 0x00414a1a
    pNetIdCounters[pT->nLocalPlayerSlot] = old + 1;
    return old;
}
RE_REPLACE_SIG(0x004149a0, CNetTransport_AllocateNextReliableSeqId, "src/game/net_transport.cpp", "5356578bf9");

// 0x00414a40: thiscall ECX=transport, stack {prio, pPair, pPacket}, RET 0xc.
// Pops a node from the +0x230 pool (growing it through 0x0040e0f0 once when
// nBlockCount != 0); on failure releases the packet reference and returns
// NULL. Fills key pair (+0x08/+0x0c), deadline = timeGetTime()+nLatencyScaled228
// (+0x228, 0x00414aba), INCs the packet refcount at +0x02, appends to
// unreliableQueues[prio-1]. FAST PATH (P121i); NOT self-testable (fresh
// timeGetTime lands in the compared node deadline), ASM-CHECKED (see RE_NOTES
// session 366).
SNetUnreliableQueueNode *__attribute__((thiscall)) CNetTransport_EnqueueUnreliablePacketNode(
    CNetTransport *self, int32_t nPrio, const uint32_t *pPair, uint8_t *pPacket)
{
    SNetUnreliableQueueNode *n = NULL;
    if (self->freeListUnreliableNodes.pFreeHead != NULL) {
        n = (SNetUnreliableQueueNode *)self->freeListUnreliableNodes.pFreeHead;
        self->freeListUnreliableNodes.pFreeHead = n->pNext;
    } else if (self->freeListUnreliableNodes.nBlockCount != 0 &&
               Net_PoolGrow18(&self->freeListUnreliableNodes,
                              self->freeListUnreliableNodes.nBlockCount) != NULL) {
        n = (SNetUnreliableQueueNode *)self->freeListUnreliableNodes.pFreeHead;
        self->freeListUnreliableNodes.pFreeHead = n->pNext;
    }

    if (n == NULL) {
        if (pPacket != NULL) {                    // 0x00414a7b
            CNetPacketHeap_FreeBlockByHeaderPtr(&self->packetHeap,
                                                (SNetPacketHeapNode **)(pPacket - 4));
        }
        return NULL;
    }

    n->bIsDirectDPID = (int32_t)pPair[0];         // 0x00414a9f
    n->dwTarget      = pPair[1];
    n->dwExpireTick  = imp_timeGetTime() + (uint32_t)self->nLatencyScaled228; // 0x00414aba
    n->pPacketBlock  = (SNetPacketHeader *)pPacket;
    *(int16_t *)(pPacket + 2) = (int16_t)(*(const int16_t *)(pPacket + 2) + 1); // 0x00414ad0
    n->pNext = NULL;

    SNetQueueList *pQ = &self->unreliableQueues[nPrio - 1];   // 0x00414ad4
    n->pPrev = pQ->pTail;
    if (pQ->pTail != NULL) {
        pQ->pTail->pNext = n;
    }
    pQ->pTail = n;
    if (pQ->pHead == NULL) {
        pQ->pHead = n;
    }
    return n;
}
RE_REPLACE_SIG(0x00414a40, CNetTransport_EnqueueUnreliablePacketNode, "src/game/net_transport.cpp", "535556578b");

// 0x00414b20: thiscall ECX=transport, stack {pPair, seq, pPacket}, RET 0xc.
// Same shape on the reliable side: pop from the +0x254 pool (grow once through
// 0x00415a60), release-and-NULL on failure; else key pair, deadline 0,
// nRetryCount 0, unk_18 = seq, INC packet refcount, append to
// reliableRetryQueue. FAST PATH (P121i) + self-tested.
SNetRetryQueueNode *__attribute__((thiscall)) CNetTransport_EnqueueReliablePacketNode(
    CNetTransport *self, const uint32_t *pPair, uint32_t seq, uint8_t *pPacket)
{
    SNetRetryQueueNode *n = NULL;
    if (self->freeListReliableNodes.pFreeHead != NULL) {
        n = (SNetRetryQueueNode *)self->freeListReliableNodes.pFreeHead;
        self->freeListReliableNodes.pFreeHead = n->pNext;
    } else if (self->freeListReliableNodes.nBlockCount != 0 &&
               Net_PoolGrow20(&self->freeListReliableNodes,
                              self->freeListReliableNodes.nBlockCount) != NULL) {
        n = (SNetRetryQueueNode *)self->freeListReliableNodes.pFreeHead;
        self->freeListReliableNodes.pFreeHead = n->pNext;
    }

    if (n == NULL) {
        if (pPacket != NULL) {                    // 0x00414b56
            CNetPacketHeap_FreeBlockByHeaderPtr(&self->packetHeap,
                                                (SNetPacketHeapNode **)(pPacket - 4));
        }
        return NULL;
    }

    n->bIsDirectDPID   = (int32_t)pPair[0];       // 0x00414b79
    n->nTarget         = (int32_t)pPair[1];
    n->dwNextRetryTick = 0;                       // 0x00414b9c
    n->pPacketBlock    = (SNetPacketHeader *)pPacket;
    n->unk_18          = seq;
    n->nRetryCount     = 0;
    *(int16_t *)(pPacket + 2) = (int16_t)(*(const int16_t *)(pPacket + 2) + 1); // 0x00414bb0
    n->pNext = NULL;

    SNetUnreliableQueueNode *pOldTail = self->reliableRetryQueue.pTail; // layout-shared first 0x14
    n->pPrev = (SNetRetryQueueNode *)pOldTail;    // 0x00414bba
    if (pOldTail != NULL) {
        pOldTail->pNext = (SNetUnreliableQueueNode *)n;
    }
    self->reliableRetryQueue.pTail = (SNetUnreliableQueueNode *)n;
    if (self->reliableRetryQueue.pHead == NULL) {
        self->reliableRetryQueue.pHead = (SNetUnreliableQueueNode *)n;
    }
    return n;
}
RE_REPLACE_SIG(0x00414b20, CNetTransport_EnqueueReliablePacketNode, "src/game/net_transport.cpp", "538bd95657");

// the three containers.h CHashTable helpers 0x00414bf0 CALLS (0x00410290 has the same
// sweep INLINED, so these VAs were never reached from there). RET widths from the bytes
// read in Ghidra THIS session: 0x004156b0 ends `RET 4` at 0x00415710 (c2 04 00),
// 0x00415720 ends with a bare RET at 0x0041573C (c3), 0x00415740 ends `RET 4` at
// 0x00415777; the call sites push nothing / one dword and do no ADD ESP.
#define CHashTable_RemoveNodeByKey RE_FUNC(int32_t (__attribute__((thiscall)) *)(CHashTable *, uint32_t key), 0x004156b0)
#define CHashTable_Iterator_Create RE_FUNC(SHashTableIterator *(__attribute__((thiscall)) *)(CHashTable *), 0x00415720)
#define CHashTable_Iterator_Next   RE_FUNC(SHashNode *(__attribute__((thiscall)) *)(CHashTable *, SHashTableIterator *), 0x00415740)

// 0x00414bf0: __attribute__((thiscall))(CNetTransport *ECX), bare RET (0x00414de5).
// ASM READ IN FULL THIS SESSION (0x00414bf0..0x00414de5, 502 bytes); the reply matches
// instruction for instruction. EBX = the timeGetTime fnptr [0x006007b0] read ONCE at
// entry (0x00414bf4) and `CALL EBX` at 0x00414bff/c23/c47/c6b/d0a/d2e, re-read from the
// IAT at 0x00414cf3 after the iterator free; this build calls imp_timeGetTime() at each
// of those points (same slot read every call: never looser than the original).
//   expire purge, in the order queue3, queue2, queue1 = unreliableQueues[2]/[1]/[0]
//   (+0x24c/+0x244/+0x23c, 0x00414c01/c25/c49): `while (head && (u32)[head+0x10] <= now)`
//   (JA break 0x00414c12/36/5a) -> CALL 0x004107d0(this, &slot, head) and then RE-READ
//   the slot (0x00414c1d/41/65): the walk follows the queue head, never node->pNext.
//   duplicate-seq-id purge (0x00414c6b..0x00414d04): `now >= +0x450` (JC skips the whole
//   block INCLUDING the +0x450 update, 0x00414c7b); ECX = this+0x440 -> CALL
//   0x00415720 (iterator; NULL still reaches the +0x450 store, JZ 0x00414cfc at
//   0x00414c94); sweep with CALL 0x00415740 (ECX = this+0x440, PUSH iter); per node
//   `now >= (u32)[node+4]` records pToRemove (0x00414caa..b1, ONE slot); then, when
//   pToRemove != 0, CALL 0x004156b0 (key = [pToRemove]) and on a non-zero result
//   CALL 0x0041ab00 (ECX = this+0x434, PUSH pToRemove) and clear pToRemove (0x00414cdf).
//   QUIRK kept (same shape as the landed 0x00410290): when the remove returns 0 the
//   stale pToRemove is NOT cleared and is retried on every remaining iteration.
//   Iterator freed by Mem_Free (0x00523220 cdecl at 0x00414cea, ADD ESP,4 at 0x00414cf9);
//   +0x450 = [this+0x44c] + the now saved at 0x00414c77 (reload at 0x00414cef).
//   Then CNetBandwidthStats_UpdateRollingAverage(this+0x148, now, 0x14) (0x00414d0f/15).
//   Gate: nBytesPerSec(+0x19c) > nMaxBytesPerSec(+0x1d4) -> JA skip (UNSIGNED,
//   0x00414d28); fresh now < dwSendBackoffUntilTick(+0x1d8) -> JC skip (0x00414d36);
//   store +0x1d8 = 0 (0x00414d3e); for i < playerTable.nMaxPlayers(+0x14) call
//   0x00414df0(this,i) RET 4 (0x00414d4e); CALL 0x00411120 (0x00414d5a); then queue3 is
//   flushed INLINE (0x00414d5f..c1): pkt = [node+0x14]; NULL -> sent = 1 (0x00414d70);
//   else [node+8] != 0 -> CNetTransport_DirectPlaySendRaw(this,[node+0xc], pkt+4,
//   (int16)[pkt] MOVSX, 4) (0x00414d7e..8e) else CNetTransport_CoalesceOrSendUnreliable
//   (same args, no flags) (0x00414d95..a3); node->pNext is read at 0x00414daa BEFORE the
//   send, and sent != 0 -> CALL 0x004107d0(this, &unreliableQueues[2], node); finally
//   FlushUnreliableSendQueue(2), (1) and FlushCoalescedSendBuffers(0) (0x00414dc7/dd0/dd9).
// NOT self-testable: every path that reaches a queue walks timeGetTime through
// 0x004107d0/0x00414a40 and the flushes touch DirectPlay; read against the asm instead.
void __attribute__((thiscall)) CNetTransport_ServiceSendQueuesAndTimeouts(CNetTransport *self)
{
    uint32_t now = imp_timeGetTime();                        // 0x00414bff
    SNetQueueList *pQ = &self->unreliableQueues[2];          // +0x24c (0x00414c01)
    SNetUnreliableQueueNode *pNode = pQ->pHead;             // 0x00414c09
    while (pNode != NULL && pNode->dwExpireTick <= now) {    // 0x00414c0f JA 0x00414c23
        CNetTransport_RemoveAndFreeUnreliableNode(self, pQ, pNode); // 0x00414c18
        pNode = pQ->pHead;                                   // 0x00414c1d slot re-read
    }

    now = imp_timeGetTime();                                 // 0x00414c23
    pQ = &self->unreliableQueues[1];                         // +0x244 (0x00414c25)
    pNode = pQ->pHead;                                       // 0x00414c2d
    while (pNode != NULL && pNode->dwExpireTick <= now) {    // 0x00414c33 JA 0x00414c47
        CNetTransport_RemoveAndFreeUnreliableNode(self, pQ, pNode); // 0x00414c3c
        pNode = pQ->pHead;                                   // 0x00414c41
    }

    now = imp_timeGetTime();                                 // 0x00414c47
    pQ = &self->unreliableQueues[0];                         // +0x23c (0x00414c49)
    pNode = pQ->pHead;                                       // 0x00414c51
    while (pNode != NULL && pNode->dwExpireTick <= now) {    // 0x00414c57 JA 0x00414c6b
        CNetTransport_RemoveAndFreeUnreliableNode(self, pQ, pNode); // 0x00414c60
        pNode = pQ->pHead;                                   // 0x00414c65
    }

    now = imp_timeGetTime();                                 // 0x00414c6b
    CNetSeqIdHashTable *pH = &self->seqIdHashTable;          // +0x434
    if (now >= pH->dwNextPurgeTick) {                        // 0x00414c75 CMP/JC skip all
        SHashTableIterator *pIter = CHashTable_Iterator_Create(&pH->hash); // 0x00414c89
        if (pIter != NULL) {                                 // 0x00414c94 -> 0x00414cfc
            SHashNode *pCur = CHashTable_Iterator_Next(&pH->hash, pIter); // 0x00414c99
            SHashNode *pToRemove = NULL;                     // 0x00414ca0
            while (pCur != NULL) {                           // 0x00414ca4, 0x00414ce3
                if (now >= (uint32_t)(uintptr_t)pCur->value) { // 0x00414caa JC 0x00414cb3
                    pToRemove = pCur;                        // 0x00414cb1
                }
                pCur = CHashTable_Iterator_Next(&pH->hash, pIter); // 0x00414cba
                if (pToRemove != NULL) {                     // 0x00414cbf JZ 0x00414ce1
                    if (CHashTable_RemoveNodeByKey(&pH->hash, pToRemove->key) != 0) { // 0x00414cca
                        CFreeListPool_ReturnNode(&pH->freeListNodes, pToRemove); // 0x00414cda
                        pToRemove = NULL;                    // 0x00414cdf
                    }                                        // else stale: retried (quirk)
                }
            }
            Mem_Free(pIter);                                 // 0x00414cea [0x00523220]
        }
        pH->dwNextPurgeTick = pH->dwPurgeInterval + now;      // 0x00414cfc..0x00414d04
    }

    CNetBandwidthStats_UpdateRollingAverage(&self->bandwidthStats, imp_timeGetTime(), 0x14); // 0x00414d0a..15

    if (self->bandwidthStats.nBytesPerSec <= self->nMaxBytesPerSec &&  // 0x00414d28 JA skip
        imp_timeGetTime() >= self->dwSendBackoffUntilTick) {            // 0x00414d36 JC skip
        self->dwSendBackoffUntilTick = 0;                    // 0x00414d3e
        int32_t nMax = self->playerTable.nMaxPlayers;        // 0x00414d44 [EDI+0x14]
        for (int32_t i = 0; i < nMax; i++) {                 // 0x00414d49/56
            CNetTransport_FlushPendingAckBatchForPlayer(self, i); // 0x00414d4e
        }

        CNetTransport_FlushReliableRetryQueue(self);         // 0x00414d5a

        SNetUnreliableQueueNode *pCur = self->unreliableQueues[2].pHead; // 0x00414d5f
        while (pCur != NULL) {
            SNetPacketHeader *pPkt = pCur->pPacketBlock;     // 0x00414d69
            int32_t bSent;
            if (pPkt == NULL) {                              // 0x00414d6c
                bSent = 1;                                   // 0x00414d70
            } else if (pCur->bIsDirectDPID != 0) {           // 0x00414d77
                bSent = CNetTransport_DirectPlaySendRaw(self, pCur->dwTarget,
                                                        (uint8_t *)pPkt + 4,
                                                        (int32_t)pPkt->nSize, 4); // 0x00414d8e
            } else {
                bSent = CNetTransport_CoalesceOrSendUnreliable(self, (int32_t)pCur->dwTarget,
                                                               (uint8_t *)pPkt + 4,
                                                               (int32_t)pPkt->nSize); // 0x00414da3
            }
            SNetUnreliableQueueNode *pNext = pCur->pNext;    // 0x00414daa (BEFORE the send)
            if (bSent != 0) {                                // 0x00414dae
                CNetTransport_RemoveAndFreeUnreliableNode(self, &self->unreliableQueues[2],
                                                          pCur); // 0x00414dba
            }
            pCur = pNext;                                    // 0x00414dbf
        }

        CNetTransport_FlushUnreliableSendQueue(self, 2);     // 0x00414dc7
        CNetTransport_FlushUnreliableSendQueue(self, 1);     // 0x00414dd0
        CNetTransport_FlushCoalescedSendBuffers(self, 0);    // 0x00414dd9
    }
}
RE_REPLACE_SIG(0x00414bf0, CNetTransport_ServiceSendQueuesAndTimeouts, "src/game/net_transport.cpp", "83ec08538b");

// 0x00414df0: __attribute__((thiscall))(CNetTransport *ECX, int32_t nPlayerSlot),
// RET 4 (0x00414f09 and 0x00414fff; the two callers 0x00414d4e/0x004154ca push one dword
// and do no ADD ESP). ASM READ IN FULL THIS SESSION (0x00414df0..0x00414fff, 530 bytes);
// the reply matches.
//   0x00414dfd..09: the record base is this + (slot+12)*0x43 = &ackRecords[slot] for
//   EVERY slot value including -1 (0x324-0x43 = 0x2e1, inside coalesceBuffers[4]) - the
//   digest note (docs/rebuild_replies_digest.md:1611) is right that no new header is
//   built: the record bytes themselves are the multi-ack payload.
//   count = SIGNED word [base+1] (0x00414e0d); 0 -> RET (0x00414e17 JZ 0x00414ff8).
//   count == 1 (0x00414e1d): lazy wire table ([0x00573d38] == 0 -> CALL 0x00407520 at
//   0x00414e30); the 5-byte packet at [ESP+0x14] = byte [0x00573d3c+3] then the seqId
//   dword [base+3] (0x00414e3f/42, stored UNALIGNED at [ESP+0x15] 0x00414e52).
//   bCoalesceEnabled(+0x268) != 0 (0x00414e4c): buffer = coalesceBuffers[0] for slot -1
//   (0x00414e5f) else coalesceBuffers[1+slot] (+0x28c + slot*0x20, 0x00414e67); sent = 0
//   when nRemaining(+0x10) < 7 (0x00414e79 JGE); else INC word [pBundleHdr+1]
//   (0x00414e84), word [pBuffer+nOffset] = 7 (0x00414e8d), the 5 packet bytes at
//   pBuffer+nOffset+2 as one dword + one byte (0x00414e9e/a4), nOffset += 7 (0x00414eb2),
//   nRemaining -= 7 (0x00414eb5), sent = 1.
//   coalesce OFF: CALL 0x00411f80(&playerTable, slot, &dpid) RET 8 (0x00414ec8); result
//   0 (no DPID) -> sent = 1 (0x00414ed1); else DirectPlaySendRaw(this, dpid, pkt, 5, 4)
//   (0x00414ee8). sent != 0 clears the count word (0x00414ef9) and returns through the
//   full epilogue (0x00414f02..09) - a sent == 0 keeps the batch for the next service.
//   count != 1 (0x00414f0c): MOVSX the count (SIGNED, negative -> payloadLen < 3),
//   payloadLen = count*4+3 (0x00414f11 EBP), src = the record base (0x00414f18..2f ESI).
//   coalesce ON: total = payloadLen+2 (0x00414f4f); sent = 0 when total > nRemaining
//   (CMP/JLE 0x00414f54); else same shape with the 2-byte length word and
//   rep movsd/movsb of payloadLen (0x00414f7d/84). EBX (= this) is clobbered at
//   0x00414f78 and never reloaded - nothing after that point uses it.
//   coalesce OFF: slot == -1 -> dpid 0 with has-target true (0x00414fa2/a4); else INLINED
//   DPID read (NOT a call to 0x00411f80): CS at this+0x34 through the IAT
//   [0x0060058c]/[0x00600618] (0x00414faf/bf) and dpid = pSlots[slot].dpid with the 0x20
//   stride (0x00414fb5..bc); has-target = dpid != 0 (SETNZ 0x00414fcd); no target ->
//   sent = 1 (0x00414fd4); else DirectPlaySendRaw(this, dpid, record, payloadLen, 4)
//   (0x00414fe2). sent != 0 clears the count word (0x00414fef).
void __attribute__((thiscall)) CNetTransport_FlushPendingAckBatchForPlayer(CNetTransport *self,
                                                                          int32_t nPlayerSlot)
{
    // keep the original byte arithmetic (see the (slot+12)*0x43 note above)
    SNetAckRecord *pRec = (SNetAckRecord *)((uint8_t *)self + 0x324 + nPlayerSlot * 0x43);
    int32_t nCount = pRec->nAckCount;                        // 0x00414e0d (MOV AX)
    if (nCount == 0) {                                       // 0x00414e14
        return;
    }

    if (nCount == 1) {                                       // 0x00414e1d JNZ 0x00414f0c
        if (g_bNetOpcodeTableInit_573d38 == 0) {              // 0x00414e27/2e
            NetOpcodeTable_Initialize();                     // 0x00414e30
        }
        uint8_t abAck[5];                                    // [ESP+0x14..0x18]
        abAck[0] = g_abyWireOpcodeTable_573d3c[3];                    // 0x00414e3f
        *(uint32_t *)(abAck + 1) = *(const uint32_t *)pRec->abSeq; // 0x00414e42/52
        int32_t bSent;
        if (self->bCoalesceEnabled != 0) {                   // 0x00414e58 JZ 0x00414ebf
            SCoalesceSendBuffer *pBuf =
                (nPlayerSlot == -1) ? &self->coalesceBuffers[0]        // 0x00414e5f
                                    : &self->coalesceBuffers[1 + nPlayerSlot]; // 0x00414e67
            if ((int32_t)pBuf->nRemaining < 7) {             // 0x00414e79 JGE
                bSent = 0;                                   // 0x00414e7d
            } else {
                uint8_t *pCo = (uint8_t *)pBuf->pBuffer;   // the field is void*
                *(uint16_t *)(pBuf->pBundleHdr + 1) =
                    (uint16_t)(*(const uint16_t *)(pBuf->pBundleHdr + 1) + 1); // 0x00414e84
                *(int16_t *)(pCo + pBuf->nOffset) = 7;                        // 0x00414e8d
                *(uint32_t *)(pCo + pBuf->nOffset + 2) = *(const uint32_t *)abAck; // 0x00414e9e
                pCo[pBuf->nOffset + 6] = abAck[4];                            // 0x00414ea4
                pBuf->nOffset += 7;                          // 0x00414eb2
                pBuf->nRemaining -= 7;                       // 0x00414eb5
                bSent = 1;
            }
        } else {
            uint32_t dpid = 0;
            if (CNetPlayerTable_GetPlayerDPIDSafe(&self->playerTable, nPlayerSlot, &dpid) == 0) {
                bSent = 1;                                   // 0x00414ed1
            } else {
                bSent = CNetTransport_DirectPlaySendRaw(self, dpid, abAck, 5, 4); // 0x00414ee8
            }
        }
        if (bSent != 0) {                                    // 0x00414eef
            pRec->nAckCount = 0;                             // 0x00414ef9
        }
        return;                                              // 0x00414f02..09
    }

    int32_t nPayload = nCount * 4 + 3;                       // 0x00414f11 (EBP, signed)
    uint8_t *pBatch = (uint8_t *)pRec;                       // 0x00414f18..2f (ESI)
    int32_t bSent;
    if (self->bCoalesceEnabled != 0) {                       // 0x00414f2a JZ 0x00414f9d
        SCoalesceSendBuffer *pBuf =
            (nPlayerSlot == -1) ? &self->coalesceBuffers[0]         // 0x00414f3a
                                : &self->coalesceBuffers[1 + nPlayerSlot]; // 0x00414f42
        int32_t nTotal = nPayload + 2;                       // 0x00414f4f (EDX)
        if (nTotal > (int32_t)pBuf->nRemaining) {            // 0x00414f54 JLE -> copy
            bSent = 0;                                       // 0x00414f56
        } else {
            *(uint16_t *)(pBuf->pBundleHdr + 1) =
                (uint16_t)(*(const uint16_t *)(pBuf->pBundleHdr + 1) + 1); // 0x00414f60
            uint8_t *pCo = (uint8_t *)pBuf->pBuffer;     // the field is void*
            *(int16_t *)(pCo + pBuf->nOffset) = (int16_t)nTotal;             // 0x00414f69
            memcpy(pCo + pBuf->nOffset + 2, pBatch, (size_t)nPayload);       // 0x00414f7d/84
            pBuf->nOffset += nTotal;                         // 0x00414f90
            pBuf->nRemaining -= nTotal;                      // 0x00414f93
            bSent = 1;
        }
    } else {
        uint32_t dpid = 0;
        int32_t bHasTarget;
        if (nPlayerSlot == -1) {                             // 0x00414f9d
            bHasTarget = 1;                                  // 0x00414fa4 (dpid stays 0)
        } else {
            EnterCriticalSection(&self->playerTable.cs);     // 0x00414faf IAT [0x0060058c]
            dpid = self->playerTable.pSlots[nPlayerSlot].dpid; // 0x00414fb5..bc (+0x0c, 0x20)
            LeaveCriticalSection(&self->playerTable.cs);     // 0x00414fbf IAT [0x00600618]
            bHasTarget = (dpid != 0) ? 1 : 0;                // 0x00414fcb SETNZ
        }
        if (bHasTarget == 0) {                               // 0x00414fd2
            bSent = 1;                                       // 0x00414fd4
        } else {
            bSent = CNetTransport_DirectPlaySendRaw(self, dpid, pBatch, nPayload, 4); // 0x00414fe2
        }
    }
    if (bSent != 0) {                                        // 0x00414fe9
        pRec->nAckCount = 0;                                 // 0x00414fef
    }
}
RE_REPLACE_SIG(0x00414df0, CNetTransport_FlushPendingAckBatchForPlayer, "src/game/net_transport.cpp", "83ec0c5355");

// slot -> peer bitmask table. 0x00415060 SHL ESI,0x4 (stride 0x10 = 4 dwords
// per slot) then 0x00415068 MOV ECX,[ESI+0x5422c4] (bytes 8b8ec4225400, no SIB;
// read this session, F5 A958l): the mask dword of slot k is at 0x005422c4+16k.
// RET 8 (st_net_opcodes.cpp:168 pins slot [ESP+4], pOutSeq [ESP+8]; HOOKED at
// net_opcodes.cpp:738 - call goes through its JMP). ECX = the pNetIdCounters
// view at transport +0x4c (quantTable bytes here).
#define CNetSequenceCounter_NextSeq RE_FUNC(void (__attribute__((thiscall)) *)(void *pNetIdCounters, int32_t nSlot, uint32_t *pOutSeq), 0x00409bf0)

// 0x00415010: thiscall ECX=transport, stack {pDpid, opcode, pData, dataSize,
// bReliable, pOutSeq}, RET 0x18. ASM READ IN FULL in decomp/strat_all.asm this
// session (0x00415010..0x0041522b, 204 lines - no FAST PATH: every path ends in
// the DirectPlay send machinery 0x00414bf0, so no differential gate is
// possible). Resolves the DPID to a player slot under playerTable.cs
// (0x00415020/21b CALL [0x0060058c]/[0x00600618], stride-0x20 .dpid scan,
// bound [EBP+0x10] = nMaxPlayers); a FOUND slot delegates entirely to
// CNetTransport_SendPacketByPeerMask with a pointer to a temp holding
// kNetSlotPeerMasks_5422c4[slot*4] (0x00415060..85, result returned straight away;
// the original spills the mask into its dead pDpid arg slot at 0x00415073).
// Otherwise the packet is
// built from the +0x30c heap: reliable (0x00415094 test) allocates
// headerSize+dataSize where headerSize = 5 if bUseGuaranteedSend(+0x220) != 0
// (plain opcode at payload+4, 0x004150b4) or 9 with the seq header when it is
// zero (opcode|0x80 at +4, seq dword at +5, seq from
// CNetSequenceCounter_NextSeq(+0x4c, ResolveLocalPlayerSlot(), &local) at
// 0x004150c3..e1 - the PUSH EAX at 0x004150d4 is NextSeq's 2nd arg, NOT part
// of 0x00404960 which is bare RET). Unreliable (0x00415143) allocates
// dataSize+5, nSize word = dataSize+1, opcode at +4. Both write the 4-byte
// packet header {nSize = total-4 (or dataSize+1), refCount = 0}, then the
// MOVSD/MOVSB payload copy at 0x00415176..82. *pOutSeq (if non-NULL) gets the
// seq local at 0x0041519c: on the UNRELIABLE and guaranteed paths that local
// [ESP+0x10] was never written - the original returns uninitialised stack to
// *pOutSeq (this build stores 0; same accepted quirk as 0x00414650, RE_NOTES
// s.367). Enqueue is a direct-DPID pair {1, dpid} (0x004151c1..c9 pair build):
// 0x00414b20 (reliable, seq pushed) or 0x00414a40 priority 2; a NULL node frees
// the block via 0x00410860 with block-4 (0x004151f7..fd). 0x00414bf0 runs
// ALWAYS (0x00415202), then RET with SETNZ(node != NULL) - 1 on success.
uint32_t __attribute__((thiscall)) CNetTransport_SendPacketToDPID(
    CNetTransport *self, const uint32_t *pDpid, uint32_t opcode, const void *pData,
    uint32_t dataSize, int32_t bReliable, uint32_t *pOutSeq)
{
    EnterCriticalSection(&self->playerTable.cs);              // 0x0041501c..20
    int32_t slotIdx = 0;
    int32_t nMax = self->playerTable.nMaxPlayers;             // [EBP+0x10] 0x00415026
    if (nMax > 0) {
        SNetPlayerTableEntry *pCur = self->playerTable.pSlots;
        uint32_t targetDpid = pDpid[0];                       // 0x0041502f/33
        do {
            if (targetDpid == pCur->dpid) {                   // pointer walk only, no index
                LeaveCriticalSection(&self->playerTable.cs);  // 0x0041521a
                goto found_or_done;
            }
            slotIdx++;
            pCur++;                                           // stride 0x20 0x00415041
        } while (slotIdx < nMax);
    }
    LeaveCriticalSection(&self->playerTable.cs);              // 0x00415048
    slotIdx = -1;                                             // OR ESI,-1 0x0041504f

found_or_done:
    if (slotIdx >= 0) {                                       // 0x00415052/56
        uint32_t peerMask = kNetSlotPeerMasks_5422c4[slotIdx * 4]; // 0x00415060 SHL ESI,4 / 0x00415068 [ESI+0x5422c4]
        return CNetTransport_SendPacketByPeerMask(
            self, &peerMask, (uint8_t)opcode, (const uint8_t *)pData,
            dataSize, bReliable, pOutSeq);            // 0x00415085
    }

    // [ESP+0x10]. M144-18: the original writes this slot ONLY on the reliable,
    // non-guaranteed leg (0x004150dd MOV ECX,[ESP+0x18] / 0x004150e1 MOV
    // [ESP+0x10],ECX, the 0x00409bf0 NextSeq out slot). The references at
    // 0x0041519c (`8b4c2410` -> MOV [EAX],ECX, i.e. *pSeqOut) and 0x004151ae
    // (`8b4c2410` -> PUSH ECX, the seq argument of 0x00414b20 at 0x004151c9) run
    // on paths where it was never written: the unreliable path (0x00415094 CMP
    // / 0x00415098 JZ 0x00415143) and the guaranteed-send leg (0x004150a6 CMP
    // [EBX+0x220] / 0x004150ac JNZ 0x004150b4) - a grep of every
    // `[ESP + 0x10]` reference in 0x00415010..0x0041522b THIS session shows
    // exactly those five sites. Per the repo rule (never mimic an uninitialised
    // local) we keep the named 0 here; the sole 1998 caller 0x0040ebc0 forwards
    // its own incoming argument as pSeqOut (0040ebc5 MOV [ESP+0x8],EAX) and that
    // sequence is only meaningful on the reliable non-guaranteed leg, which this
    // code does set.
    uint32_t seqVal = 0;
    uint8_t *pBlock = NULL;
    uint8_t *pPayloadDst = NULL;

    if (bReliable != 0) {                                     // 0x00415094
        int32_t bNoSeqHeader;
        uint32_t headerSize;
        // 0x004150a2 TEST EDX,EDX is always true (LEA of a stack address): the
        // JZ at 0x004150a4 is dead code; the +0x220 test at 0x004150a6 rules.
        if (self->bUseGuaranteedSend != 0) {                  // 0x004150a6
            bNoSeqHeader = 1;
            headerSize = 5;                                   // MOV EDI,5 0x004150bc
        } else {
            bNoSeqHeader = 0;
            headerSize = 9;                                   // MOV EDI,9 0x004150ca
            uint32_t tmpSeq = 0;
            int32_t localSlot = CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable);
            CNetSequenceCounter_NextSeq(self->quantTable, localSlot, &tmpSeq);
            seqVal = tmpSeq;                                  // 0x004150dd/e1
        }

        pBlock = CNetPacketHeap_AllocBlock(&self->packetHeap, headerSize + dataSize);
        if (pBlock == NULL) {
            goto check_alloc;                                 // 0x004150fc
        }
        *(uint16_t *)(pBlock + 0x02) = 0;                     // refCount 0x00415106
        *(uint16_t *)(pBlock + 0x00) = (uint16_t)(headerSize + dataSize - 4); // 0x0041510c
        if (bNoSeqHeader != 0) {                              // 0x00415115
            pBlock[4] = (uint8_t)opcode;                      // 0x00415121
            pPayloadDst = pBlock + headerSize;                // ADD EDI,EAX 0x00415124
        } else {
            *(uint32_t *)(pBlock + 0x05) = seqVal;            // 0x00415133
            pBlock[4] = (uint8_t)opcode | 0x80;               // 0x00415136
            pPayloadDst = pBlock + headerSize;                // 0x0041513f
        }
    } else {
        pBlock = CNetPacketHeap_AllocBlock(&self->packetHeap, dataSize + 5);
        if (pBlock == NULL) {
            goto check_alloc;                                 // 0x0041515a
        }
        *(uint16_t *)(pBlock + 0x00) = (uint16_t)(dataSize + 1); // 0x00415163
        *(uint16_t *)(pBlock + 0x02) = 0;                     // 0x00415166
        pBlock[4] = (uint8_t)opcode;                          // 0x00415170
        pPayloadDst = pBlock + 5;                             // 0x00415173
    }

    memcpy(pPayloadDst, pData, dataSize);                     // MOVSD/MOVSB 0x00415176

check_alloc:
    if (pBlock == NULL) {
        return 0;                                             // 0x00415184..91
    }

    if (pOutSeq != NULL) {                                    // 0x00415198
        *pOutSeq = seqVal;                                    // 0x004151a0 (quirk note above)
    }

    uint32_t pair[2];                                         // {isDirectDPID, dpid}
    int32_t enqueued;
    if (bReliable != 0) {                                     // 0x004151a8
        pair[0] = 1;                                          // 0x004151c1
        pair[1] = pDpid[0];                                   // 0x004151bb
        enqueued = (int32_t)(uintptr_t)CNetTransport_EnqueueReliablePacketNode(
            self, pair, seqVal, pBlock);                      // 0x00414b20 site 0x004151c9
    } else {
        pair[0] = 1;                                          // 0x004151e4
        pair[1] = pDpid[0];                                   // 0x004151da
        enqueued = (int32_t)(uintptr_t)CNetTransport_EnqueueUnreliablePacketNode(
            self, 2, pair, pBlock);                           // 0x00414a40 site 0x004151ec
    }

    if (enqueued == 0) {
        CNetPacketHeap_FreeBlockByHeaderPtr(&self->packetHeap,
                                            (SNetPacketHeapNode **)(pBlock - 4)); // 0x004151f7..fd
    }

    CNetTransport_ServiceSendQueuesAndTimeouts(self);         // 0x00415204 ALWAYS
    return (enqueued != 0) ? 1u : 0u;                         // SETNZ 0x00415209/20d
}
RE_REPLACE_SIG(0x00415010, CNetTransport_SendPacketToDPID, "src/game/net_transport.cpp", "83ec10538b");

// ============================================================================
// M122 + M122b (I70) chunk 1 (12 of 25 fns), prepared by AI Studio
// (P122a_prep.txt), FAST PATH: Argon audited the 12 bodies against the whole
// asm. The 7 testable fns are gated in src/selftest/st_net_transport.cpp. The
// 5 once-called-NOT-TESTABLE ones (0x00415720 CRT_malloc heap; 0x00415fa0
// Mem_Free + COM Release; 0x00415fd0 heap + DirectPlayEnumerateA thunk;
// 0x00416160 DirectPlayCreate thunk + COM; 0x00416200 calls 0x00416160) got
// targeted asm spot-checks (session 369); the 136d audit (session 367)
// REVERSED all five verdicts - each now has a gated differential in the same
// selftest file (derived-comparison heap recipe, mock vtables, and the real
// dplayx.dll that the harness process imports on both sides). Structs adapted to the repo: containers.h
// CDynArray/SHashNode/CHashTable, file-local SHashTableIterator and
// SNetRetryQueueNode; COM_Release comes from cursor.h.
// ============================================================================

// callees not rebuilt (CRT / DirectPlay import thunks, stdcall APIs):
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)  // // modelmgr.cpp:46 precedent
// M127d-8 (standalone): 0x00537860/66 are import THUNKS (Ghidra read_memory of their bytes
// this session: ff25bc046000 = JMP [0x006004bc] and ff25b8046000 = JMP [0x006004b8]).
// scratch/scan.py over original/strat.exe: those IAT slots are DPLAYX.dll bound by ORDINAL -
// slot 0x006004b8 = ORDINAL 1 (thunk 0x00537866, our DP_DirectPlayCreate) and slot
// 0x006004bc = ORDINAL 2 (thunk 0x00537860, our DP_DirectPlayEnumerateA). The 1998 import
// carries no names; M126a recorded (objdump/nm, and dplayx.dll exports these ordinals under
// those names - nm libdplayx.a in THIS session: _DirectPlayCreate@12, _DirectPlayEnumerateA@8)
// that this identity holds; that binding difference is exactly what M126a asked to state out
// loud. No <dplay.h>: its DirectPlayEnumerateA is (callback,context) while the original call
// site (0x00415fd0, and 5823 below) pushes (GUID, callback) - keep the hand prototypes with
// the typedefs' argument lists. The exe link needs -ldplayx (HC8), so these two names show up
// as undefined references until then.
#ifdef STRAT_STANDALONE
extern "C" {
int32_t __stdcall DirectPlayEnumerateA(const void *, void *);
HRESULT __stdcall DirectPlayCreate(const void *, void **, void *);
}
#define DP_DirectPlayEnumerateA DirectPlayEnumerateA
#define DP_DirectPlayCreate     DirectPlayCreate
#else
#define DP_DirectPlayEnumerateA RE_FUNC(int32_t (__stdcall *)(const void *, void *), 0x00537860)
#define DP_DirectPlayCreate     RE_FUNC(HRESULT (__stdcall *)(const void *, void **, void *), 0x00537866)
#endif

// in-image COM/DirectPlay data (P122a; Ghidra .rdata):
// 128-fix-8a (session 317): 0x00416d10 is NOT a GUID. The full asm of the VA
// (read THIS session, 0x00416d10..0e01, ending RET 0x14) is the
// DirectPlayEnumerateA ENUMERATION CALLBACK: stdcall 5 args, always returns 1,
// and appends an 0x50-byte record {GUID, strncpy'd name[0x40]} to the
// CDynArray context (pushed second at 0x00415fd0 - which is what the old
// P122a-prep name got backwards). Body under STRAT_STANDALONE just above
// CDirectPlayLobby_EnumerateServiceProviders; the proxy build keeps the raw VA.
#ifdef STRAT_STANDALONE
#define DP_ENUM_PROVIDER_CB_416d10 ((void *)&DP_EnumProviderCallback_416d10)
#else
#define DP_ENUM_PROVIDER_CB_416d10 (RE_FUNC(const void *, 0x00416d10))
#endif

// COM_Release is cursor.h's (slot +0x08 = index 2). The slots P122a uses beyond that:
#define COM_SLOT(p, idx) (*(void ***)(p))[idx]
static inline HRESULT COM_QueryInterface(void *p, const void *iid, void **out) {
    return ((HRESULT(__stdcall *)(void *, const void *, void **))COM_SLOT(p, 0))(p, iid, out);
}
static inline HRESULT DP_CallSlot38(void *dp, void *p, uint32_t v) { // IDirectPlay3 vtable +0x38
    return ((HRESULT(__stdcall *)(void *, void *, uint32_t))COM_SLOT(dp, 14))(dp, p, v);
}

// DP provider record, 0x50 bytes (M122): 4 dwords then the 0x40-byte provider
// name at +0x10 (case-insensitive compare at 0x004160d0; dwords copied blind).
struct DPProviderRec {
    uint32_t unk_00[4];        // +0x00
    char     name[0x40];       // +0x10
};
static_assert(sizeof(DPProviderRec) == 0x50, "DPProviderRec size");
static_assert(offsetof(DPProviderRec, name) == 0x10, "DPProviderRec::name offset");

// CDirectPlayLobby, 0x14 bytes (M122): vtable +0x00, IDirectPlay3A* +0x04
// (NULL until 0x00416160), three ctor args +0x08/+0x0c/+0x10. Their meaning is
// set by the 0x004162e0 body (read IN FULL in Ghidra this session): +0x08 is
// pushed as CNetTransport_Ctor's 3rd stack arg (00416331), +0x0c is the handler
// registration array (0041636c; opcodes read at [entry+0], 004163aa), +0x10 is
// its entry count (0041635d, i-loop bound 00416521).
struct CDirectPlayLobby {
    void             *vtbl;            // +0x00
    void             *pDP;             // +0x04
    void             *pKeepAliveParam; // +0x08 -> CNetTransport_Ctor dwKeepAliveParam
    SNetHandlerEntry *pHandlers;       // +0x0c array of nHandlerCount 0x0c entries
    int32_t           nHandlerCount;   // +0x10
};
static_assert(sizeof(CDirectPlayLobby) == 0x14, "CDirectPlayLobby size");
static_assert(offsetof(CDirectPlayLobby, pDP) == 0x04, "CDirectPlayLobby::pDP offset");
static_assert(offsetof(CDirectPlayLobby, nHandlerCount) == 0x10, "CDirectPlayLobby::nHandlerCount offset");

// 0x00415230: thiscall(seq), RET 4. ASM read THIS session (0x00415230..50):
// 00415230 MOV ECX,[ECX+0x260]; 0041523c MOV EDX,[ESP+0x4]; loop 00415240..4e
// TEST EDX,EDX / JZ count / CMP [ECX+0x18],EDX / JNZ next / INC EAX / next =
// MOV ECX,[ECX]; 00415250 RET 0x4. Call sites 0x00518325/0x0051834e push ONE
// dword, no caller cleanup (ECX = [[0x00574644]]). mpsetup.cpp:4054 has this
// same name as an RE_FUNC macro; its old "RET 8" comment was wrong (the pushed
// arg reads as its 2nd parameter) - fixed at that line this session.
// Counts reliableRetryQueue (+0x260) nodes; seq == 0 counts all, else the
// +0x18 field (SNetRetryQueueNode::unk_18, M122's "seq") must equal seq.
int32_t __attribute__((thiscall)) CNetTransport_CountPendingReliablePackets(CNetTransport *self, uint32_t seq) {
    int32_t nCount = 0;
    // SNetQueueList is typed with unreliable nodes; the retry chain reuses it
    SNetRetryQueueNode *pNode = (SNetRetryQueueNode *)self->reliableRetryQueue.pHead;  // 00415230 [ECX+0x260]
    if (pNode) {
        do {
            if (seq == 0 || pNode->unk_18 == seq) {              // 00415242 / 00415244
                nCount++;                                        // 00415249
            }
            pNode = pNode->pNext;                                // 0041524a
        } while (pNode);                                         // 0041524e
    }
    return nCount;
}
RE_REPLACE_SIG(0x00415230, CNetTransport_CountPendingReliablePackets, "src/game/net_transport.cpp", "8b89600200");

// new RE_FUNC macros for the 0x00415260 callees (canonical names; the ones
// already hooked elsewhere keep VA-JMP calls through the macro, s.357):
// RET 4 (0x00403c00; already HOOKED in net_sync.cpp - st_net_sync.cpp:698 gate;
// entities.cpp:1057 keeps the same name/VA).
#define CHashTable_GetBucketIndex RE_FUNC(int32_t (__attribute__((thiscall)) *)(CHashTable *, uint32_t key), 0x00403c00)
// RET 4 (reply extern: thiscall(table, node)). Not hooked anywhere yet.
#define CHashTable_InsertNode     RE_FUNC(void (__attribute__((thiscall)) *)(CHashTable *, SHashNode *pNode), 0x00491da0)
// bare RET; the 0x0c-node pool grow variant (digest M122 line: "same shape as
// 0x415780 with 12-byte stride"), one of the 5 remaining M122b fns - still
// original code, macro name per the digest/reply canonical row.
#define CFreeListPool_Alloc_0x0C_HashNode RE_FUNC(void *(__attribute__((thiscall)) *)(CFreeListPool *), 0x004158f0)
// RET 4 (0x00401d60, HOOKED in net_sync.cpp:1057; call sites pass
// ECX = 0x00573d1c - the static opcode table object, scriptvm.cpp:849 shape).
#define NetOpcode_GetWireByte     RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *pTableObj, int32_t logicalOpcode), 0x00401d60)

#ifdef STRAT_STANDALONE
// callees of the worker (canonical names; RET n from the mpsetup.cpp:518-519
// sites, verified against the push/cleanup balance of the calls below):
#define CNetPacketDispatcher_DestroyAllHandlers \
    RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *), 0x004133d0) // RET 0
#define CNetPacketDispatcher_InstantiateAllHandlers \
    RE_FUNC(void (__attribute__((thiscall)) *)(CNetPacketDispatcher *), 0x00413360) // RET 0

// IDirectPlay3A_Re vtable slot +0x64 is the unnamed `Receive` placeholder in
// net_transport.h:98; the call shape below is exactly the 0x00413cf4..ff asm
// (6 stack args, stdcall, ESI reloaded to [pDP] - NOT an ECX-thiscall).
typedef HRESULT (__stdcall *DP3_RecvSlot64Fn)(IDirectPlay3A_Re *pDP, void *pHead,
                                              uint32_t *pHead1, uint32_t nMax,
                                              uint32_t *pHead2, uint32_t *pOut);
// 0x00413c20: the receive pump _beginthread worker (cdecl void *(arg=self)),
// started by CNetTransport_CreateLocalPlayerAndStartWorker at 0x0040ff7a;
// FULL asm read THIS session (0x00413c20..0e98; the LAB_ VA is not in
// functions.tsv, so rule (a) bars a hook - standalone body + pointer wiring).
// Structure (addresses in the code): init under CS mallocs the 0x60000 ring;
// then loop { WaitForSingleObject(hRecvEvent,+0x1f4, INFINITE); skip the pump
// on WAIT_TIMEOUT 0x102; exit-flag (+0x200) gate; Enter CS; ring loop while
// nMaxPacketSize(+0x13c)+nRecvQueuedBytes(+0x1f0) < 0x60000: DP3 slot +0x64
// receives ONE message at pRecvRingBufferHead(+0x1e4) (hr != 0 -> brake), the
// dispatcher (+0x8c) rebuilds+sorts+instantiates its handler table when
// bNeedsRebuild and scans it for hook flags, the PostSendHooks gate invokes
// CNetPacketDispatcher_InvokeAckHookBundle/Single for the message record, and
// the record commits head += (size+0xa)&0xffff, packets++ (+0x1ec), bytes +=
// same u16; ring-full -> NullSub_DebugLogStub(self, 0x005420bc fmt, packets)
// 0x00413e37; brake -> Leave CS; exit-flag check 0x00413e59 -> loop or
// cleanup (free ring, +0x1fc=0, counters 0, CloseHandle).
// THREE stack-quirk deviations, all flagged in FABLE_QUEUE Q47 (the original
// leaves them at CRT-thread-thunk residues; the standalone exe is the only
// build that runs this code, so the rebuild uses the intended values):
//  (1) PUSH ECX (0x00413c20) reserves E-4, never written; the brake tail reads
//      ESI = [ESP+0x10] = that cell (0x00413e4e) and passes it to
//      LeaveCriticalSection - rebuild: &self->csRecvQueue (the FIRST Enter
//      0x00413c33 and init Leave 0x00413c81 do use it via ESI = EDI+0x204;
//      the loop Enter at 0x00413cb9 pushes ESI, which the ring loop clobbers,
//      and the brake Leave uses the E-4 cell - rebuild uses &cs at both).
//  (2) 0x00413c2f writes &csRecvQueue over the return-address slot E+0 and
//      0x00413ce6 writes nMaxPacketSize into the arg slot E+4 (scratch cells
//      only safe because the thread never returns that way); E+4 doubles as
//      the out dword of slot +0x64 and is read back at 0x00413df9 as the
//      message size - rebuild: locals (the &cs E+0 store is inert, dropped).
//  (3) CloseHandle at 0x00413e8d gets the leftover ESI (pRecvRingBufferHead
//      after a pumped pass) - rebuild: self->hRecvEvent (the only handle).
// The unguarded pHandlerObj deref (0x00413d7a..80) and the dead 0x00413d89
// reload are KEPT as-is.
extern "C" void __cdecl NetWorkerThread_00413c20(void *arg)
{
    CNetTransport *self = (CNetTransport *)arg;             // 0x00413c24 MOV EDI
    EnterCriticalSection(&self->csRecvQueue);               // 0x00413c2e/33 IAT [0x0060058c]
    self->unk_1e8 = (uint32_t)self->nMaxPacketSize + 8;     // 0x00413c39..47
    void *pBuf = CRT_malloc(0x60000);                       // 0x00413c3f/4d 0x005230f0
    self->pRecvRingBufferStart = pBuf;                      // 0x00413c59
    if (pBuf == NULL) {                                     // 0x00413c57/5f
        LeaveCriticalSection(&self->csRecvQueue);           // 0x00413c61/62
        return;                                             // 0x00413c6c
    }
    self->pRecvRingBufferHead = pBuf;                       // 0x00413c6f
    self->nRecvQueuedPackets = 0;                           // 0x00413c75
    self->nRecvQueuedBytes = 0;                             // 0x00413c7b
    LeaveCriticalSection(&self->csRecvQueue);               // 0x00413c81
    if (self->bWorkerThreadExitRequested != 0)              // 0x00413c87
        goto cleanup;
    for (;;) {                                              // LAB_00413c93
        DWORD dwWait = WaitForSingleObject(self->hRecvEvent, (DWORD)-1); // 0x00413c99/9c [0x00600574]
        if (dwWait != 0x102) {                              // 0x00413ca7 WAIT_TIMEOUT -> 0x00413e59
            if (self->bWorkerThreadExitRequested != 0)      // 0x00413cad
                goto cleanup;
            EnterCriticalSection(&self->csRecvQueue);       // 0x00413cb9/BA (quirk (1))
            int bRingFull = 0;
            for (;;) {                                      // LAB_00413cc0
                if ((int32_t)((uint32_t)self->nMaxPacketSize + (uint32_t)self->nRecvQueuedBytes)
                        >= 0x60000) {                       // 0x00413ccc..d6: MOV EDX,EAX/ADD EDX,ESI/
                                                            // CMP EDX,0x60000/JGE = SIGNED 32-bit sum
                    bRingFull = 1;                          // -> 0x00413e37
                    break;
                }
                void *pHead = self->pRecvRingBufferHead;    // EBP 0x00413cdc
                uint32_t nOutSize = (uint32_t)self->nMaxPacketSize; // E+4 cell 0x00413ce6 (quirk (2))
                DP3_RecvSlot64Fn pfnRecv = RE_FN_VAR(
                    DP3_RecvSlot64Fn, self->pDirectPlay3->lpVtbl->Receive); // ESI=*[EDI+0x88] 0x00413cea/f4
                HRESULT hr = pfnRecv(self->pDirectPlay3, pHead,
                                     (uint32_t *)pHead + 1, 1,
                                     (uint32_t *)pHead + 2, &nOutSize); // 0x00413cf3..ff slot +0x64
                if (hr != 0)                                // 0x00413d04/06
                    break;                                  // -> 0x00413e4e (brake)
                CNetPacketDispatcher *pDisp = self->pPacketDispatcher; // ESI 0x00413d0c
                if (pDisp != NULL) {                        // 0x00413d12 JZ -> 0x00413df3
                    if (pDisp->bNeedsRebuild != 0) {        // 0x00413d1a JZ -> 0x00413daf
                        CDynArray *pArr = pDisp->pArray;    // EAX=[ESI] 0x00413d23
                        pDisp->pSortedTable =               // 0x00413d2f..3b
                            (pArr != NULL) ? (SNetHandlerEntry *)pArr->pData : NULL;
                        pDisp->nSortedCount =               // 0x00413d2f..39
                            (pArr != NULL) ? pArr->nCount : 0;
                        pDisp->bHasPreSendHooks = 0;        // 0x00413d42
                        pDisp->bHasPostSendHooks = 0;       // 0x00413d45
                        CNetPacketDispatcher_DestroyAllHandlers(pDisp);    // 0x00413d3d/48
                        CRT_qsort(pDisp->pSortedTable, (size_t)pDisp->nSortedCount, // 0x00413d4d..61
                                  0xc, CNetHandlerEntry_Compare);
                        CNetPacketDispatcher_InstantiateAllHandlers(pDisp); // 0x00413d64/66
                        int32_t nScan = pDisp->nSortedCount; // EDX 0x00413d6b
                        for (int32_t i = 0; i < nScan; i++) { // 0x00413d70..daa
                            CNetPacketHandler *pH =
                                (CNetPacketHandler *)pDisp->pSortedTable[i].pHandlerObj;
                                                        // unguarded deref 0x00413d7a/7c - kept
                            if (pH->bHasPreSendHook != 0) // 0x00413d7c..82
                                pDisp->bHasPreSendHooks = 1;
                            if (((CNetPacketHandler *)pDisp->pSortedTable[i].pHandlerObj)
                                    ->bHasOtherHook != 0)
                                pDisp->bHasPostSendHooks = 1; // 0x00413d89..91 (reload kept)
                            if (pDisp->bHasPreSendHooks == 0) // 0x00413d9a
                                continue;               // 0x00413d9a/da4
                            if (pDisp->bHasPostSendHooks != 0) // 0x00413d9f
                                break;                  // JNZ -> 0x00413dac
                        }
                        pDisp->bNeedsRebuild = 0;       // 0x00413dac
                    }
                    if (pDisp->bHasPostSendHooks != 0) { // 0x00413daf/ b2
                        uint32_t key;                    // EBX 0x00413db4..c3
                        if (*(const int32_t *)pHead == 0)
                            key = *(const uint32_t *)((uint8_t *)pHead + 8);
                        else
                            key = (uint32_t)((const uint8_t *)pHead)[8] & 0x7f;
                        uint32_t wire2 =                // 0x00413dc6..d2
                            NetOpcode_GetWireByte(g_pNetOpcodeTable_573d1c, 2) & 0xff;
                        if (key == wire2)               // 0x00413dd9
                            CNetPacketDispatcher_InvokeAckHookBundle(
                                pDisp, (uint32_t)(uintptr_t)self, (const int32_t *)pHead,
                                (uint32_t *)pHead + 1, (const uint8_t *)pHead + 8); // 0x00413de7
                        else
                            CNetPacketDispatcher_InvokeAckHookSingle(
                                pDisp, (uint32_t)(uintptr_t)self, (const int32_t *)pHead,
                                (uint32_t *)pHead + 1, (const uint8_t *)pHead + 8); // 0x00413dee
                    }
                }
                uint32_t recTotal = (nOutSize + 0xa) & 0xffff; // 0x00413e01/13
                *(uint16_t *)((uint8_t *)pHead + nOutSize + 8) = // 0x00413dfd..04
                    (uint16_t)recTotal;
                self->pRecvRingBufferHead = (uint8_t *)pHead + recTotal; // 0x00413e07..1d
                self->nRecvQueuedPackets++;              // 0x00413e1a/23
                self->nRecvQueuedBytes += recTotal;      // 0x00413e29..2c (reloads the stored word)
            }
            if (bRingFull)                               // 0x00413e37..49
                NullSub_DebugLogStub((const char *)(uintptr_t)self,
                                     (const char *)(uintptr_t)0x005420bc,
                                     (uint32_t)self->nRecvQueuedPackets);
            LeaveCriticalSection(&self->csRecvQueue);    // 0x00413e4e..53 (quirk (1))
        }
        if (self->bWorkerThreadExitRequested == 0)       // 0x00413e59/5f
            continue;
        break;                                           // fall through 0x00413e65
    }
cleanup:
    Mem_Free(self->pRecvRingBufferStart);                // 0x00413e71/72 (0x00523220)
    self->bWorkerThreadRunning = 0;                      // 0x00413e6b
    self->pRecvRingBufferStart = NULL;                   // 0x00413e7a
    self->nRecvQueuedPackets = 0;                        // 0x00413e80
    self->nRecvQueuedBytes = 0;                          // 0x00413e86
    // 0x00413e8c PUSH ESI / 0x00413e8d CALL [0x00600578] = DeleteCriticalSection (decomp/iat.tsv:59;
    // NOT CloseHandle - the audit and the old comment here both misnamed that IAT slot;
    // diff_emulate's call trace proved it). ESI = &self->csRecvQueue: LEA ESI,[EDI+0x204] at
    // 0x00413c28, saved to the stack slot at 0x00413c2f, reloaded there at 0x00413e4e
    // (MOV ESI,[ESP+0x10]) before every fall-through into cleanup; the two early "goto cleanup"
    // jumps (0x00413c8d/0x00413cb3) reach it with ESI still = &csRecvQueue. The worker DELETES
    // the CS the object owns (the Dtor must not re-delete), and NEVER closes hRecvEvent
    // (+0x1f4; the WaitForSingleObject arg is [EDI+0x1f4] at 0x00413c93). Quirk (3).
    DeleteCriticalSection(&self->csRecvQueue);           // 0x00413e8c/8d [0x00600578] (quirk (3))
}
#endif

// 0x00415260: thiscall ECX=transport, stack {senderDpid, seqId}, RET 8.
// Duplicate-filter + ack-queuer for a received RELIABLE packet:
//  1. hash-dedupe the seqId in the +0x434 CNetSeqIdHashTable: on a hit it is a
//     duplicate (bNew=0) and only the node's expiry (+0x04 "value", containers.h
//     SHashNode) is refreshed to dwPurgeInterval(+0x44c)+timeGetTime; on a miss a
//     fresh node from the +0x434 pool (0x004158f0) is filled and inserted.
//  2. sender DPID -> player slot under playerTable.cs (stride 0x20 scan of
//     pSlots, bound nMaxPlayers +0x14).
//  3. unknown sender: build the 5-byte wire ack {wire opcode g_abyWireOpcodeTable_573d3c
//     [3], seqId} directly on the stack, fire the dispatcher post-send hooks
//     (bundle vs single chosen by NetPacket_ExtractOpcode == wire opcode 2, the
//     0x00573d1c table object), IDirectPlay3A::Send vtbl +0x68; on a hard DP
//     error GetPlayerCaps (vtbl +0x4c) + RemovePlayerByDPID; DPERR_SENDQUEUEFULL
//     (0x8877010e) or hr >= nSendQueueBackoffThreshold (+0x1d0) sets
//     dwSendBackoffUntilTick (+0x1d8) = now+0x14; on hr >= 0 the bandwidth
//     counters +0x148/+0x150 bump, hr lands in bandwidthStats.unk_80 (+0x1c8).
//  4. known slot: linear-dedupe against that player's pending ack batch, flush
//     the batch (0x00414df0) + coalesce buffers when the batch is full
//     (nMaxAckBundles +0x430) - return 0 when the flush could not drain it,
//     else append the seqId and INC the count word. Returns bNew (the
//     "deliver this packet to the game" flag).
// FAST PATH (audit OK) + self-tested (st gate; hash nodes live in a
// NON-compared static so the timeGetTime-based expiry stamp cannot differ
// between the two sides; the flush branch and the DP branch are gate-excluded
// but asm-audited).
#undef CNetTransport_CheckDuplicateAndQueueAck // VA/JMP macro at line 1371 (0x004103e0/0x004104d0 sites, s.357)
int32_t __attribute__((thiscall)) CNetTransport_CheckDuplicateAndQueueAck(
    CNetTransport *self, uint32_t senderDpid, uint32_t seqId)
{
    uint32_t now = imp_timeGetTime();                         // 0x00415278 CALL [0x006007b0]

    CNetSeqIdHashTable *pDup = &self->seqIdHashTable;         // +0x434
    CHashTable *pHash = &pDup->hash;                          // +0x440

    int32_t bucket = CHashTable_GetBucketIndex(pHash, seqId); // 0x00403c00
    SHashNode *pNode = pHash->ppBuckets[bucket];
    int32_t bNew = 1;
    if (pNode != NULL) {
        do {
            if (pNode->key == seqId) {
                break;
            }
            pNode = pNode->pNext;
        } while (pNode != NULL);
        if (pNode != NULL) {
            bNew = 0;                                          // duplicate
            pNode->value = (void *)(uintptr_t)(pDup->dwPurgeInterval + now);
            goto lookup_sender;
        }
    }
    pNode = (SHashNode *)CFreeListPool_Alloc_0x0C_HashNode(&pDup->freeListNodes);
    if (pNode != NULL) {
        pNode->key = seqId;
        pNode->value = (void *)(uintptr_t)(pDup->dwPurgeInterval + now);
        CHashTable_InsertNode(pHash, pNode);                   // 0x00491da0
    }

lookup_sender:
    EnterCriticalSection(&self->playerTable.cs);              // +0x34 [0x0060058c]
    int32_t nMax = self->playerTable.nMaxPlayers;             // +0x14
    int32_t slotIdx = 0;
    if (nMax > 0) {
        SNetPlayerTableEntry *pCur = self->playerTable.pSlots;
        do {
            if (senderDpid == pCur->dpid) {                   // pointer walk only (004152c8..d6)
                LeaveCriticalSection(&self->playerTable.cs);  // hit: unlock before use
                goto handle_ack;
            }
            slotIdx++;
            pCur++;
        } while (slotIdx < nMax);
    }
    LeaveCriticalSection(&self->playerTable.cs);
    slotIdx = -1;

handle_ack:
    if (slotIdx < 0) {
        if (g_bNetOpcodeTableInit_573d38 == 0) {               // 0x00573d38
            NetOpcodeTable_Initialize();                      // 0x00407520
        }
        CNetPacketDispatcher *pDisp = self->pPacketDispatcher; // +0x8c
        uint32_t toDpid = senderDpid;
        uint32_t fromDpid = self->playerTable.dpidLocalPlayer; // +0x2c

#pragma pack(push, 1)
        struct SWireAck {
            uint8_t  bOpcode;    // +0x00
            uint32_t dwSeqId;    // +0x01
        };
#pragma pack(pop)
        SWireAck ack;
        ack.bOpcode = g_abyWireOpcodeTable_573d3c[3];                  // 0x00573d3c
        ack.dwSeqId = seqId;

        if (pDisp != NULL) {
            if (pDisp->bNeedsRebuild != 0) {
                CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp); // 0x00410660 (macro 1127)
            }
            if (pDisp->bHasPostSendHooks != 0) {
                uint32_t pktOpcode = NetPacket_ExtractOpcode(fromDpid, (const uint8_t *)&ack); // 0x004110e0
                if (pktOpcode == (NetOpcode_GetWireByte(g_pNetOpcodeTable_573d1c, 2) & 0xffu)) {
                    CNetPacketDispatcher_InvokePostSendHookBundle(
                        pDisp, self, &fromDpid, &toDpid, (uint8_t *)&ack);   // same-TU 0x00411a60
                } else {
                    CNetPacketDispatcher_InvokePostSendHookSingle(
                        pDisp, self, &fromDpid, &toDpid, (uint8_t *)&ack);   // same-TU 0x004119c0
                }
            }
        }

        int32_t hrSend = self->pDirectPlay3->lpVtbl->Send(    // vtbl +0x68 (0x00410b8c shape)
            self->pDirectPlay3, fromDpid, toDpid, 2, &ack, 5);

        if (hrSend != 0 && hrSend < 0) {
            SNetDPCaps playerCaps;
            playerCaps.dwSize = 0x28;
            int32_t hrCaps = self->pDirectPlay3->lpVtbl->GetPlayerCaps( // vtbl +0x4c
                self->pDirectPlay3, toDpid, &playerCaps, 0);
            if (hrCaps != 0) {
                int32_t foundSlot = CNetPlayerTable_FindSlotByDPID(&self->playerTable, &toDpid);
                if (foundSlot == 0 ||
                    (CNetPlayerTable_ResolveLocalPlayerSlot(&self->playerTable) == 0 &&
                     foundSlot >= 0)) {
                    CNetPlayerTable_RemovePlayerByDPID(&self->playerTable, &toDpid);
                }
            }
        }

        if ((uint32_t)hrSend == 0x8877010eu ||                // DPERR_SENDQUEUEFULL
            hrSend >= self->nSendQueueBackoffThreshold) {     // +0x1d0
            self->dwSendBackoffUntilTick = imp_timeGetTime() + 0x14;  // +0x1d8
        }

        if (hrSend >= 0) {
            self->bandwidthStats.nPacketsSent += 1;           // +0x148
            self->bandwidthStats.nBytesSentThisFrame += 5;    // +0x150
            self->bandwidthStats.unk_80 = (uint32_t)hrSend;   // +0x1c8
            return bNew;
        }
        // hrSend < 0 and not recovered: shared tail below (reply returns bNew)
    } else {
        int32_t offset = slotIdx * 0x43;                      // SNetAckRecord stride
        int16_t *pAckCount = (int16_t *)((uint8_t *)self + 0x325 + offset); // record.nAckCount
        int32_t nCount = *pAckCount;
        if (nCount > 0) {
            const uint32_t *pAckList = (const uint32_t *)((uint8_t *)self + 0x327 + offset);
            for (int32_t i = 0; i < nCount; i++) {
                if (pAckList[i] == seqId) {
                    return bNew;                              // already queued
                }
            }
        }

        if (nCount == self->nMaxAckBundles) {                 // +0x430 batch full
            CNetTransport_FlushPendingAckBatchForPlayer(self, slotIdx); // same-TU 0x00414df0
            CNetTransport_FlushCoalescedSendBuffers(self, 0); // 0x004114c0 (macro 1137)
            if (*pAckCount != 0) {
                return 0;                                     // flush failed: drop the "new" flag
            }
        }

        int32_t idx = *pAckCount;
        *(uint32_t *)((uint8_t *)self + 0x327 + offset + idx * 4) = seqId;
        (*pAckCount)++;
    }

    return bNew;
}
RE_REPLACE_SIG(0x00415260, CNetTransport_CheckDuplicateAndQueueAck, "src/game/net_transport.cpp", "83ec345355");

// 0x00415520: thiscall ECX=transport, stack {senderDpid, ackSeqId}, RET 8.
// Matches an incoming ACK against the reliable retry queue (+0x260): the
// sender's DPID is resolved to a slot under playerTable.cs first; a known slot
// matches nodes addressed by SLOT (bIsDirectDPID == 0, nTarget == slotIdx), an
// unknown sender matches nodes addressed by DPID (bIsDirectDPID != 0, nTarget
// == senderDpid) - the two walks are the same loop with the pair test swapped
// (the reply wrote them twice; merged here, semantically identical). On a
// match: unlink via 0x00401d80 (ECX = &reliableRetryQueue, loaded at
// 0x00415560 and kept in the register per digest note), release the packet
// reference (DEC word pkt+2, free via 0x00410860 at <= 0 - shared helper),
// 0x00419cb0 scalar dtor with flag 0 (no free), push the node back on the
// +0x254 pool. Returns 1 on match, 0 otherwise.
// FAST PATH (audit OK) + self-tested (st_net_transport.cpp).
int32_t __attribute__((thiscall)) CNetTransport_ProcessReceivedAck(
    CNetTransport *self, uint32_t senderDpid, uint32_t ackSeqId)
{
    EnterCriticalSection(&self->playerTable.cs);              // +0x34
    int32_t nMax = self->playerTable.nMaxPlayers;             // +0x14
    int32_t slotIdx = 0;
    if (nMax > 0) {
        SNetPlayerTableEntry *pCur = self->playerTable.pSlots;
        do {
            if (senderDpid == pCur->dpid) {                   // pointer walk only
                LeaveCriticalSection(&self->playerTable.cs);
                goto search_queue;
            }
            slotIdx++;
            pCur++;
        } while (slotIdx < nMax);
    }
    LeaveCriticalSection(&self->playerTable.cs);
    slotIdx = -1;

search_queue:
    SNetRetryQueueNode *pNode = (SNetRetryQueueNode *)self->reliableRetryQueue.pHead; // 0x00415560
    if (pNode == NULL) {
        return 0;
    }
    for (;;) {
        bool bMatch;
        if (slotIdx >= 0) {
            bMatch = (pNode->unk_18 == ackSeqId &&
                      pNode->bIsDirectDPID == 0 &&
                      pNode->nTarget == slotIdx);
        } else {
            bMatch = (pNode->unk_18 == ackSeqId &&
                      pNode->bIsDirectDPID != 0 &&
                      (uint32_t)pNode->nTarget == senderDpid);
        }
        if (bMatch) {
            break;
        }
        pNode = pNode->pNext;
        if (pNode == NULL) {
            return 0;
        }
    }

    DoublyLinkedList_UnlinkNode(&self->reliableRetryQueue, pNode);   // 0x00401d80 (macro 1135)
    Transport_ReleasePacketRef(self, pNode);                         // DEC word +2, free <=0
    Net_MsgEntryScalarDtor(pNode, 0);              // 0x00419cb0 flag 0: no free
    Pool_PushNode(&self->freeListReliableNodes, pNode);              // +0x254
    return 1;
}
RE_REPLACE_SIG(0x00415520, CNetTransport_ProcessReceivedAck, "src/game/net_transport.cpp", "53558be956");

// The three hash helpers below were RE_FUNC macros earlier in this file (their
// call sites 0x00414c89/0x00414c99/0x00414cba/0x00414cca keep calling the VA,
// which the patch redirects here). #undef so the definitions compile.
#undef CHashTable_RemoveNodeByKey
#undef CHashTable_Iterator_Create
#undef CHashTable_Iterator_Next

// 0x004156b0: thiscall(key), RET 4 (0x00415710 c2 04 00, M121b). Unlinks the
// node with this key from its bucket (bucket = key & +0x08 mask, else
// key % +0x00 nBuckets - u32 DIV, faults on nBuckets==0 exactly as the
// original; same pattern as the inline unlink in 0x00410290). Returns 1 if
// removed, else 0. The node is NOT freed/recycled here (caller 0x00410290
// pushes it onto the free list itself).
int32_t __attribute__((thiscall)) CHashTable_RemoveNodeByKey(CHashTable *self, uint32_t key) {
    uint32_t bucket = self->mask ? (key & self->mask) : (key % self->nBuckets);
    SHashNode *pPrev = NULL;
    SHashNode *pNode = self->ppBuckets[bucket];
    while (pNode && pNode->key != key) {
        pPrev = pNode;
        pNode = pNode->pNext;
    }
    if (!pNode) {
        return 0;
    }
    if (pPrev) {
        pPrev->pNext = pNode->pNext;
    } else {
        self->ppBuckets[bucket] = pNode->pNext;
    }
    return 1;
}
RE_REPLACE_SIG(0x004156b0, CHashTable_RemoveNodeByKey, "src/game/net_transport.cpp", "8b41085657");

// 0x00415720: thiscall (ECX = table, unused), bare RET (0x0041573C c3, M121b).
// 6a 08 + CALL malloc(0x005230f0): the 8-byte sweep cursor, {nBucketIndex = -1,
// pCurrentNode = NULL}. NOT TESTABLE (CRT heap side effect).
SHashTableIterator *__attribute__((thiscall)) CHashTable_Iterator_Create(CHashTable *self) {
    SHashTableIterator *pIter = (SHashTableIterator *)CRT_malloc(sizeof(SHashTableIterator));
    if (pIter) {
        pIter->nBucketIndex = -1;
        pIter->pCurrentNode = NULL;
    }
    return pIter;
}
RE_REPLACE_SIG(0x00415720, CHashTable_Iterator_Create, "src/game/net_transport.cpp", "6a08e8c9d9");

// 0x00415740: thiscall(iter) (stack arg = iter), RET 4 (0x00415777 c2 04 00,
// M121b). Advances the cursor: node->pNext when on a node, else scan bucket
// indices forward (from nBucketIndex+1) up to the last bucket. Returns the
// current node (NULL when exhausted).
SHashNode *__attribute__((thiscall)) CHashTable_Iterator_Next(CHashTable *self, SHashTableIterator *pIter) {
    if (pIter->pCurrentNode) {
        pIter->pCurrentNode = pIter->pCurrentNode->pNext;
    }
    while (!pIter->pCurrentNode && pIter->nBucketIndex < (int32_t)self->nBuckets - 1) {
        pIter->nBucketIndex++;
        pIter->pCurrentNode = self->ppBuckets[pIter->nBucketIndex];
    }
    return pIter->pCurrentNode;
}
RE_REPLACE_SIG(0x00415740, CHashTable_Iterator_Next, "src/game/net_transport.cpp", "8b54240456");

// ===========================================================================
// I70 chunk 3 (M122b_reply.txt, P122c): the DPID sender 0x00415010, the
// duplicate-ACK filter/ack-queuer 0x00415260, the ACK processor 0x00415520
// and the 0x10-node pool grow-alloc 0x00415780. FAST PATH (Argon whole-asm
// audit: STEP 2 issues none); gates in src/selftest/st_net_transport.cpp for
// 0x00415260/0x00415520/0x00415780. 0x00415010 cannot be self-tested (every
// path ends in ServiceSendQueuesAndTimeouts 0x00414bf0 -> DirectPlay), so per
// pack rule its asm was read IN FULL in decomp/strat_all.asm this session.
// ===========================================================================

// CRT heap views (modelmgr.cpp:43 keeps the same macro name/VA).
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)

// 0x00415780: thiscall ECX=pool, bare RET. Net_PoolAlloc16 - the 0x10-node
// grow variant of containers.h CFreeListPool_Alloc (containers.h:70-76): pop
// the free list at +0x00, else if nBlockCount != 0 malloc a
// nBlockCount*0x10 chunk (0x005230f0), push a 12-byte block descriptor
// {pChunk, pool, count} at the END of the owned-blocks CDynArray at +0x08
// (manual CRT_realloc + shift + copy, no 0x00409c40 call), thread every
// 0x10-spaced slot of the chunk into the free list, then pop and return the
// first. The dead `nCount - idx > 0` shift guard is the original's: idx is
// loaded from nCount and nothing changes it in between (reply FAST PATH,
// kept verbatim).
// FAST PATH (audit OK) + self-tested (st gate: pop chain + nBlockCount==0
// NULL; the grow path reaches CRT_malloc and is not exercised by the gate).
#undef Net_PoolAlloc16 // VA/JMP macro at line 4532 (48e0 call site, s.357)
void *__attribute__((thiscall)) Net_PoolAlloc16(CFreeListPool *self)
{
    if (self->pFreeHead != NULL) {
        void *pNode = self->pFreeHead;
        self->pFreeHead = *(void **)pNode;      // first dword = next link
        return pNode;
    }

    int32_t nGrow = self->nBlockCount;
    if (nGrow == 0) {
        return NULL;
    }

    struct {
        void          *pChunk;   // +0x00
        CFreeListPool *pPool;    // +0x04
        int32_t        nCount;   // +0x08
    } desc;
    desc.pPool = self;
    desc.nCount = nGrow;
    desc.pChunk = CRT_malloc((size_t)(nGrow << 4));   // 0x005230f0
    if (desc.pChunk == NULL) {
        return NULL;
    }

    CDynArray *pArr = self->pBlockArray;
    if (pArr == NULL) {
        return NULL;                                 // QUIRK: chunk leaks here
    }

    int32_t idx = pArr->nCount;
    int32_t cap = pArr->nCapacity;
    if (idx == cap) {
        int32_t nNewBytes = (pArr->nGrowBy + cap) * pArr->nElemSize;
        int32_t nOldBytes = cap * pArr->nElemSize;
        void *pNewData = CRT_realloc(pArr->pData, (size_t)nNewBytes);   // 0x005231c0
        if (pNewData == NULL) {
            return NULL;                             // QUIRK: chunk leaks here
        }
        pArr->pData = pNewData;
        pArr->nCapacity = cap + pArr->nGrowBy;
        if (pArr->bZeroInit != 0) {
            memset((uint8_t *)pNewData + nOldBytes, 0, (size_t)(nNewBytes - nOldBytes));
        }
    }

    int32_t nElem = pArr->nElemSize;
    uint8_t *pSlot = (uint8_t *)pArr->pData + idx * nElem;
    if (pArr->nCount - idx > 0) {                    // dead guard (see above)
        CRT_memmove(pSlot + nElem, pSlot, (size_t)((pArr->nCount - idx) * nElem)); // 0x00527ee0
    }
    memcpy(pSlot, &desc, (size_t)nElem);
    pArr->nCount++;

    // thread the fresh chunk's slots into the free list, then pop one:
    uint8_t *pCur = (uint8_t *)desc.pChunk;
    // A995d: both start from the E-0x4 slot = nGrow (00415872/76 on the loop path,
    // and 004158b3/87 when the 00415870 JLE skips the loop). The guard at 0041579f
    // is JZ, not JLE, so nGrow < 0 survives to here; then *pLast = pFreeHead writes
    // through (void *)nGrow - the original's fault, kept.
    void **pFirst = (void **)(intptr_t)nGrow;
    void **pLast  = (void **)(intptr_t)nGrow;
    for (int32_t i = 0; i < nGrow; i++) {
        if (i == 0) {
            pFirst = (void **)pCur;
        }
        if (i == nGrow - 1) {
            pLast = (void **)pCur;
        }
        uint8_t *pNext = pCur + 0x10;
        *(void **)pCur = pNext;
        pCur = pNext;
    }
    *pLast = self->pFreeHead;                        // NULL here (pop path taken)
    self->pFreeHead = pFirst;
    void *pResult = self->pFreeHead;
    self->pFreeHead = *(void **)pResult;
    return pResult;
}
RE_REPLACE_SIG(0x00415780, Net_PoolAlloc16, "src/game/net_transport.cpp", "83ec0c5355");

// 0x004158f0: thiscall ECX=pool, bare RET. CFreeListPool_Alloc_0x0C_HashNode - the
// 0x0c-node (SHashNode) grow variant of containers.h CFreeListPool_Alloc 0x004120c0:
// same shape as the Net_PoolAlloc16 body above with stride 0x0c and a 3-dword block
// desc {pChunk, pool, count} (digest M122 "same template", A122b2 audit OK). The
// 0x00415260 call site (s.371) keeps the VA/JMP macro.
// FAST PATH (audit OK) + self-tested (st gate: pop chain + nBlockCount==0 NULL; the
// grow path reaches CRT_malloc and is not exercised, same as the 5780 gate).
#undef CFreeListPool_Alloc_0x0C_HashNode // VA/JMP macro at line 5560 (5260 call site, s.371)
void *__attribute__((thiscall)) CFreeListPool_Alloc_0x0C_HashNode(CFreeListPool *self)
{
    if (self->pFreeHead != NULL) {
        void *pNode = self->pFreeHead;
        self->pFreeHead = *(void **)pNode;      // first dword = next link
        return pNode;
    }

    int32_t nGrow = self->nBlockCount;
    if (nGrow == 0) {
        return NULL;
    }

    struct {
        void          *pChunk;   // +0x00
        CFreeListPool *pPool;    // +0x04
        int32_t        nCount;   // +0x08
    } desc;
    desc.pPool = self;
    desc.nCount = nGrow;
    desc.pChunk = CRT_malloc((size_t)(nGrow * 0x0c));   // 0x005230f0
    if (desc.pChunk == NULL) {
        return NULL;
    }

    CDynArray *pArr = self->pBlockArray;
    if (pArr == NULL) {
        return NULL;                                 // QUIRK: chunk leaks here
    }

    int32_t idx = pArr->nCount;
    int32_t cap = pArr->nCapacity;
    if (idx == cap) {
        int32_t nNewBytes = (pArr->nGrowBy + cap) * pArr->nElemSize;
        int32_t nOldBytes = cap * pArr->nElemSize;
        void *pNewData = CRT_realloc(pArr->pData, (size_t)nNewBytes);   // 0x005231c0
        if (pNewData == NULL) {
            return NULL;                             // QUIRK: chunk leaks here
        }
        pArr->pData = pNewData;
        pArr->nCapacity = cap + pArr->nGrowBy;
        if (pArr->bZeroInit != 0) {
            memset((uint8_t *)pNewData + nOldBytes, 0, (size_t)(nNewBytes - nOldBytes));
        }
    }

    int32_t nElem = pArr->nElemSize;
    uint8_t *pSlot = (uint8_t *)pArr->pData + idx * nElem;
    if (pArr->nCount - idx > 0) {                    // dead guard (5780 twin)
        CRT_memmove(pSlot + nElem, pSlot, (size_t)((pArr->nCount - idx) * nElem)); // 0x00527ee0
    }
    memcpy(pSlot, &desc, (size_t)nElem);
    pArr->nCount++;

    // thread the fresh chunk's slots into the free list, then pop one:
    uint8_t *pCur = (uint8_t *)desc.pChunk;
    void **pFirst = (void **)(intptr_t)nGrow;        // reply verbatim: nGrow is the
    void **pLast  = (void **)(intptr_t)nGrow;        // node ptr if the loop is skipped
    for (int32_t i = 0; i < nGrow; i++) {            // nGrow != 0 here: both set
        if (i == 0) {
            pFirst = (void **)pCur;
        }
        if (i == nGrow - 1) {
            pLast = (void **)pCur;
        }
        uint8_t *pNext = pCur + 0x0c;
        *(void **)pCur = pNext;
        pCur = pNext;
    }
    *pLast = self->pFreeHead;                        // NULL here (pop path taken)
    self->pFreeHead = pFirst;
    void *pResult = self->pFreeHead;
    self->pFreeHead = *(void **)pResult;             // pop the first fresh node
    return pResult;
}
RE_REPLACE_SIG(0x004158f0, CFreeListPool_Alloc_0x0C_HashNode, "src/game/net_transport.cpp", "83ec0c5355");

// 0x00415a60: thiscall ECX=pool, stack {nCount}, RET 4 (c2 04 00 at 00415b77/b98/ba4).
// Net_PoolGrow20 - grow a 0x20-node pool WITHOUT popping: malloc nCount<<5
// (00415a6a SHL 0x5, CALL 0x005230f0 at 00415a75), push a {pChunk, pool} 2-dword desc
// onto the owned-blocks CDynArray at pool+0x08 (manual realloc CALL 0x005231c0 at
// 00415ab2 + REP STOSD/B zero-tail 00415ada..ec + shift CALL 0x00527ee0 at 00415b0c
// behind the dead count-idx guard (SUB EAX,EBP / JLE 00415b01, EAX always 0) +
// MOVSD desc copy 00415b24), then thread every 0x20-spaced slot into the free list
// (loop 00415b49..5f, LEA ECX,[EAX+0x20] 00415b55, MOV [EAX],ECX 00415b59), and link
// last->next = old pFreeHead / pFreeHead = first (00415b65..69). Returns 1; returns 0
// from 00415b9b (XOR EAX) on malloc / NULL-array / realloc failure - the chunk leaks
// on the array failures (quirk kept). When nCount <= 0 the loop is skipped (JLE
// 00415b3c) and 00415b7a..8a uses the COUNT ITSELF as the node pointer (writes to
// address `count`, pFreeHead = count): the original's guardless path, reproduced
// verbatim via the (void**)(intptr_t) seeds. READ IN FULL in Ghidra this session
// (not self-testable: the whole body is CRT_malloc/realloc - no CRT heap in the
// harness, precedent 0x00415720 s.369).
#undef Net_PoolGrow20 // VA/JMP macro at line 4534 (call site 5029, s.366)
int32_t __attribute__((thiscall)) Net_PoolGrow20(CFreeListPool *self, int32_t nCount)
{
    struct {
        void          *pChunk;   // [ESP+0x10] at 00415a7d
        CFreeListPool *pPool;    // [ESP+0x18] (E-0x4) at 00415a71
    } desc;
    desc.pPool = self;
    desc.pChunk = CRT_malloc((size_t)(nCount << 5));   // 00415a6a/70/75
    if (desc.pChunk == NULL) {
        return 0;                                      // 00415a83 JZ 00415b9b
    }

    CDynArray *pArr = self->pBlockArray;               // 00415a89 MOV EBX,[ESI+8]
    if (pArr == NULL) {
        return 0;                                      // 00415a8e QUIRK: chunk leaks
    }

    int32_t idx = pArr->nCount;                        // 00415a94 [EBX+4]
    int32_t cap = pArr->nCapacity;                     // 00415a97 [EBX+0xc]
    if (idx == cap) {
        int32_t nNewBytes = (pArr->nGrowBy + cap) * pArr->nElemSize; // 00415a9e..a8
        int32_t nOldBytes = cap * pArr->nElemSize;                   // 00415aab
        void *pNewData = CRT_realloc(pArr->pData, (size_t)nNewBytes); // 00415ab2
        if (pNewData == NULL) {
            return 0;                                  // 00415abe QUIRK: chunk leaks
        }
        pArr->pData = pNewData;                        // 00415ad1
        pArr->nCapacity = cap + pArr->nGrowBy;         // 00415ad3
        if (pArr->bZeroInit != 0) {                    // 00415acc TEST [EBX+0x14]
            memset((uint8_t *)pNewData + nOldBytes, 0, (size_t)(nNewBytes - nOldBytes));
        }
    }

    int32_t nElem = pArr->nElemSize;
    uint8_t *pSlot = (uint8_t *)pArr->pData + idx * nElem;          // 00415aee..f8
    if (pArr->nCount - idx > 0) {                                    // 00415b01 dead
        CRT_memmove(pSlot + nElem, pSlot, (size_t)((pArr->nCount - idx) * nElem)); // 00415b0c
    }
    memcpy(pSlot, &desc, (size_t)nElem);               // 00415b24 MOVSD.REP [ESP+0x10]
    pArr->nCount++;                                    // 00415b2d/35 [EBX+4]++

    // thread the chunk's 0x20-spaced slots into the free list (no pop this time):
    uint8_t *pCur = (uint8_t *)desc.pChunk;            // EAX = [ESP+0x10] 00415b1d
    void **pFirst = (void **)(intptr_t)nCount;         // 00415b7a: count IS the node
    void **pLast  = (void **)(intptr_t)nCount;         // pointer when nCount <= 0
    if (nCount > 0) {                                  // 00415b3c TEST/JLE
        for (int32_t i = 0; i < nCount; i++) {         // 00415b3e..5f (JL 00415b49)
            if (i == 0) {
                pFirst = (void **)pCur;                // 00415b4d MOV EDI,EAX
            }
            if (i == nCount - 1) {
                pLast = (void **)pCur;                 // 00415b53 MOV EBX,EAX (EBP=count-1)
            }
            uint8_t *pNext = pCur + 0x20;              // 00415b55 LEA [EAX+0x20]
            *(void **)pCur = pNext;                    // 00415b59 MOV [EAX],ECX
            pCur = pNext;
        }
    }
    *pLast = self->pFreeHead;                          // 00415b65..67 (b7e/86/88)
    self->pFreeHead = pFirst;                          // 00415b69 (b8a)
    return 1;                                          // 00415b6b MOV EAX,1
}
RE_REPLACE_SIG(0x00415a60, Net_PoolGrow20, "src/game/net_transport.cpp", "83ec088b44");

// new RE_FUNC macro for the 0x00415d50 body (canonical name, HOOKED at
// net_sync.cpp:3457 - the call goes through its installed JMP, s.357):
#define CNetSessionDesc_SetSessionName RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *, const char *), 0x00405c80)

// 0x00415d50: thiscall ECX=transport, stack {pGuidApp, sessionName, dwMaxPlayers,
// dwFlags, shortName, longName}, RET 0x18 (c2 18 00 at 00415dc5). Hosts a new
// session on an already-built transport: an 0x54 CNetSessionDesc lives on the
// stack (SUB ESP,0x54; LEA ECX,[ESP+4] = desc), Init CALLs 0x00405b50 (00415d5a),
// the 16-byte app GUID is copied blind to desc+0x18 (00415d5f..83 - the last
// dword's [ESP+0x2c] is AFTER the PUSH at 00415d82 shifted the frame), Set-
// SessionName CALLs 0x00405c80 (00415d87, RET 4), dwMaxPlayers -> +0x28 (00415d98)
// and dwFlags -> +0x04 (00415da0), then the LANDED CNetTransport_OpenDirectPlay-
// Session is CALLed (00415daf) with (&desc via LEA [ESP+0xc] 00415da6, bIsHost=1
// 00415daa, param5, param6) RET 0x10; the result is held in ESI across the
// FreeStrings CALL 0x00405c50 (00415db8) and returned. READ IN FULL in Ghidra
// this session; NOT self-testable: Open reaches the DirectPlay Open/GetCaps
// vtable slots (same reason 0x0040fcc0 itself has no gate). The short/long name
// types follow landed Open's params - here they are blind pushes (00415d94/9c).
int32_t __attribute__((thiscall)) CNetTransport_HostNewSession(
        CNetTransport *self, const GUID *pGuidApp, const char *sessionName,
        uint32_t dwMaxPlayers, uint32_t dwFlags,
        char *lpszShortName, char *lpszLongName)
{
    CNetSessionDesc desc;                                 // [ESP+4] (SUB ESP,0x54)
    CNetSessionDesc_Init(&desc);                          // 00415d5a
    desc.guidApplication = *pGuidApp;                     // 00415d5f..83 (+0x18, 16B)
    CNetSessionDesc_SetSessionName(&desc, sessionName);   // 00415d87
    desc.dwMaxPlayers = dwMaxPlayers;                     // 00415d98 (+0x28)
    desc.dwFlags = dwFlags;                               // 00415da0 (+0x04)
    int32_t result = CNetTransport_OpenDirectPlaySession( // 00415daf (landed, same TU)
            self, &desc, 1, lpszShortName, lpszLongName);
    CNetSessionDesc_FreeStrings(&desc);                   // 00415dba
    return result;                                        // ESI 00415db8/dbf
}
RE_REPLACE_SIG(0x00415d50, CNetTransport_HostNewSession, "src/game/net_transport.cpp", "83ec54568b");

// 0x00415f70: thiscall(a1, a2, a3), RET 0xC. Ctor: stores vtable 0x0053b670,
// pDP = NULL and the three args at +0x08/+0x0c/+0x10; returns this (EAX).
CDirectPlayLobby *__attribute__((thiscall)) CDirectPlayLobby_Ctor(CDirectPlayLobby *self, void *a1, void *a2, void *a3) {
    self->pKeepAliveParam = a1;
    self->vtbl = DPLOBBY_VTABLE;
    self->pDP = NULL;
    self->pHandlers = (SNetHandlerEntry *)a2;
    self->nHandlerCount = (int32_t)(intptr_t)a3;
    return self;
}
RE_REPLACE_SIG(0x00415f70, CDirectPlayLobby_Ctor, "src/game/net_transport.cpp", "8b5424088b");

// 0x00415fa0: thiscall(flags), RET 4. Scalar deleting dtor: set vtable, COM
// Release pDP (slot +0x08) when set, Mem_Free(self) when flags & 1; returns
// this. NOT TESTABLE (Mem_Free 0x00523220 + COM Release on the DP object).
void *__attribute__((thiscall)) CDirectPlayLobby_ScalarDeletingDtor(CDirectPlayLobby *self, uint32_t flags) {
    void *dp = self->pDP;
    self->vtbl = DPLOBBY_VTABLE;
    if (dp) {
        COM_Release(dp);
    }
    if (flags & 1) {
        Mem_Free(self);
    }
    return self;
}
RE_REPLACE_SIG(0x00415fa0, CDirectPlayLobby_ScalarDeletingDtor, "src/game/net_transport.cpp", "568bf18b46");

#ifdef STRAT_STANDALONE
// 0x00416d10 (asm 00416d10..0e01 THIS session): the DirectPlayEnumerateA
// callback, stdcall(pGuid, lpszName, a3, a4, pArr), RET 0x14 (0x00416e01);
// ALWAYS returns 1 (0x00416df8 MOV EAX,1 - the NULL/realloc-fail paths jump
// straight to the shared tail). a1: pGuid's 4 dwords copied to the local
// 0x50-record at E-0x50 (0x00416d1a..3e); a2: strncpy into record+0x10 with
// n=0x3f (CALL 0x00528220 at 0x00416d42) plus a forced NUL at record+0x4f
// (0x00416d53). a3/a4 never read. a5 = pArr; pArr == NULL -> return 1
// (0x00416d51/58). The append is the same grow idiom as 0x00416160/0x00416492
// (this TU): on nCount == nCapacity, CRT_realloc(+0x005231c0, 0x00416d7e) by
// nGrowBy elements, store pData/nCapacity, realloc failure -> return 1,
// bZeroInit zeroes the new tail (STOSD/STOSB 0x00416da0..b5). Dead guard at
// 0x00416dc6..dca (nCount is not yet incremented, SUB EAX,EBP is always 0).
// Element = REP MOVSD/MOVSB of nElemSize bytes from the stack record
// (0x00416de4..df0; guid+name are CONTIGUOUS E-0x50..E-0x1), then INC nCount.
static int32_t __attribute__((stdcall)) DP_EnumProviderCallback_416d10(
        const uint32_t *pGuid, const char *lpszName, const void *a3,
        const void *a4, CDynArray *pArr)
{
    (void)a3; (void)a4;                                 // 0x00416d10 reads only a1/a2/a5
    struct { uint32_t guid[4]; char name[0x40]; } rec;  // E-0x50..E-0x1
    rec.guid[0] = pGuid[0]; rec.guid[1] = pGuid[1];     // 0x00416d1a..2d
    rec.guid[2] = pGuid[2]; rec.guid[3] = pGuid[3];     // 0x00416d2a..3e
    CRT_strncpy(rec.name, lpszName, 0x3f);              // 0x00416d42
    rec.name[0x3f] = 0;                                 // 0x00416d53 byte [ESP+0x5f]
    if (pArr == NULL)
        return 1;                                       // 0x00416d58 -> 0x00416df5
    int32_t nCount = pArr->nCount;                      // EBP 0x00416d5e
    if (nCount == pArr->nCapacity) {                    // 0x00416d64/66
        int32_t nElem = pArr->nElemSize;                // 0x00416d68
        int32_t nGrow = pArr->nGrowBy;                  // 0x00416d6b
        int32_t nOldBytes = nElem * pArr->nCapacity;    // ESI 0x00416d6e..70
        int32_t nNewBytes = (pArr->nCapacity + nGrow) * nElem; // 0x00416d73..7a
        void *pNew = CRT_realloc(pArr->pData, (size_t)nNewBytes); // 0x00416d7e
        if (pNew == NULL)
            return 1;                                   // 0x00416d88/8a -> 0x00416df5
        pArr->pData = pNew;                             // 0x00416d99
        pArr->nCapacity = pArr->nCapacity + nGrow;      // 0x00416d8c..9b
        if (pArr->bZeroInit != 0)                       // 0x00416d94/9e
            memset((char *)pNew + nOldBytes, 0,
                   (size_t)(nNewBytes - nOldBytes));    // 0x00416da0..b5
    }
    uint8_t *pSlot = (uint8_t *)pArr->pData
                   + (size_t)nCount * pArr->nElemSize;  // 0x00416db7..c1
    if (pArr->nCount - nCount > 0)                      // dead guard 0x00416dc6..dca
        CRT_memmove(pSlot + pArr->nElemSize, pSlot,
                    (size_t)((pArr->nCount - nCount) * pArr->nElemSize)); // 0x00416dcc..dd5
    memcpy(pSlot, &rec, (size_t)pArr->nElemSize);       // 0x00416de4..df0
    pArr->nCount++;                                     // 0x00416df2
    return 1;                                           // 0x00416df8/0e01
}
#endif

// 0x00415fd0: cdecl, bare RET. Builds a 0x18 CDynArray (header + 4 x 0x50
// buffer, both CRT_malloc; elem 0x50, cap 4, growBy 2) and runs
// DirectPlayEnumerateA(callback 0x00416d10, arr) into it. NULL on any failure
// (frees what was allocated). NOT TESTABLE (CRT heap + DirectPlayEnumerateA).
CDynArray *CDirectPlayLobby_EnumerateServiceProviders(void) {
    CDynArray *arr = (CDynArray *)CRT_malloc(sizeof(CDynArray));
    if (!arr) {
        return NULL;
    }
    void *buf = CRT_malloc(0x140);                     // 4 x 0x50
    if (!buf) {
        Mem_Free(arr);
        return NULL;
    }
    arr->pData = buf;
    arr->nCount = 0;
    arr->nElemSize = 0x50;
    arr->nCapacity = 4;
    arr->nGrowBy = 2;
    arr->bZeroInit = 0;
    if (DP_DirectPlayEnumerateA(DP_ENUM_PROVIDER_CB_416d10, arr) != 0) {
        if (arr->pData) {
            Mem_Free(arr->pData);
        }
        Mem_Free(arr);
        return NULL;
    }
    return arr;
}
RE_REPLACE_SIG(0x00415fd0, CDirectPlayLobby_EnumerateServiceProviders, "src/game/net_transport.cpp", "566a18e818");

// 0x00416060: stdcall(arr), RET 4. NULL-safe count: arr ? arr->nCount : 0.
int32_t __stdcall CDynArray_GetCountSafe(CDynArray *arr) {
    return arr ? arr->nCount : 0;
}
RE_REPLACE_SIG(0x00416060, CDynArray_GetCountSafe, "src/game/net_transport.cpp", "8b44240485");

// 0x00416080: stdcall(arr, index, out), RET 0xC. Copies the 0x50-byte record
// at index to out; index < 0 selects the LAST element (unchecked against
// nCount - negative reads element nCount-1, 0 <= index < nCount copies,
// anything else returns 0). 0x14 dwords copied.
int32_t __stdcall DPProviderArray_CopyByIndex(CDynArray *arr, int32_t index, DPProviderRec *out) {
    uint8_t *p = NULL;
    if (arr) {
        if (index < 0) {
            p = (uint8_t *)arr->pData + (arr->nCount - 1) * arr->nElemSize;
        } else if (index < arr->nCount) {
            p = (uint8_t *)arr->pData + index * arr->nElemSize;
        }
    }
    if (!p) {
        return 0;
    }
    const uint32_t *src = (const uint32_t *)p;
    uint32_t *dst = (uint32_t *)out;
    for (int i = 0; i < 0x14; i++) {
        dst[i] = src[i];
    }
    return 1;
}
RE_REPLACE_SIG(0x00416080, DPProviderArray_CopyByIndex, "src/game/net_transport.cpp", "8b4424048b");

// 0x004160d0: stdcall(arr, name, out), RET 0xC. First record whose +0x10 name
// matches case-insensitively (CRT_stricmp 0x0052a470) is copied (0x14 dwords)
// to out, returns 1; else 0. NULL arr = no loop.
int32_t __stdcall DPProviderArray_FindByName(CDynArray *arr, const char *name, DPProviderRec *out) {
    int32_t count = arr ? arr->nCount : 0;
    for (int32_t i = 0; i < count; i++) {
        DPProviderRec *rec = (DPProviderRec *)((uint8_t *)arr->pData + i * arr->nElemSize);
        if (rec && CRT_stricmp(rec->name, name) == 0) {
            const uint32_t *src = (const uint32_t *)rec;
            uint32_t *dst = (uint32_t *)out;
            for (int j = 0; j < 0x14; j++) {
                dst[j] = src[j];
            }
            return 1;
        }
    }
    return 0;
}
RE_REPLACE_SIG(0x004160d0, DPProviderArray_FindByName, "src/game/net_transport.cpp", "535556578b");

// 0x00416160: thiscall(a1, a2, a3), RET 0xC. DirectPlayCreate(a1 as the GUID
// arg) -> temp DP interface, QueryInterface(IID 0x0053b950) into this->pDP,
// Release the temp. Every HRESULT is stored to g_LastDPlayError_5743fc (0x005743fc).
// On success: writes 0x28 into *a2/*a3 when non-NULL and calls vtable slot
// +0x38 with (that buffer, 0) / (that buffer, 1). Returns 1 iff pDP is set.
// NOT TESTABLE (DirectPlayCreate thunk 0x00537866 + COM calls).
int32_t __attribute__((thiscall)) CDirectPlayLobby_CreateDirectPlay3Instance(CDirectPlayLobby *self, void *a1, void *a2, void *a3) {
    void *dp = NULL;
    HRESULT hr;
    g_LastDPlayError_5743fc = 0;
    hr = DP_DirectPlayCreate(a1, &dp, NULL);
    g_LastDPlayError_5743fc = hr;
    if (hr == 0) {
        hr = COM_QueryInterface(dp, IID_DIRECTPLAY3A, &self->pDP);
        g_LastDPlayError_5743fc = hr;
        COM_Release(dp);
        if (hr == 0) {
            if (a2) {
                *(uint32_t *)a2 = 0x28;
                DP_CallSlot38(self->pDP, a2, 0);
            }
            if (a3) {
                *(uint32_t *)a3 = 0x28;
                DP_CallSlot38(self->pDP, a3, 1);
            }
        }
    }
    return hr == 0;
}
RE_REPLACE_SIG(0x00416160, CDirectPlayLobby_CreateDirectPlay3Instance, "src/game/net_transport.cpp", "56578bf98d");

// 0x00416200: thiscall(arr, name, a3, a4), RET 0x10. Scans the provider array;
// the first record whose +0x10 name matches (CRT_stricmp) calls
// CreateDirectPlay3Instance(record as the GUID arg, a3, a4); 0 if nothing
// matches. Gated in 136d (session 367) on NULL/count/miss arms only; the
// MATCH arm tail-calls 0x00416160 (DirectPlayCreate) and stays uncovered.
int32_t __attribute__((thiscall)) CDirectPlayLobby_InitializeProviderByName(CDirectPlayLobby *self, CDynArray *arr, const char *name, void *a3, void *a4) {
    if (!arr) {
        return 0;
    }
    int32_t count = arr->nCount;
    for (int32_t i = 0; i < count; i++) {
        DPProviderRec *rec = (DPProviderRec *)((uint8_t *)arr->pData + i * arr->nElemSize);
        if (rec && CRT_stricmp(rec->name, name) == 0) {
            return CDirectPlayLobby_CreateDirectPlay3Instance(self, rec, a3, a4);
        }
    }
    return 0;
}
RE_REPLACE_SIG(0x00416200, CDirectPlayLobby_InitializeProviderByName, "src/game/net_transport.cpp", "51538b5c24");

// ============================================================================
// P122b chunk (session 370): the 4 prepared M122_reply.txt functions
// 0x00416290, 0x004162b0, 0x00416590, 0x00416850. All four were called NOT
// TESTABLE at landing (COM Release / Mem_Free heap / transport dtor /
// CRT_qsort); each was still read as asm in that session with
// `tools/scripts/asm.py`, and the comments cite those addresses. The 136d
// audit (session 367) reversed three of the four: 0x00416290/0x004162b0/
// 0x00416850 now have gated differentials in src/selftest/
// st_net_transport.cpp (mock vtable / heap-self / unique-qsort-keys
// recipes); 0x00416590 stays ungated - it is listed with the skip reasons
// at the end of that file.
// Repo adaptations: containers.h CDynArray (its nElemSize, not the PREP's
// cbElem), the file-local CDirectPlayLobby from P122a, cursor.h COM_Release,
// this file's Mem_Free (0x00523220) and CRT_qsort (0x00528530) macros, and a
// direct call to the same-TU CNetTransport_Dtor body (0x0040f9f0, line 833).
// ============================================================================

// M127d-4: the two qsort comparators passed by 0x00416850, rebuilt (asm LAB_ labels;
// Ghidra made no functions: every reference is a PUSH imm). Array slots are POINTERS
// to the record (004168be / 0041704d MOV [EAX]) - sessions_301_350.md line 2664.

// 0x00417040: cdecl, RET 0; SUB ESP,0x20 + PUSH ESI/EDI, copies 16 bytes from
// (*e1)+0x08 (00417056-71, into the ESI buffer at [ESP+0x18]) and (*e2)+0x08
// (0041707a-93, into the EDI buffer at [ESP+0x8]), then
// REP CMPSB ES:EDI,ESI (0041709c); all 16 equal -> 0 (XOR EAX + JZ 004170a5),
// else SBB/SBB (004170a0-02) maps the CMPSB flags to CF ? -1 : +1.
// NOT HOOKED (M127d-4): check_hooks.py rule (a) rejects a hook at a LAB_ VA (no
// functions.tsv / extra_entries.tsv row; that TSV is owner-only, see RE_NOTES "Checker
// proposals"). qsort sites in this file call the C function by name; original code paths
// keep using the 1998 machine code, which this body reproduces.
// 136d FIX (session 367): the M127d-4 conclusion "result = sign(e2key - e1key)"
// was SIGN-FLIPPED. The differential gate RE_SELFTEST(0x00416850) (case 3,
// session 367) ran the 1998 qsort 0x00528530 (Ghidra THIS session: shortsort at
// 0x005286e0 = standard "comp(max, lo) > 0 -> max = lo", i.e. the smallest
// element first under the usual qsort convention) over 4 distinct keys: the
// original side orders ASCENDING, the old C++ ordered descending. So the 1998
// comparator returns negative for e1key < e2key, and this body now mirrors
// that; self-tested through the 0x00416850 gate (300 cases).
int __cdecl DPSessionCompare(const void *e1, const void *e2)
{
    const uint8_t *a = *(const uint8_t *const *)e1 + 0x08;   // 0041704d-53 (ESI buffer)
    const uint8_t *b = *(const uint8_t *const *)e2 + 0x08;   // 00417075-77 (EDI buffer)
    for (int i = 0; i < 16; i++) {                           // MOV ECX,0x10
        if (a[i] < b[i]) return -1;    // ascending: e1 before e2 (differential-verified)
        if (a[i] > b[i]) return 1;
    }
    return 0;                                              // 0041708e XOR + 0041709e JZ
}

// 0x004170b0: cdecl, RET 0; PUSH ESI/EBX. First compares the RECORD POINTERS themselves
// (004170b9-bd MOV ECX,[EDX]/MOV EAX,[ESI]/CMP): if the slots point to different
// records, return (e2rec - e1rec) (004170f9 SUB EAX,ECX). Only when both slots hold the
// same record pointer does it compare the byte strings at the SLOTS +0x08 (004170c2-0c5:
// ADD ESI,0x8 / LEA EAX,[EDX+0x8]) unsigned, two bytes per iteration: first byte equal
// and zero -> 0 (004170d2/004170ec); any mismatch -> CF?-1:+1 (004170f1-0f3, CMP DL=a
// byte vs BL=b byte); second byte equal (even zero) loops on (004170e8 TEST CL,CL/JNZ).
int __cdecl DPPlayerCompare(const void *e1, const void *e2)
{
    const uint8_t *r1 = *(const uint8_t *const *)e1;   // 004170b9 MOV ECX,[EDX]
    const uint8_t *r2 = *(const uint8_t *const *)e2;   // 004170bb MOV EAX,[ESI]
    if (r1 != r2)                                      // 004170bd-0bf CMP/JNZ
        return (int)((uintptr_t)r2 - (uintptr_t)r1);   // 004170f9 SUB EAX,ECX
    const uint8_t *p = (const uint8_t *)e1 + 0x08;     // 004170c5 LEA EAX,[EDX+0x8]
    const uint8_t *q = (const uint8_t *)e2 + 0x08;     // 004170c2 ADD ESI,0x8
    for (;;) {
        if (p[0] != q[0]) return (p[0] < q[0]) ? -1 : 1;  // 004170cc-d0/d4
        if (p[0] == 0) return 0;                          // 004170d2 TEST CL,CL -> 70ec
        if (p[1] != q[1]) return (p[1] < q[1]) ? -1 : 1;  // 004170dc-e0
        p += 2; q += 2;                                   // 004170e2-e5 (0 == p[1]
    }                                                     // loops on: TEST CL,CL 70ea)
}

// CNetHostTransport's vtable, stored by its scalar deleting dtor at 00416593
// (exe bytes read this session: c7 06 78 b6 53 00). The class derives from
// CNetTransport: 00416599 CALLs the CNetTransport destructor on the same self.

// One enumerated DirectPlay session (0x00416850): the first 0x50 bytes stay
// opaque here, +0x50 is the session's player CDynArray whose elements are
// 0x50 bytes each (004168e1 PUSH 0x50).
struct DPSessionRec {
    uint8_t   unk_00[0x50];  // +0x00
    CDynArray *players;      // +0x50
};
static_assert(sizeof(DPSessionRec) == 0x54, "DPSessionRec size must be 0x54");
static_assert(offsetof(DPSessionRec, players) == 0x50, "DPSessionRec::players offset");

// 0x00416290: thiscall(), bare RET (asm 00416290..a8 this session). Releases
// the IDirectPlay3A at this+0x04 through vtable slot +0x08 and NULLs the field;
// a NULL pDP skips both.
void __attribute__((thiscall)) CDirectPlayLobby_ReleaseDirectPlayInstance(CDirectPlayLobby *self) {
    if (self->pDP) {                    // 00416293 MOV EAX,[ESI+0x4] / 00416296 TEST EAX,EAX
        COM_Release(self->pDP);         // 0041629a MOV ECX,[EAX] / 0041629c PUSH EAX / 0041629d CALL [ECX+0x8]
        self->pDP = NULL;               // 004162a0 MOV dword ptr [ESI+0x4],0
    }
}
RE_REPLACE_SIG(0x00416290, CDirectPlayLobby_ReleaseDirectPlayInstance, "src/game/net_transport.cpp", "568bf18b46");

// 0x004162b0: stdcall(holder), RET 0x4 (asm 004162b0..dc this session). Frees
// the element buffer then the CDynArray header, then writes NULL through the
// holder on EVERY path - including when *holder was already NULL (004162ba
// JZ goes straight to 004162d4). Same free shape as CDynArray_Destroy 0x0040fbd0,
// but by holder pointer and always clearing it.
void __stdcall CDynArray_FreeAndNullPtr(CDynArray **holder) {
    CDynArray *arr = *holder;           // 004162b6 MOV ESI,[EDI]
    if (arr) {                          // 004162b8 TEST ESI,ESI / 004162ba JZ 0x004162d4
        if (arr->pData) {               // 004162bc MOV EAX,[ESI] / 004162c0 JZ 0x004162cb
            Mem_Free(arr->pData);       // 004162c3 CALL 0x00523220 / 004162c8 ADD ESP,4
        }
        Mem_Free(arr);                  // 004162cb PUSH ESI / 004162cc CALL 0x00523220 / 004162d1 ADD ESP,4
    }
    *holder = NULL;                     // 004162d4 MOV dword ptr [EDI],0
}
RE_REPLACE_SIG(0x004162b0, CDynArray_FreeAndNullPtr, "src/game/net_transport.cpp", "56578b7c24");

// 0x004162e0: thiscall ECX=lobby, stack {pGuidApp, sessionName, dwMaxPlayers,
// dwFlags, shortName, longName}, RET 0x18 (c2 18 00 at 00416571/0041657d).
// READ IN FULL in Ghidra this session (004162e0..00416582, 251 instructions);
// NOT self-testable (heap allocates + reaches DirectPlay through HostNewSession).
//  Mem_Alloc(0x18) (PUSH 0x18 004162e9) + CNetPacketDispatcher_Ctor (CALL
//  0x004077e0 004162fb, EAX=this); dispatcher NULL -> return 0 (00416310).
//  Mem_Alloc(0x454) (0041631e) -> CNetTransport_Ctor(self, [lobby+4], dis-
//  patcher, [lobby+8]) (pushes 00416337..39, CALL 0041633c), THEN store vtable
//  NETHOST_VTABLE 0x0053b678 over the base one (00416341 MOV [ESI],0x53b678) -
//  derived-object idiom, matches the dtor 0x00416590 storing it first.
//  nHandlerCount = [lobby+0x10] (0041635d): when != 0, bNeedsRebuild = 1 is
//  stored BEFORE the loop bound test (00416371, the JLE 0041637c still skips a
//  negative count) - QUIRK kept.
//  i-loop (00416386..0041652b, pSrcReg = [lobby+0x0c] + i*0x0c): search the
//  dispatcher array's pData for a matching uWireOpcode (004163a4..b8, stride
//  0x0c, match jumps back via 00416580).
//   FOUND: QUIRK dispatcher->pSortedTable = pArray->pData (004163cd). If that
//    pointer != NULL: old pHandlerObj -> virtual scalar deleting dtor flag 1
//    (MOV EDX,[ECX]; PUSH 1; CALL [EDX] 004163e0..e4); pSortedTable[foundIdx].
//    pHandlerObj = 0 (004163e6..ed); nSortedCount = pArray->nCount (004163f5..
//    04); clear pHandlerObj of every entry with the SAME pfnFactory (loop
//    0041640d..2f, bound re-read from +0x08). Then, guarded pArray != NULL &&
//    foundIdx < nCount (00416435..43, re-reads the array AFTER the dtor block),
//    overwrite pData[foundIdx] with the 0x0c lobby entry (MOVSD/MOVSB 0041645c/63).
//   NOT FOUND: inline append at the CDynArray end: realloc CALL 0x005231c0
//    (00416492); NULL array (0041646c) or realloc failure (0041649e) jump to
//    the SHARED fail path 0041655e; zero tail when bZeroInit (004164c6..cd);
//    dead shift guard (SUB EAX,EBP/JLE 004164e2); copy pSrcReg (00416501..08);
//    INC nCount (0041650a).
//  Finally HostNewSession with the 6 args re-pushed in order (00416535..52,
//  CALL 00416555): 0 -> virtual dtor(transport, 1) (PUSH 1 + CALL [EAX]
//  00416562..66) and return 0; else return the transport (00416574). When the
//  transport is NULL everything including the handler copy is skipped and NULL
//  returns (the dispatcher leaks in the original - QUIRK kept).
void *__attribute__((thiscall)) CDirectPlayLobby_CreateHostTransportSession(
        CDirectPlayLobby *self, const GUID *pGuidApp, const char *sessionName,
        uint32_t dwMaxPlayers, uint32_t dwFlags,
        char *lpszShortName, char *lpszLongName)
{
    void *pDispMem = Mem_Alloc(0x18);                       // 004162e9
    CNetPacketDispatcher *pDispatcher = NULL;               // 00416302/08
    if (pDispMem != NULL) {
        pDispatcher = CNetPacketDispatcher_Ctor(pDispMem);  // 004162fb
    }
    if (pDispatcher == NULL) {
        return NULL;                                        // 00416310 -> 00416312
    }

    void *pTransMem = Mem_Alloc(0x454);                     // 0041631e
    CNetTransport *pTransport = NULL;                       // [ESP+0x18] 00416347/4d
    if (pTransMem != NULL) {
        CNetTransport_Ctor((CNetTransport *)pTransMem,
                           (IDirectPlay3A_Re *)self->pDP, pDispatcher,
                           (uint32_t)(uintptr_t)self->pKeepAliveParam); // 00416331..3c
        *(void **)pTransMem = NETHOST_VTABLE;               // 00416341 (derived vtbl)
        pTransport = (CNetTransport *)pTransMem;
    }

    if (pTransport != NULL) {                               // 00416355
        int32_t nHandler = self->nHandlerCount;             // 0041635d
        if (nHandler != 0) {                                // 00416362 JZ 00416535
            SNetHandlerEntry *pSrcReg = self->pHandlers;    // 0041636c
            pDispatcher->bNeedsRebuild = 1;                 // 00416371 (QUIRK: before JLE)
            for (int32_t i = 0; i < nHandler; i++, pSrcReg++) { // 00416511..2b
                CDynArray *pArr = pDispatcher->pArray;      // 00416386
                int32_t nCount = (pArr != NULL) ? pArr->nCount : 0;                     // 0041638d
                SNetHandlerEntry *pData = (pArr != NULL)
                            ? (SNetHandlerEntry *)pArr->pData : NULL;                   // 0041639c

                int32_t foundIdx = -1;                      // 004163ba OR EDI,-1
                for (int32_t j = 0; j < nCount; j++) {      // 004163a0..b8
                    if (pData[j].uWireOpcode == pSrcReg->uWireOpcode) { // 004163aa
                        foundIdx = j;                       // 00416580 MOV EDI,EAX
                        break;
                    }
                }

                if (foundIdx >= 0) {                        // 004163bf JL -> append
                    pDispatcher->pSortedTable = pData;      // 004163cd QUIRK (unsorted)
                    if (pData != NULL) {                    // 004163d0 JZ 00416435
                        void *pOld = pData[foundIdx].pHandlerObj; // 004163d8
                        if (pOld != NULL) {                 // 004163de JZ 00416431
                            HandlerScalarDeletingDtorFn dtor =
                                **(HandlerScalarDeletingDtorFn **)pOld; // 004163e0 [obj]
                            dtor(pOld, 1);                  // 004163e2 PUSH 1; 004163e4
                            pDispatcher->pSortedTable[foundIdx].pHandlerObj = NULL; // 004163e6..ed
                            int32_t nCur = (pDispatcher->pArray != NULL)
                                         ? pDispatcher->pArray->nCount : 0;           // 004163f5..00
                            pDispatcher->nSortedCount = nCur;                         // 00416404
                            SNetHandlerEntry *pBase = pDispatcher->pSortedTable;
                            for (int32_t k = 0; k < pDispatcher->nSortedCount; k++) { // 0041640d..2f
                                if (pBase[k].pfnFactory == pBase[foundIdx].pfnFactory) { // 00416418
                                    pBase[k].pHandlerObj = NULL;                      // 0041641e
                                }
                            }
                        }
                    }
                    CDynArray *pCurArr = pDispatcher->pArray;          // 00416435 (re-read)
                    if (pCurArr != NULL && foundIdx < pCurArr->nCount) { // 0041643a/43
                        int32_t nElem = pCurArr->nElemSize;
                        memcpy((uint8_t *)pCurArr->pData + (size_t)foundIdx * nElem,
                               pSrcReg, (size_t)nElem);     // 0041645c MOVSD / 463 MOVSB
                    }
                } else {
                    if (pArr == NULL) {
                        goto fail_destroy;                  // 0041646c -> 0041655e
                    }
                    int32_t idx = pArr->nCount;             // 00416472
                    int32_t cap = pArr->nCapacity;          // 00416475
                    if (idx == cap) {
                        int32_t nNewBytes = (cap + pArr->nGrowBy) * pArr->nElemSize; // 0041647f..89
                        int32_t nOldBytes = cap * pArr->nElemSize;                   // 00416484
                        void *pNewData = CRT_realloc(pArr->pData, (size_t)nNewBytes); // 00416492
                        if (pNewData == NULL) {
                            goto fail_destroy;              // 0041649e -> 0041655e
                        }
                        pArr->pData = pNewData;             // 004164ac
                        pArr->nCapacity = cap + pArr->nGrowBy; // 004164ae
                        if (pArr->bZeroInit != 0) {         // 004164b1
                            memset((uint8_t *)pNewData + nOldBytes, 0,
                                   (size_t)(nNewBytes - nOldBytes)); // 004164c6..cd
                        }
                    }
                    int32_t nElem = pArr->nElemSize;
                    uint8_t *pDst = (uint8_t *)pArr->pData + (size_t)idx * nElem; // 004164cf..d9
                    if (pArr->nCount - idx > 0) {           // dead guard 004164e2
                        CRT_memmove(pDst + nElem, pDst,
                                   (size_t)((pArr->nCount - idx) * nElem)); // 004164ed
                    }
                    memcpy(pDst, pSrcReg, (size_t)nElem);   // 00416501..08
                    pArr->nCount++;                         // 0041650a
                }
            }
        }

        if (!CNetTransport_HostNewSession(pTransport, pGuidApp, sessionName,
                                          dwMaxPlayers, dwFlags,
                                          lpszShortName, lpszLongName)) { // 00416555
fail_destroy:
            HandlerScalarDeletingDtorFn dtor =
                **(HandlerScalarDeletingDtorFn **)pTransport; // 00416564 [transport]
            dtor(pTransport, 1);                            // 00416562 PUSH 1; 00416566
            return NULL;                                    // 00416568
        }
    }

    return pTransport;                                      // 00416574 MOV EAX,ESI
}
RE_REPLACE_SIG(0x004162e0, CDirectPlayLobby_CreateHostTransportSession, "src/game/net_transport.cpp", "83ec145355");

// 0x00416590: thiscall(flags), RET 0x4 (asm 00416590..b1 this session).
// CNetHostTransport scalar deleting dtor: stores the DERIVED vtable before
// running the base destructor (00416593), calls CNetTransport_Dtor 0x0040f9f0
// (00416599 CALL e8 52 94 ff ff -> 0x0040f9f0; the PREP cited this address, and
// the same-TU body at line 833 is called directly), frees self only when
// flags & 1 (0041659e TEST byte [ESP+0x8],1 -> 004165a5 PUSH ESI / 004165a6 CALL
// 0x00523220), and always returns self (004165ae MOV EAX,ESI).
CNetTransport *__attribute__((thiscall)) CNetHostTransport_ScalarDeletingDtor(CNetTransport *self,
                                                                             uint32_t flags)
{
    self->vtable = NETHOST_VTABLE;      // 00416593 MOV dword ptr [ESI],0x53b678
    CNetTransport_Dtor(self);           // 00416599 (thiscall, bare RET)
    if (flags & 1)
        Mem_Free(self);                 // 004165a6
    return self;                        // 004165ae MOV EAX,ESI
}
RE_REPLACE_SIG(0x00416590, CNetHostTransport_ScalarDeletingDtor, "src/game/net_transport.cpp", "568bf1c706");

// ============================================================================
// I70 chunk 5 (M122b_reply.txt, LAST function of M122+M122b). 0x004165c0 is
// under the pack's FAST PATH ("Argon audit OK"): the reply's body adapted to
// this file's types, NOT re-read in full. Callees verified THIS session with
// fnctx.py (RET 0x10, size 643, unique callee set):
//   Mem_Alloc 0x00523420 for the 8-byte list header (the reply's "Mem_Alloc" is
//   the wrong name - same trap as 62e0 s.372); CDynArray_Create 0x0040f900 at
//   0x004165f9 (digest:1630: fastcall ECX=4 elemSize, EDX=8 capacity plus
//   stack (8,0) - the session array holds DPSessionRec POINTERS, elem 4,
//   cf. the qsort PUSH 0x4 at 00416876); CNetSessionDesc_Init 0x00405b50,
//   CNetSessionDesc_SetPassword 0x00405cf0, CDPGameSessionInfo_ScalarDeleting-
//   Dtor 0x00417100, CDynArray_Destroy 0x0040fbd0, Mem_Free 0x00523220 (the
//   ONLY free in this function - the reply's "Mem_Free" wrong as well),
//   CRT_malloc 0x005230f0 (0x18 player-array header + 0x140 = 4*0x50 player
//   buffer) and CNetSessionDesc_FreeStrings 0x00405c50.
//   The two DirectPlay calls are vtable slots +0x34 EnumSessions (digest:1631:
//   the Ghidra C missed the tail pushes PUSH ESI=pList, PUSH EBX=0) and +0x30
//   EnumPlayers. Callback constants 0x00416e10/0x00416f30 from the reply.
//   Callers: 0x00418352 in the wizard worker 0x00418340 (PUSH 1 = bEnumPlayers,
//   RE_NOTES:16901) and 0x004186b0 in 0x00418660.
// NOT self-testable past the pDP == NULL guard: every other path allocates
// (no heap in this harness - the 0x0040f900/0x0040fbd0 header note of this
// file) and drives DirectPlay COM. Gate = the guard path only (entry store
// g_LastDPlayError_5743fc = 0 + NULL return; the .data compare covers the global).
// Runtime hint (digest:2701): Browse/Join Game screen lists sessions here.
// ============================================================================

struct SNetSessionList {                      // heap 0x08 via Mem_Alloc
    CDynArray *pArray;                        // +0x00 elements = DPSessionRec *
    int32_t    bOwnsElements;                 // +0x04 (1 -> elements freed)
};
static_assert(sizeof(SNetSessionList) == 0x08, "SNetSessionList size");
static_assert(offsetof(SNetSessionList, bOwnsElements) == 0x04, "SNetSessionList::bOwnsElements");

#define CNetSessionDesc_SetPassword RE_FUNC(void (__attribute__((thiscall)) *)(CNetSessionDesc *, const char *), 0x00405cf0) // RET 4; strdups the password into desc+0x34 (mpsetup.h: free at 0x00405cf5)
#define CDPGameSessionInfo_ScalarDeletingDtor RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint32_t), 0x00417100) // RET 4 (flags&1 -> free)
#define DP_ENUM_SESSIONS_CB_416e10  (RE_FUNC(void *, 0x00416e10)) // original "append session" EnumSessions callback
#ifdef STRAT_STANDALONE
// 0x00416f30 (asm 00416f30..07037 THIS session): the "append player"
// EnumPlayers callback, stdcall(dwId, pGate, pNames, a4, pArr), RET 0x14
// (0x00417037); ALWAYS returns 1 (0x0041702e; NULL pArr / realloc failure
// jump to the shared tail). Builds an 0x50 stack record E-0x50..E-1:
// +0 NEVER WRITTEN by the original (only the element copy at 0x00417016
// reads it - fixed 0 below per repo rule), +4 = dwId (0x00416f59; an
// earlier SETZ of pGate==0 to the same slot at 0x00416f4f is overwritten,
// dead), +8 = strncpy(pNames[2], 0x13) + NUL (0x00416f47/5d/6c),
// +0x1c = strncpy(pNames[3], 0x33) + NUL (0x00416f62/75/86); pNames = a3
// as char*-array at +8/+0xc. The append/grow block is the same shape as
// 0x00416d10 above (realloc 0x00416fb2, dead shift guard 0x00416ffc).
static int32_t __attribute__((stdcall)) DP_EnumPlayersCallback_416f30(
        uint32_t dwId, const void *pGate, const char *const *pNames,
        const void *a4, CDynArray *pArr)
{
    (void)pGate; (void)a4;                              // gate read dead; a4 unread
    struct { uint32_t r0; uint32_t dpid; char shortName[0x14];
             char longName[0x34]; } rec;                // E-0x50..E-0x1
    rec.r0 = 0;                                         // unwritten slot (see header)
    rec.dpid = dwId;                                    // 0x00416f59 (overwrites the
                                                        // dead 0x00416f4f flag)
    CRT_strncpy(rec.shortName, pNames[2], 0x13);        // 0x00416f47/57/5d
    rec.shortName[0x13] = 0;                            // 0x00416f6c byte [ESP+0x2b]
    CRT_strncpy(rec.longName, pNames[3], 0x33);         // 0x00416f62/71..75
    rec.longName[0x33] = 0;                             // 0x00416f86 byte [ESP+0x5f]
    if (pArr == NULL)
        return 1;                                       // 0x00416f84/8b -> 0x0041702b
    int32_t nCount = pArr->nCount;                      // EBX 0x00416f91
    if (nCount == pArr->nCapacity) {                    // 0x00416f97/99
        int32_t nElem = pArr->nElemSize;                // 0x00416f9b
        int32_t nGrow = pArr->nGrowBy;                  // 0x00416f9e
        int32_t nOldBytes = nElem * pArr->nCapacity;    // ESI 0x00416fa1..a3
        int32_t nNewBytes = (pArr->nCapacity + nGrow) * nElem; // 0x00416fa6..ab
        void *pNew = CRT_realloc(pArr->pData, (size_t)nNewBytes); // 0x00416fb2
        if (pNew == NULL)
            return 1;                                   // 0x00416fbc/be -> 0x0041702b
        pArr->pData = pNew;                             // 0x00416fc8
        pArr->nCapacity = pArr->nCapacity + nGrow;      // 0x00416fc0..cb
        if (pArr->bZeroInit != 0)                       // 0x00416fce..d3
            memset((char *)pNew + nOldBytes, 0,
                   (size_t)(nNewBytes - nOldBytes));    // 0x00416fd5..fea
    }
    uint8_t *pSlot = (uint8_t *)pArr->pData
                   + (size_t)nCount * pArr->nElemSize;  // 0x00416fec..ff7
    if (pArr->nCount - nCount > 0)                      // dead guard 0x00416ffc..0x00417000
        CRT_memmove(pSlot + pArr->nElemSize, pSlot,
                    (size_t)((pArr->nCount - nCount) * pArr->nElemSize)); // 0x00417002..0b
    memcpy(pSlot, &rec, (size_t)pArr->nElemSize);       // 0x0041701f..26 (record at ESI
                                                        // = E-0x50, 0x00417016)
    pArr->nCount++;                                     // 0x00417028
    return 1;                                           // 0x0041702e/37
}
#define DP_ENUM_PLAYERS_CB_416f30 ((void *)&DP_EnumPlayersCallback_416f30)
#else
#define DP_ENUM_PLAYERS_CB_416f30   (RE_FUNC(void *, 0x00416f30)) // original "append player" EnumPlayers callback
#endif

SNetSessionList *__attribute__((thiscall)) CDirectPlayLobby_EnumerateSessionsAndPlayers(
        CDirectPlayLobby *self, const GUID *pGuidApp, int32_t bEnumPlayers,
        const char *password, uint32_t dwFlags)
{
    g_LastDPlayError_5743fc = 0;
    if (self->pDP == NULL)
        return NULL;
    IDirectPlay3A_Re *pDP = (IDirectPlay3A_Re *)self->pDP;

    void *pListMem = Mem_Alloc(sizeof(SNetSessionList));
    SNetSessionList *pList = NULL;
    if (pListMem != NULL) {
        pList = (SNetSessionList *)pListMem;
        pList->pArray = CDynArray_Create(4, 8, 8, 0);   // 0x004165f9 ECX=4/EDX=8
        pList->bOwnsElements = 1;
    }
    if (pList == NULL)
        return NULL;

    CNetSessionDesc desc;                               // 0x54 local (SUB ESP,0x6c)
    CNetSessionDesc_Init(&desc);
    desc.guidApplication = *pGuidApp;                   // 16-byte filter
    CNetSessionDesc_SetPassword(&desc, password);

    HRESULT hr = pDP->lpVtbl->EnumSessions(             // 0x00416673..83, slot +0x34
            pDP, &desc, dwFlags, DP_ENUM_SESSIONS_CB_416e10, pList, 0);

    if (hr != 0) {
        if ((uint32_t)hr != 0x887700DCu)               // this DP error is not stored
            g_LastDPlayError_5743fc = hr;
        if (pList->bOwnsElements != 0) {
            CDynArray *pArr = pList->pArray;
            int32_t nCount = (pArr != NULL) ? pArr->nCount : 0;
            DPSessionRec **ppSessions =
                (pArr != NULL) ? (DPSessionRec **)pArr->pData : NULL;
            if (nCount > 0) {
                for (int32_t i = 0; i < nCount; i++)
                    if (ppSessions[i] != NULL)
                        CDPGameSessionInfo_ScalarDeletingDtor(ppSessions[i], 1);
            }
        }
        CDynArray_Destroy(pList->pArray);
        Mem_Free(pList);
        pList = NULL;
    }

    if (bEnumPlayers != 0 && pList != NULL) {
        int32_t nSessions = (pList->pArray != NULL) ? pList->pArray->nCount : 0;
        for (int32_t i = 0; i < nSessions; i++) {
            // Inlined CDynArray operator[], array re-read every iteration; the
            // i<0 wrap and both NULL-slot branches cannot be reached for
            // i in [0, nSessions) (nSessions is that count snapshot; same
            // compiler-guard shape as 0x00416850, s.368) - kept from the
            // reply's reading of the asm.
            CDynArray *pArr = pList->pArray;
            DPSessionRec **ppSlot;
            if (pArr == NULL) {
                ppSlot = NULL;
            } else if (i < 0) {
                ppSlot = (DPSessionRec **)((uint8_t *)pArr->pData +
                        (size_t)pArr->nElemSize * (uint32_t)(pArr->nCount - 1));
            } else if (i >= pArr->nCount) {
                ppSlot = NULL;
            } else {
                ppSlot = (DPSessionRec **)((uint8_t *)pArr->pData +
                        (size_t)pArr->nElemSize * (uint32_t)i);
            }
            DPSessionRec *pSession = *ppSlot;
            if (pSession == NULL)
                continue;

            // The records share the CNetSessionDesc shape below +0x50
            // (guidInstance +0x08); +0x50 is the player array (DPSessionRec).
            GUID guidInst = ((const CNetSessionDesc *)pSession)->guidInstance;

            g_LastDPlayError_5743fc = 0;
            CDynArray *pPlayerArr = (CDynArray *)CRT_malloc(0x18);
            if (pPlayerArr != NULL) {
                void *pBuf = CRT_malloc(0x140);         // 4 * 0x50 player records
                pPlayerArr->pData = pBuf;
                if (pBuf == NULL) {
                    Mem_Free(pPlayerArr);
                    pPlayerArr = NULL;
                } else {
                    pPlayerArr->nCount = 0;
                    pPlayerArr->nElemSize = 0x50;
                    pPlayerArr->nCapacity = 4;
                    pPlayerArr->nGrowBy = 2;
                    pPlayerArr->bZeroInit = 0;
                }
            }
            if (pPlayerArr != NULL) {
                HRESULT hrPlayers = pDP->lpVtbl->EnumPlayers(   // slot +0x30
                        pDP, &guidInst, DP_ENUM_PLAYERS_CB_416f30,
                        pPlayerArr, 0xa0);
                if (hrPlayers != 0) {
                    g_LastDPlayError_5743fc = hrPlayers;
                    if (pPlayerArr->pData != NULL)
                        Mem_Free(pPlayerArr->pData);
                    Mem_Free(pPlayerArr);
                    pPlayerArr = NULL;
                }
            }
            pSession->players = pPlayerArr;             // DPSessionRec +0x50
        }
    }

    CNetSessionDesc_FreeStrings(&desc);
    return pList;
}
RE_REPLACE_SIG(0x004165c0, CDirectPlayLobby_EnumerateSessionsAndPlayers, "src/game/net_transport.cpp", "83ec6c5355");

// 0x00416850: stdcall(holder, sortPlayers), RET 0x8 (asm 00416850..f5 this
// session). NULL holder returns (00416857 JZ 0x004168f2). *holder is re-read
// before every use (0041685f, 0041688f, 004168a2) and the count reads as
// (arr ? arr->nCount : 0) (00416865/0041686a, 00416895/0041689a,
// 004168cb/004168d0). Pass 1: qsort the session array itself with element size
// 4 - the slots hold POINTERS to DPSessionRec (00416876 PUSH 0x4, 004168be
// MOV EAX,[EAX] then 004168c4 MOV EAX,[EAX+0x50]). Pass 2 (arg2 != 0, read at
// 00416887 as [ESP+0x14] past the three pushes): for each of the nCount slots,
// skip a NULL record (004168c2 JZ 0x004168ed) and qsort its +0x50 player array
// with element size 0x50 (004168e1 PUSH 0x50). The slot address comes from
// 004168b6..bc (nElemSize * EDX + pData); the compiler's index guards at
// 004168ae/004168f8 produce a NULL slot that the original then dereferences at
// 004168be, unreachable for i < the EBX count snapshot taken at 00416895.
void __stdcall CDirectPlayLobby_SortEnumeratedSessionsAndPlayers(CDynArray **holder, int32_t sortPlayers) {
    if (!holder) {                                   // 00416857 / 00416859
        return;
    }
    CDynArray *arr = *holder;                        // 0041685f
    int32_t count = arr ? arr->nCount : 0;           // 00416865 / 0041686a
    if (count) {                                     // 0041686c
        CRT_qsort(arr ? arr->pData : NULL, count, 4, DPSessionCompare); // 00416870..0041687f
    }
    if (!sortPlayers) {                              // 00416887 / 0041688d
        return;
    }
    arr = *holder;                                   // 0041688f
    count = arr ? arr->nCount : 0;                   // 00416895 / 0041689a
    for (int32_t i = 0; i < count; i++) {            // 0041689c XOR ESI / 004168a0 JLE / 004168ee-004168f0
        arr = *holder;                               // 004168a2 (re-read every pass)
        uint8_t *slot = (uint8_t *)arr->pData + i * arr->nElemSize;   // 004168b6..bc
        DPSessionRec *s = *(DPSessionRec **)slot;    // 004168be MOV EAX,[EAX]
        if (!s) {                                    // 004168c0 / 004168c2
            continue;
        }
        CDynArray *pl = s->players;                  // 004168c4 MOV EAX,[EAX+0x50]
        int32_t n = pl ? pl->nCount : 0;             // 004168cb / 004168d0
        if (n) {                                     // 004168d2
            CRT_qsort(pl->pData, n, 0x50, DPPlayerCompare);           // 004168d6..004168e5
        }
    }
}
RE_REPLACE_SIG(0x00416850, CDirectPlayLobby_SortEnumeratedSessionsAndPlayers, "src/game/net_transport.cpp", "5356578b7c");
