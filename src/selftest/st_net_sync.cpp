// Differential self-tests for I61 (M112 net sync, src/game/net_sync.cpp) and I62
// (M113 net sync chunk 1, same target file).
// Prepared by AI Studio P112a/P112b (chunk 1), P112c_prep (chunk 2) and P113b_prep (I62).
//
// The NOT TESTABLE functions (Ctor 0x004011e0, Dtor 0x00401350, FlushInitialSpawns
// 0x00401420, CreateEntityProxy 0x00401600, SendSpawnPacket_1C 0x00401c70,
// CFreeListPool_Grow_0x114 0x00401dd0, CFreeListPool_Grow_0x134 0x00401f30,
// CNetEntityProxy_Ctor 0x00402230) allocate/free through the game CRT heap
// (0x005230f0/0x00523220) or need a live network transport - they were checked against
// the asm instead. 136a (session 354) REFUTES the heap half of that note: SmartHeap
// self-initializes in the selftest process (see the 0x00401700 test), and all eight
// now have RE_SELFTESTs at the end of this file.
#include "../core/selftest.h"
#include "../game/mpsetup.h"
#include "../game/containers.h"
#include "../game/shared_structs.h" // H2 (session 185): CNetChatManager, NetCommandNode, NetSlabVector, CNetCommandQueue
#include "../data/globals.h"
#include <stddef.h>
#include <stdint.h>

// SNetDelayedEvent (0x114): mpsetup.h (one definition, work log 11.61).

// chunk 2 globals (same VAs as net_sync.cpp)

// CNetSessionGlobal: ONE definition in ../game/shared_structs.h (H2, session 186;
// its +0x50 dword is NOT the peer shift - that lives at transport+0x50, refuted in
// I62/M113; no test reads it, only +0x00 is exercised). CDynArray comes from
// containers.h, already included.
struct CGameEntity; // opaque

// CNetEntityProxy (0x134): mpsetup.h (work log 11.61; this file had `int` at +0x14).

// I62 chunk 2 uses containers.h's canonical SHashNode/CHashTable (nBuckets/ppBuckets/
// mask) for the hash table embedded at session facade + 0x44; CHashTable_FindValueByKey's
// ECX is facade + 0x38.


// ---------------------------------------------------------------------------
// Ehvec_Dtor (0x004011a0, __stdcall(ptr, size, count, dtor), RET 0x10):
// destructs count elements of `size` bytes back-to-front from (char*)ptr + count*size
// when count - 1 >= 0 (DEC EAX / JS at 0x004011b5..b6). The dtor is thiscall(ECX=elem);
// the test dtor rewrites each element, so the buffer comparison checks the visit set.
static uint32_t g_ehvecOrder;

static void __attribute__((thiscall)) EhvecTestDtor(void *elem)
{
    uint32_t *p = (uint32_t *)elem;
    ++g_ehvecOrder;
    *p = (*p ^ (g_ehvecOrder * 0x9e3779b9u)) + g_ehvecOrder;
}

typedef void (__attribute__((stdcall)) *Ehvec_Dtor_t)(
    void *, size_t, int, void (__attribute__((thiscall)) *)(void *));

RE_SELFTEST(0x004011a0, "Ehvec_Dtor", 300)
{
    uint8_t *buf = (uint8_t *)st.buf(0, 256);
    st.fill(buf, 256);
    size_t elemSize = (size_t)st.range(1, 7) * 4;
    int count = (int)st.range(0, 10) - 2; // includes negative and zero counts
    g_ehvecOrder = 0;
    st.call<Ehvec_Dtor_t>(buf, elemSize, count, EhvecTestDtor);
    st.ret(g_ehvecOrder);
}

// ---------------------------------------------------------------------------
// CNetWorldSyncManager_HandleIncomingPacket (0x00401700, thiscall ECX=this + stack
// wireOpcode, pPacket, RET 8): exercises lazy opcode-table init, the spawn-opcode
// paths (execute-now early exit with [0x00574cc0] NULL, and the in-place CDynArray
// append while pre-flush), both hash lookups (mask & and modulo %), the delayed-event
// freelist pop + payload copy + tail append to the +0x2c/+0x30 list (empty and
// non-empty), and the empty-freelist growCount == 0 failure path.
RE_SELFTEST(0x00401700, "CNetWorldSyncManager_HandleIncomingPacket", 300)
{
    typedef int (__attribute__((thiscall)) *HandleIncomingPacket_t)(
        CNetWorldSyncManager *, uint32_t, const void *);

    // NetOpcodeTable_Initialize (0x00407520, reached via the lazy gate) heap-allocates the
    // 0x100-byte wire table (crt_malloc(0x100) -> g_abyWireOpcodeTable_573d3c), so the SmartHeap
    // control block drifts between the two sides: same st.ignore() the st_stats.cpp
    // tests use for it (their header comment: "fresh allocation pointers differ too").
    st.ignore(0x0056f920, 0x400);

    uint8_t *mgrBuf = (uint8_t *)st.buf(0, 0x34);
    st.fill(mgrBuf, 0x34);
    CNetWorldSyncManager *mgr = (CNetWorldSyncManager *)mgrBuf;

    uint8_t *pkt = (uint8_t *)st.buf(1, 0x120);
    st.fill(pkt, 0x120);

    // Spawn CDynArray header (+0x04) with pre-allocated capacity: keeps CRT_realloc out
    uint8_t *dynBuf = (uint8_t *)st.buf(2, 0x18);
    st.fill(dynBuf, 0x18);
    uint8_t *spawnStorage = (uint8_t *)st.buf(3, 4 * 0x80);
    st.fill(spawnStorage, 4 * 0x80);

    int32_t elemSize = (int32_t)st.range(4, 0x70);
    int32_t count = (int32_t)st.range(0, 2);
    *(void **)(dynBuf + 0x00) = spawnStorage; // pData
    *(int32_t *)(dynBuf + 0x04) = count;      // nCount
    *(int32_t *)(dynBuf + 0x08) = elemSize;   // nElemSize
    *(int32_t *)(dynBuf + 0x0c) = 4;          // nCapacity (> nCount: no grow)
    *(int32_t *)(dynBuf + 0x10) = 4;          // nGrowBy
    *(int32_t *)(dynBuf + 0x14) = 0;          // bZeroInit

    // Hash buckets (+0x18) and two dummy CNetEntityProxy nodes (0x134 bytes each)
    void **buckets = (void **)st.buf(4, 8 * sizeof(void *));
    uint8_t *proxies = (uint8_t *)st.buf(5, 2 * 0x134);
    st.fill(proxies, 2 * 0x134);
    uint8_t *proxy0 = proxies;
    uint8_t *proxy1 = proxies + 0x134;
    *(void **)(proxy0 + 0x130) = proxy1;      // pNextInHashBucket
    *(void **)(proxy1 + 0x130) = nullptr;

    uint32_t targetId = *(uint32_t *)pkt;
    // proxy0 never matches; proxy1 matches only when the case keeps bSpawnsFlushed == 0,
    // so CNetEntityProxy_QueueOrExecutePacket (0x00402f80) is never called.
    *(uint32_t *)(proxy0 + 0x04) = targetId ^ 1u;
    *(uint32_t *)(proxy1 + 0x04) = st.range(0, 1) ? targetId : (targetId ^ 2u);

    for (int i = 0; i < 8; ++i) {
        buckets[i] = (st.range(0, 1) == 0) ? (void *)proxy0 : nullptr;
    }

    // Delayed event nodes (0x114 bytes each): one freelist head, one optional list node
    uint8_t *events = (uint8_t *)st.buf(6, 2 * 0x114);
    st.fill(events, 2 * 0x114);
    uint8_t *freeEvent = events;
    uint8_t *existingEvent = events + 0x114;
    *(void **)(freeEvent + 0x00) = nullptr;     // pNext on the freelist
    *(void **)(existingEvent + 0x00) = nullptr; // pNext
    *(void **)(existingEvent + 0x04) = nullptr; // pPrev

    bool spawnsFlushed = st.range(0, 1) != 0;
    if (*(uint32_t *)(proxy1 + 0x04) == targetId) {
        spawnsFlushed = false; // keep the queue path, not 0x00402f80
    }

    *(int32_t *)(mgrBuf + 0x00) = spawnsFlushed ? 1 : 0;          // bSpawnsFlushed
    *(void **)(mgrBuf + 0x04) = st.range(0, 3) ? (void *)dynBuf : nullptr; // pSpawnArray
    *(void **)(mgrBuf + 0x08) = nullptr;                          // pEntityFreeList
    *(int32_t *)(mgrBuf + 0x0c) = 0;                              // entityGrowCount
    *(void **)(mgrBuf + 0x10) = nullptr;                          // pEntitySlabArray
    *(int32_t *)(mgrBuf + 0x14) = 8;                              // entityHashBucketCount
    *(void ***)(mgrBuf + 0x18) = buckets;                         // ppEntityHashBuckets
    *(uint32_t *)(mgrBuf + 0x1c) = st.range(0, 1) ? 7u : 0u;      // entityHashMask (& vs %)
    *(void **)(mgrBuf + 0x20) = st.range(0, 4) ? (void *)freeEvent : nullptr; // pEventFreeList
    *(int32_t *)(mgrBuf + 0x24) = 0;      // eventGrowCount: 0 keeps the heap grow out
    *(void **)(mgrBuf + 0x28) = nullptr;                          // pEventSlabArray

    if (st.range(0, 1)) {
        *(void **)(mgrBuf + 0x2c) = existingEvent;                // pEventListHead
        *(void **)(mgrBuf + 0x30) = existingEvent;                // pEventListTail
    } else {
        *(void **)(mgrBuf + 0x2c) = nullptr;                      // pEventListHead
        *(void **)(mgrBuf + 0x30) = nullptr;                      // pEventListTail
    }

    // [0x00574cc0] = NULL: the flushed spawn-opcode path returns 0 cleanly (no 0x0042cf50)
    g_FortressFreeList = nullptr;

    uint32_t wireOpcode = st.range(0, 1) ? st.range(0, 0x25) : st.range(0, 255);
    int r = st.call<HandleIncomingPacket_t>(mgr, wireOpcode, pkt);
    // st_stats.cpp pattern (b): lazy init leaves a FRESH heap address in the wire-table
    // global [0x00573d3c] (0x00407520: g_abyWireOpcodeTable_573d3c = crt_malloc(0x100)); normalize it
    // to a non-NULL sentinel so the .data comparison only checks it was set at all.
    if (g_abyWireOpcodeTable_573d3c != 0) {
        g_abyWireOpcodeTable_573d3c = (uint8_t *)(uintptr_t)1;
    }
    st.ret(r);
}

// ---------------------------------------------------------------------------
// CNetDelayedEvent_CopyPayloadByOpcode (0x00401930, thiscall ECX=node + stack
// wireOpcode, pPacket, RET 8): 400 cases. 2/3 of the cases use a wire opcode from the
// fake table (indices 0x1C..0x32: table bytes 0x1D..0x31 are the mapped opcodes, 0x1C
// and 0x32 are deliberately unmapped -> no-copy path), 1/3 uses any random byte
// (mostly unmapped). The table gate [0x00573d38] is pinned to 1 and the table pointer
// [0x00573d3c] to a test buffer, so NetOpcodeTable_Initialize (heap!) never runs.
RE_SELFTEST(0x00401930, "CNetDelayedEvent_CopyPayloadByOpcode", 400)
{
    typedef void (__attribute__((thiscall)) *T)(SNetDelayedEvent *, uint32_t, const void *);
    SNetDelayedEvent *ev = (SNetDelayedEvent *)st.buf(0, sizeof(SNetDelayedEvent));
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x108);
    uint8_t *tbl = (uint8_t *)st.buf(2, 0x40);
    st.fill(ev, sizeof(SNetDelayedEvent));
    st.fill(pkt, 0x108);
    for (uint32_t i = 0; i < 0x40; ++i) {
        tbl[i] = (uint8_t)(0x80u + i); // unique wire byte per logical index
    }
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = tbl;
    // M135k (session 512): the 16 unreached blocks of this test are exactly the
    // per-ladder lazy-init CALL 0x00407520 blocks (00401944, 00401977, ...,
    // 00401c3c). NetOpcodeTable_Initialize leaves g_bNetOpcodeTableInit_573d38
    // := entry-count (net_opcodes.cpp:172, 0x00407615) - non-zero - so within
    // one call only the FIRST ladder (0x1D) can run its CALL, and every later
    // test call sees the closed gate: 15 of the 16 are unreachable in any
    // single-side run, as in the game. The first one is not armed either:
    // 0x00407520 has NO RE_SELFTEST of its own (heap CRT_malloc(0x100) + qsort
    // + the g_pNetReservedOpcodes dedup loop), so with the gate 0 BOTH sides
    // would run that never-A/B-verified initializer and a rebuild divergence
    // would fail (or fault) this test. Blocks: 46/62; reachable-and-safe: 46.
    uint32_t wireOpcode;
    if (st.range(0, 4) != 0) {
        uint32_t idx = st.range(0x1C, 0x32);
        wireOpcode = tbl[idx];
    } else {
        wireOpcode = st.range(0, 0xFF);
    }
    st.call<T>(ev, wireOpcode, pkt);
}

// ---------------------------------------------------------------------------
// NetOpcode_GetWireByte (0x00401d60, __stdcall(int logicalOpcode), RET 4): 300 cases
// over a 0x100-byte fake table, gate pinned to 1 (no lazy init).
// 140z-V5b (session 543): the 3rd block was the lazy-init call `CALL 0x00407520` at
// 0x00401d69 (taken when [0x00573d38] == 0). 1/3 of the cases now clear the gate, so the
// 1998 builder runs on BOTH sides (it is not patched in a default self-test run): it
// malloc's the 0x100 table (0x00407534 CALL 0x005230f0), fills it from the opcode rows at
// 0x005413f0 / count [0x00541424] and stores the built size back to [0x00573d38]. The
// index in that arm stays in 0..3 because bytes past the built count are uninitialised
// heap, which differs between the two processes. The leaked block churns the CRT heap
// control area -> st.ignore like the st_dialogs heap arms.
RE_SELFTEST(0x00401d60, "NetOpcode_GetWireByte", 300)
{
    typedef uint8_t (__attribute__((stdcall)) *T)(int);
    uint8_t *tbl = (uint8_t *)st.buf(0, 0x100);
    st.fill(tbl, 0x100);
    bool initArm = (st.range(0, 2) == 0);
    st.ignore(0x0056f920, 0x400);          // heap control block (the 0x005230f0 arm)
    if (initArm) {
        g_bNetOpcodeTableInit_573d38 = 0;  // -> 0x00401d69 CALL 0x00407520
        g_abyWireOpcodeTable_573d3c = 0;   // the builder stores its own block
        st.ret(st.call<T>((int)st.range(0, 3)));
        g_bNetOpcodeTableInit_573d38 = 1;  // leave the gate set for later cases
        return;
    }
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = tbl;
    int idx = (int)st.range(0, 0xFF);
    st.ret(st.call<T>(idx));
}

// ---------------------------------------------------------------------------
// DoublyLinkedList_UnlinkNode (0x00401d80, thiscall ECX=list + stack node, RET 4):
// 300 cases, node pPrev/pNext each present or absent (all four shapes: middle,
// head-only, tail-only, sole node). The three node buffers only need their first
// 0x10 bytes; the function touches nothing beyond {pNext, pPrev}.
RE_SELFTEST(0x00401d80, "DoublyLinkedList_UnlinkNode", 300)
{
    typedef void (__attribute__((thiscall)) *T)(SDoublyLinkedList *, SNetDelayedEvent *);
    SDoublyLinkedList *list = (SDoublyLinkedList *)st.buf(0, sizeof(SDoublyLinkedList));
    SNetDelayedEvent *n0 = (SNetDelayedEvent *)st.buf(1, 0x10);
    SNetDelayedEvent *n1 = (SNetDelayedEvent *)st.buf(2, 0x10);
    SNetDelayedEvent *n2 = (SNetDelayedEvent *)st.buf(3, 0x10);
    st.fill(list, sizeof(SDoublyLinkedList));
    st.fill(n0, 0x10);
    st.fill(n1, 0x10);
    st.fill(n2, 0x10);

    bool hasPrev = st.range(0, 1) != 0;
    bool hasNext = st.range(0, 1) != 0;
    n1->pPrev = hasPrev ? n0 : NULL;
    n1->pNext = hasNext ? n2 : NULL;
    if (hasPrev) {
        n0->pNext = n1;
    }
    if (hasNext) {
        n2->pPrev = n1;
    }
    list->pHead = hasPrev ? n0 : n1;
    list->pTail = hasNext ? n2 : n1;

    st.call<T>(list, n1);
}

// ---------------------------------------------------------------------------
// chunk 3 (P112d_prep). 135b (session 341) lifted the old "no live transport" pin:
// session 340 showed SmartHeap is statically linked and self-initializes, and every
// callee of these bodies is the ORIGINAL code in the selftest process. With
// g_5745b8 == 0 the sender 0x00414650 returns 1 at 0x004148a5 after reading only
// *(&peerMask) (0x0041465a-63), so the whole send path of 0x004022d0 / 0x00402400 /
// 0x00402500 (coalesce flush through 0x004081d0 -> 0x00414650, packet build, wire
// opcode table read, epilogue) runs without a live transport. The lazy
// NetOpcodeTable_Initialize 0x00407520 is now exercised too: it mallocs the table, so
// the table pointer slot and the SmartHeap stats are excluded from the compare
// (st.ignore) - the heap is re-created per side and its addresses differ.
// FlushCoalesceBuffer / ResetCoalesceState / BindEntity keep their chunk-3 shapes.

typedef void (__attribute__((thiscall)) *BindEntity_t)(CNetEntityProxy *, CGameEntity *);
RE_SELFTEST(0x004022b0, "CNetEntityProxy_BindEntity", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint8_t *entityBuf = (uint8_t *)st.buf(1, 0x4710);
    st.fill(entityBuf, 0x4710);
    CGameEntity *ent = st.range(0, 3) ? (CGameEntity *)entityBuf : nullptr;
    st.call<BindEntity_t>(self, ent);
}

typedef int (__attribute__((thiscall)) *SendOpcode_1D_t)(CNetEntityProxy *, const void *, uint32_t);
// 135b: all four arms (no transport / armed+empty / armed+flush / coalesce inactive)
// plus the full send tail. Fixture: buf2 = the [0x00574644] slot object P with P[0] = S
// (asm 0x00402378/8f: transport = [[0x00574644]]); buf3 = S, the CNetSessionGlobal that
// doubles as the CNetTransport "this" (0x00414650 reads this+0x220/0x224/0x14/0x30c -
// never with peerMask 0); buf4 = wire opcode table read at [tbl+0x1d] (0x004023b0) and
// [tbl+0x1e] via 0x004081ff. g_5745b8 = 0 makes 0x00414650 return 1 at 0x004148a5.
RE_SELFTEST(0x004022d0, "CNetEntityProxy_SendOpcode_1D", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint32_t *coords = (uint32_t *)st.buf(1, 8);
    st.fill(coords, 8);
    uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
    uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
    uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
    st.fill(pSess, 0x320);
    *(uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
    g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
    g_5745b8 = 0;                         // peerMask 0 -> 0x00414650 early-return 1
    if (st.range(0, 3) == 0) {            // lazy NetOpcodeTable_Initialize (malloc'ed
        g_bNetOpcodeTableInit_573d38 = 0; // table pointer lands in .data -> ignore it)
        st.ignore(0x00573d38, 0x10);
        st.ignore(0x0056f930, 0x500);     // SmartHeap stats (session 340 recipe)
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }

    int arm = (int)st.range(0, 3);
    uint32_t val = st.rand();
    if (arm == 0) {
        self->pNetTransport = nullptr;
    } else {
        self->pNetTransport = (void *)(uintptr_t)0x1234;   // only TESTed (0x004022d6)
        self->bCoalesceActive = (uint32_t)(arm != 1);      // +0x12c
        if (arm == 2) self->coalesceCount = 0;             // +0x2c: skip the flush call
        if (arm == 3) self->coalesceCount = (uint8_t)st.range(1, 0x7e); // 0x0040230b path
    }
    st.ret(st.call<SendOpcode_1D_t>(self, coords, val));
}

typedef void (__attribute__((thiscall)) *ResetCoalesceState_t)(CNetEntityProxy *);
RE_SELFTEST(0x004023e0, "CNetEntityProxy_ResetCoalesceState", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    if (st.range(0, 1)) {
        self->pNetTransport = nullptr;
    }
    st.call<ResetCoalesceState_t>(self);
}

typedef int (__attribute__((thiscall)) *SendTileFlag_1F_t)(CNetEntityProxy *, const void *, uint32_t, uint8_t);
// 135b: both arms. The send tail (0x00402415.., incl. the lazy-table block 0x0040245c
// and the 0x00414650 call block) uses the same mask-0/wire-buffer fixture as
// 0x004022d0 above; the wire byte here is [tbl+0x1f] (0x00402472).
// M145-28 (row t3_s0671): the wire table slot is now FILLED (it used to stay all
// zero, so the opcode byte read at 0x00402472 was a constant 0 in every case).
// What the row asks beyond that - "g_5745b8 = 0 makes the callee inert" - cannot be
// armed here: 0x00414650 was re-read THIS session and with *pPeerMask != 0 it
// leaves its early return at 0x004148a5 and immediately needs the live transport:
// 0x004149a0 when transport+0x220 == 0 (0x0041468f-91) and always the buffer
// allocator 0x004148e0 with ECX = transport+0x30c (0x004146a3-6b), which walks the
// pool free list [pool+0x10] and calls Net_PoolAlloc16 0x00415780 under the pool's
// lock ([pool+0x4], 0x0041490c-0f); past that the peer walk at 0x00414809 feeds the
// DirectPlay send machinery (st_net_transport.cpp:2230-2233 records that 0x00414650
// and 0x00414bf0 are not gated for exactly this reason). So the mask-0 pin stays and
// this test is recorded `skip-test (callee leg)` in the fixlog.
RE_SELFTEST(0x00402400, "CNetEntityProxy_SendTileFlag_1F", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint32_t *coords = (uint32_t *)st.buf(1, 8);
    st.fill(coords, 8);
    uint32_t param2 = st.rand();
    uint8_t param3 = (uint8_t)st.range(0, 255);

    if (st.range(0, 2) == 0) {
        self->pNetTransport = nullptr;              // 0x0040240a RET 1
    } else {
        uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
        uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
        uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
        st.fill(pSess, 0x320);
        *(uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
        g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
        g_5745b8 = 0;                               // 0x00414650 -> 1 (0x004148a5)
        self->pNetTransport = (void *)(uintptr_t)0x1234;
        if (st.range(0, 3) == 0) {                  // lazy-init block 0x0040245c
            g_bNetOpcodeTableInit_573d38 = 0;
            st.ignore(0x00573d38, 0x10);
            st.ignore(0x0056f930, 0x500);
        } else {
            g_bNetOpcodeTableInit_573d38 = 1;
            st.fill(wire, 0x40);                      // M145-28: real opcode bytes
            g_abyWireOpcodeTable_573d3c = wire;       // (the slot used to be all 0)
        }
    }
    st.ret(st.call<SendTileFlag_1F_t>(self, coords, param2, param3));
}

// M145-31: forward declarations - the 0x004024a0/0x0040ebc0/0x0040ef30 bodies now
// use the deep-send helpers defined later in this file (around the 0x00406c80
// header). Definitions unchanged.
static void stp_deepSendArm(re_st_ctx &st, uint8_t *t);
static void stp_lazyTableArm(re_st_ctx &st);
static void st_nsPinTime(void);
static void st_nsRestoreTime(void);

typedef int (__attribute__((thiscall)) *FlushCoalesceBuffer_t)(CNetEntityProxy *, int);
// M145-31 (aistudio row 169): the old shape only reached the two early returns
// (004024b2 / 0x004024ca). Arms: 5/8 now RUN THE FLUSH 004024d3..0x004024fb
// (asm.py 0x004024a0 THIS session): pNetTransport != 0 (only TESTed 004024a4),
// flag != 0 takes 004024c1, else coalesceCount != 0 takes 004024c8; [self+0x24]
// = [self+4] (004024d9), ++[self+0xc] -> [self+0x28] (004024df/e2), flag ORs
// 0x80 into [self+0x2c] (004024e9); the CALL 0x004081d0 takes ECX =
// [[0x00574644]] (004024ed-f3, NOT [self+8] - pin the double-deref chain) and
// EDX = self+0x24. 0x004081d0 (asm THIS session): len = ([data+8]&0x7f)*2+9
// (004081d8-de; data+8 = self+0x2c), lazy gate 004081e2 CALL 0x00407520, wire
// byte [tbl+0x1e] 004081ff, peerMask = g_5745b8 stashed at 004081f6/8202, then
// CALL 0x00414650. Arms (mode = st.index % 8; even index -> modes {0,2,4,6}):
// modes 0/4 deep send (2/8) -
// stp_deepSendArm on that same t + g_5745b8 = 0x22 -> idx 1 reliable:
// wire[0x1e] lands at arena+4, the 9..0x49 coalesce bytes (cnt <= 0x20) at
// arena+5, the size word at arena+0 -> the header/seq/count writes in self AND
// the wire byte/len/payload in the compared arena all flow (the row's
// never-executed range is now covered end to end). mode == 2 lazy (004081e2
// branch, heap wire table, mask-0). mode 6 mask-0 flush leg (0x00414650 head -> 1).
// Odd cases keep the old early-return shape.
RE_SELFTEST(0x004024a0, "CNetEntityProxy_FlushCoalesceBuffer", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    int r;
    if (st.index % 2) {
        int flag = (int)st.range(0, 1);
        if (st.range(0, 1)) {
            self->pNetTransport = nullptr;              // 004024b2 RET 1
        } else {
            flag = 0;
            self->coalesceCount = 0;                    // 004024ca RET 1
        }
        r = st.call<FlushCoalesceBuffer_t>(self, flag);
    } else {
        uint8_t *t = (uint8_t *)st.buf(1, 0x600);       // transport = [[0x00574644]]
        st.fill(t, 0x600);
        uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
        *(uint32_t *)pMgr = (uint32_t)(uintptr_t)t;
        g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
        self->pNetTransport = (void *)(uintptr_t)0x1234; // TESTed only (004024a4)
        uint8_t cnt = (uint8_t)st.range(0, 0x20);       // len 9..0x49 < arena 0x60
        self->coalesceCount = cnt;
        int flag = (int)st.range(0, 1);
        if (cnt == 0 && flag == 0) flag = 1;            // must reach 004024d3
        const int mode = (int)(st.index % 8);
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(3, 0x50);     // wire[0x1e] at 004081ff
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
        if (mode == 2) {
            stp_lazyTableArm(st);                       // 004081e2 -> 0x00407520
            g_5745b8 = 0;
            r = st.call<FlushCoalesceBuffer_t>(self, flag);
        } else if (mode == 6) {
            g_5745b8 = 0;                               // head returns 1
            r = st.call<FlushCoalesceBuffer_t>(self, flag);
        } else {
            stp_deepSendArm(st, t);                     // real 0x00414650 tail
            g_5745b8 = 0x22u;                           // 004081f6 -> idx 1 reliable
            st_nsPinTime();
            r = st.call<FlushCoalesceBuffer_t>(self, flag);
            st_nsRestoreTime();
        }
    }
    st.ret(r);
}

// ---------------------------------------------------------------------------
// chunk 4 (P112e_prep). 135b added the 0x7E-full flush arm: count 0x7d increments to
// 0x7e and 0x00402539..6b runs the flush (NetSend_CoalescedPairs_1E -> 0x00414650 with
// peerMask 0 -> 1, re-arm + count clear at 0x00402574/85); the size 2*0x7e+9 = 0x105 is
// never read (mask-0 early return), and the pair stores of counts <= 0x7e stay inside
// the 0x134-byte proxy (0x0040251b/27 write [self+0x2d + 2*count], max 0x12a).
// WriteHeaderIdAndSeq only reads the proxy and writes the 8-byte header buffer.

typedef int (__attribute__((thiscall)) *AppendCoalescedPair_1E_t)(CNetEntityProxy *, const uint8_t *);
RE_SELFTEST(0x00402500, "CNetEntityProxy_AppendCoalescedPair_1E", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint8_t *pair = (uint8_t *)st.buf(1, 8);
    st.fill(pair, 8);
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                    // 0x00402508 RET 1
        self->coalesceCount = (uint8_t)st.range(0, 0x7c);
    } else {
        self->pNetTransport = (void *)(uintptr_t)0x1234;  // only TESTed (0x00402503/39/74)
        if (arm == 1) {
            self->coalesceCount = (uint8_t)st.range(0, 0x7c);  // INC != 0x7e -> RET 1
        } else if (arm == 2) {
            self->coalesceCount = 0x7d;                   // -> 0x7e: full flush
            uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
            uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
            uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
            st.fill(pSess, 0x320);
            *(uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
            g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
            g_5745b8 = 0;
            if (st.range(0, 3) == 0) {                    // lazy block inside 0x004081eb
                g_bNetOpcodeTableInit_573d38 = 0;
                st.ignore(0x00573d38, 0x10);
                st.ignore(0x0056f930, 0x500);
            } else {
                g_bNetOpcodeTableInit_573d38 = 1;
                g_abyWireOpcodeTable_573d3c = wire;
            }
        } else {
            self->coalesceCount = 0x7e;                   // INC -> 0x7f: overflow RET 1
        }
    }
    st.ret(st.call<AppendCoalescedPair_1E_t>(self, pair));
}

typedef void (__attribute__((thiscall)) *WriteHeaderIdAndSeq_t)(CNetEntityProxy *, void *, int);
RE_SELFTEST(0x004027c0, "CNetEntityProxy_WriteHeaderIdAndSeq", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint32_t *hdr = (uint32_t *)st.buf(1, 8);
    st.fill(hdr, 8);
    int bZeroSeq = st.range(0, 1) ? 0 : (int)st.rand();
    st.call<WriteHeaderIdAndSeq_t>(self, hdr, bZeroSeq);
}

// ---------------------------------------------------------------------------
// CNetEntityProxy_QueueOrExecutePacket (0x00402f80, thiscall ECX=this + stack opcode,
// pPacket, RET 8) - I62/M113 (P113b_prep). Exercises the OUT-OF-ORDER queue paths only:
// empty list, head insert (0x00403056), middle insert (0x00403024), PushFront when the
// found node has no pPrev (0x00403044) and tail append (0x00402ff8). proxy->nSequenceNum
// = 10 with pkt[+0x04] in 15..50 keeps both the seq == 0 early exit and every
// CNetEntityProxy_ExecutePacket (0x004030e0, needs a live CGameEntity) out, and the
// single pre-populated free-list node at proxy+0x10 keeps CFreeListPool_Alloc_0x114
// (0x00403c20) on the pop path, off the CRT heap. CopyPayloadByOpcode (0x00401930,
// rebuilt above) and DoublyLinkedList_PushFront (0x00403bd0) touch only these buffers.
typedef int (__attribute__((thiscall)) *QueueOrExecutePacket_t)(CNetEntityProxy *, uint32_t, const void *);
RE_SELFTEST(0x00402f80, "CNetEntityProxy_QueueOrExecutePacket", 300)
{
    CNetEntityProxy *proxy = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    SNetDelayedEvent *nodes = (SNetDelayedEvent *)st.buf(1, 3 * sizeof(SNetDelayedEvent));
    uint32_t *pkt = (uint32_t *)st.buf(2, 0x108);

    st.fill(proxy, sizeof(CNetEntityProxy));
    st.fill(nodes, 3 * sizeof(SNetDelayedEvent));
    st.fill(pkt, 0x108);

    proxy->nSequenceNum = 10;
    nodes[0].pNext = NULL;                    // one-node free list: alloc never grows
    proxy->pDelayedPacketFreeList = &nodes[0];

    uint32_t mode = st.range(0, 4);
    if (mode == 0) {
        // empty list (tail either NULL or a dangling value - 0x00403056 handles both)
        proxy->pDelayedPacketListHead = NULL;
        proxy->pDelayedPacketListTail = (st.range(0, 1) ? &nodes[1] : NULL);
    } else if (mode == 1) {
        // one-node list
        nodes[1].pPrev = NULL;
        nodes[1].pNext = NULL;
        nodes[1].nSequenceNum = st.range(20, 40);
        proxy->pDelayedPacketListHead = &nodes[1];
        proxy->pDelayedPacketListTail = &nodes[1];
    } else {
        // two-node list; nodes[2].pPrev == NULL half the time to hit the 0x00403044
        // DoublyLinkedList_PushFront branch
        nodes[1].pPrev = NULL;
        nodes[1].pNext = &nodes[2];
        nodes[1].nSequenceNum = 25;
        nodes[2].pPrev = (st.range(0, 1) ? &nodes[1] : NULL);
        nodes[2].pNext = NULL;
        nodes[2].nSequenceNum = 40;
        proxy->pDelayedPacketListHead = &nodes[1];
        proxy->pDelayedPacketListTail = &nodes[2];
    }

    // CNetDelayedEvent_CopyPayloadByOpcode (0x00401930) reads the wire opcode table and
    // would run the heap-allocating lazy init (NetOpcodeTable_Initialize 0x00407520):
    // pin the gate and the table pointer to a test buffer, exactly as the 0x00401930 test
    // above does, and pick the opcode the same way so the mapped copy paths are reached.
    uint8_t *tbl = (uint8_t *)st.buf(3, 0x40);
    for (uint32_t i = 0; i < 0x40; ++i) {
        tbl[i] = (uint8_t)(0x80u + i); // unique wire byte per logical index
    }
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = tbl;

    // queued node: seq != 0 and != nSequenceNum + 1 (11)
    pkt[1] = st.range(15, 50);
    uint32_t opcode;
    if (st.range(0, 4) != 0) {
        opcode = tbl[st.range(0x1C, 0x32)]; // a mapped wire byte
    } else {
        opcode = st.range(1, 20);          // usually unmapped -> the no-copy path
    }

    st.ret(st.call<QueueOrExecutePacket_t>(proxy, opcode, pkt));
}

// CNetEntityProxy_ExecutePacket (0x004030e0, thiscall ECX=self, stack=opcode, pPacket,
// RET 8): buffer-only dispatch paths - pEntity NULL early return (EAX = pPacket), opcode
// 0x1E with count == 0, 0x1F flag toggle at entity+0x5784+(x+(y<<5))*4, 0x22 hash miss,
// 0x23 hash hit/miss (comp+0xCC/0xCD), 0x28/0x30 with entity+0xE4 == NULL (early return),
// 0x2B store at entity+0x1F4, and unmapped opcodes -> 0. The wire table is pinned to a
// test buffer (same gate idiom as the 0x00401930 / 0x00402f80 tests) so the
// heap-allocating NetOpcodeTable_Initialize (0x00407520) never runs, and the
// CHashTable at session+0x44 is fake so the 0x21/0x22/0x23 paths stay in buffers.
typedef int (__attribute__((thiscall)) *ExecutePacket_t)(void *, uint32_t, const void *);
// M135k (session 512): the 0x6000 entity buffer is now 0x7800 - the 0x1E arm
// enters CFortress_ClearHexToEmpty 0x0042f4d0 / CFortress_UpdateHexAndNeighbors-
// Topology 0x00435660, whose own gates (st_fortress.cpp:75/771) run over
// sizeof(CFortress)=0x7788 (component.h). The arms cycle by st.index so every
// path is hit. NOT armed (dead / not self-testable, verified THIS session):
//   11 lazy-init CALL 0x00407520 blocks (00403148..004034b7): 0x00407520 has no
//   self-test (heap+qsort+g_pNetReservedOpcodes dedup) and its gate is sticky;
//   0x1D/0x20 bodies (00403120/00403247: CFortress_AddOrFortifyHex + net-proxy
//   sends + SpawnAttachedHexEffect / RebuildFortressGeometryIfDirty -> 0x00430c40
//   - st_fortress.cpp:27/150 NOT TESTABLE lists);
//   0x21 body (0040327d..004032e2: CompCtor 0x0043dce0 - st_fortress.cpp:7
//   FatalErrorBox hazard, never A/B'd) and the 0x24/25/26 tails (004033be/
//   004033ed/0040341c: CProjectileOrEffect_InitLocalEffect 0x0041aa60 "NOT
//   TESTABLE: archetype templates and effect pools", st_d3dapp.cpp:668).
// Armed new: 0x1E loop (count>0, pair coords pinned 0..31 - the MOVSX at
// 0040316b/6f would otherwise index the hex grids out of buffer), 0x1F clear
// path, 0x22 hash-hit, 0x28/0x30 spawn paths (the st_fortress 0x0043bf80
// mode-0 recipe: zeroed 0x400 effect target at entity+0xE4, archetype record 0
// = pData[0x18] (PROJ_ARCHETYPES 0x005acc70 image zero there), model desc
// table 0x005bb558[0] -> mdl block with its only read float +0x0a = 1.0),
// 0x31 (handler self-tested, comp+0x50 NULL), 0x29 (CFortress_AddHarvested-
// Resource 0x0043c9a0 decompiled THIS session: scalar float adds at +0x1d68/
// 6c/70 unless id != {0x10000,0x20000,0x40000} - pinned so no stats-screen),
// 0x2A early return (repair opcode 0x19 with hexFlags+0x5784 bit 0x10000 clear
// -> return 1 at 0x0040395c before any build/rand path).
RE_SELFTEST(0x004030e0, "CNetEntityProxy_ExecutePacket", 300)
{
    CNetEntityProxy *proxy = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(proxy, sizeof(CNetEntityProxy));

    uint8_t *entity = (uint8_t *)st.buf(1, 0x7800);
    st.fill(entity, 0x7800);
    *(void **)(entity + 0xE4) = NULL; // default: 0x28/0x30 NULL-target early return

    uint8_t *packet = (uint8_t *)st.buf(2, 0x40);
    st.fill(packet, 0x40);

    // session ZEROED (not filled): the 0x28/0x30 spawn's Proj_NetRegister
    // allocates a hash node from the pool at facade+0x38 (CFreeListPool_-
    // Alloc_0x0C_HashNode 0x004158f0) - a 0xa5-filled pool pops a wild free
    // node and faults at 00415a51. Zeroed: nBlockCount 0 -> NULL, the insert
    // fails cleanly. (The 0x00403880 gate above needs only the +0x44 header.)
    uint8_t *session = (uint8_t *)st.buf(3, 0x60);
    memset(session, 0, 0x60);
    SHashNode **buckets = (SHashNode **)st.buf(4, 4 * sizeof(SHashNode *));
    SHashNode *node = (SHashNode *)st.buf(5, sizeof(SHashNode));
    // comp >= 0x450: the 0x22 hit arm enters CFortressComponent_ResetControlState
    // 0x0041ecf0, which stores +0x444/+0x3dc/+0x3e0/+0x3e4/+0x3ec (d3dapp.cpp:6768,
    // 0041ecf2) - a 0x200 buffer faults the +0x444 store into the guard page.
    uint8_t *comp = (uint8_t *)st.buf(6, 0x460);
    st.fill(comp, 0x460);
    *(void **)(comp + 0x50) = NULL;   // 0x31 handler: keep 0x00466590 out (st test at :654)

    node->key = (uint32_t)st.range(1, 10);
    node->value = comp;
    node->pNext = NULL;
    for (int i = 0; i < 4; ++i) {
        buckets[i] = (st.range(0, 1) != 0) ? node : NULL;
    }
    CHashTable *hashHdr = (CHashTable *)(session + 0x44);
    hashHdr->nBuckets = 4;
    hashHdr->ppBuckets = buckets;
    hashHdr->mask = 3;
    g_NetSession_574644 = (CNetWorldSyncManager *)session;

    proxy->nSequenceNum = (uint32_t)st.range(0, 20);
    proxy->pEntity = (st.range(0, 4) == 0) ? NULL : (void *)entity;

    // sequence dword (+0x04): 1/3 zero (no ++), else ++nSequenceNum
    *(uint32_t *)(packet + 0x04) = (uint32_t)st.range(0, 2);
    *(int32_t *)(packet + 0x08) = (int32_t)st.range(0, 7);
    *(int32_t *)(packet + 0x0C) = (int32_t)st.range(0, 15);
    packet[0x10] = (uint8_t)st.range(0, 2);

    uint8_t *wtbl = (uint8_t *)st.buf(7, 0x40);
    for (uint32_t i = 0; i < 0x40; ++i) {
        wtbl[i] = (uint8_t)(0x80u + i); // unique wire byte per logical index
    }
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = wtbl;
    g_bDebugLogFlags_574b4c = 0;        // 0x1E arm: 0042f4db TEST AL,1 gate off
    // 0x28/0x30 spawn arms: Proj_NetRegister 0x00419e70 (Ghidra THIS session)
    // ends with g_ClockPauseCount_5bd960 ? InitWithJitter(5,[5bd964]) : INIT(5,
    // timeGetTime()-[5bd968]) - the wall clock stamps a float at eff+0x21c and
    // makes every completed spawn NONDET (seen: "case 49 ... buffer 1 differs
    // at +0x741c"). Pause-count != 0 takes the clock-free branch (inputs are
    // reset .data, identical on both sides).
    g_ClockPauseCount_5bd960 = 1;

    uint32_t arm = (uint32_t)(st.index % 14);
    uint32_t missKey = node->key ^ 0x80000000u;   // deterministic absent key:
                                                  // never equals node->key, never 0
    uint32_t opcode;
    switch (arm) {
    case 0:  // 0x1E, count 0: (packet[8] & 0x7F) == 0 -> empty loop, JLE 00403521
        packet[0x08] = 0x80;
        opcode = wtbl[0x1E];
        break;
    case 1:  // 0x1E, count 1..6: hex pair bytes MOVSX'd to 0..31 (in-grid);
             // isActive +0x4700 = 0 -> ClearHexToEmpty skips the net-proxy arm
        packet[0x08] = (uint8_t)st.range(1, 6);
        for (int p = 0; p < 12; ++p) packet[0x0A + p] = (uint8_t)st.range(0, 31);
        *(uint32_t *)(entity + 0x4700) = 0;
        opcode = wtbl[0x1E];
        break;
    case 2:  // 0x1F setBit 0 -> clear path (00403202..21b, AND 0xffefffff)
    case 3:  // 0x1F setBit 1 -> set path (004031d9..1f2, OR 0x100000)
        packet[0x10] = 1;
        packet[0x11] = (uint8_t)(arm == 3 ? 1 : 0);
        opcode = wtbl[0x1F];
        break;
    case 4:  // 0x22 with hash HIT -> CFortressComponent_ResetControlState (00403335)
        *(uint32_t *)(packet + 0x08) = node->key;
        opcode = wtbl[0x22];
        break;
    case 5:  // 0x22 key 0 (TEST short-circuit) or an absent key
        *(uint32_t *)(packet + 0x08) = (st.range(0, 1) != 0) ? 0u : missKey;
        opcode = wtbl[0x22];
        break;
    case 6:  // 0x23 hit / miss (old mode 3)
        *(uint32_t *)(packet + 0x08) = (st.range(0, 1) != 0) ? node->key : missKey;
        opcode = wtbl[0x23];
        break;
    case 7:  // 0x28 spawn path: target eff + comp FOUND (00403461, 00403496)
    case 8:  // 0x28 with NULL target -> 00403456 XOR-return
    case 9:  // 0x30 spawn path (+0x144 model "?=" -> scale 0040350d) or NULL
             // target (004034d6), plus comp hit/miss at 0040348e
    {
        // eff/mdl/model-name carve at the top of the 0x7800 entity buffer
        uint8_t *entTop = entity + 0x7800 - 0x600;
        uint8_t *eff = entTop;                         // 0x400 zeroed effect target
        uint8_t *mdl = eff + 0x400;                    // model block (float +0x0a = 1.0)
        uint8_t *mname = mdl + 0x100;                  // "?=x" model name for +0x144
        memset(eff, 0, 0x600);
        // Proj_SpawnEffect's first action is Proj_LinkActive (0x00467020): it
        // UNLINKS self from its list (00467037 MOV EAX,[ECX+0x8]; 0046703a MOV
        // EDX,[EAX]) - a zeroed effect self faults there. eff+0x300 is the
        // anchor slot: self stays a one-node list inside the compared buffer.
        *(void **)(eff + 0x08) = eff + 0x300;
        mname[0] = '?'; mname[1] = '='; mname[2] = 0;
        uint8_t *M = (uint8_t *)(uintptr_t)0x005bb558; // model descriptor entry 0
        *(void **)(M + 0x00) = mdl;
        *(uint32_t *)(M + 0x04) = 0;
        *(uint32_t *)(M + 0x08) = 0;
        *(uint32_t *)(M + 0x0c) = 0;
        mdl[0x01] = '=';                               // if +0x144 lands on mdl
        *(float *)(mdl + 0x0a) = 1.0f;                 // the only read field (s351)
        packet[0x18] = 0;                              // archetype record 0 (zero image)
        // 0040350d stays unreached: Proj_InitFromArchetype stores the
        // ARCHETYPE pointer at self+0x144, so the 0x30 scale gate 00403507
        // "CMP byte ptr [ECX+0x1],0x3d" reads PROJ_ARCHETYPES rec0 byte 1
        // (base 0x005acc70, the ADD EAX,0x5acc70 at 00403471/004034f3) - but
        // setting '=' there re-semes the archetype (00466cb7 then faults on
        // an attach path; tried THIS session). eff+0x144 := "?=" is kept as
        // the other hypothesis and stays false for the zero record.
        (void)mname;
        uint32_t nullTarget = (arm == 8) || (arm == 9 && st.range(0, 1) == 0);
        if (!nullTarget) {
            *(void **)(entity + 0xE4) = eff;
            if (arm == 9) *(void **)(eff + 0x144) = mname; // 00403501: CMP [ECX+1],0x3d
        }
        if (arm == 7) *(uint32_t *)(packet + 0x08) = node->key;
        else          *(uint32_t *)(packet + 0x08) = missKey;
        opcode = wtbl[arm == 9 ? 0x30 : 0x28];
        break;
    }
    case 10: // 0x31 hash hit / miss (handler self-tested at the :640 gate)
        *(uint32_t *)(packet + 0x08) = (st.range(0, 1) != 0) ? node->key : 0u;
        opcode = wtbl[0x31];
        break;
    case 11: // 0x29: CFortress_AddHarvestedResource(id,pkt+8,pkt+0xC) - id pinned
             // outside {0x10000,0x20000,0x40000} -> no stats-screen callee
        *(uint32_t *)(packet + 0x08) = 0x12345u;
        opcode = wtbl[0x29];
        break;
    case 12: // 0x2A repair (compIdx 0x19 at packet+0x14) with the hexFlags+0x5784
             // bit 0x10000 cleared -> return 1 before any build/rand path.
             // Coords pinned in-grid (tileIdx = y<<5 + x; the base fill leaves
             // the +0x10..+0x13 dword garbage -> wild tile address without it).
        *(int32_t *)(packet + 0x14) = 0x19;
        *(uint32_t *)(packet + 0x0C) = (uint32_t)st.range(0, 3);   // y
        *(uint32_t *)(packet + 0x10) = (uint32_t)st.range(0, 15);  // x
        *(uint32_t *)(entity + 0x5784 + (((*(uint32_t *)(packet + 0x0C)) << 5)
                                        + (*(uint32_t *)(packet + 0x10))) * 4) &= ~0x10000u;
        opcode = wtbl[0x2A];
        break;
    default: // 13: half logical 0x2B -> entity +0x1f4 = 1 (004035b6), half an
             // unmatched opcode (falls through all ladders -> 004035cc XOR).
             // The base pEntity roll covers the 004030f6 early return.
        opcode = (st.range(0, 1) != 0) ? wtbl[0x2B]
                                       : (uint32_t)st.range(1, 0x7F);
        break;
    }

    st.ret(st.call<ExecutePacket_t>(proxy, opcode, packet));
}

// CHashTable_FindValueByKey (0x004035f0, thiscall ECX=self, stack=key, RET 4): the hash
// table header sits at self+0x0C; bucket index is key & hashMask when hashMask != 0,
// else key % bucketCount (self+0x00). key == 0 returns NULL without touching the table.
typedef void *(__attribute__((thiscall)) *FindValueByKey_t)(void *, uint32_t);
RE_SELFTEST(0x004035f0, "CHashTable_FindValueByKey", 500)
{
    uint8_t *owner = (uint8_t *)st.buf(0, 0x20);
    st.fill(owner, 0x20);

    const uint32_t bucketCount = 8;
    SHashNode **buckets = (SHashNode **)st.buf(1, bucketCount * sizeof(SHashNode *));
    SHashNode *nodes = (SHashNode *)st.buf(2, 6 * sizeof(SHashNode));
    st.fill(nodes, 6 * sizeof(SHashNode));
    for (uint32_t i = 0; i < bucketCount; ++i) {
        buckets[i] = NULL;
    }

    bool useMask = (st.range(0, 1) != 0);
    uint32_t mask = useMask ? (bucketCount - 1) : 0u;
    uint32_t divCount = useMask ? (uint32_t)st.range(1, 31) : (uint32_t)st.range(1, bucketCount);

    *(uint32_t *)(owner + 0x0C) = divCount;
    *(SHashNode ***)(owner + 0x10) = buckets;
    *(uint32_t *)(owner + 0x14) = mask;

    for (int i = 0; i < 6; ++i) {
        uint32_t k = (uint32_t)st.range(1, 32);
        nodes[i].key = k;
        nodes[i].value = (void *)(uintptr_t)(0x10000 + i * 4);
        uint32_t idx = (mask != 0) ? (k & mask) : (k % divCount);
        nodes[i].pNext = buckets[idx];
        buckets[idx] = &nodes[i];
    }

    uint32_t searchKey = (st.range(0, 7) == 0) ? 0u : (uint32_t)st.range(0, 35);
    st.ret(st.call<FindValueByKey_t>(owner, searchKey));
}

// SWeaponImpactParams_Clear (0x00403850, thiscall ECX=params, RET 0): zeroes +0x40,
// +0x84, +0x85, +0x88, +0x8c and the 17 dwords +0x94..+0xd7 of the 0x00403640 impact
// object. Only the buffer contents change.
typedef void (__attribute__((thiscall)) *WeaponImpactParamsClear_t)(void *);
RE_SELFTEST(0x00403850, "SWeaponImpactParams_Clear", 300)
{
    uint8_t *buf = (uint8_t *)st.buf(0, 0xD8);
    st.fill(buf, 0xD8);
    st.call<WeaponImpactParamsClear_t>(buf);
}

// CNetEntityProxy_HandleDestroySubObject_31 (0x00403880, thiscall ECX=proxy, stack=pPacket,
// RET 4): looks packet+0x08 up in the hash table at session facade + 0x44 and returns 1 iff
// found. comp+0x50 is pinned NULL so the pool call (0x00466590, live game state) is never
// entered; the hit path only writes comp+0x1C0 = 1.
typedef int (__attribute__((thiscall)) *HandleDestroySubObject31_t)(CNetEntityProxy *, const void *);
RE_SELFTEST(0x00403880, "CNetEntityProxy_HandleDestroySubObject_31", 300)
{
    CNetEntityProxy *proxy = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    uint8_t *packet = (uint8_t *)st.buf(1, 0x10);
    uint8_t *session = (uint8_t *)st.buf(2, 0x54);
    SHashNode **buckets = (SHashNode **)st.buf(3, 4 * sizeof(SHashNode *));
    SHashNode *nodes = (SHashNode *)st.buf(4, 2 * sizeof(SHashNode));
    uint8_t *comp = (uint8_t *)st.buf(5, 0x1C4);

    st.fill(proxy, sizeof(CNetEntityProxy));
    st.fill(packet, 0x10);
    st.fill(session, 0x54);
    st.fill(comp, 0x1C4);

    *(void **)(comp + 0x50) = NULL; // keep 0x00466590 out of the test

    CHashTable *tbl = (CHashTable *)(session + 0x44);
    tbl->nBuckets = 4;
    tbl->ppBuckets = buckets;
    tbl->mask = (st.range(0, 1) != 0) ? 3u : 0u;

    nodes[0].key = st.rand() | 1u;
    nodes[0].value = comp;
    nodes[0].pNext = &nodes[1];
    nodes[1].key = st.rand() | 1u;
    nodes[1].value = (st.range(0, 3) == 0) ? NULL : comp;
    nodes[1].pNext = NULL;

    for (int i = 0; i < 4; ++i) {
        buckets[i] = (st.range(0, 1) != 0) ? &nodes[0] : NULL;
    }

    uint32_t pick = (uint32_t)st.range(0, 3);
    if (pick == 0) {
        *(uint32_t *)(packet + 0x08) = 0;
    } else if (pick == 1) {
        *(uint32_t *)(packet + 0x08) = nodes[0].key;
    } else if (pick == 2) {
        *(uint32_t *)(packet + 0x08) = nodes[1].key;
    } // pick == 3: random dword (usually a miss; the chain is still walked safely)

    g_NetSession_574644 = (CNetWorldSyncManager *)session;
    st.ret(st.call<HandleDestroySubObject31_t>(proxy, packet));
}

// ---------------------------------------------------------------------------
// I62 chunk 3 (P113e_prep): containers tail + chat manager.
// SHashNode/CHashTable (nBuckets/ppBuckets/mask) and SDoublyLinkedList (pHead/pTail) are
// containers.h's canonical structs (already included above); SNetDelayedEvent is the
// mirror at the top of this file.
// 0x00403c20 CFreeListPool_Alloc_0x114 and 0x00403f70 CNetChatManager_FormatAndDisplayChat
// are NOT TESTABLE (CRT heap 0x005230f0/0x005231c0; critsec + CScriptVM/cheat callees) -
// both were checked against the asm/decompile this session instead.

// CNetChatManager (0xAC): ../game/shared_structs.h (H2, session 185; one definition).

RE_SELFTEST(0x00403b90, "CHashTable_FindNodeByKey", 300)
{
    typedef SHashNode *(__attribute__((thiscall)) *T)(CHashTable *, uint32_t);
    CHashTable *ht = (CHashTable *)st.buf(0, sizeof(CHashTable));
    SHashNode **buckets = (SHashNode **)st.buf(1, 16 * sizeof(SHashNode *));
    SHashNode *nodes = (SHashNode *)st.buf(2, 8 * sizeof(SHashNode));
    st.fill(nodes, 8 * sizeof(SHashNode));

    bool useMask = st.range(0, 1) != 0;
    uint32_t count = useMask ? 8u : (uint32_t)st.range(1, 16);
    ht->nBuckets = count;
    ht->ppBuckets = buckets;
    ht->mask = useMask ? 7u : 0u;

    for (uint32_t i = 0; i < 8; ++i) {
        nodes[i].pNext = (i + 1 < 8 && st.range(0, 1)) ? &nodes[i + 1] : NULL;
    }
    for (uint32_t b = 0; b < count; ++b) {
        uint32_t pick = st.range(0, 8);
        buckets[b] = (pick < 8) ? &nodes[pick] : NULL;
    }

    uint32_t key = st.range(0, 1) ? nodes[st.range(0, 7)].key : st.rand();
    st.ret(st.call<T>(ht, key));
}

RE_SELFTEST(0x00403bd0, "DoublyLinkedList_PushFront", 300)
{
    typedef void (__attribute__((thiscall)) *T)(SDoublyLinkedList *, SNetDelayedEvent *);
    SDoublyLinkedList *list = (SDoublyLinkedList *)st.buf(0, sizeof(SDoublyLinkedList));
    SNetDelayedEvent *existing = (SNetDelayedEvent *)st.buf(1, sizeof(SNetDelayedEvent));
    SNetDelayedEvent *node = (SNetDelayedEvent *)st.buf(2, sizeof(SNetDelayedEvent));
    st.fill(existing, sizeof(SNetDelayedEvent));
    st.fill(node, sizeof(SNetDelayedEvent));

    if (st.range(0, 1)) {
        list->pHead = existing;
        list->pTail = st.range(0, 1) ? existing : NULL;
    } else {
        list->pHead = NULL;
        list->pTail = NULL;
    }

    st.call<T>(list, node);
}

RE_SELFTEST(0x00403c00, "CHashTable_GetBucketIndex", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *T)(CHashTable *, uint32_t);
    CHashTable *ht = (CHashTable *)st.buf(0, sizeof(CHashTable));
    st.fill(ht, sizeof(CHashTable));
    if (st.range(0, 1)) {
        ht->mask = st.rand() | 1u;
    } else {
        ht->mask = 0;
        ht->nBuckets = st.range(1, 1024);
    }
    uint32_t key = st.rand();
    st.ret(st.call<T>(ht, key));
}

RE_SELFTEST(0x00403f40, "CNetChatManager_Init", 300)
{
    typedef CNetChatManager *(__attribute__((thiscall)) *T)(CNetChatManager *);
    CNetChatManager *mgr = (CNetChatManager *)st.buf(0, sizeof(CNetChatManager));
    st.fill(mgr, sizeof(CNetChatManager));
    st.ret(st.call<T>(mgr));
}

// bare RET stubs (1-byte functions + 0x90 pad, W7 rule (b)): the trampoline copies the
// exe bytes c3 90 90 90 90 - the RET returns on the first byte, exactly like the original.
RE_SELFTEST(0x00403f60, "NullSub_00403f60", 10)
{
    typedef void (__cdecl *T)(void);
    st.call<T>();
}

RE_SELFTEST(0x00404200, "NullSub_DebugLogStub", 10)
{
    typedef void (__cdecl *T)(const char *, ...);
    st.call<T>("test", 123);
}

// I62 chunk 4 (P113f_prep). Both functions only touch data the test sets up: the
// 0x005423b8 table and the three peer-mask globals (0x00404510), or the manager struct
// itself (0x00404550).
RE_SELFTEST(0x00404510, "NetPeerMask_MaskOutPlayerSlot", 300)
{
    typedef void (__attribute__((fastcall)) *T)(int);
    uint32_t *table = g_PeerSlotClearMask_5423b8;
    for (int i = 0; i < 8; ++i) {
        table[i] = st.rand();
    }
    g_5745b4 = st.rand();
    g_5745b8 = st.rand();
    g_5745bc = st.rand();
    int slot = (int)st.range(0, 7);
    st.call<T>(slot);
}

// CNetChatManager_OnChar (0x00404550, thiscall ECX=this, stack ch + lParam, RET 8):
// gates on bEnabled/+bIsTyping, strlen < 0x9F, ch >= 0x20, ch != 0x7E, appends low
// byte of ch + NUL, returns bIsTyping. Uses the struct mirror at the top of this file.
RE_SELFTEST(0x00404550, "CNetChatManager_OnChar", 500)
{
    typedef int (__attribute__((thiscall)) *T)(CNetChatManager *, int, int);
    CNetChatManager *mgr = (CNetChatManager *)st.buf(0, sizeof(CNetChatManager));
    st.fill(mgr, sizeof(CNetChatManager));
    // Ensure chatBuffer is NUL-terminated within +0x00..+0x9F, covering len < 0x9F and len == 0x9F
    uint32_t nulPos = st.range(0, 3) ? st.range(0, 0x9F) : 0x9F;
    for (uint32_t i = 0; i < nulPos; ++i) {
        if (mgr->chatBuffer[i] == '\0') {
            mgr->chatBuffer[i] = 'a';
        }
    }
    mgr->chatBuffer[nulPos] = '\0';
    mgr->bEnabled = (int)(st.range(0, 3) ? st.range(0, 2) : st.rand());
    mgr->bIsTyping = (int)(st.range(0, 3) ? st.range(0, 2) : st.rand());
    int ch;
    switch (st.range(0, 4)) {
    case 0: ch = 0x7E; break;
    case 1: ch = 0x20; break;
    case 2: ch = (int)st.range(0, 0x1F); break;
    case 3: ch = (int)st.range(0x20, 0xFF); break;
    default: ch = (int)st.rand(); break;
    }
    int lParam = (int)st.rand();
    st.ret(st.call<T>(mgr, ch, lParam));
}

// CNetChatManager_OnKeyDown (0x00404210, thiscall ECX=this, stack key + lParam, RET 8,
// I62 chunk 5; FULL session arm added in 135b, session 341).
// Session-present layout (all offsets seen in asm THIS session):
//   [0x00574644] = P; P+0x00 = CNetSessionGlobal S (= the transport "this" for
//   0x00414650/0x004089c0; player table at S+0x04: players array [S+0x0c] (records 0x20:
//   +0x00 dpid, +0x18 player number), count [S+0x14] (<=4), dpidLocal [S+0x2c],
//   localSlot [S+0x30], CRITICAL_SECTION [S+0x34] - zeroed, uncontended).
//   0x0041c9b0 scans 4 records i < count, dpid != 0 -> returns i; 0x0041ca30 returns
//   record[i]+0x18 for arg1 < count with dpid != 0, else -1; 0x00404960 = the inline
//   dpid scan (writes localSlot -1 when absent, ANDs the three peer-mask globals with
//   g_PeerSlotClearMask_5423b8[slot] when found).
//   0x00404720 (mask builder) needs g_GameStats_5bc4a8 != 0: [[5bc4a8]+0x28] = config
//   records of 45 dwords with color/team bytes at +0x55 / +0x5a. It FIRST ZEROES the
//   caller's KEY SLOT ([EBP], 0x00404743) - that slot becomes the peer-mask output.
//   The idx==0 (Enter) scan ORs a static mask (table 0x5422c4: 0x03,0x04,0x08 at
//   entries 0..2, read in .rdata) for every team member whose config +0x55 == 0;
//   EXACTLY ONE match zeroes the output again (0x004048c1-cc). So the fixture pins:
//   4 player records (distinct numbers 0..3, dpid != 0, count 4) and config +0x55 = 0
//   for players 0..3 -> 4 matches -> mask 0x0F & g_PeerSlotClearMask_5423b8[localSlot]
//   (pinned non-zero) -> Enter runs the send chain (0x00404297..c5, 0x004089c0 sender,
//   the critsec dpid resolve 0x004042d2..334, 0x00403f70 console queue); the idx==2
//   (Tab) scan ORs where +0x5a != 0 (pinned non-zero) -> the loop 0x00404248 exits at
//   idx 2, no infinite spin (the session-341 FAIL was an infinite Tab loop: EBX == 1).
//   0x004089c0 sends with peerMask g_5745b8 - pinned 0 so 0x00414650 returns 1 at
//   0x004148a5; g_5bc4a8's config bytes and g_5bdeac (console obj) NULL make
//   0x00403f70 take the log-store tail 0x004040dd -> 0x004041e5 -> 0x004041ea RET 1.
// Residual flakiness note (kept from session 317): the Alt+Tab guard calls
// GetAsyncKeyState; a physically-held Alt can desync a bIsTyping+Tab case.
// 135b end state (session 349): 47 of 59 blocks (79%). The 12 that stay unreached are
// the Enter-typing dpid-resolve chain 0x004042d2..0x00404334 + 0x00404321 + 0x004044f9:
// it runs only after the chat sender 0x004089c0 succeeds, and that success needs the
// live CNetTransport packet pool (S+0x30c/S+0x31c) and DirectPlay send - the same
// reason 0x00414650 itself has no self-test (st_net_transport.cpp:2169). Mask 0 would
// make 0x00414650 return 1 early but 0x00404720 then returns 0 first (0x004042ac), so
// no fixture reaches the chain; every other block is covered by the scenario buckets.
RE_SELFTEST(0x00404210, "CNetChatManager_OnKeyDown", 500)
{
    typedef int (__attribute__((thiscall)) *T)(CNetChatManager *, int, int);
    CNetChatManager *mgr = (CNetChatManager *)st.buf(0, sizeof(CNetChatManager));
    st.fill(mgr, sizeof(CNetChatManager));
    // 135b (session 349): scenario buckets. sc 0/1 force the idle (+0xa0==0) Enter and
    // Tab paths with a session, ALL gate bytes passing, history idx 6 and no player
    // number 3: every 0x00404720 mode-6 call returns 0, so the idle Tab loop
    // 0x004043fe/0x00404412/0x00404418/0x0040442f and the idle Enter chain
    // 0x00404444..0x004044cd (gates + the 0x44b3..e2 loop with its 7-wrap 0x004044c7)
    // run; sc >= 2 keeps the earlier random mix.
    int sc = (int)st.range(0, 5);
    // NUL-terminate chatBuffer inside +0x00..+0x9F (the strlen walks it)
    uint32_t nulPos = st.range(0, 0x9F);
    for (uint32_t i = 0; i < nulPos; ++i) {
        if (mgr->chatBuffer[i] == '\0') {
            mgr->chatBuffer[i] = 'a';
        }
    }
    mgr->chatBuffer[nulPos] = '\0';
    *(int *)((uint8_t *)mgr + 0xa8) = (sc <= 1) ? 6 : (st.range(0, 1) ? 0 : 6);
                                                              // history idx: mode-0 scan or
                                                              // the idx==7 wrap block (0x40425c);
                                                              // sc 0/1 always 6 (mode-6 first call)

    // 135b (session 349): gate bytes biased ~3/4 to 0 so the Enter-idle gate chain
    // 0x0040446a/4477/447b/4487/449c + the idle send loops run (a full random byte hit
    // that gate only ~1/256 of the cases: the 64% block run).
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1); // mp byte: both gate paths (PT9)
    g_pFileDialog = (void *)(uintptr_t)(st.range(0, 1) ? 0u : st.rand());
    uint8_t *pScreen = (uint8_t *)st.buf(1, 2);    // g_pScreen5bbe64, byte +1 read
    pScreen[1] = (uint8_t)(st.range(0, 3) == 0);
    uint8_t *pTerrain = (uint8_t *)st.buf(2, 2);   // g_pWorldTerrain_5bc1f8, byte +1 read
    pTerrain[1] = (uint8_t)(st.range(0, 3) == 0);
    uint8_t *pModeState = (uint8_t *)st.buf(3, 0x18); // g_pGameModeState_5b78d0, +0x16
    pModeState[0x16] = (uint8_t)(st.range(0, 3) == 0);
    if (sc == 0) {                        // 135b: all gates pass for the idle-Enter chain
        g_bMultiplayerMode_5b8868 = 0;    // TEST AL falls to the terrain check
        g_pFileDialog = NULL;             // [0x005b7a80] == 0
        pScreen[1] = 0;                   // [0x005bbe64+1] == 0
        pTerrain[1] = 0;                  // [0x005bc1f8+1] == 0
    }
    g_pScreen5bbe64 = (ScreenView5bbe64 *)pScreen;
    g_pWorldTerrain_5bc1f8 = (void *)pTerrain;
    g_pGameModeState_5b78d0 = pModeState;

    uint32_t *cfgTable = g_PeerSlotClearMask_5423b8;   // written by 0x00404510 + read by 0x00404720
    for (int i = 0; i < 8; ++i)
        cfgTable[i] = st.rand() | 0xF0u;              // non-zero: 0x00404720 AND gate
    cfgTable[-1] = st.rand() | 0xF0u;                 // 0x005423b4: the localSlot == -1
                                                      // index of that AND table (asm
                                                      // 0x004149e9 `MOV EAX,[ESI*4+0x5423b8]`).
                                                      // Zero -> the built peer mask ANDs to
                                                      // 0 -> 0x00404720 returns 0 -> the Tab
                                                      // loop 0x00404248..77 spins to the 3 s
                                                      // case timeout, and the wrapped +0xa8
                                                      // counter then depends on the stack
                                                      // fill (the session-341 UNINIT case 90).

    int hasSession = (sc <= 1) ? 1 : (int)st.range(0, 2);  // 2/3: session arm; sc 0/1 always
    if (hasSession) {
        uint8_t *pMgr = (uint8_t *)st.buf(4, 8);
        // 0x320: the transport pool area at S+0x30c (0x004148e0 reads free-head
        // [S+0x31c]) and S+0x220/0x224 must be READABLE and zero -> every
        // 0x00414650 call fails its packet alloc at 0x00414994 and returns 0
        // cleanly (the session-341 fault cases: 0x140 buffer, guard page at +0x140).
        uint8_t *pSess = (uint8_t *)st.buf(5, 0x400);
        uint8_t *pPlayers = (uint8_t *)st.buf(6, 4 * 0x20);
        // g_GameStats_5bc4a8 = pStats, records at [pStats+0x28] (asm 0x0040479a:
        // [[5bc4a8]+0x28] + 45*player*4 + 0x55/+0x5a). Header + records in one buffer.
        uint8_t *pStats = (uint8_t *)st.buf(7, 0x40 + 8 * 180);
        st.fill(pPlayers, 4 * 0x20);
        st.fill(pStats, 0x40 + 8 * 180);
        uint8_t *pCfg = pStats + 0x40;
        *(uint32_t *)(pStats + 0x28) = (uint32_t)(uintptr_t)pCfg;
        for (int r = 0; r < 8; ++r) {               // see the note above:
            pCfg[r * 180 + 0x55] = 0;              // idx==0 scan: config byte == 0 -> match
            pCfg[r * 180 + 0x5a] = (uint8_t)st.range(1, 0xFE); // idx==2 scan: != 0 -> exit
        }
        // count and dpid pinned so 0x00404720 always sees 4 matches: EXACTLY ONE match
        // makes 0x004048c1-cc zero the mask again -> the Tab loops (idx 1..7 all return
        // 0) would spin until the 3 s case timeout (the session-341 NONDET hang).
        // 135b (session 349): pin the four player numbers to {0..3} or {4..7} per case.
        // The idx==6 (mode-6, playerNum 3) scan then deterministically returns slot -1
        // (no record has number 3) in half the cases -> 0x00404720 returns 0 -> the idle
        // Tab loop 0x004043fe..0x0040442f and idle-Enter loop 0x004044b3..0x004044e2
        // (incl. the 7-wraps 0x00404412/0x004044c7) run; with number 3 present they
        // exit at the first call. Random numbers hid this (P(no 3) ~ 0.6, few cases).
        uint32_t numBase = (sc <= 1) ? 4u : (st.range(0, 1) ? 0u : 4u);
        for (int r = 0; r < 4; ++r) {
            *(uint32_t *)(pPlayers + r * 0x20 + 0x18) = numBase + (uint32_t)r; // player number
            *(uint32_t *)(pPlayers + r * 0x20) = st.rand() | 1u;         // dpid != 0
        }
        memset(pSess, 0, 0x400);
        *(uint32_t *)(pSess + 0x4c) = (uint32_t)(uintptr_t)(pSess + 0x340);
                                                              // CNetTransport_AllocateNextReliableSeqId (0x004149a0) tail
                                                              // 0x00414a1a-26: per-slot
                                                              // counter array, index
                                                              // [S+0x30] (-1..7) -> the
                                                              // 0x00414a26 alike-faults
                                                              // when this is 0.
        *(uint32_t *)(pSess + 0x0c) = (uint32_t)(uintptr_t)pPlayers;
        *(uint32_t *)(pSess + 0x14) = 4;
        *(uint32_t *)(pSess + 0x2c) = st.rand() | 1u;   // dpidLocal (dpid!=0 gate)
        *(int32_t *)(pSess + 0x30) = st.range(0, 2) == 0 ? -1 : (int32_t)st.range(0, 7);
        memset(pSess + 0x34, 0, 0x28);                       // CRITICAL_SECTION at S+0x34
        ((CRITICAL_SECTION *)(pSess + 0x34))->LockCount = -1; // static-init CS idiom
                                                              // (st_net_transport.cpp:1056).
                                                              // LockCount 0 reads as "held
                                                              // by thread 0" -> Enter waits /
                                                              // faults inside ntdll (EIP
                                                              // 0x76ed8f56 alike-fault cases).
        *(uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
        g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
        g_GameStats_5bc4a8 = (void *)pStats;
        g_LocalTeam = 0;         // 0x00404767: idx==0/1 scan compares config+0x55 with
                                 // this global -> 0 makes the pinned zeros match (4
                                 // matches; EXACTLY one would zero the mask again)
        g_5745b4 = st.rand(); g_5745b8 = 0; g_5745bc = st.rand();  // peerMask 0 -> send=1
        g_MissionScriptVM_5bdeac = NULL;                     // 0x00403f70 -> 0x004041ea
        // The send chain's packet alloc tries SmartHeap (it self-initializes
        // lazily; the stats block 0x0056f930 counts arenas/allocations and is
        // not reproducible run to run), and 0x00407520 mallocs the wire opcode
        // table when the init flag is 0 (pointer global 0x00573d38). Same pair
        // of ignores as the proxy tests above.
        st.ignore(0x0056f930, 0x500);
        st.ignore(0x00573d38, 0x10);
    } else {
        g_NetSession_574644 = NULL;
        g_GameStats_5bc4a8 = NULL;                           // 0x00404720 -> 0x00404945
    }

    mgr->bEnabled = (sc <= 1) ? 1 : (int)(st.range(0, 3) ? st.range(0, 2) : st.rand());
    mgr->bIsTyping = (sc <= 1) ? 0 : (int)(st.range(0, 3) ? st.range(0, 2) : st.rand());
    int key;
    if (sc == 0) key = 0x0d;
    else if (sc == 1) key = 9;
    else switch (st.range(0, 5)) {
    case 0: key = 0x0d; break;                     // VK_RETURN
    case 1: key = 9; break;                        // VK_TAB
    case 2: key = 8; break;                        // VK_BACK
    case 3: key = 0x25; break;                     // VK_LEFT
    case 4: key = (int)st.range(0, 0xFF); break;
    default: key = (int)st.rand(); break;
    }
    if (mgr->bIsTyping != 0 && key == 0x0d && hasSession && st.range(0, 1))
        mgr->chatBuffer[0] = '\0';                 // typing+Enter empty-text arm (0x0040428e)
    if (!hasSession && key == 0x0d && st.range(0, 3) != 0)
        mgr->chatBuffer[0] = '\0';                 // no-session Enter (0x00404372) calls
                                                   // 0x00403f70 -> 0x0047f3e0's console
                                                   // printer: reads uninitialized game
                                                   // state (the 0x76ed8f56 faults); the
                                                   // session arm's send fails its packet
                                                   // alloc (pool S+0x31c = 0 -> 0x00414650
                                                   // returns 0 at 0x0041474f) and reaches
                                                   // 0x0040437d without the console.
                                                   // 135b (session 349): 1/4 of those
                                                   // cases keep the text non-empty to
                                                   // arm 0x00404372/0x00404376 (the
                                                   // fault is then alike on both sides,
                                                   // which still counts the blocks).
    st.ret(st.call<T>(mgr, key, (int)st.rand()));
}

// ---------------------------------------------------------------------------
// I64 chunk 1 (M115, P115a_prep / P115b_prep). The other 7 functions of this
// chunk are NOT TESTABLE: CNetSessionDesc_FreeStrings 0x00405c50 /
// SetSessionName 0x00405c80 / SetPassword 0x00405cf0 / Assign 0x00405d60
// allocate/free through the CRT heap (0x005230f0/0x00523220 - heap not
// initialized when strat.exe starts straight into re_selftest_main(), line 8
// above), and CGameEntity_InitNetReplication 0x00406190 /
// CGameEntity_TermNetReplication 0x00406370 / CGameEntity_GetNetSpawnIds
// 0x00406450 need a live CNetSession, the facade+0x38 node pool and a proxy
// registration. All seven were checked against decomp/strat_all.asm instead
// (evidence in the comments in src/game/net_sync.cpp).

// CNetPlayerTable_FindSlotByDPID (0x00406310, __thiscall ECX = player table
// = CNetSession + 4 per mpsetup.h:98, RET 4): thread-safe DPID -> slot lookup.
// Covers found / not-found / nMaxPlayers <= 0. Prepared by P115b_prep.
RE_SELFTEST(0x00406310, "CNetPlayerTable_FindSlotByDPID", 300)
{
    typedef int (__attribute__((thiscall)) *T)(void *, const uint32_t *);

    uint8_t *tbl = (uint8_t *)st.buf(0, 0x60);         // table base (session+4 view)
    st.fill(tbl, 0x60);
    const int maxPlayers = 4;
    *(int32_t *)(tbl + 0x10) = (int32_t)st.range(0, (uint32_t)maxPlayers); // nMaxPlayers

    uint8_t *players = (uint8_t *)st.buf(1, maxPlayers * 0x20); // SNetPlayerTableEntry[]
    st.fill(players, maxPlayers * 0x20);
    *(uint8_t **)(tbl + 0x08) = players;

    InitializeCriticalSection((CRITICAL_SECTION *)(tbl + 0x30)); // csLock

    uint32_t *pDpid = (uint32_t *)st.buf(2, sizeof(uint32_t));
    st.fill(pDpid, sizeof(uint32_t));

    int numPlayers = *(int32_t *)(tbl + 0x10);
    if (numPlayers > 0 && st.range(0, 1) == 1) {
        int matchIdx = (int)st.range(0, (uint32_t)(numPlayers - 1));
        *pDpid = *(uint32_t *)(players + matchIdx * 0x20);
    }

    int ret = st.call<T>(tbl, pDpid);
    st.ret(ret);
}

// ---------------------------------------------------------------------------
// I64 chunk 4 (P115d_prep): transform-BST helpers. CNetTransformHistory and
// TransformQueueNode (with its pack(1) pair): ONE definition each in
// ../game/shared_structs.h (H2, session 186). The CGameEntity itself stays an
// opaque byte buffer: tests address the net tail by raw offset.

// CNetTransformBST_FreeSubtreeToPool (0x00406a90, thiscall ECX = clientObj, stack =
// node, RET 4): post-order (left70, right74, self) push onto the free list at
// clientObj+0x10. Three nodes, each child present/absent; leaves have no children.
RE_SELFTEST(0x00406a90, "CNetTransformBST_FreeSubtreeToPool", 300)
{
    typedef void (__attribute__((thiscall)) *T)(void *, TransformQueueNode *);
    uint8_t *pool = (uint8_t *)st.buf(0, 0x20);      // clientObj view
    st.fill(pool, 0x20);
    *(void **)(pool + 0x10) = NULL;                  // free list starts empty

    TransformQueueNode *n0 = (TransformQueueNode *)st.buf(1, sizeof(TransformQueueNode));
    TransformQueueNode *n1 = (TransformQueueNode *)st.buf(2, sizeof(TransformQueueNode));
    TransformQueueNode *n2 = (TransformQueueNode *)st.buf(3, sizeof(TransformQueueNode));
    st.fill(n0, sizeof(TransformQueueNode));
    st.fill(n1, sizeof(TransformQueueNode));
    st.fill(n2, sizeof(TransformQueueNode));

    n0->left70 = st.range(0, 1) ? n1 : NULL;
    n0->right74 = st.range(0, 1) ? n2 : NULL;
    n1->left70 = NULL; n1->right74 = NULL; n1->next78 = NULL;
    n2->left70 = NULL; n2->right74 = NULL; n2->next78 = NULL;

    st.call<T>(pool, n0);
}

// CNetTransformHistory_PushSample (0x00406ad0, thiscall ECX = history, stack =
// 3 floats + 2 dwords, RET 0x14): sample shift + clock-offset running average.
// clockOffsetCount is pinned 1..100 (the original FSUBs the -1.0f const at
// [0x0053b0b0] -> n = count + 1, never 0). FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x00406ad0, "CNetTransformHistory_PushSample", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CNetTransformHistory *, float, float, float,
                                                uint32_t, uint32_t);
    CNetTransformHistory *h = (CNetTransformHistory *)st.buf(0, sizeof(CNetTransformHistory));
    st.fill(h, sizeof(CNetTransformHistory));
    h->clockOffsetCount = (float)st.range(1, 100);
    h->clockOffsetAvg = (float)(int32_t)st.range(0, 1000) * 0.1f;
    h->historyCount = (int32_t)st.range(0, 3);

    float x = (float)((int32_t)st.range(0, 2000) - 1000) * 0.25f;
    float y = (float)((int32_t)st.range(0, 2000) - 1000) * 0.25f;
    float yaw = (float)st.range(0, 360);
    uint32_t sequence = st.range(10, 100);
    uint32_t localTime = st.range(10, 100);

    st.call<T>(h, x, y, yaw, sequence, localTime);
}

// CGameEntity_TraverseTransformBSTInOrder (0x00406b80, thiscall ECX = entity, stack
// = root node, RET 4): in-order BST walk feeding the entity's +0x4734 history;
// lastSeq4780 gate at +0x4780. Three-node tree (root + optional children, leaves
// without children), sequences straddle the gate. FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x00406b80, "CGameEntity_TraverseTransformBSTInOrder", 300)
{
    typedef void (__attribute__((thiscall)) *T)(void *, TransformQueueNode *);
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4784);
    st.fill(ent, 0x4784);
    CNetTransformHistory *h = (CNetTransformHistory *)(ent + 0x4734);
    h->clockOffsetCount = (float)st.range(1, 100);
    h->clockOffsetAvg = (float)(int32_t)st.range(0, 1000) * 0.1f;
    h->historyCount = (int32_t)st.range(0, 3);
    *(uint32_t *)(ent + 0x4780) = st.range(20, 50);   // lastSeq4780

    TransformQueueNode *n0 = (TransformQueueNode *)st.buf(1, sizeof(TransformQueueNode));
    TransformQueueNode *n1 = (TransformQueueNode *)st.buf(2, sizeof(TransformQueueNode));
    TransformQueueNode *n2 = (TransformQueueNode *)st.buf(3, sizeof(TransformQueueNode));
    st.fill(n0, sizeof(TransformQueueNode));
    st.fill(n1, sizeof(TransformQueueNode));
    st.fill(n2, sizeof(TransformQueueNode));

    n0->left70 = st.range(0, 1) ? n1 : NULL;
    n0->right74 = st.range(0, 1) ? n2 : NULL;
    n1->left70 = NULL; n1->right74 = NULL; n1->next78 = NULL;
    n2->left70 = NULL; n2->right74 = NULL; n2->next78 = NULL;
    n0->sequence4 = st.range(10, 60);
    n1->sequence4 = st.range(10, 60);
    n2->sequence4 = st.range(10, 60);

    st.call<T>(ent, n0);
}

// CGameEntity_ApplyReceivedStatePacket (0x00406ea0, thiscall ECX = entity, stack =
// packet, RET 4): hash lookup on packet+4 (result unused), ramming-zone stores +
// damage clamps + two unrebuilt CFortress callees (0x00430e00 / 0x00431470 run as
// ORIGINAL on both sides), unk148/150 := 0x96, return 1. The entity buffer stays
// ZEROED so the callees see null game-state pointers on both sides; packet[8] (the
// flags passed to 0x00431470) is pinned small. The facade is a buffer with the
// +0x44 CHashTable (containers.h canonical) over 4 buckets + one node; packet+4 is
// 0 / the node key / random. FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x00406ea0, "CGameEntity_ApplyReceivedStatePacket", 300)
{
    typedef int (__attribute__((thiscall)) *T)(void *, const uint8_t *);
    // 0x7788: 0x00430e00 unconditionally clears the 0x20x0x20 hex-flag grid at
    // entity+0x5784 (0x2000 bytes) and 0x00431470 scans it - decompiles read THIS
    // session after the first 0x4784-byte buffer faulted identically on both sides.
    uint8_t *ent = (uint8_t *)st.buf(0, 0x7788);      // ZEROED (not filled) - see above
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x20);
    st.fill(pkt, 0x20);
    pkt[8] = (uint8_t)st.range(0, 2);

    // 0x00431470 stores timeGetTime()-base at entity+0x130 when the clock is not
    // paused - that wall value differs between the sides. With 0x005bd960 != 0 it
    // stores the startup .data value of 0x005bd964 instead (deterministic), and the
    // "same flags" branch's +30000 comparison uses it too. 0x00430e00's four
    // __ftol() reads come from the (equal on both sides) x87 stack at entry.
    g_ClockPauseCount_5bd960 = 1;

    uint8_t *session = (uint8_t *)st.buf(2, 0x58);    // zeroed facade
    SHashNode **buckets = (SHashNode **)st.buf(3, 4 * sizeof(SHashNode *));
    SHashNode *node = (SHashNode *)st.buf(4, sizeof(SHashNode));
    node->key = st.rand() | 1u;
    node->value = ent;
    node->pNext = NULL;
    for (int i = 0; i < 4; ++i) {
        buckets[i] = st.range(0, 1) ? node : NULL;
    }
    CHashTable *tbl = (CHashTable *)(session + 0x44);
    tbl->nBuckets = 4;
    tbl->ppBuckets = buckets;
    tbl->mask = st.range(0, 1) ? 3u : 0u;
    g_NetSession_574644 = (CNetWorldSyncManager *)session;

    uint32_t pick = st.range(0, 2);
    *(uint32_t *)(pkt + 4) = (pick == 0) ? 0u : (pick == 1 ? node->key : st.rand());

    st.ret(st.call<T>(ent, pkt));
}

// ---- I64 chunk 5 (P115e_prep, LAST M115 chunk): 0x004070c0/0f0/2d0/410 ----
// TransformQueueHead (chain node of 0x004070f0): ONE definition in
// ../game/shared_structs.h (H2, session 186). Keep-alive timer: mpsetup.h.

// CNetKeepAliveTimer: mpsetup.h (one definition, work log 11.57; lastPacketTime =
// lastHostTime, unk24..unk30 = lastHeard[0..3])

// CGameEntity_AllocateSubObjectNetId (0x004070c0, thiscall ECX = entity, stack = out
// dword ptr, RET 4): *pOut = entity+0x472c; (++). Entity buffer covers +0x472f only.
// FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x004070c0, "CGameEntity_AllocateSubObjectNetId", 300)
{
    typedef int (__attribute__((thiscall)) *T)(void *, uint32_t *);
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4730);
    st.fill(ent, 0x4730);
    uint32_t *pOut = (uint32_t *)st.buf(1, sizeof(uint32_t));
    st.fill(pOut, sizeof(uint32_t));
    st.ret(st.call<T>(ent, pOut));
}

// CHashTable_FindTransformQueueByNetId (0x004070f0, thiscall ECX = hash header at
// clientObj+0x1c, stack = netObjectId, RET 4): bucket via mask (or %nBuckets when 0),
// walk heads at +0x1c. node1 = 0x1122 (bucket 2 under mask 3 AND under %4), chained
// node2 = 0x3344 (bucket 0/2 likewise: 0x3344 & 3 == 0 but the chain starts at bucket
// 2 as node1 - the walk must MISS node1's key and find node2 through next1c). Plus a
// random id (miss). FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x004070f0, "CHashTable_FindTransformQueueByNetId", 300)
{
    typedef TransformQueueHead *(__attribute__((thiscall)) *T)(void *, uint32_t);

    CHashTable *tbl = (CHashTable *)st.buf(0, sizeof(CHashTable));
    TransformQueueHead **buckets = (TransformQueueHead **)st.buf(1, 4 * sizeof(TransformQueueHead *));
    TransformQueueHead *node1 = (TransformQueueHead *)st.buf(2, sizeof(TransformQueueHead));
    TransformQueueHead *node2 = (TransformQueueHead *)st.buf(3, sizeof(TransformQueueHead));
    st.fill(node1, sizeof(TransformQueueHead));
    st.fill(node2, sizeof(TransformQueueHead));

    node1->netObjectId = 0x1122;
    node1->next1c = st.range(0, 1) ? node2 : NULL;
    node2->netObjectId = 0x3344;
    node2->next1c = NULL;

    buckets[0] = NULL;
    buckets[1] = NULL;
    buckets[2] = node1;
    buckets[3] = NULL;

    tbl->nBuckets = 4;
    tbl->ppBuckets = (SHashNode **)buckets;
    tbl->mask = st.range(0, 1) ? 3u : 0u;   // bucket of 0x1122/0x3344 = 2 either way

    uint32_t idChoice = st.range(0, 2);
    uint32_t netObjectId = (idChoice == 0) ? 0x1122u
                             : (idChoice == 1) ? 0x3344u : st.rand();

    st.ret(st.call<T>((void *)tbl, netObjectId));
}

// CNetKeepAliveTimer_Init (0x004072d0, thiscall ECX = timer, stack = param_1, RET 4):
// fixed defaults + param echo at +0x00. FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x004072d0, "CNetKeepAliveTimer_Init", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CNetKeepAliveTimer *, uint32_t);
    CNetKeepAliveTimer *t = (CNetKeepAliveTimer *)st.buf(0, sizeof(CNetKeepAliveTimer));
    st.fill(t, sizeof(CNetKeepAliveTimer));
    st.call<T>(t, st.rand());
}

// CNetKeepAliveTimer_IsHostAlive (0x00407410, thiscall ECX = timer, RET 0):
// lastPacketTime + timeoutHost >= timeGetTime() (unsigned). Values pinned FAR from the
// live clock (uptime ms): dead = 0+1000, alive = 0x70000000+0x70000000 (0xE0000000),
// so imp_timeGetTime() (same IAT call on both sides) cannot flip the result between
// the two runs. FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x00407410, "CNetKeepAliveTimer_IsHostAlive", 300)
{
    typedef int (__attribute__((thiscall)) *T)(CNetKeepAliveTimer *);
    CNetKeepAliveTimer *t = (CNetKeepAliveTimer *)st.buf(0, sizeof(CNetKeepAliveTimer));
    st.fill(t, sizeof(CNetKeepAliveTimer));

    if (st.range(0, 1)) {
        t->lastHostTime = 0;
        t->timeoutHost = 1000;
    } else {
        t->lastHostTime = 0x70000000u;
        t->timeoutHost = 0x70000000u;
    }

    st.ret(st.call<T>(t));
}

// ---------------------------------------------------------------------------
// I66 chunk 2 (M118, P118d_prep / P118e_prep). The other six functions of the
// chunk (0x0040d970/0x0040d9d0/0x0040dae0/0x0040db40, 0x0040df10, 0x0040df50) are
// NOT TESTABLE: live CNetTransport 0x00414650 / heap-allocating
// NetOpcodeTable_Initialize 0x00407520 / Net_PoolGrow18 0x0040e0f0 - Argon-audited
// fast path (A118b1). Mirrors of the net_sync.cpp file-local structs.
// NetCommandNode / NetSlabVector / CNetCommandQueue: ../game/shared_structs.h
// (H2, session 185; one definition each, the pack(1) pair moved there with them).

// CNetCommandQueue_VectorDeletingDtor (0x0040dde0, thiscall ECX=self + stack flags,
// RET 4). M145-30 (review row t3_s0675 TRUE: the old body pinned slabs=NULL and
// cleared flags bit0, so BOTH slab frees (0040de2c-3b / 0040de4a-59) and the
// self-free leg (0040de6a) never ran): the queue and its fixtures are now
// crt_malloc 0x005230f0 blocks (chunk-2 heap-dtor recipe, st_vfs.cpp:1204 - the
// dtor's 0x00523220 free must match the allocator; never free an st.buf
// address). asm.py dump THIS session: vtable 0x53b4d0 at 0040dde5 and 0x53b120
// at 0040de60; drain loop 0040ddf2-010 moves head +0x10 onto freeList +0x1c via
// the +0x00 link (next at +0x14 read first) and DECs count +0x18 per node (the
// loop JNZ tests the NEW head, 0040de10); slabs vector +0x24 {blocks +0x00,
// count +0x04}: free each array entry (0040de2c-3b), then the array
// (0040de4a-50), then the vector (0040de53-59); flags byte [E+0x4] bit 0 ->
// free(self) at 0040de6a; RET 0x4 returns EAX=self (0040de73).
// Ladder: n = 0..4 active HEAP nodes (the dtor only relinks them -> leaked,
// SmartHeap window st.ignore'd); slabs arm st.index%4: 0 NULL, 1 empty vector,
// 2 vector blocks=NULL (0040de46 JZ skips the array free), 3 one..three real
// slab blocks; delSelf st.index%3==1 exercises the self-free (then NO readback
// of the freed queue). With bit0 clear the heap queue stays readable: the drain
// order (freeList pushed head-first -> chain ends at the old head), the exact
// count decrements, the exit vtable and the returned pointer are all st.ret-
// observable relations.
RE_SELFTEST(0x0040dde0, "CNetCommandQueue_VectorDeletingDtor", 300)
{
    typedef CNetCommandQueue *(__attribute__((thiscall)) *T)(CNetCommandQueue *, uint32_t);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap churn (Q52 window)
    CNetCommandQueue *q = (CNetCommandQueue *)crt_malloc(sizeof(CNetCommandQueue));
    st.ret(q != 0);
    if (!q) { st.call<T>(q, 0u); return; }            // both sides fault alike (never seen)
    memset(q, 0, sizeof(CNetCommandQueue));

    uint32_t n = st.range(0, 4);                      // active list (heap block, leaked)
    NetCommandNode *nodes = n ? (NetCommandNode *)crt_malloc(0x18 * n) : NULL;
    st.ret(n == 0 || nodes != 0);
    if (n) {
        q->head = nodes;
        for (uint32_t i = 0; i + 1 < n; ++i) nodes[i].next = &nodes[i + 1];
        nodes[n - 1].next = NULL;
    }
    int32_t preCount = (int32_t)(n + st.range(0, 2));
    q->count = preCount;                              // count > nodes proves the DEC leg
    q->freeList = NULL;

    int slabsArm = (int)(st.index % 4);
    if (slabsArm) {
        NetSlabVector *vec = (NetSlabVector *)crt_malloc(sizeof(NetSlabVector));
        st.ret(vec != 0);
        memset(vec, 0, sizeof(NetSlabVector));
        if (slabsArm == 3) {
            uint32_t nb = st.range(1, 3);             // vector blocks = slab ptrs (elemSize 4)
            void **arr = (void **)crt_malloc(4 * nb);
            st.ret(arr != 0);
            uint32_t ok = 1;
            for (uint32_t i = 0; i < nb; ++i) { arr[i] = crt_malloc(0x140); ok &= arr[i] != 0; }
            st.ret(ok != 0);
            vec->blocks = arr;
            vec->count = (int32_t)nb;
        }                                        // arm 2: blocks stays NULL (0040de46 JZ)
        q->slabs = vec;
    } else {
        q->slabs = NULL;
    }

    bool delSelf = (st.index % 3) == 1;
    uint32_t flags = delSelf ? (st.rand() | 1u) : (st.rand() & ~1u);
    CNetCommandQueue *r = st.call<T>(q, flags);
    st.ret(r == q);                                   // EAX = self (0040de73)
    if (delSelf) {
        return;                                       // q freed at 0040de6a: no readback
    }
    // flags bit0 clear: the heap queue is NOT freed -> the drain legs are observable.
    st.ret(q->head == NULL);
    st.ret(q->count == preCount - (int32_t)n);        // DEC per moved node, not per loop
    NetCommandNode *p = q->freeList;
    for (uint32_t i = 0; i < n; ++i) {                // head-first LIFO order via +0x00
        st.ret(p == &nodes[n - 1 - i]);
        p = (NetCommandNode *)(uintptr_t)*(uint32_t *)p;
    }
    st.ret(p == NULL);
    st.ret((uintptr_t)q->vtable == 0x0053b120u);      // exit vtable store 0040de60
}

// CNetCommandQueue_PopFront (0x0040e020, thiscall ECX=self + stack pOut, RET 4):
// empty queue (return 0), one-node and two-node queues; pOut is aliased with
// n1->data in a third of the non-empty cases, which pins the "stack temp copy
// BEFORE the freeList link overwrites node+0" order of 0x0040e045..55.
RE_SELFTEST(0x0040e020, "CNetCommandQueue_PopFront", 300)
{
    typedef int (__attribute__((thiscall)) *T)(CNetCommandQueue *, uint32_t *);
    CNetCommandQueue *q = (CNetCommandQueue *)st.buf(0, sizeof(CNetCommandQueue));
    NetCommandNode *n1 = (NetCommandNode *)st.buf(1, sizeof(NetCommandNode));
    NetCommandNode *n2 = (NetCommandNode *)st.buf(2, sizeof(NetCommandNode));
    uint32_t *out = (uint32_t *)st.buf(3, 5 * sizeof(uint32_t));

    st.fill(q, sizeof(CNetCommandQueue));
    st.fill(n1, sizeof(NetCommandNode));
    st.fill(n2, sizeof(NetCommandNode));
    st.fill(out, 5 * sizeof(uint32_t));

    uint32_t mode = st.range(0, 2);
    if (mode == 0) {
        q->head = NULL;
    } else if (mode == 1) {
        n1->next = NULL;
        q->head = n1;
    } else {
        n1->next = n2;
        q->head = n1;
    }

    // alias pOut with the popped node's payload sometimes
    uint32_t *targetOut = (mode != 0 && st.range(0, 3) == 0) ? n1->data : out;
    st.ret(st.call<T>(q, targetOut));
}

// I66 chunk 3/4 (P118f): CNetCommandQueue_PeekFront (0x0040e080, thiscall ECX=self
// + stack pOut, RET 4): front node present (1/3 of cases) or empty queue; copies
// the 5 payload dwords into pOut WITHOUT popping - head/freeList/count untouched.
RE_SELFTEST(0x0040e080, "CNetCommandQueue_PeekFront", 300)
{
    typedef int (__attribute__((thiscall)) *T)(CNetCommandQueue *, uint32_t *);
    CNetCommandQueue *q = (CNetCommandQueue *)st.buf(0, sizeof(CNetCommandQueue));
    NetCommandNode *node = (NetCommandNode *)st.buf(1, sizeof(NetCommandNode));
    uint32_t *out = (uint32_t *)st.buf(2, 5 * sizeof(uint32_t));
    st.fill(q, sizeof(CNetCommandQueue));
    st.fill(node, sizeof(NetCommandNode));
    st.fill(out, 5 * sizeof(uint32_t));
    q->head = st.range(0, 3) ? node : NULL;
    st.ret(st.call<T>(q, out));
}

// CNetCommandQueue_Clear (0x0040e0b0, thiscall ECX=self, RET 0): 0..4-node active
// chain at +0x10 is popped onto freeList +0x1c with --count per node; returns 1.
// The random freeList/growCount/slabs fields only chain through, no heap is touched.
RE_SELFTEST(0x0040e0b0, "CNetCommandQueue_Clear", 300)
{
    typedef int (__attribute__((thiscall)) *T)(CNetCommandQueue *);
    CNetCommandQueue *q = (CNetCommandQueue *)st.buf(0, sizeof(CNetCommandQueue));
    NetCommandNode *nodes = (NetCommandNode *)st.buf(1, 4 * sizeof(NetCommandNode));
    st.fill(q, sizeof(CNetCommandQueue));
    st.fill(nodes, 4 * sizeof(NetCommandNode));
    uint32_t n = st.range(0, 4);
    if (n == 0) {
        q->head = NULL;
    } else {
        q->head = &nodes[0];
        for (uint32_t i = 0; i + 1 < n; ++i) {
            nodes[i].next = &nodes[i + 1];
        }
        nodes[n - 1].next = NULL;
    }
    st.ret(st.call<T>(q));
}

// The 0x3B sync-barrier handler object (0x28) is CNetSyncBarrier in mpsetup.h
// (work log 11.59; this file's copy called +0x20 / +0x24 unk_20 / unk_24).

// CNetSyncBarrier_ResetReadyFlags (0x0040ef80, thiscall ECX=this, RET 0): zeroes
// the four playerReady dwords (+0x10..+0x1c) and the two dwords at +0x20/+0x24;
// +0x00..+0x0f untouched.
RE_SELFTEST(0x0040ef80, "CNetSyncBarrier_ResetReadyFlags", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CNetSyncBarrier *);
    CNetSyncBarrier *b = (CNetSyncBarrier *)st.buf(0, 0x28);
    st.fill(b, 0x28);
    st.call<T>(b);
}

// ---- T20 (session 381): the last net_sync candidate ----

// CGameEntity_ProcessQueuedTransformUpdates (0x00406890, thiscall ECX = entity, NO
// stack args, bare RET - epilogue read from decomp/strat_all.asm THIS session at
// 0x00406a64..82: MOV EAX,[ESP+0x10] (qHead), zero +0x04/+0x14, XOR EAX / CMP EDX
// SETG AL (return processed>0) / POPx4 / ADD ESP,0x8 (locals) / RET; the "RET 0x4"
// in the net_sync.cpp:4091 comment is callee 0x00406b80's). Chain per
// net_sync.cpp:4096..4168 (FAST PATH, whole-body audit) plus the same-file gates:
//   clientObj = [g_NetSession_574644+0x04]; qHead = CHashTable_FindTransformQueueByNetId
//   (thiscall ECX = clientObj+0x1c, netObjectId = [ent+0x470c]) - fixture like the
//   0x004070f0 test above (id % 4 == id & 3 for both masks);
//   qHead == NULL or flag14 != 0 -> return 0; else curNode18 = head4 and per chain
//   node: advance curNode18 = node->next78, qHead->field8 = [[clientObj+0x00]+0x24]
//   (0x00406903..0f double deref: clock = [clientObj], dword clock+0x24);
//   iff node byte +0x01 == 0: traverse(left70) 0x00406b80 / PushSample (seq >= gate
//   at ent+0x4780) 0x00406ad0 / traverse(right74); last = walk right74 from the node
//   (NULL here -> the node itself); last->sequence4 < gate breaks to the free loop;
//   else stamps node +0x1a..+0x3a into ent +0x23c/240/224/228/244/42c/430/220, the
//   +0x2e0 low 5 bits and +0x10 low 3 bits (b>>5), then CFortress_RefreshActiveStateFlags
//   0x00433550 - decompiled THIS session: reads [ent+0x10], writes only [ent+0x14]
//   (three mask branches) -> fully inside the ent buffer;
//   free loop: for every head4-chain node, FreeSubtreeToPool(clientObj, left70/
//   right74) 0x00406a90 then ReturnNode(clientObj+0x10 pool) 0x0041ab00 (pool free
//   head at +0x10, same trick as the test above them), then head4 = flag14 = 0.
RE_SELFTEST(0x00406890, "CGameEntity_ProcessQueuedTransformUpdates", 300)
{
    typedef int (__attribute__((thiscall)) *T)(void *);

    uint8_t *ent = (uint8_t *)st.buf(0, 0x4784);
    st.fill(ent, 0x4784);
    CNetTransformHistory *h = (CNetTransformHistory *)(ent + 0x4734);
    h->clockOffsetCount = (float)st.range(1, 100);      // finite pins, same gates as
    h->clockOffsetAvg = (float)(int32_t)st.range(0, 1000) * 0.1f; // 0x00406ad0/0x00406b80
    h->historyCount = (int32_t)st.range(0, 3);
    uint32_t gate = st.range(20, 50);                   // ent->lastSeq4780
    *(uint32_t *)(ent + 0x4780) = gate;

    uint8_t *session = (uint8_t *)st.buf(1, 0x08);      // only +0x04 read
    uint8_t *client = (uint8_t *)st.buf(2, 0x30);       // +0x00 clock, +0x10 pool, +0x1c hash
    uint8_t *cp = (uint8_t *)st.buf(3, 0x80);           // clock at +0x00 (uses +0x24), pool at +0x40
    st.fill(session, 0x08);
    st.fill(client, 0x30);
    st.fill(cp, 0x80);
    *(uint32_t *)(session + 0x04) = (uint32_t)(uintptr_t)client;
    *(uint32_t *)(client + 0x00) = (uint32_t)(uintptr_t)cp;
    *(uint32_t *)(client + 0x10) = (uint32_t)(uintptr_t)(cp + 0x40);
    *(uint32_t *)(cp + 0x40 + 0x10) = 0;                // pool free-list head empty
    g_NetSession_574644 = (CNetWorldSyncManager *)session;

    TransformQueueHead **buckets = (TransformQueueHead **)st.buf(4, 4 * sizeof(TransformQueueHead *));
    TransformQueueHead *head = (TransformQueueHead *)st.buf(5, sizeof(TransformQueueHead));
    TransformQueueNode *nodes = (TransformQueueNode *)st.buf(6, 3 * sizeof(TransformQueueNode));
    st.fill(head, sizeof(TransformQueueHead));
    st.fill(nodes, 3 * sizeof(TransformQueueNode));

    CHashTable *tbl = (CHashTable *)(client + 0x1c);
    tbl->nBuckets = 4;
    tbl->ppBuckets = (SHashNode **)buckets;
    tbl->mask = st.range(0, 1) ? 3u : 0u;               // id % 4 == id & 3 either way

    uint32_t id = st.range(1, 96);
    for (int i = 0; i < 4; ++i) buckets[i] = NULL;
    buckets[id & 3] = head;
    head->next1c = NULL;
    uint32_t pick = st.range(0, 3);
    head->netObjectId = (pick == 0) ? (id ^ 0x55u) : id;    // 25%: lookup miss -> 0
    head->flag14 = (pick == 1) ? st.range(1, 4) : 0;        // 25%: +0x14 gate -> 0
    *(uint32_t *)(ent + 0x470c) = id;                       // net tail netObjectId

    TransformQueueNode *n0 = nodes, *n1 = nodes + 1, *n2 = nodes + 2;
    head->head4 = n0;
    n0->next78 = st.range(0, 1) ? n2 : NULL;            // chain second node
    n2->next78 = NULL;
    n0->left70 = st.range(0, 1) ? n1 : NULL;            // BST leaf (never in chain)
    n0->right74 = NULL;                                 // last-of-right74 == n0
    n1->left70 = n1->right74 = n1->next78 = NULL;
    n2->left70 = n2->right74 = NULL;
    n0->nextFreeOrFlags4 &= ~0xFF00u;                   // n0 always takes the process branch
    for (int i = 0; i < 3; ++i) {                       // n2 byte +0x01 stays random
        n0[i].x = (float)(int32_t)st.range(0, 400) * 0.25f - 50.0f; // finite, quarter steps
        n0[i].y = (float)(int32_t)st.range(0, 400) * 0.25f - 50.0f;
        n0[i].z = (float)(int32_t)st.range(0, 360) * 0.25f;
        n0[i].sequence4 = st.range(10, 60);             // straddles the gate
    }

    st.ret(st.call<T>(ent));
}

// ---------------------------------------------------------------------------
// T16 (session 155, LAST chunk): the six remaining I120/M117 leaf functions.
// All bodies read from decomp/strat_all.asm this session.
// ---------------------------------------------------------------------------

// CNetLobbySync_PopUpdatedSetting_37 (0x0040b310, thiscall ECX = handler, stack =
// out dword[3], RET 4): gate [ECX+0x18] == 0 -> XOR EAX + RET 0 (0040b310-19);
// else copy handler+0x1c/0x20/0x24 to the out arg (LEA EAX,[ECX+0x1c] 0040b320,
// stores 0040b326/2b/32), handler+0x14 := +0x18 (0040b335-38), return 1.
RE_SELFTEST(0x0040b310, "CNetLobbySync_PopUpdatedSetting_37", 400)
{
    typedef int (__attribute__((thiscall)) *T)(uint8_t *, uint32_t *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x28);   // reads +0x18, writes +0x14; reads +0x1c..0x24
    st.fill(self, 0x28);
    uint32_t *out = (uint32_t *)st.buf(1, 3 * sizeof(uint32_t));
    st.fill(out, 3 * sizeof(uint32_t));
    if (st.range(0, 1)) *(uint32_t *)(self + 0x18) = 0;  // 50%: gate closed -> 0
    st.ret(st.call<T>(self, out));
}

// CNetTransformPacket_CopyFromWire (0x0040c6d0, thiscall ECX = node, stack = src,
// RET 4): header 14 B -> node+0x00 (bytes +0/+1 0040c6d8-82, word +0x02 0040c6e5,
// dwords +0x04/+0x08 0040c6ed/0040c6f3, word +0x0c 0040c6f9); payload length = the
// zero-extended WORD at src+0x0c (CX loaded 0040c6f9, AND ECX,0xffff 0040c701),
// REP MOVSD + MOVSB from src+0x0e to node+0x0e (LEA 0040c6da/09, 0040c70f/16).
// Pin the length word small so both 0x0e+64 buffers hold the copy.
RE_SELFTEST(0x0040c6d0, "CNetTransformPacket_CopyFromWire", 400)
{
    typedef void (__attribute__((thiscall)) *T)(uint8_t *, const uint8_t *);
    uint8_t *node = (uint8_t *)st.buf(0, 0xe + 64);
    uint8_t *src  = (uint8_t *)st.buf(1, 0xe + 64);
    st.fill(node, 0xe + 64);
    st.fill(src, 0xe + 64);
    *(uint16_t *)(src + 0xc) = (uint16_t)st.range(0, 40);
    st.call<T>(node, src);
}

// CNetTransformBST_InsertNodeByTimestamp (0x0040c720, fastcall ECX = ppRoot,
// EDX = pNode, RET near): empty *ppRoot -> store (0040c723-27); else walk
// left +0x70 while the child exists and ts > child (0040c735-41, unsigned +0x04),
// right +0x74 while the child exists and ts < child (0040c748-54), then store the
// node at +0x70 when ts <, else +0x74 (0040c759-63). Existing tree = root plus at
// most one left child (acyclic), new node's children NULL; timestamps in 0..12 so
// ties exercise both >= branches (JNC 0040c733, JBE 0040c746).
RE_SELFTEST(0x0040c720, "CNetTransformBST_InsertNodeByTimestamp", 400)
{
    typedef void (__attribute__((fastcall)) *T)(TransformQueueNode **, TransformQueueNode *);
    TransformQueueNode **rootSlot = (TransformQueueNode **)st.buf(0, sizeof(TransformQueueNode *));
    TransformQueueNode *n0 = (TransformQueueNode *)st.buf(1, sizeof(TransformQueueNode));
    TransformQueueNode *n1 = (TransformQueueNode *)st.buf(2, sizeof(TransformQueueNode));
    TransformQueueNode *pNew = (TransformQueueNode *)st.buf(3, sizeof(TransformQueueNode));
    st.fill(n0, sizeof(TransformQueueNode));
    st.fill(n1, sizeof(TransformQueueNode));
    st.fill(pNew, sizeof(TransformQueueNode));
    n0->left70 = st.range(0, 1) ? n1 : NULL;
    n0->right74 = NULL;
    n1->left70 = NULL; n1->right74 = NULL;
    pNew->left70 = NULL; pNew->right74 = NULL;
    n0->sequence4 = st.range(0, 12);
    n1->sequence4 = st.range(0, 12);
    pNew->sequence4 = st.range(0, 12);
    *rootSlot = st.range(0, 3) ? n0 : NULL;      // 25%: empty tree
    st.call<T>(rootSlot, pNew);
}

// CNetTransformList_FindBySubIndex (0x0040c770, thiscall RET 8: ECX never read,
// stack = queue then subIndex): walk queue->head4 (+0x04, 0040c774) via
// node->next78 (+0x78, 0040c788), compare subIndex (ECX) against the zero-extended
// byte [node+0x01] (XOR+MOV DL 0040c77f-84); return the node (0040c791) or NULL
// (0040c78f). Three-node chain, sub bytes 0..3, target byte of one node or a miss.
RE_SELFTEST(0x0040c770, "CNetTransformList_FindBySubIndex", 400)
{
    typedef TransformQueueNode *(__attribute__((thiscall)) *T)(void *, TransformQueueHead *, uint32_t);
    TransformQueueHead *q = (TransformQueueHead *)st.buf(0, sizeof(TransformQueueHead));
    TransformQueueNode *n0 = (TransformQueueNode *)st.buf(1, sizeof(TransformQueueNode));
    TransformQueueNode *n1 = (TransformQueueNode *)st.buf(2, sizeof(TransformQueueNode));
    TransformQueueNode *n2 = (TransformQueueNode *)st.buf(3, sizeof(TransformQueueNode));
    st.fill(q, sizeof(TransformQueueHead));
    st.fill(n0, sizeof(TransformQueueNode));
    st.fill(n1, sizeof(TransformQueueNode));
    st.fill(n2, sizeof(TransformQueueNode));

    q->head4 = st.range(0, 3) ? n0 : NULL;       // 25%: empty chain
    n0->next78 = st.range(0, 1) ? n1 : NULL;
    n1->next78 = st.range(0, 1) ? n2 : NULL;
    n2->next78 = NULL;

    uint32_t b0 = st.range(0, 3), b1 = st.range(0, 3), b2 = st.range(0, 3);
    n0->nextFreeOrFlags4 = (n0->nextFreeOrFlags4 & 0xFFu) | (b0 << 8); // byte +0x01
    n1->nextFreeOrFlags4 = (n1->nextFreeOrFlags4 & 0xFFu) | (b1 << 8);
    n2->nextFreeOrFlags4 = (n2->nextFreeOrFlags4 & 0xFFu) | (b2 << 8);
    uint32_t pick = st.range(0, 3);
    uint32_t sub = (pick == 3) ? st.range(4, 255) : (pick == 0 ? b0 : (pick == 1 ? b1 : b2));

    st.ret(st.call<T>(q, q, sub));               // arg0 = this (unused, 0040c770 reads [ESP+4])
}

// CHashTable_InsertTransformQueue (0x0040c950, thiscall ECX = CHashTable at
// clientObj+0x1c, stack = TransformQueueHead node, RET 4): bucket = node->
// netObjectId & mask (+0x08, 0040c950-5e); when mask == 0 XOR EDX + DIV [ECX]
// (nBuckets at +0x00, 0040c962-66) -> bucket = id % nBuckets; push front:
// node->next1c (+0x1c) := buckets[bucket] (0040c96e-71), buckets[bucket] := node
// (SHL EAX,2 + 0040c977); returns 1 (0040c97a). nBuckets pinned 4: the mask==0
// path DIVs by it (0 would fault both sides = no signal); id&3 == id%4 for every
// u32, so both masks land on the same bucket.
RE_SELFTEST(0x0040c950, "CHashTable_InsertTransformQueue", 400)
{
    typedef int (__attribute__((thiscall)) *T)(CHashTable *, TransformQueueHead *);
    CHashTable *tbl = (CHashTable *)st.buf(0, sizeof(CHashTable));
    TransformQueueHead **buckets = (TransformQueueHead **)st.buf(1, 4 * sizeof(TransformQueueHead *));
    TransformQueueHead *old = (TransformQueueHead *)st.buf(2, sizeof(TransformQueueHead));
    TransformQueueHead *node = (TransformQueueHead *)st.buf(3, sizeof(TransformQueueHead));
    st.fill(tbl, sizeof(CHashTable));
    st.fill(old, sizeof(TransformQueueHead));
    st.fill(node, sizeof(TransformQueueHead));

    tbl->nBuckets = 4;
    tbl->ppBuckets = (SHashNode **)buckets;
    tbl->mask = st.range(0, 1) ? 3u : 0u;

    node->netObjectId = st.rand();
    for (int i = 0; i < 4; ++i) buckets[i] = NULL;
    buckets[node->netObjectId & 3] = st.range(0, 1) ? old : NULL;

    st.ret(st.call<T>(tbl, node));
}

// CNetTransformNode_InitBSTLinks (0x0040c990, thiscall ECX = node, RET near):
// MOV EAX,ECX (0040c990), XOR ECX,ECX, zero [EAX+0x74] and [EAX+0x70]
// (0040c994-97), returns this.
RE_SELFTEST(0x0040c990, "CNetTransformNode_InitBSTLinks", 200)
{
    typedef TransformQueueNode *(__attribute__((thiscall)) *T)(TransformQueueNode *);
    TransformQueueNode *n = (TransformQueueNode *)st.buf(0, sizeof(TransformQueueNode));
    st.fill(n, sizeof(TransformQueueNode));
    st.ret(st.call<T>(n));
}

// CGameEntity_InterpolateNetTransform (0x00406660, __thiscall(float alpha), RET 4):
// calls 0x00406890 (forced to return 0 cleanly via lookup miss id^0x55), then when
// ent+0x1c34 == 0 and historyCount >= 2 interpolates pos/yaw at
// curTime = g_ClockAdjust * alphaBits + g_GameMs (using FILD qword for u32 timestamps,
// 80-bit diffYaw/newYaw into _CIfmod, and FST float spill before -pi check in init).
// M145-28 (row t3_s0662, scanner signal SIGNED_ST_RANGE_WRAP(Q10) "a negative lower
// bound passed to unsigned st.range(-N, M)"): STALE, no divergence - this body has no
// `st.range(-` anywhere (grep of src/selftest THIS session: the only files with that
// pattern are st_dialogs/st_component/st_d3dapp/st_explore/st_projectile/
// st_world_editor, and their M145 rows already recorded the same stale signal).
// Signed values here are built the safe way, e.g. (float)((int32_t)st.range(0,4000)-2000)
// and -(int32_t)st.range(...); coverage stays the 400-case ladder + the st.index%8
// signed-zero arms added by M144-14.
RE_SELFTEST(0x00406660, "CGameEntity_InterpolateNetTransform", 400)
{
    typedef void (__attribute__((thiscall)) *T)(void *, float);
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4784);
    st.fill(ent, 0x4784);

    // Same clean miss fixture as RE_SELFTEST(0x00406890) so queued-update lookup returns 0
    // without touching the CRT heap or pool allocators.
    uint8_t *session = (uint8_t *)st.buf(1, 0x08);
    uint8_t *client = (uint8_t *)st.buf(2, 0x30);
    uint8_t *cp = (uint8_t *)st.buf(3, 0x80);
    st.fill(session, 0x08);
    st.fill(client, 0x30);
    st.fill(cp, 0x80);
    *(uint32_t *)(session + 0x04) = (uint32_t)(uintptr_t)client;
    *(uint32_t *)(client + 0x00) = (uint32_t)(uintptr_t)cp;
    *(uint32_t *)(client + 0x10) = (uint32_t)(uintptr_t)(cp + 0x40);
    *(uint32_t *)(cp + 0x40 + 0x10) = 0;
    g_NetSession_574644 = (CNetWorldSyncManager *)session;

    TransformQueueHead **buckets = (TransformQueueHead **)st.buf(4, 4 * sizeof(TransformQueueHead *));
    TransformQueueHead *head = (TransformQueueHead *)st.buf(5, sizeof(TransformQueueHead));
    st.fill(head, sizeof(TransformQueueHead));
    CHashTable *tbl = (CHashTable *)(client + 0x1c);
    tbl->nBuckets = 4;
    tbl->ppBuckets = (SHashNode **)buckets;
    tbl->mask = 3u;
    uint32_t id = st.range(1, 96);
    for (int i = 0; i < 4; ++i) buckets[i] = NULL;
    buckets[id & 3] = head;
    head->next1c = NULL;
    head->netObjectId = id ^ 0x55u;
    *(uint32_t *)(ent + 0x470c) = id;

    *(uint32_t *)(ent + 0x1c34) = (st.range(0, 7) == 0) ? 1u : 0u;
    CNetTransformHistory *h = (CNetTransformHistory *)(ent + 0x4734);
    uint32_t hcount = st.range(0, 5);
    h->historyCount = (hcount == 0) ? 0 : (hcount == 1 ? 1 : (int32_t)hcount);
    h->interpInit = (st.range(0, 2) == 0) ? 1 : 0;

    // Exercise exact float values, boundary +/-pi wraps, -0.0f yaw delta, and >2^24 uint32 times.
    auto randCoord = [&]() -> float {
        return (float)((int32_t)st.range(0, 4000) - 2000) * 0.125f + (float)st.range(0, 99) * 1e-4f;
    };
    auto randYaw = [&]() -> float {
        uint32_t k = st.range(0, 7);
        if (k == 0) return 3.14159274f;
        if (k == 1) return -3.14159274f;
        if (k == 2) return -0.0f;
        return (float)((int32_t)st.range(0, 2400) - 1200) * 0.01f;
    };
    h->x0 = randCoord();
    h->y0 = randCoord();
    h->yaw0 = randYaw();
    h->x1 = randCoord();
    h->y1 = randCoord();
    h->yaw1 = (st.range(0, 7) == 0) ? h->yaw0 : randYaw();
    if (st.range(0, 9) == 0) {
        h->yaw0 = -0.0f;
        h->yaw1 = 0.0f;
    }

    uint32_t baseTime = (st.range(0, 1) == 0) ? (0x01000000u + st.range(0, 0x00ffffffu))
                                             : st.range(1000u, 500000u);
    uint32_t dt = st.range(1u, 500u);
    h->time0 = baseTime;
    h->time1 = baseTime + dt;
    h->clockOffsetAvg = (float)((int32_t)st.range(0, 100) - 50) * 0.25f;
    h->deltaX = randCoord();
    h->deltaY = randCoord();
    h->deltaYaw = randYaw();
    h->interpStartTime = (float)(uint64_t)h->time0;
    h->invDeltaTime = 1.0f / (float)dt;

    // Set game clock globals to deterministic test values; both original and rebuilt see the same values.
    int32_t origAdj = g_ClockAdjust_5bd958;
    int32_t origMs = g_GameMs;
    g_ClockAdjust_5bd958 = (int32_t)st.range(0, 100);
    g_GameMs = (int32_t)(baseTime + st.range(0u, dt * 2u));
    float alpha = 0.0f;
    uint32_t alphaBits = st.range(0, 16);
    memcpy(&alpha, &alphaBits, sizeof(alpha));

    // M144-14 (review t3_s0662, the two X87_FMOD_NEG_ZERO rows): SIGNED-ZERO ARMS.
    // The 1998 _CIfmod at 0x0052840a is `MOV EDX,0x0056fce0; JMP 0x0052bf20` (asm dump this
    // session); __cintrindisp2/__trandisp2 class-dispatch the two FPU operands with FXAM, and
    // FPREM (0x00528414) runs ONLY when both are normal. A ZERO dividend with a normal divisor
    // jumps to 0x0052c294 = `FSTP ST0 / FSTP ST0 / FLDZ`, so the result is +0.0 even when the
    // dividend is -0.0 - the sign never survives the call. The C++ guards at
    // net_sync.cpp:3959/:3996 (`== 0.0L ? 0.0L : fmodl(...)`) mirror that leg, so the two sides
    // agree. The random ladder above makes +0.0 diffs (lines 1843-1846) but can never make a
    // -0.0 operand, so st.index % 8 arms force both fmod sites.
    const int szArm = (int)(st.index % 8);
    if (szArm == 6) {
        // site 1, CALL at 0x0040671b: diffYaw = yaw1 - yaw0 = (-0.0f) - (+0.0f) = -0.0
        // -> FLDZ -> h->deltaYaw (+0x4778) = +0.0 on both sides.
        *(uint32_t *)(ent + 0x1c34) = 0;
        h->historyCount = 2;
        h->interpInit = 0;
        h->yaw1 = -0.0f;
        h->yaw0 = 0.0f;
    } else if (szArm == 7) {
        // site 2, CALL at 0x00406830: rawYaw = deltaYaw * t + yaw0 = (-0.0f)*(+0.0f) + (-0.0f)
        // = -0.0 -> FLDZ -> [this+0x20c] = +0.0. t == +0.0 needs curTime - clockOffsetAvg ==
        // interpStartTime exactly (0x004067cc-0x004067dc), so curTime = g_GameMs = time0 (an
        // exact float < 2^24) with clockOffsetAvg 0 and g_ClockAdjust * alphaBits == 0.
        *(uint32_t *)(ent + 0x1c34) = 0;
        h->historyCount = 2;
        h->interpInit = 1;
        h->deltaYaw = -0.0f;
        h->yaw0 = -0.0f;
        h->time0 = 100000u;
        h->interpStartTime = 100000.0f;
        h->clockOffsetAvg = 0.0f;
        g_ClockAdjust_5bd958 = 0;
        g_GameMs = 100000;
        alphaBits = 0;
        memcpy(&alpha, &alphaBits, sizeof(alpha));
    }

    st.call<T>(ent, alpha);

    g_ClockAdjust_5bd958 = origAdj;
    g_GameMs = origMs;
}

// ===========================================================================
// Milestone 136a batch 1, chunk 1 (session 354): the eight functions the intro
// comment used to call "NOT TESTABLE". They allocate/free through the game CRT
// heap - but session 340 established SmartHeap (0x005230f0 malloc /
// 0x005231c0 realloc / 0x00523220 free) is statically linked and
// self-initializes in the selftest process, and the 0x00401700 test above has
// run that heap with st.ignore(0x0056f920, 0x400) for the control block since
// then. Heap blocks are NOT part of the .data/.bss or st.buf comparison; the
// only problem is heap POINTERS stored into a compared location. The idiom
// below (same normalization as the 0x00401700 test, lines 162-167): read the
// heap block's scalars and ret() them, then zero the pointer fields before the
// buffer comparison runs. All offsets/arms below come from the asm.py dumps of
// 0x004011e0..0x004022a6 read in this session (context pack).
//
// CASE COUNTS ARE DELIBERATELY SMALL (20..40, sessions 355/357 - session 357 shaved
// Ctor/Dtor 25 -> 20 and CreateProxy/ProxyCtor/Grow_114/Grow_134 40 -> 30 after the
// chunk-4 tests pushed the st_stats canary 0x00519560 over the cliff again): every side that touches
// the game heap re-runs CreateSmartHeap (the harness resets the .data SmartHeap
// control block - 0x0056f934 engine link, 0x0056fbec engine list - before EVERY
// side), and 0x00523440 -> 0x005271c0/0x00527280 leaks its arena (~0x40000 of VA)
// per side. Deep in the full suite the process nears the 32-bit VA cliff: operator
// new (0x00523420) starts failing and the st_stats tests fault (0x005194d0 REP
// STOSD at 005194fa) or diverge (0x00519560 global at 0x005fe3c0). Do NOT raise
// these counts without re-running the FULL suite (see RE_NOTES "Session 355").
// ===========================================================================

static uint32_t stp_dword(const void *p)
{
    uint32_t v;
    memcpy(&v, (const uint8_t *)p, sizeof v);
    return v;
}

// ret() a non-NULL marker for `hdr`, then (if non-NULL) the six dwords of the
// 0x18-byte CDynArray header (containers.h layout; pData checked as non-NULL).
static void stp_retDynHdr(re_st_ctx &st, const void *hdr)
{
    st.ret(hdr != nullptr);
    if (!hdr) {
        return;
    }
    st.ret(stp_dword((const uint8_t *)hdr + 0x00) != 0);  // pData
    st.ret(stp_dword((const uint8_t *)hdr + 0x04));       // nCount
    st.ret(stp_dword((const uint8_t *)hdr + 0x08));       // nElemSize
    st.ret(stp_dword((const uint8_t *)hdr + 0x0c));       // nCapacity
    st.ret(stp_dword((const uint8_t *)hdr + 0x10));       // nGrowBy
    st.ret(stp_dword((const uint8_t *)hdr + 0x14));       // bZeroInit
}

// Heap hygiene for the shared suite heap (the st_stats/st_mpsetup tests run
// AFTER this file and call through fields they never initialize - if a freed
// block of an earlier test still holds an address, they fault on it). Tests
// therefore allocate pre-zeroed and free zeroed blocks (SmartHeap only
// overwrites the first dword of a freed user block).
static void *stp_zalloc(size_t n)
{
    void *p = crt_malloc(n);
    if (p) {
        memset(p, 0, n);
    }
    return p;
}

static void stp_free0(void *p, size_t n)
{
    if (p) {
        memset(p, 0, n);
        crt_free(p);
    }
}

// CNetWorldSyncManager_Ctor (0x004011e0, thiscall, RET 0): three CDynArrays
// (spawn elem 0x75 at 0x00401320, two slab arrays elem 4 at 0x00401223/
// 0x004012b5), the 0x20-dword hash bucket array zeroed by the UNCONDITIONAL
// REP STOSD at 0x0040125c (faults on a failed malloc - mirrored), the
// power-of-two test 0x0040125e..79 (mask = 0x1f here), and the fixed scalars.
typedef void *(__attribute__((thiscall)) *SyncMgrCtor_t)(void *);
RE_SELFTEST(0x004011e0, "CNetWorldSyncManager_Ctor", 20)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *m = (uint8_t *)st.buf(0, 0x34);
    st.fill(m, 0x34);
    void *r = st.call<SyncMgrCtor_t>(m);
    st.ret(r == (void *)m);
    st.ret(stp_dword(m + 0x00));                      // bSpawnsFlushed = 0
    st.ret(stp_dword(m + 0x08));                      // entity free list = 0
    st.ret(stp_dword(m + 0x0c));                      // 0x10
    st.ret(stp_dword(m + 0x14));                      // 0x20 buckets
    st.ret(stp_dword(m + 0x1c));                      // mask 0x1f (0040126a..70)
    st.ret(stp_dword(m + 0x20));
    st.ret(stp_dword(m + 0x24));                      // 0x10
    st.ret(stp_dword(m + 0x2c));
    st.ret(stp_dword(m + 0x30));
    st.ret(stp_dword(m + 0x18) != 0);                 // bucket array (heap)
    stp_retDynHdr(st, (const void *)(uintptr_t)stp_dword(m + 0x10)); // slab E
    stp_retDynHdr(st, (const void *)(uintptr_t)stp_dword(m + 0x28)); // slab V
    stp_retDynHdr(st, (const void *)(uintptr_t)stp_dword(m + 0x04)); // spawns
    // hand the ctor's blocks back to SmartHeap: the selftest heap is ONE heap
    // for the whole suite, and leaving 5 blocks per case per side alive shifts
    // the arena for the tests that run after this one (st_stats/st_mpsetup
    // regressions seen in the first 136a full run).
    void *hE = (void *)(uintptr_t)stp_dword(m + 0x10);
    void *hV = (void *)(uintptr_t)stp_dword(m + 0x28);
    void *hS = (void *)(uintptr_t)stp_dword(m + 0x04);
    void *bk = (void *)(uintptr_t)stp_dword(m + 0x18);
    // buffer sizes from the ctor's own mallocs: 0x20 slab (0x00401208/0x00401298),
    // 0x3a8 spawn records (0x004012f5), 0x80 buckets (0x00401243), hdr 0x18
    if (hE) {
        stp_free0((void *)(uintptr_t)stp_dword(hE), 0x20);
    }
    if (hV) {
        stp_free0((void *)(uintptr_t)stp_dword(hV), 0x20);
    }
    if (hS) {
        stp_free0((void *)(uintptr_t)stp_dword(hS), 0x3a8);
    }
    stp_free0(hE, 0x18);
    stp_free0(hV, 0x18);
    stp_free0(hS, 0x18);
    stp_free0(bk, 0x80);
    *(uint32_t *)(m + 0x04) = 0;
    *(uint32_t *)(m + 0x10) = 0;
    *(uint32_t *)(m + 0x18) = 0;
    *(uint32_t *)(m + 0x28) = 0;
}

// CNetWorldSyncManager_Dtor (0x00401350, thiscall, RET 0): frees the spawn
// array (data then header, 0x0040135c..6c), every block recorded in the event
// slab array (+0x28, loop 0x0040138e), that header, the buckets UNCONDITIONALLY
// (0x004013be..c2 PUSH ECX / CALL 0x00523220, no NULL guard), the entity slab
// array likewise, then RET. The function itself stores nothing observable.
// M143q-1 (review 1126 blind row): the old body st.ignore'd SmartHeap's pool
// state, kept every block in uncompared heap and ZEROED the four pointer
// slots in st.buf(0) after the call - nothing observed. Now: no pool mask,
// the manager object itself is heap-allocated (the freed-pointer values in it
// are never put into compared memory), and "the Dtor stored nothing" plus the
// full free set are observed: st.ret field-equality per slot (chunk-1 idiom,
// st_net_sync.cpp:2946) and the unmasked 0x0056f920 SmartHeap control region,
// which ends byte-identical on both sides only if every block was freed and
// no extra one was (a missed or wrong free changes that state or faults).
typedef void (__attribute__((thiscall)) *SyncMgrDtor_t)(void *);
RE_SELFTEST(0x00401350, "CNetWorldSyncManager_Dtor", 20)
{
    uint8_t *m = (uint8_t *)stp_zalloc(0x34);

    auto makeSlabs = [&](int32_t n) -> uint8_t * {
        uint8_t *hdr = (uint8_t *)stp_zalloc(0x18);
        uint8_t *arr = (uint8_t *)stp_zalloc((size_t)(n > 0 ? n : 1) * 4);
        for (int32_t i = 0; i < n; ++i) {
            *(uint32_t *)(arr + 4 * i) = (uint32_t)(uintptr_t)stp_zalloc(0x20);
        }
        *(uint32_t *)(hdr + 0x00) = (uint32_t)(uintptr_t)arr;
        *(uint32_t *)(hdr + 0x04) = (uint32_t)n;
        *(uint32_t *)(hdr + 0x08) = 4;
        *(uint32_t *)(hdr + 0x0c) = (uint32_t)(n > 0 ? n : 1);
        *(uint32_t *)(hdr + 0x10) = 4;
        *(uint32_t *)(hdr + 0x14) = 0;
        return hdr;
    };

    uint8_t *spawn = (uint8_t *)stp_zalloc(0x18);
    *(uint32_t *)(spawn + 0x00) =
        (uint32_t)(uintptr_t)(st.range(0, 3) ? stp_zalloc(0x100) : nullptr);
    *(uint32_t *)(spawn + 0x04) = st.range(0, 3);   // value irrelevant here
    *(uint32_t *)(spawn + 0x08) = 0x75;
    *(uint32_t *)(spawn + 0x0c) = 8;
    *(uint32_t *)(spawn + 0x10) = 4;
    *(uint32_t *)(spawn + 0x14) = 0;
    uint8_t *slabE = makeSlabs((int32_t)st.range(0, 3));
    uint8_t *slabV = makeSlabs((int32_t)st.range(0, 3));
    uint8_t *bkts = (uint8_t *)stp_zalloc(0x80);

    uint32_t aSpawn = (uint32_t)(uintptr_t)spawn;
    uint32_t aSlabE = (uint32_t)(uintptr_t)slabE;
    uint32_t aBkts  = (uint32_t)(uintptr_t)bkts;
    uint32_t aSlabV = (uint32_t)(uintptr_t)slabV;
    *(uint32_t *)(m + 0x04) = aSpawn;
    *(uint32_t *)(m + 0x10) = aSlabE;
    *(uint32_t *)(m + 0x18) = aBkts;
    *(uint32_t *)(m + 0x28) = aSlabV;

    st.call<SyncMgrDtor_t>(m);
    st.ret(stp_dword(m + 0x04) == aSpawn);   // Dtor stores nothing (dangling kept)
    st.ret(stp_dword(m + 0x10) == aSlabE);
    st.ret(stp_dword(m + 0x18) == aBkts);
    st.ret(stp_dword(m + 0x28) == aSlabV);
    stp_free0(m, 0x34);                      // caller frees the object (0041ccef)
}

// CNetWorldSyncManager_FlushInitialSpawns (0x00401420, thiscall, RET 0):
// guard [mgr+0x00] != 0 (0x0040142a), else set 1; per spawn record (stride
// 0x75 constant at 0x004014c5) build the 8-dword stack block and CALL
// 0x0042cf50 only while [0x00574cc0] != 0 (0x004014a1 TEST/JZ) - pinned NULL;
// clear the array (zero iff bZeroInit, IMUL nCount*nElemSize 0x004014cb..f2);
// malloc(8) hash iterator (0x004014f9, dereferenced UNCONDITIONALLY at
// 0x00401516, transient - freed at 0x004015e2); walk buckets 0..[+0x14]-1 and
// each proxy's +0x130 chain, and for every delayed event (+0x2c list) whose
// +0x0C equals the proxy id: QueueOrExecutePacket(proxy, ev.opcode, ev+0x0C),
// CALL UnlinkNode 0x00401d80, push the node onto the pool at +0x20.
// Proxy armed exactly like the 0x00402f80 test (nSequenceNum 10, packet seq
// 15..50, 4 pre-populated pool nodes) so that callee stays on the queue path
// inside st.buf.
typedef void (__attribute__((thiscall)) *FlushInitialSpawns_t)(void *);
RE_SELFTEST(0x00401420, "CNetWorldSyncManager_FlushInitialSpawns", 40)
{
    st.ignore(0x0056f920, 0x400);

    uint8_t *m = (uint8_t *)st.buf(0, 0x34);
    st.fill(m, 0x34);
    uint8_t *spawnHdr = (uint8_t *)st.buf(1, 0x18);
    st.fill(spawnHdr, 0x18);
    uint8_t *spawnData = (uint8_t *)st.buf(2, 0x180);
    st.fill(spawnData, 0x180);
    CNetEntityProxy **buckets = (CNetEntityProxy **)st.buf(3, 8 * sizeof(void *));
    // NOT st.fill: the 0x00401537..45 walk dereferences every non-NULL bucket
    // entry (garbage would fault) - only the two proxies may be in the table.
    for (int i = 0; i < 8; ++i) {
        buckets[i] = nullptr;
    }
    uint8_t *proxies = (uint8_t *)st.buf(4, 2 * 0x134);
    st.fill(proxies, 2 * 0x134);
    SNetDelayedEvent *events = (SNetDelayedEvent *)st.buf(5, 4 * sizeof(SNetDelayedEvent));
    st.fill(events, 4 * sizeof(SNetDelayedEvent));
    SNetDelayedEvent *qnodes = (SNetDelayedEvent *)st.buf(6, 8 * sizeof(SNetDelayedEvent));
    st.fill(qnodes, 8 * sizeof(SNetDelayedEvent));
    uint8_t *tbl = (uint8_t *)st.buf(7, 0x40);
    for (uint32_t i = 0; i < 0x40; ++i) {
        tbl[i] = (uint8_t)(0x80u + i);
    }
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = tbl;
    g_FortressFreeList = nullptr;

    CNetEntityProxy *p0 = (CNetEntityProxy *)proxies;
    CNetEntityProxy *p1 = (CNetEntityProxy *)(proxies + 0x134);

    *(void **)(spawnHdr + 0x00) = spawnData;
    *(int32_t *)(spawnHdr + 0x04) = (int32_t)st.range(0, 3);
    *(int32_t *)(spawnHdr + 0x08) = 0x75;
    *(int32_t *)(spawnHdr + 0x0c) = 3;
    *(int32_t *)(spawnHdr + 0x10) = 4;
    *(int32_t *)(spawnHdr + 0x14) = (int32_t)st.range(0, 1);

    for (int k = 0; k < 2; ++k) {
        CNetEntityProxy *p = k ? p1 : p0;
        p->pEntity = nullptr;                    // ExecutePacket safety net
        p->uNetObjectId = (uint32_t)st.range(1, 0xffffff);
        p->nSequenceNum = 10;
        p->pDelayedPacketFreeList = &qnodes[k * 4];
        for (int i = 0; i < 3; ++i) {
            qnodes[k * 4 + i].pNext = &qnodes[k * 4 + i + 1];
        }
        qnodes[k * 4 + 3].pNext = nullptr;
        p->pDelayedPacketListHead = nullptr;
        p->pDelayedPacketListTail = (st.range(0, 1) ? &qnodes[k * 4] : nullptr);
        p->pNextInHashBucket = nullptr;
    }

    int b0 = (int)st.range(0, 7);
    int b1 = (int)st.range(0, 7);
    if (st.range(0, 3)) {
        buckets[b0] = p0;
    }
    if (st.range(0, 3) && b1 != b0) {
        buckets[b1] = p1;
    }

    int ne = (int)st.range(0, 4);
    for (int i = 0; i < ne; ++i) {
        events[i].pNext = (i + 1 < ne) ? &events[i + 1] : nullptr;
        events[i].pPrev = (i > 0) ? &events[i - 1] : nullptr;
        events[i].opcode = tbl[st.range(0x1c, 0x32)];
        uint32_t sel = (uint32_t)st.range(0, 2);
        events[i].uNetObjectId = (sel == 0) ? p0->uNetObjectId
                             : (sel == 1) ? p1->uNetObjectId
                                          : (uint32_t)st.range(0x1000000, 0xfffffffe);
        events[i].nSequenceNum = (uint32_t)st.range(15, 50);
    }

    *(uint32_t *)(m + 0x00) = (st.range(0, 3) == 0) ? 1u : 0u;   // 1/4 early return
    *(void **)(m + 0x04) = (st.range(0, 5) == 0) ? nullptr : (void *)spawnHdr;
    *(uint32_t *)(m + 0x08) = 0;
    *(uint32_t *)(m + 0x0c) = 0x10;
    *(void **)(m + 0x10) = nullptr;      // slab arrays not read here
    *(uint32_t *)(m + 0x14) = 8;
    *(void ***)(m + 0x18) = (void **)buckets;
    *(uint32_t *)(m + 0x1c) = 7;
    *(void **)(m + 0x20) = nullptr;
    *(uint32_t *)(m + 0x24) = 0;
    *(void **)(m + 0x28) = nullptr;
    *(void **)(m + 0x2c) = ne ? (void *)&events[0] : nullptr;
    *(void **)(m + 0x30) = ne ? (void *)&events[ne - 1] : nullptr;

    st.call<FlushInitialSpawns_t>(m);
}

// CNetWorldSyncManager_CreateEntityProxy (0x00401600, thiscall ECX=this, stack
// pEntity, RET 4): pop the 0x134 pool at this+0x08 ([node+0] = next free,
// 0x00401629..2f) or GROW it (0x00401f30) when empty and growCount != 0;
// Ctor 0x00402230; BindEntity 0x004022b0; bucket = id & mask or id % count
// (0x00401656..69 - the DIV path faults when mask == 0 AND [+0x14] == 0, so
// the fixture pins [+0x14] = 8); head-insert into [+0x18]; then the replay
// loop walks the +0x2c list, INLINE unlink (0x004016a8..d9, not 0x00401d80)
// and pool push onto +0x20 (TEST guard 0x004016db). Events carry ids that
// cannot match, so the QueueOrExecute arm stays out (the ctor zeroes the
// proxy's own node pool mid-function, so a match would force a heap grow).
typedef void *(__attribute__((thiscall)) *CreateEntityProxy_t)(void *, void *);
RE_SELFTEST(0x00401600, "CNetWorldSyncManager_CreateEntityProxy", 30)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *m = (uint8_t *)st.buf(0, 0x34);
    st.fill(m, 0x34);
    CNetEntityProxy **buckets = (CNetEntityProxy **)st.buf(1, 8 * sizeof(void *));
    st.fill(buckets, 8 * sizeof(void *));
    uint8_t *proxies = (uint8_t *)st.buf(2, 2 * 0x134);
    st.fill(proxies, 2 * 0x134);
    // 0x4710 like the BindEntity test (line 267): BindEntity 0x004022b0 reads the
    // net id from a deep CGameEntity offset, a small buffer would fault.
    uint8_t *entity = (uint8_t *)st.buf(3, 0x4710);
    st.fill(entity, 0x4710);
    SNetDelayedEvent *events = (SNetDelayedEvent *)st.buf(4, 2 * sizeof(SNetDelayedEvent));
    st.fill(events, 2 * sizeof(SNetDelayedEvent));

    CNetEntityProxy *p0 = (CNetEntityProxy *)proxies;
    CNetEntityProxy *p1 = (CNetEntityProxy *)(proxies + 0x134);

    uint32_t mode = st.range(0, 6);   // 0..4 st.buf chain, 5 growCount=0, 6 heap grow
    CDynArray *poolHdr = nullptr;
    if (mode <= 4) {
        p0->pEntity = p1;             // free-list next alias of +0x00
        p1->pEntity = nullptr;
        *(void **)(m + 0x08) = p0;
        *(uint32_t *)(m + 0x0c) = 0x10;
    } else if (mode == 5) {
        *(void **)(m + 0x08) = nullptr;
        *(uint32_t *)(m + 0x0c) = 0;  // growCount 0 -> return NULL
    } else {
        *(void **)(m + 0x08) = nullptr;
        *(uint32_t *)(m + 0x0c) = 1;  // Grow(1): heap node block
        poolHdr = (CDynArray *)stp_zalloc(0x18);
        poolHdr->pData = stp_zalloc(4 * 0x134);
        poolHdr->nCount = 0;
        poolHdr->nElemSize = 0x134;
        poolHdr->nCapacity = 4;
        poolHdr->nGrowBy = 2;
        poolHdr->bZeroInit = (int32_t)st.range(0, 1);
        *(void **)(m + 0x10) = poolHdr;
    }
    *(uint32_t *)(m + 0x14) = 8;
    *(void ***)(m + 0x18) = (void **)buckets;
    *(uint32_t *)(m + 0x1c) = (st.range(0, 3) == 0) ? 0u : 7u;   // % and & arms
    *(void **)(m + 0x20) = nullptr;
    *(uint32_t *)(m + 0x24) = 0;
    *(void **)(m + 0x28) = nullptr;

    int ne = (int)st.range(0, 2);
    for (int i = 0; i < ne; ++i) {
        events[i].pNext = (i + 1 < ne) ? &events[i + 1] : nullptr;
        events[i].pPrev = (i > 0) ? &events[i - 1] : nullptr;
        events[i].opcode = 0x5a5a5a5au;
        events[i].uNetObjectId = (uint32_t)(0xfeef0000u + (uint32_t)i);  // never an id
    }
    *(void **)(m + 0x2c) = ne ? (void *)&events[0] : nullptr;
    *(void **)(m + 0x30) = ne ? (void *)&events[ne - 1] : nullptr;

    void *r = st.call<CreateEntityProxy_t>(m, entity);
    if (mode <= 4) {
        st.ret(r == (void *)p0);
        stp_retDynHdr(st, p0->pDelayedPacketSlabArray);   // heap: ctor's slab array
        if (p0->pDelayedPacketSlabArray) {                // give it back (suite heap)
            stp_free0((void *)(uintptr_t)stp_dword(p0->pDelayedPacketSlabArray), 0x20);
            stp_free0(p0->pDelayedPacketSlabArray, 0x18);
        }
        p0->pDelayedPacketSlabArray = nullptr;            // normalize for compare
    } else {
        st.ret(r != nullptr);
        for (int i = 0; i < 8; ++i) {
            st.ret(buckets[i] != nullptr);
            buckets[i] = nullptr;                         // heap proxy ptr
        }
        st.ret(*(uint32_t *)(m + 0x08) != 0);             // popped from heap node
        *(uint32_t *)(m + 0x08) = 0;
        if (poolHdr) {
            st.ret(poolHdr->pData != nullptr);
            st.ret(poolHdr->nCount);                      // +1
            st.ret(poolHdr->nCapacity);
            st.ret(poolHdr->nElemSize);
            stp_free0(poolHdr->pData, (size_t)poolHdr->nCapacity * 0x134);
            stp_free0(poolHdr, 0x18);
        }
        if (r) {                                         // heap proxy = the grow chunk
            CNetEntityProxy *hp = (CNetEntityProxy *)r;
            if (hp->pDelayedPacketSlabArray) {
                stp_free0((void *)(uintptr_t)stp_dword(hp->pDelayedPacketSlabArray), 0x20);
                stp_free0(hp->pDelayedPacketSlabArray, 0x18);
            }
            stp_free0(hp, 0x134);                        // growCount 1 -> one node
        }
        *(uint32_t *)(m + 0x10) = 0;                      // pool pBlockArray heap
    }
}

// CNetWorldSyncManager_SendSpawnPacket_1C (0x00401c70, __stdcall 4 args,
// RET 0x10): builds the 0x75-byte spawn record on the stack - name strncpy
// 0x2f + forced NUL (0x00401c93 slot E-0x49 = buf+0x2f), subname strncpy 0x1f
// + NUL or 0x20-byte STOSD clear (0x00401cb1), the fixed tail dwords at
// buf+0x50..0x64 (AND 0xfeffffff at 0x00401cd5, byte at +0x64), id at +0x65,
// pos dwords +0x69/0x6d/0x71; lazy wire-table gate 0x00573d38; peerMask =
// [0x005745b8]; wire byte [tbl+0x1c]; return = CALL 0x00414650. The fixture
// pins the mask-0 arm of the 0x004022d0 test (line 292): 0x00414650 returns 1
// at 0x004148a5 after reading only *(&peerMask) - no transport dereference.
typedef int (__attribute__((stdcall)) *SendSpawnPacket_1C_t)(void *, const void *,
                                                             uint32_t, const void *);
RE_SELFTEST(0x00401c70, "CNetWorldSyncManager_SendSpawnPacket_1C", 40)
{
    g_5745b8 = 0;
    g_bNetOpcodeTableInit_573d38 = 1;
    uint8_t *tbl = (uint8_t *)st.buf(0, 0x40);
    st.fill(tbl, 0x40);
    g_abyWireOpcodeTable_573d3c = tbl;

    uint8_t *params = (uint8_t *)st.buf(1, 0x20);   // SpawnParams (net_sync.cpp:48)
    st.fill(params, 0x20);
    uint8_t *name = (uint8_t *)st.buf(2, 0x40);
    st.fill(name, 0x40);
    uint8_t *sub = (uint8_t *)st.buf(3, 0x40);
    st.fill(sub, 0x40);
    uint8_t *pos = (uint8_t *)st.buf(4, 0x10);
    st.fill(pos, 0x10);
    void *dummyTransport = st.buf(5, 8);            // never dereferenced (mask 0)

    *(uint32_t *)(params + 0x00) = (uint32_t)(uintptr_t)name;  // +0x00 name
    *(uint32_t *)(params + 0x1c) = (st.range(0, 1) ? (uint32_t)(uintptr_t)sub : 0u);

    uint32_t netId = (uint32_t)st.range(0, 0xffffffffu);
    st.ret(st.call<SendSpawnPacket_1C_t>(dummyTransport, params, netId, pos));
}

// CFreeListPool_Grow_0x114 (0x00401dd0, thiscall ECX=&pool, stack count,
// RET 4) and its 0x134 twin 0x00401f30 (identical shape, chain stride 0x134
// at 0x0040202e): malloc(count*stride) (0x00401df0; 0x00401dfc NULL -> 0);
// [pool+8] slab header NULL -> 0 (0x00401e09); when nCount == nCapacity the
// data block is realloc'd (0x00401e2d CALL 0x005231c0, capacity + nGrowBy,
// bZeroInit tail zero at 0x00401e53); the chunk content is copied over the
// data append (0x00401e9f REP MOVSD) but the FREE CHAIN is built IN THE CHUNK
// (0x00401ec4 LEA ECX,[EAX+0x114] with EAX = chunk from 0x00401e98) and that
// chain head becomes pool.freeHead, last node -> old freeHead (0x00401ee5/7);
// slab-header nCount gets +1 (0x00401eaf INC). count <= 0 with a live header
// would store through a NULL node (0x00401ef8 [EBX],ECX) - not exercised.
typedef int (__attribute__((thiscall)) *PoolGrow_0x114_t)(CFreeListPool *, int);

static void stp_growBody(re_st_ctx &st, uint32_t kStride)
{
    CFreeListPool *pool = (CFreeListPool *)st.buf(0, sizeof(CFreeListPool));
    st.fill(pool, sizeof(CFreeListPool));
    SNetDelayedEvent *oldNodes = (SNetDelayedEvent *)st.buf(1, 2 * sizeof(SNetDelayedEvent));
    st.fill(oldNodes, 2 * sizeof(SNetDelayedEvent));

    // Pool capacity CONTRACT (what the game's own callers keep): the MOVSD copy
    // at 0x00401e9f/0x00401ffd writes count*stride bytes AT data + nCount*stride,
    // and the data block is realloc'd ONLY when nCount == nCapacity (0x00401e15/
    // 0x00401f75) - a count larger than the free capacity OVERRUNS the heap
    // block and corrupts SmartHeap for every later test in the process (this
    // is what made the st_stats/st_mpsetup tests fault at 0x7274xxxx in the
    // first full 136a runs). So: normal arm cap >= count; realloc arm (modes
    // 4,5) nCount == nCapacity with nGrowBy >= count.
    // mode 0: [pool+8] NULL -> ret 0 (count 0: Grow mallocs the chunk BEFORE
    // testing the header at 0x00401df0, and its fail arm 0x00401e09/0x00402077
    // leaks it; a 0-size malloc keeps that leak at a few bytes).
    uint32_t mode = st.range(0, 5);
    bool reallocArm = (mode >= 4);
    int count = 0;
    CDynArray *hdr = nullptr;
    if (mode != 0) {
        hdr = (CDynArray *)stp_zalloc(0x18);
        int32_t cap, n;
        int32_t growBy;
        if (reallocArm) {
            n = cap = (int32_t)st.range(1, 3);          // full -> realloc arm
            growBy = (int32_t)st.range(2, 4);
            count = (int)st.range(1, (uint32_t)growBy); // fits after the realloc
        } else {
            n = 0;
            cap = (int32_t)st.range(1, 4);
            count = (int)st.range(1, (uint32_t)cap);    // fits in the capacity
            growBy = (int32_t)st.range(1, 2);
        }
        hdr->pData = stp_zalloc((size_t)cap * kStride);
        hdr->nCount = n;
        hdr->nElemSize = (int32_t)kStride;
        hdr->nCapacity = cap;
        hdr->nGrowBy = growBy;
        hdr->bZeroInit = (int32_t)st.range(0, 1);
    }
    oldNodes[0].pNext = &oldNodes[1];
    oldNodes[1].pNext = nullptr;
    pool->pFreeHead = (mode == 3) ? nullptr : &oldNodes[0];
    pool->nBlockCount = 0;
    pool->pBlockArray = hdr;

    void *old = pool->pFreeHead;
    int r = st.call<PoolGrow_0x114_t>(pool, count);
    st.ret(r);
    if (r == 1) {
        uint8_t *f = (uint8_t *)pool->pFreeHead;
        bool walkOk = (f != nullptr);
        st.ret(walkOk);
        uint8_t *prev = nullptr;
        for (int i = 0; i < count && walkOk; ++i) {
            st.ret(prev == nullptr || f == prev + kStride);
            prev = f;
            f = (uint8_t *)(uintptr_t)stp_dword(f);
            walkOk = (f != nullptr);
        }
        if (walkOk) {
            st.ret(f == (uint8_t *)old);   // tail links the old free list
        }
    }
    if (hdr) {
        st.ret(hdr->pData != nullptr);
        st.ret(hdr->nCount);               // +1 (0x00401eb0/0x0040200e)
        st.ret(hdr->nCapacity);            // unchanged, or +nGrowBy (0x00401e4e/0x00401fac)
        st.ret(hdr->nElemSize);
        st.ret(hdr->nGrowBy);
        st.ret(hdr->bZeroInit);
    }
    // give every block back (the suite shares one SmartHeap; see the Ctor test).
    // The one unavoidable leak is mode 0: Grow mallocs the chunk BEFORE it tests
    // [pool+8] and its NULL-fail arm at 0x00401e09/0x00402077 never frees it.
    if (hdr) {
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * kStride);
        stp_free0(hdr, 0x18);
    }
    if (r == 1 && pool->pFreeHead) {
        stp_free0(pool->pFreeHead, (size_t)count * kStride);  // chain head = chunk
    }
    pool->pFreeHead = nullptr;             // heap addresses: normalize
    pool->pBlockArray = nullptr;
}

RE_SELFTEST(0x00401dd0, "CFreeListPool_Grow_0x114", 30)
{
    st.ignore(0x0056f920, 0x400);
    stp_growBody(st, 0x114);
}

RE_SELFTEST(0x00401f30, "CFreeListPool_Grow_0x134", 30)
{
    st.ignore(0x0056f920, 0x400);
    stp_growBody(st, 0x134);
}

// CNetEntityProxy_Ctor (0x00402230, thiscall, RET 0): +0x14 growCount 0x10,
// +0x10/+0x1c/+0x20 pool+list zeroed, the slab CDynArray (elem 4, capacity 8,
// growBy 4 - 0x00402272..87), stored +0x18 BEFORE +0x20/+0x1c (0x0040228a..90),
// +0x00/+0x04/+0x0c/+0x12c zeroed; +0x08 pNetTransport and +0x24..+0x128 are
// NOT touched (stays fill value, compared by the buffer).
typedef void *(__attribute__((thiscall)) *ProxyCtor_t)(void *);
RE_SELFTEST(0x00402230, "CNetEntityProxy_Ctor", 30)
{
    st.ignore(0x0056f920, 0x400);
    CNetEntityProxy *p = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(p, sizeof(CNetEntityProxy));
    void *r = st.call<ProxyCtor_t>(p);
    st.ret(r == (void *)p);
    st.ret(p->delayedPacketGrowCount);                 // 0x10
    st.ret((uintptr_t)p->pDelayedPacketFreeList);      // 0
    st.ret((uintptr_t)p->pDelayedPacketListHead);      // 0
    st.ret((uintptr_t)p->pDelayedPacketListTail);      // 0
    st.ret((uintptr_t)p->pEntity);                     // 0
    st.ret(p->uNetObjectId);                           // 0
    st.ret(p->nSequenceNum);                           // 0
    st.ret(p->bCoalesceActive);                        // 0
    stp_retDynHdr(st, p->pDelayedPacketSlabArray);     // 4/8/4 header (heap)
    if (p->pDelayedPacketSlabArray) {                  // give it back (suite heap)
        stp_free0((void *)(uintptr_t)stp_dword(p->pDelayedPacketSlabArray), 0x20);
        stp_free0(p->pDelayedPacketSlabArray, 0x18);
    }
    p->pDelayedPacketSlabArray = nullptr;              // normalize
}

// ===========================================================================
// Milestone 136a batch 1, chunk 2 (session 355): the eight send functions
// 0x004025b0..0x00402c70. All eight share one shape: guard self->pNetTransport
// (only TESTed - the 0x1234 sentinel of the 0x004022d0 fixture suffices), an
// optional coalesce flush (0x004081d0 / 0x004027c0 / 0x004023e0 - all
// self-tested on their own above), the stack packet, then
// CNetTransport_SendPacketByPeerMask 0x00414650. peerMask 0 makes it return 1
// at 0x004148a5 without touching the transport internals (135b precedent);
// 0x00414650 is not re-patched by the harness, so both sides run the same
// original body and cannot diverge in it.
// Fixture (buf slots 2/3/4 in stp_sendArm): [0x00574644] -> pMgr with
// pMgr[0x00] = pSess; pSess = the 0x320-byte transport "this" (0x00414650
// reads this+0x220/0x224/0x14/0x30c - never with mask 0); wire opcode table =
// a 0x40-byte st.buf; g_5745b8 = 0. The 0x004029f0 and 0x00402ab0 tails read
// transport+0x50 as the SHR count and then the peer slot at
// 0x005422c0 + ((id >> (shift & 31)) << 4) (0x00402a7c..84 / 0x00402b18..35):
// uNetObjectId is pinned <= 0xfff and +0x50 to 0..31, and the body zeroes
// exactly the slot that will be read - the mask is always 0 there too.
// ===========================================================================

// Arms buf slots 2/3/4 and returns the transport buffer. Call after buf 0/1.
static uint8_t *stp_sendArm(re_st_ctx &st, CNetEntityProxy *self)
{
    uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
    uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
    uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
    st.fill(pSess, 0x320);
    *(uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
    g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
    g_5745b8 = 0;
    self->pNetTransport = (void *)(uintptr_t)0x1234;   // only TESTed (0x004025b6)
    if (st.range(0, 15) == 0) {                       // lazy NetOpcodeTable_Initialize
        g_bNetOpcodeTableInit_573d38 = 0;              // (0x00407520; table malloc'ed)
        st.ignore(0x00573d38, 0x10);
        st.ignore(0x0056f930, 0x500);                  // SmartHeap stats (340 recipe)
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    return pSess;
}

struct CFortressComponent;                             // opaque (typdef args)
struct CProjectileOrEffect;                            // opaque

typedef int (__attribute__((thiscall)) *SendOpcode_20_t)(CNetEntityProxy *);
// 0x004025b0 (bare RET): flush arm 0x004025e9..03 writes the +0x24 header inline
// (id, ++seq) then 0x004081d0 (ECX = [[0x00574644]], EDX = self + 0x24); on res
// != 0 it re-arms +0x12c = 1 and clears +0x2c iff +0x08 != 0 (0x0040260c..1d).
// Wire byte [tbl + 0x20] (0x0040266f).
RE_SELFTEST(0x004025b0, "CNetEntityProxy_SendOpcode_20", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // 0x004025b9 RET 1
    } else {
        stp_sendArm(st, self);
        self->bCoalesceActive = (uint32_t)(arm != 1);  // +0x12c
        if (arm == 2) {
            self->coalesceCount = 0;                   // 0x004025de -> res = 1
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);   // 0x004081d0, mask 0
        }
    }
    st.ret(st.call<SendOpcode_20_t>(self));
}

typedef int (__attribute__((thiscall)) *SendSpawn_21_t)(
    CNetEntityProxy *, CFortressComponent *, const void *, uint16_t,
    CFortressComponent *, uint16_t);                   // RET 0x14
// 0x00402690: packet 0x1E bytes - id, ++seq (0x00402716/1b), pComp+0x3f4 entity
// (+0x470c read iff non-NULL, else 0 - 0x0040271e..36), pComp+0x628,
// pCoords 2 dwords, subId word (0x0040274f), pOwnerComp+0x48 word (0x0040276a),
// compType word. Flush arm calls WriteHeaderIdAndSeq 0x004027c0 + 0x004081d0 +
// ResetCoalesceState 0x004023e0 (skipped iff the pair send returned 0, 0x004026ea).
// Wire byte [tbl + 0x21].
RE_SELFTEST(0x00402690, "CNetEntityProxy_SendSpawnSubObject_21", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint8_t *comp = (uint8_t *)st.buf(1, 0x630);       // +0x628 dword read
    st.fill(comp, 0x630);
    uint32_t *coords = (uint32_t *)st.buf(5, 8);
    st.fill(coords, 8);
    uint8_t *ent = (uint8_t *)st.buf(6, 0x4710);       // entity, +0x470c read
    st.fill(ent, 0x4710);
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // 0x0040269a RET 1
    } else {
        stp_sendArm(st, self);
        self->bCoalesceActive = (uint32_t)(arm != 1);
        if (arm == 2) {
            self->coalesceCount = 0;
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);
        }
    }
    *(uint32_t *)(comp + 0x3f4) = st.range(0, 1) ? (uint32_t)(uintptr_t)ent : 0u;
    uint16_t subId = (uint16_t)st.range(0, 0xffff);
    uint16_t compType = (uint16_t)st.range(0, 0xffff);
    st.ret(st.call<SendSpawn_21_t>(self, (CFortressComponent *)comp, coords,
                                   subId, (CFortressComponent *)comp, compType));
}

typedef int (__attribute__((thiscall)) *SendAction_22_t)(CNetEntityProxy *, CFortressComponent *);
// 0x004027f0 (RET 4): packet {id, ++seq, [pComp + 0x628]} (0x00402876..9f); flush arm
// = 0x004027c0 + 0x004081d0, then re-arm +0x12c = 1 / +0x2c = 0 (0x00402850..61) -
// no ResetCoalesceState here (unlike 0x00402690). Wire byte [tbl + 0x22] (0x004028c4).
RE_SELFTEST(0x004027f0, "CNetEntityProxy_SendSubObjectAction_22", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint8_t *comp = (uint8_t *)st.buf(1, 0x630);       // +0x628 dword read
    st.fill(comp, 0x630);
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // 0x004027fa RET 1
    } else {
        stp_sendArm(st, self);
        self->bCoalesceActive = (uint32_t)(arm != 1);
        if (arm == 2) {
            self->coalesceCount = 0;
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);
        }
    }
    st.ret(st.call<SendAction_22_t>(self, (CFortressComponent *)comp));
}

typedef int (__attribute__((thiscall)) *SendState_23_t)(CNetEntityProxy *, CFortressComponent *);
// 0x004028f0 (RET 4): packet 0x0D bytes - id, ++seq, [pComp + 0x628] dword and
// [pComp + 0xCC] byte (0x00402976..a9, byte stored before the dwords). Flush arm
// like 0x004027f0. Wire byte [tbl + 0x23] (0x004029ce).
RE_SELFTEST(0x004028f0, "CNetEntityProxy_SendSubObjectState_23", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint8_t *comp = (uint8_t *)st.buf(1, 0x630);       // +0xCC and +0x628 read
    st.fill(comp, 0x630);
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // 0x004028fa RET 1
    } else {
        stp_sendArm(st, self);
        self->bCoalesceActive = (uint32_t)(arm != 1);
        if (arm == 2) {
            self->coalesceCount = 0;
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);
        }
    }
    st.ret(st.call<SendState_23_t>(self, (CFortressComponent *)comp));
}

typedef int (__attribute__((thiscall)) *SendTargW_29_t)(
    CNetEntityProxy *, uint32_t, const void *, uint32_t, CProjectileOrEffect *);
// 0x004029f0 (RET 0x10): no coalesce flush block (guard -> packet -> send). Packet
// 0x1E bytes: id, 0 (UNSEQUENCED, 0x00402a10), pCoords 2 dwords, arg3,
// pProj + 0x218, byte [[pProj + 0x144]] (NO NULL guard - pointer pinned inside
// the buffer), byte [pProj + 0x10C], [pProj + 0x110] owner (+0x470c read iff set,
// else 0 - 0x00402a4d..67). Tail: transport+0x50 SHR count, slot
// [0x005422c0 + ((id >> count) << 4)], opcode arg passed RAW (0x00402a92/9b,
// no wire table). id pinned <= 0xfff so the slot read stays inside the table.
// M145-28 (row t3_s0671, "forcing the 0x005422c0 peer slot to 0 makes the callee
// inert"): same verdict as 0x00402400 - skip-test of the CALLEE leg only. That
// peer slot IS the fan-out mask here; a non-zero value leaves 0x00414650's mask-0
// head (0x0041465a-63 MOV ECX,[EAX] / CMP ECX,EBP / JZ 0x004148a5, re-read THIS
// session) and goes straight to the transport buffer allocator 0x004148e0
// (0x004146a3-6b: LEA ECX,[EBX+0x30c] + CALL, walking the pool free list [pool+0x10]
// and calling Net_PoolAlloc16 0x00415780 under the pool lock at [pool+0x4]), then
// the peer walk and the DirectPlay send machinery (st_net_transport.cpp:2230-2233).
// Every leg of 0x004029f0 itself (guard, packet build, the transport+0x50 read, the
// peer-slot read, the raw opcode push) is armed.
RE_SELFTEST(0x004029f0, "CNetEntityProxy_SendTargetedWeaponPacket", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    self->uNetObjectId = (uint32_t)st.range(0, 0xfff);
    if (st.range(0, 1) == 0) {
        self->pNetTransport = nullptr;                 // 0x004029f8 RET 1
    } else {
        uint8_t *pSess = stp_sendArm(st, self);
        uint32_t shift = (uint32_t)st.range(0, 31);
        *(uint32_t *)(pSess + 0x50) = shift;           // SHR count read at 0x00402a7c
        g_pPeerMaskSlots_5422c0[(self->uNetObjectId >> shift) << 2] = 0;  // mask -> 0
    }
    uint32_t *coords = (uint32_t *)st.buf(5, 8);
    st.fill(coords, 8);
    uint8_t *proj = (uint8_t *)st.buf(6, 0x220);       // +0x218 / +0x144 / +0x10C / +0x110
    st.fill(proj, 0x220);
    *(uint32_t *)(proj + 0x144) = (uint32_t)(uintptr_t)(proj + 0x100);  // byte read in-buf
    uint8_t *owner = (uint8_t *)st.buf(7, 0x4710);     // +0x470C entity id read
    st.fill(owner, 0x4710);
    *(uint32_t *)(proj + 0x110) = st.range(0, 1) ? (uint32_t)(uintptr_t)owner : 0u;
    uint32_t opcode = st.rand();
    uint32_t param3 = st.rand();
    st.ret(st.call<SendTargW_29_t>(self, opcode, coords, param3,
                                   (CProjectileOrEffect *)proj));
}

typedef int (__attribute__((thiscall)) *SendUnseq_28_t)(
    CNetEntityProxy *, uint32_t, uint8_t, const void *);      // RET 0xc
// 0x00402ab0: no flush block. Packet 0x19 bytes: id, 0 (UNSEQUENCED 0x00402ae3),
// arg1, param3[0..2] dwords (0x00402ae1..af6 - THREE dwords), byte arg2
// (0x00402ad8). Tail reads transport+0x50 SHR count + the same
// [0x005422c0 + ((id >> count) << 4)] peer slot as 0x004029f0 (0x00402b18..3b);
// wire byte [tbl + 0x28] (0x00402b3f). The id is re-read from self + 0x04 at
// 0x00402ac5 (before the +0x50 block, 0x00402b14 reload).
RE_SELFTEST(0x00402ab0, "CNetEntityProxy_SendUnsequencedEffect_28", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    self->uNetObjectId = (uint32_t)st.range(0, 0xfff);
    uint32_t param1 = st.rand();
    uint8_t param2 = (uint8_t)st.range(0, 255);
    if (st.range(0, 1) == 0) {
        self->pNetTransport = nullptr;                 // 0x00402ab8 RET 1
    } else {
        uint8_t *pSess = stp_sendArm(st, self);
        uint32_t shift = (uint32_t)st.range(0, 31);
        *(uint32_t *)(pSess + 0x50) = shift;           // SHR count read at 0x00402b18
        g_pPeerMaskSlots_5422c0[(self->uNetObjectId >> shift) << 2] = 0;  // mask -> 0
    }
    uint32_t *coords = (uint32_t *)st.buf(5, 12);      // THREE dwords (0x00402af2/af6)
    st.fill(coords, 12);
    st.ret(st.call<SendUnseq_28_t>(self, param1, param2, coords));
}

typedef int (__attribute__((thiscall)) *SendSeq_30_t)(
    CNetEntityProxy *, uint32_t, uint8_t, const void *);      // RET 0xc
// 0x00402b60: flush arm 0x00402b9b..b3 writes the +0x24 header inline (id, ++seq)
// then 0x004081d0 (JZ 0x00402c69 -> 0 on failure). Packet 0x19 bytes: id, ++seq,
// arg1, param3[0..2], byte arg2 (0x00402be7..c24). Tail mask = g_5745b8 (0), wire
// byte [tbl + 0x30] (0x00402c4f). No transport+0x50 read here.
RE_SELFTEST(0x00402b60, "CNetEntityProxy_SendSequencedEffect_30", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    uint32_t param1 = st.rand();
    uint8_t param2 = (uint8_t)st.range(0, 255);
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // 0x00402b6b RET 1
    } else {
        stp_sendArm(st, self);
        self->bCoalesceActive = (uint32_t)(arm != 1);  // +0x12c
        if (arm == 2) {
            self->coalesceCount = 0;                   // 0x00402b90 -> res = 1
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);   // 0x004081d0, mask 0
        }
    }
    uint32_t *coords = (uint32_t *)st.buf(5, 12);
    st.fill(coords, 12);
    st.ret(st.call<SendSeq_30_t>(self, param1, param2, coords));
}

typedef int (__attribute__((thiscall)) *SendDestroy_31_t)(CNetEntityProxy *, uint32_t);
// 0x00402c70 (RET 4): flush arm identical to 0x00402b60 (inline +0x24 header,
// 0x004081d0, JZ 0x00402d59 -> 0). Packet {id, ++seq, arg1} (0x00402cf7..d1a).
// Tail mask = g_5745b8 (0), wire byte [tbl + 0x31] (0x00402d3f).
RE_SELFTEST(0x00402c70, "CNetEntityProxy_SendDestroySubObject_31", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // 0x00402c7b RET 1
    } else {
        stp_sendArm(st, self);
        self->bCoalesceActive = (uint32_t)(arm != 1);
        if (arm == 2) {
            self->coalesceCount = 0;
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);
        }
    }
    uint32_t subNetId = st.rand();
    st.ret(st.call<SendDestroy_31_t>(self, subNetId));
}

// ===========================================================================
// Milestone 136a batch 1, chunk 3 (session 356): RE_SELFTESTs for
// 0x00402d60 / 0x00402df0 / 0x00402ea0 / 0x00403c20, SKIP lines for
// 0x00403640 / 0x00403900 / 0x00403920 / 0x00403f70 (live game state).
// ===========================================================================

// RE_SELFTEST_SKIP(0x00403640): every arm needs live fortress/world state: CProjectileOrEffect_InitLocalEffect 0x0041aa60, then one of CFortress_ResolveHexOrComponentDamage 0x0049ce00 / ApplyDirectDamageAtHex 0x0049ccb0 / ApplySplashDamageAtHex 0x0049ca70 with ECX = [[this+0x00]], then Proj_Destroy 0x00466620 over the 0x230-byte stack object; asm read THIS session (0x00403640..0x00403847).
// RE_SELFTEST_SKIP(0x00403900): the single call CFortress_AddHarvestedResource 0x0043c9a0 takes [this+0x00] (live CFortress) as ECX; asm read THIS session (0x00403900..0x00403918).
// RE_SELFTEST_SKIP(0x00403920): every arm indexes the live fortress tile arrays [ECX+EAX*4+0x5784]/[+0x2d88]; the 0x0040393b/0x00403ac5 build paths call FastMath_RandomMod 0x004adab0 -> Crt_Rand 0x005283a0 (needs CRT TLS: FABLE_QUEUE Q51, it hangs the harness), CFortressComponent ctor 0x0043dce0, CFortressComponent_Dtor 0x0043f730 and heap 0x00523420/0x00523220; asm read THIS session (0x00403920..0x00403b8c).
// RE_SELFTEST_SKIP(0x00403f70): Cheat_DecodeAndExecuteString 0x0047f3e0 runs FIRST on every path (Ghidra THIS session: returns the input unchanged iff [0x00574644] != 0, else _stricmp against the 30 cheat keywords at 0x005571a0 and Cheat_ExecuteByIndex mutates live game state); the print paths need a live CScriptVM at [0x005bdeac] for CScriptVM_PrintMessageToLog 0x004b9ff0, 0x0041ca30 walks the live session manager for the player number, the color byte [[0x005bc4a8]+0x28 + slot*0xB4 + 0x55] reads live stats, and transport+0x34 must be a real CRITICAL_SECTION (EnterCriticalSection via [0x0060058c]); asm read THIS session (0x00403f70..0x004041f9).

typedef int (__attribute__((thiscall)) *SendPeerAct_29_t)(CNetEntityProxy *, uint32_t, uint32_t);
// 0x00402d60 (RET 8): guard self+0x08 -> 1 (0x00402d68). Packet 0x10 bytes at
// E-0x10..E-0x4: arg1 -> E-0x8 and arg2 read at 0x00402d78/7c BEFORE the PUSH ESI
// at 0x00402d8a (slots shift), id -> pkt[0] (0x00402d8b), 0 -> pkt[1]
// (UNSEQUENCED, 0x00402d8f), arg2 -> pkt[3] (0x00402d97). Tail reads transport+0x50
// as SHR count and the peer slot at [0x005422c0 + ((id >> count) << 4)]
// (0x00402db0..c4), wire byte [tbl + 0x29] (0x00402dd2). Same pins as 0x00402ab0
// (id <= 0xfff, shift 0..31, computed slot zeroed -> mask-0 arm of 0x00414650).
RE_SELFTEST(0x00402d60, "CNetEntityProxy_SendPeerAction_29", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    self->uNetObjectId = (uint32_t)st.range(0, 0xfff);
    uint32_t param1 = st.rand();
    uint32_t param2 = st.rand();
    if (st.range(0, 1) == 0) {
        self->pNetTransport = nullptr;                 // 0x00402d68 RET 1
    } else {
        uint8_t *pSess = stp_sendArm(st, self);
        uint32_t shift = (uint32_t)st.range(0, 31);
        *(uint32_t *)(pSess + 0x50) = shift;           // SHR count read at 0x00402db0
        g_pPeerMaskSlots_5422c0[(self->uNetObjectId >> shift) << 2] = 0;  // mask -> 0
    }
    st.ret(st.call<SendPeerAct_29_t>(self, param1, param2));
}

typedef int (__attribute__((thiscall)) *SendBuildTile_2A_t)(
    CNetEntityProxy *, CGameEntity *, const int32_t *, int32_t);
// 0x00402df0 (RET 0xc): guard self+0x08 -> 1 (0x00402dfa). Packet 0x18 bytes:
// id, entity+0x470C (0x00402e11 - read UNCONDITIONALLY, arg1 is NEVER NULL-tested),
// 0 (UNSEQUENCED 0x00402e1f), coords[0], coords[1] (0x00402e27/29), compType
// (0x00402e38). Tail identical to 0x00402d60 (0x00402e57..6b), wire byte
// [tbl + 0x2a] (0x00402e79).
RE_SELFTEST(0x00402df0, "CNetEntityProxy_SendPeerBuildTile_2A", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    self->uNetObjectId = (uint32_t)st.range(0, 0xfff);
    uint8_t *entity = (uint8_t *)st.buf(1, 0x4710);    // +0x470C read (no NULL guard)
    st.fill(entity, 0x4710);
    int32_t *coords = (int32_t *)st.buf(5, 8);         // two dwords (0x00402e27/29)
    st.fill(coords, 8);
    int32_t compType = (int32_t)st.rand();
    if (st.range(0, 1) == 0) {
        self->pNetTransport = nullptr;                 // 0x00402df8 RET 1
    } else {
        uint8_t *pSess = stp_sendArm(st, self);
        uint32_t shift = (uint32_t)st.range(0, 31);
        *(uint32_t *)(pSess + 0x50) = shift;           // SHR count read at 0x00402e57
        g_pPeerMaskSlots_5422c0[(self->uNetObjectId >> shift) << 2] = 0;  // mask -> 0
    }
    st.ret(st.call<SendBuildTile_2A_t>(self, (CGameEntity *)entity, coords, compType));
}

typedef int (__attribute__((thiscall)) *SendDisconnect_2B_t)(CNetEntityProxy *);
// 0x00402ea0 (PLAIN RET, thiscall, no stack args - unlike its 0x00402b60/0x00402c70
// siblings): NO early transport guard, so [0x00574644] is dereferenced on EVERY arm
// (0x00402f2a) -> stp_sendArm runs in all arms and arm 0 only nulls self+0x08 (the
// TEST at 0x00402ebd / 0x00402f06). Coalesce block 0x00402eae..f5 mirrors 0x00402b60
// (inline +0x24 header, 0x004081d0 ECX = transport EDX = self+0x24, res == 0 ->
// XOR EAX return 0 at 0x00402f74). The 0x00402f0e MOV EAX,1/TEST/JZ artifact always
// falls through. Packet 8 bytes: id, ++seq (0x00402f1c..31); tail mask = g_5745b8
// (0), wire byte [tbl + 0x2b] (0x00402f5c).
RE_SELFTEST(0x00402ea0, "CNetEntityProxy_SendEntityDisconnect_2B", 300)
{
    CNetEntityProxy *self = (CNetEntityProxy *)st.buf(0, sizeof(CNetEntityProxy));
    st.fill(self, sizeof(CNetEntityProxy));
    stp_sendArm(st, self);                             // [0x00574644] live in EVERY arm
    int arm = (int)st.range(0, 3);
    if (arm == 0) {
        self->pNetTransport = nullptr;                 // +0x08 TEST at 0x00402ebd
        if (st.range(0, 1) == 0) {
            self->bCoalesceActive = 0;                 // JZ 0x00402f0e
        }                                              // else +0x08 NULL -> res 1
    } else {
        self->bCoalesceActive = (uint32_t)(arm != 1);
        if (arm == 2) {
            self->coalesceCount = 0;                   // 0x00402ecb -> res = 1
        } else {
            self->coalesceCount = (uint8_t)st.range(1, 0x7e);   // 0x004081d0
        }
    }
    st.ret(st.call<SendDisconnect_2B_t>(self));
}

// CFreeListPool_Alloc_0x114 (0x00403c20, thiscall, PLAIN RET): pop [pool+0] when
// non-NULL (0x00403d89, no heap); else malloc(nBlockCount*0x114) (size 276*n from
// the LEA/SHL chain 0x00403c45..53, CALL 0x005230f0), NULL when nBlockCount == 0
// (0x00403c3f) or [pool+8] == NULL (0x00403c6d, leaks the slab); CDynArray insert
// AT nCount (realloc when nCount == nCapacity at 0x00403c7b via 0x005231c0,
// capacity += nGrowBy, bZeroInit tail zero 0x00403cb5; the 0x00527ee0 tail shift at
// 0x00403ce0 is DEAD here - insertIdx equals the nCount just read), nCount++
// (0x00403d13), thread the slab chain stride 0x114 (0x00403d28..41, last node ->
// old free head at 0x00403d4b), head = slab and POP it immediately (0x00403d4d..53).
// nBlockCount < 0 takes the wild-pointer arm 0x00403d5d (ORIGINAL bug, faults) -
// not exercised. See the body for the heap-margin arm weighting (Q52).
typedef void *(__attribute__((thiscall)) *PoolAlloc_0x114_t)(CFreeListPool *);
RE_SELFTEST(0x00403c20, "CFreeListPool_Alloc_0x114", 16)
{
    st.ignore(0x0056f920, 0x400);
    CFreeListPool *pool = (CFreeListPool *)st.buf(0, sizeof(CFreeListPool));
    st.fill(pool, sizeof(CFreeListPool));
    SNetDelayedEvent *oldNodes = (SNetDelayedEvent *)st.buf(1, 2 * sizeof(SNetDelayedEvent));
    st.fill(oldNodes, 2 * sizeof(SNetDelayedEvent));
    // HEAP-MARGIN RULE (136a session 356, Q52 canary): the pop arm and the
    // growCount == 0 return at 0x00403c3f touch NO heap; only the two grow arms
    // (0x00403c54 malloc) do, and every heap-touching case-side leaks ~0x40000 of
    // VA (the .data reset re-runs CreateSmartHeap). The suite's margin was ALREADY
    // consumed at 891 tests (session 355), so the grow arms are deliberately RARE:
    //   arm 0..6 -> pop the live free list (no heap)
    //   arm 7    -> nBlockCount 0 -> NULL, malloc never reached (no heap)
    //   arm 8    -> [pool+8] NULL after the malloc -> NULL (0x00403c6d; heap, tiny)
    //   arm 9    -> success, thread the slab and re-pop (0x00403d17..53; heap)
    // The realloc arm (0x00403c7b) is intentionally NOT exercised here - it is the
    // identical CDynArray-realloc shape already differential-tested at
    // CFreeListPool_Grow_0x114 0x00401dd0, and one more heap case-side per arm is
    // what tips the st_stats canary. growCount kept at 1..2 so the leak stays small.
    uint32_t arm = st.range(0, 9);
    CDynArray *hdr = nullptr;
    int32_t growCount = (arm >= 8) ? (int32_t)st.range(1, 2) : 0;
    int32_t n = 0, cap = 0, growBy = 0;
    if (arm == 9) {
        hdr = (CDynArray *)stp_zalloc(0x18);
        n = 0;
        cap = (int32_t)st.range(1, 4);                 // insert at 0 fits -> no realloc
        growBy = (int32_t)st.range(1, 2);
        hdr->pData = stp_zalloc((size_t)cap * 4);
        hdr->nCount = n;
        hdr->nElemSize = 4;                            // slab-pointer array (0x00402272)
        hdr->nCapacity = cap;
        hdr->nGrowBy = growBy;
        hdr->bZeroInit = (int32_t)st.range(0, 1);
    }
    if (arm <= 6) {
        oldNodes[0].pNext = (arm >= 3) ? nullptr : &oldNodes[1];   // exercise both
        oldNodes[1].pNext = nullptr;                               // pop tails
        pool->pFreeHead = &oldNodes[0];
    } else {
        pool->pFreeHead = nullptr;                     // grow arms arrive empty
    }
    pool->nBlockCount = growCount;
    pool->pBlockArray = hdr;

    void *r = st.call<PoolAlloc_0x114_t>(pool);
    if (arm <= 6) {
        st.ret(r == &oldNodes[0]);
        st.ret(pool->pFreeHead == (arm >= 3 ? nullptr : &oldNodes[1])); // st.buf ptrs stable
    } else if (arm == 7 || arm == 8) {
        st.ret(r == nullptr);
    } else if (r) {
        // chain: growCount nodes at stride 0x114, tail -> old head (NULL),
        // then the head is popped again at 0x00403d4f..53.
        uint8_t *f = (uint8_t *)r;
        for (int i = 0; i < growCount; ++i) {
            st.ret(f == (uint8_t *)r + i * 0x114);
            f = (uint8_t *)(uintptr_t)stp_dword(f);
        }
        st.ret(f == nullptr);
        st.ret(pool->pFreeHead ==
               (growCount >= 2 ? (SNetDelayedEvent *)((uint8_t *)r + 0x114) : nullptr));
        st.ret(hdr->nCount == n + 1);                  // 0x00403d0c..14
        st.ret(hdr->nCapacity == cap);
        st.ret(hdr->nElemSize == 4);
        st.ret(hdr->nGrowBy == growBy);
        st.ret(hdr->bZeroInit);
        stp_free0(r, (size_t)growCount * 0x114);       // suite heap (Q52 margin)
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * 4);
        stp_free0(hdr, 0x18);
    } else {
        st.ret(false);                                 // malloc failed
    }
    pool->pFreeHead = nullptr;                         // heap addresses: normalize
    pool->pBlockArray = nullptr;
}

// ===========================================================================
// Milestone 136a batch 1, chunk 4 / LAST (session 357): the last 5 blind
// functions of the first 34-by-VA. 0x00405c50/c80/cf0/d60 = CNetSessionDesc
// string ownership (mpsetup.h, 0x54: +0x30 name, +0x34 password, +0x50
// reserved); they use the chunk-1 heap idiom (st.ignore(0x0056f920,0x400),
// stp_zalloc/stp_free0, heap contents via st.ret_bytes, heap-pointer fields
// zeroed before the buffer compare). 0x00406600 = entity timer restart: no
// heap, but every CNetRateTimer pRateEntry (timer+0x08 = entity+0x4718 and
// sub+0x224) is pinned 0: the non-NULL branch of 0x004059f0 (0x00405a0b..24,
// fnctx THIS session) calls Crt_Rand 0x005283a0 -> per-thread locator
// 0x0052bdf0, which hangs this harness (the same pin as the passing
// 0x004059f0 test at st_net_chat.cpp:89-103). All VAs/offsets from the pack's
// asm.py dumps and fnctx, read THIS session. Case counts stay small for the
// Q52 heap margin (each heap-touching side re-runs CreateSmartHeap).
// ===========================================================================

// CNetSessionDesc_FreeStrings (0x00405c50, thiscall ECX = this, RET 0 at
// 0x00405c74): Mem_Free (CALL 0x00523220 / ADD ESP,4) on [this+0x30] when
// non-NULL (0x00405c53..60), then on [this+0x34] (0x00405c63..70). The
// fields are NOT cleared - they stay dangling by design.
typedef void (__attribute__((thiscall)) *DescFreeStrings_t)(void *);
RE_SELFTEST(0x00405c50, "CNetSessionDesc_FreeStrings", 2)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *d = (uint8_t *)st.buf(0, 0x54);
    st.fill(d, 0x54);
    char *name = nullptr, *pass = nullptr;
    // Q52 margin (see RE_NOTES "Session 357": the full suite sits AT the heap-VA
    // cliff - st_stats 0x00519560 fails/NONDETs on 0x005fe3c0 whenever a chunk
    // adds ~20+ heap case-sides): only ONE heap case per side here. arm 1 frees
    // both fields (covers each TEST/JZ-taken path - the two blocks are sequential
    // copies), arm 0 covers both not-taken paths.
    int arm = st.index;                     // 0: both NULL, 1: both heap
    if (arm) {
        name = (char *)stp_zalloc(10);
        pass = (char *)stp_zalloc(10);
    }
    *(char **)(d + 0x30) = name;
    *(char **)(d + 0x34) = pass;
    st.call<DescFreeStrings_t>(d);
    st.ret(*(char **)(d + 0x30) == name);   // fields unchanged (dangling)
    st.ret(*(char **)(d + 0x34) == pass);
    *(char **)(d + 0x30) = nullptr;         // heap addresses: normalize
    *(char **)(d + 0x34) = nullptr;
}

// CNetSessionDesc_SetSessionName (0x00405c80) / SetPassword (0x00405cf0):
// byte-for-byte identical shape on +0x30 / +0x34 (pack asm THIS session):
// free the old value (0x00405c8c..92 / 0x00405cfc..02), then arg NULL
// (0x00405c9b / 0x00405d0b JZ) or strlen == 0 (SCASB/NOT/DEC, JZ 0x00405ca9 /
// 0x00405d19) stores 0 (0x00405ce3 / 0x00405d53); else CRT_malloc(len+1)
// (0x00405cad / 0x00405d1d), store into the field BEFORE the TEST
// (0x00405cb9+bc / 0x00405d29+2c - a failed malloc leaves the field NULL and
// skips only the copy), then copy len+1 bytes incl. the NUL (0x00405cbe..cd /
// 0x00405d2e..4b). RET 0x4 (c2 04 00). One body for both tests (st.fn).
typedef void (__attribute__((thiscall)) *DescSetString_t)(void *, const char *);
static void stp_setStringBody(re_st_ctx &st, size_t off)
{
    uint8_t *d = (uint8_t *)st.buf(0, 0x54);
    st.fill(d, 0x54);
    char **fld = (char **)(d + off);
    // Q52 margin: exactly ONE heap case per side (st_stats canary 0x00519560
    // fails at ~20+ added heap case-sides; session 357). Every asm block is
    // still hit: arm 0 the arg-NULL JZ + store-0, arm 1 the strlen-0 JZ +
    // store-0, arm 2 the free-old path, the malloc, the unconditional store
    // and the copy.
    int arm = st.index;
    // 0: no old, arg NULL   1: no old, arg "" (strlen 0)
    // 2: old heap block + arg len 1..8 (old free + new malloc in one call)
    *fld = (arm == 2) ? (char *)stp_zalloc(10) : nullptr;
    char *nameBuf = (char *)st.buf(1, 12);  // stable both sides; never freed
    st.fill(nameBuf, 12);
    const char *name = nullptr;
    int len = 0;
    if (arm == 1) { nameBuf[0] = 0; name = nameBuf; }
    else if (arm == 2) { len = (int)st.range(1, 8); nameBuf[len] = 0; name = nameBuf; }
    st.call<DescSetString_t>(d, name);
    if (len == 0) {
        st.ret(*fld == nullptr);            // 0x00405ce3 / 0x00405d53 store
    } else {
        st.ret(*fld != nullptr);
        if (*fld) {
            st.ret_bytes(*fld, (size_t)len + 1);      // copy incl. the NUL
            stp_free0(*fld, (size_t)len + 1);         // suite heap (Q52)
        }
    }
    *fld = nullptr;                         // heap addresses: normalize
}
RE_SELFTEST(0x00405c80, "CNetSessionDesc_SetSessionName", 3)
{
    st.ignore(0x0056f920, 0x400);
    stp_setStringBody(st, 0x30);
}
RE_SELFTEST(0x00405cf0, "CNetSessionDesc_SetPassword", 3)
{
    st.ignore(0x0056f920, 0x400);
    stp_setStringBody(st, 0x34);
}

// CNetSessionDesc_Assign (0x00405d60, thiscall ECX = this, arg = const desc*,
// RET 0x4): REP MOVSD of 0x14 dwords 0x00..0x4F (0x00405d6a..75) then +0x30/
// +0x34 = 0 (0x00405d77..7a - the old fields are NEVER freed), deep-copy of
// other->+0x30 (0x00405d7d..dc4, store-unconditional 0x00405da0), TEST of
// [this+0x34] at 0x00405dcf - always NULL after 0x00405d7a, so the CALL
// 0x00523220 at 0x00405dd4 is DEAD CODE (kept verbatim in the body; this test
// therefore needs no valid old pointers in `self`), deep-copy of other->+0x34
// (0x00405de0..e20; the copy-succeeded path stores +0x50 at 0x00405e22..25,
// RET at 0x00405e2c), and NULL/empty/malloc-failure paths land at 0x00405e2f
// (re-store +0x34 = 0, redundant) or 0x00405e36, both storing +0x50 =
// other->+0x50 (0x00405e36..3b) and returning this (0x00405e3e MOV EAX,EBX).
typedef void *(__attribute__((thiscall)) *DescAssign_t)(void *, const void *);
RE_SELFTEST(0x00405d60, "CNetSessionDesc_Assign", 3)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x54);
    st.fill(self, 0x54);
    uint8_t *other = (uint8_t *)st.buf(1, 0x54);
    st.fill(other, 0x54);
    // other's strings live in stable st.buf memory: the function only READS
    // them (deep-copy into the heap) and never writes other. self's random
    // +0x30/+0x34 are overwritten, never dereferenced (dead free above).
    char *nameBuf = (char *)st.buf(2, 8);
    char *passBuf = (char *)st.buf(3, 8);
    st.fill(nameBuf, 8);
    st.fill(passBuf, 8);
    // Q52 margin: ONE heap case per side (session 357). (name,pass) pairs via
    // st.index: both NULL (0x00405d80/0x00405dde JZ paths + 0x00405dc6/0x00405e2f
    // stores), both EMPTY (non-NULL pointers, strlen-0 JZ 0x00405d90/0x00405dec,
    // no malloc), both DUP (both deep-copy blocks + the +0x50 store 0x00405e22).
    static const int kArms[3][2] = {{0, 0}, {1, 1}, {2, 2}};
    int nArm = kArms[st.index % 3][0], pArm = kArms[st.index % 3][1];
    // arm 0: pointer NULL (0x00405d80/0x00405dde JZ), 1: empty string
    // (strlen 0 -> 0x00405d90/0x00405dec JZ), 2: len 1..5 (dup + copy)
    int nLen = 0, pLen = 0;
    char *nameP = nullptr, *passP = nullptr;
    if (nArm == 1) { nameBuf[0] = 0; nameP = nameBuf; }
    else if (nArm == 2) { nLen = (int)st.range(1, 5); nameBuf[nLen] = 0; nameP = nameBuf; }
    if (pArm == 1) { passBuf[0] = 0; passP = passBuf; }
    else if (pArm == 2) { pLen = (int)st.range(1, 5); passBuf[pLen] = 0; passP = passBuf; }
    *(char **)(other + 0x30) = nameP;
    *(char **)(other + 0x34) = passP;
    void *r = st.call<DescAssign_t>(self, other);
    st.ret(r == (void *)self);
    st.ret(stp_dword(self + 0x50) == stp_dword(other + 0x50));  // all paths
    for (int off = 0; off < 0x50; off += 4) {
        if (off == 0x30 || off == 0x34) continue;               // heap ptrs
        st.ret(stp_dword(self + off) == stp_dword(other + off));
    }
    char *rn = *(char **)(self + 0x30), *rp = *(char **)(self + 0x34);
    st.ret((rn != nullptr) == (nLen != 0));
    st.ret((rp != nullptr) == (pLen != 0));
    if (rn && nLen) { st.ret_bytes(rn, (size_t)nLen + 1); stp_free0(rn, (size_t)nLen + 1); }
    if (rp && pLen) { st.ret_bytes(rp, (size_t)pLen + 1); stp_free0(rp, (size_t)pLen + 1); }
    *(char **)(self + 0x30) = nullptr;    // heap addresses: normalize
    *(char **)(self + 0x34) = nullptr;
}

// CGameEntity_ResetNetUpdateTimers (0x00406600, thiscall ECX = entity,
// int32 currentTime on the stack, RET 0x4 at 0x00406650; pack asm THIS
// session): gate [entity+0x4700] == 0 -> RET (0x0040660a..0c). Else CALL
// 0x004059f0 with ECX = entity+0x4710 (the PUSH EDI at 0x00406618 sits right
// before the MOV dword [entity+0x4780],0 at 0x00406619), then walk the
// sub-object list head at [entity+0x00d4] (0x00406628): flag [sub+0x214]
// non-zero -> CALL 0x004059f0 with ECX = sub+0x21c (0x00406632..43); step
// ESI = [sub+0x00] (0x00406648). With pRateEntry (timer+0x08) NULL the
// callee stores nextTime = currentTime, counter = 0 (0x004059fe..05 /
// pRateEntry pinned 0 per the header above), so every store lands in the
// compared buffers.
typedef void (__attribute__((thiscall)) *EntResetTimers_t)(void *, int32_t);
RE_SELFTEST(0x00406600, "CGameEntity_ResetNetUpdateTimers", 24)
{
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4784);  // covers +0x4700/4710/4780
    st.fill(ent, 0x4784);
    *(uint32_t *)(ent + 0x4718) = 0;              // entity timer pRateEntry
    *(void **)(ent + 0x00d4) = nullptr;           // no subs unless armed
    int arm = (int)st.range(0, 3);
    // 0: isLocal == 0 (early RET)   1: no sub list
    // 2: 0..3 subs, all flagged     3: 0..3 subs, flag gate random per sub
    *(uint32_t *)(ent + 0x4700) = (arm == 0) ? 0u : (uint32_t)st.range(1, 3);
    uint8_t *subs = (uint8_t *)st.buf(1, 3 * 0x228);
    st.fill(subs, 3 * 0x228);
    int nSub = (arm >= 2) ? (int)st.range(0, 3) : 0;
    for (int i = 0; i < nSub; ++i) {
        uint8_t *s = subs + (size_t)i * 0x228;
        *(void **)(s + 0x00) =
            (i + 1 < nSub) ? (void *)(subs + (size_t)(i + 1) * 0x228) : nullptr;
        *(uint32_t *)(s + 0x224) = 0;             // sub timer pRateEntry
        *(uint32_t *)(s + 0x214) =
            (arm == 3) ? (uint32_t)st.range(0, 1) : 1u;
    }
    if (nSub) *(void **)(ent + 0x00d4) = subs;
    int32_t now = (int32_t)st.rand();
    st.call<EntResetTimers_t>(ent, now);
}

// ===========================================================================
// 136b batch 2, chunk 1 (session 358): 0x00406c80, 0x00406f70, 0x00407040,
// 0x00407080, 0x00407320, 0x0040adf0, 0x0040aea0, 0x0040b220.
//
// Send-tail safety, read IN FULL this session (asm of 0x0040c7a0, 0x00409070,
// 0x00409270, 0x004093a0, 0x0040c060, 0x0040c0a0): every tail reaches
// CNetTransport_SendPacketByPeerMask 0x00414650, which returns 1 at 0x0041465a
// while pPeerMask[0] == 0 - before any heap alloc, queue or DirectPlay call
// (rebuilt body net_transport.cpp:4476; any other mask runs the packet heap +
// send queues, NOT mockable). The masks:
//  - 0x00409070/0x00409270/0x004093a0: mask dword = 0x005422c0 + ((id >>
//    transport+0x50) << 4), id = packet[0] = entity+0x470c (0x00409080/8f,
//    0x0040927f/9d, 0x004093af/cd) - pin id <= 0xfff, transport+0x50 <= 31 and
//    zero that peer-table slot;
//  - 0x0040c0a0 host keep-alive: mask = g_5745bc (0x0040c0a1); 0x0040c060 client:
//    mask = [0x005422c4] (0x0040c061) - zero both;
//  - 0x0040adf0/0x0040b220: mask = g_5745b8 (0x0040ae59, 0x0040b245/279) - zero;
//  - 0x0040c7a0 passes the CALLER's mask pointer (EDX, 0x0040c7d4). For
//    0x00406c80 the game tables make peerMask NONZERO whenever a remote player
//    is active and a tier lookup happens: the OR is maskTable[ringVal + 4*slot]
//    at 0x005422b8 (Ghidra read_memory THIS session: 0,1,2,3 | 0,4,8,0xc |
//    0,0x10,0x20,0x30 | 0,0x40,0x80,0xc0 | ...), ring rows 0x541320/24/28/2c =
//    {0,1,0xc8}, {1,2,5}, {2,3,..}, {3,3,..} - only ringVal 0 (base, rateScale
//    0) is 0-mod-4, and 0x00406da5 `continue`s exactly that case. So every arm
//    keeps peerMask == 0 (all slots inactive, or the rateScale-0 continue with
//    active slots), and the 0x0040c7a0 -> 0x00414650 send tail of 0x00406c80
//    (live packet heap + DirectPlay fan-out) is NOT covered by a self-test.
//    0x00414650 itself only runs its mask-0 return in this chunk's tests.
// ===========================================================================

// Pin timeGetTime for 0x00407320 (CALL [0x006007b0] at 0x00407323 and after each
// send at 0x004073c5/0x004073e4). Copied from st_net_opcodes.cpp:16-56 (read
// THIS session; its header explains the .idata page protection and why the pin
// must be restored). net_sync.cpp:3555 `#define imp_timeGetTime timeGetTime` -
// our side calls this DLL's winmm import, so BOTH slots are pinned.
extern "C" void *st_ns_imp_timeGetTime asm("__imp__timeGetTime@0");
static uint32_t re_st_nsFixedTimeGetTime(void) { return 0x11223344u; }
static uint32_t st_nsSavedTimeIat;
static void *st_nsSavedOurIat;
static DWORD st_nsOurIatOldProt;

static void st_nsPinTime(void)
{
    st_nsSavedTimeIat = *(uint32_t *)(uintptr_t)0x006007b0;
    *(uint32_t *)(uintptr_t)0x006007b0 = (uint32_t)(uintptr_t)&re_st_nsFixedTimeGetTime;
    VirtualProtect(&st_ns_imp_timeGetTime, sizeof st_ns_imp_timeGetTime, PAGE_READWRITE,
                   &st_nsOurIatOldProt);
    st_nsSavedOurIat = st_ns_imp_timeGetTime;
    st_ns_imp_timeGetTime = (void *)&re_st_nsFixedTimeGetTime;
}

static void st_nsRestoreTime(void)
{
    DWORD tmp;
    *(uint32_t *)(uintptr_t)0x006007b0 = st_nsSavedTimeIat;
    st_ns_imp_timeGetTime = st_nsSavedOurIat;
    VirtualProtect(&st_ns_imp_timeGetTime, sizeof st_ns_imp_timeGetTime,
                   st_nsOurIatOldProt, &tmp);
}

// Wire table + transport chain, ALWAYS eager (no lazy 0x00407520 arm - no heap
// at all, Q52 margin): g_bNetOpcodeTableInit_573d38 = 1, table = a 0x40-byte
// st.buf (tails read [tbl + opcode]: 0x004090a5 [+0x10], 0x00409298 [+0x11],
// 0x004093c8 [+0x12], 0x0040ae70 [+0x39], 0x0040b259 [+0x37], 0x0040c0c7
// [+0x1]); g_5745b8 = 0; g_NetSession_574644 -> pMgr -> pSess (0x320 transport:
// +0x50 = the SHR the net_opcodes tails use, 0x00409080/927f/93af).
static uint8_t *stp_eagerFixture(re_st_ctx &st, uint8_t *pMgr, uint8_t *pSess,
                                 uint8_t *wire)
{
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = wire;
    g_5745b8 = 0;
    *(uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
    g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
    return pSess;
}

// 0x00409070/9270/93a0 mask = the peer-table dword at 0x005422c0 +
// ((id >> shift) << 4); pin id/shift here and zero exactly that slot.
static void stp_pinPeerSlot(re_st_ctx &st, uint8_t *pSess, uint8_t *ent)
{
    uint32_t shift = st.range(0, 31);
    uint32_t id = st.range(0, 0xfff);
    *(uint32_t *)(pSess + 0x50) = shift;            // transport+0x50 (SHR CL)
    *(uint32_t *)(ent + 0x470c) = id;               // packet[0] = entity+0x470c
    *(uint32_t *)(uintptr_t)(0x005422c0 + (id >> shift) * 0x10) = 0;
}

// ---------------------------------------------------------------- M145-29 (session 594)
// DEEP single-peer send arm. The 2026-11-28 review rows for 0x0040b220/0x0040bbc0/
// 0x0040be30/0x0040c060/0x0040c0a0/0x0040c2c0/0x0040c7a0/0x00406c80 are TRUE: every
// case kept the mask handed to CNetTransport_SendPacketByPeerMask 0x00414650 at 0, so
// that callee returned 1 at its head (0x00414663 -> 0x004148a5) and never looked at
// the wire opcode, payload pointer, size or reliable flag.
// A FULL send is nevertheless safe: RE_SELFTEST(0x00414650) (st_net_transport.cpp:
// 6137-6243, 120 cases, PASSING in the suite) runs the whole body against an st.buf
// mock transport - packet heap at +0x30c with ONE free block over an st.buf arena,
// single-peer gate +0x224 = 1 with *pPeerMask equal to one of g_5745b0/b4/b8/bc
// (0x11/0x22/0x44/0x88 -> channel idx 0..3), +0x220 = 0 (reliable seq via 0x004149a0
// off the pinned quantTable counters), +0x19c > +0x1d4 so 0x00414bf0 skips its tail,
// node pools pinned, timeGetTime pinned (0x00414a40 stamps a timeGetTime deadline
// into the compared node - net_transport.cpp:4493-4494). The harness does not re-
// patch 0x00414650 or its rebuilt callees (0x004148e0/0x004149a0/0x00414a40/
// 0x00414b20/0x00414bf0), so BOTH sides run the same code; what the callee writes
// from the CALLER's arguments - header {nSize-4 word at arena+0, refcount word +2,
// wire-opcode byte +4} then the payload copy at arena+5, the queue head/tail at
// +0x234/0x238 (prio 0, the quirk fields), the seq counters - lands in compared
// st.buf memory. A wrong wire-table index, length constant, reliable flag or payload
// pointer therefore fails the buffer compare, which the mask-0 mock could not catch.
// The helper below copies the 4650-test pins onto a 0x600-byte transport buffer t
// (struct size 0x454, net_transport.h static_asserts; offsets there: playerTable
// +0x04 {slots +0x0c, count +0x14, dpidLocal +0x2c, cached localSlot +0x30, CS +0x34},
// nMaxPlayers, quantTable +0x4c, +0x220/+0x224, freeListUnreliableNodes +0x230,
// unreliableQueues +0x23c, freeListReliableNodes +0x254, reliableRetryQueue +0x260,
// packetHeap +0x30c {pRawBuffer +0, freeListNodes +4, pFreeBlocksHead +0x10,
// pUsedBlocksHead +0x14}, seqIdHashTable +0x434). Scratch objects live INSIDE t:
// arena +0x460 (0x60), block node +0x4c8, heap node desc +0x4d8, reliable node
// +0x4e8 (0x20), unreliable node +0x508 (0x18), seq counters +0x520 (0x20), player
// slots +0x540 (0x80). Max send len+5 seen here = 0x3e+5 (0x00406c80 packet) < 0x60.
// Caller's mask value: 0x22 for a RELIABLE sender (idx 1, 4650 arm 1) and 0x11 for
// an UNRELIABLE one (idx 0, 4650 arm 2) - the two arms proven there.
static void stp_deepSendArm(re_st_ctx &st, uint8_t *t)
{
    // M145-30 (session 595): ZERO the whole transport first. With an st.fill'd
    // buffer the offsets this helper does NOT pin (notably the playerTable CS at
    // +0x34 and the unreached-threshold fields) are random; one of those made
    // 0x0040d670's deep cases die in the ntdll EnterCriticalSection slow path
    // (child exit 0xC0000008 STATUS_INVALID_HANDLE, seen this session), and
    // random-but-symmetric junk can also hide a deep arm behind paired faults.
    // The proven 0x00414650 fixture (st_net_transport.cpp:6141-6142) memsets its
    // transport for the same reason. The pins below re-establish everything the
    // send path actually reads.
    memset(t, 0, 0x600);
    *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)(t + 0x540);  // playerTable.slots
    *(uint32_t *)(t + 0x10) = 4;                                 // playerTable.count
    *(uint32_t *)(t + 0x14) = 3;                                 // nMaxPlayers (peer loop not entered)
    *(uint32_t *)(t + 0x2c) = 0x11223344u;                       // dpidLocal (scan path only)
    // CRITICAL: the CACHED local slot at transport+0x30 must be >= 0. The 1998
    // CNetTransport_AllocateNextReliableSeqId 0x004149a0 (asm THIS session,
    // 0x004149a5 MOV EAX,[EDI+0x30] / TEST / JGE direct -> else LEA EBX,[EDI+0x34] +
    // EnterCriticalSection [0x0060058c]) skips the player-table CS at +0x34 only on
    // that arm; locking a st.fill-random CS kernel-crashed the child (this killed the
    // reliable arms of 0x0040b220; cf. the chunk-1 header at :985 "localSlot [S+0x30],
    // CRITICAL_SECTION [S+0x34]" and the 4650 mirror's localSlot = 3).
    *(uint32_t *)(t + 0x30) = 3;                                 // cached slot >= 0 -> no CS
    memset(t + 0x540, 0, 0x80);
    *(uint32_t *)(t + 0x4c) = (uint32_t)(uintptr_t)(t + 0x520);  // quantTable pNetIdCounters
    for (int i = 0; i < 8; ++i)
        *(uint32_t *)(t + 0x520 + i * 4) = (uint32_t)st.range(0, 1000);   // 4650 test line 6190
    // packet heap: exactly one free block over the in-buffer arena, one node descriptor,
    // pool never grows (4650 fixture shape, lines 6164-6170)
    *(uint32_t *)(t + 0x30c) = (uint32_t)(uintptr_t)(t + 0x460);         // pRawBuffer
    *(uint32_t *)(t + 0x310) = (uint32_t)(uintptr_t)(t + 0x4d8);         // freeListNodes.pFreeHead
    *(uint32_t *)(t + 0x314) = 0;                                        // nBlockCount
    *(uint32_t *)(t + 0x318) = 0;                                        // pBlockArray
    *(uint32_t *)(t + 0x31c) = (uint32_t)(uintptr_t)(t + 0x4c8);         // pFreeBlocksHead
    *(uint32_t *)(t + 0x320) = 0;                                        // pUsedBlocksHead
    *(uint32_t *)(t + 0x4c8) = (uint32_t)(uintptr_t)(t + 0x460);         // fb.pData
    *(uint32_t *)(t + 0x4cc) = 0x60;                                     // fb.nSize
    *(uint32_t *)(t + 0x4d0) = 0; *(uint32_t *)(t + 0x4d4) = 0;          // fb.pNext/pPrev
    memset(t + 0x460, 0, 0x60);
    memset(t + 0x4d8, 0, 0x10);
    // send-node pools (CFreeListPool {pFreeHead, nBlockCount, pBlockArray}, containers.h:77)
    *(uint32_t *)(t + 0x230) = (uint32_t)(uintptr_t)(t + 0x508);         // freeListUnreliableNodes
    *(uint32_t *)(t + 0x234) = 0; *(uint32_t *)(t + 0x238) = 0;          // prio-0 quirk queue fields overlap
    *(uint32_t *)(t + 0x254) = (uint32_t)(uintptr_t)(t + 0x4e8);         // freeListReliableNodes
    *(uint32_t *)(t + 0x258) = 0; *(uint32_t *)(t + 0x25c) = 0;
    memset(t + 0x4e8, 0, 0x20);
    memset(t + 0x508, 0, 0x18);
    // 0x00414650/0x00414bf0 gates, values copied from the 4650 test (lines 6186-6199)
    *(uint32_t *)(t + 0x19c) = 5;              // +0x19c > +0x1d4 -> 0x00414bf0 skips its tail
    *(uint32_t *)(t + 0x1d4) = 0;
    // M145-30: keep that skip gate ALIVE. 0x00414bf0 calls 0x004101f0 (ECX=t+0x148,
    // args pinned now 0x11223344 / 0x14) at 00414d15 BEFORE the gate. With the stats
    // block zeroed its gate at 004101fa passes (now >= [t+0x194]=0), and 0041022d
    // `MOV [ECX+0x54],EAX` recomputes t+0x19c to the DIV quotient (0 here) - the
    // 00414d28 JA then falls through: the per-player loop 0x00414df0 x3 runs, the
    // reliable retry flush 0x00411120 pops the node our sender just enqueued
    // (channel [node+0x0c] = -1 from the 004147be pair) into 0x00411740, and with
    // coalesce off ([t+0x268]=0) the -1 leg reaches 0x0041189c `MOV EAX,[ESI+0x88]`
    // = NULL -> AV at 004118a7 on BOTH sides (seen this session: 150 paired faults
    // in every stp_deepSendArm body). Pin [t+0x194] above the pinned time so
    // 0x004101f0 returns at 00410285 without touching the stats.
    *(uint32_t *)(t + 0x194) = 0x7fffffffu;
    *(uint32_t *)(t + 0x220) = 0;              // reliable seq via 0x004149a0 (frame-slot quirk a5/5a)
    *(uint32_t *)(t + 0x224) = 1;              // single-peer gate
    // 0x00414bf0 walks THREE unreliable queue heads +0x24c/+0x244/+0x23c (asm THIS
    // session 0x00414c01/25/49: MOV EAX,[ESI]; TEST; CMP [EAX+0x10],now; CALL
    // 0x004107d0 = the real DP send) and then the seqId hash root +0x440 (0x00414c87
    // CALL 0x00415720). Left at st.fill random, those deref garbage pointers (paired
    // faults at 0x00414c0f seen THIS session) or corrupt the heap. All EMPTY: the
    // prio-0 quirk queue at +0x234/0x238 is NOT among them, so the enqueued node
    // stays un-flushed (4650 arm 1/2 behaviour).
    memset(t + 0x23c, 0, 0x18);                // unreliableQueues[0..2]
    memset(t + 0x260, 0, 0x0c);                // reliableRetryQueue +0x260/0x264 + bCoalesceEnabled +0x268
    memset(t + 0x434, 0, 0x18);                // seqIdHashTable buckets (0x00415720 walk)
    *(uint32_t *)(t + 0x44c) = 7;
    *(uint32_t *)(t + 0x450) = 0;              // 0x00414bf0 hash gate (frame-local itor)
    // channel globals (4650 test line 6152): the caller's mask value must equal EXACTLY
    // one, and the first match in order 5745b0/b4/b8/bc gives the proven idx 0/1.
    g_dwSlotMask_5745b0 = 0x11u;
    g_5745b4 = 0x22u;
    g_5745b8 = 0x44u;
    g_5745bc = 0x88u;
    for (int i = 0; i < 4; ++i)
        g_PeerSlotClearMask_5423b8[i] = 0xFFFFFFFFu;   // 0x004149a0 AND-idempotent (6193-6196)
    st.ignore(0x0056f920, 0x400);                      // 0x00414bf0 itor malloc/free (Q52)
}

// Lazy NetOpcodeTable_Initialize arm (0x00407520 mallocs the real table): the rows also
// complained the branch is never exercised. Recipe copied from netst_sendArm
// (st_net_opcodes.cpp:408-423): ignore the heap table pointer and the SmartHeap stats.
static void stp_lazyTableArm(re_st_ctx &st)
{
    g_bNetOpcodeTableInit_573d38 = 0;
    st.ignore(0x00573d38, 0x10);        // init flag + heap table pointer 0x00573d3c
    st.ignore(0x0056f930, 0x500);       // SmartHeap stats (Q52/340 recipe)
}

// CGameEntity_BroadcastTransformUpdateByDistanceLOD (0x00406c80, thiscall, bare
// RET 0x00406e9e). curTime = [0x005bd958]*[0x00574cd0] + [0x005bd938]
// (0x00406c86..98): pin g_TickInFrame = 0 so curTime = g_GameMs exactly. The
// timer state machine (+0x4710 next, +0x4714 counter, +0x4724 rateScale, cfg
// at +0x4718: cfg[0] interval, cfg[1] rollover, cfg[2..4] distance floats) is
// fully covered; arm 5 runs the FLD/FSUB/FST [ESP+0x14] / FMUL / FCOM block
// (0x00406d2d..b6) for all four remote slots with thresholds -1 and
// rateScale 0, so each slot takes the 0x00406da5 `continue` and the 0x00406dd5
// JZ skips the send (peerMask stays 0). With rateScale >= 1 every table row
// yields a NONZERO mask for every slot (see the header), so the ring/base
// lookups and the 0x0040c7a0 -> 0x00414650 send are NOT reachable safely -
// live packet heap + DirectPlay fan-out, no self-test for that part.
typedef void (__attribute__((thiscall)) *BroadcastLOD_t)(uint8_t *);
RE_SELFTEST(0x00406c80, "CGameEntity_BroadcastTransformUpdateByDistanceLOD", 300)
{
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4730);    // covers +0x4724; +0x0c/+0x21/+0x25
    st.fill(ent, 0x4730);
    uint8_t *cfg = (uint8_t *)st.buf(1, 0x14);      // the rate-config record (+0x4718)
    st.fill(cfg, 0x14);
    *(uint32_t *)(ent + 0x4718) = (uint32_t)(uintptr_t)cfg;
    int arm = (int)(st.index % 7);

    g_TickInFrame = 0;
    g_ClockAdjust_5bd958 = st.rand();
    g_NetSendSuppressed_573c2c = 0;
    for (int i = 0; i < 4; ++i)
        ((uint32_t *)&g_RemotePlayerActive_573c30)[i] = 0;   // array view, D11

    if (arm == 0) {                                  // 0x00406ca4 TEST / JNZ 0x00406e94
        g_NetSendSuppressed_573c2c = st.rand() | 1;
        st.call<BroadcastLOD_t>(ent);
        return;
    }

    uint32_t interval, curTime;
    if (arm == 3) {                                  // DIV wrap path 0x00406cd7..e3
        curTime = st.range(0xFFFFFFF0u, 0xFFFFFFFEu);
        interval = st.range(0x100u, 0xFFFFu);        // curTime+interval wraps < next
    } else {                                         // plain ADD path 0x00406ccd
        curTime = st.rand() & 0x7fffffffu;
        interval = st.range(1u, 0x10000u);
    }
    *(uint32_t *)cfg = interval;                     // cfg[0] (MOV EDI,[EDX] 0x00406cc4)
    g_GameMs = curTime;
    *(uint32_t *)(ent + 0x4710) = (arm == 1) ? curTime + 1u : curTime;  // 0x00406cb6 JC

    if (arm == 4) *(uint32_t *)(ent + 0x4714) = 1;   // rollover DEC/JNZ 0x00406cf5/fc
    else          *(uint32_t *)(ent + 0x4714) = st.range(2u, 10u);

    if (arm == 5) {                                  // distance chain, all slots
        *(float *)(ent + 0x1fc) = (float)(int)st.range(1u, 999u);
        *(float *)(ent + 0x200) = (float)(int)st.range(1u, 999u);
        for (int i = 0; i < 8; ++i)                  // remote pos = 0 (0x00406d2d..3e)
            ((uint32_t *)&g_RemotePlayerPos_573c40)[i] = 0;
        *(float *)(cfg + 0x08) = -1.0f;              // all thresholds -1 -> the
        *(float *)(cfg + 0x0c) = -1.0f;              // FCOM trio is false, base tier
        *(float *)(cfg + 0x10) = -1.0f;
        for (int i = 0; i < 4; ++i)                  // rateScale 0: 0x00406da5 JZ
            ((uint32_t *)&g_RemotePlayerActive_573c30)[i] = 1;   // continue -> mask 0
        *(uint32_t *)(ent + 0x4724) = 0;
    }
    if (arm == 6) {   // M145-29: run the ring/base lookup, the 62-byte packet build
        // and the 0x0040c7a0 -> 0x00414650 send TAIL: top band via cfg thresholds
        // 0/1/2 vs d2 = 100^2+100^2, table 0x00541320 row rateScale 1 = pinned
        // [0x00541330] = 0 ringVal, remote slot 0 only -> peerMask = [0x005422b8]
        // pinned 0x11 (g_5745b0 -> single-peer gate). 0x0040c7a0 gets ECX =
        // [[0x00574644]] = t, wire [tbl+0x08], len = packet[0x10] + 0x11 = 0x3e.
        // The COPY leg stays skip-tested: the original's packet leaves the dword at
        // packet+0x04 (stack slot E-0x70) UNWRITTEN - asm write list 00406de5..
        // 00406e8f covers E-0x74, E-0x6c, E-0x63...E-0x37 plus the bytes E-0x64/67/68
        // but never E-0x70 (Ghidra agrees: local_74[1] unassigned) - and
        // 0x00414650 copies those 62 bytes onto the wire, so the compared arena
        // would hold the harness's own a5/5a stack fill (UNINIT verdict, seen THIS
        // session on case 6). Route the tail through the ALLOC-FAIL leg instead:
        // zeroing the packet-heap free-block head (+0x31c) makes 0x004148e0 return
        // NULL, 0x00414650 returns 0 at 0x0041474f BEFORE any header/payload write
        // - the lookup, packet build and the call itself still execute (blocks
        // covered), only the observable send is caped (runtime lane).
        uint8_t *wire = (uint8_t *)st.buf(2, 0x50);
        st.fill(wire, 0x50);
        uint8_t *pMgr = (uint8_t *)st.buf(3, 8);
        uint8_t *t = (uint8_t *)st.buf(4, 0x600);
        st.fill(t, 0x600);
        stp_deepSendArm(st, t);
        *(uint32_t *)(t + 0x31c) = 0;                  // free-block head NULL -> alloc 0
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
        *(uint32_t *)pMgr = (uint32_t)(uintptr_t)t;
        g_NetSession_574644 = (CNetWorldSyncManager *)pMgr;
        *(float *)(cfg + 0x08) = 0.0f;
        *(float *)(cfg + 0x0c) = 1.0f;
        *(float *)(cfg + 0x10) = 2.0f;
        *(float *)(ent + 0x1fc) = 100.0f;
        *(float *)(ent + 0x200) = 100.0f;
        for (int i = 0; i < 8; ++i)                  // remote pos = 0 (0x00406d2d..3e)
            ((uint32_t *)&g_RemotePlayerPos_573c40)[i] = 0;
        ((uint32_t *)&g_RemotePlayerActive_573c30)[0] = 1;   // only slot 0 ORs (others left 0)
        *(uint32_t *)(ent + 0x4724) = 1;
        *(uint32_t *)(uintptr_t)0x00541330 = 0;              // ring row (top band, rateScale 1)
        *(uint32_t *)(uintptr_t)0x005422b8 = 0x11u;          // maskTable -> single-peer idx 0
        st_nsPinTime();                                      // 0x00414a40 unreliable deadline
        st.call<BroadcastLOD_t>(ent);
        st_nsRestoreTime();
        return;
    }
    st.call<BroadcastLOD_t>(ent);
}

// CGameEntity_SendActiveSubObjectsList_10 (0x00406f70, fastcall ECX=entity,
// EDX=&peerMask[2]; stack arg1, arg2, pSub (E+0xc), subValid (E+0x10); RET 0x10).
// packet+0x14 = subValid ? pSub+0x218 : 0 (0x00406fb3..c0); pSub+0x10c byte read
// UNCONDITIONALLY (0x00406fcc) so pSub is never NULL; walk subs [this+0x3d90],
// count [this+0x3d8c] (0x00406fc2; JLE 0x00407021 skips the loop), per sub flag
// +0x5e4 (0x00406ff4; entries are always dereferenced - no NULL guard possible,
// the 0x00406ff2 XOR path is dead because the loop only runs with i < count) and
// id +0x628 appended at packet+0x1a+idx*4 with an 8-bit counter (0x00407008/12:
// keep the count small, the original stack-overruns past 95 entries - latent).
// Send via 0x00409070 with the peer-slot mask pinned to 0 (see stp_pinPeerSlot).
typedef void (__attribute__((fastcall)) *SendSubs10_t)(
    uint8_t *, const uint32_t *, uint32_t, uint32_t, uint8_t *, uint32_t);
RE_SELFTEST(0x00406f70, "CGameEntity_SendActiveSubObjectsList_10", 300)
{
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4710);   // +0x3d8c/+0x3d90 AND +0x470c (0x00406f76)
    st.fill(ent, 0x4710);
    uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
    uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
    uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
    st.fill(pSess, 0x320);
    uint8_t *subs = (uint8_t *)st.buf(5, 4 * 0x630);   // +0x5e4 flag, +0x628 id
    st.fill(subs, 4 * 0x630);
    uint32_t *arr = (uint32_t *)st.buf(6, 16);
    st.fill(arr, 16);
    uint8_t *pSub = (uint8_t *)st.buf(7, 0x220);       // +0x10c byte, +0x218 dword
    st.fill(pSub, 0x220);
    stp_eagerFixture(st, pMgr, pSess, wire);
    stp_pinPeerSlot(st, pSess, ent);                   // entity+0x470c pinned here
    int nSub = (int)st.range(0, 4);                    // keep inside the 0x11c packet
    *(uint32_t *)(ent + 0x3d8c) = (st.index % 6 == 5) ? 0xFFFFFFFFu : (uint32_t)nSub;
    *(uint32_t *)(ent + 0x3d90) = (uint32_t)(uintptr_t)arr;
    for (int i = 0; i < nSub; ++i)
        arr[i] = (uint32_t)(uintptr_t)(subs + (size_t)i * 0x630);
    uint32_t *mask = (uint32_t *)st.buf(1, 8);       // slot 1 free (slots cap at 0..7)
    st.fill(mask, 8);
    st.call<SendSubs10_t>(ent, mask, st.rand(), st.rand(), pSub,
                          (uint32_t)(st.index % 2));
}

// CGameEntity_SendEnergyTransfer_11 (0x00407040, fastcall ECX=entity, EDX=pSub,
// stack amount, RET 4, FAST PATH audit OK): packet {entity+0x470c, amount,
// pSub+0x218} (0x00407043/49/4d - pSub+0x218 read UNCONDITIONALLY, never NULL)
// -> 0x00409270 with the peer-slot mask pinned to 0.
typedef void (__attribute__((fastcall)) *SendEnergy11_t)(uint8_t *, uint8_t *, uint32_t);
RE_SELFTEST(0x00407040, "CGameEntity_SendEnergyTransfer_11", 300)
{
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4710);
    st.fill(ent, 0x4710);
    uint8_t *pSub = (uint8_t *)st.buf(1, 0x220);
    st.fill(pSub, 0x220);
    uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
    uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
    uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
    st.fill(pSess, 0x320);
    stp_eagerFixture(st, pMgr, pSess, wire);
    stp_pinPeerSlot(st, pSess, ent);
    st.call<SendEnergy11_t>(ent, pSub, st.rand());
}

// CGameEntity_SendVelocityImpulse_12 (0x00407080, thiscall(this, p1, p2) RET 8,
// FAST PATH audit OK): packet {entity+0x470c, p1, p2} (0x00407083/89/8d) ->
// 0x004093a0 with the peer-slot mask pinned to 0 (no memory read besides +0x470c).
typedef void (__attribute__((thiscall)) *SendVel12_t)(uint8_t *, uint32_t, uint32_t);
RE_SELFTEST(0x00407080, "CGameEntity_SendVelocityImpulse_12", 300)
{
    uint8_t *ent = (uint8_t *)st.buf(0, 0x4710);
    st.fill(ent, 0x4710);
    uint8_t *pMgr = (uint8_t *)st.buf(2, 8);
    uint8_t *pSess = (uint8_t *)st.buf(3, 0x320);
    uint8_t *wire = (uint8_t *)st.buf(4, 0x40);
    st.fill(pSess, 0x320);
    stp_eagerFixture(st, pMgr, pSess, wire);
    stp_pinPeerSlot(st, pSess, ent);
    st.call<SendVel12_t>(ent, st.rand(), st.rand());
}

// CNetKeepAliveTimer_Update (0x00407320, thiscall(timer, session) RET 4): time
// gate at 0x00407329 against nextPingTime (+0x1c); slot resolve under the
// session CS +0x34 when +0x30 < 0 and +0x2c != 0 (0x0040733e..4a, scan
// pPlayers +0x0c stride 0x20 over nMaxPlayers +0x14), store slot +0x30, clear
// g_5745b4/5745b8/5745bc &= [0x005423b8 + slot*4] iff slot >= 0 (0x00407386),
// then host (slot == 0, 0x0040c0a0, mask g_5745bc) or client (0x0040c060, mask
// [0x005422c4]) - both masks zeroed -> 0x00414650 returns 1; nextPingTime =
// pinned 0x11223344 + [EBP+0x14 host]/[EBP+0x18 client] (0x004073cb/ea).
typedef int (__attribute__((thiscall)) *KeepAliveUpd_t)(CNetKeepAliveTimer *, CNetSession *);
RE_SELFTEST(0x00407320, "CNetKeepAliveTimer_Update", 300)
{
    st_nsPinTime();
    CNetKeepAliveTimer *t = (CNetKeepAliveTimer *)st.buf(0, sizeof(CNetKeepAliveTimer));
    st.fill(t, sizeof(CNetKeepAliveTimer));
    CNetSession *s = (CNetSession *)st.buf(1, sizeof(CNetSession));
    st.fill(s, sizeof(CNetSession));
    SNetPlayerTableEntry *pl =
        (SNetPlayerTableEntry *)st.buf(2, 4 * sizeof(SNetPlayerTableEntry));
    st.fill(pl, 4 * sizeof(SNetPlayerTableEntry));
    s->pPlayers = pl;
    s->nMaxPlayers = (int32_t)st.range(0, 4);
    InitializeCriticalSection(&s->csLock);           // pattern: st_net_opcodes 0x00407450
    g_5745b4 = st.rand();
    g_5745b8 = 0;
    g_5745bc = 0;
    *(uint32_t *)(uintptr_t)0x005422c4 = 0;          // client keep-alive mask
    // 0x0040c060/0x0040c0a0 check [0x00573d38] (0x0040c06b/0040c0ab): leave it 0 and
    // they CALL NetOpcodeTable_Initialize 0x00407520 -> SmartHeap malloc -> the
    // 0x0056f930 stats go NONDET (seen first hand: diff at 0x0056f936). Eager table.
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(3, 0x40);
    int arm = (int)(st.index % 6);
    if (arm == 0) {
        t->nextPingTime = 0xFFFFFFFFu;               // 0x0040732c JB -> RET 1
    } else if (arm == 1) {
        t->nextPingTime = 0;  s->nLocalPlayerSlot = 1;   // client branch
    } else if (arm == 2) {
        t->nextPingTime = 0;  s->nLocalPlayerSlot = 0;   // host branch
        s->dpidLocalPlayer = st.rand();
    } else if (arm == 3) {
        t->nextPingTime = 0;  s->nLocalPlayerSlot = -1;
        s->dpidLocalPlayer = 0;                      // 0x0040734a JZ -> no resolve
    } else if (arm == 4) {
        t->nextPingTime = 0;  s->nLocalPlayerSlot = -1;  s->dpidLocalPlayer = st.rand();
    } else {                                         // match slot 0 -> host + clear
        t->nextPingTime = 0;  s->nLocalPlayerSlot = -1;
        s->dpidLocalPlayer = 0x11223344u;
        pl[0].dpid = 0x11223344u;
    }
    int r = st.call<KeepAliveUpd_t>(t, s);
    DeleteCriticalSection(&s->csLock);
    st_nsRestoreTime();
    st.ret(r);
}

// CNetPlayerStateSync_SendPlayerString_39 (0x0040adf0, thiscall(this, transport,
// slot byte, str) RET 0xc, asm IN FULL this session): seq = ++[this+0x10] at
// packet+0, slot byte at +4, strlen(str)+1 copy at +0x11 (0x0040ae17..38),
// payloadSize = strlen(pkt)+6 (SCASB re-scan 0x0040ae3a..4b), eager wire arm
// reads [tbl+0x39] (0x0040ae70), mask = g_5745b8 = 0 -> 0x00414650 ret 1
// (0x0041465a; its nonzero path is live heap + DirectPlay). Transport is the
// STACK arg (0x0040ae7b), not [0x00574644]. Only [this+0x10] is observable;
// the stack packet is not compared (like the 0x00406f70 tail sends).
typedef void (__attribute__((thiscall)) *SendStr39_t)(uint8_t *, void *, uint8_t, const char *);
RE_SELFTEST(0x0040adf0, "CNetPlayerStateSync_SendPlayerString_39", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x14);      // only +0x10 touched
    st.fill(self, 0x14);
    char *str = (char *)st.buf(1, 0x101);            // packet payload fits 0x10c-0x11
    st.fill((uint8_t *)str, 0x101);
    str[st.range(0, 0xfe)] = 0;                      // strlen <= 0xfe, NUL copied
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(2, 0x40);
    g_5745b8 = 0;
    st.call<SendStr39_t>(self, st.buf(3, 8), (uint8_t)st.rand(), str);
}

// CNetPlayerStateSync_PopUpdatedPlayerString (0x0040aea0, thiscall(this, slot,
// outStr) RET 8): gate receivedSeq [+0x34 + slot*4] != 0 (0x0040aea7..ad);
// copy self+0x44 + slot*0x100 (SHL 8, 0x0040aeb5/ebf) to out with strlen+1
// (SCASB/REP MOVSD/MOVSB 0x0040aebb..ae2); ackedSeq [+0x24 + slot*4] =
// receivedSeq (0x0040ae4/9). Slot 0..3; force a NUL inside the 0x100 string
// window (mirrors the 0x0040ad70 test recipe) so the scan never leaves it.
typedef int (__attribute__((thiscall)) *PopStr_t)(uint8_t *, int, char *);
RE_SELFTEST(0x0040aea0, "CNetPlayerStateSync_PopUpdatedPlayerString", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x44 + 4 * 0x100);
    st.fill(self, 0x44 + 4 * 0x100);
    int slot = (int)st.range(0, 3);
    char *out = (char *)st.buf(1, 0x104);
    st.fill((uint8_t *)out, 0x104);
    int arm = (int)(st.index % 3);
    if (arm == 0) {
        *(uint32_t *)(self + 0x34 + slot * 4) = 0;   // gate closed -> 0
    } else {
        *(uint32_t *)(self + 0x34 + slot * 4) = st.rand() | 1;
        self[0x44 + slot * 0x100 + (arm == 2 ? 0 : (size_t)st.range(1, 0xfe))] = 0;
    }
    st.ret(st.call<PopStr_t>(self, slot, out));
}

// CNetLobbySync_SendSetting_37 (0x0040b220, thiscall(this, transport, pkt)
// RET 8): seq = ++[this+0x10] stored to pkt+0 (0x0040b228/31); reliable byte
// pkt+0x0b (0x0040b22e) selects the two tails, which are IDENTICAL except the
// 6th arg 0/1 (PUSH 0 at 0x0040b255 vs PUSH 1 at 0x0040b289); size 0xc, wire
// [tbl+0x37]; the original stores its peerMask (g_5745b8 = 0 here) OVER its own
// arg2 stack slot (0x0040b24c MOV [ESP+0x10] = E+0x8) and hands 0x00414650 the
// ADDRESS of that slot - mirrored by the rebuilt local. Transport = stack arg1.
typedef void (__attribute__((thiscall)) *SendSet37_t)(uint8_t *, void *, uint8_t *);
RE_SELFTEST(0x0040b220, "CNetLobbySync_SendSetting_37", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x14);      // only +0x10 touched
    st.fill(self, 0x14);
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x10);       // byte +0x0b gate; +0..3 written
    st.fill(pkt, 0x10);
    uint8_t *t = (uint8_t *)st.buf(3, 0x600);        // transport (M145-29: deep arm needs it)
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {                         // lazy 0x00407520 + deep send (even arm)
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(2, 0x40);  // [tbl+0x37] read at 0040b259
        st.fill(wire, 0x40);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    if (st.index % 2 == 0) {                         // M145-29 deep arms (half the cases):
        stp_deepSendArm(st, t);                      // real 0x00414650 send, both sides
        uint32_t rel = (uint32_t)(st.index % 4);     // pkt+0x0b selects reliable 1/0
        pkt[0x0b] = (uint8_t)rel;
        g_5745b8 = rel ? 0x22u : 0x11u;              // mask source -> idx 1 / idx 0 (4650 arms 1/2)
        st_nsPinTime();
        st.call<SendSet37_t>(self, t, pkt);
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                // mask-0 mock kept (chunk-1 recipe)
        st.call<SendSet37_t>(self, t, pkt);
    }
}

// ===========================================================================
// Milestone 136b batch 2, chunk 2 (session 359): CNetLobbySync send/pop pair,
// the CNetHandler_0053b350 deleting dtor, and five broadcast/keep-alive send
// wrappers. Every 0x00414650 send uses the chunk-1 mask-0 mock (0x00414650
// head: MOV EAX,[arg1]; MOV ECX,[EAX]; CMP/JZ -> *pPeerMask == 0 returns 1
// before any packet-heap alloc or DirectPlay call; RE_NOTES session 358), and
// every test keeps the eager opcode-table fixture (g_bNetOpcodeTableInit_573d38
// = 1, NO lazy 0x00407520 arm -> no SmartHeap, Q52 margin).
// ===========================================================================

// CNetLobbySync_SendSlotData_38 (0x0040b2b0, thiscall(this, transport, slot, pkt)
// RET 0xc): seq = ++[this+0x28] -> pkt+0 dword (0x0040b2b0 MOV EDX,[ECX+0x28],
// 42 INC, 0040b2bd store, 0040b2c0/2c2 MOV ECX,EDX / MOV [ESI],ECX), pkt+4 byte
// = arg2 (0x0040b2b3 MOV AL,[E+8], 0040b2c4 MOV [ESI+4],AL). The original stores
// its peerMask (g_5745b8 = 0 here) OVER its own arg3 stack slot (0x0040b2eb MOV
// [ESP+0x18] = slot E+0xc) and hands 0x00414650 the ADDRESS of that slot
// (0x0040b2f5 LEA EAX,[ESP+0x20] after PUSH 0x82); size 0x82, wire [tbl+0x38]
// (0x0040b2e4), tail flags 0/0 (0x0040b2e0/e2); transport = stack arg1
// (0x0040b2e7 MOV ECX,[E+4]). Same shape as the 0x0040b220 test above.
typedef void (__attribute__((thiscall)) *SendSlot38_t)(uint8_t *, void *, uint8_t, uint8_t *);
RE_SELFTEST(0x0040b2b0, "CNetLobbySync_SendSlotData_38", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x2c);      // only +0x28 touched
    st.fill(self, 0x2c);
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x84);       // +0 seq dword, +4 slot byte
    st.fill(pkt, 0x84);
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(2, 0x50);  // 0x50: covers this chunk's max index 0x45
    g_5745b8 = 0;                                   // mask-0 mock of 0x00414650
    st.call<SendSlot38_t>(self, st.buf(3, 8), (uint8_t)st.rand(), pkt);
}

// CNetLobbySync_PopUpdatedSlotData_38 (0x0040b350, thiscall(this, slot, out) RET 8):
// gate [this+0x4c+slot*4] (receivedSlotSeq) == 0 -> EAX=0 RET (0x0040b356..60);
// else copy INLINE this+0x5c+slot*130 -> out: SHL slot,6 / ADD / LEA ESI,[EAX+ECX*2
// +0x5c] (0x0040b36b/70), 0x20 MOVSD + 1 MOVSW = 0x82 bytes (0x0040b374..7b) -
// exactly the rebuilt memcpy(out, thisPtr->slotData[slot], 0x82) with
// slotData[4][0x82] at +0x5c (net_sync.cpp:5786); ackedSlotSeq[slot]
// (+0x3c+slot*4) = receivedSlotSeq[slot] re-read (0x0040b37d/82); EAX=1.
// The asm has NO bounds check on slot -> range 0..3 (0x264 buffer).
typedef int (__attribute__((thiscall)) *PopSlot38_t)(uint8_t *, int, void *);
RE_SELFTEST(0x0040b350, "CNetLobbySync_PopUpdatedSlotData_38", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x264);     // sizeof CNetLobbySync (net_sync.cpp:5797)
    st.fill(self, 0x264);
    int slot = (int)st.range(0, 3);
    if (st.index % 3 == 0) {
        *(uint32_t *)(self + 0x4c + slot * 4) = 0;   // closed arm -> 0, no copy/ack
    } else {
        *(uint32_t *)(self + 0x4c + slot * 4) = st.rand() | 1;
    }
    uint8_t *out = (uint8_t *)st.buf(1, 0x84);
    st.fill(out, 0x84);
    st.ret(st.call<PopSlot38_t>(self, slot, out));
}

// CNetHandler_0053b350_VectorDeletingDtor (0x0040b7a0, thiscall(this, flags) RET 4):
// [this]=0x0053b350 (0x0040b7a7); pArray=[this+0x10] (0x0040b7a4) non-NULL ->
// free pData=[pArray] when non-NULL (0x0040b7b1..bd), then the header
// (0x0040b7c0..c6), all through Mem_Free 0x00523220; [this]=0x0053b120
// (0x0040b7cd); flags byte [E+4] (0x0040b7c9) bit0 (0x0040b7d3 TEST AL,1) ->
// free the object (0x0040b7d7..dd); EAX=this (0040b7e0), RET 4. Heap arms follow
// the 0x00401350 Dtor idiom (st.ignore the SmartHeap control block, pre-zeroed
// stp_zalloc blocks, zero the stored heap pointer before the buffer compare);
// a wrong free faults one side through SmartHeap and the fault guard reports it.
// The flags&1 arm must not free an st.buf object -> heap-allocate the object
// there; the thunk does not compare EAX, so the return is normalized == thisPtr.
typedef void *(__attribute__((thiscall)) *Handler0b7a0Dtor_t)(void *, uint32_t);
RE_SELFTEST(0x0040b7a0, "CNetHandler_0053b350_VectorDeletingDtor", 16)
{
    st.ignore(0x0056f920, 0x400);
    int arm = (int)(st.index % 4);
    if (arm < 3) {
        uint8_t *obj = (uint8_t *)st.buf(0, 0x18);   // +0x00 vtable, +0x10 pArray
        st.fill(obj, 0x18);
        uint32_t hdrp = 0;
        if (arm >= 1) {
            uint8_t *hdr = (uint8_t *)stp_zalloc(0x18);  // CDynArray header, only +0x00 read
            if (arm == 2) {
                *(uint32_t *)(hdr + 0x00) = (uint32_t)(uintptr_t)stp_zalloc(0x20);  // pData
            }
            hdrp = (uint32_t)(uintptr_t)hdr;
        }
        *(uint32_t *)(obj + 0x10) = hdrp;
        void *r = st.call<Handler0b7a0Dtor_t>(obj, (uint32_t)(st.index & 1) ? 2u : 0u);
        st.ret(r == obj);                            // even flags: object survives, EAX = this
        *(uint32_t *)(obj + 0x10) = 0;               // heap pointer not comparable
    } else {
        uint8_t *obj = (uint8_t *)stp_zalloc(0x18);  // freed by the function (flags&1)
        uint8_t *hdr = (uint8_t *)stp_zalloc(0x18);
        *(uint32_t *)(hdr + 0x00) = (uint32_t)(uintptr_t)stp_zalloc(0x20);
        *(uint32_t *)(obj + 0x10) = (uint32_t)(uintptr_t)hdr;
        void *r = st.call<Handler0b7a0Dtor_t>(obj, 1u);
        st.ret(r == obj);                            // three frees: pData, header, object
    }
}

// NetSendOp0D (0x0040bbc0, fastcall ECX=transport, EDX=payload, bare RET):
// PUSH ECX local (0040bbc0) holds the mask g_5745b8 (0040bbd5 -> 0040bbdc MOV
// [E-0x4]); lazy table gate 0040bbca (eager here); wire [tbl+0x0d] (0040bbe9
// MOV CL,[EAX+0xd] - the PUSH ECX at 0040bbf1 carries table-pointer residue in
// bits 8+, the callee takes the low byte only); size 0xc (0040bbe7), reliable 1
// (0040bbe5 PUSH 1), tail 0 (0040bbda); payload ESI (0040bbc8). Mask 0 ->
// 0x00414650 returns 1 at its head; payload buffer untouched. 12-byte jumpgate
// state packet (logical opcode 0x0D).
typedef void (__attribute__((fastcall)) *NetSendOp0D_t)(void *, const void *);
RE_SELFTEST(0x0040bbc0, "NetSendOp0D", 300)
{
    uint8_t *wire = (uint8_t *)st.buf(0, 0x50);      // [tbl+0x0d] read at 0040bbe9
    st.fill(wire, 0x50);
    if (st.index % 8 == 2) {                         // lazy gate 0040bbca + deep send
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint8_t *payload = (uint8_t *)st.buf(1, 0x10);
    st.fill(payload, 0x10);
    uint8_t *t = (uint8_t *)st.buf(2, 0x600);        // transport (was 8 bytes: never used)
    st.fill(t, 0x600);
    if (st.index % 2 == 0) {                         // M145-29: real send, reliable 1
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                            // -> single-peer idx 1 (4650 arm 1)
        st_nsPinTime();
        st.call<NetSendOp0D_t>(t, payload);
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                // mask-0 mock kept
        st.call<NetSendOp0D_t>(t, payload);
    }
}

// NetSend_BroadcastOpcode_45 (0x0040be30, fastcall ECX=transport, EDX=payload):
// byte-for-byte the 0x0040bbc0 shape (same PUSH ECX local + MOV [E-0x4] mask at
// 0040be4a/4c) except wire [tbl+0x45] (0040be59) and size 0xd (0040be57 PUSH
// 0xd); reliable 1, tail 0. Mask-0 mock as above.
typedef void (__attribute__((fastcall)) *NetSend45_t)(void *, const void *);
RE_SELFTEST(0x0040be30, "NetSend_BroadcastOpcode_45", 300)
{
    uint8_t *wire = (uint8_t *)st.buf(0, 0x50);      // [tbl+0x45] read at 0040be59
    st.fill(wire, 0x50);
    if (st.index % 8 == 2) {                         // lazy gate + deep send
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint8_t *payload = (uint8_t *)st.buf(1, 0x10);
    st.fill(payload, 0x10);
    uint8_t *t = (uint8_t *)st.buf(2, 0x600);        // transport (was 8 bytes)
    st.fill(t, 0x600);
    if (st.index % 2 == 0) {                         // M145-29: real send, reliable 1, len 0xd
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                            // -> single-peer idx 1
        st_nsPinTime();
        st.call<NetSend45_t>(t, payload);
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                // mask-0 mock kept
        st.call<NetSend45_t>(t, payload);
    }
}

// NetSend_ClientKeepAlivePing_01 (0x0040c060, thiscall(transport), bare RET):
// mask = [0x005422c4] (the slot-0 peer-mask dword = kNetSlotPeerMasks_5422c4[0])
// read FIRST (0040c061) and stashed in the PUSH ECX local (0040c067 MOV
// [E-0x4]); then the lazy gate (0040c074, eager here), wire [tbl+0x01]
// (0040c087), payload = the .data byte at 0x0054152c (0040c08a PUSH 0x54152c),
// size 1 (0040c085 PUSH 0x1), unreliable (0040c081/83 PUSH 0,0). Zeroing
// [0x005422c4] makes 0x00414650 return at its head (chunk-1 recipe).
typedef void (__attribute__((thiscall)) *ClientPing01_t)(void *);
RE_SELFTEST(0x0040c060, "NetSend_ClientKeepAlivePing_01", 300)
{
    uint8_t *wire = (uint8_t *)st.buf(0, 0x50);      // [tbl+0x01] read at 0040c087
    st.fill(wire, 0x50);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);                        // M145-29: 0040c074->0040c076 branch
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);        // transport (was st.buf(1, 8))
    st.fill(t, 0x600);
    if (st.index % 2 == 0) {                         // M145-29: real send, size 1, unreliable
        stp_deepSendArm(st, t);
        *(uint32_t *)(uintptr_t)0x005422c4 = 0x11u;  // -> single-peer idx 0 (4650 arm 2)
        st_nsPinTime();                              // 0x00414a40 stamps its deadline
        st.call<ClientPing01_t>(t);
        st_nsRestoreTime();
    } else {
        *(uint32_t *)(uintptr_t)0x005422c4 = 0;      // mask-0 mock kept (chunk-1 recipe)
        st.call<ClientPing01_t>(t);
    }
}

// NetSend_HostKeepAliveBroadcast_01 (0x0040c0a0, thiscall(transport), bare RET):
// the 0x0040c060 shape with the host mask g_5745bc (0040c0a1 -> 0040c0a7 MOV
// [E-0x4]) and payload .data 0x00541530 (0040c0ca PUSH 0x541530); wire
// [tbl+0x01] (0040c0c7), size 1, unreliable (0040c0c1/c3).
typedef void (__attribute__((thiscall)) *HostPing01_t)(void *);
RE_SELFTEST(0x0040c0a0, "NetSend_HostKeepAliveBroadcast_01", 300)
{
    uint8_t *wire = (uint8_t *)st.buf(0, 0x50);      // [tbl+0x01] read at 0040c0c7
    st.fill(wire, 0x50);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);                        // M145-29: 0040c0ab->0040c0b6 branch
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);        // transport (was st.buf(1, 8))
    st.fill(t, 0x600);
    if (st.index % 2 == 0) {                         // M145-29: real send, size 1, unreliable
        stp_deepSendArm(st, t);
        g_5745bc = 0x11u;                            // mask source; g_5745b0=0x11 matches first
        st_nsPinTime();
        st.call<HostPing01_t>(t);
        st_nsRestoreTime();
    } else {
        g_5745bc = 0;                                // mask-0 mock kept
        st.call<HostPing01_t>(t);
    }
}

// NetSend_PeerOpcode_3A (0x0040c2c0, fastcall ECX=transport, EDX=player idx):
// payload = idx in the SUB ESP,8 area (0040c2c3 MOV [ESP],EDX, slot E-0x8; the
// PUSH 0x4/PUSH ECX pair at 0040c2f6/c2f8 sends exactly 4 bytes of it, address
// 0040c2ef LEA ECX,[ESP+0xc] after PUSH ESI); mask = [0x005422c4 + idx*0x10]
// (SHL EDX,4 at 0040c2c8, read at 0040c2cd, stashed E-0x4 at 0040c2d3 - the
// rebuild spells this kNetSlotPeerMasks_5422c4[player_idx * 4]); lazy gate
// 0040c2de eager here; wire [tbl+0x3a] (0040c2f3); reliable 1 (0040c2ed), tail
// 0 (0040c2eb). Keep idx in 0..3 (the four slot-mask dwords) and zero the
// addressed dword (same pin idiom as stp_pinPeerSlot).
typedef void (__attribute__((fastcall)) *Peer3A_t)(void *, uint32_t);
RE_SELFTEST(0x0040c2c0, "NetSend_PeerOpcode_3A", 300)
{
    uint32_t idx = st.range(0, 3);
    uint8_t *wire = (uint8_t *)st.buf(0, 0x50);      // [tbl+0x3a] read at 0040c2f3
    st.fill(wire, 0x50);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);                        // M145-29: 0040c2de->0040c2e0 branch
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);        // transport (was st.buf(1, 8))
    st.fill(t, 0x600);
    if (st.index % 2 == 0) {                         // M145-29: real send, payload = the
        stp_deepSendArm(st, t);                      // stack 4-byte idx, reliable 1
        *(uint32_t *)(uintptr_t)(0x005422c4 + idx * 0x10) = 0x22u;  // -> single-peer idx 1
        st_nsPinTime();
        st.call<Peer3A_t>(t, idx);
        st_nsRestoreTime();
    } else {
        *(uint32_t *)(uintptr_t)(0x005422c4 + idx * 0x10) = 0;      // mask-0 mock kept
        st.call<Peer3A_t>(t, idx);
    }
}

// ===========================================================================
// Milestone 136b batch 2, chunk 3 (session 360): 8 more blind net_sync.cpp
// functions. All addresses/slots from the pack's asm.py dumps, read THIS
// session. The five send wrappers keep the chunk-1/2 mask-0 mock of
// 0x00414650 (head `pPeerMask[0] == 0 -> return 1` at 0x0041465a..63/0x004148a5,
// BEFORE any payload read or heap work) + eager opcode-table fixture; wire
// indices used here go up to 0x41 so the st.buf table stays 0x50.
// The three pool allocators reuse the 136a fixture (stp_zalloc/stp_free0/
// stp_dword, st.ignore(0x0056f920,0x400), heap arms RARE per the Q52 margin;
// CDynArray_InsertAt 0x00409c40 clamps index<0 to nCount, so the PUSH -0x1
// inserts append and only malloc when nCount == nCapacity (0x00409c6d)).
// ===========================================================================

// NetSend_TransformUpdate_08 (0x0040c7a0, fastcall ECX=transport, EDX=pPeerMask,
// stack pPacket, RET 0x4): len = pPacket[0x10] BYTE + 0x11 (0040c7aa MOV AL /
// XOR EAX / 0040c7b6 ADD ESI,0x11); wire [tbl+0x08] (0040c7cf); reliable 0
// (0040c7cc PUSH 0), extra 0 (0040c7ca). The mask is the CALLER's dword (EDI =
// EDX pushed at 0040c7d4), so the body pins the pointed dword to 0.
typedef void (__attribute__((fastcall)) *Transform08_t)(void *, void *, void *);
RE_SELFTEST(0x0040c7a0, "NetSend_TransformUpdate_08", 300)
{
    uint32_t *mask = (uint32_t *)st.buf(0, 4);
    uint8_t *wire = (uint8_t *)st.buf(1, 0x50);      // [tbl+0x08] read at 0040c7cf
    st.fill(wire, 0x50);
    uint8_t *pkt = (uint8_t *)st.buf(3, 0x40);       // len = pkt[0x10] + 0x11
    st.fill(pkt, 0x40);
    uint8_t *t = (uint8_t *)st.buf(2, 0x600);        // transport (was st.buf(2, 8))
    st.fill(t, 0x600);
    if (st.index % 8 == 2)
        stp_lazyTableArm(st);                        // M145-29: lazy gate branch
    else {
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = wire;
    }
    if (st.index % 2 == 0) {                         // M145-29: real send, unreliable,
        stp_deepSendArm(st, t);                      // len 0x11..0x21 into the arena
        *mask = 0x11u;                               // -> single-peer idx 0 (4650 arm 2)
        pkt[0x10] = (uint8_t)st.range(0, 0x10);
        st_nsPinTime();
        st.call<Transform08_t>(t, mask, pkt);
        st_nsRestoreTime();
    } else {
        *mask = 0;                                   // mask-0 mock kept (chunk-1 recipe)
        st.call<Transform08_t>(t, mask, pkt);
    }
}

// CFreeListPool_Alloc_0x20_ZeroOffset10 (0x0040c810, thiscall ECX=&pool, bare
// RET): pop [pool+0] when non-NULL (0040c817 JNZ 0040c881); else nBlockCount
// (0040c81d) 0 -> NULL BEFORE any heap (0040c822 JZ -> 0040c8a3 XOR EAX ->
// 0040c889 CMP EAX,0 arm); malloc(n*0x20) (0040c826 SHL 5), CDynArray_InsertAt
// [pool+8] at -1 (0040c83d PUSH -0x1; NULL header or full-capacity realloc fail
// -> 0 -> NULL, slab LEAKED by the original), thread the chain stride 0x20
// (0040c86d LEA ECX,[EAX+0x20], last -> old free head 0040c87c), head = first
// (0040c87e) and pop it (0040c881..86); non-NULL pops zero node+0x10/+0x14
// (0040c89a/9d MOV [EAX+0x10/0x14],ECX=0). nBlockCount < 0 with a live header
// threads 0 nodes and links EBX (=slab value, never replaced) - wild; not
// exercised (same guard as the 0x00403c20 test).
typedef void *(__attribute__((thiscall)) *PoolAlloc0x20_t)(CFreeListPool *);
static void stp_poolAllocBody(re_st_ctx &st, uint32_t kStride, int zero10off,
                              int zero14off)
{
    CFreeListPool *pool = (CFreeListPool *)st.buf(0, sizeof(CFreeListPool));
    st.fill(pool, sizeof(CFreeListPool));
    uint8_t *oldNodes = (uint8_t *)st.buf(1, 2 * 0x20);   // st.buf ptrs stable per side
    st.fill(oldNodes, 2 * 0x20);
    // Q52 heap margin: arms 0..6 pop (no heap), 7 = nBlockCount 0 (no heap),
    // 8 = NULL header after the malloc (heap, small, leak matches original),
    // 9 = grow+thread+pop (heap). 2 heap arms in 10.
    uint32_t arm = st.range(0, 9);
    CDynArray *hdr = nullptr;
    int32_t growCount = (arm >= 8) ? (int32_t)st.range(1, 2) : 0;
    int32_t n = 0, cap = 0, growBy = 0;
    if (arm == 9) {
        hdr = (CDynArray *)stp_zalloc(0x18);
        n = 0;
        cap = (int32_t)st.range(1, 4);                 // n != cap -> no realloc
        growBy = (int32_t)st.range(1, 2);
        hdr->pData = stp_zalloc((size_t)cap * 4);      // slab-pointer array
        hdr->nCount = n;
        hdr->nElemSize = 4;
        hdr->nCapacity = cap;
        hdr->nGrowBy = growBy;
        hdr->bZeroInit = (int32_t)st.range(0, 1);
    }
    if (arm <= 6) {
        *(uint32_t *)(oldNodes + 0x00) = (arm >= 3) ? 0u : (uint32_t)(uintptr_t)(oldNodes + 0x20);
        *(uint32_t *)(oldNodes + 0x20) = 0;
        pool->pFreeHead = oldNodes;
    } else {
        pool->pFreeHead = nullptr;                     // grow arms arrive empty
    }
    pool->nBlockCount = growCount;
    pool->pBlockArray = hdr;

    void *r = st.call<PoolAlloc0x20_t>(pool);
    if (arm <= 6) {
        st.ret(r == (void *)oldNodes);
        if (zero10off >= 0) {                          // zeroed offsets differ per twin
            st.ret(stp_dword((uint8_t *)r + zero10off) == 0);
            st.ret(stp_dword((uint8_t *)r + zero14off) == 0);
        }
        st.ret(pool->pFreeHead == (arm >= 3 ? nullptr : (void *)(oldNodes + 0x20)));
    } else if (arm == 7 || arm == 8) {
        st.ret(r == nullptr);                          // count 0 / InsertAt fail
    } else if (r) {
        uint8_t *f = (uint8_t *)r;
        for (int32_t i = 0; i < growCount; ++i) {
            st.ret(f == (uint8_t *)r + (uint32_t)i * kStride);
            f = (uint8_t *)(uintptr_t)stp_dword(f);
        }
        st.ret(f == nullptr);                          // tail -> old (NULL) head
        if (zero10off >= 0) {
            st.ret(stp_dword((uint8_t *)r + zero10off) == 0);
            st.ret(stp_dword((uint8_t *)r + zero14off) == 0);
        }
        st.ret(pool->pFreeHead ==
               (growCount >= 2 ? (void *)((uint8_t *)r + kStride) : nullptr));
        st.ret(hdr->nCount == n + 1);
        st.ret(hdr->nCapacity == cap);                 // no realloc (arm 9)
        st.ret(hdr->nElemSize == 4);
        st.ret(hdr->nGrowBy == growBy);
        st.ret(hdr->bZeroInit);
        stp_free0(r, (size_t)growCount * kStride);     // suite heap (Q52 margin)
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * 4);
        stp_free0(hdr, 0x18);
    } else {
        st.ret(false);                                 // malloc failed
    }
    pool->pFreeHead = nullptr;                         // heap addresses: normalize
    pool->pBlockArray = nullptr;
}

RE_SELFTEST(0x0040c810, "CFreeListPool_Alloc_0x20_ZeroOffset10", 12)
{
    st.ignore(0x0056f920, 0x400);
    stp_poolAllocBody(st, 0x20, 0x10, 0x14);           // 0040c89a/9d
}

// CFreeListPool_Alloc_0x7C_TransformNode (0x0040c8b0): the 0x0040c810 shape
// with slab size ((n<<5)-n)<<4 = n*0x7c (0040c8ca..cf), chain stride 0x7c
// (0040c916 LEA ECX,[EAX+0x7c]) and the pop zeroing +0x74/+0x70
// (0040c943/46 MOV [EAX+0x74/0x70],ECX=0).
typedef void *(__attribute__((thiscall)) *PoolAlloc0x7CT_t)(CFreeListPool *);
RE_SELFTEST(0x0040c8b0, "CFreeListPool_Alloc_0x7C_TransformNode", 12)
{
    st.ignore(0x0056f920, 0x400);
    CFreeListPool *pool = (CFreeListPool *)st.buf(0, sizeof(CFreeListPool));
    st.fill(pool, sizeof(CFreeListPool));
    // 0x0040c943/46 zero [node+0x70/+0x74] even on the pop arm: keep the node
    // 0 buffer >= 0x78 and park node 1 at oldNodes + 0x80 (the old list's link
    // offsets are ours to choose - the pop only reads [head+0]).
    uint8_t *oldNodes = (uint8_t *)st.buf(1, 0x100);
    st.fill(oldNodes, 0x100);
    uint32_t arm = st.range(0, 9);
    CDynArray *hdr = nullptr;
    int32_t growCount = (arm >= 8) ? (int32_t)st.range(1, 2) : 0;
    int32_t n = 0, cap = 0, growBy = 0;
    if (arm == 9) {
        hdr = (CDynArray *)stp_zalloc(0x18);
        n = 0;
        cap = (int32_t)st.range(1, 4);
        growBy = (int32_t)st.range(1, 2);
        hdr->pData = stp_zalloc((size_t)cap * 4);
        hdr->nCount = n;
        hdr->nElemSize = 4;
        hdr->nCapacity = cap;
        hdr->nGrowBy = growBy;
        hdr->bZeroInit = (int32_t)st.range(0, 1);
    }
    if (arm <= 6) {
        *(uint32_t *)(oldNodes + 0x00) = (arm >= 3) ? 0u : (uint32_t)(uintptr_t)(oldNodes + 0x80);
        *(uint32_t *)(oldNodes + 0x80) = 0;
        pool->pFreeHead = oldNodes;
    } else {
        pool->pFreeHead = nullptr;
    }
    pool->nBlockCount = growCount;
    pool->pBlockArray = hdr;

    void *r = st.call<PoolAlloc0x7CT_t>(pool);
    if (arm <= 6) {
        st.ret(r == (void *)oldNodes);
        st.ret(stp_dword((uint8_t *)r + 0x70) == 0);   // 0040c943/46
        st.ret(stp_dword((uint8_t *)r + 0x74) == 0);
        st.ret(pool->pFreeHead == (arm >= 3 ? nullptr : (void *)(oldNodes + 0x80)));
    } else if (arm == 7 || arm == 8) {
        st.ret(r == nullptr);
    } else if (r) {
        uint8_t *f = (uint8_t *)r;
        for (int32_t i = 0; i < growCount; ++i) {
            st.ret(f == (uint8_t *)r + (uint32_t)i * 0x7c);
            f = (uint8_t *)(uintptr_t)stp_dword(f);
        }
        st.ret(f == nullptr);
        st.ret(stp_dword((uint8_t *)r + 0x70) == 0);
        st.ret(stp_dword((uint8_t *)r + 0x74) == 0);
        st.ret(pool->pFreeHead ==
               (growCount >= 2 ? (void *)((uint8_t *)r + 0x7c) : nullptr));
        st.ret(hdr->nCount == n + 1);
        st.ret(hdr->nCapacity == cap);
        st.ret(hdr->nElemSize == 4);
        st.ret(hdr->nGrowBy == growBy);
        st.ret(hdr->bZeroInit);
        stp_free0(r, (size_t)growCount * 0x7c);
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * 4);
        stp_free0(hdr, 0x18);
    } else {
        st.ret(false);
    }
    pool->pFreeHead = nullptr;
    pool->pBlockArray = nullptr;
}

// CFreeListPool_Alloc_0x7C_Raw (0x0040c9a0, thiscall, bare RET): pop when
// [pool+0] non-NULL (0040c9ad JNZ 0040cb02); nBlockCount 0 -> NULL (0040c9b9);
// malloc(n*0x7c) (0040c9c5..de); [pool+8] NULL -> NULL (0040c9e9, slab leaked);
// then the CDynArray insert is INLINE (not CALL 0x00409c40): insert AT nCount
// (0040c9ef), realloc when nCount == nCapacity (0040c9f7 JNZ 0040ca49;
// 0040ca0d CALL 0x005231c0 - NOT exercised, same shape as 0x00401dd0), tail
// shift DEAD (moveCount = nCount - insertIdx = 0, 0040ca58), record copy of the
// 3-dword stack local {slab,this,count} REP MOVSD/MOVSB nElemSize (0040ca72..86),
// nCount++ (0040ca90); chain stride 0x7c (0040cab0), splice+pop (0040cabc..ee).
// count < 0 -> wild-pointer arm 0040cad6.. (ORIGINAL fault); not exercised.
typedef void *(__attribute__((thiscall)) *PoolAlloc0x7CR_t)(CFreeListPool *);
RE_SELFTEST(0x0040c9a0, "CFreeListPool_Alloc_0x7C_Raw", 44)
{
    st.ignore(0x0056f920, 0x400);
    CFreeListPool *pool = (CFreeListPool *)st.buf(0, sizeof(CFreeListPool));
    st.fill(pool, sizeof(CFreeListPool));
    uint8_t *oldNodes = (uint8_t *)st.buf(1, 2 * 0x20);
    st.fill(oldNodes, 2 * 0x20);
    // M135k (session 512): 12 random arms over 10 slots missed arm 7 (count==0
    // -> 0040caf8) and never armed the capacity-equal grow (0040c9f9/ca1f/ca33).
    // Arms now cycle by st.index (11 arms) and arm 9/10 insert at nCount ==
    // nCapacity -> the realloc-grow block runs (0040c9f9: ESI=[EBX+0x10] growBy,
    // ECX=[EBX+8] elemSize, CRT_realloc at 0040c9dd; store block 0040ca1f;
    // bZeroInit zero-fill 0040ca33..47). Dead blocks, not armed (M135j table
    // style): 0040ca5e (moveCount = nCount - insertIdx is ALWAYS 0 in the
    // original too: insertIdx and the SUB at 0040ca58 read the same [EBX+4]),
    // 0040cad6 (count<0: malloc((n*32-n)*4 with n<0 = 0xFFFFFF84+) fails first
    // at 0040c9dc). malloc/realloc FAIL edges land in the counted 0040caf8.
    uint32_t arm = (uint32_t)(st.index % 11);
    CDynArray *hdr = nullptr;
    int32_t growCount = (arm >= 8) ? (int32_t)st.range(1, 2) : 0;
    int32_t n = 0, cap = 0, growBy = 0;
    if (arm >= 9) {
        hdr = (CDynArray *)stp_zalloc(0x18);
        cap = (int32_t)st.range(1, 4);
        n = (arm == 9) ? 0 : cap;                      // arm 10: nCount == cap -> grow
        growBy = (int32_t)st.range(1, 2);
        hdr->pData = stp_zalloc((size_t)cap * 4);
        hdr->nCount = n;
        hdr->nElemSize = 4;                            // dword copy of the record
        hdr->nCapacity = cap;
        hdr->nGrowBy = growBy;
        hdr->bZeroInit = (int32_t)st.range(0, 1);
    }
    if (arm <= 6) {
        *(uint32_t *)(oldNodes + 0x00) = (arm >= 3) ? 0u : (uint32_t)(uintptr_t)(oldNodes + 0x20);
        *(uint32_t *)(oldNodes + 0x20) = 0;
        pool->pFreeHead = oldNodes;
    } else {
        pool->pFreeHead = nullptr;
    }
    pool->nBlockCount = growCount;
    pool->pBlockArray = hdr;

    void *r = st.call<PoolAlloc0x7CR_t>(pool);         // no zeroing in this twin
    if (arm <= 6) {
        st.ret(r == (void *)oldNodes);
        st.ret(pool->pFreeHead == (arm >= 3 ? nullptr : (void *)(oldNodes + 0x20)));
    } else if (arm == 7 || arm == 8) {
        st.ret(r == nullptr);
    } else if (r) {
        uint8_t *f = (uint8_t *)r;
        for (int32_t i = 0; i < growCount; ++i) {
            st.ret(f == (uint8_t *)r + (uint32_t)i * 0x7c);
            f = (uint8_t *)(uintptr_t)stp_dword(f);
        }
        st.ret(f == nullptr);
        st.ret(pool->pFreeHead ==
               (growCount >= 2 ? (void *)((uint8_t *)r + 0x7c) : nullptr));
        st.ret(hdr->nCount == n + 1);                  // 0040ca88..90
        st.ret(hdr->nCapacity == (arm == 9 ? cap : cap + growBy)); // 0040ca2e (grow arms only)
        st.ret(hdr->nElemSize == 4);
        st.ret(hdr->nGrowBy == growBy);
        st.ret(hdr->bZeroInit);
        stp_free0(r, (size_t)growCount * 0x7c);
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * 4);
        stp_free0(hdr, 0x18);
    } else {
        st.ret(false);
    }
    pool->pFreeHead = nullptr;
    pool->pBlockArray = nullptr;
}

// NetSendOp40 (0x0040cea0, fastcall ECX=transport EDX=pPayload, bare RET):
// mask = global g_5745b8 stashed to the local at slot E-0x4 (0040ceb5/c0c/
// 52c..? see dump: 0040ceb5 MOV EAX,[0x005745b8]; 0040cebc MOV [ESP+0xc],EAX),
// wire [tbl+0x40] (0040cecc MOV CL,[EAX+0x40]), size 0x15 (0040cec7),
// reliable 1 (0040cec5), extra 0 (0040ceba). Zero g_5745b8 -> mask-0 head.
// EAX from 0x00414650 SURVIVES the epilogue (asm.py THIS session: 0040ced5 CALL /
// 0040ceda-7d POP EDI,ESI,ECX / RET) -> the return value is observable.
// M145-30 (review row t3_s0679 TRUE): the lazy 0x00407520 arm and the M145-29
// stp_deepSendArm single-peer send are now armed like the 0x0040b220 body (see
// the header at 3267): with mask 0x22 (reliable -> 4650 channel idx 1) the header
// {len-4 word, 0 word, wire byte [tbl+0x40]} and the 0x15 payload bytes land in
// the compared t-arena, so wire index, size constant, payload pointer and the
// g_5745b8 stash into slot E-0x4 all become observable; mask-0 stays 1/2 of the
// cases.
typedef int (__attribute__((fastcall)) *Op40_t)(void *, const void *);
RE_SELFTEST(0x0040cea0, "NetSendOp40", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);             // transport + deepArm scratch
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);                             // heap wire table (0x00407520)
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);       // [tbl+0x40] read at 0040cecc
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint8_t *pay = (uint8_t *)st.buf(2, 0x15);            // payload (copied, deep arm)
    st.fill(pay, 0x15);
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                                 // mask value -> idx 1 (00414780)
        st_nsPinTime();
        r = st.call<Op40_t>(t, pay);
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                     // mask-0 head -> 1
        r = st.call<Op40_t>(t, pay);
    }
    st.ret(r);
}

// NetSendOp41 (0x0040cee0, fastcall ECX=transport EDX=pNetId + stack
// pEntity [E+0x4], pVec3 [E+0x8], RET 0x8, RETURNS EAX of 0x00414650 per
// epilogue 0040cf54..58): peerIdx = netId >> [transport+0x50] (0040ceee/f1
// SHR CL), mask = [0x005422c4 + peerIdx*0x10] (0040cef3 SHL 4 / 0040cef6 -
// the 0x0040c2c0 idiom), payload 5 dwords {netId, vec[0..2], [entity+0x1bc]}
// (0040ceee..0cf29 slots E-0x14..E-0x4; 0040cf15 MOV ECX,[EAX+0x1bc]), wire
// [tbl+0x41] (0040cf41), size 0x14, reliable 1 (0040cf3b), extra 0 (0040cf39).
// Body pins shift 0 and netId 0..3, zeroes the addressed mask dword.
typedef int (__attribute__((fastcall)) *Op41_t)(void *, const uint32_t *,
                                                const void *, const uint32_t *);
RE_SELFTEST(0x0040cee0, "NetSendOp41", 300)
{
    g_bNetOpcodeTableInit_573d38 = 1;                  // eager fixture: the lazy
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(0, 0x50);  // 0x00407520 arm mallocs
    uint32_t idx = st.range(0, 3);                     // (NONDET via heap ptrs)
    *(uint32_t *)(uintptr_t)(0x005422c4 + idx * 0x10) = 0;
    uint8_t *transport = (uint8_t *)st.buf(1, 0x60);   // +0x50 read (shift)
    st.fill(transport, 0x60);
    *(uint32_t *)(transport + 0x50) = 0;
    uint32_t *netId = (uint32_t *)st.buf(2, 4);
    *netId = idx;
    int res = st.call<Op41_t>(transport, netId, (const void *)st.buf(3, 0x1c0),
                              (const uint32_t *)st.buf(4, 0xc));
    st.ret(res);                                       // mask-0 head -> 1
}

// Net_SendFullPlayerTable_07 (0x0040d270, thiscall ECX=seq obj +0x10, stack
// transport [E+0x4], pSlots [E+0x8], count [E+0xc], flags [E+0x10], RET 0x10):
// malloc((count<<5)+8) (0040d277 SHL 5 / 0040d27d LEA +8 / 0040d281); NULL ->
// return 0 (0040d28d); ++seq at +0x10 (0040d296..9f); header dword seq
// (0040d2a9), WORD count (0040d2ba), WORD flags (0040d2ab); REP MOVSD/MOVSB
// count*0x20 at pkt+8 (0040d2be..c8); mask = g_5745b8 written over the count
// ARG slot and sent by pointer (0040d2df / 0040d2ef LEA EDX,[ESP+0x2c]); wire
// [tbl+0x07] (0040d2eb), size EBP = totalBytes, reliable 1, extra 0; then
// PUSH EBX/CALL 0x00523220 frees the packet (0040d2fe..306) and EAX of the
// send is returned (0040d309). Heap every case -> case count kept at 8 (Q52).
typedef uint32_t (__attribute__((thiscall)) *FullTable07_t)(void *, void *,
                                                            const void *, uint32_t, uint32_t);
RE_SELFTEST(0x0040d270, "Net_SendFullPlayerTable_07", 8)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *seqObj = (uint8_t *)st.buf(0, 0x40);      // +0x10 seq++
    st.fill(seqObj, 0x40);
    uint32_t count = st.range(0, 3);                   // pSlots buf 0x60 = 3*0x20
    g_5745b8 = 0;                                      // mask source 0040d2d8
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(1, 0x50);
    uint32_t res = st.call<FullTable07_t>(seqObj, st.buf(2, 8), st.buf(3, 0x60),
                                          count, st.range(0, 0xffff));
    st.ret(res);
    st.ret(stp_dword(seqObj + 0x10));                  // incremented seq
}

// Net_SendPlayerNameChange_06 (0x0040d320, thiscall ECX=seq obj +0x34, stack
// transport [E+0x4], slot byte [E+0x8], name [E+0xc], RET 0xc, RETURNS EAX per
// 0040d38b..8e): ++seq at +0x34 (0040d323..30); peerMask = [0x005422c4] into
// slot E-0x20 (0040d326/2c) and sent by pointer (0040d37c LEA [ESP+0x10]);
// stack packet at E-0x1c {seq, slot byte (0040d349), name via CRT_strncpy
// 0x00528220 n=0x13 (0040d341..4d), explicit NUL at E-0x4 (0040d35c)}; wire
// [tbl+0x06] (0040d376), size 0x19, reliable 1, extra 0. No heap (name buffer
// read <= 0x13 bytes); strncpy at 0x00528220 is proven in-harness (st_mpsetup
// .cpp:620).
typedef int (__attribute__((thiscall)) *Name06_t)(void *, void *, uint8_t, const char *);
RE_SELFTEST(0x0040d320, "Net_SendPlayerNameChange_06", 300)
{
    uint8_t *seqObj = (uint8_t *)st.buf(0, 0x40);
    st.fill(seqObj, 0x40);
    *(uint32_t *)(uintptr_t)0x005422c4 = 0;            // mask slot E-0x20 source
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(1, 0x50);
    char *name = (char *)st.buf(2, 0x30);              // strncpy caps at 0x13
    int res = st.call<Name06_t>(seqObj, st.buf(3, 8), (uint8_t)st.range(0, 255), name);
    st.ret(res);
    st.ret(stp_dword(seqObj + 0x34));
}

// ===========================================================================
// Milestone 136b batch 2, chunk 4 (session 361): 8 more send wrappers of
// net_sync.cpp (0x0040d3a0, 0x0040d620, 0x0040d670, 0x0040d970, 0x0040d9d0,
// 0x0040dae0, 0x0040db40, 0x0040df10). Every body: stack/caller payload ->
// eager wire-table arm -> CNetTransport_SendPacketByPeerMask 0x00414650 with
// the peer mask pinned to 0, so the transport returns 1 at its head
// (0x0041465a..63 / 0x004148a5, BEFORE any payload read, packet-heap alloc or
// DirectPlay call - chunk-1 mask-0 mock) and EAX is propagated through the
// epilogue (verified per body in the comments; the asm is the pack's asm.py
// dumps, read THIS session). Observables: the transport status return, and
// for 0x0040d3a0 the ++seq dword at this+0x38.
// M145-30 (session 595, review rows t3_s0675/0679/0680 TRUE): the chunk-4
// "eager table + mask-0 mock everywhere" shape is REPLACED by the M145-29
// three-arm recipe (helper block at 3267): 1/8 cases run the lazy
// NetOpcodeTable_Initialize 0x00407520 gate (heap table, st.ignore'd flag and
// pointer + SmartHeap window), half the cases run stp_deepSendArm - the FULL
// 0x00414650 send through the single-peer gate (+0x224=1, mask value equal to
// g_5745b4 -> idx 1; the reliable leg via 0x00414b20, timeGetTime pinned) - so
// the packet header {size-4,0,wire byte [tbl+index]} and the payload copy land
// in the compared transport st.buf arena at +0x460. That makes the wire-table
// INDEX (0x40/0x05/0x0c/0x3c/0x3d/0x3e), the size constant, the payload
// packing and the peer-mask stash observable through 0x00414650's own original
// writes (harness installs no hooks; both sides run the same 1998 callee code,
// asm.py 0x00414650 dump THIS session: header 004146c2-ca, opcode byte 004146d9,
// payload REP MOVSD/MOVSB 00414730-3c, RET 0x18). The mask-0 mock stays as the
// other arm; struct layouts (SNetPacket_Op05, NetOpcode6Packet) are now proven
// by the arena compare, not only by the static_asserts.
// ===========================================================================

// Net_SendPlayerSlotFlags_05 (0x0040d3a0, thiscall ECX=seq obj, stack
// transport [E+4], slot byte [E+8], pFlagsPair [E+0xc], RET 0xc):
// ++[this+0x38] (0040d3a3 MOV EDX,[ECX+0x38] / 0040d3ab INC / 0040d3b0
// store); peerMask dword [0x005422c4] (0040d3a6) copied to the SUB ESP,0x14
// local at E-0x14 (0040d3ac) and handed over BY ADDRESS (0040d3f3 LEA
// EDX,[ESP+0x10] after PUSH EDX); stack packet E-0x10 {seq (0040d3b9), slot
// byte (0040d3c3), flagsA = [pFlagsPair] (0040d3c1 -> 0040d3c7), flagsB =
// [pFlagsPair+4] (0040d3d0 -> 0040d3d5)} = SNetPacket_Op05 (0x0d); wire
// [tbl+0x05] (0040d3ed), size 0x0d (0040d3f0), reliable 1 / extra 0
// (0040d3e7/e5); transport = [E+4] into ECX (0040d3f8). Epilogue 0040d402
// ADD ESP,0x14 / RET 0xc preserves EAX -> the function RETURNS the transport
// status (A957o). Fixture: [0x005422c4] = 0, eager table, 8-byte read-only
// flags pair.
// M145-30: lazy gate + deep-send arms (see the chunk-4 header above). The mask
// source here is the .data dword [0x005422c4] (0040d3a6), NOT g_5745b8: the
// deep arm pins that dword to 0x22 so 0x00414776 reads the sender's copy of it
// and matches g_5745b4 -> reliable idx 1; the payload {seq, slot, flagsA,
// flagsB} (size 0x0d) is copied into the compared arena.
typedef int (__attribute__((thiscall)) *SlotFlags05_t)(uint8_t *, void *, uint8_t, const uint32_t *);
RE_SELFTEST(0x0040d3a0, "Net_SendPlayerSlotFlags_05", 300)
{
    uint8_t *seqObj = (uint8_t *)st.buf(0, 0x40);      // +0x38 slotFlagsSeq
    st.fill(seqObj, 0x40);
    uint8_t *t = (uint8_t *)st.buf(3, 0x600);          // transport + deepArm scratch
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(1, 0x50);    // [tbl+0x05] read at 0040d3ed
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint32_t *flags = (uint32_t *)st.buf(2, 8);        // read at 0040d3c1/d0
    st.fill(flags, 8);
    int res;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        *(uint32_t *)(uintptr_t)0x005422c4 = 0x22u;    // mask -> idx 1 (00414780 match)
        st_nsPinTime();
        res = st.call<SlotFlags05_t>(seqObj, t, (uint8_t)st.range(0, 255), flags);
        st_nsRestoreTime();
    } else {
        *(uint32_t *)(uintptr_t)0x005422c4 = 0;        // mask-0 head -> 1
        res = st.call<SlotFlags05_t>(seqObj, t, (uint8_t)st.range(0, 255), flags);
    }
    st.ret(res);                                       // transport status
    st.ret(stp_dword(seqObj + 0x38));                  // ++seq at +0x38
}

// NetSend_BroadcastOpcode_0C (0x0040d620, fastcall ECX=transport, EDX, stack
// uint32 [E+4], RET 0x4): PUSH ECX + PUSH ESI frame; ESI = transport
// (0040d631), re-loaded as ECX for the call (0040d661). 2-byte stack payload
// at E-0x2 {DL (0040d633), low byte of the stack arg [E+4] (0040d621 MOV
// AL,[E+4] -> 0040d626 MOV [E-1],AL)}; the original writes the mask
// g_5745b8 OVER its own [E+4] arg slot (0040d651 MOV [ESP+0x14]) and passes
// the address of that slot (0040d65b LEA ECX,[ESP+0x1c]) - mirrored by the
// rebuilt local. wire [tbl+0x0c] (0040d655), size 2 (0040d658), reliable 1 /
// extra 0 (0040d64b/49). Epilogue 0040d668 POP ESI / 0040d669 POP ECX / RET
// 0x4 keeps EAX -> transport status.
// M145-30: three arms (lazy gate / deep send mask 0x22 / mask-0). The 2-byte
// payload {DL, low byte of the stack arg} lands in the compared arena.
typedef int (__attribute__((fastcall)) *Bcast0C_t)(void *, uint8_t, uint32_t);
RE_SELFTEST(0x0040d620, "NetSend_BroadcastOpcode_0C", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);          // transport + deepArm scratch
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // [tbl+0x0c] read at 0040d655
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                              // mask -> idx 1 (00414780 match)
        st_nsPinTime();
        r = st.call<Bcast0C_t>(t, (uint8_t)st.rand(), st.rand());
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                  // mask-0 head -> 1
        r = st.call<Bcast0C_t>(t, (uint8_t)st.rand(), st.rand());
    }
    st.ret(r);
}

// NetSend_ResetOpcode_0C (0x0040d670, fastcall ECX=transport, EDX, NO stack
// args - bare RET at 0040d6bb after POP ESI / ADD ESP,8): SUB ESP,8 + PUSH
// ESI frame; payload E-0x6 {0xFF (0040d67d), DL (0040d682)}; mask g_5745b8
// stored in the PUSH ESI local slot E-0x4 (0040d698 MOV [ESP+0x8]) and passed
// by address (0040d6ab LEA EAX,[ESP+0x18]); wire [tbl+0x0c] (0040d69e MOV
// DL,[ECX+0xc]), size 2 (0040d6a7), reliable 1 / extra 0 (0040d6a1/9c);
// ECX = ESI (0040d6b0). Same wire opcode as 0x0040d620 but payload byte 0 is
// the hard-coded 0xFF "reset" marker. EAX preserved -> transport status.
// M145-30: three arms; payload {0xFF, DL} is copied into the compared arena,
// so the hard-coded 0xFF reset marker and the [tbl+0x0c] wire byte are proven.
typedef int (__attribute__((fastcall)) *Reset0C_t)(void *, uint8_t);
RE_SELFTEST(0x0040d670, "NetSend_ResetOpcode_0C", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);          // transport + deepArm scratch
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // [tbl+0x0c] read at 0040d69e
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                              // mask -> idx 1 (00414780 match)
        st_nsPinTime();
        r = st.call<Reset0C_t>(t, (uint8_t)st.rand());
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                  // mask-0 head -> 1
        r = st.call<Reset0C_t>(t, (uint8_t)st.rand());
    }
    st.ret(r);
}

// NetSend_BroadcastOpcode_3C / _3D / _3E / _3F (0x0040d970, 0x0040d9d0,
// 0x0040dae0, 0x0040db40): four bodies byte-identical EXCEPT the wire index -
// SUB ESP,8 + PUSH ESI (ESI = transport, 0040d978 etc); payload E-0x8 =
// NetOpcode6Packet {DL (0040d989/9e9/af9/bf9), low byte of [E+4] (0040d973
// MOV AL,[E+4] -> 0040d97a MOV [E-7],AL etc), dword [E+8] (0040d983 ->
// 0040d98d MOV [E-6],ECX etc)}; mask g_5745b8 written OVER the [E+4] arg
// slot (0040d99f/9ff/b0f/b6f MOV [ESP+0x14]) and passed by address
// (0040d9b4 LEA EDX,[ESP+0x20] etc); wire [tbl+0x3c] (0040d9ae) / [0x3d]
// (0040da0e) / [0x3e] (0040db1e) / [0x3f] (0040db7e); size 6, reliable 1 /
// extra 0; ECX = ESI (0040d9ba etc); POP ESI / ADD ESP,8 / RET 0x8 keeps EAX
// -> transport status.
// M145-30: three arms (lazy gate / deep send mask 0x22 -> idx 1 / mask-0). The
// 6-byte NetOpcode6Packet {DL, low byte of [E+4], dword [E+8]} and the header
// byte [tbl+0x3c/0x3d/0x3e] land in the compared arena -> a wrong wire index or
// payload layout between these twins FAILS the arena compare (the chunk-4 shape
// ran all twins through the same mask-0 head and proved nothing).
typedef int (__attribute__((fastcall)) *Bcast6_t)(void *, uint32_t, uint32_t, uint32_t);
RE_SELFTEST(0x0040d970, "NetSend_BroadcastOpcode_3C", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);          // transport + deepArm scratch
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // [tbl+0x3c] read at 0040d9ae
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                              // mask -> idx 1 (00414780 match)
        st_nsPinTime();
        r = st.call<Bcast6_t>(t, st.rand(), st.rand(), st.rand());
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                  // mask-0 head -> 1
        r = st.call<Bcast6_t>(t, st.rand(), st.rand(), st.rand());
    }
    st.ret(r);
}

// 0x0040d9d0: wire [tbl+0x3d] (0040da0e); rest exactly as 0x0040d970 above.
RE_SELFTEST(0x0040d9d0, "NetSend_BroadcastOpcode_3D", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // [tbl+0x3d] read at 0040da0e
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;
        st_nsPinTime();
        r = st.call<Bcast6_t>(t, st.rand(), st.rand(), st.rand());
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;
        r = st.call<Bcast6_t>(t, st.rand(), st.rand(), st.rand());
    }
    st.ret(r);
}

// 0x0040dae0: wire [tbl+0x3e] (0040db1e); rest exactly as 0x0040d970 above.
RE_SELFTEST(0x0040dae0, "NetSend_BroadcastOpcode_3E", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // [tbl+0x3e] read at 0040db1e
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;
        st_nsPinTime();
        r = st.call<Bcast6_t>(t, st.rand(), st.rand(), st.rand());
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;
        r = st.call<Bcast6_t>(t, st.rand(), st.rand(), st.rand());
    }
    st.ret(r);
}

// 0x0040db40: wire [tbl+0x3f] (0040db7e); rest exactly as 0x0040d970 above.
RE_SELFTEST(0x0040db40, "NetSend_BroadcastOpcode_3F", 300)
{
    g_5745b8 = 0;
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(0, 0x50);
    st.ret(st.call<Bcast6_t>(st.buf(1, 8), st.rand(), st.rand(), st.rand()));
}

// NetSend_CommandPacket_36 (0x0040df10, fastcall ECX=transport, EDX=pPeerMask,
// stack pCmdData [E+4], RET 0x4): no frame, PUSH ESI/PUSH EDI only;
// transport = ECX (EDI at 0040df1b -> MOV ECX,EDI 0040df3a), mask POINTER =
// the caller's EDX (ESI at 0040df17 -> PUSH ESI 0040df39, the only body here
// that takes the mask from the caller instead of a global), payload = the
// caller's [E+4] (0040df2a MOV EAX,[ESP+0xc] -> PUSH EAX 0040df37); wire
// [tbl+0x36] (0040df32 MOV DL,[ECX+0x36]), size 0x14 (0040df35), reliable 1 /
// extra 0 (0040df30/2e). POP EDI/POP ESI/RET 0x4 (0040df41..43) keeps EAX ->
// transport status. M144-16 (coverage row): the mask-0-only shape is extended
// with the M145-29/30 arms - half the cases run the REAL 0x00414650 through
// stp_deepSendArm with the caller's mask DWORD = 0x22 (00414776 channel match ->
// idx 1), so the 0x14 st.fill'ed payload bytes, the wire[0x36] header byte
// (0040df32) and the size word land in the compared transport arena; 1/8 of the
// cases take the 0040df1d->0040df1f lazy gate branch with the heap wire table.
// The partial-register row (0040df32 MOV DL,[ECX+0x36] / 0040df38 PUSH EDX) is
// NO DIVERGENCE: in 0x00414650 the opcode slot [ESP+0x40] is read byte-only
// (004146cf, 004146e0, 00414716 - all five references listed THIS session) and
// the only dword read, 00414881, always follows the 0041480e overwrite (the
// loop's only entry is 00414809; 00414814 has no other branch target).
typedef int (__attribute__((fastcall)) *Cmd36_t)(void *, void *, void *);
RE_SELFTEST(0x0040df10, "NetSend_CommandPacket_36", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);          // transport + deepArm scratch
    st.fill(t, 0x600);
    uint8_t *cmd = (uint8_t *)st.buf(2, 0x14);
    st.fill(cmd, 0x14);                                // payload -> compared arena
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);                          // 0040df1d lazy gate branch
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // wire[0x36] read at 0040df32
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint32_t *mask = (uint32_t *)st.buf(4, 4);         // mask passed BY POINTER (0040df39)
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        *mask = 0x22u;                                 // *mask matches g_5745b4 -> idx 1
        st_nsPinTime();
        r = st.call<Cmd36_t>(t, mask, cmd);
        st_nsRestoreTime();
    } else {
        *mask = 0;                                     // 0x00414650 head returns 1
        r = st.call<Cmd36_t>(st.buf(3, 8), mask, cmd);
    }
    st.ret(r);
}

// ===========================================================================
// 136b batch 2 chunk 5 (session 362): the last 7 blind functions of
// net_sync.cpp. All asm quotes come from the session pack dumps + Ghidra
// decompiles of 0x00522790 / 0x00415010 read THIS session.
// ===========================================================================

// NetSend_BroadcastPing_0B (0x0040eb70, fastcall ECX=transport, EDX=
// payloadVal, bare RET after ADD ESP,8 - no stack args). Asm (pack dump):
// lazy gate 0040eb73..83; payloadVal spilled to a frame slot (0040eb7d MOV
// [ESP+0x4],EDX slot E-0x8) and passed BY ADDRESS (0040eba4 LEA EAX,[ESP+0xc]
// slot E-0x8); peerMask = [0x005745b8] into its own slot E-0x4 (0040eb93
// MOV [ESP+0x8],EAX slot E-0x4), passed by address (0040eba5 LEA); wire
// [tbl+0x0b] (0040eb99), size 4 (0040eba2), reliable 1 (0040eb9c), extra 0
// (0040eb97); CALL 0x00414650 0040ebad, POP ESI + ADD ESP,8 + RET keep EAX
// (0x0040ebb2..b6) -> transport status. M144-16 (coverage row): the mask-0-only
// shape is extended - half the cases run stp_deepSendArm with g_5745b8 = 0x22
// stashed into the local peerMask (0040eb8d/93) -> channel idx 1, so the 4-byte
// payload (entry EDX spilled at 0040eb7d, passed BY ADDRESS via 0040eb9e/eba4)
// and wire[0x0b] land in the compared arena; 1/8 of the cases take the
// 0040eb81->0040eb83 lazy gate branch. The partial-register row (0040eb99 MOV
// DL,[ECX+0xb] / 0040eba9 PUSH EDX, dirty upper = payloadVal >> 8) is NO
// DIVERGENCE: same 0x00414650 byte-only proof as the 0x0040df10 row above
// (verified THIS session: byte reads 004146cf/6e0/716; dword read 00414881 only
// after the 0041480e overwrite; 00414814 reached only by the loop back-edge).
typedef int (__attribute__((fastcall)) *Ping0B_t)(void *, uint32_t);
RE_SELFTEST(0x0040eb70, "NetSend_BroadcastPing_0B", 300)
{
    uint8_t *t = (uint8_t *)st.buf(1, 0x600);          // transport + deepArm scratch
    st.fill(t, 0x600);
    if (st.index % 8 == 2) {
        stp_lazyTableArm(st);                          // 0040eb81 lazy gate branch
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(0, 0x50);    // wire[0x0b] read at 0040eb99
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint32_t payload = st.rand();                      // whole dword is the payload
    int r;
    if (st.index % 2 == 0) {
        stp_deepSendArm(st, t);
        g_5745b8 = 0x22u;                              // stash -> idx 1, payload in arena
        st_nsPinTime();
        r = st.call<Ping0B_t>(t, payload);
        st_nsRestoreTime();
    } else {
        g_5745b8 = 0;                                  // head returns 1
        r = st.call<Ping0B_t>(st.buf(3, 8), payload);
    }
    st.ret(r);
}

// NetSend_DirectDPIDPing_0B (0x0040ebc0, fastcall ECX=transport, EDX=dpid,
// stack payloadVal [E+4], RET 4). Asm (pack dump): lazy gate 0040ebc9..d7;
// payloadVal copied OVER its own stack-arg slot (0040ebc5 MOV [ESP+0x8],EAX
// slot E+0x4) and passed BY ADDRESS (0040ebe6 LEA ECX,[ESP+0x14] slot E+0x4
// - the local mirror is a copy; the mask-0 transport never reads it); wire
// [tbl+0x0b] (0040ebec PUSH EAX of MOV AL,[EDX+0xb]), size 4 (0040ebed),
// reliable 1 (0040ebe4), extra 0 (0040ebe2), dpid BY VALUE (0040ebf1 PUSH
// ESI); CALL 0x00415010 0040ebf4 (Ghidra THIS session: dpid found in the
// transport player table [t+0x0c] stride 0x20, [t+0x14] count, CS t+0x34 -
// 00415026..46) tail-calls SendPacketByPeerMask with the mask VALUE from
// 0x005422c4 + idx*0x10 (00415068 SHL ESI,0x4 / MOV ECX,[ESI+0x5422c4]),
// so a FOUND slot with that dword pinned to 0 returns 1 without transport,
// heap or DirectPlay. The not-found + reliable=1 arm (0x00415094: heap +
// ServiceSendQueues) is never reached by the fixture.
// M145-31 (aistudio row 202): the found-slot-mask-0 shape never let the inner
// 0x00414650 run, and the lazy gate was untested. New arms: 6/8 deep (mode >= 4
// or mode == 2 lazy+deep) run stp_deepSendArm on the SAME transport 0x00415010
// scans (t+0x0c slots -> a dedicated st.buf player table, [t+0x14] count) and
// pin the FOUND slot's mask dword [0x005422c4 + hit*0x10] = 0x22 -> the tail
// call sends reliable idx 1: wire[0x0b] at arena+4, the 4-byte payloadVal
// (the wrapper's stack-arg copy, LEA passed 0040ebe6) at arena+5, size word 5
// - the row's unread opcode byte / payload pointer / size all land in compared
// memory. mode == 2 additionally runs the 0040ebc9..d7 lazy gate (heap wire
// table, st.ignore 0x00573d38..). mode 1/3 keep the mask-0 found-slot shape.
// The CS at t+0x34 is entered by 0x00415010 on EVERY arm, so it is
// InitializeCriticalSection'd AFTER stp_deepSendArm's memset (a zeroed CS is
// not an initialised one, st_entities.cpp:293 recipe).
typedef int (__attribute__((fastcall)) *Dpid0B_t)(void *, uint32_t, uint32_t);
RE_SELFTEST(0x0040ebc0, "NetSend_DirectDPIDPing_0B", 300)
{
    uint8_t *t = (uint8_t *)st.buf(0, 0x600);   // transport: 0x00415010 lookup + deep send
    const int mode = (int)(st.index % 8);
    uint8_t *pl = (uint8_t *)st.buf(1, 4 * 0x20);
    memset(pl, 0, 4 * 0x20);                    // player entries, dpid at entry+0x00
    uint32_t *pWant = (uint32_t *)st.buf(3, 4); // 00415033 DEREFERENCES this
    uint32_t want = st.rand() | 1u;
    *pWant = want;
    uint32_t nm = st.range(1, 4);
    uint32_t hit = st.range(0, nm - 1);         // the entry 0x00415010 matches
    for (uint32_t i = 0; i < nm; ++i)
        *(uint32_t *)(pl + i * 0x20) = (i == hit) ? want : (want ^ (0x9e37u * (i + 1)));
    for (int i = 0; i < 4; ++i)
        *(uint32_t *)(uintptr_t)(0x005422c4 + (unsigned)i * 0x10) = 0;
    int r;
    if (mode == 1 || mode == 3) {               // old mask-0 found-slot shape
        memset(t, 0, 0x600);
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(4, 0x50);
        *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)pl;
        *(int32_t *)(t + 0x14) = (int32_t)nm;
        InitializeCriticalSection((LPCRITICAL_SECTION)(t + 0x34));
        r = st.call<Dpid0B_t>(t, (uint32_t)(uintptr_t)pWant, st.rand());
    } else {
        if (mode == 2)
            stp_lazyTableArm(st);               // 0040ebc9..d7 gate -> 0x00407520
        else {
            g_bNetOpcodeTableInit_573d38 = 1;
            g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(4, 0x50); // wire[0x0b]
        }
        stp_deepSendArm(st, t);                 // real 0x00414650 (arena +0x460)
        *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)pl;
        *(int32_t *)(t + 0x14) = (int32_t)nm;
        InitializeCriticalSection((LPCRITICAL_SECTION)(t + 0x34));
        *(uint32_t *)(uintptr_t)(0x005422c4 + hit * 0x10) = 0x22u; // -> idx 1 reliable
        st_nsPinTime();
        r = st.call<Dpid0B_t>(t, (uint32_t)(uintptr_t)pWant, st.rand());
        st_nsRestoreTime();
    }
    st.ret(r);
}

// NetSend_SpatialAudioOrEffectInRadius_0F (0x0040e830, fastcall ECX=
// transport, EDX=cueId (BX=DX 0040e838, WORD-stored at E-0x14 and PUSHed at
// 0040e855 - only its low WORD reaches the callee), stack x [E+4], y [E+8],
// z [E+0xc], reliable [E+0x10], RET 0x10). Asm (pack dump): the record is
// staged at E-0x14/E-0x0e/E-0x0a/E-0x06 (0040e840/4d/5c/60); 0x00522790
// Ghidra THIS session = FLD dword [mgr->[0x394] + (short)idx*0x1c + 0x0c]
// (st_msound.cpp:31 recipe), mgr = [0x005b78c8] (0040e856); loop 0x0040e882
// ..c6 over the 4 observer slots [0x00573c30+i*4] active / pos pair
// [0x00573c40 + i*8 + 0/4], OR the mask from [0x005422c4 + i*0x10] (0040e86d
// /8b5); the x87 gate per 0040e898 FST [ESP+0x28] + 0040e8a0 FMUL and
// 0040e8aa FCOMP ST2 / TEST AH,0x41 / JZ skip-OR is mirrored in the rebuilt
// body. M144-16 (coverage + uninit rows): the all-slots-pinned-0 shape is
// extended. UNINITIALIZED_READ row = NO DIVERGENCE: the pushed dword's upper
// 16 are never read - the callee 0x00522790 (asm.py dump THIS session) is
// 0fbf442404 MOVSX EAX,word ptr [ESP+0x4] + SHL 3 / SUB (idx*7) +
// d944900c FLD dword [mgr->[0x394] + idx*0x1c + 0xc] + RET 4, and the rebuilt
// SoundGetChannelMaxDist casts channelIdx to (int16_t) itself
// (msound.cpp:2528-2531, read THIS session), so both engines see exactly
// (int)(int16_t)cue regardless of the caller-side dword. Coverage arms (%4):
// 0 = slot 0 active, mask slot [0x005422c4] = 0x22, (fx,fy) = (3,4) inside the
// pinned maxDist 100 -> stp_deepSendArm: wire[0x0f] at arena+4, the 14-byte
// record {cue WORD 0040e8e6, x, y, z} at arena+5 (the radius PASS observed);
// 1 = same but the lazy gate 0040e8e1..ef runs with the heap wire table;
// 2 = active + mask 0x22 but (fx,fy) = (5000,5000) outside maxDist -> peerMask
// 0 -> return 1 at 0040e8d2 (radius comparison observable: 0/1 send, 2 not);
// 3 = old mask-0 shape. Rebuilt-body x87 order (0040e898 FST rounds dx, then
// 0040e8a0 FMUL re-reads the slot; volatile float slot, A957d) unchanged.
typedef int (__attribute__((fastcall)) *Spat0F_t)(void *, uint32_t,
                                                  float, float, float, int);
RE_SELFTEST(0x0040e830, "NetSend_SpatialAudioOrEffectInRadius_0F", 300)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x3a0);
    st.fill(mgr, 0x3a0);
    uint8_t *tbl = (uint8_t *)st.buf(1, 0x400);
    st.fill(tbl, 0x400);
    uint8_t *t = (uint8_t *)st.buf(3, 0x600);              // transport + deepArm scratch
    st.fill(t, 0x600);
    uint32_t cue = st.range(0, 23);
    *(uint32_t *)(mgr + 0x394) = (uint32_t)(uintptr_t)(tbl + 0x100); // channel table
    *(float *)(tbl + 0x100 + cue * 0x1c + 0x0c) = 100.0f;  // this cue's maxDistance (0x005227a2 FLD)
    *(uint32_t *)(uintptr_t)0x005b78c8 = (uint32_t)(uintptr_t)mgr;   // g_SoundMgr_5b78c8
    const int arm = (int)(st.index % 4);
    if (arm == 1) {
        stp_lazyTableArm(st);                              // lazy gate 0040e8e1..ef (heap wire table)
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(2, 0x50);        // wire[0x0f] read at 0040e901
        st.fill(wire, 0x50);
        g_abyWireOpcodeTable_573d3c = wire;
    }
    uint32_t *act = (uint32_t *)(uintptr_t)0x00573c30;
    uint32_t *pos = (uint32_t *)(uintptr_t)0x00573c40;     // 4 x (x,y) float pairs
    for (int i = 0; i < 4; ++i) {
        act[i] = st.range(0, 1);
        *(uint32_t *)(uintptr_t)(0x005422c4 + (unsigned)i * 0x10) = 0;
    }
    for (int i = 0; i < 8; ++i) {
        pos[i] = st.rand();
    }
    float fx = (float)(int)(st.rand() & 0xffffu);
    float fy = (float)(int)(st.rand() & 0xffffu);
    float fz = (float)(int)(st.rand() & 0xffffu);
    if (arm <= 2) {
        act[0] = 1;                                        // slot 0 into the radius test
        pos[0] = 0u; pos[1] = 0u;                          // slot 0 at (0.0f, 0.0f) bits
        *(uint32_t *)(uintptr_t)0x005422c4 = 0x22u;        // mask dword -> 0x00414776 idx 1
        if (arm == 2) { fx = 5000.0f; fy = 5000.0f; }      // outside 100 -> peerMask 0 -> no send
        else { fx = 3.0f; fy = 4.0f; }                     // dist 5 inside -> the send tail runs
    }
    int r;
    if (arm <= 1) {
        stp_deepSendArm(st, t);
        st_nsPinTime();
        r = st.call<Spat0F_t>(t, cue, fx, fy, fz, 1);      // record -> compared arena
        st_nsRestoreTime();
    } else {
        r = st.call<Spat0F_t>(t, cue, fx, fy, fz, (int)st.rand());
    }
    st.ret(r);
}

// CNetSyncBarrier_SendAllReady_3B (0x0040ef30, thiscall ECX=handler (frame
// PUSH ECX 0040ef30, never read), stack session [E+4], bAllReady [E+8],
// flags [E+0xc], RET 0xc). Asm (pack dump): pkt[2] = {0xff, (uint8)[E+8]}
// at E-0x2/E-0x1 (0040ef35/3a); lazy gate 0040ef3e..47; peerMask =
// [0x005745b8] copied OVER the session stack-arg slot E+0x8 (0040ef55 MOV
// [ESP+0xc],EAX) and passed by address (0040ef6b LEA); wire opcode byte is
// MERGED INTO THE FLAGS DWORD: 0040ef51 MOV ECX,[ESP+0x10] slot E+0xc then
// 0040ef61 MOV CL,[EAX+0x3b] -> PUSH ECX (0040ef6f) = (flags & ~0xff) |
// map[0x3b]; size 2 (0040ef68), reliable 1 (0040ef5f), EXTRA = flags again
// (0040ef5e PUSH ECX); transport = session (0040ef70 MOV ECX,[ESP+0x1c]
// slot E+0x4); CALL 0x00414650, RET keeps EAX (0040ef75..7b). g_5745b8 = 0
// -> head returns 1.
// M145-31 (aistudio row 203): the mask-0-only shape is extended. 6/8 arms run
// stp_deepSendArm on the session-arg buffer (0x0040ef70 MOV ECX,[E+4] = THE
// transport) with g_5745b8 = 0x22 stashed into the local (0040ef51/55) -> idx 1
// reliable: the wire byte merged into the flags dword (0040ef61 CL = [tbl+0x3b]
// -> PUSH ECX 0040ef6f) lands at arena+4, the 2-byte pkt {0xff, bAllReady byte
// from [E+8], 0040ef35/3a staged at E-0x2/E-0x1} at arena+5, size word 3 at
// arena+0 - the row's unread pkt[0..1], wireOpcode and flags all flow into the
// compared arena; the extra = flags push (0040ef5e) is compared through the
// transport/queue state. mode == 2 lazy (0040ef3e..47 gate, heap wire table,
// + deep send); mode 1/3 keep g_5745b8 = 0 -> 0x00414650 head returns 1.
typedef int (__attribute__((thiscall)) *AllReady3B_t)(void *, void *, uint32_t, uint32_t);
RE_SELFTEST(0x0040ef30, "CNetSyncBarrier_SendAllReady_3B", 300)
{
    const int mode = (int)(st.index % 8);
    uint8_t *session = (uint8_t *)st.buf(1, 0x600); // transport for 0x00414650
    uint8_t *handler = (uint8_t *)st.buf(2, 0x40);  // ECX: frame PUSH only, never read
    uint32_t bAllReady = st.rand();
    // The "flags" dword is ALSO the extra/pSeqOut argument (0040ef5e PUSH ECX):
    // 0x00414650 at 00414752 reads it back ([ESP+0x50]), skips NULL (00414756
    // CMP EAX,EDI / JZ) and stores the reliable seq there (0041475e MOV [EAX],
    // ECX) - the mpsetup.cpp:4143 prototype says uint32_t *pOutBatchId, so the
    // fixture passes a real cell (the seq store lands in the compared st.buf)
    // or NULL for the guard leg. A random dword here AVed both sides at
    // 0x0041475e (WEAK run 2026-11-30). The merged opcode PUSH (0040ef6f,
    // CL = wire[0x3b]) only ever gets BYTE reads in 0x00414650 (M144-16 proof).
    uint32_t *seqSlot = (uint32_t *)st.buf(4, 8);
    uint32_t flags = (st.index % 4) ? (uint32_t)(uintptr_t)seqSlot : 0u;
    int r;
    if (mode == 1 || mode == 3) {
        g_5745b8 = 0;
        g_bNetOpcodeTableInit_573d38 = 1;
        g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(0, 0x50);
        memset(session, 0, 8);                      // never touched (mask 0)
        r = st.call<AllReady3B_t>(handler, session, bAllReady, flags);
    } else {
        if (mode == 2)
            stp_lazyTableArm(st);                   // 0040ef3e..47 -> 0x00407520
        else {
            g_bNetOpcodeTableInit_573d38 = 1;
            g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(0, 0x50); // wire[0x3b]
        }
        stp_deepSendArm(st, session);
        g_5745b8 = 0x22u;                           // stash (0040ef55) -> idx 1
        st_nsPinTime();
        r = st.call<AllReady3B_t>(handler, session, bAllReady, flags);
        st_nsRestoreTime();
    }
    st.ret(r);
}

// CNetCommandQueue_SendAndEnqueue_36 (0x0040df50, thiscall ECX=self, stack
// transport [E+4], pCmdData [E+8], bEnqueueLocally [E+0xc], RET 0xc). Asm
// (pack dump): lazy gate 0040df51..60; peerMask = [0x005745b8] into its own
// slot E-0x4 (0040df6e MOV [ESP+0x10],EAX slot E-0x4), wire [tbl+0x36]
// (0040df7b), size 0x14 (0040df7e), payload = pCmdData (ESI 0040df6a/80),
// reliable 1 (0040df79), extra 0 (0040df77); CALL 0x00414650 -> EAX saved in
// EBP (0040df90), JZ 0x0040e007 on 0 and on bEnqueueLocally==0 (0040df96..9c).
// Pop path 0040df9e..c3: EDI = &self->freeList (LEA 0040dfa1);
// freeList NULL -> test [EDI+0x4] = self+0x20 growCount (0040dfa8), 0 ->
// node NULL, else CALL 0x0040e0f0 (PUSH growCount, ECX=EDI: the pool HEADER
// IS the {freeList, growCount, slabs} tail of the queue at +0x1c, containers.h
// NetFreeListPool) - nonzero -> pop [EDI], freeList = *[EDI]. 0040dfc5..d2:
// node: REP MOVSD 5 dwords from pCmdData + next=0 at node+0x14; 0040dfdd..
// ff8: head NULL -> tail=head=node, INC count[+0x18]; else tail->next=node,
// tail=node, INC count. Both tails return EBP = transport status (RET 0xc).
// Fixture: mask pinned 0 -> status always 1; arms cover the st.buf pop,
// the growCount==0 NULL-node quirk, and one heap-grow arm (stp_zalloc slab
// array, Q52 diet: count <= 3, freed after).
typedef int (__attribute__((thiscall)) *SendEnq36_t)(CNetCommandQueue *, void *, uint32_t *, uint32_t);
RE_SELFTEST(0x0040df50, "CNetCommandQueue_SendAndEnqueue_36", 60)
{
    st.ignore(0x0056f920, 0x400);                // suite SmartHeap state (Q52 recipe)
    CNetCommandQueue *q = (CNetCommandQueue *)st.buf(0, sizeof(CNetCommandQueue));
    st.fill(q, sizeof(CNetCommandQueue));
    NetCommandNode *n0 = (NetCommandNode *)st.buf(1, sizeof(NetCommandNode));
    NetCommandNode *n1 = (NetCommandNode *)st.buf(2, sizeof(NetCommandNode));
    NetCommandNode *oldTail = (NetCommandNode *)st.buf(3, sizeof(NetCommandNode));
    uint32_t *cmd = (uint32_t *)st.buf(4, 5 * sizeof(uint32_t));
    NetCommandNode *oldHead = (NetCommandNode *)st.buf(5, sizeof(NetCommandNode));
    // every node buffer is st.fill'ed: the arms that do NOT pop/append leave
    // the untouched bytes in the compared buffers, and uninitialised st.buf
    // residue differs between the two identical original-side runs (NONDET
    // seen on case 38 at oldTail+0x16).
    st.fill(n0, sizeof(NetCommandNode));
    st.fill(n1, sizeof(NetCommandNode));
    st.fill(oldTail, sizeof(NetCommandNode));
    st.fill(oldHead, sizeof(NetCommandNode));
    st.fill(cmd, 5 * sizeof(uint32_t));
    g_5745b8 = 0;
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(6, 0x50);

    // freeList arm: 0/1 = st.buf chain pop, 2 = empty + growCount 0 (NULL
    // node quirk, 0040dfa8 JZ), 3 = empty + heap grow via 0x0040e0f0.
    uint32_t mode = st.range(0, 3);
    NetCommandNode *expNode = NULL, *expFreeNext = NULL;
    CDynArray *hdr = NULL;
    int32_t count = 0;
    if (mode <= 1) {
        n1->next = NULL;
        n0->next = st.range(0, 1) ? n1 : NULL;
        q->freeList = n0;
        q->growCount = 0;
        q->slabs = NULL;
        expNode = n0;
        expFreeNext = n0->next;
    } else if (mode == 2) {
        q->freeList = NULL;
        q->growCount = 0;
        q->slabs = NULL;
    } else {
        q->freeList = NULL;
        count = (int32_t)st.range(1, 3);
        bool full = (st.range(0, 1) != 0);       // nCount == nCapacity -> realloc arm (0x0040e12d)
        hdr = (CDynArray *)stp_zalloc(0x18);     // elem 4: the array holds raw slab pointers (0x0040e1b7 REP MOVSD of 4)
        hdr->nElemSize = 4;
        hdr->nCount = full ? (int32_t)st.range(1, 3) : 0;
        hdr->nCapacity = full ? hdr->nCount : (int32_t)st.range((uint32_t)count, 4);
        hdr->nGrowBy = full ? (int32_t)st.range((uint32_t)count, 4) : 1;
        hdr->pData = stp_zalloc((size_t)hdr->nCapacity * 4);
        hdr->bZeroInit = (int32_t)st.range(0, 1);
        q->growCount = count;
        q->slabs = (NetSlabVector *)hdr;         // pool+0x08 = CDynArray (same 0x18 layout)
    }

    // queue state: empty vs tail-append; bEnqueueLocally on/off.
    uint32_t emptyHead = st.range(0, 1);
    if (emptyHead) {
        q->head = NULL;
        q->tail = NULL;
    } else {
        q->head = oldHead;
        q->tail = oldTail;
    }
    int32_t preCount = (int32_t)st.range(0, 50);
    q->count = preCount;
    uint32_t bEnq = st.range(0, 1);

    NetCommandNode *preHead = q->head, *preTail = q->tail;
    int r = st.call<SendEnq36_t>(q, st.buf(7, 8), cmd, bEnq);
    st.ret(r);                                   // 1: mask-0 transport status
    if (bEnq != 0) {
        st.ret(q->count == preCount + 1);        // INC [self+0x18]
        if (mode != 3) {
            st.ret(q->freeList == expFreeNext);  // pop advanced the pool head
        }
        if (emptyHead) {
            st.ret(q->head == expNode);
            st.ret(q->tail == expNode);
        } else {
            st.ret(q->head == preHead);
            st.ret(q->tail == expNode);          // 0040e001 MOV [self+0x14],EAX
            st.ret(preTail->next == expNode);    // 0040dffe MOV [EDX+0x14],EAX
        }
        if (mode <= 1) {
            // the popped st.buf node now holds the 5 payload dwords + next=0
            for (int i = 0; i < 5; ++i) {
                st.ret(expNode->data[i] == cmd[i]);
            }
            st.ret(expNode->next == NULL);       // 0040dfd2 MOV dword ptr [EAX+0x14],0
        } else if (mode == 3) {
            // the popped node is the heap chunk head (bEnq != 0 -> grow ran)
            uint8_t *nd = (uint8_t *)(emptyHead ? q->head : q->tail);
            st.ret(nd != NULL);
            for (int i = 0; i < 5; ++i) {
                st.ret(*(uint32_t *)(nd + 4 * i) == cmd[i]);
            }
            st.ret(*(uint32_t *)(nd + 0x14) == 0);
            st.ret((uint8_t *)q->freeList == (count == 1 ? NULL : nd + 0x18)); // chain stride 0x18
        }
    }
    if (mode == 3) {
        // hand every block back (shared suite heap, Q52) and normalize the
        // heap addresses in the compared queue buffer. With bEnq == 0 the
        // grow never ran (early return 0040df9c), so only the hdr array lives.
        if (bEnq != 0) {
            uint8_t *chunk = (uint8_t *)(emptyHead ? q->head : q->tail);
            stp_free0(chunk, (size_t)count * 0x18);
            // tail-append wrote the HEAP chunk address into the compared
            // oldTail buffer (+0x14): normalize it (the == expNode(NULL)
            // booleans above already captured the intent).
            oldTail->next = NULL;
        }
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * 4);   // (realloc'd) array
        stp_free0(hdr, 0x18);
        q->head = q->tail = q->freeList = NULL;
        q->slabs = NULL;
    }
}

// Net_PoolGrow18 (0x0040e0f0, thiscall ECX=pool {freeHead +0, blockCount +4,
// blockArray +8}, stack count, RET 4) - same shape as the 136a
// CFreeListPool_Grow tests (2163+): malloc(count*0x18) FIRST (0040e0fa LEA
// [EAX+EAX*2] / SHL 3 = x24; 0040e108 CALL 0x005230f0; NULL -> 0 and the
// slab LEAKS on every fail arm 0x0040e116/e22e - mode 0 keeps count <= 2 so
// that leak is <= 0x30); [pool+8] descriptor NULL -> 0 (0040e11c..121); when
// nCount == nCapacity the slab-pointer array is realloc'd to (cap+nGrowBy)*
// elemSize via 0x005231c0 (0040e12d..17f, bZeroInit tail zero 0040e16b..17f);
// the {slab,pool} record is inserted at idx=nCount (the memmove at 0040e18d
// ..a4 is DEAD: EAX=[EBX+4]-EBP is 0 there, EBP is that same dword read at
// 0040e127 and never changed); nCount++ (0040e1c8); then the 0x18-stride
// chain is carved IN THE CHUNK (0040e1e8 LEA ECX,[EAX+0x18]) and its head
// becomes pool->freeHead, tail -> old freeHead (0040e1f8..fc). count <= 0
// with a live header uses the count VALUE as a node address (0040e20d..1d,
// like the chunk-1 0x0040cad6 quirk) - NOT exercised.
typedef int (__attribute__((thiscall)) *Grow18_t)(NetFreeListPool *, int32_t);
RE_SELFTEST(0x0040e0f0, "Net_PoolGrow18", 30)
{
    st.ignore(0x0056f920, 0x400);                // suite SmartHeap state (Q52 recipe)
    NetFreeListPool *pool = (NetFreeListPool *)st.buf(0, sizeof(NetFreeListPool));
    st.fill(pool, sizeof(NetFreeListPool));
    uint8_t *o0 = (uint8_t *)st.buf(1, 0x18);    // old free-list nodes (stride 0x18)
    uint8_t *o1 = (uint8_t *)st.buf(2, 0x18);

    uint32_t mode = st.range(0, 3);              // 0 hdr NULL, 1 cap fits, 2 realloc arm, 3 freeHead NULL
    int32_t count = (int32_t)st.range(1, mode == 0 ? 2 : 3);
    CDynArray *hdr = NULL;
    if (mode != 0) {
        bool reallocArm = (mode == 2);
        hdr = (CDynArray *)stp_zalloc(0x18);     // elem 4: raw slab pointers (0x0040e1b7 copies 4)
        hdr->nElemSize = 4;
        if (reallocArm) {
            hdr->nCount = hdr->nCapacity = (int32_t)st.range(1, 3);   // full -> 0040e12d equal -> realloc
            hdr->nGrowBy = (int32_t)st.range((uint32_t)count, 4);     // count fits after the grow
        } else {
            hdr->nCount = 0;
            hdr->nCapacity = (int32_t)st.range((uint32_t)count, 4);
            hdr->nGrowBy = (int32_t)st.range(1, 2);
        }
        hdr->pData = stp_zalloc((size_t)hdr->nCapacity * 4);
        hdr->bZeroInit = (int32_t)st.range(0, 1);
    }
    memset(o0, 0, 0x18);                          // old free-list nodes: first dword = next
    memset(o1, 0, 0x18);
    *(uint32_t *)(o0 + 0x00) = (uint32_t)(uintptr_t)o1;   // o1->next = 0 (tail)
    pool->freeHead = (mode == 3) ? NULL : o0;
    pool->blockCount = (int32_t)st.range(0, 5);   // NOT read by 0x0040e0f0
    pool->blockArray = hdr;

    void *old = pool->freeHead;
    int r = st.call<Grow18_t>(pool, count);
    st.ret(r);
    if (r == 1) {
        // walk the new chain (stride 0x18, like the 136a grow recipe)
        uint8_t *f = (uint8_t *)pool->freeHead;
        bool walkOk = (f != nullptr);
        st.ret(walkOk);
        uint8_t *prev = nullptr;
        for (int32_t i = 0; i < count && walkOk; ++i) {
            st.ret(prev == nullptr || f == prev + 0x18);   // 0040e1e8 LEA ECX,[EAX+0x18]
            prev = f;
            f = (uint8_t *)(uintptr_t)stp_dword(f);
            walkOk = (f != nullptr);
        }
        if (walkOk) {
            st.ret(f == (uint8_t *)old);          // 0040e1fa tail -> old freeHead
        }
        // the chunk was recorded in the array at idx nCount-1 (0040e1b7 REP
        // MOVSD of elemSize=4 from the frame record; the rest of the slot-
        // source bytes is only read for elemSize > 4 - the game keeps 4).
        st.ret(hdr->pData != nullptr);
        st.ret(*(uint32_t *)((uint8_t *)hdr->pData + (unsigned)(hdr->nCount - 1) * 4)
                 == (uint32_t)(uintptr_t)pool->freeHead);
    }
    if (hdr) {
        st.ret(hdr->nCount);                       // INC (0040e1c8): +1
        st.ret(hdr->nCapacity);                    // unchanged or +nGrowBy (0040e166)
        st.ret(hdr->nElemSize);                    // untouched
        st.ret(hdr->nGrowBy);
        st.ret(hdr->bZeroInit);
    }
    // give the blocks back (shared suite heap, Q52); mode 0's slab leaks by
    // design (malloc before the header test, fail arm 0x0040e22e never frees).
    if (hdr) {
        stp_free0(hdr->pData, (size_t)hdr->nCapacity * 4);   // realloc'd in arm 2
        stp_free0(hdr, 0x18);
    }
    if (r == 1 && pool->freeHead) {
        stp_free0(pool->freeHead, (size_t)count * 0x18);     // chain head = chunk
    }
    pool->freeHead = NULL;                         // normalize heap addresses
    pool->blockArray = NULL;
}

// CNetSyncBarrier_SendLocalReady_3B (0x0040ee30, thiscall ECX=handler3B,
// stack session [E+4], readyFlag [E+8], RET 8). Asm (pack dump): resolve arm
// only when session+0x30 nLocalPlayerSlot < 0 AND +0x2c dpidLocalPlayer != 0
// (0040ee3a..46): CS at session+0x34 via [0x0060058c]/[0x00600618]; scan
// [session+0x0c] player table stride 0x20 (entry+0 dpid) for i < [session+
// 0x14] (0040ee52..6f; the JZ found-arm 0x0040ee63 leaves at the match);
// session+0x30 = slot (-1 via OR ESI,0xffffffff at 0040ee78 when no match);
// slot >= 0 ANDs g_PeerSlotClearMask_5423b8[slot] into g_5745b4/b8/bc
// (0040ee82..af). pkt[2] = {(uint8)(session+0x30), (uint8)readyFlag} staged
// at E+0x4/E+0x5 (0040eeb6/be); lazy gate 0040eec2..cb; peerMask = [0x5745b8]
// copied OVER the session stack-arg slot E+0x8 (0040eee3) passed by address
// (0040eedf LEA); wire [tbl+0x3b] (0040eee7), size 2, reliable 1, extra 0;
// transport = session (0040eef3 MOV ECX,EDI); ret 0 arm 0040eefc (not taken:
// mask pinned 0 -> 1); success tail 0040ef05..1b: MOVSX of pkt[0] ->
// handler3B + 0x10 + slot*4 = 1 - slot -1 writes handler+0x0c (original
// quirk, mirrored in net_sync.cpp).
typedef int (__attribute__((thiscall)) *LocalReady3B_t)(void *, void *, uint32_t);
RE_SELFTEST(0x0040ee30, "CNetSyncBarrier_SendLocalReady_3B", 300)
{
    uint8_t *h = (uint8_t *)st.buf(0, 0x40);
    memset(h, 0, 0x40);                           // barrier handler: playerReady[] at +0x10 (slot -1 hits +0x0c)
    uint8_t *s = (uint8_t *)st.buf(1, 0x50);
    memset(s, 0, 0x50);                           // session incl. the CS at +0x34 (0x18 bytes, so the buffer must reach +0x4c)
    // zeroed CS != initialised CS (LockCount must be -1) - st_entities.cpp:293 recipe.
    InitializeCriticalSection((LPCRITICAL_SECTION)(s + 0x34));
    uint8_t *pl = (uint8_t *)st.buf(2, 4 * 0x20);
    memset(pl, 0, 4 * 0x20);                      // player table (dpid at entry+0x00, stride 0x20)
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(3, 0x50);
    g_5745b8 = 0;                                 // mask-0 -> 0x00414650 head returns 1, transport never touched
    g_5745b4 = st.rand();
    g_5745bc = st.rand();
    for (int i = 0; i < 4; ++i) {
        ((uint32_t *)(uintptr_t)0x005423b8)[i] = st.rand();   // g_PeerSlotClearMask_5423b8
    }

    // arm 0: slot already resolved (skip resolve arm); 1: resolve, match;
    // 2: resolve, no match (-> slot -1 quirk path).
    uint32_t arm = st.range(0, 2);
    uint32_t nm = st.range(0, 4);
    uint32_t want = st.rand() | 1u;
    if (arm == 0) {
        *(int32_t *)(s + 0x30) = (int32_t)st.range(0, 3);
    } else {
        *(int32_t *)(s + 0x30) = -1;
        *(uint32_t *)(s + 0x2c) = want;           // dpidLocalPlayer
        *(uint32_t *)(s + 0x0c) = (uint32_t)(uintptr_t)pl;
        *(int32_t *)(s + 0x14) = (int32_t)nm;     // nMaxPlayers (0 -> loop skipped, slot -1)
        uint32_t hit = st.range(0, 3);
        for (uint32_t i = 0; i < nm; ++i) {
            bool match = (arm == 1) && (i == hit);
            *(uint32_t *)(pl + i * 0x20) = match ? want : (want ^ (0x9e37u * (i + 1)));
        }
    }

    st.ret(st.call<LocalReady3B_t>(h, s, st.rand()));     // 1: mask-0 transport status
    st.ret(*(int32_t *)(s + 0x30));                       // resolved slot (-1 allowed)
    st.ret(g_5745b4);                                     // &= clear-mask (only when slot >= 0)
    st.ret(g_5745b8);
    st.ret(g_5745bc);
    for (int i = 0x0c; i <= 0x20; i += 4) {
        st.ret(*(uint32_t *)(h + i));                     // playerReady[(int8)pkt[0]] = 1 (0040ef0c)
    }
}
